// measure.hpp: what .meas cards ask of a circuit, in the words of ngspice and LTspice: a peak, an average, when something crosses a level, what a part loses.
//
//   Measures m(circuit, whole);              reads the cards
//   m.at_rest(x); m.over_time(piece); m.over_hertz(answers, [&](double hertz) {...});
//   m.worked_out()                           a value for each, in their order, or why there is none
//
// Each step in time is a smooth piece through its six points, so a peak between two of them counts, and a crossing lies where the curve crosses. Over frequency a peak is looked for by solving again round it.
#pragma once
#include "whole.hpp"
#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

// One thing over time, piece by piece
class Track {
public:
    struct Piece { double t, h; int points; std::array<double, 6> v; };
    std::vector<Piece> piece;
    static double in(const Piece& p, double s) {  // s: from 0 to 1 within it
        if (p.points == 2) return p.v[0] + (p.v[1] - p.v[0]) * s;
        static const std::array<double, 6> weight = [] { std::array<double, 6> w; for (int i = 0; i < 6; i++) { w[size_t(i)] = 1; for (int j = 0; j < 6; j++) if (j != i) w[size_t(i)] /= Whole::kAt[i] - Whole::kAt[j]; } return w; }();
        double up = 0, down = 0;
        for (int i = 0; i < 6; i++) { const double d = s - Whole::kAt[i]; if (std::abs(d) < 1e-14) return p.v[size_t(i)]; const double w = weight[size_t(i)] / d; up += w * p.v[size_t(i)]; down += w; }
        return up / down;
    }
    // How far the curve can be from the truth within the piece. Its two ends are sure
    static double unsure(const Piece& p, double s) { return p.points == 2 || s < 1e-9 || s > 1 - 1e-9 ? 0 : Whole::bent(p.v); }
    double unsure_at(double t) const {
        if (piece.empty()) return 0;
        size_t k = size_t(std::upper_bound(piece.begin(), piece.end(), t, [](double v, const Piece& p) { return v < p.t; }) - piece.begin());
        if (k > 0) k--;
        return piece[k].h > 0 ? unsure(piece[k], std::clamp((t - piece[k].t) / piece[k].h, 0., 1.)) : 0;
    }
    double speed(double t) const { const double e = end(), d = 1e-7 * e, a = std::max(0., t - d), b = std::min(e, t + d); return (at(b) - at(a)) / (b - a); }
    double at(double t) const {
        size_t k = size_t(std::upper_bound(piece.begin(), piece.end(), t, [](double v, const Piece& p) { return v < p.t; }) - piece.begin());
        if (k > 0) k--;
        return in(piece[k], piece[k].h > 0 ? std::clamp((t - piece[k].t) / piece[k].h, 0., 1.) : 1);
    }
    template <class F> void each(double from, double to, const F& f) const {
        auto p = std::upper_bound(piece.begin(), piece.end(), from, [](double v, const Piece& q) { return v < q.t; });
        if (p != piece.begin()) --p;
        for (; p != piece.end() && p->t < to; ++p) if (p->t + p->h > from && p->h > 0) f(*p, std::max(0., (from - p->t) / p->h), std::min(1., (to - p->t) / p->h));
    }
    template <class F> double all(double from, double to, const F& of) const {  // the integral of of(value)
        static constexpr double x[5] = {0.5, 0.23076534494715845, 0.76923465505284155, 0.04691007703066800, 0.95308992296933200}, w[5] = {0.28444444444444444, 0.23931433524968324, 0.23931433524968324, 0.11846344252809454, 0.11846344252809454};
        double sum = 0;
        each(from, to, [&](const Piece& p, double a, double b) { double s = 0; for (int i = 0; i < 5; i++) s += w[i] * of(in(p, a + (b - a) * x[i])); sum += s * (b - a) * p.h; });
        return sum;
    }
    // What an integral can be off where something jumps within a piece of two points: nobody knows where in it
    double jumps(double from, double to) const { double sum = 0; each(from, to, [&](const Piece& p, double a, double b) { if (p.points == 2) sum += std::abs(p.v[1] - p.v[0]) * (b - a) * p.h / 2; }); return sum; }
    static double all_in(const Piece& p, double a, double b) {
        static constexpr double x[5] = {0.5, 0.23076534494715845, 0.76923465505284155, 0.04691007703066800, 0.95308992296933200}, w[5] = {0.28444444444444444, 0.23931433524968324, 0.23931433524968324, 0.11846344252809454, 0.11846344252809454};
        double s = 0;
        for (int i = 0; i < 5; i++) s += w[i] * in(p, a + (b - a) * x[i]);
        return s * (b - a) * p.h;
    }
    struct Peak { double v, t, more = 0; };  // more: so much higher it could be somewhere, as far as the curves say
    Peak highest(double from, double to, double way) const {  // way -1: lowest
        Peak best{-INFINITY, from};
        double could = -INFINITY;
        const auto try_ = [&](const Piece& p, double s) { const double v = way * in(p, s); if (v > best.v) best = {v, p.t + s * p.h}; return v; };
        each(from, to, [&](const Piece& p, double a, double b) {
            constexpr int kLook = 12;
            double v[kLook + 1], top = -INFINITY;
            for (int i = 0; i <= kLook; i++) top = std::max(top, v[i] = try_(p, a + (b - a) * i / kLook));
            if (p.points > 2) could = std::max(could, top + Whole::bent(p.v));
            for (int i = 1; i < kLook; i++) if (v[i] >= v[i - 1] && v[i] > v[i + 1] && v[i] > best.v - 0.01 * std::abs(best.v)) { double l = a + (b - a) * (i - 1) / kLook, r = a + (b - a) * (i + 1) / kLook; for (int k = 0; k < 40; k++) { const double c = r - 0.6180339887498949 * (r - l), d = l + 0.6180339887498949 * (r - l); (way * in(p, c) > way * in(p, d) ? r : l) = way * in(p, c) > way * in(p, d) ? d : c; } try_(p, (l + r) / 2); }
        });
        best.more = std::max(0., could - best.v);
        best.v *= way;
        return best;
    }
    // When it goes through `level` for the n-th time after `from`: rising (1), falling (-1) or either (0). n = 0: the last time
    double crossing(double level, int way, int count, double from, double to) const {
        double found = NAN;
        int had = 0;
        bool over = false;
        each(from, to, [&](const Piece& p, double a, double b) {
            if (over) return;
            constexpr int kLook = 12;
            double before = in(p, a) - level, s0 = a;
            for (int i = 1; i <= kLook && !over; i++) {
                const double s1 = a + (b - a) * i / kLook, now = in(p, s1) - level;
                if ((before < 0 && now >= 0 && way >= 0) || (before > 0 && now <= 0 && way <= 0)) {
                    double l = s0, r = s1;
                    for (int k = 0; k < 50; k++) { const double m = (l + r) / 2; ((in(p, m) - level < 0) == (before < 0) ? l : r) = m; }
                    found = p.t + (l + r) / 2 * p.h;
                    if (++had == count) over = true;
                }
                if (now != 0) before = now;
                s0 = s1;
            }
        });
        return count == 0 || over ? found : NAN;
    }
    double end() const { return piece.empty() ? 0 : piece.back().t + piece.back().h; }
    // The highest average over any stretch of so many seconds. Its moment: where that stretch begins
    double longest(double from, double to, double lasts, double way, double& when) const {
        std::vector<const Piece*> p;
        std::vector<double> sum;  // the integral up to where each piece begins
        double all = 0;
        for (const Piece& q : piece) if (q.h > 0 && q.t + q.h > from && q.t < to) { p.push_back(&q); sum.push_back(all); all += all_in(q, 0, 1); }
        if (p.empty() || !(to - from >= lasts)) return NAN;
        const auto upto = [&](double m) {
            size_t k = size_t(std::upper_bound(p.begin(), p.end(), m, [](double v, const Piece* q) { return v < q->t; }) - p.begin());
            if (k > 0) k--;
            return sum[k] + all_in(*p[k], 0, std::clamp((m - p[k]->t) / p[k]->h, 0., 1.));
        };
        const auto mean = [&](double b) { return way * (upto(b + lasts) - upto(b)) / lasts; };
        std::vector<double> begins{from, to - lasts};
        for (const Piece* q : p) for (const double b : {q->t, q->t - lasts}) if (b > from && b < to - lasts) begins.push_back(b);
        std::sort(begins.begin(), begins.end());
        size_t k = 0;
        double best = -INFINITY;
        for (size_t i = 0; i < begins.size(); i++) if (const double v = mean(begins[i]); v > best) { best = v; k = i; }
        double l = begins[k > 0 ? k - 1 : 0], r = begins[std::min(k + 1, begins.size() - 1)];  // it lies between these two
        when = begins[k];
        for (int i = 0; i < 50; i++) { const double c = r - 0.6180339887498949 * (r - l), d = l + 0.6180339887498949 * (r - l), vc = mean(c), vd = mean(d); if (vc > best) { best = vc; when = c; } if (vd > best) { best = vd; when = d; } (vc > vd ? r : l) = vc > vd ? d : c; }
        return way * best;
    }
    // From when on it stays within a part `band` of what it ends at; with something that repeats, the average over one period does
    double settles(double from, double to, double span, double band) const {
        if (span > 0) {
            const int n = int((to - from) / span + 1e-6);
            if (n < 3) return NAN;
            std::vector<double> avg;
            double low = INFINITY, high = -INFINITY;
            for (int k = n; k > 0; k--) { const double v = all(to - k * span, to - (k - 1) * span, [](double x) { return x; }) / span; avg.push_back(v); low = std::min(low, v); high = std::max(high, v); }
            const double last = avg.back(), size = std::max(std::abs(highest(from, to, 1).v), std::abs(highest(from, to, -1).v)), by = band * std::max({std::abs(last), 0.1 * (high - low), 0.05 * size});  // (an average of nothing is as good as settled when it is small beside what swings)
            int k = n - 1;
            while (k >= 0 && std::abs(avg[size_t(k)] - last) <= by) k--;
            return k >= n - 3 ? NAN : k < 0 ? from : to - (n - 1 - k) * span;
        }
        const double last = at(to), low = highest(from, to, -1).v, high = highest(from, to, 1).v, by = band * std::max(std::abs(last), 0.1 * (high - low));
        double moment = from;
        for (const double level : {last - by, last + by}) { const double c = crossing(level, 0, 0, from, to); if (!std::isnan(c)) moment = std::max(moment, c); }
        return moment > to - 0.05 * (to - from) ? NAN : moment;
    }
};

