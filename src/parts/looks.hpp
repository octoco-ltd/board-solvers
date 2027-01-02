// looks.hpp: what a picture of an answer should show first. From the facts that a solver says, so every number here is one of those. The live page and the stills both read this list: they can't tell two stories.
//
//   Looks looks(board, facts, states, hertz);
//   looks.json()
//     "heads": for each state of the picture a title, a line under it, and how far off the title can be
//     "looks": what matters there, the most urgent first: {"state", "tone", "title", "value", "note", "at", "layer", "to", "show"}. tone: "bad" is over a limit, "unsure" too near to one to tell, "better" a change
//              that helps, "plain" the rest. show: "volts" or "amps". at and layer: where, if it is at one place. to: how far down a via goes
//     "first": the state to begin with
// Alternating current has a state for each of its own at each frequency: number of the state * how many frequencies + number of the frequency.
#pragma once
#include "facts.hpp"
#include "json.hpp"
#include "question.hpp"
#include <optional>

struct Place { Vec at; int layer; int to = -1; };  // to: the layer that a via or a leg goes down to

// Where a pin of the question is: the middle of its pads. None for a point that isn't on the board
inline std::optional<Place> place_of(const Pins& pins, const Board& b, const std::string& name) {
    if (name.empty() || name[0] == '@') return {};
    Vec sum;
    double many = 0;
    int layer = 0;
    try {
        for (const Terminal& t : pins.of(name)) for (int i : t.pads) {
            const Pad& p = b.pads[size_t(i)];
            Vec low{1e30, 1e30}, high{-1e30, -1e30};
            for (const Shape& s : p.shapes) for (Vec v : s.at) { low = {std::min(low.x, v.x), std::min(low.y, v.y)}; high = {std::max(high.x, v.x), std::max(high.y, v.y)}; }
            if (low.x > high.x) continue;
            if (!many) layer = p.plated ? (p.back ? int(b.layers.size()) - 1 : 0) : p.layers.empty() ? 0 : p.layers.front();
            sum = sum + (low + high) * 0.5; many++;
        }
    } catch (const std::exception&) { return {}; }
    if (!many) return {};
    return Place{sum * (1 / many), layer};
}

class Looks {
public:
    Looks(const Board& board, const std::vector<std::string>& facts, std::vector<std::string> names, std::vector<double> frequencies) : b(board), pins(board), states(std::move(names)), hertz(std::move(frequencies)) {
        for (const std::string& f : facts) all.push_back(Json::read(f));
        heads.resize(states.size() * std::max<size_t>(1, hertz.size()));
        if (hertz.empty()) direct(); else alternating();
        for (size_t s = 0; s < heads.size() && first < 0; s++) if (has(int(s), "bad")) first = int(s);
        for (size_t s = 0; s < heads.size() && first < 0; s++) if (has(int(s), "unsure")) first = int(s);
        if (first < 0) first = hertz.empty() ? asked : int(hertz.size()) - 1;
    }
    std::string json() const {
        std::string out = ",\"first\":" + std::to_string(first) + ",\"heads\":[";
        for (size_t i = 0; i < heads.size(); i++) out += std::string(i ? "," : "") + "{\"title\":" + in_quotes(heads[i].title) + ",\"note\":" + in_quotes(heads[i].note) + ",\"sure\":" + in_quotes(heads[i].sure) + "}";
        out += "],\"looks\":[";
        for (size_t i = 0; i < looks.size(); i++) {
            const Look& q = looks[i];
            out += std::string(i ? "," : "") + "{\"state\":" + std::to_string(q.state) + ",\"tone\":" + in_quotes(q.tone) + ",\"title\":" + in_quotes(q.title) + ",\"value\":" + in_quotes(q.value) + ",\"note\":" + in_quotes(q.note) + ",\"show\":\"" + (q.volts ? "volts" : "amps") + "\"";
            if (q.place) out += ",\"at\":[" + printed("%.6g", q.place->at.x) + "," + printed("%.6g", q.place->at.y) + "],\"layer\":" + std::to_string(q.place->layer) + (q.place->to >= 0 ? ",\"to\":" + std::to_string(q.place->to) : "");
            out += "}";
        }
        return out + "]";
    }

private:
    struct Head { std::string title, note, sure; };
    struct Look { int state; std::string tone, title, value, note; bool volts; std::optional<Place> place; };
    const Board& b;
    const Pins pins;
    const std::vector<std::string> states;
    const std::vector<double> hertz;
    std::vector<Json> all;
    std::vector<Head> heads;
    std::vector<Look> looks;
    int first = -1, asked = 0;  // asked: the state that --why is about

