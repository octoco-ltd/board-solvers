// What happens at an edge of copper, for src/edge.hpp.
//
//   edge            the table against numbers learnt afresh, between its own points
//   edge --make     the table itself, in about four minutes; edge --make rest: the one for charge at rest; edge --make narrow: for strips so narrow that one edge feels the other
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
// One strip from lo to hi, t thick, on a lattice of squares s wide, as src/ac/alternating.hpp sees it: of each square the current in both faces, and the field with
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
        const int m = 2 * n;  // squares in each face; unknown: A/m in each
        // The current at the border of two squares is the mean of both, each by how full it is
        std::vector<double> within(size_t(n) * n);
        for (int i = 0; i < n; i++) for (int side : {-1, 1}) {
            const int j = i + side;
            if (j < 0 || j >= n || open(i) || open(j)) continue;
            const double other = full[j] / (full[i] + full[j]), w = full[i] * s / 6 * other * other;
            within[size_t(i) * n + i] += w; within[size_t(j) * n + j] += w; within[size_t(i) * n + j] -= w; within[size_t(j) * n + i] -= w;
        }
        std::vector<double> flow(size_t(m) * m);  // amps in each face of each square, for each unknown
        for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) flow[size_t(i) * m + j] = (i == j ? full[i % n] * s : 0) + within[size_t(i % n) * n + j % n] / 2;
        std::vector<double> near(n), far(n);
        for (int d = 0; d < n; d++) { near[d] = flat_log(d * s, 0, s, s); far[d] = flat_log(d * s, t, s, s); }
        std::vector<double> half(size_t(m) * m);
        for (int i = 0; i < m; i++) for (int l = 0; l < m; l++) { const double z = -f * mu0 * (i / n == l / n ? near : far)[std::abs(i % n - l % n)]; for (int j = 0; j < m; j++) half[size_t(i) * m + j] += z * flow[size_t(l) * m + j]; }
        std::vector<double> field(size_t(m) * m);
        for (int l = 0; l < m; l++) for (int i = 0; i < m; i++) if (const double w = flow[size_t(l) * m + i]; w != 0) for (int j = 0; j < m; j++) field[size_t(i) * m + j] += w * half[size_t(l) * m + j];
        all.resize(size_t(m) * m);
        for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) {
            C z = C(0, field[size_t(i) * m + j]) + ev / 2. * within[size_t(i % n) * n + j % n];
            if (i % n == j % n) z += (i == j ? ev + od : ev - od) / 2. * full[i % n] * s;
            all[size_t(i) * m + j] = z;
        }
    }
    // Volts per metre for 1 A
    C volts(const Edge& edge) const {
        const int m = 2 * n, k = m + 1;
        std::vector<C> a(size_t(m) * k);
        const auto place = [&](int i) { return (i / n) * n + group(i % n); };
        for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) {
            C z = all[size_t(i) * m + j];
            if (group(i % n) == group(j % n)) for (int e : {0, n - 1}) if (group(i % n) == group(e)) z += full[i % n] * s * edge(full[e]) * full[j % n] * s;
            a[size_t(place(i)) * k + place(j)] += z;
        }
        for (int i = 0; i < m; i++) { a[size_t(place(i)) * k + m] += full[i % n] * s; if (place(i) != i) a[size_t(i) * k + i] = 1; }
        eliminate(a, m, 1);
        C sum = 0;
        for (int i = 0; i < m; i++) sum += a[size_t(place(i)) * k + m] * full[i % n] * s;
        return 1. / sum;
    }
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
    const double depths = t * std::sqrt(pi * f * mu0 / rho), finer = std::max(depths, 8.);  // no filament at the surface thicker than a quarter of a skin depth or so
    const C want = alone(2 * half, t, int(std::ceil(pi / 4 * std::sqrt(finer * 2 * half / t / 0.25))), int(std::ceil(pi / 4 * std::sqrt(finer / 0.25))), rho, f);
    const Lattice strip(middle - half, middle + half, t, c, rho, f);
    const auto off = [&](C z) { return strip.volts([&](double) { return z; }) - want; };
    C z0 = 0, z1 = C(1, 1) * 2. * pi * f * mu0 * 0.01, e0 = off(z0), e1 = off(z1);
    for (int k = 0; k < 12 && std::abs(e1) > 1e-9 * std::abs(want); k++) { const C z = z1 - e1 * (z1 - z0) / (e1 - e0); z0 = z1; e0 = e1; z1 = z; e1 = off(z1); }
    return z1;
}

