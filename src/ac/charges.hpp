// charges.hpp: the capacitance between nets. Charge sits on both faces of all copper, in the same cells as alternating current, and every square feels every other one by 1/distance.
//
// Each named net in turn gets 1 V and all other copper none; what charge that takes, net by net, is the answer. (Of several the widest one, the plane as a rule, has no turn: only the others ask for small cells.) The laminate answers a charge with images of it, as a mirror that lets part through: its two faces
// throw them to and fro, so there is a row of them, each (er - 1) / (er + 1) times the one before. Solder mask is left out, and all laminate counts as one.
// At an edge the charge crowds together as a fast alternating current does, and what a cell can't show of that is learnt in the same way (at_rest_edge).
#pragma once
#include "sure.hpp"

// What a charge between, above or below two faces of laminate looks like from somewhere else: x counts downwards, 0 is the upper face and h the lower one
inline std::vector<Coupling::Image> in_laminate(double from, double to, double h, double er) {
    const double b = (er - 1) / (er + 1), eps = 1e-9;
    std::vector<Coupling::Image> all;
    const auto add = [&](double away, double times) { for (auto& i : all) if (std::abs(i.away - away) < 1e-9) { i.times += times; return; } all.push_back({away, times}); };
    if (from > to) std::swap(from, to);
    if (from > h / 2 && to > h / 2) { const double u = h - to; to = h - from; from = u; }  // both near the lower face: turned over
    const bool above = from < -eps, below = to > h + eps;
    add(to - from, -1);  // instead of the plain 1/distance
    if (!(er > 1)) { add(to - from, 1); return all; }
    if (above && to < -eps) {  // both in the air on one side
        add(to - from, 1); add(-from - to, -b);
        for (double n = 1, p = b * (1 - b * b); p > 1e-5; n++, p *= b * b) add(-from - to + 2 * n * h, p);
    } else for (double n = 0, p = 1; p > 1e-5; n++, p *= b * b) {
        const double far = 2 * n * h;
        if (above && below) add(to - from + far, (1 - b * b) * p);
        else if (above || below) { const double air = above ? -from : to - h, in = above ? to : h - from; add(air + in + far, (1 - b) * p); add(air + 2 * h - in + far, (1 - b) * p * b); }
        else { add(to - from + far, p / er); add(from + to + far, p * b / er); add(2 * h - from - to + far, p * b / er); add(2 * h - (to - from) + far, p * b * b / er); }
    }
    return all;
}

class Charges {
public:
    std::vector<std::string> names;             // of the nets asked for, then "all other copper"
    std::vector<double> farads;                 // names x names: between two of them. With itself: to everything together. Only for those that had their turn, and with those
    std::vector<char> turn;                     // which had it
    double off = 0;                             // each can be so much off, as a part of the largest that its net has
    size_t cells = 0;

