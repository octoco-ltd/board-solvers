// made.hpp: a part without a model, from the numbers in its datasheet: text for a netlist that any SPICE program reads, and what comes back when those same numbers are asked of it.
//
//   for (const Made& m : made_from("parts.txt")) puts(m.text.c_str());
#pragma once
#include "solved.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

inline const char* const kMade = R"help(
One line for each part: what it is, a name for its model, and the numbers that its datasheet has. Take typical values, not limits. In brackets: what can be left out.
diode  D4148   volts 0.62 at 1m  0.72 at 10m  0.87 at 100m   [holds 100  leaks 25n at 20  farads 2p at 0  recovers 4n]
led    LRED    volts 1.8 at 2m  2.0 at 20m
zener  Z5V1    volts 5.1 at 5m  ohms 30   [forward 0.72 at 10m]
mosfet M2302   threshold 0.9 at 250u  ohms 0.045 at 2.5  0.035 at 4.5   [amps 3 at 2  farads 300p 120p 80p at 10  body 0.8 at 1  recovers 10n  holds 20]      `mosfet p ...` for a p-channel
opto   PC817   volts 1.2 at 20m  ratio 0.5 at 1m  1.1 at 5m  0.8 at 20m   [saturates 0.1 at 1m from 20m  reacts 4u]
regulator R33  volts 3.3  dropout 1.1 at 0.1  1.2 at 0.8  amps 1   [quiet 5m  ohms 0.01  hum 60]

volts ... at ...: forward volts at so many amps, one to ten points from its curve; three or more also find its resistance. holds: volts that it stands backwards. leaks: amps backwards at so many volts. recovers: seconds, from
as many amps forward as backwards. threshold: gate volts at so many amps with the drain on the gate; all volts and amps of a p-channel without their minus. ohms ... at ...: drain to source at so many gate volts. amps ... at ...: what it lets through at so many gate volts on the flat part of its curve. farads: Ciss,
Coss and Crss, at so many drain volts. ratio: amps out for each amp in, at so many amps in; it changes a lot with them, so give what its curve has. saturates: volts from collector to emitter at so many amps, from so many amps in. reacts: rise time. hum: how many db of what moves on the input stay out. Pins: diode D1 anode
cathode; mosfet M1 drain gate source; opto X1 anode cathode collector emitter; regulator X1 in out ground.
)help";

struct Made {
    std::string kind, name, text;                                       // text: .model or .subckt, ready for a netlist
    struct Back { std::string what; double given, gives; };
    std::vector<Back> back;                                             // each number of the datasheet, and what the model does there
    std::vector<std::string> notes;                                     // what was guessed
};

class Maker {
public:
    std::vector<Made> read(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("no file " + path);
        const std::string file = std::filesystem::path(path).filename().string();
        std::vector<Made> all;
        std::string line;
        for (int n = 1; std::getline(f, line); n++) {
            where = file + " line " + std::to_string(n);
            std::istringstream in(line.substr(0, line.find('#')));
            w.clear(); k = 0;
            for (std::string x; in >> x;) w.push_back(x);
            if (w.empty()) continue;
            all.push_back(one());
        }
        return all;
    }
private:
    std::string where;
    std::vector<std::string> w;
    size_t k = 0;
    using Points = std::vector<std::pair<double, double>>;  // value, at
    [[noreturn]] void fail(const std::string& why) const { throw std::runtime_error(where + ": " + why); }
    bool is_number() const { double v; return k < w.size() && spice_number(w[k], 0, v) == w[k].size(); }
    double number(const char* what) { double v = 0; if (!is_number()) fail(std::string("it needs ") + what + (k < w.size() ? ", not " + w[k] : "")); spice_number(w[k++], 0, v); return v; }
    double above(const char* what) { const double v = number(what); if (!(v > 0)) fail(std::string(what) + " above 0"); return v; }
    bool word(const char* t) { if (k < w.size() && small_letters(w[k]) == t) { k++; return true; } return false; }
    Points points(const char* what, const char* at) { Points p; do { const double v = above(what); if (!word("at")) fail(std::string(what) + " at so many " + at); p.push_back({v, above(at)}); } while (is_number()); return p; }
    static std::string g(double v) { return printed("%.5g", v); }

