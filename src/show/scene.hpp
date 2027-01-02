// scene.hpp: what a page of ours holds (src/parts/page.hpp), read back for one state of it: where the copper is, what each point of it has, and what there is to say.
// Numbers that don't fit together are refused: nobody should see a picture of something else than what was solved.
#pragma once
#include "../parts/board.hpp"
#include "../parts/json.hpp"
#include "../parts/packed.hpp"
#include "../parts/threads.hpp"
#include "../parts/tool.hpp"
#include <array>
#include <bit>
#include <fstream>
#include <iterator>
#include <optional>

// Bytes on a grid, one or two to a point, and smaller and smaller copies of them, so that it can be seen from far away without a shimmer
struct Texture {
    struct Level { int wide, tall; std::vector<uint8_t> v; };
    std::vector<Level> level;
    int each = 1;
    Texture() = default;
    Texture(int w, int h, int channels, std::vector<uint8_t> v) : each(channels) {
        level.push_back({w, h, std::move(v)});
        while (level.back().wide > 1 || level.back().tall > 1) {
            const Level& a = level.back();
            Level b{std::max(1, a.wide / 2), std::max(1, a.tall / 2), {}};
            b.v.resize(size_t(b.wide) * size_t(b.tall) * size_t(each));
            for (int y = 0; y < b.tall; y++) for (int x = 0; x < b.wide; x++) for (int c = 0; c < each; c++) {
                const auto of = [&](int i, int j) { return int(a.v[(size_t(std::min(j, a.tall - 1)) * size_t(a.wide) + size_t(std::min(i, a.wide - 1))) * size_t(each) + size_t(c)]); };
                b.v[(size_t(y) * size_t(b.wide) + size_t(x)) * size_t(each) + size_t(c)] = uint8_t((of(2 * x, 2 * y) + of(2 * x + 1, 2 * y) + of(2 * x, 2 * y + 1) + of(2 * x + 1, 2 * y + 1) + 2) / 4);
            }
            level.push_back(std::move(b));
        }
    }
    using Two = std::array<float, 2>;
    // x, y: in points of the full size, the middle of the first being 0.5. Between four points: some of each
    Two at(int l, double x, double y) const {
        l = std::clamp(l, 0, int(level.size()) - 1);
        const Level& a = level[size_t(l)];
        const double k = std::ldexp(1., -l), u = std::clamp(x * k - 0.5, 0., a.wide - 1.), v = std::clamp(y * k - 0.5, 0., a.tall - 1.);
        const int i = int(u), j = int(v), i1 = std::min(i + 1, a.wide - 1), j1 = std::min(j + 1, a.tall - 1);
        const float f = float(u - i), g = float(v - j);
        Two out{0, 0};
        for (int c = 0; c < each; c++) {
            const auto of = [&](int p, int q) { return float(a.v[(size_t(q) * size_t(a.wide) + size_t(p)) * size_t(each) + size_t(c)]); };
            out[size_t(c)] = ((of(i, j) * (1 - f) + of(i1, j) * f) * (1 - g) + (of(i, j1) * (1 - f) + of(i1, j1) * f) * g) / 255;
        }
        return out;
    }
    Two smooth(double l, double x, double y) const {
        l = std::clamp(l, 0., double(level.size() - 1));
        const int i = int(l);
        const float f = float(l - i);
        const Two a = at(i, x, y);
        if (f < 1e-3f) return a;
        const Two b = at(i + 1, x, y);
        return {a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f};
    }
    // What a point of the screen sees whose neighbours are dx and dy away: along the longer of the two as many looks as it takes
    Two seen(double x, double y, Vec dx, Vec dy) const {
        const double a = length(dx), b = length(dy), longer = std::max({a, b, 1e-9}), shorter = std::max(std::min(a, b), longer / 8);
        const Vec way = a > b ? dx : dy;
        const int looks = std::clamp(int(std::ceil(longer / std::max(shorter, 1.))), 1, 8);
        const double l = std::log2(std::max(1., shorter));
        Two all{0, 0};
        for (int i = 0; i < looks; i++) { const double k = (i + 0.5) / looks - 0.5; const Two q = smooth(l, x + way.x * k, y + way.y * k); all[0] += q[0]; all[1] += q[1]; }
        return {all[0] / float(looks), all[1] / float(looks)};
    }
};

struct Scene {
    struct Layer {
        std::string name;
        std::vector<int> value;      // of each point of the grid: which value, -1 for none
        std::vector<uint16_t> net;
        std::vector<uint32_t> cells;  // the points that have one, in that order
        std::vector<uint16_t> volts, amps;
        std::vector<uint8_t> way, ahead;
        double least = 0, most = 0, dense = 0;
        Texture copper;  // ours and others'
        double V(size_t i) const { return least + (most - least) * volts[i] / 65535; }
        double J(size_t i) const { const double x = amps[i] / 65535.; return dense * x * x; }
    };
    struct Shaft { Vec at; double r, amps, ahead; int from, to, net; };
    struct Hop { std::string from, to; Vec a, b; int on, below; double amps, ahead; };
    struct Part { std::string name; bool back, asked; std::array<Vec, 4> box; };
    struct Look { std::string tone, title, value, note, show; std::optional<Vec> at; int layer = 0, to = 0; };  // to: how far down it goes, if it is a via
    struct Grid { double left, top, step; int wide, tall; bool has(Vec v) const { return v.x >= left && v.y >= top && v.x < left + wide * step && v.y < top + tall * step; } };
    struct Seen { double value, flows; int net, layer; };

