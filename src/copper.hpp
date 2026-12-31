// copper.hpp: direct current in the copper of one net.
//
// The copper lies on a square grid, but a cell isn't "copper or not": each integrates over exactly the copper inside it.
// (Finite elements with four corners to a cell, natural edges, "cut cells".) So a straight track gives the right
// resistance at any angle, even when it is narrower than a cell. Copper in one cell that isn't joined there gets corners
// of its own, so two tracks of a net that pass through the same cell stay apart. Away from edges, pads and vias, cells
// are taken together in blocks of 2 x 2, 4 x 4 and so on: nothing happens there.
//
// The board is laid out in tiles, and each tile of each layer can have cells 2, 4, 8 ... times smaller than the rest: its
// level. Where a fine tile meets a coarse one, the fine corners lie on the straight line between the coarse ones.
//
//   answer(board, net, pins, currents);   // all of the below, with cells as fine as the answer needs
//
//   Conductor c(board, net, cell, pins);  // cut into cells, find what is joined
//   c.solve(pins, currents, solver);      // amps into the copper at each pin, for each state
//   c.doubt();                            // how much each tile adds to the error
//
// Units: mm in the plane, V, A, siemens.
#pragma once
#include <array>
#include "board.hpp"
#include "remember.hpp"
#include "sparse.hpp"

struct Material {
    double copper = 5.8e4;     // S/mm at 20 °C. Everything is worked out for that; see warmth()
    double solder = 7.6e3;     // S/mm, without lead
};

// Copper at another temperature has so many times the resistance (IEC 60028). With all of it equally warm the current goes the same way, and all
// volts and heat are so many times as large: nothing has to be solved again. Solder and legs are counted as if they change like copper does.
inline double warmth(double celsius) { return 1 + 0.00393 * (celsius - 20); }

struct Moments { double a = 0, x = 0, y = 0, xx = 0, yy = 0; };  // integrals over the copper in a cell, the cell being 1 x 1

struct Terminal { std::string name; std::vector<int> pads; };  // several pads can share one current

// The pads where a pin's current enters. One pin can be drawn as several pads, such as a soldered pad with holes in it that carry the heat
// away, and a pad on the other side. Its current enters over the soldered pads on the part's side; the rest only conducts.
inline std::vector<int> entered(const Board& b, const Terminal& t) {
    const auto soldered = [&](const Pad& pad) { return !pad.plated && !pad.layers.empty() && pad.layers.front() == (pad.back ? int(b.layers.size()) - 1 : 0); };
    std::vector<int> enters;
    for (int p : t.pads) {
        bool other = false;
        if (!soldered(b.pads[p])) for (int q : t.pads) other = other || (b.pads[q].name == b.pads[p].name && soldered(b.pads[q]));
        if (!other) enters.push_back(p);
    }
    return enters;
}

// How long the edges of a net's copper are: most cells lie along them, so this says how much work a net is.
inline double edge_of(const Board& b, int net) {
    double edge = 0;
    for (const Copper& c : b.copper) {
        if (c.net != net) continue;
        const auto& p = c.shape.at;
        if (p.size() == 2) edge += 2 * length(p[1] - p[0]) + 2 * std::acos(-1.0) * c.shape.r;
        else for (size_t i = 0; i < p.size(); i++) edge += length(p[(i + 1) % p.size()] - p[i]);
    }
    return edge;
}

// The copper of one net. Far from its ends and from anything that touches it, the current in a track goes straight on, evenly
// over its width: a formula is exact there. Such stretches are left out of the copper, and a resistance takes their place.
struct Stretch { int layer; Vec a, b; double r; int of; };  // from a to b, r to each side; a part of this piece of the board's copper
struct NetCopper { std::vector<Copper> copper; std::vector<Stretch> straight; std::vector<int> vias, pads; std::vector<const Shape*> bare_holes; };

// least: the shortest stretch worth leaving out, mm. calm: how far that stays away from what touches the track, in halves of its width.
// What disturbs the current dies out by a factor of 23 in a track's width, and what is lost by it by 500.
inline NetCopper copper_of(const Board& b, int net, double least = 1e30, double calm = 2) {
    NetCopper all;
    Vec least_at{1e30, 1e30}, most_at{-1e30, -1e30};
    std::vector<int> number;  // on the board
    for (const Copper& c : b.copper) if (c.net == net) {
        all.copper.push_back(c); number.push_back(int(&c - b.copper.data()));
        for (Vec p : c.shape.at) { least_at = {std::min(least_at.x, p.x - c.shape.r), std::min(least_at.y, p.y - c.shape.r)}; most_at = {std::max(most_at.x, p.x + c.shape.r), std::max(most_at.y, p.y + c.shape.r)}; }
    }
    for (int i = 0; i < int(b.vias.size()); i++) if (b.vias[i].net == net && b.vias[i].r > 0) all.vias.push_back(i);
    for (int i = 0; i < int(b.pads.size()); i++) if (b.pads[i].net == net) all.pads.push_back(i);
    for (const Shape& q : b.bare_holes) {
        const auto [left, right] = std::minmax(q.at[0].x, q.at.back().x);
        const auto [low, high] = std::minmax(q.at[0].y, q.at.back().y);
        if (right + q.r >= least_at.x && left - q.r <= most_at.x && high + q.r >= least_at.y && low - q.r <= most_at.y) all.bare_holes.push_back(&q);
    }
    const auto far = [&](const Shape& s) { return s.at.size() == 2 && s.r > 0 ? length(s.at[1] - s.at[0]) - 2 * calm * s.r : 0.0; };
    if (std::none_of(all.copper.begin(), all.copper.end(), [&](const Copper& c) { return far(c.shape) > least; })) return all;
    // every edge there is, and in which rows of the layer
    struct Side { Vec a, b; double r; int of; };  // of: which copper; -1: a hole, or a pad
    struct Layer { std::vector<Side> sides; std::vector<std::vector<int>> rows; double low = 1e30, high = -1e30, tall = 1; };
    std::vector<Layer> layers(b.layers.size());
    const auto add = [&](int l, Vec p, Vec q, double r, int of) {
        layers[l].sides.push_back({p, q, r, of});
        layers[l].low = std::min({layers[l].low, p.y - r, q.y - r}); layers[l].high = std::max({layers[l].high, p.y + r, q.y + r});
    };
    for (size_t i = 0; i < all.copper.size(); i++) {
        const auto& [n, l, s, arc] = all.copper[i];
        if (s.at.size() == 2) add(l, s.at[0], s.at[1], s.r, int(i));
        else for (size_t k = 0; k < s.at.size(); k++) add(l, s.at[k], s.at[(k + 1) % s.at.size()], 0, int(i));
    }
    const int count = int(b.layers.size());
    for (int i : all.vias) for (int l = b.vias[i].from; l <= b.vias[i].to; l++) add(l, b.vias[i].at, b.vias[i].at, b.vias[i].r, -1);
    // a pad can have the shape of a track, but current enters all along it: so it counts as something else that touches it
    for (int i : all.pads) for (int l : b.pads[i].layers) for (const Shape& q : b.pads[i].shapes) if (q.at.size() == 2) add(l, q.at[0], q.at[1], q.r, -1);
    for (int i : all.pads) if (const Shape& q = b.pads[i].hole; b.pads[i].plated) for (int l = 0; l < count; l++) add(l, q.at[0], q.at.back(), q.r, -1);
    for (const Shape* q : all.bare_holes) for (int l = 0; l < count; l++) if (!layers[l].sides.empty()) add(l, q->at[0], q->at.back(), q->r, -1);
    for (Layer& l : layers) {
        if (l.sides.empty()) continue;
        l.rows.resize(size_t(std::clamp((l.high - l.low) / 0.5, 1.0, 4000.0)));
        l.tall = (l.high - l.low) / double(l.rows.size()) + 1e-9;
        for (size_t i = 0; i < l.sides.size(); i++) {
            const Side& q = l.sides[i];
            for (int k = int((std::min(q.a.y, q.b.y) - q.r - l.low) / l.tall), e = int((std::max(q.a.y, q.b.y) + q.r - l.low) / l.tall); k <= e; k++) l.rows[k].push_back(int(i));
        }
    }
    std::vector<Copper> kept;
    std::vector<std::pair<double, double>> touched;
    std::vector<std::pair<int, int>> beside;  // the edges to the right of the middle of a free stretch: of which copper, and which way they go
    for (size_t i = 0; i < all.copper.size(); i++) {
        const Copper& c = all.copper[i];
        if (!(far(c.shape) > least)) { kept.push_back(c); continue; }
        const Layer& l = layers[c.layer];
        const double r = c.shape.r, whole = length(c.shape.at[1] - c.shape.at[0]);
        const Vec from = c.shape.at[0], along = (c.shape.at[1] - from) * (1 / whole), across{-along.y, along.x};
        const Vec low{std::min(from.x, c.shape.at[1].x) - r, std::min(from.y, c.shape.at[1].y) - r}, high{std::max(from.x, c.shape.at[1].x) + r, std::max(from.y, c.shape.at[1].y) + r};
        // where along the track something else touches it
        touched = {{-1e30, 0.0}, {whole, 1e30}};
        for (int k = int((low.y - l.low) / l.tall), e = int((high.y - l.low) / l.tall); k <= e; k++) for (int at : l.rows[k]) {
            const Side& q = l.sides[at];
            if (q.of == int(i) || std::max(q.a.x, q.b.x) + q.r < low.x || std::min(q.a.x, q.b.x) - q.r > high.x) continue;
            const Vec u = q.a - from, v = q.b - from;
            double x = u.x * along.x + u.y * along.y, y = u.x * across.x + u.y * across.y, x2 = v.x * along.x + v.y * along.y, y2 = v.x * across.x + v.y * across.y;
            const double reach = r + q.r + 1e-6;
            if (std::min(y, y2) > reach || std::max(y, y2) < -reach) continue;
            const auto clip = [&](double& x, double& y, double x2, double y2) { if (const double at = std::clamp(y, -reach, reach); at != y) { x += (x2 - x) * (at - y) / (y2 - y); y = at; } };
            const double x0 = x, y0 = y;
            clip(x, y, x2, y2); clip(x2, y2, x0, y0);
            touched.push_back({std::min(x, x2) - q.r, std::max(x, x2) + q.r});
        }
        std::sort(touched.begin(), touched.end());
        std::vector<std::pair<double, double>> free;
        double until = 0;
        for (const auto& [a, z] : touched) {
            if (a - until - 2 * calm * r > least) {
                // no edge crosses it: it lies wholly in another shape, or in none
                const Vec m = from + along * ((a + until) / 2);
                beside.clear();
                for (int at : l.rows[int((m.y - l.low) / l.tall)]) if (const Side& q = l.sides[at]; q.of >= 0 && q.of != int(i) && all.copper[q.of].shape.at.size() > 2 && (q.a.y > m.y) != (q.b.y > m.y) && m.x < (q.b.x - q.a.x) * (m.y - q.a.y) / (q.b.y - q.a.y) + q.a.x) beside.push_back({q.of, q.a.y > m.y ? 1 : -1});
                std::sort(beside.begin(), beside.end());
                bool covered = false;  // some shape turns round it
                for (size_t k = 0, e; k < beside.size(); k = e) { int turns = 0; for (e = k; e < beside.size() && beside[e].first == beside[k].first; e++) turns += beside[e].second; covered = covered || turns; }
                if (!covered) free.push_back({until + calm * r, a - calm * r});
            }
            until = std::max(until, z);
        }
        if (free.empty()) { kept.push_back(c); continue; }
        double at = 0;
        const auto keep = [&](double to) {
            const Vec p = from + along * at, q = from + along * to, side = across * r;
            kept.push_back({c.net, c.layer, kicad::polygon({p - side, q - side, q + side, p + side})});
        };
        kept.push_back({c.net, c.layer, {{from, from}, r}});
        for (const auto& [a, z] : free) { keep(a); at = z; all.straight.push_back({c.layer, from + along * a, from + along * z, r, number[i]}); }
        keep(whole);
        kept.push_back({c.net, c.layer, {{c.shape.at[1], c.shape.at[1]}, r}});
    }
    all.copper = std::move(kept);
    return all;
}

// Never more than a computer can spare: 3 GB, by what it will take, before it is taken. Then the solver says how sure it is by now, or that it can't.
struct TooLarge : std::runtime_error { using std::runtime_error::runtime_error; };
inline double most_bytes = 3e9;
static constexpr double kBytesOfCell = 600;  // measured: with its equations while they are put together

struct State { std::vector<double> volts; double heat = 0; };  // at each terminal, against the first; watts in all the copper
class Conductor {
public:
    static constexpr double kSlope = 0.4;  // an edge that rises less than this counts as nearly level
    static constexpr int kSteps = 32;      // and is followed in steps of a cell / 32
    static constexpr int kLines = 16;  // scan lines in a cell, at least. With 8, copper of only a few cells was measured too roughly; 32 take 10 to 35% more time and gain little
    static constexpr double kThin = 1.05;  // an area narrower than this many times from line to line gets smaller cells from the start; beside a slit that is as narrow, twice as many
    static constexpr int kCalm = 2;   // how many times its own size a block stays away from edges
    static constexpr int kTile = 4;   // cells along the side of a tile, at level 0
    static constexpr int kLevels = 9;  // the smallest cell is 256 times smaller than the first: 2 um in the crotch of a track that folds back
    // Where copper narrower than half a cell turns or branches, the cells start smaller. 1 instead of 0.5 costs up to 50% more cells and gains next to nothing.
    static constexpr double kNarrow = 0.5, kTurns = 0.05, kHides = 0.4;

    struct Piece { int x, y, layer, level; Moments m; int corner[4]; float edge[3] = {0, 0, 0}, face[2] = {0, 0}; };  // x, y: counted in cells of its own level
    // edge: how much edge of copper it has and which way that faces, in sides of a cell: the sum of nx nx, nx ny and ny ny along it.
    // face: the sum of nx and of ny: nothing when it has as much edge on the one side as on the other, as a track has
    struct Element { int piece, size; int corner[4]; };  // a piece, or a block of full cells of which `piece` is the first
    struct Part { int piece; double w[4]; };  // how much each corner of a piece counts
    struct Contact { std::vector<Part> parts; double all = 0; std::vector<std::pair<int, double>> share; };  // share: corner and its part of 1
    // The rim of a drilled hole on one layer. The leg or wall in it is a point of its own, the hub.
    // Of a pad that a part is soldered to: the pad is what is `around`, and the hub is the metal on it.
    struct Rim {
        int layer, hub; double siemens, length; Contact around;
        double open = 0;    // of a cut end: how wide it is
        int pad = -1;       // which
        double tie(double sheet) const { return pad >= 0 ? siemens : 1e4 * sheet; }  // from the hub to what all of the rim shares
    };
    struct Joint { int a, b; double siemens; int via, pad; };  // between two rims

    const Board& board;
    const int net;
    const double h;
    Vec origin;
    int nx = 0, ny = 0;  // tiles
    std::vector<unsigned char> level;  // of each tile: layer by layer, row by row
    Material material;
    std::vector<Piece> pieces;
    std::vector<Element> elements;
    struct Tie { int a = -1, b = -1; double part = 0.5; };
    std::vector<Tie> between;  // a corner on the side of a larger cell or block: the two it lies between, and how far from a to b
    std::vector<Contact> contacts;  // of each terminal
    std::vector<Rim> rims;
    std::vector<Joint> joints;
    int corners = 0;

    Conductor(const Board& b, int which, double cell, const std::vector<Terminal>& terminals, std::vector<unsigned char> levels = {}, Team* helpers = nullptr, Material m = {})
        : Conductor(b, which, copper_of(b, which), cell, terminals, std::move(levels), helpers, m) {}
    // `lines`: keep the scan lines, for who wants to know which piece of a cell is where (`piece_at`)
    Conductor(const Board& b, int which, const NetCopper& given, double cell, const std::vector<Terminal>& terminals, std::vector<unsigned char> levels = {}, Team* helpers = nullptr, Material m = {}, bool lines = false)
        : board(b), net(which), h(cell), level(std::move(levels)), material(m), team(helpers ? *helpers : single) {
        const int layers = int(b.layers.size());
        std::vector<std::vector<const Shape*>> on(layers);
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        for (const Copper& c : given.copper) {
            on[c.layer].push_back(&c.shape);
            for (Vec p : c.shape.at) {
                low = {std::min(low.x, p.x - c.shape.r), std::min(low.y, p.y - c.shape.r)};
                high = {std::max(high.x, p.x + c.shape.r), std::max(high.y, p.y + c.shape.r)};
            }
        }
        if (low.x > high.x) throw std::runtime_error("net " + b.nets[net] + " has no copper");
        // the grid starts at a whole number of cells, so that the same copper always falls the same way
        origin = {std::floor(low.x / h - 1e-6) * h, std::floor(low.y / h - 1e-6) * h};
        nx = int(std::ceil((high.x - origin.x) / (kTile * h) + 1e-6)); ny = int(std::ceil((high.y - origin.y) / (kTile * h) + 1e-6));
        if (level.empty()) level.assign(size_t(nx) * ny * layers, 0);
        if (level.size() != size_t(nx) * ny * layers || *std::max_element(level.begin(), level.end()) >= kLevels) throw std::logic_error("levels for another grid");
        std::vector<std::vector<const Shape*>> holes(layers);
        std::vector<Shape> drilled(given.vias.size());
        for (int l = 0; l < layers; l++) {
            holes[l] = given.bare_holes;
            for (int i : given.pads) if (b.pads[i].plated) holes[l].push_back(&b.pads[i].hole);
        }
        for (size_t i = 0; i < given.vias.size(); i++) {
            const Via& v = b.vias[given.vias[i]];
            drilled[i] = {{v.at, v.at}, v.r};
            for (int l = v.from; l <= v.to; l++) holes[l].push_back(&drilled[i]);
        }
        scans.resize(layers);
        scan(on, holes);
        // the holes: a leg or a plated wall joins the layers
        std::vector<Hole> through;
        for (size_t i = 0; i < given.vias.size(); i++) {
            const Via& v = b.vias[given.vias[i]];
            const double wall = material.copper * std::acos(-1.0) * (2 * v.r + b.plating) * b.plating;
            through.push_back({&drilled[i], v.from, v.to, wall, material.copper * b.plating / v.r, given.vias[i], -1});
        }
        for (int i : given.pads) {
            const Pad& p = b.pads[i];
            if (!p.plated || p.layers.empty()) continue;
            const double r = p.hole.r, across = std::acos(-1.0) * r * r + 2 * r * length(p.hole.at[1] - p.hole.at[0]);
            through.push_back({&p.hole, p.layers.front(), p.layers.back(), material.copper * b.legs * across, material.copper * b.legs, -1, i});
        }
        team.split(int64_t(through.size()), 20, [&](int64_t from, int64_t to) {
            for (Hole* q = through.data() + from; q < through.data() + to; q++) for (int l = q->from; l <= q->to; l++) q->rims.push_back(rim_of(l, *q->shape));
        });
        for (Hole& q : through) rims_of(q);
        join_layers(through);
        for (Hole& q : through) if (q.pad >= 0) leg_at.push_back({q.pad, std::move(q.on)});
        for (const Stretch& q : given.straight) {
            const Vec on = (q.b - q.a) * (1 / length(q.b - q.a));
            for (int end : {0, 1}) rims.push_back({q.layer, -1, 0, 1e30, face_of(q.layer, end ? q.b : q.a, end ? on : on * -1.0, q.r), 2 * q.r});
            joints.push_back({int(rims.size()) - 2, int(rims.size()) - 1, material.copper * b.thick[q.layer] * 2 * q.r / length(q.b - q.a), -1, -1});
        }
        if (b.solder > 0) for (const Terminal& t : terminals) for (int p : entered(b, t)) metal_on(p);
        number_corners();
        for (const Terminal& t : terminals) contacts.push_back(contact_of(t));
        if (!lines) for (Layer& l : scans) l.bands = {};  // nobody asks where copper is any more, and they take more room than the cells
        make_blocks();
        if (!lines) scans = {};
    }

