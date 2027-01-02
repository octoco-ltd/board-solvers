// wanted.hpp: the other way round: which values make a circuit do what is wanted, and which of those can be bought.
#pragma once
#include "many.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

// The values of a series in one decade (IEC 60063)
inline std::vector<double> series_of(int n) {
    static const std::vector<double> e24{1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0, 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1};
    std::vector<double> v;
    if (n <= 24) { for (int i = 0; i < 24; i += 24 / n) v.push_back(e24[size_t(i)]); return v; }
    for (int i = 0; i < n; i++) { double x = std::round(100 * std::pow(10., double(i) / n)) / 100; if (n == 192 && i == 185) x = 9.2; v.push_back(x); }  // the one that the standard rounds up
    return v;
}
inline std::vector<double> between(int n, double from, double to) {
    std::vector<double> v;
    const auto one = series_of(n);
    for (int d = int(std::floor(std::log10(from))); d <= int(std::ceil(std::log10(to))); d++) for (double x : one) if (const double y = x * std::pow(10., d); y >= from * (1 - 1e-9) && y <= to * (1 + 1e-9)) v.push_back(strtod(printed("%.6g", y).c_str(), nullptr));
    return v;
}

class Wanted {
public:
    struct Found { std::vector<double> value, gives; double off = INFINITY; };  // off: the largest, as a part of what is wanted
    std::vector<std::string> what;
    std::vector<int> series;
    std::vector<double> usual, from, to;
    int tries = 0;

    Wanted(const Changed& c, const Circuit& base, const Asked& q, double certain, const Team& team) : changed(c), q(q), certain(certain), team(team) {
        for (const Asked::By& b : q.by) for (const std::string& w : b.what) {
            const double u = changed.value(base, w, b.where);
            if (!(u > 0)) throw std::runtime_error(b.where + ": " + w + " is " + printed("%g", u) + ", and only a value above 0 can be looked for");
            what.push_back(w); series.push_back(b.series); usual.push_back(u); from.push_back(std::max(b.from, 1e-4 * u)); to.push_back(std::min(b.to, 1e4 * u));
        }
        if (what.empty()) throw std::runtime_error(q.want[0].where + ": which parts may change? by R1 R2 from E96");
        if (q.want.size() > what.size()) throw std::runtime_error(q.want.back().where + ": " + std::to_string(q.want.size()) + " wishes, and only " + std::to_string(what.size()) + " parts that may change");
        for (const auto& w : q.want) if (w.value == 0) throw std::runtime_error(w.where + ": it can't look for 0: ask for a small value");
    }

