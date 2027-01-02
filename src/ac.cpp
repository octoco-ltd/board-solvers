// ac.cpp: alternating current in the copper of a board: what a loop takes to drive, and where its current flows. What --help says is right below.
#include "ac/charges.hpp"
#include "ac/network.hpp"
#include "ac/picture.hpp"
#include "ac/supply.hpp"
#include "parts/limits.hpp"
#include "parts/answered.hpp"
#include "parts/look.hpp"
#include "ac/wanted.hpp"
#include "parts/facts.hpp"
#include "parts/around.hpp"
#include "parts/looks.hpp"
#include "parts/page.hpp"
#include "parts/shapes.hpp"
#include "parts/tool.hpp"
#include <chrono>
#include <numeric>

static const char* const kOptions = R"help(
ac board.kicad_pcb question.txt [--change] [--network board.sub] [--certain 1] [--cell 0.5] [--answer a.json] [--picture page.html] [--threads 6]
ac board.kicad_pcb --farads /SCK GND [--laminate 4.3] [--certain 1]      the capacitance between these nets (or the nets of these pins), and to all other copper round them
ac coil.txt question.txt --want 1e-5       which turns and width give a coil so many henries: the file has a question mark for them, coil L1 round turns ? outer 40 wide ? gap 0.2
  At the lowest hertz of the question. What is near the coil counts: metal behind it takes henries, and then more turns are tried than a coil alone would need; ferrite adds to them.

For boards much smaller than the wavelength: every current goes round in the copper, none through the air. It says so when the pins in the file lie more than a tenth of that apart.

--change: which capacitor or via helps most, and which can go. Works when each state drives one line with amps.
--network: a file for the copper between all pins of the question, as a subcircuit of resistors, coils and sources for any circuit program that reads SPICE. For the whole range of hertz, and at rest.
  The parts of the question aren't in it: they are for the circuit to add. The capacitance between the nets is, with --laminate or what the board says of its laminate, else er 4.3.
--certain: how far off the volts of what is driven may be, in percent. Cells get smaller where that needs it. From 0.3 to 20.
--cell: mm, the size to start with where nothing asks for smaller ones. Without it 0.5, and up to 2 on a large board.
--answer: a file for everything below as JSON: {"board": ..., "question": ..., "states": [...], "layers": [...], "facts": [{"fact": "seen", "from": "U1.3", "to": "U1.4", "hertz": 1e6, "ohms": 0.0123, ...}, ...]}
--picture: an interactive 3D view for the browser, in one file: amplitude, direction and phase of the current on every layer, for each state and frequency. Not with --farads or --want. To get a PNG image of it without a browser: build/show page.html still.png (src/show.cpp).

--all: every line of the answer. Without it no more than fit on a screen: those that matter most.
--check: what it reads, what it takes for granted, what is missing and between how many seconds the answer will take. Solves nothing.
--anyway: an answer also where nobody can vouch for it. Without it that is "can't tell", and the program ends with 1: copper of a net in the question that the file has and the program can't use (zones that hold nothing, tracks on a layer that isn't there), or
  pins more than a tenth of a wavelength apart.

It ends with 0, or 1 when it can't give an answer (it says why), 2 when it was called in a wrong way, 3 when something isn't within a limit of the question.
More: --help question (what the question file can hold), --help shapes (copper from its measures, such as a coil), --help answer (what each line means).
)help";
static const char* const kAnswer = R"help(
The answer goes to standard output, one line for each fact:
by    ac  source 7e30949c7ee22df1  board 41cc5e4017d9734e  question a4d2f63a728b3bae  passed the exam
means  U1.3 to U1.4: takes 1 A out of /VDD and gives it back into /GND
seen  U1.3 to U1.4  state on  hertz 1e+06  ohms 0.0123  off by at most 0.0004  henries 2.31e-09  off by at most 3e-11  size 0.019  degrees 49.7
meter U5.1 to U5.3  state on  hertz 1e+06  volts 0.0021  off by at most 6.1e-05  degrees 88
part  C5.1 to C5.2  state on  hertz 1e+06  amps 0.62  degrees -3  volts 0.0098
back  net GND  state on  hertz 1e+06  half within 0.43 mm of /SCK  off by at most 0.09  90% within 2.1 mm  off by at most 0.6
The current of a part enters evenly over its pad, or at the end of its leg, whatever a line with pads says.
pair  TX.1 to TX.2 with RX.1 to RX.2  hertz 1.28e+05  henries 1.664e-05  off by at most 3.1e-07  coupling 0.743  off by at most 0.02  link 73.43%  off by at most 1.9%  load 9.746  farads 4.782e-08 and 9.979e-08
change U1.3 to U1.4  state on  hertz 1e+07  part C4.1 to C4.2  size 0.3995  with two 0.349 (-12.6%)  without 0.864 (+116%)
change U1.3 to U1.4  state on  hertz 1e+07  via of GND at 12.4 8.1  size 0.3995  with two 0.391 (-2.1%)  without 0.44 (+10.1%)
spare  C7.1 to C7.2  state on  hertz 1e+07  size 0.3995  without 0.401 (+0.4%), and less at the other frequencies
choice turns 9  wide 0.83  henries 1.003e-05  off by at most 1.4e-07  ohms 0.112  off by at most 0.003  hertz 1e+05  q 56.2  off by at most 2.2  coil L1 round turns 9 outer 40 wide 0.83 gap 0.2      the least ohms first
farads /SCK to GND  farads 1.234e-12  off by at most 1.9e-14
farads /SCK to all other copper  farads 3.1e-13  off by at most 1.9e-14      when it is at one voltage: for a signal, a plane and other nets are that
network board.sub  pins 8  of 2 pieces of copper  hertz 3e+05 to 1e+07  lines 550  the network itself off by at most 0.074%  volts off by at most 1.4%  farads off by at most 1.9%
change: the size of what is driven when a part, or a via, gets a second one of its kind beside it, or is taken away. For each frequency the three parts and the via that matter most, the best first.
A second via is one that lies three drills away, and 0.6 mm at least. It brings more than is said here, as the current then also spreads out less in the planes. Near a resonance a capacitor less can be better.
pair: two lines with amps, each alone in a state of its own. henries: what the one induces in the other; coupling: as a part of the most there can be. link: how much of the power can come across at best, when
both sides resonate, with these farads in a row with each, into a load of so many ohms.
ohms and henries are what the copper and all parts together put in the way of that current. When a capacitor wins it says farads instead of henries.
degrees: how far it runs ahead of the current that is driven. volts are what a meter shows whose leads leave the board at right angles.
back: how close to the wire its current comes back in the large copper: half of it (amps times millimetres) flows no further aside than that.
It exits 1, with the reason, when it can't give an answer.
limit U1.1 to U1.2  state on  ohms 0.0312  off by at most 0.0011  at hertz 3.18e+06  dip 0.05 for a jump of 2  allowed below 0.025  room -24.8%  broken     at the frequency where it is most
over  U1.1 to U1.2  state on  ohms above 0.025  from hertz 2.9e+06 to 3.5e+06
peak  U1.1 to U1.2  state on  hertz 3.18e+06  size 0.0312  off by at most 0.0011  room -24.8%  the coil of C1.1 against the farads of C2.1
hit   U1.1 to U1.2  state on  the peak at hertz 3.18e+06 by 8 times 4e+05
kept, broken, or can't tell: nearer than it can be off. peak: where the coil of one part swings with the farads of another. hit: the lowest multiple of a converter's frequency that falls on it. Chips that
draw in the same state count together: each sees its own volts for each of its own amps.
by: a fingerprint of the program's source, of the board and of the question: two answers with the same three are the same. "changed since it passed the exam": somebody changed this solver, so check it with exam/run first.
means: your question in the program's words, every line of it with --all or --check. Is that what you meant? "Odd" stands where it may not be.
)help";

