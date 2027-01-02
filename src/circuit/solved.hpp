// solved.hpp: everything that is asked of a circuit, each with how far off it can be. It gets worked out twice, the second time ten times tighter, and what differs is how far off the first was. The second is the
// answer, so it is nearer than that. When they differ by more than is allowed, it goes on ten times tighter still.
#pragma once
#include "asked.hpp"
#include "measure.hpp"
#include "noise.hpp"
#include "repeats.hpp"
#include "stable.hpp"
#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct Solved {
    struct One { std::string name, run; double v = NAN, off = NAN, when = NAN, size = 0, unsure = 0; std::string why; };  // size: how large the thing gets that it is about; unsure: what the curve between two points can be off
    std::vector<One> all;
    std::string how;             // it found the circuit at rest
    int steps = 0, rounds = 0;
    double certain = 0;          // of the last pass
    bool enough = true;          // everything is as certain as was asked
    double ms = 0;               // that the last pass took
    bool runs_off = false;       // at rest it is where nothing stays
    struct Top { int node = -1; double v = 0, when = 0; } top;  // the node that gets furthest from ground
    const One& of(const std::string& name) const { for (const One& o : all) if (o.name == name) return o; throw std::runtime_error("nobody worked out " + name); }
    bool has(const std::string& name) const { return std::any_of(all.begin(), all.end(), [&](const One& o) { return o.name == name; }); }
};

// After how long the sources all do the same again, or 0: none moves, or they don't fit together
inline double beat(const Netlist& net) {
    double longest = 0;
    for (const Part& p : net.parts) if ((p.kind == 'v' || p.kind == 'i') && (p.wave.kind == Wave::Pulse || p.wave.kind == Wave::Sine)) if (const double s = p.wave.slowest(); std::isfinite(s)) longest = std::max(longest, s);
    if (longest > 0) for (const Part& p : net.parts) if ((p.kind == 'v' || p.kind == 'i') && (p.wave.kind == Wave::Pulse || p.wave.kind == Wave::Sine)) if (const double s = p.wave.slowest(); std::isfinite(s)) { const double n = longest / s; if (std::abs(n - std::round(n)) > 1e-4) return 0; }
    return longest;
}

