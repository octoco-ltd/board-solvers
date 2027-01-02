// alternating.hpp: alternating current in the copper of a board: where it flows, and what it takes to drive it (ohms, and henries as the imaginary part).
//
// For boards much smaller than the wavelength: every current goes round in the copper, none through the air. e^(+jwt), and an ampere is its peak.
// Known: the cells into which solver 1 cuts the copper, and its equations: what flows into a corner flows out of it. Unknown: the current in each cell. It changes evenly to nothing across the
// middle of the copper in the cell ("the bend"), besides a part along x and one along y. Around the holes, in vias and in legs there are branches with one current each.
//   volts along a cell = what the copper takes (thickness and skin effect by formula) + j w x the field of all other currents (coupling.hpp) + what an edge adds (edge.hpp)
// and round every loop these volts add up to what drives it. Solved by trying and improving. Each try is made to add up at every corner by solver 1's equations with real numbers,
// in which a cell counts for the size of its volts per ampere. So it takes 10 to 30 rounds, at any frequency and with cells of any size.
#pragma once
#include <array>
#include <cstdint>
#include <unordered_map>
#include <complex>
#include <functional>
#include <map>
#include <memory>
#include "../parts/cells.hpp"
#include "../parts/coupling.hpp"
#include "faces.hpp"
#include "posts.hpp"
#include <unordered_map>
#include "edge.hpp"
#include "ferrite.hpp"
#include "../parts/sparse.hpp"

struct Driven { int net; std::vector<Terminal> pins; std::vector<std::vector<double>> amps; };  // amps: in each state, into each pin. Without pins: copper that only feels the others.
                                                                                               // net -1: points outside of the board, where parts meet
struct Link { int from, to; };  // a part between two pins, counted through all nets: the first pin of the second net comes after the last one of the first

class Alternating {
public:
    using C = std::complex<double>;
    using Size = std::function<double(int net, int layer, Vec at)>;  // how large a cell may be, in mm; net: which of those given
    struct Cell {
        int net, layer, level;       // level: how often the largest square was halved
        double x, y, side, full;     // its low corner, and how much of it is copper
        double mx, my, bend;         // the middle of that copper, and how far it spreads round it: all in sides
        double edge[3];              // of its edge: the sum of nx nx, nx ny, ny ny along it, in sides
        Vec out;                     // which way that edge faces: the sum of nx and ny along it
        Vec way;                     // the same direction, as its neighbours see it too
        bool wall = false;           // that edge is the rim of a hole whose wall goes on from here: no free edge, and no current crowds along it
        double lean = 0, slant = 1;  // of that edge: 0 along the lattice, 1 at 45 degrees; and how much more its number counts because it is longer in the cell than the cell is wide
        int corner[4];
    };
    struct Branch {
        std::vector<std::pair<int, double>> ends;  // corners, + where the current comes out of the branch
        double siemens;
        int from = -1, to = -1;                    // of a via: its layers
        double r = 0;
        Vec at;
        bool solid = false;                        // the leg of a part, not a tube
        double ring = 0;                           // mm: this is what the wall of a hole of that radius carries round it, from one side to the other
        double crowd = 0;                          // ohms of the sheet: what the way in adds in a cell much larger than the hole
    };
    // A wall or leg that stands in cells larger than itself. Its current crowds round it, and the corners of a cell can't show that: they take it as if it came in on a circle of a quarter to two thirds of a cell
    struct Entry { int branch, layer; double ohms; std::vector<std::pair<int, double>> cells; };  // ohms of the sheet, and how much of it stands in each cell
    using Values = std::vector<C>;  // of each cell its `values`, then of each branch
    struct Search { Values start; std::vector<Values> way; std::vector<std::vector<C>> h; std::vector<C> left, turn; std::vector<double> lean; double whole; };  // the ways tried so far, and what is left over
    struct Felt { std::vector<double> cells; std::vector<C> posts; };  // what the currents of one state do to all cells and vias from a distance, which no frequency changes
    struct Answer {
        std::vector<C> copper;                // of each state: what the copper alone takes (real), and what swings in and out of its field (imaginary), in volts times amps. What a coil and farads take from each other doesn't make it less
        std::vector<C> open;                  // states x states: by how much the ohms and the reactance still changed in the last step towards the solution
        std::vector<C> ohm;                   // states x states: the volts that one state's pins see for the currents of another
        std::vector<std::vector<C>> amps;     // of each state: A/mm in each cell (along x, along y, the bend, and with two faces what the upper has more, x and y), then A in each branch
        struct Leak { double coil, ohms; };   // volts times amps in the coils of the copper that come out as ohms, and in its ohms that come out as coil: if those are off by a percent, the other is by a percent of this
        std::vector<Leak> leaks;
        std::vector<std::vector<C>> volts;    // of each state, at each pin: against one place of all the copper and parts that hang together, as a meter sees it whose leads leave the board at right angles
        std::vector<std::vector<C>> through;  // of each state: A in each part, from its first pin to its second one
        int values = 3, rounds = 0;
        std::vector<std::vector<C>> within;   // of each state: how much of ohm[state][state] comes from what changes within each cell
        std::vector<C> parts;                 // the ohms of each part that it was worked out with
        double hertz = 0, ms_begin = 0, ms_rounds = 0;
        std::shared_ptr<std::vector<Search>> search;  // of each state: what it takes to go on from here
        std::vector<Felt> felt;               // of each state, if at() was told to remember: for between()
    };
    static constexpr double kSmallest = 0.35;  // of the thickness of the copper: no cell is smaller
    struct Group { std::vector<int> member; Vec along; double full; C volts; };  // cells along an edge that share their current: the inner cell first. volts/mm along the edge for each A/mm in all of them
    std::vector<Cell> cells;
    std::vector<Group> groups;
    std::vector<Branch> branches;
    std::vector<int> piece;           // of each pin: the copper, and what parts join to it, that hangs together
    int unknowns = 0;
    std::complex<double> (*leaning)(double cell, double depths, double lean, double full) = at_leaning_edge;  // exam/slant.cpp, which learns that number, puts its own here

    Alternating(const Board& b, const std::vector<Driven>& nets, double cell, const Size& size, Team& helpers, int most = 4, const std::vector<Link>& parts = {}, Material m = {}, Ferrite above = {}, Ferrite below = {}) : board(b), material(m), over(above), under(below), team(helpers), largest(cell * (1 << most)), states(nets.at(0).amps.size()) {
        height = {0};
        for (size_t l = 0; l + 1 < b.layers.size(); l++) height.push_back(height.back() + b.gap[l]);
        Together t;
        for (size_t k = 0; k < nets.size(); k++) if (nets[k].net >= 0) add(nets[k], int(k), cell, size, most, t); else outside(nets[k], t);
        first_link = branches.size();
        for (const Link& l : parts) {
            Branch q{{}, 0, -1, -1, 0, {}};
            for (const auto& [i, w] : at_pin.at(size_t(l.from))) q.ends.push_back({i, -w});
            for (const auto& [i, w] : at_pin.at(size_t(l.to))) q.ends.push_back({i, w});
            if (!q.ends.empty()) for (const auto& [i, w] : q.ends) t.join(i, q.ends[0].first);
            branches.push_back(q);
        }
        find_edges(t);
        straighten(t.tied.size());
        for (const Share& p : at_pin) piece.push_back(p.empty() ? -1 : t.root(p[0].first));
        number(t);
        join_slivers();
        share_corners(t);
        self.resize(b.layers.size());
        for (const Cell& c : cells) if (Own& o = self[c.layer][c.level]; o.flat == 0) o = {mean_inverse(0, 0, 0, c.side, c.side, c.side, c.side) * c.side * c.side, mean_inverse(0, 0, b.thick[c.layer], c.side, c.side, c.side, c.side) * c.side * c.side};
        for (size_t i = 0; i < branches.size(); i++) if (branches[i].r > 0) pipes.push_back(int(i));
        couple_vias();
    }

    size_t corners() const { return made.size(); }

    // Other currents into the same pins: amps[state][pin], counted through all nets. In each piece of copper they have to add up to nothing (piece[pin] says which that is)
    void drive(const std::vector<std::vector<double>>& amps) {
        states = amps.size();
        source.assign(states, std::vector<double>(unknowns, 0));
        for (size_t s = 0; s < states; s++) {
            std::map<int, double> sum;
            for (size_t p = 0; p < at_pin.size(); p++) if (const double a = amps[s].at(p); a != 0) { sum[piece[p]] += a; for (const auto& [i, w] : at_pin[p]) for (const auto& [u, q] : made[i]) source[s][u] += a * w * q; }
            for (const auto& [g, a] : sum) if (std::abs(a) > 1e-6) throw std::logic_error("these currents don't come back");
        }
    }

    size_t unknown_values() const { return count.size(); }
    // `certain`: how small a part of the volts may be left over. Currents and volts in one place are then off by about as much, ohm[s][s] by the square of that. But where the volts of two currents nearly
    // cancel, as in a track close to its plane, what is left over can hide far more: so it goes on until the ohms of the copper change by less than half of `certain` (or a thousandth) from one step to the next, and
    // keeps by how much they still did (`open`). `ohms`: of each part, at this frequency.
    // `near`: an answer at another frequency, or with the larger cells of `other`: what it knows is where the search begins.
    // `from`: an answer for the same cells, parts and frequency to go on from, if that one was told to `keep` what this takes. It can do that once
    Answer at(double hertz, double certain = 1e-3, const std::vector<C>& ohms = {}, const Answer* from = nullptr, bool keep = false, bool remember = false, const Alternating* other = nullptr, const Answer* near = nullptr) {
        if (!(hertz > 0)) throw std::runtime_error("alternating current needs a frequency above 0");
        if (ohms.size() != branches.size() - first_link) throw std::logic_error("not one impedance for each part");
        const double t0 = now();
        begin(hertz, ohms);
        Answer a;
        a.parts = ohms;
        a.hertz = hertz; a.values = values; a.ms_begin = now() - t0;
        const double t1 = now();
        std::vector<Values> volts;
        std::vector<std::pair<Values, Values>> before;  // amps and volts of each state one step before its last
        std::vector<double> loose(states);  // what the last step that counted still moved, where the one after it didn't count
        for (size_t s = 0; s < states; s++) {
            Search way = from && from->search ? std::move((*from->search)[s]) : Search{project(near ? carried(other ? *other : *this, *near, s) : Values(count.size()), &source[s]), {}, {}, {}, {}, {}, 0};
            constexpr double kStep = 3;
            const double still = std::max(certain / 2, 1e-3);
            const auto seen = [&](const Values& k, const Values& v) { C sum = 0; for (size_t i = 0; i < count.size(); i++) sum += v[i] * k[i] * area[i]; return sum; };
            Values k = improve(way, kStep * certain, a.rounds), v = field_of(k);
            double moved = INFINITY;
            for (double left = certain;; left /= kStep) {
                Values next = improve(way, left, a.rounds), its = field_of(next);
                const C change = seen(next, its) - seen(k, v);
                C own = 0;
                for (size_t i = 0; i < count.size() - ohms.size(); i++) own += its[i] * std::conj(next[i]) * area[i];
                // Each step moves the answer less than the one before. One that moves it far more chases what is rounded in the currents, as if they didn't have to add up: then the one before it was the answer.
                // (335 kHz, a capacitor of 100 nF as the only way back: 1 A became 0.004, and the ohms twice what they are)
                if (std::abs(change) > 10 * moved + still * std::abs(own)) { before.emplace_back(k, v); loose[s] = moved; break; }
                moved = std::abs(change);
                before.emplace_back(std::move(k), std::move(v));
                k = std::move(next); v = std::move(its);
                if ((std::abs(change.real()) <= still * own.real() && std::abs(change.imag()) <= still * std::abs(own)) || left < 1e-8) break;
                before.pop_back();
            }
            a.amps.push_back(std::move(k));
            if (keep) { if (!a.search) a.search = std::make_shared<std::vector<Search>>(); a.search->push_back(std::move(way)); }
            if (remember) a.felt.emplace_back();
            volts.push_back(field_of(a.amps.back(), remember ? &a.felt.back() : nullptr));
            C own = 0;
            for (size_t i = 0; i < count.size() - ohms.size(); i++) own += volts.back()[i] * std::conj(a.amps.back()[i]) * area[i];
            a.copper.push_back(own);
            // By how much what is unsure in the coils comes out as ohms, and the other way round: only where currents swing out of step with what drives them, as close to a resonance of two capacitors
            C swings = 0, heats = 0;
            for (size_t i = 0; i < count.size() - ohms.size(); i++) swings += volts.back()[i] * a.amps.back()[i] * area[i];
            for (size_t i = 0; i < cells.size(); i++) for (size_t d : {0, 1}) heats += this->own[i].even.real() * a.amps.back()[i * values + d] * a.amps.back()[i * values + d] * area[i * values + d];
            for (size_t i = 0; i < first_link; i++) heats += ohms_of[i].real() * a.amps.back()[cells.size() * values + i] * a.amps.back()[cells.size() * values + i];
            a.leaks.push_back({std::abs((swings - heats).real()), std::abs(heats.imag())});
            const std::vector<C> of = potential(volts.back());
            a.volts.push_back({});
            for (const Share& pin : at_pin) { C v = 0; for (const auto& [i, w] : pin) for (const auto& [u, q] : made[i]) v += w * q * of[u]; a.volts.back().push_back(v); }
            a.through.emplace_back(a.amps.back().end() - std::ptrdiff_t(ohms.size()), a.amps.back().end());
        }
        for (size_t s = 0; s < states; s++) for (size_t q = 0; q < states; q++) {
            C sum = 0;
            for (size_t i = 0; i < count.size(); i++) sum += volts[s][i] * a.amps[q][i] * area[i];
            a.ohm.push_back(sum);
            C then = 0;
            for (size_t i = 0; i < count.size(); i++) then += before[s].second[i] * before[q].first[i] * area[i];
            const double least = std::sqrt(loose[s] * loose[q]);
            a.open.push_back(C(std::max(least, std::abs((sum - then).real())), std::max(least, std::abs((sum - then).imag()))));
        }
        for (size_t s = 0; s < states; s++) {
            const std::vector<C> k = at_corners([&](size_t i, size_t d) { return a.amps[s][i * values + d]; }), e = at_corners([&](size_t i, size_t d) { return volts[s][i * values + d]; });
            a.within.emplace_back(cells.size());
            for (size_t i = 0; i < cells.size(); i++) for (int c : corner_of[i]) for (size_t d : {0, 1}) {
                const C amps = k[2 * size_t(c) + d] - a.amps[s][i * values + d], drives = e[2 * size_t(c) + d] - volts[s][i * values + d];
                a.within.back()[i] += amps * (2. * drives - own[i].even * amps) * (cells[i].full * cells[i].side * cells[i].side / 12);
            }
        }
        a.ms_rounds = now() - t1;
        for (const C& z : a.ohm) if (!std::isfinite(z.real()) || !std::isfinite(z.imag())) throw std::runtime_error("the calculation gave no number. That is a fault of ours: please tell us which board and question");
        return a;
    }

