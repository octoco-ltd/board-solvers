// repeats.hpp: a circuit that does the same every period, such as a converter that switches: the state that repeats, found without waiting for it to settle; whether it is stable there; and the margins of its loop.
//
//   Repeats r(circuit, period, team);
//   r.find(time);            runs for so long, and from there goes straight to the state that is the same after one period (Newton on the charges: Aprille and Trick 1972)
//   r.modes();               by what each small push on that state has been multiplied one period later. All below 1: it is stable (Floquet)
//   r.comes_back(f, "v1");   what comes back round its loop at a frequency, seen at a source of 0 V in it: a small sine goes in, and the same frequency is looked for in what comes out. Everything that the switching does to it
//                            is in it: the delay, and what folds back from above half of the switching frequency
#pragma once
#include "matrix.hpp"
#include "whole.hpp"
#include "../parts/threads.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

class Repeats {
public:
    using Values = Whole::Values;
    using C = std::complex<double>;
    double period, from = 0;
    Values x, q;                            // the state that repeats, at `from`
    std::vector<Values> kept;
    int rounds = 0, size = 0;               // of Newton; and how many numbers the state is
    double miss = INFINITY;                 // what it still moves by in one period, as a part of the largest that each thing gets
    Repeats(const Circuit& c, double period, const Team& team) : period(period), c(c), team(team) {}

