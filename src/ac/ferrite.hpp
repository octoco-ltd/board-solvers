// ferrite.hpp: what sheets of ferrite below and above the copper do to its field. They answer each current with images of it.
//
// A thick block of ferrite answers a current at a distance h with the same current h behind its face, (mu - 1)/(mu + 1) times. A sheet has a second face, and between two sheets the images go on for ever.
// Wave by wave it is simple: what a pattern of current that repeats every 2 pi / k mm gives at another height is a sum of e^(-k away). Here a short list of images is fitted to that, one for each pair of
// layers. The sheets go on for ever to the sides, and lose nothing.
#pragma once
#include "../parts/coupling.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

struct Ferrite { double away = 0, thick = 0, mu = 1; };  // mm from the outermost copper to its face; its thickness; how many times better than air it leads a field. thick 0: there is none

class FerriteImages {
public:
    // first, last: how deep the upper face of the first copper and the lower face of the last one lie, counted downwards
    FerriteImages(double first, double last, Ferrite above, Ferrite below) : high(first - above.away), deep(last + below.away), top(above), low(below) {}
    explicit operator bool() const { return top.thick > 0 || low.thick > 0; }

    // Of a current that lies as deep as b, seen from where it is as deep as a
    std::vector<Coupling::Image> operator()(double a, double b) const {
        const double up = std::max(a + b - 2 * high, 1e-6), down = std::max(2 * deep - a - b, 1e-6), round = 2 * (deep - high), apart = std::abs(a - b);
        const bool both = top.thick > 0 && low.thick > 0;
        const auto wave = [&](double k) {
            const double u = answer(top, k), d = answer(low, k);
            if (!both) return top.thick > 0 ? u * std::exp(-k * up) : d * std::exp(-k * down);
            return (u * std::exp(-k * up) + d * std::exp(-k * down) + u * d * (std::exp(-k * (round - apart)) + std::exp(-k * (round + apart)))) / (1 - u * d * std::exp(-k * round));
        };
        // Images at distances that grow by a factor, as strong as makes the squares of what is left least. Close by nothing can lie nearer than the first real image
        const double nearest = !both ? (top.thick > 0 ? up : down) : std::min(up, down), farthest = 200 * std::max({nearest, both ? round : 0.0, top.thick, low.thick, 5.0});
        constexpr int kMost = 18, kWaves = 160;
        std::vector<double> away;
        const double grow = std::pow(farthest / nearest, 1.0 / (kMost - 1));
        for (int i = 0; i < kMost; i++) away.push_back(nearest * std::pow(grow, i));
        const int n = kMost;
        std::vector<double> m(size_t(n) * (n + 1), 0);
        for (int w = 0; w < kWaves; w++) {
            const double k = 1e-2 / farthest * std::pow(1e3 * farthest / nearest, double(w) / (kWaves - 1)), is = wave(k);
            std::vector<double> e(n);
            for (int i = 0; i < n; i++) e[size_t(i)] = std::exp(-k * away[size_t(i)]);
            for (int i = 0; i < n; i++) { for (int j = 0; j < n; j++) m[size_t(i) * (n + 1) + j] += e[size_t(i)] * e[size_t(j)]; m[size_t(i) * (n + 1) + n] += e[size_t(i)] * is; }
        }
        for (int i = 0; i < n; i++) m[size_t(i) * (n + 1) + i] += 1e-11 * kWaves;  // so that none gets large only to be taken away by its neighbour
        std::vector<double> times(static_cast<size_t>(n));
        for (int p = 0; p < n; p++) for (int i = p + 1; i < n; i++) { const double f = m[size_t(i) * (n + 1) + p] / m[size_t(p) * (n + 1) + p]; for (int j = p; j <= n; j++) m[size_t(i) * (n + 1) + j] -= f * m[size_t(p) * (n + 1) + j]; }
        for (int i = n; i-- > 0;) { double s = m[size_t(i) * (n + 1) + n]; for (int j = i + 1; j < n; j++) s -= m[size_t(i) * (n + 1) + j] * times[size_t(j)]; times[size_t(i)] = s / m[size_t(i) * (n + 1) + i]; }
        std::vector<Coupling::Image> all;
        for (int i = 0; i < n; i++) if (std::abs(times[size_t(i)]) > 1e-7) all.push_back({away[size_t(i)], times[size_t(i)]});
        return all;
    }
    // How much of a wave comes back from a sheet: at its first face, and from the second one through the ferrite, any number of times
    static double answer(const Ferrite& f, double k) {
        if (!(f.thick > 0)) return 0;
        const double r = (f.mu - 1) / (f.mu + 1), e = std::exp(-2 * k * f.thick);
        return r * (1 - e) / (1 - r * r * e);
    }

private:
    double high, deep;  // where the faces of the two sheets lie
    Ferrite top, low;
};