    // Both faces of the copper apart at every frequency from now on, so that answers at different ones can be put together
    void keep_faces() { both_faces = true; }
    // Answers at a few frequencies hold those at all others between them: the currents there are a mixture, the one that leaves no volts round any loop made of them.
    struct Family {
        struct One { Values amps; Felt felt; };
        std::vector<One> first, loops;        // the currents of each state at one frequency; and others that only go round: what those of other frequencies differ from it, and what was left over
        std::vector<C> parts;
        void learn(Answer& a) {               // an answer that was told to remember
            parts = a.parts;
            const bool is_first = first.empty();
            for (size_t s = 0; s < a.amps.size(); s++) {
                if (is_first) { first.push_back({a.amps[s], a.felt.at(s)}); continue; }
                One o{a.amps[s], a.felt.at(s)};
                for (size_t i = 0; i < o.amps.size(); i++) o.amps[i] -= first[s].amps[i];
                for (size_t i = 0; i < o.felt.cells.size(); i++) o.felt.cells[i] -= first[s].felt.cells[i];
                for (size_t i = 0; i < o.felt.posts.size(); i++) o.felt.posts[i] -= first[s].felt.posts[i];
                loops.push_back(std::move(o));
            }
        }
    };
    // ohm at another frequency. `enough`: how far off all of it may be, and `ohms`, how far those alone. `off`: how far they can be: the volts that are left round other loops, times the current that
    // those would drive, five times over: that takes each to feel the others as much as all do on average, and where they do less, more current flows. As long as that is too much, what is left becomes one more loop for each state. That costs one sum over all cells, a new answer dozens of them.
    struct Between { double volts, ohms; };
    std::vector<C> between(Family& all, double hertz, Between enough, Between& off) {
        begin(hertz, all.parts);
        std::vector<Values> volts;            // of the states, then of the loops
        std::vector<std::vector<C>> each;     // each[i][j], j up to i: volts of i times amps of j
        std::vector<C> ohm(states * states);
        const size_t known = all.loops.size();
        const auto amps = [&](size_t i) -> Values& { return i < states ? all.first[i].amps : all.loops[i - states].amps; };
        const auto at = [&](size_t i, size_t j) { return j <= i ? each[i][j] : each[j][i]; };
        for (int round = 0;; round++) {
            const size_t had = volts.size(), many = states + all.loops.size(), loops = all.loops.size(), wide = loops + states;
            for (size_t i = had; i < many; i++) volts.push_back(field_of(amps(i), i < states ? &all.first[i].felt : &all.loops[i - states].felt));
            each.resize(many);
            team.run(int(many - had), [&](int k) { const size_t i = had + size_t(k); each[i].resize(i + 1); for (size_t j = 0; j <= i; j++) { C sum = 0; const Values &u = volts[i], &v = amps(j); for (size_t c = 0; c < count.size(); c++) sum += u[c] * v[c] * area[c]; each[i][j] = sum; } });
            std::vector<C> m(loops * wide);
            for (size_t i = 0; i < loops; i++) { for (size_t j = 0; j < loops; j++) m[i * wide + j] = at(states + i, states + j); for (size_t s = 0; s < states; s++) m[i * wide + loops + s] = -at(states + i, s); }
            std::vector<double> size(loops);
            for (size_t i = 0; i < loops; i++) size[i] = std::abs(m[i * wide + i]);
            std::vector<char> done(loops, 0);
            for (size_t turn = 0; turn < loops; turn++) {  // the largest that is left first; what is nothing but a mixture of the others is left out
                size_t p = loops; double most = 1e-9;
                for (size_t i = 0; i < loops; i++) if (!done[i] && size[i] > 0 && std::abs(m[i * wide + i]) / size[i] > most) { most = std::abs(m[i * wide + i]) / size[i]; p = i; }
                if (p == loops) break;
                done[p] = 1;
                const C one = 1. / m[p * wide + p];
                for (size_t j = 0; j < wide; j++) m[p * wide + j] *= one;
                for (size_t i = 0; i < loops; i++) if (i != p) { const C q = m[i * wide + p]; if (q != 0.) for (size_t j = 0; j < wide; j++) m[i * wide + j] -= q * m[p * wide + j]; }
            }
            for (size_t s = 0; s < states; s++) for (size_t t = 0; t < states; t++) {
                C sum = at(s, t);
                for (size_t i = 0; i < loops; i++) if (done[i]) sum += m[i * wide + loops + t] * at(states + i, s);
                ohm[s * states + t] = sum;
            }
            off = {0, 0};
            std::vector<Family::One> rest;
            for (size_t t = 0; t < states; t++) {
                Values e = volts[t];
                for (size_t i = 0; i < loops; i++) if (done[i]) more(e, m[i * wide + loops + t], volts[states + i]);
                e = project(std::move(e));
                const double own = dot(e, e).real();
                if (!(own > 0)) continue;
                for (C& c : e) c /= std::sqrt(own);
                Family::One o{std::move(e), {}};
                const Values f = field_of(o.amps, &o.felt);
                C drives = 0;
                for (size_t k = 0; k < count.size(); k++) drives += std::conj(o.amps[k]) * f[k] * area[k];
                const double wrong = 5 * own / std::abs(drives);
                const C z = ohm[t * states + t];
                off = {std::max(off.volts, wrong / std::abs(z)), std::max(off.ohms, wrong / std::abs(z.real()))};
                rest.push_back(std::move(o));
            }
            if ((off.volts < enough.volts && off.ohms < enough.ohms) || round == 40) {
                if (loops == known) return ohm;
                // Of the loops that were made here only their mixture for each state is kept: there would soon be too many
                std::vector<Family::One> mixed(states);
                team.run(int(states), [&](int t) {
                    Family::One& o = mixed[size_t(t)];
                    o = {Values(count.size()), {std::vector<double>(all.first[0].felt.cells.size()), std::vector<C>(all.first[0].felt.posts.size())}};
                    for (size_t i = 0; i < loops; i++) if (done[i]) {
                        const C c = m[i * wide + loops + size_t(t)];
                        const Family::One& from = all.loops[i];
                        for (size_t k = 0; k < o.amps.size(); k++) o.amps[k] += c * from.amps[k];
                        for (size_t k = 0; k + 1 < o.felt.cells.size(); k += 2) { const C v = c * C(from.felt.cells[k], from.felt.cells[k + 1]); o.felt.cells[k] += v.real(); o.felt.cells[k + 1] += v.imag(); }
                        for (size_t k = 0; k < o.felt.posts.size(); k++) o.felt.posts[k] += c * from.felt.posts[k];
                    }
                });
                all.loops.resize(known);
                for (Family::One& o : mixed) all.loops.push_back(std::move(o));
                return ohm;
            }
            for (Family::One& o : rest) all.loops.push_back(std::move(o));
        }
    }