class Solver {
public:
    Circuit c;
    Asked q;
    double period = 0;  // what repeats at the end, when the run is long enough to tell
    // (ready: this circuit went through here before, and only values in it changed)
    Solver(Circuit circuit, const Asked& asked, bool ready = false) : c(std::move(circuit)), q(asked) {
        Runs& r = c.net.runs;
        for (const Asked::Takes& t : q.parts) takes(t);
        if (q.losses) for (const Part& p : c.net.parts) { const std::string top = p.name.substr(0, p.name.find('.')); if (p.kind != 'c' && p.kind != 'l' && p.kind != 't' && std::none_of(loses.begin(), loses.end(), [&](const auto& l) { return l.first == top; })) loses.push_back({top, p.shown.substr(0, p.shown.find('.'))}); }
        if (!ready) {
            if (q.rest) r.rest = true;
            if (q.time) { if (r.time) throw std::runtime_error("both the netlist (.tran) and the question say how long: take one of them out"); r.time = q.time; }
            if (q.time || (q.repeats && !r.time)) for (Part& p : c.net.parts) p.wave.fill(0, q.time ? q.time->stop : *q.repeats);
            if (q.hertz) { if (r.hertz) throw std::runtime_error("both the netlist (.ac) and the question have frequencies: take one of them out"); r.hertz = q.hertz; }
            r.noisy.insert(r.noisy.end(), q.noisy.begin(), q.noisy.end());
            if (!r.time && !r.hertz && r.noisy.empty() && !q.stable && q.loops.empty() && q.starts.empty()) r.rest = true;
            std::vector<std::string> texts;
            for (const Measure& m : r.measures) texts.push_back(m.line);
            for (const auto& w : q.watch) texts.push_back(w.of);
            for (const auto& l : q.limits) if (!is_measure(l.of)) texts.push_back(l.of);
            for (const auto& l : q.want) if (!is_measure(l.of)) { texts.push_back(l.of); r.rest = true; }
            Measures::ask_amps(c, texts);
        }
        rest_ = r.rest || std::any_of(r.measures.begin(), r.measures.end(), [](const Measure& m) { return m.run == "op"; });
        if (q.repeats) {
            period = beat(c.net);
            if (!(period > 0)) throw std::runtime_error("nothing in this circuit repeats by itself: there is no pulse or sine, or they don't fit into one period");
            if (r.time && !ready) throw std::runtime_error("both `repeats` and .tran (or time) say how long: take one of them out");
            if (std::any_of(c.net.parts.begin(), c.net.parts.end(), [](const Part& p) { return p.kind == 't'; })) throw std::runtime_error("a circuit with a line can't be taken to the state that repeats: what is on its way in the line isn't in it");
            const double from = std::max(1., std::ceil(*q.repeats / period - 1e-9)) * period;
            for (const Part& p : c.net.parts) if (p.kind == 'v' || p.kind == 'i') for (int k = 0; k < 41; k++) {
                const double t = from + (k + 0.37) / 41 * period, most = 1e-5 * std::abs(p.wave.top());
                if (std::abs(p.wave.at(t + period) - p.wave.at(t)) > most || std::abs(p.wave.at(t + 7 * period) - p.wave.at(t)) > most) throw std::runtime_error(p.where + ": " + p.shown + " doesn't do the same every " + printed("%g", period) + " s from " + printed("%g", from) + " s on, so neither does the circuit. Has it not settled yet? Then `repeats after` a longer time");
            }
            r.time = Runs::Time{0, from + period, from, 0, false};
        } else if (r.time) { period = beat(c.net); if (period * 6 > r.time->stop) period = 0; }
    }
    bool repeats() const { return q.repeats.has_value(); }
    // Over how long a limit counts: 0 is any moment. What a part can take for ever: a period, or where nothing repeats half of the run
    double over(const Asked::Limit& l) const {
        const Runs& r = c.net.runs;
        if (!r.time) return 0;
        if (l.ever) return period > 0 ? period : (r.time->stop - std::max(l.after, r.time->from)) / 2;
        if (!q.repeats || l.lasts < period * (1 - 1e-9)) return l.lasts;
        if (std::abs(l.lasts / period - std::round(l.lasts / period)) > 1e-6 && l.lasts < 1000 * period) throw std::runtime_error(l.where + ": what repeats every " + printed("%g", period) + " s is held against a shorter time than that, or a whole number of periods");
        return period;  // every stretch of so many periods has the average of one
    }
    std::vector<std::pair<std::string, std::string>> loses;  // parts that can turn something into heat: name, and as it was written
    // The state that repeats. Found once
    Repeats& repeating(int threads) const {
        if (!cycle) { team = std::make_unique<Team>(threads); cycle = std::make_unique<Repeats>(c, period, *team); cycle->find(*q.repeats, false); if (!cycle->found()) throw std::runtime_error("no state that repeats every " + printed("%g", period) + " s was found: after one period it is still " + printed("%.2g", 100 * cycle->miss) + "% somewhere else. Give it longer before that (repeats after ...), or look at it over time");
            if (std::any_of(c.net.parts.begin(), c.net.parts.end(), [](const Part& p) { return p.sum.in_time(); }) && !cycle->again()) throw std::runtime_error("a sum of time in it doesn't do the same every " + printed("%g", period) + " s, so the circuit doesn't repeat: look at it over time"); }
        return *cycle;
    }
    // What a part can take, as limits
    void takes(const Asked::Takes& t) {
        const std::string n = small_letters(t.part);
        const Part* p = c.net.part(n);
        const bool sub = !p && std::any_of(c.net.parts.begin(), c.net.parts.end(), [&](const Part& o) { return o.name.starts_with(n + "."); });
        if (!p && !sub) { std::vector<std::string> may; for (const Part& o : c.net.parts) may.push_back(o.shown); throw std::runtime_error(t.where + ": there is no part " + t.part + ". Nearest to that: " + some_of(like(t.part, may, 4))); }
        const std::string name = p ? p->shown : t.part;
        const auto add = [&](const std::string& of, double most, const std::string& what, double lasts = 0, bool rms = false) { Asked::Limit l; l.of = of; l.high = most; l.lasts = lasts; l.where = t.where; l.says = name + " " + what; l.rms = rms; q.limits.push_back(l); };
        const auto volts = [&](size_t a, size_t b) { if (!p || p->at.size() <= std::max(a, b)) throw std::runtime_error(t.where + ": which pins of " + name + "? Ask with limit V(a,b) below 30"); return "V(" + c.net.node_name(p->at[a]) + "," + c.net.node_name(p->at[b]) + ")"; };
        const bool three = p && strchr("qmj", p->kind);
        if (t.volts) { if (p && p->kind == 'd') add(volts(1, 0), *t.volts, "volts"); else add("abs(" + volts(0, three ? 2 : 1) + ")", *t.volts, "volts"); }
        if (t.gate) { if (!three) throw std::runtime_error(t.where + ": " + name + " has no gate"); add("abs(" + volts(1, 2) + ")", *t.gate, "gate volts"); }
        if (t.amps) add("abs(I(" + name + "))", *t.amps, "amps");
        if (t.rms) add("I(" + name + ")", *t.rms, "rms amps", 0, true);
        for (const auto& [w, s] : t.watts) add("W(" + name + ")", w, s > 0 ? "watts for " + printed("%g", s) + " s" : "watts", s), q.limits.back().ever = !(s > 0);
        if (t.celsius) add("T(" + name + ")", *t.celsius, "celsius");
    }
    bool is_measure(const std::string& w) const { const std::string n = small_letters(w); return std::any_of(c.net.runs.measures.begin(), c.net.runs.measures.end(), [&](const Measure& m) { return m.name == n; }); }
    bool rest() const { return rest_; }

