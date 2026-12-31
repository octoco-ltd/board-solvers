// picture.hpp: where in the copper the alternating current flows, as points on a grid (parts/drawing.hpp).
//
// A point has what the cell that lies there has: A for each mm of width, both faces of the copper together, however it swings. Which way it flows and how far ahead it runs isn't shown.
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
            }
        }
    }
    for (const Driven& d : nets) if (d.net >= 0) to.drill_holes(copper_of(b, d.net));
}
