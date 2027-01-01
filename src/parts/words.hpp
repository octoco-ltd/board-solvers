// words.hpp: a question in the program's own words: what feeds what, through which nets, and what does nothing. Whoever wrote the question sees there what it came to, before the answer is used:
//     means  U1.1 (/SW) to U1.2 (GND): takes 1 A out of /SW and gives it back into GND, in switching
// A run that works and solves another problem than the one that was meant is a common mistake, and nothing in the answer itself shows it.
#pragma once
#include "facts.hpp"
#include "question.hpp"
#include <functional>

struct Meant { std::string from, to, text, odd; };  // odd: why it may not be what was meant, or ""

// 1e-07 farads as 100 nF
inline std::string with_unit(double v, const char* unit) {
    if (v == 0 || !std::isfinite(v)) return printed("%g ", v) + unit;
    const int k = std::clamp(int(std::floor(std::log10(std::abs(v)) / 3 + 1e-9)), -5, 3);
    static constexpr const char* const kBefore[] = {"f", "p", "n", "u", "m", "", "k", "M", "G"};
    return printed("%.6g ", v * std::pow(10., -3 * k)) + kBefore[k + 5] + unit;
}

inline std::vector<Meant> in_words(const Board& b, const Loads& l, bool alternating) {
    const Pins pins(b);
    const auto on = [&](const std::string& pin) {  // its nets: several pins joined with a + can lie on more than one
        std::vector<std::string> all;
        if (pin.empty() || pin[0] == '@') return std::vector<std::string>{"outside of the board"};
        try { for (const Terminal& t : pins.of(pin)) if (const std::string& n = b.nets[size_t(pins.net(t))]; std::find(all.begin(), all.end(), n) == all.end()) all.push_back(n); } catch (const std::exception&) { return std::vector<std::string>{"not on the board"}; }
        return all;
    };
    const auto net = [&](const std::string& pin) { std::string t; for (const std::string& n : on(pin)) t += (t.empty() ? "" : " and ") + n; return t; };
    // "in on and in sleep" for the states that `is` picks; nothing when there is only one state
    const auto states = [&](const std::function<bool(size_t)>& is) {
        std::vector<std::string> in;
        for (size_t s = 0; s < l.states.size(); s++) if (is(s)) in.push_back(l.states[s]);
        if (in.size() == l.states.size()) return std::string();
        std::string t = ", in ";
        for (size_t i = 0; i < in.size(); i++) t += (i == 0 ? "" : i + 1 == in.size() ? " and " : ", ") + in[i];
        return t;
    };
    // Each value once, with its states: "24 V, in on and in sleep; 5 V, in off"
    const auto each = [&](const std::vector<double>& value, const std::function<std::string(double)>& says) {
        std::string t;
        std::vector<double> had;
        for (double v : value) if (std::find(had.begin(), had.end(), v) == had.end()) {
            had.push_back(v);
            t += (t.empty() ? "" : "; ") + says(v) + states([&](size_t s) { return value[s] == v; });
        }
        return t;
    };
    constexpr double kMany = 100;  // amps through one pin: more is rare on a board, and mA written as A are not
    constexpr double kLarge = 0.5;  // farads: only a supercapacitor has that, and it does nothing at the frequencies of a board
    std::vector<Meant> all;
    std::set<std::pair<std::string, std::string>> loads;
    for (const Part& p : l.parts) {
        const std::string a = net(p.from), c = net(p.to);
        Meant m{p.from, p.to, "", a == c && a != "outside of the board" ? "both ends are on " + a : ""};
        switch (p.kind) {
        case Part::amps: {
            m.text = each(p.value, [&](double v) { return v == 0 ? std::string(std::all_of(p.value.begin(), p.value.end(), [](double x) { return x == 0; }) ? "a meter: it takes nothing" : "nothing") : "takes " + with_unit(std::abs(v), "A") + " out of " + (v > 0 ? a : c) + " and gives it back into " + (v > 0 ? c : a); });
            for (double v : p.value) if (std::abs(v) > kMany) m.odd = with_unit(std::abs(v), "A") + " is a lot for a pin: were milliamps meant?";
            if (std::any_of(p.value.begin(), p.value.end(), [](double v) { return v != 0; }) && !loads.insert({p.from, p.to}).second) m.odd = "a line above already takes that between these pins, and both count";
            break;
        }
        case Part::volts: m.text = alternating ? "a supply: for alternating current it joins " + a + " and " + c : each(p.value, [&](double v) { return "a supply: holds " + (v < 0 ? c : a) + " " + with_unit(std::abs(v), "V") + " above " + (v < 0 ? a : c); }); break;
        case Part::drop: m.text = each(p.value, [&](double v) { return "a diode: lets current through from " + a + " to " + c + " only, and takes " + with_unit(v, "V"); }); break;
        case Part::ohms:
            if (p.farads > kLarge) m.odd = with_unit(p.farads, "F") + " is a lot for a board: were microfarads meant?";
            if (p.farads > 0) m.text = "a capacitor of " + with_unit(p.farads, "F") + ", " + with_unit(p.in_a_row, "ohm") + " and " + with_unit(p.henries, "H") + " of its own, between " + a + " and " + c + (alternating ? "" : ": open for direct current");
            else if (p.henries > 0) m.text = "a coil of " + with_unit(p.henries, "H") + " between " + a + " and " + c + ", " + each(p.value, [&](double v) { return std::isfinite(v) ? with_unit(v, "ohm") : std::string("open"); });
            else m.text = "joins " + a + " and " + c + ": " + each(p.value, [&](double v) { return std::isfinite(v) ? with_unit(v, "ohm") : std::string("open"); });
        }
        for (const std::string& pin : {p.from, p.to}) if (on(pin).size() > 1) m.odd = "the + in " + pin + " joins " + net(pin) + " outside of the board";
        all.push_back(std::move(m));
    }
    for (const auto& r : l.rows) {
        Meant m{r.pin, "", each(r.amps, [&](double v) { return v == 0 ? std::string("nothing") : with_unit(std::abs(v), "A") + (v > 0 ? " enters " : " leaves ") + net(r.pin); }), ""};
        for (double v : r.amps) if (std::abs(v) > kMany) m.odd = with_unit(std::abs(v), "A") + " is a lot for a pin: were milliamps meant?";
        all.push_back(std::move(m));
    }
    return all;
}