class Measures {
public:
    struct Value { std::string name, run; double v; std::string why; double when = NAN, unsure = 0; };  // why: nothing came out of it
    Measures(const Circuit& c, Whole& w) : net(c.net), whole(w) { for (const Measure& m : net.runs.measures) read(m); }
    // The same as a card, from a program: what = avg, max, min, pp, rms, find ... of a sum, between two moments
    void add(const std::string& run, const std::string& name, const std::string& what, const std::string& of, double from, double to, const std::string& where, double lasts = 0) {
        Measure m; m.run = run; m.name = name; m.where = where;
        One o; o.run = run; o.name = name; o.what = what; o.where = where; o.from = from; o.to = to; o.lasts = lasts; o.at = what == "find" ? from : NAN; o.sum = sum(of, run == "ac", m);
        all.push_back(std::move(o));
    }
    double span = 0;                                      // what repeats: for "settles"
    // How large the thing that a value is about gets, in the run that it is from; 0 when that says nothing
    double size_of(const std::string& name) const {
        for (const One& o : all) if (o.name == name) {
            if (o.run != "tran" || o.sum < 0 || o.what.ends_with("_at") || o.what == "settles" || o.what == "integ" || o.what == "deriv") return 0;
            double most = 0;
            for (const Track::Piece& p : sums[size_t(o.sum)].track.piece) for (int i = 0; i < p.points; i++) most = std::max(most, std::abs(p.v[size_t(i)]));
            return most;
        }
        return 0;
    }
    // Every part and pin whose amps these texts ask for, which the equations have to have from the start: I(R1), Ic(Q1)
    static void ask_amps(Circuit& c, const std::vector<std::string>& texts) {
        for (const std::string& text : texts) {
            const std::string t = small_letters(text);
            for (size_t i = 0; i + 2 < t.size(); i++) if (t[i] == 'i' && (i == 0 || !(isalnum((unsigned char)t[i - 1]) || t[i - 1] == '_'))) {
                const size_t k = t[i + 1] == '(' ? i + 1 : strchr("abcdegksmrip", t[i + 1]) && t[i + 2] == '(' ? i + 2 : 0, end = k ? t.find(')', k) : std::string::npos;
                if (!k || end == std::string::npos) continue;
                std::string n = t.substr(k + 1, end - k - 1);
                n.erase(std::remove_if(n.begin(), n.end(), [](char q) { return isspace((unsigned char)q); }), n.end());
                std::replace(n.begin(), n.end(), ':', '.');
                if (!c.net.part(n)) continue;
                if (k == i + 2 && !strchr("mrip", t[i + 1])) n += std::string(":") + t[i + 1];
                if (std::find(c.watched.begin(), c.watched.end(), n) == c.watched.end()) c.watched.push_back(n);
            }
        }
    }
    static bool of_heat(const std::string& sum) { for (size_t i = 0; i + 1 < sum.size(); i++) if (strchr("wWtT", sum[i]) && sum[i + 1] == '(' && (i == 0 || !(isalnum((unsigned char)sum[i - 1]) || strchr("_.", sum[i - 1])))) return true; return false; }  // it has W(...) or T(...) in it
    bool any(const char* run) const { return std::any_of(all.begin(), all.end(), [&](const One& o) { return o.run == run; }); }

