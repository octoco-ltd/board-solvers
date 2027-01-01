// question.hpp: what goes into the copper where, and what sits between the pins. One file, for each solver the same.
// What it can hold is what --help question says, right below.
#pragma once
#include "cells.hpp"
#include "limits.hpp"
#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

inline const char* const kQuestion = R"help(
pin              on      off      the first line names the states
J1.1             2       2        amps into the copper at a pin
J1.A4+J1.A9      1.5     0        two pads that share a current by their area: as much for each mm2
J2.1  J2.2       volts   24       a supply: J2.1 is 24 V above J2.2. One value for all states, or one for each
F1.1  F1.2       ohms    0.005    a fuse, a shunt, a coil, a closed switch; open: ohms open
D1.2  D1.1       drop    0.45     a diode: it takes so many volts, and lets current through from the first to the second only
U5.3  U5.2       amps    0.5  0.1 a load: it takes this from the first and gives it back at the second. 0: only what a meter there would read
@plug J3.1       ohms    0.01     a name with @ is a point outside of the board
J4.1+J4.2 @bus   ohms    0        several pins joined outside of the copper: how they share the current is worked out
Q1.3  Q1.1*      ohms    0.002    the same for a pin that is drawn as several pads, such as the three legs of a transistor's source
C5.1  C5.2       farads  1e-7  ohms 0.01  henries 5e-10    a capacitor, with its own losses and its own coil. For direct current it is open
L1.1  L1.2       henries 4.7e-6  ohms 0.03                 a coil. For direct current only its ohms count
hertz 1e5 1e6 1e7                 alternating current: at these frequencies, answered from the lowest up. hertz 1e5 to 1e8: three for each decade. Every amps is then a peak, and a supply holds its volts still
ferrite below 0.2  thick 0.5  mu 100    a sheet of ferrite so far under the lowest copper, or above the highest. Only for alternating current
limit U1.1 U1.2  ohms 0.025       what a chip may see at its supply pins at most, at every frequency; dip 0.05 jump 2 is the same: 50 mV when it takes 2 A more
limit U3.1 U3.2  volts 3.2        direct current: at least so many volts between two pins
limit copper     A/mm2 35         direct current: no track, via, leg or area with more than that
accept U1.1 U1.2  ohms 0.031 in sleep because its clock stands still      a limit that isn't kept there, looked at and found good: quiet until it gets worse
                                  than that. In which state, or in all; not needed when there is only one
accept area F.Cu /FUSED  A/mm2 112 at 12.5 40.25 because it is 1 mm long      the same for a track, via, leg or area of a net on a layer, within 1 mm of that place
switching        4e5              a converter runs at this frequency: does that or a multiple of it fall on a peak?
copper celsius   85      20       how warm all copper is. Without this line 20
copper plating   0.025            mm of copper on the walls of the holes. Without this line 0.018, the least that IPC class 2 allows anywhere
copper legs      50               the leg and the solder in a part's hole conduct so many percent of what copper does. Without this line 26: brass, or copper in
                                  much solder. The current of a part enters at the end of its leg, on the part's side of the board
pads even                         the current enters evenly over each pad. Without this line each pad in this file has the metal of its part on it, held by
                                  0.05 mm of solder: that is at one voltage, so the current keeps to the near edge. Evenly is the most that can be lost
)help";

inline std::string read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("no file " + path);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

struct Part {
    enum Kind { volts, ohms, drop, amps } kind;
    std::string from, to;       // as in the file
    std::vector<double> value;  // in each state. Ohms: infinite when it is open
    double farads = 0, henries = 0, in_a_row = 0;  // of a capacitor or a coil, and its ohms; no farads: it is no capacitor
};

struct Loads {
    std::vector<std::string> states;
    std::vector<Part> parts;
    struct Row { std::string pin; std::vector<double> amps; };
    std::vector<Row> rows;
    std::vector<double> celsius;  // of the copper in each state
    std::vector<double> hertz;    // none: direct current
    struct Sheet { double away = 0, thick = 0, mu = 1; } above, below;  // of ferrite; thick 0: there is none
    struct Limit { std::string from, to, what; Allowed allowed; double dip = 0, jump = 0; };
    std::vector<Limit> limits;
    std::vector<Accepted> accepted;
    std::vector<double> switching;  // hertz
    double plating = 0;           // 0: not given
    double legs = 0;              // the same, a part of 1
    bool even = false;            // the current enters evenly over each pad
};

