// copper.hpp: direct current in the copper of one net.
//
// Finite elements with four corners to a cell and natural edges, on the cells of cells.hpp. Each integrates over exactly the copper inside it, so a straight track gives the right resistance at
// any angle, even when it is narrower than a cell.
//
//   answer(board, net, pins, currents);   // all of the below, with cells as fine as the answer needs
//
//   Conductor c(board, net, cell, pins);  // cut into cells, find what is joined
//   c.solve(pins, currents, solver);      // amps into the copper at each pin, for each state
//   c.doubt();                            // how much each tile adds to the error
//
// Units: mm in the plane, V, A, siemens.
#pragma once
#include "../parts/cells.hpp"
#include "../parts/remember.hpp"
#include "../parts/sparse.hpp"
#include <numeric>

struct State { std::vector<double> volts; double heat = 0; };  // at each terminal, against the first; watts in all the copper
class Conductor : public Cells {
public:
    using Cells::Cells;

    // amps[s][t]: into the copper at terminal t in state s
    // `tries`: so many currents of our own go through all terminals as well. They show doubt() what matters to a terminal that
    // carries little.
    std::vector<State> solve(const std::vector<Terminal>& terminals, const std::vector<std::vector<double>>& amps, Sparse& solver, int tries = 0) {
        const int asked = int(amps.size()), states = asked + tries;
        // which copper is joined to which, and does every part get back what it gives
        std::vector<int> group(corners);
        std::iota(group.begin(), group.end(), 0);
        const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
        const auto join = [&](int a, int b) { a = root(a); b = root(b); group[std::max(a, b)] = std::min(a, b); };
        std::vector<char> active(corners, 0);
        for (const Element& e : elements) for (int c = 0; c < 4; c++) { active[e.corner[c]] = 1; join(e.corner[0], e.corner[c]); }
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) { active[i] = 0; join(i, between[i].a); }
        for (const Rim& r : rims) { active[r.hub] = 1; for (const auto& [i, w] : r.around.share) join(i, r.hub); }
        for (const Joint& j : joints) join(rims[j.a].hub, rims[j.b].hub);
        // Where the current of each terminal enters. Pads of one pin can lie on copper that nothing joins, such as a leg that
        // was left out of the ground plane. Then it enters where most other pins are.
        std::vector<int> pins_on(corners, 0);
        std::vector<int> parts_of;
        for (const Contact& c : contacts) {
            parts_of.clear();
            for (const auto& [i, w] : c.share) if (std::find(parts_of.begin(), parts_of.end(), root(i)) == parts_of.end()) parts_of.push_back(root(i));
            for (int p : parts_of) pins_on[p]++;
        }
        way.assign(terminals.size(), {});
        std::vector<int> fixed;  // one corner of each part is 0 V
        std::vector<char> used(corners, 0);
        part.assign(terminals.size(), 0);
        alone.clear();
        for (size_t t = 0; t < terminals.size(); t++) {
            const auto& share = contacts[t].share;
            part[t] = root(share[0].first);
            for (const auto& [i, w] : share) if (pins_on[root(i)] > pins_on[part[t]]) part[t] = root(i);
            double all = 0;
            for (const auto& [i, w] : share) if (root(i) == part[t]) { way[t].push_back({i, w}); all += w; }
            for (auto& [i, w] : way[t]) w /= all;
            if (way[t].size() < share.size()) alone.push_back(terminals[t].name);
            // the corner that counts most, so one with copper all round. One at the edge could hang on next to nothing.
            if (!used[part[t]]) {
                used[part[t]] = 1;
                fixed.push_back(std::max_element(way[t].begin(), way[t].end(), [](const auto& x, const auto& y) { return x.second < y.second; })->first);
            }
        }
        for (const auto& now : amps)
            for (int f : fixed) {
                double sum = 0, size = 0;
                std::string names;
                for (size_t t = 0; t < terminals.size(); t++)
                    if (part[t] == root(f)) { sum += now[t]; size += std::abs(now[t]); if (now[t] != 0) names += (names.empty() ? "" : ", ") + terminals[t].name; }
                if (std::abs(sum) > 1e-6 * size + 1e-15 && fixed.size() == 1)
                    throw std::runtime_error("the currents into " + board.nets[net] + " don't add up to zero: " + std::to_string(sum) + " A is left over");
                if (std::abs(sum) > 1e-6 * size + 1e-15) throw std::runtime_error("no copper joins these pins to the rest of " + board.nets[net] + ", yet their currents don't add up to zero: " + names);
            }
        // our own: 1 A into one half of the terminals of each part and out of the other half, drawn by lot
        std::vector<std::vector<double>> loads = amps;
        uint64_t dice = 1;
        for (int k = 0; k < tries; k++) {
            loads.emplace_back(terminals.size(), 0.0);
            for (int f : fixed) {
                std::vector<int> in;
                for (size_t t = 0; t < terminals.size(); t++) if (part[t] == root(f)) in.push_back(int(t));
                for (size_t i = in.size(); i > 1; i--) { dice ^= dice << 13; dice ^= dice >> 7; dice ^= dice << 17; std::swap(in[i - 1], in[dice % i]); }
                for (size_t i = 0; i + 1 < in.size(); i += 2) { loads.back()[in[i]] = 1; loads.back()[in[i + 1]] = -1; }
            }
        }
        // the equations, without the parts where nothing flows and without the fixed corners
        unknown.assign(corners, -1);
        n = 0;
        for (int i = 0; i < corners; i++) if (active[i] && used[root(i)]) unknown[i] = 0;
        for (int f : fixed) unknown[f] = -1;
        for (int i = 0; i < corners; i++) if (unknown[i] == 0) unknown[i] = n++;
        std::vector<char> live(corners);  // on a part where something flows
        for (int i = 0; i < corners; i++) live[i] = used[root(i)];
        const Moments full{1, 0.5, 0.5, 1. / 3, 1. / 3};
        constexpr int kShare = 8000, kHoles = 200;  // pieces of work: always the same, however many threads there are
        const int shares_of_elements = int(elements.size()) / kShare + 1, shares_of_rims = int(rims.size()) / kHoles + 1;
        std::vector<Terms> given(shares_of_elements + shares_of_rims + 1);
        const auto some_elements = [&](int share, Terms& e) {
          e.reserve(11 * (std::min(elements.size(), size_t(share + 1) * kShare) - size_t(share) * kShare));  // 10 for a plain cell, more where corners hang between others
          std::vector<std::pair<int, double>> parts[4];
          double k_[4][4];
          for (size_t at = size_t(share) * kShare, end = std::min(elements.size(), at + kShare); at < end; at++) {
            const Element& q = elements[at];
            const Piece& p = pieces[q.piece];
            if (!live[q.corner[0]]) continue;
            stiffness(q.size > 1 ? full : p.m, material.copper * board.thick[p.layer], k_);
            bool plain = true;
            for (int i = 0; i < 4; i++) plain = plain && between[q.corner[i]].a < 0;
            if (plain) {
                for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) e.add(unknown[q.corner[i]], unknown[q.corner[j]], k_[i][j]);
                continue;
            }
            for (int i = 0; i < 4; i++) { parts[i].clear(); spread(q.corner[i], 1, parts[i]); }
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (const auto& [a, u] : parts[i]) for (const auto& [b, v] : parts[j])
                if (unknown[a] >= unknown[b]) e.add(unknown[a], unknown[b], (i <= j ? k_[i][j] : k_[j][i]) * u * v);
          }
        };
        const auto some_rims = [&](int share, Terms& e) {
          std::vector<std::pair<int, double>> parts[1];
          for (size_t at = size_t(share) * kHoles, end = std::min(rims.size(), at + kHoles); at < end; at++) {
            const Rim& r = rims[at];
            if (!live[r.hub]) continue;
            // Round the rim the copper feels the leg inside: a field across the hole goes through it as through a disc of
            // its conductance. What all of the rim shares goes straight to the hub.
            for (const Part& p : r.around.parts) {
                double all = 0;
                for (double w : p.w) all += w;
                parts[0].clear();
                for (int i = 0; i < 4; i++) spread(pieces[p.piece].corner[i], p.w[i], parts[0]);
                for (const auto& [a, u] : parts[0]) for (const auto& [b, v] : parts[0])
                    if (unknown[a] >= unknown[b]) e.add(unknown[a], unknown[b], r.siemens / r.around.all * u * v / all);
            }
            const double tie = r.tie(material.copper * board.thick[r.layer]);
            const auto& c = r.around.share;
            for (size_t x = 0; x < c.size(); x++) {
                for (size_t y = x; y < c.size() && r.pad < 0; y++) e.add(unknown[c[x].first], unknown[c[y].first], (tie - r.siemens) * c[x].second * c[y].second);
                e.add(unknown[c[x].first], unknown[r.hub], -tie * c[x].second);
            }
            e.add(unknown[r.hub], unknown[r.hub], tie);
          }
        };
        team.run(int(given.size()) - 1, [&](int k) { if (k < shares_of_elements) some_elements(k, given[k]); else some_rims(k - shares_of_elements, given[k]); });
        for (const Joint& j : joints) {
            Terms& e = given.back();
            const int x = rims[j.a].hub, y = rims[j.b].hub;
            if (!live[x]) continue;
            e.add(unknown[x], unknown[x], j.siemens); e.add(unknown[y], unknown[y], j.siemens); e.add(unknown[x], unknown[y], -j.siemens);
        }
        Symmetric a;
        std::vector<float> map;
        team.run(2, [&](int which) { if (which == 0) a = matrix_of(given, n, team); else map = map_of(unknown, n); });
        std::vector<double> x(size_t(n) * states, 0.0);
        for (int s = 0; s < states; s++)
            for (size_t t = 0; t < terminals.size(); t++)
                for (const auto& [i, w] : way[t]) if (unknown[i] >= 0) x[size_t(s) * n + unknown[i]] += loads[s][t] * w;
        if (n) { 
            solver.analyse(a, map);
            // the factor, and half as much again for what is passed on while it is made
            if (12.0 * double(solver.entries()) + kBytesOfCell * double(elements.size()) > most_bytes) throw TooLarge("equations");
            solver.factor(a);  solver.solve(x.data(), states); }
        std::vector<State> out(asked);
        volts.assign(states, {});
        team.run(states, [&](int s) { volts[s] = everywhere(x.data() + size_t(s) * n); });
        for (int s = 0; s < asked; s++) {
            for (size_t t = 0; t < terminals.size(); t++) {
                double v = 0;
                for (const auto& [i, w] : way[t]) v += w * volts[s][i];
                out[s].volts.push_back(v);
                out[s].heat += v * amps[s][t];
            }
            // The heat once more, from the voltages in every bit of copper. It has to be the power that goes in.
            const std::vector<double>& u = volts[s];
            std::vector<double> sums(shares_of_elements, 0.0);
            team.run(shares_of_elements, [&](int share) {
                double k_[4][4], sum = 0;
                for (size_t at = size_t(share) * kShare, end = std::min(elements.size(), at + kShare); at < end; at++) {
                    const Element& q = elements[at];
                    const Piece& p = pieces[q.piece];
                    if (!live[q.corner[0]]) continue;
                    stiffness(q.size > 1 ? full : p.m, material.copper * board.thick[p.layer], k_);
                    const double d[4] = {0, u[q.corner[1]] - u[q.corner[0]], u[q.corner[2]] - u[q.corner[0]], u[q.corner[3]] - u[q.corner[0]]};
                    for (int i = 1; i < 4; i++) for (int j = i; j < 4; j++) sum += (i == j ? 1 : 2) * k_[i][j] * d[i] * d[j];
                }
                sums[share] = sum;
            });
            double burnt = std::accumulate(sums.begin(), sums.end(), 0.0);
            for (const Rim& r : rims) {
                if (!live[r.hub]) continue;
                double mean = 0;
                for (const auto& [i, w] : r.around.share) mean += w * (u[i] - u[r.hub]);
                burnt += (r.tie(material.copper * board.thick[r.layer]) - r.siemens) * mean * mean;
                for (const Part& p : r.around.parts) {
                    double sum = 0, all = 0;
                    for (int i = 0; i < 4; i++) { sum += p.w[i] * (u[pieces[p.piece].corner[i]] - u[r.hub]); all += p.w[i]; }
                    burnt += r.siemens / r.around.all * sum * sum / all;
                }
            }
            for (const Joint& j : joints) if (live[rims[j.a].hub]) burnt += j.siemens * std::pow(u[rims[j.a].hub] - u[rims[j.b].hub], 2);
            const double gap = std::abs(burnt - out[s].heat) / std::max(std::abs(out[s].heat), 1e-300);
            mismatch = std::max(mismatch, gap);
            if (out[s].heat != 0 && !(gap < 1e-6)) throw std::runtime_error("the heat in the copper of " + board.nets[net] + " isn't the power that goes in");
            for (size_t t = terminals.size(); t-- > 0;) {  // against the first terminal of the same part
                size_t first = 0;
                while (part[first] != part[t]) first++;
                out[s].volts[t] -= out[s].volts[first];
            }
        }
        return out;
    }

    // after solve(): one corner where the current of a terminal enters, and its volts as `volts` has them: those that solve() gives are against another pin
    int corner_of(size_t terminal) const { return way[terminal][0].first; }
    double level_of(size_t terminal, size_t state) const { double v = 0; for (const auto& [i, w] : way[terminal]) v += w * volts[state][i]; return v; }
    std::vector<int> firsts() const {  // after solve(): for each terminal the first one on the same part of the copper
        std::vector<int> f;
        for (size_t t = 0; t < part.size(); t++) f.push_back(int(std::find(part.begin(), part.end(), part[t]) - part.begin()));
        return f;
    }
    std::vector<double> everywhere(const double* x) const {  // from the unknowns to all corners
        std::vector<double> v(corners, 0.0);
        std::vector<std::pair<int, double>> made_of;
        for (int i = 0; i < corners; i++) if (unknown[i] >= 0) v[i] = x[unknown[i]];
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) {
            made_of.clear();
            spread(i, 1, made_of);
            for (const auto& [a, u] : made_of) v[i] += u * v[a];
        }
        return v;
    }

    // After doubt(), with the solver as solve() left it: how much each tile can shift the voltage at this terminal in that
    // state, a part of the largest. What matters is where the state's own current meets a current from here to 0 V.
    std::vector<std::vector<double>> shifts(const std::vector<State>& states, const std::vector<std::pair<int, int>>& at, Sparse& solver) const {
        std::vector<double> x(size_t(n) * at.size(), 0.0);
        for (size_t k = 0; k < at.size(); k++) {
            const int t = at[k].second;
            int first = 0;
            while (part[first] != part[t]) first++;
            for (const auto& [i, w] : way[t]) if (unknown[i] >= 0) x[k * n + unknown[i]] += w;
            for (const auto& [i, w] : way[first]) if (unknown[i] >= 0) x[k * n + unknown[i]] -= w;
        }
        solver.solve(x.data(), int(at.size()));
        std::vector<std::vector<double>> out(at.size());
        team.run(int(at.size()), [&](int k) {
            out[k] = missed(everywhere(x.data() + size_t(k) * n));
            const int s = at[k].first;
            const double all = spread_of(states[s]);
            for (size_t i = 0; i < out[k].size(); i++) out[k][i] = std::sqrt(out[k][i] * miss[s][i]) / all;
        });
        return out;
    }

    // After solve(): how much each tile adds to the error, as a part of all the heat, in the state where that is largest.
    // Where the slope of the voltage jumps from cell to cell, the cells are too coarse for what happens there; in a straight
    // track it doesn't, however narrow (Zienkiewicz and Zhu, 1987).
    // `judged`: so many of the states say where cells get smaller. The rest only rides along, and how far off those are isn't estimated.
    std::vector<double> doubt(const std::vector<State>& states, size_t judged) {
        const size_t asked = states.size(), tiles = level.size();
        team.run(2, [&](int which) { if (which == 0) find_early(); else find_seams(); });
        miss.assign(volts.size(), {});
        std::vector<int> which;
        for (int s = 0; s < int(volts.size()); s++) if (size_t(s) >= asked || (size_t(s) < judged && states[s].heat > 0)) which.push_back(s);
        const int each = elements.size() > 30000 && team.size() > 2 ? 2 : 4;  // four are the least work, but in a large net somebody is always waiting for them
        team.run(int(which.size() + each - 1) / each, [&](int i) {
            const int* s = which.data() + each * i;
            const auto of = [&](auto... k) { missed<sizeof...(k)>({&volts[s[k]]...}, {&miss[s[k]]...}); };
            switch (std::min(each, int(which.size()) - each * i)) { case 1: of(0); break; case 2: of(0, 1); break; case 3: of(0, 1, 2); break; default: of(0, 1, 2, 3); }
        });
        std::vector<double> most(tiles, 0.0), tried;
        off.assign(asked, 0.0);
        pin.assign(tiles, 0.0);
        for (size_t s = asked; s < miss.size(); s++) { tried.resize(tiles, 0.0); for (size_t i = 0; i < tiles; i++) tried[i] += miss[s][i] / double(miss.size() - asked); }
        for (size_t s = 0; s < asked; s++) {
            if (miss[s].empty()) continue;
            for (size_t i = 0; i < tiles; i++) { most[i] = std::max(most[i], miss[s][i] / states[s].heat); off[s] += miss[s][i] / states[s].heat; }
            if (const double all = spread_of(states[s]); all > 0 && !tried.empty())
                for (size_t i = 0; i < tiles; i++) pin[i] = std::max(pin[i], std::sqrt(miss[s][i] * tried[i]) / all);
        }
        return most;
    }
    static double spread_of(const State& s) { const auto [low, high] = std::minmax_element(s.volts.begin(), s.volts.end()); return *high - *low; }
    // Places where copper is joined up to a cell too early. A corner of a cell is one point for all copper that is joined
    // there. Where a slit ends inside a cell, or a track turns back within one, the cells before it hold two pieces, one on
    // each side, and both share that corner already: the current goes straight from one to the other, and the way round
    // the end of the slit is missed. The cells there see no slope at all, so it has to be looked for.
    void find_early() {
        early.clear();
        std::vector<char> near(corners, 0);
        const auto cut = [&](const Element& e) { return e.size == 1 && pieces[e.piece].m.a < 1 - 1e-6; };
        for (const Element& e : elements) if (cut(e)) for (int c : e.corner) near[c] = 1;
        // corners that hang at the same place between the same two are one point as well
        std::vector<int> same(corners);
        std::iota(same.begin(), same.end(), 0);
        std::vector<int> hang;
        for (int i = 0; i < corners; i++) if (near[i] && between[i].a >= 0) hang.push_back(i);
        const auto place = [&](int i) { const Tie& t = between[i]; return t.a < t.b ? std::tuple(t.a, t.b, t.part) : std::tuple(t.b, t.a, 1 - t.part); };
        std::sort(hang.begin(), hang.end(), [&](int i, int j) { return place(i) < place(j); });
        for (size_t k = 1; k < hang.size(); k++) if (place(hang[k]) == place(hang[k - 1])) same[hang[k]] = same[hang[k - 1]];
        std::vector<int> first(corners, -1), next(4 * elements.size(), -1), here;
        for (size_t i = 0; i < elements.size(); i++) for (int c = 0; c < 4; c++) if (const int n = same[elements[i].corner[c]]; near[elements[i].corner[c]]) { next[4 * i + c] = first[n]; first[n] = int(4 * i + c); }
        for (int n = 0; n < corners; n++) {
            here.clear();
            for (int k = first[n]; k >= 0; k = next[k]) here.push_back(k);
            for (size_t x = 0; x < here.size(); x++) for (size_t y = x + 1; y < here.size(); y++) {
                const Element &p = elements[here[x] / 4], &q = elements[here[y] / 4];
                const int i = here[x] % 4, j = here[y] % 4, way = i ^ j;
                if (way == 3 || p.size > 1 || q.size > 1 || pieces[p.piece].level != pieces[q.piece].level || !(cut(p) || cut(q))) continue;
                // two in one cell, or side by side without copper across that side: then its other end isn't one point
                if (way && same[p.corner[i ^ 3 ^ way]] == same[q.corner[j ^ 3 ^ way]]) continue;
                early.push_back({here[x], here[y], -1});
                for (int k : here) if (k != here[x] && k != here[y]) early.back().beyond = k / 4;
            }
        }
    }
    // Where small cells lie against a large one that is cut by an edge. They hang on two of its corners and have no corner in
    // common with it, so nobody would compare its slope with theirs. A whole bend can hide in such a cell.
    void find_seams() {
        seams.clear();
        std::vector<char> parent(corners, 0);
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) parent[between[i].a] = parent[between[i].b] = 1;
        std::vector<std::tuple<int, int, int>> large;  // the two corners of a side, and the element
        static constexpr int side[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};
        const auto ends = [](int a, int b) { return std::pair(std::min(a, b), std::max(a, b)); };
        for (size_t i = 0; i < elements.size(); i++) if (elements[i].size == 1 && pieces[elements[i].piece].m.a < 1 - 1e-6)
            for (const auto& [x, y] : side) if (const int a = elements[i].corner[x], b = elements[i].corner[y]; parent[a] && parent[b]) large.push_back({std::min(a, b), std::max(a, b), int(i)});
        std::sort(large.begin(), large.end());
        for (size_t i = 0; i < elements.size(); i++) for (int k = 0; k < 4; k++) {
            const int a = elements[i].corner[side[k][0]], b = elements[i].corner[side[k][1]];
            if (between[a].a < 0 && between[b].a < 0) continue;
            const auto on = between[a].a >= 0 ? ends(between[a].a, between[a].b) : ends(between[b].a, between[b].b);
            const auto lies = [&](int c) { return c == on.first || c == on.second || (between[c].a >= 0 && ends(between[c].a, between[c].b) == on); };
            if (!lies(a) || !lies(b)) continue;
            for (auto at = std::lower_bound(large.begin(), large.end(), std::tuple(on.first, on.second, -1)); at != large.end() && std::get<0>(*at) == on.first && std::get<1>(*at) == on.second; ++at)
                if (std::get<2>(*at) != int(i)) seams.push_back({int(i), std::get<2>(*at), k < 2});
        }
    }
    std::vector<double> missed(const std::vector<double>& u) const { std::vector<double> one; missed<1>({&u}, {&one}); return one; }
    // For several states at once: what hangs on the copper is the same for all of them. Each comes out as it would by itself.
    template <int kAll> void missed(const std::array<const std::vector<double>*, kAll>& volts_of, const std::array<std::vector<double>*, kAll>& to) const {
        using All = std::array<double, kAll>;
        struct Slope { All x{}, y{}; };
        std::vector<All> u(corners), now(level.size(), All{});
        for (int s = 0; s < kAll; s++) { const double* from = volts_of[s]->data(); for (int i = 0; i < corners; i++) u[i][s] = from[i]; }
        std::vector<double> weight(corners, 0.0);
        std::vector<Slope> slope(elements.size()), mean(corners);
        const auto share = [&](const Element& e, double (&w)[4]) {  // of each corner, at the middle of the copper; returns mm2
            const Piece& p = pieces[e.piece];
            const double x = e.size > 1 ? 0.5 : p.m.x / p.m.a, y = e.size > 1 ? 0.5 : p.m.y / p.m.a, side = e.size * h / (1 << p.level);
            w[0] = (1 - x) * (1 - y); w[1] = x * (1 - y); w[2] = (1 - x) * y; w[3] = x * y;
            return (e.size > 1 ? 1 : p.m.a) * side * side;
        };
        double w[4];
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const double area = share(e, w), side = e.size * h / (1 << pieces[e.piece].level), low = w[0] + w[1], high = w[2] + w[3], left = w[0] + w[2], right = w[1] + w[3];
            const int* c = e.corner;
            const All &a = u[c[0]], &b = u[c[1]], &d = u[c[2]], &f = u[c[3]];
            Slope& g = slope[i];
            for (int s = 0; s < kAll; s++) { g.x[s] = ((b[s] - a[s]) * low + (f[s] - d[s]) * high) / side; g.y[s] = ((d[s] - a[s]) * left + (f[s] - b[s]) * right) / side; }
            for (int k = 0; k < 4; k++) {
                const double part = w[k] * area;
                Slope& m = mean[c[k]];
                for (int s = 0; s < kAll; s++) { m.x[s] += g.x[s] * part; m.y[s] += g.y[s] * part; }
                weight[c[k]] += part;
            }
        }
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const Piece& p = pieces[e.piece];
            const double area = share(e, w), most = material.copper * board.thick[p.layer] * area;
            Slope around{};
            for (int k = 0; k < 4; k++) if (weight[e.corner[k]] > 0) {
                const double part = w[k] / weight[e.corner[k]];
                const Slope& m = mean[e.corner[k]];
                for (int s = 0; s < kAll; s++) { around.x[s] += m.x[s] * part; around.y[s] += m.y[s] * part; }
            }
            All& tile = now[tile_of(e)];
            for (int s = 0; s < kAll; s++) { const double x = slope[i].x[s] - around.x[s], y = slope[i].y[s] - around.y[s]; tile[s] += most * (x * x + y * y); }
        }
        // Under the metal of a part the solder takes what the copper has on average in a cell. What it varies by within one, over the resistance of the solder
        // there, is missed: that shows how the current crowds at the edge of the pad, also where one cell holds all of that.
        std::vector<float> solder(pieces.size(), 0.0f);  // siemens
        for (const Rim& r : rims) if (r.pad >= 0) for (const Part& q : r.around.parts) solder[q.piece] += float(r.siemens / r.around.all * (q.w[0] + q.w[1] + q.w[2] + q.w[3]));
        for (size_t i = 0; i < elements.size(); i++) if (const Element& e = elements[i]; e.size == 1 && solder[e.piece] > 0) {
            const double side = h / (1 << pieces[e.piece].level);
            All& tile = now[tile_of(e)];
            for (int s = 0; s < kAll; s++) { const double x = slope[i].x[s], y = slope[i].y[s]; tile[s] += solder[e.piece] * (x * x + y * y) * side * side / 12; }
        }
        // No current goes through an edge of copper. Where that of a cell runs straight at one, there is a hole or a slit in it that
        // it doesn't feel, and its neighbours may all have the same, so their slopes agree. A round hole and a crack in a large
        // plate take as much heat again as the square of the edge that the current meets, over 4. The edge of all that
        // touch at a corner counts together: a hole can lie in four of them.
        // Through the wall of a hole and through a cut end it does go: that much isn't missed.
        // Where a long slit ends in a cell, the bit of it in there costs as much heat as a disc round its end has with that radius (a crack that grows): 1.8 times its length
        // times the side of the cell. It has two edges, so what lies around counts for at most 3.6 sides.
        constexpr double kTip = 3.6;
        std::vector<std::array<float, kAll>> passes(pieces.size(), std::array<float, kAll>{});  // the slope that belongs to it
        std::vector<All> into(rims.size());  // of each hole: what the copper round it is above it
        for (size_t k = 0; k < rims.size(); k++) if (const Rim& r = rims[k]; r.pad < 0) {
            All in{};
            for (const auto& [i, w] : r.around.share) for (int s = 0; s < kAll; s++) in[s] += w * (u[i][s] - u[r.hub][s]);
            into[k] = in;
            for (int s = 0; s < kAll; s++) {
                const float through = float(std::abs(1e4 * in[s]) / (r.open > 0 ? r.open : r.length));
                for (const Part& q : r.around.parts) passes[q.piece][s] = std::max(passes[q.piece][s], through);
            }
        }
        std::vector<std::array<float, 3>> edge(corners, std::array<float, 3>{});
        for (const Element& e : elements) if (e.size == 1) if (const Piece& p = pieces[e.piece]; p.edge[0] + p.edge[2] > 0)
            for (int c : e.corner) for (int k = 0; k < 3; k++) edge[c][k] += p.edge[k] * float(h / (1 << p.level));
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const Piece& p = pieces[e.piece];
            if (e.size > 1 || !(p.edge[0] + p.edge[2] > 0)) continue;
            const double side = h / (1 << p.level);
            for (int s = 0; s < kAll; s++) {
                const Vec g{slope[i].x[s], slope[i].y[s]};
                const double all = g.x * g.x + g.y * g.y, pass = passes[e.piece][s];
                if (!(all > 0)) continue;
                const auto meets = [&](const float* q) {
                    const double left = std::sqrt(std::max(0.0, g.x * g.x * q[0] + 2 * g.x * g.y * q[1] + g.y * g.y * q[2])) - pass * std::sqrt(q[0] + q[2]);
                    return left > 0 ? left * left : 0;
                };
                double around = 0;
                for (int c : e.corner) around = std::max(around, meets(edge[c].data()));
                now[tile_of(e)][s] += material.copper * board.thick[p.layer] * meets(p.edge) * side * std::min(around, kTip * side * all) / (4 * all);
            }
        }
        for (const Seam& m : seams) {  // what goes through the side by the one, and by the other; a third makes it as large as what a bent slope misses
            const Element &a = elements[m.small], &b = elements[m.large];
            const double large = h / (1 << pieces[b.piece].level), small = a.size * h / (1 << pieces[a.piece].level) * (a.size > 1 ? 1 : pieces[a.piece].m.a);
            for (int s = 0; s < kAll; s++) {
                const double jump = m.level ? slope[m.small].y[s] - slope[m.large].y[s] : slope[m.small].x[s] - slope[m.large].x[s];
                now[tile_of(b)][s] += material.copper * board.thick[pieces[b.piece].layer] * large * small * jump * jump / 3;
            }
        }
        const auto enters = [&](int k) {  // the current that leaves this element at that corner
            static constexpr Moments full{1, 0.5, 0.5, 1.0 / 3, 1.0 / 3};
            const Element& p = elements[k / 4];
            double m[4][4];
            All sum{};
            stiffness(p.size > 1 ? full : pieces[p.piece].m, material.copper * board.thick[pieces[p.piece].layer], m);
            for (int j = 0; j < 4; j++) for (int s = 0; s < kAll; s++) sum[s] += (k % 4 <= j ? m[k % 4][j] : m[j][k % 4]) * u[p.corner[j]][s];
            return sum;
        };
        for (const Early& e : early) {
            const Element &p = elements[e.p / 4], &q = elements[e.q / 4];
            const All a = enters(e.p), b = enters(e.q);
            // a cell more of the way in both, at most: so many squares as it is longer than wide. A sliver has other copper beside it: no more than 4
            const double squares = 1 / std::max(pieces[p.piece].m.a, 0.25) + 1 / std::max(pieces[q.piece].m.a, 0.25);
            for (int s = 0; s < kAll; s++) {
                if (a[s] * b[s] >= 0) continue;
                const double over = std::min(std::abs(a[s]), std::abs(b[s]));
                // Three times that, measured on 793 slits of a micrometre in every direction: the current also crowds round the end, and no slope in these cells shows it. Not in the smallest cells there are:
                // what is said there can't get less, and once was right.
                const double lost = (pieces[p.piece].level + 1 < kLevels ? 3 : 1) * over * over * squares / (material.copper * board.thick[pieces[p.piece].layer]);
                now[tile_of(p)][s] += lost / 2; now[tile_of(q)][s] += lost / 2;
                if (e.beyond >= 0) now[tile_of(elements[e.beyond])][s] += lost;
            }
        }
        // Current that enters through a hole much smaller than a cell crowds round it, and no slope in the cells shows that.
        // To cells of this size a hole looks as wide as a fifth of a cell; what is lost between there and its real edge is missed.
        for (size_t k = 0; k < rims.size(); k++) if (const Rim& r = rims[k]; r.pad < 0) {
            const double sheet = material.copper * board.thick[r.layer], radius = r.length / (2 * std::acos(-1.0));
            for (const Part& q : r.around.parts) {
                const Piece& p = pieces[q.piece];
                const double narrow = std::log(0.2 * h / (1 << p.level) / radius);
                if (narrow <= 0) continue;
                const double mine = (q.w[0] + q.w[1] + q.w[2] + q.w[3]) / r.around.all;
                All& tile = now[(size_t(p.layer) * ny + (p.y / (kTile << p.level))) * nx + p.x / (kTile << p.level)];
                for (int s = 0; s < kAll; s++) { const double amps = 1e4 * sheet * into[k][s]; tile[s] += mine * amps * amps * narrow / (2 * std::acos(-1.0) * sheet); }
            }
        }
        for (int s = 0; s < kAll; s++) { to[s]->resize(now.size()); for (size_t t = 0; t < now.size(); t++) (*to[s])[t] = now[t][s]; }
    }

    // A tiny part of a full cell is added, so that a sliver of copper can't leave a corner hanging in the air.
    static void stiffness(const Moments& m, double siemens, double (&k)[4][4], double sliver = 1e-7) {
        const double a = m.a, p = a - 2 * m.y + m.yy + sliver / 3, q = m.y - m.yy + sliver / 6, r = m.yy + sliver / 3;
        const double u = a - 2 * m.x + m.xx + sliver / 3, v = m.x - m.xx + sliver / 6, w = m.xx + sliver / 3;
        k[0][0] = siemens * (p + u); k[0][1] = siemens * (v - p); k[0][2] = siemens * (q - u); k[0][3] = -siemens * (q + v);
        k[1][1] = siemens * (p + w); k[1][2] = -siemens * (q + v); k[1][3] = siemens * (q - w);
        k[2][2] = siemens * (r + u); k[2][3] = siemens * (v - r); k[3][3] = siemens * (r + w);
    }

    Team& helpers() const { return team; }  // for who looks at it between two rounds

    std::vector<double> pin;                 // after doubt(): how much each tile can shift the voltage at a terminal, a part of the largest
    struct Early { int p, q, beyond; };      // twice an element times 4 plus its corner; and one that lies further on
    std::vector<Early> early;
    struct Seam { int small, large; bool level; };  // two elements with a side in common, and whether that side is level
    std::vector<Seam> seams;
    std::vector<std::vector<double>> miss;   // for each state, watts in each tile that the slope and its mean don't agree on
    std::vector<double> off;                 // after doubt(): the error of the heat in each state, a part of 1
    std::vector<std::vector<double>> volts;  // of every corner, in every state
    std::vector<std::string> alone;          // terminals of which some pads aren't joined to the rest
    double mismatch = 0;                     // between the power that goes in and the heat in the copper, a part of 1