    // amps[s][t]: into the copper at terminal t in state s
    // `tries`: so many currents of our own go through all terminals as well. They show doubt() what matters to a terminal that
    // carries little.
    std::vector<State> solve(const std::vector<Terminal>& terminals, const std::vector<std::vector<double>>& amps, Sparse& solver, int tries = 0) {
        const int asked = int(amps.size()), states = asked + tries;
        // which copper is joined to which, and does every part get back what it gives
        std::vector<int> group(corners);
        std::iota(group.begin(), group.end(), 0);
        const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
        const auto join = [&](int a, int b) { a = root(a); b = root(b); group[std::max(a, b)] = std::min(a, b); };
        std::vector<char> active(corners, 0);
        for (const Element& e : elements) for (int c = 0; c < 4; c++) { active[e.corner[c]] = 1; join(e.corner[0], e.corner[c]); }
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) { active[i] = 0; join(i, between[i].a); }
        for (const Rim& r : rims) { active[r.hub] = 1; for (const auto& [i, w] : r.around.share) join(i, r.hub); }
        for (const Joint& j : joints) join(rims[j.a].hub, rims[j.b].hub);
        // Where the current of each terminal enters. Pads of one pin can lie on copper that nothing joins, such as a leg that
        // was left out of the ground plane. Then it enters where most other pins are.
        std::vector<int> pins_on(corners, 0);
        std::vector<int> parts_of;
        for (const Contact& c : contacts) {
            parts_of.clear();
            for (const auto& [i, w] : c.share) if (std::find(parts_of.begin(), parts_of.end(), root(i)) == parts_of.end()) parts_of.push_back(root(i));
            for (int p : parts_of) pins_on[p]++;
        }
        way.assign(terminals.size(), {});
        std::vector<int> fixed;  // one corner of each part is 0 V
        std::vector<char> used(corners, 0);
        part.assign(terminals.size(), 0);
        alone.clear();
        for (size_t t = 0; t < terminals.size(); t++) {
            const auto& share = contacts[t].share;
            part[t] = root(share[0].first);
            for (const auto& [i, w] : share) if (pins_on[root(i)] > pins_on[part[t]]) part[t] = root(i);
            double all = 0;
            for (const auto& [i, w] : share) if (root(i) == part[t]) { way[t].push_back({i, w}); all += w; }
            for (auto& [i, w] : way[t]) w /= all;
            if (way[t].size() < share.size()) alone.push_back(terminals[t].name);
            // the corner that counts most, so one with copper all round. One at the edge could hang on next to nothing.
            if (!used[part[t]]) {
                used[part[t]] = 1;
                fixed.push_back(std::max_element(way[t].begin(), way[t].end(), [](const auto& x, const auto& y) { return x.second < y.second; })->first);
            }
        }
        for (const auto& now : amps)
            for (int f : fixed) {
                double sum = 0, size = 0;
                std::string names;
                for (size_t t = 0; t < terminals.size(); t++)
                    if (part[t] == root(f)) { sum += now[t]; size += std::abs(now[t]); if (now[t] != 0) names += (names.empty() ? "" : ", ") + terminals[t].name; }
                if (std::abs(sum) > 1e-6 * size + 1e-15 && fixed.size() == 1)
                    throw std::runtime_error("the currents into " + board.nets[net] + " don't add up to zero: " + std::to_string(sum) + " A is left over");
                if (std::abs(sum) > 1e-6 * size + 1e-15) throw std::runtime_error("no copper joins these pins to the rest of " + board.nets[net] + ", yet their currents don't add up to zero: " + names);
            }
        // our own: 1 A into one half of the terminals of each part and out of the other half, drawn by lot
        std::vector<std::vector<double>> loads = amps;
        uint64_t dice = 1;
        for (int k = 0; k < tries; k++) {
            loads.emplace_back(terminals.size(), 0.0);
            for (int f : fixed) {
                std::vector<int> in;
                for (size_t t = 0; t < terminals.size(); t++) if (part[t] == root(f)) in.push_back(int(t));
                for (size_t i = in.size(); i > 1; i--) { dice ^= dice << 13; dice ^= dice >> 7; dice ^= dice << 17; std::swap(in[i - 1], in[dice % i]); }
                for (size_t i = 0; i + 1 < in.size(); i += 2) { loads.back()[in[i]] = 1; loads.back()[in[i + 1]] = -1; }
            }
        }
        // the equations, without the parts where nothing flows and without the fixed corners
        unknown.assign(corners, -1);
        n = 0;
        for (int i = 0; i < corners; i++) if (active[i] && used[root(i)]) unknown[i] = 0;
        for (int f : fixed) unknown[f] = -1;
        for (int i = 0; i < corners; i++) if (unknown[i] == 0) unknown[i] = n++;
        std::vector<char> live(corners);  // on a part where something flows
        for (int i = 0; i < corners; i++) live[i] = used[root(i)];
        const Moments full{1, 0.5, 0.5, 1. / 3, 1. / 3};
        constexpr int kShare = 8000, kHoles = 200;  // pieces of work: always the same, however many threads there are
        const int shares_of_elements = int(elements.size()) / kShare + 1, shares_of_rims = int(rims.size()) / kHoles + 1;
        std::vector<Entries> given(shares_of_elements + shares_of_rims + 1);
        const auto some_elements = [&](int share, Entries& e) {
          e.reserve(11 * (std::min(elements.size(), size_t(share + 1) * kShare) - size_t(share) * kShare));  // 10 for a plain cell, more where corners hang between others
          std::vector<std::pair<int, double>> parts[4];
          double k_[4][4];
          for (size_t at = size_t(share) * kShare, end = std::min(elements.size(), at + kShare); at < end; at++) {
            const Element& q = elements[at];
            const Piece& p = pieces[q.piece];
            if (!live[q.corner[0]]) continue;
            stiffness(q.size > 1 ? full : p.m, material.copper * board.thick[p.layer], k_);
            bool plain = true;
            for (int i = 0; i < 4; i++) plain = plain && between[q.corner[i]].a < 0;
            if (plain) {
                for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) e.add(unknown[q.corner[i]], unknown[q.corner[j]], k_[i][j]);
                continue;
            }
            for (int i = 0; i < 4; i++) { parts[i].clear(); spread(q.corner[i], 1, parts[i]); }
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (const auto& [a, u] : parts[i]) for (const auto& [b, v] : parts[j])
                if (unknown[a] >= unknown[b]) e.add(unknown[a], unknown[b], (i <= j ? k_[i][j] : k_[j][i]) * u * v);
          }
        };
        const auto some_rims = [&](int share, Entries& e) {
          std::vector<std::pair<int, double>> parts[1];
          for (size_t at = size_t(share) * kHoles, end = std::min(rims.size(), at + kHoles); at < end; at++) {
            const Rim& r = rims[at];
            if (!live[r.hub]) continue;
            // Round the rim the copper feels the leg inside: a field across the hole goes through it as through a disc of
            // its conductance. What all of the rim shares goes straight to the hub.
            for (const Part& p : r.around.parts) {
                double all = 0;
                for (double w : p.w) all += w;
                parts[0].clear();
                for (int i = 0; i < 4; i++) spread(pieces[p.piece].corner[i], p.w[i], parts[0]);
                for (const auto& [a, u] : parts[0]) for (const auto& [b, v] : parts[0])
                    if (unknown[a] >= unknown[b]) e.add(unknown[a], unknown[b], r.siemens / r.around.all * u * v / all);
            }
            const double tie = r.tie(material.copper * board.thick[r.layer]);
            const auto& c = r.around.share;
            for (size_t x = 0; x < c.size(); x++) {
                for (size_t y = x; y < c.size() && r.pad < 0; y++) e.add(unknown[c[x].first], unknown[c[y].first], (tie - r.siemens) * c[x].second * c[y].second);
                e.add(unknown[c[x].first], unknown[r.hub], -tie * c[x].second);
            }
            e.add(unknown[r.hub], unknown[r.hub], tie);
          }
        };
        team.run(int(given.size()) - 1, [&](int k) { if (k < shares_of_elements) some_elements(k, given[k]); else some_rims(k - shares_of_elements, given[k]); });
        for (const Joint& j : joints) {
            Entries& e = given.back();
            const int x = rims[j.a].hub, y = rims[j.b].hub;
            if (!live[x]) continue;
            e.add(unknown[x], unknown[x], j.siemens); e.add(unknown[y], unknown[y], j.siemens); e.add(unknown[x], unknown[y], -j.siemens);
        }
        Symmetric a;
        std::vector<float> map;
        team.run(2, [&](int which) { if (which == 0) a = matrix_of(given, n); else map = map_of(unknown, n); });
        std::vector<double> x(size_t(n) * states, 0.0);
        for (int s = 0; s < states; s++)
            for (size_t t = 0; t < terminals.size(); t++)
                for (const auto& [i, w] : way[t]) if (unknown[i] >= 0) x[size_t(s) * n + unknown[i]] += loads[s][t] * w;
        if (n) { 
            solver.analyse(a, map);
            // the factor, and half as much again for what is passed on while it is made
            if (12.0 * double(solver.entries()) + kBytesOfCell * double(elements.size()) > most_bytes) throw TooLarge("equations");
            solver.factor(a);  solver.solve(x.data(), states); }
        std::vector<State> out(asked);
        volts.assign(states, {});
        team.run(states, [&](int s) { volts[s] = everywhere(x.data() + size_t(s) * n); });
        for (int s = 0; s < asked; s++) {
            for (size_t t = 0; t < terminals.size(); t++) {
                double v = 0;
                for (const auto& [i, w] : way[t]) v += w * volts[s][i];
                out[s].volts.push_back(v);
                out[s].heat += v * amps[s][t];
            }
            // The heat once more, from the voltages in every bit of copper. It has to be the power that goes in.
            const std::vector<double>& u = volts[s];
            std::vector<double> sums(shares_of_elements, 0.0);
            team.run(shares_of_elements, [&](int share) {
                double k_[4][4], sum = 0;
                for (size_t at = size_t(share) * kShare, end = std::min(elements.size(), at + kShare); at < end; at++) {
                    const Element& q = elements[at];
                    const Piece& p = pieces[q.piece];
                    if (!live[q.corner[0]]) continue;
                    stiffness(q.size > 1 ? full : p.m, material.copper * board.thick[p.layer], k_);
                    const double d[4] = {0, u[q.corner[1]] - u[q.corner[0]], u[q.corner[2]] - u[q.corner[0]], u[q.corner[3]] - u[q.corner[0]]};
                    for (int i = 1; i < 4; i++) for (int j = i; j < 4; j++) sum += (i == j ? 1 : 2) * k_[i][j] * d[i] * d[j];
                }
                sums[share] = sum;
            });
            double burnt = std::accumulate(sums.begin(), sums.end(), 0.0);
            for (const Rim& r : rims) {
                if (!live[r.hub]) continue;
                double mean = 0;
                for (const auto& [i, w] : r.around.share) mean += w * (u[i] - u[r.hub]);
                burnt += (r.tie(material.copper * board.thick[r.layer]) - r.siemens) * mean * mean;
                for (const Part& p : r.around.parts) {
                    double sum = 0, all = 0;
                    for (int i = 0; i < 4; i++) { sum += p.w[i] * (u[pieces[p.piece].corner[i]] - u[r.hub]); all += p.w[i]; }
                    burnt += r.siemens / r.around.all * sum * sum / all;
                }
            }
            for (const Joint& j : joints) if (live[rims[j.a].hub]) burnt += j.siemens * std::pow(u[rims[j.a].hub] - u[rims[j.b].hub], 2);
            const double gap = std::abs(burnt - out[s].heat) / std::max(std::abs(out[s].heat), 1e-300);
            mismatch = std::max(mismatch, gap);
            if (out[s].heat != 0 && !(gap < 1e-6)) throw std::runtime_error("the heat in the copper of " + board.nets[net] + " isn't the power that goes in");
            for (size_t t = terminals.size(); t-- > 0;) {  // against the first terminal of the same part
                size_t first = 0;
                while (part[first] != part[t]) first++;
                out[s].volts[t] -= out[s].volts[first];
            }
        }
        return out;
    }

    // after solve(): one corner where the current of a terminal enters, and its volts as `volts` has them: those that solve() gives are against another pin
    int corner_of(size_t terminal) const { return way[terminal][0].first; }
    double level_of(size_t terminal, size_t state) const { double v = 0; for (const auto& [i, w] : way[terminal]) v += w * volts[state][i]; return v; }
    std::vector<int> firsts() const {  // after solve(): for each terminal the first one on the same part of the copper
        std::vector<int> f;
        for (size_t t = 0; t < part.size(); t++) f.push_back(int(std::find(part.begin(), part.end(), part[t]) - part.begin()));
        return f;
    }
    std::vector<double> everywhere(const double* x) const {  // from the unknowns to all corners
        std::vector<double> v(corners, 0.0);
        std::vector<std::pair<int, double>> made_of;
        for (int i = 0; i < corners; i++) if (unknown[i] >= 0) v[i] = x[unknown[i]];
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) {
            made_of.clear();
            spread(i, 1, made_of);
            for (const auto& [a, u] : made_of) v[i] += u * v[a];
        }
        return v;
    }

    // After doubt(), with the solver as solve() left it: how much each tile can shift the voltage at this terminal in that
    // state, a part of the largest. What matters is where the state's own current meets a current from here to 0 V.
    std::vector<std::vector<double>> shifts(const std::vector<State>& states, const std::vector<std::pair<int, int>>& at, Sparse& solver) const {
        std::vector<double> x(size_t(n) * at.size(), 0.0);
        for (size_t k = 0; k < at.size(); k++) {
            const int t = at[k].second;
            int first = 0;
            while (part[first] != part[t]) first++;
            for (const auto& [i, w] : way[t]) if (unknown[i] >= 0) x[k * n + unknown[i]] += w;
            for (const auto& [i, w] : way[first]) if (unknown[i] >= 0) x[k * n + unknown[i]] -= w;
        }
        solver.solve(x.data(), int(at.size()));
        std::vector<std::vector<double>> out(at.size());
        team.run(int(at.size()), [&](int k) {
            out[k] = missed(everywhere(x.data() + size_t(k) * n));
            const int s = at[k].first;
            const double all = spread_of(states[s]);
            for (size_t i = 0; i < out[k].size(); i++) out[k][i] = std::sqrt(out[k][i] * miss[s][i]) / all;
        });
        return out;
    }

    // Where every unknown lies, in cells of level 0.
    std::vector<float> map_of(const std::vector<int>& unknown, int n) const {
        std::vector<float> map(size_t(n) * 2);
        const auto put = [&](int corner, double x, double y) { if (const int i = unknown[corner]; i >= 0) { map[2 * size_t(i)] = float(x); map[2 * size_t(i) + 1] = float(y); } };
        for (const Piece& p : pieces) for (int q = 0; q < 4; q++) put(p.corner[q], std::ldexp(p.x + (q & 1), -p.level), std::ldexp(p.y + (q >> 1), -p.level));
        for (const Rim& r : rims) { const Piece& p = pieces[r.around.parts[0].piece]; put(r.hub, std::ldexp(p.x, -p.level), std::ldexp(p.y, -p.level)); }
        return map;
    }

    // Where copper narrower than a cell turns, branches or ends, one cell can hold all of it, and nothing the solver looks at
    // afterwards shows what happens there. So the cells there have to be as small as the copper is wide from the start. A
    // straight track is right in cells of any size. Gives the levels to begin with.
    std::vector<unsigned char> narrow_places() const {
        std::vector<unsigned char> want = level;
        std::vector<std::array<float, 3>> edge(corners, std::array<float, 3>{});
        for (const Element& e : elements) if (const Piece& p = pieces[e.piece]; e.size == 1 && p.edge[0] + p.edge[2] > 0)
            for (int c : e.corner) for (int k = 0; k < 3; k++) edge[c][k] += p.edge[k] * float(h / (1 << p.level));
        for (const Element& e : elements) {
            const Piece& p = pieces[e.piece];
            if (e.size > 1) continue;
            const double both = (p.edge[0] + p.edge[2] - std::hypot(p.face[0], p.face[1])) / 2;  // so much edge has another across from it
            if (both >= kHides && p.m.a >= kNarrow * both) {  // edges across from each other with much copper: a slit that begins and ends in one cell
                unsigned char& l = want[tile_of(e)];
                l = std::max<unsigned char>(l, std::min(p.level + 1, kLevels - 3));
            }
            if (both < 0.1 || p.m.a >= kNarrow * both) continue;
            bool turns = false;
            for (int c : e.corner) {
                const double x = edge[c][0], y = edge[c][2], z = edge[c][1], all = x + y;
                turns = turns || (all - std::sqrt((x - y) * (x - y) + 4 * z * z)) / 2 > kTurns * all;
            }
            if (!turns) continue;
            const int more = int(std::ceil(std::log2(kNarrow * both / std::max(p.m.a, 1e-6))));
            unsigned char& l = want[tile_of(e)];
            l = std::max<unsigned char>(l, std::min(p.level + more, kLevels - 3));
        }
        return want;
    }

    // Copper is seen on lines, and between two edges of an area that are closer together than from one line to the next it can fall between them: then it is taken as cut, no current is seen to flow there,
    // and nothing that is looked at afterwards shows it. So where an area is that narrow the cells start so small that lines do cross it. (Of tracks the solver knows how wide they are.)
    void thin_copper(const NetCopper& given, std::vector<unsigned char>& want) const {
        const double thin = kThin * h / kLines, far = 2 * thin;
        const auto bucket = [&](double v) { return (long long)std::floor(v / far); };
        const auto key = [](long long x, long long y) { return x * 0x100000001b3LL + y; };
        using Marks = std::vector<std::pair<size_t, unsigned char>>;  // tiles, and the level they need at least
        const auto mark = [&](Marks& to, int layer, Vec p, Vec q, double wide) {
            const int l = std::clamp(int(std::ceil(std::log2(1.4 * thin / std::max(wide, 1e-4)))), 1, 3);  // so that a line crosses it, with some to spare. Under 0.01 mm it is no copper that anybody can make
            const Vec low{std::min(p.x, q.x) - thin, std::min(p.y, q.y) - thin}, high{std::max(p.x, q.x) + thin, std::max(p.y, q.y) + thin};
            for (Vec v : {low, high, Vec{low.x, high.y}, Vec{high.x, low.y}}) if (const std::pair<size_t, unsigned char> one{tile_at(layer, v), l}; to.empty() || to.back() != one) to.push_back(one);
        };
        const auto keep = [&](const Marks& from) { for (const auto& [t, l] : from) want[t] = std::max(want[t], l); };
        Marks here;
        // what a drill leaves between its hole and an edge
        for (const Shape* hole : given.bare_holes) for (const Copper& c : given.copper) {
            const std::vector<Vec>& at = c.shape.at;
            for (Vec m : {hole->at[0], hole->at.back()}) for (size_t i = 0; i < (at.size() == 2 ? 1 : at.size()); i++) {
                const Vec a = at[i], d = at[i + 1 < at.size() ? i + 1 : 0] - a, u = m - a;
                const double l = length(d), t = l > 0 ? std::clamp((u.x * d.x + u.y * d.y) / (l * l), 0.0, 1.0) : 0, away = length(u - d * t);
                const double wide = at.size() == 2 ? c.shape.r - away - hole->r : away - hole->r;
                if (!(std::abs(wide) < thin) || !(wide > 1e-4) || away < 1e-9) continue;
                const Vec out = (u - d * t) * (1 / away) * (at.size() == 2 ? 1.0 : -1.0);  // from the middle of the hole to the edge nearby
                mark(here, c.layer, m + out * hole->r, m + out * (hole->r + wide), wide);
            }
        }
        keep(here);
        std::vector<std::pair<long long, int>> corner;
        std::vector<double> way;
        std::vector<std::array<double, 4>> side_of;
        std::mutex one_by_one;
        for (const Copper& c : given.copper) {
            const std::vector<Vec>& at = c.shape.at;
            const int n = int(at.size());
            if (n < 4) continue;
            double area = 0;
            corner.clear(); way.assign(1, 0.0);
            for (int i = 0; i < n; i++) {
                const Vec a = at[i], b = at[i + 1 < n ? i + 1 : 0];
                area += a.x * b.y - a.y * b.x;
                way.push_back(way.back() + length(b - a));
                corner.push_back({key(bucket(a.x), bucket(a.y)), i});
            }
            std::sort(corner.begin(), corner.end());
            std::vector<std::atomic<char>> slit(n);  // of each side: is the gap beside it that narrow?
            // KiCad ties each hole in an area to its outline by a bridge of no width, there and back: no edge of the copper
            side_of.clear();
            for (int i = 0; i < n; i++) { const Vec a = at[i], b = at[i + 1 < n ? i + 1 : 0]; side_of.push_back({a.x, a.y, b.x, b.y}); }
            const auto sides = side_of;
            std::sort(side_of.begin(), side_of.end());
            const auto bridge = [&](int i) { return std::binary_search(side_of.begin(), side_of.end(), std::array<double, 4>{sides[i][2], sides[i][3], sides[i][0], sides[i][1]}); };
            const auto look = [&](Marks& to, int side, Vec a, Vec d, double l, long long k, bool gaps) {
                for (auto it = std::lower_bound(corner.begin(), corner.end(), std::pair<long long, int>{k, -1}); it != corner.end() && it->first == k; ++it) {
                    const Vec p = at[it->second], u = p - a;
                    const double aside = (d.x * u.y - d.y * u.x) / l * ((area > 0) != gaps ? 1 : -1);  // more than 0: on the side where the copper is, or the gap
                    if (!(aside > 1e-4) || aside >= (gaps ? thin : far)) continue;
                    const double t = std::clamp((u.x * d.x + u.y * d.y) / (l * l), 0.0, 1.0), wide = length(u - d * t);
                    if (wide >= (gaps ? thin : far)) continue;
                    const double round = std::abs(way[it->second] - (way[side] + t * l)), along = std::min(round, way[n] - round);
                    if (wide > along / 2) continue;  // the same edge a little further on, round a bend
                    const int at_p = it->second, before_p = at_p ? at_p - 1 : n - 1;
                    if (gaps) { slit[side] = 1; slit[at_p] = 1; slit[before_p] = 1; continue; }
                    if (wide >= thin && !slit[side] && !slit[at_p] && !slit[before_p]) continue;
                    mark(to, c.layer, p, a + d * t, wide);
                    // two long sides close together have no corner between their ends: along both that begin here, for as long as they stay that near
                    for (const Vec end : {at[at_p + 1 < n ? at_p + 1 : 0], at[before_p]}) if (const double whole = length(end - p); whole > thin) for (double x = tile() / 4; x < whole; x += tile() / 4) {
                        const Vec q = p + (end - p) * (x / whole), v = q - a;
                        const double u2 = std::clamp((v.x * d.x + v.y * d.y) / (l * l), 0.0, 1.0), apart = length(v - d * u2);
                        if (apart >= far) break;
                        mark(to, c.layer, q, a + d * u2, apart);
                    }
                }
            };
            for (bool gaps : {true, false}) team.split(n, 400, [&](int64_t begin, int64_t end) {
              Marks mine;
              for (int i = int(begin); i < end; i++) {
                const Vec a = at[i], b = at[i + 1 < n ? i + 1 : 0], d = b - a;
                const double l = length(d);
                if (!(l > 1e-9) || bridge(i)) continue;
                const auto [x0, x1] = std::minmax(a.x, b.x);
                for (long long x = bucket(x0 - far), e = bucket(x1 + far); x <= e; x++) {  // column by column, only what is near the side
                    double lo = std::min(a.y, b.y), hi = std::max(a.y, b.y);
                    if (std::abs(d.x) > 1e-9) {
                        const double p = std::clamp((double(x - 1) * far - a.x) / d.x, 0.0, 1.0), q = std::clamp((double(x + 2) * far - a.x) / d.x, 0.0, 1.0);
                        const auto [low, high] = std::minmax({a.y + p * d.y, a.y + q * d.y});
                        lo = low; hi = high;
                    }
                    for (long long y = bucket(lo - far), f = bucket(hi + far); y <= f; y++) look(mine, i, a, d, l, key(x, y), gaps);
                }
              }
              if (!mine.empty()) { std::lock_guard hold(one_by_one); keep(mine); }
            });
        }
    }

    // The tile that a place lies in, and the level at which its cells are no larger than `size`.
    size_t tile_at(int layer, Vec at) const { return (size_t(layer) * ny + size_t(std::clamp(int((at.y - origin.y) / tile()), 0, ny - 1))) * nx + size_t(std::clamp(int((at.x - origin.x) / tile()), 0, nx - 1)); }
    int level_for(double size) const { return std::clamp(int(std::ceil(std::log2(h / size) - 1e-9)), 0, kLevels - 2); }

    // After solve(): how much each tile adds to the error, as a part of all the heat, in the state where that is largest.
    // Where the slope of the voltage jumps from cell to cell, the cells are too coarse for what happens there; in a straight
    // track it doesn't, however narrow (Zienkiewicz and Zhu, 1987).
    // `judged`: so many of the states say where cells get smaller. The rest only rides along, and how far off those are isn't estimated.
    std::vector<double> doubt(const std::vector<State>& states, size_t judged) {
        const size_t asked = states.size(), tiles = level.size();
        team.run(2, [&](int which) { if (which == 0) find_early(); else find_seams(); });
        miss.assign(volts.size(), {});
        std::vector<int> which;
        for (int s = 0; s < int(volts.size()); s++) if (size_t(s) >= asked || (size_t(s) < judged && states[s].heat > 0)) which.push_back(s);
        const int each = elements.size() > 30000 && team.size() > 2 ? 2 : 4;  // four are the least work, but in a large net somebody is always waiting for them
        team.run(int(which.size() + each - 1) / each, [&](int i) {
            const int* s = which.data() + each * i;
            const auto of = [&](auto... k) { missed<sizeof...(k)>({&volts[s[k]]...}, {&miss[s[k]]...}); };
            switch (std::min(each, int(which.size()) - each * i)) { case 1: of(0); break; case 2: of(0, 1); break; case 3: of(0, 1, 2); break; default: of(0, 1, 2, 3); }
        });
        std::vector<double> most(tiles, 0.0), tried;
        off.assign(asked, 0.0);
        pin.assign(tiles, 0.0);
        for (size_t s = asked; s < miss.size(); s++) { tried.resize(tiles, 0.0); for (size_t i = 0; i < tiles; i++) tried[i] += miss[s][i] / double(miss.size() - asked); }
        for (size_t s = 0; s < asked; s++) {
            if (miss[s].empty()) continue;
            for (size_t i = 0; i < tiles; i++) { most[i] = std::max(most[i], miss[s][i] / states[s].heat); off[s] += miss[s][i] / states[s].heat; }
            if (const double all = spread_of(states[s]); all > 0 && !tried.empty())
                for (size_t i = 0; i < tiles; i++) pin[i] = std::max(pin[i], std::sqrt(miss[s][i] * tried[i]) / all);
        }
        return most;
    }
    static double spread_of(const State& s) { const auto [low, high] = std::minmax_element(s.volts.begin(), s.volts.end()); return *high - *low; }
    // Places where copper is joined up to a cell too early. A corner of a cell is one point for all copper that is joined
    // there. Where a slit ends inside a cell, or a track turns back within one, the cells before it hold two pieces, one on
    // each side, and both share that corner already: the current goes straight from one to the other, and the way round
    // the end of the slit is missed. The cells there see no slope at all, so it has to be looked for.
    void find_early() {
        early.clear();
        std::vector<char> near(corners, 0);
        const auto cut = [&](const Element& e) { return e.size == 1 && pieces[e.piece].m.a < 1 - 1e-6; };
        for (const Element& e : elements) if (cut(e)) for (int c : e.corner) near[c] = 1;
        // corners that hang at the same place between the same two are one point as well
        std::vector<int> same(corners);
        std::iota(same.begin(), same.end(), 0);
        std::vector<int> hang;
        for (int i = 0; i < corners; i++) if (near[i] && between[i].a >= 0) hang.push_back(i);
        const auto place = [&](int i) { const Tie& t = between[i]; return t.a < t.b ? std::tuple(t.a, t.b, t.part) : std::tuple(t.b, t.a, 1 - t.part); };
        std::sort(hang.begin(), hang.end(), [&](int i, int j) { return place(i) < place(j); });
        for (size_t k = 1; k < hang.size(); k++) if (place(hang[k]) == place(hang[k - 1])) same[hang[k]] = same[hang[k - 1]];
        std::vector<int> first(corners, -1), next(4 * elements.size(), -1), here;
        for (size_t i = 0; i < elements.size(); i++) for (int c = 0; c < 4; c++) if (const int n = same[elements[i].corner[c]]; near[elements[i].corner[c]]) { next[4 * i + c] = first[n]; first[n] = int(4 * i + c); }
        for (int n = 0; n < corners; n++) {
            here.clear();
            for (int k = first[n]; k >= 0; k = next[k]) here.push_back(k);
            for (size_t x = 0; x < here.size(); x++) for (size_t y = x + 1; y < here.size(); y++) {
                const Element &p = elements[here[x] / 4], &q = elements[here[y] / 4];
                const int i = here[x] % 4, j = here[y] % 4, way = i ^ j;
                if (way == 3 || p.size > 1 || q.size > 1 || pieces[p.piece].level != pieces[q.piece].level || !(cut(p) || cut(q))) continue;
                // two in one cell, or side by side without copper across that side: then its other end isn't one point
                if (way && same[p.corner[i ^ 3 ^ way]] == same[q.corner[j ^ 3 ^ way]]) continue;
                early.push_back({here[x], here[y], -1});
                for (int k : here) if (k != here[x] && k != here[y]) early.back().beyond = k / 4;
            }
        }
    }
    // Where small cells lie against a large one that is cut by an edge. They hang on two of its corners and have no corner in
    // common with it, so nobody would compare its slope with theirs. A whole bend can hide in such a cell.
    void find_seams() {
        seams.clear();
        std::vector<char> parent(corners, 0);
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) parent[between[i].a] = parent[between[i].b] = 1;
        std::vector<std::tuple<int, int, int>> large;  // the two corners of a side, and the element
        static constexpr int side[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};
        const auto ends = [](int a, int b) { return std::pair(std::min(a, b), std::max(a, b)); };
        for (size_t i = 0; i < elements.size(); i++) if (elements[i].size == 1 && pieces[elements[i].piece].m.a < 1 - 1e-6)
            for (const auto& [x, y] : side) if (const int a = elements[i].corner[x], b = elements[i].corner[y]; parent[a] && parent[b]) large.push_back({std::min(a, b), std::max(a, b), int(i)});
        std::sort(large.begin(), large.end());
        for (size_t i = 0; i < elements.size(); i++) for (int k = 0; k < 4; k++) {
            const int a = elements[i].corner[side[k][0]], b = elements[i].corner[side[k][1]];
            if (between[a].a < 0 && between[b].a < 0) continue;
            const auto on = between[a].a >= 0 ? ends(between[a].a, between[a].b) : ends(between[b].a, between[b].b);
            const auto lies = [&](int c) { return c == on.first || c == on.second || (between[c].a >= 0 && ends(between[c].a, between[c].b) == on); };
            if (!lies(a) || !lies(b)) continue;
            for (auto at = std::lower_bound(large.begin(), large.end(), std::tuple(on.first, on.second, -1)); at != large.end() && std::get<0>(*at) == on.first && std::get<1>(*at) == on.second; ++at)
                if (std::get<2>(*at) != int(i)) seams.push_back({int(i), std::get<2>(*at), k < 2});
        }
    }
    std::vector<double> missed(const std::vector<double>& u) const { std::vector<double> one; missed<1>({&u}, {&one}); return one; }
    // For several states at once: what hangs on the copper is the same for all of them. Each comes out as it would by itself.
    template <int kAll> void missed(const std::array<const std::vector<double>*, kAll>& volts_of, const std::array<std::vector<double>*, kAll>& to) const {
        using All = std::array<double, kAll>;
        struct Slope { All x{}, y{}; };
        std::vector<All> u(corners), now(level.size(), All{});
        for (int s = 0; s < kAll; s++) { const double* from = volts_of[s]->data(); for (int i = 0; i < corners; i++) u[i][s] = from[i]; }
        std::vector<double> weight(corners, 0.0);
        std::vector<Slope> slope(elements.size()), mean(corners);
        const auto share = [&](const Element& e, double (&w)[4]) {  // of each corner, at the middle of the copper; returns mm2
            const Piece& p = pieces[e.piece];
            const double x = e.size > 1 ? 0.5 : p.m.x / p.m.a, y = e.size > 1 ? 0.5 : p.m.y / p.m.a, side = e.size * h / (1 << p.level);
            w[0] = (1 - x) * (1 - y); w[1] = x * (1 - y); w[2] = (1 - x) * y; w[3] = x * y;
            return (e.size > 1 ? 1 : p.m.a) * side * side;
        };
        double w[4];
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const double area = share(e, w), side = e.size * h / (1 << pieces[e.piece].level), low = w[0] + w[1], high = w[2] + w[3], left = w[0] + w[2], right = w[1] + w[3];
            const int* c = e.corner;
            const All &a = u[c[0]], &b = u[c[1]], &d = u[c[2]], &f = u[c[3]];
            Slope& g = slope[i];
            for (int s = 0; s < kAll; s++) { g.x[s] = ((b[s] - a[s]) * low + (f[s] - d[s]) * high) / side; g.y[s] = ((d[s] - a[s]) * left + (f[s] - b[s]) * right) / side; }
            for (int k = 0; k < 4; k++) {
                const double part = w[k] * area;
                Slope& m = mean[c[k]];
                for (int s = 0; s < kAll; s++) { m.x[s] += g.x[s] * part; m.y[s] += g.y[s] * part; }
                weight[c[k]] += part;
            }
        }
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const Piece& p = pieces[e.piece];
            const double area = share(e, w), most = material.copper * board.thick[p.layer] * area;
            Slope around{};
            for (int k = 0; k < 4; k++) if (weight[e.corner[k]] > 0) {
                const double part = w[k] / weight[e.corner[k]];
                const Slope& m = mean[e.corner[k]];
                for (int s = 0; s < kAll; s++) { around.x[s] += m.x[s] * part; around.y[s] += m.y[s] * part; }
            }
            All& tile = now[tile_of(e)];
            for (int s = 0; s < kAll; s++) { const double x = slope[i].x[s] - around.x[s], y = slope[i].y[s] - around.y[s]; tile[s] += most * (x * x + y * y); }
        }
        // Under the metal of a part the solder takes what the copper has on average in a cell. What it varies by within one, over the resistance of the solder
        // there, is missed: that shows how the current crowds at the edge of the pad, also where one cell holds all of that.
        std::vector<float> solder(pieces.size(), 0.0f);  // siemens
        for (const Rim& r : rims) if (r.pad >= 0) for (const Part& q : r.around.parts) solder[q.piece] += float(r.siemens / r.around.all * (q.w[0] + q.w[1] + q.w[2] + q.w[3]));
        for (size_t i = 0; i < elements.size(); i++) if (const Element& e = elements[i]; e.size == 1 && solder[e.piece] > 0) {
            const double side = h / (1 << pieces[e.piece].level);
            All& tile = now[tile_of(e)];
            for (int s = 0; s < kAll; s++) { const double x = slope[i].x[s], y = slope[i].y[s]; tile[s] += solder[e.piece] * (x * x + y * y) * side * side / 12; }
        }
        // No current goes through an edge of copper. Where that of a cell runs straight at one, there is a hole or a slit in it that
        // it doesn't feel, and its neighbours may all have the same, so their slopes agree. A round hole and a crack in a large
        // plate take as much heat again as the square of the edge that the current meets, over 4. The edge of all that
        // touch at a corner counts together: a hole can lie in four of them.
        // Through the wall of a hole and through a cut end it does go: that much isn't missed.
        // Where a long slit ends in a cell, the bit of it in there costs as much heat as a disc round its end has with that radius (a crack that grows): 1.8 times its length
        // times the side of the cell. It has two edges, so what lies around counts for at most 3.6 sides.
        constexpr double kTip = 3.6;
        std::vector<std::array<float, kAll>> passes(pieces.size(), std::array<float, kAll>{});  // the slope that belongs to it
        std::vector<All> into(rims.size());  // of each hole: what the copper round it is above it
        for (size_t k = 0; k < rims.size(); k++) if (const Rim& r = rims[k]; r.pad < 0) {
            All in{};
            for (const auto& [i, w] : r.around.share) for (int s = 0; s < kAll; s++) in[s] += w * (u[i][s] - u[r.hub][s]);
            into[k] = in;
            for (int s = 0; s < kAll; s++) {
                const float through = float(std::abs(1e4 * in[s]) / (r.open > 0 ? r.open : r.length));
                for (const Part& q : r.around.parts) passes[q.piece][s] = std::max(passes[q.piece][s], through);
            }
        }
        std::vector<std::array<float, 3>> edge(corners, std::array<float, 3>{});
        for (const Element& e : elements) if (e.size == 1) if (const Piece& p = pieces[e.piece]; p.edge[0] + p.edge[2] > 0)
            for (int c : e.corner) for (int k = 0; k < 3; k++) edge[c][k] += p.edge[k] * float(h / (1 << p.level));
        for (size_t i = 0; i < elements.size(); i++) {
            const Element& e = elements[i];
            const Piece& p = pieces[e.piece];
            if (e.size > 1 || !(p.edge[0] + p.edge[2] > 0)) continue;
            const double side = h / (1 << p.level);
            for (int s = 0; s < kAll; s++) {
                const Vec g{slope[i].x[s], slope[i].y[s]};
                const double all = g.x * g.x + g.y * g.y, pass = passes[e.piece][s];
                if (!(all > 0)) continue;
                const auto meets = [&](const float* q) {
                    const double left = std::sqrt(std::max(0.0, g.x * g.x * q[0] + 2 * g.x * g.y * q[1] + g.y * g.y * q[2])) - pass * std::sqrt(q[0] + q[2]);
                    return left > 0 ? left * left : 0;
                };
                double around = 0;
                for (int c : e.corner) around = std::max(around, meets(edge[c].data()));
                now[tile_of(e)][s] += material.copper * board.thick[p.layer] * meets(p.edge) * side * std::min(around, kTip * side * all) / (4 * all);
            }
        }
        for (const Seam& m : seams) {  // what goes through the side by the one, and by the other; a third makes it as large as what a bent slope misses
            const Element &a = elements[m.small], &b = elements[m.large];
            const double large = h / (1 << pieces[b.piece].level), small = a.size * h / (1 << pieces[a.piece].level) * (a.size > 1 ? 1 : pieces[a.piece].m.a);
            for (int s = 0; s < kAll; s++) {
                const double jump = m.level ? slope[m.small].y[s] - slope[m.large].y[s] : slope[m.small].x[s] - slope[m.large].x[s];
                now[tile_of(b)][s] += material.copper * board.thick[pieces[b.piece].layer] * large * small * jump * jump / 3;
            }
        }
        const auto enters = [&](int k) {  // the current that leaves this element at that corner
            static constexpr Moments full{1, 0.5, 0.5, 1.0 / 3, 1.0 / 3};
            const Element& p = elements[k / 4];
            double m[4][4];
            All sum{};
            stiffness(p.size > 1 ? full : pieces[p.piece].m, material.copper * board.thick[pieces[p.piece].layer], m);
            for (int j = 0; j < 4; j++) for (int s = 0; s < kAll; s++) sum[s] += (k % 4 <= j ? m[k % 4][j] : m[j][k % 4]) * u[p.corner[j]][s];
            return sum;
        };
        for (const Early& e : early) {
            const Element &p = elements[e.p / 4], &q = elements[e.q / 4];
            const All a = enters(e.p), b = enters(e.q);
            // a cell more of the way in both, at most: so many squares as it is longer than wide. A sliver has other copper beside it: no more than 4
            const double squares = 1 / std::max(pieces[p.piece].m.a, 0.25) + 1 / std::max(pieces[q.piece].m.a, 0.25);
            for (int s = 0; s < kAll; s++) {
                if (a[s] * b[s] >= 0) continue;
                const double over = std::min(std::abs(a[s]), std::abs(b[s]));
                // Three times that, measured on 793 slits of a micrometre in every direction: the current also crowds round the end, and no slope in these cells shows it. Not in the smallest cells there are:
                // what is said there can't get less, and once was right.
                const double lost = (pieces[p.piece].level + 1 < kLevels ? 3 : 1) * over * over * squares / (material.copper * board.thick[pieces[p.piece].layer]);
                now[tile_of(p)][s] += lost / 2; now[tile_of(q)][s] += lost / 2;
                if (e.beyond >= 0) now[tile_of(elements[e.beyond])][s] += lost;
            }
        }
        // Current that enters through a hole much smaller than a cell crowds round it, and no slope in the cells shows that.
        // To cells of this size a hole looks as wide as a fifth of a cell; what is lost between there and its real edge is missed.
        for (size_t k = 0; k < rims.size(); k++) if (const Rim& r = rims[k]; r.pad < 0) {
            const double sheet = material.copper * board.thick[r.layer], radius = r.length / (2 * std::acos(-1.0));
            for (const Part& q : r.around.parts) {
                const Piece& p = pieces[q.piece];
                const double narrow = std::log(0.2 * h / (1 << p.level) / radius);
                if (narrow <= 0) continue;
                const double mine = (q.w[0] + q.w[1] + q.w[2] + q.w[3]) / r.around.all;
                All& tile = now[(size_t(p.layer) * ny + (p.y / (kTile << p.level))) * nx + p.x / (kTile << p.level)];
                for (int s = 0; s < kAll; s++) { const double amps = 1e4 * sheet * into[k][s]; tile[s] += mine * amps * amps * narrow / (2 * std::acos(-1.0) * sheet); }
            }
        }
        for (int s = 0; s < kAll; s++) { to[s]->resize(now.size()); for (size_t t = 0; t < now.size(); t++) (*to[s])[t] = now[t][s]; }
    }

    // A tiny part of a full cell is added, so that a sliver of copper can't leave a corner hanging in the air.
    static void stiffness(const Moments& m, double siemens, double (&k)[4][4], double sliver = 1e-7) {
        const double a = m.a, p = a - 2 * m.y + m.yy + sliver / 3, q = m.y - m.yy + sliver / 6, r = m.yy + sliver / 3;
        const double u = a - 2 * m.x + m.xx + sliver / 3, v = m.x - m.xx + sliver / 6, w = m.xx + sliver / 3;
        k[0][0] = siemens * (p + u); k[0][1] = siemens * (v - p); k[0][2] = siemens * (q - u); k[0][3] = -siemens * (q + v);
        k[1][1] = siemens * (p + w); k[1][2] = -siemens * (q + v); k[1][3] = siemens * (q - w);
        k[2][2] = siemens * (r + u); k[2][3] = siemens * (v - r); k[3][3] = siemens * (r + w);
    }

    Team& helpers() const { return team; }  // for who looks at it between two rounds

    std::vector<int> elements_in_tiles() const {
        std::vector<int> in(level.size(), 0);
        for (const Element& e : elements) in[tile_of(e)]++;
        return in;
    }

    std::vector<double> pin;                 // after doubt(): how much each tile can shift the voltage at a terminal, a part of the largest
    struct Early { int p, q, beyond; };      // twice an element times 4 plus its corner; and one that lies further on
    std::vector<Early> early;
    struct Seam { int small, large; bool level; };  // two elements with a side in common, and whether that side is level
    std::vector<Seam> seams;
    std::vector<std::vector<double>> miss;   // for each state, watts in each tile that the slope and its mean don't agree on
    std::vector<double> off;                 // after doubt(): the error of the heat in each state, a part of 1
    std::vector<std::vector<double>> volts;  // of every corner, in every state
    std::vector<std::string> alone;          // terminals of which some pads aren't joined to the rest
    double mismatch = 0;                     // between the power that goes in and the heat in the copper, a part of 1

    // Of all the copper in the cell of this piece: the piece that has it here. -1: none of it is near.
    int piece_at(const Piece& p, Vec at) const {
        const Layer& l = scans[p.layer];
        int best = -1;
        double far = 1e30;
        for (const Band& s : l.bands[p.y / (kTile << p.level)]) if (s.level == p.level) {
            const int row = p.y - s.first;
            double sure = 1e30;  // the nearest line that has copper right here
            for (int k = s.row[row]; k < s.row[row + 1]; k++) {
                const double down = at.y - s.y[k], past = std::max(0.0, std::abs(down) - s.thick[k] * s.cell / 2), line = past + 1e-3 * std::abs(down);  // the strip it stands for comes first
                for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                    const Interval& q = s.copper[i];
                    const int from = cell(s, q.a), to = last_cell(s, q.a, q.b);
                    if (p.x < from || p.x > to) continue;
                    const double a = q.a + (q.lean_a == kNoEdge ? 0 : down * q.lean_a), b = q.b + (q.lean_b == kNoEdge ? 0 : down * q.lean_b), off = std::max({a - at.x, at.x - b, 0.0});
                    if (off < 1e-6 ? line < sure : sure == 1e30 && off + past < far) {
                        best = l.first + s.piece[q.chunk + p.x - from];
                        if (off < 1e-6) sure = line; else far = off + past;
                    }
                }
            }
        }
        return best;
    }