    // How much each cell adds to what may be wrong with ohm[state][state]: the current in it is taken as even, and it isn't. How much it changes from cell to cell shows what is left out,
    // and that takes volts to drive: for the copper, and for its own field, which reaches as far as the cell is large.
    // `of_heat`: the same for the ohms alone, in watts. They hang on how the current crowds together near an edge, and that number was learnt from strips with no other copper closer by
    // than a cell is large.
    // `left`: watts that smaller cells don't make surer, in all: in a track about as thick as it is wide the current goes down its sides, and two flat faces can't show that
    std::vector<double> doubt(const Answer& a, size_t state, std::vector<double>& of_heat, double& left) const {
        const std::vector<C>& k = a.amps[state];
        const double omega = 2 * pi * a.hertz;
        std::vector<C> mean(2 * made.size()), more(a.values == 5 ? mean.size() : 0);
        std::vector<double> weigh(made.size(), 0);
        for (size_t i = 0; i < cells.size(); i++) for (int c : cells[i].corner) {
            const double area = cells[i].full * cells[i].side * cells[i].side;
            weigh[size_t(c)] += area;
            for (int d : {0, 1}) mean[2 * size_t(c) + d] += area * k[i * a.values + d];
            if (a.values == 5) for (int d : {0, 1}) more[2 * size_t(c) + d] += area * k[i * a.values + 3 + d];
        }
        // of all cells at a corner: the edge that faces most the other way of the first one
        std::vector<char> beside_edge(made.size(), 0);  // corners of cells with a free edge
        for (const Cell& q : cells) if (length(q.out) > 0.1 && !q.wall) for (int c : q.corner) beside_edge[size_t(c)] = 1;
        // (A cell that shares its current with a sliver has the edge of that one)
        std::vector<Vec> first(made.size(), Vec{0, 0}), facing(made.size(), Vec{0, 0}), edge_of(cells.size());
        for (size_t i = 0; i < cells.size(); i++) edge_of[i] = cells[i].out;
        for (const Group& g : groups) { Vec all{0, 0}; for (int i : g.member) all = all + cells[size_t(i)].out; for (int i : g.member) edge_of[size_t(i)] = all; }
        for (size_t i = 0; i < cells.size(); i++) if (const Vec out = edge_of[i]; length(out) > 0.1) for (int c : cells[i].corner) {
            Vec &f = first[size_t(c)], &o = facing[size_t(c)];
            if (f.x == 0 && f.y == 0) f = out;
            else if (f.x * out.x + f.y * out.y < f.x * o.x + f.y * o.y) o = out;
        }
        std::vector<char> used(board.layers.size(), 0);
        for (const Cell& q : cells) used[size_t(q.layer)] = 1;
        std::vector<double> clear(used.size(), 1e9), sheet, between_faces;  // to the nearest copper on another layer, and the ohms of a square at this frequency: for what flows in it, and for what its two faces have the other way round
        for (size_t l = 0; l < used.size(); l++) {
            for (size_t m = 0; m < used.size(); m++) if (m != l && used[m]) clear[l] = std::min(clear[l], std::max(0.01, std::abs(height[l] - height[m]) - (board.thick[l] + board.thick[m]) / 2));
            const C g = std::sqrt(C(0, omega) * mu * material.copper);
            sheet.push_back((g / material.copper / std::tanh(g * board.thick[l] / 2.) / 2.).real());
            between_faces.push_back((1. / (material.copper / g / std::tanh(g * board.thick[l] / 2.) - 2. / (C(0, omega) * mu * board.thick[l])) / 2.).real());
        }
        // One cell that shares its current with slivers on both of its sides: too little room between the two edges for what an edge adds
        std::vector<char> narrow(cells.size(), 0);
        for (const Group& g : groups) for (size_t m = 1; m < g.member.size(); m++) for (size_t o = 1; o < m; o++) {
            const Vec a = cells[size_t(g.member[m])].out, c = cells[size_t(g.member[o])].out;
            if (a.x * c.x + a.y * c.y < -0.3 * length(a) * length(c)) for (int i : g.member) narrow[size_t(i)] = 1;
        }
        std::vector<double> all(cells.size());
        of_heat.assign(cells.size(), 0);
        left = 0;
        const std::vector<float>& behind_edge = across_copper();
        // How much of what changes from cell to cell asks for smaller cells because of the ohms: as far as parts have the volts of this state. Where the copper has them, they ask for those already.
        // (And most of it is in the answer, see sharpened: so never all of it)
        const double parts = in_parts(a, state), asks = kWorth * parts / (parts + std::abs(a.copper[state]) + 1e-300);
        for (size_t i = 0; i < cells.size(); i++) {
            const Cell& q = cells[i];
            double apart = 0;
            for (int c : q.corner) for (int d : {0, 1}) apart += std::norm(mean[2 * size_t(c) + d] / weigh[size_t(c)] - k[i * a.values + d]) / 4;
            const double square = std::norm(k[i * a.values]) + std::norm(k[i * a.values + 1]), skins = board.thick[q.layer] * std::sqrt(omega * mu * material.copper / 2);
            // Round a via that goes through a plane its field drives current out on one face and back on the other, the more the closer. No current goes past there, so only that tells of it: in cells of 0.5 mm it had
            // twice the heat, and a supply loop 5% too many ohms
            if (a.values == 5) { double other = 0; for (int c : q.corner) for (int d : {0, 1}) other += std::norm(more[2 * size_t(c) + d] / weigh[size_t(c)] - k[i * a.values + 3 + d]) / 4; of_heat[i] += kSpread * other * q.full * q.side * q.side * between_faces[size_t(q.layer)]; }
            if (q.edge[0] + q.edge[2] > 0.1 && !q.wall) {
                double near = 0.1 * std::min(3., q.side / clear[size_t(q.layer)]);
                // An edge almost along the lattice crosses a cell's border only once in many cells, and between two such places each cell sees another strip of copper: strips at 2 to 5 degrees were up to 5% off
                if (q.lean > 0.01 && q.lean < 0.2) near += 0.15;
                // Another edge across a gap: the current of both crowds there, as far as both have any. With five cells in the gap the ohms were up to 7% off, with ten 1%
                if (const auto& [other, away] = across_gap(i); other >= 0) { const C* const o = &k[size_t(other) * a.values]; near += kFacing * std::min(1., q.side / away) * std::min(1., std::sqrt((std::norm(o[0]) + std::norm(o[1])) / std::max(square, 1e-300))); }
                const double heat = q.full * q.side * q.side * sheet[size_t(q.layer)] * square * std::min(1., skins);
                of_heat[i] += heat * near;
                // 5 to 8% too low from as wide as thick on, and up to 20% at an angle; from 1.5 times on within 3%
                const double narrow_by = std::clamp(1.6 - behind_edge[i] / board.thick[size_t(q.layer)], 0., 0.6);
                if (narrow_by > 0) left += narrow_by * (q.lean > 0.01 ? 0.15 : 0.11) * sheet[size_t(q.layer)] * square * std::min(1., skins) * (q.edge[0] + q.edge[2]) * q.side * behind_edge[i] / 2;
            }
            if (narrow[i]) of_heat[i] += 0.2 * q.full * q.side * q.side * sheet[size_t(q.layer)] * square * std::min(1., skins);  // three cells across a track were 15% off
            all[i] = apart * q.full * q.side * q.side / (material.copper * board.thick[q.layer]) + std::abs(a.within[state][i]);
            // (What the other edge of a narrow track adds and isn't in the answer. In copper as thick as the track is wide no cell is small enough for it: 10 to 20% of the henries were missing, without a word)
            if (behind_edge[i] > 0 && !q.wall && skins < 2.83) all[i] += (1 - seen_across(i)) * std::abs(from_across(i, omega)) / std::max(q.full, 0.1) * (q.edge[0] + q.edge[2]) * square * q.full * q.side * q.side;
            // That it changes from cell to cell costs ohms as well, and a capacitor or a coil in the loop may have so many volts that nobody would see it among those
            // (At an edge and right beside it always does once the copper is a skin depth thick, and what that adds was learnt. The rim of a hole whose wall goes on is no edge: there it spreads out)
            const bool edge = !q.wall && std::any_of(std::begin(q.corner), std::end(q.corner), [&](int c) { return beside_edge[size_t(c)]; });
            const double spread = (edge ? std::max(0., 1 - skins) : 1) * kSpread * apart * q.full * q.side * q.side * sheet[size_t(q.layer)];
            of_heat[i] += spread * asks; left += spread * (1 - asks);
            // What an edge adds was learnt with the current along it. Round the end of a slot, or a corner that points into the copper, it turns, and crowds far more than that: what goes straight at an edge or away from it tells
            if (edge) {
                Vec n = edge_of[i];
                for (int c : q.corner) if (length(n) < 0.1) n = first[size_t(c)];
                // (Along a track at an angle to the cells, a little of it does too: so its part in all of the current counts twice)
                if (const double one = length(n); one > 0.1 && square > 0) { const double turns = std::norm((k[i * a.values] * n.x + k[i * a.values + 1] * n.y) / one); of_heat[i] += kTurn * turns * turns / square * q.full * q.side * q.side * sheet[size_t(q.layer)] * std::min(1., skins); }
            }
            // Copper narrower than the cell, with an edge on both sides or in two cells that are both mostly empty: its current is taken as spread over the whole square. And copper of
            // two cells wide: what an edge adds was learnt with more of them between the two edges
            const double edges = q.edge[0] + q.edge[2], one = length(edge_of[i]);
            double few = (edges > 0.5 && length(q.out) < 0.5 * edges) || (q.full < kSliver && !joined[i]) ? 0.3 - std::log(q.full) : 0;
            if (narrow[i]) few = 0.2;
            double two = behind_edge[i] > 0 && !q.wall && behind_edge[i] < 2.25 * q.side ? 0.1 : 0;  // no wider than that, with two halves and a whole one across: up to 3% too high
            if (!few && one > 0.1) for (int c : q.corner) for (Vec o : {first[size_t(c)], facing[size_t(c)]}) if (edge_of[i].x * o.x + edge_of[i].y * o.y < -0.3 * one * one) few = two = 0.2;
            of_heat[i] += two * q.full * q.side * q.side * sheet[size_t(q.layer)] * square * std::min(1., skins);  // those two have the same current, so it can't crowd at their edges: the ohms were up to 12% too low
            if (few > 0) all[i] += omega * mu / (2 * pi) * few * square * q.full * q.full * q.side * q.side * q.side;
        }
        // That way in is known for copper all round it. Close to a rim, or where much flows past, it is another one
        for (const Entry& in : entries) {
            const double heat = kEntry * in.ohms * sheet[size_t(in.layer)] * std::norm(k[cells.size() * size_t(a.values) + size_t(in.branch)]);
            for (const auto& [i, part] : in.cells) of_heat[size_t(i)] += part * heat;
        }
        // Copper of two nets in one square: each is taken for spread over all of it, as if they lay in each other
        list();
        for (size_t p = 0; p < listed.size(); p++) for (size_t r = p + 1; r < listed.size() && listed[r].first == listed[p].first; r++) {
            const size_t i = size_t(listed[p].second), j = size_t(listed[r].second);
            const Cell& c = cells[i];
            const double both = std::sqrt((std::norm(k[i * a.values]) + std::norm(k[i * a.values + 1])) * (std::norm(k[j * a.values]) + std::norm(k[j * a.values + 1])));
            const double wrong = omega * mu / (4 * pi) * self[size_t(c.layer)].at(c.level).flat * c.full * cells[j].full * c.side * c.side * both;
            all[i] += wrong; all[j] += wrong;
        }
        const std::vector<double> hidden = unseen(k, a.values);
        for (size_t i = 0; i < cells.size(); i++) all[i] += omega * mu / (2 * pi) * kUnseen * hidden[i];
        return all;
    }
    // What the smaller cells of other copper, above, below or beside it, carry changes within a larger one: under a track the current of a plane comes back in a strip as wide as the track. A cell wider than that can't show it, and
    // its neighbours carry about the same, so nothing else tells. In A^2 mm: how much that current differs from its mean over the cell, squared, times the width over which it could be answered.
    // Layers add up as they are seen from there, for behind a plane that carries the current back there is nothing left to answer.
    std::vector<double> unseen(const std::vector<C>& k, int values) const {
        if (!looked) {
            looked = true;
            struct Hash { size_t operator()(uint64_t v) const { return size_t(v * 0x9E3779B97F4A7C15ull >> 13); } };
            const auto key = [](int layer, int level, int64_t x, int64_t y) { return uint64_t(layer) << 58 ^ uint64_t(level) << 53 ^ uint64_t(x & 0x3ffffff) << 26 ^ uint64_t(y & 0x3ffffff); };
            std::unordered_map<uint64_t, int, Hash> at;
            std::vector<unsigned> levels(board.layers.size(), 0);
            std::vector<int> next(cells.size(), -1);  // several nets can have copper in the same square
            for (size_t i = 0; i < cells.size(); i++) { const Cell& c = cells[i]; const auto [f, is_new] = at.try_emplace(key(c.layer, c.level, std::lround(c.x / c.side), std::lround(c.y / c.side)), int(i)); if (!is_new) { next[i] = f->second; f->second = int(i); } levels[size_t(c.layer)] |= 1u << c.level; }
            for (size_t j = 0; j < cells.size(); j++) for (size_t l = 0; l < levels.size(); l++) if (const Cell& c = cells[j]; levels[l]) {
                const int64_t x = std::lround(c.x / c.side), y = std::lround(c.y / c.side);
                for (int up = 1; up <= c.level; up++) if (levels[l] >> (c.level - up) & 1) if (const auto f = at.find(key(int(l), c.level - up, x >> up, y >> up)); f != at.end()) {
                    const double side = cells[size_t(f->second)].side, seen = std::exp(-pi * std::abs(height[l] - height[size_t(c.layer)]) / side);
                    if (seen > 0.02) for (int i = f->second; i >= 0; i = next[size_t(i)]) behind.push_back({i, int(j), float(seen)});
                    if (int(l) != c.layer) break;  // on its own layer a net can have larger cells still in the same place
                }
            }
            std::sort(behind.begin(), behind.end(), [](const Over& a, const Over& b) { return a.larger < b.larger; });
        }
        std::vector<double> all(cells.size(), 0);
        for (size_t from = 0, to; from < behind.size(); from = to) {
            const Cell& q = cells[size_t(behind[from].larger)];
            const double part = q.side / 4;
            C has[16][2] = {};
            for (to = from; to < behind.size() && behind[to].larger == behind[from].larger; to++) {
                const Cell& c = cells[size_t(behind[to].smaller)];
                const int x = std::clamp(int((c.x + c.side * 1e-6 - q.x) / part), 0, 3), y = std::clamp(int((c.y + c.side * 1e-6 - q.y) / part), 0, 3), wide = c.side > 1.5 * part ? 2 : 1;
                const double much = behind[to].seen * (wide > 1 ? c.full : c.full * c.side * c.side / (part * part));
                for (int v = y; v < std::min(4, y + wide); v++) for (int u = x; u < std::min(4, x + wide); u++) for (int d : {0, 1}) has[4 * v + u][d] += k[size_t(behind[to].smaller) * values + d] * much;
            }
            for (int d : {0, 1}) { C mean = 0; double square = 0; for (const auto& h : has) { mean += h[d] / 16.; square += std::norm(h[d]); } all[size_t(behind[from].larger)] += std::max(0., square - 16 * std::norm(mean)) * part * part * q.side * q.full; }
        }
        return all;
    }

    // Which cell lies at a place of a layer, or -1
    std::function<int(int, Vec)> places() const {
        auto of = std::make_shared<std::map<int, std::unordered_map<uint64_t, int>>>();  // of each level, by layer and place
        const auto key = [](int layer, int64_t x, int64_t y) { return uint64_t(layer) << 58 | (uint64_t(x) & 0x1fffffff) << 29 | (uint64_t(y) & 0x1fffffff); };
        for (size_t k = 0; k < cells.size(); k++) { const Cell& c = cells[k]; (*of)[c.level][key(c.layer, std::llround(c.x / c.side), std::llround(c.y / c.side))] = int(k); }
        return [of, key, this](int layer, Vec p) {
            for (const auto& [level, at] : *of) { const double side = largest / std::exp2(level); if (const auto f = at.find(key(layer, std::int64_t(std::floor(p.x / side)), std::int64_t(std::floor(p.y / side)))); f != at.end()) return f->second; }
            return -1;
        };
    }
    // How wide the copper is behind each edge, straight across to the other one, mm. Further than an edge is felt (edge.hpp) nobody looks
    const std::vector<float>& across_copper() const {
        if (wide.empty()) {
            const auto at_place = places();
            wide.assign(cells.size(), 0);
            team.split(int64_t(cells.size()), 256, [&](int64_t from, int64_t to) {
                for (int64_t k = from; k < to; k++) {
                    const Cell& c = cells[size_t(k)];
                    if (!(length(c.out) > 0.1)) continue;
                    const Vec n = c.out * (-1 / length(c.out)), start{c.x + c.side / 2, c.y + c.side / 2};
                    const double step = c.side / 2, most = std::min(24., std::max(8., 12 * c.side / board.thick[c.layer])) * board.thick[c.layer];
                    double all = c.full * c.side / 2;  // the half of it that lies towards the edge
                    for (double in = step / 2; all < most; in += step) {
                        const int hit = at_place(c.layer, start + n * in);
                        if (hit < 0 || cells[size_t(hit)].net != c.net) break;
                        all += cells[size_t(hit)].full * step;
                    }
                    wide[size_t(k)] = float(std::min(all, most));
                }
            });
        }
        return wide;
    }

    // What the other edge of a narrow track adds at this one, in volts for each A/mm
    C from_across(size_t i, double omega) const {
        const Cell& c = cells[i];
        const double t = board.thick[c.layer], depths = t * std::sqrt(omega * mu * material.copper / 2);
        return (narrow_edge(wide[i] / t, depths) - narrow_edge(std::clamp(12 * c.side / t, 8., 24.), depths)) * (omega * mu * t * t / c.side);
    }
    // And how much of that is used: with two or three cells across, what a cell that is only partly copper does to the other edge is as large, the other way round. What isn't used is in doubt
    double seen_across(size_t i) const { return std::clamp((wide[i] / cells[i].side - 2) / 2, 0., 1.); }

    // Across the gap from this edge, within ten cells: the cell of copper there on the same layer, and how far away it is
    std::pair<int, double> across_gap(size_t i) const {
        if (facing.empty()) {
            const auto at_place = places();
            facing.assign(cells.size(), {-1, 0});
            team.split(int64_t(cells.size()), 256, [&](int64_t from, int64_t to) {
                for (int64_t k = from; k < to; k++) {
                    const Cell& c = cells[size_t(k)];
                    if (!(length(c.out) > 0.1)) continue;
                    const Vec n = c.out * (1 / length(c.out)), start{c.x + c.side / 2, c.y + c.side / 2};
                    bool left = false;  // out of the own copper
                    for (double far = c.side / 2; far < 10.5 * c.side; far += c.side / 2) {
                        const Vec p = start + n * far;
                        const int hit = at_place(c.layer, p);
                        if (hit < 0) left = true;
                        else if (left || cells[size_t(hit)].net != c.net) { if (cells[size_t(hit)].full > 0.3) { facing[size_t(k)] = {hit, std::max(far - c.side * c.full / 2, c.side / 2)}; break; } }
                    }
                }
            });
        }
        return facing[i];
    }

