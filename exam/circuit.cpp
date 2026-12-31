// circuit.cpp: the current from the supply through several nets and parts and back. The copper is straight strips with pads as wide as themselves:
// what those do between their pins is known exactly. So every law of the circuit can be checked, without another program that solves it.
//   circuit            all cases, one line each: name | cells | error | what it says | ms | remark
#include "../src/dc/circuit.hpp"
#include <chrono>
#include <random>

static int cells = 0;
static Memory none;
static double ms(std::chrono::steady_clock::time_point a) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); }

struct Strips {  // each net is one straight strip on a layer of its own, with pads at some places along it
    Board b;
    struct Strip { double wide; std::vector<double> at; };
    std::vector<Strip> strips;
    double turn = 0;
    explicit Strips(double degrees) : turn(degrees) { b.nets = {""}; b.layers = {"F.Cu"}; b.thick = {0.035}; }
    static Shape box(Vec m, double degrees, double x0, double y0, double x1, double y1) {
        std::vector<Vec> p{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
        for (Vec& v : p) v = m + kicad::turned(v, degrees);
        return kicad::polygon(p);
    }
    int add(double wide, std::vector<double> at) {  // pins N1.1, N1.2, ... from the one end to the other; the strip ends where its last pads end
        const int n = int(b.nets.size());
        b.nets.push_back("N" + std::to_string(n));
        const Vec m = Vec{20.03, 19.98} + kicad::turned({0, 4.0 * n}, turn);
        b.copper.push_back({n, 0, box(m, turn, at.front() - wide / 2, -wide / 2, at.back() + wide / 2, wide / 2)});
        for (size_t i = 0; i < at.size(); i++) b.pads.push_back({"N" + std::to_string(n) + "." + std::to_string(i + 1), n, false, {0}, {box(m, turn, at[i] - wide / 2, -wide / 2, at[i] + wide / 2, wide / 2)}, false, {}});
        strips.push_back({wide, at});
        return n;
    }
    // Volts at pad i of a strip, evenly fed pads: half the length of copper between two places, times each current. The mean distance within a pad is a third of it.
    double volts(int net, const std::vector<double>& in, size_t i) const {
        const Strip& s = strips[size_t(net) - 1];
        double sum = 0;
        for (size_t j = 0; j < in.size(); j++) sum -= in[j] * (i == j ? s.wide / 3 : std::abs(s.at[i] - s.at[j]));
        return sum / 2 / (5.8e4 * b.thick[0] * s.wide);
    }
};

// Two pins at the ends of a strip and the load in between: they share its current by the copper to each and what their contacts have.
static void sharing() {
    const auto start = std::chrono::steady_clock::now();
    double worst = 0, says = 0;
    int count = 0, outside = 0;
    std::string where;
    for (double turn : {0., 30.}) for (double middle : {4., 9., 13.}) for (double contact : {0., 2e-3, 2e-2}) for (bool together : {true, false}) {
        if (together && contact > 0) continue;
        Strips s(turn);
        s.add(0.8, {0, middle, 20});
        Loads l{{"on"}, {}, {{"N1.2", {-3}}}};
        if (together) l.parts = {{Part::volts, "N1.1+N1.3", "@back", {5}}, {Part::amps, "@back", "N1.2", {0}}};
        else l.parts = {{Part::ohms, "@plug", "N1.1", {contact}}, {Part::ohms, "@plug", "N1.3", {2 * contact}}};
        if (together) l.rows.clear(), l.parts[1] = {Part::amps, "N1.2", "@back", {3}};
        else l.parts.push_back({Part::amps, "@back", "@plug", {3}}), l.parts.push_back({Part::amps, "@load", "@back", {3}}), l.parts.push_back({Part::ohms, "N1.2", "@load", {0}}), l.rows.clear();
        Circuit c(s.b, l);
        Work work{s.b, none};
        const std::vector<Carried> answers = c.solve(work);
        cells += work.cells;
        // x amps into the first, 3 - x into the last: both ways the same volts to the plug
        const auto lead = [&](double x) { const std::vector<double> in{x, -3, 3 - x}; return (s.volts(1, in, 0) + x * contact) - (s.volts(1, in, 2) + (3 - x) * 2 * contact); };
        const double right = -3 * lead(0) / (lead(3) - lead(0));
        const size_t which = together ? c.joined[0].part : 0;
        const Through& t = c.through[which][0];
        const double off = std::abs(std::abs(t.amps) - right);
        // and the volts of the copper have to fit those amps to the last digits: both ways the same, contacts included
        const std::vector<double>& v = answers[0].states[0].volts;
        size_t one = 0, last = 0;
        for (size_t p = 0; p < c.nets[0].pins.size(); p++) { if (c.nets[0].pins[p].name == "N1.1") one = p; if (c.nets[0].pins[p].name == "N1.3") last = p; }
        const double apart = std::abs((v[one] + std::abs(c.through[which][0].amps) * contact) - (v[last] + std::abs(c.through[together ? c.joined[1].part : 1][0].amps) * 2 * contact));
        count++; outside += off > t.off_amps || !(apart < 1e-9); says = std::max(says, t.off_amps / 3);
        if (off / 3 >= worst) { worst = off / 3; char w[120]; snprintf(w, sizeof w, "load at %.0f of 20, contacts %.3f: %.4f of 3 A, right %.4f", middle, contact, std::abs(t.amps), right); where = w; }
    }
    printf("pins that share a current | %d | %.2e | %.2e | %.1f | %d of them; outside what they say: %d; worst: %s\n", cells, worst, says, ms(start), count, outside, where.c_str());
}

// Random boards: nets, supplies, resistors, diodes and loads. Is every law kept, by the exact volts of each strip? Then it is the one answer there is.
// tight: supplies, diodes and a bridge that meet on the same pins, with no copper and no resistance in between, as when a board takes its power from USB or a battery.
static void laws(bool tight) {
    const auto start = std::chrono::steady_clock::now();
    cells = 0;
    std::mt19937 dice(tight ? 6 : 5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, says = 0, apart = 0;
    int boards = 0, checked = 0, outside = 0, blocked = 0, conduct = 0;
    std::string where;
    for (int k = 0; k < 40; k++) {
        Strips s(k % 3 ? any(0, 90) : 0);
        const int nets = tight ? k % 2 ? 4 : 4 + k % 3 : 3 + int(any(0, 4));
        for (int n = 0; n < nets; n++) {
            std::vector<double> at{0};
            const double wide = any(0.3, 1.2);
            for (int i = 0, e = 2 + int(any(0, 4)); i < e; i++) at.push_back(at.back() + wide + any(0.5, 8));
            s.add(wide, at);
        }
        const auto pin = [&](int n) { return "N" + std::to_string(n) + "." + std::to_string(1 + int(any(0, double(s.strips[size_t(n) - 1].at.size())))); };
        Loads l{{"one"}, {}, {}};
        const auto drop = [&](const std::string& a, const std::string& b) { l.parts.push_back({Part::drop, a, b, {any(0.2, 0.8)}}); };
        if (tight && k % 2) {  // a bridge: 1 and 2 the supply, either way round, 3 plus and 4 minus
            l.parts.push_back({Part::volts, "N1.1", "N2.1", {any(3, 20) * (k % 4 == 1 ? 1 : -1)}});
            for (const char* a : {"N1.1", "N2.1"}) { drop(a, "N3.1"); drop("N4.1", a); }
        } else if (tight) for (int n = 2; n < nets; n++) {  // supplies from 1 to 2, 3 and so on, each through a diode or two to the last net
            l.parts.push_back({Part::volts, "N" + std::to_string(n) + ".1", "N1.1", {any(3, 12)}});
            for (int i = 0; i <= k % 4 / 2; i++) drop("N" + std::to_string(n) + ".1", "N" + std::to_string(nets) + ".1");
        }
        if (tight) l.parts.push_back({k % 3 ? Part::amps : Part::ohms, pin(k % 2 ? 3 : nets), pin(k % 2 ? 4 : 1), {any(0.5, 5)}});
        // a chain of parts through all nets, a supply that closes it, and more parts across
        if (!tight) { for (int n = 1; n < nets; n++) l.parts.push_back({n % 3 == 2 ? Part::drop : Part::ohms, pin(n), pin(n + 1), {n % 3 == 2 ? any(0.2, 0.6) : std::pow(10, any(-3, 0))}});
        l.parts.push_back({Part::ohms, "@supply", pin(1), {any(0.001, 0.01)}});
        l.parts.push_back({Part::volts, "@supply", pin(nets), {any(1, 12)}}); }
        for (int i = 0; i < 3 && !tight; i++) {
            const int a = 1 + int(any(0, nets)), b = 1 + int(any(0, nets));
            if (a == b) continue;
            const Part::Kind kind = i == 0 ? Part::amps : i == 1 ? Part::drop : Part::ohms;
            l.parts.push_back({kind, pin(a), pin(b), {kind == Part::amps ? any(0, 3) : kind == Part::drop ? any(0.2, 0.6) : std::pow(10, any(-2, 1))}});
        }
        Circuit c(s.b, l);
        Work work{s.b, none};
        c.solve(work);
        cells += work.cells;
        boards++;
        double flows = 0;
        for (const auto& t : c.through) flows = std::max(flows, std::abs(t[0].amps));
        // the currents of the parts, summed at each pin
        std::map<std::string, double> in;
        for (size_t i = 0; i < l.parts.size(); i++) { in[l.parts[i].from] -= c.through[i][0].amps; in[l.parts[i].to] += c.through[i][0].amps; }
        std::vector<std::vector<double>> into(size_t(nets) + 1);
        double most = 0, left = std::abs(in["@supply"]);
        for (int n = 1; n <= nets; n++) {
            double sum = 0;
            for (size_t p = 0; p < s.strips[size_t(n) - 1].at.size(); p++) { into[n].push_back(in["N" + std::to_string(n) + "." + std::to_string(p + 1)]); sum += into[n].back(); }
            left = std::max(left, std::abs(sum));
            double low = 1e30, high = -1e30;
            for (size_t p = 0; p < into[n].size(); p++) { const double v = s.volts(n, into[n], p); low = std::min(low, v); high = std::max(high, v); }
            most = std::max(most, high - low);  // the largest voltage in any copper
        }
        most = std::max(most, 1e-6);
        // volts of every pin, up to one constant for each net: those follow from the parts, one after the other
        std::map<int, double> level;  // 0: the supply
        const auto net_of = [&](const std::string& p) { return p[0] == '@' ? 0 : atoi(p.c_str() + 1); };
        const auto rest = [&](const std::string& p) { return p[0] == '@' ? 0.0 : s.volts(net_of(p), into[size_t(net_of(p))], size_t(atoi(p.c_str() + p.find('.') + 1)) - 1); };
        level[1] = 0;
        for (int round = 0; round < nets + 1; round++) for (size_t i = 0; i < l.parts.size(); i++) if (std::isfinite(c.through[i][0].volts)) {
            const int a = net_of(l.parts[i].from), b = net_of(l.parts[i].to);
            const double u = c.through[i][0].volts;
            if (level.contains(a) && !level.contains(b)) level[b] = level[a] + rest(l.parts[i].from) - u - rest(l.parts[i].to);
            else if (level.contains(b) && !level.contains(a)) level[a] = level[b] + rest(l.parts[i].to) + u - rest(l.parts[i].from);
        }
        // The same with the exact volts of each strip, for the bars: the level of each net and the amps of each part that carries what is asked
        const int size = nets + 1 + int(l.parts.size());
        std::vector<std::vector<double>> a(size_t(size), std::vector<double>(size_t(size) + 1, 0.0));
        const auto carries = [&](size_t i) { return l.parts[i].kind != Part::amps && !c.through[i][0].blocks; };
        for (size_t i = 0; i < l.parts.size(); i++) {
            auto& row = a[size_t(nets) + 1 + i];
            const Part& p = l.parts[i];
            if (!carries(i)) { row[size_t(nets) + 1 + i] = 1; row.back() = p.kind == Part::amps ? p.value[0] : 0; } else {
                for (int side : {1, -1}) {
                    const std::string& q = side > 0 ? p.from : p.to;
                    row[size_t(net_of(q))] += side;
                    if (net_of(q)) for (size_t j = 0; j < l.parts.size(); j++) for (int end : {-1, 1}) if (const std::string& e = end < 0 ? l.parts[j].from : l.parts[j].to; net_of(e) == net_of(q)) {
                        std::vector<double> unit(s.strips[size_t(net_of(q)) - 1].at.size(), 0.0);
                        unit[size_t(atoi(e.c_str() + e.find('.') + 1)) - 1] = 1;
                        row[size_t(nets) + 1 + j] += side * end * s.volts(net_of(q), unit, size_t(atoi(q.c_str() + q.find('.') + 1)) - 1);
                    }
                }
                if (p.kind == Part::ohms) row[size_t(nets) + 1 + i] -= p.value[0]; else row.back() = p.value[0];
            }
            for (int end : {-1, 1}) a[size_t(net_of(end < 0 ? p.from : p.to))][size_t(nets) + 1 + i] += end;
        }
        a[1].assign(size_t(size) + 1, 0.0); a[1][1] = 1;
        for (int col = 0; col < size; col++) {
            int p = col;
            for (int r = col; r < size; r++) if (std::abs(a[r][col]) > std::abs(a[p][col])) p = r;
            std::swap(a[p], a[col]);
            for (int r = 0; r < size; r++) if (r != col && a[r][col] != 0) { const double f = a[r][col] / a[col][col]; for (int j = col; j <= size; j++) a[r][j] -= f * a[col][j]; }
        }
        for (size_t i = 0; i < l.parts.size(); i++) {
            const Through& t = c.through[i][0];
            const double right = a[size_t(nets) + 1 + i].back() / a[size_t(nets) + 1 + i][size_t(nets) + 1 + i];
            if (carries(i) || t.blocks) { apart = std::max(apart, std::abs(t.amps - right) / flows); outside += std::abs(t.amps - right) > t.off_amps + 1e-9 * flows; }
        }
        for (size_t i = 0; i < l.parts.size(); i++) {
            const Through& t = c.through[i][0];
            const Part& p = l.parts[i];
            if (!std::isfinite(t.volts) || !level.contains(net_of(p.from)) || !level.contains(net_of(p.to))) continue;
            double off = std::abs(level[net_of(p.from)] + rest(p.from) - level[net_of(p.to)] - rest(p.to) - t.volts);  // round every ring
            if (p.kind == Part::ohms) off = std::max(off, std::abs(t.amps * p.value[0] - t.volts));
            if (p.kind == Part::volts || (p.kind == Part::drop && !t.blocks)) off = std::max(off, std::abs(p.value[0] - t.volts));
            if (p.kind == Part::amps) off = std::max(off, std::abs(p.value[0] - t.amps));
            if (p.kind == Part::drop) { (t.blocks ? blocked : conduct)++; if (t.blocks ? t.amps != 0 || t.volts > p.value[0] * (1 + 1e-9) : t.amps < 0) off = 1e3; }
            off = std::max(off / most, left / flows);
            checked++; says = std::max(says, t.off_volts / most);
            if (off >= worst) { worst = off; where = "board " + std::to_string(k) + ", " + p.from + " to " + p.to; }
        }
    }
    printf("%s | %d | %.2e | %.2e | %.1f | %d boards, %d parts, %d diodes conduct and %d block; amps at most %.2g%% off; outside what they say: %d; worst: %s\n", tight ? "diodes on one pin" : "every law of the circuit", cells, worst, says, ms(start), boards, checked, conduct, blocked, 100 * apart, outside, where.c_str());
}

// What a meter reads between two thin tracks at the side of a wide strip: only the copper between the two.
static void sense() {
    const auto start = std::chrono::steady_clock::now();
    cells = 0;
    double worst = 0, says = 0;
    int count = 0, outside = 0;
    std::string where;
    for (double turn : {0., 30.}) for (double apart : {5., 12.}) {
        Strips s(turn);
        const double wide = 2;
        s.add(wide, {0, 24});
        const Vec m = Vec{20.03, 19.98} + kicad::turned({0, 4.0}, turn);
        for (int i : {0, 1}) {
            const Vec foot = m + kicad::turned({12 + (i - 0.5) * apart, 0.9}, turn), end = m + kicad::turned({12 + (i - 0.5) * apart, 2.5}, turn);
            s.b.copper.push_back({1, 0, {{foot, end}, 0.05}});
            s.b.copper.push_back({1, 0, {{end, end}, 0.2}});
            s.b.pads.push_back({"S." + std::to_string(i + 1), 1, false, {0}, {{{end, end}, 0.2}}, false, {}});
        }
        const Loads l{{"on"}, {{Part::volts, "@a", "N1.2", {1}}, {Part::ohms, "@a", "N1.1", {0.02}}, {Part::amps, "S.1", "S.2", {0}}}, {}};
        Circuit c(s.b, l);
        Work work{s.b, none};
        c.solve(work);
        cells += work.cells;
        const double square = 1 / (5.8e4 * 0.035), amps = 1 / (0.02 + (24 - wide / 3) / wide * square), right = amps * apart / wide * square;
        const Through& t = c.through[2][0];
        const double off = std::abs(t.volts - right);
        count++; outside += off > t.off_volts + 2e-4 * right; says = std::max(says, t.off_volts / right);  // the thin tracks take a little of the current: under 2e-4
        if (off / right >= worst) { worst = off / right; char w[120]; snprintf(w, sizeof w, "%.0f apart, turned %.0f: %.6f V, right %.6f", apart, turn, t.volts, right); where = w; }
    }
    printf("what a sense pin sees | %d | %.2e | %.2e | %.1f | %d of them; outside what they say: %d; worst: %s\n", cells, worst, says, ms(start), count, outside, where.c_str());
}

// Meters between pins that carry nothing, on tracks that branch off one with a large current: what they read is a very small part of the volts in the net. The
// cells there never get small for its sake, so it has to know that it doesn't know. Against the same with much smaller cells.
static void meters() {
    const auto start = std::chrono::steady_clock::now();
    cells = 0;
    std::mt19937 dice(12);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, says = 0;
    int count = 0, outside = 0;
    std::string where;
    for (int k = 0; k < 30; k++) {
        Board b;
        b.layers = {"F.Cu"}; b.thick = {0.035}; b.nets = {"", "N1"}; b.solder = 0.05;
        std::vector<Vec> at;
        const int pins = 4 + k % 3;
        for (int p = 0; p < pins; p++) {
            at.push_back({20 + any(0, 30), 20 + any(0, 30)});
            const Vec q = at.back();
            const Shape pad{kicad::polygon({q + Vec{-0.4, -0.4}, q + Vec{0.4, -0.4}, q + Vec{0.4, 0.4}, q + Vec{-0.4, 0.4}})};
            b.copper.push_back({1, 0, pad});
            b.pads.push_back({"N1." + std::to_string(p + 1), 1, false, {0}, {pad}, false, {}});
            if (!p) continue;
            const Vec o = at[size_t(any(0, p))], bend{q.x, o.y};
            const double r = std::exp(any(std::log(0.15), std::log(2))) / 2;
            b.copper.push_back({1, 0, {{o, bend}, r}});
            b.copper.push_back({1, 0, {{bend, q}, r}});
        }
        Loads l{{"one"}, {}, {}};
        l.parts.push_back({Part::amps, "N1.2", "N1.1", {50}});
        for (int p = 3; p <= pins; p++) for (int q = 1; q < p; q++) l.parts.push_back({Part::amps, "N1." + std::to_string(p), "N1." + std::to_string(q), {0}});
        std::vector<Through> read[2];
        for (int fine : {0, 1}) {
            Circuit c(b, l);
            Work work{b, none};
            if (fine) { work.cell = 0.06; work.certain = 0.001; }
            c.solve(work);
            cells += work.cells;
            for (size_t i = 1; i < l.parts.size(); i++) read[fine].push_back(c.through[i][0]);
        }
        double most = 0;
        for (const Through& t : read[1]) most = std::max(most, std::abs(t.volts));
        for (size_t i = 0; i < read[0].size(); i++) {
            const double off = std::abs(read[0][i].volts - read[1][i].volts);
            const bool out = off > read[0][i].off_volts + read[1][i].off_volts;
            count++; outside += out; says = std::max(says, read[0][i].off_volts / most);
            if (getenv("EACH") && out) printf("board %d, %s to %s: %.4g V, finer %.4g, says %.2g\n", k, l.parts[i + 1].from.c_str(), l.parts[i + 1].to.c_str(), read[0][i].volts, read[1][i].volts, read[0][i].off_volts);
            if (off / most >= worst) { worst = off / most; where = "board " + std::to_string(k) + ", " + l.parts[i + 1].from + " to " + l.parts[i + 1].to; }
        }
    }
    printf("meters beside a large current | %d | %.2e | %.2e | %.1f | %d of them; outside what they say: %d; worst: %s\n", cells, worst, says, ms(start), count, outside, where.c_str());
}

int main() { sharing(); laws(false); laws(true); sense(); meters(); }
