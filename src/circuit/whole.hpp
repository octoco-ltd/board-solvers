// whole.hpp: the equations of a circuit, and what solves them: at rest, over time and for small signals.
//
// Known: what flows into a node flows out of it, and what each source, coil and line says of its own volts. Unknown: the volts of the nodes, then the amps of everything that sets volts.
//     amps(x, t) + d/dt charge(x) = 0          one line for each unknown; the charge of a coil's line is its flux
// Charge is what is stepped through time, never a capacitance times volts, so none of it gets lost.
//
//   Whole w(circuit);
//   std::vector<double> x = w.rest();                 and w.how says which way it took
//   w.run(x, 0, 5e-3, {...}, [&](double t, const std::vector<double>& x) { ... });
//   w.small(x, hertz)                                  volts and amps for what the sources have as AC
#pragma once
#include "order.hpp"
#include "parts.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <complex>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <vector>

// What comes back round a loop, from the volts at a source in it and the amps through it: v1 and i1 for one volt in the source, v2 and i2 for one amp into its first node (Tian and others 2001)
inline std::complex<double> round_the_loop(std::complex<double> v1, std::complex<double> i1, std::complex<double> v2, std::complex<double> i2) { return -1. / (1. - 1. / (2. * (i1 * v2 - v1 * i2) + v1 + i2)); }

class Whole {
public:
    using Values = std::vector<double>;
    using C = std::complex<double>;
    int n = 0, nodes = 0;
    std::vector<std::string> name;                    // of each unknown: v(out), i(l1)
    std::string how;                                  // how it found the circuit at rest
    int patience = 0;  // so many rounds of Newton at most in a run. 0: no end
    struct Endless {};  // thrown by a run that needs more
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max();  // or after that moment. How far it came:
    double reached = 0;
    int rounds = 0, steps = 0, again = 0, jumps = 0;  // work: rounds of Newton, steps in time, steps that it took back, places where volts jump
    std::map<std::string, int> amps_at;               // sources, coils and watched parts: which unknown is their amps

    explicit Whole(const Circuit& c) : net(c.net), watched(c.watched) { rings(false); build(); }

    // ---- what can't have an answer, and why
    // Supplies in a ring: nothing limits the amps in it. At rest a coil is a wire, so it counts then
    void rings(bool at_rest) const {
        std::vector<std::vector<std::pair<int, const Part*>>> on(net.nodes.size() + 1);
        for (const Part& p : net.parts) {
            const bool is = p.kind == 'v' || (p.kind == 'b' && p.volts) || (at_rest && p.kind == 'l');
            if (!is || p.at[0] == p.at[1]) { if (is && p.kind == 'v' && p.value != 0) throw std::runtime_error(p.where + ": both ends of " + p.shown + " are on " + net.node_name(p.at[0])); continue; }
            const int a = p.at[0] + 1, b = p.at[1] + 1;
            std::vector<std::pair<int, const Part*>> came(on.size(), {-1, nullptr});
            std::vector<int> go{a};
            came[size_t(a)] = {a, nullptr};
            for (size_t i = 0; i < go.size() && came[size_t(b)].first < 0; i++) for (const auto& [to, by] : on[size_t(go[i])]) if (came[size_t(to)].first < 0) { came[size_t(to)] = {go[i], by}; go.push_back(to); }
            if (came[size_t(b)].first >= 0) {
                std::string ring = p.shown;
                bool coil = p.kind == 'l';
                for (int k = b; k != a; k = came[size_t(k)].first) { ring += ", " + came[size_t(k)].second->shown; coil |= came[size_t(k)].second->kind == 'l'; }
                throw std::runtime_error(p.where + ": nothing limits the amps in the ring of " + ring + (coil ? ": at rest a coil is a wire. Give the coil the ohms of its wire, or begin from nothing" : ": two things that set the volts of the same place. Is one of them too much, or joined to another node than was meant?"));
            }
            on[size_t(a)].push_back({b, &p}); on[size_t(b)].push_back({a, &p});
        }
    }
    // Nodes that no steady current can leave: at rest they could have any volts
    void can_rest() const {
        rings(true);
        if (net.rshunt > 0) return;
        std::vector<int> root(net.nodes.size() + 1);
        for (size_t i = 0; i < root.size(); i++) root[i] = int(i);
        const auto top = [&](int k) { while (root[size_t(k)] != k) k = root[size_t(k)] = root[size_t(root[size_t(k)])]; return k; };
        const auto join = [&](int a, int b) { root[size_t(top(a + 1))] = top(b + 1); };
        for (const Part& p : net.parts) switch (p.kind) {
            case 'c': case 'i': break;
            case 'm': join(p.at[0], p.at[2]); join(p.at[3], p.at[2]); break;
            case 't': join(p.at[0], p.at[2]); join(p.at[1], p.at[3]); break;
            case 's': join(p.at[0], p.at[1]); break;
            default: for (size_t i = 1; i < p.at.size(); i++) join(p.at[0], p.at[i]); break;
        }
        for (int k : net.alone()) join(k, -1);
        std::map<int, std::vector<int>> loose;
        for (size_t i = 0; i < net.nodes.size(); i++) if (top(int(i) + 1) != top(0)) loose[top(int(i) + 1)].push_back(int(i));
        if (loose.empty()) return;
        const std::vector<int>& group = loose.begin()->second;
        std::string names, parts;
        for (size_t i = 0; i < group.size() && i < 4; i++) names += (i ? ", " : "") + net.node_name(group[i]);
        size_t many = 0;
        for (const Part& p : net.parts) if (std::any_of(p.at.begin(), p.at.end(), [&](int k) { return std::find(group.begin(), group.end(), k) != group.end(); }) && many++ < 6) parts += (parts.empty() ? "" : ", ") + p.shown;
        if (many == 0) for (const Part& p : net.parts) for (const auto& l : p.sum.leaves) if (l.plus == group[0] || l.minus == group[0]) throw std::runtime_error(p.where + ": " + p.shown + " looks at node " + net.node_name(group[0]) + ", and nothing is joined to that. Is the name wrong?");
        throw std::runtime_error("no steady current can leave " + std::string(group.size() > 1 ? "the nodes " : "node ") + names + (group.size() > 4 ? " and " + std::to_string(group.size() - 4) + " more" : "") + ", so at rest " + (group.size() > 1 ? "they" : "it") + " could have any volts. On " + (group.size() > 1 ? "them: " : "it: ") + parts + (many > 6 ? " and more" : "") +
            ". Is a name wrong, or does a way to ground lack, such as a resistor of 1meg?");
    }

    // ---- at rest
    struct NoRest : std::runtime_error { using std::runtime_error::runtime_error; };
    Values rest(const std::map<std::string, double>& guess = {}, double tight = 1e-7) { return found_rest = looked_for(guess, tight); }
    Values found_rest;
    Values looked_for(const std::map<std::string, double>& guess, double tight) {
        if (held_at.empty()) can_rest();
        Values x(size_t(n), 0.);
        for (const auto& [node, v] : guess) x[size_t(net.node_of.at(node))] = v;
        forget();
        const Values first = x;
        scale.assign(size_t(n), 0.); tolerance(tight, 1e-2 * tight, 1e-5 * tight);
        if (!off_ones.empty()) {  // somebody says which of them are off: first without those, and from there with them
            sleeping = true;
            const bool good = find(x, 1, 1e-12, 200);
            sleeping = false;
            if (good) { forget(&x); if (find(x, 1, 0, 100)) { how = "at once"; return x; } }
            x = first; forget();
        }
        if (find(x, 1, 0, 100)) { how = "at once"; return x; }
        // A conductance from every node to ground, that fades
        x = first; forget();
        double g = 1;
        bool good = find(x, 1, g, 200);
        for (double by = 10; good && g > 1e-13;) {
            Values y = x; const auto was = memory();
            if (find(y, 1, g / by, 50)) { x = y; g /= by; by = std::min(by * 3, 1e3); } else { memory(was); by = std::sqrt(by); if (by < 1.0005) good = false; }
        }
        if (good) { Values y = x; if (find(y, 1, 0, 100)) { how = "with a conductance to ground that fades"; return y; } }
        // All sources up from zero
        x = first; forget();
        double at = 0;
        good = find(x, 0, 0, 200);
        for (double by = 0.1; good && at < 1;) {
            Values y = x; const auto was = memory();
            const double to = std::min(1., at + by);
            if (find(y, to, 0, 50)) { x = y; at = to; by *= 2; } else { memory(was); by /= 4; if (by < 1e-9) good = false; }
        }
        if (good) { how = "with supplies that rise from zero"; return x; }
        throw NoRest("the circuit has no point of rest that could be found" + (worst.empty() ? "" : ": " + worst + " doesn't settle"));
    }

    // What rounding does to each volt and amp at rest: every line of the equations off by a few of the last digits of its largest terms, some up and some down. Behind milliohms at tens of volts that is a picoamp
    Values lost_in_rounding(const Values& x) {
        look(x, 0, 1, 0, true);
        if (!solver->factor(gv)) return {};
        only_rounding(x, 0, iv);
        Values d(static_cast<size_t>(n)), most(static_cast<size_t>(n), 0.);
        for (int turn = 0; turn < 3; turn++) {
            uint64_t any = 88172645463325252u + uint64_t(turn);
            for (int i = 0; i < n; i++) { any ^= any << 13; any ^= any >> 7; any ^= any << 17; d[size_t(i)] = (any & 1 ? 1 : -1) * 2 * 2.2e-16 * most_of[size_t(i)]; }
            solver->solve(d);
            for (int i = 0; i < n; i++) if (std::abs(d[size_t(i)]) > std::abs(most[size_t(i)])) most[size_t(i)] = d[size_t(i)];
        }
        return most;
    }

    // Where a run begins. as_given (uic): nothing is solved, every node and coil has what .ic and ic= give it, and 0 where nobody does. Else at rest, with the nodes of .ic held where they should be.
    // `q`: the charges that it begins with
    Values start(bool as_given, Values& q, double tight = 1e-7) {
        struct Then { bool& on; explicit Then(bool& o) : on(o) { on = true; } ~Then() { on = false; } } then{begins_to_move};
        Values x(size_t(n), 0.);
        if (as_given) {
            for (const auto& [node, v] : net.begins) x[size_t(net.node_of.at(node))] = v;
            for (const auto& [k, v] : begins) x[size_t(-1 - k)] = v;
            forget(&x);
        } else {
            for (const auto& [node, v] : net.begins) held_at.push_back({net.node_of.at(node), v});
            try {
                // Where it was found at rest before, if it was: a circuit can have more than one such point, and both answers are to speak of the same
                bool same = false;
                if (!found_rest.empty() && held_at.empty()) { x = found_rest; scale.assign(size_t(n), 0.); tolerance(tight, 1e-2 * tight, 1e-5 * tight); forget(&x); same = find(x, 1, 0, 100); }
                if (!same) { x.assign(size_t(n), 0.); x = rest(net.guesses, tight); }
            }
            catch (const NoRest&) {  // such as a regulator with a clock of its own. Then it begins as on a bench: the supplies come on, and nothing in it is charged yet
                x.assign(size_t(n), 0.); forget(); scale.assign(size_t(n), 0.);
                if (!comes_on(x)) throw;
                how = "switched on";
            }
            held_at.clear();
        }
        look(x, 0, 1, 0, false);
        q = qv;
        if (as_given) for (const Begin& b : across) { const double more = b.farads * (b.v - ((b.a < 0 ? 0 : x[size_t(b.a)]) - (b.b < 0 ? 0 : x[size_t(b.b)]))); if (b.a >= 0) q[size_t(b.a)] += more; if (b.b >= 0) q[size_t(b.b)] -= more; }
        return x;
    }

    // ---- small signals round a point
    void swing(const Values& x, double hertz) {  // the equations for a sine of that frequency, ready to solve
        const double omega = 6.28318530717958647693 * hertz;
        look(x, 0, 1, 0, true); small_slopes();
        if (!complex) complex = std::make_unique<Lopsided<C>>(n, entry);
        std::vector<C>& a = buffer;
        a.resize(entry.size());
        for (size_t k = 0; k < entry.size(); k++) a[k] = C(gv[k], omega * cv[k]);
        for (const Line& l : lines) { const C late = std::polar(1., -omega * l.delay); for (int s = 0; s < 2; s++) { for (int k = 0; k < 3; k++) if (l.far[s][k] >= 0) a[size_t(l.far[s][k])] *= late; } }
        if (!complex->factor(a)) throw std::runtime_error("at " + text("%g", hertz) + " Hz nothing holds " + name[size_t(complex->stuck)]);
    }
    struct Answer { double hertz; std::vector<C> x; };
    std::vector<C> small(const Values& x, double hertz) {
        swing(x, hertz);
        std::vector<C> b(size_t(n), C(0));
        for (const Source& s : sources) if (s.ac != 0) { const C v = s.ac * std::polar(1., s.degrees / 360 * 6.28318530717958647693); if (s.branch >= 0) b[size_t(s.branch)] += v; else { if (s.plus >= 0) b[size_t(s.plus)] -= v; if (s.minus >= 0) b[size_t(s.minus)] += v; } }
        complex->solve(b);
        return b;
    }