    // The best with any value, and the best few that can be bought
    Found exact;
    std::vector<Found> bought;
    void look() {
        const size_t k = what.size(), m = q.want.size();
        // Any value: from where the netlist is, and from other places when that leads nowhere
        std::vector<Found> ends;
        Dice dice(7);
        for (int t = 0; t < 24 && (ends.empty() || ends.back().off > 1e-6); t++) {
            std::vector<double> x = usual;
            if (t > 0) for (size_t i = 0; i < k; i++) x[i] = std::clamp(usual[i] * std::pow(10., std::min(0.25 * t, 2.) * (2 * dice.even() - 1)), from[i], to[i]);
            ends.push_back(solve(x, all(k)));
        }
        exact = *std::min_element(ends.begin(), ends.end(), [](const Found& a, const Found& b) { return a.off < b.off; });
        if (std::none_of(series.begin(), series.end(), [](int s) { return s > 0; })) return;
        // What can be bought. As many parts as there are wishes get what the others leave over, so the others go through everything within half a decade of where they are
        std::vector<size_t> free;
        for (size_t i = 0; i + m < k; i++) free.push_back(i);
        std::vector<size_t> rest;
        for (size_t i = free.size(); i < k; i++) rest.push_back(i);
        std::vector<std::vector<double>> starts{exact.value};
        double many = 1;
        std::vector<std::vector<double>> shelf(k);
        for (size_t i : free) { shelf[i] = series[i] ? between(series[i], std::max(from[i], usual[i] / 3.17), std::min(to[i], usual[i] * 3.17)) : std::vector<double>{usual[i]}; many *= double(shelf[i].size()); }
        if (!free.empty()) {
            starts.clear();
            const double step = std::max(1., many / 3000);  // not more than about so many
            for (double n = 0; n < many; n += step) { std::vector<double> x = exact.value; double r = std::floor(n); for (size_t i : free) { const double s = double(shelf[i].size()); x[i] = shelf[i][size_t(std::fmod(r, s))]; r = std::floor(r / s); } starts.push_back(x); }
        }
        std::vector<std::vector<Found>> got(starts.size());
        team.run(int(starts.size()), [&](int n) {
            const Found s = free.empty() ? exact : solve(starts[size_t(n)], rest);
            if (!(s.off < 0.5)) return;
            // Each of the rest to the next lower and the next higher one that there is
            std::vector<std::vector<double>> near(k);
            for (size_t i = 0; i < k; i++) {
                if (!series[i] || std::find(free.begin(), free.end(), i) != free.end()) { near[i] = {s.value[i]}; continue; }
                const auto some = between(series[i], std::max(from[i], s.value[i] / 12), std::min(to[i], s.value[i] * 12));
                const size_t h = size_t(std::lower_bound(some.begin(), some.end(), s.value[i]) - some.begin());
                if (h > 0) near[i].push_back(some[h - 1]);
                if (h < some.size()) near[i].push_back(some[h]);
                if (near[i].empty()) return;
            }
            size_t all_ = 1;
            for (const auto& v : near) all_ *= v.size();
            for (size_t c = 0; c < all_; c++) { std::vector<double> x(k); size_t r = c; for (size_t i = 0; i < k; i++) { x[i] = near[i][r % near[i].size()]; r /= near[i].size(); } got[size_t(n)].push_back(at(x)); }
        });
        for (const auto& g : got) for (const Found& f : g) if (std::isfinite(f.off)) bought.push_back(f);
        // Of two that are as good, the one that is nearest to what the netlist had
        const auto far = [&](const Found& f) { double d = 0; for (size_t i = 0; i < k; i++) d += std::abs(std::log(f.value[i] / usual[i])); return d; };
        std::stable_sort(bought.begin(), bought.end(), [&](const Found& a, const Found& b) { return std::abs(a.off - b.off) > 1e-7 ? a.off < b.off : far(a) < far(b); });
        bought.erase(std::unique(bought.begin(), bought.end(), [](const Found& a, const Found& b) { return a.value == b.value; }), bought.end());
        if (bought.size() > 5) bought.resize(5);
        if (bought.empty()) throw std::runtime_error(q.want[0].where + ": nothing that can be bought comes near");
    }
    std::map<std::string, double> values(const Found& f) const { std::map<std::string, double> v; for (size_t i = 0; i < what.size(); i++) v[what[i]] = f.value[i]; return v; }
    Circuit circuit(const Found& f) const { return changed.with(values(f)); }
private:
    const Changed& changed;
    const Asked& q;
    const double certain;
    const Team& team;
    static std::vector<size_t> all(size_t k) { std::vector<size_t> v(k); for (size_t i = 0; i < k; i++) v[i] = i; return v; }
    Found at(const std::vector<double>& x) const {
        Found f{x, {}, 0};
        try {
            const Solver s(circuit(f), q, true);
            const Solved r = s.pass(certain);
            for (size_t i = 0; i < q.want.size(); i++) { const Solved::One& o = r.of(s.is_measure(q.want[i].of) ? small_letters(q.want[i].of) : "want " + std::to_string(i)); const double v = o.why.empty() ? o.v : NAN; f.gives.push_back(v); f.off = std::isfinite(v) ? std::max(f.off, std::abs(v / q.want[i].value - 1)) : INFINITY; }
        } catch (const std::exception&) { f.gives.assign(q.want.size(), NAN); f.off = INFINITY; }
        return f;
    }
    // Least squares in the logarithms of the values, by the parts `free`: the step that changes them least (Levenberg and Marquardt)
    Found solve(const std::vector<double>& start, const std::vector<size_t>& free) const {
        Found f = at(start);
        const size_t k = free.size(), m = q.want.size();
        double hold = 1e-3;
        const double step = certain < 1e-7 ? 1e-5 : 1e-3;
        for (int round = 0; round < 40 && std::isfinite(f.off) && f.off > 1e-9; round++) {
            std::vector<std::vector<double>> slope(k, std::vector<double>(m));
            std::vector<double> miss(m);
            for (size_t j = 0; j < m; j++) miss[j] = f.gives[j] / q.want[j].value - 1;
            bool bad = false;
            for (size_t i = 0; i < k; i++) { std::vector<double> x = f.value; x[free[i]] *= 1 + step; const Found g = at(x); for (size_t j = 0; j < m; j++) { slope[i][j] = (g.gives[j] - f.gives[j]) / q.want[j].value / std::log1p(step); bad |= !std::isfinite(slope[i][j]); } }
            if (bad) break;
            bool better = false;
            for (int t = 0; t < 12 && !better; t++) {
                std::vector<std::vector<double>> a(k, std::vector<double>(k + 1));
                double most = 0;
                for (size_t i = 0; i < k; i++) { for (size_t l = 0; l < k; l++) for (size_t j = 0; j < m; j++) a[i][l] += slope[i][j] * slope[l][j]; for (size_t j = 0; j < m; j++) a[i][k] -= slope[i][j] * miss[j]; most = std::max(most, a[i][i]); }
                if (!(most > 0)) break;
                for (size_t i = 0; i < k; i++) a[i][i] += hold * most;
                for (size_t c = 0; c < k; c++) { size_t top = c; for (size_t r = c; r < k; r++) if (std::abs(a[r][c]) > std::abs(a[top][c])) top = r; std::swap(a[c], a[top]); for (size_t r = 0; r < k; r++) if (r != c) { const double g = a[r][c] / a[c][c]; for (size_t l = c; l <= k; l++) a[r][l] -= g * a[c][l]; } }
                std::vector<double> x = f.value;
                for (size_t i = 0; i < k; i++) x[free[i]] = std::clamp(x[free[i]] * std::exp(std::clamp(a[i][k] / a[i][i], -1.5, 1.5)), from[free[i]], to[free[i]]);
                const Found g = at(x);
                double was = 0, now = 0;
                for (size_t j = 0; j < m; j++) { was += miss[j] * miss[j]; const double v = g.gives[j] / q.want[j].value - 1; now += std::isfinite(v) ? v * v : INFINITY; }
                if (now < was) { better = true; f = g; hold = std::max(hold / 10, 1e-14); } else hold = std::min(hold * 10, 1e6);
            }
            if (!better) break;
        }
        return f;
    }
};
