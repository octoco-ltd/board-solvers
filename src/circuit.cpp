// circuit.cpp: what a circuit does: at rest, over time, and for small signals. What --help says is right below.
#include "circuit/curves.hpp"
#include "circuit/made.hpp"
#include "circuit/wanted.hpp"
#include "circuit/why.hpp"
#include "parts/answered.hpp"
#include "parts/facts.hpp"
#include "parts/threads.hpp"
#include "parts/tool.hpp"
#include <chrono>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

static const char* const kOptions = R"help(
circuit board.cir [question.txt] [--why V(out) | --why worst] [--certain 0.5] [--answer a.json] [--picture page.html] [--threads 4]
circuit --make parts.txt > parts.lib        models for parts that have none, from the numbers in their datasheets (--help parts). Then `.include parts.lib` in the netlist

What a circuit does: volts and amps at rest, a start-up, ripple, a load that jumps, filters. It reads a netlist as ngspice, LTspice and PSpice write it, with the makers' own models, and answers what the .op .tran .ac
and .meas cards in it ask, and what question.txt asks (--help question). Every number comes with how far off it can be.

--why: what to change first for this limit, .meas or watched value: each resistor, capacitor, coil and .param gets the next value that shops have, up and down, and the changes that help most are listed, each one solved.
worst: of the limit with the least room. To hit a value exactly, `want V(out) 3.3 by R1 R2` in the question finds the values.
--certain: how far off an answer may be, in percent. Steps in time get smaller until that is so. From 0.001 to 10. What a model of a part leaves out isn't in it: that is how exactly this netlist is solved.
--answer: a file for everything below as JSON: {"circuit": ..., "question": ..., "facts": [{"fact": "time", "of": "V(out)", "highest": 14.03, "off highest": 0.002, ...}, ...]}
--picture: a page with every watched, limited or measured thing as a curve over time and over frequency, its limits drawn in, and the answer under it. One file, for any browser.
--all: every line of the answer. Without it no more than fit on a screen: those that matter most.
--check: what it reads, in words, what looks odd, and between how many seconds the answer will take. It looks at no more than a third of a second of it.

It ends with 0, or 1 when it can't give an answer (it says why), 2 when it was called in a wrong way, 3 when something isn't within a limit of the question.
More: --help question (what the question file can hold), --help netlist (what it reads, and what not yet), --help parts (a model from a datasheet's numbers), --help answer (what each line means).
)help";

static const char* const kNetlist = R"help(
It reads the words of ngspice, LTspice and PSpice where those three agree. A word that it doesn't know is never passed over: it stops and names it, with the word that was probably meant.
parts     Y: a part from a file of S-parameters: Y1 in out 0 cable.s2p, a node for each port and then the one that all share
          R C L K V I B E G F H S W D Q J M X T: resistor, capacitor, coil, coupled coils, sources (dc ac pulse sin exp pwl sffm), sources by a sum (V= I= VALUE TABLE POLY), switches, diode, transistors, subcircuit, line
models    D; NPN PNP (Gummel-Poon); NJF PJF; NMOS PMOS level 1 and 3; VDMOS; SW CSW VSWITCH ISWITCH; RES CAP IND
cards     .op .tran .ac .noise .meas .ic .nodeset .temp .param .func .model .subckt .include .lib .global .options, and run, tran, ac, op, meas in a .control block
letters   M is milli, in capitals too: 1M ohm is a thousandth of an ohm. A million is meg
not yet   BSIM and other MOSFET levels, LAPLACE, capacitors and coils by a sum, .dc .step .four; models that their maker encrypted can't be read by anybody else's program
)help";

static const char* const kAnswer = R"help(
The answer goes to standard output, one line for each fact:
by      circuit  source 7e30949c7ee22df1  board 41cc5e4017d9734e  question a4d2f63a728b3bae  passed the exam
means   V1: a supply of 12 V, from in to 0
lasts   from 0.4 to 3.2 s      with --check
rest    V(out)  volts 3.592357  off by at most 4e-07
time    V(out)  highest 14.032  off by at most 0.0031  at 0.000111  lowest 0  off by at most 1e-08  at 0  ends at 11.811  off by at most 0.00046
settled V(out)  after 0.00061      from then on within 2% of its end value; of a signal that repeats: the average over one period. Near an end value of zero: within 0.2% of its swing, or for an average within 0.1% of its peak
again   V(out)  every 4e-06  average 11.8107  off by at most 0.0004  ripple 0.03632  off by at most 2e-05  rms 11.8107  off by at most 0.0004
moves   V(out)  every 4e-06  its average still changes by 0.3% in 3 periods: the run is too short for an average or a ripple, or it swings at a part of its clock
hertz   V(out)  at 10  size 1  off by at most 1e-09  db 0  degrees -0.1
peak    V(out)  at 5032.9  size 10.04  off by at most 1e-06  db 20.03
drops   V(out)  3 db below its size at the lowest frequency at 7815
stable  at rest everything that it can do by itself dies out. Longest: a swing at 120000 hertz, to 1/e after 1.2e-05 s, damping 0.11
stable  every 2e-06 s it does the same, and a push on that dies out: to 1/e after 1.9e-05 s      with `repeats`
grows   times -1.5 every 5e-06 s      with `repeats`: each period it is so many times further off. Below zero: to and fro, at half of the frequency
loses   Q1  watts 0.31  off by at most 0.0004  41.2%      of all heat
grows   8.0087e+06 hertz, e times as large every 3.2e-05 s      it swings by itself, as a crystal should and a regulator should not. hertz 0: it runs away to one side
starts  Rm  at 8.00003e+06 hertz  ohms 40  and the circuit gives 412  times 10.3  starts      makers of crystals ask for 5 times or more
loop    V1  gain 1 at 44264  off by at most 0.05  degrees left 39.1  off by at most 0.001      how far it is from swinging. At low frequency 4106
loop    V1  turned round at 210000  gain -14.2 db
noise   V(out)  from 10 to 100000  rms 4.07e-06  off by at most 1e-08  most by R1 63%, Q1 20%, R3 9%  for each root hertz at 10: 1.3e-08, at 100000: 1.2e-08      the rms is over the whole range
meas    vripple  0.03632  off by at most 2e-05      a .meas card
missing tfall  why it never happens
limit   V(out)  state time  highest 3.41  off by at most 0.002  allowed below 3.4  room -0.294%  at 0.00013  broken