    bool has(int state, const char* tone) const { return std::any_of(looks.begin(), looks.end(), [&](const Look& q) { return q.state == state && q.tone == tone; }); }
    std::vector<const Json*> of(const std::string& kind) const { std::vector<const Json*> v; for (const Json& f : all) if (f.str("fact") == kind) v.push_back(&f); return v; }
    std::vector<const Json*> of(const std::string& kind, const std::string& state) const { std::vector<const Json*> v; for (const Json* f : of(kind)) if (f->str("state") == state) v.push_back(f); return v; }
    int number(const std::string& state) const { return int(std::find(states.begin(), states.end(), state) - states.begin()); }
    std::optional<Place> place(const std::string& pin) const { return place_of(pins, b, pin); }
    std::optional<Place> place(const Json& f) const {  // the one that a fact names itself
        const Json* at = f.get("at");
        if (!at || at->all.size() != 2) return {};
        const auto l = std::find(b.layers.begin(), b.layers.end(), f.str("layer"));
        const auto to = std::find(b.layers.begin(), b.layers.end(), f.str("to"));
        return Place{{at->all[0].value, at->all[1].value}, l == b.layers.end() ? 0 : int(l - b.layers.begin()), to == b.layers.end() ? -1 : int(to - b.layers.begin())};
    }
    static std::string pair(const Json& f) { const std::string to = f.str("to"); return f.str("from") + (to.empty() ? "" : " to " + to); }
    // Of which part this pin is, or the first of several joined by +
    static std::string part(const std::string& pins) { const std::string one = pins.substr(0, pins.find('+')); return one.substr(0, one.rfind('.')); }
    // What the facts call a leg and an area are a lead and a zone to who draws boards
    static std::string usual(const std::string& kind) { return kind == "leg" ? "lead" : kind == "area" ? "zone" : kind; }
    static std::string off(const std::string& by) { return "off by at most " + by; }
    std::string named(const std::string& net) const { return net.empty() ? "no net" : net; }
    // What a limit says, in one line. at: the picture's state it belongs to
    void limit(const Json& f, int at) {
        const std::string verdict = f.str("verdict");
        if (verdict != "broken" && verdict != "can't tell") return;
        const char* const what = f.get("volts") ? "volts" : f.get("ohms") ? "ohms" : "A/mm2";
        const auto say = [&](double v) { return *what == 'v' ? told::with(v, "V") : *what == 'o' ? told::with(v, "Ω") : told::plain(v) + " A/mm²"; };
        const double is = f.num(what), allowed = f.num("allowed");
        const bool under = (f.num("room %") < 0) == (is < allowed);
        std::optional<Place> where = place(f);
        if (!where) where = place(f.str("from"));
        looks.push_back({at, verdict == "broken" ? "bad" : "unsure", (*what == 'A' ? "Current density too high here" : *what == 'v' ? f.str("from") + (is < allowed ? ": voltage too low" : ": voltage too high") : f.str("from") + ": impedance too high"), say(is),
            std::string(under ? "allowed: at least " : "allowed: at most ") + say(allowed) + (verdict == "broken" ? "" : "; too close to tell"), *what == 'v', where});
        if (verdict != "broken") looks.back().title = f.str("from") + ": too close to its limit to tell";
    }

