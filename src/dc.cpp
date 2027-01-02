// dc.cpp: direct current in the copper of a board. What --help says is right below.
#include "dc/circuit.hpp"
#include "dc/currents.hpp"
#include "parts/facts.hpp"
#include "parts/answered.hpp"
#include "parts/look.hpp"
#include "parts/around.hpp"
#include "parts/looks.hpp"
#include "parts/page.hpp"
#include "parts/tool.hpp"
#include "parts/shapes.hpp"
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
static const char* const kOptions = R"help(
dc board.kicad_pcb question.txt [--most 3 | --most all] [--why J3.1 | --why worst] [--against J3.2] [--state on] [--answer a.json] [--picture p.html] [--memory build/fan.memory] [--certain 0.5] [--cell 0.4] [--threads 6]

--most: how many of the most loaded tracks, vias and areas to name for each net and state: those with the most amps for each mm2.
--why: what takes the voltage between this pin and the first one of its net, in the state where that is the most, and what to change first: the
changes that help most, each one made and solved. worst: of the pin that has the most. (--most: how many.)
--against: another pin than the first one of the net. It can be on another net: then all copper on the way there and back counts, such as from the
supply to a load and through ground, and each change is judged by the whole circuit.
--state: the state of the board that --why is about. Without it the one where the copper takes the most.
--answer: a file for everything below as JSON: {"states": [...], "facts": [{"fact": "pin", "pin": "J1.1", "net": "/BUS", "amps": 2, ...}, ...]}, with places.
--picture: an interactive 3D view for the browser, in one file: voltage drop and current density on every layer, the direction of the current, the worst places and the best changes. To get a PNG image of it without a browser: build/show page.html still.png (src/show.cpp).
--memory: a file to keep the answers in. The next run only works out the nets that changed: their copper, holes, pins, currents, or
the layers of the board. The answer is the same as without it.
--certain: how far off the heat of a net, and any voltage in it against the largest, may be, in percent. Cells get
smaller where that needs it. From 0.1 to 20.
--cell: mm, the size to start with. Without it each net gets one that suits it, from 0.1 to 0.6.

--all: every line of the answer. Without it no more than fit on a screen: those that matter most.
--check: what it reads, what it takes for granted, what is missing and between how many seconds the answer will take. Solves nothing.
--anyway: an answer also where nobody can vouch for it. Without it that is "can't tell", and the program ends with 1: copper of a net in the question that the file has and the program can't use (zones that hold nothing, tracks on a layer that isn't there, copper drawn from one net to another).

question.txt says how many amps go into the copper at each pin, in one or more states of the board, or what sits between the pins: then the
currents are worked out, from the supply through all copper and parts and back. The two can be mixed.

It ends with 0, or 1 when it can't give an answer (it says why), 2 when it was called in a wrong way, 3 when something isn't within a limit of the question.
More: --help question (what the question file can hold), --help answer (what each line means).
)help";
static const char* const kAnswer = R"help(
Every net with a pin in the file is solved. The answer goes to standard output, one line for each fact:
by    dc  source df3f6185399af24b  board 41cc5e4017d9734e  question 2794395404e42608  passed the exam
means  J3.1 to J3.2: takes 3 A out of /BUS and gives it back into /FAN-
given copper 20 degrees, 0.018 mm of it in the holes, legs conduct 25.9% of what copper does, pads metal
net   /BUS  state on  heat 0.0123  off by at most 0.4%
pin   J1.1  net /BUS  state on  amps 2  volts 0
via   12.3 45.6  F.Cu to B.Cu  net /BUS  state on  amps 0.52  off by at most 0.004  A/mm2 25.6
track 14.1 45.6  F.Cu  net /BUS  state on  amps 1.48  off by at most 0.001  A/mm2 84.6
area  20.1 40.3  B.Cu  net /BUS  state on  amps for each mm 3.1  off by at most 0.1  A/mm2 88.6
part  F1.1 to F1.2  state on  amps 2.02  off by at most 0.001  volts 0.0101  off by at most 5e-06  watts 0.0204
share J4.1 of J4.1+J4.2  state on  amps 0.52  off by at most 0.003  34%
why   J3.1 against J1.1  net /BUS  state on  volts -0.0123  off by at most 2e-05
takes 33%  volts -0.0041  track 12.3 45.6 to 14.1 50.2  F.Cu  0.5 wide  14.2 long  amps 3
change leaves -0.0102  off by at most 2e-05  17% less: twice as wide, track 12.3 45.6 to 14.1 50.2  F.Cu  0.5 wide  14.2 long  amps 3
change leaves -0.0113  off by at most 2e-05  8% less: a second via at 12.95 45.6  size 0.6  drill 0.3, via 12.3 45.6  F.Cu to B.Cu  amps 3
change leaves -0.0118  off by at most 2e-05  4% less: twice the copper, B.Cu
and through a circuit, where volts are what the two pins get and the rest is what the copper takes of that:
why   U3.5 against U3.8  state on  volts 4.921  off by at most 0.0002  the copper takes 0.079
lost  62%  volts 0.0490  net GND
takes 40%  volts 0.0316  net GND  area on B.Cu, 30% of it near 12.5 40.5
change leaves 0.0632  off by at most 0.0003  20% less, volts 4.937: net GND  twice the copper, B.Cu
A track is all the lines and arcs of one width that follow one another from the one end to the other without a branch: all of them get wider.
A second via has copper to the first one, on every layer where that has any: straight, and as wide as the via's size, or, where that doesn't fit, as it then says
("joined by 0.2 mm of copper"). It lies 0.25 mm or more from every hole, and neither it nor that copper reaches a hole or a track, pad or via of another net:
where no place beside the first one is like that, none is proposed. Whether a wider track has room isn't looked at.
less: in size. A change can turn the volts round: then what it leaves has the other sign.
It runs from pad to pad. amps 3 to 5.9: another track joins or leaves on its way, or a piece of it leads nowhere.
A leg is a pin that goes through the board. An area is all copper of a layer but the free stretches of tracks (see currents.hpp).
Volts are against the first pin of the net in the file (of the pins that copper joins to it: a note says so if some aren't). It exits 1, with the reason, when it can't give an answer.
limit U3.5 to U3.8  state on  volts 3.21  off by at most 0.004  allowed above 3.2  room 0.312%  kept
kept, broken, or can't tell: nearer to the limit than it can be off.
by: a fingerprint of the program's source, of the board and of the question: two answers with the same three are the same. "changed since it passed the exam": somebody changed this solver, so check it with exam/run first.
means: your question in the program's words, every line of it with --all or --check. Is that what you meant? "Odd" stands where it may not be.
)help";