    // How many times its steady ohms the wall of a tube has, with the field outside of it and none inside, and a round wire. With the henries of the field in the copper. mm, siemens/mm, 2 pi hertz
    // Of the tube `r` is the inside. Flat copper has a formula; how much a round wall differs from that comes from following both from the inside out in small steps: y is the slope of the volts over the
    // volts, times the radius
    static C in_a_tube(double r, double wall, double siemens, double omega) {
        const C g2(0, omega * mu * siemens), g = std::sqrt(g2);
        const int steps = 8 + int(4 * std::abs(g) * wall);
        const double h = wall / steps, b = r + wall / 2;
        const auto outside = [&](bool round) {
            C y = 0;
            const auto rate = [&](double in, C v) { const double at = round ? r + in : b; return g2 * at - v * v / at; };
            for (int i = 0; i < steps; i++) { const double in = i * h; const C k1 = rate(in, y), k2 = rate(in + h / 2, y + h / 2 * k1), k3 = rate(in + h / 2, y + h / 2 * k2), k4 = rate(in + h, y + h * k3); y += h / 6 * (k1 + 2. * k2 + 2. * k3 + k4); }
            return y;
        };
        return g * wall / std::tanh(g * wall) * (outside(false) / outside(true));
    }
    static C in_a_wire(double r, double siemens, double omega) {
        const C z = std::sqrt(C(0, -omega * mu * siemens)) * r;
        C tail = 0;  // Bessel's J1/J0 as a continued fraction
        for (int n = 60 + int(2 * std::abs(z)); n >= 1; n--) tail = 1. / (2. * n / z - tail);
        return z / 2. / tail;
    }

    // What a part, or a via as a chain of branches, does in a state, and what the state's ohms become when it changes. From one more try, without solving again.
    struct Hand {
        C first, second;  // the volts it takes itself (as ohm[state][state] counts them), and what those would drive through itself and everything else
        // How much there is more when its own ohms grow by `x` of what they are. For one branch that is exact, for a chain nearly so
        C more(C x) const { return first * x / (1. + x * second / first); }
        C gone() const { return first * first / second; }
        bool only_way = false;  // without it the current can't come back
    };
    std::vector<int> link(size_t part) const { return {int(first_link + part)}; }
    std::vector<int> tubes(const Via& v) const {
        std::vector<int> all;
        for (int i : pipes) if (!branches[size_t(i)].solid && length(branches[size_t(i)].at - v.at) < 1e-6) all.push_back(i);
        return all;
    }
    C first_of(const Answer& a, size_t state, const std::vector<int>& chain) const {
        C sum = 0;
        for (int i : chain) { const C k = a.amps[state][cells.size() * size_t(a.values) + size_t(i)]; sum += k * k * own_ohms(a, i); }
        return sum;
    }
    Hand hand(const Answer& a, size_t state, const std::vector<int>& chain, double certain = 3e-3) {
        if (w != 2 * pi * a.hertz || impedance != a.parts) begin(a.hertz, a.parts);
        Values volts(count.size());
        const size_t at = cells.size() * size_t(values);
        for (int i : chain) volts[at + size_t(i)] = a.amps[state][at + size_t(i)] * own_ohms(a, i);
        Hand h{first_of(a, state, chain), 0};
        double all = 0;
        for (int i : chain) all += std::norm(volts[at + size_t(i)]) / weight[at + size_t(i)] * area[at + size_t(i)];
        int rounds = 0;
        const Values start = project(volts);
        if (!(dot(start, start).real() > 1e-12 * all)) { h.only_way = true; return h; }
        const Values amps = improve(Values(count.size()), certain, rounds, &start);
        for (int i : chain) h.second += amps[at + size_t(i)] * volts[at + size_t(i)];
        return h;
    }
    // A second via `apart` mm beside it takes half of the current: how much its own ohms grow, below 0
    C beside(const Answer& a, const std::vector<int>& chain, double apart) const {
        C own = 0, both = 0;
        for (int i : chain) { own += own_ohms(a, i); both += C(0, 2 * pi * a.hertz * henries(apart, height[branches[size_t(i)].from], height[branches[size_t(i)].to], height[branches[size_t(i)].from], height[branches[size_t(i)].to])); }
        return (both / own - 1.) / 2.;
    }

    // Volts times amps in all parts, however they swing
    double in_parts(const Answer& a, size_t state) const {
        double sum = 0;
        for (size_t k = 0; k < a.parts.size(); k++) sum += std::norm(a.through[state][k]) * std::abs(a.parts[k]);
        return sum;
    }

    // Volts times amps in each cell, then in each branch: which part of ohm[state][state] lies where. (With the state as at() left it.)
    std::vector<C> parts_of(const Answer& a, size_t state) {
        const Values volts = field_of(a.amps[state]);
        std::vector<C> all(cells.size() + branches.size());
        for (size_t i = 0; i < cells.size(); i++) for (int v = 0; v < values; v++) all[i] += volts[i * values + v] * a.amps[state][i * values + v] * area[i * values + v];
        for (size_t i = 0; i < branches.size(); i++) all[cells.size() + i] = volts[cells.size() * values + i] * a.amps[state][cells.size() * values + i];
        return all;
    }

    // The current of a net along a -> along, through the width from a to `across`, on all layers together or on one: the mean over the length
    C flow(const Answer& a, int state, int net, Vec from, Vec along, Vec across, int layer = -1) const {
        const Vec u = (along - from) * (1 / length(along - from)), v = (across - from) * (1 / length(across - from));
        const double l = length(along - from), w = length(across - from);
        C sum = 0;
        for (size_t i = 0; i < cells.size(); i++) if (const Cell& c = cells[i]; c.net == net && (layer < 0 || layer == c.layer)) {
            const Vec m = Vec{c.x + c.side / 2, c.y + c.side / 2} - from;
            const double p = m.x * u.x + m.y * u.y, q = m.x * v.x + m.y * v.y, far = 0.7072 * c.side;
            if (p < -far || p > l + far || q < -far || q > w + far) continue;
            double in = 1;
            if (p < far || p > l - far || q < far || q > w - far) {  // on the border: count points
                int n = 0;
                for (int j = 0; j < 16; j++) for (int k = 0; k < 16; k++) { const Vec o = m + Vec{(j - 7.5) / 16, (k - 7.5) / 16} * c.side; const double pp = o.x * u.x + o.y * u.y, qq = o.x * v.x + o.y * v.y; n += pp > 0 && pp < l && qq > 0 && qq < w; }
                in = n / 256.;
            }
            const C *k = &a.amps[state][i * a.values];
            sum += (k[0] * u.x + k[1] * u.y) * (in * c.full * c.side * c.side);
        }
        return sum / l;
    }

private:
    using Share = std::vector<std::pair<int, double>>;
    static constexpr double pi = 3.14159265358979323846, mu = 4e-10 * pi;  // mu0 in H/mm
    static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    struct Together {                // corners of all nets, while they are put together
        std::vector<Share> tied;     // each corner as a mixture of others: small cells hang on large ones
        std::vector<int> group;      // which hang together
        std::vector<Vec> at;
        std::vector<std::vector<std::pair<int, double>>> flow;  // of each state: amperes into corners
        int root(int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; }
        void join(int a, int b) { group[root(a)] = root(b); }
    };

    // A point outside of the board is a corner of no cell
    void outside(const Driven& d, Together& t) {
        t.flow.resize(states);
        for (size_t p = 0; p < d.pins.size(); p++) {
            const int i = int(t.tied.size());
            t.tied.push_back({{i, 1.}}); t.group.push_back(i); t.at.push_back({0, 0});
            at_pin.push_back({{i, 1.}}); name.push_back(d.pins[p].name);
            for (size_t s = 0; s < states; s++) t.flow[s].push_back({i, d.amps[s][p]});
        }
    }
    void add(const Driven& d, int k, double h, const Size& size, int most, Together& t) {
        if (d.amps.size() != states) throw std::logic_error("each net needs its currents in every state");
        Cells::Wish wish{[&](int l, Vec at) { return size(k, l, at); }, most};
        const NetCopper copper = copper_of(board, d.net);
        std::vector<unsigned char> level;
        {
            const Cells first(board, d.net, copper, h, {}, {}, &team);
            level = first.level;
            const double tile = Cells::kTile * h;
            for (int l = 0, i = 0; l < int(board.layers.size()); l++) for (int y = 0; y < first.ny; y++) for (int x = 0; x < first.nx; x++, i++) {
                double least = 1e9;
                // (a wish stands in a square of 0.25 mm at least, or as wide as the largest cell)
                const int points = std::clamp(int(std::ceil(tile / std::min(h, 0.25))) * 2, 4, 64);
                for (int j = 0; j <= points; j++) for (int m = 0; m <= points; m++) least = std::min(least, wish.cell(l, first.origin + Vec{x + double(m) / points, y + double(j) / points} * tile));
                // what happens at an edge is known down to cells of a quarter of the copper's thickness, and smaller ones bring nothing
                level[i] = (unsigned char)std::clamp(int(std::ceil(std::log2(h / least) - 1e-9)), 0, std::clamp(int(std::floor(std::log2(h / (kSmallest * board.thick[size_t(l)])))), 0, 7));
            }
        }
        const Cells c(board, d.net, copper, h, d.pins, level, &team, material, false, &wish);
        // Where the wall of a plated hole joins this copper, by squares of 1 mm
        std::map<std::array<int, 3>, std::vector<std::pair<Vec, double>>> walls;
        std::vector<double> ring(c.rims.size(), 0);  // of each rim: how wide its hole is
        for (const Cells::Joint& j : c.joints) if (j.via >= 0 || j.pad >= 0) {
            const Vec at = j.via >= 0 ? board.vias[j.via].at : board.pads[j.pad].hole.at[0];
            const double wide = j.via >= 0 ? board.vias[j.via].r : board.pads[j.pad].hole.r;
            for (int r : {j.a, j.b}) { walls[{c.rims[r].layer, int(std::floor(at.x)), int(std::floor(at.y))}].push_back({at, wide}); ring[r] = wide; }
        }
        const auto at_wall = [&](const Cell& q) {
            const Vec mid{q.x + q.side / 2, q.y + q.side / 2};
            const int reach = 1 + int(std::ceil(q.side));
            for (int y = -reach; y <= reach; y++) for (int x = -reach; x <= reach; x++) if (const auto near = walls.find({q.layer, int(std::floor(mid.x)) + x, int(std::floor(mid.y)) + y}); near != walls.end())
                for (const auto& [at, r] : near->second) { const Vec d = at - mid; if (std::abs(length(d) - r) < 0.75 * q.side && (q.out.x * d.x + q.out.y * d.y) > 0.7 * length(q.out) * length(d)) return true; }
            return false;
        };
        const int base = int(t.tied.size());
        t.tied.resize(base + c.corners); t.group.resize(base + c.corners); t.at.resize(base + c.corners);
        std::iota(t.group.begin() + base, t.group.end(), base);
        for (int i = 0; i < c.corners; i++) c.spread(i, 1, t.tied[base + i]);
        for (int i = 0; i < c.corners; i++) for (auto& [j, w] : t.tied[base + i]) { j += base; t.join(base + i, j); }
        std::vector<int> cell_of(c.pieces.size(), -1);
        for (const Cells::Element& e : c.elements) {
            const Cells::Piece& p = c.pieces[e.piece];
            cell_of[size_t(e.piece)] = int(cells.size());
            const double step = h / (1 << p.level), side = step * e.size;
            const Moments m = e.size > 1 ? Moments{1, .5, .5, 1. / 3, 1. / 3} : p.m;
            Cell q{};
            q.net = k; q.layer = p.layer; q.level = most + p.level - std::countr_zero(unsigned(e.size));
            q.x = c.origin.x + p.x * step; q.y = c.origin.y + p.y * step; q.side = side; q.full = std::max(m.a, 1e-6);
            q.mx = m.x / q.full; q.my = m.y / q.full; q.bend = std::max(m.xx - m.x * q.mx + m.yy - m.y * q.my, 1e-9);
            for (int i = 0; i < 3; i++) q.edge[i] = e.size > 1 ? 0 : p.edge[i];
            if (e.size == 1) q.out = {p.face[0], p.face[1]};
            if (!walls.empty() && length(q.out) > 0.1) q.wall = at_wall(q);
            for (int i = 0; i < 4; i++) { q.corner[i] = base + e.corner[i]; t.join(q.corner[0], q.corner[i]); t.at[q.corner[i]] = Vec{q.x + side * (i & 1), q.y + side * (i >> 1)}; }
            cells.push_back(q);
        }
        for (const Cells::Rim& r : c.rims) {
            const double wide = ring[size_t(&r - c.rims.data())];
            const int metal = base + r.hub;
            int hub = metal;  // where the copper round it holds on
            Entry in{-1, r.layer, 0, {}};
            double side = 0, all_in = 0;
            if (wide > 0) for (const Cells::Part& p : r.around.parts) if (const int i = cell_of[size_t(p.piece)]; i >= 0) { const double w = p.w[0] + p.w[1] + p.w[2] + p.w[3]; side += w * cells[size_t(i)].side; all_in += w; in.cells.push_back({i, w}); }
            if (all_in > 0) {
                side /= all_in;
                for (auto& [i, w] : in.cells) w /= all_in;
                // From the wall to the circle on which each corner takes its part, as seen by each other corner. Measured on vias in planes, in the middle of a cell, on its side and on its corner: within a tenth
                for (const auto& [i, a] : r.around.share) for (const auto& [j, b] : r.around.share) {
                    const Vec d = t.at[size_t(base + i)] - t.at[size_t(base + j)];
                    const double away = std::max({std::abs(d.x), std::abs(d.y), 0.25 * side});
                    in.ohms += a * b * std::log((i == j ? 0.075 * side : away * (1 + 0.28 * std::min(1., side * side / (away * away)))) / wide) / (2 * pi);
                }
                // (In cells not much larger than the hole its rim is there, and most of this with it)
                if (const double in_it = std::clamp(side / (2 * wide) - 1, 0., 1.); in.ohms * in_it > 0) {
                    hub = int(t.tied.size());  // between the metal and the copper, so that what only goes round the hole through its wall doesn't pass here
                    t.tied.push_back({{hub, 1.}}); t.group.push_back(hub); t.at.push_back(t.at[size_t(base + r.around.share[0].first)]);
                    t.join(hub, metal);
                    Branch q{{{hub, 1.}, {metal, -1.}}, 1e4 * material.copper * board.thick[r.layer], -1, -1, 0, {}};
                    q.crowd = in.ohms * in_it;
                    in.branch = int(branches.size());
                    branches.push_back(q); entries.push_back(std::move(in));
                }
            }
            for (const Cells::Part& p : r.around.parts) {
                const double all = p.w[0] + p.w[1] + p.w[2] + p.w[3];
                if (all <= 0 || !(r.siemens > 0)) continue;  // a ring that no copper goes straight into hangs on its corners alone
                Branch q{{}, r.siemens / r.around.all * all, -1, -1, 0, {}};
                q.ring = kRing * wide / (2 * pi) * r.around.all / all;  // as its ohms: a smaller piece of the rim has more of both
                for (int i = 0; i < 4; i++) q.ends.push_back({base + c.pieces[p.piece].corner[i], p.w[i] / all});
                q.ends.push_back({hub, -1.});
                branches.push_back(q);
            }
            Branch q{{}, r.tie(material.copper * board.thick[r.layer]) - r.siemens, -1, -1, 0, {}};
            for (const auto& [i, w] : r.around.share) { q.ends.push_back({base + i, w}); t.join(base + i, hub); }
            q.ends.push_back({hub, -1.});
            if (q.siemens > 0) branches.push_back(q);
            t.at[metal] = t.at[r.around.share.empty() ? base : base + r.around.share[0].first];
        }
        for (const Cells::Joint& j : c.joints) {
            const int a = base + c.rims[j.a].hub, b = base + c.rims[j.b].hub;
            Branch q{{{a, 1.}, {b, -1.}}, j.siemens, c.rims[j.a].layer, c.rims[j.b].layer, 0, {}};
            t.join(a, b);
            if (j.via >= 0) { q.r = board.vias[j.via].r; q.at = board.vias[j.via].at; }
            else if (j.pad >= 0) { q.r = board.pads[j.pad].hole.r; q.at = board.pads[j.pad].hole.at[0]; q.solid = true; }
            branches.push_back(q);
        }
        t.flow.resize(states);
        for (size_t p = 0; p < d.pins.size(); p++) {
            at_pin.push_back({}); name.push_back(d.pins[p].name);
            for (const auto& [i, w] : c.contacts[p].share) at_pin.back().push_back({base + i, w});
            for (size_t s = 0; s < states; s++) for (const auto& [i, w] : at_pin.back()) t.flow[s].push_back({i, w * d.amps[s][p]});
        }
    }

