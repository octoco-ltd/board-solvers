// known_ac.hpp: alternating currents whose answer is known, for the exam of solver 2. Written before that solver, and shares nothing with it.
// Everything in metres, ohms, henries, hertz. e^(+jwt).
#pragma once
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace known {
using C = std::complex<double>;
inline constexpr double pi = std::numbers::pi, mu0 = 4e-7 * std::numbers::pi;

// The points and weights of Gauss on -1..1
inline void gauss(int n, std::vector<double>& x, std::vector<double>& w) {
    x.assign(n, 0); w.assign(n, 0);
    for (int i = 0; i < n; i++) {
        double z = std::cos(pi * (i + 0.75) / (n + 0.5)), slope = 1;
        for (int round = 0; round < 100; round++) {
            double p = 1, q = 0;
            for (int k = 0; k < n; k++) { const double r = q; q = p; p = ((2 * k + 1) * z * q - k * r) / (k + 1); }
            slope = n * (z * p - q) / (z * z - 1);
            const double step = p / slope; z -= step;
            if (std::abs(step) < 1e-15) break;
        }
        x[i] = z; w[i] = 2 / ((1 - z * z) * slope * slope);
    }
}
// The integral from a to b in equal pieces of 20 points
template <class F> auto integral(F&& f, double a, double b, int pieces) {
    static thread_local std::vector<double> x, w;
    if (x.empty()) gauss(20, x, w);
    decltype(f(a)) sum{};
    const double h = (b - a) / pieces;
    for (int p = 0; p < pieces; p++) for (int i = 0; i < 20; i++) sum += f(a + (p + 0.5 + x[i] / 2) * h) * (w[i] * h / 2);
    return sum;
}

// A straight thin wire of radius r, h above the middle of an endless sheet of copper with `sheet` ohms per square. Its current comes back through the sheet.
// The Fourier transform of what flows in the sheet: -e^(-kh) / (1 - jk/a), a = w mu0 / (2 sheet).
struct WireOverSheet {
    double h, sheet, hertz;
    double a() const { return pi * hertz * mu0 / sheet; }
    // How much of it comes back within d of the wire: the real part is in step with the wire's current
    C within(double d) const {
        const double end = 45 / h, turn = pi / d;
        return integral([&](double k) { return std::exp(-k * h) / C(1, -k / a()) * std::sin(k * d) / k; }, 0, end, int(std::ceil(end / std::min(turn, std::min(a(), 1 / h)) * 2)) + 1) * (2 / pi);
    }
    double ohms() const { return sheet / pi * integral([&](double k) { return std::exp(-2 * k * h) / (1 + k * k / (a() * a())); }, 0, 25 / h, int(std::ceil(25 / h / std::min(a(), 1 / h))) + 1); }  // for each metre, of the sheet alone
    double henries(double r) const {  // for each metre, of the loop, without the field inside the wire
        // the same with a perfect sheet, by hand: ln(2h/r); and what is different because the sheet is not
        return mu0 / (2 * pi) * (std::log(2 * h / r) + integral([&](double k) { return std::exp(-2 * k * h) * k / (a() * a() + k * k); }, 0, 25 / h, int(std::ceil(25 / h / std::min(a(), 1 / h))) + 1));
    }
};

// A round wire, for each metre: ohms, and in the imaginary part w times the inductance of the field inside it. Bessel functions, by their continued fraction.
inline C round_wire(double r, double resistivity, double hertz) {
    const C k = std::sqrt(C(0, -2 * pi * hertz * mu0 / resistivity)), z = k * r;
    C tail = 0;
    for (int n = 200 + int(2 * std::abs(z)); n >= 1; n--) tail = 1. / (2. * n / z - tail);  // J1/J0 = 1/(2/z - 1/(4/z - ...))
    return k * resistivity / (2 * pi * r) / tail;
}

// A long thin strip on its own, w wide: how much its resistance rises because the current goes to its edges. ohms / ohms of a steady current.
// sheet K(x) - j w mu0/(2 pi) integral K(y) ln|x-y| dy = the same everywhere. K as a sum of Legendre polynomials; every integral is known by hand.
inline double strip_alone(double w, double sheet, double hertz, int terms = 120) {
    const double q = hertz * mu0 * w / 2 / sheet;  // on -1..1: K - j q (integral of K ln|x-y|) = e
    const int n = terms;  // the even ones only: 0, 2, 4 ...
    std::vector<C> m(size_t(n) * (n + 1));
    const auto log_of = [](int a, int b) { return a + b == 0 ? 4 * std::log(2.) - 6 : 8. / (double(a + b) * (a + b + 2) * (double(a - b) * (a - b) - 1)); };
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) m[size_t(i) * (n + 1) + j] = C(i == j ? 2. / (4 * i + 1) : 0, -q * log_of(2 * i, 2 * j));
        m[size_t(i) * (n + 1) + n] = i == 0 ? 2 : 0;
    }
    for (int k = 0; k < n; k++) {
        int best = k;
        for (int i = k + 1; i < n; i++) if (std::abs(m[size_t(i) * (n + 1) + k]) > std::abs(m[size_t(best) * (n + 1) + k])) best = i;
        for (int j = 0; j <= n; j++) std::swap(m[size_t(k) * (n + 1) + j], m[size_t(best) * (n + 1) + j]);
        for (int i = k + 1; i < n; i++) {
            const C f = m[size_t(i) * (n + 1) + k] / m[size_t(k) * (n + 1) + k];
            if (f != C(0)) for (int j = k; j <= n; j++) m[size_t(i) * (n + 1) + j] -= f * m[size_t(k) * (n + 1) + j];
        }
    }
    std::vector<C> c(n);
    for (int i = n; i-- > 0;) { C s = m[size_t(i) * (n + 1) + n]; for (int j = i + 1; j < n; j++) s -= m[size_t(i) * (n + 1) + j] * c[j]; c[i] = s / m[size_t(i) * (n + 1) + i]; }
    double heat = 0;
    for (int i = 0; i < n; i++) heat += std::norm(c[i]) * 2 / (4 * i + 1);
    return 2 * heat / std::norm(2. * c[0]);  // all current is 2 c0; spread evenly it makes 2 c0^2
}

