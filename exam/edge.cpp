// What happens at an edge of copper, for src/edge.hpp.
//
//   edge            the table against numbers learnt afresh, between its own points
//   edge --make     the table itself
//
// The number is learnt from a strip alone: twice the same strip, once in tiny filaments (exact, cross_section.hpp) and once as solver 2 sees it: two flat faces on a lattice of squares. What the
// cells at both edges have to add for the strip to have the same resistance and inductance, that is the number. It hangs on how full the last square is: the field of its current is that of the
// whole square. With less than half of it full it has the same current per width as the square inside of it, and the number is for the two together.
#include "../src/ac/edge.hpp"
#include "../src/parts/threads.hpp"
#include "cross_section.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
using namespace known;

static double flat_log(double x, double h, double a, double b) {
    const auto twice = [&](double u) { const double q = u * u + h * h; return q == 0 ? 0 : (u * u - h * h) / 4 * std::log(q) - 0.75 * u * u + (h != 0 ? std::abs(h) * u * std::atan(u / std::abs(h)) : 0); };
    if (std::hypot(x, h) > 300 * std::max(a, b)) return std::log(std::hypot(x, h));
    return (twice(x + (a + b) / 2) + twice(x - (a + b) / 2) - twice(x + (a - b) / 2) - twice(x - (a - b) / 2)) / (a * b);
}
using Edge = std::function<C(double)>;  // extra volts per metre for each ampere in the cell (or two) at an edge whose last square is so full, both faces together
// One strip from lo to hi, t thick, on a lattice of squares s wide, as src/ac/alternating.hpp sees it: of each square the current in both faces and how it bends within the square, and the field with
// what changes within squares (Alternating::sharpened)
class Lattice {
public:
    Lattice(double lo, double hi, double t, double s, double rho, double f) : s(s) {
        const int from = int(std::floor(lo / s + 1e-9));
        n = int(std::ceil(hi / s - 1e-9)) - from;
        full.assign(n, 1.);
        full[0] = from + 1 - lo / s; full[n - 1] = hi / s - (from + n - 1);
        const double omega = 2 * pi * f;
        const C g = std::sqrt(C(0, omega * mu0 / rho)), eta = g * rho, x = g * t / 2., ev = eta / std::tanh(x), od = 1. / (1. / std::tanh(x) / eta - 2. / C(0, omega * mu0 * t));
        const int m = 2 * n, u = 3 * n;  // squares in each face; unknown: A/m in each face, then the bend
        // The current at the border of two squares is the mean of both, each by how full it is
        std::vector<double> within(size_t(n) * n), slope(size_t(n) * n);  // slope: of what squares have, how much it grows across a square, in half
        for (int i = 0; i < n; i++) for (int side : {-1, 1}) {
            const int j = i + side;
            const double other = j >= 0 && j < n ? full[j] / (full[i] + full[j]) : 0;
            slope[size_t(i) * n + i] += side * (1 - other) / 2;
            if (other == 0) continue;
            slope[size_t(i) * n + j] += side * other / 2;
            if (kInside && (open(i) || open(j))) continue;
            const double w = full[i] * s / 6 * other * other;
            within[size_t(i) * n + i] += w; within[size_t(j) * n + j] += w; within[size_t(i) * n + j] -= w; within[size_t(j) * n + i] -= w;
        }
        std::vector<double> spread, flow(size_t(m) * u);  // amps in each face of each square, for each unknown
        for (int i = 0; i < n; i++) spread.push_back(s * full[i] * (1 + full[i] * full[i]) / 12);
        for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) flow[size_t(i) * u + j] = (i == j ? full[i % n] * s : 0) + within[size_t(i % n) * n + j % n] / 2;
        for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) flow[size_t(i) * u + m + j] = spread[j] * slope[size_t(j) * n + i % n] / 2;
        std::vector<double> near(n), far(n);
        for (int d = 0; d < n; d++) { near[d] = flat_log(d * s, 0, s, s); far[d] = flat_log(d * s, t, s, s); }
        std::vector<double> half(size_t(m) * u);
        for (int i = 0; i < m; i++) for (int l = 0; l < m; l++) { const double z = -f * mu0 * (i / n == l / n ? near : far)[std::abs(i % n - l % n)]; for (int j = 0; j < u; j++) half[size_t(i) * u + j] += z * flow[size_t(l) * u + j]; }
        std::vector<double> field(size_t(u) * u);
        for (int l = 0; l < m; l++) for (int i = 0; i < u; i++) if (const double w = flow[size_t(l) * u + i]; w != 0) for (int j = 0; j < u; j++) field[size_t(i) * u + j] += w * half[size_t(l) * u + j];
        all.resize(size_t(u) * u);
        for (int i = 0; i < u; i++) for (int j = 0; j < u; j++) {
            C z = C(0, field[size_t(i) * u + j]);
            if (i < m && j < m) { z += ev / 2. * within[size_t(i % n) * n + j % n]; if (i % n == j % n) z += (i == j ? ev + od : ev - od) / 2. * full[i % n] * s; }
            else if (i == j) z += (ev / 2. + C(0, omega * mu0 / (4 * pi) * 0.1 * 8 * (std::asinh(1.) - (std::sqrt(2.) - 1) / 3) * s)) * spread[i - m];
            all[size_t(i) * u + j] = z;
        }
    }
    // Volts per metre for 1 A
    C volts(const Edge& edge) const {
        const int m = 2 * n, u = 3 * n, k = u + 1;
        std::vector<C> a(size_t(u) * k);
        const auto place = [&](int i) { return i < m ? (i / n) * n + group(i % n) : i; };
        for (int i = 0; i < u; i++) for (int j = 0; j < u; j++) {
            C z = all[size_t(i) * u + j];
            if (i < m && j < m && group(i % n) == group(j % n)) for (int e : {0, n - 1}) if (group(i % n) == group(e)) z += full[i % n] * s * edge(full[e]) * full[j % n] * s;
            a[size_t(place(i)) * k + place(j)] += z;
        }
        for (int i = 0; i < m; i++) { a[size_t(place(i)) * k + u] += full[i % n] * s; if (place(i) != i) a[size_t(i) * k + i] = 1; }
        eliminate(a, u, 1);
        C sum = 0;
        for (int i = 0; i < m; i++) sum += a[size_t(place(i)) * k + u] * full[i % n] * s;
        return 1. / sum;
    }
    static inline bool kInside = std::getenv("INSIDE");