    void direct() {
        const std::vector<const Json*> why = of("why");
        if (!why.empty()) {
            const Json& f = *why[0];
            asked = number(f.str("state"));
            Head& h = heads[size_t(asked)];
            if (f.get("copper takes")) h = {f.str("pin") + " gets " + told::with(f.num("volts"), "V"), told::with(std::abs(f.num("copper takes")), "V") + " voltage drop in the copper, supply and return path", ""};
            else h = {told::with(std::abs(f.num("volts")), "V") + " drop on the way to " + f.str("pin"), "from " + f.str("against") + " on " + named(f.str("net")), ""};
            h.sure = off(told::with(f.num("off"), "V"));
            for (const Json* q : of("change")) {
                std::string what = q->str("do");
                const size_t comma = what.find(", ");
                const std::string how = what.substr(0, comma);
                const bool all_over = how == "twice the copper", via = how.starts_with("a second via");
                looks.push_back({asked, "better", all_over ? "Double the copper on " + what.substr(comma + 2) : via ? "A second via here" : "Make this track twice as wide", "−" + told::plain(q->num("% less")) + "%",
                    told::with(std::abs(q->num("leaves")), "V") + " drop remains" + (q->str("net").empty() || all_over ? "" : ", on " + q->str("net")), true, place(*q)});
            }
            size_t many = 0;
            for (const Json* q : of("takes")) if (many++ < 3) {
                const std::string what = q->str("what");
                looks.push_back({asked, "plain", "Drop in this " + usual(what.substr(0, what.find(' '))), told::with(std::abs(q->num("volts")), "V"), told::plain(q->num("%")) + "% of the total, on " + named(q->str("net")), true, place(*q)});
            }
        }
        for (const Json* f : of("limit")) limit(*f, number(f->str("state")));
        for (size_t s = 0; s < states.size(); s++) {
            for (const char* kind : {"track", "via", "leg", "area"}) {
                const Json* most = nullptr;
                for (const Json* f : of(kind, states[s])) if (!most || f->num("A/mm2") > most->num("A/mm2")) most = f;
                if (!most) continue;
                const double amps = most->num("amps"), each = most->num("amps for each mm");
                looks.push_back({int(s), "plain", "Highest current density, " + usual(kind), told::plain(most->num("A/mm2")) + " A/mm²", (std::isfinite(amps) ? told::with(amps, "A") : told::plain(each) + " A/mm") + " on " + named(most->str("net")), false, place(*most)});
            }
            const Json* far = nullptr;
            for (const Json* f : of("pin", states[s])) if (!far || std::abs(f->num("volts")) > std::abs(far->num("volts"))) far = f;
            if (!far) continue;
            const std::string volts = told::with(std::abs(far->num("volts")), "V");
            if (heads[s].title.empty()) {
                heads[s] = {volts + " drop at " + far->str("pin"), "relative to " + far->str("against") + " on " + named(far->str("net")) + ", the largest in this state", ""};
                // The volts of a pin can be off by as large a part of the most in their net as the heat of that net, and these are the most
                for (const Json* f : of("net", states[s])) if (f->str("net") == far->str("net")) heads[s].sure = off(told::plain(f->num("off %")) + "%");
            }
            looks.push_back({int(s), "plain", "Largest drop, at " + far->str("pin"), volts, "relative to " + far->str("against") + " on " + named(far->str("net")), true, place(far->str("pin"))});
        }
        urgent();
    }