    // How a part gets rid of its heat: a few steps, each with so many degrees for a watt and so many seconds, as datasheets give them (Foster), and how warm it is round it
    struct Cools { std::vector<std::pair<double, double>> step; double around = 25; };
    std::map<std::string, Cools> cools;
    void at_rest(const Whole::Values& x, Whole::Values lost = {}) {
        rest = x; shifted = std::move(lost);
        for (size_t i = 0; i < shifted.size(); i++) shifted[i] += x[i];
        const Whole::Values moved = shifted;
        const auto put = [&](const Extra& e, const Whole::Values& at, Whole::Values& to) { const double w = whole.heat(e.part, at, 0); double t = cools_of(e).around; for (const auto& [ohm, tau] : cools_of(e).step) t += ohm * w; to.push_back(e.warm ? t : w); };
        for (const Extra& e : extra) { put(e, x, rest); if (!moved.empty()) put(e, moved, shifted); }
    }
    std::vector<int> looks_at() const {  // the unknowns whose curves over time it measures
        std::set<int> is;
        for (const Sum& s : sums) if (!s.ac) for (const auto& l : s.f.leaves) for (int k : {l.plus, l.minus}) if (k >= 0 && k < whole.unknowns()) is.insert(k);
        for (const Extra& e : extra) for (int k : whole.behind(e.part)) is.insert(k);
        return {is.begin(), is.end()};
    }
    void over_time(const Whole::Piece& p) {
        std::array<Whole::Values, 6> more;  // with the watts behind the volts and amps
        if (!extra.empty()) {
            const auto part = [&](int i) { return p.points == 2 ? double(i) : Whole::kAt[i]; };
            for (int i = 0; i < p.points; i++) more[size_t(i)] = *p.x[size_t(i)];
            for (Extra& e : extra) {
                Track::Piece w{p.t, p.h, p.points, {}};
                for (int i = 0; i < p.points; i++) w.v[size_t(i)] = p.of->heat(e.part, *p.x[size_t(i)], p.t + p.h * part(i));
                // Two points: something tipped over between them. What stood across a switch before that isn't what its new ohms have
                if (p.points == 2 && e.last) w.v[0] = *e.last;
                e.last = w.v[size_t(p.points - 1)];
                if (!e.warm) { for (int i = 0; i < p.points; i++) more[size_t(i)].push_back(w.v[size_t(i)]); continue; }
                const Cools& c = cools_of(e);
                if (e.rise.empty()) for (const auto& [ohm, tau] : c.step) e.rise.push_back(net.runs.time && net.runs.time->as_given ? 0 : ohm * w.v[0]);  // as warm as it is at rest, or cold
                for (int i = 0; i < p.points; i++) {
                    if (i > 0) for (int k = 0; k < 4; k++) {  // a quarter at a time the watts are a straight line, and for that it is exact
                        const double a = part(i - 1) + (part(i) - part(i - 1)) * k / 4, b = part(i - 1) + (part(i) - part(i - 1)) * (k + 1) / 4, pa = Track::in(w, a), pb = Track::in(w, b);
                        for (size_t s = 0; s < c.step.size(); s++) { const double q = (b - a) * p.h / c.step[s].second, gone = -std::expm1(-q); e.rise[s] += (c.step[s].first * pa - e.rise[s]) * gone + c.step[s].first * (pb - pa) * (q > 1e-6 ? 1 - gone / q : q / 2); }
                    }
                    double t = c.around;
                    for (double r : e.rise) t += r;
                    more[size_t(i)].push_back(t);
                }
            }
        }
        for (size_t k = 0; k < sums.size(); k++) if (!sums[k].ac) {
            Track::Piece q{p.t, p.h, p.points, {}};
            for (int i = 0; i < p.points; i++) q.v[size_t(i)] = sums[k].f.at(extra.empty() ? p.x[size_t(i)]->data() : more[size_t(i)].data(), p.t + p.h * (p.points == 2 ? i : Whole::kAt[i]), slope);
            sums[k].track.piece.push_back(q);
            if (++kept > kMost) throw std::runtime_error("at " + printed("%g", p.t) + " s the waveforms take more than 2 GB of memory. Ask for a shorter time, for fewer waveforms, or for the steady state (repeats after ...)");
        }
    }
    void clear() { for (Sum& s : sums) s.track.piece.clear(); }
    // For a picture: everything that was asked for, over time, and what swings over frequency. Of vm(out) or vdb(out) that is V(out) itself
    std::vector<std::pair<std::string, const Track*>> tracks() const { std::vector<std::pair<std::string, const Track*>> all_; for (const Sum& s : sums) if (!s.ac) all_.push_back({s.text, &s.track}); return all_; }
    std::vector<std::string> swinging_ones() const {
        std::vector<std::string> names;
        for (const Sum& s : sums) if (s.ac) {
            std::string t = s.text;
            for (const char* part : {"vdb(", "vm(", "vp(", "vr(", "vi("}) if (small_letters(t).starts_with(part)) t = "V" + t.substr(strlen(part) - 1);
            if (std::none_of(names.begin(), names.end(), [&](const std::string& n) { return small_letters(n) == small_letters(t); })) names.push_back(t);
        }
        return names;
    }
    Whole::C swinging(const std::string& of, double f) { Measure m; m.name = of; return sums[size_t(sum(of, true, m))].f.swinging(swing(f).data()); }
    std::function<const std::vector<Whole::C>&(double hertz)> swing;  // what small signals do at any frequency
    std::vector<double> hertz;                                         // those that were asked for