using Clock = std::chrono::steady_clock;
using C = std::complex<double>;
constexpr double pi = 3.14159265358979323846;
static double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }
static double degrees(C v) { return std::abs(v) > 0 ? std::arg(v) * 180 / pi : 0; }

struct Box { Vec low{1e30, 1e30}, high{-1e30, -1e30}; };
static Box box(const Pad& p) {
    Box all;
    for (const Shape& s : p.shapes) for (Vec v : s.at) { all.low = {std::min(all.low.x, v.x - s.r), std::min(all.low.y, v.y - s.r)}; all.high = {std::max(all.high.x, v.x + s.r), std::max(all.high.y, v.y + s.r)}; }
    return all;
}

// How far from the wires the current of a net flows: at so many millimetres or less for each part of its amps times millimetres, and how far off that can be: what a cell carries lies anywhere in it, and how much that
// is can be a few percent off, which far out, where little flows, is a wide strip
struct Aside { double at, off; };
static constexpr double kShare = 0.05;
static std::vector<Aside> aside(const Board& b, const Alternating& s, const Alternating::Answer& a, size_t state, int net, const std::vector<int>& wires, const std::vector<double>& parts) {
    std::vector<const Shape*> lines;
    for (const Copper& c : b.copper) if (c.shape.at.size() == 2 && std::find(wires.begin(), wires.end(), c.net) != wires.end()) lines.push_back(&c.shape);
    struct Flow { double from, to, much; };
    std::vector<Flow> flows;
    double all = 0, most = 0;
    for (size_t i = 0; i < s.cells.size(); i++) if (const Alternating::Cell& c = s.cells[i]; c.net == net) {
        const Vec m{c.x + c.side / 2, c.y + c.side / 2};
        double least = 1e30;
        for (const Shape* l : lines) {
            const Vec d = l->at[1] - l->at[0], q = m - l->at[0];
            const double t = std::clamp((q.x * d.x + q.y * d.y) / std::max(1e-12, d.x * d.x + d.y * d.y), 0., 1.);
            least = std::min(least, length(q - d * t));
        }
        const C* k = &a.amps[state][i * size_t(a.values)];
        const double flow = std::sqrt(std::norm(k[0]) + std::norm(k[1])) * c.full * c.side * c.side;
        flows.push_back({std::max(0., least - c.side / 2), least + c.side / 2, flow}); all += flow; most = std::max(most, least + c.side / 2);
    }
    const auto within = [&](double x) { double sum = 0; for (const Flow& f : flows) sum += f.much * std::clamp((x - f.from) / (f.to - f.from), 0., 1.); return sum; };
    const auto where = [&](double part) { double low = 0, high = most; for (int k = 0; k < 30; k++) { const double mid = (low + high) / 2; (within(mid) < part * all ? low : high) = mid; } return (low + high) / 2; };
    std::vector<Aside> at;
    for (const double part : parts) {
        const double x = where(part);
        double wide = 0, here = 0;  // the cells there
        for (const Flow& f : flows) if (x >= f.from && x <= f.to) { wide += f.much * (f.to - f.from); here += f.much; }
        at.push_back({x, (where(std::min(0.995, part + kShare)) - where(part - kShare)) / 2 + (here > 0 ? wide / here / 4 : 0)});
    }
    return at;
}

// The best that can come across between two coils, whatever is put behind the second: which part of what goes in, the load for that, and what the first one then sees. `across`: volts at the one for 1 A in
// the other; its ohms are the heat that both currents make together in the same copper. With i the current of the second for 1 A in the first, what arrives is -Re(across i*) - Re(other) |i|^2 and
// what goes in Re(own + across i). At the best i neither gains on the other. (The usual formula, coupling squared times both Q, leaves the ohms of `across` out.)
struct Best { double arrives; C load, seen; };
static Best best_link(C own, C other, C across) {
    const double kq2 = std::norm(across) / (own.real() * other.real() - across.real() * across.real()), root = std::sqrt(1 + kq2), arrives = kq2 / ((1 + root) * (1 + root));
    const C i = C(-across.real() * (1 + arrives), -across.imag() * (1 - arrives)) / (2 * other.real());
    return {arrives, -across / i - other, own + across * i};
}

// The answer as JSON but for its last brace, as dc has it. `files`: the board, and the question where there is one. Without `b` there are no layers to tell of
static std::string as_json(const std::vector<std::string>& files, const Board* b, const Loads& l, const Facts& facts) {
    const auto name = [](const std::string& path) { return in_quotes(path.substr(path.find_last_of('/') + 1)); };
    std::string all = "{\"board\":" + name(files[0]) + (files.size() > 1 ? ",\"question\":" + name(files[1]) : "") + ",\"states\":[";
    for (size_t s = 0; s < l.states.size(); s++) all += (s ? "," : "") + in_quotes(l.states[s]);
    all += "]";
    if (b) {
        all += ",\"layers\":[";
        for (size_t i = 0; i < b->layers.size(); i++) all += std::string(i ? "," : "") + "{\"layer\":" + in_quotes(b->layers[i]) + ",\"mm\":" + printed("%.4g", b->thick[i]) + "}";
        all += "]";
    }
    all += ",\"facts\":[";
    for (size_t i = 0; i < facts.all.size(); i++) all += (i ? ",\n" : "\n") + facts.all[i];
    return all + "\n]";
}

