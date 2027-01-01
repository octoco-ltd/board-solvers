// nearby.hpp: which copper that nobody drives answers all the same. A current can go round in an area, in a ring of track, in many small areas that touch, and between two layers that vias join at
// both ends. A track that only branches can't carry any, so most of a board doesn't count.
//
// Looked at in small squares, net by net: copper that is wide, holes that copper goes round, and how far apart the vias lie that join the same two pieces.
#pragma once
#include "../parts/board.hpp"
#include "../parts/threads.hpp"
#include <cstdint>
#include <numeric>
#include <set>

struct Region { Vec low{1e30, 1e30}, high{-1e30, -1e30}; void take(Vec v, double r = 0) { low = {std::min(low.x, v.x - r), std::min(low.y, v.y - r)}; high = {std::max(high.x, v.x + r), std::max(high.y, v.y + r)}; } };
inline bool meet(const Region& a, const Region& b) { return a.low.x < b.high.x && a.high.x > b.low.x && a.low.y < b.high.y && a.high.y > b.low.y; }
inline Region region_of(const Shape& s) { Region r; for (Vec v : s.at) r.take(v, s.r); return r; }

// Can a current go round an area of `least` mm2 or more in the copper of this net, here?
class Round {
public:
    Round(const Board& b, const std::vector<const Copper*>& copper, const std::vector<const Via*>& vias, const std::vector<const Pad*>& pads, const Region& here, double least, double fine = 0.2) {
        Region all;
        for (const Copper* c : copper) { const Region r = region_of(c->shape); all.take(r.low); all.take(r.high); }
        all.low = {std::max(all.low.x, here.low.x), std::max(all.low.y, here.low.y)}; all.high = {std::min(all.high.x, here.high.x), std::min(all.high.y, here.high.y)};
        const double wide = all.high.x - all.low.x, high = all.high.y - all.low.y;
        if (!(wide > 0 && high > 0) || (wide + 1) * (high + 1) < least) return;
        step = std::max(fine, std::max(wide, high) / 1600); low = all.low - Vec{2 * step, 2 * step};
        nx = int(wide / step) + 5; ny = int(high / step) + 5;
        const int layers = int(b.layers.size());
        std::vector<std::vector<int>> piece{size_t(layers)};  // of each square: 0 is no copper, else which piece
        std::vector<double> size{0};                                              // of each piece: its wide copper, and the holes it goes round
        for (int l = 0; l < layers; l++) {
            std::vector<int>& at = piece[size_t(l)];
            bool some = false;
            for (const Copper* c : copper) if (c->layer == l) { if (at.empty()) at.assign(size_t(nx) * ny, 0); some = true; mark(at, c->shape); }
            for (const Pad* p : pads) for (int k : p->layers) if (k == l) for (const Shape& s : p->shapes) { if (at.empty()) at.assign(size_t(nx) * ny, 0); mark(at, s); }
            if (some) { pieces(at, size); if (*std::max_element(size.begin(), size.end()) >= least) { found = true; return; } }
        }
        // Two pieces on two layers, joined at two places far apart: a current goes along the one and back along the other
        std::vector<int> of(size.size());
        std::iota(of.begin(), of.end(), 0);
        const auto root = [&](int i) { while (of[size_t(i)] != i) i = of[size_t(i)] = of[size_t(of[size_t(i)])]; return i; };
        struct Joint { int a, b; Vec at; double high; };
        std::vector<Joint> joints;
        const auto join = [&](Vec at, int from, int to) {
            int last = 0; double up = 0;
            for (int l = from; l <= to; l++) {
                if (l > from) up += b.gap[size_t(l) - 1];
                const int x = int((at.x - low.x) / step), y = int((at.y - low.y) / step);
                if (x < 0 || y < 0 || x >= nx || y >= ny || piece[size_t(l)].empty()) continue;
                const int p = piece[size_t(l)][size_t(y) * nx + x];
                if (p <= 0) continue;
                if (last && last != p) joints.push_back({last, p, at, up});
                if (last != p) { last = p; up = 0; }
            }
        };
        for (const Via* v : vias) join(v->at, v->from, v->to);
        for (const Pad* p : pads) if (p->plated && !p->shapes.empty() && !p->shapes[0].at.empty()) { const Region r = region_of(p->shapes[0]); join((r.low + r.high) * 0.5, 0, layers - 1); }
        std::vector<std::vector<Vec>> places(size.size());
        for (const Joint& j : joints) {
            const int a = root(j.a), c = root(j.b);
            if (a == c) { for (Vec v : places[size_t(a)]) if (length(v - j.at) * j.high * 4 >= least) { found = true; return; } }
            else { of[size_t(c)] = a; places[size_t(a)].insert(places[size_t(a)].end(), places[size_t(c)].begin(), places[size_t(c)].end()); }
            places[size_t(a)].push_back(j.at);
        }
    }
    bool found = false;

private:
    void mark(std::vector<int>& at, const Shape& s) const {
        const auto column = [&](double x) { return std::clamp(int((x - low.x) / step), 0, nx - 1); };
        const auto row = [&](double y) { return std::clamp(int((y - low.y) / step), 0, ny - 1); };
        const bool area = s.at.size() > 2;
        // A square whose middle lies in the copper, and every one that a line passes: so a thin track holds together, and two that run side by side don't become one where a square fits between them
        const double r = s.r, along = 0.71 * step;
        for (size_t i = 0; i + (area ? 0 : 1) < s.at.size(); i++) {
            const Vec p = s.at[i], d = s.at[(i + 1) % s.at.size()] - p;
            const double l = d.x * d.x + d.y * d.y;
            const double far = std::max(r, along);
            for (int y = row(std::min(p.y, p.y + d.y) - far); y <= row(std::max(p.y, p.y + d.y) + far); y++) for (int x = column(std::min(p.x, p.x + d.x) - far); x <= column(std::max(p.x, p.x + d.x) + far); x++) {
                const Vec e = low + Vec{(x + 0.5) * step, (y + 0.5) * step} - p;
                if (length(e - d * (l > 0 ? std::clamp((e.x * d.x + e.y * d.y) / l, 0., 1.) : 0)) <= far) at[size_t(y) * nx + x] = -1;
            }
        }
        if (!area) return;
        const Region all = region_of(s);
        for (int y = row(all.low.y); y <= row(all.high.y); y++) {  // what lies inside, row by row
            const double v = low.y + (y + 0.5) * step;
            std::vector<std::pair<double, int>> cuts;
            for (size_t i = 0, j = s.at.size() - 1; i < s.at.size(); j = i++) if ((s.at[i].y > v) != (s.at[j].y > v)) cuts.push_back({s.at[i].x + (s.at[j].x - s.at[i].x) * (v - s.at[i].y) / (s.at[j].y - s.at[i].y), s.at[i].y > v ? 1 : -1});
            std::sort(cuts.begin(), cuts.end());
            int turns = 0;
            for (size_t i = 0; i + 1 < cuts.size(); i++) if (turns += cuts[i].second; turns) for (int x = std::max(0, int((cuts[i].first - low.x) / step + 0.5)); x < nx && low.x + (x + 0.5) * step < cuts[i + 1].first; x++) at[size_t(y) * nx + x] = -1;
        }
    }
    // Numbers the pieces of one layer, and adds up what each has of wide copper and of holes
    void pieces(std::vector<int>& at, std::vector<double>& size) const {
        const double one = step * step;
        std::vector<int> todo;
        const auto flood = [&](int start, int from, int to, bool corners) {
            size_t count = 0;
            todo.assign(1, start); at[size_t(start)] = to;
            while (!todo.empty()) {
                const int i = todo.back(); todo.pop_back(); count++;
                const int x = i % nx, y = i / nx;
                for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) if ((u || v) && (corners || !u || !v) && x + u >= 0 && x + u < nx && y + v >= 0 && y + v < ny) if (int& q = at[size_t(y + v) * nx + x + u]; q == from) { q = to; todo.push_back((y + v) * nx + x + u); }
            }
            return count;
        };
        const int first = int(size.size());
        for (int i = 0; i < nx * ny; i++) if (at[size_t(i)] == -1) { flood(i, -1, int(size.size()), true); size.push_back(0); }
        // How much copper lies in squares of 2 mm that are all copper
        const int w = std::max(2, int(std::lround(2 / step)));
        std::vector<int> sum(size_t(nx + 1) * (ny + 1), 0), covers(size_t(nx + 1) * (ny + 1), 0);
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) sum[size_t(y + 1) * (nx + 1) + x + 1] = sum[size_t(y) * (nx + 1) + x + 1] + sum[size_t(y + 1) * (nx + 1) + x] - sum[size_t(y) * (nx + 1) + x] + (at[size_t(y) * nx + x] > 0);
        const auto among = [&](const std::vector<int>& s, int x0, int y0, int x1, int y1) { return s[size_t(y1) * (nx + 1) + x1] - s[size_t(y0) * (nx + 1) + x1] - s[size_t(y1) * (nx + 1) + x0] + s[size_t(y0) * (nx + 1) + x0]; };
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) covers[size_t(y + 1) * (nx + 1) + x + 1] = covers[size_t(y) * (nx + 1) + x + 1] + covers[size_t(y + 1) * (nx + 1) + x] - covers[size_t(y) * (nx + 1) + x] + (x + w <= nx && y + w <= ny && among(sum, x, y, x + w, y + w) == w * w);
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) if (const int p = at[size_t(y) * nx + x]; p > 0 && among(covers, std::max(0, x - w + 1), std::max(0, y - w + 1), x + 1, y + 1) > 0) size[size_t(p)] += one;
        // Holes: what can't be reached from outside. The lower left corner of the raster is always free
        flood(0, 0, -2, false);
        for (int i = 0; i < nx * ny; i++) if (at[size_t(i)] == 0) { const int round = i > 0 ? at[size_t(i) - 1] : 0; const size_t count = flood(i, 0, -3, false); if (round >= first) size[size_t(round)] += double(count) * one; }
        for (int& v : at) v = std::max(v, 0);
    }
    Vec low;
    double step = 0.2;
    int nx = 0, ny = 0;
};