    // ---- the same equations at any s: G + s C. A circuit by itself moves as exp(s t) for every s where they have no inverse: dying out where s is left of zero, growing where it is right of it
    void at_rest_for(const Values& x) { look(x, 0, 1, 0, true); small_slopes(); if (!complex) complex = std::make_unique<Lopsided<C>>(n, entry); }
    bool factor_at(C s) { std::vector<C>& a = buffer; a.resize(entry.size()); for (size_t k = 0; k < entry.size(); k++) a[k] = gv[k] + s * cv[k]; return complex->factor(a); }
    bool factor_held(double ohms) { std::vector<C>& a = buffer; a.resize(entry.size()); for (size_t k = 0; k < entry.size(); k++) a[k] = gv[k]; if (ohms > 0) for (int i = 0; i < nodes; i++) a[size_t(diagonal[size_t(i)])] += 1 / ohms; return complex->factor(a); }  // at rest, with so many ohms from each node to where it is
    Lopsided<C>::Turn determinant() const { return complex->determinant(); }
    void solve_at(std::vector<C>& b) const { complex->solve(b); }
    std::vector<C> times_charge(const std::vector<C>& v) const { std::vector<C> r(size_t(n), C(0)); for (size_t k = 0; k < entry.size(); k++) if (cv[k] != 0) r[size_t(entry[k].row)] += cv[k] * v[size_t(entry[k].column)]; return r; }
    bool has_lines() const { return !lines.empty(); }
    size_t filled() const { return solver->filled(); }  // numbers in its two triangles
    // What everything else puts in the way between the two ends of a resistor, in ohms. Below zero: it gives
    C seen_by_resistor(const Values& x, double hertz, int a, int b, double ohms) {
        swing(x, hertz);
        std::vector<C> v(size_t(n), C(0));
        if (a >= 0) v[size_t(a)] += 1;
        if (b >= 0) v[size_t(b)] -= 1;
        complex->solve(v);
        const C z = (a < 0 ? C(0) : v[size_t(a)]) - (b < 0 ? C(0) : v[size_t(b)]);
        return 1. / (1. / z - 1. / ohms);
    }
    // How much comes back round a loop, seen at a voltage source of 0 V in it: what Tian, Visvanathan, Hantgan and Kundert (2001) get from one volt in the source and one amp into its first node. It doesn't matter
    // where in the loop it sits, nor which way round. Below zero degrees at low frequency for a loop that holds itself back
    C comes_back(const Values& x, double hertz, const std::string& source) {
        const int k = amps_at.at(source);
        int node = -1;
        for (const Source& s : sources) if (s.branch == k) node = s.plus >= 0 ? s.plus : s.minus;
        swing(x, hertz);
        std::vector<C> volt(size_t(n), C(0)), amp(size_t(n), C(0));
        volt[size_t(k)] = 1; amp[size_t(node)] = 1;
        complex->solve(volt); complex->solve(amp);
        const C v1 = volt[size_t(node)], i1 = volt[size_t(k)], v2 = amp[size_t(node)], i2 = amp[size_t(k)];
        return round_the_loop(v1, i1, v2, i2);
    }

    // ---- noise at a point: of every piece of a part that hisses, how much of it arrives between two nodes (or in the amps of a branch), in V2 for each Hz. One solve of the turned equations for all of them
    struct Hiss { std::string part; double much; };
    // (gain: what 1 V or 1 A of that source does there)
    std::vector<Hiss> noise(const Values& x, double hertz, int plus, int minus, const std::string& from = "", double* gain = nullptr) {
        const double kelvin = net.celsius + parts::kZero;
        swing(x, hertz);
        std::vector<C> b(size_t(n), C(0));
        if (plus >= 0) b[size_t(plus)] += 1;
        if (minus >= 0) b[size_t(minus)] -= 1;
        complex->solve_turned(b);
        const auto way = [&](int from, int to) { return std::norm((from < 0 ? C(0) : b[size_t(from)]) - (to < 0 ? C(0) : b[size_t(to)])); };
        if (gain) for (const Warm& w : warm) if (w.part == from) *gain = std::sqrt(w.device == -1 && w.amps >= 0 ? std::norm(b[size_t(w.amps)]) : way(w.a, w.b));
        std::vector<Hiss> all;
        for (const Warm& w : warm) if (w.ohms > 0) all.push_back({w.part, 4 * parts::kBoltzmann * kelvin / w.ohms * way(w.a, w.b)});
        Values out;
        for (size_t d = 0; d < devices.size(); d++) {
            parts::Device& q = *devices[d];
            const size_t ns = q.sees.size(), nf = q.flows.size();
            seen_by(q, x, u); q.last = u;
            amps.assign(nf, 0.); charge.assign(nf, 0.); gs.assign(nf * ns, 0.); cs.assign(nf * ns, 0.); out.assign(nf, 0.);
            q.at(u.data(), amps.data(), charge.data(), gs.data(), cs.data(), 0);
            q.hiss(amps.data(), gs.data(), hertz, kelvin, out.data());
            double much = 0;
            for (size_t f = 0; f < nf; f++) much += out[f] * way(q.flows[f].from, q.flows[f].to);
            if (much > 0) all.push_back({q.name.substr(0, q.name.find(" (")), much});
        }
        return all;
    }