    void find(double time, bool as_given) {
        Whole w(c);
        w.move(false);
        x = w.start(as_given, q);
        from = std::max(1., std::ceil(time / period - 1e-9)) * period;
        w.move(true);
        w.run(x, q, {0, from, 0, 1e-5, {}}, [](const Whole::Piece&) {});
        q = w.charges(x, from); kept = w.remembered();
        scale = w.sizes();
        for (int i = 0; i < w.n; i++) scale[size_t(i)] = std::max(scale[size_t(i)], i < w.nodes ? 1e-3 : 1e-9);
        basis(w);
        Values z(size_t(size), 0.);
        reference = q;
        closer(z);
        // It may be a state that repeats only as long as nobody touches it, as a pencil stands on its point
        if (found() && size > 0) turns = turns_at(z);
        here = z; q = charge(z);
        if (found()) { Whole v(c); v.move(true); v.remember(kept); v.run(x, q, {from, from + 1e-7 * period, 0, 1e-7, {}, &scale}, [](const Whole::Piece&) {}); }  // volts and amps that belong to these charges
    }
    bool found() const { return miss < 1e-4; }
    bool stays() const { return turns.empty() || std::abs(turns[0]) <= kGrows; }
    std::vector<C> turns;                    // by what a small push on it is multiplied in one period: the largest first
    // From z to the state near it that repeats
    void closer(Values& z) {
        Values end = after(z, {}, nullptr);
        for (int r_ = 0; r_ < 12; r_++, rounds++) {
            Values d(static_cast<size_t>(size));
            miss = 0;
            for (int i = 0; i < size; i++) { d[size_t(i)] = end[size_t(i)] - z[size_t(i)]; miss = std::max(miss, std::abs(d[size_t(i)])); }
            if (miss < 3e-7) break;
            push = usual; turn_of(z, end, false);
            std::vector<double> a(size_t(size * (size + 1)));
            for (int i = 0; i < size; i++) { for (int j = 0; j < size; j++) a[size_t(i * (size + 1) + j)] = (i == j) - m[size_t(i * size + j)]; a[size_t(i * (size + 1) + size)] = d[size_t(i)]; }
            const Values step = solved(a, size);
            double by = 1;
            bool better = false;
            for (int t = 0; t < 6 && !better; t++, by /= 3) {
                Values y = z;
                for (int i = 0; i < size; i++) y[size_t(i)] += by * step[size_t(i)];
                try {
                    // Judged after one period more: a small charge, such as that in a diode, follows the large ones within that. Where it isn't yet what they make of it says nothing about them
                    y = after(y, {}, nullptr);
                    const Values e = after(y, {}, nullptr);
                    double now = 0;
                    for (int i = 0; i < size; i++) now = std::max(now, std::abs(e[size_t(i)] - y[size_t(i)]));
                    if (now < miss) { z = y; end = e; miss = now; better = true; }
                } catch (const std::exception&) {}
            }
            if (!better) break;
        }
        if (!found()) settle(z, end);
    }
    // Where the straight way doesn't get there, as with a coil that has run empty and rings on until the next period: where in its swing it is then hangs on everything else, and no slope says that for more than a little. So period
    // after period, and from what the last few of them moved a guess at where that leads (Anderson 1965): what dies out fast does so by itself, and what is slow gets there in a few leaps
    void settle(Values& z, Values& end) {
        constexpr int kBack = 6;
        std::vector<Values> at, to;
        Values y = z, best = z, best_end = end;
        double least = miss;
        for (int r = 0; r < 300 && least > 1e-6; r++, rounds++) {
            Values e;
            try { e = after(y, {}, nullptr); } catch (const std::exception&) { if (at.empty()) break; y = to.back(); at.clear(); to.clear(); continue; }
            double now = 0;
            for (int i = 0; i < size; i++) now = std::max(now, std::abs(e[size_t(i)] - y[size_t(i)]));
            if (now < least) { least = now; best = y; best_end = e; }
            at.push_back(y); to.push_back(e);
            if (int(at.size()) > kBack) { at.erase(at.begin()); to.erase(to.begin()); }
            const int k = int(at.size()) - 1;
            y = e;
            if (k == 0 || r % 3 == 0) continue;  // a plain period now and then
            // The mix of the last periods that would have moved least, by least squares
            std::vector<double> a(size_t(k * (k + 1)), 0.);
            const auto moved = [&](int j, int i) { return to[size_t(j)][size_t(i)] - at[size_t(j)][size_t(i)]; };
            for (int i = 0; i < size; i++) for (int p = 0; p < k; p++) {
                const double dp = moved(p + 1, i) - moved(p, i);
                for (int q_ = 0; q_ < k; q_++) a[size_t(p * (k + 1) + q_)] += dp * (moved(q_ + 1, i) - moved(q_, i));
                a[size_t(p * (k + 1) + k)] += dp * moved(k, i);
            }
            double most = 0;
            for (int p = 0; p < k; p++) most = std::max(most, a[size_t(p * (k + 1) + p)]);
            for (int p = 0; p < k; p++) a[size_t(p * (k + 1) + p)] += 1e-10 * most + 1e-300;
            const Values share = solved(a, k);
            double far = 0;
            for (double v : share) far = std::max(far, std::abs(v));
            if (!(far < 1e3)) continue;
            for (int i = 0; i < size; i++) for (int p = 0; p < k; p++) y[size_t(i)] -= share[size_t(p)] * (to[size_t(p + 1)][size_t(i)] - to[size_t(p)][size_t(i)]);
        }
        z = best; end = best_end; miss = least;
    }
    // Is it at the same point after a second period too? A sum of time may do something else then
    bool again() const {
        Whole w(c);
        Values y = x;
        w.move(true); w.remember(kept);
        w.run(y, q, {from, from + 2 * period, period / 20, 1e-6, {}, &scale}, [](const Whole::Piece&) {});
        const Values& e = w.charges(y, from + 2 * period);
        double most = 0;
        for (int j = 0; j < size; j++) { double d = 0; for (int i = 0; i < n; i++) d += back[size_t(i * size + j)] * (e[size_t(i)] - q[size_t(i)]); most = std::max(most, std::abs(d)); }
        return most < 1e-3;
    }
    // One period of it, to whoever measures
    void one(const Whole::Sees& sees, double certain, const std::vector<int>& mind) const { Whole w(c); Values y = x; w.move(true); w.remember(kept); w.run(y, q, {from, from + period, 0, certain, mind, &scale}, sees); }

