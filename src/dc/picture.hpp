// picture.hpp: where in the copper the volts are and where the current flows, as points on a grid (parts/drawing.hpp).
//
// Every net is solved once more on the cells that gave its answer. A point of the picture is what the middle of that spot has, in the copper that the
// board has there: the numbers are those of the answer, only rounded to 1 in 65,535 of the most. Current flows from more volts to less.
#pragma once
#include "copper.hpp"
#include "../parts/drawing.hpp"
#include "../parts/things.hpp"
#include <numeric>

struct Drawn { int net; std::vector<Terminal> pins; std::vector<std::vector<double>> amps; };  // of each state

class Picture : public Drawing {
public:
    // `points`: no more than about so many of them, over all layers
    Picture(const Board& b, const std::vector<Drawn>& nets, const std::vector<double>& warm, double cell, double certain, int threads, double points = 1.5e6) : Drawing(b, numbers(nets), warm.size(), true, points) {
        for (const Drawn& n : nets) draw(n, warm, cell, certain, threads);
    }

private:
    int drawn = 0;

    static std::vector<int> numbers(const std::vector<Drawn>& nets) { std::vector<int> all; for (const Drawn& n : nets) all.push_back(n.net); return all; }
    void draw(const Drawn& n, const std::vector<double>& warm, double cell, double certain, int threads) {
        const int which = drawn++;
        Cut cut;
        answer(board, n.net, n.pins, n.amps, cell, certain, threads, true, &cut);
        Sparse solver(threads);
        Conductor c(board, n.net, cut.copper, cut.cell, n.pins, cut.level, &solver.helpers(), {}, true);
        c.solve(n.pins, n.amps, solver);
        const Places places(board, n.net);
        // Volts are against the first pin on that piece of the copper, as in the answer. Copper that no pin is joined to has none.
        std::vector<int> group(size_t(c.corners));
        std::iota(group.begin(), group.end(), 0);
        const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
        for (const Conductor::Element& e : c.elements) for (int i : e.corner) group[root(i)] = root(e.corner[0]);
        for (int i = 0; i < c.corners; i++) if (c.between[i].a >= 0) group[root(i)] = root(c.between[i].a);
        for (const Conductor::Rim& r : c.rims) for (const auto& [i, w] : r.around.share) group[root(i)] = root(r.hub);
        for (const Conductor::Joint& j : c.joints) group[root(c.rims[j.a].hub)] = root(c.rims[j.b].hub);
        std::map<int, std::vector<double>> zeros;
        for (size_t t = 0; t < n.pins.size(); t++) if (auto& z = zeros[root(c.corner_of(t))]; z.empty()) for (size_t s = 0; s < states; s++) z.push_back(c.level_of(t, s));
        for (const Conductor::Element& e : c.elements) {
            const Conductor::Piece& p = c.pieces[e.piece];
            const double size = c.h / (1 << p.level), side = e.size * size;
            const Vec low{c.origin.x + p.x * size, c.origin.y + p.y * size};
            const bool full = e.size > 1 || p.m.a > 1 - 1e-9;
            const auto known = zeros.find(root(e.corner[0]));
            if (known == zeros.end()) continue;
            const std::vector<double>& zero = known->second;
            each(low, low + Vec{side, side}, [&](size_t i, Vec at) {
                if (!full && (!places.copper(p.layer, at) || c.piece_at(p, at) != e.piece)) return;  // a cell can hold copper on both sides of a slit
                const double x = (at.x - low.x) / side, y = (at.y - low.y) / side;
                Layer& to = layers[p.layer];
                to.net[i] = which;
                const int* k = e.corner;
                for (size_t s = 0; s < states; s++) {
                    const double *u = c.volts[s].data(), a = u[k[0]], b = u[k[1]], d = u[k[2]], f = u[k[3]];
                    const Vec slope{((b - a) * (1 - y) + (f - d) * y) / side, ((d - a) * (1 - x) + (f - b) * x) / side};
                    to.of[2 * s][i] = float((a * (1 - x) * (1 - y) + b * x * (1 - y) + d * (1 - x) * y + f * x * y - zero[s]) * warm[s]);
                    to.of[2 * s + 1][i] = float(c.material.copper * length(slope));
                    to.way[s][i] = turn(-slope.x, -slope.y);
                }
            });
        }
        const size_t straight = c.joints.size() - cut.copper.straight.size();
        for (size_t j = straight; j < c.joints.size(); j++) {  // the stretches that a formula gives
            const Stretch& q = cut.copper.straight[j - straight];
            const double whole = length(q.b - q.a);
            const Vec d = (q.b - q.a) * (1 / whole);
            const auto known = zeros.find(root(c.rims[c.joints[j].a].hub));
            if (known == zeros.end()) continue;
            const std::vector<double>& zero = known->second;
            each({std::min(q.a.x, q.b.x) - q.r, std::min(q.a.y, q.b.y) - q.r}, {std::max(q.a.x, q.b.x) + q.r, std::max(q.a.y, q.b.y) + q.r}, [&](size_t i, Vec at) {
                const Vec from = at - q.a;
                const double x = from.x * d.x + from.y * d.y;
                if (x < 0 || x > whole || std::abs(from.y * d.x - from.x * d.y) > q.r) return;
                Layer& to = layers[q.layer];
                to.net[i] = which;
                for (size_t s = 0; s < states; s++) {
                    const double a = c.volts[s][c.rims[c.joints[j].a].hub], b = c.volts[s][c.rims[c.joints[j].b].hub];
                    to.of[2 * s][i] = float((a + (b - a) * x / whole - zero[s]) * warm[s]);
                    to.of[2 * s + 1][i] = float(c.material.copper * std::abs(b - a) / whole);
                    to.way[s][i] = turn(d.x * (a - b), d.y * (a - b));
                }
            });
        }
        for (size_t j = 0; j < straight; j++) if (const Conductor::Joint& q = c.joints[j]; q.via >= 0 || q.pad >= 0) {
            const Shape hole = q.via >= 0 ? Shape{{board.vias[size_t(q.via)].at}, board.vias[size_t(q.via)].r} : board.pads[size_t(q.pad)].hole;
            const int a = c.rims[q.a].layer, b = c.rims[q.b].layer;
            Shaft to{(hole.at[0] + hole.at.back()) * 0.5, hole.r, std::min(a, b), std::max(a, b), which, q.pad >= 0, {}, {}};
            for (size_t s = 0; s < states; s++) to.amps.push_back(q.siemens * (c.volts[s][c.rims[q.a].hub] - c.volts[s][c.rims[q.b].hub]) * (a < b ? 1 : -1));
            shafts.push_back(std::move(to));
        }
        drill_holes(cut.copper);
    }
};
