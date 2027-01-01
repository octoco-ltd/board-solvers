// circuit.hpp: from the supply through the copper and the parts to the load, and back. Direct current.
//
//   Circuit c(board, read_loads("loads.txt"));
//   Work work{board, memory};                                    // how the nets are worked out
//   answers = c.solve(work);                                    // of each net
//   c.nets[i].amps[s][p]                                        // what goes into the copper at each pin now
//   c.through[k][s]                                             // of each part: its amps and volts, and how far off
//
// The copper of a net only has as many unknowns as it has pins that a part sits on. So each net is asked once: what does 1 A into this pin do at
// every other pin? With those numbers all nets and parts together are a small set of equations. The first time that is done coarsely: then the
// currents are known within a few percent. Then each net is solved precisely with those currents, and 1 A into each pin rides along to
// put right what is left: what was solved can be added up.
#pragma once
#include "currents.hpp"
#include "../parts/question.hpp"
#include <functional>
#include <map>
#include <numeric>

// The nets side by side, the longest first. What one of them can share out goes before the next net.
struct Work {
    const Board& board;
    Memory& memory;
    double cell = 0, certain = 0.005;
    int threads = 1;
    int cells = 0, old = 0, count = 0;  // how much work it was, and how many nets were remembered

    // coarse: a few percent will do, and nobody asks what a track carries
    std::vector<Carried> operator()(const std::vector<Net>& nets, bool coarse) {
        return each(nets, [&](size_t i, int with) { return remembered(memory, board, nets[i].net, nets[i].pins, nets[i].amps, cell, coarse ? std::max(certain, 0.1) : certain, with, !coarse, nets[i].judged); });
    }
    std::vector<Carried> each(const std::vector<Net>& nets, const std::function<Carried(size_t, int)>& one) {
        std::vector<Carried> answers(nets.size());
        std::vector<std::string> trouble(nets.size());
        std::vector<double> size;
        for (const Net& n : nets) size.push_back(edge_of(board, n.net));
        std::vector<int> turn(nets.size());
        std::iota(turn.begin(), turn.end(), 0);
        std::sort(turn.begin(), turn.end(), [&](int x, int y) { return size[x] > size[y]; });
        Team(threads).each(int(turn.size()), [&](int k) { const int i = turn[k]; try { answers[i] = one(size_t(i), threads); } catch (const std::exception& e) { trouble[i] = e.what(); } });
        for (const std::string& t : trouble) if (!t.empty()) throw std::runtime_error(t);
        for (const Answer& a : answers) { cells += a.cells; old += a.was_cells > 0; count++; }
        return answers;
    }
};

struct Through { double amps = 0, volts = 0, off_amps = 0, off_volts = 0; bool blocks = false; };  // from the first end to the second; volts: NAN where nothing says what they are

class Circuit {
    static constexpr double kStill = 0.1;
public:
    struct Joined { std::string name, of; size_t part; };  // a pin that is joined to others outside of the copper, and the part that carries its current

    std::vector<Net> nets;
    std::vector<Part> parts;                     // those of the file first, then what joins several pins
    std::vector<std::vector<Through>> through;   // of each part, in each state
    std::vector<Joined> joined;
    std::vector<char> asked;                     // of each net: did it need its currents worked out

    Circuit(const Board& b, const Loads& l) : board(&b), states(l.states.size()) {
        for (double t : l.celsius) warm.push_back(warmth(t));
        warm.resize(states, 1.0);
        const Pins pins(b);
        nets = nets_of(pins, l);
        parts = l.parts;
        for (size_t k = 0; k < l.parts.size(); k++) {
            ends.push_back({end_of(pins, l.parts[k].from), {}});
            ends[k].b = end_of(pins, l.parts[k].to);
        }
        for (const auto& [name, all] : several) for (const Terminal& t : all) {  // no ohms between them and a point of their own
            joined.push_back({t.name, name, parts.size()});
            parts.push_back({Part::ohms, t.name, name, std::vector<double>(states, 0.0)});
            ends.push_back({pin_of(pins, t), {-1, points.at("+" + name)}});
        }
        for (const Net& n : nets) file.push_back(n.amps);
        asked.assign(nets.size(), 0);
        for (const Ends& e : ends) for (const End& q : {e.a, e.b}) if (q.net >= 0) asked[q.net] = 1;
    }