    // Once, with steps that are right to this part
    Solved pass(double certain, int patience = 0, const std::function<void(Measures&)>& also = {}) const {
        Whole w(c);
        w.patience = patience;
        Measures m(c, w);
        for (const Asked::Takes& t : q.parts) if (!t.warm.empty()) m.cools[small_letters(t.part)] = {t.warm, t.around};
        ask(m, w);
        const Runs& r = c.net.runs;
        Solved out;
        const auto began = std::chrono::steady_clock::now();
        out.certain = certain;
        const double tight = std::min(1e-7, 1e-3 * certain);
        Whole::Values x;
        std::map<double, std::vector<Whole::C>> had;
        if (q.repeats) { Repeats& s = repeating(1); s.one([&](const Whole::Piece& p) { m.over_time(p); }, certain, m.looks_at()); }
        if (rest_ || r.hertz) {
            x = w.rest(c.net.guesses, tight); out.how = w.how; m.at_rest(x, w.lost_in_rounding(x)); out.runs_off = runs_off(w, x);
            if (const auto& h = r.hertz) {
                m.swing = [&](double f) -> const std::vector<Whole::C>& { auto it = had.find(f); if (it == had.end()) { w.move(false); it = had.emplace(f, w.small(x, f)).first; } return it->second; };
                const double by = h->by == 'd' ? 10 : 2;
                for (int k = 0;; k++) { const double f = h->by == 'l' ? h->from + k * (h->to - h->from) / std::max(1., h->points - 1) : h->from * std::pow(by, k / h->points); if (f > h->to * (1 + 1e-9) || m.hertz.size() > 200000) break; m.hertz.push_back(f); }
                if (m.hertz.back() < h->to * (1 - 1e-9)) m.hertz.push_back(h->to);
                if (h->to > h->from) { const std::vector<double> more = sharp(w, x, h->from, h->to); m.hertz.insert(m.hertz.end(), more.begin(), more.end()); std::sort(m.hertz.begin(), m.hertz.end()); m.hertz.erase(std::unique(m.hertz.begin(), m.hertz.end()), m.hertz.end()); }
            }
        }
        if (r.time && !q.repeats) {
            Whole::Values q0;
            w.move(false);
            Whole::Values y = w.start(r.time->as_given, q0, tight);
            if ((out.how.empty() || w.how == "switched on") && !r.time->as_given) out.how = w.how;
            w.rounds = 0;
            w.move(true);
            w.run(y, q0, {0, r.time->stop, 0, certain, m.looks_at()}, [&](const Whole::Piece& p) { m.over_time(p); const Whole::Values& v = *p.x[size_t(p.points - 1)]; for (int i = 0; i < int(c.net.nodes.size()); i++) if (std::abs(v[size_t(i)]) > std::abs(out.top.v)) out.top = {i, v[size_t(i)], p.t + p.h}; });
            out.steps = w.steps; out.rounds = w.rounds;
            w.move(false);
        }
        for (Measures::Value& v : m.worked_out()) { Solved::One o; o.name = v.name; o.run = v.run; o.v = v.v; o.when = v.when; o.why = v.why; o.size = m.size_of(v.name); o.unsure = v.unsure; out.all.push_back(std::move(o)); }
        if (also) also(m);
        out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        return out;
    }
    std::vector<Repeats::C> pushed(int threads) const { Repeats& r = repeating(threads); return r.turns.empty() ? r.modes() : r.turns; }
    Modes stable() const { Whole w(c); const Whole::Values x = w.rest(c.net.guesses, 1e-9); Modes m = modes_of(w, x); m.off = m.grow == 0 && runs_off(w, x); return m; }
    std::vector<Starts> crystals() const {
        std::vector<Starts> all;
        if (q.starts.empty()) return all;
        Whole w(c);
        const Whole::Values x = w.rest(c.net.guesses, 1e-9);
        for (const Runs::Noisy& s : q.starts) {
            const Part* p = c.net.part(s.source);
            if (!p || p->kind != 'r' || !(p->value > 0) || !p->sum.node.empty()) throw std::runtime_error(s.where + ": there is no resistor " + s.of);
            all.push_back(starts(w, x, p->at[0], p->at[1], p->value, s.from));
            if (all.back().gives == 0) throw std::runtime_error(s.where + ": near " + printed("%g", s.from) + " Hz nothing that is in a row with " + s.of + " resonates");
        }
        return all;
    }
    std::vector<Loop> loops(int threads) const {
        std::vector<Loop> all;
        if (q.loops.empty()) return all;
        Whole w(c);
        const Whole::Values x = q.repeats ? Whole::Values() : w.rest(c.net.guesses, 1e-9);
        for (const Runs::Noisy& l : q.loops) {
            const Part* p = c.net.part(l.source);
            if (!p || p->kind != 'v') throw std::runtime_error(l.where + ": there is no voltage source " + l.of + ". Put one of 0 V into the loop: Vloop a b 0");
            if (p->value != 0) throw std::runtime_error(l.where + ": " + l.of + " holds " + printed("%g", p->value) + " V. The probe of a loop is a source of 0 V in it");
            if (q.repeats) { if (!(l.from < 0.49 / period)) throw std::runtime_error(l.where + ": a converter's loop can be seen up to half of the frequency at which it switches, " + printed("%g", 0.5 / period) + " Hz"); all.push_back(loop_of([&](double hertz) { return repeating(threads).comes_back(hertz, l.source); }, l.from, std::min(l.to, 0.49 / period)));
                for (Loop::Cross& x : all.back().cross) {
                    const Repeats::C one = repeating(threads).comes_back(x.hertz, l.source), two = repeating(threads).comes_back_again(x.hertz, l.source), steep = repeating(threads).comes_back(x.hertz * 1.02, l.source);
                    x.off_degrees = 57.2958 * std::abs(std::arg(two / one)); x.off_hertz = x.hertz * std::abs(std::log(std::abs(two / one))) / std::max(0.1, std::abs(std::log(std::abs(steep / one)) / std::log(1.02)));
                }
            }
            else all.push_back(loop_of([&](double hertz) { return w.comes_back(x, hertz, l.source); }, l.from, l.to));
        }
        return all;
    }
    std::vector<Noise> noise(double certain) const {
        std::vector<Noise> all;
        if (c.net.runs.noisy.empty()) return all;
        Whole w(c);
        const Whole::Values x = w.rest(c.net.guesses, 1e-9);
        for (const Runs::Noisy& n : c.net.runs.noisy) {
            const auto fail = [&](const std::string& why) { throw std::runtime_error(n.where + ": " + why); };
            Meaning m;
            m.value = [](const std::string&) -> const Formula* { return nullptr; };
            m.function = [](const std::string&) -> const Meaning::Function* { return nullptr; };
            m.volts = [&](const std::string& a, const std::string& b) { const auto at = [&](const std::string& t) { if (t == "0" || t == "gnd") return -1; const auto f = c.net.node_of.find(t); if (f == c.net.node_of.end()) fail("there is no node " + t); return f->second; }; return Formula::Volts{at(a), at(b)}; };
            m.amps = [&](const std::string& a) { const auto f = w.amps_at.find(a); if (f == w.amps_at.end()) fail("the amps of " + a + " aren't there: only those of a voltage source or a coil"); return Formula::Volts{f->second, -1}; };
            const Formula f = Formulas(m).read(n.of);
            if (f.leaves.size() != 1 || f.node.size() != 1) fail("noise is asked for at one place: V(out), V(a,b) or I(V1)");
            if (!n.source.empty()) if (const Part* p = c.net.part(n.source); !p || (p->kind != 'v' && p->kind != 'i')) fail("there is no source " + n.source);
            all.push_back(noise_of(w, x, n.from, n.to, f.leaves[0].plus, f.leaves[0].minus, n.source, 0.01 * certain));
        }
        return all;
    }
    // Seconds for one pass: from as much of it as fits in a third of a second
    double takes(double certain) const {
        using Clock = std::chrono::steady_clock;
        const auto began = Clock::now();
        const auto gone = [&] { return std::chrono::duration<double>(Clock::now() - began).count(); };
        if (!c.net.runs.time || q.repeats) { if (!q.repeats) pass(certain); return gone(); }
        Whole w(c);
        Whole::Values q0, y = w.start(c.net.runs.time->as_given, q0, 1e-7);
        const double ready = gone();
        w.move(true); w.deadline = Clock::now() + std::chrono::milliseconds(300);
        try { w.run(y, q0, {0, c.net.runs.time->stop, 0, certain, {}}, [](const Whole::Piece&) {}); } catch (const Whole::Endless&) { return ready + (gone() - ready) * c.net.runs.time->stop / std::max(w.reached, 1e-6 * c.net.runs.time->stop); }
        return gone();
    }
    // Until it is certain enough. `certain`: a part of each value, or of a tenth of the largest that the same thing gets
    Solved sure(double certain, int threads) const {
        double now = 1e-4;
        Solved a, b;
        std::exception_ptr bad;
        const auto both = [&] {
            bad = nullptr;
            if (threads > 1) { std::thread t([&] { try { a = pass(now); } catch (...) { bad = std::current_exception(); } }); try { b = pass(now / 10); } catch (...) { t.join(); throw; } t.join(); if (bad) std::rethrow_exception(bad); }
            else { a = pass(now); b = pass(now / 10); }
        };
        if (q.repeats) repeating(threads);  // before two threads ask for it
        // Where the more exact of the two finds no way through, a coarser pair may: an answer with more that it can be off is better than none
        try { both(); } catch (const std::exception&) { const std::exception_ptr first = std::current_exception(); now = 1e-3; try { both(); } catch (const std::exception&) { std::rethrow_exception(first); } }
        for (;;) {
            bool good = true;
            for (size_t i = 0; i < b.all.size(); i++) {
                Solved::One& o = b.all[i];
                const Solved::One& p = a.all[i];
                const double size = o.size;
                if (!o.why.empty() && !p.why.empty()) { o.off = 0; continue; }
                // Two passes can be wrong in the same way. What was seen over many circuits is up to ten times as much as a single step may be off: so never less than that
                const double least = o.run == "tran" ? 10 * b.certain * std::max(std::abs(o.v), size) : 1e-9 * std::abs(o.v);
                o.off = !o.why.empty() || !p.why.empty() ? INFINITY : std::abs(o.v - p.v) + o.unsure + least + (q.repeats ? 30 * cycle->miss * std::max(std::abs(o.v), size) : 0);
                if (!(o.off <= std::max(certain * std::max(std::abs(o.v), 0.1 * size), 1e-12))) good = false;  // (of nothing, a picovolt is near enough)
            }
            b.enough = good;
            if (good || now < 2e-7) return b;
            // Ten times as exact takes twice the work. Much more than that is a part that switches itself on and off without end, as some makers' op-amps do near zero amps: then what is there is the answer, with what it can be off
            try { Solved next = pass(now / 100, std::max(6 * b.rounds, 100000)); now /= 10; a = std::move(b); b = std::move(next); } catch (...) { return b; }
        }
    }
private:
    bool rest_ = false;
    mutable std::unique_ptr<Team> team;
    mutable std::unique_ptr<Repeats> cycle;
    void ask(Measures& m, const Whole& w) const {
        (void)w;
        const Runs& r = c.net.runs;
        const auto things = [&](const std::string& tag, const std::string& of, double after, const std::string& where) {
            if (rest_) m.add("op", tag + ".rest", "find", of, 0, 0, where);
            if (r.hertz && !Measures::of_heat(of)) {  // (watts and degrees have no small signal)
                // At the lowest frequency, at the highest, where it is largest, and where it is 3 db less than at the lowest
                const double low = r.hertz->from, high = r.hertz->to;
                m.add("ac", tag + ".low hertz", "find", of, low, low, where); m.add("ac", tag + ".high hertz", "find", of, high, high, where);
                m.add("ac", tag + ".low turn", "turn", of, low, low, where); m.add("ac", tag + ".high turn", "turn", of, high, high, where);
                if (high > low) { m.add("ac", tag + ".peak", "max", of, low, high, where); m.add("ac", tag + ".drops", "drops", of, low, high, where); }
            }
            if (r.time) {
                const double stop = r.time->stop, from = std::max(after, r.time->from);
                if (!(from < stop)) throw std::runtime_error(where + ": the run ends at " + printed("%g", stop) + " s, before that");
                m.add("tran", tag + ".high", "max", of, from, stop, where); m.add("tran", tag + ".low", "min", of, from, stop, where); m.add("tran", tag + ".end", "find", of, stop, stop, where);
                if (period > 0) {
                    m.add("tran", tag + ".avg", "avg", of, stop - period, stop, where); m.add("tran", tag + ".pp", "pp", of, stop - period, stop, where); m.add("tran", tag + ".rms", "rms", of, stop - period, stop, where);
                    if (!q.repeats) m.add("tran", tag + ".avg4", "avg", of, stop - 4 * period, stop - 3 * period, where);
                    if (!q.repeats) m.add("tran", tag + ".pp4", "pp", of, stop - 4 * period, stop - 3 * period, where);
                }
                if (!q.repeats) m.add("tran", tag + ".settles", "settles", of, from, stop, where); m.span = period;
            }
        };
        for (size_t k = 0; k < q.watch.size(); k++) things("watch " + std::to_string(k), q.watch[k].of, q.watch[k].after, q.watch[k].where);
        if (q.losses && !r.time) throw std::runtime_error("losses need time 5m, or repeats after 200u");
        if (q.losses) for (const auto& [part, shown] : loses) if (w.warms(part)) { const double from = period > 0 ? r.time->stop - period : 0; m.add("tran", "loses " + part, "avg", "W(" + part + ")", from, r.time->stop, "losses"); }
        for (size_t k = 0; k < q.want.size(); k++) if (!is_measure(q.want[k].of)) m.add("op", "want " + std::to_string(k), "find", q.want[k].of, 0, 0, q.want[k].where);
        for (size_t k = 0; k < q.limits.size(); k++) if (const Asked::Limit& l = q.limits[k]; !is_measure(l.of)) {
            const std::string tag = "limit " + std::to_string(k);
            if (r.time) {
                const double lasts = over(l), from = std::max(l.after, r.time->from);
                const bool whole = period > 0 && (l.rms || l.ever || (q.repeats && lasts == period));  // one period, at the end
                if (!(from < r.time->stop - (whole ? 0 : lasts))) throw std::runtime_error(l.where + ": the run ends at " + printed("%g", r.time->stop) + " s, before that");
                if (l.high) m.add("tran", tag + ".high", l.rms ? "rms" : whole ? "avg" : lasts > 0 ? "most" : "max", l.of, whole ? r.time->stop - period : from, r.time->stop, l.where, lasts);
                if (l.low) m.add("tran", tag + ".low", whole ? "avg" : lasts > 0 ? "least" : "min", l.of, whole ? r.time->stop - period : from, r.time->stop, l.where, lasts);
            } else if (rest_) m.add("op", tag + ".rest", "find", l.of, 0, 0, l.where);
            else throw std::runtime_error(l.where + ": a limit needs rest or time");
        }
    }
};
