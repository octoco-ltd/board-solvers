// currents.hpp: how much current every track, via, leg and filled area carries, where it carries the most.
//
// A track: between two places where something touches it, the current is the same all along. So it is the mean over such a free
// stretch, of the stretch where it is the most. A stretch shorter than half its width is no track but a place where tracks meet.
// A via or a leg: from each layer to the next one it joins.
// All other copper of a layer (filled areas, and where tracks meet) counts as one area: the current for each millimetre across, as a mean of all copper
// over a square of 1 mm around the spot of 0.2 mm where that is the most. In a neck narrower than that it is the current over the width. (At an inner
// corner it has no most: the closer one looks, the more.) What lies inside a pad doesn't count: the part's own metal helps there.
#pragma once
#include <functional>
#include <memory>
#include "copper.hpp"
#include "../parts/things.hpp"
#include <numeric>
#include <set>

struct Load {
    Thing what;
    int below = 0;       // of a via or a leg: the lower layer
    Vec at{};            // where
    double amps = 0;     // of an area: for each millimetre across, over 1 mm
    double across = 0;   // mm2 of copper it goes through; of an area for each millimetre across
    double off = 0;      // how far off `amps` can be: as large a part of all current of the net as its volts can be, and what it still moved when
                         // the cells got smaller; for an area also how coarse the cells are there
    bool whole = false;  // all that flows here was counted, and nothing else: not so where a stretch is hardly longer than a cell
};

class Currents {
public:
    Currents(const Board& b, int which, const std::vector<std::vector<double>>& amps) : board(b), net(which), pads(b, which, true), all(b, which), free(stretches(b, which, pads)), near(b.layers.size()), states(amps.size()) {
        for (const std::vector<double>& pins : amps) { in.push_back(0); for (double a : pins) in.back() += std::max(a, 0.0); }
        for (int i = 0; i < int(free.size()); i++) {
            const Stretch& q = free[i];
            const double whole = length(q.b - q.a), reach = q.r + kSquare;
            std::set<std::pair<int, int>> in;
            for (double x = 0;; x += kSquare) {
                const Vec p = q.a + (q.b - q.a) * std::min(1.0, x / whole);
                for (int j = int(std::floor((p.y - reach) / kSquare)); j <= int(std::floor((p.y + reach) / kSquare)); j++) for (int k = int(std::floor((p.x - reach) / kSquare)); k <= int(std::floor((p.x + reach) / kSquare)); k++) in.insert({k, j});
                if (x >= whole) break;
            }
            for (const auto& at : in) near[q.layer][at].push_back(i);
        }
    }