    // Volts over the logarithm of the amps: N, IS and, from three points on, RS. Least squares
    struct Curve { double n, is, rs; };
    Curve curve(Points p, double usual, std::vector<std::string>& notes) const {
        std::sort(p.begin(), p.end(), [](auto a, auto b) { return a.second < b.second; });
        for (size_t i = 1; i < p.size(); i++) if (!(p[i].first > p[i - 1].first) || !(p[i].second > p[i - 1].second)) fail("its volts have to rise with its amps");
        const double vt = parts::thermal(27);
        if (p.size() == 1) { notes.push_back("one point says nothing of how steep its curve is: N " + g(usual) + " taken. Give a second one"); return {usual, p[0].second / std::expm1(p[0].first / usual / vt), 0}; }
        for (const bool ohms : {p.size() > 2, false}) {
            const int m = ohms ? 3 : 2;
            double a[3][4] = {};
            for (const auto& [v, i] : p) { const double x[3] = {std::log(i), 1, i}, much = 1 / (v * v); for (int r = 0; r < m; r++) { for (int c = 0; c < m; c++) a[r][c] += much * x[r] * x[c]; a[r][m] += much * x[r] * v; } }
            for (int c = 0; c < m; c++) { int top = c; for (int r = c; r < m; r++) if (std::abs(a[r][c]) > std::abs(a[top][c])) top = r; for (int j = 0; j <= m; j++) std::swap(a[c][j], a[top][j]); for (int r = 0; r < m; r++) if (r != c) { const double q = a[r][c] / a[c][c]; for (int j = 0; j <= m; j++) a[r][j] -= q * a[c][j]; } }
            const double slope = a[0][m] / a[0][0], at = a[1][m] / a[1][1], rs = ohms ? a[2][m] / a[2][2] : 0;
            if (ohms && (rs < 0 || slope < 0.9 * vt)) continue;
            return {slope / vt, std::exp(-at / slope), rs};
        }
        fail("no diode has such a curve");
    }
    static double grows(double at, double vj, double m) { return std::pow(1 + at / vj, m); }  // how much more capacitance a junction has at 0 V than at so many volts backwards