// Every net but those in `but`, and number 0 for copper on no net, in which a current can go round an area of `least` mm2, here
inline std::set<int> nets_that_answer(const Board& b, const std::set<int>& but, const Region& here, double least, Team& team) {
    struct Net { std::vector<const Copper*> copper; std::vector<const Via*> vias; std::vector<const Pad*> pads; bool answers = false; };
    std::vector<Net> nets(b.nets.size());
    for (const Copper& c : b.copper) if (c.net >= 0 && !but.contains(c.net) && meet(region_of(c.shape), here)) nets[size_t(c.net)].copper.push_back(&c);
    for (const Via& v : b.vias) if (v.net >= 0 && !nets[size_t(v.net)].copper.empty()) nets[size_t(v.net)].vias.push_back(&v);
    for (const Pad& p : b.pads) if (p.net >= 0 && size_t(p.net) < nets.size() && !nets[size_t(p.net)].copper.empty()) nets[size_t(p.net)].pads.push_back(&p);
    team.run(int(nets.size()), [&](int n) {
        Net& q = nets[size_t(n)];
        if (q.copper.empty()) return;
        for (const Copper* c : q.copper) if (c->shape.at.size() > 2 && std::abs(kicad::area(c->shape.at)) > 25) { q.answers = true; return; }
        // A quick look first, and a closer one where that found something: bends of a track close together can look like an area
        for (double fine : {0.2, 0.05}) if (!(q.answers = Round(b, q.copper, q.vias, q.pads, here, least, fine).found)) return;
    });
    std::set<int> all;
    for (size_t n = 0; n < nets.size(); n++) if (nets[n].answers) all.insert(int(n));
    return all;
}