found   R1 17400, R2 10000  V(out) 3.288 (-0.36%)      the best that can be bought; `exactly` stands before the values that would hit it
spread  V(out)  average 4.9901  sigma 0.02495  from 4.91588 to 5.0656      of 1000 variants; from and to are the furthest that the tolerances allow
worst   V(out)  lowest 4.91588  with R1 9900, R2 10100, Vref 2.48253      to look at that one again
decides V(out)  R1 42.1%, R2 41.3%, Vref 16.7%      how much of the spread comes from which
share   V(out)  good 95.8%  between 94.36% and 96.96%  of 1000 variants  allowed 4.94 to 5.04  not always      in 95 of 100 cases the real share lies between these two
change  V(out)  R1 within 0.1% instead of 1%: good 99.6%      the tolerance to spend money on
why     V(out)  highest 5.43  allowed below 5.25      with --why, and then what helps most
change  V(out)  highest 5.21  -4.05%  with R2 8.2 kohm instead of 10 kohm  kept      it can also say which other limit breaks

off by at most: everything is worked out twice, the second time ten times tighter. The second is the answer, and what the two differ is said here, so most answers are much nearer than that. It is about how this netlist
is solved: a model that leaves something out, such as the coil of a track, makes an answer wrong in a way that no program can see from the netlist.
at: a moment in seconds, for hertz a frequency. kept, broken, or can't tell: nearer than it can be off.
by: a fingerprint of the program's source, of the netlist and of the question: two answers with the same three are the same.
)help";

using Clock = std::chrono::steady_clock;
static std::string slurp(const std::string& path) { std::ifstream f(path, std::ios::binary); if (!f) throw std::runtime_error("no file " + path); std::stringstream s; s << f.rdbuf(); return s.str(); }

static std::string with_unit(double v, const char* unit) {  // 1e-07 F as 100 nF
    if (v == 0 || !std::isfinite(v)) return printed("%g ", v) + unit;
    const int k = std::clamp(int(std::floor(std::log10(std::abs(v)) / 3 + 1e-9)), -5, 3);
    static constexpr const char* const before[] = {"f", "p", "n", "u", "m", "", "k", "M", "G"};
    return printed("%.6g ", v * std::pow(10., -3 * k)) + before[k + 5] + unit;
}

// The netlist in the program's own words: every source, and how many parts of each kind
static void say_meant(Facts& facts, const Circuit& c, bool every) {
    const Netlist& n = c.net;
    for (const std::string& o : n.odd) facts.add("means").s("   Odd: ", "odd", o).must().say();
    const auto node = [&](int k) { return n.node_name(k); };
    std::map<std::string, int> many;
    std::map<int, std::vector<std::string>> on;  // of each node: the parts on it
    for (const Part& p : n.parts) {
        static const std::map<char, std::string> kinds{{'r', "resistor"}, {'c', "capacitor"}, {'l', "coil"}, {'v', "voltage source"}, {'i', "current source"}, {'b', "source by a sum"}, {'s', "switch"}, {'d', "diode"}, {'q', "bipolar transistor"}, {'m', "MOSFET"}, {'j', "JFET"}, {'t', "line"}, {'y', "part from an S-parameter file"}};
        many[kinds.at(p.kind)]++;
        std::set<int> touches(p.at.begin(), p.at.end());
        for (const auto& l : p.sum.leaves) { touches.insert(l.plus); touches.insert(l.minus); }  // it looks at these
        for (int k : touches) on[k].push_back(p.shown.empty() ? p.name : p.shown);
        if ((p.kind != 'v' && p.kind != 'i') || p.name.find('.') != std::string::npos) continue;
        const char* const unit = p.kind == 'v' ? "V" : "A";
        std::string what;
        const auto& a = p.wave.a;
        switch (p.wave.kind) {
            case Wave::Steady: what = with_unit(p.value, unit); break;
            case Wave::Pulse: what = "a pulse from " + with_unit(a[0], unit) + " to " + with_unit(a[1], unit) + ", from " + with_unit(a[2], "s") + " on for " + with_unit(a[5], "s") + ", up in " + with_unit(a[3], "s") + (p.wave.left_out[3] ? " (not given)" : "") + ", down in " + with_unit(a[4], "s") + (p.wave.left_out[4] ? " (not given)" : "") + (a[6] > 0 ? ", again every " + with_unit(a[6], "s") + " (" + with_unit(1 / a[6], "Hz") + ")" : ", once"); break;
            case Wave::Sine: what = "a sine of " + with_unit(a[1], unit) + " (peak) round " + with_unit(a[0], unit) + " at " + with_unit(a[2], "Hz"); break;
            case Wave::Exponential: what = "from " + with_unit(a[0], unit) + " to " + with_unit(a[1], unit) + " and back, by exponentials"; break;
            case Wave::Points: what = std::to_string(a.size() / 2) + " points from " + with_unit(a[1], unit) + " to " + with_unit(a.back(), unit) + " at " + with_unit(a[a.size() - 2], "s"); break;
            case Wave::Modulated: what = "a sine of " + with_unit(a[1], unit) + " whose frequency swings"; break;
        }
        if (p.wave.kind == Wave::Pulse && a[6] > 0 && a[3] + a[4] + a[5] > a[6] * (1 + 1e-9)) facts.add("means").s("   Odd: ", "odd", p.where + ": the pulse of " + p.shown + ", with rise and fall, is longer than its period").must().say();
        if (p.ac != 0) what += "; for small signals " + with_unit(p.ac, unit);
        facts.add("means").s("   ", "of", p.shown).s(": ", "text", (p.kind == 'v' ? "holds " + node(p.at[0]) + " above " + node(p.at[1]) + " by " : "takes out of " + node(p.at[0]) + " and gives to " + node(p.at[1]) + " ") + what).say();
    }
    std::string all;
    for (const auto& [k, v] : many) all += (all.empty() ? "" : ", ") + std::to_string(v) + " " + k + (v > 1 ? "s" : "");
    facts.add("means").s("   ", "text", all + "; " + std::to_string(n.nodes.size()) + " nodes and ground, at " + printed("%g", n.celsius) + " celsius").say();
    for (const auto& [k, parts] : on) if (k >= 0 && parts.size() == 1 && n.nodes[size_t(k)].find('.') == std::string::npos) facts.add("means").s("   Odd: ", "odd", "node " + n.node_name(k) + " has nothing on it but " + parts[0]).must().say();
    for (int k : n.alone()) facts.add("means").s("   Odd: ", "odd", "node " + n.node_name(k) + " has nothing on it, so it is taken as 0 V").must().say();
    if (n.runs.time && !n.runs.time->as_given) for (const Part& p : n.parts) if (p.begins) facts.add("means").s("   Odd: ", "odd", p.where + ": ic= of " + p.shown + " isn't used: this run begins at rest. .tran ... uic begins with it").must().say();
    if (n.runs.time) for (const Part& p : n.parts) if (p.sum.in_time() && n.runs.time->looks_every() > 1e-4 * n.runs.time->stop) facts.add("note").s("    ", "text", p.where + ": " + p.shown + " moves with time by a sum, which is looked at every " + with_unit(n.runs.time->looks_every(), "s") + " at least. What it does in less than that can be missed: give .tran a shorter longest step").say();
    if (n.runs.hertz && std::none_of(n.parts.begin(), n.parts.end(), [](const Part& p) { return p.ac != 0 && (p.kind == 'v' || p.kind == 'i'); })) facts.add("means").s("   Odd: ", "odd", "no source has AC behind it, so over frequency nothing moves: give the one that goes in AC 1").must().say();
    if (!on.count(-1)) facts.add("means").s("   Odd: ", "odd", "nothing is joined to ground, node 0").must().say();
    for (const std::string& o : n.notes) if (every) facts.add("note").s("    ", "text", o).say();
}

