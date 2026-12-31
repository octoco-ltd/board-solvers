// question.hpp: what goes into the copper where, and what sits between the pins. One file, for each solver the same.
//
//     pin              on      off      the first line names the states
//     J1.1             2       2        amps into the copper at a pin
//     J1.A4+J1.A9      1.5     0        two pads that share a current by their area: as much for each mm2
//     J2.1  J2.2       volts   24       a supply: J2.1 is 24 V above J2.2. One value for all states, or one for each
//     F1.1  F1.2       ohms    0.005    a fuse, a shunt, a coil, a closed switch; open: ohms open
//     D1.2  D1.1       drop    0.45     a diode: it takes so many volts, and lets current through from the first to the second only
//     U5.3  U5.2       amps    0.5  0.1 a load: it takes this from the first and gives it back at the second. 0: only what a meter there would read
//     @plug J3.1       ohms    0.01     a name with @ is a point outside of the board
//     J4.1+J4.2 @bus   ohms    0        several pins joined outside of the copper: how they share the current is worked out
//     Q1.3  Q1.1*      ohms    0.002    the same for a pin that is drawn as several pads, such as the three legs of a transistor's source
//     copper celsius   85      20       how warm all copper is. Without this line 20
//     copper plating   0.025            mm of copper on the walls of the holes. Without this line 0.018, the least that IPC class 2 allows anywhere
//     copper legs      50               the leg and the solder in a part's hole conduct so many percent of what copper does. Without this line 26: brass, or copper in
//                                       much solder. The current of a part enters at the end of its leg, on the part's side of the board
//     pads even                         the current enters evenly over each pad. Without this line each pad in this file has the metal of its part on it, held by
//                                       0.05 mm of solder: that is at one voltage, so the current keeps to the near edge. Evenly is the most that can be lost
#pragma once
#include "copper.hpp"
#include <fstream>
#include <set>
#include <sstream>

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
};

struct Loads {
    std::vector<std::string> states;
    std::vector<Part> parts;
    struct Row { std::string pin; std::vector<double> amps; };
    std::vector<Row> rows;
    std::vector<double> celsius;  // of the copper in each state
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
        if (char* end; w.size() > 2 && (strtod(w[2].c_str(), &end), *end)) throw std::runtime_error(where + "between two pins volts, ohms, drop or amps, not " + w[2]);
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
            if (at == known.end()) throw std::runtime_error("the board has no pin " + one);
            all.push_back({one, only(one)});
        }
        return all;
    }
    int net(const Terminal& t) const {
        for (int p : t.pads) if (board.pads[p].net != board.pads[t.pads[0]].net) throw std::runtime_error(t.name + " lies on more than one net");
        if (board.pads[t.pads[0]].net == 0) throw std::runtime_error(t.name + " isn't connected to anything");
        return board.pads[t.pads[0]].net;
    }

private:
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