    // By what a small push is multiplied in one period: the largest first
    std::vector<C> modes() { return turns_at(here); }
    // From pushes that the circuit has already had for a period: then each is one that it can have. Amps in a coil that a diode blocks aren't, and what comes of them is a pulse that says nothing. Each next push is what the one before
    // turned into, less what the others say already (Arnoldi 1951): the largest ones come out first
    std::vector<C> turns_at(const Values& z) {
        constexpr int kMost = 16;
        const auto length = [](const Values& v) { double s = 0; for (double a : v) s += a * a; return std::sqrt(s); };
        const auto one_later = [&](const Values& v) {
            Values end[2];
            team.run(2, [&](int k) { Values y = z; for (int i = 0; i < size; i++) y[size_t(i)] += (k ? -usual : usual) * v[size_t(i)]; end[k] = after(y, {}, nullptr); });
            for (int i = 0; i < size; i++) end[0][size_t(i)] = (end[0][size_t(i)] - end[1][size_t(i)]) / usual / 2;
            return end[0];
        };
        Values v(static_cast<size_t>(size));
        for (int i = 0; i < size; i++) v[size_t(i)] = (1 + 0.1 * (i % 7)) * (i % 2 ? -1 : 1) / std::sqrt(double(size));
        v = one_later(v);
        double l = length(v);
        if (!(l > 1e-5)) return {C(0)};  // all of it is gone within one period
        for (double& a : v) a /= l;
        std::vector<Values> all{v};
        std::vector<std::vector<double>> h;  // what each turned into, in terms of them
        while (int(h.size()) < std::min(size, kMost)) {
            Values w = one_later(all.back());
            std::vector<double> parts;
            for (const Values& u : all) { double s = 0; for (int i = 0; i < size; i++) s += u[size_t(i)] * w[size_t(i)]; parts.push_back(s); for (int i = 0; i < size; i++) w[size_t(i)] -= s * u[size_t(i)]; }
            l = length(w);
            parts.push_back(l); h.push_back(parts);
            if (!(l > 1e-5)) break;
            for (double& a : w) a /= l;
            all.push_back(w);
        }
        const size_t k = h.size();
        std::vector<C> a(k * k);
        for (size_t c_ = 0; c_ < k; c_++) for (size_t r = 0; r < k && r < h[c_].size(); r++) a[r * k + c_] = h[c_][r];
        std::vector<C> e = eigenvalues(a, int(k));
        std::sort(e.begin(), e.end(), [](C p, C s) { return std::abs(p) > std::abs(s); });
        return e;
    }

    // As Whole::comes_back, for a circuit that switches
    C comes_back(double hertz, const std::string& source) {
        if (m.empty() || !both) { push = usual; turn_of(here, {}, true); }
        const double omega = 6.28318530717958647693 * hertz;
        int branch = -1, node = -1;
        { const Whole w(c); branch = w.amps_at.at(source); const Part* p = c.net.part(source); node = p->at[0] >= 0 ? p->at[0] : p->at[1]; }
        const auto both_of = [&](int row, double much) {  // what volts at the node and amps in the source do for 1 in
            const auto in = [&](double turn) { return std::vector<Whole::Push>{{row, much, omega, turn, from}}; };
            constexpr double quarter = 1.57079632679489661923;
            Values ends[3];
            team.run(3, [&](int k) { ends[k] = after(here, k == 0 ? std::vector<Whole::Push>{} : in(k == 1 ? 0 : -quarter), nullptr); });  // cos, and sin
            // After one period it has to be where it was, a part of a turn further: z e^(i w T) = M z + d
            std::vector<C> a(size_t(size * (size + 1)));
            const C far = std::polar(1., omega * period);
            for (int i = 0; i < size; i++) { for (int j = 0; j < size; j++) a[size_t(i * (size + 1) + j)] = C(i == j) * far - m[size_t(i * size + j)]; a[size_t(i * (size + 1) + size)] = C(ends[1][size_t(i)] - ends[0][size_t(i)], ends[2][size_t(i)] - ends[0][size_t(i)]) / much; }
            const std::vector<C> z = solved(a, size);
            C got[3][2];
            team.run(3, [&](int k) {
                Values y = here;
                if (k) for (int i = 0; i < size; i++) y[size_t(i)] += much * (k == 1 ? z[size_t(i)].real() : z[size_t(i)].imag());
                Fourier f{omega, from, period, {node, branch}, {}};
                after(y, k == 0 ? std::vector<Whole::Push>{} : in(k == 1 ? 0 : -quarter), &f);
                got[k][0] = f.sum[0]; got[k][1] = f.sum[1];
            });
            const C i(0, 1);
            return std::array<C, 2>{((got[1][0] - got[0][0]) + i * (got[2][0] - got[0][0])) / much, ((got[1][1] - got[0][1]) + i * (got[2][1] - got[0][1])) / much};
        };
        const double volts = usual * scale[size_t(node)];
        const auto v = both_of(branch, volts);
        // One amp is a lot for some nodes. So first a little, and then as much as moves it by as many volts
        double amps = std::max(usual * scale[size_t(branch)], 1e-12);
        const auto try_ = both_of(node, amps * 1e-3);
        amps = std::min(volts / std::max(std::abs(try_[0]), 1e-12), std::max(usual * scale[size_t(branch)], volts / std::max(std::abs(try_[0]), 1e-12)));
        const auto a = both_of(node, amps);
        return round_the_loop(v[0], v[1], a[0], a[1]);
    }
    // The same with pushes three times as large: what differs says how far off it can be
    C comes_back_again(double hertz, const std::string& source) { usual = 3e-3; both = false; const C t = comes_back(hertz, source); usual = 1e-3; both = false; return t; }
private:
    const Circuit& c;
    const Team& team;
    Values scale, reference, here;
    std::vector<double> way, back;           // the charges that a state can differ by: n by size, and how to read them off
    std::vector<double> m;                   // what one period does to each of them
    static constexpr double kGrows = 1.0001; // more than that, and a push on it isn't only slow to die out
    static constexpr double kFine = 1e-8;    // of each step: two runs are subtracted here. The edges decide how many steps there are, so it costs next to nothing
    double push = 1e-3, usual = 1e-3;
    bool both = false;
    int n = 0;