private:
    static constexpr float kNoEdge = 1e30f;
    struct Interval { double a, b; int chunk; float lean_a = kNoEdge, lean_b = kNoEdge; };  // copper on a scan line; its share of each cell is a chunk
    // lean: how far the edge there moves in x for each step in y; kNoEdge: only the border of a tile
    struct Band {  // the scan lines of a row of tiles, for those of its tiles that have cells of one size
        int level = 0, first = 0;      // first: the row of cells it starts with
        double cell = 0;
        std::vector<double> y, thick;  // each line stands for a strip of this height, in cells
        std::vector<int> row;          // the first line of each row of cells
        std::vector<int> start;        // the first interval of each line
        std::vector<Interval> copper;
        std::vector<int> piece;        // of each chunk
    };
    struct Item { const Shape* shape; int side; double from, to; };  // a side of a polygon, or -1: a line with round ends. from, to: of the shape, in x
    struct Hang { int fine, a, b; double part; };
    struct Layer {
        std::vector<double> edge;                      // heights of level edges of copper
        std::vector<std::vector<Item>> copper, holes;  // what each row of tiles can meet
        std::vector<std::vector<Band>> bands;          // of each row of tiles
        std::vector<Piece> pieces;                     // of one row, until they are put together; then `first` is where those of the layer start
        std::vector<int> same;                         // corners of pieces that are one: 4 to a piece
        std::vector<Hang> hangs;
        int first = 0;
    };
    struct Event { double x; int turn; float lean; const Shape* of; };

    struct Entries {
        std::vector<int> row, column;
        std::vector<double> value;
        void reserve(size_t many) { row.reserve(many); column.reserve(many); value.reserve(many); }
        void add(int i, int j, double v) {
            if (i < 0 || j < 0) return;
            row.push_back(std::max(i, j)); column.push_back(std::min(i, j)); value.push_back(v);
        }
    };
    Symmetric matrix_of(std::vector<Entries>& given, int n) {
        // by column, in the order in which they were given
        const int parts = team.size() == 1 ? 1 : std::min(2 * team.size(), int(given.size()));
        const auto cut = [&](int k) { return int(int64_t(given.size()) * k / parts); };
        std::vector<std::vector<int>> count(parts);
        team.run(parts, [&](int k) { count[k].assign(n, 0); for (int g = cut(k); g < cut(k + 1); g++) for (int c : given[g].column) count[k][c]++; });
        std::vector<int64_t> start(n + 1, 0);
        for (int c = 0; c < n; c++) {
            start[c + 1] = start[c];
            for (auto& q : count) { const int here = q[c]; q[c] = int(start[c + 1] - start[c]); start[c + 1] += here; }
        }
        struct Entry { int row; double value; };
        std::vector<Entry> all(static_cast<size_t>(start[n]));
        team.run(parts, [&](int k) {
            for (int g = cut(k); g < cut(k + 1); g++) {
                const Entries& e = given[g];
                for (size_t i = 0; i < e.row.size(); i++) all[start[e.column[i]] + count[k][e.column[i]]++] = {e.row[i], e.value[i]};
                given[g] = {};
            }
        });
        // what belongs to one place becomes one number
        std::vector<int> left(n);
        team.split(n, 5000, [&](int64_t from, int64_t to) {
            for (int64_t c = from; c < to; c++) {
                Entry *b = all.data() + start[c], *e = all.data() + start[c + 1], *w = b;
                std::stable_sort(b, e, [](const Entry& x, const Entry& y) { return x.row < y.row; });
                for (const Entry* r = b; r < e; r++) if (w > b && w[-1].row == r->row) w[-1].value += r->value; else *w++ = *r;
                left[c] = int(w - b);
            }
        });
        Symmetric s;
        s.n = n;
        s.start.assign(n + 1, 0);
        for (int c = 0; c < n; c++) s.start[c + 1] = s.start[c] + left[c];
        s.row.resize(s.start[n]); s.value.resize(s.start[n]);
        team.split(n, 5000, [&](int64_t from, int64_t to) {
            for (int64_t c = from; c < to; c++) for (int i = 0; i < left[c]; i++) { const Entry& e = all[start[c] + i]; s.row[s.start[c] + i] = e.row; s.value[s.start[c] + i] = e.value; }
        });
        return s;
    }

    std::vector<Layer> scans;
    std::vector<std::pair<int, std::vector<int>>> leg_at;  // of each pad with a hole, in order: its rim on every layer
    std::vector<std::pair<int, int>> metal_at;            // of each pad with a part on it, in order: its rim
    std::vector<int> slot;                  // scratch
    // of the last solve(): how each terminal's current enters, its part of the copper, and the number of each corner
    std::vector<std::vector<std::pair<int, double>>> way;
    std::vector<int> part, unknown;
    int n = 0;
    Team single{1};
    Team& team;


    double tile() const { return kTile * h; }
    size_t tile_of(const Element& e) const {
        const Piece& p = pieces[e.piece];
        return (size_t(p.layer) * ny + ((p.y + e.size / 2) >> p.level) / kTile) * nx + ((p.x + e.size / 2) >> p.level) / kTile;
    }
    int across(double x) const { return std::clamp(int((x - origin.x) / tile() + 1e-9), 0, nx - 1); }
    int down(double y) const { return std::clamp(int((y - origin.y) / tile() + 1e-9), 0, ny - 1); }
    int level_at(int layer, int tx, int ty) const { return level[(size_t(layer) * ny + ty) * nx + tx]; }

    // Heights at which copper has a level edge.
    void level_edges(Layer& s, const std::vector<const Shape*>& shapes) const {
        // An edge that is nearly level counts too, in steps: else a track that ends a nanometre higher than it begins has its
        // width rounded to whole lines, all along.
        const auto edge = [&](Vec a, Vec b, double least) {
            const double dx = std::abs(a.x - b.x), dy = std::abs(a.y - b.y);
            if (dy > kSlope * dx || dx <= (dy < h / kSteps ? least : h)) return;
            const int steps = 1 + int(dy / (h / kSteps));
            for (int i = 0; i < steps; i++) s.edge.push_back(std::min(a.y, b.y) + dy * (i + 0.5) / steps);
        };
        for (const Shape* p : shapes) {
            if (p->at.size() == 2) {
                const Vec a = p->at[0], b = p->at[1], d = b - a;
                if (const double l = length(d); l > 1e-9) for (double r : {-p->r, p->r}) edge(a + Vec{-d.y, d.x} * (r / l), b + Vec{-d.y, d.x} * (r / l), 1e-9);
                continue;
            }
            for (size_t i = 0; i < p->at.size(); i++) edge(p->at[i], p->at[i + 1 < p->at.size() ? i + 1 : 0], 0.1 * h);
        }
        std::sort(s.edge.begin(), s.edge.end());
    }
    static void items_of(const Shape& s, std::vector<Item>& out) {
        Item it{&s, -1, 1e30, -1e30};
        for (Vec v : s.at) { it.from = std::min(it.from, v.x - s.r); it.to = std::max(it.to, v.x + s.r); }
        if (s.at.size() == 2) { out.push_back(it); return; }
        for (int i = 0; i < int(s.at.size()); i++) { it.side = i; if (s.at[i].y != s.at[i + 1 < int(s.at.size()) ? i + 1 : 0].y) out.push_back(it); }
    }
    std::vector<std::vector<Item>> by_row(const std::vector<const Shape*>& shapes) const {
        std::vector<std::vector<Item>> rows(ny);
        std::vector<Item> items;
        for (const Shape* s : shapes) {
            items.clear();
            items_of(*s, items);
            for (const Item& i : items) {
                const double a = s->at[i.side < 0 ? 0 : i.side].y, b = s->at[i.side < 0 ? 1 : (i.side + 1) % s->at.size()].y;
                for (int r = down(std::min(a, b) - s->r - 1e-9), to = down(std::max(a, b) + s->r + 1e-9); r <= to; r++) rows[r].push_back(i);
            }
        }
        return rows;
    }

    // The lines of a band: evenly over each row of cells, but never across a level edge of copper. So the height of a
    // level track is exact, also when it is narrower than a cell.
    void place_lines(Band& s, const std::vector<double>& edge) const {
        const int rows = kTile << s.level;
        const auto at = [&](size_t e) { return (edge[e] - origin.y) / s.cell - s.first; };
        size_t e = std::lower_bound(edge.begin(), edge.end(), origin.y + s.first * s.cell) - edge.begin();
        for (int r = 0; r < rows; r++) {
            s.row.push_back(int(s.y.size()));
            for (double from = r; from < r + 1;) {
                while (e < edge.size() && at(e) < from + 1e-4) e++;
                double to = e < edge.size() ? std::min(at(e), r + 1.0) : r + 1;
                if (to > r + 1 - 1e-4) to = r + 1;
                const int parts = int(std::ceil((to - from) * kLines - 1e-6));
                for (int i = 0; i < parts; i++) { s.y.push_back(origin.y + (s.first + from + (to - from) * (i + 0.5) / parts) * s.cell); s.thick.push_back((to - from) / parts); }
                from = to;
            }
        }
        s.row.push_back(int(s.y.size()));
    }
    int line_from(const Band& s, double y) const {  // the first line at or below this height
        int k = s.row[std::clamp(int((y - origin.y) / s.cell) - s.first, 0, int(s.row.size()) - 1)];
        while (k > 0 && s.y[k - 1] >= y) k--;
        while (k < int(s.y.size()) && s.y[k] < y) k++;
        return k;
    }
    std::pair<int, int> lines(const Band& s, double low, double high) const { return {line_from(s, low), line_from(s, high)}; }

    template <class F> void crossings(const Band& lines_of, const Item& item, F put) const {
        const double* line = lines_of.y.data();
        const Shape& s = *item.shape;
        if (item.side >= 0) {
            const Vec a = s.at[item.side], b = s.at[item.side + 1 < int(s.at.size()) ? item.side + 1 : 0];
            const bool down = b.y > a.y;
            const Vec t = down ? a : b, u = down ? b : a;
            // half open, so that a corner on a line counts once
            const double slope = (u.x - t.x) / (u.y - t.y);
            for (int k = line_from(lines_of, t.y); k < int(lines_of.y.size()) && line[k] < u.y; k++) put(k, t.x + (line[k] - t.y) * slope, down ? -1 : 1, slope);
            return;
        }
        const Vec p = s.at[0], q = s.at.back();
        const auto [from, to] = lines(lines_of, std::min(p.y, q.y) - s.r, std::max(p.y, q.y) + s.r);
        for (int k = from; k < to; k++) if (const Span w = span_of(s, line[k]); w.b > w.a) { put(k, w.a, 1, w.lean_a); put(k, w.b, -1, w.lean_b); }
    }
    // From where to where a level line passes a disc, or a line with round ends. b < a: not at all
    struct Span { double a = 1e30, b = -1e30, lean_a = 0, lean_b = 0; };
    static Span span_of(const Shape& s, double y) {
        const Vec p = s.at[0], q = s.at.back(), d = q - p;
        const double l = length(d);
        const Vec side = l > 0 ? Vec{-d.y / l * s.r, d.x / l * s.r} : Vec{};
        Span w;
        const auto point = [&](double x, double lean) { if (x < w.a) { w.a = x; w.lean_a = lean; } if (x > w.b) { w.b = x; w.lean_b = lean; } };
        for (Vec c : {p, q}) {
            const double e = s.r * s.r - (y - c.y) * (y - c.y);
            if (e >= 0) { const double x = std::sqrt(e), lean = (y - c.y) / std::max(x, 1e-9); point(c.x - x, lean); point(c.x + x, -lean); }
        }
        if (d.y != 0) for (Vec o : {p + side, p - side}) {
            const double t = (y - o.y) / d.y;
            if (t >= 0 && t <= 1) point(o.x + t * d.x, d.x / d.y);
        }
        return w;
    }

    // The copper on each line between `from` and `to`: where any of the shapes turns round a point, one way or the other. An outline that crosses itself, as KiCad's
    // own do by a nanometre, turns the other way round in a part of it: that is copper too, and takes nothing away from what else lies there.
    // Only shapes that reach between x0 and x1 count.
    void outline(const Band& lines_of, const std::vector<Item>& items, double x0, double x1, int from, int to, std::vector<int>& start, std::vector<Interval>& out) const {
        std::vector<int> count(to - from + 1, 0);
        for (const Item& s : items) if (s.to >= x0 && s.from <= x1) crossings(lines_of, s, [&](int k, double, int, double) { if (k >= from && k < to) count[k - from + 1]++; });
        for (int k = 0; k < to - from; k++) count[k + 1] += count[k];
        std::vector<Event> event(count.back());
        std::vector<int> at(count.begin(), count.end() - 1);
        for (const Item& s : items) if (s.to >= x0 && s.from <= x1) crossings(lines_of, s, [&](int k, double x, int turn, double lean) { if (k >= from && k < to) event[at[k - from]++] = {x, turn, float(std::clamp(lean, -1e6, 1e6)), s.shape}; });
        start.assign(1, 0);
        std::vector<std::pair<const Shape*, int>> round;  // how often each shape turns round where we are, if it does
        for (int k = 0; k < to - from; k++) {
            std::sort(event.begin() + count[k], event.begin() + count[k + 1], [](const Event& a, const Event& b) { return a.x < b.x; });
            round.clear();
            const size_t first = out.size();
            double open = 0;
            float lean = 0;
            for (int i = count[k]; i < count[k + 1]; i++) {
                const bool before = !round.empty();
                size_t of = 0;
                while (of < round.size() && round[of].first != event[i].of) of++;
                if (of == round.size()) round.push_back({event[i].of, event[i].turn});
                else if (!(round[of].second += event[i].turn)) { round[of] = round.back(); round.pop_back(); }
                if (!before) { open = event[i].x; lean = event[i].lean; }
                if (before && round.empty()) {
                    if (out.size() > first && open - out.back().b < 1e-9) { out.back().b = event[i].x; out.back().lean_b = event[i].lean; }
                    else if (event[i].x > open) out.push_back({open, event[i].x, 0, lean, event[i].lean});
                }
            }
            start.push_back(int(out.size()));
        }
    }

    int cell(const Band& s, double x) const { return std::clamp(int((x - origin.x) / s.cell + 1e-9), 0, (nx * kTile << s.level) - 1); }
    int last_cell(const Band& s, double a, double b) const {  // copper that ends on the edge of a cell isn't in the next
        const int i = cell(s, b);
        return i > cell(s, a) && b - (origin.x + i * s.cell) < 1e-9 ? i - 1 : i;
    }

    // Every layer row by row of tiles, each row with numbers of its own, on whoever is free. Then the rows are put together from the top down, so the numbers don't depend on who did what.
    void scan(const std::vector<std::vector<const Shape*>>& shapes, const std::vector<std::vector<const Shape*>>& holes) {
        std::vector<int> used;
        for (int l = 0; l < int(shapes.size()); l++) if (!shapes[l].empty()) used.push_back(l);
        team.run(int(used.size()), [&](int i) {
            Layer& l = scans[used[i]];
            level_edges(l, shapes[used[i]]);
            l.copper = by_row(shapes[used[i]]);
            l.holes = by_row(holes[used[i]]);
            l.bands.resize(ny);
        });
        std::vector<Layer> rows(used.size() * size_t(ny));
        std::vector<std::atomic<int64_t>> many(used.size());
        team.split(int64_t(rows.size()), 4, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) {
            const int layer = used[size_t(i / ny)], row = int(i % ny);
            Layer &l = scans[layer], &mine = rows[size_t(i)];
            const unsigned char* const levels = &level[(size_t(layer) * ny + row) * nx];
            for (int v = 0; v < kLevels; v++) {
                int from = 0, to = nx;
                while (from < nx && levels[from] != v) from++;
                if (from == nx) continue;
                while (levels[to - 1] != v) to--;
                Band s;
                s.level = v; s.first = row * kTile << v; s.cell = h / (1 << v);
                place_lines(s, l.edge);
                const double x0 = origin.x + from * tile(), x1 = origin.x + to * tile();
                outline(s, l.copper[row], x0, x1, 0, int(s.y.size()), s.start, s.copper);
                if (!l.holes[row].empty()) cut_out(s, l.holes[row], x0, x1);
                if (std::any_of(levels, levels + nx, [&](int q) { return q != v; })) keep_level(s, levels);
                pieces_of(s, mine, layer);
                l.bands[row].push_back(std::move(s));
            }
            if ((many[size_t(i / ny)] += int64_t(mine.pieces.size())) * kBytesOfCell > most_bytes) throw TooLarge("cells");
            if (l.bands[row].size() > 1) join_sideways(mine, l.bands[row], levels);
        } });
        int64_t in_all = 0;
        for (int l = 0; l < int(scans.size()); l++) { scans[l].first = int(in_all); if (const auto at = std::find(used.begin(), used.end(), l); at != used.end()) in_all += many[size_t(at - used.begin())]; }
        pieces.resize(size_t(in_all));
        team.run(int(used.size()), [&](int i) {
            Layer& l = scans[used[i]];
            l.same.reserve(4 * size_t(many[i]));
            int before = 0;
            for (int row = 0; row < ny; before = int(l.same.size() / 4), row++) {
                Layer& mine = rows[size_t(i) * ny + row];
                std::copy(mine.pieces.begin(), mine.pieces.end(), pieces.begin() + l.first + before);
                for (int c : mine.same) l.same.push_back(c + 4 * before);
                for (const Hang& g : mine.hangs) l.hangs.push_back({g.fine + 4 * before, g.a + 4 * before, g.b + 4 * before, g.part});
                for (Band& s : l.bands[row]) for (int& p : s.piece) if (p >= 0) p += before;
                mine = {};
                if (row) for (const Band& a : l.bands[row - 1]) for (const Band& b : l.bands[row]) join_down(l, a, b);
            }
            settle(l);
        });
    }

    void keep_level(Band& s, const unsigned char* levels) const {  // only what lies in tiles of its own level
        std::vector<Interval> left;
        std::vector<int> begins(1, 0);
        for (int k = 0; k < int(s.y.size()); k++) {
            for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                const Interval p = s.copper[i];
                for (int t = across(p.a), last = across(p.b); t <= last; t++) {
                    if (levels[t] != s.level) continue;
                    const int from = t;
                    while (t < last && levels[t + 1] == s.level) t++;
                    const double a = from == across(p.a) ? p.a : origin.x + from * tile(), b = t == last ? p.b : origin.x + (t + 1) * tile();
                    if (b - a > 1e-9) left.push_back({a, b, 0, from == across(p.a) ? p.lean_a : kNoEdge, t == last ? p.lean_b : kNoEdge});
                }
            }
            begins.push_back(int(left.size()));
        }
        s.copper = std::move(left);
        s.start = std::move(begins);
    }

    // A slanting slit moves aside from one line to the next. If that is more than it is wide, the copper on its one side overlaps what lies on its other side a line
    // further: but nothing joins those. It shows in the edges: the same two edges are on both lines, so the slit goes on between them. Here u has the slit at its end b
    // and v at its beginning (`mirrored`: the other way round), `down` is how far v's line is below u's.
    bool slit_between(const Band& p, int k, int i, const Band& q, int m, int j, bool mirrored) const {
        struct Edge { double x; float lean; };
        const int step = mirrored ? -1 : 1;
        const double down = q.y[m] - p.y[k];
        const auto left = [&](const Interval& c) { return mirrored ? Edge{-c.b, -c.lean_b} : Edge{c.a, c.lean_a}; };  // as if the slit always lay to the right of u
        const auto right = [&](const Interval& c) { return mirrored ? Edge{-c.a, -c.lean_a} : Edge{c.b, c.lean_b}; };
        const auto real = [](Edge e) { return std::abs(e.lean) < kNoEdge; };  // else it is only the border of these tiles
        const auto same = [&](Edge e, Edge then) { return real(e) && real(then) && std::abs(then.x - e.x - down * (double(e.lean) + then.lean) / 2) < 1e-6 + 0.02 * std::abs(then.x - e.x); };
        const Edge u = right(p.copper[i]), v = left(q.copper[j]);
        // t: what lies after u on its line, across the slit. w: what lies before v on its line. If they are in these tiles.
        const Interval* t = i + step >= p.start[k] && i + step < p.start[k + 1] && real(left(p.copper[i + step])) ? &p.copper[i + step] : nullptr;
        const Interval* w = j - step >= q.start[m] && j - step < q.start[m + 1] && real(right(q.copper[j - step])) ? &q.copper[j - step] : nullptr;
        if (!t && !w) return false;
        const bool goes_on = w && same(u, right(*w)), comes_from = t && same(left(*t), v);
        if (goes_on && comes_from) return true;
        if (goes_on && !t && real(v)) return v.x - down * v.lean > u.x - 1e-9;
        if (comes_from && !w && real(u)) return v.x > u.x + down * u.lean - 1e-9;
        // Both edges on one line only: before the next, the slit leaves these tiles, where the other copper is cut off by their border.
        if (t && !real(v) && real(u)) { const Edge e = left(*t); return v.x > u.x + down * u.lean - 1e-9 && v.x > e.x + down * e.lean - 1e-9; }
        if (w && !real(u) && real(v)) { const Edge e = right(*w); return v.x - down * v.lean > u.x - 1e-9 && e.x - down * e.lean > u.x - 1e-9; }
        // Or it leaves the copper: what lies between the slit and the edge of the copper ends in a point before the next line.
        const auto parallel = [&](Edge a, Edge b) { return real(a) && real(b) && std::abs(a.lean - b.lean) < 1e-3 * (1 + std::abs(a.lean)); };
        const auto ends = [&](const Interval& c, double by) { return real(left(c)) && real(right(c)) && right(c).x + by * right(c).lean < left(c).x + by * left(c).lean; };
        // And what lies on the next line has to lie across the slit: nearer to where its far side is by then than to where its near side is. A slit that stops short of the
        // edge has copper round its end, and that lies on this side. Not all the way across, for at a tight bend an edge leans like that for a micrometre only.
        const auto across = [&](Edge near, Edge far, double by, double x) { return x > near.x + by * near.lean - 1e-9 && x > (near.x + far.x + by * (double(near.lean) + far.lean)) / 2; };
        if (t && parallel(u, left(*t)) && ends(p.copper[i], down) && across(u, left(*t), down, v.x)) return true;
        const auto back = [](Edge e) { return Edge{-e.x, -e.lean}; };
        return w && parallel(right(*w), v) && ends(q.copper[j], -down) && across(back(v), back(right(*w)), -down, -u.x);
    }

    // Copper on line k of p and line m of q that overlaps and is joined there: f(interval of p, interval of q, from which to which of the smaller cells).
    template <class F> void joined(const Band& p, int k, const Band& q, int m, F f) const {
        const Band& fine = p.level > q.level ? p : q;
        for (int i = p.start[k], j = q.start[m]; i < p.start[k + 1] && j < q.start[m + 1];) {
            const Interval &u = p.copper[i], &v = q.copper[j];
            const double a = std::max(u.a, v.a), b = std::min(u.b, v.b);
            if (b - a > 1e-9 && !slit_between(p, k, i, q, m, j, false) && !slit_between(p, k, i, q, m, j, true)) f(u, v, cell(fine, a), last_cell(fine, a, b));
            if (u.b < v.b) i++; else j++;
        }
    }
    // The same cell by cell: f(chunk of p, chunk of q)
    template <class F> void overlaps(const Band& p, int k, const Band& q, int m, F f) const {
        const int level = std::max(p.level, q.level), to_p = level - p.level, to_q = level - q.level;
        joined(p, k, q, m, [&](const Interval& u, const Interval& v, int from, int to) {
            const int pc = cell(p, u.a), qc = cell(q, v.a), pe = last_cell(p, u.a, u.b), qe = last_cell(q, v.a, v.b);
            for (int c = from; c <= to; c++) f(u.chunk + std::clamp(c >> to_p, pc, pe) - pc, v.chunk + std::clamp(c >> to_q, qc, qe) - qc);
        });
    }

    void pieces_of(Band& s, Layer& l, int layer) {
        int chunks = 0;
        for (Interval& i : s.copper) { i.chunk = chunks; chunks += last_cell(s, i.a, i.b) - cell(s, i.a) + 1; }
        s.piece.assign(chunks, -1);
        std::vector<int> of(chunks);
        std::iota(of.begin(), of.end(), 0);
        const auto root = [&](int i) { while (of[i] != i) i = of[i] = of[of[i]]; return i; };
        struct Seen { int line = -1; double wide = 0, was = 0, lean = 0; };  // of a piece: its width on a line and on the one before, and what slanting edges explain
        std::vector<Seen> seen;
        const int none = int(l.pieces.size());
        struct Both { int a, b, from, to; };  // chunks of two lines that are joined, from this cell to that one
        std::vector<Both> ties;
        std::vector<int> count, until, mine;
        for (int y = 0; y + 1 < int(s.row.size()); y++) {
            // Level edges are met by no line. They show as copper that is on one line and not on the next.
            const auto level_edge = [&](Piece& p, Seen& q, int line) {
                if (q.line == line || q.line < 0) return;
                const double more = std::abs(q.wide - q.was) - q.lean;
                if (more > 0.02) { p.edge[2] += float(more); p.face[1] += float(q.was > q.wide ? more : -more); }
                q.was = q.line + 1 == line ? q.wide : 0; q.wide = q.lean = 0;
            };
            // Most cells are plain: every line of theirs is copper from side to side, not even its edge lies in them, and it is joined to the next line. Those are known at once, a whole run of them.
            const int top = s.row[y], lines = s.row[y + 1] - top;
            int low = 0, wide = 0;  // the cells that the first line meets
            if (lines && s.start[top] < s.start[top + 1]) { low = cell(s, s.copper[s.start[top]].a); const Interval& p = s.copper[s.start[top + 1] - 1]; wide = last_cell(s, p.a, p.b) - low + 1; }
            constexpr int kFull = 1 << 16;
            count.assign(wide + 1, 0);  // how many more, or fewer, of these a cell has than the one before it: kFull for each full line, 1 for each two that are joined
            const auto add = [&](int from, int to, int what) { from = std::max(from - low, 0); to = std::min(to - low + 1, wide); if (from < to) { count[from] += what; count[to] -= what; } };
            for (int k = top; k < top + lines; k++) for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                const Interval& p = s.copper[i];
                const int from = cell(s, p.a), to = last_cell(s, p.a, p.b);
                add(from + (p.lean_a != kNoEdge || (p.a - origin.x) / s.cell - from > 0), to - (p.lean_b != kNoEdge || (p.b - origin.x) / s.cell - to < 1), kFull);
            }
            ties.clear();
            for (int k = top + 1; k < top + lines; k++) joined(s, k - 1, s, k, [&](const Interval& u, const Interval& v, int from, int to) { add(from, to, 1); ties.push_back({u.chunk + from - cell(s, u.a), v.chunk + from - cell(s, v.a), from, to}); });
            until.assign(wide + 1, 0);  // of a plain cell: where its run ends. Else 0
            for (int c = 0, sum = 0; c < wide; c++) until[c] = (sum += count[c]) == lines * kFull + lines - 1;
            for (int c = wide - 1; c >= 0; c--) if (until[c]) until[c] = until[c + 1] ? until[c + 1] : c + 1;
            mine.resize(wide);
            const auto run = [&](int c) { return c >= low && c < low + wide && until[c - low] ? until[c - low] + low : 0; };
            // elsewhere: copper on two lines that overlaps is joined
            for (const Both& t : ties) for (int c = t.from; c <= t.to; c++) {
                if (const int end = run(c)) { c = end - 1; continue; }
                const int a = root(t.a + c - t.from), b = root(t.b + c - t.from);
                of[std::max(a, b)] = std::min(a, b);
            }
            for (int k = s.row[y]; k < s.row[y + 1]; k++) {
                const double v = (s.y[k] - origin.y) / s.cell - s.first - y, thick = s.thick[k], vv = v * v + thick * thick / 12;
                for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                    const Interval& p = s.copper[i];
                    const int from = cell(s, p.a), to = last_cell(s, p.a, p.b);
                    int left = -1;
                    for (int c = from; c <= to; c++) {
                        if (const int end = run(c)) {
                            if (k == top) for (int q = c; q < end; q++) {
                                const int me = mine[q - low] = int(l.pieces.size());
                                l.pieces.push_back({q, s.first + y, layer, s.level, {1, 0.5, 0.5, 1. / 3, 1. / 3}, {}});
                                for (int i = 0; i < 4; i++) l.same.push_back(4 * me + i);
                                seen.push_back({top + lines - 1, 1, 1, 0});
                                if (q > c) { one(l, 4 * me - 3, 4 * me); one(l, 4 * me - 1, 4 * me + 2); }
                            }
                            if (double(l.pieces.size()) * kBytesOfCell > most_bytes) throw TooLarge("cells");
                            std::copy(mine.begin() + (c - low), mine.begin() + (end - low), s.piece.begin() + (p.chunk + c - from));
                            if (const int me = mine[c - low]; left >= 0) { one(l, 4 * left + 1, 4 * me); one(l, 4 * left + 3, 4 * me + 2); }
                            left = mine[end - 1 - low];
                            c = end - 1;
                            continue;
                        }
                        const int chunk = p.chunk + c - from, r = root(chunk);
                        if (s.piece[r] < 0) {
                            s.piece[r] = int(l.pieces.size());
                            l.pieces.push_back({c, s.first + y, layer, s.level, {}, {}});
                            if (double(l.pieces.size()) * kBytesOfCell > most_bytes) throw TooLarge("cells");
                            for (int q = 0; q < 4; q++) l.same.push_back(int(l.same.size()));
                            seen.push_back({});
                        }
                        const int me = s.piece[chunk] = s.piece[r];
                        const double a = c == from ? (p.a - origin.x) / s.cell - c : 0, b = c == to ? (p.b - origin.x) / s.cell - c : 1;
                        Moments& m = l.pieces[me].m;
                        const double w = (b - a) * thick, x = (b * b - a * a) / 2 * thick;
                        m.a += w; m.x += x; m.xx += (b * b * b - a * a * a) / 3 * thick; m.y += v * w; m.yy += vv * w;
                        Seen& on = seen[me - none];
                        if (on.line < 0) on = {k, 0, k == s.row[y] ? b - a : 0, 0};  // the copper of the cell above isn't an edge
                        level_edge(l.pieces[me], on, k);
                        on.line = k; on.wide += b - a;
                        for (const int side : {-1, 1}) if (const float lean = side < 0 ? (c == from ? p.lean_a : kNoEdge) : c == to ? p.lean_b : kNoEdge; lean != kNoEdge) {
                            const double tilt = std::clamp(double(lean), -1 / thick, 1 / thick), across = thick / std::sqrt(1 + tilt * tilt);  // no further than a cell
                            float* const e = l.pieces[me].edge;
                            e[0] += float(across); e[1] -= float(across * tilt); e[2] += float(across * tilt * tilt);
                            l.pieces[me].face[0] += float(side * thick); l.pieces[me].face[1] -= float(side * thick * tilt);
                            on.lean += std::abs(tilt) * thick;
                        }
                        if (left >= 0) { one(l, 4 * left + 1, 4 * me); one(l, 4 * left + 3, 4 * me + 2); }
                        left = me;
                    }
                }
            }
            for (int q = int(l.pieces.size()) - 1; q >= none && l.pieces[q].y == s.first + y; q--) {
                Seen& on = seen[q - none];
                const int last = on.line;
                level_edge(l.pieces[q], on, last + 1);
                if (last + 1 < s.row[y + 1] && on.was > 0.02) { l.pieces[q].edge[2] += float(on.was); l.pieces[q].face[1] += float(on.was); }  // it ends above the last line
            }
            if (y) overlaps(s, s.row[y] - 1, s, s.row[y], [&](int a, int b) { const int p = s.piece[a], q = s.piece[b]; one(l, 4 * p + 2, 4 * q); one(l, 4 * p + 3, 4 * q + 1); });
        }
    }

    // Two pieces that touch along the side of a cell. Corners of p: a and b; of q: c and d. In x or in y, whichever way the side runs.
    void side_by_side(Layer& l, int p, int a, int b, int q, int c, int d, bool in_x) {
        const Piece* const all = l.pieces.empty() ? pieces.data() + l.first : l.pieces.data();  // a row has its own until the rows are put together
        const Piece &u = all[p], &v = all[q];
        if (u.level < v.level) { side_by_side(l, q, c, d, p, a, b, in_x); return; }
        const int by = u.level - v.level, steps = 1 << by, at = in_x ? u.x - (v.x << by) : u.y - (v.y << by);
        for (int k = 0; k < 2; k++) {
            const int me = 4 * p + (k ? b : a);
            if (at + k <= 0) one(l, me, 4 * q + c);
            else if (at + k >= steps) one(l, me, 4 * q + d);
            else l.hangs.push_back({me, 4 * q + c, 4 * q + d, double(at + k) / steps});
        }
    }
    void join_down(Layer& l, const Band& above, const Band& below) {
        overlaps(above, int(above.y.size()) - 1, below, 0, [&](int a, int b) { side_by_side(l, above.piece[a], 2, 3, below.piece[b], 0, 1, true); });
    }
    void join_sideways(Layer& l, const std::vector<Band>& bands, const unsigned char* levels) {
        struct End { int border; double from, to; int piece; };
        std::vector<End> ends[2];  // copper that reaches the border of its tile from the left, and from the right
        for (const Band& s : bands) {
            // A line stands for a strip of some height. But where a slanting edge crosses the border between two lines, that is where copper stops reaching it, or begins to.
            const auto crosses = [&](int t, double edge, float lean, int k, int to) {  // NAN: this edge of line k doesn't get to that border before line `to`
                if (to < 0 || to >= int(s.y.size()) || lean == kNoEdge || lean == 0) return double(NAN);
                const double y = s.y[k] + (origin.x + t * tile() - edge) / lean;
                return (y - s.y[k]) * (s.y[to] - y) >= 0 ? y : double(NAN);
            };
            const auto border_at = [&](double x) { const int t = int(std::lround((x - origin.x) / tile())); return t > 0 && t < nx && levels[t - 1] != levels[t] && std::abs(origin.x + t * tile() - x) < 1e-9 ? t : -1; };
            struct Reach { double from = NAN, to = NAN; };
            for (int right : {0, 1}) {
                std::map<std::pair<int, int>, Reach> reach;  // by border and line
                const auto put = [&](int t, int k, bool end, double y, bool sure) { double& at = end ? reach[{t, k}].to : reach[{t, k}].from; if (sure || std::isnan(at)) at = y; };
                for (bool sure : {true, false}) for (int k = 0; k < int(s.y.size()); k++) for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                    const Interval& p = s.copper[i];
                    const double near = right ? p.a : p.b, far = right ? p.b : p.a;  // its end on the side of the border, and the other
                    if (const int t = border_at(near); t > 0) {  // it reaches the border here. Where its other end gets there, that is over; what comes then isn't seen by this line
                        for (int down : {-1, 1}) if (const double y = crosses(t, far, right ? p.lean_b : p.lean_a, k, k + down); !std::isnan(y)) { if (sure) put(t, k, down > 0, y, true); else put(t, k + down, down < 0, y, false); }
                    } else if (const float lean = right ? p.lean_a : p.lean_b; sure && lean != kNoEdge) {  // it ends before the border, but may reach it before the next line
                        int t = across(near) + 1 - right;
                        while (t > 0 && t < nx && levels[t - 1] == levels[t]) t += right ? -1 : 1;
                        if (t > 0 && t < nx) for (int down : {-1, 1}) if (const double y = crosses(t, near, lean, k, k + down); !std::isnan(y)) put(t, k + down, down < 0, y, true);
                    }
                }
                for (int k = 0; k < int(s.y.size()); k++) for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                    const Interval& p = s.copper[i];
                    const int t = border_at(right ? p.a : p.b);
                    if (t < 0) continue;
                    const double half = s.thick[k] * s.cell / 2, top = origin.y + std::floor((s.y[k] - origin.y) / s.cell) * s.cell;  // of its row of cells: it can't join another
                    const auto at = reach.find({t, k});
                    const Reach r = at == reach.end() ? Reach{} : at->second;
                    ends[right].push_back({t, std::isnan(r.from) ? s.y[k] - half : std::max(r.from, top), std::isnan(r.to) ? s.y[k] + half : std::min(r.to, top + s.cell), s.piece[right ? p.chunk : p.chunk + last_cell(s, p.a, p.b) - cell(s, p.a)]});
                }
            }
        }
        for (auto& e : ends) std::sort(e.begin(), e.end(), [](const End& a, const End& b) { return a.border != b.border ? a.border < b.border : a.from < b.from; });
        for (size_t i = 0, j = 0; i < ends[0].size() && j < ends[1].size();) {
            const End &a = ends[0][i], &b = ends[1][j];
            if (a.border != b.border) { if (a.border < b.border) i++; else j++; continue; }
            if (std::min(a.to, b.to) - std::max(a.from, b.from) > 1e-7) side_by_side(l, a.piece, 1, 3, b.piece, 0, 2, false);
            if (a.to < b.to) i++; else j++;
        }
    }
    // A fine corner lies between two coarse ones. When it touches several pieces of the coarse cell, those are one there.
    void settle(Layer& l) {
        if (l.hangs.empty()) return;
        std::vector<int> seen(l.same.size());
        for (bool again = true; again;) {
            again = false;
            std::fill(seen.begin(), seen.end(), -1);
            for (int i = 0; i < int(l.hangs.size()); i++) {
                const Hang& g = l.hangs[i];
                int& first = seen[corner_root(l, g.fine)];
                if (first < 0) { first = i; continue; }
                const Hang& f = l.hangs[first];
                for (const auto& [a, b] : {std::pair{f.a, g.a}, std::pair{f.b, g.b}}) if (corner_root(l, a) != corner_root(l, b)) { one(l, a, b); again = true; }
            }
        }
    }

    static int corner_root(Layer& l, int i) { while (l.same[i] != i) i = l.same[i] = l.same[l.same[i]]; return i; }
    static void one(Layer& l, int a, int b) { a = corner_root(l, a); b = corner_root(l, b); if (a != b) l.same[std::max(a, b)] = std::min(a, b); }

    void cut_out(Band& s, const std::vector<Item>& holes, double x0, double x1) const {
        std::vector<int> start, begins(1, 0);
        std::vector<Interval> gone, left;
        outline(s, holes, x0, x1, 0, int(s.y.size()), start, gone);
        for (int k = 0; k < int(s.y.size()); k++) {
            int g = start[k];
            for (int i = s.start[k]; i < s.start[k + 1]; i++) {
                double from = s.copper[i].a;
                float lean = s.copper[i].lean_a;
                const double to = s.copper[i].b;
                while (g < start[k + 1] && gone[g].b <= from) g++;
                for (int q = g; q < start[k + 1] && gone[q].a < to; q++) {
                    if (gone[q].a > from + 1e-9) left.push_back({from, gone[q].a, 0, lean, gone[q].lean_a});
                    if (gone[q].b > from) { from = gone[q].b; lean = gone[q].lean_b; }
                }
                if (to > from + 1e-9) left.push_back({from, to, 0, lean, s.copper[i].lean_b});
            }
            begins.push_back(int(left.size()));
        }
        s.copper = std::move(left);
        s.start = std::move(begins);
    }

    // The part of some shapes that is copper on this layer, by piece. In mm2.
    Contact touch(int layer, const std::vector<const Shape*>& shapes) {
        Contact c;
        const Layer& l = scans[layer];
        if (l.bands.empty()) return c;
        double low = 1e30, high = -1e30;
        std::vector<Item> items;
        for (const Shape* p : shapes) { items_of(*p, items); for (Vec v : p->at) { low = std::min(low, v.y - p->r); high = std::max(high, v.y + p->r); } }
        slot.resize(std::max(slot.size(), pieces.size()), -1);
        for (int row = down(low), last = down(high); row <= last; row++) for (const Band& s : l.bands[row]) {
            const auto [from, to] = lines(s, low, high);
            if (from >= to) continue;
            std::vector<int> start;
            std::vector<Interval> in;
            outline(s, items, -1e30, 1e30, from, to, start, in);
            for (int k = from; k < to; k++) {
                const double at = (s.y[k] - origin.y) / s.cell, v = at - int(at), thick = s.thick[k] * s.cell * s.cell;
                for (int i = start[k - from]; i < start[k - from + 1]; i++)
                    for (int j = s.start[k]; j < s.start[k + 1]; j++) {
                        const Interval& p = s.copper[j];
                        const double a = std::max(p.a, in[i].a), b = std::min(p.b, in[i].b);
                        if (b - a <= 1e-9) continue;
                        const int begin = cell(s, p.a), end = last_cell(s, p.a, p.b);
                        for (int x = std::clamp(cell(s, a), begin, end), e = std::clamp(last_cell(s, a, b), begin, end); x <= e; x++) {
                            const int piece = l.first + s.piece[p.chunk + x - begin];
                            const double left = std::max(0.0, (a - origin.x) / s.cell - x), r = std::min(1.0, (b - origin.x) / s.cell - x);
                            if (slot[piece] < 0) { slot[piece] = int(c.parts.size()); c.parts.push_back({piece, {}}); }
                            double* to = c.parts[slot[piece]].w;
                            const double w = (r - left) * thick, u = (r * r - left * left) / 2 * thick;
                            to[0] += (w - u) * (1 - v); to[1] += u * (1 - v); to[2] += (w - u) * v; to[3] += u * v;
                            c.all += w;
                        }
                    }
            }
        }
        for (const Part& p : c.parts) slot[p.piece] = -1;
        return c;
    }

    // The piece of copper at a point, or -1. The nearest scan line decides.
    int piece_at(int layer, Vec o) const {
        const Layer& l = scans[layer];
        const int row = down(o.y), v = level_at(layer, across(o.x), row);
        for (const Band& s : l.bands[row]) {
            if (s.level != v) continue;
            int k = line_from(s, o.y);
            if (k == int(s.y.size()) || (k > 0 && o.y - s.y[k - 1] < s.y[k] - o.y)) k--;
            const auto begin = s.copper.begin() + s.start[k], end = s.copper.begin() + s.start[k + 1];
            const auto j = std::partition_point(begin, end, [&](const Interval& i) { return i.b <= o.x; });
            if (j == end || j->a > o.x) return -1;
            const int from = cell(s, j->a);
            return l.first + s.piece[j->chunk + std::clamp(cell(s, o.x), from, last_cell(s, j->a, j->b)) - from];
        }
        return -1;
    }

    // The piece that touches a hole at this point of its edge, or -1. Copper that only comes near doesn't count, however large the cells are. A line that crosses the hole was cut at its edge, so
    // copper that touches begins exactly there. Where no line crosses it near this point, such as along a level slot, or where that says something else than what lies straight out from here, one
    // is drawn just outside of the edge.
    int beside(int layer, const Shape& hole, Vec at, Vec out, double size) const {
        constexpr double kTouches = 1e-5;  // mm: files are written in millionths
        const Layer& l = scans[layer];
        const bool right = out.x >= 0;
        int next = piece_at(layer, at + out * (0.1 * size));
        if (next < 0) next = piece_at(layer, at + out * (0.2 * size));
        enum { nothing, yes, no } touches = nothing;  // what the nearest line says
        bool near = false;                            // does it leave the hole less than a third of a cell from here
        int mine = -1;
        Vec q = at;
        for (int tries = 0; tries < 3 && touches == nothing; tries++) {
            const int row = down(q.y), v = level_at(layer, across(q.x), row);
            const auto s = std::find_if(l.bands[row].begin(), l.bands[row].end(), [&](const Band& b) { return b.level == v; });
            if (s == l.bands[row].end()) break;
            const int k = line_from(*s, q.y);
            int line = -1;
            Span w;
            for (int c : {k - 1, k}) if (c >= 0 && c < int(s->y.size()) && (line < 0 || std::abs(s->y[c] - q.y) < std::abs(s->y[line] - q.y))) if (const Span x = span_of(hole, s->y[c]); x.b > x.a) { line = c; w = x; }
            const double x = right ? w.b : w.a, past = right ? x + 1e-8 : x - 1e-8;
            if (line < 0 || std::abs(x - at.x) > hole.r) break;
            if (level_at(layer, across(past), row) != v) { q = {past, s->y[line]}; continue; }  // it leaves the hole among cells of another size: those have lines of their own
            near = std::abs(x - at.x) < size / 3;
            const auto begin = s->copper.begin() + s->start[line], end = s->copper.begin() + s->start[line + 1];
            const auto j = std::partition_point(begin, end, [&](const Interval& i) { return (right ? i.a : i.b) < x - kTouches; });
            touches = j != end && (right ? j->a : j->b) <= x + kTouches ? yes : no;
            if (touches == no) break;
            const int from = cell(*s, j->a);
            mine = l.first + s->piece[j->chunk + std::clamp(cell(*s, std::clamp(at.x + out.x * 0.1 * size, j->a, j->b)), from, last_cell(*s, j->a, j->b)) - from];
        }
        const auto root = [&](int i) { while (l.same[i] != i) i = l.same[i]; return i; };
        const auto joined = [&](int a, int b) {  // the same piece, or two that have a corner in common
            if (a < 0 || b < 0 || a == b) return a == b && a >= 0;
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) if (root(4 * (a - l.first) + i) == root(4 * (b - l.first) + j)) return true;
            return false;
        };
        if (near) return touches == no ? -1 : joined(next, mine) ? next : mine;  // `mine` where what lies straight out from here isn't joined to it
        // The line leaves the hole further on. Is there copper right outside of the edge here, and does it lead to what lies straight out?
        const int first = first_beyond(layer, at, out.y > 0);
        if (touches == yes && joined(first, next)) return next;
        const Vec o = at + out * kTouches;
        const int row = down(o.y);
        Band one;
        one.cell = h; one.y = {o.y}; one.row = {0, 1}; one.first = int((o.y - origin.y) / h);
        outline(one, l.copper[row], o.x, o.x, 0, 1, one.start, one.copper);
        cut_out(one, l.holes[row], o.x, o.x);
        if (std::none_of(one.copper.begin(), one.copper.end(), [&](const Interval& i) { return i.a <= o.x && o.x <= i.b; })) return -1;
        return joined(first, next) ? next : first >= 0 ? first : mine >= 0 ? mine : next;
    }
    // The piece at this place on the first line above or below it, or -1
    int first_beyond(int layer, Vec at, bool below) const {
        const Layer& l = scans[layer];
        const int row = down(at.y), v = level_at(layer, across(at.x), row);
        const auto s = std::find_if(l.bands[row].begin(), l.bands[row].end(), [&](const Band& b) { return b.level == v; });
        if (s == l.bands[row].end()) return -1;
        const int k = line_from(*s, at.y) - !below;
        if (k < 0 || k >= int(s->y.size())) return -1;
        const auto begin = s->copper.begin() + s->start[k], end = s->copper.begin() + s->start[k + 1];
        const auto j = std::partition_point(begin, end, [&](const Interval& i) { return i.b <= at.x; });
        if (j == end || j->a > at.x) return -1;
        const int from = cell(*s, j->a);
        return l.first + s->piece[j->chunk + std::clamp(cell(*s, at.x), from, last_cell(*s, j->a, j->b)) - from];
    }

    // The end of a track that goes on as a formula: `into` points to where there is copper.
    Contact face_of(int layer, Vec middle, Vec into, double r) const {
        Contact c;
        const Vec side{-into.y, into.x};
        for (double from = -r; from < r - 1e-9;) {
            const auto size_at = [&](double t) { const Vec at = middle + side * t + into * (1e-3 * h); return h / (1 << level_at(layer, across(at.x), down(at.y))); };
            double step = std::min(std::min(size_at(from), r) / 8, r - from);
            step = std::min(step, std::max(size_at(from + step), 1e-3 * r) / 8);  // smaller cells just ahead
            const Vec at = middle + side * (from + step / 2);
            const double size = size_at(from + step / 2);
            for (double away : {0.002, 0.035, 0.07, 0.15, 0.3}) {  // the nearest line that sees copper can lie further in
                const int piece = piece_at(layer, at + into * (away * size));
                if (piece < 0) continue;
                const double cells = h / (1 << pieces[piece].level);
                // never beyond the piece: its slope would carry more current than there is
                const double u = std::clamp((at.x - origin.x) / cells - pieces[piece].x, 0.0, 1.0), v = std::clamp((at.y - origin.y) / cells - pieces[piece].y, 0.0, 1.0);
                if (c.parts.empty() || c.parts.back().piece != piece) c.parts.push_back({piece, {}});
                double* to = c.parts.back().w;
                to[0] += step * (1 - u) * (1 - v); to[1] += step * u * (1 - v); to[2] += step * (1 - u) * v; to[3] += step * u * v;
                c.all += step;
                break;
            }
            from += step;
        }
        if (c.parts.empty()) throw std::logic_error("no copper where a track goes on");
        return c;
    }

    // Points all along the edge of a hole, each counted at the copper just outside it.
    Contact rim_of(int layer, const Shape& hole) const {
        Contact c;
        if (scans[layer].bands.empty()) return c;
        const Vec p = hole.at[0], q = hole.at.back(), d = q - p;
        const auto size = [&](Vec at) { return h / (1 << level_at(layer, across(at.x), down(at.y))); };
        const double pi = std::acos(-1.0), l = length(d), whole = 2 * pi * hole.r + 2 * l, from = l > 0 ? std::atan2(d.y, d.x) - pi / 2 : 0;
        const auto place = [&](double t) {  // along the edge: round q, back, round p, and on
            Vec at, out;
            const double half = pi * hole.r;
            if (t < half) { const double u = from + t / hole.r; out = {std::cos(u), std::sin(u)}; at = q + out * hole.r; }
            else if ((t -= half) < l) { const double u = from + pi; out = {std::cos(u), std::sin(u)}; at = q + out * hole.r + d * (-t / l); }
            else if ((t -= l) < half) { const double u = from + pi + t / hole.r; out = {std::cos(u), std::sin(u)}; at = p + out * hole.r; }
            else { t -= half; out = {std::cos(from), std::sin(from)}; at = p + out * hole.r + d * (t / std::max(l, 1e-30)); }
            return std::pair(at, out);
        };
        // Four points in the smallest cells that it passes, else the current enters at points and not along an edge. Not in those at
        // its middle: that can lie where there is no copper.
        double least = 1e30;
        const int looks = std::max(32, int(std::ceil(whole / (kTile * h) * (2 << (kLevels - 1)))) / 8);
        for (int i = 0; i < looks; i++) { const auto [at, out] = place(whole * i / looks); least = std::min(least, size(at + out * (0.01 * hole.r))); }
        const int n = std::max(32, int(std::ceil(4 * whole / least)));
        for (int i = 0; i < n; i++) {
            const auto [at, out] = place(whole * (i + 0.5) / n);
            const int piece = beside(layer, hole, at, out, size(at));
            if (piece < 0) continue;
            const double cells = h / (1 << pieces[piece].level), w = whole / n;
            const double u = std::clamp((at.x - origin.x) / cells - pieces[piece].x, -0.2, 1.2), v = std::clamp((at.y - origin.y) / cells - pieces[piece].y, -0.2, 1.2);
            if (c.parts.empty() || c.parts.back().piece != piece) c.parts.push_back({piece, {}});
            double* to = c.parts.back().w;
            to[0] += w * (1 - u) * (1 - v); to[1] += w * u * (1 - v); to[2] += w * (1 - u) * v; to[3] += w * u * v;
            c.all += w;
        }
        // Where the hole just reaches the edge of its copper, slivers are left that lead nowhere. What hangs on those finds no way on, so they only count where there is nothing else.
        const auto sliver = [&](const Part& p) { return pieces[p.piece].m.a < 0.01; };
        if (std::any_of(c.parts.begin(), c.parts.end(), sliver) && !std::all_of(c.parts.begin(), c.parts.end(), sliver)) {
            std::erase_if(c.parts, sliver);
            c.all = 0;
            for (const Part& p : c.parts) for (double w : p.w) c.all += w;
        }
        return c;
    }

    // A wall or a leg through the layers. On each layer it has a rim (on: -1 where it has no copper round it); between them it conducts.
    struct Hole { const Shape* shape; int from, to; double siemens_mm, inside; int via, pad; std::vector<Contact> rims = {}; std::vector<int> on = {}; };
    void rims_of(Hole& q) {
        double height = 0;
        for (int l = q.from; l < q.to; l++) height += board.gap[l];
        for (int l = q.from; l <= q.to; l++) {
            Contact& c = q.rims[size_t(l - q.from)];
            q.on.push_back(c.parts.empty() ? -1 : int(rims.size()));
            if (!c.parts.empty()) rims.push_back({l, -1, q.inside * height / (q.to - q.from + 1), c.all, std::move(c)});
        }
    }
    // Where a hole has no copper round it, it only passes, or it lies in a wider hole of the net. Stacked vias do: the wide one is filled and has a lid as thick as
    // the layer, and what the narrow one carries goes on through that lid. Where both ends of a piece of it lie in the same hole, it was drilled away.
    void join_layers(const std::vector<Hole>& all) {
        std::vector<std::pair<double, int>> by_x;
        double widest = 0;
        for (size_t i = 0; i < all.size(); i++) { by_x.push_back({all[i].shape->at[0].x, int(i)}); widest = std::max(widest, all[i].shape->r + length(all[i].shape->at.back() - all[i].shape->at[0])); }
        std::sort(by_x.begin(), by_x.end());
        const auto aside = [](const Hole& q, Vec at) {  // from the middle of a hole, or of a slot
            const Vec d = q.shape->at.back() - q.shape->at[0], p = at - q.shape->at[0];
            const double whole = d.x * d.x + d.y * d.y;
            return length(p - d * (whole > 0 ? std::clamp((p.x * d.x + p.y * d.y) / whole, 0.0, 1.0) : 0.0));
        };
        const auto around = [&](const Hole& q, int l) {
            const Hole* best = nullptr;
            const Vec at = q.shape->at[0];
            for (auto k = std::lower_bound(by_x.begin(), by_x.end(), std::pair(at.x - widest, -1)); k != by_x.end() && k->first <= at.x + widest; ++k)
                if (const Hole& o = all[size_t(k->second)]; &o != &q && o.from <= l && l <= o.to && o.on[size_t(l - o.from)] >= 0 && o.shape->r > q.shape->r && std::max(aside(o, at), aside(o, q.shape->at.back())) + q.shape->r <= o.shape->r + 1e-9
                    && (!best || o.shape->r > best->shape->r)) best = &o;
            return best;
        };
        for (const Hole& q : all) {
            int last = -1;
            const Hole* last_in = nullptr;
            double since = 0;  // mm of its wall, and what the lids add to that
            for (int l = q.from; l <= q.to; l++) {
                if (l > q.from) since += board.gap[size_t(l - 1)];
                int id = q.on[size_t(l - q.from)];
                double lid = 0;
                const Hole* in = nullptr;
                if (id < 0 && (in = around(q, l))) {
                    id = in->on[size_t(l - in->from)];
                    const double r = q.shape->r, wide = in->shape->r, d = aside(*in, q.shape->at[0]);
                    lid = std::acosh(std::max(1.0, (r * r + wide * wide - d * d) / (2 * r * wide))) / (2 * std::acos(-1.0) * material.copper * board.thick[l]) * q.siemens_mm;
                }
                if (id < 0) continue;
                if (last >= 0 && !(in && in == last_in)) joints.push_back({last, id, q.siemens_mm / (since + lid), q.via, q.pad});
                last = id; last_in = in; since = lid;
            }
        }
    }

    // A part is soldered to this pad: its metal is at one voltage, and solder joins that to all copper under it. So the current comes in near the edge
    // that it goes to, and what passes under a part goes through its metal as well.
    void metal_on(int p) {
        const Pad& pad = board.pads[p];
        const auto at = std::lower_bound(metal_at.begin(), metal_at.end(), std::pair(p, -1));
        if (pad.net != net || pad.plated || pad.layers.empty() || (at != metal_at.end() && at->first == p)) return;
        Contact c = touch(pad.layers.front(), shapes_of(pad));
        if (c.all < 1e-7) return;
        metal_at.insert(at, {p, int(rims.size())});
        const double area = c.all;
        rims.push_back({pad.layers.front(), -1, material.solder / board.solder * area, 0, std::move(c), 0, p});
    }
    static std::vector<const Shape*> shapes_of(const Pad& pad) {
        std::vector<const Shape*> shapes;
        for (const Shape& s : pad.shapes) shapes.push_back(&s);
        return shapes;
    }

    // Where the current of a terminal enters: the metal on its pad, or evenly over the pad if there is none, or the end of its leg on the part's side of the board.
    Contact contact_of(const Terminal& t) {
        const std::vector<int> enters = entered(board, t);
        Contact all;
        std::vector<std::pair<int, double>> metal;
        for (int p : enters) {
            const Pad& pad = board.pads[p];
            if (pad.net != net) throw std::runtime_error(pad.name + " isn't on " + board.nets[net]);
            if (const auto leg = std::lower_bound(leg_at.begin(), leg_at.end(), p, [](const auto& a, int b) { return a.first < b; }); leg != leg_at.end() && leg->first == p) {
                const std::vector<int>& on = leg->second;
                int rim = -1;
                for (size_t k = 0; k < on.size() && rim < 0; k++) rim = on[pad.back ? on.size() - 1 - k : k];
                if (rim < 0) throw std::runtime_error("the hole of " + pad.name + " has no copper round it");
                all.share.push_back({rims[rim].hub, 1.0});
                continue;
            }
            if (pad.layers.empty()) throw std::runtime_error(pad.name + " has no copper");
            if (const auto on = std::lower_bound(metal_at.begin(), metal_at.end(), std::pair(p, -1)); on != metal_at.end() && on->first == p) {
                const Rim& r = rims[on->second];
                metal.push_back({r.hub, r.around.all});
                continue;
            }
            if (board.solder > 0) { if (enters.size() > 1) continue; throw std::runtime_error(pad.name + " has no copper"); }
            Contact c = touch(pad.layers.front(), shapes_of(pad));
            if (c.all < 1e-7) { if (enters.size() > 1) continue; throw std::runtime_error(pad.name + " has no copper"); }
            for (Part& q : c.parts) { all.parts.push_back(q); all.all += c.all / double(c.parts.size()); }
        }
        if (all.parts.empty() && all.share.empty() && metal.empty()) throw std::runtime_error(t.name + " has no copper");
        if ((!all.parts.empty() || !metal.empty()) && !all.share.empty()) throw std::runtime_error(t.name + ": pads with and without a hole can't share a current");
        if (!all.parts.empty()) shares(all);
        for (auto& [i, w] : all.share) if (all.parts.empty()) w /= double(enters.size());
        double area = 0;
        for (const auto& [hub, mine] : metal) area += mine;
        for (const auto& [hub, mine] : metal) all.share.push_back({hub, mine / area});  // several pads share by their size
        return all;
    }

    // From pieces to corners: each corner's part of 1. Together they have to be 1 to the last digit: under a large pad the solder conducts 1e8 times as well as
    // the copper, and what thousands of additions round off there would leak to 0 V. So the whole is added up once more, with what each addition loses (Kahan).
    void shares(Contact& c) {
        double whole = 0, lost = 0;
        for (const Part& p : c.parts) for (const double w : p.w) { const double add = w - lost, sum = whole + add; lost = (sum - whole) - add; whole = sum; }
        c.all = whole;
        slot.resize(std::max<size_t>(slot.size(), corners), -1);
        std::vector<std::pair<int, double>> made_of;
        for (const Part& p : c.parts)
            for (int q = 0; q < 4; q++) {
                made_of.clear();
                spread(pieces[p.piece].corner[q], p.w[q] / c.all, made_of);
                for (const auto& [at, w] : made_of) {
                    if (slot[at] < 0) { slot[at] = int(c.share.size()); c.share.push_back({at, 0.0}); }
                    c.share[slot[at]].second += w;
                }
            }
        for (const auto& [i, w] : c.share) slot[i] = -1;
    }

    // The tip of a slanting cut end can fall in the next tile and touch nothing there. The end holds on to the part that most of it is on.
    void only_one_part() {
        if (std::none_of(rims.begin(), rims.end(), [](const Rim& r) { return r.length > 1e29 && r.around.parts.size() > 1; })) return;
        std::vector<int> up(corners);
        std::iota(up.begin(), up.end(), 0);
        const auto root = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
        const auto join = [&](int i, int j) { i = root(i); j = root(j); up[std::max(i, j)] = std::min(i, j); };
        for (const Piece& p : pieces) for (int k = 1; k < 4; k++) join(p.corner[0], p.corner[k]);
        for (int i = 0; i < corners; i++) if (between[i].a >= 0) { join(i, between[i].a); join(i, between[i].b); }
        std::vector<std::pair<int, double>> on;
        for (Rim& r : rims) if (r.length > 1e29) {
            on.clear();
            const auto weight = [](const Part& p) { return p.w[0] + p.w[1] + p.w[2] + p.w[3]; };
            for (const Part& p : r.around.parts) {
                const int part = root(pieces[p.piece].corner[0]);
                const auto at = std::find_if(on.begin(), on.end(), [&](const auto& q) { return q.first == part; });
                if (at == on.end()) on.push_back({part, weight(p)}); else at->second += weight(p);
            }
            if (on.size() < 2) continue;
            const auto best = *std::max_element(on.begin(), on.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
            std::erase_if(r.around.parts, [&](const Part& p) { return root(pieces[p.piece].corner[0]) != best.first; });
            r.around.all = best.second;
        }
    }

    void number_corners() {
        std::vector<int> begins(scans.size() + 1, 0);  // each layer by itself, then one after the other
        std::vector<std::vector<int>> number(scans.size());
        team.run(int(scans.size()), [&](int k) {
            Layer& l = scans[k];
            number[k].assign(l.same.size(), -1);
            for (size_t i = 0; i < l.same.size(); i++) {
                int& mine = number[k][size_t(corner_root(l, int(i)))];
                if (mine < 0) mine = begins[size_t(k) + 1]++;
                pieces[l.first + i / 4].corner[i % 4] = mine;
            }
        });
        for (size_t k = 0; k < scans.size(); k++) begins[k + 1] += begins[k];
        corners = begins.back();
        between.resize(corners);
        team.run(int(scans.size()), [&](int k) {
            Layer& l = scans[k];
            const int first = begins[k];
            const auto at = [&](int i) { return first + number[k][size_t(corner_root(l, i))]; };
            if (first) for (size_t i = 0; i < l.same.size(); i += 4) for (int& c : pieces[l.first + i / 4].corner) c += first;
            for (const Hang& g : l.hangs) between[at(g.fine)] = {at(g.a), at(g.b), g.part};
            l.same = {}; l.hangs = {}; l.copper = {}; l.holes = {}; l.edge = {};
        });
        only_one_part();
        for (Rim& r : rims) { shares(r.around); r.hub = corners++; }
        between.resize(corners);
    }
public:
    // What a corner is made of: itself, or parts of the corners it lies between, and so on.
    void spread(int i, double part, std::vector<std::pair<int, double>>& out) const {
        const Tie& t = between[i];
        if (t.a < 0) { out.push_back({i, part}); return; }
        spread(t.a, part * (1 - t.part), out);
        spread(t.b, part * t.part, out);
    }
private:

    // A block of s x s cells is allowed where every cell is at least s cells away from anything but plain copper. Then
    // blocks side by side never differ by more than a factor of two.
    void make_blocks() {
        std::vector<char> plain(pieces.size()), gone(pieces.size(), 0);
        for (size_t i = 0; i < pieces.size(); i++) plain[i] = pieces[i].m.a > 1 - 1e-9;
        for (const Contact& c : contacts) for (const Part& p : c.parts) plain[p.piece] = 0;
        for (const Rim& r : rims) for (const Part& p : r.around.parts) plain[p.piece] = 0;
        std::vector<std::vector<int>> group(size_t(kLevels) * scans.size());  // each layer and size of cell by itself: they have no corner of a block in common
        team.run(int(scans.size()), [&](int l) { for (size_t i = scans[l].first, end = l + 1 < int(scans.size()) ? size_t(scans[l + 1].first) : pieces.size(); i < end; i++) if (plain[i]) group[size_t(l) * kLevels + pieces[i].level].push_back(int(i)); });
        std::vector<std::vector<Element>> blocks(group.size());
        team.run(int(group.size()), [&](int g) { if (!group[g].empty()) blocks_among(group[g], gone, blocks[g]); });
        for (const auto& b : blocks) elements.insert(elements.end(), b.begin(), b.end());
        // two blocks of the same size share a side: nothing uses the corner halfway, so it doesn't matter that it is tied
        for (size_t i = 0; i < pieces.size(); i++)
            if (!gone[i]) elements.push_back({int(i), 1, {pieces[i].corner[0], pieces[i].corner[1], pieces[i].corner[2], pieces[i].corner[3]}});
    }
    void blocks_among(const std::vector<int>& among, std::vector<char>& gone, std::vector<Element>& out) {  // all on one layer and of one level
        if (among.size() < 49) return;  // the smallest block is 2 by 2, with room round it
        int x0 = 1 << 30, y0 = 1 << 30, x1 = 0, y1 = 0;
        for (int i : among) { const Piece& p = pieces[i]; x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        const int nx = x1 - x0 + 1, ny = y1 - y0 + 1, w = nx + 2;
        if (double(nx) * ny > 6.0 * double(among.size()) && std::max(nx, ny) > 32) {  // mostly empty, such as a track across the board: each half by itself
            std::vector<int> half[2];
            for (int i : among) half[nx > ny ? pieces[i].x - x0 > nx / 2 : pieces[i].y - y0 > ny / 2].push_back(i);
            for (const auto& one : half) blocks_among(one, gone, out);
            return;
        }
        std::vector<int> at(size_t(nx) * ny, -1);
        for (int i : among) at[size_t(pieces[i].y - y0) * nx + pieces[i].x - x0] = i;
        std::vector<int> far(size_t(nx + 2) * (ny + 2), 0);  // steps to the nearest cell that isn't plain, diagonal ones too
        for (int y = 1; y <= ny; y++) for (int x = 1; x <= nx; x++) {
            int* f = &far[size_t(y) * w + x];
            if (at[size_t(y - 1) * nx + x - 1] >= 0) *f = 1 + std::min({f[-1], f[-w - 1], f[-w], f[-w + 1]});
        }
        for (int y = ny; y >= 1; y--) for (int x = nx; x >= 1; x--) {
            int* f = &far[size_t(y) * w + x];
            if (*f) *f = std::min(*f, 1 + std::min({f[1], f[w - 1], f[w], f[w + 1]}));
        }
        // the least distance in each block of 1, 2, 4 ... cells
        std::vector<std::vector<int>> least{std::vector<int>(size_t(nx) * ny)};
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) least[0][size_t(y) * nx + x] = far[size_t(y + 1) * w + x + 1];
        int mx = nx, my = ny;
        while (mx > 1 && my > 1 && least.size() < 12) {
            const std::vector<int>& b = least.back();
            const int cx = mx / 2, cy = my / 2;
            std::vector<int> c(size_t(cx) * cy);
            for (int y = 0; y < cy; y++) for (int x = 0; x < cx; x++) {
                const int* p = &b[size_t(2 * y) * mx + 2 * x];
                c[size_t(y) * cx + x] = std::min({p[0], p[1], p[mx], p[mx + 1]});
            }
            least.push_back(std::move(c));
            mx = cx; my = cy;
        }
        const auto cell_at = [&](int x, int y) -> const Piece& { return pieces[at[size_t(y) * nx + x]]; };
        for (int k = int(least.size()) - 1; k > 0; k--) {
            const int s = 1 << k, bx = nx >> k, by = ny >> k;
            for (int y = 0; y < by; y++) for (int x = 0; x < bx; x++) {
                if (least[k][size_t(y) * bx + x] < s * kCalm) continue;
                const int X = x * s, Y = y * s, e = s - 1, half = s / 2;
                if (gone[at[size_t(Y) * nx + X]]) continue;  // inside a larger one
                for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) gone[at[size_t(Y + j) * nx + X + i]] = 1;
                const int c[4] = {cell_at(X, Y).corner[0], cell_at(X + e, Y).corner[1], cell_at(X, Y + e).corner[2], cell_at(X + e, Y + e).corner[3]};
                out.push_back({at[size_t(Y) * nx + X], s, {c[0], c[1], c[2], c[3]}});
                between[cell_at(X + half, Y).corner[0]] = {c[0], c[1]};
                between[cell_at(X, Y + half).corner[0]] = {c[0], c[2]};
                between[cell_at(X + e, Y + half).corner[1]] = {c[1], c[3]};
                between[cell_at(X + half, Y + e).corner[2]] = {c[2], c[3]};
            }
        }
    }
};

