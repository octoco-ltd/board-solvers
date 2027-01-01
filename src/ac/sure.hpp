// sure.hpp: alternating current until it is sure. Starts with large cells, sees where the current changes most from one cell to the next, makes those smaller, and says how far off it can be.
#pragma once
#include "alternating.hpp"
#include <set>

// An area of copper of more than 25 mm2: a plane, or a part of one
inline bool large(const Shape& s) {
    double twice = 0;
    for (size_t i = 0, j = s.at.size() - 1; i < s.at.size(); j = i++) twice += s.at[j].x * s.at[i].y - s.at[i].x * s.at[j].y;
    return s.at.size() > 2 && std::abs(twice) > 50;
}

// How large a cell may be, for each net and layer, on squares of `step` mm. Only ever gets smaller.
class Sizes {
public:
    Sizes(const Board& b, const std::vector<Driven>& nets, double base, double largest) : step(base) {
        Vec high{-1e30, -1e30};
        for (const Copper& c : b.copper) for (Vec v : c.shape.at) { low = {std::min(low.x, v.x - c.shape.r), std::min(low.y, v.y - c.shape.r)}; high = {std::max(high.x, v.x + c.shape.r), std::max(high.y, v.y + c.shape.r)}; }
        for (const Pad& p : b.pads) for (const Shape& s : p.shapes) for (Vec v : s.at) { low = {std::min(low.x, v.x - s.r), std::min(low.y, v.y - s.r)}; high = {std::max(high.x, v.x + s.r), std::max(high.y, v.y + s.r)}; }
        nx = int((high.x - low.x) / step) + 2; ny = int((high.y - low.y) / step) + 2;
        for (const Driven& d : nets) {
            std::vector<float> all(size_t(nx) * ny * b.layers.size(), float(largest));
            const size_t k = of.size();
            of.push_back(std::move(all));
            if (d.pins.empty() || d.net < 0) continue;  // it only answers to the others: large cells, until those ask for smaller ones
            // A net of tracks: all of its current goes through those. In one with large areas it is seen later which of its many small tracks matter
            const bool wide = std::any_of(b.copper.begin(), b.copper.end(), [&](const Copper& c) { return c.net == d.net && large(c.shape); });
            if (!wide) for (const Copper& c : b.copper) if (c.net == d.net && c.shape.at.size() == 2 && c.shape.r > 0) {
                const Vec a = c.shape.at[0], way = c.shape.at[1] - a;
                const int n = 1 + int(length(way) / step);
                for (int i = 0; i <= n; i++) near(k, c.layer, a + way * (double(i) / n), c.shape.r, c.shape.r);
            }
            for (const Terminal& t : d.pins) for (int i : t.pads) for (int l : b.pads[size_t(i)].layers) for (const Shape& s : b.pads[size_t(i)].shapes) {
                Vec from{1e30, 1e30}, to{-1e30, -1e30};
                for (Vec v : s.at) { from = {std::min(from.x, v.x - s.r), std::min(from.y, v.y - s.r)}; to = {std::max(to.x, v.x + s.r), std::max(to.y, v.y + s.r)}; }
                const double small = std::min(to.x - from.x, to.y - from.y) / 2;
                near(k, l, (from + to) * 0.5, std::max(to.x - from.x, to.y - from.y) / 2, std::max(small, 0.05));
            }
        }
    }
    double operator()(int net, int layer, Vec at) const { return of[size_t(net)][place(layer, at)]; }
    void at_most(int net, int layer, Vec from, Vec to, double size) {
        for (int y = row(from.y); y <= row(to.y - 1e-9); y++) for (int x = column(from.x); x <= column(to.x - 1e-9); x++) { float& v = of[size_t(net)][(size_t(layer) * ny + y) * nx + x]; v = std::min(v, float(size)); }
    }
private:
    void near(size_t net, int layer, Vec at, double r, double size) { at_most(int(net), layer, at - Vec{r, r}, at + Vec{r, r}, size); }
    int column(double x) const { return std::clamp(int((x - low.x) / step), 0, nx - 1); }
    int row(double y) const { return std::clamp(int((y - low.y) / step), 0, ny - 1); }
    size_t place(int layer, Vec at) const { return (size_t(layer) * ny + row(at.y)) * nx + column(at.x); }
    double step;
    Vec low{1e30, 1e30};
    int nx = 0, ny = 0;
    std::vector<std::vector<float>> of;
};