private:
    int group(int i) const { return i == 0 && full[0] < 0.5 ? 1 : i == n - 1 && full[n - 1] < 0.5 ? n - 2 : i; }
    bool open(int i) const { return group(i) == group(0) || group(i) == group(n - 1); }  // at an edge
    double s;
    int n;
    std::vector<double> full;
    std::vector<C> all;
};
static C learn(double c, double t, double rho, double f, int cells, double full) {  // the number that makes a strip alone right
    const double half = (cells / 2. + (full < 1 ? full : 0)) * c, middle = cells % 2 * c / 2;
    const C want = bars({{0, 0, 2 * half, t, 2 * half > 3e-3 ? 80 : 50, 9, 1.}}, rho, f)[0].volts;
    const Lattice strip(middle - half, middle + half, t, c, rho, f);
    const auto off = [&](C z) { return strip.volts([&](double) { return z; }) - want; };
    C z0 = 0, z1 = C(1, 1) * 2. * pi * f * mu0 * 0.01, e0 = off(z0), e1 = off(z1);
    for (int k = 0; k < 12 && std::abs(e1) > 1e-9 * std::abs(want); k++) { const C z = z1 - e1 * (z1 - z0) / (e1 - e0); z0 = z1; e0 = e1; z1 = z; e1 = off(z1); }
    return z1;
}

static C afresh(double cell, double depth, double full) {  // cell: of the thickness. depth: skin depths in it
    const double t = 35e-6, rho = 1 / 58e6, d = t / depth, f = rho / (pi * mu0 * d * d);
    return learn(cell * t, t, rho, f, std::max(12, int(std::ceil(8 / cell))), full) / (2 * pi * f * mu0);
}

int main(int argc, char** argv) {
    Team team(6);
    if (argc > 1 && !std::strcmp(argv[1], "--make")) {
        constexpr double full[edge::kFulls] = {1, 0.25, 0.499999, 0.5, 0.75};
        std::vector<C> all(size_t(edge::kCells) * edge::kDepths * edge::kFulls);
        team.run(int(all.size()), [&](int k) { all[k] = afresh(std::exp2(edge::kCell0 + edge::kCellStep * (k / edge::kDepths % edge::kCells)), std::exp2(edge::kDepth0 + edge::kDepthStep * (k % edge::kDepths)), full[k / edge::kDepths / edge::kCells]); });
        for (size_t i = 0; i < all.size(); i++) printf("%s{%#.4gf, %#.4gf}, %s", i % edge::kDepths ? "" : "        ", all[i].real(), all[i].imag(), (i + 1) % edge::kDepths ? "" : "\n");
        return 0;
    }
    for (const bool partly : {false, true}) {  // partly: the last cell isn't full. The number passes through nothing there, so it is counted against that of a full cell
        const auto start = std::chrono::steady_clock::now();
        std::mt19937 g(5);
        const int tries = partly ? 90 : 60;
        std::vector<double> cell(tries), depth(tries), full(tries, 1.), error(tries);
        for (int k = 0; k < tries; k++) { cell[k] = std::exp2(std::uniform_real_distribution<double>(-1.5, 4.5)(g)); depth[k] = std::exp2(std::uniform_real_distribution<double>(-1, 3)(g)); }
        if (partly) for (double& a : full) a = std::uniform_real_distribution<double>(0.02, 1)(g);
        team.run(tries, [&](int k) { const C want = afresh(cell[k], depth[k], full[k]); error[k] = std::abs(at_edge(cell[k], depth[k], full[k]) - want) / std::max(std::abs(want), partly ? std::abs(at_edge(cell[k], depth[k])) : 0); });
        const int worst = int(std::max_element(error.begin(), error.end()) - error.begin());
        printf("what happens at an edge%s | %d | %.3e | 5e-2 | %.1f | worst: a cell of %.2g thicknesses, %.2g skin depths in it, %.0f%% full\n", partly ? " in a cell" : "", tries, error[worst], std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), cell[worst], depth[worst], 100 * full[worst]);
    }
}
