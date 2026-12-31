// known_ac.cpp: are the known answers for alternating current right themselves? Each against another way to get it.
#include "known_ac.hpp"
#include <cstdio>
#include <cstdlib>

using namespace known;
static int wrong = 0;
static void same(const char* what, double a, double b, double within) {
    const double error = std::abs(a / b - 1);
    printf("%s  %-66s %.9g  %.9g  error %.1e\n", error <= within ? "ok" : "NO", what, a, b, error);
    wrong += !(error <= within);
}

int main() {
    // The heat in a sheet under a wire, in closed form: the auxiliary function f(z) of the sine and cosine integrals, here by its other integral, of e^(-z t) / (1 + t^2) as sin(t) / (t + z)
    for (double hertz : {2e4, 1e5, 1e6}) {
        const WireOverSheet s{0.2e-3, 1 / 58e6 / 35e-6, hertz};
        const double z = 2 * s.a() * s.h;
        const int many = 4000;  // sin(t)/(t+z) over half periods, with the average of the last partial sums
        double sum = 0, before = 0, soft = 0;
        for (int i = 0; i < many; i++) { before = sum; sum += integral([&](double t) { return std::sin(t) / (t + z); }, i * pi, (i + 1) * pi, 2); if (i >= many - 64) soft += (sum + before) / 2 / 64; }
        same("heat in a sheet under a wire", s.ohms(), s.sheet / pi * s.a() * soft, 1e-6);
        // the same from what flows: put the current together along x and add up its heat
        const double reach = 0.6, k_end = 45 / s.h;
        const auto flows = [&](double x) { return integral([&](double k) { return std::exp(-k * s.h) / C(1, -k / s.a()) * std::cos(k * x); }, 0, k_end, int(k_end * (x + s.h) / 3) + 200) / pi; };
        double heat = 0, all = 0;
        for (double x = 0, step = 2e-5; x < reach && step < reach; x += step, step *= 1.15) { heat += 2 * integral([&](double y) { return std::norm(flows(y)); }, x, x + step, 1); all += 2 * integral([&](double y) { return flows(y).real(); }, x, x + step, 1); if (x > 60e-3) break; }
        if (hertz > 5e4) same("heat in a sheet under a wire, added up along the sheet", s.sheet * heat, s.ohms(), 2e-3);
        if (hertz > 5e4) same("what comes back in the end", all, s.within(60e-3).real(), 2e-2);
    }
    same("a wire over a perfect sheet", WireOverSheet{1e-3, 1e-9, 1e8}.henries(1e-4), mu0 / (2 * pi) * std::log(20.), 1e-6);

    // A round wire: its steady resistance, the field inside it, and what is left when only the skin conducts
    const double copper = 1 / 58e6;
    same("a round wire, steady", round_wire(0.5e-3, copper, 1).real(), copper / (pi * 0.25e-6), 1e-6);
    same("a round wire, steady: the field inside", round_wire(0.5e-3, copper, 1).imag() / (2 * pi), mu0 / (8 * pi), 1e-6);
    const double skin = std::sqrt(copper / (pi * 1e9 * mu0)), r = 0.5e-3;
    same("a round wire at 1 GHz", round_wire(r, copper, 1e9).real(), copper / (2 * pi * r * skin) * (1 + skin / (2 * r) + 3 * skin * skin / (16 * r * r)), 1e-5);

    // A strip alone: against 300 narrow strips, small ones at the edges
    for (double hertz : {1e4, 1e5, 1e6}) {
        const double w = 5e-3, sheet = copper / 35e-6;
        const int n = 300;
        std::vector<double> x(n + 1);
        for (int i = 0; i <= n; i++) x[i] = -w / 2 * std::cos(pi * i / n);
        std::vector<C> m(size_t(n) * (n + 1));
        const auto twice = [](double u) { return u == 0 ? 0 : u * u / 2 * std::log(std::abs(u)) - 0.75 * u * u; };
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) {
                const double log_of = twice(x[i + 1] - x[j]) + twice(x[i] - x[j + 1]) - twice(x[i + 1] - x[j + 1]) - twice(x[i] - x[j]);
                m[size_t(i) * (n + 1) + j] = C(i == j ? sheet * (x[i + 1] - x[i]) : 0, -hertz * mu0 * log_of);
            }
            m[size_t(i) * (n + 1) + n] = x[i + 1] - x[i];
        }
        for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) if (i != k) { const C f = m[size_t(i) * (n + 1) + k] / m[size_t(k) * (n + 1) + k]; for (int j = k; j <= n; j++) m[size_t(i) * (n + 1) + j] -= f * m[size_t(k) * (n + 1) + j]; }
        C all = 0; double heat = 0;
        for (int i = 0; i < n; i++) { const C k = m[size_t(i) * (n + 1) + n] / m[size_t(i) * (n + 1) + i]; all += k * (x[i + 1] - x[i]); heat += std::norm(k) * (x[i + 1] - x[i]); }
        same("a strip alone, against 300 narrow ones", strip_alone(w, sheet, hertz), heat * w / std::norm(all), 1e-3);
        same("a strip alone, half as many terms", strip_alone(w, sheet, hertz, 60), strip_alone(w, sheet, hertz), 1e-6);
    }

    // Between planes: a very wide track is two plates side by side with their edges, 2 ln2/pi of the distance each (exact in that limit); a very narrow one is a round wire whose radius is a quarter of its width, ln(4b / (pi 2r))
    same("a wide track between planes", between_planes(0.02, 1e-3), mu0 / (4 * (0.02 / 1e-3 + 2 * std::log(2.) / pi)), 1e-6);
    same("a narrow track between planes", between_planes(1e-6, 1e-3), mu0 / (2 * pi) * std::log(4 * 1e-3 / (pi * 2 * 0.25e-6)), 1e-5);
    same("two vias far apart: evenly or not is the same", via_pair(1e-4, 0.05, 1e-3, true), via_pair(1e-4, 0.05, 1e-3, false), 1e-5);

    // Between endless planes: thin and slow, far apart, it is the logarithm of small discs (a e^(-1/4) for one with itself), if they lie far closer together than a pad is wide: else some of the field goes round outside of them; thick copper at high frequency is a sheet at its inner face
    {   const double a = 1e-4, d = 0.02, h = 1e-7, f = 1e3; const C z = spreading(a, d, 1e-11, h, 1e-12, f);
        same("current that spreads between two planes close together", z.imag() / (2 * pi * f), mu0 * h / pi * (std::log(d / a) + 0.25), 2e-3);
        same("and its ohms, out through one plane and back through the other", spreading(a, d, 35e-6, 1e-3, 1 / 58e6, 1).real(), 2 * 1 / 58e6 / 35e-6 / pi * (std::log(d / a) + 0.25), 1e-4);
        same("with copper of many skin depths, only the clearance counts", spreading(1e-3, 6e-3, 1e-3, 1.5e-3, 1e-15, 1e3).imag(), spreading(1e-3, 6e-3, 1e-7, 0.5e-3 + 1e-7, 1e-16, 1e3).imag(), 2e-2);
    }

    // Wires and strips, against their double integrals
    same("two wires side by side", wires(0.03, 0.004), mu0 / (4 * pi) * integral([&](double a) { return integral([&](double b) { return 1 / std::hypot(a - b, 0.004); }, 0, 0.03, 12); }, 0, 0.03, 12), 1e-8);
    for (double l : {1e-3, 5e-3, 30e-3}) {  // over the distance across, with weight 2(w-d)/w^2
        const double w = 2e-3;
        same("a strip with itself", strip_itself(l, w), integral([&](double u) { const double d = w * u * u * u; return wires(l, d) * 2 * (w - d) / (w * w) * 3 * w * u * u; }, 1e-9, 1, 60), 1e-7);
    }
    // Rings
    same("two rings on one axis, added up twice round", rings(0.01, 0.006, 0.003), rings(0.01, 0.006, 0.003, 1e-12), 1e-9);
    same("two rings far apart are two small magnets", rings(1e-3, 1e-3, 1, 1e-9), mu0 * pi / 2 * 1e-12, 1e-5);
    same("two rings side by side are too, with the other sign", rings(1e-3, 1e-3, 0, 1), -mu0 * pi / 4 * 1e-12, 1e-4);
    same("Bessel's function", bessel_1(1), 0.44005058574493355, 1e-12);
    same("Bessel's function further on", bessel_1(30), -0.11875106261662293, 1e-10);
    same("a ring over a perfect sheet sees its mirror image", ring_and_sheet(0.01, 0.002, 1 / (2 * pi), [](double) { return C(-1); }).imag(), -rings(0.01, 0.01, 0.004), 1e-8);
    same("a ring over copper at 10 GHz too", ring_over_copper(0.01, 0.002, 5e-4, 1e10).imag() / (2 * pi * 1e10), -rings(0.01, 0.01, 0.004), 1e-5);
    same("a ring of flat track, against one of wire", ring_itself(0.01, 1e-4), rings(0.01, 0.01, 1e-4 * std::exp(-1.5)), 1e-4);
    same("a bar without thickness is a strip", bar_itself(0.01, 2e-4, 0), strip_itself(0.01, 2e-4), 1e-3);
    // Coils
    same("a square of four bars, two ways", way_of_bars({{0, 0, 0}, {0.03, 0, 0}, {0.03, 0.02, 0}, {0, 0.02, 0}, {0, 0, 0}}, 3e-4, 35e-6), 2 * (bar_itself(0.03, 3e-4, 35e-6) + bar_itself(0.02, 3e-4, 35e-6) - wires(0.03, 0.02) - wires(0.02, 0.03)), 1e-5);
    {   // 20 rings close together, against the sheet of current of Mohan and others (1999), which is an approximation itself
        std::vector<Turn> all; const double outer = 0.04, pitch = 5e-4;
        for (int k = 0; k < 20; k++) all.push_back({outer / 2 - pitch * (k + 0.5), 0});
        const double inner = outer - 40 * pitch, mean = (outer + inner) / 2, rho = (outer - inner) / (outer + inner);
        same("a round coil of 20 turns against a sheet of current", coil_of_rings(all, 4.9e-4, 0), mu0 * 400 * mean / 2 * (std::log(2.46 / rho) + 0.2 * rho * rho), 2e-2);
    }
    printf("%d wrong\n", wrong);
    return wrong != 0;
}