    // ---- over time. The method is that of Kennedy and Carpenter (ESDIRK4(3)6L[2]SA, 2003): six looks for each step, the last of them its end. It damps what is stiff, and for a ringing it is as exact with 80 solves for each
    // swing as the trapezoidal rule with 400. It remembers nothing from before the step but the charges, so an edge needs no start of its own.
    struct Run { double from = 0, to = 0, most = 0, certain = 1e-4; std::vector<int> mind{}; const Values* sizes = nullptr; };  // mind: the unknowns whose curves somebody looks at between the ends of a step too. sizes: how large each gets, where a run before this one told
    // A step as whoever measures gets it: one smooth piece with its points, at these parts of its length. A tiny one after an edge has only its two ends
    static constexpr double kAt[6] = {0, 83. / 250, 0.5, 31. / 50, 17. / 20, 1};
    struct Piece { double t, h; int points; std::array<const Values*, 6> x; Whole* of; };  // of: the circuit that ran, with its switches as they are in this step
    using Sees = std::function<void(const Piece&)>;
    // How far a curve through six points can be from the truth. Where it is smooth each difference of a higher order is so many times smaller than the one before, and the first that it leaves out is as much smaller again. Where
    // they don't get smaller there is a kink or a jump between the points, and then it is several times what any of them says: with a kink at some places one of them says nothing at all
    static double bent(const std::array<double, 6>& v) {
        struct Parts { std::array<std::array<double, 6>, 6> w{}; };  // three of the third order, two of the fourth, one of the fifth, each times the most that its curve gets
        static const Parts part = [] {
            Parts p;
            const double most[3] = {0.0037, 0.0015, 0.0147};
            for (int o = 0, r = 0; o < 3; o++) for (int from = 0; from < 3 - o; from++, r++) for (int i = from; i <= from + 3 + o; i++) { double w = most[o]; for (int j = from; j <= from + 3 + o; j++) if (j != i) w /= kAt[i] - kAt[j]; p.w[size_t(r)][size_t(i)] = w; }
            return p;
        }();
        double e[3] = {};
        for (size_t r = 0; r < 6; r++) { double d = 0; for (size_t i = 0; i < 6; i++) d += part.w[r][i] * v[i]; double& most = e[r < 3 ? 0 : r < 5 ? 1 : 2]; most = std::max(most, std::abs(d)); }
        const double less = e[1] / e[0];
        return less < 0.4 ? std::max(e[2], e[1] * less) * std::max(less, 1e-3) : 4 * std::max({e[0], e[1], e[2]});  // (the last one can be next to nothing by chance)
    }
    void run(Values& x, const Values& begin, const Run& r, const Sees& sees) {
        static constexpr double a[6][6] = {{0}, {0.25, 0.25}, {8611. / 62500, -1743. / 31250, 0.25}, {5012029. / 34652500, -654441. / 2922500, 174375. / 388108, 0.25}, {15267082809. / 155376265600., -71443401. / 120774400, 730878875. / 902184768, 2285395. / 8070912, 0.25}, {82889. / 524892, 0, 15625. / 83664, 69875. / 102672, -2260. / 8211, 0.25}};
        static constexpr double at[6] = {0, 0.5, 83. / 250, 31. / 50, 17. / 20, 1}, less[6] = {4586570599. / 29645900160., 0, 178811875. / 945068544, 814220225. / 1159782912., -3700637. / 11593932, 61727. / 225920};
        // By how much the speeds, as one smooth curve through the six points, bring more to each point than the rule gave it
        static const std::array<std::array<double, 6>, 6> lacks = [] {
            std::array<std::array<double, 6>, 6> l{};
            for (int j = 0; j < 6; j++) {
                double c[6] = {1}, all = 1;  // the curve that is 1 at point j and 0 at the others
                int m = 0;
                for (int o = 0; o < 6; o++) if (o != j) { for (int q = ++m; q >= 0; q--) c[q] = (q > 0 ? c[q - 1] : 0) - at[o] * (q < m ? c[q] : 0); all *= at[j] - at[o]; }
                for (int s = 0; s < 6; s++) { double v = 0, p = at[s]; for (int q = 0; q < 6; q++, p *= at[s]) v += c[q] * p / (q + 1); l[size_t(s)][size_t(j)] = v / all - a[s][j]; }
            }
            return l;
        }();
        const double span = r.to - r.from, least = 1e-15 * r.to + 1e-20;
        double t = r.from, most = r.most > 0 ? r.most : span / 50;
        for (const Source& s : sources) if (s.wave.kind == Wave::Sine || s.wave.kind == Wave::Modulated) most = std::min(most, s.wave.slowest() / 8);
        for (const Line& l : lines) most = std::min(most, l.delay);
        if (looks_every > 0) most = std::min(most, looks_every);
        forget(&x);
        scale.assign(size_t(n), 0.);
        const auto least_size = [&](int i) { return r.sizes ? (*r.sizes)[size_t(i)] : 0.; };
        for (int i = 0; i < n; i++) scale[size_t(i)] = std::max(std::abs(x[size_t(i)]), least_size(i));
        begin_lines(x, t);
        std::vector<int> mind = r.mind;  // and a line gives what goes into it to its other end, as a curve
        for (const Line& l : lines) { for (int k : l.node) if (k >= 0) mind.push_back(k); for (int k : l.branch) mind.push_back(k); }
        // What goes on from step to step is what is stored. Of the rest only that counts which somebody looks at, or a switch or a condition: anything else can be as far off as it likes, for nothing hangs on it
        std::vector<char> asked(static_cast<size_t>(n), 0);
        for (int k : mind) asked[size_t(k)] = 1;
        for (const auto& d : devices) if (d->tips() || d->flips_at_once()) for (const parts::See& s : d->sees) for (int k : {s.plus, s.minus}) if (k >= 0) asked[size_t(k)] = 1;
        std::vector<double> corners;  // what comes out of a line, of corners that went into it, and the corners of sums of time
        for (const Part& p : net.parts) p.sum.moments(corners);
        const auto goes_in = [&](double when) { for (const Line& l : lines) if (corners.size() < 10000) corners.push_back(when + l.delay); };
        double kick = std::min(most, span * 1e-4), h = kick, calm = kick;  // calm: the last step before it got hard
        int near = 0, off_edge = 0;  // off_edge: steps in a row with every condition true or false
        int row = 0, many = 0, chain = 0;  // steps in a row without a solution; conditions that tipped over since many_t; and those at the same moment, one after the other
        double many_h = 0, many_t = 0;
        const auto to_edge = [&](const Values& at_x, double at_t) {
            if (!any_condition()) throw std::runtime_error("at " + text("%g", at_t) + " s " + (flipped_last.empty() ? "a switch" : flipped_last) + " turns on and off without end: what it does takes away the reason for it. Give it a distance between on and off (VH), or something that takes time");
            on_edge = true; off_edge = 0; hold(at_x, at_t, false); };
        struct Free { Whole& w; const Values& x; ~Free() { w.hold(x, 0, false); } } free{*this, x};
        hold(x, r.from, false);
        on_edge = false;
        std::vector<std::pair<double, double>> bad;  // the steps that it took back here: how long, and how far off
        const auto before = [&](double ten) { double o = INFINITY; for (const auto& [l, f] : bad) if (l >= ten) o = f; return o; };  // the last one that was at least so long
        bool fresh = true, first = true;
        std::array<Values, 6> k, xs, more;
        even.assign(entry.size(), 0.); for (const Fixed& f : c0) even[size_t(f.slot)] += f.v;
        since = nullptr;
        struct Since { Whole& w; ~Since() { w.since = nullptr; } } whole_again{*this};
        for (Values& m : more) m.resize(size_t(n));
        Values rough(static_cast<size_t>(n));
        Values q0(static_cast<size_t>(n)), bar(static_cast<size_t>(n)), e(static_cast<size_t>(n)), y;
        double corner = next_corner(t, corners);
        Values speed(static_cast<size_t>(n), 0.);
        while (t < r.to - least) {
            reached = t;
            if ((patience > 0 && rounds > patience) || std::chrono::steady_clock::now() > deadline) throw Endless{};
            tolerance(r.certain, 1e-6 * r.certain / 1e-4, 1e-9 * r.certain / 1e-4);
            const double end = corner > r.to - 1e-9 * span - 1e-12 * r.to ? r.to : corner;  // (an edge that begins where the run ends isn't a part of it)
            const auto was = memory();
            if (fresh) {  // what every charge does right after an edge: one tiny step, straight on
                const double from = t;
                if (first) { look(x, t, 1, 0, false); q0 = begin; for (int i = 0; i < n; i++) q0[size_t(i)] -= qv[size_t(i)]; }  // (it may begin with other charges than those of x)
                since = &x; gone.assign(size_t(n), 0.);
                look(x, t, 1, 0, false);
                if (first) for (int i = 0; i < n; i++) q0[size_t(i)] += qv[size_t(i)]; else q0 = qv;
                first = false;
                double tiny = std::max(1e-4 * std::min(kick, end - t), 1e-3 * least + 1e-22);
                // Small enough when a second one like it finds nearly the same speed; what it lacks is half of the difference
                double least_left = INFINITY, best = tiny;
                bool twice = false;
                for (int r_ = 0;; r_++) {
                    y = x;
                    rounding_of(x, 1 / tiny);
                    bool good = settle(y, t + tiny, 1 / tiny, q0, 60);
                    twice = false;
                    k[0] = rate;
                    if (good && r_ < 8) {
                        bar = q0;
                        for (int i = 0; i < n; i++) bar[size_t(i)] += tiny * k[0][size_t(i)];
                        xs[1] = y;
                        if (settle(xs[1], t + 2 * tiny, 1 / tiny, bar, 60)) {
                            for (int i = 0; i < n; i++) e[size_t(i)] = (rate[size_t(i)] - k[0][size_t(i)]) / 2;
                            now->solve(e);
                            mark();
                            const auto near_enough = [&](double much) { for (int i = 0; i < n; i++) if (stores[size_t(i)] && std::abs(e[size_t(i)]) > 0.1 * tol(i, y[size_t(i)]) + much * rough[size_t(i)]) return false; return true; };
                            if (!near_enough(0)) {
                                rounded(xs[1], 1 / tiny, rough);
                                good = near_enough(2);
                                // Shorter helps as long as what is left gets less with it. Once it doesn't, rounding is all that there is to see, and the one before was the best
                                double left = 0;
                                for (int i = 0; i < n; i++) if (stores[size_t(i)]) left = std::max(left, std::abs(e[size_t(i)]) / tol(i, y[size_t(i)]));
                                if (!good && left > 0.5 * least_left) { tiny = best; r_ = 7; memory(was); continue; }
                                if (left < least_left) { least_left = left; best = tiny; }
                            }
                        } else good = false;
                        twice = good;
                    }
                    if (good) break;
                    memory(was);
                    if (r_ == 3 && !held_on && !on_edge) { hold(x, t, true); chain = 0; }  // conditions that depend on each other can send each other round in circles: one after the other then
                    if (r_ == 12) throw std::runtime_error("at " + text("%g", t) + " s no step is small enough: " + worst + " doesn't settle");
                    tiny *= r_ < 8 ? 0.1 : 1e3;
                }
                // What this step ends with counts as what comes right after the edge, where a peak may be that falls from its first moment on. So shorter still, until what somebody looks at hardly moves within it
                for (int more_ = 0; twice && more_ < 8 && tiny > 1e-17; more_++) {
                    if (std::none_of(mind.begin(), mind.end(), [&](int i) { return std::abs(xs[1][size_t(i)] - y[size_t(i)]) > 3 * tol(i, y[size_t(i)]); })) break;
                    const double less_ = tiny / 10;
                    const auto here = memory();
                    Values one_ = y;
                    if (!settle(one_, t + less_, 1 / less_, q0, 60)) { memory(here); break; }
                    const Values speeds = rate;
                    bar = q0;
                    for (int i = 0; i < n; i++) bar[size_t(i)] += less_ * speeds[size_t(i)];
                    Values two_ = one_;
                    if (!settle(two_, t + 2 * less_, 1 / less_, bar, 60)) { memory(here); break; }
                    y = one_; xs[1] = two_; k[0] = speeds; tiny = less_;
                }
                t += tiny;
                fresh = false;
                sees({from, 1e-6 * (t - from), 2, {&x, &y}, this}); sees({from + 1e-6 * (t - from), (1 - 1e-6) * (t - from), 2, {&y, &y}, this});  // what nothing stores jumps at once
                leaves({from, t - from, 2, {&x, &y}, this});
                x = y;
                h = std::min(kick, end - t);
                // What tipped over can make other conditions do so, and those the first ones: then it stays on its edge
                if (!held_on && !on_edge) { hold(x, t, true); chain = 0; }
                else if (flips(x, t)) { fresh = true; if (++chain > 50) { to_edge(x, t); chain = 0; } }
                else chain = 0;
                continue;
            }
            bool last = false;
            if (t + h * 1.0001 >= end) { h = known_step(end - t, (end - t) * (1 - 1e-9)); last = true; } else { if (t + 2 * h > end) h = (end - t) / 2; h = known_step(h, 0.55 * h); }
            since = &x; gone.assign(size_t(n), 0.);
            look(x, t, 1, 0, false); q0 = qv;
            bool good = true;
            xs[0] = x;
            const double w = 4 / h;
            rounding_of(x, w);
            for (int s = 1; s < 6 && good; s++) {
                bar = q0;
                for (int j = 0; j < s; j++) if (a[s][j] != 0) { const double by = h * a[s][j]; const Values& kj = k[size_t(j)]; for (int i = 0; i < n; i++) bar[size_t(i)] += by * kj[size_t(i)]; }
                y = s == 1 ? x : s == 2 ? xs[1] : xs[size_t(s == 3 ? 1 : s - 1)];
                good = settle(y, t + at[s] * h, w, bar, 12);
                k[size_t(s)] = rate; xs[size_t(s)] = y;
            }
            double off = INFINITY, kept = INFINITY;  // kept: the same, only for what hangs on a charge or a flux
            if (good) {
                // How far off: the step with a rule of one order less, as far as it comes through in volts and amps
                for (int i = 0; i < n; i++) { double d = 0; for (int s = 0; s < 6; s++) d += (a[5][s] - less[s]) * k[size_t(s)][size_t(i)]; e[size_t(i)] = d * 4; }
                now->solve(e);
                mark();
                // Between its ends a step is exact to a lower order. The speeds of all six points together say better what each point should have: what it lacks goes through the same equations once more.
                // When that is a lot, something in it isn't smooth, and then no curve through six points is to be trusted
                for (int s = 1; s < 5; s++) {
                    Values& m = more[size_t(s)];
                    for (int i = 0; i < n; i++) { double d = 0; for (int j = 0; j < 6; j++) d += lacks[s][j] * k[size_t(j)][size_t(i)]; m[size_t(i)] = 4 * d; }
                    now->solve(m);
                    for (int i = 0; i < n; i++) xs[size_t(s)][size_t(i)] += m[size_t(i)];
                }
                const auto judge = [&](const Values* rough) {
                    const auto over = [&](double d, int i) { return (std::abs(d) - (rough ? 3 * (*rough)[size_t(i)] : 0)) / tol(i, xs[5][size_t(i)]); };
                    off = kept = 0;
                    for (int i = 0; i < n; i++) { const double o = over(e[size_t(i)], i); if (o > off && (stores[size_t(i)] || asked[size_t(i)])) { off = o; worst_at = i; } if (stores[size_t(i)]) kept = std::max(kept, o); }
                    // And where somebody looks at the curve itself, for a peak or an average, how well it follows. What stores nothing, such as the far side of a diode without capacitance, has no other way to tell: every point of it
                    // is right, and the curve between them may not be
                    double bends = 0;
                    const double clock = 2e-15 * t / h;  // the time itself is rounded, and what moves fast moves with that
                    for (int i : mind) {
                        const std::array<double, 6> v{xs[0][size_t(i)], xs[2][size_t(i)], xs[1][size_t(i)], xs[3][size_t(i)], xs[4][size_t(i)], xs[5][size_t(i)]};
                        const auto [low, high] = std::minmax_element(v.begin(), v.end());
                        const double o = over(bent(v), i) - (*high - *low) * clock / tol(i, xs[5][size_t(i)]);
                        if (o > bends) { bends = o; if (o > kBends * std::max(off, 1.)) worst_at = i; }
                    }
                    off = std::max(off, bends / kBends);
                };
                judge(nullptr);
                if (off > 1) { rounded(xs[5], w, rough); judge(&rough); }  // or is it only what rounding does, with a step as short as this?
            }
            // Volts that jump: nothing stores them, as behind a diode without capacitance when the amps of its coil have run out. A smaller step makes the jump no smaller, and what is stored goes on smoothly: so across
            const bool jump = off > 1 && kept <= 1 && h < 1e-2 * std::sqrt(r.certain / 1e-4) * calm && off > 0.3 * before(10 * h);  // (something steep gets smaller with the step, a jump doesn't)
            if (!(off <= 1) && !jump) {
                if (good) bad.push_back({h, off});
                if (good) if (const double c = corner_in(xs, t, h); c > 0.02 && c < 0.98) { h *= c; continue; }
                again++; memory(was); near = 3;
                const double by = good ? std::clamp(0.9 * std::pow(off, -0.25), 0.1, 0.7) : 0.125;
                if (!good && ++row > 6 && !on_edge && any_condition()) { to_edge(x, t); row = 0; h *= 1e5; continue; }
                h *= by;
                if (h < least * 10) {
                    if (!good) throw std::runtime_error("at " + text("%g", t) + " s no step is small enough: " + (worst.empty() ? "nothing" : worst) + " doesn't settle");
                    // A sum with a step in it, such as IF(V(a)>1, 5, 0): nothing between before and after, so it goes across
                } else continue;
            }
            // Something that only happens between two points of this step, such as a diode that conducts for a moment at the top of a sine. Where nothing moves that fast it can't be: short steps go without
            if (!jump && h > 0.02 * most) if (const double f = between(xs, at, t, h); f < 1) { memory(was); again++; near = 3; h *= std::max(f, 0.05); continue; }
            if (!jump) { const double c = corner_in(xs, t, h); if (c < 0.999 || h > 1e-3 * calm) if (const double f = knee(xs, k, t, h, mind, c < 0.999 ? c : 1); f < 1) { memory(was); again++; near = 3; h *= f; continue; } }
            // A switch that flips on the way: back to that moment
            if (const double f = first_flip(xs, at, t, h); f < 1) {
                const double past = std::max(least * 100, 0.01 * r.certain * h);  // so far beyond that moment it may end
                if ((1 - f) * h > past) { memory(was); again++; near = 3; h = std::min(f * h + past / 2, 0.999 * h); continue; }
            }
            row = 0;
            if (on_edge) { off_edge = Formula::between == 0 ? off_edge + 1 : 0; if (off_edge == 10) { on_edge = false; hold(xs[5], last ? end : t + h, true); } }
            steps++; if (near > 0) { near--; calm = std::max(h, calm); } else { calm = h; bad.clear(); }
            const Piece piece = jump ? Piece{t, h, 2, {&xs[0], &xs[5]}, this} : Piece{t, h, 6, {&xs[0], &xs[2], &xs[1], &xs[3], &xs[4], &xs[5]}, this};
            if (jump) { jumps++; near = 0; }
            sees(piece); leaves(piece);
            x = xs[5]; k[0] = k[5];
            t = last ? end : t + h;
            const double fade = std::exp2(-h / (0.05 * span));
            for (int i = 0; i < n; i++) scale[size_t(i)] = std::max({scale[size_t(i)] * fade, std::abs(x[size_t(i)]), least_size(i)});
            const bool passed = last && end < r.to, flipped = flips(x, passed ? t + 10 * least : t);  // (a condition on time itself tips over right behind its corner)
            if (flipped && !on_edge) {  // to and fro without getting on: what holds it on its edge isn't there, so it would go on for ever
                if (many++ == 0 || t - many_t > 1e-3 * many_h) { many = 1; many_t = t; many_h = calm; }
                if (many > 60) { to_edge(x, t); many = 0; }
            }
            if (passed || flipped || jump) { goes_in(t); corner = next_corner(t, corners); }
            if (flipped || jump || passed) {  // what comes next begins anew
                fresh = true;
                kick = std::min(most, std::max(jump ? 0.1 * calm : flipped ? calm : h, passed ? 1e-3 * (std::min(corner, r.to) - t) : 0));
                h = kick;
                continue;
            }
            h = std::min(most, h * std::clamp(0.9 * std::pow(std::max(off, 1e-8), -0.25), 0.3, 5.));
        }
    }
    std::vector<int> behind(const std::string& part) const {  // the unknowns that its watts hang on
        std::vector<int> all;
        for (const Warm& w : warm) if (w.part == part || (w.part.size() > part.size() && w.part[part.size()] == '.' && w.part.starts_with(part))) {
            for (int k : {w.a, w.b, w.amps}) if (k >= 0) all.push_back(k);
            if (w.device >= 0) for (const parts::See& s : devices[size_t(w.device)]->sees) for (int k : {s.plus, s.minus}) if (k >= 0) all.push_back(k);
        }
        return all;
    }
    int unknowns() const { return n; }
    // What a part turns into heat at x, in watts: amps times volts over everything in it that lets current through. What goes into its charges comes back and isn't heat. Below zero: it gives, as a supply does
    double heat(const std::string& part, const Values& x, double t) {
        const auto v = [&](int i) { return i < 0 ? 0. : x[size_t(i)]; };
        double all = 0;
        for (const Warm& w : warm) if (w.part == part || (w.part.size() > part.size() && w.part[part.size()] == '.' && w.part.starts_with(part))) {
            if (w.ohms > 0 && w.amps >= 0) { const double i = x[size_t(w.amps)]; all += i * i * w.ohms; }
            else if (w.ohms > 0) { const double d = v(w.a) - v(w.b); all += d * d / w.ohms; }
            else if (w.amps >= 0) all += (v(w.a) - v(w.b)) * x[size_t(w.amps)];
            else if (w.device <= -3) { const Source& s = sources[size_t(-3 - w.device)]; all += (v(w.a) - v(w.b)) * (moving ? s.wave.at(t) : s.rest); }
            else {
                parts::Device& q = *devices[size_t(w.device)];
                const size_t ns = q.sees.size(), nf = q.flows.size();
                const Values kept = q.last;
                seen_by(q, x, u); q.last = u;
                amps.assign(nf, 0.); charge.assign(nf, 0.); gs.assign(nf * ns, 0.); cs.assign(nf * ns, 0.);
                q.at(u.data(), amps.data(), charge.data(), gs.data(), cs.data(), t);
                q.last = kept;
                double way = 1;
                for (const auto& [d, s] : turned) if (d == size_t(w.device)) way = s;
                for (size_t f = 0; f < nf; f++) all += way * amps[f] * (w.amps == -2 ? v(w.a) - v(w.b) : v(q.flows[f].from) - v(q.flows[f].to));
            }
        }
        return all;
    }
    bool warms(const std::string& part) const { return std::any_of(warm.begin(), warm.end(), [&](const Warm& w) { return w.part == part || (w.part.size() > part.size() && w.part[part.size()] == '.' && w.part.starts_with(part)); }); }  // (or a subcircuit: all that is in it)
    std::string text(const char* f, double v) const { char b[40]; snprintf(b, sizeof b, f, v); return b; }
    const Netlist& net;
    std::vector<std::string> watched;
    std::vector<int> watch_at;                        // of each watched name: its unknown
    std::vector<std::unique_ptr<parts::Device>> devices;
private:
    struct Fixed { int slot; double v; };
    struct Warm { std::string part; int device, a, b; double ohms; int amps; };  // a piece of a part that gets warm: a resistor, a device (its flows, or -2: volts from a to b), or a branch with its amps
    struct Source { int plus, minus, branch; Wave wave; double rest, ac, degrees; };
    struct Place { std::vector<std::array<int, 4>> slot; };  // of each device: for each flow and each thing it sees, where its slope goes
    struct Sent { double t, h; int points; std::array<std::array<double, 6>, 2> v; };  // what left both ends during one step, as the curve through its points
    struct Line { double ohms, delay; int node[4], branch[2], far[2][3]; std::vector<Sent> past; };
    std::vector<Entry> entry;
    std::unordered_map<int64_t, int> slot_of;
    std::vector<Fixed> g0, c0;
    std::vector<Source> sources;
    double looks_every = 0;        // with a sum of time in it: nothing says when that moves, so it looks at least so often
    std::vector<size_t> off_ones;  // devices that are to be found off at rest
    bool sleeping = false;         // and for now they aren't there
    std::vector<Warm> warm;
    std::vector<Place> place;
    std::vector<Line> lines;
    std::unique_ptr<Lopsided<double>> solver;
    std::unique_ptr<Lopsided<C>> complex;
    Values gv, cv, iv, qv, rate, jac, scale;
    std::vector<C> buffer;
    double rel = 1e-4, volt = 1e-6, amp = 1e-9;
    std::string worst;
    int worst_at = 0;
    Values u, amps, charge, gs, cs;
    std::vector<int> diagonal;
    std::vector<char> stores;