private:
    // of the last solve(): how each terminal's current enters, its part of the copper, and the number of each corner
    std::vector<std::vector<std::pair<int, double>>> way;
    std::vector<int> part, unknown;
    int n = 0;
};

struct Answer {
    std::vector<State> states;
    std::vector<double> off;         // of the states that are judged: how far the heat, and the voltage at any pin against the largest, can be off in each state: a part of 1
    std::vector<std::vector<double>> change;  // of the volts at each pin in each state: how much of them is what is still expected to change, by the last time that the cells got smaller
    std::vector<std::vector<double>> earlier; // the same, by the time before that. One of them can be small by chance
    std::vector<std::string> alone;  // pins of which some pads aren't joined to the rest
    std::vector<int> first;          // for each pin the first pin it is joined to: its volts are against that one
    double mismatch = 0;
    int cells = 0, rounds = 0;       // how much work it was; none if it was remembered
    int was_cells = 0;               // and then: when it was worked out
};

// Smaller cells where the answer needs them, until every cell adds the same to the error: that costs the least. How much each
// may add follows from what is `allowed` in all, by the estimate.
// A tile that can shift the voltage at a terminal by more than this part of what is allowed gets finer; and for the bar, by
// more than the second.
static constexpr double kShift = 0.1, kShown = 0.01;
inline std::vector<unsigned char> finer(const Conductor& c, const std::vector<double>& doubt, double allowed) {
    constexpr int kMost = 3;
    constexpr double kGain = 1.4, kGrowth = 1.5;  // cells half the size: the error falls by 2^1.4, and there are 2^1.5 times as many
    const std::vector<int> inside = c.elements_in_tiles();
    std::vector<unsigned char> next;
    double low = 1e-16, high = 1;
    for (int k = 0; k <= 40; k++) {
        const double each = k < 40 ? std::sqrt(low * high) : low;  // one tile can be a jump: at the end the side with less error
        double left = 0;
        next = c.level;
        for (size_t t = 0; t < next.size(); t++) {
            double e = doubt[t], n = inside[t], shift = c.pin[t];
            int up = 0;
            for (; up < kMost && n > 0 && (e > each * n || shift > kShift * allowed) && next[t] + 1 < Conductor::kLevels; up++) { next[t]++; e /= std::exp2(kGain); shift /= std::exp2(kGain); n *= std::exp2(kGrowth); }
            if (up < kMost && next[t] + 1 < Conductor::kLevels) left += e;  // what is as fine as it gets is no reason to refine the rest
        }
        if (left > allowed) high = each; else low = each;
    }
    return next;
}
// Half the size in those tiles that together make up nine tenths of one doubt.
inline void halve_for(const Conductor& c, const std::vector<double>& doubt, std::vector<unsigned char>& next) {
    std::vector<int> order(doubt.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int x, int y) { return doubt[x] > doubt[y]; });
    double left = std::accumulate(doubt.begin(), doubt.end(), 0.0);
    const double few = left / 10;
    for (int t : order) {
        if (left <= few) break;
        left -= doubt[t];
        next[t] = std::min<int>(c.level[t] + 1, Conductor::kLevels - 1);
    }
}