    // After every round, with the copper as it was cut for it. Gives where the cells have to be smaller: how the current divides over things side by side hardly shows
    // in the heat (that is off by the square of it), so nothing else asks for them. Round a via or a leg that carries enough, half as wide as its hole. And on a short
    // piece of track that joins wide copper, or lies in a loop: what it takes there is seen only by cells half as wide as the track. If it is the only way, what it
    // takes makes no difference: then its current doesn't move at all from one round to the next.
    std::vector<Finer> look(const Conductor& c, const NetCopper& copper) {
        std::swap(before, now);
        now = Round();
        gather(c, copper, now);
        rounds++;
        std::vector<Finer> all;
        const auto share = [&](auto&& amps) { double most = 0; for (size_t s = 0; s < states; s++) if (in[s] > 0) most = std::max(most, std::abs(amps(s)) / in[s]); return most; };
        for (const Crossing& q : now.crossings) if (share([&](size_t s) { return q.amps[s]; }) >= kLoaded)
            for (int l : {q.what.layer, q.lower}) for (Vec aside : {Vec{-1, -1}, Vec{1, -1}, Vec{-1, 1}, Vec{1, 1}}) all.push_back({l, q.at + aside * q.r, q.r});  // it can lie on more than one tile
        if (rounds > 1) for (size_t i = 0; i < free.size(); i++) if (now.side[i] > free[i].r && unseen(free[i]) > 0 && share([&](size_t s) { return now.along[s][i]; }) >= kShort && moved(i))
            for (Vec at : {free[i].a, free[i].b}) all.push_back({free[i].layer, at, free[i].r});
        return all;
    }
    static constexpr double kLoaded = 0.01, kShort = 0.002;  // of all current in the net
    // Of what flows in a stretch: how far off that can be when its cells are too large to see what it takes. Next to nothing in a long one.
    static double unseen(const Stretch& q) { const double wide = 2 * q.r / length(q.b - q.a); return wide > 0.5 ? std::min(wide, 1.0) : 0; }
    bool moved(size_t i) const {
        for (size_t s = 0; s < states; s++) if (std::abs(now.along[s][i] - before.along[s][i]) > 1e-4 * std::abs(now.along[s][i]) && std::abs(now.along[s][i]) > 1e-6 * in[s]) return true;
        return false;
    }
    using Mix = std::vector<std::vector<double>>;  // of each state that is asked for: how much of each state that was solved
    std::vector<std::vector<Load>> loads(const Mix& mix, Team& team) const {
        const auto last = figures(now, mix, team), first = rounds > 1 ? figures(before, mix, team) : std::vector<std::map<Thing, Load>>(mix.size());
        std::vector<std::vector<Load>> all(mix.size());
        for (size_t s = 0; s < mix.size(); s++) {
            for (auto [what, l] : last[s]) {
                const auto was = first[s].find(what);
                const bool known = was != first[s].end();
                if (known && (was->second.whole || !l.whole)) l.off += (what.kind == Thing::via || what.kind == Thing::leg ? 1.5 : 1) * std::abs(l.amps - was->second.amps);  // round a hole the last step can leave more than it took away
                else if (!l.whole) l.off += l.amps;  // else the round before had no right figure to compare with
                all[s].push_back(l);
            }
        }
        return all;
    }

private:
    static std::vector<Stretch> stretches(const Board& b, int which, const Places& pads) {
        std::vector<Stretch> all = copper_of(b, which, 1e-3, 0).straight;
        std::erase_if(all, [&](const Stretch& q) { return length(q.b - q.a) < q.r || pads.at(q.layer, (q.a + q.b) * 0.5).first == Thing::pad; });  // the middle of a pad can lie on it
        return all;
    }
    // Rises from 0 at one end of a free stretch to 1 at the other, the most in the middle: near the ends a cell sees what lies beyond as
    // well. With this at the corners of the cells, their own equations give the current through the stretch, just as they keep it.
    static double rise(const Stretch& q, Vec at) {
        const double whole = length(q.b - q.a);
        const Vec d = (q.b - q.a) * (1 / whole), from = at - q.a;
        const double x = std::clamp((from.x * d.x + from.y * d.y) / whole, 0.0, 1.0);
        return x < 0.5 ? 2 * x * x : 1 - 2 * (1 - x) * (1 - x);
    }
    static bool within(const Stretch& q, const Stretch& free) { return free.of == q.of && length(free.a - q.a) + length(free.b - q.b) < length(free.b - free.a); }
    const std::vector<int>& close(int layer, Vec at) const {
        static const std::vector<int> none;
        const auto here = near[layer].find({int(std::floor(at.x / kSquare)), int(std::floor(at.y / kSquare))});
        return here == near[layer].end() ? none : here->second;
    }
    // In the cells current is kept exactly, at every corner. So the current through a stretch is the same for whatever rises from 0 at all that lies
    // before it to 1 at all that lies after it, if every cell in which it rises is counted. A cell that can hold other copper as well, beside the
    // stretch or at its ends (the crotch where a track leaves another), has to be wholly before or after. Take the cells away that hold nothing but the
    // stretch: whatever is still joined to its one end is before it and gets 0, and to the other end 1. If its two ends are still joined then, it is
    // hardly longer than a cell: once more without all cells whose copper lies on it for the most part. What is even then joined to both gets 0 or 1
    // cell by cell, by the half in which all its corners are, or else it is counted. What isn't joined to the stretch where it rises, such as the next
    // leg of a track that goes to and fro, is not.
    struct Cell { int element; bool alone; double away; };  // alone: it holds nothing but the stretch. away: how far its copper is from the stretch
    // The current that every pad with a part on it and every hole lets into the copper, at each corner
    struct Entry { int corner, rim, amps; };
    struct Entries { std::vector<Entry> at; std::vector<double> amps; std::vector<Vec> middle; std::vector<int> cells; };  // at: by corner; middle: of each rim; cells: how many hang on each corner
    // along: for each state the current through each stretch. False if it had to be split cell by cell.
    bool through(const Conductor& c, const std::vector<Cell>& cells, size_t stretch, std::vector<std::vector<double>>& along, const std::vector<Vec>& place, const Entries& enters) const {
        std::vector<std::pair<int, double>> known;  // of each corner that hangs on no other: how far it has risen
        std::vector<std::pair<int, int>> at;        // such a corner, and a cell that hangs on it
        const std::function<void(int, int)> note = [&](int corner, int cell) {
            if (const Conductor::Tie& t = c.between[corner]; t.a >= 0) { note(t.a, cell); note(t.b, cell); } else at.push_back({corner, cell});
        };
        for (size_t k = 0; k < cells.size(); k++) for (int j = 0; j < 4; j++) note(c.elements[cells[k].element].corner[j], int(k));
        std::sort(at.begin(), at.end());
        at.erase(std::unique(at.begin(), at.end()), at.end());
        for (const auto& [corner, cell] : at) if (known.empty() || known.back().first != corner) known.push_back({corner, rise(free[stretch], place[size_t(corner)])});
        const auto up = [&](int corner) -> double& { return std::lower_bound(known.begin(), known.end(), corner, [](const auto& a, int b) { return a.first < b; })->second; };
        std::vector<char> half(cells.size());  // 1: a corner in the first half, 2: in the second
        // What is still joined when the stretch's own cells are taken away, and in which half it was joined to those: 1, 2, or 3 for both. 0: it wasn't
        std::vector<char> own(cells.size()), side(cells.size());
        const auto split = [&](auto&& is_own) {
            std::vector<int> root(cells.size());
            std::iota(root.begin(), root.end(), 0);
            const auto top = [&](int k) { while (root[k] != k) k = root[k] = root[root[k]]; return k; };
            std::vector<char> ends(cells.size(), 0);
            for (size_t k = 0; k < cells.size(); k++) own[k] = is_own(cells[k]);
            double low = 1, high = 0;  // the halves are those of its own cells: with a single row of them both sides can lie past the middle of the stretch
            for (const auto& [corner, cell] : at) if (own[cell]) { low = std::min(low, up(corner)); high = std::max(high, up(corner)); }
            const double middle = high > low ? (low + high) / 2 : 0.5;
            std::fill(half.begin(), half.end(), 0);
            for (const auto& [corner, cell] : at) half[cell] |= up(corner) < middle ? 1 : 2;
            for (int turn : {0, 1}) for (size_t from = 0, to; from < at.size(); from = to) {
                int other = -1;
                bool ours = false;
                for (to = from; to < at.size() && at[to].first == at[from].first; to++) {
                    if (const int k = at[to].second; own[k]) ours = true;
                    else { if (other >= 0 && !turn) root[top(k)] = top(other); other = k; }
                }
                if (turn && ours && other >= 0) ends[top(other)] |= up(at[from].first) < middle ? 1 : 2;
            }
            for (size_t k = 0; k < cells.size(); k++) side[k] = own[k] ? 0 : ends[top(int(k))];
            return std::any_of(own.begin(), own.end(), [](char o) { return o; }) && std::none_of(side.begin(), side.end(), [](char e) { return e == 3; });
        };
        const bool whole = split([](const Cell& q) { return q.alone; }) || split([](const Cell& q) { return q.away == 0; });
        std::vector<std::pair<int, double>> fixed;
        for (const auto& [corner, cell] : at) if (const int by = side[cell] == 3 ? half[cell] : side[cell]; by == 1 || by == 2) fixed.push_back({corner, by - 1});
        for (const auto& [corner, to] : fixed) up(corner) = to;
        // A corner that also carries a cell which isn't among these can't lie in between: that cell isn't added up, so it must be wholly before the stretch or
        // wholly after it. Under one part it is on the side of its pad.
        const auto entered = [&](int corner) { return std::lower_bound(enters.at.begin(), enters.at.end(), corner, [](const auto& a, int b) { return a.corner < b; }); };
        if (!enters.cells.empty()) for (auto& [corner, up] : known) if (up > 0 && up < 1) {
            const auto from = std::lower_bound(at.begin(), at.end(), std::pair(corner, -1)), to = std::lower_bound(from, at.end(), std::pair(corner + 1, -1));
            if (to - from == enters.cells[size_t(corner)]) continue;
            int sides = 0;
            for (auto e = entered(corner); e != enters.at.end() && e->corner == corner; ++e) sides |= after(c, enters, e->rim, free[stretch]) ? 2 : 1;
            up = sides == 1 || sides == 2 ? sides - 1 : std::round(up);
        }
        std::vector<double> least(cells.size(), 1), most(cells.size(), 0);
        for (const auto& [corner, cell] : at) { least[cell] = std::min(least[cell], up(corner)); most[cell] = std::max(most[cell], up(corner)); }
        std::vector<char> counts(cells.size());
        int first = -1;
        for (size_t k = 0; k < cells.size(); k++) if (most[k] > least[k] && (first < 0 || cells[k].away < cells[first].away)) first = int(k);
        if (first < 0) return false;
        for (size_t k = 0; k < cells.size(); k++) counts[k] = most[k] > least[k] && (own[k] || int(k) == first);
        for (bool more = true; more;) {
            more = false;
            for (size_t from = 0, to; from < at.size(); from = to) {
                bool any = false;
                for (to = from; to < at.size() && at[to].first == at[from].first; to++) any = any || counts[at[to].second];
                if (any) for (size_t k = from; k < to; k++) if (const int q = at[k].second; !counts[q] && most[q] > least[q]) counts[q] = more = true;
            }
        }
        const std::function<double(int)> risen = [&](int corner) { const Conductor::Tie& t = c.between[corner]; return t.a < 0 ? up(corner) : (1 - t.part) * risen(t.a) + t.part * risen(t.b); };
        for (size_t k = 0; k < cells.size(); k++) if (counts[k]) {
            const Conductor::Element& e = c.elements[cells[k].element];
            const Conductor::Piece& p = c.pieces[e.piece];
            static constexpr Moments full{1, 0.5, 0.5, 1.0 / 3, 1.0 / 3};
            double m[4][4], u[4];
            for (int a = 0; a < 4; a++) u[a] = risen(e.corner[a]);
            Conductor::stiffness(e.size > 1 ? full : p.m, c.material.copper * board.thick[p.layer], m);
            for (int b = 0; b < 4; b++) {
                double pull = 0;
                for (int a = 0; a < 4; a++) pull += u[a] * (a <= b ? m[a][b] : m[b][a]);
                for (size_t s = 0; s < along.size(); s++) along[s][stretch] -= pull * c.volts[s][e.corner[b]];
            }
        }
        // Where current enters at such a corner it isn't kept. What a pad or a hole at the one end lets in belongs before the stretch, at the other end after it.
        for (const auto& [corner, rise] : known) {
            auto e = entered(corner);
            if (e == enters.at.end() || e->corner != corner) continue;
            bool counted = false;
            for (auto k = std::lower_bound(at.begin(), at.end(), std::pair(corner, -1)); k != at.end() && k->first == corner; ++k) counted = counted || counts[size_t(k->second)];
            if (counted) for (; e != enters.at.end() && e->corner == corner; ++e) {
                const double part = after(c, enters, e->rim, free[stretch]) ? 1 - rise : -rise;
                for (size_t s = 0; s < along.size(); s++) along[s][stretch] -= part * enters.amps[size_t(e->amps) + s];
            }
        }
        return whole;
    }
    Entries entries(const Conductor& c, const std::vector<Vec>& place) const {
        Entries all;
        for (size_t k = 0; k < c.rims.size(); k++) {
            const Conductor::Rim& r = c.rims[k];
            const double tie = r.tie(c.material.copper * board.thick[r.layer]);
            std::map<int, int> mine;
            Vec middle{};
            for (const auto& [i, w] : r.around.share) {
                mine[i] = int(all.amps.size());
                all.at.push_back({i, int(k), int(all.amps.size())});
                all.amps.resize(all.amps.size() + states, 0.0);
                middle = middle + place[size_t(i)] * w;
            }
            all.middle.push_back(middle);
            for (size_t s = 0; s < states; s++) {
                const std::vector<double>& u = c.volts[s];
                double mean = 0;
                for (const auto& [i, w] : r.around.share) mean += w * (u[i] - u[r.hub]);
                for (const auto& [i, w] : r.around.share) all.amps[size_t(mine[i]) + s] -= (tie - r.siemens) * w * mean;
            }
            if (r.siemens > 0) for (const Conductor::Part& p : r.around.parts) {
                std::vector<std::pair<int, double>> made_of;
                double whole = 0;
                for (int j = 0; j < 4; j++) { c.spread(c.pieces[p.piece].corner[j], p.w[j], made_of); whole += p.w[j]; }
                for (size_t s = 0; s < states; s++) {
                    double sum = 0;
                    for (const auto& [i, w] : made_of) sum += w * (c.volts[s][i] - c.volts[s][r.hub]);
                    for (const auto& [i, w] : made_of) all.amps[size_t(mine[i]) + s] -= r.siemens / r.around.all * w * sum / whole;
                }
            }
        }
        std::sort(all.at.begin(), all.at.end(), [](const Entry& a, const Entry& b) { return std::pair(a.corner, a.rim) < std::pair(b.corner, b.rim); });
        return all;
    }
    bool after(const Conductor& c, const Entries& enters, int rim, const Stretch& q) const {  // does it lie at the far end of this stretch?
        const Vec d = (q.b - q.a) * (1 / length(q.b - q.a));
        if (const int pad = c.rims[size_t(rim)].pad; pad >= 0) for (double out : {1e-3, 0.02}) {
            if (pads.at(q.layer, q.a - d * out) == std::pair(Thing::pad, pad)) return false;
            if (pads.at(q.layer, q.b + d * out) == std::pair(Thing::pad, pad)) return true;
        }
        return rise(q, enters.middle[size_t(rim)]) > 0.5;
    }
    struct Spot { double area = 0, coarse = 0; };  // coarse: of the area, what is known only as the mean of a cell larger than a spot
    struct Area {  // spots of 0.2 mm
        int left = 1 << 30, right = -(1 << 30), low = 1 << 30, high = -(1 << 30);
        std::vector<Spot> spots;
        std::vector<char> by_pad;            // of each spot: is there a pad within a cell of it?
        std::vector<std::vector<Vec>> flow;  // of each state, in each spot: amps times mm
        void covers(Vec at, double side) {
            left = std::min(left, int(std::floor(at.x / kSpot))); right = std::max(right, int(std::floor((at.x + side) / kSpot)));
            low = std::min(low, int(std::floor(at.y / kSpot))); high = std::max(high, int(std::floor((at.y + side) / kSpot)));
        }
        size_t at(Vec p) const { return size_t(int(std::floor(p.y / kSpot)) - low) * size_t(right - left + 1) + size_t(int(std::floor(p.x / kSpot)) - left); }
    };
    static constexpr double kSpot = 0.2, kSquare = 1;
    struct Place { int x, y; double area, coarse; };
    struct Crossing { Thing what; int lower; Vec at; double r, across; std::vector<double> amps; };  // of a via or leg, from one layer to the next; down is more than 0
    struct Round {                                // all that flows, in each state that was solved: so it can be added up
        std::vector<std::vector<double>> along;   // the current through each free stretch
        std::vector<char> whole;                  // of each stretch: see Load
        std::vector<double> side;                 // of each stretch: the smallest cell on it
        std::vector<Crossing> crossings;
        std::vector<Area> areas;                  // of each layer
        std::vector<std::vector<Place>> places;   // where there is enough copper to say anything
    };
    // The areas. The sum of all spots left of and below each corner: then any square takes four of them.
    static auto sums(const Area& a, auto&& of) {
        const int wide = a.right - a.left + 1, tall = a.high - a.low + 1;
        const size_t row = size_t(wide + 1);
        std::vector<decltype(of(0))> sum(row * size_t(tall + 1));
        for (int y = 0; y < tall; y++) {
            decltype(of(0)) line{};
            for (int x = 0; x < wide; x++) { line = line + of(size_t(y) * wide + x); sum[size_t(y + 1) * row + x + 1] = sum[size_t(y) * row + x + 1] + line; }
        }
        return sum;
    }
    static auto square(const Area& a, const auto& sum, int x, int y) {  // 5 x 5 spots
        const int wide = a.right - a.left + 1, tall = a.high - a.low + 1;
        const size_t row = size_t(wide + 1), x0 = size_t(std::max(0, x - 2)), x1 = size_t(std::min(wide, x + 3)), y0 = size_t(std::max(0, y - 2)) * row, y1 = size_t(std::min(tall, y + 3)) * row;
        return sum[y1 + x1] - sum[y1 + x0] - sum[y0 + x1] + sum[y0 + x0];
    }
    void gather(const Conductor& c, const NetCopper& copper, Round& to_keep) {
        auto& along = to_keep.along;
        auto& whole = to_keep.whole;
        auto& areas = to_keep.areas;
        along.assign(states, std::vector<double>(free.size(), 0.0));
        whole.assign(free.size(), 0);
        to_keep.side.assign(free.size(), 0.0);
        std::vector<std::vector<Cell>> cells(free.size());
        std::vector<char> by_formula(free.size(), 0);  // a part of it was left out of the cells
        for (const Stretch& q : copper.straight) for (int k : close(q.layer, q.a)) by_formula[k] = by_formula[k] || within(q, free[k]);
        areas.resize(board.layers.size());
        std::vector<Vec> place(c.corners);
        for (const Conductor::Element& e : c.elements) {
            const Conductor::Piece& p = c.pieces[e.piece];
            const double size = c.h / (1 << p.level);
            for (int j = 0; j < 4; j++) place[e.corner[j]] = c.origin + Vec{p.x + (j & 1) * double(e.size), p.y + (j >> 1) * double(e.size)} * size;
            areas[p.layer].covers({c.origin.x + p.x * size, c.origin.y + p.y * size}, e.size * size);
        }
        Entries enters = entries(c, place);
        if (std::any_of(c.rims.begin(), c.rims.end(), [](const Conductor::Rim& r) { return r.pad >= 0; })) {
            enters.cells.assign(size_t(c.corners), 0);
            std::vector<int> on;
            const std::function<void(int)> note = [&](int corner) { if (const Conductor::Tie& t = c.between[corner]; t.a >= 0) { note(t.a); note(t.b); } else on.push_back(corner); };
            for (const Conductor::Element& e : c.elements) {
                on.clear();
                for (int corner : e.corner) note(corner);
                std::sort(on.begin(), on.end());
                on.erase(std::unique(on.begin(), on.end()), on.end());
                for (int corner : on) enters.cells[size_t(corner)]++;
            }
        }
        // of a corner that hangs on the side of a larger cell, what the two ends of that side have: as its volts
        const std::function<double(const Stretch&, int)> up_at = [&](const Stretch& q, int i) {
            const Conductor::Tie& t = c.between[i];
            return t.a < 0 ? rise(q, place[i]) : (1 - t.part) * up_at(q, t.a) + t.part * up_at(q, t.b);
        };
        for (const Stretch& q : copper.straight) for (Vec at : {q.a, q.b}) areas[q.layer].covers(at - Vec{q.r, q.r}, 2 * q.r);
        for (Area& a : areas) if (a.right >= a.left) { a.spots.resize(size_t(a.right - a.left + 1) * size_t(a.high - a.low + 1)); a.flow.assign(states, std::vector<Vec>(a.spots.size())); a.by_pad.assign(a.spots.size(), 0); }
        for (const Pad& pad : board.pads) if (pad.net == net) {
            Vec low{1e30, 1e30}, high{-1e30, -1e30};
            for (const Shape& s : pad.shapes) for (Vec at : s.at) {
                low = {std::min(low.x, at.x - s.r - c.h), std::min(low.y, at.y - s.r - c.h)};
                high = {std::max(high.x, at.x + s.r + c.h), std::max(high.y, at.y + s.r + c.h)};
            }
            const auto spot = [](double x) { return int(std::floor(std::clamp(x, -1e6, 1e6) / kSpot)); };
            for (int l : pad.layers) if (Area& a = areas[l]; !a.spots.empty()) {
                for (int y = std::max(a.low, spot(low.y)); y <= std::min(a.high, spot(high.y)); y++) for (int x = std::max(a.left, spot(low.x)); x <= std::min(a.right, spot(high.x)); x++)
                    a.by_pad[size_t(y - a.low) * size_t(a.right - a.left + 1) + size_t(x - a.left)] = 1;
            }
        }
        // a bit of copper with its middle at (x, y) in this element: the slope there is its mean slope
        const auto put = [&](const Conductor::Element& e, int layer, Vec at, double x, double y, double amount, double area, double side, bool beside = false) {
            Area& to = areas[layer];
            const size_t spot = to.at(at);
            if (!beside && to.by_pad[spot] && pads.at(layer, at).first == Thing::pad) return;
            to.spots[spot].area += area;
            to.spots[spot].coarse += area * side;  // it counts wholly in the spot where its middle is
            const int* n = e.corner;
            for (size_t s = 0; s < states; s++) {
                const double *u = c.volts[s].data(), u0 = u[n[0]], u1 = u[n[1]], u2 = u[n[2]], u3 = u[n[3]];
                Vec& flow = to.flow[s][spot];
                flow.x -= amount * ((u1 - u0) * (1 - y) + (u3 - u2) * y); flow.y -= amount * ((u2 - u0) * (1 - x) + (u3 - u1) * x);
            }
        };
        // Cells with the edge of a pad through them: only the part of their copper beside the pad counts. Of 16 points in the cell, how many are copper, how many of those lie beside the pad, and where
        struct Beside { Vec sum; int copper = 0, count = 0; };
        std::vector<Beside> beside(c.elements.size());
        c.helpers().split(int64_t(c.elements.size()), 1000, [&](int64_t first, int64_t last) { for (int64_t which = first; which < last; which++) {
            const Conductor::Element& e = c.elements[size_t(which)];
            const Conductor::Piece& p = c.pieces[e.piece];
            const double size = c.h / (1 << p.level), side = e.size * size, x = e.size > 1 ? 0.5 : p.m.x / p.m.a, y = e.size > 1 ? 0.5 : p.m.y / p.m.a, area = (e.size > 1 ? 1 : p.m.a) * side * side;
            const Vec low{c.origin.x + p.x * size, c.origin.y + p.y * size};
            if (!areas[p.layer].by_pad[areas[p.layer].at({low.x + x * side, low.y + y * side})]) continue;
            int under = 0;
            for (Vec corner : {low, low + Vec{side, 0}, low + Vec{0, side}, low + Vec{side, side}}) under += pads.at(p.layer, corner).first == Thing::pad;
            if (under == 0 || under == 4) continue;
            Beside& q = beside[size_t(which)];
            for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
                const Vec in{(i + 0.5) / 4, (j + 0.5) / 4}, at = low + in * side;
                if (area < 0.999 * side * side && !all.copper(p.layer, at)) continue;
                q.copper++;
                if (pads.at(p.layer, at).first != Thing::pad) { q.sum = q.sum + in; q.count++; }
            }
        } });
        std::vector<std::vector<int>> of_layer(areas.size());  // no two layers write in the same place
        for (size_t i = 0; i < c.elements.size(); i++) of_layer[c.pieces[c.elements[i].piece].layer].push_back(int(i));
        c.helpers().run(int(areas.size()), [&](int layer) { for (int which : of_layer[layer]) {
            const Conductor::Element& e = c.elements[which];
            const Conductor::Piece& p = c.pieces[e.piece];
            const double sheet = c.material.copper * board.thick[p.layer], size = c.h / (1 << p.level), side = e.size * size;
            const double x = e.size > 1 ? 0.5 : p.m.x / p.m.a, y = e.size > 1 ? 0.5 : p.m.y / p.m.a, area = (e.size > 1 ? 1 : p.m.a) * side * side;
            const int* n = e.corner;
            const Vec low{c.origin.x + p.x * size, c.origin.y + p.y * size}, middle{low.x + x * side, low.y + y * side};
            for (int i : close(p.layer, middle)) if (!by_formula[i]) {
                const Stretch& q = free[i];
                const double whole = length(q.b - q.a), up = up_at(q, n[0]);
                const Vec d = (q.b - q.a) * (1 / whole), from = middle - q.a;
                const double aside = std::abs(from.y * d.x - from.x * d.y), x = from.x * d.x + from.y * d.y, end = std::min(side, 0.3 * whole);
                if (aside > q.r + 1.5 * side) continue;
                // within a cell of an end there can be other copper in it
                if (double& least = to_keep.side[i]; aside <= q.r && (least == 0 || side < least)) least = side;
                if (up != up_at(q, n[1]) || up != up_at(q, n[2]) || up != up_at(q, n[3])) cells[i].push_back({which, aside <= 1.1 * q.r && x >= end && x <= whole - end, std::max(aside - q.r, 0.0) + std::max({0.0, -x, x - whole})});
            }
            if (const int parts = int(std::ceil(side / kSpot - 1e-9)); parts > 1 && area > 0.999 * side * side) {  // over all spots that it covers
                const double part = side / parts;
                for (int j = 0; j < parts; j++) for (int i = 0; i < parts; i++) {
                    const double x = (i + 0.5) / parts, y = (j + 0.5) / parts;
                    put(e, p.layer, {low.x + x * side, low.y + y * side}, x, y, sheet * part * part / side, part * part, part);
                }
                continue;
            }
            if (const auto& [sum, copper, count] = beside[size_t(which)]; copper) {
                const Vec in = sum * (1.0 / std::max(count, 1));  // the slope is even in both directions: all of them together are as many times the one in their middle
                if (count) put(e, p.layer, low + in * side, in.x, in.y, sheet * area / side * count / copper, area * count / copper, side / 4, true);
                continue;
            }
            put(e, p.layer, middle, x, y, sheet * area / side, area, side);
        } });
        c.helpers().split(int64_t(free.size()), 16, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) whole[i] = by_formula[i] || through(c, cells[i], size_t(i), along, place, enters); });
        const size_t straight = c.joints.size() - copper.straight.size();
        for (size_t i = 0; i < c.joints.size(); i++) {
            const Conductor::Joint& j = c.joints[i];
            const auto flows = [&](size_t s) { return j.siemens * (c.volts[s][c.rims[j.a].hub] - c.volts[s][c.rims[j.b].hub]); };
            if (i >= straight) {
                const Stretch& q = copper.straight[i - straight];
                for (int k : close(q.layer, q.a)) if (within(q, free[k])) {
                    for (size_t s = 0; s < states; s++) along[s][k] = flows(s);  // all of it goes through here
                    // and for the areas that it leads to: its ends, over a square of 1 mm
                    const Vec d = (q.b - q.a) * (1 / length(q.b - q.a)), over{-d.y, d.x};
                    const double step = 0.05, reach = std::min(length(q.b - q.a), 1.5);
                    const int wide = std::max(1, int(std::ceil(2 * q.r / step)));
                    const double bit = step * 2 * q.r / wide;
                    for (int end : {0, 1}) for (double x = step / 2; x < (length(q.b - q.a) > 3 ? reach : end ? 0 : length(q.b - q.a)); x += step) for (int y = 0; y < wide; y++) {
                        const Vec at = (end ? q.b - d * x : q.a + d * x) + over * (((y + 0.5) / wide * 2 - 1) * q.r);
                        Area& to = areas[q.layer];
                        const size_t spot = to.at(at);
                        to.spots[spot].area += bit;
                        for (size_t s = 0; s < states; s++) to.flow[s][spot] = to.flow[s][spot] + d * (flows(s) / (2 * q.r) * bit);
                    }
                }
                continue;
            }
            const int upper = std::min(c.rims[j.a].layer, c.rims[j.b].layer), lower = std::max(c.rims[j.a].layer, c.rims[j.b].layer);
            const Thing what{j.via >= 0 ? Thing::via : Thing::leg, j.via >= 0 ? j.via : j.pad, upper};
            double high = 0;
            for (int l = upper; l < lower; l++) high += board.gap[l];
            Crossing q{what, lower, j.via >= 0 ? board.vias[j.via].at : board.pads[j.pad].hole.at[0], j.via >= 0 ? board.vias[j.via].r : board.pads[j.pad].hole.r, j.siemens * high / c.material.copper, {}};
            for (size_t s = 0; s < states; s++) q.amps.push_back(c.rims[j.a].layer == upper ? flows(s) : -flows(s));
            to_keep.crossings.push_back(std::move(q));
        }
        auto& places = to_keep.places;
        places.resize(areas.size());
        c.helpers().run(int(areas.size()), [&](int layer) {
            const Area& a = areas[layer];
            if (a.right < a.left) return;
            const auto area = sums(a, [&](size_t i) { return a.spots[i].area; }), coarse = sums(a, [&](size_t i) { return a.spots[i].coarse; });
            for (int y = 0; y <= a.high - a.low; y++) for (int x = 0; x <= a.right - a.left; x++)
                if (const double here = square(a, area, x, y); here >= kSpot * kSpot) places[layer].push_back({x, y, here, square(a, coarse, x, y)});
        });
    }
    // What each thing carries, with the solved states added up as `mix` says.
    std::vector<std::map<Thing, Load>> figures(const Round& r, const Mix& mix, Team& team) const {
        std::vector<std::map<Thing, Load>> all(mix.size());
        const auto sum_of = [&](size_t f, auto&& of) { decltype(of(size_t(0))) sum{}; for (size_t s = 0; s < states; s++) if (mix[f][s] != 0) sum = sum + of(s) * mix[f][s]; return sum; };
        for (size_t f = 0; f < mix.size(); f++) {
            for (const Crossing& q : r.crossings) all[f][q.what] = {q.what, q.lower, q.at, std::abs(sum_of(f, [&](size_t s) { return q.amps[s]; })), q.across, 0, true};
            for (size_t i = 0; i < free.size(); i++) {
                const Stretch& q = free[i];
                const Thing what{Thing::track, q.of, q.layer};
                Load& l = all[f][what];
                if (const double amps = std::abs(sum_of(f, [&](size_t s) { return r.along[s][i]; })); amps >= l.amps) l = {what, 0, (q.a + q.b) * 0.5, amps, 2 * q.r * board.thick[q.layer], &r == &now && r.side[i] > q.r && rounds > 1 && moved(i) ? unseen(q) * amps : 0, bool(r.whole[i])};
            }
        }
        std::vector<Load> most(r.areas.size() * mix.size());
        team.run(int(most.size()), [&](int job) {
            const int layer = job / int(mix.size());
            const Area& a = r.areas[layer];
            if (r.places[layer].empty()) return;
            const auto flow = sums(a, [&](size_t i) { return sum_of(size_t(job) % mix.size(), [&](size_t s) { return a.flow[s][i]; }); });
            Load& l = most[job] = {{Thing::area, -1, layer}, 0, {}, 0, board.thick[layer]};
            for (const Place& q : r.places[layer]) {
                const Vec all = square(a, flow, q.x, q.y), at = Vec{a.left + q.x + 0.5, a.low + q.y + 0.5} * kSpot;
                const double least = l.amps * q.area;
                if (all.x * all.x + all.y * all.y <= least * least || !meets(layer, at)) continue;
                l.amps = length(all) / q.area; l.at = at;
                l.off = l.amps * (0.03 + 0.5 * q.coarse / q.area);  // half a cell of the 1 mm
            }
        });
        for (size_t i = 0; i < most.size(); i++) if (most[i].amps > 0) all[i % mix.size()][most[i].what] = most[i];
        return all;
    }
    // Is there copper in this spot that isn't a free stretch? By the board itself, so that it doesn't change with the cells.
    bool meets(int layer, Vec at) const {
        for (int i : {0, -1, 1}) for (int j : {0, -1, 1}) {
            const Vec p = at + Vec{i * 0.35, j * 0.35} * kSpot;
            if (!all.copper(layer, p) || pads.copper(layer, p)) continue;
            bool on = false;
            for (int k : close(layer, p)) {
                const Stretch& q = free[k];
                const double whole = length(q.b - q.a);
                const Vec d = (q.b - q.a) * (1 / whole), from = p - q.a;
                const double x = from.x * d.x + from.y * d.y;
                on = on || (x >= 0 && x <= whole && std::abs(from.y * d.x - from.x * d.y) <= q.r);
            }
            if (!on) return true;
        }
        return false;
    }
    const Board& board;
    int net;
    Places pads, all;
    const std::vector<Stretch> free;  // where nothing touches a track
    std::vector<std::map<std::pair<int, int>, std::vector<int>>> near;  // which of them come near each square of a layer
    const size_t states;
    std::vector<double> in;  // all current of the net, in each state
    Round now, before;
    int rounds = 0;
};