struct Answer {
    std::vector<State> states;
    std::vector<double> off;         // of the states that are judged: how far the heat, and the voltage at any pin against the largest, can be off in each state: a part of 1
    std::vector<std::vector<double>> change;  // of the volts at each pin in each state: how much of them is what is still expected to change, by the last time that the cells got smaller
    std::vector<std::vector<double>> earlier; // the same, by the time before that. One of them can be small by chance
    std::vector<std::string> alone;  // pins of which some pads aren't joined to the rest
    std::vector<int> first;          // for each pin the first pin it is joined to: its volts are against that one
    double mismatch = 0;
    int cells = 0, rounds = 0;       // how much work it was; none if it was remembered
    int was_cells = 0;               // and then: when it was worked out
};

// Smaller cells where the answer needs them, until every cell adds the same to the error: that costs the least. How much each
// may add follows from what is `allowed` in all, by the estimate.
// A tile that can shift the voltage at a terminal by more than this part of what is allowed gets finer; and for the bar, by
// more than the second.
static constexpr double kShift = 0.1, kShown = 0.01;
inline std::vector<unsigned char> finer(const Conductor& c, const std::vector<double>& doubt, double allowed) {
    constexpr int kMost = 3;
    constexpr double kGain = 1.4, kGrowth = 1.5;  // cells half the size: the error falls by 2^1.4, and there are 2^1.5 times as many
    const std::vector<int> inside = c.elements_in_tiles();
    std::vector<unsigned char> next;
    double low = 1e-16, high = 1;
    for (int k = 0; k <= 40; k++) {
        const double each = k < 40 ? std::sqrt(low * high) : low;  // one tile can be a jump: at the end the side with less error
        double left = 0;
        next = c.level;
        for (size_t t = 0; t < next.size(); t++) {
            double e = doubt[t], n = inside[t], shift = c.pin[t];
            int up = 0;
            for (; up < kMost && n > 0 && (e > each * n || shift > kShift * allowed) && next[t] + 1 < Conductor::kLevels; up++) { next[t]++; e /= std::exp2(kGain); shift /= std::exp2(kGain); n *= std::exp2(kGrowth); }
            if (up < kMost && next[t] + 1 < Conductor::kLevels) left += e;  // what is as fine as it gets is no reason to refine the rest
        }
        if (left > allowed) high = each; else low = each;
    }
    return next;
}
// Half the size in those tiles that together make up nine tenths of one doubt.
inline void halve_for(const Conductor& c, const std::vector<double>& doubt, std::vector<unsigned char>& next) {
    std::vector<int> order(doubt.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int x, int y) { return doubt[x] > doubt[y]; });
    double left = std::accumulate(doubt.begin(), doubt.end(), 0.0);
    const double few = left / 10;
    for (int t : order) {
        if (left <= few) break;
        left -= doubt[t];
        next[t] = std::min<int>(c.level[t] + 1, Conductor::kLevels - 1);
    }
}