// A flat track w wide in the middle between two perfect planes, b apart: exact (Cohn). For each metre.
inline double between_planes(double w, double b) {
    // K(k) from its other side, sqrt(1 - k^2), so that no digits are lost when k is close to 1
    const auto quarter = [](double other) { double a = 1, g = other; while (std::abs(a - g) > 1e-15 * a) { const double t = (a + g) / 2; g = std::sqrt(a * g); a = t; } return pi / 2 / a; };
    const double x = pi * w / (2 * b);  // k = 1/cosh(x), and its other side is tanh(x)
    return mu0 / 4 * quarter(std::tanh(x)) / quarter(1 / std::cosh(x));
}

// Two vias of radius r, d apart, between two endless planes h apart: down the one and up the other. Exact when the current goes where it likes round them, and when it is spread evenly.
inline double via_pair(double r, double d, double h, bool evenly) { return mu0 * h / pi * (evenly ? std::log(d / r) : std::acosh(d / (2 * r))); }

// Straight thin wires: of one with itself (radius r, current on its surface), and of two side by side of the same length, d apart
inline double wires(double length, double d) { const double q = d / length; return mu0 * length / (2 * pi) * (std::asinh(1 / q) - std::sqrt(1 + q * q) + q); }
inline double rectangle(double a, double b, double r) { return 2 * (wires(a, r) + wires(b, r) - wires(a, b) - wires(b, a)); }

// A flat strip l long and w wide with the current spread evenly: what it has with itself. Exact for no thickness.
inline double strip_itself(double l, double w) {
    const double u = l / w, s = std::sqrt(u * u + 1);
    return mu0 * l / (6 * pi) * (3 * std::log(u + s) + u * u + 1 / u + 3 * u * std::log(1 / u + s / u) - s * s * s / u);
}

