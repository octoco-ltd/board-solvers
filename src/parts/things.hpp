// things.hpp: which thing on the board a piece of copper belongs to: a track, a via, a pad, a leg or a filled area.
// Knows no physics. For whoever has to say where something is, and not only how much.
#pragma once
#include "board.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <numeric>
#include <tuple>
#include <vector>

struct Thing {
    enum Kind { track, via, leg, pad, area };
    Kind kind = area;
    int index = -1;  // in the board's copper, vias or pads. Of an area: none
    int layer = 0;   // of a via or a leg: the upper of the two layers that it joins here
    auto operator<=>(const Thing&) const = default;
};

class Places {  // which thing the copper at a point belongs to
public:
    Places(const Board& b, int which, bool only_pads = false) : net(which), nearby(!only_pads), layers(b.layers.size()) {
        std::set<std::tuple<int, double, double, double, double, double>> edges;  // the round edge of a pad is drawn as lines, and those are no tracks
        const auto line = [](int l, const Shape& s) { return std::tuple(l, s.at[0].x, s.at[0].y, s.at[1].x, s.at[1].y, s.r); };
        for (const auto& pad : b.pads) if (pad.net == net) for (int l : pad.layers) for (const Shape& s : pad.shapes) if (s.at.size() == 2) edges.insert(line(l, s));
        for (int i = 0; i < int(b.copper.size()) && !only_pads; i++) {
            const auto& [n, l, s, arc] = b.copper[i];
            if (n != net || (s.at.size() == 2 && edges.contains(line(l, s)))) continue;
            if (s.at.size() == 2) add(l, {s.at[0], s.at[1], s.r, i, length(s.at[1] - s.at[0]) > 1e-6 ? Thing::track : Thing::via});
            else for (size_t k = 0; k < s.at.size(); k++) add(l, {s.at[k], s.at[(k + 1) % s.at.size()], 0, i, Thing::area});
        }
        for (int i = 0; i < int(b.pads.size()); i++) if (b.pads[i].net == net) for (int l : b.pads[i].layers) for (int o = 0; o < int(b.pads[i].shapes.size()); o++) {
            const Shape& s = b.pads[i].shapes[o];
            if (s.at.size() == 2) add(l, {s.at[0], s.at[1], s.r, i, Thing::pad, o});
            else for (size_t k = 0; k < s.at.size(); k++) add(l, {s.at[k], s.at[(k + 1) % s.at.size()], 0, i, Thing::pad, o});
        }
        for (Layer& l : layers) if (!l.sides.empty()) l.lay_out();
    }
    // A pad first: nobody makes it larger. Then a filled area: a track inside one makes no difference. Then the ring of a via.
    std::pair<Thing::Kind, int> at(int layer, Vec p) const {
        const Layer& l = layers[layer];
        if (l.squares.empty()) return {Thing::area, -1};
        double best[2] = {1e30, 1e30}, by_pad = 1.5;
        int near[2] = {-1, -1}, on_pad = -1, near_pad = -1, in_area = -1;
        l.look(p, [&](const Side& q) {
            const double away = distance(q, p) / q.r;
            if (q.kind == Thing::pad) { if (away <= 1) on_pad = q.of; if (away <= by_pad) { by_pad = away; near_pad = q.of; } }
            else if (const int k = q.kind == Thing::via; away < best[k]) { best[k] = away; near[k] = q.of; }
            return false;
        });
        for (const auto& [kind, of, outline] : inside) { int& last = kind == Thing::pad ? on_pad : in_area; last = std::max(last, of); }  // of two that lie on each other the later one
        if (on_pad >= 0) return {Thing::pad, on_pad};
        if (in_area >= 0) return {Thing::area, in_area};
        if (best[1] <= 1) return {Thing::via, near[1]};
        if (nearby && near_pad >= 0 && by_pad < best[0]) return {Thing::pad, near_pad};  // the middle of a cell at the edge can lie just outside
        if (near[0] >= 0 && best[0] <= 1.5) return {Thing::track, near[0]};
        return {Thing::area, -1};
    }

