// What a slanted edge of copper needs, for src/ac/edge.hpp.
//
//   slant            strips alone at any angle, against the same strips along the lattice
//   slant --make     the table itself
//
// On the lattice a slanted edge is a stair of cells that are partly copper, each with the field of a whole square. What its cells have to add besides the number of a level edge, for a strip
// alone to have the same resistance and inductance as a level one: that is learnt here, as the mean over where the strip lies on the lattice. It never gets larger than kMost times the level
// number: where more would be needed, the strip hardly depends on it.
#include "../src/ac/alternating.hpp"
#include "known_ac.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
using C = std::complex<double>;
constexpr double kRho = 1 / 58e6;
static thread_local C given = 0;  // what is tried now
static C tried(double, double, double, double) { return given; }

struct Strip {
    double cell, depths;  // the cell in thicknesses, and skin depths in one thickness
    double across = 12;   // cells
    // Ohms and w henries for each metre: the difference between a strip and one twice as long
    C per_metre(double degrees, double shift, Team& team, bool table) const {
        const double t = 0.035, h = cell * t, wide = across * h, l0 = 2 * wide, d = t * 1e-3 / depths, hertz = kRho / (known::pi * known::mu0 * d * d);
        C z[2];
        for (int k : {0, 1}) {
            const double l = (k + 1) * l0;
            Board b;
            b.gap = {0.2}; b.thick = {t, t}; b.stackup = true; b.layers = {"L1", "L2"}; b.nets = {"", "N"};
            const Vec middle = Vec{40, 40} + kicad::turned({0, shift * h}, degrees);
            const auto box = [&](double x0, double y0, double x1, double y1) { std::vector<Vec> at{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; for (Vec& v : at) v = middle + kicad::turned(v, degrees); return kicad::polygon(at); };
            b.copper.push_back({1, 0, box(0, -wide / 2, l, wide / 2)});
            b.pads.push_back({"A.1", 1, false, {0}, {box(0, -wide / 2, h, wide / 2)}, false, {}});
            b.pads.push_back({"B.1", 1, false, {0}, {box(l - h, -wide / 2, l, wide / 2)}, false, {}});
            Alternating s(b, {{1, {{"A.1", {0}}, {"B.1", {1}}}, {{1, -1}}}}, h * 4, [&](int, int, Vec) { return h; }, team);
            if (!table) s.leaning = tried;
            z[k] = s.at(hertz, 1e-7).ohm[0];
        }
        return (z[1] - z[0]) / (l0 * 1e-3);
    }
    C level(Team& team) const { return (per_metre(0, .27, team, true) + per_metre(0, .4, team, true)) / 2.; }
};

static C learn(Strip s, double lean, double cut = -1) {  // cut: of an edge at 45 degrees, where it cuts the sides of a cell; both edges alike
    const int places = cut < 0 ? 8 : 1;
    if (cut >= 0) s.across = std::sqrt(2.) * (9 + cut);
    Team team(1);
    const double degrees = std::atan(lean) * 180 / known::pi, most = (s.cell < 1 ? 0.5 : 1.5) * std::abs(at_edge(s.cell, s.depths));
    const C want = s.level(team);
    const auto off = [&](C number) { given = number; C sum = 0; for (int k = 0; k < places; k++) sum += s.per_metre(degrees, cut < 0 ? (k + .5) / places : 0, team, false) / double(places); return sum - want; };
    C now = 0, e = off(0);
    const C slope = (off(C(0, .003)) - e) / C(0, .003);
    for (int k = 0; k < 6; k++) {
        C next = now - e / slope;
        if (std::abs(next) > most) next *= most / std::abs(next);
        if (std::abs(next - now) < 1e-4) break;
        now = next; e = off(now);
    }
    return now;
}

int main(int argc, char** argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--make")) {
        Team team(std::max(1, int(std::thread::hardware_concurrency())));
        std::vector<C> all(std::size(edge::kLean));
        const auto at = [](int row, int cell, int depth) { return (size_t(row) * edge::kLeanCells + cell) * edge::kLeanDepths + depth; };
        constexpr double cuts[edge::kCuts] = {0.02, 0.25, 0.5, 0.75, 0.98};
        team.run(int(all.size()), [&](int k) {
            const int row = k / edge::kLeanDepths / edge::kLeanCells, slow = edge::kLeans - 1;
            const Strip s{std::exp2(edge::kLeanCell0 + k / edge::kLeanDepths % edge::kLeanCells), std::exp2(edge::kLeanDepth0 + k % edge::kLeanDepths)};
            all[k] = row < slow ? learn(s, .25 * (1 + row)) : learn(s, 1, cuts[row - slow]);
        });
        // Where a skin depth is just as wide as a small cell, both faces of the strip together hardly depend on the number at all: the mean of its neighbours
        for (int row = 0; row < edge::kLeans - 1 + edge::kCuts; row++) all[at(row, 0, 3)] = (all[at(row, 0, 2)] + all[at(row, 0, 4)]) / 2.;
        for (size_t i = 0; i < all.size(); i++) printf("%s{%#.4gf, %#.4gf},%s", i % edge::kLeanDepths ? " " : "        ", all[i].real(), all[i].imag(), (i + 1) % edge::kLeanDepths ? "" : "\n");
        return 0;
    }
    // Strips the table has not seen: other angles, cells, depths, widths and places
    const auto start = std::chrono::steady_clock::now();
    constexpr int kTries = 60;
    std::mt19937 dice(7);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    struct Try { Strip s; double degrees, shift; C off, before; };
    std::vector<Try> all;
    for (int k = 0; k < kTries; k++) all.push_back({{std::exp2(any(-1.5, 3)), std::exp2(any(-1, 2.5)), 12 + std::floor(any(0, 12))}, k % 3 ? any(-45, 45) : k % 2 ? 45 : -45, any(0, 1), 0, 0});  // a third at 45 degrees, as on boards
    Team team(std::max(1, std::min(8, int(std::thread::hardware_concurrency()))));
    team.run(kTries, [&](int k) {
        Try& q = all[k];
        Team one(1);
        given = 0;
        const C want = q.s.level(one), z = q.s.per_metre(q.degrees, q.shift, one, true), raw = q.s.per_metre(q.degrees, q.shift, one, false);
        const auto part = [&](C v) { return C(std::abs(v.real() / want.real() - 1), std::abs(v.imag() / want.imag() - 1)); };
        q.off = part(z); q.before = part(raw);
    });
    double ohms = 0, henries = 0, mean = 0, before = 0; int worst = 0;
    for (int k = 0; k < kTries; k++) { const Try& q = all[k]; if (q.off.real() > ohms) { ohms = q.off.real(); worst = k; } henries = std::max(henries, q.off.imag()); mean += q.off.real() / kTries; before += q.before.real() / kTries; }
    if (getenv("EACH")) for (const Try& q : all) printf("%5.1f degrees, shift %.2f, cell %.2f, depths %.2f, %.0f across: ohms %.3f (without %.3f) henries %.4f (without %.4f)\n", q.degrees, q.shift, q.s.cell, q.s.depths, q.s.across, q.off.real(), q.before.real(), q.off.imag(), q.before.imag());
    const Try& w = all[worst];
    printf("what happens at a slanted edge | %d | %.3e | 1.5e-1 | %.1f | ohms; on average %.1f%%, without the table %.1f%%; henries %.2f%%; worst: %.0f degrees, a cell of %.2g thicknesses, %.2g skin depths\n", kTries, ohms,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), 100 * mean, 100 * before, 100 * henries, w.degrees, w.s.cell, w.s.depths);
}
