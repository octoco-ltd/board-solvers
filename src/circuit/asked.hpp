// asked.hpp: what somebody wants to know of a circuit. The netlist's own cards (.op .tran .ac .meas) are a question already; this file adds what SPICE has no words for. What it can hold is right below.
#pragma once
#include "netlist.hpp"
#include "../parts/limits.hpp"
#include "../parts/text.hpp"

inline const char* const kAsked = R"help(
The netlist's own cards ask too: .op .tran .ac .meas .ic .temp do what ngspice and LTspice do with them, and a question file isn't needed then. It adds what they have no words for. One line for each, # begins a remark,
numbers as in SPICE (4.7k, 4k7, 10u, 1meg) or plain (4700, 1e-5):

rest                              volts and amps when nothing moves
time 5m                           what happens in the first 5 ms. It begins at rest with the sources as they are at 0; `time 5m from nothing` begins with every capacitor and coil empty: a supply that is plugged in
repeats after 200u                for what switches: after 200 us it goes straight to the state that repeats for ever, without waiting for it. Everything in the answer is then about one period of that: watch, limit,
                                  losses, and also stable and loop, for the converter as it switches
losses                            the watts that each part turns into heat: over one period where it repeats, else over the whole run
hertz 10 to 1meg                  small signals: every source with an AC value swings, the others hold still
noise V(out) 10 to 100k           how much it hisses there, from 10 Hz to 100 kHz, and which part does most of it; `... from V1`: also as if V1 did all of it
stable                            at rest: does everything that it can do by itself die out, what rings longest, and what is slowest? No loop has to be cut for that
starts Rm near 8meg               does a crystal start, and by how many times could it lose more? Rm: the resistor in its model (coil, capacitor and resistor in a row, and a capacitor across)
loop V1 10 to 1meg                the margins of a loop: put a source of 0 V anywhere in it, and name it
watch V(out)                      tell about this: V(node), V(a,b), I(R1), I(L1), Ic(Q1), Id(M1), W(Q1) for the watts of a part, or a sum: "V(in)*I(V1)". In a subcircuit: V(x1.node), I(x1.r2)
watch V(out) after 2m             only what comes after that moment
limit V(out) 3.2 to 3.4           what it may be, at every moment that is asked for. Also: limit V(out) above 3.2, limit I(L1) below 2.5, limit V(out) 3.2 to 3.4 after 2m
limit W(Q1) below 0.5 for 1m      the average over any 1 ms, as what gets warm takes short peaks better than long ones
limit vripple below 20m           a value of a .meas card, by its name
part M1 volts 30 amps 12 watts 60 for 100u watts 1.5      what a part can take, from its datasheet, each word if you have it: volts between its main pins (of a diode those
                                  that it holds back), gate for volts at a gate, amps, rms amps, watts for so long or for ever. For ever: on average over a period, and where nothing repeats over any half of the run
accept V(out) highest 15.5 because it is only so for 20 us      a limit that isn't kept there, looked at and found good: quiet until it gets worse than that. The words are those of the limit line in the answer: accept D1 watts highest 2 because ...
part M1 celsius 150 warm 0.4 1m 3 20m 45 1 in 40      how warm it may get inside. warm: degrees for each watt and seconds, for each step of its thermal model (Foster); in: how warm it is round it.
                                  T(M1) can then be watched too
vary R1 R2 1%                     what comes out of the factory: each of these anywhere within 1% of what it should be. Every limit then says how many of 1000 boards keep it, and how sure that is
vary R1 R2 1% together            they differ alike, as two in one package do; `normal` instead: most near the middle, 3 sigma at the tolerance
vary V1 4.5 to 5.5                anywhere between, and one that moves gets that high at its top; also: vary celsius -40 to 85, vary gain 5% (a .param), vary qn.bf 50 to 300 (a number of a model)
variants 2000                     how many. Without it 1000, or as many as fit in about 20 seconds, but at least 100
want V(out) 3.3                   the other way round: at rest this has to come out, or a value of a .meas card: want fc 10k. Several lines: all of them together
by R1 R2 from E96                 these parts may change, to values that one can buy: E3 E6 E12 E24 E48 E96 E192. `by C1 from E12 1n to 100n`: only between those. Without `from` any value will do
                                  Everything else in the answer is then about the circuit with the best of them in it
)help";

