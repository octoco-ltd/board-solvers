// space.hpp: the board in space, point by point: the same scene that the page draws with a graphics chip (src/parts/stage.hpp), at one moment. Knows no words. What it has to keep to is said there; change both.
//
//   Space space(scene, wish, team);
//   Image all = space.drawn(View(space.whole(eye, ...), ...), 2);      2: points of the picture in one of a screen, which is how thick lines get
#pragma once
#include "eye.hpp"
#include "image.hpp"
#include "scene.hpp"
#include "streams.hpp"

// What somebody wants to see of it
struct Wish {
    bool volts = false, apart = true;  // apart: with the layers pulled apart
    int net = -1;                      // only this one
    int layer = -1, to = -1;           // this one in front, or all down to another one
    bool alone = false;                // and the others not at all
    double rows = 90;                  // how many lines of flow fit beside each other on the whole board
};

class Space {
public:
    Space(const Scene& scene, const Wish& wanted, const Team& crew) : s(scene), wish(wanted), team(crew), many(int(scene.layers.size())) {
        low = {s.fine.left, s.fine.top};
        high = low + Vec{s.fine.wide * s.fine.step, s.fine.tall * s.fine.step};
        size = std::max(high.x - low.x, high.y - low.y);
        std::vector<double> z{0};
        for (double g : s.gaps) z.push_back(z.back() - (g > 0 ? g : 0.2));
        const double middle = (z.front() + z.back()) / 2, between = many > 1 ? std::min(0.34, 1.05 / (many - 1)) * std::min(high.x - low.x, high.y - low.y) * 1.05 : 0;
        for (int l = 0; l < many; l++) height.push_back(wish.apart ? ((many - 1) / 2. - l) * between : z[size_t(l)] - middle);
        for (int l = 0; l < many; l++) there.push_back(wish.layer < 0 || (l >= wish.layer && l <= std::max(wish.layer, wish.to)) ? 1 : wish.alone ? 0 : l < wish.layer ? 0.06 : 0.3);
        scale();
        flows.resize(size_t(many));
        team.run(many + 1, [&](int i) { if (i < many) { if (there[size_t(i)] > 0) flows[size_t(i)] = Streams(s, s.layers[size_t(i)], dense, wish.net, wish.rows).all(); } else edge_of_board(); });
    }
    // The eye that sees all of it, or this box of one layer
    Eye whole(Eye q, int wide, int tall, const View::Room& room) const { return fitting(q, low, high, height.back(), height.front() + 0.03 * size, wide, tall, room); }
    double top = 1;  // of the scale: volts, or A/mm2
    double size;     // mm, along the longer side
    Vec low, high;   // the corners of it all
    std::vector<double> height, there;  // of each layer: how high it lies, and how much of it is shown
    // How high a part stands, for its name and its walls
    double tall(const Scene::Part& p) const { return std::clamp(0.55 * std::min(length(p.box[1] - p.box[0]), length(p.box[2] - p.box[1])), 0.016 * size, 0.09 * size) * (p.back ? -1 : 1); }
    // What of the scale this is: 0 to 1
    double on_scale(const Scene::Seen& q) const { return std::min(1., wish.volts ? std::abs(q.value) / top : std::sqrt(q.flows / top)); }
    const Wish& wanted() const { return wish; }

    Image drawn(const View& v, double fine) const {
        Image all(v.wide, v.tall);
        const Frame f{v, fine};
        const double flat = std::max(0., 1 - v.tilt / 0.25);
        std::vector<Group> groups = scenery(f, flat);
        constexpr int kBand = 24;
        const int bands = (v.tall + kBand - 1) / kBand;
        for (Group& g : groups) { g.in.resize(size_t(bands)); for (size_t i = 0; i < g.strokes.size(); i++) for (int b = std::max(0, int(g.strokes[i].top) / kBand); b <= std::min(bands - 1, int(g.strokes[i].bottom) / kBand) && g.strokes[i].bottom >= 0; b++) g.in[size_t(b)].push_back(uint32_t(i)); }
        team.run(bands, [&](int b) {
            const int from = b * kBand, to = std::min(v.tall, from + kBand);
            for (const Group& g : groups) {
                if (g.sheet >= 0) sheet(all, f, g.sheet, flat, from, to);
                else if (g.floor) floor(all, f, 1 - flat, from, to);
                else { for (uint32_t i : g.in[size_t(b)]) stroke(all, g, g.strokes[i], from, to); for (const Wall& w : g.walls) wall(all, f, w, g.there, from, to); }
            }
        });
        light(all);
        return all;
    }

private:
    struct Frame { const View& v; double fine; };
    enum Blend { over, glow, lit };  // over: covers what lies behind. glow: adds to it, as light does. lit: covers, but says nothing of how much it covers
    struct Stroke { Vec a, b; double wide_a, wide_b, cap, time_a = 0, time_b = 0, line = 0, ahead = 0; Colour tint; double alpha = 0, dark_a = 0, dark_b = 0; bool moves = false; float top = 0, bottom = 0; };
    struct Wall { Vec a, b; double z0, z1; };
    struct Group { int sheet = -1; bool floor = false; Blend blend = over; double there = 1, steady = 0; std::vector<Stroke> strokes; std::vector<Wall> walls; std::vector<std::vector<uint32_t>> in; };

