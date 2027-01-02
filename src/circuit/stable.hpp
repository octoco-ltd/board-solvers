// stable.hpp: is a circuit stable at its point of rest, and by how much? Two ways that share nothing but the equations.
//
//   Modes m = modes_of(whole, x);      every way in which it can move by itself: how fast, and whether that dies out. Nobody has to cut a loop, and no loop can be forgotten
//   Loop l = loop_of([&](double hertz) { return whole.comes_back(x, hertz, "v1"); }, 10, 1e6);    the margins of one loop, seen at a source of 0 V in it: what an engineer measures
//
// How many modes grow is counted, not looked for: along the line from -i infinity to +i infinity the determinant of G + s C turns half a circle forward for each mode that dies out, and half a circle back for each that grows.
#pragma once
#include "whole.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

struct Modes {
    struct One { double hertz, rate, damping; };  // rate: of exp(rate t), above zero it grows. damping: 1 and more without a swing, 0 rings for ever. hertz 0: no swing
    int grow = 0;              // how many, a swing counts as two
    bool off = false;          // it leaves this point by whatever small capacitance there is (runs_off), though what is drawn doesn't show it
    bool counted = false;      // false: the count didn't come out as a whole number
    std::vector<One> one;      // those that were found: the ones that grow first, then those that ring longest
};

inline Modes modes_of(Whole& w, const Whole::Values& x) {
    using C = Whole::C;
    constexpr double kLean = 1e-7;  // the line leans over a little to the right: what rings for ever lies left of it
    Modes all;
    if (w.has_lines()) return all;
    w.at_rest_for(x);
    struct Look { double l, size; C way; };
    const auto at = [&](double l) { const double omega = std::exp(l); Look k{l, NAN, 1}; if (w.factor_at(omega * C(kLean, 1))) { const auto t = w.determinant(); k.size = t.size; k.way = t.way; } return k; };
    const double first = std::log(1e-4), last = std::log(1e17);
    std::vector<Look> line{at(first)};
    struct Steep { double l, turn, wide; };
    std::vector<Steep> steep;  // where it turns fast: a mode is near
    double turned = 0;
    std::function<void(Look, Look, int)> go = [&](const Look& a, const Look& b, int deep) {
        const double by = std::arg(b.way / a.way), grew = std::abs(b.size - a.size);
        // Half a turn could be half a turn back: closer then. So it is where the size changes faster than powers of omega do
        if ((std::abs(by) > 0.5 || (deep < 3 && grew > 3)) && deep < 45 && b.l - a.l > 1e-12) { const Look m = at((a.l + b.l) / 2); go(a, m, deep + 1); go(m, b, deep + 1); return; }
        turned += by;
        if (std::abs(by) > 0.55 * (b.l - a.l)) steep.push_back({(a.l + b.l) / 2, by, b.l - a.l});
        line.push_back(b);
    };
    const int n = int((last - first) / std::log(10.) * 8);
    for (int k = 0; k < n; k++) { const Look a = line.back(), b = at(first + (last - first) * (k + 1) / n); if (!std::isfinite(a.size) || !std::isfinite(b.size)) return all; go(a, b, 0); }
    const Look &e = line.back(), &d = line[line.size() - 2];
    const double many = (e.size - d.size) / (e.l - d.l), grow = (std::round(many) - turned / 1.57079632679489661923) / 2;
    all.grow = int(std::lround(grow));
    all.counted = std::abs(grow - std::round(grow)) < 0.05 && std::abs(many - std::round(many)) < 0.05;
    // Which ones. From a place on the line where it turns fast to the nearest s without an inverse: solve, put it in again, and move there
    const auto find = [&](C s) {
        std::vector<C> y(size_t(w.n));
        for (int i = 0; i < w.n; i++) y[size_t(i)] = C(1, 0.3 * ((i * 7) % 5));
        for (int k = 0; k < 60; k++) {
            // No inverse here: it has arrived, or where a crystal's numbers are far apart rounding says so beside it. Then a little further on
            if (!w.factor_at(s)) { if (k > 3) return s; bool can = false; for (double by = 1e-9; by < 1e-5 && !can; by *= 10) { s *= C(1 + by, by); can = w.factor_at(s); } if (!can) return C(NAN, NAN); }
            std::vector<C> z = w.times_charge(y);
            w.solve_at(z);
            size_t top = 0;
            for (size_t i = 0; i < z.size(); i++) if (std::abs(z[i]) > std::abs(z[top])) top = i;
            C up = 0, down = 0;
            for (size_t i = 0; i < z.size(); i++) { up += std::conj(y[i]) * z[i]; down += std::conj(y[i]) * y[i]; }
            const C mu = up / down, step = -1. / mu;
            if (const C by = z[top]; std::abs(by) > 0) for (C& v : z) v /= by;
            y = std::move(z);
            if (!std::isfinite(std::abs(step))) return C(NAN, NAN);
            if (std::abs(step) < 1e-10 * std::abs(s)) return s + step;
            if (k >= 3) s += step;  // the first rounds stay where they are: so it goes to the nearest one
        }
        return C(NAN, NAN);
    };
    const auto keep = [&](C s) {
        if (!std::isfinite(s.real()) || !std::isfinite(s.imag())) return;
        if (s.imag() < 0) s = std::conj(s);
        const double size = std::abs(s);
        if (!(size > 0)) return;
        const bool swings = s.imag() > 1e-9 * size;
        const Modes::One m{swings ? s.imag() / 6.28318530717958647693 : 0, s.real(), -s.real() / size};
        for (const Modes::One& o : all.one) if (std::abs(o.hertz - m.hertz) < 1e-6 * (o.hertz + m.hertz) + 1e-30 && std::abs(o.rate - m.rate) < 1e-4 * (std::abs(o.rate) + std::abs(m.rate)) + 1e-9 * size) return;
        all.one.push_back(m);
    };
    std::sort(steep.begin(), steep.end(), [](const Steep& a, const Steep& b) { return std::abs(a.turn) / a.wide > std::abs(b.turn) / b.wide; });
    std::vector<double> tried;
    for (size_t k = 0; k < steep.size() && tried.size() < 24; k++) {
        if (std::any_of(tried.begin(), tried.end(), [&](double l) { return std::abs(l - steep[k].l) < 2 * std::abs(steep[k].wide); })) continue;
        tried.push_back(steep[k].l);
        keep(find(std::exp(steep[k].l) * C(kLean, 1)));
    }
    const auto growing = [&] { int g = 0; for (const auto& m : all.one) if (m.rate > 0) g += m.hertz > 0 ? 2 : 1; return g; };
    if (all.counted) for (double l = first; l < last && growing() < all.grow; l += std::log(10.)) keep(find(C(std::exp(l), 0)));  // one that runs away without a swing
    keep(find(C(-1e-4, 0)));  // the slowest one without a swing lies nearest to zero, and the line turns too slowly there to see it
    // The count says how many grow. One too many is one that hardly moves, and rounding put it on the wrong side
    while (all.counted && growing() > all.grow) { auto f = all.one.end(); for (auto i = all.one.begin(); i != all.one.end(); ++i) if (i->rate > 0 && (f == all.one.end() || -i->damping < -f->damping)) f = i; all.one.erase(f); }
    std::sort(all.one.begin(), all.one.end(), [](const auto& a, const auto& b) { return (a.rate > 0) != (b.rate > 0) ? a.rate > 0 : a.damping < b.damping; });
    return all;
}