    // Numbers for the corners that count. One of each part that hangs together is 0 V: one with copper all round it. On a sliver of copper it would hardly hold the rest: no answer on a public board at 100 MHz
    void number(Together& t) {
        std::vector<int> which(t.tied.size(), -2);
        std::vector<char> used(t.tied.size(), 0);
        std::vector<double> copper(t.tied.size(), 0);  // round each corner
        std::vector<int> zero(t.tied.size(), -1);
        const auto use = [&](int i) { for (const auto& [j, w] : t.tied[i]) used[j] = 1; };
        for (const Cell& c : cells) for (int i : c.corner) use(i);
        for (const Branch& q : branches) for (const auto& [i, w] : q.ends) use(i);
        for (const Cell& c : cells) for (int a = 0; a < 4; a++) copper[size_t(c.corner[a])] += c.full * (a & 1 ? c.mx : 1 - c.mx) * (a & 2 ? c.my : 1 - c.my);
        for (size_t i = 0; i < t.tied.size(); i++) if (used[i]) { int& z = zero[size_t(t.root(int(i)))]; if (z < 0 || copper[i] > copper[size_t(z)] + 1e-9) z = int(i); }
        for (size_t i = 0; i < t.tied.size(); i++) if (used[i]) which[i] = zero[size_t(t.root(int(i)))] == int(i) ? -1 : unknowns++;
        made.resize(t.tied.size());
        for (size_t i = 0; i < t.tied.size(); i++) for (const auto& [j, w] : t.tied[i]) if (which[j] >= 0) made[i].push_back({which[j], w});
        map.resize(2 * size_t(unknowns));
        for (size_t i = 0; i < t.tied.size(); i++) if (which[i] >= 0) { map[2 * size_t(which[i])] = float(t.at[i].x); map[2 * size_t(which[i]) + 1] = float(t.at[i].y); }
        source.assign(states, std::vector<double>(unknowns, 0));
        for (size_t s = 0; s < states; s++) {
            std::map<int, std::pair<double, double>> sum;
            for (const auto& [i, a] : t.flow[s]) { auto& [all, size] = sum[t.root(i)]; all += a; size += std::abs(a); for (const auto& [u, w] : made[i]) source[s][u] += a * w; }
            for (const auto& [g, a] : sum) if (std::abs(a.first) > 1e-6 * a.second) {
                std::string names;
                for (size_t p = 0; p < at_pin.size(); p++) if (!at_pin[p].empty() && t.root(at_pin[p][0].first) == g && std::any_of(t.flow[s].begin(), t.flow[s].end(), [&](const auto& f) { return f.first == at_pin[p][0].first && f.second != 0; })) names += (names.empty() ? "" : ", ") + name[p];
                throw std::runtime_error("the currents at " + names + " don't add up to zero, and no copper or part leads the rest away. For a meter, amps 0, there has to be a way as well: between two places that nothing joins the volts are set by capacitance, and that isn't in here");
            }
        }
    }

    // What the means of the cells round a corner say about the place itself: each counts for its copper and for how close its middle is. A corner on the side of a larger cell lies between two others
    void share_corners(const Together& t) {
        std::vector<double> all(t.tied.size(), 0);
        std::vector<std::pair<int, int>> near;  // corner, cell
        for (size_t i = 0; i < cells.size(); i++) for (int c : cells[i].corner) if (t.tied[size_t(c)].size() == 1 && t.tied[size_t(c)][0].first == c) all[size_t(c)] += cells[i].full / cells[i].side;
        corner_of.assign(cells.size(), {}); part_of.assign(cells.size(), {});
        for (size_t i = 0; i < cells.size(); i++) for (int n = 0; n < 4; n++) {
            const int c = cells[i].corner[n];
            if (t.tied[size_t(c)].size() == 1 && t.tied[size_t(c)][0].first == c) part_of[i][size_t(n)] = cells[i].full / cells[i].side / all[size_t(c)];
            corner_of[i][size_t(n)] = c;
        }
        ties = t.tied;
        // The other way round: of each corner its cells, and the corners that are a mixture of it
        touch_from.assign(ties.size() + 1, 0); tied_from = touch_from;
        for (const auto& four : corner_of) for (int c : four) touch_from[size_t(c) + 1]++;
        for (const Share& s : ties) for (const auto& [j, w] : s) tied_from[size_t(j) + 1]++;
        for (size_t c = 0; c < ties.size(); c++) { touch_from[c + 1] += touch_from[c]; tied_from[c + 1] += tied_from[c]; }
        touch.resize(size_t(touch_from.back())); tied.resize(size_t(tied_from.back()));
        std::vector<int> next = touch_from;
        for (size_t i = 0; i < cells.size(); i++) for (size_t n = 0; n < 4; n++) touch[size_t(next[size_t(corner_of[i][n])]++)] = int(4 * i + n);
        next = tied_from;
        for (size_t c = 0; c < ties.size(); c++) for (const auto& [j, w] : ties[c]) tied[size_t(next[size_t(j)]++)] = {int(c), w};
        // Right at an edge the current changes in a way of its own, and what that adds is in the edge's own number: there neither counts
        steady.assign(ties.size(), 1);
        for (const Cell& c : cells) if (c.edge[0] + c.edge[2] > 0.1) for (int k : c.corner) steady[size_t(k)] = 0;
        for (const Group& g : groups) for (int i : g.member) for (int k : cells[size_t(i)].corner) steady[size_t(k)] = 0;
        const std::vector<char> own = steady;
        for (size_t c = 0; c < ties.size(); c++) for (const auto& [j, w] : ties[c]) if (!own[size_t(j)]) steady[c] = 0;
        // How stiff that makes each cell (sharpened): at a corner of a large cell the small ones have most of the say, so they carry its slope. Their weight has to know that, or the way to the answer takes
        // ten times the rounds
        const auto twelfth = [&](const Cell& c) { return c.full * c.side * c.side / 12; };
        std::vector<double> there(ties.size(), 0), free(ties.size(), 0);
        for (const Cell& q : cells) for (int c : q.corner) if (steady[size_t(c)]) there[size_t(c)] += twelfth(q);
        for (size_t c = 0; c < ties.size(); c++) for (const auto& [j, w] : ties[c]) free[size_t(j)] += w * w * there[c];
        carries.assign(cells.size(), 1);
        for (size_t i = 0; i < cells.size(); i++) {
            double sum = 0;
            for (size_t n = 0; n < 4; n++) { const size_t c = size_t(corner_of[i][n]); const double part = part_of[i][n]; sum += part * part * free[c] + (steady[c] ? twelfth(cells[i]) * (1 - 2 * part) : 0); }
            carries[i] += std::max(0., sum) / (12 * twelfth(cells[i]));
        }
    }

    // Of a full cell: the sides with nothing beyond them. Scan lines don't meet a level edge that lies right on the border of two cells.
    void find_edges(const Together& t) {
        constexpr int beside[4][2][2] = {{{0, 1}, {2, 3}}, {{1, 0}, {3, 2}}, {{0, 2}, {1, 3}}, {{2, 0}, {3, 1}}};  // left, right, low, high: its corners, and which corner of the cell beyond lies there
        std::vector<unsigned char> taken(t.tied.size(), 0);  // at each corner: which corners of cells lie there
        for (const Cell& c : cells) for (int i = 0; i < 4; i++) taken[c.corner[i]] |= (unsigned char)(1 << i);
        for (Cell& c : cells) if (c.full > 0.999) {
            c.edge[0] = c.edge[1] = c.edge[2] = 0; c.out = {};
            for (int d = 0; d < 4; d++) {
                bool open = true;
                for (const auto& [mine, other] : beside[d]) { const int k = c.corner[mine]; open &= !(taken[k] >> other & 1) && t.tied[k].size() == 1 && t.tied[k][0].first == k; }
                if (open) { c.edge[d < 2 ? 0 : 2] += 1; (d < 2 ? c.out.x : c.out.y) += d & 1 ? 1 : -1; }
            }
        }
    }

    // Which way an edge runs. A few scan lines through one cell show that only roughly, but an edge is straight over many cells: so together with the cells that share a corner, unless it turns there
    void straighten(size_t corners) {
        std::vector<Vec> sum(corners);
        std::vector<double> whole(corners, 0);
        for (const Cell& c : cells) for (int k : c.corner) { sum[size_t(k)] = sum[size_t(k)] + c.out; whole[size_t(k)] += c.edge[0] + c.edge[2]; }
        for (Cell& c : cells) {
            const double own = c.edge[0] + c.edge[2];
            if (!(own > 0)) continue;
            Vec way = c.out; double all = own;
            for (int k : c.corner) { way = way + (sum[size_t(k)] - c.out); all += whole[size_t(k)] - own; }
            if (!(length(way) > 0.95 * all)) { way = c.out; all = own; }
            c.way = way;
            const double l = length(way), x = std::abs(way.x), y = std::abs(way.y);
            if (!(l > 0.9 * all)) continue;  // round a corner: as it is
            c.lean = std::min(x, y) / std::max(x, y);
            c.slant = std::pow(std::max(x, y) / l, 2);  // longer in the cell than the cell is wide, and the copper beside it narrower than it looks along the lattice
        }
    }

    // Where the edge leaves less than half of a cell, that and the cell inside of it have the same current along the edge
    void join_slivers() {
        constexpr int side[4][2] = {{0, 2}, {1, 3}, {0, 1}, {2, 3}};
        const auto inward = [](const Cell& c) { return std::abs(c.way.x) > 0.95 * std::abs(c.way.y) ? (c.way.x > 0 ? 0 : 1) : c.way.y > 0 ? 2 : 3; };  // the side away from its edge
        std::map<std::pair<int, int>, int> open;
        std::vector<char> is(made.size(), 0);
        for (size_t i = 0; i < cells.size(); i++) if (const Cell& c = cells[i]; c.full < kSliver && c.edge[0] + c.edge[2] > 0 && length(c.way) > 0.1) {
            const int d = inward(c), a = c.corner[side[d][0]], b = c.corner[side[d][1]];
            open[{a, b}] = int(i); is[a] = is[b] = 1;
        }
        std::map<int, int> with;  // of the inner cell: its group
        joined.assign(cells.size(), 0);
        for (size_t j = 0; j < cells.size(); j++) for (int d = 0; d < 4; d++) {
            const int a = cells[j].corner[side[d][0]], b = cells[j].corner[side[d][1]];
            if (!is[a] || !is[b]) continue;
            const auto at = open.find({a, b});
            if (at == open.end() || size_t(at->second) == j) continue;
            const int i = at->second;
            const Cell &c = cells[i], &e = cells[j];
            if (inward(c) != (d ^ 1) || e.full <= c.full || e.full < kSliver || e.level != c.level || joined[i]) continue;
            const Vec along = Vec{-c.way.y, c.way.x} * (1 / length(c.way));
            const auto [g, is_new] = with.try_emplace(int(j), int(groups.size()));
            if (is_new) groups.push_back({{int(j)}, along, 0, 0});
            Group& q = groups[g->second];
            if (std::abs(q.along.x * along.y - q.along.y * along.x) > 0.3) continue;  // round a corner: that one stays on its own
            q.member.push_back(i); joined[i] = 1;
        }
        std::erase_if(groups, [](const Group& g) { return g.member.size() < 2; });
        for (Group& g : groups) for (int i : g.member) g.full += cells[i].full;
    }