    Charges(const Board& b, const std::vector<int>& nets, double er, Team& helpers, double certain = 0.01) : board(b), team(helpers) {
        // Where to look: round the named nets but the widest one, which is the plane as a rule
        std::vector<std::array<Vec, 2>> box(b.nets.size(), {Vec{1e30, 1e30}, Vec{-1e30, -1e30}});
        const auto grow = [&](int net, const Shape& s) { if (net > 0) for (Vec v : s.at) { auto& q = box[size_t(net)]; q[0] = {std::min(q[0].x, v.x - s.r), std::min(q[0].y, v.y - s.r)}; q[1] = {std::max(q[1].x, v.x + s.r), std::max(q[1].y, v.y + s.r)}; } };
        for (const Copper& c : b.copper) grow(c.net, c.shape);
        for (const Pad& p : b.pads) for (const Shape& s : p.shapes) grow(p.net, s);
        const auto size = [&](int n) { return length(box[size_t(n)][1] - box[size_t(n)][0]); };
        const int widest = *std::max_element(nets.begin(), nets.end(), [&](int x, int y) { return size(x) < size(y); });
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        for (int n : nets) if (n != widest || nets.size() == 1) { const auto& q = box[size_t(n)]; low = {std::min(low.x, q[0].x), std::min(low.y, q[0].y)}; high = {std::max(high.x, q[1].x), std::max(high.y, q[1].y)}; }
        double through = 0;
        for (double g : b.gap) through += g;
        const double reach = std::max(3., 5 * through);
        std::vector<int> all = nets;
        for (size_t n = 1; n < b.nets.size(); n++) if (std::find(nets.begin(), nets.end(), int(n)) == nets.end() && box[n][0].x < high.x + reach && box[n][1].x > low.x - reach && box[n][0].y < high.y + reach && box[n][1].y > low.y - reach) all.push_back(int(n));
        const bool rest = all.size() > nets.size();
        for (int n : nets) names.push_back(b.nets[size_t(n)]);
        if (rest) names.push_back("all other copper");
        std::vector<Driven> driven;
        for (int n : all) {
            Driven d{n, {}, {{}}};
            if (std::find(nets.begin(), nets.end(), n) != nets.end()) for (int i = 0; i < int(b.pads.size()); i++) if (b.pads[size_t(i)].net == n && !b.pads[size_t(i)].layers.empty()) { d.pins.push_back({b.pads[size_t(i)].name, {i}}); d.amps[0].push_back(0); }
            driven.push_back(std::move(d));
        }
        const size_t many = names.size();
        turn.assign(many, 0);
        for (size_t k = 0; k < nets.size(); k++) turn[k] = nets.size() == 1 || nets[k] != widest;
        const auto kind = [&](int k) { return std::min(size_t(k), nets.size()); };
        Sizes sizes(b, driven, 0.25, 8);
        for (size_t k = 0; k < driven.size(); k++) for (size_t l = 0; l < b.layers.size(); l++) sizes.at_most(int(k), int(l), low - Vec{reach, reach}, high + Vec{reach, reach}, kind(int(k)) < nets.size() && driven[k].net != widest ? 1 : 2);
        for (size_t k = 0; k < nets.size(); k++) if (nets[k] != widest) for (const Copper& c : b.copper) if (c.net == nets[k] && c.shape.at.size() == 2 && c.shape.r > 0) {  // no cell wider than half a track
            const Vec a = c.shape.at[0], way = c.shape.at[1] - a;
            const int n = 1 + int(length(way) / c.shape.r);
            for (int i = 0; i <= n; i++) { const Vec p = a + way * (double(i) / n), r{c.shape.r, c.shape.r}; sizes.at_most(int(k), c.layer, p - r, p + r, c.shape.r); }
        }
        const double laminate = [&] { double h = 0; for (size_t l = 0; l + 1 < b.layers.size(); l++) h += b.gap[l]; return h - (b.thick.front() + b.thick.back()) / 2; }();
        std::vector<double> before;
        double last = 1;
        for (int round = 1;; round++) {
            const Alternating mesh(b, driven, 0.5, [&](int net, int layer, Vec at) { return sizes(net, layer, at); }, team);
            cells = mesh.cells.size();
            std::vector<double> doubt;
            farads = solve(mesh, [&](int k) { return kind(k); }, many, laminate, er, doubt);
            const double whole = std::accumulate(doubt.begin(), doubt.end(), 0.0);
            double moved = before.empty() ? 1 : 0;
            if (!before.empty()) for (size_t i = 0; i < many; i++) for (size_t j = 0; j < many; j++) if (turn[i]) moved = std::max(moved, std::abs(farads[i * many + j] - before[i * many + j]) / farads[i * many + i]);
            off = 1.5 * std::max(moved, round > 2 && moved > certain / 5 ? last / 2 : 0) + 0.5 * whole + 0.01;  // from round to round it halves or a little less, so as much again and half is still to come
            // One quiet round after a loud one can be chance, so two are looked at together; unless this one was very quiet
            if (((moved < certain / 5 || moved + last < 1.5 * certain) && whole < 4 * certain) || cells > 150'000 || round == 9) break;
            last = moved;
            before = farads;
            std::vector<int> order(doubt.size());
            std::iota(order.begin(), order.end(), 0);
            std::sort(order.begin(), order.end(), [&](int x, int y) { return doubt[size_t(x)] > doubt[size_t(y)]; });
            double done = 0;
            for (int i : order) {
                if (done > 0.7 * whole) break;
                const Alternating::Cell& c = mesh.cells[size_t(i)];
                done += doubt[size_t(i)];
                if (c.side / 2 >= Alternating::kSmallest * b.thick[size_t(c.layer)]) sizes.at_most(c.net, c.layer, {c.x, c.y}, {c.x + c.side, c.y + c.side}, c.side / 2);
            }
        }
    }

private:
    // names x names. doubt: of each cell, as a part of what its net has
    std::vector<double> solve(const Alternating& mesh, const std::function<size_t(int)>& kind, size_t many, double laminate, double er, std::vector<double>& doubt) {
        const std::vector<Alternating::Cell>& cell = mesh.cells;
        const size_t n = cell.size();
        // Two faces for each layer
        std::vector<double> at;
        double x = -board.thick[0] / 2;  // of the middle of the first layer: its lower face lies on the laminate
        for (size_t l = 0; l < board.layers.size(); l++) { at.push_back(x - board.thick[l] / 2); at.push_back(x + board.thick[l] / 2); if (l + 1 < board.layers.size()) x += board.gap[l]; }
        std::vector<Square> squares;
        for (int face : {0, 1}) for (const auto& c : cell) squares.push_back({int(std::lround(c.x / c.side)), int(std::lround(c.y / c.side)), c.level, 2 * c.layer + face});
        double largest = 0;
        for (const auto& c : cell) largest = std::max(largest, c.side * std::exp2(c.level));
        const bool plain = board.layers.size() < 2 || !(er > 1);
        Coupling field(squares, largest, at, team, {}, plain ? Coupling::Images() : Coupling::Images([&](int a, int b) { return in_laminate(at[size_t(a)], at[size_t(b)], laminate, er); }));
        // Cells of a sliver of copper and the one inside of it have the same charge for each mm2
        std::vector<int> as(n);
        std::iota(as.begin(), as.end(), 0);
        std::vector<double> edge(n, 0);  // volts times 4 pi e0 for the charge for each mm2 on both faces
        const auto near = [&](const Alternating::Cell& c) { return !(er > 1) || board.layers.size() < 2 ? 1 : c.layer == 0 || c.layer + 1 == int(board.layers.size()) ? (1 + er) / 2 : er; };
        constexpr double k4 = 4 * 3.14159265358979323846;
        for (const auto& g : mesh.groups) {
            const auto& in = cell[size_t(g.member[0])];
            double volts = 0;
            for (size_t m = 1; m < g.member.size(); m++) { const auto& c = cell[size_t(g.member[m])]; const double both = c.full + in.full; as[size_t(g.member[m])] = g.member[0]; volts += k4 * at_rest_edge(c.side / board.thick[size_t(c.layer)], c.full) * c.slant * (c.edge[0] + c.edge[2]) * both * both * c.side / g.full / near(c); }
            for (int i : g.member) edge[size_t(i)] = volts;
        }
        for (size_t i = 0; i < n; i++) if (const auto& c = cell[i]; c.edge[0] + c.edge[2] > 1e-6 && as[i] == int(i) && edge[i] == 0)
            // a crumb of copper on its own holds what a square of its own size does, and not what the whole cell would
            edge[i] = c.full < 0.5 ? 2.97 * (1 / std::sqrt(std::max(c.full, 1e-6)) - 1) * c.full * c.side / near(c) : k4 * at_rest_edge(c.side / board.thick[size_t(c.layer)], c.full) * c.slant * (c.edge[0] + c.edge[2]) * c.full * c.side / near(c);
        // From each layer to the nearest copper on another one
        std::vector<char> used(board.layers.size(), 0);
        for (const auto& q : cell) used[size_t(q.layer)] = 1;
        std::vector<double> clear(used.size(), 1e9);
        for (size_t l = 0; l < used.size(); l++) for (size_t m = 0; m < used.size(); m++) if (m != l && used[m]) clear[l] = std::min(clear[l], std::max(0.01, std::abs(at[2 * l + (m > l)] - at[2 * m + (m < l)])));
        // An edge takes 0.17 to 0.19 off what a cell does by itself, and up to 0.26 where the cell is smaller than the copper is thick, at a corner twice that. Among cells that small, neighbours of opposite charge
        // would have less than nothing left of it, and the equations no answer. So there it is never more than 0.2
        for (size_t i = 0; i < n; i++) if (const auto& q = cell[i]; as[i] == int(i) && q.side < 1.3 * board.thick[size_t(q.layer)]) edge[i] = std::max(edge[i], -0.2 * 2.97 * q.side * q.full / near(q));
        // And it was learnt with no other copper near. With some nearer than a cell is wide, the charge crowds at the edge only as far as that copper is away: of plates and tracks that close, the square is right within 0.5%
        for (size_t i = 0; i < n; i++) if (edge[i] < 0) edge[i] *= std::pow(std::min(1., clear[size_t(cell[i].layer)] / cell[i].side), 2);
        std::vector<double> area(n), weight(2 * n, 0), own(2 * n);
        for (size_t i = 0; i < n; i++) area[i] = cell[i].full * cell[i].side * cell[i].side;
        for (size_t i = 0; i < n; i++) for (size_t f : {0, 1}) weight[f * n + size_t(as[i])] += area[i];
        for (size_t i = 0; i < n; i++) for (size_t f : {0, 1}) own[f * n + i] = 1 / std::max(1e-9, (2.97 * cell[i].side * cell[i].full / near(cell[i]) + std::max(0.0, edge[i])) * area[i]);
        std::vector<double> in(2 * n * 4), out;
        // u: charge for each mm2, four columns; what comes out: volts times area, added up over the cells that share
        const auto apply = [&](const std::vector<double>& u) {
            for (size_t i = 0; i < n; i++) for (size_t f : {0, 1}) for (size_t v = 0; v < 4; v++) in[(f * n + i) * 4 + v] = u[(f * n + size_t(as[i])) * 4 + v] * area[i];
            out.assign(in.size(), 0);
            field.add(in.data(), out.data());
            std::vector<double> r(u.size(), 0);
            for (size_t i = 0; i < n; i++) for (size_t v = 0; v < 4; v++) {
                const size_t to = size_t(as[i]);
                const double both = edge[i] * (u[to * 4 + v] + u[(n + to) * 4 + v]);
                for (size_t f : {0, 1}) r[(f * n + to) * 4 + v] += (out[(f * n + i) * 4 + v] + both) * area[i];
            }
            return r;
        };
        std::vector<double> c(many * many, 0);
        doubt.assign(n, 0);
        constexpr double e0 = 8.8541878128e-15;  // farads for each mm
        std::vector<size_t> who;
        for (size_t k = 0; k < many; k++) if (turn[k]) who.push_back(k);
        for (size_t first = 0; first < who.size(); first += 4) {
            const size_t last = std::min(who.size(), first + 4);
            std::vector<double> u(2 * n * 4, 0), r(2 * n * 4, 0), p, z(2 * n * 4);
            for (size_t i = 0; i < n; i++) for (size_t w = first; w < last; w++) if (kind(cell[i].net) == who[w]) for (size_t f : {0, 1}) r[(f * n + size_t(as[i])) * 4 + w - first] += area[i];
            const std::vector<double> given = r;
            std::array<double, 4> rz{}, start{};
            const auto dot = [&](const std::vector<double>& a, const std::vector<double>& b) { std::array<double, 4> s{}; for (size_t i = 0; i < a.size(); i++) s[i % 4] += a[i] * b[i]; return s; };
            const auto guess = [&] { for (size_t i = 0; i < 2 * n; i++) for (size_t v = 0; v < 4; v++) z[i * 4 + v] = r[i * 4 + v] * own[i]; };
            guess(); p = z; rz = dot(r, z); start = rz;
            for (int round = 0;; round++) {  // conjugate gradients. What is left counts squared in the answer
                if (!std::any_of(rz.begin(), rz.end(), [&](const double& x) { return x > 1e-6 * start[size_t(&x - rz.data())]; })) break;
                if (round == 400) throw std::runtime_error("the capacitance doesn't settle. That is a fault of ours: please tell us which board and nets");
                const std::vector<double> q = apply(p);
                const auto pq = dot(p, q);
                std::array<double, 4> step{};
                for (size_t v = 0; v < 4; v++) { if (rz[v] > 1e-6 * start[v] && !(pq[v] > 0)) throw std::runtime_error("the capacitance has no answer. That is a fault of ours: please tell us which board and nets"); step[v] = pq[v] > 0 ? rz[v] / pq[v] : 0; }
                for (size_t i = 0; i < u.size(); i++) { u[i] += step[i % 4] * p[i]; r[i] -= step[i % 4] * q[i]; }
                guess();
                const auto next = dot(r, z);
                for (size_t i = 0; i < p.size(); i++) p[i] = z[i] + (rz[i % 4] > 0 ? next[i % 4] / rz[i % 4] : 0) * p[i];
                rz = next;
            }
            const auto mine = dot(u, given);
            std::vector<double> corner(mesh.corners() * 4), count(mesh.corners());
            for (size_t v = 0; first + v < last; v++) {
                const size_t me = who[first + v];
                std::vector<double> charge(many, 0);
                for (size_t i = 0; i < n; i++) charge[kind(cell[i].net)] += area[i] * (u[size_t(as[i]) * 4 + v] + u[(n + size_t(as[i])) * 4 + v]);
                for (size_t k = 0; k < many; k++) c[me * many + k] = charge[k] * k4 * e0;
                // Where the charge changes much from cell to cell, small ones are needed
                for (size_t f : {0, 1}) {
                    std::fill(corner.begin(), corner.end(), 0.0); std::fill(count.begin(), count.end(), 0.0);
                    for (size_t i = 0; i < n; i++) for (int k : cell[i].corner) { corner[size_t(k)] += area[i] * u[(f * n + size_t(as[i])) * 4 + v]; count[size_t(k)] += area[i]; }
                    if (f) for (size_t i = 0; i < n; i++) if (const auto& q = cell[i]; q.edge[0] + q.edge[2] > 0.1) {
                        // An edge was learnt with no other copper as near as a cell is wide. And the charge of a cell that is only partly copper is taken as spread over the whole square: to copper that near, that looks like more plate
                        const double near_by = std::min(1.0, q.side / clear[size_t(q.layer)] / 2), share = std::abs((u[size_t(as[i]) * 4 + v] + u[(n + size_t(as[i])) * 4 + v]) * area[i]) * (kind(q.net) == me ? 1 : 0) / std::max(mine[v], 1e-300);
                        doubt[i] = std::max(doubt[i], share * near_by * (0.05 + (1 / std::max(q.full, 0.1) - 1)));
                    }
                    if (f) for (size_t i = 0; i < n; i++) {  // copper narrower than its cell: its charge is taken as spread over the whole square
                        const auto& c = cell[i];
                        const double edges = c.edge[0] + c.edge[2];
                        if (edges > 0.5 && length(c.out) < 0.5 * edges) doubt[i] = std::max(doubt[i], 2 * (0.3 - std::log(c.full)) * std::pow((u[size_t(as[i]) * 4 + v] + u[(n + size_t(as[i])) * 4 + v]) * c.full * c.side, 2) * c.side / near(c) / std::max(mine[v], 1e-300));
                    }
                    for (size_t i = 0; i < n; i++) { double apart = 0; for (int k : cell[i].corner) apart += std::pow(corner[size_t(k)] / count[size_t(k)] - u[(f * n + size_t(as[i])) * 4 + v], 2) / 4; doubt[i] = std::max(doubt[i], apart * area[i] * 2 * cell[i].side / near(cell[i]) / std::max(mine[v], 1e-300)); }
                }
            }
        }
        std::vector<double> between(many * many);
        for (size_t i = 0; i < many; i++) for (size_t j = 0; j < many; j++) between[i * many + j] = i == j ? c[i * many + i] : -(c[i * many + j] + c[j * many + i]) / (turn[i] && turn[j] ? 2 : 1);
        return between;
    }
    const Board& board;
    Team& team;
};