static const char* unit_of(const std::string& of) {
    const std::string s = small_letters(of);
    const bool plain = s.find(')') == s.size() - 1 && s.find('(') != std::string::npos;
    return !plain ? "is" : s.starts_with("v(") ? "volts" : s.starts_with("i") ? "amps" : s.starts_with("w(") ? "watts" : s.starts_with("t(") ? "celsius" : "is";
}

// How many variants: as many as somebody asks for, or 1000, or what fits in about 20 seconds
static int variants_for(const Asked& q, double ms, int threads) { return q.variants ? q.variants : std::clamp(int(20e3 * threads / std::max(ms, 1e-3)), 100, 1000); }

// A limit by its name: V(out), or Q1 watts for 1 ms
static std::string called(const Asked::Limit& l) { return l.says.empty() ? l.of : l.says; }

// What to change first for a limit, or for a value without one
static void say_first(Facts& facts, const std::string& file, const Solver& solver, const Solved& s, const std::map<std::string, double>& found, const std::string& ask, int threads, bool every) {
    const Runs& runs = solver.c.net.runs;
    const auto index = [&](const std::string& n) { for (size_t j = 0; j < s.all.size(); j++) if (s.all[j].name == n) return j; return s.all.size(); };
    const auto same = [](const std::string& a, const std::string& b) { const auto bare = [](std::string t) { t = small_letters(t); std::erase(t, ' '); return t; }; return bare(a) == bare(b); };
    std::vector<Goal> goals, all;
    std::vector<std::string> names;
    for (size_t k = 0; k < solver.q.limits.size(); k++) {
        const Asked::Limit& l = solver.q.limits[k];
        const std::string tag = "limit " + std::to_string(k), of = called(l), meas = small_letters(l.of);
        names.push_back(of);
        for (const bool above : {false, true}) if (const auto& most = above ? l.low : l.high) {
            const size_t j = index(solver.is_measure(l.of) ? meas : runs.time ? tag + (above ? ".low" : ".high") : tag + ".rest");
            if (j == s.all.size()) continue;
            all.push_back({j, true, above, *most, of, solver.is_measure(l.of) || !runs.time ? "" : above ? "lowest" : "highest"});
            if (ask == "worst" || same(ask, of) || same(ask, l.of)) goals.push_back(all.back());
        }
    }
    if (goals.empty() && ask != "worst") {
        for (size_t k = 0; k < solver.q.watch.size(); k++) { names.push_back(solver.q.watch[k].of); if (same(ask, solver.q.watch[k].of)) for (const auto& [tail, what] : {std::pair<const char*, const char*>{".high", "highest"}, {".peak", "peak"}, {".rest", "at rest"}}) if (const size_t j = index("watch " + std::to_string(k) + tail); j < s.all.size() && goals.empty()) goals.push_back({j, false, false, 0, solver.q.watch[k].of, what}); }
        for (const Measure& m : runs.measures) { names.push_back(m.name); if (const size_t j = index(small_letters(m.name)); same(ask, m.name) && j < s.all.size() && goals.empty()) goals.push_back({j, false, false, 0, m.name, ""}); }
    }
    if (goals.empty()) throw std::runtime_error(ask == "worst" ? "--why worst needs a limit in the question" : "--why " + ask + ": nobody asked for that. There is " + (names.empty() ? "nothing" : some_of(names)));
    std::vector<double> now;
    for (const Solved::One& o : s.all) now.push_back(o.why.empty() ? o.v : NAN);
    std::erase_if(goals, [&](const Goal& g) { return !std::isfinite(now[g.value]); });
    if (goals.empty()) throw std::runtime_error("--why " + ask + ": it has no value");
    const Goal g = *std::min_element(goals.begin(), goals.end(), [&](const Goal& a, const Goal& b) { const auto part = [&](const Goal& q) { return q.room(now[q.value]) / std::max(std::abs(q.allowed), 1e-300); }; return part(a) < part(b); });
    const double v = now[g.value];
    auto fact = facts.add("why");
    fact.s("     ", "of", g.of); if (!g.what.empty()) fact.s("  ", "what", g.what);
    fact.n(g.what.empty() ? "  is " : " ", "is", v, "%.6g").off("off", s.all[g.value].off);
    if (g.limited) fact.n(g.above ? "  allowed above " : "  allowed below ", g.above ? "above" : "below", g.allowed, "%.6g").s("  ", "verdict", g.verdict(v, s.all[g.value].off));
    fact.must().say();
    Changed changed(file, solver.c, {});
    changed.always = found;
    const First f(changed, solver.c, solver.q, now, g, all, s.all[g.value].off, std::max(s.certain, 1e-5), Team(threads));
    int said = 0;
    for (const First::Change& d : f.best) {
        if (!every && said++ == 5) break;
        std::string with, list = "[";
        for (size_t k = 0; k < d.part.size(); k++) { const std::string part = changed.shown(d.part[k]); const Part* const p = solver.c.net.part(d.part[k]); const auto plain = [&](double x) { return p ? with_unit(x, p->kind == 'c' ? "F" : p->kind == 'l' ? "H" : "ohm") : printed("%g", x); }; with += (k ? " and " : "") + part + " " + plain(d.to[k]) + " instead of " + plain(d.from[k]); list += (k ? ",{" : "{") + std::string("\"part\":") + in_quotes(part) + ",\"from\":" + printed("%.9g", d.from[k]) + ",\"to\":" + printed("%.9g", d.to[k]) + "}"; }
        auto c = facts.add("change");
        c.s("  ", "of", g.of); if (!g.what.empty()) c.s("  ", "what", g.what);
        c.n(g.what.empty() ? "  gives " : " ", "gives", d.v[g.value], "%.6g").n("  ", "% more", 100 * (d.v[g.value] / v - 1), "%.3g").s("%  with ", "with", with).only("parts", list + "]");
        if (g.limited) c.s("  ", "verdict", g.verdict(d.v[g.value], s.all[g.value].off));
        if (!d.breaks.empty()) c.s(", but then broken: ", "breaks", d.breaks);
        c.must().say();
    }
    facts.add("note").s("    ", "text", f.best.empty() ? "none of " + std::to_string(f.parts) + " values, one step up or down, changes it" : std::to_string(f.tried) + " circuits were solved: each of " + std::to_string(f.parts) + " values one step up and down. What is inside a model of a maker stayed as it is").must().say();
}