    const Scene& s;
    const Wish wish;
    const Team& team;
    const int many;
    double dense = 1;  // where the lines of the current are as close and as fast as they get
    std::vector<Texture> value;  // of each layer: where on the scale, and whether there is anything
    Texture board;
    std::vector<std::vector<Piece>> flows;

    const Scale& ramp() const { return wish.volts ? kVolts : kFlows; }

    // The top of the scale, over all layers, so that they can be compared. Current: what 1 in 200 points passes, for it is endless in a sharp corner
    void scale() {
        const auto passed = [&](size_t each, int net) {
            std::vector<double> some;
            for (const Scene::Layer& l : s.layers) for (size_t k = 0; k < l.cells.size(); k += each) if (net < 0 || l.net[l.cells[k]] == net) some.push_back(l.J(k));
            if (some.empty()) return 0.;
            std::sort(some.begin(), some.end());
            const double q = some[size_t(double(some.size()) * 0.995)];
            return q > 0 ? q : some.back();
        };
        dense = passed(11, -1);
        if (!(dense > 0)) for (const Scene::Layer& l : s.layers) dense = std::max(dense, l.dense);
        if (wish.volts) { top = 0; for (const Scene::Layer& l : s.layers) for (size_t k = 0; k < l.cells.size(); k++) if (wish.net < 0 || l.net[l.cells[k]] == wish.net) top = std::max(top, std::abs(l.V(k))); }
        else top = passed(7, wish.net);
        if (!(top > 0)) top = 1;
        value.resize(s.layers.size());
        team.run(many, [&](int i) {
            const Scene::Layer& l = s.layers[size_t(i)];
            std::vector<uint8_t> v(2 * size_t(s.grid.wide) * size_t(s.grid.tall), 0);
            for (size_t k = 0; k < l.cells.size(); k++) {
                const size_t p = l.cells[k];
                if (wish.net >= 0 && l.net[p] != wish.net) continue;
                v[2 * p] = uint8_t(std::lround(255 * std::min(1., wish.volts ? std::abs(l.V(k)) / top : std::sqrt(l.J(k) / top))));
                v[2 * p + 1] = 255;
            }
            value[size_t(i)] = Texture(s.grid.wide, s.grid.tall, 2, std::move(v));
        });
    }
    // How much of each point lies on the board: four rows in each of its own, along which each crossing of the edge is where it is
    void edge_of_board() {
        const double k = std::min(2048., std::max(s.fine.wide, s.fine.tall) * 1.) / size;
        const int w = std::max(1, int(std::ceil((high.x - low.x) * k))), h = std::max(1, int(std::ceil((high.y - low.y) * k)));
        std::vector<float> sum(size_t(w) * size_t(h), 0);
        bool any = false;
        for (int y = 0; y < 4 * h; y++) {
            const double at = low.y + (y + 0.5) / 4 / h * (high.y - low.y);
            std::vector<double> x;
            for (const auto& line : s.outline) if (line.size() > 3) for (size_t i = 0; i < line.size(); i++) {
                const Vec a = line[i], b = line[(i + 1) % line.size()];
                if ((a.y <= at) != (b.y <= at)) x.push_back((a.x + (b.x - a.x) * (at - a.y) / (b.y - a.y) - low.x) / (high.x - low.x) * w);
            }
            std::sort(x.begin(), x.end());
            for (size_t i = 0; i + 1 < x.size(); i += 2) {
                any = true;
                for (int p = std::max(0, int(x[i])); p < std::min(w, int(std::ceil(x[i + 1]))); p++) sum[size_t(y / 4) * size_t(w) + size_t(p)] += float(std::max(0., std::min(x[i + 1], p + 1.) - std::max(x[i], double(p))) / 4);
            }
        }
        std::vector<uint8_t> v(sum.size(), 255);
        if (any) for (size_t i = 0; i < v.size(); i++) v[i] = uint8_t(std::lround(std::min(1.f, sum[i]) * 255));
        board = Texture(w, h, 1, std::move(v));
    }

