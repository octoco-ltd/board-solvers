// many.hpp: the same circuit many times, each time with other values within its tolerances: how many boards will be good, how sure that number is, which tolerance decides it, and the worst one.
#pragma once
#include "solved.hpp"
#include "../parts/threads.hpp"
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

// One thing that varies, or several that do so together
struct Knob {
    std::vector<std::string> what;
    std::vector<double> usual;  // of each, its value in the netlist
    double part = 0, from = 0, to = 0;
    bool normal = false;
    std::string name;
    double value(size_t k, double u) const { return part > 0 ? usual[k] * (1 + part * u) : from + (to - from) * (u + 1) / 2; }  // u from -1 to 1
};

// A circuit with other values
class Changed {
public:
    std::vector<Knob> knobs;
    std::map<std::string, double> always;  // values that were found: in every circuit from here on
    Changed(std::string path, const Circuit& usual, const std::vector<Asked::Vary>& vary) : file(std::move(path)), base(usual) {
        for (const Asked::Vary& v : vary) {
            std::vector<Knob> made;
            for (const std::string& w : v.what) {
                const double u = value_of(base, w, v.where);
                if (v.part > 0 && u == 0) throw std::runtime_error(v.where + ": " + w + " is 0, and a part of that is 0 too: vary " + w + " -0.01 to 0.01");
                if (!v.together || made.empty()) made.push_back({{}, {}, v.part, v.from, v.to, v.normal, ""});
                made.back().what.push_back(w); made.back().usual.push_back(u); made.back().name += (made.back().name.empty() ? "" : "+") + shown(w);
            }
            for (Knob& k : made) knobs.push_back(std::move(k));
        }
        for (size_t i = 0; i < knobs.size(); i++) for (size_t j = 0; j < i; j++) for (const auto& a : knobs[i].what) for (const auto& b : knobs[j].what) if (a == b) throw std::runtime_error(a + " varies twice");
    }
    double value(const Circuit& c, const std::string& w, const std::string& where) const { return value_of(c, w, where); }
    std::string shown(const std::string& w) const { const Part* p = base.net.part(w); return p ? p->shown : w; }
    // With each knob at u (-1 to 1)
    Circuit at(const std::vector<double>& u) const {
        std::map<std::string, double> to;
        for (size_t k = 0; k < knobs.size(); k++) for (size_t i = 0; i < knobs[k].what.size(); i++) to[knobs[k].what[i]] = knobs[k].value(i, u[k]);
        return with(to);
    }
    Circuit with(std::map<std::string, double> to) const {
        to.insert(always.begin(), always.end());  // (what varies goes first)
        std::map<std::string, double> again;
        bool model = false;
        for (const auto& [w, v] : to) { if (w == "celsius" || base.net.params.count(w)) again[w] = v; else if (!base.net.part(w)) model = true; }
        // A name of a .param, a temperature or a number of a model can be anywhere in the netlist: read it once more
        Circuit c = again.empty() && !model ? base : read_netlist(file, again);
        if (!again.empty() || model) { c.watched = base.watched; c.net.runs = base.net.runs; }
        for (const auto& [w, v] : to) if (!again.count(w)) set(c, w, v);
        return c;
    }
private:
    const std::string file;
    const Circuit& base;
    static double value_of(const Circuit& c, const std::string& w, const std::string& where) {
        if (w == "celsius") return c.net.celsius;
        if (const auto f = c.net.params.find(w); f != c.net.params.end()) return f->second;
        if (const Part* p = c.net.part(w)) {
            if (strchr("rcl", p->kind) && p->sum.node.empty()) return p->value;
            if (p->kind == 'v' || p->kind == 'i') { const double v = p->wave.kind == Wave::Steady ? p->value : p->wave.top(); if (v == 0 && p->wave.kind != Wave::Steady) throw std::runtime_error(where + ": " + p->shown + " is 0 all the time"); return v; }
            throw std::runtime_error(where + ": " + p->shown + " has no value of its own that could vary: take a number of its model, such as " + (p->model ? p->model->name : std::string("qn")) + ".bf");
        }
        if (const size_t dot = w.rfind('.'); dot != std::string::npos) for (const Model& m : c.net.models) if (m.name == w.substr(0, dot)) {
            const auto f = m.has.find(w.substr(dot + 1));
            if (f == m.has.end()) { std::vector<std::string> may; for (const auto& q : m.has) may.push_back(q.first); throw std::runtime_error(where + ": the model " + m.name + " says nothing of " + w.substr(dot + 1) + ". It has " + some_of(may)); }
            return f->second;
        }
        std::vector<std::string> may{"celsius"};
        for (const Part& p : c.net.parts) may.push_back(p.name);
        for (const auto& p : c.net.params) may.push_back(p.first);
        throw std::runtime_error(where + ": there is no " + w + " to vary. Nearest to that: " + some_of(like(w, may, 4)));
    }
    static void set(Circuit& c, const std::string& w, double v) {
        for (Part& p : c.net.parts) if (p.name == w) {
            if (p.kind != 'v' && p.kind != 'i') { p.value = v; return; }
            if (p.wave.kind == Wave::Steady) { p.value = v; p.wave.a = {v}; return; }
            const double times = (v == 0 ? 1e-30 : v) / p.wave.top();  // one that moves: all of it, so that its top is that
            p.value *= times;
            for (size_t i = p.wave.kind == Wave::Points ? 1 : 0; i < p.wave.a.size(); i += p.wave.kind == Wave::Points ? 2 : 1) if (p.wave.kind == Wave::Points || i < 2) p.wave.a[i] *= times;
            return;
        }
        const size_t dot = w.rfind('.');
        for (Model& m : c.net.models) if (m.name == w.substr(0, dot)) m.has[w.substr(dot + 1)] = v;
    }
};