// How long it will take: measured with one and with four frequencies on eleven boards from 4 to 12 layers, 1 to 112 s and 2 to 238 s. Most of that hangs on how many rounds it needs, and nobody knows that before
static void how_long(Facts& facts, const Board& b, const Loads& l, const std::vector<Posed>& questions, bool network) {
    double all = 0, times = 0;
    for (size_t i = 0; i < questions.size(); i++) {
        const Posed& q = questions[i];
        double edge = 0;
        for (const Driven& d : q.asked.nets) for (const Copper& c : b.copper) if (d.net >= 0 && c.net == d.net) for (size_t i = 0, j = c.shape.at.size() - 1; i < c.shape.at.size(); j = i++) edge += length(c.shape.at[i] - c.shape.at[j]);
        const double copper = 1 + 5e-4 * edge, more = (l.limits.empty() ? 0 : 1) + (network && i == 0 ? 1 : 0);  // a limit and --network each take the copper between all pins, with a current through every one
        all += copper * (double(q.asked.nets[0].amps.size()) + more * std::max(2., double(q.pins.size()) / 4));
        times += 1 + more;
    }
    const bool several = l.hertz.size() > 1;
    // Two wide pieces of copper close together can need as many cells as a whole board
    takes_about(facts, all / 20 * (several ? 2 : 1), std::clamp(all * (several ? 17 : 4), 100., 300. * times * std::max(1., double(l.hertz.size()) / 4)));
}

// Copper only, no waves: in laminate a wave runs 1.5e11 mm in a second, and where the pins lie more than a tenth of its length apart nobody can vouch for the answer
static constexpr double kWave = 1.5e11, kTenth = 0.1;
static double across_pins(const Board& b, const std::vector<Posed>& questions) {  // mm
    Vec low{1e30, 1e30}, high{-1e30, -1e30};
    for (const Posed& q : questions) for (const Driven& d : q.asked.nets) for (const Terminal& t : d.pins) for (int i : t.pads) { const Box p = box(b.pads[size_t(i)]); low = {std::min(low.x, p.low.x), std::min(low.y, p.low.y)}; high = {std::max(high.x, p.high.x), std::max(high.y, p.high.y)}; }
    return low.x > high.x ? 0 : length(high - low);
}

struct Looked {
    std::vector<std::string> why;       // why it can't be had, as far as that shows before anything is solved
    std::vector<Posed> questions;
    Posed network;                      // what --network is asked of
    std::vector<std::string> left_out;  // lines of the question whose pins it can't have
};
// --check says all of the reasons and the run stops at the first, so the two can't differ. `found`: all pins are there, so the copper can be looked at too
static Looked look_at(const Board& b, const Loads& l, bool network, bool found, bool anyway, Team& team) {
    Looked all;
    std::vector<std::string>& why = all.why;
    if (!anyway) why = cant_vouch(b, l);
    for (const Loads::Limit& q : l.limits) {
        if (q.what != "ohms") why.push_back("limit " + q.from + (q.to.empty() ? "" : " " + q.to) + " " + q.what + ": that is one for direct current. For alternating current: ohms 0.025, or dip 0.05 jump 2");
        else if (std::none_of(l.parts.begin(), l.parts.end(), [&](const Part& p) { return p.kind == Part::amps && p.from == q.from && p.to == q.to && std::any_of(p.value.begin(), p.value.end(), [](double v) { return v != 0; }); }))
            why.push_back("limit " + q.from + " " + q.to + ": it needs a line " + q.from + " " + q.to + " amps 1, which says that the chip takes its current there");
    }
    if (!l.switching.empty() && l.limits.empty()) why.push_back("switching needs a limit: limit U1.1 U1.2 ohms 0.025");
    if (!l.limits.empty() && !l.hertz.empty() && Network::too_narrow(l.hertz)) why.push_back("a limit is judged over a range of frequencies, the last 3 times the first or more: hertz 1e5 to 1e8");
    else if (network && !l.hertz.empty() && Network::too_narrow(l.hertz)) why.push_back("a network needs a range of frequencies: hertz 1e5 to 1e8");
    if (found) try {
        all.questions = Poser(b, l, team).all();
        if (const double far = across_pins(b, all.questions); !anyway && !l.hertz.empty() && far * l.hertz.back() > kTenth * kWave)
            why.push_back("can't tell above " + printed("%.2g", kTenth * kWave / far * 0.99) + " Hz: there these pins lie more than a tenth of a wavelength apart, and part of the current goes through the laminate and the air. Ask for lower frequencies, or --anyway for what the copper alone does");
        if (network) {
            // The network has the pins of every line in it, also of a part that is open: what that does is for the circuit to say. A pin on no net can't be in it
            Loads closed = l;
            const Pins pins(b);
            for (Part& p : closed.parts) if (p.kind == Part::ohms) try {
                for (const std::string& end : {p.from, p.to}) if (end[0] != '@') for (const Terminal& t : pins.of(end)) pins.net(t);
                p.value.assign(p.value.size(), 1.0);
            } catch (const std::exception& e) { all.left_out.push_back("--network leaves out " + p.from + " " + p.to + ", which is open: " + e.what()); }
            all.network = Poser(b, closed, team).all().front();
        }
        for (size_t i = 0; i < all.questions.size(); i++) {
            const Posed& q = all.questions[i];
            // A current without a way back shows once the copper is cut into cells. Copper that only feels the others has no say in that. Large ones are quick, and where they find a way there is one; but a thin
            // track can slip through them, so when they find none, those decide that the solver begins with
            Asked driven = q.asked;
            std::erase_if(driven.nets, [](const Driven& d) { return d.pins.empty(); });
            try { const Alternating rough(b, driven.nets, 2, [](int, int, Vec) { return 16.; }, team, 4, q.asked.parts); }
            catch (const std::exception&) { double size; std::shared_ptr<Sizes> sizes; first_cells(b, driven, team, 0, size, sizes); }
            // A network needs two pins that copper joins. There can be none only where the parts alone lead every current back: only then is it worth a second look
            std::vector<int> group(q.pins.size());
            std::iota(group.begin(), group.end(), 0);
            const auto root = [&](int p) { while (group[size_t(p)] != p) p = group[size_t(p)] = group[size_t(group[size_t(p)])]; return p; };
            for (const Posed::Way& w : q.parts) group[size_t(root(w.from))] = root(w.to);
            if (Network::too_narrow(l.hertz) || !std::all_of(q.drives.begin(), q.drives.end(), [&](const Posed::Way& d) { return root(d.from) == root(d.to); })) continue;
            if (!l.limits.empty()) Network::ready(b, q, team);
            if (network && i == 0) Network::ready(b, all.network, team);
        }
    } catch (const std::exception& e) { why.push_back(e.what()); }
    return all;
}