    int slot(int r, int c) {
        if (r < 0 || c < 0) return -1;
        const auto [f, is_new] = slot_of.try_emplace(int64_t(r) << 32 | unsigned(c), int(entry.size()));
        if (is_new) entry.push_back({r, c});
        return f->second;
    }
    void g(int r, int c, double v) { if (const int s = slot(r, c); s >= 0) g0.push_back({s, v}); }
    void c(int r, int k, double v) { if (const int s = slot(r, k); s >= 0) c0.push_back({s, v}); }
    void between(int a, int b, double v, bool charge) { const auto put = [&](int r, int k, double w) { charge ? c(r, k, w) : g(r, k, w); }; put(a, a, v); put(b, b, v); put(a, b, -v); put(b, a, -v); }
    // Less than a microohm: its amps are an unknown of their own, for the volts across it would be lost in rounding
    static bool next_to_nothing(const Part& p) { return p.kind == 'r' && p.sum.node.empty() && std::abs(p.value) < 1e-6; }
    struct Swings { int a, b; double more; };
    std::vector<Swings> swings_as;  // resistors with an ac= of their own: what they let through more, for small signals
    void small_slopes() { for (const Swings& q : swings_as) { const auto put = [&](int r, int k, double v) { if (r >= 0 && k >= 0) gv[size_t(slot_of.at(int64_t(r) << 32 | unsigned(k)))] += v; }; put(q.a, q.a, q.more); put(q.b, q.b, q.more); put(q.a, q.b, -q.more); put(q.b, q.a, -q.more); } }
    int branch(const std::string& part, int a, int b) {
        const int k = n++;
        name.push_back("i(" + part + ")"); amps_at[part] = k;
        g(a, k, 1); g(b, k, -1); g(k, a, 1); g(k, b, -1);
        return k;
    }
    int inner(const std::string& of) { const int k = extra++; (void)of; return k; }
    int extra = 0;

