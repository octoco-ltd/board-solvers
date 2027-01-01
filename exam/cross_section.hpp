// cross_section.hpp: long straight bars of copper side by side, cut across into small rectangles, each a filament with its own current. The reference for solver 2 where
// there is no formula: every pair of filaments by its exact integral, and a dense set of equations. Slow and simple, and shares nothing with the solver.
#pragma once
#include "known_ac.hpp"
#include <algorithm>
#include <functional>
#include <thread>

namespace known {
struct Bar { double x, y, w, t; int nx, ny; C amps; };  // the middle, the size, in how many pieces (small ones at the surface), and its current in all
struct Section { C volts; double watts = 0; };          // of each bar: what drives its current, for each metre (against the same place far away), and its heat with 1 A = the peak

// The integral of ln(distance) over two rectangles is a sum of 16 values of the function whose fourth derivative, twice to x and twice to y, is ln r
inline double log_corner(double x, double y) {
    x = std::abs(x); y = std::abs(y);
    const double r2 = x * x + y * y;
    if (r2 == 0) return 0;
    const double turn = x > 0 && y > 0 ? x * x * x * y * std::atan(y / x) + x * y * y * y * std::atan(x / y) : 0;
    return ((6 * x * x * y * y - x * x * x * x - y * y * y * y) * std::log(r2) / 2 + 4 * turn) / 24 - 25. / 48 * x * x * y * y;
}
struct Cell { double x, y, w, t; };
inline double mean_log(const Cell& a, const Cell& b) {
    const double dx = a.x - b.x, dy = a.y - b.y, r2 = dx * dx + dy * dy, size = std::max({a.w, a.t, b.w, b.t});
    if (r2 > 900 * size * size) return std::log(r2) / 2 + (a.w * a.w + b.w * b.w - a.t * a.t - b.t * b.t) / 24 * (dy * dy - dx * dx) / (r2 * r2);
    double sum = 0;
    const double u[4] = {dx + (a.w + b.w) / 2, dx - (a.w + b.w) / 2, dx + (a.w - b.w) / 2, dx - (a.w - b.w) / 2}, v[4] = {dy + (a.t + b.t) / 2, dy - (a.t + b.t) / 2, dy + (a.t - b.t) / 2, dy - (a.t - b.t) / 2};
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) sum += (i < 2 ? 1 : -1) * (j < 2 ? 1 : -1) * log_corner(u[i], v[j]);
    return sum / (a.w * a.t * b.w * b.t);
}

inline void across(int n, const std::function<void(int)>& job) {
    std::vector<std::thread> crew;
    for (int t = 0; t < 4; t++) crew.emplace_back([&, t] { for (int i = t; i < n; i += 4) job(i); });
    for (auto& c : crew) c.join();
}
// Solves m x = right (several), symmetric or not, by elimination. m is n x n, and right n x k behind it: rows of n + k.
inline void eliminate(std::vector<C>& m, int n, int k) {
    const int row = n + k;
    for (int p = 0; p < n; p++) {
        int best = p;
        for (int i = p + 1; i < n; i++) if (std::norm(m[size_t(i) * row + p]) > std::norm(m[size_t(best) * row + p])) best = i;
        if (best != p) std::swap_ranges(m.begin() + size_t(p) * row, m.begin() + size_t(p + 1) * row, m.begin() + size_t(best) * row);
        const C turn = 1. / m[size_t(p) * row + p];
        const auto clear = [&](int i) {
            const C f = m[size_t(i) * row + p] * turn;
            const double a = f.real(), b = f.imag();
            double* to = reinterpret_cast<double*>(&m[size_t(i) * row]); const double* from = reinterpret_cast<const double*>(&m[size_t(p) * row]);
            for (int j = 2 * p; j < 2 * row; j += 2) { to[j] -= a * from[j] - b * from[j + 1]; to[j + 1] -= a * from[j + 1] + b * from[j]; }
        };
        if (n - p > 400) across(n - p - 1, [&](int i) { clear(p + 1 + i); }); else for (int i = p + 1; i < n; i++) clear(i);
    }
    for (int i = n; i-- > 0;) for (int c = 0; c < k; c++) {
        C s = m[size_t(i) * row + n + c];
        for (int j = i + 1; j < n; j++) s -= m[size_t(i) * row + j] * m[size_t(j) * row + n + c];
        m[size_t(i) * row + n + c] = s / m[size_t(i) * row + i];
    }
}

