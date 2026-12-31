// dc.cpp: direct current in the copper of a KiCad board.
//   dc board.kicad_pcb loads.txt [--most 3 | --most all] [--why J3.1 | --why worst] [--against J3.2] [--state on] [--answer a.json] [--picture p.html] [--memory build/fan.memory] [--certain 0.5] [--cell 0.4] [--threads 6]
//
// --most: how many of the most loaded tracks, vias and areas to name for each net and state: those with the most amps for each mm2.
// --why: what takes the voltage between this pin and the first one of its net, in the state where that is the most, and what to change first: the
// changes that help most, each one made and solved. worst: of the pin that has the most. (--most: how many.)
// --against: another pin than the first one of the net. It can be on another net: then all copper on the way there and back counts, such as from the
// supply to a load and through ground, and each change is judged by the whole circuit.
// --state: the state of the board that --why is about. Without it the one where the copper takes the most.
// --answer: a file for everything below as JSON: {"states": [...], "facts": [{"fact": "pin", "pin": "J1.1", "net": "/BUS", "amps": 2, ...}, ...]}, with places.
// --picture: a page that shows the volts and the current in the copper of every layer, with the same facts. One file, for any browser.
// --memory: a file to keep the answers in. The next run only works out the nets that changed: their copper, holes, pins, currents, or
// the layers of the board. The answer is the same as without it.
// --certain: how far off the heat of a net, and any voltage in it against the largest, may be, in percent. Cells get
// smaller where that needs it. From 0.1 to 20.
// --cell: mm, the size to start with. Without it each net gets one that suits it, from 0.1 to 0.6.
//
// loads.txt says how many amps go into the copper at each pin, in one or more states of the board, or what sits between the pins: then the
// currents are worked out, from the supply through all copper and parts and back. The two can be mixed. More in question.hpp:
//     pin              on      off
//     J1.1             2       2        amps into the copper
//     J1.A4+J1.A9      1.5     0        two pads that share a current by their area
//     J2.1  J2.2       volts   24       a supply
//     F1.1  F1.2       ohms    0.005    a fuse, shunt, coil or switch (ohms open)
//     D1.2  D1.1       drop    0.45     a diode
//     U5.3  U5.2       amps    0.5  0.1 a load; with 0: what a meter between the two would read
//     copper celsius   85      20       how warm the copper is; without this line 20. Its plating, the legs of parts and their pads: see question.hpp
// Every net with a pin in the file is solved. The answer goes to standard output, one line for each fact:
//     given copper 20 degrees, 0.018 mm of it in the holes, legs conduct 25.9% of what copper does, pads metal
//     net   /BUS  state on  heat 0.0123  off by at most 0.4%
//     pin   J1.1  net /BUS  state on  amps 2  volts 0
//     via   12.3 45.6  F.Cu to B.Cu  net /BUS  state on  amps 0.52  off by at most 0.004  A/mm2 25.6
//     track 14.1 45.6  F.Cu  net /BUS  state on  amps 1.48  off by at most 0.001  A/mm2 84.6
//     area  20.1 40.3  B.Cu  net /BUS  state on  amps for each mm 3.1  off by at most 0.1  A/mm2 88.6
//     part  F1.1 to F1.2  state on  amps 2.02  off by at most 0.001  volts 0.0101  off by at most 5e-06  watts 0.0204
//     share J4.1 of J4.1+J4.2  state on  amps 0.52  off by at most 0.003  34%
//     why   J3.1 against J1.1  net /BUS  state on  volts -0.0123  off by at most 2e-05
//     takes 33%  volts -0.0041  track 12.3 45.6 to 14.1 50.2  F.Cu  0.5 wide  14.2 long  amps 3
//     change leaves -0.0102  off by at most 2e-05  17% less: twice as wide, track 12.3 45.6 to 14.1 50.2  F.Cu  0.5 wide  14.2 long  amps 3
//     change leaves -0.0113  off by at most 2e-05  8% less: a second via at 12.95 45.6  size 0.6  drill 0.3, via 12.3 45.6  F.Cu to B.Cu  amps 3
//     change leaves -0.0118  off by at most 2e-05  4% less: twice the copper, B.Cu
// and through a circuit, where volts are what the two pins get and the rest is what the copper takes of that:
//     why   U3.5 against U3.8  state on  volts 4.921  off by at most 0.0002  the copper takes 0.079
//     lost  62%  volts 0.0490  net GND
//     takes 40%  volts 0.0316  net GND  area on B.Cu, 30% of it near 12.5 40.5
//     change leaves 0.0632  off by at most 0.0003  20% less, volts 4.937: net GND  twice the copper, B.Cu
// A track is all the lines and arcs of one width that follow one another from the one end to the other without a branch: all of them get wider.
// A second via has copper to the first one, on every layer where that has any: straight, and as wide as the via's size, or, where that doesn't fit, as it then says
// ("joined by 0.2 mm of copper"). It lies 0.25 mm or more from every hole, and neither it nor that copper reaches a hole or a track, pad or via of another net:
// where no place beside the first one is like that, none is proposed. Whether a wider track has room isn't looked at.
// less: in size. A change can turn the volts round: then what it leaves has the other sign.
// It runs from pad to pad. amps 3 to 5.9: another track joins or leaves on its way, or a piece of it leads nowhere.
// A leg is a pin that goes through the board. An area is all copper of a layer but the free stretches of tracks (see currents.hpp).
// Volts are against the first pin of the net in the file (of the pins that copper joins to it: a note says so if some aren't). It exits 1, with the reason, when it can't give an answer.
#include "dc/circuit.hpp"
#include "dc/currents.hpp"
#include "parts/facts.hpp"
#include "parts/page.hpp"
#include "dc/picture.hpp"
#include "dc/why.hpp"
#include <chrono>
#include <numeric>
#include <optional>
#include <set>