    // Throws why there can be no answer, as far as that shows before any copper is worked out: currents that nothing leads back, or a part of `joined_by` whose two ends nothing joins. Each net counts as one
    // piece of copper here, and every part as one that carries if it can: so what this refuses is so, and solve() may still find more
    void closed(const std::vector<size_t>& joined_by) const {
        for (size_t s = 0; s < states; s++) {
            const int first = int(nets.size()), nodes = first + int(points.size());
            const auto node = [&](const End& q) { return q.net < 0 ? first + q.at : q.net; };
            std::vector<int> group(nodes);
            std::iota(group.begin(), group.end(), 0);
            const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
            for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind != Part::amps && std::isfinite(parts[k].value[s])) group[root(node(ends[k].a))] = root(node(ends[k].b));
            std::vector<double> sum(nodes, 0.0), much(nodes, 0.0);
            const auto into = [&](int i, double a) { sum[root(i)] += a; much[root(i)] += std::abs(a); };
            for (size_t n = 0; n < nets.size(); n++) for (double a : file[n][s]) into(int(n), a);
            for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind == Part::amps) { into(node(ends[k].a), -parts[k].value[s]); into(node(ends[k].b), parts[k].value[s]); }
            for (int i = 0; i < nodes; i++) if (root(i) == i && std::abs(sum[i]) > 1e-6 * much[i] + 1e-15) {
                std::string names;
                for (int j = 0; j < nodes; j++) if (root(j) == i) names += (names.empty() ? "" : ", ") + name_of(j);
                throw std::runtime_error("the currents into " + names + " don't add up to zero: " + std::to_string(sum[i]) + " A is left over, and no part leads it away");
            }
            for (size_t k : joined_by) if (root(node(ends[k].a)) != root(node(ends[k].b))) throw std::runtime_error("limit " + parts[k].from + " " + parts[k].to + ": nothing joins the two");
        }
    }
    std::string name_of(int node) const {  // of a net, or after those of a point outside
        if (node < int(nets.size())) return board->nets[nets[node].net];
        for (const auto& [p, at] : points) if (at == node - int(nets.size())) return p[0] == '+' ? p.substr(1) : p;
        return "?";
    }

    std::vector<std::vector<std::vector<double>>> volts;  // of each net in each state at each pin, by the last solve()

    // The nets with their final currents. If no part sits on any pin, that is all there is to it.
    std::vector<Carried> solve(Work& all_of) {
        misjudged = false;
        std::vector<Carried> answers = parts.empty() ? all_of(nets, false) : solve(all_of, true);
        if (misjudged) answers = solve(all_of, false);  // a diode that hardly conducts, or nearly does: then the first time has to be precise too
        volts.clear();
        for (Carried& a : answers) {
            volts.emplace_back();
            for (size_t s = 0; s < states; s++) {
                a.states[s].heat *= warm[s];
                for (double& v : a.states[s].volts) v *= warm[s];
                volts.back().push_back(a.states[s].volts);
            }
        }
        return answers;
    }

    // The same circuit on a board where the copper of one net is another, or of all (-1). Only that is solved again, once: the rest still holds. It has
    // the new `through`, and no answers of the nets. (After solve().)
    Circuit after(Work& all_of, int changed) const {
        Circuit c = *this;
        c.board = &all_of.board;
        std::vector<Net> ask;
        std::vector<int> which;
        for (int n = 0; n < int(nets.size()); n++) if (asked[n] && (changed < 0 || nets[n].net == changed)) { which.push_back(n); ask.push_back(precise[n]); }
        const std::vector<Carried> known = all_of.each(ask, [&](size_t i, int with) { return remembered(all_of.memory, all_of.board, ask[i].net, ask[i].pins, ask[i].amps, all_of.cell, all_of.certain, with, false, ask[i].judged); });
        bool same = true;
        for (size_t i = 0; i < which.size(); i++) {
            Answer& a = c.blocks[which[i]].answer;
            same = same && known[i].first == a.first;  // else it joins pieces
            for (size_t s = 0; s < known[i].states.size(); s++) { a.states[s] = known[i].states[s]; a.off[s] = known[i].off[s]; a.change[s] = known[i].change[s]; a.earlier[s] = known[i].earlier[s]; }
        }
        c.misjudged = false;
        if (same) for (size_t s = 0; s < states; s++) c.settle(s, true);
        if (!same || c.misjudged) c.solve(all_of);
        return c;
    }

    // 1 A through the circuit, in at the first end of part `k` and out at its second, in state `s`: what of it goes into each net at each pin. Supplies and
    // diodes that conduct let it pass, loads and diodes that block don't. (After solve(). For amps[s] of the nets. A few percent will do: it only weighs.)
    std::vector<std::vector<double>> sends(Work& all_of, size_t k, size_t s) const {
        Loads l;
        l.states = {"one"};
        l.celsius = {20 + (warm[s] - 1) / (warmth(21) - 1)};
        for (size_t i = 0; i < parts.size() - joined.size(); i++) {
            const Part& p = parts[i];
            if (i == k || p.kind == Part::amps || through[i][s].blocks || (p.kind == Part::ohms && !std::isfinite(p.value[s]))) l.parts.push_back({Part::amps, p.from, p.to, {i == k ? -1.0 : 0.0}});
            else if (p.kind == Part::ohms) l.parts.push_back({Part::ohms, p.from, p.to, {p.value[s]}});
            else l.parts.push_back({Part::volts, p.from, p.to, {0.0}});
        }
        Circuit one(*board, l);
        Work rough{*board, all_of.memory, all_of.cell, std::max(all_of.certain, 0.03), all_of.threads};
        one.solve(rough);
        std::vector<std::vector<double>> all;
        for (const Net& n : nets) {
            std::vector<double> amps(n.pins.size(), 0.0);
            for (const Net& m : one.nets) if (m.net == n.net) for (size_t p = 0; p < n.pins.size(); p++) for (size_t q = 0; q < m.pins.size(); q++) if (m.pins[q].name == n.pins[p].name && m.pins[q].pads == n.pins[p].pads) amps[p] = m.amps[0][q];
            all.push_back(amps);
        }
        return all;
    }