    Json answer;
    std::string board, question, title, note, sure, by;
    std::vector<std::string> states, nets;
    std::vector<double> hertz, curve;  // curve: what the first thing asked about has at each frequency, if there is such a thing
    int state = 0, first = 0;
    Grid grid{}, fine{};
    std::vector<Layer> layers;
    std::vector<double> gaps;
    std::vector<Shaft> shafts;
    std::vector<Hop> hops;
    std::vector<std::vector<Vec>> outline;
    std::vector<Part> parts;
    std::vector<Look> looks;
    bool alternating() const { return !hertz.empty(); }

    // The answer in a page that one of our programs wrote
    static Json in_page(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("can't read " + path);
        const std::string page{std::istreambuf_iterator<char>(f), {}}, mark = "<script type=\"application/json\" id=\"answer\">";
        const size_t from = page.find(mark), to = from == std::string::npos ? from : page.find("</script>", from);
        if (to == std::string::npos) throw std::runtime_error(path + " isn't a page that dc or ac wrote with --picture");
        Json j = Json::read(page.substr(from + mark.size(), to - from - mark.size()));
        if (!j.get("maps") || !j.get("maps")->get("around")) throw std::runtime_error(path + " is from an older version. Run dc or ac again to write a new one");
        return j;
    }
    Scene(Json all, std::optional<int> wanted, const Team& team) : answer(std::move(all)) {
        const Json& m = need(answer, "maps");
        board = answer.str("board"); question = answer.str("question");
        states = words(answer, "states"); nets = words(m, "nets");
        if (m.get("hertz")) hertz = numbers(need(m, "hertz"));
        const size_t many = states.size() * std::max<size_t>(1, hertz.size());
        first = int(whole(m, "first", 0, int(many) - 1));
        state = wanted.value_or(first);
        const Json& heads = need(m, "heads");
        if (!many || heads.all.size() != many || state < 0 || size_t(state) >= many) bad();
        title = heads.all[size_t(state)].str("title"); note = heads.all[size_t(state)].str("note"); sure = heads.all[size_t(state)].str("sure");
        for (const Json& f : need(answer, "facts").all) if (f.str("fact") == "by") by = f.str("program") + " " + f.str("source").substr(0, 8) + ", " + f.str("exam");
        grid = grid_of(m); fine = grid_of(need(m, "around"));
        gaps = numbers(need(m, "gaps"));
        const Json &drawn = need(m, "layers"), &cover = need(need(m, "around"), "layers");
        if (drawn.all.empty() || cover.all.size() != drawn.all.size() || gaps.size() + 1 != drawn.all.size()) bad();
        layers.resize(drawn.all.size());
        team.run(int(layers.size()), [&](int l) { read(layers[size_t(l)], drawn.all[size_t(l)], cover.all[size_t(l)]); });
        const int last = int(layers.size()) - 1;
        const auto at = [&](const Json& f, const char* name) { const Json* a = f.get(name); return a && size_t(state) < a->all.size() ? a->all[size_t(state)].value : 0; };
        for (const Json& q : need(m, "shafts").all) shafts.push_back({point(need(q, "at")), q.num("r"), at(q, "amps"), at(q, "ahead"), int(whole(q, "from", 0, last)), int(whole(q, "to", 0, last)), int(whole(q, "net", 0, int(nets.size()) - 1))});
        for (const Json& q : need(m, "hops").all) { const Json &a = need(q, "a"), &b = need(q, "b"); if (a.all.size() != 3 || b.all.size() != 3) bad(); hops.push_back({q.str("from"), q.str("to"), point(a), point(b), int(a.all[2].value), int(b.all[2].value), at(q, "amps"), at(q, "ahead")}); }
        for (const Json& q : need(need(m, "around"), "outline").all) { std::vector<Vec> line; for (size_t i = 0; i + 1 < q.all.size(); i += 2) line.push_back({q.all[i].value, q.all[i + 1].value}); outline.push_back(std::move(line)); }
        for (const Json& q : need(m, "looks").all) if (int(q.num("state", -1)) == state) {
            Look l{q.str("tone"), q.str("title"), q.str("value"), q.str("note"), q.str("show"), {}, 0, 0};
            if (q.get("at")) { l.at = point(need(q, "at")); l.layer = l.to = int(whole(q, "layer", 0, last)); if (q.get("to")) l.to = int(whole(q, "to", 0, last)); }
            looks.push_back(std::move(l));
        }
        std::set<std::string> asked;
        const auto ask = [&](const std::string& pins) { for (size_t i = 0; i <= pins.size();) { const size_t end = std::min(pins.find('+', i), pins.size()); const std::string one = pins.substr(i, end - i); if (const size_t dot = one.rfind('.'); dot != std::string::npos) asked.insert(one.substr(0, dot)); i = end + 1; } };
        for (const Hop& h : hops) { ask(h.from); ask(h.to); }
        for (const Json& f : need(answer, "facts").all) { ask(f.str("pin")); ask(f.str("from")); }
        for (const Json& q : need(need(m, "around"), "parts").all) {
            const Json& b = need(q, "box");
            if (b.all.size() != 8) bad();
            Part p{q.str("name"), q.get("back") && q.get("back")->value != 0, asked.contains(q.str("name")), {}};
            for (size_t i = 0; i < 4; i++) p.box[i] = {b.all[2 * i].value, b.all[2 * i + 1].value};
            parts.push_back(p);
        }
        if (alternating()) {
            const std::string& s = states[size_t(state) / hertz.size()];
            std::string from, to;
            for (const Json& f : need(answer, "facts").all) if (f.str("fact") == "seen" && f.str("state") == s) {
                if (curve.empty()) { from = f.str("from"); to = f.str("to"); }
                if (f.str("from") == from && f.str("to") == to) curve.push_back(f.num("size"));
            }
            if (curve.size() != hertz.size()) curve.clear();
        }
    }
    std::string state_name() const { return states[size_t(state) / std::max<size_t>(1, hertz.size())]; }
    double now_hertz() const { return hertz[size_t(state) % hertz.size()]; }