// Is this point of rest one where nothing stays, such as the middle of a latch? Whatever small capacitance each node has: from G to G + s C the determinant has changed its sign for some s above zero, and that is a way to
// run off. (An even number of those, or a swing that grows, it can't see: `stable` can)
inline bool runs_off(Whole& w, const Whole::Values& x) {
    w.at_rest_for(x);
    const auto sign = [&](double ohms) { return w.factor_held(ohms) ? w.determinant().way.real() : 0.; };
    const double rest = sign(0), held = sign(1e-6);
    return std::abs(rest) > 0.5 && std::abs(held) > 0.5 && rest * held < 0;
}
// Frequencies at which a sweep has to look, or it goes past: round each swing that hardly dies out, closer together than it is wide
inline std::vector<double> sharp(Whole& w, const Whole::Values& x, double from, double to) {
    std::vector<double> all;
    for (const Modes::One& m : modes_of(w, x).one) if (m.hertz > 0 && std::abs(m.damping) < 0.05) {
        for (double by = std::max(0.2 * std::abs(m.damping), 1e-12); by < 0.1; by *= 1.7) for (double f : {m.hertz * (1 - by), m.hertz * (1 + by)}) if (f > from && f < to) all.push_back(f);
        if (m.hertz > from && m.hertz < to) all.push_back(m.hertz);
    }
    return all;
}