static double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

// What makes it long are the edges of the copper, in mm: the cells lie along them
static double edges(const Board& b, const std::vector<Net>& nets) {
    std::set<int> of;
    for (const Net& n : nets) of.insert(n.net);
    double edge = 0;
    for (const Copper& c : b.copper) if (of.contains(c.net)) for (size_t i = 0, j = c.shape.at.size() - 1; i < c.shape.at.size(); j = i++) edge += length(c.shape.at[i] - c.shape.at[j]);
    return edge;
}

// What can't be had and shows before any copper is worked out, each with its reason. --check says all of them and the run stops at the first, so the two can't differ. It adds the meters that the limits in
// volts need, and the one of --against. `found`: all pins are there, so the circuit can be looked at too
static std::vector<std::string> refusals(const Board& b, Loads& l, const std::string& file, const std::string& state, const std::string& ask, const std::string& other, bool found, bool anyway, std::vector<size_t>& metered_by) {
    std::vector<std::string> why;
    if (!anyway) why = cant_vouch(b, l);
    if (!state.empty() && std::find(l.states.begin(), l.states.end(), state) == l.states.end()) why.push_back(file + " has no state " + state + ", only " + some_of(l.states));
    if (!other.empty()) l.parts.push_back({Part::amps, ask, other, std::vector<double>(l.states.size(), 0.0)});  // a meter between the two
    metered_by.assign(l.limits.size(), 0);  // of each limit in volts: the meter between its pins
    std::vector<size_t> meters;
    for (size_t i = 0; i < l.limits.size(); i++) {
        const Loads::Limit& q = l.limits[i];
        if (q.what == "ohms") why.push_back("limit " + q.from + " " + q.to + " ohms: that is one for alternating current. For direct current: volts 3.2");
        if (q.what != "volts") continue;
        metered_by[i] = l.parts.size();
        meters.push_back(l.parts.size());
        l.parts.push_back({Part::amps, q.from, q.to, std::vector<double>(l.states.size(), 0.0)});
    }
    if (!l.switching.empty()) why.push_back("switching is for alternating current");
    if (found) try {
        const Circuit circuit(b, l);
        if (!ask.empty() && ask != "worst" && other.empty() && std::none_of(circuit.nets.begin(), circuit.nets.end(), [&](const Net& n) { return std::any_of(n.pins.begin(), n.pins.end(), [&](const Terminal& t) { return t.name == ask; }); }))
            why.push_back(ask + " isn't in " + file + ". Nearest to that: " + some_of(like(ask, [&] { std::vector<std::string> all; for (const Net& n : circuit.nets) for (const Terminal& t : n.pins) all.push_back(t.name); return all; }())));
        circuit.closed(meters);
    } catch (const std::exception& e) { why.push_back(e.what()); }
    return why;
}

