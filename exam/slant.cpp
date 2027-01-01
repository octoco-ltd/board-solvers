// What a slanted edge of copper needs, for src/ac/edge.hpp.
//
//   slant            strips alone at any angle, against the same strips along the lattice
//   slant --make     the table itself, in about a quarter of an hour on 4 cores
//   slant --make 6   the rows for one size of cell, with how far off each strip is before and after
//
// On the lattice a slanted edge is a stair of cells that are partly copper, each with the field of a whole square. What its cells have to add besides the number of a level edge, for a strip
// alone to have the same resistance and inductance as a level one: that is learnt here, over strips at many angles that lie anywhere on the lattice, seen the way the solver sees them.
#include "../src/ac/alternating.hpp"
#include "known_ac.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <array>
#include <random>
using C = std::complex<double>;
constexpr double kRho = 1 / 58e6;
static std::vector<std::array<float, 2>> table;  // what is tried now
static C tried(double cell, double depths, double lean, double full) { return from_table(reinterpret_cast<const float (*)[2]>(table.data()), cell, depths, lean, full); }

struct Strip {
    double cell, depths;  // the cell in thicknesses, and skin depths in one thickness
    double across = 12;   // cells
    double gap = 0;       // cells to a second strip like it, with the current the other way. 0: there is none
    // Ohms and w henries for each metre: the difference between a strip and one twice as long
    C per_metre(double degrees, double shift, Team& team, bool learnt) const {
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
            std::vector<Driven> nets{{1, {{"A.1", {0}}, {"B.1", {1}}}, {{1, -1}}}};
            if (gap > 0) {
                const double y = wide + gap * h;
                b.nets.push_back("M");
                b.copper.push_back({2, 0, box(0, y - wide / 2, l, y + wide / 2)});
                b.pads.push_back({"A.2", 2, false, {0}, {box(0, y - wide / 2, h, y + wide / 2)}, false, {}});
                b.pads.push_back({"B.2", 2, false, {0}, {box(l - h, y - wide / 2, l, y + wide / 2)}, false, {}});
                nets.push_back({2, {{"A.2", {2}}, {"B.2", {3}}}, {{-1, 1}}});
            }
            Alternating s(b, nets, h * 4, [&](int, int, Vec) { return h; }, team);
            if (!learnt) s.leaning = tried;
            z[k] = s.at(hertz, learnt ? 1e-7 : 1e-5).ohm[0];
        }
        return (z[1] - z[0]) / (l0 * 1e-3);
    }
    C level(Team& team) const { return (per_metre(0, .27, team, true) + per_metre(0, .4, team, true)) / 2.; }
};

constexpr double kNear = 1;
constexpr int kRows = edge::kLeans - 1 + edge::kCuts;  // three slants, then an edge at 45 degrees by where it cuts the sides of a cell