    void build() {
        // Nodes first, those inside of parts too, then amps
        const double celsius = net.celsius;
        std::vector<std::string> inside;
        nodes = int(net.nodes.size());
        for (const std::string& s : net.nodes) name.push_back("v(" + s + ")");
        const auto fresh = [&](const std::string& of) { name.push_back("v(" + of + ")"); return nodes++; };
        struct Later { const Part* p; std::vector<int> at; };
        std::vector<Later> all;
        std::vector<std::function<void()>> then;
        std::set<std::string> ask(watched.begin(), watched.end());
        // A watched part that has no amps of its own gets a wire in front whose amps are known
        for (const Part& p : net.parts) {
            Later l{&p, p.at};
            std::map<size_t, std::string> wired;  // pins that have such a wire already: I(M1) and Id(M1) are the same amps
            for (const std::string& a : ask) if (const size_t colon = a.find(':'); a.compare(0, colon, p.name) == 0) {
                const std::string letters = p.kind == 'q' ? "cbes" : p.kind == 'm' || p.kind == 'j' ? "dgsb" : p.kind == 'd' ? "ak" : "ab";
                const size_t pin = colon == std::string::npos ? 0 : letters.find(a[colon + 1]);
                if (pin >= p.at.size()) throw std::runtime_error(p.name + " has no pin " + a.substr(colon + 1) + ": it has " + letters.substr(0, p.at.size()));
                if (colon == std::string::npos && (p.kind == 'v' || p.kind == 'l' || (p.kind == 'b' && p.volts) || p.kind == 't' || next_to_nothing(p))) continue;
                if (const auto f = wired.find(pin); f != wired.end()) { then.push_back([this, a, had = f->second] { amps_at[a] = amps_at.at(had); }); continue; }
                wired[pin] = a;
                const int mid = fresh(a + "#"), out = p.at[pin]; l.at[pin] = mid;
                then.push_back([this, a, out, mid] { branch(a, out, mid); });
            }
            all.push_back(l);
        }
        for (Later& l : all) {
            const Part& p = *l.p;
            const Model* const m = p.model;
            const auto has = [&](const char* w, double without) { const auto f = p.has.find(w); return f == p.has.end() ? without : f->second; };
            const double area = has("area", 1) * (p.kind == 'd' || p.kind == 'q' || p.kind == 'j' || p.kind == 'm' ? has("m", 1) : 1);
            // How warm it is: what the part says, else what its model says for good or on top of the rest (PSpice)
            const double own = p.has.count("temp") ? has("temp", celsius) : m && m->says("t_abs") ? m->of("t_abs", 27) : celsius + (m ? m->of("t_rel_global", 0) + m->of("t_rel_local", 0) : 0);
            const auto through = [&](int from, double ohms, const char* what) {  // a resistor inside the part, and the node behind it
                if (!(ohms > 0)) return from;
                const int k = fresh(p.name + what);
                then.push_back([this, from, k, ohms] { between(from, k, 1 / ohms, false); });
                warm.push_back({p.name, -1, from, k, ohms, -1});
                return k;
            };
            struct Off { Whole& w; const Part& p; size_t from; ~Off() { if (p.has.count("off")) for (size_t d = from; d < w.devices.size(); d++) w.off_ones.push_back(d); } } note_off{*this, p, devices.size()};
            switch (p.kind) {
                case 'd': {
                    parts::only(*m, parts::kDiode, {{"level", 1}});
                    auto d = std::make_unique<parts::Diode>();
                    d->j = parts::diode_of(*m, area, own, has("pj", m->of("pj", 0)) * has("m", 1)); d->name = p.name;
                    const double warm = own - m->of("tnom", 27);
                    const int a = through(l.at[0], m->of("rs", 0) / area * (1 + m->of("trs1", 0) * warm + m->of("trs2", 0) * warm * warm), "#a");
                    d->sees = {{a, l.at[1]}}; d->flows = {{a, l.at[1]}};
                    devices.push_back(std::move(d));
                    break;
                }
                case 'q': {
                    parts::only(*m, parts::kBipolar, {{"level", 1}, {"rco", 0}, {"qco", 0}, {"iss", 0}});
                    auto d = std::make_unique<parts::Bipolar>();
                    d->name = p.name;
                    const double s = m->kind == "npn" ? 1 : -1, t = own + parts::kZero, t0 = m->of("tnom", 27) + parts::kZero, r = t / t0, vt = parts::thermal(own), eg = m->of("eg", 1.11), xti = m->of("xti", 3), xtb = m->of("xtb", 0), fi = std::exp((r - 1) * eg / vt) * std::pow(r, xti), fb = std::pow(r, xtb);
                    const auto of = [&](std::initializer_list<const char*> words, double without) { for (const char* w : words) if (m->says(w)) return m->of(w, 0); return without; };
                    d->vt = vt; d->is = m->of("is", 1e-16) * area * fi; d->bf = m->of("bf", 100) * fb; d->nf = m->of("nf", 1); d->vaf = of({"vaf", "va"}, 0); d->ikf = of({"ikf", "ik"}, 0) * area; d->ne = m->of("ne", 1.5); d->br = m->of("br", 1) * fb; d->nr = m->of("nr", 1); d->var = of({"var", "vb"}, 0); d->ikr = m->of("ikr", 0) * area; d->nc = m->of("nc", 2);
                    d->ise = of({"ise"}, m->says("c2") ? m->of("c2", 0) * m->of("is", 1e-16) : 0) * area * std::pow(fi, 1 / d->ne) / fb; d->isc = of({"isc"}, m->says("c4") ? m->of("c4", 0) * m->of("is", 1e-16) : 0) * area * std::pow(fi, 1 / d->nc) / fb;
                    d->rb = m->of("rb", 0) / area; d->irb = m->of("irb", 0) * area; d->rbm = m->of("rbm", 0) / area;
                    const auto joint = [&](double& c_, double& v_, double& mj, double c, double v, double m_) { const double vj = std::abs(r - 1) < 1e-12 ? v : v * r - 3 * vt * std::log(r) - parts::gap(t0) * r + parts::gap(t); c_ = c * area * (1 + m_ * (4e-4 * (t - t0) + 1 - vj / v)); v_ = vj; mj = m_; };
                    joint(d->cje, d->vje, d->mje, m->of("cje", 0), of({"vje", "pe"}, 0.75), of({"mje", "me"}, 0.33)); joint(d->cjc, d->vjc, d->mjc, m->of("cjc", 0), of({"vjc", "pc"}, 0.75), of({"mjc", "mc"}, 0.33)); joint(d->cjs, d->vjs, d->mjs, of({"cjs", "ccs"}, 0), of({"vjs", "ps"}, 0.75), of({"mjs", "ms"}, 0));
                    d->xcjc = m->of("xcjc", 1); d->fc = std::min(m->of("fc", 0.5), 0.9999); d->tf = m->of("tf", 0); d->xtf = m->of("xtf", 0); d->vtf = m->of("vtf", 0); d->itf = m->of("itf", 0) * area; d->tr = m->of("tr", 0); d->kf = m->of("kf", 0); d->af = m->of("af", 1);
                    d->crit_f = parts::critical(d->is, d->nf * vt); d->crit_r = parts::critical(d->is, d->nr * vt); d->nk = m->of("nk", 0.5);
                    const int c_ = through(l.at[0], m->of("rc", 0) / area, "#c"), e = through(l.at[2], m->of("re", 0) / area, "#e"), b = l.at[1], bi = d->rb > 0 ? fresh(p.name + "#b") : b, sub = l.at.size() > 3 ? l.at[3] : -1;
                    d->sees = {{bi, e, s}, {bi, c_, s}, {sub, c_, s}, {b, c_, s}, {b, bi, s}};
                    d->flows = {{bi, e}, {bi, c_}, {c_, e}, {b, bi}, {b, c_}, {sub, c_}};
                    turned.push_back({devices.size(), s});
                    devices.push_back(std::move(d));
                    break;
                }
                case 'j': {
                    parts::only(*m, parts::kJunction, {{"level", 1}});
                    auto d = std::make_unique<parts::JunctionFet>();
                    d->name = p.name;
                    const double s = m->kind == "njf" ? 1 : -1, warm = own - m->of("tnom", 27);
                    d->vto = (m->says("vto") ? m->of("vto", -2) : m->of("vt0", -2)) * (m->kind == "njf" ? 1 : 1) + m->of("vtotc", 0) * warm; d->beta = m->of("beta", 1e-4) * area * std::pow(1.01, m->of("betatce", 0) * warm); d->lambda = m->of("lambda", 0); d->alpha = m->of("alpha", 0); d->vk = m->of("vk", 0);
                    Model q = *m;  // its two junctions are diodes
                    q.has = {{"is", m->of("is", 1e-14)}, {"n", m->of("n", 1)}, {"cjo", m->of("cgs", 0)}, {"vj", m->of("pb", 1)}, {"m", m->of("m", 0.5)}, {"fc", m->of("fc", 0.5)}, {"tnom", m->of("tnom", 27)}};
                    d->gs = parts::diode_of(q, area, own); q.has["cjo"] = m->of("cgd", 0); d->gd = parts::diode_of(q, area, own);
                    const int dr = through(l.at[0], m->of("rd", 0) / area, "#d"), g_ = l.at[1], so = through(l.at[2], m->of("rs", 0) / area, "#s");
                    d->sees = {{g_, so, s}, {g_, dr, s}}; d->flows = {{dr, so}, {g_, so}, {g_, dr}};
                    turned.push_back({devices.size(), s});
                    devices.push_back(std::move(d));
                    break;
                }
                case 'm': if (m->kind == "vdmos") vertical(p, l.at, area, own, through, then, fresh); else field(p, l.at, own, through, fresh); break;
                default: break;
            }
        }
        for (size_t d = 0; d < devices.size(); d++) { const std::string& w = devices[d]->name; warm.push_back({w.substr(0, w.find(" (")), int(d), 0, 0, 0, -1}); }
        name_end = nodes;
        n = nodes;
        // Now everything that has amps of its own
        for (auto& f : then) f();
        for (int k : net.alone()) g(k, k, 1);
        if (net.rshunt > 0) for (int k = 0; k < nodes; k++) g(k, k, 1 / net.rshunt);
        for (const Later& l : all) {
            const Part& p = *l.p;
            const int a = l.at.empty() ? -1 : l.at[0], b = l.at.size() > 1 ? l.at[1] : -1;
            switch (p.kind) {
                case 'r': if (next_to_nothing(p)) { const int k = branch(p.name, a, b); g(k, k, -p.value); warm.push_back({p.name, -1, a, b, p.value, k}); } else if (p.sum.node.empty()) { if (p.ac > 0) swings_as.push_back({a, b, 1 / p.ac - 1 / p.value}); between(a, b, 1 / p.value, false); warm.push_back({p.name, -1, a, b, p.value, -1}); } else { warm.push_back({p.name, int(devices.size()), a, b, 0, -2}); sum(p, a, b, true); } break;
                case 'c': between(a, b, p.value, true); if (p.begins) across.push_back({a, b, *p.begins, p.value}); break;
                case 'l': { if (p.begins) begins.push_back({-1 - n, *p.begins}); const int k = branch(p.name, a, b); c(k, k, -p.value); break; }
                case 'v': sources.push_back({a, b, branch(p.name, a, b), p.wave, p.value, p.ac, p.degrees}); warm.push_back({p.name, -1, a, b, 0, amps_at.at(p.name)}); break;
                case 'i': warm.push_back({p.name, -3 - int(sources.size()), a, b, 0, -3}); sources.push_back({a, b, -1, p.wave, p.value, p.ac, p.degrees}); break;
                case 'b': { const int k = int(devices.size()); sum(p, a, b, false); warm.push_back({p.name, p.volts ? -1 : k, a, b, 0, p.volts ? amps_at.at(p.name) : -2}); break; }
                case 's': {
                    std::unique_ptr<parts::Device> d;
                    const Model& m = *p.model;
                    const bool by_amps = !p.watches.empty(), hard = m.kind == "sw" || m.kind == "csw";
                    if (!hard) { auto s = std::make_unique<parts::SoftSwitch>(); s->ron = m.of("ron", 1); s->roff = m.of("roff", 1e6); s->von = m.of(by_amps ? "ion" : "von", by_amps ? 1e-3 : 1); s->voff = m.of(by_amps ? "ioff" : "voff", 0); d = std::move(s); }
                    else { auto s = std::make_unique<parts::HardSwitch>(); s->ron = m.of("ron", 1); s->roff = m.of("roff", 1e12); s->vt = m.of(by_amps ? "it" : "vt", 0); s->vh = m.of(by_amps ? "ih" : "vh", 0); if (s->vh < 0) { auto t = std::make_unique<parts::SoftSwitch>(); t->ron = s->ron; t->roff = s->roff; t->von = s->vt - s->vh; t->voff = s->vt + s->vh; d = std::move(t); } else d = std::move(s); }
                    d->name = p.name; d->sees = {by_amps ? parts::See{amps_at.count(p.watches) ? amps_at.at(p.watches) : -2, -1} : parts::See{l.at[2], l.at[3]}, {a, b}}; d->flows = {{a, b}};
                    if (by_amps && !amps_at.count(p.watches)) waits.push_back({devices.size(), 0, p.watches});
                    warm.push_back({p.name, int(devices.size()), a, b, 0, -2});
                    devices.push_back(std::move(d));
                    break;
                }
                case 't': {
                    Line t{};
                    t.ohms = p.has.at("z0"); t.delay = p.has.at("td");
                    for (int i = 0; i < 4; i++) t.node[i] = l.at[size_t(i)];
                    for (int s = 0; s < 2; s++) { const int k = n++; name.push_back("i(" + p.name + (s ? "#2)" : ")")); if (!s) amps_at[p.name] = k; t.branch[s] = k; }
                    for (int s = 0; s < 2; s++) {  // v - Z i here = v + Z i at the other end, one delay ago
                        const int k = t.branch[s], o = t.branch[1 - s], p_ = t.node[2 * s], m_ = t.node[2 * s + 1], fp = t.node[2 - 2 * s], fm = t.node[3 - 2 * s];
                        g(p_, k, 1); g(m_, k, -1); g(k, p_, 1); g(k, m_, -1); g(k, k, -t.ohms);
                        t.far[s][0] = slot(k, fp); t.far[s][1] = slot(k, fm); t.far[s][2] = slot(k, o);
                    }
                    lines.push_back(t);
                    break;
                }
                case 'y': {
                    // At each port what comes back is S times what goes in, with a = (v + R i) / 2 and b = (v - R i) / 2. Each pole of each port is an unknown of its own that follows a: z' = pole z + a
                    const Fitted& f = *p.fit;
                    const int many = f.ports, shared = p.at.back();
                    std::vector<int> amps_of_port;
                    for (int j = 0; j < many; j++) { const int k = n++; name.push_back("i(" + p.name + "#" + std::to_string(j + 1) + ")"); if (!j) amps_at[p.name] = k; amps_at[p.name + "#" + std::to_string(j + 1)] = k; amps_of_port.push_back(k); g(p.at[size_t(j)], k, 1); g(shared, k, -1); }
                    const auto a_of = [&](int row, int j, double much) { const int v = p.at[size_t(j)], k = amps_of_port[size_t(j)]; g(row, v, much / 2); g(row, shared, -much / 2); g(row, k, much * f.ohms / 2); };
                    for (int i = 0; i < many; i++) { const int row = amps_of_port[size_t(i)]; g(row, p.at[size_t(i)], 0.5); g(row, shared, -0.5); g(row, row, -0.5 * f.ohms); for (int j = 0; j < many; j++) a_of(row, j, -f.direct[size_t(i * many + j)]); }
                    for (size_t q = 0; q < f.pole.size(); q++) for (int j = 0; j < many; j++) {
                        const std::complex<double> o = f.pole[q];
                        const double size = std::abs(o);
                        const int x1 = n++, x2 = o.imag() != 0 ? n++ : -1;  // size times z: then it is as large as a
                        for (int k : {x1, x2}) if (k >= 0) name.push_back(p.name + " inside");
                        c(x1, x1, -1 / size); g(x1, x1, o.real() / size); a_of(x1, j, 1);
                        if (x2 >= 0) { g(x1, x2, -o.imag() / size); c(x2, x2, -1 / size); g(x2, x1, o.imag() / size); g(x2, x2, o.real() / size); }
                        for (int i = 0; i < many; i++) { const std::complex<double> r = f.residue[q * size_t(many * many) + size_t(i * many + j)] / size; const int row = amps_of_port[size_t(i)]; if (x2 < 0) g(row, x1, -r.real()); else { g(row, x1, -2 * r.real()); g(row, x2, 2 * r.imag()); } }
                    }
                    break;
                }
                default: break;
            }
        }
        for (const Coupling& k : net.couplings) for (size_t i = 0; i < k.coils.size(); i++) for (size_t j = 0; j < i; j++) {
            const Part *a = net.part(k.coils[i]), *b = net.part(k.coils[j]);
            if (!a || !b || a->kind != 'l' || b->kind != 'l') throw std::runtime_error(k.where + ": " + k.name + " couples " + (!a || a->kind != 'l' ? k.coils[i] : k.coils[j]) + ", and there is no such coil");
            const double m = k.k * std::sqrt(a->value * b->value);
            c(amps_at.at(a->name), amps_at.at(b->name), -m); c(amps_at.at(b->name), amps_at.at(a->name), -m);
        }
        const auto amps_of = [&](const std::string& w) { const auto f = amps_at.find(w); if (f == amps_at.end()) throw std::runtime_error("a sum asks for the amps of " + w + ", and there is no such part"); return f->second; };
        for (const std::string& w : watched) watch_at.push_back(amps_of(w));
        for (const auto& [d, s, w] : waits) devices[d]->sees[s].plus = amps_of(w);
        for (auto& d : devices) for (parts::See& s : d->sees) { if (s.plus < -1) s.plus = watch_at[size_t(-2 - s.plus)]; }
        for (size_t i = 0; i < size_t(nodes); i++) diagonal.push_back(slot(int(i), int(i)));
        for (const auto& d : devices) {
            Place p;
            for (const parts::Flow& f : d->flows) for (const parts::See& s : d->sees) p.slot.push_back({slot(f.from, s.plus), slot(f.from, s.minus), slot(f.to, s.plus), slot(f.to, s.minus)});
            place.push_back(std::move(p));
            d->last.assign(d->sees.size(), 0);
        }
        if (net.runs.time) for (const Part& p : net.parts) if (p.sum.in_time()) looks_every = net.runs.time->looks_every();
        gv.resize(entry.size()); cv.resize(entry.size()); jac.resize(entry.size()); iv.resize(size_t(n)); qv.resize(size_t(n)); rate.resize(size_t(n));
        solver = std::make_unique<Lopsided<double>>(n, entry);
        straight = std::all_of(devices.begin(), devices.end(), [](const auto& d) { return dynamic_cast<const parts::HardSwitch*>(d.get()); });
    }
    std::vector<std::pair<int, double>> begins;  // ic= of coils: unknown -1-k
    struct Begin { int a, b; double v, farads; };
    std::vector<std::pair<int, double>> held_at;  // nodes held at a voltage while the point of rest is looked for
    std::vector<Begin> across;                   // and of capacitors
    std::vector<std::pair<size_t, double>> turned;  // devices of the other polarity: their amps and charges run the other way
    struct Waits { size_t device, see; std::string for_; };
    std::vector<Waits> waits;
    int name_end = 0;

