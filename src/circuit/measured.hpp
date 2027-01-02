// measured.hpp: a part that somebody measured or worked out as S-parameters (a Touchstone file): a connector, a cable, a filter, a board. Between its frequencies and over time it needs equations, so its curves are fitted
// by a sum of simple ones, each a pole that all of them share (vector fitting: Gustavsen and Semlyen 1999).
//
//   auto f = fitted("cable.s2p");     f->pole, f->residue, f->direct: S(s) = direct + sum of residue / (s - pole)
//   f->off                            the largest difference with the file, in S
#pragma once
#include "matrix.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

struct Fitted {
    int ports = 0;
    double ohms = 50, from = 0, to = 0;             // hertz of the file
    std::vector<std::complex<double>> pole;         // of a pair only the one above the real axis
    std::vector<double> direct;                     // ports x ports
    std::vector<std::complex<double>> residue;      // for each pole ports x ports
    double off = 0, held = 1;                       // held: by how much it had to be made smaller so that it gives no energy of its own
    std::complex<double> at(int i, int j, std::complex<double> s) const {
        std::complex<double> v = direct[size_t(i * ports + j)];
        for (size_t k = 0; k < pole.size(); k++) { const auto r = residue[k * size_t(ports * ports) + size_t(i * ports + j)]; v += r / (s - pole[k]); if (pole[k].imag() != 0) v += std::conj(r) / (s - std::conj(pole[k])); }
        return v;
    }
};

namespace touchstone {
using C = std::complex<double>;
struct File { int ports; double ohms; std::vector<double> hertz; std::vector<std::vector<C>> s; };
inline File read(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("no file " + path);
    std::string kind = path.substr(path.find_last_of('.') + 1);
    for (char& c : kind) c = char(tolower((unsigned char)c));
    File t{0, 50, {}, {}};
    if (kind.size() >= 3 && kind[0] == 's' && kind.back() == 'p') t.ports = atoi(kind.c_str() + 1);
    if (t.ports < 1 || t.ports > 12) throw std::runtime_error(path + ": a file of S-parameters ends in .s1p, .s2p, .s4p and so on, for 1 to 12 ports");
    double unit = 1e9;
    std::string form = "ma", line;
    std::vector<double> all;
    while (std::getline(f, line)) {
        line = line.substr(0, line.find('!'));
        std::istringstream in(line);
        std::string w;
        in >> w;
        if (w.empty()) continue;
        if (w[0] == '[') throw std::runtime_error(path + ": Touchstone of version 2 isn't here yet");
        if (w[0] == '#') {
            while (in >> w) {
                for (char& c : w) c = char(tolower((unsigned char)c));
                if (w == "hz") unit = 1; else if (w == "khz") unit = 1e3; else if (w == "mhz") unit = 1e6; else if (w == "ghz") unit = 1e9;
                else if (w == "ma" || w == "db" || w == "ri") form = w; else if (w == "r") { if (!(in >> t.ohms) || !(t.ohms > 0)) throw std::runtime_error(path + ": R needs its ohms"); }
                else if (w != "s") throw std::runtime_error(path + ": it has " + w + "-parameters, and only S is read");
            }
            continue;
        }
        std::istringstream numbers(line);
        for (double v; numbers >> v;) all.push_back(v);
    }
    const size_t each = 1 + 2 * size_t(t.ports * t.ports);
    if (all.size() < 2 * each) throw std::runtime_error(path + " has fewer than two frequencies");
    for (size_t k = 0; k + each <= all.size(); k += each) {
        if (!t.hertz.empty() && all[k] * unit <= t.hertz.back()) break;  // noise data come after the S-parameters of an amplifier, from a lower frequency on
        t.hertz.push_back(all[k] * unit);
        std::vector<C> s(size_t(t.ports * t.ports));
        for (size_t i = 0; i < s.size(); i++) {
            const double a = all[k + 1 + 2 * i], b = all[k + 2 + 2 * i];
            const C v = form == "ri" ? C(a, b) : (form == "db" ? std::pow(10., a / 20) : a) * std::polar(1., b / 57.295779513082320877);
            s[t.ports == 2 ? (i == 1 ? 2 : i == 2 ? 1 : i) : i] = v;  // two ports come as 11 21 12 22
        }
        t.s.push_back(std::move(s));
    }
    return t;
}

// Least squares by Householder: `a` has rows of `w` numbers and then the right side. What is left in a is R, and Q' b behind it
inline void triangle(std::vector<double>& a, int rows, int w) {
    for (int k = 0; k < std::min(rows, w); k++) {
        double size = 0;
        for (int i = k; i < rows; i++) size += a[size_t(i * (w + 1) + k)] * a[size_t(i * (w + 1) + k)];
        size = std::sqrt(size);
        if (size == 0) continue;
        double& head = a[size_t(k * (w + 1) + k)];
        const double to = head > 0 ? -size : size, h = head - to;
        std::vector<double> v(size_t(rows - k));
        v[0] = h;
        for (int i = k + 1; i < rows; i++) v[size_t(i - k)] = a[size_t(i * (w + 1) + k)];
        double vv = 0;
        for (double x : v) vv += x * x;
        if (vv == 0) continue;
        std::vector<double> dot(size_t(w + 1 - k), 0.);
        for (int i = k; i < rows; i++) for (int j = k; j <= w; j++) dot[size_t(j - k)] += v[size_t(i - k)] * a[size_t(i * (w + 1) + j)];
        for (int i = k; i < rows; i++) for (int j = k; j <= w; j++) a[size_t(i * (w + 1) + j)] -= 2 * v[size_t(i - k)] / vv * dot[size_t(j - k)];
    }
}
inline std::vector<double> least(std::vector<double> a, int rows, int w) {
    std::vector<double> size(size_t(w), 0.);  // columns of one size
    for (int i = 0; i < rows; i++) for (int j = 0; j < w; j++) size[size_t(j)] = std::max(size[size_t(j)], std::abs(a[size_t(i * (w + 1) + j)]));
    for (int i = 0; i < rows; i++) for (int j = 0; j < w; j++) if (size[size_t(j)] > 0) a[size_t(i * (w + 1) + j)] /= size[size_t(j)];
    triangle(a, rows, w);
    std::vector<double> x(static_cast<size_t>(w));
    for (int k = w; k-- > 0;) { double v = a[size_t(k * (w + 1) + w)]; for (int j = k + 1; j < w; j++) v -= a[size_t(k * (w + 1) + j)] * x[size_t(j)]; const double d = a[size_t(k * (w + 1) + k)]; x[size_t(k)] = std::abs(d) > 1e-13 ? v / d : 0; }
    for (int j = 0; j < w; j++) if (size[size_t(j)] > 0) x[size_t(j)] /= size[size_t(j)];
    return x;
}

// What each pole brings at s: one number for a real one, two for a pair
inline void brings(const std::vector<C>& pole, C s, std::vector<C>& f) { f.clear(); for (const C& p : pole) if (p.imag() == 0) f.push_back(1. / (s - p)); else { f.push_back(1. / (s - p) + 1. / (s - std::conj(p))); f.push_back(C(0, 1) / (s - p) - C(0, 1) / (s - std::conj(p))); } }

inline double largest(const std::vector<C>& s, int n) {  // singular value, by powers of S' S
    std::vector<C> v(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) v[size_t(i)] = C(1, 0.37 * i);
    double size = 0;
    for (int k = 0; k < 60; k++) {
        std::vector<C> u(size_t(n), C(0)), w(size_t(n), C(0));
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) u[size_t(i)] += s[size_t(i * n + j)] * v[size_t(j)];
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) w[size_t(j)] += std::conj(s[size_t(i * n + j)]) * u[size_t(i)];
        double l = 0;
        for (const C& x : w) l += std::norm(x);
        l = std::sqrt(l);
        if (l == 0) return 0;
        size = std::sqrt(l);
        for (int i = 0; i < n; i++) v[size_t(i)] = w[size_t(i)] / l;
    }
    return size;
}
}