    // All that is drawn, the furthest first
    std::vector<Group> scenery(const Frame& f, double flat) const {
        const View& v = f.v;
        const double thin = std::max(1., 0.7 * f.fine);
        struct Turn { double away; Group g; };
        std::vector<Turn> turns;
        std::vector<Group> out(1);
        out[0].floor = true;
        const auto line = [&](Vec a, double za, Vec b, double zb, double wide, double mm, Colour c, double alpha) {
            const View::Spot p = v.spot(a, za), q = v.spot(b, zb);
            Stroke t{};
            t.a = p.at; t.b = q.at; t.tint = c; t.alpha = alpha;
            t.wide_a = std::max(wide * thin, mm * v.points(p.away)); t.wide_b = std::max(wide * thin, mm * v.points(q.away));
            return t;
        };
        const auto add = [&](Group& g, Stroke t) {
            const double r = std::max(t.wide_a, t.wide_b) / 2 + 1 + t.cap;
            t.top = float(std::min(t.a.y, t.b.y) - r); t.bottom = float(std::max(t.a.y, t.b.y) + r);
            if (t.bottom < 0 || t.top > v.tall || std::max(t.a.x, t.b.x) + r < 0 || std::min(t.a.x, t.b.x) - r > v.wide) return;
            g.strokes.push_back(t);
        };
        // The colour of what goes through holes and parts: where on its own scale
        const auto hot = [&](double t) { if (!wish.volts) return on(kFlows, t); const std::array<Colour, 3> c{colour(0x1a2430), colour(0x9fb4c6), colour(0xf2fffb)}; const double x = std::clamp(t, 0., 1.) * 2; const size_t i = x < 1 ? 0 : 1; return mixed(c[i], c[i + 1], x - double(i)); };
        int nearest = 0;
        double least = 1e30;
        for (int l = 0; l < many; l++) if (const double d = std::abs(v.e[2] - height[size_t(l)]); there[size_t(l)] > 0.5 && d < least) { least = d; nearest = l; }
        for (int l = 0; l < many; l++) {
            const double here = there[size_t(l)], z = height[size_t(l)];
            if (here < 0.004) continue;
            const double away = std::abs(v.e[2] - z);
            Turn plate{away, {}}, edges{away, {}}, lights{away, {}};
            plate.g.sheet = l;
            edges.g.blend = glow; edges.g.there = here * (l == nearest ? 1 : 1 - flat);
            for (const auto& o : s.outline) for (size_t i = 1; i < o.size(); i++) add(edges.g, line(o[i - 1], z, o[i], z, 1.1, 0, {0.20, 0.27, 0.36}, 0));
            for (const Scene::Part& p : s.parts) if (!p.asked && l == (p.back ? many - 1 : 0)) for (size_t i = 0; i < 4; i++) add(edges.g, line(p.box[i], z, p.box[(i + 1) % 4], z, 1, 0, {0.115, 0.14, 0.17}, 0));
            lights.g.blend = lit; lights.g.there = here; lights.g.steady = 0.15;
            const double wide = std::clamp(0.13 * v.points(v.distance) / f.fine, 1.5, 3.4) * f.fine * 0.9;
            const auto dark = [&](Vec at) { const Texture::Two q = value[size_t(l)].at(1, (at.x - s.grid.left) / s.grid.step, (at.y - s.grid.top) / s.grid.step); return smoothstep(0.70, 0.80, q[0] / std::max(q[1], 1e-4f)); };
            for (const Piece& p : flows[size_t(l)]) {
                Stroke t{};
                t.a = v.spot(p.a, z).at; t.b = v.spot(p.b, z).at; t.wide_a = t.wide_b = wide; t.moves = true;
                t.time_a = p.time_a; t.time_b = p.time_b; t.line = p.line; t.ahead = p.ahead; t.dark_a = dark(p.a); t.dark_b = dark(p.b);
                add(lights.g, t);
            }
            turns.push_back(std::move(plate)); turns.push_back(std::move(edges)); turns.push_back(std::move(lights));
        }
        double most = 1e-30;
        for (const Scene::Shaft& q : s.shafts) most = std::max(most, std::abs(q.amps));
        for (int g = 0; wish.apart && g + 1 < many; g++) {
            const double a = height[size_t(g)], b = height[size_t(g) + 1], t0 = there[size_t(g)], t1 = there[size_t(g) + 1];
            Turn posts{std::abs(v.e[2] - (a + b) / 2), {}};
            posts.g.there = std::min(t0, t1) * 0.85 + 0.15 * std::max(t0, t1); posts.g.steady = 0.05;
            for (size_t n = 0; n < s.shafts.size(); n++) {
                const Scene::Shaft& q = s.shafts[n];
                if (g < q.from || g >= q.to || (wish.net >= 0 && q.net != wish.net)) continue;
                const double t = std::sqrt(std::abs(q.amps) / most), k = 0.18 + 0.62 * t, u = g - q.from;
                const bool down = q.amps >= 0;
                const Colour c = hot(0.2 + 0.75 * t);
                Stroke p = line(q.at, down ? a : b, q.at, down ? b : a, 1.2, 2 * q.r * (0.55 + 0.45 * t), {c.r * k, c.g * k, c.b * k}, 0.75 * k);
                p.moves = t > 0.04; p.time_a = (down ? u : -u) * 0.7; p.time_b = (down ? u + 1 : 1 - u) * 0.7; p.line = std::fmod(double(n) * 0.618, 1); p.ahead = q.ahead / 180 * std::numbers::pi;
                add(posts.g, p);
            }
            turns.push_back(std::move(posts));
        }
        for (const bool back : {false, true}) {
            const size_t l = back ? size_t(many - 1) : 0;
            const bool above = (v.e[2] > height[0]) == !back;
            Turn walls{std::abs(v.e[2] - height[l]) - 0.01 * (above ? 1 : -1), {}}, arcs{walls.away - 1e-6, {}};
            walls.g.blend = arcs.g.blend = glow;
            walls.g.there = there[l] * 0.9 + 0.1;
            for (const Scene::Part& p : s.parts) if (p.asked && p.back == back) {
                const double h = tall(p), z0 = height[l] + 0.12 * h;
                for (size_t i = 0; i < 4; i++) {
                    if (flat < 1) walls.g.walls.push_back({p.box[i], p.box[(i + 1) % 4], z0, height[l] + h});
                    add(walls.g, line(p.box[i], z0, p.box[(i + 1) % 4], z0, 1.25, 0, {0.27, 0.34, 0.43}, 0));
                }
            }
            for (Wall& w : walls.g.walls) w.z1 = w.z0 + (w.z1 - w.z0);
            turns.push_back(std::move(walls));
            if (back) continue;
            double strongest = 1e-30;
            for (const Scene::Hop& h : s.hops) strongest = std::max(strongest, std::abs(h.amps));
            arcs.g.there = 1 - flat; arcs.g.steady = 0.16;
            for (size_t n = 0; n < s.hops.size() && flat < 1; n++) {
                const Scene::Hop& h = s.hops[n];
                const double t = std::sqrt(std::abs(h.amps) / strongest);
                if (t < 0.02) continue;
                const bool ahead = h.amps >= 0;
                const Vec a = ahead ? h.a : h.b, b = ahead ? h.b : h.a;
                const bool below = many > 1 && 2 * h.on >= many && 2 * h.below >= many;
                const double rise = (below ? -1 : 1) * std::min(0.22 * size, 0.09 * size + 0.28 * length(b - a)), z = height[below ? size_t(many - 1) : 0];
                const Colour c = hot(0.35 + 0.5 * t);
                constexpr int kPieces = 48;
                const auto high_at = [&](double u) { return z + rise * 4 * u * (1 - u); };
                for (int k = 1; k <= kPieces; k++) {
                    const double u = double(k - 1) / kPieces, w = double(k) / kPieces;
                    Stroke p = line(a + (b - a) * u, high_at(u), a + (b - a) * w, high_at(w), 1.3 + 1.3 * t, 0, {c.r * 0.34 * t, c.g * 0.34 * t, c.b * 0.34 * t}, 0);
                    p.moves = true; p.time_a = u * 1.5; p.time_b = w * 1.5; p.line = std::fmod(double(n) * 0.618, 1); p.ahead = h.ahead / 180 * std::numbers::pi;
                    add(arcs.g, p);
                }
            }
            turns.push_back(std::move(arcs));
        }
        std::stable_sort(turns.begin(), turns.end(), [](const Turn& a, const Turn& b) { return a.away > b.away; });
        for (Turn& t : turns) out.push_back(std::move(t.g));
        return out;
    }