// All rows together, for cells and depths right at a place of the table: strips at many angles and places, each with the number that the solver takes for what it sees of an edge there.
// Least squares over how far off their ohms and henries are, twice, as the answer isn't quite straight in the numbers
static std::array<C, kRows> learn(const Strip& s, int cell, int depth, Team& team, const std::array<C, kRows>& before, bool say = false) {
    const double most = (s.cell < 1 ? 0.5 : 1.5) * std::abs(at_edge(s.cell, s.depths));
    struct Try { double degrees, shift, across, gap = 0; };
    std::vector<Try> tries;
    for (int k = 0; k < 21; k++) tries.push_back({std::atan(.142 * (1 + k / 3)) * 180 / known::pi, std::fmod(.09 + .33 * (k % 3) + .07 * (k / 3), 1.), 12 + .37 * (k % 3)});
    for (int k = 0; k < 14; k++) tries.push_back({45, std::fmod((k + .5) / 7, 1.) * std::sqrt(2.), std::sqrt(2.) * (9 + std::fmod(.19 * k, 1.))});  // the usual slant of tracks counts for more
    // And two that face each other with the current the other way: there one edge has most of it, and what an edge takes can't hide behind the other one
    for (int k = 0; k < 16; k++) tries.push_back({45, std::fmod((k + .3) / 16, 1.) * std::sqrt(2.), std::sqrt(2.) * (8 + std::fmod(.31 * k, 1.)), 3 + 1.13 * (k % 4)});
    for (int k = 0; k < 7; k++) tries.push_back({std::atan(.142 * (1 + k)) * 180 / known::pi, std::fmod(.2 + .37 * k, 1.), 12.2, 3.3 + 1.3 * (k % 3)});
    std::array<C, kRows> number = before;  // of the depth before: what the strips leave open stays near to that, as the solver goes in a straight line from one depth to the next
    for (int r = 0; r < kRows; r++) { table[(size_t(r) * edge::kLeanCells + size_t(cell)) * edge::kLeanDepths + size_t(depth)] = {float(number[r].real()), float(number[r].imag())}; }
    const auto put = [&](int row, C v) { table[(size_t(row) * edge::kLeanCells + size_t(cell)) * edge::kLeanDepths + size_t(depth)] = {float(v.real()), float(v.imag())}; };
    // every strip on a thread of its own
    const auto each = [&](const auto& of) { std::vector<C> z(tries.size()); team.run(int(z.size()), [&](int i) { Team one(1); Strip q = s; q.across = tries[size_t(i)].across; q.gap = tries[size_t(i)].gap; z[size_t(i)] = of(q, tries[size_t(i)], one); }); return z; };
    const std::vector<C> want = each([](const Strip& q, const Try&, Team& one) { return q.level(one); });
    const auto run = [&] { return each([](const Strip& q, const Try& t, Team& one) { return q.per_metre(t.degrees, t.shift, one, false); }); };
    const auto show = [&](const std::vector<C>& now) {
        for (size_t i = 0; i < now.size(); i++) fprintf(stderr, "%s%+.1f", i == 21 || i == 35 || i == 51 ? " | " : " ", 100 * (now[i].real() / want[i].real() - 1));
        fprintf(stderr, "\n       "); for (size_t i = 0; i < now.size(); i++) fprintf(stderr, "%s%+.2f", i == 21 ? " | " : " ", 100 * (now[i].imag() / want[i].imag() - 1));
        fprintf(stderr, "\n"); 
    };
    for (int round = 0; round < 2; round++) {
        const std::vector<C> now = run();
        if (say) { fprintf(stderr, "round %d", round); show(now); }
        std::vector<std::vector<C>> slope;
        for (int r = 0; r < kRows; r++) { constexpr double step = .002; put(r, number[r] + step); slope.push_back(run()); for (size_t i = 0; i < now.size(); i++) slope.back()[i] = (slope.back()[i] - now[i]) / step; put(r, number[r]); }
        // real and imaginary part of each number; of each strip its ohms, and its henries three times as heavy
        constexpr int n = 2 * kRows;
        double a[n][n + 1] = {};
        for (size_t i = 0; i < now.size(); i++) for (int part : {0, 1}) {
            double row[n + 1];
            const double weight = part ? 3 / want[i].imag() : 1 / want[i].real();
            for (int r = 0; r < kRows; r++) { const C d = slope[r][i]; row[2 * r] = weight * (part ? d.imag() : d.real()); row[2 * r + 1] = weight * (part ? d.real() : -d.imag()); }
            const C off = want[i] - now[i];
            row[n] = weight * (part ? off.imag() : off.real());
            for (int p = 0; p < n; p++) for (int q = 0; q <= n; q++) a[p][q] += row[p] * row[q];
        }
        for (int p = 0; p < n; p++) { const C away = number[p / 2] - before[p / 2]; a[p][p] += kNear; a[p][n] -= kNear * (p % 2 ? away.imag() : away.real()); }  // what a strip hardly depends on stays small
        for (int p = 0; p < n; p++) for (int i = 0; i < n; i++) if (i != p) { const double q = a[i][p] / a[p][p]; for (int j = p; j <= n; j++) a[i][j] -= q * a[p][j]; }
        for (int r = 0; r < kRows; r++) { number[r] += C(a[2 * r][n] / a[2 * r][2 * r], a[2 * r + 1][n] / a[2 * r + 1][2 * r + 1]); if (std::abs(number[r]) > most) number[r] *= most / std::abs(number[r]); put(r, number[r]); }
    }
    if (say) { fprintf(stderr, "after  "); show(run()); for (C v : number) fprintf(stderr, "  %+.4f%+.4fi", v.real(), v.imag()); fprintf(stderr, "   at most %.4f\n", most); }
    return number;
}