    std::vector<Value> worked_out() {
        std::vector<Value> out;
        for (const One& o : all) {
            Value v{o.name, o.run, NAN, "", NAN};
            unsure = 0;
            try { v.v = one(o, out, v.when); v.unsure = unsure; } catch (const std::exception& e) { v.why = e.what(); }
            if (v.why.empty() && !std::isfinite(v.v)) v.why = "it never happens";
            out.push_back(v);
        }
        return out;
    }
private:
    struct Sum { Formula f; bool ac; Track track; std::string text; };
    struct When { int sum = -1, other = -1; double level = 0; int way = 0, count = 1; double from = 0, at = NAN; };
    struct One { std::string run, name, what, where; int sum = -1; double from = NAN, to = NAN, at = NAN; When when, targ; std::string param; double lasts = 0; };
    const Netlist& net;
    Whole& whole;
    struct Extra { std::string part; bool warm; std::vector<double> rise; std::optional<double> last{}; };  // warm: its temperature, else its watts
    std::vector<Extra> extra;  // what somebody asks for that is no unknown of the equations. They come behind those
    const Cools& cools_of(const Extra& e) const { static const Cools none; const auto f = cools.find(e.part); return f == cools.end() ? none : f->second; }
    std::vector<Sum> sums;
    size_t kept = 0;                              // pieces of curves, of all sums together
    static constexpr size_t kMost = 2ull * 1024 * 1024 * 1024 / sizeof(Track::Piece);
    std::vector<One> all;
    std::vector<double> slope;
    Whole::Values rest, shifted;  // shifted: as far from there as rounding can bring it
    double unsure = 0;  // of the value that is being worked out: what the curves between the points can be off