    Made one() {
        Made m;
        m.kind = small_letters(w[k++]);
        const bool p_channel = m.kind == "mosfet" && word("p");
        if (k >= w.size()) fail("a name for its model");
        m.name = w[k++];
        static const std::map<std::string, std::vector<std::string>> may{{"diode", {"volts", "holds", "leaks", "farads", "recovers"}}, {"led", {"volts", "holds", "farads"}}, {"zener", {"volts", "ohms", "forward", "farads"}},
            {"mosfet", {"threshold", "ohms", "amps", "farads", "body", "recovers", "holds"}}, {"opto", {"volts", "ratio", "saturates", "reacts"}}, {"regulator", {"volts", "dropout", "amps", "quiet", "ohms", "hum"}}};
        const auto f = may.find(m.kind);
        if (f == may.end()) { std::vector<std::string> kinds; for (const auto& q : may) kinds.push_back(q.first); fail("it can't make a " + m.kind + ". It knows " + some_of(kinds)); }
        std::map<std::string, Points> has;
        std::vector<double> farads;
        while (k < w.size()) {
            const std::string t = small_letters(w[k]);
            if (std::find(f->second.begin(), f->second.end(), t) == f->second.end()) fail("a " + m.kind + " has no " + w[k] + ". It knows " + some_of(f->second));
            k++;
            if (has.count(t)) fail(t + " is there twice");
            const bool pair = t == "leaks" || t == "forward" || t == "threshold" || t == "body" || t == "ratio" || t == "saturates" || t == "dropout" || (t == "volts" && m.kind != "regulator") || ((t == "ohms" || t == "amps") && m.kind == "mosfet");
            if (t == "farads" && m.kind == "mosfet") { for (int i = 0; i < 3; i++) farads.push_back(above("Ciss, Coss and Crss")); if (!word("at")) fail("farads 300p 120p 80p at 10"); farads.push_back(above("drain volts")); has[t] = {{farads[0], farads[3]}}; }
            else if (t == "farads") { const double v = above("farads"); if (!word("at")) fail("farads 2p at 0"); const double at = number("volts"); has[t] = {{v, std::abs(at)}}; }
            else if (pair) { has[t] = points(t.c_str(), t == "leaks" || t == "ohms" || (t == "amps" && m.kind == "mosfet") ? "volts" : "amps"); if (t == "saturates") from_ = word("from") ? above("amps in") : 0; }
            else has[t] = {{above(t.c_str()), 0}};
        }
        const auto needs = [&](const char* t) -> const Points& { if (!has.count(t)) fail("a " + m.kind + " needs " + t); return has.at(t); };
        if (m.kind == "diode" || m.kind == "led") diode(m, needs("volts"), has); else if (m.kind == "zener") zener(m, needs("volts"), needs("ohms"), has); else if (m.kind == "mosfet") mosfet(m, p_channel, needs("threshold"), needs("ohms"), farads, has);
        else if (m.kind == "opto") opto(m, needs("volts"), needs("ratio"), has); else regulator(m, needs("volts"), needs("dropout"), needs("amps"), has);
        for (const std::string& n : m.notes) m.text = "* " + m.name + ": " + n + "\n" + m.text;
        ask(m);
        return m;
    }
    struct Question { std::string what, netlist, measure; double given; };
    std::vector<Question> questions;
    void ask(Made& m) {  // puts each number in again
        for (const Question& q : questions) { const Asked none; const Solver s(read_text("* made\n" + m.text + q.netlist + "\n.end\n"), none); m.back.push_back({q.what, q.given, s.pass(1e-6).of("x").v}); }
        questions.clear();
    }
    void forward(const Points& p, const std::string& how, const std::string& what = "volts") { for (const auto& [v, i] : p) questions.push_back({what + " at " + g(i), "I1 0 a " + printed("%.9g", i) + "\n" + how + "\n.meas op x param='v(a)'", "", v}); }