    void alternating() {
        const size_t many = hertz.size();
        const auto near = [&](double h) { size_t k = 0; for (size_t i = 1; i < many; i++) if (std::abs(std::log(hertz[i] / h)) < std::abs(std::log(hertz[k] / h))) k = i; return k; };
        for (size_t s = 0; s < states.size(); s++) for (size_t f = 0; f < many; f++) {
            const int at = int(s * many + f);
            const auto here = [&](const char* kind) { std::vector<const Json*> v; for (const Json* q : of(kind, states[s])) if (near(q->num("hertz")) == f) v.push_back(q); return v; };
            Head& h = heads[size_t(at)];
            double driven = 0;
            for (const Json* q : here("seen")) {
                driven += std::abs(q->num("amps"));
                if (!h.title.empty()) continue;
                const bool coil = q->get("henries");
                h = {"Impedance " + told::with(q->num("size"), "Ω"), pair(*q) + " at " + told::with(hertz[f], "Hz") + ", " + (coil ? told::with(q->num("henries"), "H") : told::with(q->num("farads"), "F")) + " and " + told::with(q->num("ohms"), "Ω"), off(told::with(q->num("off size"), "Ω"))};
            }
            for (const Json* q : here("limit")) limit(*q, at);
            for (const Json* q : here("change")) {
                const double two = q->num("percent with two"), none = q->num("percent without");
                const bool via = q->get("via of");
                const std::string what = via ? "via on " + named(q->str("via of")) : part(q->str("part"));
                const auto percent = [](double v) { return (v > 0 ? "+" : "−") + told::plain(std::abs(v)) + "%"; };
                const std::optional<Place> where = via ? Place{{q->num("x"), q->num("y")}, 0} : place(q->str("part"));
                if (two < -1) looks.push_back({at, "better", "A second " + what, percent(two), std::isfinite(none) ? percent(none) + " without the one there is" : "no return path without the one there is", false, where});
                else if (none < -1) looks.push_back({at, "better", "Leave out " + what, percent(none), "at this frequency", false, where});
            }
            std::vector<const Json*> parts = here("part");
            std::stable_sort(parts.begin(), parts.end(), [](const Json* x, const Json* y) { return x->num("amps") > y->num("amps"); });
            for (size_t k = 0; k < parts.size() && k < 4; k++) {
                const Json& q = *parts[k];
                looks.push_back({at, "plain", "Current through " + part(q.str("from")), told::with(q.num("amps"), "A"), driven > 0 ? told::plain(100 * q.num("amps") / driven) + "% of the driven current, " + when(q.num("degrees")) : "", false, place(q.str("from"))});
            }
            for (const Json* q : here("back")) looks.push_back({at, "plain", "Half returns in " + named(q->str("net")) + " within", told::plain(q->num("half within mm")) + " mm", "of the current in " + q->str("of") + "; 90% within " + told::plain(q->num("90% within mm")) + " mm", false, {}});
            for (const Json* q : here("meter")) looks.push_back({at, "plain", "Induced at " + q->str("from"), told::with(q->num("volts"), "V"), "relative to " + q->str("to"), false, place(q->str("from"))});
            if (h.title.empty()) h = {"Current in the copper", "at " + told::with(hertz[f], "Hz"), ""};
        }
        for (const Json* q : of("pair")) for (size_t s = 0; s < states.size(); s++)
            looks.push_back({int(s * many + near(q->num("hertz"))), "plain", q->str("from") + " couples to " + q->str("with"), told::plain(q->num("coupling")), "coupling factor; " + (std::isfinite(q->num("link %")) ? told::plain(q->num("link %")) + "% power transfer at best" : told::with(q->num("henries"), "H")), false, place(q->str("from"))});
        urgent();
    }
    static std::string when(double degrees) { const std::string by = told::plain(std::round(std::abs(degrees))); return by == "0" ? "in phase" : by == "180" ? "opposite phase" : (degrees > 0 ? "leading by " : "lagging by ") + by + "°"; }
    void urgent() {
        const auto rank = [](const Look& q) { return q.tone == "bad" ? 0 : q.tone == "unsure" ? 1 : q.tone == "better" ? 2 : 3; };
        std::stable_sort(looks.begin(), looks.end(), [&](const Look& x, const Look& y) { return x.state != y.state ? x.state < y.state : rank(x) < rank(y); });
    }
};
