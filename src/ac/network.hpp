// network.hpp: the copper between the pins as a small network of resistors and coils that does the same at every frequency, for a circuit solver.
//
// Each piece of copper is a star: 1 A goes in at one pin and comes out at the first one, for each pin in turn. ohm[f] holds the volts that each such current makes in each star, its own and all others:
// ohms, and henries as the imaginary part.
//
// Between frequencies, and in a circuit: Z(s) = R + s L + sum over k of A_k s / (s + w_k), with all of R, L and A_k matrices that can't give off power (positive semidefinite). That is what copper can do and
// nothing else: at rest R; the faster, the more the current crowds together, so more ohms and fewer henries. Such a sum is resistors and coils with ideal transformers, so any circuit solver can take it in and it
// can never start to ring by itself. The rates w_k are fixed beforehand, close enough together for any copper; the matrices come from least squares.
#pragma once
#include "ask.hpp"
#include "charges.hpp"
#include "../parts/facts.hpp"
#include <set>

// Symmetric matrices, row by row: the values that belong to directions of their own (by Jacobi's turns). Of a: on its diagonal; v: the directions, one in each row
inline void directions(std::vector<double>& a, std::vector<double>& v, int n) {
    v.assign(size_t(n) * n, 0);
    for (int i = 0; i < n; i++) v[size_t(i) * n + i] = 1;
    double all = 0;
    for (double x : a) all += x * x;
    for (int round = 0; round < 60; round++) {
        double off = 0;
        for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) off += a[size_t(i) * n + j] * a[size_t(i) * n + j];
        if (off <= 1e-26 * all) return;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) {
            const double x = a[size_t(p) * n + q];
            if (x == 0) continue;
            const double t = (a[size_t(q) * n + q] - a[size_t(p) * n + p]) / (2 * x), tan = (t < 0 ? -1 : 1) / (std::abs(t) + std::sqrt(1 + t * t)), c = 1 / std::sqrt(1 + tan * tan), s = tan * c;
            for (int k = 0; k < n; k++) { double &u = a[size_t(k) * n + p], &w = a[size_t(k) * n + q]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
            for (int k = 0; k < n; k++) { double &u = a[size_t(p) * n + k], &w = a[size_t(q) * n + k]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
            for (int k = 0; k < n; k++) { double &u = v[size_t(p) * n + k], &w = v[size_t(q) * n + k]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
        }
    }
}

class Network {
public:
    using C = std::complex<double>;
    std::vector<std::string> pins;             // of all nets, in their order
    std::vector<int> net;                      // of each pin
    std::vector<Vec> place;
    std::vector<int> here;                     // of each pin of the question: which of these it is, or -1: a point outside of the board
    struct Between { int from, to; double farads; };
    std::vector<Between> plates;               // between two pins
    std::vector<int> piece, star, node;        // of each pin: its piece of copper; its current in the matrix (-1: the middle of a star, where that comes out); the first pin of the same name
    size_t cells = 0;
    std::vector<double> hertz;                 // the first is 1 Hz when it has to be right at rest too, and after that the range begins
    size_t first = 0;                          // where the range begins
    std::vector<std::vector<C>> ohm;           // for each frequency: volts in star i for 1 A in star j
    int stars = 0, pieces = 0;

    Alternating::Between between{0, 0};        // how far off ohm can be at frequencies that weren't solved but put together from others, and the ohms alone
    double unsure = 0;                         // how far off ohm can be, as a part of the volts for currents through all pins at once

    static bool too_narrow(const std::vector<double>& hertz) { return hertz.size() < 2 || hertz.back() / hertz.front() < 3; }
    // Why no network can be had, as far as that shows before anything is solved: it throws that
    static void ready(const Board& b, const Posed& q, Team& team) { Network none; none.hertz = q.asked.hertz; none.lay_out(b, q, team); }

    // All parts of the question are left out: they are the circuit's. `certain`: how far off the volts may be, `leave`: how small a part of them the equations may leave over
    Network(const Board& b, const Posed& q, Team& team, double certain = 0.01, double base = 0, double leave = 5e-3, bool rest = false) : hertz(q.asked.hertz) {
        Asked open = lay_out(b, q, team);
        if (rest && hertz.front() > 1) { hertz.insert(hertz.begin(), 1.0); first = 1; }  // there no current crowds together in any copper that fits on a board
        // Cells that suit currents through all pins at once, in two ways that have nothing to do with one another
        std::vector<std::vector<double>> amps(2, std::vector<double>(pins.size(), 0.0));
        for (size_t way = 0; way < 2; way++) for (int g = 0; g < pieces; g++) {
            double sum = 0; int count = 0, middle = -1;
            for (size_t p = 0; p < pins.size(); p++) if (piece[p] == g) { if (star[p] < 0) { middle = int(p); continue; } amps[way][p] = (way ? (count / 2) % 2 : count % 2) ? -1 : 1; count++; sum += amps[way][p]; }
            amps[way][size_t(middle)] = -sum;
        }
        for (Driven& d : open.nets) d.amps.assign(2, {});
        size_t p = 0;
        for (Driven& d : open.nets) for (size_t k = 0; k < d.pins.size(); k++, p++) for (size_t way = 0; way < 2; way++) d.amps[way].push_back(amps[way][p]);
        Sure s = alternating(b, open, team, certain, base);
        for (size_t f = 0; f < 2; f++) for (size_t way = 0; way < 2; way++) if (const double size = std::abs(s.at[f].ohm[3 * way]); size > 0) unsure = std::max(unsure, std::hypot(s.off[f][way].ohms, s.off[f][way].reactance) / size);
        cells = s.solver->cells.size();
        std::vector<std::vector<double>> each;
        for (size_t i = 0; i < pins.size(); i++) if (star[i] >= 0) { each.emplace_back(pins.size(), 0.0); each.back()[i] = 1; for (size_t m = 0; m < pins.size(); m++) if (star[m] < 0 && piece[m] == piece[i]) each.back()[m] = -1; }
        s.solver->drive(each);
        // Solved at both ends. The others are put together from those that are there already, first the one that is furthest from them all
        s.solver->keep_faces();
        Alternating::Family family;
        ohm.resize(hertz.size());
        std::vector<char> done(hertz.size(), 0);
        for (size_t f : std::set<size_t>{0, first, hertz.size() - 1}) {
            Alternating::Answer a = s.solver->at(hertz[f], leave, {}, nullptr, false, true);
            family.learn(a);
            ohm[f] = std::move(a.ohm); done[f] = 1;
        }
        while (std::find(done.begin(), done.end(), 0) != done.end()) {
            size_t next = 0; double most = -1;
            for (size_t f = 0; f < hertz.size(); f++) if (!done[f]) { double gap = 1e9; for (size_t g = 0; g < hertz.size(); g++) if (done[g]) gap = std::min(gap, std::abs(std::log(hertz[f] / hertz[g]))); if (gap > most) { most = gap; next = f; } }
            Alternating::Between off{0, 0};
            ohm[next] = s.solver->between(family, hertz[next], {kVolts, kOhms}, off);
            done[next] = 1;
            between = {std::max(between.volts, off.volts), std::max(between.ohms, off.ohms)};
        }
        for (std::vector<C>& z : ohm) {  // what i does to j and j to i is the same
            for (int i = 0; i < stars; i++) for (int j = 0; j < i; j++) { C &u = z[size_t(i) * stars + j], &v = z[size_t(j) * stars + i]; u = v = (u + v) / 2.; }
        }
        unsure += between.volts;
        fit();
    }

    // The capacitance between the nets, shared out over the pins of the one, each to the nearest pin of the other. What goes to copper that isn't in the question counts as going to the widest net
    void charge(const Board& b, double er, Team& team, double certain) {
        std::vector<int> nets;
        for (int n : net) if (std::find(nets.begin(), nets.end(), n) == nets.end()) nets.push_back(n);
        if (nets.size() < 2) return;
        const Charges all(b, nets, er, team, certain);
        const size_t many = all.names.size();
        size_t plane = 0;
        for (size_t i = 0; i < nets.size(); i++) if (!all.turn[i]) plane = i;
        for (size_t i = 0; i < nets.size(); i++) for (size_t j = 0; j < i; j++) {
            const bool with = i == plane || j == plane;
            const size_t other = i == plane ? j : i;
            const double c = all.farads[(all.turn[i] ? i : j) * many + (all.turn[i] ? j : i)] + (with && many > nets.size() ? all.farads[other * many + many - 1] : 0);
            std::vector<size_t> mine, theirs;
            for (size_t p = 0; p < pins.size(); p++) if (node[p] == int(p)) { if (net[p] == nets[with ? other : i]) mine.push_back(p); if (net[p] == nets[with ? plane : j]) theirs.push_back(p); }
            if (!(c > 0) || mine.empty() || theirs.empty()) continue;
            for (size_t p : mine) { const size_t q = *std::min_element(theirs.begin(), theirs.end(), [&](size_t x, size_t y) { return length(place[x] - place[p]) < length(place[y] - place[p]); }); plates.push_back({int(p), int(q), c / double(mine.size())}); }
        }
        cells += all.cells;
        charge_off = all.off;
    }
    double charge_off = 0;

    // R, L and all A of the sum above, each stars x stars
    std::vector<double> rates;                 // 1/s: of the third term and further on
    std::vector<std::vector<double>> terms;    // R, L, A_1, A_2 ...
    double off = 0;                            // the furthest that the sum is from ohm at any of the frequencies, as a part of the largest there

    C sum(double hertz, int i, int j) const {
        const C s(0, 2 * 3.14159265358979323846 * hertz);
        C z = 0;
        for (size_t k = 0; k < terms.size(); k++) z += term(k, s) * terms[k][size_t(i) * stars + j];
        return z;
    }
    void fit() {
        const double two_pi = 2 * 3.14159265358979323846, low = two_pi * hertz[first] / (first ? 30 : 3), high = two_pi * hertz.back() * 3;  // what happens between rest and the range takes slower ones
        const int many = std::max(2, 1 + int(std::ceil(2.5 * std::log10(high / low))));
        rates.clear();
        for (int k = 0; k < many; k++) rates.push_back(low * std::pow(high / low, double(k) / (many - 1)));
        const size_t n = size_t(stars), kinds = 2 + rates.size();
        terms.assign(kinds, std::vector<double>(n * n, 0));
        if (!stars) return;
        // Every star counts alike, and every frequency: volts are measured against those of the star itself
        std::vector<double> scale(n), weigh;
        const size_t mid = first + (hertz.size() - first) / 2;
        for (size_t i = 0; i < n; i++) scale[i] = 1 / std::sqrt(std::abs(ohm[mid][i * n + i]));
        for (const auto& z : ohm) { double most = 0; for (size_t i = 0; i < n; i++) most = std::max(most, std::abs(z[i * n + i]) * scale[i] * scale[i]); weigh.push_back(1 / most); }
        // Each kind of term in its own unit, so that all numbers are near 1
        std::vector<double> unit(kinds, 1);
        for (size_t k = 0; k < kinds; k++) { double all = 0; for (size_t f = 0; f < hertz.size(); f++) all += std::norm(term(k, C(0, two_pi * hertz[f])) * weigh[f]); unit[k] = 1 / std::sqrt(all); }
        std::vector<double> gram(kinds * kinds);
        std::vector<std::vector<double>> right(kinds, std::vector<double>(n * n, 0));
        for (size_t f = 0; f < hertz.size(); f++) {
            std::vector<C> of;
            for (size_t k = 0; k < kinds; k++) of.push_back(term(k, C(0, two_pi * hertz[f])) * weigh[f] * unit[k]);
            for (size_t k = 0; k < kinds; k++) {
                for (size_t l = 0; l < kinds; l++) gram[k * kinds + l] += (std::conj(of[k]) * of[l]).real();
                for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) right[k][i * n + j] += (std::conj(of[k]) * ohm[f][i * n + j] * (weigh[f] * scale[i] * scale[j])).real();
            }
        }
        // Least squares, and no term may give off power: by turns the best without that rule and the nearest that keeps it (ADMM)
        constexpr double pull = 0.02;
        std::vector<double> solve(kinds * 2 * kinds);  // (gram + pull)^-1
        for (size_t k = 0; k < kinds; k++) { for (size_t l = 0; l < kinds; l++) solve[k * 2 * kinds + l] = gram[k * kinds + l] + (k == l ? pull : 0); solve[k * 2 * kinds + kinds + k] = 1; }
        for (size_t p = 0; p < kinds; p++) {
            const double one = 1 / solve[p * 2 * kinds + p];
            for (size_t j = 0; j < 2 * kinds; j++) solve[p * 2 * kinds + j] *= one;
            for (size_t i = 0; i < kinds; i++) if (i != p) { const double q = solve[i * 2 * kinds + p]; for (size_t j = 0; j < 2 * kinds; j++) solve[i * 2 * kinds + j] -= q * solve[p * 2 * kinds + j]; }
        }
        std::vector<std::vector<double>> best(kinds, std::vector<double>(n * n, 0)), kept = best, push = best;
        for (int round = 0; round < 400; round++) {
            for (size_t e = 0; e < n * n; e++) for (size_t k = 0; k < kinds; k++) {
                double v = 0;
                for (size_t l = 0; l < kinds; l++) v += solve[k * 2 * kinds + kinds + l] * (right[l][e] + pull * (kept[l][e] - push[l][e]));
                best[k][e] = v;
            }
            double moved = 0, size = 0;
            for (size_t k = 0; k < kinds; k++) {
                std::vector<double> a(n * n), v, was = kept[k];
                for (size_t e = 0; e < n * n; e++) a[e] = best[k][e] + push[k][e];
                std::vector<double> d = a;
                directions(d, v, stars);
                std::fill(kept[k].begin(), kept[k].end(), 0.0);
                for (size_t m = 0; m < n; m++) if (const double x = d[m * n + m]; x > 0) for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) kept[k][i * n + j] += x * v[m * n + i] * v[m * n + j];
                for (size_t e = 0; e < n * n; e++) { push[k][e] = a[e] - kept[k][e]; moved = std::max(moved, std::abs(kept[k][e] - was[e])); size = std::max(size, std::abs(kept[k][e])); }
            }
            if (moved < 1e-7 * size) break;
        }
        for (size_t k = 0; k < kinds; k++) for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) terms[k][i * n + j] = kept[k][i * n + j] * unit[k] / (scale[i] * scale[j]);
        off = 0;
        for (size_t f = 0; f < hertz.size(); f++) for (int i = 0; i < stars; i++) for (int j = 0; j < stars; j++) off = std::max(off, std::abs(sum(hertz[f], i, j) - ohm[f][size_t(i) * n + size_t(j)]) * scale[size_t(i)] * scale[size_t(j)] * weigh[f]);
    }

    // As a subcircuit for SPICE. Each term is resistors and coils to a node of its own, one for each of its directions, and what they see and give goes through sources that only pass it on
    std::string spice(const std::string& name) const {
        std::string all;
        const auto say = [&](const char* format, auto... v) { char t[400]; snprintf(t, sizeof t, format, v...); all += t; };
        // SPICE knows no capitals, 0 and gnd are its ground, and it doesn't take every character. A pin whose name comes out as that of another one gets a number behind it, and a line that says which it is
        const auto low = [](std::string n) { for (char& c : n) c = char(tolower((unsigned char)c)); return n; };
        const auto plain = [](std::string n) { for (char& c : n) if (!isalnum((unsigned char)c)) c = '_'; return n; };
        std::map<std::string, int> wanted{{"0", 1}, {"gnd", 1}};
        for (size_t p = 0; p < pins.size(); p++) if (node[p] == int(p)) wanted[low(plain(pins[p]))]++;
        std::vector<std::string> names(pins.size());
        std::set<std::string> taken{"0", "gnd"};
        for (const bool shared : {false, true}) for (size_t p = 0; p < pins.size(); p++) if (node[p] == int(p)) {  // first those that have a name to themselves: they keep it
            const std::string base = plain(pins[p]);
            if ((wanted[low(base)] > 1) != shared) continue;
            names[p] = base;
            for (int i = 2; !taken.insert(low(names[p])).second; i++) names[p] = base + "_" + std::to_string(i);
        }
        const auto called = [&](size_t p) { return names[size_t(node[p])]; };
        const auto inner = [&](std::string n) { while (taken.contains(low(n))) n.insert(0, "_"); return n; };  // a node of the file's own: one that no pin has
        say("* The copper between %zu pins as a network that gives the same volts for the same currents, from %.3g to %.3g Hz and at rest: within %.2g%%.\n", pins.size(), hertz[first], hertz.back(), std::max(0.01, 100 * off));
        say("* That comes on top of what the solver itself can be off: %.2g%% of the volts. Pins that no copper joins feel each other's currents%s.\n", 100 * unsure, plates.empty() ? "; no capacitance in it" : ", and the capacitance between their nets is shared out over them");
        for (size_t p = 0; p < pins.size(); p++) if (node[p] == int(p) && wanted[low(plain(pins[p]))] > 1) all += "* " + names[p] + " is " + pins[p] + "\n";
        all += ".subckt " + name;
        for (size_t p = 0; p < pins.size(); p++) if (node[p] == int(p)) say(" %s", called(p).c_str());
        all += "\n";
        std::vector<std::string> middle(static_cast<size_t>(pieces)), into(static_cast<size_t>(stars)), end(static_cast<size_t>(stars));
        for (size_t p = 0; p < pins.size(); p++) if (star[p] < 0) middle[size_t(piece[p])] = called(p);
        for (size_t p = 0; p < pins.size(); p++) if (const int i = star[p]; i >= 0) {
            into[size_t(i)] = inner("s" + std::to_string(i) + "_0"); end[size_t(i)] = middle[size_t(piece[p])];
            say("V%d %s %s 0\n", i, called(p).c_str(), into[size_t(i)].c_str());
        }
        std::vector<int> count(static_cast<size_t>(stars));
        std::vector<std::string> chain;
        int modes = 0;
        for (size_t k = 0; k < terms.size(); k++) {
            std::vector<double> d = terms[k], v;
            directions(d, v, stars);
            for (int m = 0; m < stars; m++) {
                const double x = d[size_t(m) * stars + m], s = k == 1 ? 6.283185 * hertz.back() : 1;
                double worth = 0;
                for (int i = 0; i < stars; i++) worth = std::max(worth, x * s * std::pow(v[size_t(m) * stars + i], 2) / std::abs(ohm[k == 0 ? 0 : hertz.size() - 1][size_t(i) * stars + i]));
                if (!(x > 0) || worth < 1e-5) continue;
                const int n = modes++;
                const std::string mode = inner("m" + std::to_string(n));
                if (k == 1) say("L%d %s 0 %.8g\n", n, mode.c_str(), x);
                else { say("R%d %s 0 %.8g\n", n, mode.c_str(), x); if (k > 1) say("L%d %s 0 %.8g\n", n, mode.c_str(), x / rates[k - 2]); }
                for (int i = 0; i < stars; i++) if (const double u = v[size_t(m) * stars + i]; std::abs(u) > 1e-9) {
                    say("F%d_%d 0 %s V%d %.8g\n", n, i, mode.c_str(), i, u);
                    int& c = count[size_t(i)];
                    const auto step = [&](int k) { return inner("s" + std::to_string(i) + "_" + std::to_string(k)); };
                    chain.push_back("E" + std::to_string(n) + "_" + std::to_string(i) + " " + step(c) + " " + step(c + 1) + " " + mode + " 0 " + printed("%.8g", u) + "\n");
                    c++;
                }
            }
        }
        for (const std::string& e : chain) all += e;
        for (int i = 0; i < stars; i++) say("V%dend %s %s 0\n", i, inner("s" + std::to_string(i) + "_" + std::to_string(count[size_t(i)])).c_str(), end[size_t(i)].c_str());
        for (size_t c = 0; c < plates.size(); c++) say("C%zu %s %s %.6g\n", c, called(size_t(plates[c].from)).c_str(), called(size_t(plates[c].to)).c_str(), plates[c].farads);
        return all + ".ends\n";
    }