private:
    std::vector<Carried> solve(Work& all_of, bool coarse) {
        certain = all_of.certain;
        through.assign(parts.size(), std::vector<Through>(states));
        start.assign(parts.size(), std::vector<double>(states, 0.0));
        blocks.assign(nets.size(), {});
        std::vector<Net> ask;
        std::vector<int> which;
        for (int n = 0; n < int(nets.size()); n++) if (asked[n]) { which.push_back(n); ask.push_back(nets[n]); }
        const auto prepare_all = [&](const std::vector<Carried>& whole) { for (size_t i = 0; i < which.size(); i++) prepare(which[i], whole.empty() ? std::vector<int>(ask[i].pins.size(), 0) : whole[i].first, ask[i]); };
        prepare_all({});
        std::vector<Carried> known;
        try { known = all_of(ask, coarse); } catch (const std::exception&) {  // some copper is in pieces, which is rare: then each piece is a block of its own
            std::vector<Net> plain = ask;
            for (Net& n : plain) n.amps.assign(1, std::vector<double>(n.pins.size(), 0.0));
            prepare_all(all_of(plain, true));
            known = all_of(ask, coarse);
        }
        for (size_t i = 0; i < which.size(); i++) blocks[which[i]].answer = known[i];
        for (size_t s = 0; s < states; s++) settle(s, false);
        // Now precisely. A net rides 1 A into its pins along only if a part on it carries what the copper decides, and not what the loads say.
        std::vector<char> open(nets.size(), 0);
        for (size_t k = 0; k < parts.size(); k++) for (size_t s = 0; s < states; s++) {
            start[k][s] = parts[k].kind == Part::amps ? 0 : through[k][s].amps;
            if (through[k][s].off_amps > 1e-9 * std::abs(through[k][s].amps)) for (const End& q : {ends[k].a, ends[k].b}) if (q.net >= 0) open[q.net] = 1;
        }
        std::vector<Net> all = nets;
        for (size_t i = 0; i < which.size(); i++) if (open[which[i]]) {
            Net& n = all[which[i]];
            n.judged = states;
            n.amps.insert(n.amps.end(), ask[i].amps.begin() + long(states), ask[i].amps.end());
        }
        std::vector<Carried> answers = all_of(all, false);
        for (int n : which) {
            const Answer rough = std::move(blocks[n].answer);
            blocks[n].answer = answers[n];
            // there is nothing to correct with those, but without them pins that are joined outside would hang together by nothing
            if (Answer& a = blocks[n].answer; !open[n]) for (size_t s = states; s < rough.states.size(); s++) {
                a.states.push_back(rough.states[s]); a.off.push_back(rough.off[s]); a.change.push_back(rough.change[s]); a.earlier.push_back(rough.earlier[s]);
            }
        }
        precise = all;
        for (size_t s = 0; s < states; s++) settle(s, true);
        // What still moved: that much of what rode along is added
        std::vector<Net> last;
        std::vector<int> of;
        std::vector<Currents::Mix> mixes;
        for (size_t i = 0; i < which.size(); i++) if (const int n = which[i]; open[n]) {
            Currents::Mix mix(states, std::vector<double>(all[n].amps.size(), 0.0));
            for (size_t s = 0; s < states; s++) {
                mix[s][s] = 1;
                for (size_t p = 0; p < nets[n].pins.size(); p++) if (const int d = blocks[n].drive[p]; d >= 0) mix[s][size_t(d)] = nets[n].amps[s][p] - all[n].amps[s][p];
            }
            of.push_back(n); last.push_back(nets[n]); mixes.push_back(std::move(mix));
        }
        const std::vector<Carried> sums = all_of.each(last, [&](size_t i, int with) {
            return remembered(all_of.memory, *board, last[i].net, last[i].pins, last[i].amps, all_of.cell, all_of.certain, with, true, 0, [&] {
                const Net& n = all[of[i]];
                if (answers[of[i]].raw) return mixed(answers[of[i]], mixes[i], last[i].amps, with);
                return mixed(carried(*board, n.net, n.pins, n.amps, all_of.cell, all_of.certain, with, n.judged), mixes[i], last[i].amps, with);  // that one was remembered, this one not
            });
        });
        for (size_t i = 0; i < of.size(); i++) answers[of[i]] = sums[i];
        return answers;
    }

    struct End { int net = -1, at = -1; };  // a pin of a net, or a point outside of the board
    struct Ends { End a, b; };
    struct Block {
        std::vector<int> piece, drive;           // of each pin: which piece of copper; the state with 1 A into it (-1: none)
        std::vector<int> back;                   // of each piece: the pin where that comes out again
        Answer answer;
    };
    const Board* board;
    const size_t states;
    double certain = 0.005;
    std::vector<double> warm;  // of each state: how many times the resistance of copper at 20 degrees
    bool misjudged = false;  // the first time took a diode for something that it isn't
    std::vector<Ends> ends;
    std::map<std::string, int> points;
    std::vector<std::pair<std::string, std::vector<Terminal>>> several;
    std::vector<Block> blocks;
    std::vector<Net> precise;                            // what each net was asked the second time
    std::vector<std::vector<double>> start;              // the amps of each part in each state that are in the answers already
    std::vector<std::vector<std::vector<double>>> file;  // amps at the pins of each net by the file alone, in each state

    End pin_of(const Pins& pins, const Terminal& t) {
        const int net = pins.net(t);
        size_t n = 0;
        while (n < nets.size() && nets[n].net != net) n++;
        if (n == nets.size()) nets.push_back({net, {}, std::vector<std::vector<double>>(states)});
        size_t p = 0;
        while (p < nets[n].pins.size() && nets[n].pins[p].name != t.name) p++;
        if (p == nets[n].pins.size()) { nets[n].pins.push_back(t); for (auto& a : nets[n].amps) a.push_back(0); }
        return {int(n), int(p)};
    }
    End end_of(const Pins& pins, const std::string& name) {
        if (name[0] == '@') return {-1, points.try_emplace(name, int(points.size())).first->second};
        const std::vector<Terminal> all = pins.of(name);
        if (all.size() == 1) return pin_of(pins, all[0]);
        const auto [at, fresh] = points.try_emplace("+" + name, int(points.size()));
        if (fresh) several.push_back({name, all});
        return {-1, at->second};
    }

    // The states to ask of net n: the currents that the file gives, and 1 A into every pin with a part on it. What is left over comes out at one of those.
    void prepare(int n, const std::vector<int>& first, Net& ask) {
        Block& b = blocks[n];
        const size_t pins = nets[n].pins.size();
        b = {std::vector<int>(pins), std::vector<int>(pins, -1), {}, {}};
        std::vector<char> free(pins, 0);
        for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind != Part::amps) for (const End& q : {ends[k].a, ends[k].b}) if (q.net == n) free[q.at] = 1;
        std::map<int, int> number;
        for (size_t p = 0; p < pins; p++) {
            const auto [at, fresh] = number.try_emplace(first[p], int(number.size()));
            if (fresh) b.back.push_back(-1);
            b.piece[p] = at->second;
            if (free[p] && b.back[at->second] < 0) b.back[at->second] = int(p);
        }
        ask.amps.clear();
        for (size_t s = 0; s < states; s++) {
            std::vector<double> in = given(n, s), left(b.back.size(), 0.0);
            for (size_t p = 0; p < pins; p++) left[b.piece[p]] += in[p];
            for (size_t i = 0; i < left.size(); i++) if (b.back[i] >= 0) in[b.back[i]] -= left[i];
            ask.amps.push_back(in);
        }
        for (size_t p = 0; p < pins; p++) if (free[p] && b.back[b.piece[p]] != int(p)) {
            b.drive[p] = int(ask.amps.size());
            ask.amps.emplace_back(pins, 0.0);
            ask.amps.back()[p] = 1; ask.amps.back()[b.back[b.piece[p]]] = -1;
        }
    }
    std::vector<double> given(int n, size_t s) const {  // into the copper at each pin: by the file, by parts that take a fixed current, and what is known of the others
        std::vector<double> in = file[n][s];
        if (!start.empty()) for (size_t k = 0; k < parts.size(); k++) {
            if (ends[k].a.net == n) in[ends[k].a.at] -= start[k][s];
            if (ends[k].b.net == n) in[ends[k].b.at] += start[k][s];
        }
        for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind == Part::amps) {
            if (ends[k].a.net == n) in[ends[k].a.at] -= parts[k].value[s];
            if (ends[k].b.net == n) in[ends[k].b.at] += parts[k].value[s];
        }
        return in;
    }

    // All unknowns of state s: the volts of every piece of copper and every point outside, and of every part its amps, or its volts if the amps are known.
    // `again`: with the diodes as they were the first time.
    void settle(size_t s, bool again) {
        std::vector<int> from(nets.size() + 1, 0);  // number of the first piece of each net
        for (size_t n = 0; n < nets.size(); n++) from[n + 1] = from[n] + int(blocks[n].back.size());
        const int pieces = from.back(), nodes = pieces + int(points.size()), size = nodes + int(parts.size());
        const auto node = [&](const End& q) { return q.net < 0 ? pieces + q.at : from[q.net] + blocks[q.net].piece[q.at]; };
        const auto name = [&](int i) {
            for (size_t n = 0; n < nets.size(); n++) if (i >= from[n] && i < from[n + 1]) return board->nets[nets[n].net];
            for (const auto& [p, at] : points) if (at == i - pieces) return p[0] == '+' ? p.substr(1) : p;
            return std::string("?");
        };
        std::vector<double> given_to(nodes, 0.0), much(nodes, 0.0);
        std::vector<std::vector<double>> into(nets.size());
        for (int n = 0; n < int(nets.size()); n++) if (asked[n]) {
            into[n] = given(n, s);
            for (size_t p = 0; p < into[n].size(); p++) { given_to[from[n] + blocks[n].piece[p]] += into[n][p]; much[from[n] + blocks[n].piece[p]] += std::abs(into[n][p]); }
        }
        for (size_t k = 0; k < parts.size(); k++) {
            const double a = parts[k].kind == Part::amps ? parts[k].value[s] : start[k][s];
            if (ends[k].a.net < 0) { given_to[node(ends[k].a)] -= a; much[node(ends[k].a)] += std::abs(a); }
            if (ends[k].b.net < 0) { given_to[node(ends[k].b)] += a; much[node(ends[k].b)] += std::abs(a); }
        }
        std::vector<char> blocks_now(parts.size(), 0);
        if (again) for (size_t k = 0; k < parts.size(); k++) blocks_now[k] = through[k][s].blocks;
        // Which diodes conduct is found with diodes that aren't perfect: they have a very small resistance when they conduct and a very large one when they don't. Then
        // there is always exactly one answer, also where several meet on one pin or nothing else holds a net. With perfect ones it is only checked, and worked out.
        double volts = 1, least = INFINITY;
        for (const Part& p : parts) if (p.kind != Part::ohms) { if (p.kind == Part::amps && p.value[s] != 0) least = std::min(least, std::abs(p.value[s])); else if (p.kind != Part::amps) volts += std::abs(p.value[s]); }
        for (double a : much) if (a > 0) least = std::min(least, a);
        const double conducting = 1e-6, blocking = std::clamp(1e3 * volts / (std::isfinite(least) ? least : 1), 1e3, 1e8);
        bool looking = !again && std::any_of(parts.begin(), parts.end(), [](const Part& p) { return p.kind == Part::drop; });
        size_t fewest = parts.size() + 1;
        int patience = 3;
        for (int turn = 0;; turn++) {
            if (looking && turn > 300) { looking = false; turn = 0; }
            if (turn > 60 && !looking) throw std::runtime_error("no state of the diodes fits. Is one the wrong way round? A drop lets current through from its first pin to its second");
            const auto carries = [&](size_t k) { return parts[k].kind != Part::amps && std::isfinite(parts[k].value[s]) && (looking || !blocks_now[k]); };  // else its amps are known
            // what hangs together by parts that carry whatever is asked
            std::vector<int> group(nodes);
            std::iota(group.begin(), group.end(), 0);
            const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
            for (size_t k = 0; k < parts.size(); k++) if (carries(k)) group[root(node(ends[k].a))] = root(node(ends[k].b));
            std::vector<double> sum(nodes, 0.0), all(nodes, 0.0);
            for (int i = 0; i < nodes; i++) { sum[root(i)] += given_to[i]; all[root(i)] += much[i]; }
            for (int i = 0; i < nodes; i++) if (root(i) == i && std::abs(sum[i]) > 1e-6 * all[i] + 1e-15) {
                bool diode = false;  // one that blocked in the turn before may have to carry it after all
                for (size_t k = 0; k < parts.size(); k++) if (!again && !looking && blocks_now[k] && (root(node(ends[k].a)) == i || root(node(ends[k].b)) == i)) { blocks_now[k] = 0; diode = true; }
                if (diode) goto next;
                std::string names;
                for (int j = 0; j < nodes; j++) if (root(j) == i) names += (names.empty() ? "" : ", ") + name(j);
                throw std::runtime_error("the currents into " + names + " don't add up to zero: " + std::to_string(sum[i]) + " A is left over, and no part leads it away");
            }
            {
                std::vector<double> a(size_t(size) * size, 0.0), right(size, 0.0), apart(size, 0.0);
                const auto at = [&](int row, int column) -> double& { return a[size_t(row) * size + column]; };
                // each part: volts at one end less volts at the other
                for (size_t k = 0; k < parts.size(); k++) {
                    const int row = nodes + int(k);
                    for (int side : {1, -1}) {
                        const End& q = side > 0 ? ends[k].a : ends[k].b;
                        at(row, node(q)) += side;
                        if (q.net < 0) continue;
                        const Block& b = blocks[q.net];
                        const auto state = [&](size_t t) -> const std::vector<double>& { return b.answer.states[t].volts; };
                        right[row] -= side * state(s)[q.at] * warm[s];
                        for (size_t j = 0; j < parts.size(); j++) if (carries(j)) for (int end : {-1, 1}) {  // its amps leave the copper at its first end
                            const End& e = end < 0 ? ends[j].a : ends[j].b;
                            if (e.net != q.net || b.piece[e.at] != b.piece[q.at] || b.drive[e.at] < 0) continue;
                            at(row, nodes + int(j)) += side * end * state(b.drive[e.at])[q.at] * warm[s];
                        }
                    }
                    if (!carries(k)) at(row, nodes + int(k)) -= 1;  // its volts
                    else {
                        if (parts[k].kind == Part::ohms) { at(row, nodes + int(k)) -= parts[k].value[s]; right[row] += start[k][s] * parts[k].value[s]; }
                        else right[row] += parts[k].value[s];
                        if (looking && parts[k].kind == Part::drop) { const double r = blocks_now[k] ? blocking : conducting; at(row, nodes + int(k)) -= r; right[row] += start[k][s] * r; }
                    }
                }
                // what goes in comes out, everywhere but at one place of each group: there it follows, and that place is 0 V
                for (int i = 0; i < nodes; i++) {
                    if (root(i) == i) { at(i, i) = 1; continue; }
                    right[i] = -given_to[i];
                    for (size_t k = 0; k < parts.size(); k++) if (carries(k)) {
                        if (node(ends[k].a) == i) at(i, nodes + int(k)) -= 1;
                        if (node(ends[k].b) == i) at(i, nodes + int(k)) += 1;
                    }
                }
                const std::vector<double> turned = inverse(a, size);
                if (turned.empty() && looking) { looking = false; turn = 0; goto next; }
                if (turned.empty()) throw std::runtime_error("the parts leave their currents open: two supplies side by side, or a ring of parts without any resistance");
                std::vector<double> x(size, 0.0);
                for (int i = 0; i < size; i++) for (int j = 0; j < size; j++) x[i] += turned[size_t(i) * size + j] * right[j];
                if (looking) {  // turn all that are wrong, as long as that leaves fewer of them; else only the first, which always comes to an end (Murty, 1974)
                    std::vector<size_t> off;
                    for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind == Part::drop) {
                        const double amps = start[k][s] + x[nodes + k];
                        if (blocks_now[k] ? amps * blocking > 1e-9 * volts : amps < -std::max(1e-9 * volts / blocking, 1e-12 * largest(x, nodes))) off.push_back(k);
                    }
                    if (off.empty()) { looking = false; turn = 0; goto next; }
                    if (off.size() < fewest) { fewest = off.size(); patience = 3; } else patience--;
                    if (patience < 0) off.resize(1);
                    for (size_t k : off) blocks_now[k] ^= 1;
                    goto next;
                }
                // the diodes: each lets current through one way, or keeps back less than its drop
                size_t wrong = parts.size();
                double most = 0;
                for (size_t k = 0; k < parts.size(); k++) if (parts[k].kind == Part::drop) {
                    const double v = x[nodes + k];
                    const bool known = root(node(ends[k].a)) == root(node(ends[k].b));
                    const double off = blocks_now[k] ? (known ? (v - parts[k].value[s]) / std::max(parts[k].value[s], 0.1) : 0) : -(start[k][s] + v) / std::max(largest(x, nodes), 1e-30);
                    if (off > std::max(most, 1e-9)) { most = off; wrong = k; }
                }
                if (wrong < parts.size() && !again) { blocks_now[wrong] ^= 1; goto next; }
                // How far off: what the volts at the pins of each net are still expected to move, by the
                // last two times that its cells got smaller, whichever says more (each time leaves 1 / 2.4 of it, see answer()); and that copper can be 0.05% more or less than it
                // seems, through the same equations. Pins side by side move together, so it is less than what each of them can be off.
                const double copper = std::max(5e-4, certain / 10);  // with larger cells it is known less well
                std::vector<double> off_by(size, 0.0);
                for (int n = 0; n < int(nets.size()); n++) if (asked[n]) {
                    const Block& b = blocks[n];
                    std::vector<double> in(b.drive.size(), 0.0);
                    double all_in = 0;
                    for (size_t j = 0; j < parts.size(); j++) if (carries(j)) {
                        if (ends[j].a.net == n) in[ends[j].a.at] -= x[nodes + j];
                        if (ends[j].b.net == n) in[ends[j].b.at] += x[nodes + j];
                    }
                    for (size_t p = 0; p < in.size(); p++) all_in += std::max(0.0, into[n][p] + in[p]);
                    const auto at_pin = [&](int p, const auto& of) { double v = of(s)[p]; for (size_t r = 0; r < in.size(); r++) if (b.drive[r] >= 0 && b.piece[r] == b.piece[p]) v += in[r] * of(size_t(b.drive[r]))[p]; return v; };
                    std::vector<double> moves(size, 0.0), moved(size, 0.0), more(size, 0.0);
                    for (size_t k = 0; k < parts.size(); k++) for (int side : {1, -1}) if (const End& q = side > 0 ? ends[k].a : ends[k].b; q.net == n) {
                        moves[nodes + k] += side * at_pin(q.at, [&](size_t t) -> const std::vector<double>& { return b.answer.change[t]; });
                        moved[nodes + k] += side * at_pin(q.at, [&](size_t t) -> const std::vector<double>& { return b.answer.earlier[t]; });
                        more[nodes + k] += side * at_pin(q.at, [&](size_t t) -> const std::vector<double>& { return b.answer.states[t].volts; }) * copper;
                    }
                    // How far the volts between the ends of each part can be off, whatever they moved. Two pins where little flows can have moved by next to nothing because
                    // the cells there never got smaller: so none is surer than a tenth of what the whole net is unsure of. Round pads that share a current the cells do
                    // get small: there it counts how much the volts differ among those pads.
                    std::vector<double> still(parts.size(), 0.0);
                    {
                        const std::vector<double>& v = b.answer.states[s].volts;
                        for (size_t j = 0; j < parts.size(); j++) if (ends[j].a.net == n || ends[j].b.net == n) still[j] = kStill * b.answer.off[s] * Conductor::spread_of(b.answer.states[s]);
                        std::map<std::string, std::pair<double, double>> range;
                        for (int turn : {0, 1}) for (const Joined& j : joined) for (const End& q : {ends[j.part].a, ends[j.part].b}) if (q.net == n) {
                            auto& [low, high] = range.try_emplace(j.of, v[q.at], v[q.at]).first->second;
                            low = std::min(low, v[q.at]); high = std::max(high, v[q.at]);
                            if (turn) still[j.part] = std::min(still[j.part], b.answer.off[s] * (high - low));
                        }
                    }
                    std::vector<double> moving(parts.size(), 0.0);
                    for (size_t k = 0; k < parts.size(); k++) {
                        double one = 0, before = 0, two = 0;
                        for (size_t j = 0; j < parts.size(); j++) { const double w = turned[size_t(nodes + k) * size + nodes + j] * warm[s]; one += w * moves[nodes + j]; before += w * moved[nodes + j]; two += w * more[nodes + j]; }
                        double quiet = 0;
                        for (size_t j = 0; j < parts.size(); j++) { const double w = turned[size_t(nodes + k) * size + nodes + j] * warm[s] * still[j]; quiet += w * w; }
                        moving[k] = std::max({std::abs(one), std::abs(before) / (2.4 * 1.4), std::sqrt(quiet)});
                        off_by[nodes + k] += std::abs(two);
                        // the copper at one pin can be more and at the next one less. But no more of the current goes another way than there is
                        double each = 0;
                        for (size_t j = 0; j < parts.size(); j++) for (const End& q : {ends[j].a, ends[j].b}) if (q.net == n && b.drive[q.at] >= 0)
                            each += std::abs(turned[size_t(nodes + k) * size + nodes + j] * (into[n][q.at] + in[q.at]) * b.answer.states[size_t(b.drive[q.at])].volts[q.at]) * copper * warm[s];
                        off_by[nodes + k] += carries(k) ? std::min(each, copper * all_in) : each;
                        // And where copper nearly joins two pins, the bit that each has for itself decides. What rode along was never made more precise, and
                        // that bit is as unsure as it says. (Without this two very fine runs of openesc were 0.2 A apart and each said 0.04.)
                        double own = 0;
                        const double least = b.answer.off[s] * Conductor::spread_of(b.answer.states[s]);  // no pin is further off than that with these currents
                        for (size_t j = 0; j < parts.size(); j++) for (const End& q : {ends[j].a, ends[j].b}) if (q.net == n && b.drive[q.at] >= 0) {
                            const auto& v = b.answer.states[size_t(b.drive[q.at])].volts;
                            double next = -INFINITY;
                            for (size_t r = 0; r < v.size(); r++) if (int(r) != q.at && b.piece[r] == b.piece[q.at]) next = std::max(next, v[r]);
                            own += std::abs(turned[size_t(nodes + k) * size + nodes + j]) * warm[s] * std::min(std::abs((into[n][q.at] + in[q.at]) * (v[q.at] - next)) * b.answer.off[size_t(b.drive[q.at])], least);
                        }
                        off_by[nodes + k] += own;
                    }
                    for (size_t k = 0; k < parts.size(); k++) off_by[nodes + k] += moving[k];
                }
                for (size_t k = 0; k < parts.size(); k++) {
                    Through& t = through[k][s];
                    const double off = off_by[nodes + k];
                    const double v = x[nodes + k];
                    t.blocks = blocks_now[k];
                    if (carries(k)) {
                        t.amps = start[k][s] + v; t.off_amps = off > 0 ? off + 1e-11 * largest(x, nodes) : 0;  // the last digits of the largest current are in the others too
                        t.volts = parts[k].kind == Part::ohms ? t.amps * parts[k].value[s] : parts[k].value[s];
                        t.off_volts = parts[k].kind == Part::ohms ? off * parts[k].value[s] : 0;
                    } else {
                        t.amps = parts[k].kind == Part::amps ? parts[k].value[s] : 0;
                        const bool known = root(node(ends[k].a)) == root(node(ends[k].b));
                        t.volts = known ? v : NAN; t.off_volts = known ? off : 0;
                    }
                    if (again && parts[k].kind == Part::drop) misjudged = misjudged || (t.blocks ? t.volts > parts[k].value[s] + t.off_volts : t.amps < -t.off_amps - 1e-12 * largest(x, nodes));
                }
                for (int n = 0; n < int(nets.size()); n++) if (asked[n]) {
                    for (size_t k = 0; k < parts.size(); k++) if (carries(k)) {
                        if (ends[k].a.net == n) into[n][ends[k].a.at] -= x[nodes + k];
                        if (ends[k].b.net == n) into[n][ends[k].b.at] += x[nodes + k];
                    }
                    // the last digits of these sums don't cancel: what is left goes where the most flows
                    for (size_t i = 0; i < blocks[n].back.size(); i++) {
                        double left = 0;
                        size_t most_at = into[n].size();
                        for (size_t p = 0; p < into[n].size(); p++) if (blocks[n].piece[p] == int(i)) { left += into[n][p]; if (most_at == into[n].size() || std::abs(into[n][p]) > std::abs(into[n][most_at])) most_at = p; }
                        if (most_at < into[n].size()) into[n][most_at] -= left;
                    }
                    nets[n].amps[s] = into[n];
                }
                return;
            }
        next:;
        }
    }
    static double largest(const std::vector<double>& x, int from) { double most = 0; for (size_t i = size_t(from); i < x.size(); i++) most = std::max(most, std::abs(x[i])); return most; }

    static std::vector<double> inverse(std::vector<double> a, int n) {  // empty if there is none
        std::vector<double> b(size_t(n) * n, 0.0);
        for (int i = 0; i < n; i++) b[size_t(i) * n + i] = 1;
        for (int i = 0; i < n; i++) {  // every row with 1 as its largest
            double most = 0;
            for (int j = 0; j < n; j++) most = std::max(most, std::abs(a[size_t(i) * n + j]));
            if (!(most > 0)) return {};
            for (int j = 0; j < n; j++) { a[size_t(i) * n + j] /= most; b[size_t(i) * n + j] /= most; }
        }
        for (int c = 0; c < n; c++) {
            int p = c;
            for (int i = c + 1; i < n; i++) if (std::abs(a[size_t(i) * n + c]) > std::abs(a[size_t(p) * n + c])) p = i;
            const double top = a[size_t(p) * n + c];
            if (!(std::abs(top) > 1e-13)) return {};
            if (p != c) for (int j = 0; j < n; j++) { std::swap(a[size_t(p) * n + j], a[size_t(c) * n + j]); std::swap(b[size_t(p) * n + j], b[size_t(c) * n + j]); }
            for (int j = 0; j < n; j++) { a[size_t(c) * n + j] /= top; b[size_t(c) * n + j] /= top; }
            for (int i = 0; i < n; i++) if (const double f = a[size_t(i) * n + c]; i != c && f != 0)
                for (int j = 0; j < n; j++) { a[size_t(i) * n + j] -= f * a[size_t(c) * n + j]; b[size_t(i) * n + j] -= f * b[size_t(c) * n + j]; }
        }
        return b;
    }
};
