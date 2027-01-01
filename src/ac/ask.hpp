// ask.hpp: from the question to what the copper gets to do with. Every part that alternating current passes is a branch between two pins; what is driven are the lines with amps.
#pragma once
#include "nearby.hpp"
#include "sure.hpp"
#include "../parts/question.hpp"

struct Posed {
    using C = std::complex<double>;
    std::vector<size_t> states;               // of the question: those in which every part has the same ohms, and the copper is as warm
    Asked asked;
    struct Way { int from, to; size_t part; };  // pins, counted through all nets, and the line of the file
    std::vector<Way> drives;                  // the lines with amps
    struct Meter { size_t state; double amps; };  // the state in which only this line drives something, and how much. What another state's meter there shows is what this one sees of it, for each amp
    std::vector<Meter> meters;                // one for each drive. Only right for those that are 0 in some state
    std::vector<Way> parts;                   // one for each branch. Those that only join several pads of one name come last, and have no line: part is then npos
    std::vector<std::string> pins;            // by the same count
    static constexpr size_t npos = size_t(-1);
};

class Poser {
public:
    Poser(const Board& b, const Loads& l, Team& crew) : board(b), loads(l), pins(b), team(crew) {
        if (l.hertz.empty()) throw std::runtime_error("alternating current needs a line with its frequencies: hertz 1e5 1e6 1e7");
        for (const Part& p : l.parts) if (p.kind == Part::drop) throw std::runtime_error(p.from + " to " + p.to + ": a diode bends with its current, so it has no ohms for alternating current. Say what it does here: ohms 0.05 while it conducts, or ohms open");
        if (l.rows.empty() && std::none_of(l.parts.begin(), l.parts.end(), [](const Part& p) { return p.kind == Part::amps; })) throw std::runtime_error("nothing is driven: a line with amps says where current is taken and given back");
    }
    // States with other ohms are other questions
    std::vector<Posed> all() const {
        std::vector<Posed> out;
        std::vector<std::vector<double>> kinds;
        for (size_t s = 0; s < loads.states.size(); s++) {
            std::vector<double> ohms{loads.celsius[s]};
            for (const Part& p : loads.parts) if (p.kind == Part::ohms) ohms.push_back(p.value[s]);
            size_t k = 0;
            while (k < kinds.size() && kinds[k] != ohms) k++;
            if (k == kinds.size()) { kinds.push_back(ohms); out.push_back({}); }
            out[k].states.push_back(s);
        }
        for (Posed& q : out) pose(q);
        return out;
    }

private:
    struct At { int net, pin; };  // which of the nets, and which of its pins
    void pose(Posed& q) const {
        std::vector<Driven> nets{{-1, {}, std::vector<std::vector<double>>(q.states.size())}};  // the points outside come first
        std::map<int, int> index;
        std::vector<std::pair<At, At>> joints;  // several pads of one name, each to the point where they meet
        const auto pin_at = [&](int net, const Terminal& t) {
            Driven& d = nets[size_t(net)];
            for (size_t p = 0; p < d.pins.size(); p++) if (d.pins[p].name == t.name && d.pins[p].pads == t.pads) return At{net, int(p)};
            d.pins.push_back(t);
            for (auto& a : d.amps) a.push_back(0);
            return At{net, int(d.pins.size()) - 1};
        };
        const auto on = [&](const Terminal& t) {
            const auto [at, is_new] = index.try_emplace(pins.net(t), int(nets.size()));
            if (is_new) nets.push_back({pins.net(t), {}, std::vector<std::vector<double>>(q.states.size())});
            return pin_at(at->second, t);
        };
        const auto end_of = [&](const std::string& name) {
            if (name[0] == '@') return pin_at(0, {name, {}});
            const std::vector<Terminal> all = pins.of(name);
            if (all.size() == 1) return on(all[0]);
            const size_t before = nets[0].pins.size();
            const At meet = pin_at(0, {"+" + name, {}});
            if (nets[0].pins.size() > before) for (const Terminal& t : all) joints.push_back({on(t), meet});
            return meet;
        };
        struct Between { At a, b; size_t part; };
        std::vector<Between> links, drives;
        for (size_t k = 0; k < loads.parts.size(); k++) {
            const Part& p = loads.parts[k];
            if (p.kind == Part::ohms && !(p.farads > 0) && !std::isfinite(p.value[q.states[0]])) continue;  // open
            const At a = end_of(p.from), b = end_of(p.to);
            if (p.kind == Part::amps) {
                drives.push_back({a, b, k});
                for (size_t s = 0; s < q.states.size(); s++) { nets[size_t(a.net)].amps[s][size_t(a.pin)] -= p.value[q.states[s]]; nets[size_t(b.net)].amps[s][size_t(b.pin)] += p.value[q.states[s]]; }
            } else links.push_back({a, b, k});  // a supply holds its volts still: for alternating current it is a wire
        }
        for (const auto& row : loads.rows) {
            Terminal t{row.pin, {}};
            for (const Terminal& one : pins.of(row.pin)) t.pads.insert(t.pads.end(), one.pads.begin(), one.pads.end());
            const At a = on(t);
            for (size_t s = 0; s < q.states.size(); s++) nets[size_t(a.net)].amps[s][size_t(a.pin)] += row.amps[q.states[s]];
        }
        for (const auto& [a, b] : joints) links.push_back({a, b, Posed::npos});
        if (index.empty()) throw std::runtime_error("none of these pins is on the board: without copper there is nothing to work out here");
        // Copper of other nets nearby answers with currents of its own, where one can go round in it. Near: round the pins, and along all tracks of a driven net that has no large area, for there the
        // current can go anywhere in them
        Region here;
        for (const Driven& d : nets) for (const Terminal& t : d.pins) for (int i : t.pads) for (const Shape& s : board.pads[size_t(i)].shapes) for (Vec v : s.at) here.take(v, s.r);
        std::set<int> mine, areas;
        for (const auto& [n, k] : index) mine.insert(n);
        for (const Copper& c : board.copper) if (mine.contains(c.net) && large(c.shape)) areas.insert(c.net);
        for (const Copper& c : board.copper) if (mine.contains(c.net) && !areas.contains(c.net)) { const Region r = region_of(c.shape); here.take(r.low); here.take(r.high); }
        const double size = length(here.high - here.low), beside = 5 + 0.2 * size;
        here.low = here.low - Vec{beside, beside}; here.high = here.high + Vec{beside, beside};
        q.asked.from = here.low; q.asked.to = here.high;
        const std::set<int> wide = nets_that_answer(board, mine, here, std::clamp(0.01 * size * size, 1., 25.), team);
        for (int n : wide) nets.push_back({n, {}, std::vector<std::vector<double>>(q.states.size())});
        // counted through all nets
        std::vector<int> first{0};
        for (const Driven& d : nets) { first.push_back(first.back() + int(d.pins.size())); for (const Terminal& t : d.pins) q.pins.push_back(t.name); }
        const auto number = [&](At a) { return first[size_t(a.net)] + a.pin; };
        for (const Between& w : drives) q.drives.push_back({number(w.a), number(w.b), w.part});
        // A line that is 0 in some state is a meter there. How sure that is, and which cells matter for it, says a state in which an amp runs through the meter alone. Often the question has one already
        const auto amps = [&](size_t d, size_t s) { return loads.parts[drives[d].part].value[q.states[s]]; };
        const size_t states = q.states.size();
        size_t many = states;
        for (size_t d = 0; d < drives.size(); d++) {
            q.meters.push_back({0, 0});
            bool some = false;
            for (size_t s = 0; s < states; s++) {
                some |= amps(d, s) == 0;
                bool alone = loads.rows.empty() && amps(d, s) != 0;
                for (size_t o = 0; o < drives.size(); o++) alone &= o == d || amps(o, s) == 0;
                if (alone) q.meters[d] = {s, amps(d, s)};
            }
            if (!some) continue;
            if (q.meters[d].amps == 0) {
                q.meters[d] = {many++, 1};
                for (Driven& n : nets) n.amps.emplace_back(n.pins.size(), 0.0);
                nets[size_t(drives[d].a.net)].amps.back()[size_t(drives[d].a.pin)] -= 1; nets[size_t(drives[d].b.net)].amps.back()[size_t(drives[d].b.pin)] += 1;
            }
            for (size_t s = 0; s < states; s++) if (amps(d, s) == 0 && q.asked.pair(s, q.meters[d].state) == size_t(-1)) q.asked.across.push_back({s, q.meters[d].state});
        }
        q.asked.silent = many - states;
        std::vector<Part> parts;
        for (const Between& w : links) {
            q.parts.push_back({number(w.a), number(w.b), w.part});
            q.asked.parts.push_back({number(w.a), number(w.b)});
            parts.push_back(w.part == Posed::npos ? Part{Part::ohms, "", "", {}} : loads.parts[w.part]);
        }
        q.asked.nets = std::move(nets);
        q.asked.hertz = loads.hertz;
        q.asked.above = {loads.above.away, loads.above.thick, loads.above.mu};
        q.asked.below = {loads.below.away, loads.below.thick, loads.below.mu};
        q.asked.material.copper /= warmth(loads.celsius[q.states[0]]);
        q.asked.ohms = [parts, state = q.states[0]](double hertz) {
            std::vector<std::complex<double>> z;
            const double w = 2 * std::acos(-1.0) * hertz;
            for (const Part& p : parts) {
                const bool row = p.farads > 0 || p.henries > 0;
                z.push_back({row ? p.in_a_row : p.kind == Part::ohms && !p.value.empty() ? p.value[state] : 0, w * p.henries - (p.farads > 0 ? 1 / (w * p.farads) : 0)});
            }
            return z;
        };
    }
    const Board& board;
    const Loads& loads;
    const Pins pins;
    Team& team;
};