// The same for charge at rest: a bar alone, all of it at one voltage. Exact by panels on its four sides, small towards the corners. Volts times e0 for 1 C on each metre, against a point 1 m away
static double bar_at_rest(double w, double t) {
    struct Panel { double x0, y0, x1, y1; };
    std::vector<Panel> all;
    const auto side = [&](double x0, double y0, double x1, double y1) {
        std::vector<double> at{0};  // half a side, from the corner on
        const double l = std::hypot(x1 - x0, y1 - y0) / 2, first = std::min(w, t) * 2e-5;
        for (double p = first; at.back() + p < l; p = std::min(p * 1.35, l / 14)) at.push_back(at.back() + p);
        if (l - at.back() < 0.4 * (at.back() - at[at.size() - 2])) at.back() = l; else at.push_back(l);
        const size_t n = at.size();
        for (size_t k = n; k-- > 1;) at.push_back(2 * l - at[k - 1]);
        for (size_t k = 0; k + 1 < at.size(); k++) { const double a = at[k] / (2 * l), b = at[k + 1] / (2 * l); if (b > a + 1e-12) all.push_back({x0 + a * (x1 - x0), y0 + a * (y1 - y0), x0 + b * (x1 - x0), y0 + b * (y1 - y0)}); }
    };
    side(0, 0, w, 0); side(w, 0, w, t); side(w, t, 0, t); side(0, t, 0, 0);
    const int n = int(all.size()), k = n + 2;
    std::vector<C> a(size_t(n + 1) * k);
    for (int i = 0; i < n; i++) {
        const double px = (all[i].x0 + all[i].x1) / 2, py = (all[i].y0 + all[i].y1) / 2;
        for (int j = 0; j < n; j++) {  // the mean of ln r over a panel
            const Panel& q = all[j];
            const double l = std::hypot(q.x1 - q.x0, q.y1 - q.y0), ux = (q.x1 - q.x0) / l, uy = (q.y1 - q.y0) / l, u = (px - q.x0) * ux + (py - q.y0) * uy, h = std::abs((px - q.x0) * uy - (py - q.y0) * ux);
            const auto upto = [&](double v) { const double r2 = v * v + h * h; return r2 == 0 ? 0 : v * std::log(r2) / 2 - v + (h > 0 ? h * std::atan(v / h) : 0); };
            a[size_t(i) * k + j] = -(upto(u) - upto(u - l)) / l / (2 * pi);
        }
        a[size_t(i) * k + n] = -1;
        a[size_t(n) * k + i] = 1;
    }
    a[size_t(n) * k + n + 1] = 1;
    eliminate(a, n + 1, 1);
    return a[size_t(n) * k + n + 1].real();
}
// And on a lattice of squares, two flat faces, as src/ac/charges.hpp sees it. The charge in the last square (or two) with what the number adds
static double at_rest(double cell, double full) {
    const double t = 1, s = cell;
    const int whole = std::max(12, int(std::ceil(8 / cell)));
    const double w = (whole + (full < 1 ? 2 * full : 0)) * s;
    const int n = whole + (full < 1 ? 2 : 0);
    std::vector<double> part(size_t(n), 1.);
    part[0] = part[size_t(n) - 1] = full;
    const double want = bar_at_rest(w, t);
    const auto group = [&](int i) { return full < 0.5 && i == 0 ? 1 : full < 0.5 && i == n - 1 ? n - 2 : i; };
    const auto volts = [&](double number) {
        const int m = 2 * n, k = m + 2;
        std::vector<C> a(size_t(m + 1) * k);
        for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) {
            const int p = i % n, q = j % n, gp = group(p), gq = group(q);
            double z = -flat_log((p - q) * s, i / n == j / n ? 0 : t, s, s) / (2 * pi);
            if (gp == gq) for (int e : {0, n - 1}) if (gp == group(e)) z += number;
            a[size_t((i / n) * n + gp) * k + (j / n) * n + gq] += part[size_t(p)] * s * z * part[size_t(q)] * s;
        }
        for (int i = 0; i < m; i++) {
            const int g = (i / n) * n + group(i % n);
            a[size_t(g) * k + m] -= part[size_t(i % n)] * s; a[size_t(m) * k + g] += part[size_t(i % n)] * s;
            if (g != i) a[size_t(i) * k + i] = 1;
        }
        a[size_t(m) * k + m + 1] = 1;
        eliminate(a, m + 1, 1);
        return a[size_t(m) * k + m + 1].real();
    };
    double z0 = 0, z1 = -0.02, e0 = volts(z0) - want, e1 = volts(z1) - want;
    for (int k = 0; k < 20 && std::abs(e1) > 1e-10; k++) { const double z = z1 - e1 * (z1 - z0) / (e1 - e0); z0 = z1; e0 = e1; z1 = z; e1 = volts(z1) - want; }
    return z1;
}