    bool copper(int layer, Vec p) const {  // is there any?
        const Layer& l = layers[layer];
        if (l.squares.empty() || p.x < l.low.x || p.x > l.high.x || p.y < l.low.y || p.y > l.high.y) return false;
        return l.look(p, [&](const Side& q) { return distance(q, p) <= q.r; }) || !inside.empty();
    }

private:
    struct Side { Vec a, b; double r; int of; Thing::Kind kind; int outline = 0; };
    using Which = std::tuple<int, int, int>;  // a kind of thing, which one, and which of its outlines: those of a pad can lie on each other
    static double distance(const Side& q, Vec p) {
        const Vec d = q.b - q.a, v = p - q.a;
        const double whole = d.x * d.x + d.y * d.y, t = whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0;
        return length(v - d * t);
    }
    static void turn(std::vector<Which>& in, const Side& q) {  // across the edge of a thing: in if it was out, out if it was in
        const Which which{q.kind, q.of, q.outline};
        const auto f = std::find(in.begin(), in.end(), which);
        if (f == in.end()) in.push_back(which); else { *f = in.back(); in.pop_back(); }
    }
    // Squares, each with the sides that pass through it and the tracks near it, and with what its middle lies in. From there to any point in the square only those sides can be crossed.
    struct Layer {
        std::vector<Side> sides;
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        double square = 0.5;
        int wide = 0, tall = 0;
        std::vector<int> squares, passes;  // of each square: where its sides begin in `passes`
        std::vector<int> begins;           // the same for what its middle lies in
        std::vector<Which> middles;

        int column(double x) const { return std::clamp(int((x - low.x) / square), 0, wide - 1); }
        int line(double y) const { return std::clamp(int((y - low.y) / square), 0, tall - 1); }
        Vec middle(int x, int y) const { return {low.x + (x + 0.51234567) * square, low.y + (y + 0.48765432) * square}; }  // not quite: boards are drawn in round numbers, and an edge through this point would be on neither side
        void lay_out() {
            const double most = 64 + 4 * double(sides.size());  // squares
            square = std::max(0.5, std::sqrt((high.x - low.x) * (high.y - low.y) / most));
            wide = std::max(1, int((high.x - low.x) / square) + 1); tall = std::max(1, int((high.y - low.y) / square) + 1);
            // A point up to half as wide again as a track still belongs to it, so it counts for squares that far away. (What is a pad's own shape is made of such lines as well.)
            const auto each = [&](const Side& q, auto f) {
                const double r = 1.5 * q.r + 1e-9;
                const int y0 = line(std::min(q.a.y, q.b.y) - r), y1 = line(std::max(q.a.y, q.b.y) + r);
                for (int y = y0; y <= y1; y++) {
                    // the part of the side at these heights
                    double from = std::min(q.a.x, q.b.x), to = std::max(q.a.x, q.b.x);
                    if (const double dy = q.b.y - q.a.y; std::abs(dy) > 1e-12 && y1 > y0) {
                        const double at0 = std::clamp((low.y + y * square - r - 1e-9 - q.a.y) / dy, 0.0, 1.0), at1 = std::clamp((low.y + (y + 1) * square + r + 1e-9 - q.a.y) / dy, 0.0, 1.0);
                        const double x0 = q.a.x + at0 * (q.b.x - q.a.x), x1 = q.a.x + at1 * (q.b.x - q.a.x);
                        from = std::min(x0, x1); to = std::max(x0, x1);
                    }
                    for (int x = column(from - r), e = column(to + r); x <= e; x++) f(size_t(y) * wide + x);
                }
            };
            squares.assign(size_t(wide) * tall + 1, 0);
            for (const Side& q : sides) each(q, [&](size_t k) { squares[k + 1]++; });
            for (size_t k = 0; k + 1 < squares.size(); k++) squares[k + 1] += squares[k];
            passes.resize(size_t(squares.back()));
            std::vector<int> next(squares.begin(), squares.end() - 1);
            for (size_t i = 0; i < sides.size(); i++) each(sides[i], [&](size_t k) { passes[size_t(next[k]++)] = int(i); });
            // along the middle of each line of squares, from the left: which edges are crossed
            std::vector<std::vector<std::pair<double, int>>> met(tall);
            for (size_t i = 0; i < sides.size(); i++) if (const Side& q = sides[i]; !(q.r > 0)) for (int y = line(std::min(q.a.y, q.b.y) - square), e = line(std::max(q.a.y, q.b.y) + square); y <= e; y++)
                if (const double at = middle(0, y).y; (q.a.y > at) != (q.b.y > at)) met[y].push_back({(q.b.x - q.a.x) * (at - q.a.y) / (q.b.y - q.a.y) + q.a.x, int(i)});
            std::vector<Which> in;
            begins.assign(1, 0);
            for (int y = 0; y < tall; y++) {
                std::sort(met[y].begin(), met[y].end());
                in.clear();
                size_t k = 0;
                for (int x = 0; x < wide; x++) {
                    for (const double at = middle(x, y).x; k < met[y].size() && met[y][k].first <= at; k++) turn(in, sides[size_t(met[y][k].second)]);
                    middles.insert(middles.end(), in.begin(), in.end());
                    begins.push_back(int(middles.size()));
                }
            }
        }
        // What the point lies in goes to `inside`; each line with a width near it to `f`, until that says yes
        template <class F> bool look(Vec p, F f) const {
            const int x = column(p.x), y = line(p.y);
            const size_t k = size_t(y) * wide + x;
            const Vec m = middle(x, y);
            inside.assign(middles.begin() + begins[k], middles.begin() + begins[k + 1]);
            for (int i = squares[k]; i < squares[k + 1]; i++) {
                const Side& q = sides[size_t(passes[size_t(i)])];
                if (q.r > 0) { if (f(q)) return true; continue; }
                // from the middle up or down to the height of the point, then level to it
                if ((q.a.x > m.x) != (q.b.x > m.x)) if (const double at = (q.b.y - q.a.y) * (m.x - q.a.x) / (q.b.x - q.a.x) + q.a.y; (at > m.y) != (at > p.y)) turn(inside, q);
                if ((q.a.y > p.y) != (q.b.y > p.y)) if (const double at = (q.b.x - q.a.x) * (p.y - q.a.y) / (q.b.y - q.a.y) + q.a.x; (at > m.x) != (at > p.x)) turn(inside, q);
            }
            return false;
        }
    };
    void add(int i, Side q) {
        Layer& l = layers[i];
        l.low = {std::min({l.low.x, q.a.x - q.r, q.b.x - q.r}), std::min({l.low.y, q.a.y - q.r, q.b.y - q.r})}; l.high = {std::max({l.high.x, q.a.x + q.r, q.b.x + q.r}), std::max({l.high.y, q.a.y + q.r, q.b.y + q.r})};
        l.sides.push_back(q);
    }
    const int net;
    const bool nearby;
    std::vector<Layer> layers;
    static inline thread_local std::vector<Which> inside;  // of one question; each thread has its own
};

