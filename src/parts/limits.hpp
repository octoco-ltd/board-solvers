// limits.hpp: is a number within what is allowed? Volts, ohms, amps and degrees are all just a number against a limit. Knows no solver.
//
//   Limits limits(facts);
//   limits.judge("U3.1", "U3.2", "on", "volts", 3.21, 0.004, {true, 3.2});     what it is, how far off that can be, and what is allowed: above 3.2
//     limit  U3.1 to U3.2  state on  volts 3.21  off by at most 0.0041  allowed above 3.2  room 0.3%  kept
//   return limits.code();        0: all kept. 3: one is broken, or so near that nobody can say
//
// What somebody accepted, and why, is "accepted" as long as it is no worse than it was then.
// The verdict is "kept" or "broken" only where the number can't be so far off that it would be the other one. Else it is "unsure", and that counts as not kept.
#pragma once
#include "facts.hpp"

struct Allowed { bool above = false; double value = 0; };
struct Accepted { std::string from, to, what, why; double value; mutable bool used = false; };  // somebody looked at this one and found it good, as long as it gets no worse than `value`

class Limits {
public:
    static constexpr int kBroken = 3;  // what the program ends with then. 1: it can't answer, 2: it was asked in the wrong way
    Limits(Facts& to, const std::vector<Accepted>& good = {}) : facts(to), accepted(good) {}
    // `more`: what else to say of it
    template <class More> void judge(const std::string& from, const std::string& to, const std::string& state, const char* what, double is, double off, Allowed a, const More& more) {
        const double room = a.above ? is - a.value : a.value - is;  // below 0: too much, or too little
        const Accepted* by = nullptr;
        if (room < off) for (const Accepted& g : accepted) if (g.from == from && g.to == to && g.what == what && (a.above ? is >= g.value : is <= g.value)) { by = &g; g.used = true; }
        const char* const verdict = room >= off ? "kept" : by ? "accepted" : room < -off ? "broken" : "unsure";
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
    void leftovers() { for (const Accepted& g : accepted) if (!g.used) facts.add("note").s("  ", "text", "accept " + g.from + (g.to.empty() ? "" : " " + g.to) + " " + g.what + ": nothing needs that now, or it got worse than what was accepted").say(); }
    int code() const { return not_kept ? kBroken : 0; }

private:
    Facts& facts;
    const std::vector<Accepted> accepted;
    bool not_kept = false;
};