private:
    Network() = default;
    // Which pins there are and which of them hang together, and what is to be asked of the copper
    Asked lay_out(const Board& b, const Posed& q, Team& team) {
        if (too_narrow(hertz)) throw std::runtime_error("a network needs a range of frequencies: hertz 1e5 to 1e8");
        const double from = *std::min_element(hertz.begin(), hertz.end()), to = *std::max_element(hertz.begin(), hertz.end());
        hertz.clear();
        const int many = 1 + int(std::ceil(3 * std::log10(to / from) - 1e-9));
        for (int k = 0; k < many; k++) hertz.push_back(from * std::pow(to / from, double(k) / (many - 1)));
        Asked open = q.asked;
        open.parts.clear(); open.ohms = [](double) { return std::vector<C>(); }; open.hertz = {from, to};
        // Points outside of the board are the circuit's too
        std::erase_if(open.nets, [&](const Driven& d) { for (const Terminal& t : d.pins) here.push_back(d.net < 0 ? -1 : (pins.push_back(t.name), net.push_back(d.net), place.push_back(middle_of(b, t)), int(pins.size()) - 1)); return d.net < 0; });
        node.resize(pins.size());
        for (size_t p = 0; p < pins.size(); p++) node[p] = int(p);
        // Pads of one name hang on one point outside: to the circuit they are one pin
        std::map<int, int> meets;
        for (const Posed::Way& w : q.parts) if (w.part == Posed::npos) { const int mine = here[size_t(w.from)] < 0 ? here[size_t(w.to)] : here[size_t(w.from)], there = here[size_t(w.from)] < 0 ? w.from : w.to; node[size_t(mine)] = meets.try_emplace(there, mine).first->second; }
        open.across.clear(); open.silent = 0;
        for (Driven& d : open.nets) d.amps.assign(1, std::vector<double>(d.pins.size(), 0.0));
        {   // which pins hang together
            const Alternating rough(b, open.nets, 2, [](int, int, Vec) { return 16.; }, team);
            std::map<int, int> which;
            for (int g : rough.piece) { const auto [at, is_new] = which.try_emplace(g, pieces); if (is_new) pieces++; piece.push_back(at->second); star.push_back(is_new ? -1 : stars++); }
        }
        if (!stars) throw std::runtime_error("no copper joins two of these pins");
        return open;
    }

    static constexpr double kVolts = 5e-3, kOhms = 0.05;  // how far off a frequency that is put together from others may be, and its ohms alone
    static Vec middle_of(const Board& b, const Terminal& t) { Vec sum{0, 0}; double n = 0; for (int i : t.pads) for (const Shape& s : b.pads[size_t(i)].shapes) for (Vec v : s.at) { sum = sum + v; n++; } return n > 0 ? sum * (1 / n) : sum; }
    C term(size_t k, C s) const { return k == 0 ? C(1) : k == 1 ? s : s / (s + rates[k - 2]); }
};
