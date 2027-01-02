// picture.hpp: where in the copper the alternating current flows, as points on a grid (parts/drawing.hpp).
//
// A point has what the cell that lies there has: A for each mm of width, both faces of the copper together, which way that swings, and how far ahead of the current that is driven.
// It is drawn where the board has copper of the cell's net, so that the outline is that of the copper and not of the cells. Where two cells of a net share a square, such as two tracks of it that
// pass through, a point takes the one whose copper is nearer.
#pragma once
#include "alternating.hpp"
#include "../parts/drawing.hpp"
#include "../parts/things.hpp"

// One question: the cells of `s`, and what they carry in `at`, an answer at each frequency. `nets`: those of the question; `shown`: the number of each in the picture.
// `first`: for each state of the question, its first state in the picture: one for each frequency follows from there
inline void draw(Drawing& to, const Board& b, const Alternating& s, const std::vector<Driven>& nets, const std::vector<int>& shown, const std::vector<Alternating::Answer>& at, const std::vector<size_t>& first) {
    struct Taken { int cell = -1; float away = 0; };  // of each point: its cell, and how far the middle of that one's copper is
    std::vector<std::vector<Taken>> taken(to.layers.size(), std::vector<Taken>(size_t(to.wide) * to.tall));
    for (size_t k = 0; k < nets.size(); k++) if (nets[k].net >= 0) {
        const Places places(b, nets[k].net);
        for (size_t i = 0; i < s.cells.size(); i++) if (const Alternating::Cell& c = s.cells[i]; c.net == int(k)) {
            const Vec low{c.x, c.y}, middle = low + Vec{c.mx, c.my} * c.side;
            const bool full = c.full > 1 - 1e-9;
            to.each(low, low + Vec{c.side, c.side}, [&](size_t p, Vec v) {
                if (!full && !places.copper(c.layer, v)) return;
                Taken& t = taken[size_t(c.layer)][p];
                const float away = float(length(v - middle));
                if (t.cell < 0 || away < t.away) t = {int(i), away};
            });
        }
    }
    for (size_t l = 0; l < taken.size(); l++) for (size_t p = 0; p < taken[l].size(); p++) if (const int i = taken[l][p].cell; i >= 0) {
        to.layers[l].net[p] = shown[size_t(s.cells[size_t(i)].net)];
        for (size_t f = 0; f < at.size(); f++) {
            const Alternating::Answer& a = at[f];
            for (size_t q = 0; q < first.size(); q++) {
                const std::complex<double>* k = &a.amps[q][size_t(i) * size_t(a.values)];
                to.layers[l].of[first[q] + f][p] = float(std::sqrt(std::norm(k[0]) + std::norm(k[1])));
                const Drawing::Swing w = Drawing::swing(k[0], k[1]);
                to.layers[l].way[first[q] + f][p] = Drawing::turn(w.x, w.y);
                to.layers[l].ahead[first[q] + f][p] = Drawing::ahead(w.ahead);
            }
        }
    }
    for (const Driven& d : nets) if (d.net >= 0) to.drill_holes(copper_of(b, d.net));
    // What goes down through vias and legs. Questions after each other have the same ones
    const size_t states = to.layers.empty() ? 0 : to.layers[0].of.size();
    for (size_t i = 0; i < s.branches.size(); i++) if (const Alternating::Branch& r = s.branches[i]; r.r > 0 && r.from >= 0) {
        const int above = std::min(r.from, r.to), below = std::max(r.from, r.to);
        size_t k = 0;
        while (k < to.shafts.size() && !(to.shafts[k].at.x == r.at.x && to.shafts[k].at.y == r.at.y && to.shafts[k].from == above && to.shafts[k].to == below)) k++;
        if (k == to.shafts.size()) {
            int net = -1;
            for (const Via& v : b.vias) if (v.at.x == r.at.x && v.at.y == r.at.y) net = v.net;
            if (r.solid) for (const Pad& p : b.pads) if (p.plated && p.hole.at[0].x == r.at.x && p.hole.at[0].y == r.at.y) net = p.net;
            int which = 0;
            for (size_t n = 0; n < nets.size(); n++) if (nets[n].net == net) which = shown[n];
            to.shafts.push_back({r.at, r.r, above, below, which, r.solid, std::vector<double>(states, 0), std::vector<double>(states, 0)});
        }
        for (size_t f = 0; f < at.size(); f++) for (size_t q = 0; q < first.size(); q++) {
            const Drawing::Swing w = Drawing::swing(at[f].amps[q][s.cells.size() * size_t(at[f].values) + i], 0);  // counted from the second layer to the first
            to.shafts[k].amps[first[q] + f] = r.from < r.to ? -w.x : w.x;
            to.shafts[k].ahead[first[q] + f] = w.ahead;
        }
    }
}