// Tracks that follow each other without a branch, a via or a pad are one route. For each piece of the board's copper: the first of its route.
inline std::vector<int> routes_of(const Board& b, int net) {
    std::vector<int> up(b.copper.size());
    std::iota(up.begin(), up.end(), 0);
    const auto root = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    std::map<std::tuple<int, int64_t, int64_t>, std::vector<int>> ends;
    const auto place = [](int l, Vec p) { return std::tuple(l, std::llround(p.x * 1e3), std::llround(p.y * 1e3)); };
    // the round edge of a pad is drawn as lines: those have ends as well, but on the pad
    for (int i = 0; i < int(b.copper.size()); i++) if (const Shape& s = b.copper[i].shape; b.copper[i].net == net && s.at.size() == 2) for (Vec p : s.at) ends[place(b.copper[i].layer, p)].push_back(i);
    const auto join = [&](int i, int j) { i = root(i); j = root(j); up[std::max(i, j)] = std::min(i, j); };
    std::map<std::pair<int, int>, int> arcs;  // what is one arc in the file stays one, also where another track ends on it
    for (int i = 0; i < int(b.copper.size()); i++) if (const Copper& c = b.copper[i]; c.net == net && c.arc >= 0) if (const auto [at, fresh] = arcs.try_emplace({c.arc, c.layer}, i); !fresh) join(at->second, i);
    const Places pads(b, net, true);
    for (const auto& [at, on] : ends) if (on.size() == 2 && on[0] != on[1] && pads.at(std::get<0>(at), {double(std::get<1>(at)) / 1e3, double(std::get<2>(at)) / 1e3}).first != Thing::pad) if (const double r = b.copper[on[0]].shape.r; std::abs(r - b.copper[on[1]].shape.r) < 1e-6) join(on[0], on[1]);
    for (size_t i = 0; i < up.size(); i++) up[i] = root(int(i));
    return up;
}