struct Carried : Answer {
    std::vector<std::vector<Load>> loads;   // of each state that was judged, the most amps for each mm2 first
    std::shared_ptr<const Currents> raw{};  // if `judged` was given: what mixed() needs. It isn't remembered
};
inline std::vector<std::vector<Load>> listed(const Currents& currents, const Currents::Mix& mix, const std::vector<std::vector<double>>& amps, const std::vector<double>& off, int threads) {
    Team team(threads);
    std::vector<std::vector<Load>> all = currents.loads(mix, team);
    for (size_t s = 0; s < mix.size(); s++) {
        double in = 0;
        for (double a : amps[s]) in += std::max(a, 0.0);
        for (Load& l : all[s]) {
            if (l.amps < 1e-9 * in) l.amps = 0;  // nothing flows there: that is only the last digits of a double
            // What the volts can be off has in it how much they still moved. But things side by side, such as vias, share the current by tiny
            // differences between those volts: there both count. (With only the larger one, 3 of the 8,525 vias of openesc were further off.)
            l.off = l.what.kind == Thing::track ? std::max(l.off, off[s] * in) : l.off + off[s] * in;
        }
        std::stable_sort(all[s].begin(), all[s].end(), [](const Load& x, const Load& y) { return x.amps * y.across > y.amps * x.across; });
    }
    return all;
}
inline Carried carried(const Board& b, int net, const std::vector<Terminal>& pins, const std::vector<std::vector<double>>& amps, double cell = 0, double certain = 0.005, int threads = 1, size_t judged = 0) {
    const bool keep = judged > 0;           // then the states after those only ride along: see answer()
    if (!judged) judged = amps.size();
    const auto currents = std::make_shared<Currents>(b, net, amps);
    Carried all{answer(b, net, pins, amps, cell, certain, threads, true, nullptr, [&](const Conductor& c, const NetCopper& copper) { return currents->look(c, copper); }, judged), {}, {}};
    Currents::Mix mix(judged, std::vector<double>(amps.size(), 0.0));
    for (size_t s = 0; s < judged; s++) mix[s][s] = 1;
    all.loads = listed(*currents, mix, amps, all.off, threads);
    all.loads.resize(amps.size());
    if (keep) all.raw = currents;
    return all;
}
// The states added up as `mix` says, which gives `amps` at the pins: the same as if those were solved with the same cells.
inline Carried mixed(const Carried& was, const Currents::Mix& mix, const std::vector<std::vector<double>>& amps, int threads) {
    Carried all;
    static_cast<Answer&>(all) = was;
    all.states.clear(); all.off.clear(); all.change.clear(); all.earlier.clear(); all.cells = 0;
    for (size_t f = 0; f < mix.size(); f++) {
        State sum{std::vector<double>(amps[f].size(), 0.0), 0};
        for (size_t s = 0; s < mix[f].size(); s++) if (mix[f][s] != 0) for (size_t p = 0; p < sum.volts.size(); p++) sum.volts[p] += mix[f][s] * was.states[s].volts[p];
        for (size_t p = 0; p < sum.volts.size(); p++) sum.heat += amps[f][p] * sum.volts[p];
        double off = 0;
        const double spread = Conductor::spread_of(sum);
        if (spread > 0) for (size_t s = 0; s < mix[f].size(); s++) if (mix[f][s] != 0) off += std::abs(mix[f][s]) * Conductor::spread_of(was.states[s]) * was.off[s] / spread;
        all.states.push_back(std::move(sum)); all.off.push_back(off);
    }
    all.loads = listed(*was.raw, mix, amps, all.off, threads);
    return all;
}