int main(int argc, char** argv) {
    table.assign(std::size(edge::kLean), {0, 0});
    if (argc > 1 && !std::strcmp(argv[1], "--make")) {
        Team team(std::max(1, int(std::thread::hardware_concurrency())));
        std::vector<C> all(std::size(edge::kLean));
        const auto at = [](int row, int cell, int depth) { return (size_t(row) * edge::kLeanCells + cell) * edge::kLeanDepths + depth; };
        table.assign(all.size(), {0, 0});
        const bool deeper = argc > 2 && !std::strcmp(argv[2], "deeper");  // the last columns only, when the table got more of them
        const int only = argc > 2 && !deeper ? atoi(argv[2]) : -1, from = deeper ? 5 : 0;  // one size of cell, the others as they are
        if (only >= 0 || deeper) for (size_t i = 0; i < all.size(); i++) all[i] = {edge::kLean[i][0], edge::kLean[i][1]};
        for (int cell = 2; cell < edge::kLeanCells; cell++) if (only < 0 || cell == only) {  // the first two are smaller than any cell may be
            std::array<C, kRows> number{};
            if (from > 0) for (int row = 0; row < kRows; row++) number[size_t(row)] = {edge::kLean[at(row, cell, from - 1)][0], edge::kLean[at(row, cell, from - 1)][1]};
            for (int depth = from; depth < edge::kLeanDepths; depth++) {
                number = learn({std::exp2(edge::kLeanCell0 + edge::kLeanCellStep * cell), std::exp2(edge::kLeanDepth0 + depth)}, cell, depth, team, number, only >= 0);
                for (int row = 0; row < kRows; row++) for (int c = cell == 2 ? 0 : cell; c <= cell; c++) all[at(row, c, depth)] = number[size_t(row)];
                fprintf(stderr, "%d %d done\n", cell, depth);
            }
        }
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
    for (int k = 0; k < kTries; k++) all.push_back({{std::exp2(any(-1.5, 3)), std::exp2(any(-1, k % 4 ? 2.5 : 5)), 12 + std::floor(any(0, 12))}, k % 3 ? any(-45, 45) : k % 2 ? 45 : -45, any(0, 1), 0, 0});  // a third at 45 degrees, as on boards
    Team team(std::max(1, std::min(8, int(std::thread::hardware_concurrency()))));
    team.run(kTries, [&](int k) {
        Try& q = all[k];
        Team one(1);
        const C want = q.s.level(one), z = q.s.per_metre(q.degrees, q.shift, one, true), raw = q.s.per_metre(q.degrees, q.shift, one, false);
        const auto part = [&](C v) { return C(std::abs(v.real() / want.real() - 1), std::abs(v.imag() / want.imag() - 1)); };
        q.off = part(z); q.before = part(raw);
    });
    double ohms = 0, henries = 0, mean = 0, before = 0; int worst = 0;
    for (int k = 0; k < kTries; k++) { const Try& q = all[k]; if (q.off.real() > ohms) { ohms = q.off.real(); worst = k; } henries = std::max(henries, q.off.imag()); mean += q.off.real() / kTries; before += q.before.real() / kTries; }
    if (getenv("EACH")) for (const Try& q : all) printf("%5.1f degrees, shift %.2f, cell %.2f, depths %.2f, %.0f across: ohms %.3f (without %.3f) henries %.4f (without %.4f)\n", q.degrees, q.shift, q.s.cell, q.s.depths, q.s.across, q.off.real(), q.before.real(), q.off.imag(), q.before.imag());
    const Try& w = all[worst];
    printf("what happens at a slanted edge | %d | %.3e | 1.5e-1 | %.1f | ohms; on average %.1f%% (1 allowed), without the table %.1f%%; henries %.2f%%; worst: %.0f degrees, a cell of %.2g thicknesses, %.2g skin depths\n", kTries, mean > 0.01 ? 1 : ohms,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), 100 * mean, 100 * before, 100 * henries, w.degrees, w.s.cell, w.s.depths);
}