    void sum(const Part& p, int a, int b, bool ohms) {
        auto d = std::make_unique<parts::BySum>();
        d->f = p.sum; d->ohms = ohms; d->name = p.name; d->f.find_tips();
        for (size_t i = 0; i < p.sum.leaves.size(); i++) { d->sees.push_back({p.sum.leaves[i].plus, p.sum.leaves[i].minus}); d->f.leaves[i] = {int(i), -1}; }
        if (ohms) d->sees.push_back({a, b});
        if (p.kind == 'b' && p.volts) { const int k = branch(p.name, a, b); d->flows = {{-1, k}}; } else d->flows = {{a, b}};
        devices.push_back(std::move(d));
    }
    template <class Through, class Fresh> void field(const Part& p, const std::vector<int>& at, double own, const Through& through, const Fresh&) {
        const Model& m = *p.model;
        const int level = int(m.of("level", 1));
        if (level != 1 && level != 3) throw std::runtime_error(m.where + ": the model " + m.name + " is a MOSFET of level " + std::to_string(level) + ", and only 1, 3 and vdmos are here. Its datasheet's numbers can make one: circuit --make (--help parts)");
        parts::only(m, parts::kField, {{"utra", 0}, {"jssw", 0}});
        auto d = std::make_unique<parts::Field>();
        d->name = p.name; d->level = level;
        const double s = m.kind == "nmos" ? 1 : -1, t = own + parts::kZero, t0 = m.of("tnom", 27) + parts::kZero, r = t / t0, vt = parts::thermal(own), many = p.has.count("m") ? p.has.at("m") : 1;
        const double w = p.has.count("w") ? p.has.at("w") : m.of("w", 1e-4), l = p.has.count("l") ? p.has.at("l") : m.of("l", 1e-4), ld = m.of("ld", 0), leff = l - 2 * ld;
        if (!(leff > 0) || !(w > 0)) throw std::runtime_error(p.where + ": " + p.name + " has a channel without width or length");
        const double tox = m.of("tox", d->level == 3 ? 1e-7 : 0), cox = tox > 0 ? 3.9 * 8.854214871e-12 / tox : 0, uo = m.says("uo") ? m.of("uo", 600) : m.of("u0", 600), nsub = m.of("nsub", 0), ni = 1.45e10;
        double phi = m.of("phi", nsub > 0 ? std::max(0.1, 2 * vt * std::log(nsub / ni)) : 0.6);
        double gamma = m.says("gamma") ? m.of("gamma", 0) : nsub > 0 && cox > 0 ? std::sqrt(2 * 11.7 * 8.854214871e-12 * parts::kCharge * nsub * 1e6) / cox : 0;
        double vto = m.says("vto") ? m.of("vto", 0) : m.of("vt0", 0);
        if (!m.says("vto") && !m.says("vt0") && nsub > 0 && cox > 0) {  // from how it is made
            const double eg = parts::gap(t0), gate = m.of("tpg", 1) == 0 ? 3.2 : 3.25 + eg / 2 + s * m.of("tpg", 1) * eg / 2 * -1, work = gate - (3.25 + eg / 2 + s * phi / 2);
            vto = work - m.of("nss", 0) * 1e4 * parts::kCharge / cox + s * (gamma * std::sqrt(phi) + phi);
        }
        vto *= s;  // above zero: it is off without a gate voltage
        const double kp = (m.says("kp") ? m.of("kp", 2e-5) : cox > 0 ? uo * 1e-4 * cox : 2e-5) / std::pow(r, 1.5);
        const double phit = r * phi - (std::abs(r - 1) < 1e-12 ? 0 : 3 * vt * std::log(r) + parts::gap(t0) * r - parts::gap(t));
        d->phi = phit; d->gamma = gamma; d->vt = vt; d->lambda = m.of("lambda", 0); d->beta = kp * w / leff * many; d->leff = leff; d->weff = w; d->ld = ld;
        d->vbi = vto - gamma * std::sqrt(phi) + (std::abs(r - 1) < 1e-12 ? 0 : 0.5 * (parts::gap(t0) - parts::gap(t)) + 0.5 * (phit - phi)); d->vto = d->vbi + gamma * std::sqrt(phit);
        d->theta = m.of("theta", 0); d->vmax = m.of("vmax", 0); d->eta = m.of("eta", 0); d->kappa = m.of("kappa", 0.2); d->delta = m.of("delta", 0); d->nfs = m.of("nfs", 0); d->kf = m.of("kf", 0); d->af = m.of("af", 1); d->xj = m.of("xj", 0); d->cox_area = cox; d->uo = uo * 1e-4;
        d->alpha = nsub > 0 ? 2 * 11.7 * 8.854214871e-12 / (parts::kCharge * nsub * 1e6) : 0; d->xd = std::sqrt(d->alpha);
        d->ox.cox = m.says("tox") || d->level == 3 ? cox * w * leff * many : 0; d->ox.cgso = m.of("cgso", 0) * w * many; d->ox.cgdo = m.of("cgdo", 0) * w * many; d->ox.cgbo = m.of("cgbo", 0) * leff * many;
        const double ad = p.has.count("ad") ? p.has.at("ad") : 0, as = p.has.count("as") ? p.has.at("as") : 0;
        Model q = m;
        q.has = {{"is", 1}, {"vj", m.of("pb", 0.8)}, {"m", m.of("mj", 0.5)}, {"fc", m.of("fc", 0.5)}, {"tnom", m.of("tnom", 27)}, {"n", m.of("n", 1)}, {"tt", m.of("tt", 0)}};
        const auto joint = [&](double area) { q.has["is"] = m.says("js") && area > 0 ? m.of("js", 0) * area * many : m.of("is", 1e-14) * many; return parts::diode_of(q, 1, own); };
        d->bd = joint(ad); d->bs = joint(as);
        if (!m.says("cbd")) d->cbd_side = m.of("cjsw", 0) * (p.has.count("pd") ? p.has.at("pd") : 0) * many;
        if (!m.says("cbs")) d->cbs_side = m.of("cjsw", 0) * (p.has.count("ps") ? p.has.at("ps") : 0) * many;
        d->m_side = m.of("mjsw", level == 1 ? 0.5 : 0.33);
        d->cbd = (m.says("cbd") ? m.of("cbd", 0) : m.of("cj", 0) * ad) * many; d->cbs = (m.says("cbs") ? m.of("cbs", 0) : m.of("cj", 0) * as) * many;
        const double rsh = m.of("rsh", 0), rd = m.says("rd") ? m.of("rd", 0) : rsh * (p.has.count("nrd") ? p.has.at("nrd") : 1), rs = m.says("rs") ? m.of("rs", 0) : rsh * (p.has.count("nrs") ? p.has.at("nrs") : 1);
        const int dr = through(at[0], rd / many, "#d"), so = through(at[2], rs / many, "#s"), ga = through(at[1], m.of("rg", 0) / many, "#g"), bu = through(at[3], m.of("rb", 0) / many, "#b");
        if (const double rds = m.of("rds", 0); rds > 0) { through_later.push_back({at[0], at[2], rds}); warm.push_back({p.name, -1, at[0], at[2], rds, -1}); }
        d->sees = {{ga, so, s}, {dr, so, s}, {bu, so, s}};
        d->flows = {{dr, so}, {bu, so}, {bu, dr}, {ga, so}, {ga, dr}, {ga, bu}};
        turned.push_back({devices.size(), s});
        devices.push_back(std::move(d));
    }
    struct Across { int a, b; double ohms; };
    std::vector<Across> through_later;
    template <class Through, class Then, class Fresh> void vertical(const Part& p, const std::vector<int>& at, double area, double own, const Through& through, Then& then, const Fresh&) {
        const Model& m = *p.model;
        parts::only(m, parts::kVertical, {{"rq", 0}, {"vq", 0}, {"subslope", 0}});
        auto d = std::make_unique<parts::Vertical>();
        d->name = p.name;
        const double s = m.says("pchan") ? -1 : 1, warm = own - m.of("tnom", 27), t = own + parts::kZero, t0 = m.of("tnom", 27) + parts::kZero;
        d->vto = s * m.of("vto", 0) - m.of("tcvth", 0) * warm; d->kp = m.of("kp", 1) * area * std::pow(t / t0, -m.of("bex", m.of("mu", 1.5))); d->lambda = m.of("lambda", 0); d->theta = m.of("theta", 0); d->mtriode = m.of("mtriode", 1); d->sub = m.of("ksubthres", m.of("subthres", 0));
        d->cgs = m.of("cgs", 0) * area; d->cgdmax = m.of("cgdmax", 0) * area; d->cgdmin = m.of("cgdmin", 0) * area; d->a = m.of("a", 1);
        const int dr = through(at[0], m.of("rd", 0) / area, "#d"), so = through(at[2], m.of("rs", 0) / area, "#s"), ga = through(at[1], m.of("rg", 0) / area, "#g");
        if (const double rds = m.of("rds", 0); rds > 0) { this->warm.push_back({p.name, -1, at[0], at[2], rds / area, -1}); then.push_back([this, a = at[0], b = at[2], rds, area] { between(a, b, area / rds, false); }); }
        d->sees = {{ga, so, s}, {dr, so, s}}; d->flows = {{dr, so}, {ga, so}, {ga, dr}};
        turned.push_back({devices.size(), s});
        devices.push_back(std::move(d));
        auto b = std::make_unique<parts::Diode>();  // its body
        Model q = m;
        q.has = {{"is", m.of("is", 1e-14)}, {"n", m.of("n", 1)}, {"cjo", m.says("cjo") ? m.of("cjo", 0) : m.of("cj0", 0)}, {"vj", m.of("vj", 1)}, {"m", m.of("m", 0.5)}, {"fc", m.of("fc", 0.5)}, {"tt", m.of("tt", 0)}, {"tnom", m.of("tnom", 27)}, {"eg", m.of("eg", 1.11)}, {"xti", m.of("xti", 3)}};
        if (m.says("bv")) { q.has["bv"] = m.of("bv", 0); q.has["ibv"] = m.of("ibv", 1e-10); q.has["nbv"] = m.of("nbv", m.of("n", 1)); }
        b->j = parts::diode_of(q, area, own); b->name = p.name + " (its body diode)";
        const int inner = through(at[2], m.of("rb", 0) / area, "#b");
        b->sees = {{inner, at[0], s}}; b->flows = {{inner, at[0]}};
        turned.push_back({devices.size(), s});
        devices.push_back(std::move(b));
    }

    // ---- one look at the circuit: amps, charges and their slopes at x
    bool look(const Values& x, double t, double supplies, double shunt, bool slopes) {
        std::fill(iv.begin(), iv.end(), 0.); std::fill(qv.begin(), qv.end(), 0.); std::fill(gv.begin(), gv.end(), 0.); std::fill(cv.begin(), cv.end(), 0.);
        (void)slopes;
        for (const Fixed& f : g0) gv[size_t(f.slot)] += f.v;
        for (const Fixed& f : c0) cv[size_t(f.slot)] += f.v;
        for (const Across& a : through_later) { const double v = 1 / a.ohms; const auto put = [&](int r, int c_, double w) { if (r >= 0 && c_ >= 0) gv[size_t(slot_of.at(int64_t(r) << 32 | unsigned(c_)))] += w; }; put(a.a, a.a, v); put(a.b, a.b, v); put(a.a, a.b, -v); put(a.b, a.a, -v); }
        for (Line& l : lines) for (int s = 0; s < 2; s++) {
            if (delayed) iv[size_t(l.branch[s])] -= came(l, s, t);
            else { if (l.far[s][0] >= 0) gv[size_t(l.far[s][0])] -= 1; if (l.far[s][1] >= 0) gv[size_t(l.far[s][1])] += 1; gv[size_t(l.far[s][2])] -= l.ohms; }
        }
        for (const auto& [k, v] : held_at) { gv[size_t(diagonal[size_t(k)])] += 1e7; iv[size_t(k)] -= 1e7 * v; }
        if (shunt > 0) for (int i = 0; i < nodes; i++) gv[size_t(diagonal[size_t(i)])] += shunt;
        for (size_t k = 0; k < entry.size(); k++) { const Entry& e = entry[k]; const double v = x[size_t(e.column)]; iv[size_t(e.row)] += gv[k] * v; qv[size_t(e.row)] += cv[k] * (since ? gone[size_t(e.column)] : v); }
        for (const Source& s : sources) {
            const double v = supplies * (moving || begins_to_move ? s.wave.at(t) : s.rest);
            if (s.branch >= 0) iv[size_t(s.branch)] -= v; else { if (s.plus >= 0) iv[size_t(s.plus)] += v; if (s.minus >= 0) iv[size_t(s.minus)] -= v; }
        }
        if (moving) for (const Push& p : pushes) iv[size_t(p.row)] -= p.much * std::cos(p.omega * (t - p.from) + p.turn);
        bool held = false;
        size_t turn = 0;
        for (size_t d = 0; d < devices.size(); d++) {
            parts::Device& q = *devices[d];
            if (sleeping && std::find(off_ones.begin(), off_ones.end(), d) != off_ones.end()) continue;
            const size_t ns = q.sees.size(), nf = q.flows.size();
            u.resize(ns); amps.assign(nf, 0.); charge.assign(nf, 0.); gs.assign(nf * ns, 0.); cs.assign(nf * ns, 0.);
            for (size_t i = 0; i < ns; i++) { const parts::See& s = q.sees[i]; u[i] = s.times * ((s.plus < 0 ? 0 : x[size_t(s.plus)]) - (s.minus < 0 ? 0 : x[size_t(s.minus)])); }
            held |= q.at(u.data(), amps.data(), charge.data(), gs.data(), cs.data(), t);
            double way = 1;
            while (turn < turned.size() && turned[turn].first < d) turn++;
            if (turn < turned.size() && turned[turn].first == d) way = turned[turn].second;
            const Place& p = place[d];
            for (size_t f = 0; f < nf; f++) {
                const parts::Flow& w = q.flows[f];
                if (w.from >= 0) { iv[size_t(w.from)] += way * amps[f]; qv[size_t(w.from)] += way * charge[f]; }
                if (w.to >= 0) { iv[size_t(w.to)] -= way * amps[f]; qv[size_t(w.to)] -= way * charge[f]; }
                for (size_t i = 0; i < ns; i++) {
                    const double a = way * q.sees[i].times * gs[f * ns + i], b = way * q.sees[i].times * cs[f * ns + i];
                    if (a == 0 && b == 0) continue;
                    const std::array<int, 4>& k = p.slot[f * ns + i];
                    if (k[0] >= 0) { gv[size_t(k[0])] += a; cv[size_t(k[0])] += b; } if (k[1] >= 0) { gv[size_t(k[1])] -= a; cv[size_t(k[1])] -= b; }
                    if (k[2] >= 0) { gv[size_t(k[2])] -= a; cv[size_t(k[2])] -= b; } if (k[3] >= 0) { gv[size_t(k[3])] += a; cv[size_t(k[3])] += b; }
                }
            }
        }
        return held;
    }
    // A step asks what a charge has gained since it began, not how large it is: 10 uF at 12 V is a charge with an error of 1e-20 C in its last digit, and over 1e-16 s that would be 0.1 mA. So the unknowns of a step are what x has gone
    // since then, and the charges of capacitors and coils are worked out from that alone. Those that bend are small
    const Values* since = nullptr;  // x where the step began
    Values gone, even;              // and x less that; the charges for each volt and amp that stay the same
    bool moving = false, delayed = false, begins_to_move = false;  // the last: at rest with every source as it is at 0 s, where a run begins. Else with its DC value
    void mark() { stores.assign(size_t(n), 0); for (size_t m = 0; m < entry.size(); m++) if (cv[m] != 0) stores[size_t(entry[m].column)] = 1; }  // the unknowns that a charge or a flux hangs on
    void tolerance(double r, double v, double a) { rel = r; volt = v; amp = a; }
    // How far off an unknown may be: a part of the largest that it has been lately, or of what it is now (x), for it may just have jumped up from nothing
    double tol(int i, double x = 0) const { return rel * std::max(scale[size_t(i)], std::abs(x)) + (i < nodes ? volt : amp + (rounds_off.empty() ? 0 : rounds_off[size_t(i - nodes)])); }
    // The amps of a source are what all else at its node adds up to. So they are known no better than the volts there let them be, nor than that sum can be rounded: with a tiny step a large capacitor lets a lot through
    // for the last digit of its charge
    void rounding_of(const Values& x, double w) {
        if (stores.size() != size_t(n)) mark();
        if (joins.empty()) { joins.resize(size_t(n - nodes)); for (const Entry& e : entry) if (e.column >= nodes && e.row < nodes) joins[size_t(e.column - nodes)].push_back(e.row); }
        most_of.assign(size_t(nodes), 0.); lets.assign(size_t(nodes), 0.);
        for (size_t k = 0; k < entry.size(); k++) if (const Entry& e = entry[k]; e.row < nodes && e.column < nodes) { lets[size_t(e.row)] += std::abs(gv[k]) / 2; most_of[size_t(e.row)] += lost(k, x, w); }
        double amps_here = 0;
        for (int i = nodes; i < n; i++) amps_here = std::max(amps_here, scale[size_t(i)]);
        rounds_off.assign(size_t(n - nodes), 0.);
        for (size_t j = 0; j < joins.size(); j++) if (!joins[j].empty() && !stores[j + size_t(nodes)]) {
            double least = INFINITY;
            for (int r : joins[j]) least = std::min(least, std::min(volt * lets[size_t(r)], rel * amps_here) + 2e-15 * most_of[size_t(r)]);  // (a microohm lets through an amp for a microvolt: no reason to take an amp for nothing)
            rounds_off[j] = least;
        }
    }
    // How large one term of a sum is, of which the last digit gets lost
    double lost(size_t k, const Values& x, double w) const {
        const size_t i = size_t(entry[k].column);
        return since ? (std::abs(gv[k]) + w * std::abs(cv[k] - even[k])) * std::abs(x[i]) + w * std::abs(even[k] * gone[i]) : (std::abs(gv[k]) + w * std::abs(cv[k])) * std::abs(x[i]);
    }
    // What rounding can do to each unknown in a step of 1 / w: a large charge has its last digit, and over a short time that is a current
    void rounded(const Values& x, double w, Values& d) {
        Values much(static_cast<size_t>(n), 0.);
        for (size_t k = 0; k < entry.size(); k++) much[size_t(entry[k].row)] += lost(k, x, w);
        std::fill(d.begin(), d.end(), 0.);
        uint64_t any = 88172645463325252u;
        Values one_(static_cast<size_t>(n));
        for (int turn = 0; turn < 4; turn++) {
            for (int i = 0; i < n; i++) { any ^= any << 13; any ^= any >> 7; any ^= any << 17; one_[size_t(i)] = (any >> 40 & 1 ? 2.2e-16 : -2.2e-16) * (much[size_t(i)] + w * std::abs(qv[size_t(i)])); }
            now->solve(one_);
            for (int i = 0; i < n; i++) d[size_t(i)] = std::max(d[size_t(i)], std::abs(one_[size_t(i)]));
        }
    }
    std::vector<std::vector<int>> joins;  // of each branch: the nodes that its amps flow into
    Values rounds_off, lets;