int main(int argc, char** argv) try {
    if (helped(argc, argv, {{"options", kOptions}, {"question", kQuestion}, {"shapes", kShapes}, {"answer", kAnswer}})) return 0;
    Called to("ac", argc, argv);
    const double certain = to.number("--certain", 1, 0.3, 20) / 100, cell = to.number("--cell", 0, 0.05, 5);
    const int threads = int(to.number("--threads", cores(), 1, 256, true));
    const std::string answer_to = to.text("--answer", "a file"), picture_to = to.text("--picture", "a file"), network_to = to.text("--network", "a file");
    const bool change = to.flag("--change"), every = to.flag("--all"), check = to.flag("--check"), anyway = to.flag("--anyway");
    const std::vector<std::string> charged = to.several("--farads", "the nets, or pins of them,");
    double er = to.number("--laminate", 0, 1, 100);
    const double want = to.number("--want", 0, 1e-12, 1);
    const std::vector<std::string> files = to.rest(charged.empty() ? 2 : 1, "ac board.kicad_pcb question.txt [--check] [--change] [--answer a.json] [--picture page.html] ...");
    if (check && (!charged.empty() || want > 0)) to.say("--check looks at a question: there is none to look at with --farads, and with --want leave it out and check the question alone");
    if (to.wrong()) return 2;
    if (!picture_to.empty() && (!charged.empty() || want > 0)) { fputs("ac: --picture shows where the current of a question flows: there is none with --farads or --want\n", stderr); return 2; }
    if (const std::string to = written_twice({answer_to, network_to, picture_to}); !to.empty()) { fprintf(stderr, "ac: %s would be written twice, the second over the first: give --answer, --network and --picture a file each\n", to.c_str()); return 2; }
    for (const std::string& to : {answer_to, network_to, picture_to}) if (!to.empty()) may_write(to, files);  // before the long work, not after it
    answer_file() = answer_to;
    const auto t0 = Clock::now();
    const auto on_a_screen = [&](Facts& facts) { if (!every) facts.screen(kScreen, {"limit", "meter", "over", "hit", "seen", "change", "spare", "choice", "pair", "farads", "network", "peak", "note", "means", "part", "back"}); };
    if (!charged.empty()) {
        const std::string text = read(files[0]);
        const Board b = read_board(text);
        Team team(threads);
        Facts facts;
        on_a_screen(facts);
        answered_by(facts, "ac", text, "");
        std::vector<int> nets;
        for (const std::string& name : charged) {
            int n = int(std::find(b.nets.begin(), b.nets.end(), name) - b.nets.begin());
            if (n == int(b.nets.size())) { n = 0; for (const Pad& p : b.pads) if (p.name == name) n = p.net; }  // a pin does too
            if (n <= 0) {
                std::vector<std::string> names(b.nets.begin() + 1, b.nets.end());
                throw std::runtime_error("the board has no net and no pin " + name + (names.empty() ? "" : ". Nearest to that: " + some_of(like(name, names))));
            }
            if (std::find(nets.begin(), nets.end(), n) == nets.end()) nets.push_back(n);
        }
        if (!anyway) for (const Board::Doubt& d : b.doubts) if (d.nets.size() == 1 && std::find(nets.begin(), nets.end(), d.nets[0]) != nets.end()) throw std::runtime_error("can't tell: " + d.why + ". Or --anyway, if that is as it should be");
        if (!(er > 0)) er = b.laminate;
        if (!(er > 0)) { er = 4.3; facts.add("note").s("  ", "text", "neither the board nor --laminate says how the laminate takes charge: er 4.3, as for usual FR-4").say(); }
        const Charges all(b, nets, er, team, certain);
        const size_t many = all.names.size();
        for (size_t i = 0; i < many; i++) for (size_t j = i + 1; j < many; j++) if (all.turn[i] || all.turn[j])
            facts.add("farads").s(" ", "from", all.names[i]).s(" to ", "to", all.names[j]).n("  farads ", "farads", std::max(0.0, all.farads[i * many + j]), "%.4g").off("off farads", all.off * (!all.turn[i] ? all.farads[j * many + j] : !all.turn[j] ? all.farads[i * many + i] : std::min(all.farads[i * many + i], all.farads[j * many + j]))).say();
        if (!answer_to.empty()) write(answer_to, as_json(files, &b, {}, facts) + "}\n", files);
        facts.out(); fflush(stdout);
        fprintf(stderr, "all %.1f ms | %zu cells\n", ms(t0, Clock::now()), all.cells);
        return 0;
    }
    const Loads l = read_loads(files[1]);
    // A frequency is printed with four digits, or with as many more as it takes that it differs from every other one of the question. A peak, which is found, with one more at least
    std::vector<double> asked = l.hertz;
    asked.insert(asked.end(), l.switching.begin(), l.switching.end());
    const auto hz = [&](double v, int least = 4) { return apart_from(asked, v, least); };
    if (want > 0) {
        Team team(threads);
        Facts facts;
        on_a_screen(facts);
        answered_by(facts, "ac", read(files[0]), read(files[1]));
        for (const Choice& c : Wanted(read(files[0]), l, team).all(want, certain))
            facts.add("choice").n(" turns ", "turns", c.turns, "%.6g").n("  wide ", "wide", c.wide, "%.6g").n("  henries ", "henries", c.henries, "%.4g").off("off henries", c.off).n("  ohms ", "ohms", c.ohms, "%.4g").off("off ohms", c.off_ohms).n("  hertz ", "hertz", c.hertz, hz(c.hertz).c_str()).n("  q ", "q", 2 * pi * c.hertz * c.henries / c.ohms, "%.3g").off("off q", 2 * pi * c.hertz * c.henries / c.ohms * (c.off / c.henries + c.off_ohms / c.ohms)).s("  ", "line", c.line).say();
        if (!answer_to.empty()) write(answer_to, as_json(files, nullptr, l, facts) + "}\n", files);
        facts.out(); fflush(stdout);
        fprintf(stderr, "all %.1f ms\n", ms(t0, Clock::now()));
        return 0;
    }
    const std::string board_text = read(files[0]);
    Board b = read_board(board_text);
    if (l.plating > 0) b.plating = l.plating;
    if (l.legs > 0) b.legs = l.legs;
    Team team(threads);
    if (check) {
        Facts facts;
        answered_by(facts, "ac", board_text, read(files[1]));
        bool good = look(b, l, true, facts);
        const Looked looked = look_at(b, l, !network_to.empty(), good, anyway, team);
        for (const std::string& why : looked.why) { good = false; facts.add("missing").s("  ", "why", why).say(); }
        for (const std::string& line : looked.left_out) facts.add("note").s("  ", "text", line).say();
        if (good) how_long(facts, b, l, looked.questions, !network_to.empty());
        if (!answer_to.empty()) write(answer_to, as_json(files, &b, l, facts) + "}\n", files);
        return good ? 0 : 1;
    }
    // The metal of a part on its pad has a field of its own, like any copper. So the current enters evenly over the pad, and not at its near edge as for direct current
    const Looked looked = look_at(b, l, !network_to.empty(), true, anyway, team);
    if (!looked.why.empty()) throw std::runtime_error(looked.why[0]);
    const std::vector<Posed>& questions = looked.questions;
    Facts facts;
    on_a_screen(facts);
    answered_by(facts, "ac", board_text, read(files[1]));
    for (const std::string& r : b.remarks) facts.add("note").s("  ", "text", r).say();
    say_meant(facts, b, l, true);
    if (const double top = l.hertz.back(), waves = across_pins(b, questions) * top / kWave; waves > kTenth) {
        const std::string then = " of a wavelength apart: more than a tenth, so part of the current goes through the laminate and the air, and that isn't in this answer";
        facts.add("note").n("  at ", "hertz", top, hz(top).c_str()).n(" Hz these pins lie ", "wavelengths", waves, "%.2g").text(then).only("text", in_quotes("at " + printed(hz(top).c_str(), top) + " Hz these pins lie " + printed("%.2g", waves) + then)).say();
    }
    size_t cells = 0;
    Limits limits(facts, l.accepted);
    if (!network_to.empty()) {
        Network net(b, looked.network, team, certain, cell, 5e-3, true);
        for (const std::string& line : looked.left_out) facts.add("note").s("  ", "text", line).say();
        const double laminate = er > 0 ? er : b.laminate > 0 ? b.laminate : 4.3;
        net.charge(b, laminate, team, std::max(certain, 0.02));
        std::string name;
        for (char c : network_to.substr(network_to.find_last_of('/') + 1)) { if (c == '.') break; name += isalnum((unsigned char)c) ? c : '_'; }
        const std::string all = net.spice(name.empty() || !isalpha((unsigned char)name[0]) ? "board" + name : name);
        write(network_to, all, files);
        facts.add("network").s(" ", "file", network_to).n("  pins ", "pins", double(net.pins.size())).n("  of ", "pieces", net.pieces).text(" pieces of copper").n("  hertz ", "from hertz", net.hertz[net.first], hz(net.hertz[net.first]).c_str()).n(" to ", "to hertz", net.hertz.back(), hz(net.hertz.back()).c_str())
            .n("  lines ", "lines", double(std::count(all.begin(), all.end(), '\n'))).n("  the network itself off by at most ", "network off by at most %", std::max(0.01, 100 * net.off), "%.2g").text("%").n("  volts off by at most ", "volts off by at most %", 100 * net.unsure, "%.2g").text("%").n("  farads off by at most ", "farads off by at most %", 100 * net.charge_off, "%.2g").text("%").say();
        cells += net.cells;
    }
    std::set<int> planes;  // nets with an area
    for (const Copper& c : b.copper) if (large(c.shape)) planes.insert(c.net);
    // The picture: of the copper of all questions, and in it each state at each frequency. No more points than make a page as large as one of dc
    std::vector<int> drawn;  // the nets in it
    for (const Posed& q : questions) for (const Driven& d : q.asked.nets) if (d.net >= 0 && std::find(drawn.begin(), drawn.end(), d.net) == drawn.end()) drawn.push_back(d.net);
    std::optional<Drawing> picture;
    if (!picture_to.empty()) picture.emplace(b, drawn, l.states.size() * l.hertz.size(), false, 3e6);
    std::set<std::string> told;  // notes that go for several questions: once
    for (const Posed& q : questions) {
        const Sure got = alternating(b, q.asked, team, certain, cell);
        cells += got.solver->cells.size();
        const size_t states = q.states.size(), all_states = q.asked.nets[0].amps.size();
        if (picture) {
            std::vector<int> shown;
            for (const Driven& d : q.asked.nets) shown.push_back(int(std::find(drawn.begin(), drawn.end(), d.net) - drawn.begin()));
            std::vector<size_t> first;
            for (size_t s : q.states) first.push_back(s * l.hertz.size());
            draw(*picture, b, *got.solver, q.asked.nets, shown, got.at, first);
            // The same through the parts, and through what drives it all
            const Pins pins(b);
            const auto hop = [&](size_t part, const auto& amps) {
                const Part& p = l.parts[part];
                const auto from = place_of(pins, b, p.from), to = place_of(pins, b, p.to);
                if (!from || !to) return;
                auto it = std::find_if(picture->hops.begin(), picture->hops.end(), [&](const Hop& h) { return h.from == p.from && h.to == p.to; });
                const size_t all = l.states.size() * l.hertz.size();
                if (it == picture->hops.end()) it = picture->hops.insert(it, {p.from, p.to, from->at, to->at, from->layer, to->layer, std::vector<double>(all, 0), std::vector<double>(all, 0)});
                for (size_t s = 0; s < states; s++) for (size_t f = 0; f < l.hertz.size(); f++) {
                    const Drawing::Swing w = Drawing::swing(amps(s, f), 0);
                    it->amps[first[s] + f] = w.x; it->ahead[first[s] + f] = w.ahead;
                }
            };
            for (size_t k = 0; k < q.parts.size(); k++) if (q.parts[k].part != Posed::npos) hop(q.parts[k].part, [&](size_t s, size_t f) { return got.at[f].through[s][k]; });
            for (const Posed::Way& d : q.drives) hop(d.part, [&](size_t s, size_t) { return C(l.parts[d.part].value[q.states[s]]); });
        }
        for (size_t s = 0; s < states; s++) for (size_t f = 0; f < l.hertz.size(); f++) {
            const Alternating::Answer& a = got.at[f];
            const std::string& state = l.states[q.states[s]];
            const double w = 2 * pi * l.hertz[f];
            const auto line = [&](const char* kind, const char* gap, const std::string& from, const std::string& to) {
                auto fact = facts.add(kind);
                fact.s(gap, "from", from).s(" to ", "to", to).s("  state ", "state", state).n("  hertz ", "hertz", l.hertz[f], hz(l.hertz[f]).c_str());
                return fact;
            };
            for (size_t k = 0; k < q.drives.size(); k++) {
                const Posed::Way& d = q.drives[k];
                const Part& p = l.parts[d.part];
                const double amps = p.value[q.states[s]];
                const C volts = a.volts[s][size_t(d.from)] - a.volts[s][size_t(d.to)];
                if (amps == 0) {  // from both states together: the volts in one place are off by what is left over in the one solution, these only by that times what is left over in the other
                    const Posed::Meter& m = q.meters[k];
                    const C shows = -a.ohm[s * all_states + m.state] / m.amps;
                    line("meter", " ", p.from, p.to).n("  volts ", "volts", std::abs(shows), "%.4g").off("off volts", got.off_across[f][q.asked.pair(s, m.state)] / std::abs(m.amps)).n("  degrees ", "degrees", degrees(shows), "%.1f").only("amps", "0").say();
                    continue;
                }
                const bool alone = std::count_if(q.drives.begin(), q.drives.end(), [&](const Posed::Way& o) { return l.parts[o.part].value[q.states[s]] != 0; }) == 1 && l.rows.empty();
                const C z = alone ? a.ohm[s * all_states + s] / (amps * amps) : -volts / amps;
                // With several drives the doubt is that of all of them together
                const double off_ohms = got.off[f][s].ohms / (amps * amps), off_x = got.off[f][s].reactance / (amps * amps);
                auto fact = line("seen", "  ", p.from, p.to);
                fact.n("  ohms ", "ohms", z.real(), "%.5g").off("off ohms", off_ohms);
                if (z.imag() >= 0) fact.n("  henries ", "henries", z.imag() / w, "%.5g").off("off henries", off_x / w);
                else fact.n("  farads ", "farads", -1 / (w * z.imag()), "%.5g").off("off farads", off_x / (w * z.imag() * z.imag()));
                fact.n("  size ", "size", std::abs(z), "%.4g").only("off size", printed("%.2g", std::hypot(off_ohms, off_x))).n("  degrees ", "degrees", degrees(z), "%.1f").only("amps", printed("%.6g", amps)).say();  // the amps that the question gave: for compare
            }
            // How far off the amps of a part can be. A part that shares a current sits behind some copper z of its own, so they are off by dz over the ohms of that way, and by what the volts over it are off.
            // The ohms of the way are those volts over the amps; and what the copper does to all currents together, whose doubt is known, has amps x amps x dz of each way in it. So: that doubt over the volts at
            // the pins, for 1 A there and for the amps of the part. Where parts swing with each other those are many times what is driven, and so is the doubt
            double driven = 0;
            for (const Posed::Way& o : q.drives) driven += std::abs(l.parts[o.part].value[q.states[s]]);
            for (const auto& r : l.rows) driven += std::abs(r.amps[q.states[s]]) / 2;
            const double whole = std::abs(a.ohm[s * all_states + s]), unsure = whole > 0 ? std::hypot(got.off[f][s].ohms, got.off[f][s].reactance) / whole : INFINITY;
            for (size_t k = 0; k < q.parts.size(); k++) if (q.parts[k].part != Posed::npos) {
                const Part& p = l.parts[q.parts[k].part];
                const C i = a.through[s][k], ohms = q.asked.ohms(l.hertz[f])[k], v = i * ohms;
                const double off = unsure * (driven + std::abs(i));
                line("part", "  ", p.from, p.to).n("  amps ", "amps", std::abs(i), "%.4g").off("off amps", off).n("  degrees ", "degrees", degrees(i), "%.1f").n("  volts ", "volts", std::abs(v), "%.4g").off("off volts", off * std::abs(ohms)).say();
            }
            // Where the current comes back is measured from the tracks of the driven wires, and a wire may be drawn without any
            std::vector<int> wires; std::string names, bare;
            for (const Driven& d : q.asked.nets) if (d.net >= 0 && !d.pins.empty() && !planes.contains(d.net)) {
                wires.push_back(d.net); names += (names.empty() ? "" : " and ") + b.nets[size_t(d.net)];
                if (std::none_of(b.copper.begin(), b.copper.end(), [&](const Copper& c) { return c.net == d.net && c.shape.at.size() == 2; })) bare += (bare.empty() ? "" : " and ") + b.nets[size_t(d.net)];
            }
            if (!bare.empty() && std::any_of(q.asked.nets.begin(), q.asked.nets.end(), [&](const Driven& d) { return d.net >= 0 && planes.contains(d.net); })) {
                if (told.insert(bare).second) facts.add("note").s("  ", "text", "no back line, how close to the wire the current comes back: it is measured from tracks, and " + bare + " has none, only areas or pads").say();
                wires.clear();
            }
            if (!wires.empty()) for (size_t k = 0; k < q.asked.nets.size(); k++) if (const Driven& d = q.asked.nets[k]; d.net >= 0 && planes.contains(d.net)) {
                const std::vector<Aside> at = aside(b, *got.solver, a, s, int(k), wires, {0.5, 0.9});
                facts.add("back").s("  net ", "net", d.net ? b.nets[size_t(d.net)] : "none").s("  state ", "state", state).n("  hertz ", "hertz", l.hertz[f], hz(l.hertz[f]).c_str()).n("  half within ", "half within mm", at[0].at, "%.3g").s(" mm of ", "of", names).off("off half", at[0].off).n("  90% within ", "90% within mm", at[1].at, "%.3g").text(" mm").off("off 90%", at[1].off).say();
            }
        }
        if (!l.limits.empty()) {
            const Supply all(b, q, team, certain, cell);
            for (size_t d = 0; d < q.drives.size(); d++) for (const Loads::Limit& most : l.limits) if (const Part& p = l.parts[q.drives[d].part]; p.from == most.from && p.to == most.to) {
                std::map<std::vector<double>, Supply::Seen> known;  // states that draw alike
                for (size_t k : q.states) if (p.value[k] != 0) {
                    const std::string& state = l.states[k];
                    Supply::Load load{{}, d};
                    for (const Posed::Way& o : q.drives) load.amps.push_back(l.parts[o.part].value[k] / p.value[k]);
                    auto had = known.find(load.amps);
                    if (had == known.end()) had = known.emplace(load.amps, all.seen(load, team)).first;
                    const Supply::Seen& seen = had->second;
                    limits.judge(p.from, p.to, state, "ohms", seen.size[seen.top], seen.off, most.allowed, [&](auto& fact) {
                        fact.n("  at hertz ", "hertz", seen.hertz[seen.top], hz(seen.hertz[seen.top]).c_str());
                        if (most.jump > 0) fact.n("  dip ", "dip", most.dip).n(" for a jump of ", "jump", most.jump);
                    });
                    for (const auto& [from, to] : all.over(seen, load, most.allowed.value))
                        facts.add("over").s("  ", "from", p.from).s(" to ", "to", p.to).s("  state ", "state", state).n("  ohms above ", "allowed", most.allowed.value, "%.5g").n("  from hertz ", "from hertz", from, hz(from).c_str()).n(" to ", "to hertz", to, hz(to).c_str()).say();
                    for (const Supply::Peak& x : seen.peaks) {
                        facts.add("peak").s("  ", "from", p.from).s(" to ", "to", p.to).s("  state ", "state", state).n("  hertz ", "hertz", x.hertz, hz(x.hertz, 5).c_str()).n("  size ", "size", x.size, "%.4g").off("off size", x.off)
                            .n("  room ", "room %", 100 * (1 - x.size / most.allowed.value), "%.3g").text("%")
                            .s("  the coil of ", "coil", x.coil < 0 ? "the copper" : l.parts[q.parts[size_t(x.coil)].part].from).s(" against the farads of ", "farads", x.farads < 0 ? "nothing" : l.parts[q.parts[size_t(x.farads)].part].from).say();
                        for (double runs : l.switching) if (const double times = std::max(1., std::round(x.hertz / runs)); runs * times > x.from && runs * times < x.to)  // the lowest one that falls into it holds the most
                            facts.add("hit").s("   ", "from", p.from).s(" to ", "to", p.to).s("  state ", "state", state).n("  the peak at hertz ", "hertz", x.hertz, hz(x.hertz, 5).c_str()).n(" by ", "multiple", std::max(1., std::ceil(x.from / runs))).n(" times ", "switching", runs, hz(runs).c_str()).say();
                    }
                }
            }
        }
        if (change) for (size_t s = 0; s < states; s++) {
            int driven = -1;
            for (size_t d = 0; d < q.drives.size(); d++) if (l.parts[q.drives[d].part].value[q.states[s]] != 0) driven = driven == -1 ? int(d) : -2;
            const std::string& state = l.states[q.states[s]];
            if (driven < 0 || !l.rows.empty()) { facts.add("note").s("  ", "text", "state " + state + ": --change needs one line with amps that aren't 0, and no other currents").say(); continue; }
            const Part& of = l.parts[q.drives[size_t(driven)].part];
            struct One { std::vector<int> chain; std::string from, to; bool via; Vec at; double apart; size_t which; };
            std::vector<One> ones;
            for (size_t k = 0; k < q.parts.size(); k++) if (q.parts[k].part != Posed::npos) { const Part& p = l.parts[q.parts[k].part]; if (p.kind != Part::volts) ones.push_back({got.solver->link(k), p.from, p.to, false, {}, 0, k}); }
            for (const Via& v : b.vias) if (const std::vector<int> chain = got.solver->tubes(v); !chain.empty()) ones.push_back({chain, b.nets[size_t(v.net)], "", true, v.at, std::max(0.6, 6 * v.r), 0});
            const double square = of.value[q.states[s]] * of.value[q.states[s]];
            const auto whole_of = [&](size_t f) { return got.at[f].ohm[s * all_states + s]; };
            std::vector<std::pair<double, size_t>> least(ones.size());  // of each: about how much more there is without it, at the frequency where that is most
            for (size_t f = 0; f < l.hertz.size(); f++) {
                const Alternating::Answer& a = got.at[f];
                const C whole = whole_of(f);
                const auto twice = [&](const One& o) { return o.via ? got.solver->beside(a, o.chain, o.apart) : C(-0.5); };
                const double now = std::abs(whole) / square;
                const auto size = [&](C more) { return std::abs(whole + more) / square; };
                // The volts and amps that each has now tell how much it matters. The first of those get a try of their own
                std::vector<std::pair<double, size_t>> best[2];
                for (size_t k = 0; k < ones.size(); k++) {
                    const One& o = ones[k];
                    const C first = got.solver->first_of(a, s, o.chain);
                    best[o.via].push_back({-100 * std::abs(first * twice(o) / whole), k});
                    if (o.via || first == C(0)) continue;
                    if (const double gone = std::abs(first / whole) * (1 + now / std::abs(a.parts[o.which])); gone > least[k].first) least[k] = {gone, f};
                }
                struct Told { double twice, gone; size_t which; };
                std::vector<Told> told;
                for (int kind : {0, 1}) {
                    std::sort(best[kind].begin(), best[kind].end());
                    for (size_t i = 0; i < std::min<size_t>(best[kind].size(), kind ? 1 : 3) && best[kind][i].first < -0.5; i++) {
                        const One& o = ones[best[kind][i].second];
                        const auto h = got.solver->hand(a, s, o.chain);
                        told.push_back({size(h.only_way ? h.first * twice(o) : h.more(twice(o))), h.only_way ? INFINITY : size(h.gone()), best[kind][i].second});
                    }
                }
                std::sort(told.begin(), told.end(), [](const Told& x, const Told& y) { return x.twice < y.twice; });
                for (const Told& t : told) {
                    const One& o = ones[t.which];
                    auto fact = facts.add("change");
                    fact.rank(1 - t.twice / now);  // on a screen: what helps most, at whatever frequency
                    fact.s(" ", "from", of.from).s(" to ", "to", of.to).s("  state ", "state", state).n("  hertz ", "hertz", l.hertz[f], hz(l.hertz[f]).c_str());
                    if (o.via) fact.s("  via of ", "via of", o.from).n(" at ", "x", o.at.x, "%.6g").n(" ", "y", o.at.y, "%.6g"); else fact.s("  part ", "part", o.from).s(" to ", "part to", o.to);
                    fact.n("  size ", "size", now, "%.4g").n("  with two ", "with two", t.twice, "%.4g").text(t.twice < now ? " (" : " (+").n("", "percent with two", 100 * (t.twice / now - 1), "%.3g").text("%)");
                    if (std::isfinite(t.gone)) fact.n("  without ", "without", t.gone, "%.4g").text(t.gone < now ? " (" : " (+").n("", "percent without", 100 * (t.gone / now - 1), "%.3g").text("%)").say();
                    else fact.text("  without it there is no way back").only("without", "null").say();
                }
            }
            std::vector<size_t> order;
            for (size_t k = 0; k < ones.size(); k++) if (!ones[k].via && least[k].first < 0.1) order.push_back(k);
            std::sort(order.begin(), order.end(), [&](size_t x, size_t y) { return least[x].first < least[y].first; });
            for (size_t i = 0; i < std::min<size_t>(order.size(), 3); i++) {
                const One& o = ones[order[i]];
                // Where it matters most, of all frequencies, each worked out again without it
                size_t f = 0; double now = 0, then = 0, most = -1;
                for (size_t g = 0; g < l.hertz.size(); g++) {
                    const auto h = got.solver->hand(got.at[g], s, o.chain);
                    const C whole = whole_of(g);
                    const double is = std::abs(whole), without = h.only_way ? INFINITY : std::abs(whole + h.gone());
                    if (std::abs(without / is - 1) > most) { most = std::abs(without / is - 1); f = g; now = is; then = without; }
                }
                if (std::abs(then / now - 1) < 0.02) facts.add("spare").s("  ", "from", o.from).s(" to ", "to", o.to).s("  state ", "state", state).n("  hertz ", "hertz", l.hertz[f], hz(l.hertz[f]).c_str()).n("  size ", "size", now / square, "%.4g").n("  without ", "without", then / square, "%.4g").text(then < now ? " (" : " (+").n("", "percent without", 100 * (then / now - 1), "%.3g").text("%), and less at the other frequencies").say();
            }
        }
        // Two lines with amps, each alone in a state of its own: what comes across from the one to the other
        std::vector<int> only(states, -1);
        for (size_t s = 0; s < states; s++) for (size_t d = 0; d < q.drives.size(); d++) if (l.parts[q.drives[d].part].value[q.states[s]] != 0) only[s] = only[s] == -1 ? int(d) : -2;
        for (size_t s = 0; s < states; s++) for (size_t t = s + 1; t < states; t++) if (only[s] >= 0 && only[t] >= 0 && only[s] != only[t]) for (size_t f = 0; f < l.hertz.size(); f++) {
            const Part &one = l.parts[q.drives[size_t(only[s])].part], &two = l.parts[q.drives[size_t(only[t])].part];
            const double w = 2 * pi * l.hertz[f], i = one.value[q.states[s]], j = two.value[q.states[t]];
            const std::vector<C>& z = got.at[f].ohm;
            const C own = z[s * all_states + s] / (i * i), other = z[t * all_states + t] / (j * j), across = z[s * all_states + t] / (i * j);
            const auto& mine = got.off[f][s]; const auto& its = got.off[f][t];
            const double off = got.off_across[f][q.asked.pair(s, t)] / std::abs(i * j), off_own = mine.ohms / (i * i), off_other = its.ohms / (j * j);
            auto fact = facts.add("pair");
            fact.s("  ", "from", one.from).s(" to ", "to", one.to).s(" with ", "with", two.from).s(" to ", "and", two.to).n("  hertz ", "hertz", l.hertz[f], hz(l.hertz[f]).c_str()).n("  henries ", "henries", across.imag() / w, "%.4g").off("off henries", off / w);
            if (own.imag() > 0 && other.imag() > 0) {
                const Best best = best_link(own, other, across);
                // With the most ohms and the least between them, and the other way round
                const auto with = [&](double way) { const double o = own.real() - way * off_own, p = other.real() - way * off_other; return o > 0 && p > 0 ? best_link(C(o, 0), C(p, 0), across + way * off * across / std::max(std::abs(across), 1e-300)).arrives : 1.; };
                const double k = std::abs(across.imag()) / std::sqrt(own.imag() * other.imag()), off_link = std::max(with(1) - best.arrives, best.arrives - with(-1));
                fact.n("  coupling ", "coupling", k, "%.3g").off("off coupling", off / std::sqrt(own.imag() * other.imag()) + k / 2 * (mine.reactance / (i * i) / own.imag() + its.reactance / (j * j) / other.imag()))
                    .n("  link ", "link %", 100 * best.arrives, "%.4g").text("%").off("off link %", 100 * off_link).text("%")
                    .n("  load ", "load", best.load.real(), "%.4g").n("  farads ", "farads", 1 / (w * best.seen.imag()), "%.4g").n(" and ", "farads of the other", -1 / (w * best.load.imag()), "%.4g");
            }
            fact.say();
        }
    }
    if (!answer_to.empty() || picture) {
        const std::string text = as_json(files, &b, l, facts);
        if (!answer_to.empty()) write(answer_to, text + "}\n", files);
        if (picture) {
            std::vector<std::string> names;
            for (int n : drawn) names.push_back(b.nets[size_t(n)]);
            std::string hertz;
            for (double f : l.hertz) hertz += (hertz.empty() ? ",\"hertz\":[" : ",") + printed(hz(f).c_str(), f);  // as the facts say them
            write(picture_to, page_with(text + ",\"maps\":" + picture->json(names, team, hertz + "]" + Looks(b, facts.all, l.states, l.hertz).json() + ",\"around\":" + json(around(b, board_text), b, drawn, team)) + "}"), files);
        }
    }
    limits.leftovers();
    facts.out(); fflush(stdout);
    fprintf(stderr, "all %.1f ms | %zu cells\n", ms(t0, Clock::now()), cells);
    return limits.code();
} catch (const std::exception& e) {
    return cant(e);
}