// Numbers that look random and are the same each time, on every machine (Steele, Lea and Flood 2014)
class Dice {
public:
    explicit Dice(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567) {}
    double even() { s += 0x9E3779B97F4A7C15ull; uint64_t z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return double((z ^ (z >> 31)) >> 11) * 0x1p-53; }
    double within(bool normal) {  // -1 to 1
        if (!normal) return 2 * even() - 1;
        for (;;) { const double v = std::sqrt(-2 * std::log(1 - even())) * std::cos(6.28318530717958647693 * even()) / 3; if (std::abs(v) <= 1) return v; }
    }
private:
    uint64_t s;
};

// Of n boards k were good. Between which shares does the real one lie, in 95 of 100 cases? (Clopper and Pearson 1934: never less sure than that)
struct Share { double low, high; };
inline Share share_of(int k, int n) {
    const auto below = [&](double p, int upto) {  // the chance of `upto` or fewer good ones
        if (p <= 0) return 1.; if (p >= 1) return upto >= n ? 1. : 0.;
        double all = 0;
        const double lp = std::log(p), lq = std::log1p(-p), ln = std::lgamma(n + 1.);
        for (int i = 0; i <= upto; i++) all += std::exp(ln - std::lgamma(i + 1.) - std::lgamma(n - i + 1.) + i * lp + (n - i) * lq);
        return std::min(all, 1.);
    };
    const auto find = [&](const auto& f) { double l = 0, h = 1; for (int i = 0; i < 60; i++) { const double m = (l + h) / 2; (f(m) ? l : h) = m; } return (l + h) / 2; };
    return {k == 0 ? 0 : find([&](double p) { return 1 - below(p, k - 1) < 0.025; }), k == n ? 1 : find([&](double p) { return below(p, k) > 0.025; })};
}

struct Many {
    std::vector<std::vector<double>> u;       // of each variant: where its knobs stood
    std::vector<std::vector<double>> v;       // and each value that was worked out. NAN: none
    std::vector<std::string> failed;          // why a variant had no answer at all
    int lost = 0;
    struct Corner { double v = NAN; std::vector<double> u; };
    std::vector<Corner> low, high;            // of each value: the lowest and highest that the tolerances allow
    bool every = false;                       // every corner was tried, not only the likely ones
};