    [[noreturn]] static void fail(const Measure& m, const std::string& why) { throw std::runtime_error(m.where + ": .meas " + m.name + ": " + why); }
    Meaning meaning(const std::vector<Value>* had) {
        Meaning m;
        m.value = [had](const std::string& n) -> const Formula* {
            static thread_local std::deque<Formula> kept;
            if (had) for (const Value& v : *had) if (v.name == n) { if (!v.why.empty()) throw std::runtime_error(n + " has no value: " + v.why); kept.emplace_back(); kept.back().node.push_back({Formula::Number, -1, -1, -1, v.v}); return &kept.back(); }
            return nullptr;
        };
        m.volts = [this](const std::string& a, const std::string& b) { const auto at = [&](std::string n) { std::replace(n.begin(), n.end(), ':', '.'); if (n == "0" || n == "gnd") return -1; const auto f = net.node_of.find(n); if (f == net.node_of.end()) { std::vector<std::string> may; for (const auto& q : net.node_of) may.push_back(q.first); const std::string like = spice::nearest(n, may); throw std::runtime_error("there is no node " + n + (like.empty() ? "" : ". Is it " + like + "?")); } return f->second; }; return Formula::Volts{at(a), at(b)}; };
        const auto more = [this](std::string a, bool warm) {
            if (a.size() > 2 && a[1] == ':') a = a.substr(2);
            std::replace(a.begin(), a.end(), ':', '.');
            if (!whole.warms(a)) throw std::runtime_error("the watts of " + a + " aren't there: " + (net.part(a) ? "it turns nothing into heat" : "there is no such part"));
            if (warm && !cools.count(a)) throw std::runtime_error("how " + a + " gets rid of its heat isn't known: part " + a + " warm 0.5 1m 2 20m 40 1 (degrees for each watt, and seconds, for each step)");
            size_t k = 0;
            while (k < extra.size() && !(extra[k].part == a && extra[k].warm == warm)) k++;
            if (k == extra.size()) extra.push_back({a, warm, {}});
            return Formula::Volts{whole.n + int(k), -1};
        };
        m.watts = [more](const std::string& a) { return more(a, false); };
        m.celsius = [more](const std::string& a) { return more(a, true); };
        m.amps = [this](std::string a) { if (const size_t k = a.rfind(':'); k == std::string::npos || k + 2 < a.size()) std::replace(a.begin(), a.end(), ':', '.'); const auto f = whole.amps_at.find(a); if (f == whole.amps_at.end()) throw std::runtime_error("the amps of " + a + " aren't there" + (net.part(a) ? "" : ": there is no such part")); return Formula::Volts{f->second, -1}; };
        return m;
    }
    int sum(const std::string& text, bool ac, const Measure& m) {
        std::string t = text;
        if (small_letters(t).starts_with("par(")) t = t.substr(4, t.size() - 5);
        for (size_t k = 0; k < sums.size(); k++) if (sums[k].text == t && sums[k].ac == ac) return int(k);
        const Meaning q = meaning(nullptr);
        try { sums.push_back({Formulas(q).read(t), ac, {}, t}); } catch (const std::exception& e) { fail(m, e.what()); }
        return int(sums.size()) - 1;
    }
    double number(const std::string& w, const Measure& m) { try { const Meaning q = meaning(nullptr); return Formulas(q).constant(w); } catch (const std::exception& e) { fail(m, e.what()); } }