// Does a crystal start? `part` is the resistor that stands for what it loses. Everything else gives back as many ohms as it is below zero where its coil and capacitors cancel; the crystal starts when that is more than it
// loses, and how many times more is what there is to spare
struct Starts { double hertz = 0, ohms = 0, gives = 0; };
inline Starts starts(Whole& w, const Whole::Values& x, int a, int b, double ohms, double near) {
    const auto at = [&](double f) { return w.seen_by_resistor(x, f, a, b, ohms); };
    Starts s{near, ohms, 0};
    // The reactance rises with the frequency as the crystal's own coil does, so its zero lies near the mode
    double low = near, high = near;
    for (double by = 1e-7; by < 0.05; by *= 2) { low = near * (1 - by); high = near * (1 + by); if ((at(low).imag() < 0) != (at(high).imag() < 0)) break; }
    if ((at(low).imag() < 0) == (at(high).imag() < 0)) return s;
    const bool below = at(low).imag() < 0;
    for (int k = 0; k < 100 && high - low > 1e-14 * near; k++) { const double m = (low + high) / 2; ((at(m).imag() < 0) == below ? low : high) = m; }
    s.hertz = (low + high) / 2; s.gives = -at(s.hertz).real();
    return s;
}

struct Loop {
    struct Cross { double hertz, degrees, off_hertz = 0, off_degrees = 0; };              // where what comes back is as large as what went round, and how many degrees are left there
    struct Flip { double hertz, db; };                    // where it comes back turned round entirely, and how much smaller it is then
    std::vector<Cross> cross;
    std::vector<Flip> flip;
    double low = 0, low_degrees = 0;                      // at the lowest frequency: how large, and its angle
    double most = 0;                                      // the largest anywhere
};
inline Loop loop_of(const std::function<Whole::C(double hertz)>& comes_back, double from, double to) {
    using C = Whole::C;
    Loop r;
    struct Look { double l; C t; double angle; };
    const auto at = [&](double l) { const C t = comes_back(std::exp(l)); return std::abs(t) > 1e-12 ? t : C(1e-12); };
    std::vector<Look> line;
    const double a = std::log(from), b = std::log(to);
    const C t0 = at(a);
    line.push_back({a, t0, std::arg(t0)});
    std::function<void(double, C, int)> go = [&](double l, C t, int deep) {  // the angle goes on: no step by more than half a radian
        const Look p = line.back();
        const double by = std::arg(t / p.t);
        if ((std::abs(by) > 0.5 || std::abs(std::log(std::abs(t) / std::abs(p.t))) > 1) && deep < 40) { const double m = (p.l + l) / 2; const C v = at(m); go(m, v, deep + 1); go(l, t, deep + 1); return; }
        line.push_back({l, t, p.angle + by});
    };
    const int n = std::max(8, int((b - a) / std::log(10.) * 12));
    for (int k = 1; k <= n; k++) { const double l = a + (b - a) * k / n; go(l, at(l), 0); }
    for (const Look& k : line) r.most = std::max(r.most, std::abs(k.t));
    constexpr double turn = 57.295779513082320877, pi = 3.14159265358979323846;
    r.low = std::abs(t0); r.low_degrees = std::arg(t0) * turn;
    const auto root = [&](const Look& p, const Look& q, const auto& f) {  // where f passes zero between two of them
        double l = p.l, h = q.l, fl = f(p.t, p.angle);
        for (int k = 0; k < 60; k++) { const double m = (l + h) / 2; const C v = at(m); const double angle = p.angle + std::arg(v / p.t), fm = f(v, angle); if ((fm < 0) == (fl < 0)) { l = m; fl = fm; } else h = m; }
        return (l + h) / 2;
    };
    for (size_t k = 1; k < line.size(); k++) {
        const Look &p = line[k - 1], &q = line[k];
        const auto size = [](C t, double) { return std::log(std::abs(t)); };
        if ((size(p.t, 0) > 0) != (size(q.t, 0) > 0)) { const double l = root(p, q, size); const C t = at(l); const double angle = p.angle + std::arg(t / p.t); double left = std::remainder(angle * turn + 180, 360); r.cross.push_back({std::exp(l), left}); }
        const double np = std::floor((p.angle + pi) / (2 * pi)), nq = std::floor((q.angle + pi) / (2 * pi));
        if (np != nq) { const double level = (std::max(np, nq)) * 2 * pi - pi; const double l = root(p, q, [&](C, double angle) { return angle - level; }); r.flip.push_back({std::exp(l), 20 * std::log10(std::abs(at(l)))}); }
    }
    return r;
}