static constexpr size_t kSmall = 1500;  // cells
// Half the size in every tile that matters: all but those that together add a tenth of the estimate.
inline std::vector<unsigned char> halved(const Conductor& c, const std::vector<double>& doubt, double certain) {
    // The estimate is blind in some tiles, and what it doesn't see doesn't show in the change either. In a large net that
    // drowns; a small net can afford to have every cell halved.
    if (c.elements.size() < kSmall) {
        std::vector<unsigned char> all = c.level;
        for (unsigned char& l : all) if (l + 1 < Conductor::kLevels) l++;
        return all;
    }
    std::vector<unsigned char> next = c.level;
    halve_for(c, doubt, next);
    for (size_t t = 0; t < next.size(); t++) if (c.pin[t] > kShown * certain) next[t] = std::min<int>(c.level[t] + 1, Conductor::kLevels - 1);
    return next;
}

// Coarse cells first. The estimate says where they are too coarse, but not well by how much. So at the end the cells that
// matter are halved once more, and the change says what is left. The error falls by 2 to 4 times then: 2.4 is counted on, and
// in a small net, with few cells between one corner and the next, only 2.
// The change says nothing when the heat fell (with the same copper it can only rise: the edges cut the cells differently, and
// that hides the rest), or when it is no smaller than the change before. Then all that matter are halved again.
// Sees every round: for who wants to know more than the volts at the pins. It says where it needs smaller cells for that.
struct Finer { int layer; Vec at; double cell; };
using Look = std::function<std::vector<Finer>(const Conductor&, const NetCopper&)>;
struct Cut { NetCopper copper; double cell = 0; std::vector<unsigned char> level; };  // how the copper was cut for the last round