struct Asked {
    struct Watch { std::string of; double after = 0; std::string where; };
    struct Limit { std::string of; std::optional<double> low, high; double after = 0, lasts = 0; std::string where, says = {}; bool rms = false, ever = false; };  // ever: what a part can take without end, so no single moment of it counts
    //  // says: what it is called, when that isn't `of`
    bool rest = false, losses = false;
    std::optional<double> repeats;
    std::optional<Runs::Time> time;
    std::optional<Runs::Hertz> hertz;
    std::vector<Runs::Noisy> noisy;
    bool stable = false;
    std::vector<Runs::Noisy> loops;  // source, from, to
    std::vector<Runs::Noisy> starts; // resistor, near
    std::vector<Watch> watch;
    std::vector<Limit> limits;
    struct Takes { std::string part; std::optional<double> volts, gate, amps, rms, celsius; std::vector<std::pair<double, double>> watts, warm; double around = 25; std::string where; };
    std::vector<Takes> parts;
    struct Vary { std::vector<std::string> what; double part = 0, from = 0, to = 0; bool together = false, normal = false; std::string where; };  // part: of its own value; else between from and to
    std::vector<Vary> vary;
    std::vector<Accepted> accepted;
    int variants = 0;  // 0: nobody says how many
    struct Want { std::string of; double value; std::string where; };
    std::vector<Want> want;
    struct By { std::vector<std::string> what; int series = 0; double from = 0, to = INFINITY; std::string where; };  // series 0: any value
    std::vector<By> by;
};