    // Newton: x where the amps and w times what the charges lack add up to nothing. `rate`: what the charges do there
    // The two triangles of the slopes at the x of the last look, for this w. Where nothing bends they hang on w alone, so those of a few lengths of step are kept
    bool triangles(double w) {
        if (!straight) {
            for (size_t k = 0; k < entry.size(); k++) jac[k] = gv[k] + w * cv[k];
            now = solver.get();
            if (!now->factor(jac)) { worst = name[size_t(now->stuck)]; return false; }
            return true;
        }
        for (Ready& r : ready) if (r.w == w) { now = r.by.get(); r.used = ++uses; return true; }
        constexpr size_t kReady = 12;
        if (ready.size() < kReady) ready.push_back({0, 0, std::make_unique<Lopsided<double>>(*solver)});
        else std::iter_swap(ready.end() - 1, std::min_element(ready.begin(), ready.end(), [](const Ready& a, const Ready& b) { return a.used < b.used; }));
        Ready& r = ready.back();
        r.w = w; r.used = ++uses; now = r.by.get();
        for (size_t k = 0; k < entry.size(); k++) jac[k] = gv[k] + w * cv[k];
        if (!now->factor(jac)) { worst = name[size_t(now->stuck)]; r.w = NAN; return false; }
        return true;
    }
    struct Ready { double w; uint64_t used; std::unique_ptr<Lopsided<double>> by; };
    std::vector<Ready> ready;
    uint64_t uses = 0;
    bool straight = false;            // no part bends: sources, resistors, coils, capacitors, and switches that flip at once
    Lopsided<double>* now = nullptr;  // the triangles that were used last
    // A step for which the triangles are there already, when one of nearly that length will do
    double known_step(double h, double least) const { double best = h; if (straight) for (const Ready& r : ready) if (const double k = 4 / r.w; k >= least * (1 - 1e-9) && k <= h * (1 + 1e-9) && (best == h || k > best)) best = k; return best; }