// All variants, then the corners. `certain`: how exact each step in time is
inline Many many(const Changed& c, const Asked& q, int n, double certain, const Team& team, size_t values) {
    Many m;
    const size_t k = c.knobs.size();
    const auto one = [&](const std::vector<double>& u) {
        const Solver s(c.at(u), q, true);
        std::vector<double> v;
        for (const Solved::One& o : s.pass(certain).all) v.push_back(o.why.empty() ? o.v : NAN);
        return v;
    };
    m.u.resize(size_t(n)); m.v.resize(size_t(n));
    std::mutex lock;
    const auto run = [&](const std::vector<std::vector<double>>& at, std::vector<std::vector<double>>& out) {
        out.resize(at.size());
        team.run(int(at.size()), [&](int i) { try { out[size_t(i)] = one(at[size_t(i)]); } catch (const std::exception& e) { out[size_t(i)].assign(values, NAN); const std::lock_guard g(lock); m.lost++; if (m.failed.size() < 3) m.failed.push_back(e.what()); } });
    };
    for (int i = 0; i < n; i++) { Dice d(uint64_t(i) + 1); for (const Knob& b : c.knobs) m.u[size_t(i)].push_back(d.within(b.normal)); }
    run(m.u, m.v);
    // The corners. All of them when that isn't more work than the variants were; else for each value those where each knob stands on the side to which the variants went up
    std::vector<std::vector<double>> corner, got;
    m.every = k < 20 && (1 << k) <= std::max(n, 64);
    if (m.every) for (int b = 0; b < 1 << k; b++) { std::vector<double> u(k); for (size_t i = 0; i < k; i++) u[i] = b >> i & 1 ? 1 : -1; corner.push_back(u); }
    else for (size_t j = 0; j < values; j++) {
        std::vector<double> up(k), down(k);
        for (size_t i = 0; i < k; i++) { double s = 0, mean = 0; int had = 0; for (int r = 0; r < n; r++) if (const double v = m.v[size_t(r)][j]; std::isfinite(v)) { mean += v; had++; } mean /= std::max(had, 1); for (int r = 0; r < n; r++) if (const double v = m.v[size_t(r)][j]; std::isfinite(v)) s += (v - mean) * m.u[size_t(r)][i]; up[i] = s >= 0 ? 1 : -1; down[i] = -up[i]; }
        corner.push_back(up); corner.push_back(down);
    }
    run(corner, got);
    m.low.resize(values); m.high.resize(values);
    for (size_t j = 0; j < values; j++) {
        const auto look = [&](const std::vector<double>& v, const std::vector<double>& u) { const double x = v[j]; if (!std::isfinite(x)) return; if (!(x >= m.low[j].v)) m.low[j] = {x, u}; if (!(x <= m.high[j].v)) m.high[j] = {x, u}; };
        for (size_t i = 0; i < got.size(); i++) look(got[i], corner[i]);
        for (size_t i = 0; i < m.v.size(); i++) look(m.v[i], m.u[i]);
    }
    return m;
}

// How much of the spread of a value each knob brings: the plane that fits all variants best, and of each knob its slope squared times how far it moves. They add up to 1 where every knob works along a straight line
inline std::vector<double> who_decides(const Many& m, size_t value, size_t knobs) {
    std::vector<double> share(knobs);
    std::vector<size_t> has;
    for (size_t i = 0; i < m.v.size(); i++) if (std::isfinite(m.v[i][value])) has.push_back(i);
    const double n = double(has.size());
    if (n < double(knobs) + 2) return share;
    double mean = 0, all = 0;
    std::vector<double> middle(knobs), spread(knobs);
    for (size_t i : has) { mean += m.v[i][value] / n; for (size_t k = 0; k < knobs; k++) middle[k] += m.u[i][k] / n; }
    std::vector<std::vector<double>> a(knobs, std::vector<double>(knobs + 1));  // least squares, by Gauss: a few dozen knobs at most
    for (size_t i : has) {
        const double y = m.v[i][value] - mean;
        all += y * y;
        for (size_t k = 0; k < knobs; k++) { const double u = m.u[i][k] - middle[k]; spread[k] += u * u; a[k][knobs] += u * y; for (size_t l = 0; l < knobs; l++) a[k][l] += u * (m.u[i][l] - middle[l]); }
    }
    if (!(all > 0)) return share;
    for (size_t k = 0; k < knobs; k++) {
        size_t top = k;
        for (size_t r = k; r < knobs; r++) if (std::abs(a[r][k]) > std::abs(a[top][k])) top = r;
        std::swap(a[k], a[top]);
        if (a[k][k] == 0) continue;
        for (size_t r = 0; r < knobs; r++) if (r != k) { const double f = a[r][k] / a[k][k]; for (size_t c = k; c <= knobs; c++) a[r][c] -= f * a[k][c]; }
    }
    for (size_t k = 0; k < knobs; k++) if (a[k][k] != 0) { const double slope = a[k][knobs] / a[k][k]; share[k] = slope * slope * spread[k] / all; }
    return share;
}