inline std::vector<Section> bars(const std::vector<Bar>& all, double resistivity, double hertz) {
    std::vector<Cell> cells; std::vector<int> of;
    for (size_t b = 0; b < all.size(); b++) {
        const Bar& q = all[b];
        const auto edge = [](int i, int n) { return -std::cos(pi * i / n) / 2; };  // small at both ends
        for (int i = 0; i < q.nx; i++) for (int j = 0; j < q.ny; j++) {
            const double x0 = edge(i, q.nx), x1 = edge(i + 1, q.nx), y0 = edge(j, q.ny), y1 = edge(j + 1, q.ny);
            cells.push_back({q.x + (x0 + x1) / 2 * q.w, q.y + (y0 + y1) / 2 * q.t, (x1 - x0) * q.w, (y1 - y0) * q.t}); of.push_back(int(b));
        }
    }
    const int n = int(cells.size()), k = int(all.size());
    std::vector<C> m(size_t(n) * (n + k));
    across(n, [&](int i) {
        C* row = &m[size_t(i) * (n + k)];
        for (int j = 0; j < n; j++) row[j] = C(i == j ? resistivity / (cells[i].w * cells[i].t) : 0, -hertz * mu0 * mean_log(cells[i], cells[j]));
        row[n + of[i]] = 1;
    });
    eliminate(m, n, k);
    // currents for 1 V/m on each bar; then the volts that give each bar its own current
    std::vector<C> y(size_t(k) * (k + 1));
    for (int i = 0; i < n; i++) for (int c = 0; c < k; c++) y[size_t(of[i]) * (k + 1) + c] += m[size_t(i) * (n + k) + n + c];
    for (int b = 0; b < k; b++) y[size_t(b) * (k + 1) + k] = all[b].amps;
    eliminate(y, k, 1);
    std::vector<Section> out(k);
    for (int b = 0; b < k; b++) out[b].volts = y[size_t(b) * (k + 1) + k];
    for (int i = 0; i < n; i++) { C a = 0; for (int c = 0; c < k; c++) a += m[size_t(i) * (n + k) + n + c] * out[c].volts; out[of[i]].watts += std::norm(a) * resistivity / (cells[i].w * cells[i].t); }
    return out;
}
// One bar alone, by a quarter of it: left and right, top and bottom are alike. nx and ny: how many pieces half of it has. Volts per metre for 1 A
inline C alone(double w, double t, int nx, int ny, double resistivity, double hertz) {
    std::vector<Cell> cells;
    for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) {  // small at the surface
        const auto at = [](int k, int n) { return std::sin(pi / 2 * k / n) / 2; };
        const double x0 = at(i, nx) * w, x1 = at(i + 1, nx) * w, y0 = at(j, ny) * t, y1 = at(j + 1, ny) * t;
        cells.push_back({(x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0});
    }
    const int n = int(cells.size());
    std::vector<C> m(size_t(n) * (n + 1));
    across(n, [&](int i) {
        C* row = &m[size_t(i) * (n + 1)];
        for (int j = 0; j < n; j++) {
            double logs = 0;
            for (double x : {1., -1.}) for (double y : {1., -1.}) logs += mean_log(cells[i], {x * cells[j].x, y * cells[j].y, cells[j].w, cells[j].t});
            row[j] = C(i == j ? resistivity / (cells[i].w * cells[i].t) : 0, -hertz * mu0 * logs);
        }
        row[n] = 1;
    });
    eliminate(m, n, 1);
    C all = 0;
    for (int i = 0; i < n; i++) all += 4. * m[size_t(i) * (n + 1) + n];
    return 1. / all;
}
}  // namespace known