using Clock = std::chrono::steady_clock;
struct Box { Vec low{1e30, 1e30}, high{-1e30, -1e30}; Vec middle() const { return (low + high) * 0.5; } };
static Box box(const Pad& p) {
    Box all;
    for (const Shape& s : p.shapes) for (Vec v : s.at) {
        all.low = {std::min(all.low.x, v.x - s.r), std::min(all.low.y, v.y - s.r)}; all.high = {std::max(all.high.x, v.x + s.r), std::max(all.high.y, v.y + s.r)};
    }
    return all;
}
static void write(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    if (!f.write(text.data(), std::streamsize(text.size())).flush()) throw std::runtime_error("can't write " + path);
}
static double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

int main(int argc, char** argv) try {
    double cell = 0, certain = 0.005;
    int threads = cores();
    std::vector<std::string> files;
    std::string keep, ask, other, answer_to, picture_to, only;
    size_t most = 3;
    bool wrong = false;
    const auto number = [&](const char* w, double from, double to, bool whole = false) {
        char* end;
        const double v = strtod(w, &end);
        if (end == w || *end || !(v >= from && v <= to) || (whole && v != std::floor(v))) wrong = true;
        return wrong ? from : v;
    };
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--cell" && i + 1 < argc) cell = number(argv[++i], 0.01, 5);
        else if (std::string(argv[i]) == "--certain" && i + 1 < argc) certain = number(argv[++i], 0.1, 20) / 100;
        else if (std::string(argv[i]) == "--threads" && i + 1 < argc) threads = int(number(argv[++i], 1, 256, true));
        else if (std::string(argv[i]) == "--most" && i + 1 < argc) most = std::string(argv[++i]) == "all" ? size_t(-1) : size_t(number(argv[i], 0, 1e9, true));
        else if (std::string(argv[i]) == "--why" && i + 1 < argc) ask = argv[++i];
        else if (std::string(argv[i]) == "--against" && i + 1 < argc) other = argv[++i];
        else if (std::string(argv[i]) == "--state" && i + 1 < argc) only = argv[++i];
        else if (std::string(argv[i]) == "--answer" && i + 1 < argc) answer_to = argv[++i];
        else if (std::string(argv[i]) == "--picture" && i + 1 < argc) picture_to = argv[++i];
        else if (std::string(argv[i]) == "--memory" && i + 1 < argc) keep = argv[++i];
        else files.push_back(argv[i]);
    }
    if (wrong || files.size() != 2 || (!other.empty() && (ask.empty() || ask == "worst"))) {
        fputs("dc board.kicad_pcb loads.txt [--most 3] [--why J3.1] [--against J3.2] [--state on] [--answer a.json] [--picture p.html] [--memory build/fan.memory] [--certain 0.5] [--cell 0.4] [--threads 6]\n", stderr);
        return 2;
    }
    const auto t0 = Clock::now();
    Board b = read_kicad(read(files[0]));
    Loads l = read_loads(files[1]);
    if (l.plating > 0) b.plating = l.plating;
    if (l.legs > 0) b.legs = l.legs;
    if (!l.even) b.solder = 0.05;
    if (!only.empty() && std::find(l.states.begin(), l.states.end(), only) == l.states.end()) throw std::runtime_error(files[1] + " has no state " + only);
    const size_t rows = l.parts.size();
    if (!other.empty()) l.parts.push_back({Part::amps, ask, other, std::vector<double>(l.states.size(), 0.0)});  // a meter between the two
    Memory memory = keep.empty() ? Memory() : Memory(keep);
    const auto t1 = Clock::now();
    Work work{b, memory, cell, certain, threads};
    Circuit circuit(b, l);
    const std::vector<Carried> answers = circuit.solve(work);
    const std::vector<Net>& nets = circuit.nets;
    const bool kept = memory.save();
    Facts facts;
    const auto note = [&](const std::string& t) { facts.add("note").s("  ", "text", t).say(); };
    const auto at = [](Vec p) { return "[" + printed("%.6g", p.x) + "," + printed("%.6g", p.y) + "]"; };
    std::string warm;
    const bool alike = std::equal(l.celsius.begin() + 1, l.celsius.end(), l.celsius.begin());
    for (size_t s = 0; s < (alike ? 1 : l.states.size()); s++) warm += (s ? " and " : "") + printed("%g", l.celsius[s]);
    facts.add("given").s(" copper ", "celsius", warm).n(" degrees, ", "plating mm", b.plating).n(" mm of it in the holes, legs conduct ", "legs %", 100 * b.legs, "%.3g").s("% of what copper does, pads ", "pads", l.even ? "even" : "metal").say();
    for (const std::string& r : b.remarks) note(r);
    if (!kept) note("the memory couldn't be written to " + keep + ": the next run works everything out again");
    for (size_t i = 0; i < nets.size(); i++) for (const std::string& a : answers[i].alone)
        note(a + " has pads that no copper joins to the rest of " + b.nets[nets[i].net] + ": the current enters at the others");
    for (size_t i = 0; i < nets.size(); i++) for (int first : std::set<int>(answers[i].first.begin(), answers[i].first.end())) if (first) {
        std::string names;
        for (size_t p = 0; p < nets[i].pins.size(); p++) if (answers[i].first[p] == first) names += (names.empty() ? "" : ", ") + nets[i].pins[p].name;
        note("no copper joins " + names + " to " + nets[i].pins[0].name + " on " + b.nets[nets[i].net] + ": their volts are against " + nets[i].pins[first].name);
    }
    for (size_t i = 0; i < nets.size(); i++) {
        const Net& n = nets[i];
        const Carried& a = answers[i];
        const std::string& net = b.nets[n.net];
        for (size_t s = 0; s < l.states.size(); s++) {
            facts.add("net").s("   ", "net", net).s("  state ", "state", l.states[s]).n("  heat ", "heat", a.states[s].heat, "%.6g").off("off %", 100 * a.off[s]).text("%").say();
            for (size_t p = 0; p < n.pins.size(); p++) {
                const std::vector<int> on = entered(b, n.pins[p]);
                const Pad& pad = b.pads[size_t(on[0])];
                std::string pads;  // [left, top, width, height] of each
                for (int i : on) {
                    const Box q = box(b.pads[size_t(i)]);
                    pads += std::string(pads.empty() ? "" : ",") + "[" + printed("%.6g", q.low.x) + "," + printed("%.6g", q.low.y) + "," + printed("%.6g", q.high.x - q.low.x) + "," + printed("%.6g", q.high.y - q.low.y) + "]";
                }
                facts.add("pin").s("   ", "pin", n.pins[p].name).s("  net ", "net", net).s("  state ", "state", l.states[s]).n("  amps ", "amps", n.amps[s][p]).n("  volts ", "volts", a.states[s].volts[p], "%.6g")
                    .only("against", in_quotes(n.pins[size_t(a.first[p])].name)).only("at", at(box(pad).middle())).only("pads", "[" + pads + "]").only("hole", pad.plated ? "true" : "false").only("layer", in_quotes(b.layers[size_t(pad.layers.empty() ? 0 : pad.layers.front())])).say();
            }
            for (size_t k = 0; k < std::min(most, a.loads[s].size()); k++) {
                const Load& q = a.loads[s][k];
                const bool down = q.what.kind == Thing::via || q.what.kind == Thing::leg, area = q.what.kind == Thing::area;
                if (!(q.amps > 0)) break;
                auto fact = facts.add(std::array{"track", "via", "leg", "pad", "area"}[q.what.kind]);
                fact.text(std::array{" ", "   ", "   ", "   ", "  "}[q.what.kind] + printed("%.2f", q.at.x) + " " + printed("%.2f", q.at.y)).only("at", at(q.at)).s("  ", "layer", b.layers[q.what.layer]);
                if (down) fact.s(" to ", "to", b.layers[q.below]);
                fact.s("  net ", "net", net).s("  state ", "state", l.states[s]).n(area ? "  amps for each mm " : "  amps ", area ? "amps for each mm" : "amps", q.amps, "%.4g").off("off", q.off).n("  A/mm2 ", "A/mm2", q.amps / q.across, "%.3g").say();
            }
        }
    }
    for (size_t k = 0; k < rows; k++) for (size_t s = 0; s < l.states.size(); s++) {
        const Through& t = circuit.through[k][s];
        auto fact = facts.add("part").s("  ", "from", l.parts[k].from).s(" to ", "to", l.parts[k].to).s("  state ", "state", l.states[s]).n("  amps ", "amps", t.amps, "%.6g").off("off amps", t.off_amps);
        if (std::isnan(t.volts)) fact.text("  volts unknown: no part joins the two ends").only("volts", "null");
        else fact.n("  volts ", "volts", t.volts, "%.7g").off("off volts", t.off_volts).n("  watts ", "watts", t.amps * t.volts, "%.4g");
        if (t.blocks) fact.text("  it blocks").only("blocks", "true");
        fact.say();
    }
    for (const Circuit::Joined& j : circuit.joined) for (size_t s = 0; s < l.states.size(); s++) {
        const Through& t = circuit.through[j.part][s];
        double all = 0, most = 0;
        for (const Circuit::Joined& i : circuit.joined) if (i.of == j.of) { all += circuit.through[i.part][s].amps; most = std::max(most, std::abs(circuit.through[i.part][s].amps)); }
        const bool some = std::abs(all) > 1e-6 * most;  // else it goes in at one pad and out at the next, and all of them together carry nothing
        facts.add("share").s(" ", "pin", j.name).s(" of ", "of", j.of).s("  state ", "state", l.states[s]).n("  amps ", "amps", t.amps, "%.6g").off("off", t.off_amps).n("  ", "%", some ? 100 * t.amps / all : NAN, "%.3g").text(some ? "%" : "  together they carry nothing").say();
    }
    if (!ask.empty()) {
        const auto text = [&](const Cause& q) {
            char t[200];
            const std::string& on = b.layers[q.what.layer];
            if (q.what.kind == Thing::track) snprintf(t, sizeof t, "track %.6g %.6g to %.6g %.6g  %s  %g wide  %.4g long  amps %s", q.from.x, q.from.y, q.to.x, q.to.y, on.c_str(), q.width, q.length,
                (q.least < 0.98 * q.amps ? printed("%.3g", q.least) + " to " + printed("%.4g", q.amps) : printed("%.4g", q.amps)).c_str());
            else if (q.what.kind == Thing::via) snprintf(t, sizeof t, "via %.6g %.6g  %s to %s  amps %.4g", q.from.x, q.from.y, b.layers[b.vias[q.what.index].from].c_str(), b.layers[b.vias[q.what.index].to].c_str(), q.amps);
            else if (q.what.kind == Thing::area) snprintf(t, sizeof t, "area on %s, %.0f%% of it near %.6g %.6g", on.c_str(), 100 * q.here / q.volts, q.from.x, q.from.y);
            else snprintf(t, sizeof t, "%s of %s", q.what.kind == Thing::pad ? "pad" : "leg", b.pads[q.what.index].name.c_str());
            return std::string(t);
        };
        const auto change = [&](const Change& q) {
            if (q.how == Change::twice_the_copper) return "twice the copper, " + b.layers[q.cause.what.layer];
            char how[160] = "twice as wide, ", narrow[40] = "";
            if (q.how == Change::second_via) {
                if (q.wide < 2 * q.ring) snprintf(narrow, sizeof narrow, "  joined by %g mm of copper", q.wide);
                snprintf(how, sizeof how, "a second via at %.6g %.6g  size %g  drill %g%s, ", q.at.x, q.at.y, 2 * q.ring, 2 * b.vias[q.cause.what.index].r, narrow);
            }
            return how + text(q.cause);
        };
        const auto place = [&](const Change& q) { return q.how == Change::second_via ? at(q.at) : q.how == Change::twice_the_copper ? std::string("null") : at(q.cause.spot); };
        const int count = int(std::min<size_t>(most, 24));
        bool none = false;
        size_t net = 0, state = 0, pin = 0;
        double worst = -1;
        for (size_t i = 0; i < nets.size(); i++) for (size_t t = 0; t < nets[i].pins.size(); t++) if (ask == "worst" || nets[i].pins[t].name == ask)
            for (size_t s = 0; s < l.states.size(); s++) if (const double v = std::abs(answers[i].states[s].volts[t]); (only.empty() || l.states[s] == only) && v > worst) { worst = v; net = i; state = s; pin = t; }
        if (other.empty()) {
            if (worst < 0) throw std::runtime_error(ask + " isn't in " + files[1]);
            if (!(worst > 0)) throw std::runtime_error("there is no voltage between " + nets[net].pins[pin].name + " and " + nets[net].pins[size_t(answers[net].first[pin])].name);
        }
        if (l.parts.empty() && other.empty()) {
            const Net& n = nets[net];
            const int against = answers[net].first[pin];
            const Changes c = changes(b, {{n.net, n.pins, n.amps[state], between(n.pins.size(), int(pin), against), warmth(l.celsius[state])}}, count, cell, certain, threads);
            facts.add("why").s("   ", "pin", n.pins[pin].name).s(" against ", "against", n.pins[against].name).s("  net ", "net", b.nets[n.net]).s("  state ", "state", l.states[state]).n("  volts ", "volts", c.why.volts, "%.6g").off("off", c.off).say();
            for (size_t k = 0; k < std::min(most, c.why.causes.size()); k++) if (const Cause& q = c.why.causes[k]; q.volts / c.why.volts > 5e-4)
                facts.add("takes").n(" ", "%", 100 * q.volts / c.why.volts, "%.3g").n("%  volts ", "volts", q.volts, "%.4g").s("  ", "what", text(q)).only("net", in_quotes(b.nets[q.net])).only("at", at(q.spot)).only("layer", in_quotes(b.layers[size_t(q.what.layer)])).say();
            for (const Change& q : c.best) facts.add("change").n(" leaves ", "leaves", q.volts, "%.6g").off("off", q.off).n("  ", "% less", 100 * (1 - std::abs(q.volts / c.why.volts)), "%.3g").s("% less: ", "do", change(q)).only("net", in_quotes(b.nets[n.net])).only("at", place(q)).only("layer", in_quotes(b.layers[size_t(q.cause.what.layer)])).say();
            none = c.best.empty();
        } else {
            // Through the circuit: a meter between the two pins, and 1 A from the one to the other
            std::optional<Circuit> more;
            if (other.empty()) {
                l.parts.push_back({Part::amps, nets[net].pins[pin].name, nets[net].pins[size_t(answers[net].first[pin])].name, std::vector<double>(l.states.size(), 0.0)});
                more.emplace(b, l).solve(work);
            }
            const Circuit& metered = more ? *more : circuit;
            const Loads& with = l;
            const size_t meter = rows;
            const auto told = [&](size_t s) { const Through& t = metered.through[meter][s]; if (std::isnan(t.volts)) throw std::runtime_error("nothing joins " + with.parts[meter].from + " to " + with.parts[meter].to); return t; };
            const auto ways = [&](size_t s) { std::string q; for (size_t k = 0; k < with.parts.size(); k++) q += std::to_string(with.parts[k].kind == Part::ohms ? with.parts[k].value[s] : metered.through[k][s].blocks) + " "; return q + std::to_string(l.celsius[s]); };
            std::map<std::string, std::vector<std::vector<double>>> sent;  // states where the current has the same ways share it
            std::vector<Share> shares;
            double lost = 0;
            for (size_t s = 0; s < l.states.size(); s++) if (only.empty() || l.states[s] == only) {
                auto& one = sent[ways(s)];
                if (one.empty()) one = metered.sends(work, meter, s);
                std::vector<Share> these;
                double all = 0;
                for (size_t i = 0; i < metered.nets.size(); i++) if (std::any_of(one[i].begin(), one[i].end(), [](double x) { return std::abs(x) > 1e-6; })) {
                    these.push_back({metered.nets[i].net, metered.nets[i].pins, metered.nets[i].amps[s], one[i], warmth(l.celsius[s])});
                    all += these.back().lost(metered.volts[i][s]) / these.back().warm;  // those volts are warm already
                }
                if (shares.empty() || std::abs(all) > std::abs(lost)) { lost = all; shares = these; state = s; }
            }
            if (lost == 0) throw std::runtime_error("no copper takes any of the voltage between " + with.parts[meter].from + " and " + with.parts[meter].to);
            Changes c = changes(b, shares, count, cell, std::max(certain, 0.02), threads);  // these only say where to look
            const Through now = told(state);
            facts.add("why").s("   ", "pin", with.parts[meter].from).s(" against ", "against", with.parts[meter].to).s("  state ", "state", l.states[state]).n("  volts ", "volts", now.volts, "%.7g").off("off", now.off_volts).n("  the copper takes ", "copper takes", -lost, "%.6g").say();
            std::map<int, double> of;  // all of a net together
            for (const Cause& q : c.why.causes) of[q.net] += q.volts;
            std::vector<std::pair<int, double>> by(of.begin(), of.end());
            std::stable_sort(by.begin(), by.end(), [&](const auto& x, const auto& y) { return x.second / c.why.volts > y.second / c.why.volts; });
            if (by.size() > 1) for (const auto& [n, volts] : by) facts.add("lost").n("  ", "%", 100 * volts / c.why.volts, "%.3g").n("%  volts ", "volts", -volts, "%.4g").s("  net ", "net", b.nets[n]).say();
            for (size_t k = 0; k < std::min(most, c.why.causes.size()); k++) if (const Cause& q = c.why.causes[k]; q.volts / c.why.volts > 5e-4)
                facts.add("takes").n(" ", "%", 100 * q.volts / c.why.volts, "%.3g").n("%  volts ", "volts", -q.volts, "%.4g").s("  net ", "net", b.nets[q.net]).s("  ", "what", text(q)).only("at", at(q.spot)).only("layer", in_quotes(b.layers[size_t(q.what.layer)])).say();
            // The trials left the currents as they were. What is promised comes from the whole circuit with that change
            std::vector<Through> then;
            for (Change& q : c.best) {
                const Board better = changed(b, q);
                Work again{better, memory, cell, certain, threads};
                then.push_back(metered.after(again, q.how == Change::twice_the_copper ? -1 : q.cause.net).through[meter][state]);
                q.volts = lost + then.back().volts - now.volts;
                q.off = then.back().off_volts + now.off_volts;
            }
            std::vector<size_t> turn(c.best.size());
            std::iota(turn.begin(), turn.end(), size_t(0));
            std::sort(turn.begin(), turn.end(), [&](size_t x, size_t y) { return std::abs(c.best[x].volts) < std::abs(c.best[y].volts); });
            none = true;
            for (size_t k : turn) if (const Change& q = c.best[k]; std::abs(q.volts) < (1 - kHelps) * std::abs(lost)) {
                none = false;
                auto fact = facts.add("change").n(" leaves ", "leaves", -q.volts, "%.6g").off("off", q.off).n("  ", "% less", 100 * (1 - std::abs(q.volts / lost)), "%.3g").n("% less, volts ", "volts", then[k].volts, "%.7g");
                if (q.how == Change::twice_the_copper) fact.text(": "); else fact.s(": net ", "net", b.nets[q.cause.net]).text("  ");
                fact.s("", "do", change(q)).only("at", place(q)).only("layer", in_quotes(b.layers[size_t(q.cause.what.layer)])).say();
            }
        }
        if (none && most > 0) note("no single change to a track, a via or a layer makes it less");
    }
    if (!answer_to.empty() || !picture_to.empty()) {
        std::string states, layers, all;
        for (size_t s = 0; s < l.states.size(); s++) states += (s ? "," : "") + in_quotes(l.states[s]);
        for (size_t i = 0; i < b.layers.size(); i++) layers += std::string(i ? "," : "") + "{\"layer\":" + in_quotes(b.layers[i]) + ",\"mm\":" + printed("%.4g", b.thick[i]) + "}";
        for (const std::string& f : facts.all) all += (all.empty() ? "\n" : ",\n") + f;
        const std::string text = "{\"board\":" + in_quotes(files[0].substr(files[0].rfind('/') + 1)) + ",\"question\":" + in_quotes(files[1].substr(files[1].rfind('/') + 1)) + ",\"states\":[" + states + "],\"layers\":[" + layers + "],\"facts\":[" + all + "\n]";
        if (!answer_to.empty()) write(answer_to, text + "}\n");
        if (!picture_to.empty()) {
            std::vector<Drawn> drawn;
            std::vector<std::string> names;
            for (const Net& n : nets) { drawn.push_back({n.net, n.pins, n.amps}); names.push_back(b.nets[n.net]); }
            std::vector<double> warm;
            for (double t : l.celsius) warm.push_back(warmth(t));
            std::string page = kPage;
            const std::string here = "\"put the answer here\"";
            page.replace(page.find(here), here.size(), text + ",\"maps\":" + Picture(b, drawn, warm, cell, certain, threads).json(names) + "}");
            write(picture_to, page);
        }
    }
    fflush(stdout);  // else the next line can land in the middle of an answer
    fprintf(stderr, "read %.1f ms, all %.1f | %d cells", ms(t0, t1), ms(t0, Clock::now()), work.cells);
    fprintf(stderr, work.old ? " | %d of %d nets remembered\n" : "\n", work.old, work.count);
} catch (const std::exception& e) { fprintf(stderr, "can't: %s\n", e.what()); return 1; }
