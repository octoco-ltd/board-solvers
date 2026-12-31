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
// One strip from lo to hi, t thick, on a lattice of squares s wide: volts per metre for 1 A
static C on_lattice(double lo, double hi, double t, double s, double rho, double f, const Edge& edge) {
    const int from = int(std::floor(lo / s + 1e-9)), n = int(std::ceil(hi / s - 1e-9)) - from;
    std::vector<double> full(n, 1.);
    full[0] = from + 1 - lo / s; full[n - 1] = hi / s - (from + n - 1);
    const auto group = [&](int i) { return i == 0 && full[0] < 0.5 ? 1 : i == n - 1 && full[n - 1] < 0.5 ? n - 2 : i; };
    const double omega = 2 * pi * f;
    const C g = std::sqrt(C(0, omega * mu0 / rho)), eta = g * rho, x = g * t / 2., ev = eta / std::tanh(x), od = 1. / (1. / std::tanh(x) / eta - 2. / C(0, omega * mu0 * t));
    const int m = 2 * n, k = m + 1;
    std::vector<C> a(size_t(m) * k);
    std::vector<double> near(n), far(n);
    for (int d = 0; d < n; d++) { near[d] = flat_log(d * s, 0, s, s); far[d] = flat_log(d * s, t, s, s); }
    for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) {
        const int p = i % n, q = j % n, gp = group(p), gq = group(q);
        C z = C(0, -f * mu0 * (i / n == j / n ? near : far)[std::abs(p - q)]);
        if (p == q) z += (i == j ? ev + od : ev - od) / 2. / (full[p] * s);
        if (gp == gq) for (int e : {0, n - 1}) if (gp == group(e)) z += edge(full[e]);
        a[size_t((i / n) * n + gp) * k + (j / n) * n + gq] += full[p] * s * z * full[q] * s;
    }
    for (int i = 0; i < m; i++) { a[size_t((i / n) * n + group(i % n)) * k + m] += full[i % n] * s; if (group(i % n) != i % n) a[size_t(i) * k + i] = 1; }
    eliminate(a, m, 1);
    C all = 0;
    for (int i = 0; i < m; i++) all += a[size_t((i / n) * n + group(i % n)) * k + m] * full[i % n] * s;
    return 1. / all;
}
static C learn(double c, double t, double rho, double f, int cells, double full) {  // the number that makes a strip alone right
    const double half = (cells / 2. + (full < 1 ? full : 0)) * c, middle = cells % 2 * c / 2;
    const C want = bars({{0, 0, 2 * half, t, 2 * half > 3e-3 ? 80 : 50, 9, 1.}}, rho, f)[0].volts;
    const auto off = [&](C z) { return on_lattice(middle - half, middle + half, t, c, rho, f, [&](double) { return z; }) - want; };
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
        for (size_t i = 0; i < all.size(); i++) printf("%s{%.4gf, %.4gf}, %s", i % edge::kDepths ? "" : "        ", all[i].real(), all[i].imag(), (i + 1) % edge::kDepths ? "" : "\n");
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