    struct Fourier { double omega, from, period; std::array<int, 2> of; std::array<C, 2> sum; };
    // Charges that can be there: those that the unknowns can bring, each as large as it gets, made square to each other
    void basis(Whole& w) {
        n = w.n;
        w.charges(x, from);
        const auto all = w.capacitances();
        std::vector<double> row(size_t(n), 0.);
        for (const auto& [e, v] : all) row[size_t(e.row)] = std::max(row[size_t(e.row)], std::abs(v) * scale[size_t(e.column)]);
        std::map<int, Values> column;
        for (const auto& [e, v] : all) { auto& k = column[e.column]; k.resize(size_t(n), 0.); k[size_t(e.row)] += v * scale[size_t(e.column)] / row[size_t(e.row)]; }
        std::vector<Values> left, square;
        for (auto& [k, v] : column) left.push_back(std::move(v));
        const auto length = [&](const Values& v) { double s = 0; for (double a : v) s += a * a; return std::sqrt(s); };
        for (;;) {
            size_t top = 0; double most = 0;
            for (size_t k = 0; k < left.size(); k++) if (const double l = length(left[k]); l > most) { most = l; top = k; }
            if (left.empty() || most < 1e-8) break;
            Values u = std::move(left[top]);
            left.erase(left.begin() + std::ptrdiff_t(top));
            for (double& a : u) a /= most;
            for (int twice = 0; twice < 2; twice++) for (Values& v : left) { double s = 0; for (int i = 0; i < n; i++) s += u[size_t(i)] * v[size_t(i)]; for (int i = 0; i < n; i++) v[size_t(i)] -= s * u[size_t(i)]; }
            square.push_back(std::move(u));
        }
        size = int(square.size());
        way.assign(size_t(n * size), 0.); back.assign(size_t(n * size), 0.);
        for (int j = 0; j < size; j++) for (int i = 0; i < n; i++) if (row[size_t(i)] > 0) { way[size_t(i * size + j)] = square[size_t(j)][size_t(i)] * row[size_t(i)]; back[size_t(i * size + j)] = square[size_t(j)][size_t(i)] / row[size_t(i)]; }
        if (size > 400) throw std::runtime_error("a circuit with more than 400 capacitors and coils is too large for that");
    }
    Values charge(const Values& z) const { Values r = reference; for (int i = 0; i < n; i++) for (int j = 0; j < size; j++) r[size_t(i)] += way[size_t(i * size + j)] * z[size_t(j)]; return r; }
    // Where a state is one period later
    Values after(const Values& z, const std::vector<Whole::Push>& more, Fourier* f) const {
        Whole w(c);
        Values y = x;
        w.move(true); w.remember(kept); w.pushes = more;
        double most = 0;
        if (!more.empty()) most = 6.28318530717958647693 / more[0].omega / 8;
        w.run(y, charge(z), {from, from + period, std::min(most > 0 ? most : period / 20, period / 20), kFine, f ? std::vector<int>{f->of[0], f->of[1]} : std::vector<int>{}, &scale}, [&](const Whole::Piece& p) {
            if (!f || !(p.h > 0)) return;
            static constexpr double at[5] = {0.5, 0.23076534494715845, 0.76923465505284155, 0.04691007703066800, 0.95308992296933200}, share[5] = {0.28444444444444444, 0.23931433524968324, 0.23931433524968324, 0.11846344252809454, 0.11846344252809454};
            for (int k = 0; k < 2; k++) for (int g = 0; g < 5; g++) {
                double v = 0;
                const size_t o = size_t(f->of[size_t(k)]);
                if (p.points == 2) v = (*p.x[0])[o] + ((*p.x[1])[o] - (*p.x[0])[o]) * at[g];
                else for (int i = 0; i < 6; i++) { double l = 1; for (int j = 0; j < 6; j++) if (j != i) l *= (at[g] - Whole::kAt[j]) / (Whole::kAt[i] - Whole::kAt[j]); v += l * (*p.x[size_t(i)])[o]; }
                f->sum[size_t(k)] += share[g] * p.h * v * std::polar(1., -f->omega * (p.t + at[g] * p.h - f->from)) / f->period;
            }
        });
        const Values& e = w.charges(y, from + period);
        Values r(size_t(size), 0.);
        for (int i = 0; i < n; i++) if (const double d = e[size_t(i)] - reference[size_t(i)]; d != 0) for (int j = 0; j < size; j++) r[size_t(j)] += back[size_t(i * size + j)] * d;
        return r;
    }
    // What one period does to a small push on each number of the state: from one side, or from both for a better one
    void turn_of(const Values& z, const Values& end, bool two) {
        m.assign(size_t(size * size), 0.);
        both = two;
        team.run(two ? 2 * size : size, [&](int k) {
            const int j = k % size;
            const double by = k < size ? push : -push;
            Values y = z;
            y[size_t(j)] += by;
            const Values e = after(y, {}, nullptr);
            const std::lock_guard g(lock);
            for (int i = 0; i < size; i++) m[size_t(i * size + j)] += two ? e[size_t(i)] / by / 2 : (e[size_t(i)] - end[size_t(i)]) / by;
        });
    }
    std::mutex lock;
    template <class T> static std::vector<T> solved(std::vector<T>& a, int n) {  // by Gauss: n rows of n + 1
        const int w = n + 1;
        for (int k = 0; k < n; k++) {
            int top = k;
            for (int i = k; i < n; i++) if (std::abs(a[size_t(i * w + k)]) > std::abs(a[size_t(top * w + k)])) top = i;
            if (top != k) for (int j = 0; j < w; j++) std::swap(a[size_t(top * w + j)], a[size_t(k * w + j)]);
            if (a[size_t(k * w + k)] == T(0)) throw std::runtime_error("something in this circuit never comes back to where it was");
            for (int i = 0; i < n; i++) if (i != k) if (const T f = a[size_t(i * w + k)] / a[size_t(k * w + k)]; f != T(0)) for (int j = k; j < w; j++) a[size_t(i * w + j)] -= f * a[size_t(k * w + j)];
        }
        std::vector<T> x_(static_cast<size_t>(n));
        for (int k = 0; k < n; k++) x_[size_t(k)] = a[size_t(k * w + n)] / a[size_t(k * w + k)];
        return x_;
    }
};
