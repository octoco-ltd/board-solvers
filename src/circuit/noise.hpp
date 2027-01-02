// noise.hpp: how much a circuit hisses at a place: volts for each root hertz, all of it over a range of frequencies, and which part brings most of that.
#pragma once
#include "whole.hpp"
#include <algorithm>
#include <functional>
#include <limits>
#include <map>
#include <vector>

struct Noise {
    double rms = 0, off = 0;                                  // over the whole range
    double low = 0, high = 0;                                 // for each root hertz, at both ends of it
    double least = INFINITY, least_at = 0, gain = 0;          // where it is least, and what the source does there
    std::vector<std::pair<std::string, double>> share;        // part, and its part of the square of rms: the largest first
};

// The square for each Hz times the hertz, over the logarithm of the hertz: smooth, so Simpson's rule finds it, and where it isn't, at a resonance, it halves its steps
inline Noise noise_of(Whole& w, const Whole::Values& x, double from, double to, int plus, int minus, const std::string& source, double certain) {
    Noise n;
    struct Look { double all; std::map<std::string, double> of; };
    std::map<double, Look> had;
    const auto at = [&](double l) -> const Look& {
        const auto [f, is_new] = had.try_emplace(l);
        if (is_new) {
            const double hertz = std::exp(l);
            double all = 0;
            double gain = 0;
            for (const auto& h : w.noise(x, hertz, plus, minus, source, source.empty() ? nullptr : &gain)) { all += h.much * hertz; f->second.of[h.part] += h.much * hertz; }
            f->second.all = all;
            if (const double d = std::sqrt(all / hertz); d < n.least) { n.least = d; n.least_at = hertz; n.gain = gain; }
        }
        return f->second;
    };
    const double a = std::log(from), b = std::log(to);
    const int first = std::max(4, int((b - a) / 0.25));
    double rough = 0;
    for (int k = 0; k < first; k++) rough += at(a + (b - a) * (k + 0.5) / first).all * (b - a) / first;
    std::map<std::string, double> sum;
    double all = 0, off = 0;
    std::function<void(double, double, int)> part = [&](double l, double r, int deep) {
        const double m = (l + r) / 2, p = (l + m) / 2, q = (m + r) / 2, h = r - l;
        const Look &L = at(l), &M = at(m), &R = at(r), &P = at(p), &Q = at(q);
        const double once = h / 6 * (L.all + 4 * M.all + R.all), twice = h / 12 * (L.all + 4 * P.all + 2 * M.all + 4 * Q.all + R.all), wrong = std::abs(twice - once) / 15;
        if (wrong > certain * rough * h / (b - a) && deep < 30) { part(l, m, deep + 1); part(m, r, deep + 1); return; }
        all += twice; off += wrong;
        for (const auto& [name, v] : M.of) { const auto of = [&](const Look& o) { const auto f = o.of.find(name); return f == o.of.end() ? 0 : f->second; }; sum[name] += h / 12 * (of(L) + 4 * of(P) + 2 * v + 4 * of(Q) + of(R)); }
    };
    for (int k = 0; k < first; k++) part(a + (b - a) * k / first, a + (b - a) * (k + 1) / first, 0);
    n.rms = std::sqrt(all); n.off = all > 0 ? n.rms * (off / all + certain) : 0;
    n.low = std::sqrt(at(a).all / from); n.high = std::sqrt(at(b).all / to);
    for (const auto& [name, v] : sum) if (all > 0) n.share.push_back({name, v / all});
    std::sort(n.share.begin(), n.share.end(), [](const auto& x_, const auto& y) { return x_.second > y.second; });
    return n;
}
