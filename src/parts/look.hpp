// look.hpp: --check: what a program read, what it takes for granted, and what is missing, before it solves anything. A slow surprise costs whoever asks more than a wrong comma.
#pragma once
#include "facts.hpp"
#include "question.hpp"
#include "words.hpp"

// Says it all, and returns whether an answer can be had. `hertz`: is it about alternating current
inline bool look(const Board& b, const Loads& l, bool alternating, Facts& facts) {
    std::set<int> with_copper;
    size_t lines = 0, areas = 0;
    Vec low{1e30, 1e30}, high{-1e30, -1e30};
    for (const Copper& c : b.copper) {
        with_copper.insert(c.net);
        (c.shape.at.size() > 2 && c.shape.r == 0 ? areas : lines)++;
        for (Vec v : c.shape.at) { low = {std::min(low.x, v.x - c.shape.r), std::min(low.y, v.y - c.shape.r)}; high = {std::max(high.x, v.x + c.shape.r), std::max(high.y, v.y + c.shape.r)}; }
    }
    with_copper.erase(0);
    facts.add("read").n("  layers ", "layers", double(b.layers.size())).n("  nets with copper ", "nets", double(with_copper.size())).n("  tracks ", "tracks", double(lines)).n("  areas ", "areas", double(areas))
        .n("  vias ", "vias", double(b.vias.size())).n("  pads ", "pads", double(b.pads.size())).n("  mm ", "wide", std::max(0., high.x - low.x), "%.4g").n(" x ", "high", std::max(0., high.y - low.y), "%.4g").say();
    std::string stack;
    for (size_t i = 0; i < b.layers.size(); i++) stack += (i ? ", " + printed("%.4g", b.gap[i - 1]) + ", " : "") + b.layers[i] + " " + printed("%.4g", b.thick[i]);
    facts.add("stack").s("  ", "from top to bottom", stack).text(" mm").say();
    facts.add("asked").n("  states ", "states", double(l.states.size())).n("  parts between pins ", "parts", double(l.parts.size())).n("  pins with a current ", "pins", double(l.rows.size())).n("  frequencies ", "frequencies", double(l.hertz.size())).say();
    say_meant(facts, b, l, alternating);
    const auto granted = [&](const std::string& what) { facts.add("granted").s("  ", "text", what).say(); };
    if (!(l.plating > 0)) granted("holes have " + printed("%g", b.plating) + " mm of copper on their walls (copper plating)");
    if (std::all_of(l.celsius.begin(), l.celsius.end(), [](double t) { return t == 20; })) granted("all copper is at 20 degrees; at 85 it has 26% more ohms (copper celsius)");
    if (!(l.legs > 0) && std::any_of(b.pads.begin(), b.pads.end(), [](const Pad& p) { return p.plated; })) granted("legs of parts conduct " + printed("%.3g", 100 * b.legs) + "% of what copper does (copper legs)");
    if (!alternating && !l.even) granted("each pad has the metal of its part on it, so its current keeps to the near edge (pads even)");
    if (alternating) for (const Part& p : l.parts) if (p.farads > 0 && (p.henries == 0 || p.in_a_row == 0)) granted(p.from + " to " + p.to + " has no " + (p.henries == 0 ? "coil" : "losses") + " of its own: real capacitors have both");
    for (const std::string& r : b.remarks) facts.add("note").s("  ", "text", r).say();
    // Every pin that isn't there, not only the first
    const Pins pins(b);
    bool all = true;
    std::set<std::string> seen;
    const auto there = [&](const std::string& name) {
        if (name.empty() || name[0] == '@' || !seen.insert(name).second) return;
        try { for (const Terminal& t : pins.of(name)) pins.net(t); } catch (const std::exception& e) { all = false; facts.add("missing").s("  ", "pin", name).s(": ", "why", e.what()).say(); }
    };
    for (const Part& p : l.parts) { there(p.from); there(p.to); }
    for (const auto& r : l.rows) there(r.pin);
    for (const Loads::Limit& q : l.limits) if (q.from != "copper") { there(q.from); there(q.to); }
    return all;
}
// How many rounds a question needs shows only while it is solved, so this is a range, and no more exact than it is: 1, 2, 5, 10, 20 ...
inline void takes_about(Facts& facts, double least, double most) {
    const auto simple = [](double seconds, bool up) {
        const double s = std::max(seconds, 0.1), ten = std::pow(10, std::floor(std::log10(s) + 1e-9)), of = s / ten * (up ? 1 - 1e-9 : 1 + 1e-9);
        return ten * (up ? of <= 1 ? 1 : of <= 2 ? 2 : of <= 5 ? 5 : 10 : of < 2 ? 1 : of < 5 ? 2 : 5);
    };
    facts.add("lasts").n("  from ", "seconds from", simple(least, false)).n(" to ", "seconds to", simple(most, true)).text(" s on 4 cores").say();
}