// How much more that number is on a strip only so many thicknesses wide than on one of 8, times the square of the cell: then the cell hardly matters
static C narrow(double wide, double depth, double cell) {
    const double t = 35e-6, rho = 1 / 58e6, d = t / depth, f = rho / (pi * mu0 * d * d);
    return (learn(cell * t, t, rho, f, int(std::lround(wide / cell)), 1) - learn(cell * t, t, rho, f, int(std::lround(8 / cell)), 1)) * cell * cell / (2 * pi * f * mu0);
}

static C afresh(double cell, double depth, double full) {  // cell: of the thickness. depth: skin depths in it
    const double t = 35e-6, rho = 1 / 58e6, d = t / depth, f = rho / (pi * mu0 * d * d);
    return learn(cell * t, t, rho, f, std::max(12, int(std::ceil(8 / cell))), full) / (2 * pi * f * mu0);
}

int main(int argc, char** argv) {
    Team team(6);
    if (argc > 1 && !std::strcmp(argv[1], "--make")) {
        constexpr double full[edge::kFulls] = {1, 0.25, 0.499999, 0.500001, 0.75};  // not just half: rounding puts that below half at one side of the strip and above it at the other, where another rule holds
        if (argc > 2 && !std::strcmp(argv[2], "rest")) {
            std::vector<double> still(size_t(edge::kCells) * edge::kFulls);
            team.run(int(still.size()), [&](int k) { still[size_t(k)] = at_rest(std::exp2(edge::kCell0 + edge::kCellStep * (k % edge::kCells)), full[k / edge::kCells]); });
            for (size_t i = 0; i < still.size(); i++) printf("%s%#.4gf,%s", i % edge::kCells ? " " : "        {", still[i], (i + 1) % edge::kCells ? "" : "},\n");
            return 0;
        }
        if (argc > 2 && !std::strcmp(argv[2], "narrow")) {
            for (int d = 0; d < edge::kNarrowDepths; d++) { printf("        "); for (double w : edge::kNarrowWidth) { const C z = (narrow(w, std::exp2(edge::kNarrowDepth0 + d * edge::kDepthStep), 0.25) + narrow(w, std::exp2(edge::kNarrowDepth0 + d * edge::kDepthStep), w < 1.5 ? 1. / 3 : 0.5)) / 2.; printf("{%#.3gf, %#.3gf}, ", z.real(), z.imag()); } printf("\n"); }
            return 0;
        }
        std::vector<C> all(size_t(edge::kCells) * edge::kDepths * edge::kFulls);
        team.run(int(all.size()), [&](int k) { all[k] = afresh(std::exp2(edge::kCell0 + edge::kCellStep * (k / edge::kDepths % edge::kCells)), std::exp2(edge::kDepth0 + edge::kDepthStep * (k % edge::kDepths)), full[k / edge::kDepths / edge::kCells]); });
        for (size_t i = 0; i < all.size(); i++) printf("%s{%#.4gf, %#.4gf}, %s", i % edge::kDepths ? "" : "        ", all[i].real(), all[i].imag(), (i + 1) % edge::kDepths ? "" : "\n");
        return 0;
    }
    for (const bool partly : {false, true}) {  // partly: the last cell isn't full. The number passes through nothing there, so it is counted against that of a full cell
        const auto start = std::chrono::steady_clock::now();
        std::mt19937 g(5);
        const int tries = partly ? 130 : 60;
        std::vector<double> cell(tries), depth(tries), full(tries, 1.), error(tries);
        for (int k = 0; k < tries; k++) { cell[k] = std::exp2(std::uniform_real_distribution<double>(-1.5, 4.5)(g)); depth[k] = std::exp2(std::uniform_real_distribution<double>(-1, 6)(g)); }
        if (partly) for (int k = 0; k < tries; k++) {
            full[k] = std::uniform_real_distribution<double>(0.02, 1)(g);
            if (k >= 90) { full[k] = 0.505 + 0.3 * full[k]; cell[k] = std::exp2(std::uniform_real_distribution<double>(-1.5, -0.5)(g)); }  // the smallest cells that the solver takes, a little more than half full: there the number is largest
        }
        team.run(tries, [&](int k) { const C want = afresh(cell[k], depth[k], full[k]); error[k] = std::abs(at_edge(cell[k], depth[k], full[k]) - want) / std::max(std::abs(want), partly ? std::abs(at_edge(cell[k], depth[k])) : 0); });
        const int worst = int(std::max_element(error.begin(), error.end()) - error.begin());
        printf("what happens at an edge%s | %d | %.3e | 5e-2 | %.1f | worst: a cell of %.2g thicknesses, %.2g skin depths in it, %.0f%% full\n", partly ? " in a cell" : "", tries, error[worst], std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), cell[worst], depth[worst], 100 * full[worst]);
    }
    // Strips of 1 to 7 thicknesses, in cells of 0.25 to 0.7 of them, below three skin depths: are they right with the number of a wide strip and what narrow_edge() adds?
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 g(9);
    const int tries = 40;
    std::vector<double> wide(tries), depth(tries), error(tries), without(tries);
    std::vector<int> cells(tries);
    for (int k = 0; k < tries; k++) { wide[k] = std::exp(std::uniform_real_distribution<double>(0, std::log(7.))(g)); depth[k] = std::exp2(std::uniform_real_distribution<double>(-3.5, 1.5)(g)); const int low = std::max(3, int(std::ceil(wide[k] / 0.7))); cells[k] = std::uniform_int_distribution<int>(low, std::max(low, int(wide[k] / 0.25)))(g); }
    team.run(tries, [&](int k) {
        const double c = wide[k] / cells[k], t = 35e-6, rho = 1 / 58e6, d = t / depth[k], f = rho / (pi * mu0 * d * d), per = 2 * pi * f * mu0, half = wide[k] * t / 2, middle = cells[k] % 2 * c * t / 2;
        const C want = alone(2 * half, t, 30, 20, rho, f), number = at_edge(c, depth[k]), more = narrow_edge(wide[k], depth[k]) / (c * c);
        const Lattice strip(middle - half, middle + half, t, c * t, rho, f);
        // as a part of what a loop of it has: its ohms, and the henries of a track over a plane as far below as it is wide, 0.3 mu0
        const double whole = std::abs(C(want.real(), 0.3 * per));
        error[k] = std::abs(strip.volts([&](double) { return (number + more) * per; }) - want) / whole; without[k] = std::abs(strip.volts([&](double) { return number * per; }) - want) / whole;
    });
    const int worst = int(std::max_element(error.begin(), error.end()) - error.begin());
    printf("what an edge feels of the other one | %d | %.3e | 1e-2 | %.1f | worst: %.2g thicknesses wide, %d cells, %.2g skin depths; without it up to %.1f%%\n", tries, error[worst], std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), wide[worst], cells[worst], depth[worst], 100 * *std::max_element(without.begin(), without.end()));
}