inline Asked read_asked(const std::string& path) {
    Asked q;
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("no file " + path);
    std::string line;
    const std::string file = std::filesystem::path(path).filename().string();
    for (int n = 1; std::getline(f, line); n++) {
        if (n == 1 && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
        const std::string where = file + " line " + std::to_string(n);
        const auto fail = [&](const std::string& why) { throw std::runtime_error(where + ": " + why); };
        std::vector<std::string> w;  // split at blanks that aren't within brackets or quotes
        std::string now;
        int deep = 0;
        bool quoted = false;
        for (const char c : line) {
            if (c == '#' && !quoted) break;
            if (c == '"') { quoted = !quoted; continue; }
            if (c == '(' || c == '{') deep++;
            if (c == ')' || c == '}') deep--;
            if (!quoted && deep <= 0 && isspace((unsigned char)c)) { if (!now.empty()) w.push_back(std::move(now)); now.clear(); } else if (c != '\r') now += c;
        }
        if (quoted) fail("a \" without its other one");
        if (!now.empty()) w.push_back(now);
        if (w.empty()) continue;
        size_t k = 1;
        const auto number = [&](const char* what) { double v = 0; if (k >= w.size()) fail(std::string("it needs ") + what); if (spice_number(w[k], 0, v) != w[k].size()) fail("it needs " + std::string(what) + ", not " + w[k]); k++; return v; };
        const auto word = [&](const char* t) { if (k < w.size() && small_letters(w[k]) == t) { k++; return true; } return false; };
        const std::string first = small_letters(w[0]);
        static const std::vector<std::string> known{"rest", "time", "repeats", "losses", "hertz", "noise", "stable", "starts", "loop", "watch", "limit", "accept", "part", "vary", "variants", "want", "by"};
        if (first == "rest") q.rest = true;
        else if (first == "losses") q.losses = true;
        else if (first == "repeats") { if (!word("after")) fail("repeats after 200u"); q.repeats = number("how many seconds"); if (!(*q.repeats > 0)) fail("repeats after more than 0 s"); }
        else if (first == "time") {
            if (q.time) fail("time is there twice");
            Runs::Time t{};
            t.stop = number("how many seconds");
            if (word("from")) { if (word("nothing")) t.as_given = true; else if (!word("rest")) fail("time 5m from rest, or time 5m from nothing"); }
            if (!(t.stop > 0)) fail("time needs more than 0 s");
            q.time = t;
        } else if (first == "hertz") {
            if (q.hertz) fail("hertz is there twice");
            const double from = number("a frequency"), to = word("to") ? number("a frequency") : from;
            if (!(from > 0) || to < from) fail("hertz 10 to 1meg: from above 0 up to a higher one");
            q.hertz = Runs::Hertz{'d', 50, from, to};
        } else if (first == "noise") {
            if (k >= w.size()) fail("noise V(out) 10 to 100k");
            Runs::Noisy a{w[k++], "", 0, 0, where};
            a.from = number("a frequency"); if (!word("to")) fail("noise V(out) 10 to 100k"); a.to = number("a frequency");
            if (!(a.from > 0) || !(a.to > a.from)) fail("noise goes from a frequency above 0 to a higher one");
            if (word("from")) { if (k >= w.size()) fail("from which source?"); a.source = small_letters(w[k++]); }
            q.noisy.push_back(a);
        } else if (first == "stable") q.stable = true;
        else if (first == "starts") {
            if (k >= w.size()) fail("starts Rm near 8meg");
            Runs::Noisy a{w[k], small_letters(w[k]), 0, 0, where};
            k++;
            if (!word("near")) fail("starts Rm near 8meg");
            a.from = number("a frequency");
            q.starts.push_back(a);
        } else if (first == "loop") {
            if (k >= w.size()) fail("loop V1 10 to 1meg");
            Runs::Noisy a{w[k], small_letters(w[k]), 1, 1e9, where};
            k++;
            if (k < w.size()) { a.from = number("a frequency"); if (!word("to")) fail("loop V1 10 to 1meg"); a.to = number("a frequency"); }
            if (!(a.from > 0) || !(a.to > a.from)) fail("loop goes from a frequency above 0 to a higher one");
            q.loops.push_back(a);
        } else if (first == "watch") {
            if (k >= w.size()) fail("watch needs something to watch: V(out)");
            Asked::Watch a{w[k++], 0, where};
            if (word("after")) a.after = number("a moment");
            q.watch.push_back(a);
        } else if (first == "limit") {
            if (k >= w.size()) fail("limit needs something that it is for: limit V(out) 3.2 to 3.4");
            Asked::Limit a{w[k++], {}, {}, 0, 0, where};
            if (word("above")) a.low = number("a number"); else if (word("below")) a.high = number("a number");
            else { a.low = number("above, below, or a number"); if (!word("to")) fail("limit V(out) 3.2 to 3.4, above 3.2, or below 3.4"); a.high = number("a number"); if (!(*a.high > *a.low)) fail("from the lower to the higher one"); }
            while (k < w.size()) { if (word("after")) a.after = number("a moment"); else if (word("for")) { a.lasts = number("how many seconds"); if (!(a.lasts > 0)) fail("for needs more than 0 s"); } else break; }
            q.limits.push_back(a);
        } else if (first == "part") {
            if (k >= w.size()) fail("which part? part M1 volts 30 amps 12");
            Asked::Takes t;
            t.part = w[k++]; t.where = where;
            while (k < w.size()) {
                const auto above = [&](const char* what) { const double v = number(what); if (!(v > 0)) fail(std::string(what) + " above 0"); return v; };
                if (word("volts")) t.volts = above("volts"); else if (word("gate")) t.gate = above("volts at the gate"); else if (word("amps")) t.amps = above("amps"); else if (word("rms")) t.rms = above("rms amps"); else if (word("celsius")) t.celsius = number("degrees");
                else if (word("watts")) { const double v = above("watts"); t.watts.push_back({v, word("for") ? above("seconds") : 0}); }
                else if (word("in")) t.around = number("degrees");
                else if (word("warm")) { double x = 0; while (k < w.size() && spice_number(w[k], 0, x) == w[k].size()) { const double r = above("degrees for a watt"); t.warm.push_back({r, above("seconds")}); } if (t.warm.empty()) fail("warm 0.4 1m 3 20m: degrees for each watt, and seconds"); }
                else break;
            }
            if (t.celsius && t.warm.empty()) fail("celsius needs warm too: how it gets rid of its heat");
            q.parts.push_back(t);
        } else if (first == "want") {
            if (k >= w.size()) fail("want V(out) 3.3");
            Asked::Want a{w[k++], 0, where};
            a.value = number("what it should come to");
            q.want.push_back(a);
        } else if (first == "by") {
            Asked::By b;
            b.where = where;
            double x = 0;
            while (k < w.size() && small_letters(w[k]) != "from" && !(spice_number(w[k], 0, x) == w[k].size())) b.what.push_back(small_letters(w[k++]));
            if (b.what.empty()) fail("by R1 R2 from E96");
            if (word("from")) {
                const std::string e = k < w.size() ? small_letters(w[k++]) : "";
                for (int n : {3, 6, 12, 24, 48, 96, 192}) if (e == "e" + std::to_string(n)) b.series = n;
                if (!b.series) fail("from E3, E6, E12, E24, E48, E96 or E192" + (e.empty() ? "" : ", not " + e));
            }
            if (k < w.size()) { b.from = number("a value"); if (!word("to")) fail("by R1 from E96 1k to 100k"); b.to = number("a value"); if (!(b.from > 0) || !(b.to > b.from)) fail("from the lower to the higher one, both above 0"); }
            q.by.push_back(b);
        } else if (first == "accept") {
            const auto because = std::find(w.begin(), w.end(), "because");
            static const std::vector<std::string> what{"highest", "lowest", "volts", "amps", "watts", "celsius", "is"};
            const auto wrong = [&](const std::string& more) { fail("accept V(out) highest 15.5 because it is only so for 20 us" + more); };
            if (because == w.end() || because + 1 == w.end()) wrong(": why is missing");
            if (because - w.begin() < 4) wrong(": it needs what was limited, highest or lowest, and the value");
            Accepted g{"", "", small_letters(*(because - 2)), "", 0, ""};
            if (std::find(what.begin(), what.end(), g.what) == what.end()) wrong(": " + g.what + " isn't one of " + some_of(what));
            if (spice_number(*(because - 1), 0, g.value) != (because - 1)->size()) wrong(": not a number: " + *(because - 1));
            for (auto t = w.begin() + 1; t != because - 2; ++t) g.from += (g.from.empty() ? "" : " ") + *t;
            for (auto t = because + 1; t != w.end(); ++t) g.why += (g.why.empty() ? "" : " ") + *t;
            q.accepted.push_back(std::move(g)); k = w.size();
        } else if (first == "variants") { const double n = number("how many"); if (!(n >= 10 && n <= 1e7)) fail("variants from 10 to 10 million"); q.variants = int(n);
        } else if (first == "vary") {
            Asked::Vary v;
            v.where = where;
            double x = 0;
            while (k < w.size() && !(spice_number(w[k], 0, x) == w[k].size())) v.what.push_back(small_letters(w[k++]));
            if (v.what.empty() || k >= w.size()) fail("vary R1 R2 1%, or vary V1 4.5 to 5.5");
            if (w[k].back() == '%') { v.part = strtod(w[k++].c_str(), nullptr) / 100; if (!(v.part > 0 && v.part < 1)) fail("a tolerance from above 0 to below 100%"); }
            else { v.from = number("a number"); if (!word("to")) fail("vary V1 4.5 to 5.5, or vary V1 10%"); v.to = number("a number"); if (!(v.to > v.from)) fail("from the lower to the higher one"); }
            while (k < w.size()) { if (word("together")) v.together = true; else if (word("normal")) v.normal = true; else break; }
            q.vary.push_back(v);
        } else fail("it doesn't know " + w[0] + ". Nearest to that: " + some_of(like(first, known, 3)));
        if (k < w.size()) fail("it doesn't know what " + w[k] + " does here");
    }
    return q;
}
