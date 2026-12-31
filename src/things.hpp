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
        for (int i = 0; i < int(b.pads.size()); i++) if (b.pads[i].net == net) for (int l : b.pads[i].layers) for (const Shape& s : b.pads[i].shapes) {
            if (s.at.size() == 2) add(l, {s.at[0], s.at[1], s.r, i, Thing::pad});
            else for (size_t k = 0; k < s.at.size(); k++) add(l, {s.at[k], s.at[(k + 1) % s.at.size()], 0, i, Thing::pad});
        }
        for (Layer& l : layers) {
            if (l.sides.empty()) continue;
            l.rows.resize(size_t(std::clamp((l.high - l.low) / 0.5, 1.0, 4000.0)));
            l.tall = (l.high - l.low) / double(l.rows.size()) + 1e-9;
            for (size_t i = 0; i < l.sides.size(); i++) {
                const Side& q = l.sides[i];
                for (int k = int((std::min(q.a.y, q.b.y) - q.r - l.low) / l.tall), e = int((std::max(q.a.y, q.b.y) + q.r - l.low) / l.tall); k <= e; k++) l.rows[k].push_back(int(i));
            }
        }
    }
    // A pad first: nobody makes it larger. Then a filled area: a track inside one makes no difference. Then the ring of a via.
    std::pair<Thing::Kind, int> at(int layer, Vec p) const {
        const Layer& l = layers[layer];
        if (l.rows.empty()) return {Thing::area, -1};
        inside.clear();
        double best[2] = {1e30, 1e30}, by_pad = 1.5;
        int near[2] = {-1, -1}, on_pad = -1, near_pad = -1, in_area = -1;
        for (int i : l.rows[size_t(std::clamp(int((p.y - l.low) / l.tall), 0, int(l.rows.size()) - 1))]) {
            const Side& q = l.sides[i];
            if (q.r > 0) {
                const Vec d = q.b - q.a, v = p - q.a;
                const double whole = d.x * d.x + d.y * d.y, t = whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0, away = length(v - d * t) / q.r;
                if (q.kind == Thing::pad) { if (away <= 1) on_pad = q.of; if (away <= by_pad) { by_pad = away; near_pad = q.of; } }
                else if (const int k = q.kind == Thing::via; away < best[k]) { best[k] = away; near[k] = q.of; }
            } else if ((q.a.y > p.y) != (q.b.y > p.y) && p.x < (q.b.x - q.a.x) * (p.y - q.a.y) / (q.b.y - q.a.y) + q.a.x) {
                const std::pair<int, int> which{q.kind, q.of};
                const auto f = std::find(inside.begin(), inside.end(), which);
                if (f == inside.end()) inside.push_back(which); else { *f = inside.back(); inside.pop_back(); }
            }
        }
        for (const auto& [kind, of] : inside) (kind == Thing::pad ? on_pad : in_area) = of;
        if (on_pad >= 0) return {Thing::pad, on_pad};
        if (in_area >= 0) return {Thing::area, in_area};
        if (best[1] <= 1) return {Thing::via, near[1]};
        if (nearby && near_pad >= 0 && by_pad < best[0]) return {Thing::pad, near_pad};  // the middle of a cell at the edge can lie just outside
        if (near[0] >= 0 && best[0] <= 1.5) return {Thing::track, near[0]};
        return {Thing::area, -1};
    }

    bool copper(int layer, Vec p) const {  // is there any?
        const Layer& l = layers[layer];
        if (l.rows.empty() || p.y < l.low || p.y > l.high) return false;
        inside.clear();
        for (int i : l.rows[size_t(std::clamp(int((p.y - l.low) / l.tall), 0, int(l.rows.size()) - 1))]) {
            const Side& q = l.sides[i];
            if (q.r > 0) {
                const Vec d = q.b - q.a, v = p - q.a;
                const double whole = d.x * d.x + d.y * d.y, t = whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0;
                if (length(v - d * t) <= q.r) return true;
            } else if ((q.a.y > p.y) != (q.b.y > p.y) && p.x < (q.b.x - q.a.x) * (p.y - q.a.y) / (q.b.y - q.a.y) + q.a.x) {
                const std::pair<int, int> which{q.kind, q.of};
                const auto f = std::find(inside.begin(), inside.end(), which);
                if (f == inside.end()) inside.push_back(which); else { *f = inside.back(); inside.pop_back(); }
            }
        }
        return !inside.empty();
    }

private:
    struct Side { Vec a, b; double r; int of; Thing::Kind kind; };
    struct Layer { std::vector<Side> sides; std::vector<std::vector<int>> rows; double low = 1e30, high = -1e30, tall = 1; };
    void add(int l, Side q) {
        layers[l].low = std::min({layers[l].low, q.a.y - q.r, q.b.y - q.r}); layers[l].high = std::max({layers[l].high, q.a.y + q.r, q.b.y + q.r});
        layers[l].sides.push_back(q);
    }
    const int net;
    const bool nearby;
    std::vector<Layer> layers;
    static inline thread_local std::vector<std::pair<int, int>> inside;  // of one question; each thread has its own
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