int main(int argc, char** argv) try {
    if (helped(argc, argv, {{"options", kOptions}, {"question", kAsked}, {"netlist", kNetlist}, {"parts", kMade}, {"answer", kAnswer}})) return 0;
    Called to("circuit", argc, argv);
    const double certain = to.number("--certain", 0.5, 0.001, 10) / 100;
    const int threads = int(to.number("--threads", cores(), 1, 256, true));
    const std::string answer_to = to.text("--answer", "a file"), picture_to = to.text("--picture", "a file"), make = to.text("--make", "a file with parts"), why = to.text("--why", "a limit, a .meas or a watched value, or worst");
    const bool every = to.flag("--all"), check = to.flag("--check");
    size_t given = 0;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--certain") || !strcmp(argv[i], "--threads") || !strcmp(argv[i], "--answer") || !strcmp(argv[i], "--make") || !strcmp(argv[i], "--why") || !strcmp(argv[i], "--picture")) i++; else if (strncmp(argv[i], "--", 2)) given++; }
    const std::vector<std::string> files = to.rest(!make.empty() ? 0 : given == 2 ? 2 : 1, "circuit board.cir [question.txt] [--check] [--certain 0.5] [--answer a.json]");
    if (to.wrong()) return 2;
    if (!picture_to.empty() && picture_to == answer_to) { fputs("circuit: --answer and --picture would be one file, the second over the first\n", stderr); return 2; }
    for (const std::string& t : {answer_to, picture_to}) if (!t.empty()) may_write(t, files);
    answer_file() = answer_to;
    const auto t0 = Clock::now();
    if (!make.empty()) {
        for (const Made& m : Maker().read(make)) {
            printf("* %s %s, made from the numbers in its datasheet. What it gives back where they were taken:\n", m.kind.c_str(), m.name.c_str());
            for (const auto& b : m.back) printf("*   %s: %.4g, the datasheet has %.4g (%+.2g%%)\n", b.what.c_str(), b.gives, b.given, 100 * (b.gives / b.given - 1));
            printf("%s\n", m.text.c_str());
        }
        return 0;
    }
    Facts facts;
    if (!every) facts.screen(kScreen, {"limit", "share", "missing", "found", "why", "change", "decides", "worst", "spread", "meas", "time", "grows", "stable", "loses", "gives", "starts", "loop", "noise", "again", "moves", "settled", "rest", "peak", "drops", "hertz", "note", "means"});
    const std::string text = slurp(files[0]), question = files.size() > 1 ? slurp(files[1]) : "";
    answered_by(facts, "circuit", text, question);
    Circuit c = read_netlist(files[0]);
    Asked q;
    if (files.size() > 1) q = read_asked(files[1]);
    say_meant(facts, c, every || check);
    const auto json = [&](const std::string& curves = "") {
        if (answer_to.empty() && curves.empty()) return;
        const auto name = [](const std::string& path) { return in_quotes(path.substr(path.find_last_of('/') + 1)); };
        std::string all = "{\"circuit\":" + name(files[0]) + (files.size() > 1 ? ",\"question\":" + name(files[1]) : "") + ",\"facts\":[\n";
        for (size_t i = 0; i < facts.all.size(); i++) all += facts.all[i] + (i + 1 < facts.all.size() ? ",\n" : "\n");
        if (!answer_to.empty()) write(answer_to, all + "]}\n", files);
        if (!curves.empty()) write(picture_to, curves_page(all + "],\"curves\":" + curves + "}"), files);
    };
    // Nobody asks for anything in particular: then every node and supply at rest
    const bool nothing = q.watch.empty() && q.limits.empty() && q.parts.empty() && c.net.runs.measures.empty() && c.net.runs.noisy.empty() && q.noisy.empty() && !q.stable && q.loops.empty() && q.starts.empty();
    if (nothing) {
        for (const std::string& n : c.net.nodes) if (n.find('.') == std::string::npos) q.watch.push_back({"V(" + c.net.shown[n] + ")", 0, "the circuit"});
        for (const Part& p : c.net.parts) if ((p.kind == 'v' || p.kind == 'l') && p.name.find('.') == std::string::npos) q.watch.push_back({"I(" + p.shown + ")", 0, "the circuit"});
    }
    Solver solver(std::move(c), q);
    std::map<std::string, double> found;
    if (!q.want.empty() && !check) {  // first the values; then everything else, for the circuit with the best of them
        const Circuit base = solver.c;
        const Changed changed(files[0], base, {});
        const Team team(threads);
        Wanted w(changed, base, q, c.net.runs.time || solver.c.net.runs.time ? 1e-6 : 1e-8, team);
        w.look();
        const auto say = [&](const Wanted::Found& f, bool exactly) {
            std::string values, gives, list = "{", get = "[";
            for (size_t i = 0; i < w.what.size(); i++) { values += (i ? ", " : "") + changed.shown(w.what[i]) + printed(exactly ? " %.6g" : " %g", f.value[i]); list += (i ? "," : "") + in_quotes(changed.shown(w.what[i])) + ":" + printed("%.9g", f.value[i]); }
            for (size_t i = 0; i < q.want.size(); i++) { gives += "  " + q.want[i].of + printed(" %.6g", f.gives[i]) + printed(" (%+.2g%%)", 100 * (f.gives[i] / q.want[i].value - 1)); get += (i ? "," : "") + std::string("{\"of\":") + in_quotes(q.want[i].of) + ",\"gives\":" + printed("%.9g", f.gives[i]) + ",\"wanted\":" + printed("%.9g", q.want[i].value) + "}"; }
            facts.add("found").text(exactly ? "   exactly " : "   ").s("", "values", values).text(gives).only("parts", list + "}").only("gives", get + "]").only("exactly", exactly ? "true" : "false").must().say();
        };
        if (!(w.exact.off < 0.01)) facts.add("note").s("    ", "text", "no values come within 1% of what is wanted: the nearest follow").must().say();
        say(w.exact, true);
        for (const auto& f : w.bought) say(f, false);
        const Wanted::Found& best = w.bought.empty() ? w.exact : w.bought[0];
        solver.c = w.circuit(best); found = w.values(best);
        facts.add("note").s("    ", "text", "from here on with " + [&] { std::string t; for (size_t i = 0; i < w.what.size(); i++) t += (i ? ", " : "") + changed.shown(w.what[i]) + printed(" %g", best.value[i]); return t; }()).say();
    }
    if (check) {
        // How long the real run will take: two passes that are more exact than this one, perhaps a third one, and the variants
        const double one = solver.takes(1e-4), all = q.vary.empty() ? 0 : variants_for(q, 2e3 * one, threads) * 1.5 * 2 * one / threads;
        facts.add("lasts").n("   from ", "seconds from", one + 0.5 * all, "%.2g").n(" to ", "seconds to", 10 * one + 3 * all, "%.2g").text(" s" + std::string(q.repeats ? ", and as long again to find what repeats" : "")).must().say();
        json(); facts.out(); return 0;
    }
    const Solved s = solver.sure(certain, threads);
    const Runs& runs = solver.c.net.runs;
    if (q.repeats && (q.stable || !solver.repeating(threads).stays())) {
        const auto m = solver.pushed(threads);
        const double T = solver.period;
        auto f = facts.add(m.empty() || std::abs(m[0]) < 1 ? "stable" : "grows");
        if (m.empty() || std::abs(m[0]) < 1) {
            f.n("  every ", "every", T).text(" s it does the same, and a push on that dies out").only("stable", "true");
            if (!m.empty() && std::abs(m[0]) > 1e-6) f.n(": to 1/e after ", "seconds", -T / std::log(std::abs(m[0])), "%.4g").text(" s").n("  times ", "times", m[0].imag() == 0 ? m[0].real() : std::abs(m[0]), "%.5g").text(" in each period");
        } else f.n("   times ", "times", std::abs(m[0].imag()) < 1e-9 ? m[0].real() : std::abs(m[0]), "%.5g").n(" every ", "every", T).text(" s: each period it is so many times further from what should repeat" + std::string(m[0].real() < 0 && std::abs(m[0].imag()) < 1e-3 ? ", now to one side and now to the other: it swings at half of its frequency" : ""));
        if (!m.empty() && std::abs(m[0].imag()) > 1e-6) f.n("  at ", "hertz", std::abs(std::arg(m[0])) / 6.28318530717958647693 / T, "%.5g").text(" hertz");
        f.must().say();
    } else if (q.stable) {
        const Modes m = solver.stable();
        int told = 0;
        for (const Modes::One& o : m.one) if (o.rate > 0) { told += o.hertz > 0 ? 2 : 1; facts.add("grows").n("   ", "hertz", o.hertz, "%.6g").n(" hertz, e times as large every ", "seconds", 1 / o.rate, "%.4g").text(" s").must().say(); }
        if (!m.counted) facts.add("note").s("    ", "text", solver.c.net.runs.rest || true ? "can't tell whether it is stable: what it can do by itself couldn't be counted" + std::string(std::any_of(solver.c.net.parts.begin(), solver.c.net.parts.end(), [](const Part& p) { return p.kind == 't'; }) ? ", as it has a line with a delay" : "") : "").must().say();
        else if (m.grow > told) facts.add("grows").n("   ", "more", m.grow - told).text(" more ways to grow that it can't name").must().say();
        else if (m.off) facts.add("grows").text("   it can't stay at this point of rest: there is a way off that only what isn't drawn slows down, the small capacitance of each node").must().say();
        else if (m.grow == 0) {
            auto f = facts.add("stable");
            f.text("  at rest everything that it can do by itself dies out").only("stable", "true");
            double slow = 0;
            for (const Modes::One& o : m.one) if (o.rate < 0) slow = std::max(slow, -1 / o.rate);
            if (slow > 0) f.n(". The slowest to 1/e after ", "slowest seconds", slow, "%.4g").text(" s");
            if (!m.one.empty() && m.one[0].hertz > 0) f.n(". It rings most at ", "hertz", m.one[0].hertz, "%.6g").n(" hertz, to 1/e after ", "seconds", -1 / m.one[0].rate, "%.4g").n(" s, damping ", "damping", m.one[0].damping, "%.3g");
            f.say();
        }
    }
    const bool leaves = q.repeats && !solver.repeating(threads).stays();
    if (leaves) facts.add("note").s("    ", "text", "it doesn't stay in the state that repeats every " + printed("%g", solver.period) + " s: the slightest push takes it somewhere else. The values below are what it would do there, and not what it does. Look at it over time instead (time ...)").must().say();
    const std::vector<Starts> crystals = solver.crystals();
    for (size_t k = 0; k < crystals.size(); k++) { const Starts& a = crystals[k]; facts.add("starts").s("  ", "of", q.starts[k].of).n("  at ", "hertz", a.hertz, "%.8g").n(" hertz  ohms ", "ohms", a.ohms).n("  and the circuit gives ", "gives", a.gives, "%.5g").n("  times ", "times", a.gives / a.ohms, "%.4g").s("  ", "verdict", a.gives > a.ohms ? "starts" : "doesn't start").must().say(); }
    const std::vector<Loop> loops = solver.loops(threads);
    for (size_t k = 0; k < loops.size(); k++) {
        const Loop& l = loops[k];
        if (l.most < 1e-9) { facts.add("loop").s("    ", "of", q.loops[k].of).text("  nothing comes back to it: it doesn't sit in a loop").must().say(); continue; }
        for (const auto& c : l.cross) facts.add("loop").s("    ", "of", q.loops[k].of).n("  gain 1 at ", "hertz", c.hertz, "%.6g").off("off hertz", c.off_hertz + 1e-6 * c.hertz).n("  degrees left ", "degrees left", c.degrees, "%.4g").off("off degrees", c.off_degrees + 1e-4).n("  at the lowest frequency its gain is ", "low", l.low, "%.5g").say();
        for (const auto& c : l.flip) facts.add("loop").s("    ", "of", q.loops[k].of).n("  turned round at ", "turned hertz", c.hertz, "%.6g").n("  gain ", "turned db", c.db, "%.4g").text(" db").say();
        if (l.cross.empty()) facts.add("loop").s("    ", "of", q.loops[k].of).text("  its gain never passes 1").n("  at the lowest frequency it is ", "low", l.low, "%.5g").say();
    }
    const std::vector<Noise> noises = solver.noise(certain);
    for (size_t k = 0; k < noises.size(); k++) {
        const Runs::Noisy& a = runs.noisy[k];
        const Noise& n = noises[k];
        std::string most, list = "[";
        for (size_t i = 0; i < n.share.size(); i++) { const Part* p = solver.c.net.part(n.share[i].first); const std::string name = p ? p->shown : n.share[i].first; if (i < 4) most += (i ? ", " : "") + name + printed(" %.3g%%", 100 * n.share[i].second); if (i < 50) list += (i ? ",{" : "{") + std::string("\"part\":") + in_quotes(name) + ",\"share\":" + printed("%.4g", n.share[i].second) + "}"; }
        auto f = facts.add("noise");
        f.s("   ", "of", a.of).n("  from ", "from", a.from).n(" to ", "to", a.to).n("  rms ", "rms", n.rms, "%.4g").off("off rms", n.off).text("  most by " + most).only("by", list + "]").n("  for each root hertz at ", "low hertz", a.from).n(": ", "low", n.low, "%.4g").n(", at ", "high hertz", a.to).n(": ", "high", n.high, "%.4g");
        if (!a.source.empty() && n.gain > 0) f.n("  least at ", "least hertz", n.least_at, "%.4g").n(": ", "least", n.least, "%.4g").s(", as if ", "source", a.source).n(" gave ", "as if", n.least / n.gain, "%.4g");
        f.say();
    }
    if (q.losses) {
        double all = 0;
        std::vector<std::pair<const Solved::One*, std::string>> by;
        for (const auto& [part, shown] : solver.loses) if (s.has("loses " + part)) { const auto& o = s.of("loses " + part); const Part* p = solver.c.net.part(part); if ((p && (p->kind == 'v' || p->kind == 'i')) || o.v < 0) continue; all += o.v; by.push_back({&o, shown}); }
        std::sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.first->v > b.first->v; });
        for (const auto& [o, shown] : by) if (std::abs(o->v) > 1e-9 * std::abs(all)) facts.add("loses").s("   ", "of", shown).n("  watts ", "watts", o->v, "%.5g").off("off watts", o->off).n("  ", "share %", 100 * o->v / all, "%.3g").text("%").rank(o->v).say();
        for (const auto& [part, shown] : solver.loses) {
            if (!s.has("loses " + part)) continue;
            const Part* p = solver.c.net.part(part);
            const auto& o = s.of("loses " + part);
            if (((p && (p->kind == 'v' || p->kind == 'i')) || o.v < 0) && std::abs(o.v) > 1e-6 * std::abs(all)) facts.add("gives").s("   ", "of", shown).n("  watts ", "watts", -o.v, "%.5g").off("off watts", o.off).say();
        }
    }
    Limits limits(facts, solver.q.accepted);
    bool lacks = false;
    const auto off = [](const Solved::One& o) { return o.off; };
    for (const Measure& m : runs.measures) {
        const Solved::One& o = s.of(m.name);
        if (!o.why.empty()) { facts.add("missing").s(" ", "of", m.name).s("  why ", "why", o.why).must().say(); lacks = true; continue; }
        auto f = facts.add("meas");
        f.s("    ", "of", m.name).n("  ", "is", o.v, "%.6g").off("off", off(o));
        if (std::isfinite(o.when)) f.n("  at ", "at", o.when, "%.6g");
        f.say();
    }
    for (size_t k = 0; k < q.watch.size(); k++) {
        const std::string tag = "watch " + std::to_string(k), &of = q.watch[k].of;
        const char* const unit = unit_of(of);
        if (solver.rest()) { const auto& o = s.of(tag + ".rest"); facts.add("rest").s("    ", "of", of).n("  " + std::string(unit) + " ", unit, o.v, "%.7g").off("off", off(o)).say(); }
        if (runs.hertz && !Measures::of_heat(of)) {
            const auto at = [&](const char* which, double f) {
                const auto &o = s.of(tag + "." + which + " hertz"), &turn = s.of(tag + "." + which + " turn");
                facts.add("hertz").s("   ", "of", of).n("  at ", "at", f).n("  size ", "size", o.v, "%.6g").off("off size", off(o)).n("  db ", "db", 20 * std::log10(std::max(std::abs(o.v), 1e-300)), "%.4g").n("  degrees ", "degrees", turn.v, "%.4g").say();
            };
            at("low", runs.hertz->from);
            if (runs.hertz->to > runs.hertz->from) {
                at("high", runs.hertz->to);
                const auto &peak = s.of(tag + ".peak"), &drops = s.of(tag + ".drops");
                if (peak.when > runs.hertz->from * 1.001 && peak.when < runs.hertz->to * 0.999) facts.add("peak").s("    ", "of", of).n("  at ", "at", peak.when, "%.6g").n("  size ", "size", peak.v, "%.6g").off("off size", off(peak)).n("  db ", "db", 20 * std::log10(std::max(std::abs(peak.v), 1e-300)), "%.4g").say();
                if (drops.why.empty()) facts.add("drops").s("   ", "of", of).text("  3 db below its size at the lowest frequency").n(" at ", "at", drops.v, "%.6g").off("off at", off(drops)).say();
            }
        }
        if (runs.time) {
            const auto &high = s.of(tag + ".high"), &low = s.of(tag + ".low"), &end = s.of(tag + ".end"), &settles = solver.repeats() ? end : s.of(tag + ".settles");
            facts.add("time").s("    ", "of", of).n("  highest ", "highest", high.v, "%.6g").off("off highest", off(high)).n("  at ", "at highest", high.when, "%.4g").n("  lowest ", "lowest", low.v, "%.6g").off("off lowest", off(low)).n("  at ", "at lowest", low.when, "%.4g")
                .n("  ends at ", "ends", end.v, "%.6g").off("off ends", off(end)).say();
            bool again = false;
            if (solver.repeats()) {
                const auto &avg = s.of(tag + ".avg"), &pp = s.of(tag + ".pp"), &rms = s.of(tag + ".rms");
                facts.add("again").s("   ", "of", of).n("  every ", "every", solver.period).n("  average ", "average", avg.v, "%.6g").off("off average", avg.off).n("  ripple ", "ripple", pp.v, "%.4g").off("off ripple", pp.off).n("  rms ", "rms", rms.v, "%.6g").off("off rms", rms.off).say();
            } else if (solver.period > 0) {
                const auto &avg = s.of(tag + ".avg"), &pp = s.of(tag + ".pp"), &rms = s.of(tag + ".rms"), &avg4 = s.of(tag + ".avg4"), &pp4 = s.of(tag + ".pp4");
                const double size = std::max({std::abs(rms.v), pp.v, 1e-30}), moved = std::abs(avg.v - avg4.v), ripples = std::abs(pp.v - pp4.v);
                // (three periods earlier: a converter that swings at half of its clock does the same again after two and after four)
                again = moved <= 7.5e-4 * size + avg.off && ripples <= 0.02 * size + pp.off;
                if (again) facts.add("again").s("   ", "of", of).n("  every ", "every", solver.period).n("  average ", "average", avg.v, "%.6g").off("off average", std::max(off(avg), moved)).n("  ripple ", "ripple", pp.v, "%.4g").off("off ripple", std::max(off(pp), ripples)).n("  rms ", "rms", rms.v, "%.6g").off("off rms", std::max(off(rms), moved)).say();
                else facts.add("moves").s("   ", "of", of).n("  every ", "every", solver.period).n("  its average still changes by ", "changes %", 100 * moved / size, "%.2g").n("% and its ripple by ", "ripple changes %", 100 * ripples / size, "%.2g").text("% in 3 periods: the run is too short for an average or a ripple, or it swings at a part of its clock").say();
            }
            if (!solver.repeats() && settles.why.empty() && (solver.period == 0 || again)) facts.add("settled").s(" ", "of", of).n("  after ", "after", settles.v, "%.4g").off("off after", off(settles)).say();
        }
    }
    for (size_t k = 0; k < solver.q.limits.size(); k++) {
        const Asked::Limit& l = solver.q.limits[k];
        const std::string tag = "limit " + std::to_string(k);
        const auto judge = [&](const Solved::One& o, const char* what, Allowed a, const char* state) {
            if (leaves) { facts.add("missing").s(" ", "of", called(l)).text("  ").s("why ", "why", "it doesn't stay in the state that repeats: look at it over time").must().say(); lacks = true; return; }
            if (!o.why.empty()) { facts.add("missing").s(" ", "of", called(l)).s("  why ", "why", o.why).must().say(); lacks = true; return; }
            limits.judge(called(l), "", state, what, o.v, o.off, a, [&](auto& f) { if (!l.says.empty()) f.only("of", in_quotes(l.of)); if (l.after > 0) f.n("  after ", "after", l.after); if (const double lasts = solver.over(l); lasts > 0) f.n("  over ", "over seconds", lasts); if (std::isfinite(o.when)) f.n("  at ", "at", o.when, "%.4g"); });
        };
        if (solver.is_measure(l.of)) { const auto& o = s.of(small_letters(l.of)); if (l.high) judge(o, "is", {false, *l.high}, o.run.c_str()); if (l.low) judge(o, "is", {true, *l.low}, o.run.c_str()); }
        else if (runs.time) { if (l.high) judge(s.of(tag + ".high"), "highest", {false, *l.high}, "time"); if (l.low) judge(s.of(tag + ".low"), "lowest", {true, *l.low}, "time"); }
        else { const auto& o = s.of(tag + ".rest"); if (l.high) judge(o, unit_of(l.of), {false, *l.high}, "rest"); if (l.low) judge(o, unit_of(l.of), {true, *l.low}, "rest"); }
    }
    limits.leftovers();
    bool always = true;
    if (!q.vary.empty()) {
        Changed changed(files[0], solver.c, q.vary);
        changed.always = found;
        const Team team(threads);
        // A variant needn't be as exact as the answer: a hundredth of a percent is far less than any tolerance
        const double rough = std::max(s.certain, 1e-5), each = s.ms * std::pow(s.certain / rough, 0.25);
        const int variants = variants_for(q, each, threads);
        if (q.variants == 0 && variants < 1000) facts.add("note").s("    ", "text", "one takes " + printed("%.2g", each / 1000) + " s, so there are " + std::to_string(variants) + " variants and not 1000: `variants 1000` in the question asks for more").must().say();
        const Many m = many(changed, q, variants, rough, team, s.all.size());
        const size_t knobs = changed.knobs.size();
        for (const std::string& why : m.failed) facts.add("missing").s(" ", "of", "a variant").s("  why ", "why", why).must().say();
        if (m.lost) { facts.add("note").n("    ", "lost", m.lost).text(" variants had no answer: they count as not good").must().say(); always = false; }
        const auto with = [&](const std::vector<double>& u) { std::string t; for (size_t k = 0; k < knobs; k++) for (size_t i = 0; i < changed.knobs[k].what.size(); i++) t += (t.empty() ? "" : ", ") + changed.shown(changed.knobs[k].what[i]) + printed(" %.6g", changed.knobs[k].value(i, u[k])); return t; };
        // What each value is about, in words. Those that only help to tell whether something repeats stay out
        const auto about = [&](size_t j) -> std::pair<std::string, std::string> {
            const Solved::One& o = s.all[j];
            const size_t dot = o.name.find('.');
            static const std::map<std::string, std::string> kinds{{"rest", ""}, {"high", "highest"}, {"low", "lowest"}, {"end", "end"}, {"avg", "average"}, {"pp", "ripple"}, {"peak", "peak"}, {"drops", "3 db down at"}};
            if (o.name.starts_with("watch ")) { const auto f = kinds.find(o.name.substr(dot + 1)); return f == kinds.end() ? std::pair<std::string, std::string>{"", ""} : std::pair<std::string, std::string>{q.watch[size_t(std::stoi(o.name.substr(6)))].of, f->second}; }
            if (o.name.starts_with("limit ")) { const auto f = kinds.find(o.name.substr(dot + 1)); return {called(solver.q.limits[size_t(std::stoi(o.name.substr(6)))]), f == kinds.end() ? "" : f->second}; }
            return {o.name.starts_with("want ") ? "" : o.name, ""};
        };
        std::set<std::string> told;
        const auto tell = [&](size_t j) {
            const auto [of, kind] = about(j);
            if (of.empty() || !told.insert(of + "|" + kind).second || !std::isfinite(m.low[j].v)) return;
            double mean = 0, square = 0; int n = 0;
            for (const auto& v : m.v) if (std::isfinite(v[j])) { mean += v[j]; n++; }
            if (!n) return;
            mean /= n;
            for (const auto& v : m.v) if (std::isfinite(v[j])) square += (v[j] - mean) * (v[j] - mean);
            auto f = facts.add("spread");
            f.s("  ", "of", of); if (!kind.empty()) f.s("  ", "what", kind);
            f.n("  average ", "average", mean, "%.6g").n("  sigma ", "sigma", std::sqrt(square / n), "%.4g").n("  from ", "from", m.low[j].v, "%.6g").n(" to ", "to", m.high[j].v, "%.6g").say();
            for (const auto& [which, c] : {std::pair<const char*, const Many::Corner*>{"lowest", &m.low[j]}, {"highest", &m.high[j]}}) { auto w = facts.add("worst"); w.s("   ", "of", of); if (!kind.empty()) w.s("  ", "what", kind); w.n(std::string("  ") + which + " ", which, c->v, "%.6g").s("  with ", "with", with(c->u)).say(); }
            const std::vector<double> share = who_decides(m, j, knobs);
            std::vector<size_t> by(knobs);
            for (size_t k = 0; k < knobs; k++) by[k] = k;
            std::sort(by.begin(), by.end(), [&](size_t a, size_t b) { return share[a] > share[b]; });
            std::string t, list = "[";
            for (size_t k = 0; k < knobs; k++) { if (k < 5 && share[by[k]] >= 5e-4) t += (t.empty() ? "" : ", ") + changed.knobs[by[k]].name + printed(" %.3g%%", 100 * share[by[k]]); list += (k ? ",{" : "{") + std::string("\"what\":") + in_quotes(changed.knobs[by[k]].name) + ",\"share\":" + printed("%.4g", share[by[k]]) + "}"; }
            if (!t.empty()) { auto d = facts.add("decides"); d.s(" ", "of", of); if (!kind.empty()) d.s("  ", "what", kind); d.text("  " + t).only("by", list + "]").say(); }
        };
        for (size_t j = 0; j < s.all.size(); j++) tell(j);
        // Which values belong to a limit, and whether a variant keeps it
        struct Judged { size_t limit; std::vector<std::pair<size_t, Allowed>> by; };
        std::vector<Judged> judged;
        const auto index = [&](const std::string& n) { for (size_t j = 0; j < s.all.size(); j++) if (s.all[j].name == n) return j; throw std::runtime_error("nobody worked out " + n); };
        for (size_t k = 0; k < solver.q.limits.size(); k++) {
            const Asked::Limit& l = solver.q.limits[k];
            const std::string tag = "limit " + std::to_string(k), meas = small_letters(l.of);
            Judged g{k, {}};
            if (l.high) g.by.push_back({index(solver.is_measure(l.of) ? meas : runs.time ? tag + ".high" : tag + ".rest"), {false, *l.high}});
            if (l.low) g.by.push_back({index(solver.is_measure(l.of) ? meas : runs.time ? tag + ".low" : tag + ".rest"), {true, *l.low}});
            judged.push_back(std::move(g));
        }
        const auto keeps = [](const Judged& g, const std::vector<double>& v) { return std::all_of(g.by.begin(), g.by.end(), [&](const auto& b) { return b.second.above ? v[b.first] >= b.second.value : v[b.first] <= b.second.value; }); };
        const auto say_share = [&](const std::string& of, int good, bool corners, const Judged* g) {
            const Share r = share_of(good, int(m.v.size()));
            auto f = facts.add("share");
            f.s("   ", "of", of).n("  good ", "good %", 100. * good / double(m.v.size()), "%.4g").n("%  between ", "from %", 100 * r.low, "%.4g").n("% and ", "to %", 100 * r.high, "%.4g").n("%  of ", "variants", double(m.v.size())).text(" variants");
            if (g) { const Asked::Limit& l = solver.q.limits[g->limit]; if (l.low && l.high) f.n("  allowed ", "above", *l.low).n(" to ", "below", *l.high); else if (l.high) f.n("  allowed below ", "below", *l.high); else f.n("  allowed above ", "above", *l.low); }
            f.s("  ", "verdict", corners ? "always" : "not always").must().say();
        };
        std::map<size_t, std::unique_ptr<Many>> tightened;  // of each knob that somebody asks about: the same variants with that one ten times tighter
        int all_good = 0;
        for (const auto& v : m.v) all_good += std::all_of(judged.begin(), judged.end(), [&](const Judged& g) { return keeps(g, v); });
        for (const Judged& g : judged) {
            int good = 0;
            for (const auto& v : m.v) good += keeps(g, v);
            bool corners = m.lost == 0;
            for (const auto& b : g.by) corners &= b.second.above ? m.low[b.first].v >= b.second.value : m.high[b.first].v <= b.second.value;
            always &= corners;
            say_share(called(solver.q.limits[g.limit]), good, corners, &g);
            if (good == int(m.v.size()) || good == 0) continue;  // (where no board is good, it isn't the tolerances)
            // Where the money goes: the tolerance that decides most, ten times tighter
            std::vector<double> share(knobs);
            for (const auto& b : g.by) { const auto d = who_decides(m, b.first, knobs); for (size_t k = 0; k < knobs; k++) share[k] = std::max(share[k], d[k]); }
            const size_t top = size_t(std::max_element(share.begin(), share.end()) - share.begin());
            if (!(changed.knobs[top].part > 0)) continue;
            Changed tighter = changed;
            tighter.knobs[top].part /= 10;
            auto& kept = tightened[top];
            if (!kept) kept = std::make_unique<Many>(many(tighter, q, variants, rough, team, s.all.size()));
            const Many& t = *kept;
            int then = 0;
            for (const auto& v : t.v) then += keeps(g, v);
            facts.add("change").s("  ", "of", called(solver.q.limits[g.limit])).s("  ", "what", changed.knobs[top].name).n(" within ", "within %", 100 * tighter.knobs[top].part).n("% instead of ", "instead of %", 100 * changed.knobs[top].part).n("%: good ", "good %", 100. * then / double(t.v.size()), "%.4g").n("% instead of ", "now %", 100. * good / double(m.v.size()), "%.4g").text("%").say();
        }
        if (judged.size() > 1) { bool c = true; for (const Judged& g : judged) for (const auto& b : g.by) c &= b.second.above ? m.low[b.first].v >= b.second.value : m.high[b.first].v <= b.second.value; say_share("all limits together", all_good, c && m.lost == 0, nullptr); }
        if (!m.every) facts.add("note").s("    ", "text", "of " + std::to_string(knobs) + " tolerances not every corner was tried, only those to which the variants point").say();
    }
    if (!why.empty()) say_first(facts, files[0], solver, s, found, why, threads, every);
    // Far more volts than anything gives: then something lacks that would hold them
    double most = 0;
    for (const Part& p : solver.c.net.parts) if (p.kind == 'v' || p.kind == 'b') { most = std::max(most, std::abs(p.value)); if (p.kind == 'v') for (size_t i = p.wave.kind == Wave::Points ? 1 : 0; i < p.wave.a.size(); i += p.wave.kind == Wave::Points ? 2 : 1) if (p.wave.kind == Wave::Points || i < 2) most = std::max(most, std::abs(p.wave.a[i])); }
    if (most > 0 && std::abs(s.top.v) > 100 * most) facts.add("means").s("   Odd: ", "odd", "node " + solver.c.net.node_name(s.top.node) + " gets to " + with_unit(s.top.v, "V") + " at " + with_unit(s.top.when, "s") + ", and no supply gives more than " + with_unit(most, "V") + ". A coil does that when nothing takes its current over: is a diode the wrong way round, or is a part missing?").must().say();
    if (!s.enough) facts.add("note").s("    ", "text", "not everything is as certain as --certain asks for: see what each can be off").must().say();
    if (s.runs_off) facts.add("note").s("    ", "text", "this is a point of rest where nothing stays: the smallest push takes the circuit to another one, as with a latch that is neither on nor off. Say which one you mean with .nodeset V(node)=..., or with OFF behind a transistor").must().say();
    if (s.how == "switched on") facts.add("note").s("    ", "text", "no point of rest was found, as in a circuit with a clock of its own. So the run begins as on a bench: the supplies come on at 0 s, and nothing is charged yet").must().say();
    else if (s.how.size() && s.how != "at once") facts.add("note").s("    ", "text", "the circuit at rest was found " + s.how).say();
    if (picture_to.empty()) json();
    else if (!runs.time && !runs.hertz) { json(); facts.add("note").s("    ", "text", "no picture: this circuit is only looked at at rest. `time 1m` or `hertz 10 to 1meg` in the question makes curves").must().say(); }
    else json(curves_of(solver, s.certain));
    facts.out(); fflush(stdout);
    fprintf(stderr, "all %.1f ms | %d steps, each right to %g\n", std::chrono::duration<double, std::milli>(Clock::now() - t0).count(), s.steps, s.certain);
    return lacks ? 1 : always ? limits.code() : Limits::kBroken;
} catch (const std::exception& e) {
    return cant(e);
}