    bool settle_once(Values& x, double t, double w, const Values& bar, int most) {
        double before = INFINITY;
        if (since) for (int i = 0; i < n; i++) gone[size_t(i)] = x[size_t(i)] - (*since)[size_t(i)];
        for (int r = 0; r < most; r++) {
            rounds++;
            const bool held = look(x, t, 1, 0, true);
            if (!triangles(w)) return false;
            Values& d = step;
            d.resize(size_t(n));
            for (int i = 0; i < n; i++) d[size_t(i)] = -(iv[size_t(i)] + w * (qv[size_t(i)] - bar[size_t(i)]));
            const bool rounding = !held && r > 5 && only_rounding(x, w, d);
            now->solve(d);
            double far = 0;
            for (int i = 0; i < n; i++) { const double o = std::abs(d[size_t(i)]) / tol(i); if (!(o <= far)) { far = o; worst_at = i; } if (since) { gone[size_t(i)] += d[size_t(i)]; x[size_t(i)] = (*since)[size_t(i)] + gone[size_t(i)]; } else x[size_t(i)] += d[size_t(i)]; }
            if (!(far < 1e40)) { worst = name[size_t(worst_at)]; return false; }  // (no volts and no amps are that far off: it runs away)
            if (straight) { rate_at(w, bar, d); return true; }  // nothing bends: once is enough
            if (!held && (far < 0.01 || (far < 0.1 && far < 0.03 * before))) {
                rate_at(w, bar, d);
                return true;
            }
            if (rounding || (!held && far < 1 && far > 0.5 * before && r > 3)) { rate_at(w, bar, d); return true; }  // no closer than rounding lets it
            // The same for what is far beyond its usual size for a moment, such as the volts at a diode that would have to let amps through backwards: no number of ours is more exact than that
            if (!held && r > 3 && far > 0.5 * before) {
                bool all = true;
                for (int i = 0; i < n && all; i++) all = std::abs(d[size_t(i)]) <= 0.01 * tol(i) + 1e-12 * std::abs(x[size_t(i)]);
                if (all) { rate_at(w, bar, d); return true; }
            }
            before = far;
            // Nothing holds it but what leaks, as between the diodes of a bridge that are all off: then rounding alone moves it by more than is asked for
            if (r == most - 1 && !held) {
                hazy.resize(size_t(n)); rounded(x, w, hazy);
                bool all = true;
                for (int i = 0; i < n && all; i++) all = std::abs(d[size_t(i)]) <= 0.01 * tol(i) + 4 * hazy[size_t(i)];
                if (all) { rate_at(w, bar, d); return true; }
            }
        }
        worst = name[size_t(worst_at)];
        return false;
    }
    // Where no solution lies on either side of a condition (IF(V(a)>6, 0, 5) in a switch that it turns on and off itself), there is one on its edge. With a wide slope in place of each step it is easy to find, and it stays while
    // the slopes get steeper, until they are as good as steps
    static constexpr double kSteep = 1e-7;  // in volts or amps
    bool on_edge = false;
    bool any_condition() const { return std::any_of(devices.begin(), devices.end(), [](const auto& d) { return d->steps(); }); }
    bool settle(Values& x, double t, double w, const Values& bar, int most) {
        if (!on_edge) return settle_once(x, t, w, bar, most);
        struct Hard { ~Hard() { Formula::soft = 0; } } hard;
        const Values from = x;
        const auto was = memory();
        Formula::soft = kSteep; Formula::between = 0;
        if (settle_once(x, t, w, bar, most)) return true;
        x = from; memory(was);
        double wide = 1e3, by = 10;
        Formula::soft = wide;
        if (!settle_once(x, t, w, bar, 3 * most)) return false;
        while (wide > kSteep) {
            Values y = x; const auto here = memory();
            Formula::soft = std::max(wide / by, kSteep); Formula::between = 0;
            if (settle_once(y, t, w, bar, 3 * most)) { x = y; wide = Formula::soft; by = std::min(by * 3, 1e3); } else { memory(here); by = std::sqrt(by); if (by < 1.02) return false; }
        }
        return true;
    }
    void rate_at(double w, const Values& bar, const Values& d) {  // the charges at the new x, along the slopes
        for (int i = 0; i < n; i++) rate[size_t(i)] = qv[size_t(i)] - bar[size_t(i)];
        for (size_t k = 0; k < entry.size(); k++) rate[size_t(entry[k].row)] += cv[k] * d[size_t(entry[k].column)];
        for (double& v : rate) v *= w;
    }
    Values step, most_of, hazy;
    // What is left over in each line is no more than what gets lost by rounding its sum, or what a millionth of a billionth of a volt does: no x can be found that is nearer
    bool only_rounding(const Values& x, double w, const Values& left) {
        most_of.assign(size_t(n), 0.);
        for (size_t k = 0; k < entry.size(); k++) most_of[size_t(entry[k].row)] += lost(k, x, w) + std::abs(gv[k] + w * cv[k]) * (entry[k].column < nodes ? 1 : 1e-3);
        for (int i = 0; i < n; i++) if (std::abs(left[size_t(i)]) > 1e-15 * (most_of[size_t(i)] + w * std::abs(qv[size_t(i)]))) return false;
        return true;
    }
    // The supplies come up within a picosecond or so, while every charge stays where it is
    bool comes_on(Values& x) {
        look(x, 0, 0, 0, false);
        Later l{1e12, qv, x};
        double at = 0, by = 0.1;
        if (!find(x, 0, 0, 200, &l)) return false;
        for (int k = 0; k < 400 && at < 1; k++) {
            Values y = x; const auto was = memory();
            l.from = x;
            if (find(y, std::min(1., at + by), 0, 40, &l)) { x = y; at = std::min(1., at + by); by *= 2; } else { memory(was); by /= 4; if (by < 1e-9) return false; }
        }
        return at >= 1;
    }
    // At rest. Or, with `l`, a step of 1 / w long after it was at `from` with these charges
    struct Later { double w; Values charge, from; };
    static constexpr double kLittle = 1e-12;  // farads from each node to where it was
    bool find(Values& x, double supplies, double shunt, int most, const Later* l = nullptr) {
        moving = delayed = false;
        double before = INFINITY;
        int slow = 0;
        for (int r = 0; r < most; r++) {
            rounds++;
            const bool held = look(x, 0, supplies, shunt, true);
            if (l) {
                for (size_t k = 0; k < entry.size(); k++) gv[k] += l->w * cv[k];
                for (int i = 0; i < n; i++) iv[size_t(i)] += l->w * (qv[size_t(i)] - l->charge[size_t(i)]);
                for (int i = 0; i < nodes; i++) { gv[size_t(diagonal[size_t(i)])] += l->w * kLittle; iv[size_t(i)] += l->w * kLittle * (x[size_t(i)] - l->from[size_t(i)]); }
            }
            if (!solver->factor(gv)) { worst = name[size_t(solver->stuck)]; return false; }
            Values& d = step;
            d = iv;
            for (double& v : d) v = -v;
            const bool rounding = !held && r > 5 && only_rounding(x, 0, d);
            solver->solve(d);
            double far = 0;
            for (int i = 0; i < n; i++) { const double o = std::abs(d[size_t(i)]) / (rel * std::abs(x[size_t(i)]) + (i < nodes ? volt : amp)); if (!(o <= far)) { far = o; worst_at = i; } }
            if (!std::isfinite(far)) { worst = name[size_t(worst_at)]; return false; }
            const double by = r > 30 && far > 0.5 * before ? 0.5 : 1;  // one that swings to and fro
            for (int i = 0; i < n; i++) x[size_t(i)] += by * d[size_t(i)];
            if (!held && (far < 1 || rounding)) { if (slow++ > 0 || far < 1e-3 || rounding) { bool any = false; if (shunt == 0 && supplies == 1) any = flips(x, 0); if (!any) return true; slow = 0; } }
            before = far;
        }
        worst = name[size_t(worst_at)];
        return false;
    }
public:
    void move(bool on) { moving = on; delayed = on; }
    // Small sines on top of everything else: volts in a source (row: its branch), or amps into a node (row: that node)
    struct Push { int row; double much, omega, turn, from; };
    std::vector<Push> pushes;
    // What it remembers apart from charges: how far each junction was let go, and which switches are on
    std::vector<Values> remembered() const { return memory(); }
    void remember(const std::vector<Values>& m) { memory(m); }
    const Values& charges(const Values& x, double t) { look(x, t, 1, 0, true); return qv; }
    std::vector<std::pair<Entry, double>> capacitances() const { std::vector<std::pair<Entry, double>> all; for (size_t k = 0; k < entry.size(); k++) if (cv[k] != 0) all.push_back({entry[k], cv[k]}); return all; }  // at the x of the last look
    const Values& sizes() const { return scale; }  // the largest that each unknown got in the last run
private:
    void forget(const Values* x = nullptr) { for (auto& d : devices) for (size_t i = 0; i < d->last.size(); i++) { const parts::See& s = d->sees[i]; d->last[i] = x ? s.times * ((s.plus < 0 ? 0 : (*x)[size_t(s.plus)]) - (s.minus < 0 ? 0 : (*x)[size_t(s.minus)])) : 0; } }
    std::vector<Values> memory() const { std::vector<Values> m; for (const auto& d : devices) { Values v = d->last; for (double s : d->state()) v.push_back(s); m.push_back(std::move(v)); } return m; }
    void memory(const std::vector<Values>& m) { for (size_t i = 0; i < m.size(); i++) { const size_t k = devices[i]->last.size(); devices[i]->last.assign(m[i].begin(), m[i].begin() + std::ptrdiff_t(k)); if (m[i].size() > k) { const Values to{m[i].begin() + std::ptrdiff_t(k), m[i].end()}; if (to != devices[i]->state()) { devices[i]->state(to); ready.clear(); } } } }
    void seen_by(const parts::Device& q, const Values& x, Values& v) const { v.resize(q.sees.size()); for (size_t i = 0; i < v.size(); i++) { const parts::See& s = q.sees[i]; v[i] = s.times * ((s.plus < 0 ? 0 : x[size_t(s.plus)]) - (s.minus < 0 ? 0 : x[size_t(s.minus)])); } }
    bool flips(const Values& x, double t) {
        bool any = false;
        Values v;
        for (auto& d : devices) { seen_by(*d, x, v); d->edges(v.data(), t, room); for (size_t k = 0; k < room.size(); k++) if (room[k] < 0) { d->flip(k); any = true; if (!d->steps()) flipped_last = d->name; } }
        if (any) ready.clear();
        return any;
    }
    void hold(const Values& x, double t, bool on) { Values v; for (auto& d : devices) if (d->tips()) { seen_by(*d, x, v); d->freeze(v.data(), t, on); } held_on = on; }
    std::string flipped_last;  // the last switch that did
    bool held_on = false;  // conditions in sums stay as they are within a step
    Values room;
    // When the first switch or condition tips over within a step, as a part of it. 1: none
    double first_flip(const std::array<Values, 6>& xs, const double* at, double t, double h) const {
        double first = 1;
        Values v, before, now;
        for (const auto& d : devices) {
            seen_by(*d, xs[0], v);
            d->edges(v.data(), t, before);
            if (before.empty()) continue;
            double when = 0;
            for (int s : {2, 1, 3, 4, 5}) {
                seen_by(*d, xs[size_t(s)], v);
                d->edges(v.data(), t + at[s] * h, now);
                for (size_t k = 0; k < now.size(); k++) if (now[k] < 0 && before[k] >= 0) first = std::min(first, when + (at[s] - when) * before[k] / (before[k] - now[k]));
                if (first < at[s]) break;
                before = now; when = at[s];
            }
        }
        return first;
    }
    // How much of point p of a step is in its curve at s
    static double share(double s, int p) { double l = 1; for (int j = 0; j < 6; j++) if (j != p) l *= (s - kStage[j]) / (kStage[p] - kStage[j]); return l; }
    static constexpr double kStage[6] = {0, 0.5, 83. / 250, 31. / 50, 17. / 20, 1};
    static constexpr int kInOrder[6] = {0, 2, 1, 3, 4, 5};
    // The first corner of a sum in this step, as in min(2, V(a)): the curve of what is compared says when, as a part of the step. A step that ends there has nothing but smooth things in it, and so has the next. 1: none
    double corner_in(const std::array<Values, 6>& xs, double t, double h) {
        double first = 1;
        std::array<Values, 6> m;
        for (const auto& q : devices) {
            double least = 0;
            for (size_t s = 0; s < 6; s++) { seen_by(*q, xs[s], u); least = q->rises(u.data(), t + kStage[s] * h, m[s]); if (least > 0) break; }
            if (least == 0) for (size_t j = 0; j < m[0].size(); j++) for (int o = 0; o < 5 && kStage[kInOrder[o]] < first; o++) if ((m[size_t(kInOrder[o])][j] < 0) != (m[size_t(kInOrder[o + 1])][j] < 0)) {
                double low = kStage[kInOrder[o]], high = kStage[kInOrder[o + 1]];
                for (int i = 0; i < 40; i++) { const double c = (low + high) / 2; double v = 0; for (int p = 0; p < 6; p++) v += share(c, p) * m[size_t(p)][j]; ((v < 0) == (m[size_t(kInOrder[o])][j] < 0) ? low : high) = c; }
                first = std::min(first, high);
                break;
            }
        }
        return first;
    }
    // A junction that goes through its knee from one point to the next: nothing before it and a straight rise behind it, and no curve through the points can know where. So a point of the curve half way goes into all equations at once:
    // where it should have been is one step of Newton away. Only for what somebody looks at, for what is stored comes from the points alone. The same round the corner of a sum. 1: near enough. Else the part of the step to try next
    double knee(const std::array<Values, 6>& xs, const std::array<Values, 6>& k, double t, double h, const std::vector<int>& mind, double corner) {
        if (mind.empty()) return 1;
        int wide = -1;
        if (corner < 1) { wide = 0; while (wide < 4 && kStage[kInOrder[wide + 1]] < corner) wide++; }
        else {
            std::array<Values, 6> m;
            double most = 3;  // times what makes the amps of a junction e times as large
            for (const auto& q : devices) {
                double least = 0;
                for (size_t s = 0; s < 6; s++) { seen_by(*q, xs[s], u); least = q->rises(u.data(), t + kStage[s] * h, m[s]); if (least == 0) break; }
                if (least > 0) for (size_t j = 0; j < m[0].size(); j++) for (int o = 0; o < 5; o++) {
                    const double a = m[size_t(kInOrder[o])][j], b = m[size_t(kInOrder[o + 1])][j];
                    if (std::abs(b - a) > most && std::max(a, b) > 0) { most = std::abs(b - a); wide = o; }
                }
            }
        }
        if (wide < 0) return 1;
        const double s = (kStage[kInOrder[wide]] + kStage[kInOrder[wide + 1]]) / 2;
        Values x(static_cast<size_t>(n), 0.), d(static_cast<size_t>(n), 0.);
        for (int p = 0; p < 6; p++) { const double l = share(s, p); for (int i = 0; i < n; i++) { x[size_t(i)] += l * xs[size_t(p)][size_t(i)]; d[size_t(i)] -= l * k[size_t(p)][size_t(i)]; } }
        const auto was = memory();
        for (const auto& q : devices) { seen_by(*q, x, u); q->last = u; }  // as it is there, and not held back on the way from elsewhere
        look(x, t + s * h, 1, 0, true);
        bool near_enough = true;
        if (triangles(4 / h)) {
            for (int i = 0; i < n; i++) d[size_t(i)] -= iv[size_t(i)];
            now->solve(d);
            for (int i : mind) near_enough = near_enough && std::abs(d[size_t(i)]) <= kBends * tol(i);
        }
        memory(was);
        return near_enough ? 1 : corner < 1 ? std::max(corner, 0.01) : s;
    }
    static constexpr double kBends = 20;  // so many times what the end of a step may be off, a curve through its points may be
    // Does a part do something between the points of a step that none of them sees? What it looks at is a smooth curve through the six, so its top is known, and what the part does there too. Where that would move a volt by more than
    // it may be off: as a part of the step, where that is. 1: nothing
    double between(const std::array<Values, 6>& xs, const double* at, double t, double h) {
        constexpr int kLook = 16;
        static const auto weight = [&] { std::array<std::array<double, 6>, kLook> w; for (int k = 0; k < kLook; k++) for (int s = 0; s < 6; s++) { double l = 1; for (int j = 0; j < 6; j++) if (j != s) l *= ((k + 0.5) / kLook - at[j]) / (at[s] - at[j]); w[size_t(k)][size_t(s)] = l; } return w; }();
        static constexpr int in_order[6] = {0, 2, 1, 3, 4, 5};
        std::array<Values, 6> v, m;
        Values moves, here, amps_here, none;
        double where = 1;
        const auto add = [&](size_t d, const Values& u_, double time, double much) {
            parts::Device& q = *devices[d];
            const size_t ns = q.sees.size(), nf = q.flows.size();
            const Values kept = q.last;
            q.last = u_;
            amps_here.assign(nf, 0.); none.assign(nf, 0.); gs.assign(nf * ns, 0.); cs.assign(nf * ns, 0.);
            q.at(u_.data(), amps_here.data(), none.data(), gs.data(), cs.data(), time);
            q.last = kept;
            for (const auto& [o, way] : turned) if (o == d) much *= way;
            for (size_t f = 0; f < nf; f++) { if (q.flows[f].from >= 0) moves[size_t(q.flows[f].from)] -= much * amps_here[f]; if (q.flows[f].to >= 0) moves[size_t(q.flows[f].to)] += much * amps_here[f]; }
        };
        for (size_t d = 0; d < devices.size(); d++) {
            parts::Device& q = *devices[d];
            double least = 0;
            for (size_t s = 0; s < 6; s++) { seen_by(q, xs[s], v[s]); least = q.rises(v[s].data(), t + at[s] * h, m[s]); }
            int top = -1;
            for (size_t k = 0; k < m[0].size() && top < 0; k++) {
                double most = -INFINITY, size = 0, best = -INFINITY;
                int best_at = 0;
                for (size_t s = 0; s < 6; s++) { most = std::max(most, m[s][k]); size = std::max(size, std::abs(m[s][k])); }
                for (int l = 0; l < kLook; l++) { double r = 0; for (size_t s = 0; s < 6; s++) r += weight[size_t(l)][s] * m[s][k]; if (r > best) { best = r; best_at = l; } }
                if (best > most + (least > 0 ? least : 1e-3 * size) && (least == 0 || best > 0)) top = best_at;
            }
            if (top >= 0) {
                if (where == 1 && moves.empty()) moves.assign(size_t(n), 0.);
                const double s = (top + 0.5) / kLook;
                here.assign(q.sees.size(), 0.);
                for (size_t i = 0; i < here.size(); i++) for (size_t p = 0; p < 6; p++) here[i] += weight[size_t(top)][p] * v[p][i];
                int next = 1;
                while (at[in_order[next]] < s) next++;
                const int a = in_order[next - 1], b = in_order[next];
                const double part = (s - at[a]) / (at[b] - at[a]);
                add(d, here, t + s * h, 1); add(d, v[size_t(a)], t + at[a] * h, part - 1); add(d, v[size_t(b)], t + at[b] * h, -part);
                where = std::min(where, s);
            }
            // And a switch or a condition that would tip over there and back again
            for (size_t s = 0; s < 6; s++) q.edges(v[s].data(), t + at[s] * h, m[s]);
            for (size_t k = 0; k < m[0].size(); k++) if (m[0][k] >= 0 && m[1][k] >= 0 && m[2][k] >= 0 && m[3][k] >= 0 && m[4][k] >= 0 && m[5][k] >= 0)
                for (int l = 0; l < kLook; l++) { double r = 0; for (size_t s = 0; s < 6; s++) r += weight[size_t(l)][s] * m[s][k]; if (r < 0) return (l + 0.5) / kLook; }
        }
        if (moves.empty()) return 1;
        now->solve(moves);
        for (int i = 0; i < n; i++) if (std::abs(moves[size_t(i)]) > 3 * tol(i)) return where;
        return 1;
    }
    double next_corner(double t, const std::vector<double>& more) const { double c_ = INFINITY; for (const Source& s : sources) c_ = std::min(c_, s.wave.corner(t)); for (double m : more) if (m > t * (1 + 1e-9) + 1e-18) c_ = std::min(c_, m); return c_; }

    // ---- lines: what left one end arrives at the other one delay later
    void begin_lines(const Values& x, double t) { for (Line& l : lines) { l.past.clear(); l.past.push_back({t - 2 * l.delay, 2 * l.delay, 2, {{{leaves(l, 0, x), leaves(l, 0, x)}, {leaves(l, 1, x), leaves(l, 1, x)}}}}); } }
    double leaves(const Line& l, int end, const Values& x) const { const auto v = [&](int i) { return i < 0 ? 0. : x[size_t(i)]; }; return v(l.node[2 * end]) - v(l.node[2 * end + 1]) + l.ohms * x[size_t(l.branch[end])]; }
    void leaves(const Piece& p) {
        for (Line& l : lines) {
            if (l.past.size() > 4096 && l.past[2048].t + l.past[2048].h < p.t - l.delay) l.past.erase(l.past.begin(), l.past.begin() + 2048);  // arrived long ago
            Sent s{p.t, p.h, p.points, {}};
            for (size_t e = 0; e < 2; e++) for (int i = 0; i < p.points; i++) s.v[e][size_t(i)] = leaves(l, int(e), *p.x[size_t(i)]);
            l.past.push_back(s);
        }
    }
    double came(const Line& l, int end, double t) const {
        const double when = t - l.delay;
        auto f = std::upper_bound(l.past.begin(), l.past.end(), when, [](double v, const Sent& s) { return v < s.t; });
        if (f != l.past.begin()) --f;
        const std::array<double, 6>& v = f->v[size_t(1 - end)];  // what the other end sent
        const double u = f->h > 0 ? std::clamp((when - f->t) / f->h, 0., 1.) : 1;
        if (f->points == 2) return v[0] + (v[1] - v[0]) * u;
        double r = 0;
        for (size_t i = 0; i < 6; i++) { double w = v[i]; for (size_t j = 0; j < 6; j++) if (j != i) w *= (u - kAt[j]) / (kAt[i] - kAt[j]); r += w; }
        return r;
    }
};
