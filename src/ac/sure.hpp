// sure.hpp: alternating current until it is sure. Starts with large cells, sees where the current changes most from one cell to the next, makes those smaller, and says how far off it can be.
#pragma once
#include "alternating.hpp"
#include <array>
#include <map>
#include <memory>
#include <set>

// An area of copper of more than 25 mm2: a plane, or a part of one
inline bool large(const Shape& s) {
    double twice = 0;
    for (size_t i = 0, j = s.at.size() - 1; i < s.at.size(); j = i++) twice += s.at[j].x * s.at[i].y - s.at[i].x * s.at[j].y;
    return s.at.size() > 2 && std::abs(twice) > 50;
}

// How large a cell may be, for each net and layer, on squares of `step` mm. Only ever gets smaller. Squares lie in tiles, and only those tiles are there in which something is asked for.
class Sizes {
public:
    Sizes(const Board& b, const std::vector<Driven>& nets, double base, double most, Vec from = {-1e30, -1e30}, Vec to = {1e30, 1e30}) : step(base), largest(most) {
        Vec high{-1e30, -1e30};
        for (const Copper& c : b.copper) for (Vec v : c.shape.at) { low = {std::min(low.x, v.x - c.shape.r), std::min(low.y, v.y - c.shape.r)}; high = {std::max(high.x, v.x + c.shape.r), std::max(high.y, v.y + c.shape.r)}; }
        for (const Pad& p : b.pads) for (const Shape& s : p.shapes) for (Vec v : s.at) { low = {std::min(low.x, v.x - s.r), std::min(low.y, v.y - s.r)}; high = {std::max(high.x, v.x + s.r), std::max(high.y, v.y + s.r)}; }
        if ((high.x - low.x) * (high.y - low.y) > 1e8) throw std::runtime_error("the copper lies up to " + std::to_string(int(length(high - low) / 1000)) + " m apart. Did something stay far beside the board?");
        nx = int((high.x - low.x) / step) + 2; ny = int((high.y - low.y) / step) + 2;
        for (const Driven& d : nets) {
            const size_t k = of.size();
            of.emplace_back(size_t(nx / kTile + 1) * (ny / kTile + 1) * b.layers.size());
            if (d.net < 0) continue;
            // A net of tracks: all of its current goes through those. In one with large areas it is seen later which of its many small tracks matter
            // One that only answers to the others has large cells there too, until those ask for smaller ones
            const bool wide = std::any_of(b.copper.begin(), b.copper.end(), [&](const Copper& c) { return c.net == d.net && large(c.shape); });
            if (!wide) for (const Copper& c : b.copper) if (c.net == d.net && c.shape.at.size() == 2 && c.shape.r > 0) {
                const Vec a = c.shape.at[0], way = c.shape.at[1] - a;
                const int n = 1 + int(length(way) / step);
                // (one that only answers: only where the others are near)
                for (int i = 0; i <= n; i++) if (const Vec v = a + way * (double(i) / n); !d.pins.empty() || (v.x > from.x && v.x < to.x && v.y > from.y && v.y < to.y)) near(k, c.layer, v, c.shape.r, d.pins.empty() ? 1.4 * c.shape.r : c.shape.r);
            }
            // An area as narrow as a track gets cells like one: twice its size over its rim is about how wide it is
            if (!wide) for (const Copper& c : b.copper) if (c.net == d.net && c.shape.at.size() > 2) {
                double rim = 0;
                for (size_t i = 0, j = c.shape.at.size() - 1; i < c.shape.at.size(); j = i++) rim += length(c.shape.at[i] - c.shape.at[j]);
                const double half = std::abs(kicad::area(c.shape.at)) / rim + c.shape.r;
                if (half < largest) for (size_t i = 0, j = c.shape.at.size() - 1; i < c.shape.at.size(); j = i++) {
                    const Vec a = c.shape.at[j], way = c.shape.at[i] - a;
                    const int n = 1 + int(length(way) / std::max(step, half));
                    for (int k2 = 0; k2 <= n; k2++) if (const Vec v = a + way * (double(k2) / n); !d.pins.empty() || (v.x > from.x && v.x < to.x && v.y > from.y && v.y < to.y)) near(k, c.layer, v, half, half);
                }
            }
            for (const Terminal& t : d.pins) for (int i : t.pads) for (int l : b.pads[size_t(i)].layers) for (const Shape& s : b.pads[size_t(i)].shapes) {
                Vec from{1e30, 1e30}, to{-1e30, -1e30};
                for (Vec v : s.at) { from = {std::min(from.x, v.x - s.r), std::min(from.y, v.y - s.r)}; to = {std::max(to.x, v.x + s.r), std::max(to.y, v.y + s.r)}; }
                const double small = std::min(to.x - from.x, to.y - from.y) / 2;
                near(k, l, (from + to) * 0.5, std::max(to.x - from.x, to.y - from.y) / 2, std::max(small, 0.05));
            }
        }
    }
    double operator()(int net, int layer, Vec at) const { const int x = column(at.x), y = row(at.y); const auto& t = of[size_t(net)][tile(layer, x, y)]; return t ? (*t)[size_t(y % kTile) * kTile + x % kTile] : largest; }
    void at_most(int net, int layer, Vec from, Vec to, double size) {
        for (int y = row(from.y); y <= row(to.y - 1e-9); y++) for (int x = column(from.x); x <= column(to.x - 1e-9); x++) {
            auto& t = of[size_t(net)][tile(layer, x, y)];
            if (!t) { t = std::make_shared<Tile>(); t->fill(float(largest)); } else if (t.use_count() > 1) t = std::make_shared<Tile>(*t);  // another one still has it as it was
            float& v = (*t)[size_t(y % kTile) * kTile + x % kTile];
            v = std::min(v, float(size));
        }
    }
private:
    void near(size_t net, int layer, Vec at, double r, double size) { at_most(int(net), layer, at - Vec{r, r}, at + Vec{r, r}, size); }
    int column(double x) const { return std::clamp(int((x - low.x) / step), 0, nx - 1); }
    int row(double y) const { return std::clamp(int((y - low.y) / step), 0, ny - 1); }
    static constexpr int kTile = 64;
    using Tile = std::array<float, kTile * kTile>;
    size_t tile(int layer, int x, int y) const { return (size_t(layer) * (ny / kTile + 1) + y / kTile) * (nx / kTile + 1) + x / kTile; }
    double step, largest;
    Vec low{1e30, 1e30};
    int nx = 0, ny = 0;
    std::vector<std::vector<std::shared_ptr<Tile>>> of;
};