static constexpr size_t kSmall = 1500;  // cells
// Half the size in every tile that matters: all but those that together add a tenth of the estimate.
inline std::vector<unsigned char> halved(const Conductor& c, const std::vector<double>& doubt, double certain) {
    // The estimate is blind in some tiles, and what it doesn't see doesn't show in the change either. In a large net that
    // drowns; a small net can afford to have every cell halved.
    if (c.elements.size() < kSmall) {
        std::vector<unsigned char> all = c.level;
        for (unsigned char& l : all) if (l + 1 < Conductor::kLevels) l++;
        return all;
    }
    std::vector<unsigned char> next = c.level;
    halve_for(c, doubt, next);
    for (size_t t = 0; t < next.size(); t++) if (c.pin[t] > kShown * certain) next[t] = std::min<int>(c.level[t] + 1, Conductor::kLevels - 1);
    return next;
}

// Coarse cells first. The estimate says where they are too coarse, but not well by how much. So at the end the cells that
// matter are halved once more, and the change says what is left. The error falls by 2 to 4 times then: 2.4 is counted on, and
// in a small net, with few cells between one corner and the next, only 2.
// The change says nothing when the heat fell (with the same copper it can only rise: the edges cut the cells differently, and
// that hides the rest), or when it is no smaller than the change before. Then all that matter are halved again.
// Sees every round: for who wants to know more than the volts at the pins. It says where it needs smaller cells for that.
struct Finer { int layer; Vec at; double cell; };
using Look = std::function<std::vector<Finer>(const Conductor&, const NetCopper&)>;
struct Cut { NetCopper copper; double cell = 0; std::vector<unsigned char> level; };  // how the copper was cut for the last round