    static double smoothstep(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0., 1.); return t * t * (3 - 2 * t); }
    static void mix(Image::Point& p, double r, double g, double b, double a, Blend how) {
        const auto one = [](double v) { return float(std::min(1., v)); };
        if (how == glow) { r = std::min(1., r); g = std::min(1., g); b = std::min(1., b); p.r = one(r + p.r * (1 - r)); p.g = one(g + p.g * (1 - g)); p.b = one(b + p.b * (1 - b)); return; }
        const double rest = 1 - a;
        p = {one(r + p.r * rest), one(g + p.g * rest), one(b + p.b * rest), how == over ? one(a + p.a * rest) : p.a};
    }

    // A point each 10 mm below it all: how large it is
    void floor(Image& all, const Frame& f, double here, int from, int to) const {
        if (here < 0.01) return;
        const double z = height.back() - (wish.apart ? 0.12 : 0.02) * size;
        const Vec m = (low + high) * 0.5;
        const double w = high.x - low.x, h = high.y - low.y;
        for (int y = from; y < to; y++) for (int x = 0; x < all.wide; x++) {
            const std::optional<Vec> p = f.v.on(x + 0.5, y + 0.5, z), q = f.v.on(x + 1.5, y + 0.5, z), r = f.v.on(x + 0.5, y + 1.5, z);
            if (!p || !q || !r) continue;
            const double far = smoothstep(1.25, 0.35, std::hypot((p->x - m.x) / w, (p->y - m.y) / h));
            if (far <= 0) continue;
            const auto away = [](double v, double origin) { const double t = (v - origin) / 10 + 0.5; return std::abs(t - std::floor(t) - 0.5) * 10; };
            const double ex = std::abs(q->x - p->x) + std::abs(r->x - p->x), ey = std::abs(q->y - p->y) + std::abs(r->y - p->y), dx = away(p->x, low.x), dy = away(p->y, low.y);
            // Round where it is larger than a point, and as faint as it is small where it isn't
            const double k = std::clamp(1.5 - std::hypot(dx / std::max(0.11, ex), dy / std::max(0.11, ey)) * std::min(0.11 / std::min(ex, ey) + 0.5, 1.5), 0., 1.) * std::min(1., 0.22 / ex + 0.25) * std::min(1., 0.22 / ey + 0.25) * far * here * 0.6;
            if (k > 0) mix(all(x, y), 0.42 * k, 0.5 * k, 0.62 * k, 0, glow);
        }
    }

    // One layer: a plate of glass with its copper. Where the eye looks past an edge it sees the side of the copper
    void sheet(Image& all, const Frame& f, int l, double flat, int from, int to) const {
        const View& v = f.v;
        const double z = height[size_t(l)], here = there[size_t(l)], lean = v.tilt, eye = std::abs(v.e[2] - z);
        const double thick = std::clamp(5 * (2 * v.distance * std::tan(0.25)) / (v.tall / f.fine), 0.035, 0.45) * (1 - flat), near = std::max(0., std::log2(std::max(1., thick / s.fine.step * std::tan(std::min(1.35, lean))))) + 1.5;
        const double glass = std::max(wish.layer >= 0 && l == std::max(wish.layer, wish.to) ? 0.94 : 0.5, flat * (wish.alone ? 1 : 0.8)), plate = wish.apart ? 0.42 : l == (v.e[2] > 0 ? many - 1 : 0) ? 0.95 : 0.12;
        const Texture &copper = s.layers[size_t(l)].copper, &now = value[size_t(l)];
        const double k = 1 / s.fine.step, g = 1 / s.grid.step, bx = board.level[0].wide / (high.x - low.x), by = board.level[0].tall / (high.y - low.y);
        // Only the points that it can be seen in
        Vec a{1e9, 1e9}, b{-1e9, -1e9};
        bool behind = false;
        for (Vec c : {low, Vec{high.x, low.y}, high, Vec{low.x, high.y}}) { const View::Spot p = v.spot(c, z); behind |= p.away <= 0.01; a = {std::min(a.x, p.at.x), std::min(a.y, p.at.y)}; b = {std::max(b.x, p.at.x), std::max(b.y, p.at.y)}; }
        const int x0 = behind ? 0 : std::clamp(int(a.x) - 1, 0, all.wide), x1 = behind ? all.wide : std::clamp(int(b.x) + 2, 0, all.wide), y0 = behind ? from : std::max(from, int(a.y) - 1), y1 = behind ? to : std::min(to, int(b.y) + 2);
        constexpr Colour kDead{0.085, 0.095, 0.115};  // copper that nothing was asked about in this state
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            const std::optional<Vec> at = v.on(x + 0.5, y + 0.5, z), right = v.on(x + 1.5, y + 0.5, z), below = v.on(x + 0.5, y + 1.5, z);
            if (!at || !right || !below || at->x < low.x || at->y < low.y || at->x >= high.x || at->y >= high.y) continue;
            const Vec dx = *right - *at, dy = *below - *at, u = (*at - low) * k;
            const double each = std::clamp(std::sqrt(length(dx) * length(dy)) * k, 0.02, 1.);  // points of the grid in one of the picture
            const auto cover = [&](double c) { return std::clamp((c - 0.5) / each + 0.5, 0., 1.); };
            const Texture::Two c = copper.seen(u.x, u.y, dx * k, dy * k);
            const double upper = cover(c[0]), rest = cover(c[1]);
            double side = 0, deep = 0;
            Vec hit = *at;
            if (upper < 0.99 && thick > 0 && copper.smooth(near, u.x, u.y)[0] > 0) for (int i = 1; i <= 14; i++) {
                const double d = thick * i / 14;
                const Vec p = *at + (*at - Vec{v.e[0], v.e[1]}) * (d / eye), q = (p - low) * k;
                const double here_ = cover(copper.seen(q.x, q.y, dx * k, dy * k)[0]);
                if (here_ > side + 0.02) { if (side < 0.5) { hit = p; deep = i / 14.; } side = here_; }
            }
            const double inside = board.seen((at->x - low.x) * bx, (at->y - low.y) * by, {dx.x * bx, dx.y * by}, {dy.x * bx, dy.y * by})[0], base = inside * plate * here, ghost = rest * 0.11 * here;
            double r = 0.030 * base * (1 - ghost) + 0.48 * ghost, gr = 0.042 * base * (1 - ghost) + 0.56 * ghost, bl = 0.058 * base * (1 - ghost) + 0.68 * ghost, o = base * (1 - ghost) + ghost;
            if (upper + side < 0.004) { if (o > 0) mix(all(x, y), r, gr, bl, o * 0.6, over); continue; }
            const auto known = [&](Vec p) {  // where on the scale, and its colour. At the very edge the grid of the values may have nothing: then what is nearest
                const double wx = (p.x - s.grid.left) * g, wy = (p.y - s.grid.top) * g;
                const Texture::Two v0 = now.seen(wx, wy, dx * g, dy * g), v2 = now.smooth(2, wx, wy), v4 = now.smooth(4, wx, wy);
                const double has = v0[1] + 0.03 * v2[1] + 0.001 * v4[1], t = has > 1e-4 ? (v0[0] + 0.03 * v2[0] + 0.001 * v4[0]) / has : 0;
                return std::pair{t, has > 1e-4 ? on(ramp(), t) : kDead};
            };
            const auto [t, col] = known(*at);
            const auto [t_side, col_side] = side > 0 ? known(hit) : std::pair{t, col};  // that may be other copper, across a gap
            // A line of light along its edge, where the edge is turned to the lamp
            const double level = std::log2(std::max(1., each)), e = 1.2;
            const Vec slope{double(copper.smooth(level, u.x + e, u.y)[0] - copper.smooth(level, u.x - e, u.y)[0]), double(copper.smooth(level, u.x, u.y + e)[0] - copper.smooth(level, u.x, u.y - e)[0])};
            const double in = (c[0] - 0.5) / each, rim = upper * (1 - smoothstep(0.6, 2.2, in)) * smoothstep(0.95, 0.35, each), shine = (slope.x + 1.4 * slope.y) / std::hypot(1, 1.4);
            const Colour edge = shine > 0 ? mixed(col, {1, 0.97, 0.92}, 0.5) : Colour{col.r * 0.55, col.g * 0.55, col.b * 0.55}, face = mixed(col, edge, rim * std::min(1., std::abs(shine) * 1.6 + 0.25) * smoothstep(0, 0.06, std::abs(shine)));
            const auto body = [&](double v) { return (glass + (1 - glass) * smoothstep(0.02, 0.38, v)) * here; };
            const double wall_ = side * (1 - upper) * body(t_side), shade = 0.52 + (0.24 - 0.52) * deep, a_ = upper * body(t);
            r = (r * (1 - wall_) + col_side.r * shade * wall_) * (1 - a_) + face.r * a_;
            gr = (gr * (1 - wall_) + col_side.g * shade * wall_) * (1 - a_) + face.g * a_;
            bl = (bl * (1 - wall_) + col_side.b * shade * wall_) * (1 - a_) + face.b * a_;
            o = (o * (1 - wall_) + wall_) * (1 - a_) + a_;
            mix(all(x, y), r, gr, bl, o * 0.6 + std::min(1., a_ + wall_) * 0.4, over);
        }
    }

    // A light that runs along a line: brightest in front, and less and less behind
    static double head(double q) { return std::pow(q, 5) * smoothstep(1, 0.965, q); }
    void stroke(Image& all, const Group& g, const Stroke& t, int from, int to) const {
        const Vec d0 = t.b - t.a;
        const double whole = length(d0), r = std::max(t.wide_a, t.wide_b) / 2 + 1;
        const Vec d = whole > 1e-4 ? d0 * (1 / whole) : Vec{1, 0};
        const Colour bright = wish.volts ? Colour{0.86, 0.97, 1} : Colour{1, 0.93, 0.8}, dim = wish.volts ? Colour{0.03, 0.16, 0.30} : Colour{0.42, 0.13, 0.02};
        const double push = std::cos(t.ahead), swing = 0.32 * std::sin(t.ahead);
        for (int y = std::max(from, int(t.top)); y < std::min(to, int(t.bottom) + 1); y++) {
            // The part of this row that it can be in
            double x0 = std::min(t.a.x, t.b.x) - r, x1 = std::max(t.a.x, t.b.x) + r;
            if (std::abs(d.y) > 0.02) { const double m = t.a.x + (y + 0.5 - t.a.y) / d.y * d.x, w = r / std::abs(d.y); x0 = std::max(x0, m - w); x1 = std::min(x1, m + w); }
            for (int x = std::max(0, int(x0)); x < std::min(all.wide, int(x1) + 1); x++) {
                const Vec v = Vec{x + 0.5, y + 0.5} - t.a;
                const double along = v.x * d.x + v.y * d.y;
                if (along < 0 || along >= whole) continue;
                const double f = along / whole, off = std::abs(v.y * d.x - v.x * d.y), half = (t.wide_a + (t.wide_b - t.wide_a) * f) / 2, body = std::clamp(half + 0.5 - off, 0., 1.);
                if (body <= 0) continue;
                if (!t.moves) { mix(all(x, y), t.tint.r * body * g.there, t.tint.g * body * g.there, t.tint.b * body * g.there, t.alpha * body * g.there, g.blend); continue; }
                const double time = t.time_a + (t.time_b - t.time_a) * f;
                double q = time + t.line - (s.alternating() ? swing : 0), b;
                q -= std::floor(q);
                if (s.alternating()) b = push > 0 ? head(q) * push : -push * head(1 - q); else b = head(q);
                const double thin = std::clamp((0.45 + 0.55 * b) * half + 0.5 - off, 0., 1.), lights = g.steady * body + b * thin * (1 - g.steady * body);
                const Colour lamp = mixed(bright, dim, t.dark_a + (t.dark_b - t.dark_a) * f);
                mix(all(x, y), (t.tint.r * t.alpha * body + lamp.r * lights) * g.there, (t.tint.g * t.alpha * body + lamp.g * lights) * g.there, (t.tint.b * t.alpha * body + lamp.b * lights) * g.there, (g.blend == lit ? lights : t.alpha * body) * g.there, g.blend);
            }
        }
    }

    // The wall of a part: light that gets less the higher it is
    void wall(Image& all, const Frame& f, const Wall& w, double here, int from, int to) const {
        const View& v = f.v;
        const std::array<Vec, 4> c{v.spot(w.a, w.z0).at, v.spot(w.b, w.z0).at, v.spot(w.b, w.z1).at, v.spot(w.a, w.z1).at};
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, turn = 0;
        for (size_t i = 0; i < 4; i++) { const Vec p = c[i], q = c[(i + 1) % 4]; x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); turn += p.x * q.y - q.x * p.y; }
        const Vec n{w.b.y - w.a.y, w.a.x - w.b.x}, e{v.e[0], v.e[1]};
        const double reach = n.x * (w.a.x - e.x) + n.y * (w.a.y - e.y), way = turn < 0 ? -1 : 1;
        for (int y = std::max(from, int(y0) - 1); y < std::min(to, int(y1) + 2); y++) for (int x = std::max(0, int(x0) - 1); x < std::min(all.wide, int(x1) + 2); x++) {
            double in = 1;
            for (size_t i = 0; i < 4; i++) { const Vec p = c[i], q = c[(i + 1) % 4] - p; if (const double l = length(q); l > 1e-6) in = std::min(in, ((y + 0.5 - p.y) * q.x - (x + 0.5 - p.x) * q.y) / l * way + 0.5); }
            if (in <= 0) continue;
            const View::Three d = v.ray(x + 0.5, y + 0.5);
            const double across = n.x * d[0] + n.y * d[1];
            if (std::abs(across) < 1e-12) continue;
            const double up = std::clamp((v.e[2] + d[2] * reach / across - w.z0) / (w.z1 - w.z0), 0., 1.), a = 0.27 * (1 - up), k = a * a * 2 * here * in;
            mix(all(x, y), 0.62 * k, (0.76 + 0.02 * up) * k, (0.95 + 0.05 * up) * k, 0, glow);
        }
    }

    // What is bright shines on what is beside it, never on copper itself: blurred, each time half as large, and back. Then what lies behind it all
    void light(Image& all) const {
        using Soft = Image;
        const int levels = std::clamp(int(std::lround(std::log2(std::min(all.wide, all.tall) / 14.))), 3, 9);
        std::vector<Soft> t;
        const auto at = [](const Soft& i, double x, double y) {  // x, y: 0 to 1
            const double u = std::clamp(x * i.wide - 0.5, 0., i.wide - 1.), v = std::clamp(y * i.tall - 0.5, 0., i.tall - 1.);
            const int a = int(u), b = int(v), c = std::min(a + 1, i.wide - 1), d = std::min(b + 1, i.tall - 1);
            const float f = float(u - a), g = float(v - b);
            const Image::Point &p = i(a, b), &q = i(c, b), &r = i(a, d), &s_ = i(c, d);
            const auto of = [&](float Image::Point::*m) { return (p.*m * (1 - f) + q.*m * f) * (1 - g) + (r.*m * (1 - f) + s_.*m * f) * g; };
            return Image::Point{of(&Image::Point::r), of(&Image::Point::g), of(&Image::Point::b), 0};
        };
        const auto each = [&](Soft& to, const auto& one) { team.split(to.tall, 8, [&](int64_t from, int64_t end) { for (int y = int(from); y < int(end); y++) for (int x = 0; x < to.wide; x++) to(x, y) = one((x + 0.5) / to.wide, (y + 0.5) / to.tall); }); };
        const auto add = [](Image::Point& p, const Image::Point& q, float k) { p.r += q.r * k; p.g += q.g * k; p.b += q.b * k; };
        for (int i = 1; i <= levels; i++) {
            const Soft& from = i == 1 ? all : t.back();
            Soft to(std::max(2, all.wide >> i), std::max(2, all.tall >> i));
            const double ex = 1. / from.wide, ey = 1. / from.tall;
            each(to, [&](double x, double y) {
                Image::Point c;
                if (i > 1) add(c, at(from, x, y), 0.5f);
                for (int k = 0; k < 4; k++) {
                    const double a = (k & 1) * 2 - 1, b = (k >> 1) * 2 - 1;
                    const Image::Point p = i == 1 ? at(from, x + a * ex / 2, y + b * ey / 2) : at(from, x + a * ex, y + b * ey);
                    add(c, p, i == 1 ? 0.25f * float(smoothstep(0.42, 1, std::max({p.r, p.g, p.b}))) : 0.125f);
                }
                return c;
            });
            t.push_back(std::move(to));
        }
        for (size_t i = t.size() - 1; i > 0; i--) {
            const Soft& from = t[i];
            Soft more(t[i - 1].wide, t[i - 1].tall);
            each(more, [&](double x, double y) { Image::Point c; for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) add(c, at(from, x + double(a) / from.wide, y + double(b) / from.tall), float((2 - std::abs(a)) * (2 - std::abs(b))) / 16 * 0.68f); return c; });
            for (size_t p = 0; p < more.at.size(); p++) { Image::Point& q = t[i - 1].at[p]; q = {std::min(1.f, q.r + more.at[p].r), std::min(1.f, q.g + more.at[p].g), std::min(1.f, q.b + more.at[p].b), 0}; }
        }
        team.split(all.tall, 8, [&](int64_t from, int64_t to) {
            for (int y = int(from); y < int(to); y++) for (int x = 0; x < all.wide; x++) {
                Image::Point& p = all(x, y);
                const double u = (x + 0.5) / all.wide, v = (y + 0.5) / all.tall, dx = (u - 0.5) * all.wide / all.tall, dy = v - 0.5;
                const double dark = 1.25 - 0.75 * smoothstep(0.1, 1, std::hypot(dx, dy)), haze = smoothstep(0.9, 0, std::hypot(dx, dy + 0.05)), rest = 1 - p.a;
                const Image::Point l = at(t[0], u, v);
                const float k = float(1 - smoothstep(0.55, 1, p.a));
                p = {float((kGround.r * dark + 0.006 * haze) * rest) + p.r + l.r * k, float((kGround.g * dark + 0.012 * haze) * rest) + p.g + l.g * k, float((kGround.b * dark + 0.022 * haze) * rest) + p.b + l.b * k, 1};
            }
        });
    }
};