// `loads`: also what every track and via carries. The same as carried() or answer(), but one that was given before for exactly this copper, these pins and these currents comes from the memory.
// The number of threads isn't a part of that: it can only change the last digits.
inline Carried remembered(Memory& memory, const Board& b, int net, const std::vector<Terminal>& pins, const std::vector<std::vector<double>>& amps, double cell = 0, double certain = 0.005, int threads = 1, bool loads = true, size_t judged = 0, const std::function<Carried()>& other = {}) {  // other: how else to get it
    const auto work = [&] {
        if (other) return other();
        if (loads) return carried(b, net, pins, amps, cell, certain, threads, judged);
        return Carried{answer(b, net, pins, amps, cell, certain, threads, true, nullptr, {}, judged), std::vector<std::vector<Load>>(amps.size()), {}};
    };
    if (!memory) return work();
    Fingerprint f;
    const auto shape = [&](const Shape& s) { f.add(s.r); f.add(int(s.at.size())); for (Vec v : s.at) { f.add(v.x); f.add(v.y); } };
    f.add(cell); f.add(certain); f.add(int(loads) + 2 * int(bool(other))); f.add(int(judged)); f.add(int(b.layers.size()));
    for (double t : b.thick) f.add(t);
    for (double g : b.gap) f.add(g);
    f.add(b.plating); f.add(b.solder); f.add(b.legs);
    const NetCopper all = copper_of(b, net);
    f.add(int(all.copper.size()));
    for (const Copper& c : all.copper) { f.add(c.layer); shape(c.shape); }
    f.add(int(all.vias.size()));
    for (int i : all.vias) { const Via& v = b.vias[i]; f.add(v.from); f.add(v.to); f.add(v.at.x); f.add(v.at.y); f.add(v.r); }
    f.add(int(all.bare_holes.size()));
    for (const Shape* q : all.bare_holes) shape(*q);
    f.add(int(all.pads.size()));
    for (int i : all.pads) {
        const Pad& p = b.pads[i];
        f.add(std::string_view(p.name)); f.add(int(p.back)); f.add(int(p.plated)); f.add(int(p.layers.size()));
        for (int l : p.layers) f.add(l);
        f.add(int(p.shapes.size()));
        for (const Shape& q : p.shapes) shape(q);
        if (p.plated) shape(p.hole);
    }
    f.add(int(pins.size()));
    for (const Terminal& t : pins) {  // its pads by their place among the net's own: another part on the board can shift all numbers
        f.add(std::string_view(t.name)); f.add(int(t.pads.size()));
        for (int p : t.pads) f.add(int(std::lower_bound(all.pads.begin(), all.pads.end(), p) - all.pads.begin()));
    }
    f.add(int(amps.size()));
    for (const auto& state : amps) for (double v : state) f.add(v);
    const Key key = f.key();
    // where in the net a track, via or pad is: its number on the board shifts when something else changes
    std::vector<int> tracks;
    for (int i = 0; i < int(b.copper.size()); i++) if (b.copper[i].net == net) tracks.push_back(i);
    const auto own = [&](Thing::Kind kind) -> const std::vector<int>* { return kind == Thing::track ? &tracks : kind == Thing::via ? &all.vias : kind == Thing::area ? nullptr : &all.pads; };
    const size_t n = pins.size();
    if (const std::vector<double>* was = memory.find(key); was && was->size() >= 4 + amps.size() * (2 + 3 * n) + n) {
        Carried a;
        const double* v = was->data();
        a.rounds = int(v[0]); a.mismatch = v[1]; a.was_cells = int(v[2]);
        const int alone = int(v[3]);
        v += 4;
        for (size_t s = 0; s < amps.size(); s++, v += 2 + 3 * n) { a.states.push_back({std::vector<double>(v + 2, v + 2 + n), v[0]}); a.off.push_back(v[1]); a.change.emplace_back(v + 2 + n, v + 2 + 2 * n); a.earlier.emplace_back(v + 2 + 2 * n, v + 2 + 3 * n); }
        for (size_t t = 0; t < n; t++) a.first.push_back(int(v[t]));
        for (int k = 0; k < alone; k++) a.alone.push_back(pins[size_t(v[n + k])].name);
        v += n + alone;
        for (size_t s = 0; s < amps.size(); s++) {
            a.loads.emplace_back(size_t(*v++));
            for (Load& l : a.loads.back()) {
                l.what = {Thing::Kind(int(v[0])), int(v[1]), int(v[2])};
                if (const std::vector<int>* of = own(l.what.kind)) l.what.index = (*of)[size_t(v[1])];
                l.below = int(v[3]); l.at = {v[4], v[5]}; l.amps = v[6]; l.across = v[7]; l.off = v[8];
                v += 9;
            }
        }
        return a;
    }
    const Carried a = work();
    std::vector<double> v{double(a.rounds), a.mismatch, double(a.cells), double(a.alone.size())};
    for (size_t s = 0; s < amps.size(); s++) { v.push_back(a.states[s].heat); v.push_back(a.off[s]); v.insert(v.end(), a.states[s].volts.begin(), a.states[s].volts.end()); for (const auto* of : {&a.change, &a.earlier}) for (size_t p = 0; p < n; p++) v.push_back(s < of->size() ? (*of)[s][p] : 0); }
    for (int t : a.first) v.push_back(t);
    for (const std::string& name : a.alone) v.push_back(double(std::find_if(pins.begin(), pins.end(), [&](const Terminal& t) { return t.name == name; }) - pins.begin()));
    for (const auto& all_loads : a.loads) {
        v.push_back(double(all_loads.size()));
        for (const Load& l : all_loads) {
            const std::vector<int>* of = own(l.what.kind);
            const double index = of ? double(std::lower_bound(of->begin(), of->end(), l.what.index) - of->begin()) : l.what.index;
            v.insert(v.end(), {double(l.what.kind), index, double(l.what.layer), double(l.below), l.at.x, l.at.y, l.amps, l.across, l.off});
        }
    }
    memory.put(key, std::move(v));
    return a;
}