inline Answer answer(const Board& b, int net, const std::vector<Terminal>& pins, const std::vector<std::vector<double>>& amps, double cell = 0, double certain = 0.005, int threads = 1, bool straight = true, Cut* cut = nullptr, const Look& look = {}, size_t judged = 0) {
    if (!judged) judged = amps.size();
    if (!(certain >= 7e-4)) throw std::invalid_argument("no answer is surer than 0.05%: the copper in a cell is measured along lines");
    if (!(cell > 0)) cell = std::clamp(6 * edge_of(b, net) / 12500, 0.1, 0.6);
    // Copper is seen on 16 lines in a cell. A slanting track narrower than from one line to the next would fall apart. (Under
    // 0.04 mm it is no track, nobody can make those, but the outline of something that is filled.)
    for (const Copper& c : b.copper) if (c.net == net && c.shape.at.size() == 2 && c.shape.r >= 0.02) cell = std::min(cell, 15 * c.shape.r);
    const NetCopper copper = copper_of(b, net, straight ? 2 * cell : 1e30);
    Answer a;
    std::vector<unsigned char> level;
    std::vector<State> before, change;  // change: from the coarser to the finer of the two rounds that show it
    std::vector<State> first;           // the round before `before`
    constexpr int kRounds = 7, kMostRounds = 12, kCheap = 50'000;  // cells of all rounds: below that one more round takes milliseconds, and the first ones may each find only one more bend
    std::vector<double> step;  // how much the heat changed in the round before
    std::vector<double> missed;  // and how much was still missing after it, by the slopes
    bool partly = false;       // in that round only the worst cells got smaller, so the next change needn't be less than that one: then it has to be less than what was missing
    bool small = false;        // so few cells that every one was halved
    enum { looking, all, some } halving = looking;  // what was halved for this round: nothing yet, all that matters, or only for what was in doubt
    std::vector<std::pair<int, int>> open;          // state and pin that are in doubt; pin -1: the heat
    try {
    Sparse solver(threads);
    auto now_cut = std::make_unique<Conductor>(b, net, copper, cell, pins, std::vector<unsigned char>{}, &solver.helpers());  // how the copper is cut in this round
    level = now_cut->narrow_places();
    now_cut->thin_copper(copper, level);
    for (a.rounds = 1;; a.rounds++) {
        if (a.rounds > 1 || level != now_cut->level) { now_cut.reset(); now_cut = std::make_unique<Conductor>(b, net, copper, cell, pins, level, &solver.helpers()); }
        Conductor& c = *now_cut;
        const std::vector<State> now = c.solve(pins, amps, solver, pins.size() > 2 ? 4 : 0);
        if (cut) *cut = {copper, cell, level};
        std::vector<double> doubt;
        std::vector<Finer> finer_at;
        solver.helpers().run(look ? 2 : 1, [&](int which) { if (which == 0) doubt = c.doubt(now, judged); else finer_at = look(c, copper); });  // the one asks nothing of the other
        a.alone = c.alone; a.first = c.firsts(); a.mismatch = std::max(a.mismatch, c.mismatch); a.cells += int(c.elements.size());
        if (halving != looking) {
            if (halving == all) {
                change = now;
                for (size_t s = 0; s < now.size(); s++) {
                    change[s].heat -= before[s].heat;
                    for (size_t t = 0; t < pins.size(); t++) change[s].volts[t] -= before[s].volts[t];
                }
            } else for (const auto& [s, t] : open)
                (t < 0 ? change[s].heat : change[s].volts[t]) = t < 0 ? now[s].heat - before[s].heat : now[s].volts[t] - before[s].volts[t];
            open.clear();
            a.states = now;
            a.off.assign(now.size(), 0.0);
            a.change.assign(now.size(), std::vector<double>(pins.size(), 0.0));
            a.earlier = a.change;
            for (size_t s = 0; s < now.size(); s++) for (size_t t = 0; t < pins.size(); t++) a.earlier[s][t] = first.empty() ? now[s].volts[t] - before[s].volts[t] : before[s].volts[t] - first[s].volts[t];
            double most = 0;
            bool settled = true;
            const double left = small ? 1.0 : 1 / 1.4;  // of the change
            const bool last = a.rounds >= (a.cells < kCheap ? kMostRounds : kRounds);
            for (size_t s = 0; s < now.size(); s++) {
                if (!(now[s].heat > 0)) continue;
                const double rose = (now[s].heat - before[s].heat) / now[s].heat;
                const bool even = rose > -1e-5 && (step.empty() || rose < 1e-3 || rose < 0.7 * step[s] || (partly && rose < 0.7 * missed[s]));
                const bool counts = s < judged;
                if (counts) settled = settled && even && (!step.empty() || c.elements.size() > 1000);  // with so few cells one change can be small by chance
                // What is still missed in the smallest cells there are can't show in any change: copper that touches over less
                // than such a cell. It belongs in what we say, but no smaller cells elsewhere make it less.
                double stuck = 0, least = c.off[s];
                if (counts) for (size_t t = 0; t < c.level.size(); t++) if (c.level[t] + 1 == Conductor::kLevels) stuck += c.miss[s][t] / now[s].heat;
                // the copper in a cell is measured along lines: that counts for up to 0.05%
                const auto judge = [&](double change, double whole, int t) {
                    const double off = std::abs(change) * left / whole + 5e-4;
                    a.off[s] = std::max({a.off[s], off + stuck, c.off[s]});  // never surer than the estimate itself
                    least = std::max(least, off);
                    if (counts && off > certain) open.push_back({int(s), t});
                    return change * left;
                };
                a.states[s].heat += judge(change[s].heat, now[s].heat, -1);
                for (size_t t = 0; t < pins.size(); t++) a.states[s].volts[t] += a.change[s][t] = judge(change[s].volts[t], Conductor::spread_of(now[s]), int(t));
                if (!even && last) a.off[s] = std::max({a.off[s], std::abs(rose), step.empty() ? 0.0 : std::abs(step[s])});
                if (counts) most = std::max(most, least);
            }
            if ((most <= certain && settled) || last) return a;
        }
        if (!before.empty()) {
            step.assign(now.size(), 0.0);
            for (size_t s = 0; s < now.size(); s++) if (now[s].heat > 0) step[s] = (now[s].heat - before[s].heat) / now[s].heat;
        }
        partly = !before.empty() && halving == looking;
        missed = c.off;
        first = std::move(before);
        before = now;
        small = c.elements.size() < kSmall;
        // A few things in doubt: only the cells that decide those. Else all that matter.
        constexpr size_t kFew = 8;
        if (halving != looking && !open.empty() && open.size() <= kFew && c.elements.size() >= kSmall) {
            std::vector<std::pair<int, int>> at;
            level = c.level;
            for (const auto& q : open) if (q.second >= 0) at.push_back(q); else {
                std::vector<double> mine = c.miss[q.first];
                halve_for(c, mine, level);
            }
            if (!at.empty()) for (const std::vector<double>& mine : c.shifts(now, at, solver)) halve_for(c, mine, level);
            halving = some;
        } else {
            if (halving != looking || !(*std::max_element(c.off.begin(), c.off.end()) > 2 * certain)) halving = all;
            level = halving == all ? halved(c, doubt, certain) : finer(c, doubt, 1.5 * certain);
            if (level == c.level) { halving = all; level = halved(c, doubt, certain); }
        }
        for (const Finer& q : finer_at) { const size_t t = c.tile_at(q.layer, q.at); level[t] = std::max<int>(level[t], c.level_for(q.cell)); }
        const std::vector<int> inside = c.elements_in_tiles();
        double next = 0;
        for (size_t t = 0; t < level.size(); t++) next += inside[t] * std::exp2(2.0 * (level[t] - c.level[t]));
        if (next * kBytesOfCell > 3 * most_bytes) throw TooLarge("cells");  // most cells lie along edges and only double: see how many it gets
    }
    } catch (const TooLarge&) {
        // Less sure is better than nothing. It says so itself.
        if (a.states.empty() && certain < 0.03) return answer(b, net, pins, amps, cell, 3 * certain, threads, straight, cut, look, judged);
        if (a.states.empty()) throw std::runtime_error("the copper of " + b.nets[net] + " takes more than " + std::to_string(int(std::ceil(most_bytes / 1e6))) + " MB to calculate, even roughly");
        for (size_t k = 0; k < step.size(); k++) a.off[k] = std::max(a.off[k], std::abs(step[k]));  // not settled yet: it can be off by as much as it still moved
        return a;
    }
}