// Why nobody can vouch for an answer to this question: the board's file has copper of its nets that the program doesn't have. Copper drawn between two nets only counts when the question has both and no line
// says what joins them
inline std::vector<std::string> cant_vouch(const Board& b, const Loads& l) {
    const Pins pins(b);
    std::set<int> asked;
    std::set<std::pair<int, int>> joined;
    const auto net = [&](const std::string& pin) { try { return pin.empty() || pin[0] == '@' ? 0 : pins.net(pins.of(pin)[0]); } catch (const std::exception&) { return 0; } };
    for (const Part& p : l.parts) { const int x = net(p.from), y = net(p.to); asked.insert(x); asked.insert(y); if (p.kind != Part::amps && !(p.farads > 0)) joined.insert(std::minmax(x, y)); }
    for (const auto& r : l.rows) asked.insert(net(r.pin));
    std::vector<std::string> why;
    for (const Board::Doubt& d : b.doubts) {
        if (!std::all_of(d.nets.begin(), d.nets.end(), [&](int n) { return asked.contains(n); })) continue;
        if (d.nets.size() > 1 && joined.contains(std::minmax(d.nets[0], d.nets[1]))) continue;
        why.push_back("can't tell: " + d.why + (d.nets.size() > 1 ? ". Say with a line of the question what joins them, such as ohms 0.001" : "") + ". Or --anyway, if that is as it should be");
    }
    return why;
}

// The same as facts. Those that look odd first, where there is room for a few only
inline void say_meant(Facts& facts, const Board& b, const Loads& l, bool alternating) {
    for (const Meant& m : in_words(b, l, alternating)) {
        auto fact = facts.add("means");
        fact.s("  ", "from", m.from);
        if (!m.to.empty()) fact.s(" to ", "to", m.to);
        fact.s(": ", "text", m.text);
        if (!m.odd.empty()) fact.s(". Odd: ", "odd", m.odd);
        fact.rank(m.odd.empty() ? 0 : 1).say();
    }
    // A state in which nothing is asked of the copper
    for (size_t s = 0; s < l.states.size(); s++) {
        bool any = false;
        for (const Part& p : l.parts) any |= (p.kind == Part::amps && p.value[s] != 0) || (!alternating && p.kind == Part::volts && p.value[s] != 0);
        for (const auto& r : l.rows) any |= r.amps[s] != 0;
        if (!any) facts.add("means").s("  state ", "state", l.states[s]).s(": ", "text", "nothing is driven in it").only("odd", "\"no current\"").rank(1).say();
    }
}