    // The card once more, this time with brackets kept: max V(a,b)/2 from=1m
    void read(const Measure& m) {
        std::string s = m.line;
        size_t i = 0;
        const auto word = [&] {  // up to the next blank that isn't within brackets or quotes
            while (i < s.size() && isspace((unsigned char)s[i])) i++;
            std::string w;
            int deep = 0;
            char q = 0;
            for (; i < s.size(); i++) { const char c = s[i]; if (q) { if (c == q) q = 0; } else if (c == '\'' || c == '"') q = c; else if (strchr("({", c)) deep++; else if (strchr(")}", c)) deep--; else if (!deep && isspace((unsigned char)c)) break; else if (!deep && c == '=' && !w.empty()) break; w += c; if (!deep && !q && c == '=' ) { i++; break; } }
            return w;
        };
        const auto peek = [&] { const size_t at = i; const std::string w = word(); i = at; return w; };
        const auto equals = [&] { while (i < s.size() && isspace((unsigned char)s[i])) i++; if (i < s.size() && s[i] == '=') { i++; return true; } return false; };
        word();
        One o;
        o.run = m.run.empty() ? net.runs.time ? "tran" : net.runs.hertz ? "ac" : "op" : m.run;
        if (!m.run.empty()) word();
        o.name = small_letters(word()); o.where = m.where;
        const bool ac = o.run == "ac";
        o.what = small_letters(word());
        static const std::set<std::string> plain{"avg", "max", "min", "pp", "rms", "integ", "deriv", "find", "when", "trig", "param", "min_at", "max_at"};
        if (o.what == "integral") o.what = "integ";
        if (o.what == "derivative") o.what = "deriv";
        if (!plain.count(o.what)) fail(m, "it doesn't know " + o.what);
        const auto read_when = [&](When& w, bool equal) {  // v(out)=2.5 rise=1, or v(out) val=2.5 td=.. rise=1
            std::string a = word();
            if (small_letters(a) == "at") { equals(); w.at = number(word(), m); return; }
            w.sum = sum(a, ac, m);
            if (equal) { if (!equals()) fail(m, "WHEN needs a = and a level"); const std::string b = word(); try { const Meaning q = meaning(nullptr); const Formula f = Formulas(q).read(b); if (f.fixed()) w.level = f.number(); else w.other = sum(b, ac, m); } catch (const std::exception& e) { fail(m, e.what()); } }
        };
        const auto options = [&](When* w) {
            while (i < s.size()) {
                const size_t at = i;
                const std::string n = small_letters(word());
                if (n.empty()) break;
                if (w && n == "targ") { i = at; return; }
                if (!equals()) fail(m, "after " + n + " it expects =");
                const std::string v = small_letters(word());
                if (w && (n == "rise" || n == "fall" || n == "cross")) { w->way = n == "rise" ? 1 : n == "fall" ? -1 : 0; w->count = v == "last" ? 0 : int(number(v, m)); }
                else if (w && n == "td") w->from = number(v, m);
                else if (w && n == "val") w->level = number(v, m);
                else if (n == "from") o.from = number(v, m); else if (n == "to") o.to = number(v, m); else if (n == "at") o.at = number(v, m);
                else if (n == "goal" || n == "minval" || n == "weight" || n == "ignore") {}
                else fail(m, "it doesn't know " + n);
            }
        };
        if (o.what == "param") { equals(); while (i < s.size() && isspace((unsigned char)s[i])) i++; o.param = s.substr(i); if (o.run == "op") { o.what = "find"; o.sum = sum(o.param, false, m); } }
        else if (o.what == "when") { read_when(o.when, true); options(&o.when); }
        else if (o.what == "trig") { read_when(o.when, false); options(&o.when); if (small_letters(word()) != "targ") fail(m, "TRIG needs a TARG"); read_when(o.targ, false); options(&o.targ); }
        else {
            o.sum = sum(word(), ac, m);
            if ((o.what == "find" || o.what == "deriv") && small_letters(peek()) == "when") { word(); read_when(o.when, true); options(&o.when); if (o.what == "find") o.what = "find when"; } else options(nullptr);
            if ((o.what == "find" || o.what == "deriv") && o.run != "op" && std::isnan(o.at)) fail(m, o.what + " needs AT= or WHEN");
        }
        all.push_back(std::move(o));
    }