    void diode(Made& m, const Points& volts, std::map<std::string, Points>& has) {
        const Curve c = curve(volts, m.kind == "led" ? 2 : 1.7, m.notes);
        std::string t = ".model " + m.name + " D(IS=" + g(c.is) + " N=" + g(c.n) + (c.rs > 0 ? " RS=" + g(c.rs) : "");
        const double vj = 0.7, mj = 0.4;
        if (has.count("holds")) t += " BV=" + g(has["holds"][0].first) + " IBV=10u";
        if (has.count("farads")) t += " CJO=" + g(has["farads"][0].first * grows(has["farads"][0].second, vj, mj));
        if (has.count("farads") || has.count("leaks")) t += " VJ=0.7 M=0.4";
        if (has.count("leaks")) { const auto [i, v] = has["leaks"][0]; t += " ISR=" + g(std::max(0., i - c.is) / grows(v, vj, mj)) + " NR=12"; questions.push_back({"leaks at " + g(v), "V1 a 0 " + g(-v) + "\nD1 a 0 " + m.name + "\n.meas op x param='i(v1)'", "", i}); }
        if (has.count("recovers")) { t += " TT=" + g(has["recovers"][0].first / 0.69314718056); m.notes.push_back("recovers: taken as from so many amps forward to as many backwards, to the moment that it lets go"); }
        m.text = t + ")\n";
        forward(volts, "D1 a 0 " + m.name);
    }
    void zener(Made& m, const Points& volts, const Points& ohms, std::map<std::string, Points>& has) {
        const Points f = has.count("forward") ? has["forward"] : Points{{0.72, 0.01}};
        std::vector<std::string> none;
        const auto [v, i] = volts[0];
        const double r = ohms[0].first, vt = parts::thermal(27), rs = std::min(1., 0.5 * r);
        Points behind = f;  // its resistor
        for (auto& q : behind) q.first -= rs * q.second;
        const Curve c = curve(behind, 1.7, none);
        const double nbv = (r - rs) * i / vt;
        m.text = ".model " + m.name + " D(IS=" + g(c.is) + " N=" + g(c.n) + " RS=" + g(rs) + " BV=" + printed("%.7g", v - rs * i) + " IBV=" + g(i) + " NBV=" + g(nbv) + (has.count("farads") ? " VJ=0.7 M=0.4 CJO=" + g(has["farads"][0].first * grows(has["farads"][0].second, 0.7, 0.4)) : "") + ")\n";
        questions.push_back({"volts at " + g(i), "I1 a 0 " + g(i) + "\nD1 a 0 " + m.name + "\n.meas op x param='-v(a)'", "", v});
        questions.push_back({"ohms at " + g(i), "I1 a 0 " + g(i) + "\nI2 b 0 " + printed("%.9g", 1.001 * i) + "\nD1 a 0 " + m.name + "\nD2 b 0 " + m.name + "\n.meas op x param='(v(a)-v(b))/" + printed("%.9g", 0.001 * i) + "'", "", r});
        if (has.count("forward")) forward(has["forward"], "D1 a 0 " + m.name, "forward volts");
    }
    void mosfet(Made& m, bool p, const Points& threshold, const Points& ohms, const std::vector<double>& farads, std::map<std::string, Points>& has) {
        const auto [vth, ith] = threshold[0];
        Points r = ohms;
        std::sort(r.begin(), r.end(), [](auto a, auto b) { return a.second < b.second; });
        // ohms = R + 1 / (KP (gate volts - VTO)), and VTO is where the channel begins: below the threshold by what the amps there ask for
        double kp = 0, rest = 0, vto = vth;
        for (int round = 0; round < 60; round++) {
            if (!(r[0].second > vto)) fail("its ohms at " + g(r[0].second) + " V of gate: that is below its threshold");
            if (r.size() == 1) { kp = 1 / (0.6 * r[0].first * (r[0].second - vto)); rest = 0.4 * r[0].first; }
            else {  // the best line through all points: ohms over 1 / (gate volts - VTO)
                double n = 0, x = 0, y = 0, xx = 0, xy = 0;
                for (const auto& [o, v] : r) { const double u = 1 / (v - vto), much = 1 / (o * o); n += much; x += much * u; y += much * o; xx += much * u * u; xy += much * u * o; }
                const double slope = (n * xy - x * y) / (n * xx - x * x);
                if (!(slope > 0)) fail("its ohms have to fall as the gate's volts rise");
                kp = 1 / slope; rest = (y - slope * x) / n;
                if (rest < 0) { rest = 0; kp = x / y; }
            }
            vto = vth - std::sqrt(2 * ith / kp);
        }
        if (r.size() == 1) m.notes.push_back("ohms at one gate voltage: taken that the channel has 60% of them. Give a second one");
        // How much of the rest sits at the source, where the amps themselves take away gate volts: by what it lets through on the flat part, else a third
        double source = 0.3 * rest;
        if (has.count("amps")) {
            const auto [i, v] = has["amps"][0];
            const double over = std::sqrt(2 * i / kp);
            source = (v - vto - over) / i;
            if (source < 0 || source > rest) { m.notes.push_back("the amps at " + g(v) + " V of gate don't fit its ohms and threshold: taken as near as they allow"); source = std::clamp(source, 0., rest); }
        } else m.notes.push_back("where its resistance sits is a guess, so what it lets through on the flat part of its curve can be off by 20%. Give `amps ... at ...` for that");
        std::string t = ".model " + m.name + " VDMOS(" + (p ? "pchan " : "") + "VTO=" + printed("%.6g", p ? -vto : vto) + " KP=" + printed("%.6g", kp) + " RD=" + printed("%.6g", std::max(rest - source, 1e-6)) + " RS=" + printed("%.6g", std::max(source, 1e-6));
        if (!farads.empty()) {
            const double crss = farads[2], at = farads[3];
            if (!(farads[0] > crss) || !(farads[1] > crss)) fail("Crss has to be the smallest of the three");
            // half of Crss stays however high the drain is; the other half is what is left there of a much larger one at 0 V
            const double a = 1, least = crss / 2, span = crss / 2 * (1 + 1.5707963268) / (1.5707963268 - std::atan(a * at));
            t += " CGS=" + g(farads[0] - crss) + " CGDMIN=" + g(least) + " CGDMAX=" + g(least + span) + " A=1 CJO=" + g((farads[1] - crss) * grows(at, 0.8, 0.5)) + " VJ=0.8 M=0.5";
            m.notes.push_back("how Crss grows below " + g(at) + " V is a guess: what it takes to switch can be off by a factor of two");
            const std::string net = (p ? "V1 d 0 DC " + g(-at) : "V1 d 0 DC " + g(at));
            questions.push_back({"Crss at " + g(at), net + " AC 1\nM1 d g 0 " + m.name + "\nV2 g 0 0\n.ac lin 1 1k 1k\n.meas ac x param='abs(a)/6283.185307'\n.meas ac a find i(v2) at=1k", "", crss});
            questions.back().netlist = net + " AC 1\nM1 d g 0 " + m.name + "\nV2 g 0 0\n.ac lin 1 1k 1k\n.meas ac a find i(v2) at=1k\n.meas ac x param='a/6283.185307'";
            questions.push_back({"Ciss at " + g(at), net + "\nM1 d g 0 " + m.name + "\nV2 g 0 0 AC 1\n.ac lin 1 1k 1k\n.meas ac a find i(v2) at=1k\n.meas ac x param='a/6283.185307'", "", farads[0]});
            questions.push_back({"Coss at " + g(at), net + " AC 1\nM1 d g 0 " + m.name + "\nV2 g 0 0\n.ac lin 1 1k 1k\n.meas ac a find i(v1) at=1k\n.meas ac x param='a/6283.185307'", "", farads[1]});
        }
        std::vector<std::string> none;
        const Curve body = curve(has.count("body") ? has["body"] : Points{{0.8, 1}}, 1.2, none);
        t += " IS=" + g(body.is) + " N=" + g(body.n) + (body.rs > 0 ? " RB=" + g(body.rs) : "");
        if (has.count("recovers")) t += " TT=" + g(has["recovers"][0].first / 0.69314718056);
        if (has.count("holds")) t += " BV=" + g(has["holds"][0].first);
        m.text = t + ")\n";
        const std::string sign = p ? "-" : "";
        questions.push_back({"threshold at " + g(ith), std::string(p ? "I1 d 0 " : "I1 0 d ") + printed("%.9g", ith) + "\nM1 d d 0 " + m.name + "\n.nodeset v(d)=" + sign + g(1.2 * vth) + "\n.meas op x param='" + sign + "v(d)'", "", vth});
        for (const auto& [o, v] : r) questions.push_back({"ohms at " + g(v), "V1 g 0 " + sign + g(v) + "\nV2 d 0 " + sign + "1m\nM1 d g 0 " + m.name + "\n.meas op x param='-v(d)/i(v2)'", "", o});
        if (has.count("amps")) { const auto [i, v] = has["amps"][0]; questions.push_back({"amps at " + g(v), "V1 g 0 " + sign + g(v) + "\nV2 d 0 " + sign + g(3 * v) + "\nM1 d g 0 " + m.name + "\n.meas op x param='" + (p ? "" : "-") + "i(v2)'", "", i}); }
        if (has.count("body")) for (const auto& [v, i] : has["body"]) questions.push_back({"body volts at " + g(i), std::string(p ? "I1 d 0 " : "I1 0 s ") + printed("%.9g", i) + "\nM1 " + (p ? "0 s s " : "0 s s ") + m.name + "\nR9 d s 1u\n.meas op x param='" + (p ? "-" : "") + "v(s)'", "", v});
    }
    void opto(Made& m, const Points& volts, const Points& ratio, std::map<std::string, Points>& has) {
        const Curve c = curve(volts, 2, m.notes);
        const double bf = 400, rise = has.count("reacts") ? has["reacts"][0].first : 0, vt = parts::thermal(27);
        // Light as a current into the base. As long as it isn't saturated, each amp of light comes out BF + 1 times
        // Saturated it has vt ln((1 + (1 + F) / BR) / (1 - F / BF)) from collector to emitter, with F the amps out for each amp of base (Ebers and Moll): that tells BR
        double br = 10, from = 0;
        if (has.count("saturates")) {
            const auto [v, i] = has["saturates"][0];
            const double most = gives(ratio, from_ > 0 ? from_ : 4 * i / ratio[ratio.size() / 2].first), forced = bf * i / most;
            from = from_ > 0 ? from_ : 4 * i / ratio[ratio.size() / 2].first;
            if (!(i < most)) fail("from " + g(from) + " A in it gives only " + g(most) + " A, so it isn't saturated at " + g(i));
            br = (1 + forced) / std::max(std::exp(v / vt) * (1 - forced / bf) - 1, 1e-3);
        }
        m.text = ".subckt " + m.name + " a k c e\nD1 a k2 light\nVs k2 k 0\nG1 c b " + light(ratio, bf) + "\nQ1 c b e trans\n.model light D(IS=" + g(c.is) + " N=" + g(c.n) + (c.rs > 0 ? " RS=" + g(c.rs) : "") + ")\n.model trans NPN(IS=1e-14 BF=" + g(bf) + " BR=" + g(br) + (rise > 0 ? " TF=" + g(rise / 2.2 / bf) + " TR=" + g(rise / 2.2 / bf) : "") + ")\n.ends\n";
        for (const auto& [v, i] : volts) questions.push_back({"volts at " + g(i), "I1 0 a " + printed("%.9g", i) + "\nX1 a 0 c 0 " + m.name + "\nV2 c 0 5\n.meas op x param='v(a)'", "", v});
        for (const auto& [r, i] : ratio) questions.push_back({"ratio at " + g(i), "I1 0 a " + printed("%.9g", i) + "\nX1 a 0 c 0 " + m.name + "\nV2 c 0 5\n.meas op x param='-i(v2)/" + printed("%.9g", i) + "'", "", r});
        const auto [r, i] = ratio[ratio.size() / 2];
        if (has.count("saturates")) { const auto [v, ic] = has["saturates"][0]; questions.push_back({"saturates at " + g(ic), "I1 0 a " + printed("%.9g", from) + "\nX1 a 0 c 0 " + m.name + "\nI2 0 c " + g(ic) + "\n.meas op x param='v(c)'", "", v}); }
        if (rise > 0) questions.push_back({"rise time", "I1 0 a PULSE(0 " + printed("%.9g", i) + " 1n 1n 1n 1 2)\nX1 a 0 c 0 " + m.name + "\nV2 v 0 10\nR1 v c 100\n.tran " + g(20 * rise) + "\n.meas tran x trig v(c) val=" + g(10 - 10 * r * i) + " fall=1 targ v(c) val=" + g(10 - 90 * r * i) + " fall=1", "", rise});
        if (ratio.size() == 1) m.notes.push_back("one ratio for all amps: at a tenth of them a real one has less, often half. Give what its curve has");
    }
    double from_ = 0;  // amps in at which an optocoupler was said to saturate
    static double gives(Points ratio, double in) {  // amps out, as light() has them
        std::sort(ratio.begin(), ratio.end(), [](auto a, auto b) { return a.second < b.second; });
        double i0 = 0, o0 = 0;
        for (const auto& [r, i] : ratio) { if (in <= i) return o0 + (r * i - o0) * (in - i0) / (i - i0); i0 = i; o0 = r * i; }
        return ratio.back().first * in;
    }
    // Light over the amps of the diode: straight from one point of its curve to the next
    std::string light(Points ratio, double bf) const {
        std::sort(ratio.begin(), ratio.end(), [](auto a, auto b) { return a.second < b.second; });
        std::string t = "TABLE {i(Vs)} = (0,0)";
        for (const auto& [r, i] : ratio) t += " (" + printed("%.6g", i) + "," + printed("%.6g", r * i / (bf + 1)) + ")";
        const auto [r, i] = ratio.back();
        return t + " (" + printed("%.6g", 100 * i) + "," + printed("%.6g", 100 * r * i / (bf + 1)) + ")";
    }
    void regulator(Made& m, const Points& volts, const Points& dropout, const Points& amps, std::map<std::string, Points>& has) {
        const double v = volts[0].first, most = amps[0].first, ro = has.count("ohms") ? has["ohms"][0].first : 0.01, quiet = has.count("quiet") ? has["quiet"][0].first : 0, hum = has.count("hum") ? std::pow(10., -has["hum"][0].first / 20) : 0;
        // Dropout: some volts that are always needed, and ohms. The line through its points; one point: ohms alone
        double none = 0, pass = dropout[0].first / dropout[0].second;
        if (dropout.size() > 1) { double n = double(dropout.size()), x = 0, y = 0, xx = 0, xy = 0; for (const auto& [v_, i_] : dropout) { x += i_; y += v_; xx += i_ * i_; xy += i_ * v_; } pass = (n * xy - x * y) / (n * xx - x * x); none = (y - pass * x) / n; if (!(pass > 0)) fail("its dropout has to rise with its amps"); if (none < 0) { none = 0; pass = xy / xx; } }
        // Three things can hold the amps back: what it wants to give, what its pass transistor lets through at so few volts, and its limit. The least of them wins
        m.text = ".subckt " + m.name + " in out gnd\nB1 in out I=max(0,min(min((" + printed("%.9g", v) + (hum > 0 ? "+" + g(hum) + "*(v(in,gnd)-" + g(v + 2) + ")" : "") + "-v(out,gnd))/" + g(ro) + ",(v(in,out)-" + printed("%.9g", none) + ")/" + printed("%.9g", pass) + ")," + g(most) + "))\nR1 out gnd 1meg\n" + (quiet > 0 ? "B2 in gnd I=" + g(quiet) + "*limit(v(in,gnd),0,1)\n" : "") + ".ends\n";
        m.notes.push_back("it answers at once: how far its output dips when the load jumps, and whether it swings, isn't in this model");
        questions.push_back({"volts", "V1 in 0 " + g(v + 2) + "\nX1 in out 0 " + m.name + "\nR1 out 0 " + g(1e4 * v) + "\n.meas op x param='v(out)'", "", v});
        for (const auto& [d, i] : dropout) questions.push_back({"dropout at " + g(i), "V1 in 0 " + g(v) + "\nX1 in out 0 " + m.name + "\nI1 out 0 " + g(i) + "\n.nodeset v(out)=" + g(v - d) + "\n.meas op x param='v(in)-v(out)'", "", d});
        questions.push_back({"amps into a short", "V1 in 0 " + g(v + 2) + "\nX1 in out 0 " + m.name + "\nR1 out 0 1m\n.meas op x param='v(out)*1000'", "", most});
    }
};