struct Asked {
    std::vector<Driven> nets;
    std::vector<Link> parts;
    std::function<std::vector<std::complex<double>>(double hertz)> ohms = [](double) { return std::vector<std::complex<double>>(); };  // of each part
    std::vector<double> hertz;
    std::vector<std::array<size_t, 2>> across;  // pairs of states: what the pins of the one see for the currents of the other is asked as well
    size_t silent = 0;                          // so many of the last states are only there for that. Nobody asks how sure they are of themselves
    size_t pair(size_t s, size_t t) const { for (size_t k = 0; k < across.size(); k++) if (across[k] == std::array{s, t} || across[k] == std::array{t, s}) return k; return size_t(-1); }
    Material material = {};
    Ferrite above = {}, below = {};
};
struct Sure {
    using C = std::complex<double>;
    static constexpr int kMost = 4;           // a block holds at most 2^kMost cells along a side
    struct Off { double ohms, reactance; };   // each ohm[s][s] can be off by so much
    std::unique_ptr<Alternating> solver;      // with the cells of the last round
    std::shared_ptr<Sizes> sizes;             // and what those were asked to be
    double base = 0;
    std::vector<Alternating::Answer> at;      // for each frequency
    std::vector<std::vector<Off>> off;        // and each state
    std::vector<std::vector<double>> off_across;  // and each pair that was asked: how far off ohm[s][t] can be
    int rounds = 0;
};
// `certain`: how far off the volts of a state may be, as a part of what drives it. Tried at the lowest and at the highest frequency, in every state.
// `base`: mm, the size to start with where nothing asks for smaller cells. 0: half a millimetre, or up to 2 on a board so large that the first round would take too long.
inline Sure alternating(const Board& b, const Asked& q, Team& team, double certain = 0.01, double base = 0, const std::function<void(Alternating&, const std::vector<Alternating::Answer>&, double)>& look = {}) {
    Sure s;
    constexpr int kMost = Sure::kMost, kRounds = 9;
    const double budget = 100'000 * std::max(1., 0.01 / certain);  // cells. What is unsure then stays in what it says
    constexpr double kTold = 0.25;  // of what the doubts add up to: on tracks over planes the volts were a third to a tenth of that off
    constexpr double kFirst = 15'000;  // cells
    std::unique_ptr<Alternating> first;
    const auto start = [&](double size) {
        s.base = size;
        s.sizes = std::make_shared<Sizes>(b, q.nets, std::min(size, 0.25), size * (1 << kMost));
        first = std::make_unique<Alternating>(b, q.nets, size, [&](int net, int layer, Vec at) { return (*s.sizes)(net, layer, at); }, team, kMost, q.parts, q.material, q.above, q.below);
    };
    for (double size = base > 0 ? base : 2;; size /= 2) { start(size); if (base > 0 || size <= 0.5 || double(first->cells.size()) > kFirst) break; }
    Sizes& sizes = *s.sizes;
    const auto large_one = [&] { return s.solver->cells.size() > 40'000; };  // there each solve takes long, and may leave a little more over: the ohms are off by the square of that
    std::unique_ptr<Sizes> asked;             // for the next round, kept only if that one stands
    const size_t states = q.nets.at(0).amps.size();
    const auto [least, most] = std::minmax_element(q.hertz.begin(), q.hertz.end());
    std::vector<double> probes{*least};
    if (*most > 1.5 * *least) probes.push_back(*most);
    constexpr double kOhms = 3, kKeep = 2e9;  // bytes
    std::vector<std::vector<Sure::Off>> unsure(probes.size(), std::vector<Sure::Off>(states, {0, 0}));
    // Of what one state sees of another: as a part of its size, or of a thousandth of what both see of themselves, where it is less than that
    const auto size_of = [&](const std::vector<std::complex<double>>& ohm, const std::array<size_t, 2>& x) { return std::max(std::abs(ohm[x[0] * states + x[1]]), 1e-3 * std::sqrt(std::abs(ohm[x[0] * states + x[0]]) * std::abs(ohm[x[1] * states + x[1]]))); };
    constexpr double kAcross = 3;  // it may be off by so many times `certain`: little comes across, and that is dear
    std::vector<std::vector<double>> unsure_across(probes.size(), std::vector<double>(q.across.size(), 0)), change_across(probes.size(), std::vector<double>(q.across.size(), 1));
    std::vector<Alternating::Answer> before, last_ones;  // of the round before this one, and of this one
    std::vector<std::vector<Sure::Off>> change(probes.size(), std::vector<Sure::Off>(states, {1, 1}));  // from round to round, as a part of the ohms and of the reactance
    for (s.rounds = 1;; s.rounds++) {
        auto finer = first ? std::move(first) : std::make_unique<Alternating>(b, q.nets, s.base, [&](int net, int layer, Vec at) { return sizes(net, layer, at); }, team, kMost, q.parts, q.material, q.above, q.below);
        if (s.rounds > 2 && double(finer->cells.size()) > 1.3 * budget) { sizes = *asked; break; }  // it came out larger than it looked
        s.solver = std::move(finer);
        for (auto* all : {&before, &last_ones}) for (auto& a : *all) a.search.reset();
        std::vector<Alternating::Answer> now;
        std::vector<double> doubt(s.solver->cells.size(), 0.0);
        double worst = 0, moved = 0, kept = 0;
        for (size_t p = 0; p < probes.size(); p++) {
            now.push_back(s.solver->at(probes[p], large_one() ? 2e-2 : 1e-2, q.ohms(probes[p]), nullptr, true));
            kept += double(now.back().rounds + int(states)) * double(s.solver->unknown_values()) * 16;
            if (kept > kKeep) for (auto& a : now) a.search.reset();
            std::vector<std::vector<double>> all_mine(states), all_heat(states);
            for (size_t k = 0; k < states; k++) {
                const std::vector<double>& mine = all_mine[k] = s.solver->doubt(now.back(), k, all_heat[k]);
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
                unsure[p][k] = {watts * ohms / z.real(), volts * whole / std::abs(z.imag())};
                worst = std::max({worst, kTold * volts, watts / kOhms});
                if (before.empty()) continue;
                const std::complex<double> was = before[p].ohm[k * states + k];
                change[p][k] = {std::abs(z.real() - was.real()) / std::abs(z.real()), std::abs(z.imag() - was.imag()) / std::abs(z.imag())};
                moved = std::max({moved, std::abs(z - was) / whole, 0.2 * change[p][k].ohms * std::abs(z) / whole});  // the ohms of a loop at high frequency are a small part of what drives it
            }
            // Between two states a cell is wrong by what it is in the one times what it is in the other, each the root of what it is with itself
            for (size_t x = 0; x < q.across.size(); x++) {
                const auto& [one, two] = q.across[x];
                const double size = size_of(now.back().ohm, q.across[x]), aim = kAcross * size;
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
        double all = std::accumulate(doubt.begin(), doubt.end(), 0.0), done = 0;
        const double enough = std::clamp((all - 0.7 * certain) / 0.75, 0.6 * all, 0.9 * all);
        std::vector<int> smaller;
        for (int i : order) {
            if (done >= enough) break;
            const Alternating::Cell& c = s.solver->cells[size_t(i)];
            if (c.side / 2 < Alternating::kSmallest * b.thick[size_t(c.layer)]) { all -= doubt[size_t(i)]; continue; }  // as small as they get
            done += doubt[size_t(i)]; smaller.push_back(i);
        }
        if (smaller.empty()) break;
        // Half the size takes a cell's doubt down to about a 32nd. Those that need it twice or three times get it now
        const double last = doubt[size_t(smaller.back())];
        const auto halvings = [&](int i) { return 1 + std::clamp(std::floor(std::log2(doubt[size_t(i)] / last) / 5), 0., 2.); };
        double next = double(s.solver->cells.size());
        for (int i : smaller) next += std::exp2(2 * halvings(i)) - 1;
        if (next > budget && !before.empty()) break;  // (the second round always comes: without it nothing shows how much the first is off)
        before = std::move(now);
        asked = std::make_unique<Sizes>(sizes);
        for (int i : smaller) {
            const Alternating::Cell& c = s.solver->cells[size_t(i)];
            sizes.at_most(c.net, c.layer, {c.x, c.y}, {c.x + c.side, c.y + c.side}, c.side / std::exp2(halvings(i)));
        }
    }
    for (double f : q.hertz) {
        const auto same = std::find(probes.begin(), probes.end(), f);  // that one was solved already, less exactly
        s.at.push_back(s.solver->at(f, large_one() ? 5e-3 : 3e-3, q.ohms(f), same == probes.end() ? nullptr : &last_ones[size_t(same - probes.begin())]));
        s.off.push_back({}); s.off_across.push_back({});
        const double part = probes.size() < 2 ? 0 : std::log(f / probes[0]) / std::log(probes[1] / probes[0]);
        for (size_t k = 0; k < states; k++) {
            const std::complex<double> z = s.at.back().ohm[k * states + k];
            const auto of = [&](double Sure::Off::* which) {
                const auto at = [&](size_t p) { return change[p][k].*which + unsure[p][k].*which; };
                return probes.size() < 2 ? at(0) : (1 - part) * at(0) + part * at(1);
            };
            // What an edge adds is learnt, and good to 1% or so of a loop's volts, and to 2.5% of its ohms
            s.off.back().push_back({(of(&Sure::Off::ohms) + 0.025) * std::abs(z.real()), (of(&Sure::Off::reactance) + 0.01) * std::abs(z.imag())});
        }
        for (size_t x = 0; x < q.across.size(); x++) {
            const auto at = [&](size_t p) { return change_across[p][x] + unsure_across[p][x]; };
            const std::complex<double> z = s.at.back().ohm[q.across[x][0] * states + q.across[x][1]];
            s.off_across.back().push_back(((probes.size() < 2 ? at(0) : (1 - part) * at(0) + part * at(1)) + 0.01) * size_of(s.at.back().ohm, q.across[x]) + 0.025 * std::abs(z.real()));
        }
    }
    return s;
}