int main(int argc, char** argv) try {
    if (helped(argc, argv, {{"options", kOptions}, {"question", kQuestion}, {"answer", kAnswer}})) return 0;
    Called to("dc", argc, argv);
    bool every = to.flag("--all");
    const bool check = to.flag("--check"), anyway = to.flag("--anyway");
    const double cell = to.number("--cell", 0, 0.01, 5), certain = to.number("--certain", 0.5, 0.1, 20) / 100;
    const int threads = int(to.number("--threads", cores(), 1, 256, true));
    const std::string ask = to.text("--why", "a pin, or worst"), other = to.text("--against", "a pin"), only = to.text("--state", "a state of the question");
    const std::string answer_to = to.text("--answer", "a file"), picture_to = to.text("--picture", "a file"), keep = to.text("--memory", "a file");
    size_t most = 3;
    if (const std::string w = to.text("--most", "a number, or all"); w == "all") { every = true; most = size_t(-1); }
    else if (!w.empty()) most = size_t(to.number_in("--most", w, "a whole number, or all", 0, 1e9, true));
    if (!other.empty() && (ask.empty() || ask == "worst")) to.say("--against needs a pin to go with it: --why J3.1 --against J3.2");
    const std::vector<std::string> files = to.rest(2, "dc board.kicad_pcb question.txt [--check] [--why J3.1 --against J3.2] [--answer a.json] [--picture page.html] ...");
    if (to.wrong()) return 2;
    const std::string fresh = keep.empty() ? "" : keep + ".new";  // the memory is written there first (remember.hpp)
    if (const std::string to = written_twice({answer_to, picture_to, keep}); !to.empty()) { fprintf(stderr, "dc: %s would be written twice, the second over the first: give --answer, --picture and --memory a file each\n", to.c_str()); return 2; }
    for (const std::string& to : {answer_to, picture_to, keep, fresh}) if (!to.empty()) may_write(to, files);  // before the long work, not after it
    answer_file() = answer_to;
    const auto t0 = Clock::now();
    const std::string board_text = read(files[0]);
    Board b = read_board(board_text);
    Loads l = read_loads(files[1]);
    if (l.plating > 0) b.plating = l.plating;
    if (l.legs > 0) b.legs = l.legs;
    if (!l.even) b.solder = 0.05;
    std::vector<size_t> metered_by;
    if (check) {
        Facts facts;
        answered_by(facts, "dc", board_text, read(files[1]));
        bool good = look(b, l, false, facts);
        for (const std::string& why : refusals(b, l, files[1], only, ask, other, good, anyway, metered_by)) { good = false; facts.add("missing").s("  ", "why", why).say(); }
        if (good) { const double s = 0.2 + 1e-4 * edges(b, Circuit(b, l).nets); takes_about(facts, s / 3, s * (ask.empty() ? 7 : 20)); }  // measured on five boards: 0.2 to 11 s
        if (!answer_to.empty()) { std::string all; for (const std::string& f : facts.all) all += (all.empty() ? "\n" : ",\n") + f; write(answer_to, "{\"facts\":[" + all + "\n]}\n", files); }
        return good ? 0 : 1;
    }
    const size_t rows = l.parts.size();
    if (const std::vector<std::string> why = refusals(b, l, files[1], only, ask, other, true, anyway, metered_by); !why.empty()) throw std::runtime_error(why[0]);
    Memory memory = keep.empty() ? Memory() : Memory(keep);
    const auto t1 = Clock::now();
    Work work{b, memory, cell, certain, threads};
    Circuit circuit(b, l);
    const std::vector<Carried> answers = circuit.solve(work);
    const std::vector<Net>& nets = circuit.nets;
    const bool kept = memory.save();
    Facts facts;
    if (!every) facts.screen(kScreen, {"limit", "why", "lost", "takes", "change", "note", "part", "track", "via", "leg", "area", "pin", "net", "share", "given", "pad"});
    answered_by(facts, "dc", board_text, read(files[1]));
    const auto note = [&](const std::string& t) { facts.add("note").s("  ", "text", t).say(); };
    const auto at = [](Vec p) { return "[" + printed("%.6g", p.x) + "," + printed("%.6g", p.y) + "]"; };
    std::string warm;
    const bool alike = std::equal(l.celsius.begin() + 1, l.celsius.end(), l.celsius.begin());
    for (size_t s = 0; s < (alike ? 1 : l.states.size()); s++) warm += (s ? " and " : "") + printed("%g", l.celsius[s]);
    facts.add("given").s(" copper ", "celsius", warm).n(" degrees, ", "plating mm", b.plating).n(" mm of it in the holes, legs conduct ", "legs %", 100 * b.legs, "%.3g").s("% of what copper does, pads ", "pads", l.even ? "even" : "metal").say();
    for (const std::string& r : b.remarks) note(r);
    say_meant(facts, b, l, false);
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
        if (l.parts[k].kind == Part::amps) fact.only("asked", "true");  // the question said these amps: compare looks whether two answers had the same
        fact.say();
    }
    // What is allowed
    Limits limits(facts, l.accepted);
    for (size_t i = 0; i < l.limits.size(); i++) for (size_t s = 0; s < l.states.size(); s++) if (const Loads::Limit& q = l.limits[i]; q.what == "volts") {
        const Through& t = circuit.through[metered_by[i]][s];
        if (std::isnan(t.volts)) throw std::runtime_error("limit " + q.from + " " + q.to + ": nothing joins the two");
        limits.judge(q.from, q.to, l.states[s], "volts", t.volts, t.off_volts, q.allowed);
    } else {  // for each net, layer and kind of copper what carries the most; those that are too much, or else the one that is nearest to it. What was accepted is told by itself, and doesn't hide the next one
        struct Place { double dense, off; Vec at; };
        std::map<std::string, std::vector<Place>> places;
        for (size_t n = 0; n < nets.size(); n++) for (const Load& x : answers[n].loads[s]) if (x.amps > 0)
            places[std::string(std::array{"track", "via", "leg", "pad", "area"}[x.what.kind]) + " " + b.layers[x.what.layer] + " of " + b.nets[nets[n].net]].push_back({x.amps / x.across, x.off / x.across, x.at});
        struct Told { std::string name; Place place; int more; };
        std::vector<Told> all;
        for (auto& [name, of] : places) {
            std::stable_sort(of.begin(), of.end(), [](const Place& x, const Place& y) { return x.dense > y.dense; });
            std::set<const Accepted*> had;
            size_t first = all.size(), most = first;  // the first one that nobody accepted
            bool open = false;
            for (const Place& p : of) {
                const bool much = p.dense + p.off > q.allowed.value;
                if (!much && (open || !had.empty())) break;
                const Accepted* const good = much ? limits.by(name, "", l.states[s], "A/mm2", p.dense, q.allowed, std::array{p.at.x, p.at.y}) : nullptr;
                if (good) { if (had.insert(good).second) all.push_back({name, p, 0}); continue; }
                if (!open) { open = true; most = all.size(); all.push_back({name, p, 0}); } else all[most].more++;
                if (!much) break;
            }
        }
        std::stable_sort(all.begin(), all.end(), [](const Told& x, const Told& y) { return x.place.dense > y.place.dense; });
        for (size_t k = 0; k < all.size(); k++) if (const auto& [name, p, others] = all[k]; !k || p.dense + p.off > q.allowed.value)
            limits.judge(name, "", l.states[s], "A/mm2", p.dense, p.off, q.allowed, [&, spot = p.at, count = others](auto& fact) {
                fact.text("  at " + printed("%.2f", spot.x) + " " + printed("%.2f", spot.y)).only("at", at(spot));
                if (count) fact.n(" and ", "other places", count).text(count == 1 ? " other place there" : " other places there");
            }, std::array{p.at.x, p.at.y});
    }
    limits.leftovers();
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
            const size_t meter = other.empty() ? l.parts.size() - 1 : rows;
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
        if (!answer_to.empty()) write(answer_to, text + "}\n", files);
        if (!picture_to.empty()) {
            std::vector<Drawn> drawn;
            std::vector<std::string> names;
            for (const Net& n : nets) { drawn.push_back({n.net, n.pins, n.amps}); names.push_back(b.nets[n.net]); }
            std::vector<double> warm;
            for (double t : l.celsius) warm.push_back(warmth(t));
            Picture picture(b, drawn, warm, cell, certain, threads);
            const Pins pins(b);
            for (size_t k = 0; k < rows; k++) if (const auto from = place_of(pins, b, l.parts[k].from), to = place_of(pins, b, l.parts[k].to); from && to) {
                picture.hops.push_back({l.parts[k].from, l.parts[k].to, from->at, to->at, from->layer, to->layer, {}, {}});
                for (size_t s = 0; s < l.states.size(); s++) picture.hops.back().amps.push_back(circuit.through[k][s].amps);
            }
            std::vector<int> mine;
            for (const Net& n : nets) mine.push_back(n.net);
            const Team team(threads);
            write(picture_to, page_with(text + ",\"maps\":" + picture.json(names, team, Looks(b, facts.all, l.states, {}).json() + ",\"around\":" + json(around(b, board_text), b, mine, team)) + "}"), files);
        }
    }
    facts.out();
    fflush(stdout);  // else the next line can land in the middle of an answer
    fprintf(stderr, "read %.1f ms, all %.1f | %d cells", ms(t0, t1), ms(t0, Clock::now()), work.cells);
    fprintf(stderr, work.old ? " | %d of %d nets remembered\n" : "\n", work.old, work.count);
    return limits.code();
} catch (const std::exception& e) { return cant(e); }
