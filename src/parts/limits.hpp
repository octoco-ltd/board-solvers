// limits.hpp: is a number within what is allowed? Volts, ohms, amps and degrees are all just a number against a limit. Knows no solver.
//
//   Limits limits(facts);
//   limits.judge("U3.1", "U3.2", "on", "volts", 3.21, 0.004, {true, 3.2});     what it is, how far off that can be, and what is allowed: above 3.2
//     limit  U3.1 to U3.2  state on  volts 3.21  off by at most 0.0041  allowed above 3.2  room 0.3%  kept
//   return limits.code();        0: all kept. 3: one is broken, or so near that nobody can say
//
// What somebody accepted, and why, is "accepted" as long as it is no worse than it was then: in the state that they said, and for copper at the place that they said.
// The verdict is "kept" or "broken" only where the number can't be so far off that it would be the other one. Else it is "can't tell", and that counts as not kept.
#pragma once
#include "facts.hpp"
#include <array>
#include <optional>

struct Allowed { bool above = false; double value = 0; };
using Spot = std::optional<std::array<double, 2>>;  // mm
struct Accepted { std::string from, to, what, why; double value; std::string state; Spot at = {}; mutable bool used = false; };  // state "": in all of them.  // somebody looked at this one and found it good, as long as it gets no worse than `value`

class Limits {
public:
    static constexpr int kBroken = 3;  // what the program ends with then. 1: it can't answer, 2: it was asked in the wrong way
    Limits(Facts& to, const std::vector<Accepted>& good = {}) : facts(to), accepted(good) {}
    static constexpr double kSame = 1;  // mm: copper that moved by no more than that is still the same place
    // Who accepted this one, if anybody did
    const Accepted* by(const std::string& from, const std::string& to, const std::string& state, const std::string& what, double is, Allowed a, const Spot& at = {}) const {
        for (const Accepted& g : accepted) if (g.from == from && g.to == to && g.what == what && (g.state.empty() || g.state == state) && (a.above ? is >= g.value : is <= g.value))
            if (at.has_value() == g.at.has_value() && (!at || std::hypot((*at)[0] - (*g.at)[0], (*at)[1] - (*g.at)[1]) <= kSame)) return &g;
        return nullptr;
    }
    // `more`: what else to say of it
    template <class More> void judge(const std::string& from, const std::string& to, const std::string& state, const char* what, double is, double off, Allowed a, const More& more, const Spot& at = {}) {
        const double room = a.above ? is - a.value : a.value - is;  // below 0: too much, or too little
        const Accepted* const by = room < off ? this->by(from, to, state, what, is, a, at) : nullptr;
        if (by) by->used = true;
        const char* const verdict = room >= off ? "kept" : by ? "accepted" : room < -off ? "broken" : "can't tell";
        not_kept |= room < off && !by;
        auto fact = facts.add("limit");
        fact.s("  ", "from", from);
        if (!to.empty()) fact.s(" to ", "to", to);
        fact.s("  state ", "state", state).n(std::string("  ") + what + " ", what, is, "%.5g").off("off", off);
        more(fact);
        fact.n(a.above ? "  allowed above " : "  allowed below ", "allowed", a.value, "%.5g").n("  room ", "room %", 100 * room / std::abs(a.value), "%.3g").text("%").s("  ", "verdict", verdict).rank(by || room >= off ? 0 : 1);
        if (by) fact.s(": ", "because", by->why);
        fact.say();
    }
    void judge(const std::string& from, const std::string& to, const std::string& state, const char* what, double is, double off, Allowed a) { judge(from, to, state, what, is, off, a, [](auto&) {}); }
    // An acceptance that nothing needs any more is one to take out: it would hide the next one
    void leftovers() { for (const Accepted& g : accepted) if (!g.used) facts.add("note").s("  ", "text", "accept " + g.from + (g.to.empty() ? "" : " " + g.to) + " " + g.what + (g.at ? " at " + printed("%g", (*g.at)[0]) + " " + printed("%g", (*g.at)[1]) : "") + (g.state.empty() ? "" : " in " + g.state) + ": nothing needs that now, or it got worse than what was accepted").say(); }
    int code() const { return not_kept ? kBroken : 0; }

private:
    Facts& facts;
    const std::vector<Accepted> accepted;
    bool not_kept = false;
};