    // What the copper has at this place: volts and how much flows
    std::optional<Seen> read(int layer, Vec v) const {
        if (!grid.has(v)) return {};
        const Layer& l = layers[size_t(layer)];
        const size_t p = size_t((v.y - grid.top) / grid.step) * size_t(grid.wide) + size_t((v.x - grid.left) / grid.step);
        if (p >= l.value.size() || l.value[p] < 0) return {};
        const size_t i = size_t(l.value[p]);
        return Seen{l.volts.empty() ? NAN : l.V(i), l.J(i), l.net[p], layer};
    }

private:
    [[noreturn]] static void bad() { throw std::runtime_error("the data in this page is inconsistent. Run dc or ac again to write a new one"); }
    static const Json& need(const Json& j, const char* name) { const Json* q = j.get(name); if (!q) bad(); return *q; }
    static double whole(const Json& j, const char* name, int from, int to) { const double v = j.num(name); if (!(v >= from && v <= to)) bad(); return v; }
    static std::vector<std::string> words(const Json& j, const char* name) { std::vector<std::string> v; for (const Json& q : need(j, name).all) v.push_back(q.word); return v; }
    static std::vector<double> numbers(const Json& j) { std::vector<double> v; for (const Json& q : j.all) v.push_back(q.value); return v; }
    static Vec point(const Json& j) { if (j.all.size() < 2) bad(); return {j.all[0].value, j.all[1].value}; }
    static Grid grid_of(const Json& j) { const Grid g{j.num("left"), j.num("top"), j.num("step"), int(whole(j, "wide", 1, 20000)), int(whole(j, "tall", 1, 20000))}; if (!(g.step > 0) || !std::isfinite(g.left + g.top)) bad(); return g; }
    void read(Layer& l, const Json& j, const Json& cover) const {
        l.name = j.str("name");
        const std::vector<uint16_t> runs = unpacked(j.str("runs"));
        if (runs.size() % 4) bad();
        const size_t n = runs.size() / 4, all = size_t(grid.wide) * size_t(grid.tall);
        l.value.assign(all, -1); l.net.assign(all, 0);
        for (size_t r = 0; r < n; r++) {
            const size_t from = size_t(runs[r]) * size_t(grid.wide) + runs[n + r], many = runs[2 * n + r];
            if (from + many > all || runs[3 * n + r] >= nets.size()) bad();
            for (size_t p = from; p < from + many; p++) { l.value[p] = int(l.cells.size()); l.net[p] = runs[3 * n + r]; l.cells.push_back(uint32_t(p)); }
        }
        const Json& s = need(j, "states");
        if (size_t(state) >= s.all.size()) bad();
        const Json& q = s.all[size_t(state)];
        l.dense = q.num("dense"); l.amps = unpacked(q.str("amps")); l.way = unpacked_bytes(q.str("way"));
        if (alternating()) l.ahead = unpacked_bytes(q.str("ahead")); else { l.volts = unpacked(q.str("volts")); l.least = q.num("least"); l.most = q.num("most"); }
        if (l.amps.size() != l.cells.size() || l.way.size() != l.cells.size() || (alternating() ? l.ahead.size() : l.volts.size()) != l.cells.size()) bad();
        const std::vector<uint8_t> ours = unpacked_bytes(cover.str("ours")), others = unpacked_bytes(cover.str("others"));
        if (ours.size() != size_t(fine.wide) * size_t(fine.tall) || others.size() != ours.size()) bad();
        std::vector<uint8_t> both(2 * ours.size());
        for (size_t i = 0; i < ours.size(); i++) { both[2 * i] = ours[i]; both[2 * i + 1] = others[i]; }
        l.copper = Texture(fine.wide, fine.tall, 2, std::move(both));
    }
};
