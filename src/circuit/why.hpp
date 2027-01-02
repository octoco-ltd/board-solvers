// why.hpp: what to change first. Every resistor, capacitor and coil of the circuit (not those inside a maker's model) and every .param gets the next value that shops have, up and down, and each of those circuits is solved.
#pragma once
#include "many.hpp"
#include "wanted.hpp"

struct Goal {  // a value that was worked out, and where it has to stay
    size_t value;
    bool limited, above;
    double allowed;
    std::string of, what;  // V(out), highest
    double room(double v) const { return above ? v - allowed : allowed - v; }  // below zero: broken
    bool kept(double v) const { return !limited || room(v) >= 0; }
    const char* verdict(double v, double off) const { return std::abs(room(v)) <= off ? "can't tell" : kept(v) ? "kept" : "broken"; }
};

class First {
public:
    struct Change { std::vector<std::string> part; std::vector<double> from, to, v; double gain = 0; std::string breaks; };
    std::vector<Change> best;   // what helps most comes first
    int tried = 0, parts = 0;
    First(const Changed& c, const Circuit& base, const Asked& q, const std::vector<double>& now, const Goal& g, const std::vector<Goal>& all, double off, double certain, const Team& team) {
        std::vector<Change> todo;
        for (const auto& [w, v] : choices(base)) { parts++; for (double to : {up(v), down(v)}) { todo.emplace_back(); todo.back().part = {w}; todo.back().from = {v}; todo.back().to = {to}; } }
        solve(c, q, todo, now.size(), team, certain);
        const auto judge = [&](std::vector<Change>& some) {
            for (Change& d : some) {
                const double v = d.v[g.value];
                d.gain = !std::isfinite(v) ? -1 : g.limited ? g.room(v) - g.room(now[g.value]) : std::abs(v - now[g.value]);
                for (const Goal& o : all) if (o.value != g.value && o.kept(now[o.value]) && !(std::isfinite(d.v[o.value]) && o.kept(d.v[o.value])) && d.breaks.find(o.of) == std::string::npos) d.breaks += (d.breaks.empty() ? "" : ", ") + o.of;
            }
            std::erase_if(some, [&](const Change& d) { return !(d.gain > std::max(off, 1e-4 * std::abs(now[g.value]))); });  // less than that, and nobody can tell it from nothing
            std::stable_sort(some.begin(), some.end(), [](const Change& a, const Change& b) { return a.breaks.empty() != b.breaks.empty() ? a.breaks.empty() : a.gain > b.gain; });  // what breaks something else comes last
        };
        judge(todo);
        best = todo;
        // When no single one is enough: the two best parts together
        if (g.limited && !g.kept(now[g.value]) && !best.empty() && std::none_of(best.begin(), best.end(), [&](const Change& d) { return g.kept(d.v[g.value]); })) {
            const auto other = std::find_if(best.begin(), best.end(), [&](const Change& d) { return d.part != best[0].part; });
            if (other != best.end()) {
                std::vector<Change> two(1);
                for (const Change* d : {&best[0], &*other}) { two[0].part.push_back(d->part[0]); two[0].from.push_back(d->from[0]); two[0].to.push_back(d->to[0]); }
                solve(c, q, two, now.size(), team, certain);
                judge(two);
                best.insert(best.begin(), two.begin(), two.end());
            }
        }
    }
private:
    static std::vector<std::pair<std::string, double>> choices(const Circuit& c) {
        std::vector<std::pair<std::string, double>> all;
        for (const Part& p : c.net.parts) if (strchr("rcl", p.kind) && p.sum.node.empty() && p.name.find('.') == std::string::npos && p.value > 0) all.push_back({p.name, p.value});
        for (const auto& [w, v] : c.net.params) if (v != 0) all.push_back({w, v});
        return all;
    }
    // The next of the twelve values in a decade that is at least 15% away
    static double up(double v) { return v < 0 ? -down(-v) : step(v, 1); }
    static double down(double v) { return v < 0 ? -up(-v) : step(v, -1); }
    static double step(double v, int way) {
        static const std::vector<double> e12 = series_of(12);
        const double decade = std::pow(10., std::floor(std::log10(v)));
        double best = way > 0 ? INFINITY : 0;
        for (double d : {decade / 10, decade, decade * 10}) for (double e : e12) { const double to = d * e; if (way > 0 ? to >= 1.15 * v : to <= v / 1.15) best = way > 0 ? std::min(best, to) : std::max(best, to); }
        return std::stod(printed("%.3g", best));  // 8200 and not 8199.999999999999
    }
    void solve(const Changed& c, const Asked& q, std::vector<Change>& todo, size_t values, const Team& team, double certain) {
        tried += int(todo.size());
        team.run(int(todo.size()), [&](int i) {
            Change& d = todo[size_t(i)];
            d.v.assign(values, NAN);
            try {
                std::map<std::string, double> to;
                for (size_t k = 0; k < d.part.size(); k++) to[d.part[k]] = d.to[k];
                const Solved s = Solver(c.with(to), q, true).pass(certain);
                for (size_t k = 0; k < values && k < s.all.size(); k++) if (s.all[k].why.empty()) d.v[k] = s.all[k].v;
            } catch (const std::exception&) {}  // a value with which it can't be solved is no advice
        });
    }
};