inline Loads read_loads(const std::string& path) {
    Loads l;
    std::string all = read(path);
    if (all.starts_with("\xEF\xBB\xBF")) all.erase(0, 3);  // some editors put that before UTF-8
    std::istringstream in(readable(all));
    std::set<std::string> given;  // the lines that can be there once
    std::string line;
    for (int number = 1; std::getline(in, line); number++) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::vector<std::string> w;
        for (std::string x; words >> x;) w.push_back(x);
        if (w.empty()) continue;
        const std::string where = path + ", line " + std::to_string(number) + ": ";
        if (l.states.empty()) {
            if (w[0] != "pin" || w.size() < 2) throw std::runtime_error(where + "the first line names the states: pin on off");
            l.states.assign(w.begin() + 1, w.end());
            l.celsius.assign(l.states.size(), 20.0);
            continue;
        }
        if (w[0] == "pads") {
            if (w.size() != 2 || (w[1] != "even" && w[1] != "metal")) throw std::runtime_error(where + "pads metal, or pads even");
            if (!given.insert(w[0]).second) throw std::runtime_error(where + "pads is there twice");
            l.even = w[1] == "even";
            continue;
        }
        if (w[0] == "copper") {
            if (w.size() > 1 && !given.insert(w[1]).second) throw std::runtime_error(where + "copper " + w[1] + " is there twice");
            std::vector<double> value;
            for (size_t i = 2; i < w.size(); i++) {
                char* end = nullptr;
                value.push_back(strtod(w[i].c_str(), &end));
                if (*end || !std::isfinite(value.back())) throw std::runtime_error(where + "not a number: " + w[i]);
            }
            if (w.size() > 1 && w[1] == "celsius" && (value.size() == 1 || value.size() == l.states.size())) {
                for (double t : value) if (!(t >= -100 && t <= 300)) throw std::runtime_error(where + "copper from -100 to 300 degrees, not " + std::to_string(int(t)));
                l.celsius = value;
                l.celsius.resize(l.states.size(), value[0]);
            } else if (w.size() == 3 && w[1] == "plating") {
                if (!(value[0] >= 0.001 && value[0] <= 0.2)) throw std::runtime_error(where + "plating from 0.001 to 0.2 mm, not " + w[2]);
                l.plating = value[0];
            } else if (w.size() == 3 && w[1] == "legs") {
                if (!(value[0] >= 1 && value[0] <= 100)) throw std::runtime_error(where + "legs from 1 to 100 percent of what copper does, not " + w[2]);
                l.legs = value[0] / 100;
            } else throw std::runtime_error(where + "copper celsius 85, copper plating 0.025, or copper legs 50");
            continue;
        }
        if (w[0] == "hertz") {
            if (!given.insert(w[0]).second) throw std::runtime_error(where + "hertz is there twice");
            const auto number_of = [&](const std::string& x) {
                char* end = nullptr;
                const double v = strtod(x.c_str(), &end);
                if (*end || !(v >= 1 && v <= 1e10)) throw std::runtime_error(where + "hertz from 1 to 1e10, not " + x);
                return v;
            };
            if (w.size() == 4 && w[2] == "to") {
                const double from = number_of(w[1]), to = number_of(w[3]);
                if (!(to > from)) throw std::runtime_error(where + "the second frequency has to be the higher one");
                const int n = std::max(1, int(std::lround(3 * std::log10(to / from))));
                for (int i = 0; i <= n; i++) l.hertz.push_back(from * std::pow(to / from, double(i) / n));
            } else for (size_t i = 1; i < w.size(); i++) l.hertz.push_back(number_of(w[i]));
            if (l.hertz.empty()) throw std::runtime_error(where + "hertz 1e5 1e6, or hertz 1e5 to 1e8");
            std::sort(l.hertz.begin(), l.hertz.end());  // whoever comes after takes the first for the lowest and the last for the highest
            l.hertz.erase(std::unique(l.hertz.begin(), l.hertz.end()), l.hertz.end());
            continue;
        }
        if (w[0] == "accept") {
            // accept U1.1 U1.2 ohms 0.031 in sleep because ..., or accept track F.Cu /BUS A/mm2 112 at 12.5 40.25 in all because ...
            const auto because = std::find(w.begin(), w.end(), "because");
            const bool copper = w.size() > 1 && (w[1] == "track" || w[1] == "via" || w[1] == "leg" || w[1] == "area");
            const auto wrong = [&](const std::string& more) { return std::runtime_error(where + "accept U1.1 U1.2 ohms 0.031 in sleep because its clock stands still, or accept area F.Cu /FUSED A/mm2 112 at 12.5 40.25 in all because it is 1 mm long" + more); };
            if (because == w.end() || because + 1 == w.end()) throw wrong(": why is missing");
            std::vector<std::string> said(w.begin() + 1, because);
            const auto number_of = [&](const std::string& x) { char* end = nullptr; const double v = strtod(x.c_str(), &end); if (x.empty() || *end || !std::isfinite(v)) throw wrong(": not a number: " + x); return v; };
            Accepted g{"", "", "", "", 0, ""};
            if (said.size() > 2 && said[said.size() - 2] == "in") {
                g.state = said.back();
                if (g.state != "all" && std::find(l.states.begin(), l.states.end(), g.state) == l.states.end()) throw wrong(": there is no state " + g.state + ", only " + some_of(l.states));
                if (g.state == "all") g.state = "";
                said.resize(said.size() - 2);
            } else if (l.states.size() > 1) throw wrong(": say in which state, or in all");
            if (copper) {
                if (said.size() != 8 || said[5] != "at") throw wrong(": a track, via, leg or area needs its layer, its net, A/mm2 and its place, as the limit line of the answer says them");
                g.at = {number_of(said[6]), number_of(said[7])};
                said.resize(5);
                g.from = said[0] + " " + said[1] + " of " + said[2];
            } else {
                if (said.size() != 4) throw wrong("");
                g.from = said[0]; g.to = said[1];
            }
            g.what = said[said.size() - 2]; g.value = number_of(said.back());
            for (auto i = because + 1; i != w.end(); ++i) g.why += (g.why.empty() ? "" : " ") + *i;
            l.accepted.push_back(g);
            continue;
        }
        if (w[0] == "limit" || w[0] == "switching") {
            const auto number_of = [&](const std::string& x) {
                char* end = nullptr;
                const double v = strtod(x.c_str(), &end);
                if (*end || !std::isfinite(v) || !(v > 0)) throw std::runtime_error(where + "a number above 0, not " + x);
                return v;
            };
            if (w[0] == "switching") {
                if (w.size() < 2) throw std::runtime_error(where + "switching 4e5");
                for (size_t i = 1; i < w.size(); i++) l.switching.push_back(number_of(w[i]));
                continue;
            }
            if (w.size() == 4 && w[1] == "copper" && w[2] == "A/mm2") { l.limits.push_back({"copper", "", "A/mm2", {false, number_of(w[3])}}); continue; }
            const bool jumps = w.size() == 7 && w[3] == "dip" && w[5] == "jump";
            if (!jumps && !(w.size() == 5 && (w[3] == "ohms" || w[3] == "volts"))) throw std::runtime_error(where + "limit U1.1 U1.2 ohms 0.025, or dip 0.05 jump 2, or volts 3.2; or limit copper A/mm2 35");
            Loads::Limit q{w[1], w[2], jumps ? "ohms" : w[3], {!jumps && w[3] == "volts", number_of(w[4])}};
            if (jumps) { q.dip = q.allowed.value; q.jump = number_of(w[6]); q.allowed.value = q.dip / q.jump; }
            l.limits.push_back(q);
            continue;
        }
        if (w[0] == "ferrite") {
            if (w.size() != 7 || (w[1] != "below" && w[1] != "above") || w[3] != "thick" || w[5] != "mu") throw std::runtime_error(where + "ferrite below 0.2 thick 0.5 mu 100, or above");
            if (!given.insert(w[0] + w[1]).second) throw std::runtime_error(where + "ferrite " + w[1] + " is there twice");
            double v[3];
            for (int i = 0; i < 3; i++) { char* end = nullptr; v[i] = strtod(w[size_t(2 + 2 * i)].c_str(), &end); if (*end || !std::isfinite(v[i])) throw std::runtime_error(where + "not a number: " + w[size_t(2 + 2 * i)]); }
            if (!(v[0] >= 0.001 && v[1] > 0 && v[2] >= 1 && v[2] <= 1e4)) throw std::runtime_error(where + "ferrite lies 0.001 mm or more from the copper, has some thickness, and a mu from 1 to 10000 (beyond that hardly anything changes)");
            (w[1] == "above" ? l.above : l.below) = {v[0], v[1], v[2]};
            continue;
        }
        // A part in a row of ohms, henries and farads: pairs of a name and a number
        if (w.size() > 3 && std::any_of(w.begin() + 2, w.end(), [](const std::string& x) { return x == "farads" || x == "henries"; })) {
            Part p{Part::ohms, w[0], w[1], {}};
            if (p.from == p.to) throw std::runtime_error(where + "both ends are " + p.from);
            double ohms = 0;
            std::set<std::string> had;
            for (size_t i = 2; i < w.size(); i += 2) {
                char* end = nullptr;
                const double v = i + 1 < w.size() ? strtod(w[i + 1].c_str(), &end) : -1;
                if ((w[i] != "farads" && w[i] != "henries" && w[i] != "ohms") || !had.insert(w[i]).second) throw std::runtime_error(where + "farads, henries and ohms, each once and with its number, not " + w[i]);
                if (!end || *end || !std::isfinite(v) || v < 0 || (v == 0 && w[i] == "farads")) throw std::runtime_error(where + w[i] + " needs a number" + (w[i] == "farads" ? " above 0" : ""));
                (w[i] == "farads" ? p.farads : w[i] == "henries" ? p.henries : ohms) = v;
            }
            p.value.assign(l.states.size(), p.farads > 0 ? INFINITY : ohms);
            p.in_a_row = ohms;
            l.parts.push_back(p);
            continue;
        }
        static const std::array<const char*, 4> kinds{"volts", "ohms", "drop", "amps"};
        if (const auto kind = w.size() > 2 ? std::find(kinds.begin(), kinds.end(), w[2]) : kinds.end(); kind != kinds.end()) {
            Part p{Part::Kind(kind - kinds.begin()), w[0], w[1], {}};
            if (w.size() != 4 && w.size() != l.states.size() + 3) throw std::runtime_error(where + "needs one value, or " + std::to_string(l.states.size()));
            for (size_t i = 3; i < w.size(); i++) {
                char* end = nullptr;
                const bool open = p.kind == Part::ohms && w[i] == "open";
                p.value.push_back(open ? INFINITY : strtod(w[i].c_str(), &end));
                if (!open && (*end || !std::isfinite(p.value.back()))) throw std::runtime_error(where + "not a number: " + w[i]);
                if ((p.kind == Part::ohms || p.kind == Part::drop) && p.value.back() < 0) throw std::runtime_error(where + "can't be less than 0: " + w[i]);
            }
            p.value.resize(l.states.size(), p.value[0]);
            if (p.from == p.to) throw std::runtime_error(where + "both ends are " + p.from);
            l.parts.push_back(p);
            continue;
        }
        if (char* end; w.size() > 2 && (strtod(w[2].c_str(), &end), *end)) throw std::runtime_error(where + "between two pins volts, ohms, farads, henries, drop or amps, not " + w[2]);
        if (w.size() != l.states.size() + 1) throw std::runtime_error(where + "needs " + std::to_string(l.states.size()) + " currents");
        Loads::Row row{w[0], {}};
        for (size_t i = 1; i < w.size(); i++) {
            char* end;
            row.amps.push_back(strtod(w[i].c_str(), &end));
            if (*end || !std::isfinite(row.amps.back())) throw std::runtime_error(where + "not a number: " + w[i]);
        }
        for (const auto& r : l.rows) if (r.pin == row.pin) throw std::runtime_error(where + row.pin + " is there twice");
        l.rows.push_back(row);
    }
    if (l.rows.empty() && l.parts.empty()) throw std::runtime_error(path + " has no pins");
    return l;
}