    double swinging(int k, double f) const { const Whole::C z = sums[size_t(k)].f.swinging(swing(f).data()); return z.imag() == 0 ? z.real() : std::abs(z); }
    double moment(const When& w, double from, double to) {
        if (!std::isnan(w.at)) return w.at;
        const double start = std::max(w.from, std::isnan(from) ? 0 : from);
        const Track& a = sums[size_t(w.sum)].track;
        if (w.other < 0) { const double t = a.crossing(w.level, w.way, w.count, start, std::isnan(to) ? INFINITY : to); if (std::isfinite(t)) unsure += a.unsure_at(t) / std::max(std::abs(a.speed(t)), 1e-300); return t; }
        Track d = a;  // two curves that cross
        const Track& b = sums[size_t(w.other)].track;
        for (size_t i = 0; i < d.piece.size(); i++) for (size_t k = 0; k < 6; k++) d.piece[i].v[k] -= b.piece[i].v[k];
        return d.crossing(0, w.way, w.count, start, std::isnan(to) ? INFINITY : to);
    }
    double moment_ac(const When& w) const {  // at which frequency
        if (!std::isnan(w.at)) return w.at;
        const auto at = [&](double f) { return swinging(w.sum, f) - (w.other < 0 ? w.level : swinging(w.other, f)); };
        double before = at(hertz[0]);
        int had = 0;
        double found = NAN;
        for (size_t i = 1; i < hertz.size(); i++) {
            const double now = at(hertz[i]);
            if (hertz[i - 1] >= w.from && ((before < 0 && now >= 0 && w.way >= 0) || (before > 0 && now <= 0 && w.way <= 0))) {
                double l = std::log(hertz[i - 1]), r = std::log(hertz[i]), fl = before, fr = now;
                for (int k = 0; k < 60 && r - l > 1e-13; k++) { double m = k % 3 == 2 ? (l + r) / 2 : l + (r - l) * std::clamp(fl / (fl - fr), 0.02, 0.98); const double fm = at(std::exp(m)); if ((fm < 0) == (fl < 0)) { l = m; fl = fm; } else { r = m; fr = fm; } }
                found = std::exp((l + r) / 2);
                if (++had == w.count) return found;
            }
            if (now != 0) before = now;
        }
        return w.count == 0 ? found : NAN;
    }
    double one(const One& o, const std::vector<Value>& had, double& when) {
        if (o.what == "param") { const Meaning q = meaning(&had); return Formulas(q).constant(o.param); }
        if (o.run == "op") {
            const Formula& f = sums[size_t(o.sum)].f;
            const double v = f.at(rest.data(), 0, slope);
            if (!shifted.empty()) unsure = std::abs(f.at(shifted.data(), 0, slope) - v);
            return v;
        }
        if (o.run == "ac") {
            if (o.what == "find") return swinging(o.sum, o.at);
            if (o.what == "turn") return std::arg(sums[size_t(o.sum)].f.swinging(swing(o.from).data())) * 57.295779513082320877;
            if (o.what == "drops") { When w; w.sum = o.sum; w.level = swinging(o.sum, o.from) * 0.70794578438413791; w.way = -1; return when = moment_ac(w); }  // 3 db
            if (o.what == "when") return when = moment_ac(o.when);
            if (o.what == "find when") { when = moment_ac(o.when); return std::isnan(when) ? NAN : swinging(o.sum, when); }
            if (o.what == "trig") return moment_ac(o.targ) - moment_ac(o.when);
            const double from = std::isnan(o.from) ? hertz.front() : o.from, to = std::isnan(o.to) ? hertz.back() : o.to;
            std::vector<double> f{from};
            for (double h : hertz) if (h > from && h < to) f.push_back(h);
            f.push_back(to);
            const auto peak = [&](double way) {
                std::vector<double> v;
                for (double h : f) v.push_back(way * swinging(o.sum, h));
                const size_t k = size_t(std::max_element(v.begin(), v.end()) - v.begin());
                double best = v[k], at = f[k], l = std::log(f[k > 0 ? k - 1 : 0]), r = std::log(f[std::min(k + 1, f.size() - 1)]);
                for (int i = 0; i < 45 && r - l > 1e-9; i++) { const double c = r - 0.6180339887498949 * (r - l), d = l + 0.6180339887498949 * (r - l), vc = way * swinging(o.sum, std::exp(c)), vd = way * swinging(o.sum, std::exp(d)); if (vc > best) { best = vc; at = std::exp(c); } if (vd > best) { best = vd; at = std::exp(d); } (vc > vd ? r : l) = vc > vd ? d : c; }
                when = at;
                return way * best;
            };
            if (o.what == "max" || o.what == "max_at") { const double v = peak(1); return o.what == "max" ? v : when; }
            if (o.what == "min" || o.what == "min_at") { const double v = peak(-1); return o.what == "min" ? v : when; }
            if (o.what == "pp") { const double a = peak(1); return a - peak(-1); }
            double area = 0, square = 0;
            for (size_t i = 1; i < f.size(); i++) { const double a = swinging(o.sum, f[i - 1]), b = swinging(o.sum, f[i]); area += (a + b) / 2 * (f[i] - f[i - 1]); square += (a * a + a * b + b * b) / 3 * (f[i] - f[i - 1]); }
            if (o.what == "integ") return area;
            if (o.what == "avg") return area / (to - from);
            if (o.what == "rms") return std::sqrt(square / (to - from));
            throw std::runtime_error(o.what + " over frequency isn't here yet");
        }
        if (o.what == "when") return when = moment(o.when, o.from, o.to);
        if (o.what == "trig") { const double a = moment(o.when, NAN, NAN), b = moment(o.targ, NAN, NAN); return b - a; }
        const Track& t = sums[size_t(o.sum)].track;
        if (o.what == "find when") { when = moment(o.when, o.from, o.to); if (std::isnan(when)) return NAN; unsure = unsure * std::abs(t.speed(when)) + t.unsure_at(when); return t.at(when); }
        if (o.what == "find") { if (o.at > t.end() * (1 + 1e-9)) throw std::runtime_error("the run ends before that"); unsure = t.unsure_at(o.at); return t.at(o.at); }
        if (o.what == "deriv") { const double m = std::isnan(o.at) ? when = moment(o.when, o.from, o.to) : o.at, d = 1e-6 * t.end(); return (t.at(m + d) - t.at(m - d)) / (2 * d); }
        const double from = std::isnan(o.from) ? 0 : o.from, to = std::min(std::isnan(o.to) ? INFINITY : o.to, t.end());
        if (!(to > from)) throw std::runtime_error("the run ends before that");
        if (o.what == "max" || o.what == "min" || o.what == "max_at" || o.what == "min_at") { const Track::Peak p = t.highest(from, to, o.what[1] == 'a' ? 1 : -1); when = p.t; if (o.what.ends_with("_at")) return p.t; unsure = p.more; return p.v; }
        if (o.what == "pp") { const Track::Peak a = t.highest(from, to, 1), b = t.highest(from, to, -1); unsure = a.more + b.more; return a.v - b.v; }
        if (o.what == "most" || o.what == "least") return t.longest(from, to, o.lasts, o.what == "most" ? 1 : -1, when);
        if (o.what == "settles") { const double v = t.settles(from, to, span, 0.02); if (std::isnan(v)) throw std::runtime_error("it hasn't settled"); return v; }
        if (o.what == "integ" || o.what == "avg") { const double by = o.what == "avg" ? to - from : 1; unsure = t.jumps(from, to) / by; return t.all(from, to, [](double v) { return v; }) / by; }
        return std::sqrt(t.all(from, to, [](double v) { return v * v; }) / (to - from));
    }
};