inline Answer answer(const Board& b, int net, const std::vector<Terminal>& pins, const std::vector<std::vector<double>>& amps, double cell = 0, double certain = 0.005, int threads = 1, bool straight = true, Cut* cut = nullptr, const Look& look = {}, size_t judged = 0) {
    if (!judged) judged = amps.size();
    if (!(certain >= 7e-4)) throw std::invalid_argument("no answer is surer than 0.05%: the copper in a cell is measured along lines");
    if (!(cell > 0)) cell = std::clamp(6 * edge_of(b, net) / 12500, 0.1, 0.6);
    // Copper is seen on 16 lines in a cell. A slanting track narrower than from one line to the next would fall apart. (Under
    // 0.04 mm it is no track, nobody can make those, but the outline of something that is filled.)
    for (const Copper& c : b.copper) if (c.net == net && c.shape.at.size() == 2 && c.shape.r >= 0.02) cell = std::min(cell, 15 * c.shape.r);
    const NetCopper copper = copper_of(b, net, straight ? 2 * cell : 1e30);
    Answer a;
    std::vector<unsigned char> level;
    std::vector<State> before, change;  // change: from the coarser to the finer of the two rounds that show it
    std::vector<State> first;           // the round before `before`
    constexpr int kRounds = 7, kMostRounds = 12, kCheap = 50'000;  // cells of all rounds: below that one more round takes milliseconds, and the first ones may each find only one more bend
    std::vector<double> step;  // how much the heat changed in the round before
    std::vector<double> missed;  // and how much was still missing after it, by the slopes
    bool partly = false;       // in that round only the worst cells got smaller, so the next change needn't be less than that one: then it has to be less than what was missing
    bool small = false;        // so few cells that every one was halved
    enum { looking, all, some } halving = looking;  // what was halved for this round: nothing yet, all that matters, or only for what was in doubt
    std::vector<std::pair<int, int>> open;          // state and pin that are in doubt; pin -1: the heat
    try {
    Sparse solver(threads);
    auto now_cut = std::make_unique<Conductor>(b, net, copper, cell, pins, std::vector<unsigned char>{}, &solver.helpers());  // how the copper is cut in this round
    level = now_cut->narrow_places();
    now_cut->thin_copper(copper, level);
    for (a.rounds = 1;; a.rounds++) {
        if (a.rounds > 1 || level != now_cut->level) { now_cut.reset(); now_cut = std::make_unique<Conductor>(b, net, copper, cell, pins, level, &solver.helpers()); }
        Conductor& c = *now_cut;
        const std::vector<State> now = c.solve(pins, amps, solver, pins.size() > 2 ? 4 : 0);
        if (cut) *cut = {copper, cell, level};
        std::vector<double> doubt;
        std::vector<Finer> finer_at;
        solver.helpers().run(look ? 2 : 1, [&](int which) { if (which == 0) doubt = c.doubt(now, judged); else finer_at = look(c, copper); });  // the one asks nothing of the other
        a.alone = c.alone; a.first = c.firsts(); a.mismatch = std::max(a.mismatch, c.mismatch); a.cells += int(c.elements.size());
        if (halving != looking) {
            if (halving == all) {
                change = now;
                for (size_t s = 0; s < now.size(); s++) {
                    change[s].heat -= before[s].heat;
                    for (size_t t = 0; t < pins.size(); t++) change[s].volts[t] -= before[s].volts[t];
                }
            } else for (const auto& [s, t] : open)
                (t < 0 ? change[s].heat : change[s].volts[t]) = t < 0 ? now[s].heat - before[s].heat : now[s].volts[t] - before[s].volts[t];
            open.clear();
            a.states = now;
            a.off.assign(now.size(), 0.0);
            a.change.assign(now.size(), std::vector<double>(pins.size(), 0.0));
            a.earlier = a.change;
            for (size_t s = 0; s < now.size(); s++) for (size_t t = 0; t < pins.size(); t++) a.earlier[s][t] = first.empty() ? now[s].volts[t] - before[s].volts[t] : before[s].volts[t] - first[s].volts[t];
            double most = 0;
            bool settled = true;
            const double left = small ? 1.0 : 1 / 1.4;  // of the change
            const bool last = a.rounds >= (a.cells < kCheap ? kMostRounds : kRounds);
            for (size_t s = 0; s < now.size(); s++) {
                if (!(now[s].heat > 0)) continue;
                const double rose = (now[s].heat - before[s].heat) / now[s].heat;
                const bool even = rose > -1e-5 && (step.empty() || rose < 1e-3 || rose < 0.7 * step[s] || (partly && rose < 0.7 * missed[s]));
                const bool counts = s < judged;
                if (counts) settled = settled && even && (!step.empty() || c.elements.size() > 1000);  // with so few cells one change can be small by chance
                // What is still missed in the smallest cells there are can't show in any change: copper that touches over less
                // than such a cell. It belongs in what we say, but no smaller cells elsewhere make it less.
                double stuck = 0, least = c.off[s];
                if (counts) for (size_t t = 0; t < c.level.size(); t++) if (c.level[t] + 1 == Conductor::kLevels) stuck += c.miss[s][t] / now[s].heat;
                // the copper in a cell is measured along lines: that counts for up to 0.05%
                const auto judge = [&](double change, double whole, int t) {
                    const double off = std::abs(change) * left / whole + 5e-4;
                    a.off[s] = std::max({a.off[s], off + stuck, c.off[s]});  // never surer than the estimate itself
                    least = std::max(least, off);
                    if (counts && off > certain) open.push_back({int(s), t});
                    return change * left;
                };
                a.states[s].heat += judge(change[s].heat, now[s].heat, -1);
                for (size_t t = 0; t < pins.size(); t++) a.states[s].volts[t] += a.change[s][t] = judge(change[s].volts[t], Conductor::spread_of(now[s]), int(t));
                if (!even && last) a.off[s] = std::max({a.off[s], std::abs(rose), step.empty() ? 0.0 : std::abs(step[s])});
                if (counts) most = std::max(most, least);
            }
            if ((most <= certain && settled) || last) return a;
        }
        if (!before.empty()) {
            step.assign(now.size(), 0.0);
            for (size_t s = 0; s < now.size(); s++) if (now[s].heat > 0) step[s] = (now[s].heat - before[s].heat) / now[s].heat;
        }
        partly = !before.empty() && halving == looking;
        missed = c.off;
        first = std::move(before);
        before = now;
        small = c.elements.size() < kSmall;
        // A few things in doubt: only the cells that decide those. Else all that matter.
        constexpr size_t kFew = 8;
        if (halving != looking && !open.empty() && open.size() <= kFew && c.elements.size() >= kSmall) {
            std::vector<std::pair<int, int>> at;
            level = c.level;
            for (const auto& q : open) if (q.second >= 0) at.push_back(q); else {
                std::vector<double> mine = c.miss[q.first];
                halve_for(c, mine, level);
            }
            if (!at.empty()) for (const std::vector<double>& mine : c.shifts(now, at, solver)) halve_for(c, mine, level);
            halving = some;
        } else {
            if (halving != looking || !(*std::max_element(c.off.begin(), c.off.end()) > 2 * certain)) halving = all;
            level = halving == all ? halved(c, doubt, certain) : finer(c, doubt, 1.5 * certain);
            if (level == c.level) { halving = all; level = halved(c, doubt, certain); }
        }
        for (const Finer& q : finer_at) { const size_t t = c.tile_at(q.layer, q.at); level[t] = std::max<int>(level[t], c.level_for(q.cell)); }
        const std::vector<int> inside = c.elements_in_tiles();
        double next = 0;
        for (size_t t = 0; t < level.size(); t++) next += inside[t] * std::exp2(2.0 * (level[t] - c.level[t]));
        if (next * kBytesOfCell > 3 * most_bytes) throw TooLarge("cells");  // most cells lie along edges and only double: see how many it gets
    }
    } catch (const TooLarge&) {
        // Less sure is better than nothing. It says so itself.
        if (a.states.empty() && certain < 0.03) return answer(b, net, pins, amps, cell, 3 * certain, threads, straight, cut, look, judged);
        if (a.states.empty()) throw std::runtime_error("the copper of " + b.nets[net] + " takes more than " + std::to_string(int(std::ceil(most_bytes / 1e6))) + " MB to calculate, even roughly");
        for (size_t k = 0; k < step.size(); k++) a.off[k] = std::max(a.off[k], std::abs(step[k]));  // not settled yet: it can be off by as much as it still moved
        return a;
    }
}