// Two thin rings of radius a and b in parallel planes, d apart, their middles `aside` from one another: by Neumann, twice round. On one axis it is exact in closed form (Maxwell)
inline double rings(double a, double b, double d, double aside = 0) {
    if (aside == 0) {
        const double k2 = 4 * a * b / ((a + b) * (a + b) + d * d), k = std::sqrt(k2);
        double x = 1, g = std::sqrt(1 - k2), c = k, sum = c * c / 2, two = 1;  // both complete elliptic integrals by the arithmetic and the geometric mean
        while (std::abs(c) > 1e-16) { const double t = (x + g) / 2; c = (x - g) / 2; g = std::sqrt(x * g); x = t; sum += two * c * c; two *= 2; }
        const double quarter = pi / (2 * x), second = quarter * (1 - sum);
        return mu0 * std::sqrt(a * b) * ((2 / k - k) * quarter - 2 / k * second);
    }
    constexpr int n = 720;  // both are periodic: a sum of equal steps gains digits very fast
    double sum = 0;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
        const double u = 2 * pi * i / n, v = 2 * pi * j / n;
        sum += std::cos(u - v) / std::sqrt(std::pow(a * std::cos(u) - b * std::cos(v) - aside, 2) + std::pow(a * std::sin(u) - b * std::sin(v), 2) + d * d);
    }
    return mu0 / (4 * pi) * a * b * sum * (2 * pi / n) * (2 * pi / n);
}
inline double bessel_1(double x) { return integral([&](double t) { return std::cos(t - x * std::sin(t)); }, 0, pi, 1 + int(x / 8)) / pi; }

// Two endless planes t thick, their middles h apart. 1 A goes into the one evenly over a disc of radius a, spreads out, and leaves it over another such disc d away; in the other plane the same the other
// way round. Volts for that ampere. Wave by wave, k for each metre: the current of a wave divides over both faces of a plane so that both see the same volts. Between the planes the field of the
// inner faces is that of tanh(k g / 2) / k, g the clearance, outside of them 1 / k; the copper itself as thick as it is (its own field changes far faster through it than along it).
inline C spreading(double a, double d, double t, double h, double resistivity, double hertz) {
    const C jw(0, 2 * pi * hertz * mu0), g = std::sqrt(jw / resistivity), own = g * resistivity / std::tanh(g * t), through = g * resistivity / std::sinh(g * t);
    const auto bessel_0 = [](double x) { return integral([&](double u) { return std::cos(x * std::sin(u)); }, 0, pi, 1 + int(x / 8)) / pi; };
    const double end = 60 / a;  // the discs' own waves have died down as (k a)^-3 by then
    return 2 / pi * integral([&](double k) {
        const C in = own + jw * std::tanh(k * (h - t) / 2) / k, out = own + jw / k;  // volts for each A/m: at the inner face and at the outer one
        const double q = k * a, disc = q < 1e-4 ? 1 : 2 * bessel_1(q) / q;
        return (in * out - through * through) / (in + out - 2. * through) * ((1 - bessel_0(k * d)) * disc * disc / k);
    }, 0, end, 8 + int(end * d / 3));
}
// What an endless sheet at a distance h changes for a thin ring of radius a: ohms, and in the imaginary part w times henries. The sheet answers each wave k of the ring's field with `answer`(k).
template <class F> C ring_and_sheet(double a, double h, double hertz, F&& answer) {
    const double end = 20 / h;
    return C(0, 2 * pi * hertz) * pi * mu0 * a * a * integral([&](double k) { const double j = bessel_1(k * a); return j * j * std::exp(-2 * k * h) * answer(k); }, 0, end, 4 + int(end * a / 6));
}
// The same with a sheet on each side, h above and g below, that answer with up(k) and down(k), and the waves between them going to and fro
template <class F, class G> C ring_between(double a, double h, double g, double hertz, F&& up, G&& down) {
    const double end = 20 / std::min(h, g);
    return C(0, 2 * pi * hertz) * pi * mu0 * a * a * integral([&](double k) {
        const double j = bessel_1(k * a), u = up(k) * std::exp(-2 * k * h), d = down(k) * std::exp(-2 * k * g);
        return j * j * (u + d + 2 * u * d) / (1 - u * d);
    }, 0, end, 4 + int(end * a / 6));
}
// How much of a wave of current comes back from a sheet of ferrite t thick: at its first face, and again and again from its second one
inline double from_ferrite(double k, double t, double mu) { double sum = 0; const double r = (mu - 1) / (mu + 1); double in = (1 - r * r) * std::exp(-2 * k * t); sum = r; for (int n = 0; n < 100000 && in > 1e-13; n++) { sum -= r * in; in *= r * r * std::exp(-2 * k * t); } return sum; }
// Thin copper with so many ohms per square: it sends back a wave against the one that comes, the less the slower that changes
inline C ring_over_copper(double a, double h, double sheet, double hertz) { return ring_and_sheet(a, h, hertz, [&](double k) { return -1. / C(1, -2 * k * sheet / (2 * pi * hertz * mu0)); }); }
// A ring of flat track, w wide, its current spread evenly: the ring of a wire that has the same mean distance to itself (Grover)
inline double ring_itself(double a, double w) { return mu0 * a * (std::log(8 * a / (w * std::exp(-1.5))) - 2); }
// A straight bar l long, w wide and t thick, the current spread evenly: by the mean distances between its points (Grover)
inline double bar_itself(double l, double w, double t) { return mu0 * l / (2 * pi) * (std::log(2 * l / (w + t)) + 0.5 + 0.2235 * (w + t) / l); }