    // What a branch puts in the way of its own current, without what others induce in it
    C own_ohms(const Answer& a, int i) const {
        const Branch& b = branches[size_t(i)];
        if (size_t(i) >= first_link) return a.parts[size_t(i) - first_link];
        C z = 1 / b.siemens;
        if (b.r > 0) { const double w1 = 2 * pi * a.hertz; z = z * (b.solid ? in_a_wire(b.r, board.legs * material.copper, w1) : in_a_tube(b.r, board.plating, material.copper, w1)) + C(0, w1 * henries(outside(b), height[b.from], height[b.to], height[b.from], height[b.to])); }
        return z;
    }

    // Vias and legs, straight from layer to layer
    double outside(const Branch& b) const { return b.solid ? b.r : b.r + board.plating; }
    std::vector<Post> upright() const {
        std::vector<Post> all;
        for (int i : pipes) { const Branch& b = branches[size_t(i)]; all.push_back({b.at.x, b.at.y, outside(b), height[b.to], height[b.from]}); }
        return all;  // the current of a branch comes out where it is `from`
    }
    void couple_vias() { posts = std::make_unique<Posts>(upright(), team); }

    // One sheet in the middle of the copper that knows how thick it is, or one for each face when the current keeps to one of them
    void lay_sheets(bool two) {
        if (field && two == (values == 5)) return;
        values = two ? 5 : 3;
        std::vector<Square> squares;
        std::vector<double> at, thick;
        std::map<int, int> sheet;
        const auto on = [&](int layer, int face) {
            const auto [i, is_new] = sheet.try_emplace(3 * layer + face + 1, int(at.size()));
            if (is_new) { at.push_back(height[layer] + face * board.thick[layer] / 2); thick.push_back(face ? 0 : board.thick[layer]); }
            return i->second;
        };
        for (int face : two ? std::vector<int>{-1, 1} : std::vector<int>{0})
            for (const Cell& c : cells) squares.push_back({int(std::lround(c.x / c.side)), int(std::lround(c.y / c.side)), c.level, on(c.layer, face)});
        const FerriteImages behind(-board.thick.front() / 2, height.back() + board.thick.back() / 2, over, under);
        field = std::make_unique<Coupling>(squares, largest, at, team, thick, behind ? Coupling::Images([&](int a, int b) { return behind(at[size_t(a)], at[size_t(b)]); }) : Coupling::Images());
        amps4.assign(squares.size() * 4, 0); volts4 = amps4;
        if (two && !pipes.empty()) {
            std::vector<Flat> flats;
            for (const Cell& c : cells) flats.push_back({c.x, c.y, c.side, height[c.layer], board.thick[c.layer]});
            faces = std::make_unique<Faces>(std::move(flats), upright(), team);
            more_up.assign(cells.size(), {}); push.assign(cells.size(), {});
        }
        area.assign(cells.size() * values + branches.size(), 1);
        for (size_t i = 0; i < cells.size(); i++) for (int v = 0; v < values; v++) area[i * values + v] = (v == 2 ? cells[i].bend : cells[i].full) * cells[i].side * cells[i].side;
    }