inline std::shared_ptr<const Fitted> fitted(const std::string& path, double certain = 1e-3) {
    using namespace touchstone;
    const File t = read(path);
    const int n = t.ports, nn = n * n;
    std::vector<size_t> use;  // at most 400 of its frequencies
    for (size_t k = 0; k < t.hertz.size(); k++) if (t.hertz.size() <= 400 || k * 400 / t.hertz.size() != (k + 1) * 400 / t.hertz.size()) use.push_back(k);
    const double unit = 6.28318530717958647693 * t.hertz.back();  // so that no number is far from 1
    const int m = int(use.size());
    std::shared_ptr<Fitted> best;
    for (int pairs = 1; pairs <= 40 && 2 * (2 * pairs + 1) < 2 * m; pairs += pairs < 6 ? 1 : pairs < 16 ? 2 : 4) {
        std::vector<C> pole;
        const double low = std::max(t.hertz[use[0]] / t.hertz.back(), 1e-3);
        for (int k = 0; k < pairs; k++) { const double a = pairs == 1 ? 0.5 : double(k) / (pairs - 1), b = pairs > 1 && k % 2 == 0 && t.hertz.back() > 30 * t.hertz[use[0]] ? low * std::pow(1 / low, a) : low + (1 - low) * a; pole.push_back(C(-0.01 * b, b)); }
        std::vector<C> f;
        for (int round = 0; round < 12; round++) {
            brings(pole, C(0, 1), f);
            const int p = int(f.size()), w = 2 * p + 1;
            std::vector<double> all;  // for the poles alone, of all curves together
            int rows = 0;
            for (int h = 0; h < nn; h++) {
                std::vector<double> a(size_t(2 * m * (w + 1)), 0.);
                for (int k = 0; k < m; k++) {
                    brings(pole, C(0, t.hertz[use[size_t(k)]] / t.hertz.back()), f);
                    const C v = t.s[use[size_t(k)]][size_t(h)];
                    for (int j = 0; j < p; j++) { const C g = -v * f[size_t(j)]; a[size_t(2 * k * (w + 1) + j)] = f[size_t(j)].real(); a[size_t((2 * k + 1) * (w + 1) + j)] = f[size_t(j)].imag(); a[size_t(2 * k * (w + 1) + p + 1 + j)] = g.real(); a[size_t((2 * k + 1) * (w + 1) + p + 1 + j)] = g.imag(); }
                    a[size_t(2 * k * (w + 1) + p)] = 1;
                    a[size_t(2 * k * (w + 1) + w)] = v.real(); a[size_t((2 * k + 1) * (w + 1) + w)] = v.imag();
                }
                triangle(a, 2 * m, w);
                for (int r = p + 1; r < std::min(w, 2 * m); r++) { for (int j = p + 1; j <= w; j++) all.push_back(a[size_t(r * (w + 1) + j)]); rows++; }
            }
            const std::vector<double> c = least(all, rows, p);
            // The new poles: where the denominator is zero
            std::vector<C> q(size_t(p * p), C(0));
            int at = 0;
            for (const C& o : pole) {
                if (o.imag() == 0) { q[size_t(at * p + at)] = o.real(); for (int j = 0; j < p; j++) q[size_t(at * p + j)] -= c[size_t(j)]; at++; }
                else { q[size_t(at * p + at)] = o.real(); q[size_t(at * p + at + 1)] = o.imag(); q[size_t((at + 1) * p + at)] = -o.imag(); q[size_t((at + 1) * p + at + 1)] = o.real(); for (int j = 0; j < p; j++) q[size_t(at * p + j)] -= 2 * c[size_t(j)]; at += 2; }
            }
            std::vector<C> next;
            std::vector<double> flat;
            for (C e : eigenvalues(q, p)) {
                if (e.real() > 0) e = C(-e.real(), e.imag());
                if (!(e.real() < -1e-9)) e = C(-1e-9, e.imag());
                if (std::abs(e.imag()) < 1e-9 * std::abs(e)) flat.push_back(e.real()); else if (e.imag() > 0) next.push_back(e);
            }
            for (double v : flat) next.push_back(v);
            pole = next;
        }
        // And how much of each there is in each curve
        auto r = std::make_shared<Fitted>();
        r->ports = n; r->ohms = t.ohms; r->from = t.hertz.front(); r->to = t.hertz.back();
        r->direct.assign(size_t(nn), 0.); r->residue.assign(pole.size() * size_t(nn), C(0));
        for (const C& p : pole) r->pole.push_back(p * unit);
        for (int h = 0; h < nn; h++) {
            brings(pole, C(0, 1), f);
            const int p = int(f.size()), w = p + 1;
            std::vector<double> a(size_t(2 * m * (w + 1)), 0.);
            for (int k = 0; k < m; k++) { brings(pole, C(0, t.hertz[use[size_t(k)]] / t.hertz.back()), f); for (int j = 0; j < p; j++) { a[size_t(2 * k * (w + 1) + j)] = f[size_t(j)].real(); a[size_t((2 * k + 1) * (w + 1) + j)] = f[size_t(j)].imag(); } a[size_t(2 * k * (w + 1) + p)] = 1; const C v = t.s[use[size_t(k)]][size_t(h)]; a[size_t(2 * k * (w + 1) + w)] = v.real(); a[size_t((2 * k + 1) * (w + 1) + w)] = v.imag(); }
            const std::vector<double> c = least(a, 2 * m, w);
            r->direct[size_t(h)] = c[size_t(p)];
            int at = 0;
            for (size_t k = 0; k < pole.size(); k++) { if (pole[k].imag() == 0) r->residue[k * size_t(nn) + size_t(h)] = c[size_t(at++)] * unit; else { r->residue[k * size_t(nn) + size_t(h)] = C(c[size_t(at)], c[size_t(at + 1)]) * unit; at += 2; } }
        }
        r->off = 0;
        for (size_t k = 0; k < t.hertz.size(); k++) for (int h = 0; h < nn; h++) r->off = std::max(r->off, std::abs(r->at(h / n, h % n, C(0, 6.28318530717958647693 * t.hertz[k])) - t.s[k][size_t(h)]));
        if (!best || r->off < best->off) best = r;
        if (best->off < certain) break;
    }
    // A part without a supply gives back no more than it gets, at any frequency, also beyond those of the file. Where the fit does, all of it is made smaller by so much
    double most = 0;
    std::vector<C> s(static_cast<size_t>(nn));
    const auto look = [&](double hertz) { for (int h = 0; h < nn; h++) s[size_t(h)] = best->at(h / n, h % n, C(0, 6.28318530717958647693 * hertz)); most = std::max(most, largest(s, n)); };
    double in_file = 0;
    for (const auto& v : t.s) in_file = std::max(in_file, largest(v, n));
    for (double k = -6; k <= 3; k += 0.005) look(best->to * std::pow(10., k));
    for (const C& p : best->pole) look(std::abs(p.imag()) / 6.28318530717958647693);
    look(1e6 * best->to);
    if (most > 1 && in_file <= 1.0001) { best->held = most; for (double& d : best->direct) d /= most; for (C& r : best->residue) r /= most; best->off += most - 1; }
    return best;
}