struct Point { double x, y, z; };
// The mean distance between the points of two flat strips w wide, their middles `aside` and `over` apart, as the logarithm has it
inline double between_strips(double aside, double over, double w, double t) {
    if (aside == 0 && over == 0) return 0.2235 * (w + t);
    double sum = 0;
    constexpr int n = 24;
    for (int k = 1 - n; k < n; k++) sum += (n - std::abs(k)) * std::log(std::hypot(aside + w * k / n, over));
    return std::exp(sum / (n * n));
}
// Thin straight wires one after the other, each parallel to x or to y: what they have with each other, every pair by the formula of Neumann, and each with itself as a flat bar (Greenhouse)
inline double way_of_bars(const std::vector<Point>& p, double w, double t) {
    double sum = 0;
    for (size_t i = 0; i + 1 < p.size(); i++) for (size_t j = 0; j + 1 < p.size(); j++) {
        const Point &a = p[i], &b = p[i + 1], &c = p[j], &d = p[j + 1];
        const bool x = std::abs(a.y - b.y) < 1e-9, y = std::abs(c.y - d.y) < 1e-9;
        if (x != y || std::hypot(b.x - a.x, b.y - a.y) == 0 || std::hypot(d.x - c.x, d.y - c.y) == 0) continue;
        if (i == j) { sum += bar_itself(std::hypot(b.x - a.x, b.y - a.y), w, t); continue; }
        const double a0 = x ? a.x : a.y, a1 = x ? b.x : b.y, c0 = x ? c.x : c.y, c1 = x ? d.x : d.y, far = between_strips(x ? a.y - c.y : a.x - c.x, a.z - c.z, w, t);
        const auto g = [&](double u) { return u * std::asinh(u / far) - std::hypot(u, far); };
        sum += mu0 / (4 * pi) * (g(c1 - a0) - g(c1 - a1) - g(c0 - a0) + g(c0 - a1));
    }
    return sum;
}
// A round coil as rings, each turn at its mean radius: rings that all carry the same current
struct Turn { double r, z; };
inline double coil_of_rings(const std::vector<Turn>& turns, double w, double t) {
    double sum = 0;
    for (size_t i = 0; i < turns.size(); i++) for (size_t j = 0; j < turns.size(); j++) sum += i == j ? mu0 * turns[i].r * (std::log(8 * turns[i].r / (0.2235 * (w + t))) - 2) 
        : [&] {  // over the width of both tracks
            double all = 0;
            for (int a = 0; a < 6; a++) for (int b = 0; b < 6; b++) all += rings(turns[i].r + w * ((a + 0.5) / 6 - 0.5), turns[j].r + w * ((b + 0.5) / 6 - 0.5), std::max(std::abs(turns[i].z - turns[j].z), 1e-9)) / 36;
            return all;
        }();
    return sum;
}
}  // namespace known