    // What flows out on one face of the copper and back on the other goes through its thickness where it turns, such as at the rim of a hole that a via goes through. Those short upright currents have a field as well,
    // and it reaches about as far as the copper is thick. Without it that current piled up at the rim in cells smaller than that: the smaller, the more. At each corner as much as the cells round it leave over,
    // spread over about a cell, and felt by the corners within three thicknesses. (Further off it is what the two faces have together, and nothing is left.)
    void turn_through() {
        if (!turns.empty()) return;
        std::vector<double> small(made.size(), 1e30);
        std::vector<Vec> place(made.size());
        std::vector<int> layer(made.size(), -1);
        for (const Cell& q : cells) for (int c = 0; c < 4; c++) { const size_t n = size_t(q.corner[c]); small[n] = std::min(small[n], q.side); place[n] = {q.x + q.side * (c & 1), q.y + q.side * (c >> 1)}; layer[n] = q.layer; }
        std::map<std::array<int, 3>, std::vector<int>> near;  // corners by squares of three thicknesses
        const auto square = [&](size_t n) { const double wide = 3 * board.thick[size_t(layer[n])]; return std::array{layer[n], int(std::floor(place[n].x / wide)), int(std::floor(place[n].y / wide))}; };
        turns.assign(made.size(), {});
        for (size_t n = 0; n < made.size(); n++) if (layer[n] >= 0 && small[n] < 4 * board.thick[size_t(layer[n])]) near[square(n)].push_back(int(n));
        std::vector<const std::vector<int>*> lists;
        std::vector<std::array<int, 3>> where;
        for (const auto& [at, list] : near) { lists.push_back(&list); where.push_back(at); }
        team.split(int64_t(lists.size()), 8, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) for (int n : *lists[size_t(k)]) {
            const double t = board.thick[size_t(layer[size_t(n)])];
            for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) if (const auto f = near.find({where[size_t(k)][0], where[size_t(k)][1] + x, where[size_t(k)][2] + y}); f != near.end()) for (int m : f->second) {
                const double d = length(place[size_t(n)] - place[size_t(m)]);
                if (d <= 3 * t) turns[size_t(n)].push_back({m, float(henries(std::max(d, 0.447 * std::max(small[size_t(n)], small[size_t(m)])), 0, t, 0, t) / mu)});
            }
        } });
    }

    // What a frequency changes: the volts of each cell for its own current, and the equations that make currents add up
    void begin(double hertz, const std::vector<C>& ohms) {
        w = 2 * pi * hertz;
        impedance = ohms;
        double skins = 0;  // of the thickest copper
        for (double t : board.thick) skins = std::max(skins, t * std::sqrt(w * mu * material.copper / 2));
        lay_sheets(skins > kTwoFaces || both_faces);
        if (values == 5) turn_through();
        const size_t n = cells.size();
        const C jw(0, w);
        own.assign(n, {});
        weight.assign(n * values + branches.size(), 0);
        std::vector<std::pair<C, C>> plate;  // of each layer: along, for what both faces have together and for the difference between them
        for (double t : board.thick) {
            const C g = std::sqrt(jw * mu * material.copper), eta = g / material.copper, x = g * t / 2.;
            plate.push_back({eta / std::tanh(x) / 2., 1. / (1. / std::tanh(x) / eta - 2. / (jw * mu * t)) / 2.});
        }
        // What an edge adds in a track so narrow that it feels the other edge: for so much of it in the cell, in sides, and A/mm
        const bool even = std::any_of(board.thick.begin(), board.thick.end(), [&](double t) { return t * std::sqrt(w * mu * material.copper / 2) < 2.83; });
        const std::vector<float>* const wide_ = even ? &across_copper() : nullptr;
        const auto narrow = [&](size_t i) -> C { return wide_ && (*wide_)[i] > 0 ? seen_across(i) * from_across(i, w) : 0; };
        team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) {
            for (int64_t i = from; i < to; i++) {
                const Cell& c = cells[i];
                Self& q = own[i];
                const auto& [flat, apart] = self[c.layer].at(c.level);
                const double k = mu / (4 * pi), t = board.thick[c.layer];
                q.even = plate[c.layer].first; q.odd = plate[c.layer].second;
                // The bend lets the volts at four corners differ in every way. It is stiff, 100 times what its own field would make it: the current changes across a cell by far less, and that is in
                // sharpened(). As soft as its field it gave way to the small errors of all others where large cells meet small ones, and the ohms of two planes came out up to 7% too high
                q.bend = q.even + jw * k * flat * 10.;
                if (c.edge[0] + c.edge[2] > 1e-6 && !joined[i] && !c.wall) {
                    const double depths = t * std::sqrt(w * mu * material.copper / 2);
                    const C more = ((c.full < kSliver ? at_edge(c.side * std::max(c.full, .1) / t, depths) : at_edge(c.side / t, depths, c.full)) + leaning(c.side / t, depths, c.lean, c.full)) * (w * mu * c.slant) * c.full * c.side + narrow(size_t(i)) / std::max(c.full, 0.1);
                    q.xx = more * c.edge[2]; q.yy = more * c.edge[0]; q.xy = -more * c.edge[1];
                }
                const C mean = jw * k * (flat + apart) / 2. * c.full, less = jw * k * (flat - apart) / 2. * c.full;
                double* const s = &weight[size_t(i) * values];
                const double more = carries[size_t(i)];
                s[0] = std::abs((q.even + mean * more) * more + q.xx); s[1] = std::abs((q.even + mean * more) * more + q.yy); s[2] = std::abs(q.bend);
                if (values == 5) s[3] = s[4] = std::abs(q.odd + less);
            }
        });
        for (Group& g : groups) {
            const Cell& inner = cells[g.member[0]];
            const double t = board.thick[inner.layer];
            g.volts = 0;
            for (size_t m = 1; m < g.member.size(); m++) {
                const Cell& c = cells[g.member[m]];
                if (c.wall) continue;
                const double both = c.full + inner.full;
                const double depths = t * std::sqrt(w * mu * material.copper / 2);
                g.volts += (at_edge(c.side / t, depths, c.full) + leaning(c.side / t, depths, c.lean, c.full)) * (w * mu * c.slant * (c.edge[0] + c.edge[2]) * both * both * c.side / g.full) + narrow(size_t(g.member[m])) * ((c.edge[0] + c.edge[2]) / g.full);
            }
            const auto& [flat, apart] = self[inner.layer].at(inner.level);
            const double size = std::abs(plate[inner.layer].first + jw * mu / (4 * pi) * (flat + apart) / 2. * g.full + g.volts);
            for (int i : g.member) weight[size_t(i) * values] = weight[size_t(i) * values + 1] = size;
        }
        ohms_of.resize(branches.size());
        // What goes round a hole through its wall makes a field as any current does: without it that way had only ohms, and at 70 MHz ten times the current that it can have
        for (size_t i = 0; i < first_link; i++) ohms_of[i] = 1 / branches[i].siemens + jw * mu * branches[i].ring;
        for (const Entry& in : entries) ohms_of[size_t(in.branch)] += branches[size_t(in.branch)].crowd * plate[size_t(in.layer)].first;
        std::map<std::pair<bool, double>, C> in_wall;  // a board has thousands of vias of a few sizes
        for (int i : pipes) {
            const auto [f, is_new] = in_wall.try_emplace({branches[i].solid, branches[i].r});
            if (is_new) f->second = branches[i].solid ? in_a_wire(branches[i].r, board.legs * material.copper, w) : in_a_tube(branches[i].r, board.plating, material.copper, w);
            ohms_of[i] *= f->second;
        }
        for (size_t i = first_link; i < branches.size(); i++) ohms_of[i] = impedance[i - first_link];
        // (A weight only says how much a value counts on the way to the answer. With all the ohms of a large part in it, a track that hangs on the rest through that part alone would hardly hang there)
        for (size_t i = 0; i < branches.size(); i++) weight[n * values + i] = std::clamp(std::abs(ohms_of[i]), kLeast, i < first_link ? 1e30 : kHold);
        for (size_t i = 0; i < pipes.size(); i++) { double& s = weight[n * values + pipes[i]]; s = std::abs(C(s, w * posts->own(i))); }
        const auto any = [&](double ohms) { return std::any_of(ohms_of.begin() + std::ptrdiff_t(first_link), ohms_of.end(), [&](C z) { return std::abs(z) > ohms; }); };
        precise = any(kHold); tidy = any(kTidy);
        count.resize(weight.size());
        for (size_t i = 0; i < count.size(); i++) count[i] = weight[i] * area[i];
        equations();
    }

    static void slopes(const Cell& c, double (&g)[3][4]) {  // of the volts at its corners: along x and y in the middle of the copper, and how those change across it
        const double x = c.mx, y = c.my, s = 1 / c.side;
        const double all[3][4] = {{y - 1, 1 - y, -y, y}, {x - 1, -x, 1 - x, x}, {1, -1, -1, 1}};
        for (int d = 0; d < 3; d++) for (int a = 0; a < 4; a++) g[d][a] = all[d][a] * s;
    }

    void equations() {
        constexpr size_t kShare = 8000;
        const size_t n = cells.size();
        std::vector<Terms> given(n / kShare + 2);
        team.run(int(given.size()), [&](int share) {
            Terms& e = given[share];
            double g[3][4], k[4][4];
            for (size_t i = share * kShare; i < std::min(n, (share + 1) * kShare); i++) {
                slopes(cells[i], g);
                for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) { k[a][b] = 0; for (int d = 0; d < 3; d++) k[a][b] += g[d][a] * g[d][b] * area[i * values + d] / weight[i * values + d]; }
                for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) for (const auto& [u, p] : made[cells[i].corner[a]]) for (const auto& [v, q] : made[cells[i].corner[b]]) if (u >= v) e.add(u, v, k[a][b] * p * q);
            }
            if (share + 1 == int(given.size())) for (size_t i = 0; i < branches.size(); i++) {
                Share all;
                for (const auto& [j, x] : branches[i].ends) for (const auto& [u, p] : made[j]) all.push_back({u, p * x});
                for (const auto& [u, p] : all) for (const auto& [v, q] : all) if (u >= v) e.add(u, v, p * q / weight[n * values + i]);
            }
            if (share + 1 == int(given.size())) for (const Group& of : groups) {  // along the edge all of its cells together instead of each on its own
                const auto put = [&](const Share& all, double k) { for (const auto& [u, p] : all) for (const auto& [v, q] : all) if (u >= v) e.add(u, v, p * q * k); };
                Share sum;
                double whole = 0;
                for (int i : of.member) {
                    slopes(cells[i], g);
                    Share one;
                    for (int a = 0; a < 4; a++) for (const auto& [u, p] : made[cells[i].corner[a]]) one.push_back({u, p * (g[0][a] * of.along.x + g[1][a] * of.along.y)});
                    const double size = area[size_t(i) * values];
                    put(one, -size / weight[size_t(i) * values]);
                    for (const auto& [u, p] : one) sum.push_back({u, p * size});
                    whole += size * weight[size_t(i) * values];
                }
                put(sum, 1 / whole);
            }
        });
        const Symmetric a = matrix_of(given, unknowns, team);
        if (!sparse) { sparse = std::make_unique<Sparse>(team.size(), 1e15); sparse->analyse(a, map); }
        sparse->factor(a);
    }

    // What cells have along x and y, `of(cell, 0 or 1)`, at every corner
    template <class Of> std::vector<C> at_corners(const Of& of) const {
        std::vector<C> mine(2 * cells.size()), there(2 * ties.size()), at(2 * ties.size());
        team.split(int64_t(cells.size()), 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) for (size_t d : {0, 1}) mine[2 * size_t(i) + d] = of(size_t(i), d); });
        team.split(int64_t(ties.size()), 4096, [&](int64_t from, int64_t to) { for (int64_t c = from; c < to; c++) for (int k = touch_from[size_t(c)]; k < touch_from[size_t(c) + 1]; k++) {
            const size_t i = size_t(touch[size_t(k)]) / 4;
            const double part = part_of[i][size_t(touch[size_t(k)]) % 4];
            for (size_t d : {0, 1}) there[2 * size_t(c) + d] += mine[2 * i + d] * part;
        } });
        team.split(int64_t(ties.size()), 4096, [&](int64_t from, int64_t to) { for (int64_t c = from; c < to; c++) for (const auto& [j, w] : ties[size_t(c)]) for (size_t d : {0, 1}) at[2 * size_t(c) + d] += there[2 * size_t(j) + d] * w; });
        return at;
    }

    // What the currents of another answer would take here, in volts: so that project() makes them add up again with the least change. In a cell that is a part of a larger one the current is what the
    // corners of that one show in this place
    Values carried(const Alternating& other, const Answer& a, size_t s) const {
        Values v(count.size());
        const std::vector<C>& k = a.amps[s];
        const size_t n = cells.size(), m = other.cells.size(), had = size_t(a.values), both = std::min(had, size_t(values));
        if (&other == this) {
            for (size_t i = 0; i < n; i++) for (size_t d = 0; d < both; d++) v[i * values + d] = k[i * had + d];
            for (size_t i = 0; i < branches.size(); i++) v[n * values + i] = k[n * had + i];
        } else {
            other.list();
            const std::vector<C> at = other.at_corners([&](size_t i, size_t d) { return k[i * had + d]; });
            team.split(int64_t(n), 1024, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) {
                const Cell& c = cells[size_t(i)];
                const int l = other.holds(c);
                if (l < 0) continue;
                const Cell& q = other.cells[size_t(l)];
                const double x = (c.x + c.side / 2 - q.x) / q.side, y = (c.y + c.side / 2 - q.y) / q.side, part[4] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};
                for (size_t d = 0; d < both; d++) {
                    v[size_t(i) * values + d] = k[size_t(l) * had + d];
                    if (d < 2 && q.level != c.level) for (int e = 0; e < 4; e++) v[size_t(i) * values + d] += at[2 * size_t(other.corner_of[size_t(l)][e]) + d] * (part[e] - 0.25);
                }
            } });
            if (pipes.size() == other.pipes.size()) for (size_t i = 0; i < pipes.size(); i++) v[n * values + size_t(pipes[i])] = k[m * had + size_t(other.pipes[i])];
            if (branches.size() - first_link == other.branches.size() - other.first_link) for (size_t i = first_link; i < branches.size(); i++) v[n * values + i] = k[m * had + other.first_link + i - first_link];
        }
        for (size_t i = 0; i < v.size(); i++) v[i] *= weight[i];
        return v;
    }
    static uint64_t place_of(int layer, int level, int64_t x, int64_t y) { return uint64_t(layer) << 58 ^ uint64_t(level) << 53 ^ uint64_t(x & 0x3ffffff) << 26 ^ uint64_t(y & 0x3ffffff); }
    void list() const {
        if (!listed.empty()) return;
        listed.reserve(cells.size());
        for (size_t i = 0; i < cells.size(); i++) { const Cell& c = cells[i]; listed.push_back({place_of(c.layer, c.level, std::lround(c.x / c.side), std::lround(c.y / c.side)), int(i)}); }
        std::sort(listed.begin(), listed.end());
    }
    // Which cell of the same net lies where this one does, as large or larger: -1 if there is none
    int holds(const Cell& c) const {
        const int64_t x = std::lround(c.x / c.side), y = std::lround(c.y / c.side);
        for (int up = 0; up <= c.level; up++) {
            const uint64_t key = place_of(c.layer, c.level - up, x >> up, y >> up);
            for (auto f = std::lower_bound(listed.begin(), listed.end(), std::pair(key, -1)); f != listed.end() && f->first == key; ++f) if (cells[size_t(f->second)].net == c.net) return f->second;
        }
        return -1;
    }

    // Within a cell both the current and the volts that drive it change, and the product of their means leaves out what those changes have together: a twelfth of the side squared, times both slopes.
    // This adds it, from the slopes that the corners show: `to` in each cell, times its copper, for what cells have along x and y (`from`)
    template <class From> std::vector<C> sharpened(const From& from) const {
        const std::vector<C> at = at_corners(from);
        std::vector<C> first(at.size()), there(at.size()), to(2 * cells.size());
        const auto off = [&](size_t i, size_t c, size_t d) { return (at[2 * c + d] - from(i, d)) * (cells[i].full * cells[i].side * cells[i].side / 12); };
        team.split(int64_t(ties.size()), 4096, [&](int64_t a, int64_t e) { for (int64_t c = a; c < e; c++) if (steady[size_t(c)]) for (int k = touch_from[size_t(c)]; k < touch_from[size_t(c) + 1]; k++) for (size_t d : {0, 1}) first[2 * size_t(c) + d] += off(size_t(touch[size_t(k)]) / 4, size_t(c), d); });
        team.split(int64_t(ties.size()), 4096, [&](int64_t a, int64_t e) { for (int64_t j = a; j < e; j++) for (int k = tied_from[size_t(j)]; k < tied_from[size_t(j) + 1]; k++) for (size_t d : {0, 1}) there[2 * size_t(j) + d] += first[2 * size_t(tied[size_t(k)].first) + d] * tied[size_t(k)].second; });
        team.split(int64_t(cells.size()), 4096, [&](int64_t a, int64_t e) { for (int64_t i = a; i < e; i++) for (size_t n = 0; n < 4; n++) {
            const size_t c = size_t(corner_of[size_t(i)][n]);
            for (size_t d : {0, 1}) to[2 * size_t(i) + d] += there[2 * c + d] * part_of[size_t(i)][n] - (steady[c] ? off(size_t(i), c, d) : C(0));
        } });
        return to;
    }

    // Volts along each cell and branch for these currents
    // `felt`: gets what the others do from a distance, or gives it if it holds that already
    Values field_of(const Values& v, Felt* felt = nullptr) {
        const size_t n = cells.size();
        const bool two = values == 5;
        Values r(v.size());
        const std::vector<C> sharp = sharpened([&](size_t i, size_t d) { return v[i * values + d]; });
        team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) {
            for (int64_t i = from; i < to; i++) {
                const double k = cells[i].full * cells[i].side * cells[i].side;
                for (int d : {0, 1}) {
                    const C all = v[i * values + d] * k + sharp[size_t(i) * 2 + size_t(d)];
                    const C more = two ? v[i * values + 3 + d] * k : 0, low = two ? (all - more) / 2. : all, high = (all + more) / 2.;
                    double* const p = &amps4[size_t(i) * 4 + 2 * d];
                    p[0] = low.real(); p[1] = low.imag();
                    if (two) { p[4 * n] = high.real(); p[4 * n + 1] = high.imag(); }
                }
            }
        });
        const bool known = felt && !felt->cells.empty();
        if (known) volts4 = felt->cells;
        else {
            std::fill(volts4.begin(), volts4.end(), 0.);
            field->add(amps4.data(), volts4.data());
            pushed.assign(pipes.size(), 0);
            if (two && !pipes.empty()) {  // what goes up and down pushes the currents in flat copper to one face, and feels what those do there
                team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) { const C *const m = &v[size_t(i) * 5 + 3]; const double k = cells[i].full * cells[i].side * cells[i].side; more_up[size_t(i)] = {m[0].real() * k, m[0].imag() * k, m[1].real() * k, m[1].imag() * k}; push[size_t(i)] = {}; } });
                std::vector<C> rise;
                for (int i : pipes) rise.push_back(v[n * size_t(values) + size_t(i)]);
                faces->add(rise, more_up, push, pushed);
                team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) for (size_t d = 0; d < 4; d++) { volts4[size_t(i) * 4 + d] -= push[size_t(i)][d]; volts4[(n + size_t(i)) * 4 + d] += push[size_t(i)][d]; } });
            }
            if (felt) felt->cells = volts4;
        }
        const C k(0, w * mu / (4 * pi));
        team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) {
            for (int64_t i = from; i < to; i++) {
                const Self& c = own[i];
                const C x = v[i * values], y = v[i * values + 1];
                C mean[2], less[2];
                for (int d : {0, 1}) {
                    const double* const p = &volts4[size_t(i) * 4 + 2 * d];
                    const C low(p[0], p[1]), high = two ? C(p[4 * n], p[4 * n + 1]) : low;
                    mean[d] = k * (high + low) / 2.; less[d] = k * (high - low) / 2.;
                }
                r[i * values] = mean[0] + (c.even + c.xx) * x + c.xy * y;
                r[i * values + 1] = mean[1] + (c.even + c.yy) * y + c.xy * x;
                r[i * values + 2] = c.bend * v[i * values + 2];
                if (two) for (int d : {0, 1}) r[i * values + 3 + d] = less[d] + c.odd * v[i * values + 3 + d];
            }
        });
        const std::vector<C> clear = sharpened([&](size_t i, size_t d) {
            const double* const p = &volts4[i * 4 + 2 * d];
            return k * (two ? C(p[0], p[1]) + C(p[4 * n], p[4 * n + 1]) : 2. * C(p[0], p[1])) / 2. + own[i].even * v[i * values + d];
        });
        for (size_t i = 0; i < n; i++) for (size_t d : {0, 1}) r[i * values + d] += clear[2 * i + d] / area[i * values + d];
        for (const Group& g : groups) {
            const C* const a = &v[size_t(g.member[0]) * values];
            const C more = (a[0] * g.along.x + a[1] * g.along.y) * g.volts;
            for (int i : g.member) { r[size_t(i) * values] += more * g.along.x; r[size_t(i) * values + 1] += more * g.along.y; }
        }
        if (two) {  // and where that turns from one face to the other
            std::vector<C> through(turns.size()), volts(turns.size());
            double g[3][4];
            for (size_t i = 0; i < n; i++) { slopes(cells[i], g); for (size_t c = 0; c < 4; c++) if (const size_t at = size_t(cells[i].corner[c]); !turns[at].empty()) through[at] += (v[i * values + 3] * g[0][c] + v[i * values + 4] * g[1][c]) * (area[i * values + 3] / 2); }
            team.split(int64_t(turns.size()), 1024, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) { C sum = 0; for (const auto& [m, l] : turns[size_t(k)]) sum += through[size_t(m)] * double(l); volts[size_t(k)] = sum * C(0, w * mu); } });
            team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) {
                double s[3][4];
                for (int64_t i = from; i < to; i++) { slopes(cells[size_t(i)], s); for (size_t c = 0; c < 4; c++) { const C at = volts[size_t(cells[size_t(i)].corner[c])] / 2.; r[size_t(i) * values + 3] += at * s[0][c]; r[size_t(i) * values + 4] += at * s[1][c]; } }
            });
        }
        const C* const in = &v[n * values];
        C* const out = &r[n * values];
        for (size_t i = 0; i < branches.size(); i++) out[i] = in[i] * ohms_of[i];
        std::vector<C> up, along(pipes.size());
        if (known) along = felt->posts;
        else { for (int i : pipes) up.push_back(in[i]); posts->add(up, along); for (size_t i = 0; i < pipes.size(); i++) along[i] += pushed[i] * (mu / (4 * pi)); if (felt) felt->posts = along; }
        for (size_t i = 0; i < pipes.size(); i++) out[pipes[i]] += C(0, w) * along[i];
        return r;
    }

    // In cells that share their current along an edge: the mean of that part
    void together(Values& v) const {
        for (const Group& g : groups) {
            C sum = 0;
            for (int i : g.member) sum += (v[size_t(i) * values] * g.along.x + v[size_t(i) * values + 1] * g.along.y) * cells[i].full;
            sum /= g.full;
            for (int i : g.member) { C* const a = &v[size_t(i) * values]; const C more = sum - (a[0] * g.along.x + a[1] * g.along.y); a[0] += more * g.along.x; a[1] += more * g.along.y; }
        }
    }

    // What drives volts / weight into each corner, over all cells and branches
    std::vector<double> into_corners(const Values& r) const {
        const size_t n = cells.size(), m = size_t(unknowns);
        std::vector<double> b(2 * m, 0.);
        double g[3][4];
        for (size_t i = 0; i < n; i++) {
            slopes(cells[i], g);
            C at[4];
            for (int d = 0; d < 3; d++) { const C y = r[i * values + d] * (area[i * values + d] / weight[i * values + d]); for (int a = 0; a < 4; a++) at[a] += g[d][a] * y; }
            for (int a = 0; a < 4; a++) for (const auto& [u, p] : made[cells[i].corner[a]]) { b[u] += p * at[a].real(); b[m + u] += p * at[a].imag(); }
        }
        const C* const given = &r[n * values];
        const double* const each = &weight[n * values];
        for (size_t i = 0; i < branches.size(); i++) { const C y = given[i] / each[i]; for (const auto& [j, x] : branches[i].ends) for (const auto& [u, p] : made[j]) { b[u] += p * x * y.real(); b[m + u] += p * x * y.imag(); } }
        return b;
    }
    // The volts at the corners whose slopes come nearest to these along all cells and branches. With an answer they are the same
    std::vector<C> potential(Values r) {
        together(r);
        std::vector<double> b = into_corners(r);
        sparse->solve(b.data(), 2);
        std::vector<C> of(static_cast<size_t>(unknowns));
        for (size_t u = 0; u < of.size(); u++) of[u] = {-b[u], -b[of.size() + u]};  // current flows down
        return of;
    }

    // The currents nearest to volts / weight that add up at every corner, to nothing or to what `in` brings there
    // Once leaves a billionth of the currents open, and a part of many ohms would make volts of those. Then what is left open is balanced as well
    Values project(Values r, const std::vector<double>* in = nullptr) {
        Values v = balanced(std::move(r), in);
        if (!precise) return v;
        for (size_t i = 0; i < v.size(); i++) v[i] *= weight[i];
        return balanced(std::move(v), in);
    }
    Values balanced(Values r, const std::vector<double>* in) {
        together(r);
        const size_t n = cells.size(), m = size_t(unknowns);
        std::vector<double> b = into_corners(r);
        if (in) for (size_t u = 0; u < m; u++) b[u] += (*in)[u];
        const C* const given = &r[n * values];
        const double* const each = &weight[n * values];
        sparse->solve(b.data(), 2);
        Values v(r.size());
        team.split(int64_t(n), 4096, [&](int64_t from, int64_t to) {
            double g[3][4];
            for (int64_t i = from; i < to; i++) {
                slopes(cells[i], g);
                C at[4];
                for (int a = 0; a < 4; a++) for (const auto& [u, p] : made[cells[i].corner[a]]) at[a] += p * C(b[u], b[m + u]);
                for (int d = 0; d < values; d++) {
                    C s = 0;
                    if (d < 3) for (int a = 0; a < 4; a++) s += g[d][a] * at[a];
                    v[i * values + d] = (r[i * values + d] - s) / weight[i * values + d];
                }
            }
        });
        for (size_t i = 0; i < branches.size(); i++) { C s = 0; for (const auto& [j, x] : branches[i].ends) for (const auto& [u, p] : made[j]) s += p * x * C(b[u], b[m + u]); v[n * values + i] = (given[i] - s) / each[i]; }
        together(v);
        return v;
    }

    C dot(const Values& a, const Values& b) {  // each value counts for its weight and its area
        constexpr size_t kChunk = 65536;
        std::vector<C> part(a.size() / kChunk + 1);
        team.run(int(part.size()), [&](int k) {
            double re = 0, im = 0;
            for (size_t i = k * kChunk; i < std::min(a.size(), (k + 1) * kChunk); i++) { re += (a[i].real() * b[i].real() + a[i].imag() * b[i].imag()) * count[i]; im += (a[i].real() * b[i].imag() - a[i].imag() * b[i].real()) * count[i]; }
            part[k] = {re, im};
        });
        return std::accumulate(part.begin(), part.end(), C(0));
    }
    void more(Values& a, C k, const Values& b) {
        team.split(int64_t(a.size()), 65536, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) a[i] += C(k.real() * b[i].real() - k.imag() * b[i].imag(), k.real() * b[i].imag() + k.imag() * b[i].real()); });
    }

    // Takes out of `next` what it has in common with each of these, which have nothing in common with each other. How much that was; `rest`: the size of what is left.
    // Piece by piece, all of them at once, so that each piece stays close to the processor
    std::vector<C> apart(const std::vector<Values>& way, Values& next, double& rest) {
        constexpr size_t kPiece = 2048;
        const size_t many = way.size(), size = next.size(), pieces = (size + kPiece - 1) / kPiece;
        std::vector<C> all(many);
        double before = 0;
        for (int again = 0; again < 3; again++) {  // once more if little was left: what is left then holds a part of them that isn't small beside it
            std::vector<double> part(pieces * (2 * many + 1), 0.);
            team.split(int64_t(pieces), 8, [&](int64_t from, int64_t to) { for (int64_t p = from; p < to; p++) {
                const size_t low = size_t(p) * kPiece, high = std::min(size, low + kPiece);
                const double *const b = reinterpret_cast<const double*>(next.data()), *const c = count.data();
                double* const sum = &part[size_t(p) * (2 * many + 1)];
                for (size_t j = 0; j < many; j++) {
                    const double* const a = reinterpret_cast<const double*>(way[j].data());
                    double re = 0, im = 0;
                    for (size_t i = low; i < high; i++) { re += (a[2 * i] * b[2 * i] + a[2 * i + 1] * b[2 * i + 1]) * c[i]; im += (a[2 * i] * b[2 * i + 1] - a[2 * i + 1] * b[2 * i]) * c[i]; }
                    sum[2 * j] = re; sum[2 * j + 1] = im;
                }
                for (size_t i = low; i < high; i++) sum[2 * many] += (b[2 * i] * b[2 * i] + b[2 * i + 1] * b[2 * i + 1]) * c[i];
            } });
            std::vector<C> has(many);
            before = 0;
            for (size_t p = 0; p < pieces; p++) { const double* const sum = &part[p * (2 * many + 1)]; for (size_t j = 0; j < many; j++) has[j] += C(sum[2 * j], sum[2 * j + 1]); before += sum[2 * many]; }
            std::vector<double> left(pieces, 0.);
            team.split(int64_t(pieces), 8, [&](int64_t from, int64_t to) { for (int64_t p = from; p < to; p++) {
                const size_t low = size_t(p) * kPiece, high = std::min(size, low + kPiece);
                double* const b = reinterpret_cast<double*>(next.data());
                for (size_t j = 0; j < many; j++) {
                    const double* const a = reinterpret_cast<const double*>(way[j].data());
                    const double re = has[j].real(), im = has[j].imag();
                    for (size_t i = low; i < high; i++) { b[2 * i] -= re * a[2 * i] - im * a[2 * i + 1]; b[2 * i + 1] -= re * a[2 * i + 1] + im * a[2 * i]; }
                }
                for (size_t i = low; i < high; i++) left[size_t(p)] += (b[2 * i] * b[2 * i] + b[2 * i + 1] * b[2 * i + 1]) * count[i];
            } });
            for (size_t j = 0; j < many; j++) all[j] += has[j];
            rest = std::accumulate(left.begin(), left.end(), 0.);
            if (rest > 0.01 * before) break;
        }
        rest = std::sqrt(rest);
        return all;
    }

    // From currents that add up to those whose volts round every loop are nothing (GMRES, among currents that add up to nothing)
    // `driven`: volts / weight of a source of its own
    Values improve(Values v, double certain, int& rounds, const Values* driven = nullptr) {
        Search s{std::move(v), {}, {}, {}, {}, {}, 0};
        return improve(s, certain, rounds, driven);
    }
    Values improve(Search& s, double certain, int& rounds, const Values* driven = nullptr) {
        auto& [v, way, h, left, turn, lean, whole] = s;
        if (left.empty()) {
            Values r = driven ? *driven : project(field_of(v));
            if (!driven) for (C& q : r) q = -q;
            const double first = std::sqrt(dot(r, r).real());
            whole = 0;  // of the copper: what the parts take is known, and can be so much that nothing of the copper would be looked at
            for (size_t i = 0; i < v.size() - (branches.size() - first_link); i++) whole += std::norm(v[i]) * count[i];
            whole = std::sqrt(std::max(whole, 1e-8 * dot(v, v).real()));  // (where a current only runs in parts there is nothing else to look at)
            left.push_back(first);
            if (!(first > certain * whole)) { if (first > 0) for (C& q : r) q /= first; way.push_back(std::move(r)); return v; }
            whole = std::max(whole, first);
            for (C& q : r) q /= first;
            way.push_back(std::move(r));
        }
        int k = int(h.size());
        const int had = k;
        while (std::abs(left[k]) > certain * whole) {
            if (k == kMost) throw std::runtime_error("alternating: no answer in " + std::to_string(kMost) + " rounds");
            Values next = project(field_of(way[k]));
            double rest = 0;
            std::vector<C> a = apart(way, next, rest);
            a.push_back(0);
            for (int j = 0; j < k; j++) { const C p = a[j], q = a[j + 1]; a[j] = std::conj(turn[j]) * p + lean[j] * q; a[j + 1] = -lean[j] * p + turn[j] * q; }
            const double d = std::sqrt(std::norm(a[k]) + rest * rest);
            turn.push_back(a[k] / d); lean.push_back(rest / d);
            left.push_back(-lean[k] * left[k]); left[k] = std::conj(turn[k]) * left[k]; a[k] = d;
            h.push_back(a);
            for (C& q : next) q /= rest;
            way.push_back(std::move(next));
            k++;
        }
        std::vector<C> y(k);
        for (int i = k; i-- > 0;) { C sum = left[i]; for (int j = i + 1; j < k; j++) sum -= h[j][i] * y[j]; y[i] = sum / h[i][i]; }
        rounds += k - had;
        if (!tidy || precise || !k) {
            Values all = v;
            for (int j = 0; j < k; j++) more(all, y[j], way[j]);
            return all;
        }
        // Each of these adds up to a billionth of the volts it came from, and is then made larger: together to a millionth, and through a part of some ohms that is more volts than milliohms of copper have
        Values all(v.size());
        for (int j = 0; j < k; j++) more(all, y[j], way[j]);
        for (size_t i = 0; i < all.size(); i++) all[i] *= weight[i];
        all = balanced(std::move(all), nullptr);
        more(all, 1, v);
        return all;
    }

    static constexpr double kTurn = 1;     // of the heat of what turns at an edge: how much it is unsure
    static constexpr double kEntry = 0.3;  // so much of what a way in adds can be otherwise
    static constexpr double kWorth = 0.4;
    static constexpr double kSpread = 0.25;  // so much of it is left: as for the volts (sure.hpp)
    static constexpr double kRing = 0.6;  // what crosses a hole goes down its wall about as far as the hole is wide and comes up again on the other side: so many times mu and its radius
    static constexpr double kTwoFaces = 0.5;  // skin depths in the copper from which its two faces count apart. Between planes the current moves to the inner ones: at 0.5 that adds 0.6% to the ohms, at 1.2 it would be 18%
    static constexpr double kFacing = 0.7;    // of the heat at an edge: how much it is unsure for each cell in a gap to another edge
    static constexpr double kUnseen = 1;    // how much of that the answer of the plane would take away
    static constexpr double kSliver = 0.5;    // less copper than this in a cell can't have an edge on its own
    static constexpr int kMost = 300;
    static constexpr double kLeast = 1e-7;    // ohms: what counts as nothing for the equations
    static constexpr double kHold = 10;       // ohms: the most that a part counts for
    static constexpr double kTidy = 0.1;      // ohms of a part from which what is found is made to add up once more
    struct Own { double flat = 0, apart = 0; };           // of a square of this size: the field of its own current, in its sheet and across the copper
    struct Self { C even, odd, bend, xx, xy, yy; };       // volts/mm for each A/mm
    const Board& board;
    const Material material;  // siemens of 1 mm of a square millimetre
    const Ferrite over, under;
    Team& team;
    const double largest;
    size_t states;
    int values = 0;
    bool both_faces = false;
    double w = 0;
    std::vector<double> height;
    std::vector<Share> made;                              // each corner as a mixture of unknowns
    std::vector<Share> at_pin;                            // of each pin of each net: the corners where its current enters
    std::vector<std::string> name;                        // and what it is called
    bool precise = false, tidy = false;
    mutable std::vector<std::pair<uint64_t, int>> listed;  // the cells by their place
    std::vector<double> carries;  // of each cell: what it has to do with the slopes in all cells round it, its own copper being 1
    size_t first_link = 0;                                // the parts are the last of the branches
    std::vector<C> impedance, ohms_of;                    // of each part, and of every branch
    std::vector<float> map;
    std::vector<std::vector<double>> source;
    std::vector<int> pipes;                               // the branches that have a field: vias and legs
    std::vector<Entry> entries;
    std::unique_ptr<Posts> posts;
    std::vector<std::vector<std::pair<int, float>>> turns;  // of each corner: those near enough to feel what goes through the copper there, and so many times mu
    std::unique_ptr<Faces> faces;                         // what those do to the two faces of flat copper
    std::vector<std::array<double, 4>> more_up, push;     // of each cell: what goes into that, and what comes out
    mutable std::vector<float> wide;                      // of each cell at an edge: across_copper()
    std::vector<C> pushed;                                // and what the copper does to them
    std::vector<std::map<int, Own>> self;                 // of each layer, by level
    std::vector<Self> own;
    std::vector<char> joined;                             // of each cell: is it a sliver in one of those
    std::vector<Share> ties;                       // every corner as a mixture of those that count
    mutable std::vector<std::pair<int, double>> facing;
    struct Over { int larger, smaller; float seen; };
    mutable std::vector<Over> behind;               // of cells on different layers, one within the other
    mutable bool looked = false;
    std::vector<char> steady;                      // of each corner: whether no edge touches it
    std::vector<std::array<int, 4>> corner_of;     // of each cell, and how much its mean says about each
    std::vector<std::array<double, 4>> part_of;
    std::vector<int> touch_from, touch, tied_from;  // of each corner: which cells have it, as 4 times the cell and which of its four
    std::vector<std::pair<int, double>> tied;       // and which corners are a mixture of it
    std::vector<double> area, weight, count, amps4, volts4;
    std::unique_ptr<Coupling> field;
    std::unique_ptr<Sparse> sparse;
};