struct Net { int net; std::vector<Terminal> pins; std::vector<std::vector<double>> amps; size_t judged = 0; };  // judged: the states after those only ride along (0: none does)

// The pads that a name in the file stands for, one pin after the other. A pin can be drawn as several pads.
class Pins {
public:
    explicit Pins(const Board& b) : board(b) { for (int i = 0; i < int(b.pads.size()); i++) if (copper(b.pads[i])) known[b.pads[i].name].push_back(i); }
    // Q1.1*: each pad of that pin for itself, as Q1.1(1), Q1.1(2)
    std::vector<Terminal> of(const std::string& name) const {
        std::vector<Terminal> all;
        if (name.size() > 1 && name.back() == '*' && known.contains(name.substr(0, name.size() - 1))) {
            const std::string one = name.substr(0, name.size() - 1);
            const std::vector<int> pads = entered(board, {one, only(one)});
            for (size_t i = 0; i < pads.size(); i++) all.push_back({one + "(" + std::to_string(i + 1) + ")", {pads[i]}});
            return all;
        }
        for (size_t from = 0; from <= name.size();) {
            // a pin can have a + in its own name (BT1.+): so the longest name that fits
            size_t end = std::string::npos;
            for (size_t e = name.size(); end == std::string::npos && e != std::string::npos && e > from; e = name.rfind('+', e - 1))
                if (known.contains(name.substr(from, e - from))) end = e;
            const std::string one = name.substr(from, end == std::string::npos ? name.find('+', from) - from : end - from);
            from = end == std::string::npos ? name.size() + 1 : end + 1;
            const auto at = known.find(one);
            if (const size_t open = one.rfind('('); at == known.end() && open != std::string::npos && open > 0 && one.back() == ')' && known.contains(one.substr(0, open))) {  // one pad of a pin that is drawn as several, by the name that U1.1* gives it: U1.1(2)
                char* stop;
                const long k = strtol(one.c_str() + open + 1, &stop, 10);
                const std::vector<int> pads = entered(board, {one.substr(0, open), only(one.substr(0, open))});
                if (*stop == ')' && k >= 1 && size_t(k) <= pads.size()) { all.push_back({one, {pads[size_t(k) - 1]}}); continue; }
            }
            if (at == known.end()) none(one);
            all.push_back({one, only(one)});
        }
        return all;
    }
    int net(const Terminal& t) const {
        for (int p : t.pads) if (board.pads[p].net != board.pads[t.pads[0]].net) throw std::runtime_error(t.name + " lies on more than one net: " + board.nets[size_t(board.pads[t.pads[0]].net)] + " and " + board.nets[size_t(board.pads[p].net)]);
        if (board.pads[t.pads[0]].net == 0) throw std::runtime_error(t.name + " isn't connected to anything: on this board it is on no net");
        return board.pads[t.pads[0]].net;
    }

private:
    // There is no such pin. Which ones are there?
    [[noreturn]] void none(const std::string& one) const {
        const size_t dot = one.rfind('.');
        const std::string part = one.substr(0, dot);
        std::vector<std::string> pins, parts;
        for (const auto& [name, pads] : known) {
            const size_t end = name.rfind('.');
            if (end != std::string::npos && dot != std::string::npos && name.compare(0, end, part) == 0) pins.push_back(name.substr(end + 1));
            parts.push_back(name.substr(0, end));
        }
        std::sort(pins.begin(), pins.end(), counts_before);
        if (!pins.empty()) throw std::runtime_error("the board has no pin " + one + ": " + part + " has " + some_of(pins, 24));
        if (known.empty()) throw std::runtime_error("the board has no pin " + one + ", nor any other: there is no pad with copper on it");
        if (dot == std::string::npos && std::find(parts.begin(), parts.end(), one) != parts.end()) throw std::runtime_error("the board has no pin " + one + ": that is a part. A pin is " + one + ".1, for example");
        throw std::runtime_error("the board has no pin " + one + ", and no part " + part + ". Nearest to that: " + some_of(like(part, parts)));
    }
    const std::vector<int>& only(const std::string& name) const {  // of one part
        const std::vector<int>& pads = known.at(name);
        for (int i : pads) if (board.pads[i].part != board.pads[pads[0]].part) throw std::runtime_error("the board has two parts with a pin " + name + ": give one of them another name");
        return pads;
    }
    static bool copper(const Pad& p) { return p.plated || !p.layers.empty(); }  // others are openings for solder paste or glue
    const Board& board;
    std::map<std::string, std::vector<int>> known;
};

inline std::vector<Net> nets_of(const Pins& pins, const Loads& l) {  // those with a current that the file gives
    std::vector<Net> all;
    for (const auto& row : l.rows) {
        Terminal t{row.pin, {}};
        for (const Terminal& one : pins.of(row.pin)) t.pads.insert(t.pads.end(), one.pads.begin(), one.pads.end());
        const int net = pins.net(t);
        auto n = std::find_if(all.begin(), all.end(), [&](const Net& x) { return x.net == net; });
        if (n == all.end()) { all.push_back({net, {}, std::vector<std::vector<double>>(l.states.size())}); n = all.end() - 1; }
        n->pins.push_back(t);
        for (size_t s = 0; s < l.states.size(); s++) n->amps[s].push_back(row.amps[s]);
    }
    return all;
}