struct Asked {
    std::vector<Driven> nets;
    std::vector<Link> parts;
    std::function<std::vector<std::complex<double>>(double hertz)> ohms = [](double) { return std::vector<std::complex<double>>(); };  // of each part
    std::vector<double> hertz;
    Vec from{-1e30, -1e30}, to{1e30, 1e30};     // where copper that only answers is near enough to be looked at closely
    std::vector<std::array<size_t, 2>> across;  // pairs of states: what the pins of the one see for the currents of the other is asked as well
    size_t silent = 0;                          // so many of the last states are only there for that. Nobody asks how sure they are of themselves
    size_t pair(size_t s, size_t t) const { for (size_t k = 0; k < across.size(); k++) if (across[k] == std::array{s, t} || across[k] == std::array{t, s}) return k; return size_t(-1); }
    Material material = {};
    Ferrite above = {}, below = {};
};
struct Sure {
    using C = std::complex<double>;
    static constexpr int kMost = 4;           // a block holds at most 2^kMost cells along a side
    struct Off { double ohms, reactance; };   // each ohm[s][s] can be off by so much, in ohms
    std::unique_ptr<Alternating> solver;      // with the cells of the last round
    std::shared_ptr<Sizes> sizes;             // and what those were asked to be
    double base = 0;
    std::vector<Alternating::Answer> at;      // for each frequency
    std::vector<std::vector<Off>> off;        // and each state
    std::vector<std::vector<double>> off_across;  // and each pair that was asked: how far off ohm[s][t] can be
    int rounds = 0;
};
// The cells that it begins with. `base`: mm, the size where nothing asks for smaller ones. 0: half a millimetre, or up to 2 on a board so large that the first round would take too long
inline std::unique_ptr<Alternating> first_cells(const Board& b, const Asked& q, Team& team, double base, double& size, std::shared_ptr<Sizes>& sizes) {
    constexpr double kFirst = 15'000;  // cells
    for (size = base > 0 ? base : 2;; size /= 2) {
        sizes = std::make_shared<Sizes>(b, q.nets, std::min(size, 0.25), size * (1 << Sure::kMost), q.from, q.to);
        auto first = std::make_unique<Alternating>(b, q.nets, size, [&](int net, int layer, Vec at) { return (*sizes)(net, layer, at); }, team, Sure::kMost, q.parts, q.material, q.above, q.below);
        if (base > 0 || size <= 0.5 || double(first->cells.size()) > kFirst) return first;
    }
}
// `certain`: how far off the volts of a state may be, as a part of what drives it. Tried at the lowest and at the highest frequency, in every state.
inline Sure alternating(const Board& b, const Asked& q, Team& team, double certain = 0.01, double base = 0, const std::function<void(Alternating&, const std::vector<Alternating::Answer>&, double)>& look = {}) {
    Sure s;
    constexpr int kMost = Sure::kMost, kRounds = 9;
    const double budget = 100'000 * std::max(1., 0.01 / certain);  // cells. What is unsure then stays in what it says
    constexpr double kTold = 0.25;  // of what the doubts add up to: on tracks over planes the volts were a third to a tenth of that off
    // More ohms than this are as good as open for copper. Left as they are, what is rounded in a current that should be nothing would become volts
    constexpr double kOpen = 1e6;
    const auto held = [&](double hertz) { std::vector<std::complex<double>> z = q.ohms(hertz); for (auto& x : z) if (const double size = std::abs(x); size > kOpen) x *= kOpen / size; return z; };
    std::unique_ptr<Alternating> first = first_cells(b, q, team, base, s.base, s.sizes);
    Sizes& sizes = *s.sizes;
    const auto large_one = [&] { return s.solver->cells.size() > 40'000; };  // there each solve takes long, and may leave a little more over: the ohms are off by the square of that
    std::unique_ptr<Sizes> asked;             // for the next round, kept only if that one stands
    const size_t states = q.nets.at(0).amps.size();
    const auto [least, most] = std::minmax_element(q.hertz.begin(), q.hertz.end());
    std::vector<double> probes{*least};
    if (*most > 1.5 * *least) probes.push_back(*most);
    constexpr double kOhms = 3, kKeep = 2e9;  // bytes
    std::vector<std::vector<Sure::Off>> unsure(probes.size(), std::vector<Sure::Off>(states, {0, 0}));
    // Of what one state sees of another: as a part of its size, or of a thousandth of what the copper takes in both, where it is less than that
    const auto size_of = [&](const Alternating::Answer& a, const std::array<size_t, 2>& x) { return std::max(std::abs(a.ohm[x[0] * states + x[1]]), 1e-3 * std::sqrt(std::abs(a.copper[x[0]]) * std::abs(a.copper[x[1]]))); };
    constexpr double kWorth = 1e-3;
    constexpr double kAcross = 3;  // it may be off by so many times `certain`: little comes across, and that is dear
    std::vector<std::vector<double>> unsure_across(probes.size(), std::vector<double>(q.across.size(), 0)), change_across(probes.size(), std::vector<double>(q.across.size(), 1));
    std::vector<Alternating::Answer> before, last_ones;  // of the round before this one, and of this one
    std::vector<std::vector<Sure::Off>> change(probes.size(), std::vector<Sure::Off>(states, {1, 1}));  // from round to round, as a part of the ohms and of the reactance
    std::vector<std::function<void(Sizes&)>> ask;  // which cells have to get smaller in the next round, the worst first
    for (s.rounds = 1;; s.rounds++) {
        auto finer = first ? std::move(first) : std::make_unique<Alternating>(b, q.nets, s.base, [&](int net, int layer, Vec at) { return sizes(net, layer, at); }, team, kMost, q.parts, q.material, q.above, q.below);
        if (s.rounds > 2 && double(finer->cells.size()) > 1.3 * budget) {  // it came out larger than it looked: with fewer of the worst cells, then
            const double had = double(s.solver->cells.size());
            bool fits = false;
            for (size_t many = ask.size() / 3; many > 30 && !fits; many /= 3) {
                sizes = *asked;
                for (size_t i = 0; i < many; i++) ask[i](sizes);
                finer = std::make_unique<Alternating>(b, q.nets, s.base, [&](int net, int layer, Vec at) { return sizes(net, layer, at); }, team, kMost, q.parts, q.material, q.above, q.below);
                fits = double(finer->cells.size()) <= 1.3 * budget;
            }
            if (!fits || double(finer->cells.size()) < 1.2 * had) { sizes = *asked; break; }
        }
        const std::unique_ptr<Alternating> old = std::exchange(s.solver, std::move(finer));
        for (auto* all : {&before, &last_ones}) for (auto& a : *all) a.search.reset();
        std::vector<Alternating::Answer> now;
        std::vector<double> doubt(s.solver->cells.size(), 0.0);
        double worst = 0, moved = 0, kept = 0;
        for (size_t p = 0; p < probes.size(); p++) {
            now.push_back(s.solver->at(probes[p], large_one() ? 2e-2 : 1e-2, held(probes[p]), nullptr, true, false, old ? old.get() : nullptr, old ? &last_ones[p] : p ? &now[0] : nullptr));
            kept += double(now.back().rounds + int(states)) * double(s.solver->unknown_values()) * 16;
            if (kept > kKeep) for (auto& a : now) a.search.reset();
            std::vector<std::vector<double>> all_mine(states), all_heat(states);
            for (size_t k = 0; k < states; k++) {
                double left = 0;
                const std::vector<double>& mine = all_mine[k] = s.solver->doubt(now.back(), k, all_heat[k], left);
                const std::vector<double>& heat = all_heat[k];
                if (k >= states - q.silent) continue;
                const std::complex<double> z = now.back().ohm[k * states + k];
                if (!(std::abs(z) > 0)) continue;  // nothing is driven in this state
                // Where parts resonate, little is left of all the volts that swing in them. Cells follow those, and what that leaves unsure of the little stays in what it says
                const double whole = std::max(std::abs(z), s.solver->in_parts(now.back(), k)), ohms = z.real() * whole / std::abs(z);
                double volts = 0, watts = 0;
                for (size_t i = 0; i < mine.size(); i++) {
                    volts += mine[i] / whole; watts += heat[i] / ohms;
                    doubt[i] = std::max({doubt[i], kTold * mine[i] / whole, heat[i] / ohms / kOhms});  // the ohms may be off by more: at high frequency they are a small part
                }
                // As parts of what the copper takes and stores. Near a resonance a coil and farads cancel, and little is left at the pins: that is off by as many ohms as ever
                const std::complex<double> copper = now.back().copper[k];
                unsure[p][k] = {(watts * ohms + left) / copper.real(), volts * whole / copper.imag()};
                worst = std::max({worst, kTold * volts, watts / kOhms});
                if (before.empty()) continue;
                const std::complex<double> was = before[p].ohm[k * states + k];
                change[p][k] = {std::abs(z.real() - was.real()) / copper.real(), std::abs(z.imag() - was.imag()) / copper.imag()};
                moved = std::max({moved, std::abs(z - was) / whole, 0.2 * std::abs(z.real() - was.real()) / std::abs(z.real()) * std::abs(z) / whole});  // the ohms of a loop at high frequency are a small part of what drives it
            }
            // Between two states a cell is wrong by what it is in the one times what it is in the other, each the root of what it is with itself
            for (size_t x = 0; x < q.across.size(); x++) {
                const auto& [one, two] = q.across[x];
                const double size = size_of(now.back(), q.across[x]), aim = kAcross * size;
                if (!(size > 0)) continue;
                double volts = 0, watts = 0;
                for (size_t i = 0; i < doubt.size(); i++) {
                    const double v = std::sqrt(all_mine[one][i] * all_mine[two][i]), w = std::sqrt(all_heat[one][i] * all_heat[two][i]);
                    volts += v; watts += w;
                    doubt[i] = std::max({doubt[i], kTold * v / aim, w / aim / kOhms});
                }
                unsure_across[p][x] = (volts + watts) / size;
                worst = std::max({worst, kTold * volts / aim, watts / aim / kOhms});
                if (before.empty()) continue;
                const double by = std::abs(now.back().ohm[one * states + two] - before[p].ohm[one * states + two]);
                change_across[p][x] = by / size;
                moved = std::max(moved, by / aim);
            }
        }
        last_ones = now;
        if (look) look(*s.solver, now, worst);
        if ((worst <= certain && !before.empty() && moved <= certain) || s.rounds == kRounds) break;
        // The cells that hold most of it, until what is left would do if each of those got four times better
        std::vector<int> order(doubt.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](int i, int j) { return doubt[size_t(i)] > doubt[size_t(j)]; });
        // Of cells that are as small as they get, nothing can be had any more. Counted in, all others would have to make up for them, and then every cell there is gets smaller for nothing
        const auto smallest = [&](int i) { const Alternating::Cell& c = s.solver->cells[size_t(i)]; return c.side / 2 < Alternating::kSmallest * b.thick[size_t(c.layer)]; };
        double all = 0, stays = 0, done = 0;
        for (int i : order) (smallest(i) ? stays : all) += doubt[size_t(i)];
        if (!before.empty() && moved <= certain && all < certain / 4) break;  // too little for another round
        const double enough = std::clamp((all + stays - 0.7 * certain) / 0.75, 0.6 * all, 0.9 * all);
        std::vector<int> smaller;
        for (int i : order) {
            if (done >= enough) break;
            if (smallest(i)) continue;
            done += doubt[size_t(i)]; smaller.push_back(i);
        }
        if (smaller.empty()) break;
        // Half the size takes a cell's doubt down to about a 32nd. Those that need it twice or three times get it now
        const double last = doubt[size_t(smaller.back())];
        const auto halvings = [&](int i) { return 1 + std::clamp(std::floor(std::log2(doubt[size_t(i)] / last) / 5), 0., 2.); };
        const auto more = [&](int i) { return std::exp2(2 * halvings(i)) - 1; };
        // All edges of the copper in one tile have cells of the same size (cells.hpp). So a size that is new there splits every edge in it: that isn't worth it for a thousandth of the doubt. (Seven more cells to split made 44,000 on a straight track)
        struct Tile { double side = 1e9, doubt = 0; };  // its smallest cells, and what asks for smaller ones still
        const auto tile = [&](const Alternating::Cell& c) { const double wide = Cells::kTile * s.base; return std::array{c.net, c.layer, int(std::floor((c.x - s.solver->cells[0].x) / wide)), int(std::floor((c.y - s.solver->cells[0].y) / wide))}; };
        std::map<std::array<int, 4>, Tile> tiles;
        for (const Alternating::Cell& c : s.solver->cells) { Tile& t = tiles[tile(c)]; t.side = std::min(t.side, c.side); }
        const auto opens = [&](int i) -> Tile* { const Alternating::Cell& c = s.solver->cells[size_t(i)]; Tile& t = tiles.at(tile(c)); return c.side / std::exp2(halvings(i)) < 0.99 * t.side ? &t : nullptr; };
        for (int i : smaller) if (Tile* t = opens(i)) t->doubt += doubt[size_t(i)];
        std::vector<int> worth;
        for (int i : smaller) if (const Tile* t = opens(i); !t || t->doubt > kWorth * all) worth.push_back(i);
        if (!worth.empty()) smaller = std::move(worth);
        double next = double(s.solver->cells.size());
        for (int i : smaller) next += more(i);
        if (next > budget) {
            // Those cells that are worst, as many as there is room for. The second round always comes: without it nothing shows how much the first is off. Later ones only when they can still change something
            const double had = double(s.solver->cells.size());
            size_t k = 0;
            next = had;
            while (k < smaller.size() && ((before.empty() && k < 100) || next + more(smaller[k]) <= budget)) next += more(smaller[k++]);
            if (!before.empty() && next < 1.2 * had) break;
            smaller.resize(k);
        }
        before = std::move(now);
        asked = std::make_unique<Sizes>(sizes);
        ask.clear();
        for (int i : smaller) {
            const Alternating::Cell& c = s.solver->cells[size_t(i)];
            ask.push_back([net = c.net, layer = c.layer, from = Vec{c.x, c.y}, to = Vec{c.x + c.side, c.y + c.side}, size = c.side / std::exp2(halvings(i))](Sizes& z) { z.at_most(net, layer, from, to, size); });
            ask.back()(sizes);
        }
    }
    // Where all cells are as small as they get from the start there is no second round to show by how much the first is off. Then what they may be off counts once more
    if (before.empty()) for (size_t p = 0; p < probes.size(); p++) { change[p] = unsure[p]; change_across[p] = unsure_across[p]; }
    for (double f : q.hertz) {
        const auto same = std::find(probes.begin(), probes.end(), f);  // that one was solved already, less exactly
        const Alternating::Answer* near = nullptr;  // the one at the nearest frequency
        for (const auto* all : {&last_ones, &s.at}) for (const Alternating::Answer& a : *all) if (!near || std::abs(std::log(a.hertz / f)) < std::abs(std::log(near->hertz / f))) near = &a;
        s.at.push_back(s.solver->at(f, large_one() ? 1e-2 : 3e-3, held(f), same == probes.end() ? nullptr : &last_ones[size_t(same - probes.begin())], false, false, nullptr, near));
        // What such a part really has: its volts are the same, and its amps less. Or its current has no other way: then it is the volts that are more
        const std::vector<std::complex<double>> real = q.ohms(f), seen = held(f);
        Alternating::Answer& last = s.at.back();
        int forced = 0;
        for (size_t k = 0; k < real.size(); k++) if (real[k] != seen[k]) {
            std::vector<char> has_to(states, 0);  // in which states
            for (size_t t = 0; t < states; t++) { double most = 0; for (const Driven& d : q.nets) for (double a : d.amps[t]) most = std::max(most, std::abs(a)); has_to[t] = std::abs(last.through[t][k]) > 1e-3 * most; }
            const bool some = std::find(has_to.begin(), has_to.end(), 1) != has_to.end();
            if (some && ++forced > 1) throw std::runtime_error("a current has no other way than through parts of more than a megohm each: how they share it isn't worked out");
            for (size_t t = 0; t < states; t++) for (size_t u = 0; u < states; u++) if (has_to[t] && has_to[u]) last.ohm[t * states + u] += (real[k] - seen[k]) * last.through[t][k] * last.through[u][k];
                else if (has_to[t] != has_to[u]) last.ohm[t * states + u] -= seen[k] * last.through[t][k] * last.through[u][k];  // it is the only way for the one, so none at all runs there in the other: what is left is rounding
            for (size_t t = 0; t < states; t++) if (!has_to[t]) last.through[t][k] = some ? 0. : last.through[t][k] * seen[k] / real[k];
        }
        s.off.push_back({}); s.off_across.push_back({});
        const double part = probes.size() < 2 ? 0 : std::log(f / probes[0]) / std::log(probes[1] / probes[0]);
        for (size_t k = 0; k < states; k++) {
            const std::complex<double> copper = s.at.back().copper[k];
            const auto of = [&](double Sure::Off::* which) {
                const auto at = [&](size_t p) { return change[p][k].*which + unsure[p][k].*which; };
                return probes.size() < 2 ? at(0) : (1 - part) * at(0) + part * at(1);
            };
            // What an edge adds is learnt, and good to 1% or so of a loop's volts, and to 2.5% of its ohms
            const std::complex<double> open = s.at.back().open[k * states + k];
            const double ohms = of(&Sure::Off::ohms) + 0.025, coil = of(&Sure::Off::reactance) + 0.01;
            const auto& leak = s.at.back().leaks[k];
            s.off.back().push_back({ohms * copper.real() + coil * leak.coil + open.real(), coil * copper.imag() + ohms * leak.ohms + open.imag()});
        }
        for (size_t x = 0; x < q.across.size(); x++) {
            const auto at = [&](size_t p) { return change_across[p][x] + unsure_across[p][x]; };
            const std::complex<double> z = s.at.back().ohm[q.across[x][0] * states + q.across[x][1]];
            s.off_across.back().push_back(((probes.size() < 2 ? at(0) : (1 - part) * at(0) + part * at(1)) + 0.01) * size_of(s.at.back(), q.across[x]) + 0.025 * std::abs(z.real()) + std::abs(s.at.back().open[q.across[x][0] * states + q.across[x][1]]));
        }
    }
    return s;
}
