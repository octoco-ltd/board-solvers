// coupling.hpp: every square feels every other one, by 1/distance, without adding up all pairs. Knows no physics.
//
//   Coupling all(squares, h, heights, team);      squares of side h / 2^level on flat sheets at these heights
//   Coupling all(squares, h, heights, team, thick);    a sheet can also be two faces so far apart, each with half of what the square holds; what it feels is then the mean of both
//   Coupling all(squares, h, heights, team, thick, images);    what lies behind the sheets can answer with images of them: images(a, b) lists how far away they are, and how strong
//   When the second half of the squares is the first half again, in the same order on other sheets (the two faces of the same copper), it sees that and does the work for both at once.
//   Coupling all(points, sheet, h, heights, thick, near, team);    points on sheets instead of squares: what is far goes as above, near(i, j) says what those close by do to each other. No box is smaller than h
//   all.add(in, out);                             out[i] = sum over j of in[j] * (the mean of 1/r between a point of i and one of j), four values for each square at once
//
// Far away a group of squares is a few numbers: what it does at 4 x 4 points of the box round it, on every sheet (Chebyshev interpolation, the "black-box" fast multipole
// method of Fong and Darve, 2009). Boxes are cut in four until few squares are left. Two boxes with at least one between them talk through those points; neighbours by exact
// integrals, which are the same for every pair that lies the same way, so they are worked out once.
// From afar sheets close together look alike: of all sheets only the few mixtures are passed across that matter at the distance of that size of box.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <tuple>
#include <vector>
#include "threads.hpp"

struct Square { int x, y, level, sheet; };  // from (x, y) to (x+1, y+1), counted in squares of its own level

// The mean of 1/r between two flat rectangles a x b and c x d in parallel planes, their middles (x, y, z) apart: exact, 16 values of the function whose fourth derivative is 1/r.
inline double mean_inverse(double x, double y, double z, double a, double b, double c, double d) {
    const auto corner = [z](double u, double v) {
        const double r = std::sqrt(u * u + v * v + z * z);
        // u ln(u + r) loses its digits for u far below zero: ln(u + r) = ln(v^2 + z^2) - ln(r - u), and what doesn't depend on u falls away in the sum
        const auto log_of = [r](double p, double q2) { return p > 0 ? std::log(p + r) : q2 > 0 ? std::log(q2) - std::log(r - p) : 0; };
        return (u * u - z * z) / 2 * v * log_of(v, u * u + z * z) + (v * v - z * z) / 2 * u * log_of(u, v * v + z * z) - (u * u + v * v - 2 * z * z) * r / 6 - (z != 0 && r > 0 ? u * v * z * std::atan(u * v / (z * r)) : 0);
    };
    const double u[4] = {x + (a + c) / 2, x - (a + c) / 2, x + (a - c) / 2, x - (a - c) / 2}, v[4] = {y + (b + d) / 2, y - (b + d) / 2, y + (b - d) / 2, y - (b - d) / 2};
    double sum = 0;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) sum += ((i < 2) == (j < 2) ? 1 : -1) * corner(u[i], v[j]);
    return sum / (a * b * c * d);
}

class Coupling {
    typedef float Four __attribute__((vector_size(16)));
    static Four load(const float* p) { Four v; __builtin_memcpy(&v, p, sizeof v); return v; }
    static void more(float* p, Four v) { v += load(p); __builtin_memcpy(p, &v, sizeof v); }
public:
    static constexpr int kValues = 4;
    struct Image { double away, times; };  // of sheet b as sheet a sees it: so far above or below, and so many times what it holds
    using Images = std::function<std::vector<Image>(int a, int b)>;
    Coupling(const std::vector<Square>& squares, double h, const std::vector<double>& heights, Team& team, const std::vector<double>& thick = {}, const Images& images = {}, int points = 4, int full = 70)
        : team(team), n(int(squares.size())), sheets(int(heights.size())), p(points), pp(points * points), height(heights) {
        std::vector<int> upper(heights.size(), -1);  // of each sheet, the one with its other face
        const size_t half_ = squares.size() / 2;
        bool twins = n > 0 && n % 2 == 0;
        for (size_t i = 0; twins && i < half_; i++) {
            const Square &a = squares[i], &b = squares[i + half_];
            int& u = upper[size_t(a.sheet)];
            if (u < 0) u = b.sheet;
            twins = a.x == b.x && a.y == b.y && a.level == b.level && a.sheet != b.sheet && u == b.sheet;
        }
        if (twins) { faces = 2; n /= 2; }
        for (int f_ = 0; f_ < faces; f_++) for (int a = 0; a < sheets; a++) face.push_back(f_ && upper[size_t(a)] >= 0 ? upper[size_t(a)] : a);
        const std::vector<Square> all(squares.begin(), squares.begin() + n);
        for (const Square& s : all) finest = std::max(finest, s.level);
        unit = h / (1 << finest);
        for (const Square& s : all) { const int side = 1 << (finest - s.level); low[0] = std::min<int64_t>(low[0], int64_t(s.x) * side); low[1] = std::min<int64_t>(low[1], int64_t(s.y) * side); }
        // Boxes lie on the lattice of the largest squares, so that no square crosses a border
        const int64_t largest = int64_t(1) << finest;
        for (int64_t& v : low) v = (v >= 0 ? v / largest : -((-v + largest - 1) / largest)) * largest;
        sheets_apart(h, thick, images);
        plant(all, full);
        make();
    }
    Coupling(const std::vector<std::array<double, 2>>& points, const std::vector<int>& sheet, double h, const std::vector<double>& heights, const std::vector<double>& thick, const std::function<double(int, int)>& near, Team& team, int full = 60)
        : team(team), n(int(points.size())), sheets(int(heights.size())), p(4), pp(16), unit(h), height(heights) {
        std::vector<Square> squares;
        for (size_t i = 0; i < points.size(); i++) squares.push_back({int(std::floor(points[i][0] / h)), int(std::floor(points[i][1] / h)), 0, sheet[i]});
        for (const Square& s : squares) { low[0] = std::min<int64_t>(low[0], s.x); low[1] = std::min<int64_t>(low[1], s.y); }
        for (const auto& a : points) exact.push_back({a[0] / h - double(low[0]), a[1] / h - double(low[1])});
        for (int a = 0; a < sheets; a++) face.push_back(a);
        sheets_apart(h, thick, {});
        plant(squares, full);
        one_by_one = near;
        make();
        one_by_one = {};
    }

    void add(const double* in, double* out) {
        const size_t each = size_t(pp) * sheets * kValues;
        team.split(n, 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) for (int k = 0; k < faces; k++) for (int v = 0; v < kValues; v++) q[(size_t(i) * faces + k) * kValues + v] = float(in[(size_t(order[i]) + size_t(k) * given) * kValues + v]) * share[i]; });
        // Up: from the squares to the points of their box, and on to the larger boxes
        for (size_t d = depths.size(); d-- > 0;) team.split(int64_t(depths[d].size()), 8, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            const Box& b = boxes[depths[d][k]];
            float* m = &moments[size_t(depths[d][k]) * each];
            std::fill(m, m + each, 0.f);
            if (b.child[0] < 0 && !b.parent_of) gather(b, m);
            for (int c = 0; c < 4; c++) if (b.child[c] >= 0) shift(&moments[size_t(b.child[c]) * each], m, c & 1, c >> 1, false);
        } });
        team.split(int64_t(boxes.size()), 16, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            const Mix& mix = mixes[boxes[k].depth];
            float *m = &moments[size_t(k) * each], *r_ = &mixed[size_t(k) * each];
            std::fill(r_, r_ + size_t(mix.rank) * pp * kValues, 0.f);
            for (int r = 0; r < mix.rank; r++) for (int a = 0; a < sheets; a++) add_to(r_ + size_t(r) * pp * kValues, m + size_t(a) * pp * kValues, mix.part[size_t(r) * sheets + a]);
        } });
        // Across
        team.split(int64_t(boxes.size()), 4, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            float* l = &fields[size_t(k) * each];
            std::fill(l, l + each, 0.f);
            if (boxes[k].far.empty()) continue;
            const Mix& mix = mixes[boxes[k].depth];
            const size_t some = size_t(mix.rank) * pp * kValues;
            float sums[kMost * 64 * kValues];
            std::fill(sums, sums + some, 0.f);
            for (const Far& w : boxes[k].far) across(mix, w, &mixed[size_t(w.box) * each], sums);
            for (int a = 0; a < sheets; a++) for (int r = 0; r < mix.rank; r++) add_to(l + size_t(a) * pp * kValues, sums + size_t(r) * pp * kValues, mix.part[size_t(r) * sheets + a]);
        } });
        // Down, and what is near
        for (size_t d = 0; d < depths.size(); d++) team.split(int64_t(depths[d].size()), 4, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            const int at = depths[d][k];
            const Box& b = boxes[at];
            const float* l = &fields[size_t(at) * each];
            for (int c = 0; c < 4; c++) if (b.child[c] >= 0) shift(l, &fields[size_t(b.child[c]) * each], c & 1, c >> 1, true);
        } });
        team.split(int64_t(leaves.size()), 1, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            const Box& b = boxes[leaves[k]];
            std::fill(f.begin() + size_t(b.first) * kValues * faces, f.begin() + size_t(b.last) * kValues * faces, 0.f);
            scatter(b, &fields[size_t(leaves[k]) * each]);
            if (!first_pair.empty()) near_points(k); else if (faces == 2) near<2>(b); else near<1>(b);
        } });
        const auto give = [&](size_t i) { for (int k = 0; k < faces; k++) for (int v = 0; v < kValues; v++) out[(size_t(order[i]) + size_t(k) * given) * kValues + v] += f[(i * faces + k) * kValues + v] * share[i]; };
        team.split(n, 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) if (share[size_t(i)] == 1) give(size_t(i)); });
        for (int i : shared) give(size_t(i));
    }
    size_t box_count() const { return boxes.size(); }
    double near_pairs() const { double all = 0; for (int a : leaves) for (int b : boxes[a].near) all += double(boxes[a].last - boxes[a].first) * (boxes[b].last - boxes[b].first); return all; }
    const std::vector<int> mixtures() const { std::vector<int> all; for (const Mix& m : mixes) all.push_back(m.rank); return all; }
    double far_pairs() const { double all = 0; for (const Box& b : boxes) all += double(b.far.size()); return all; }

private:
    struct Far { int box, table; };
    struct Box { int64_t x, y, side; int depth, first, last; int child[4] = {-1, -1, -1, -1}; bool parent_of = false; std::vector<Far> far = {}; std::vector<int> near = {}; };
    struct Place { int32_t x, y; int small, kind; };  // its low corner; how often the smallest square doubles up to its size; which size on which sheet
    struct Meets { int64_t at = 0; int wide = 0; };  // where in `close` one kind finds another that starts at the same corner, and how far apart the rows are
    struct Mix { int rank = 0; std::vector<float> part, table; };  // of one size of box: rank mixtures of the sheets [mixture][sheet], and what they do to each other [way][to][from][point][point]
    static constexpr int kMost = 128;  // sheets

    Team& team;
    int n, sheets, p, pp, finest = 0;
    double unit = 1;
    int64_t low[2] = {INT64_MAX, INT64_MAX};
    std::vector<double> height;
    struct Apart { std::array<double, 4> faces; std::vector<Image> images; };  // from each face of one sheet to each of the other: four times the same if they have no thickness
    std::vector<Apart> apart;             // the different ones there are
    // The mean over those four, of which only the different ones are worked out, and what the images add
    template <class F> static double mean_of(const Apart& z, const F& f) {
        double sum = 0, last = 0;
        for (int k = 0; k < 4; k++) { if (k == 0 || z.faces[k] != z.faces[k - 1]) last = f(z.faces[k]); sum += last; }
        sum /= 4;
        for (const Image& i : z.images) sum += i.times * f(i.away);
        return sum;
    }
    std::vector<int> between;           // which of those lies between sheet a and sheet b
    struct Laid { int32_t x, y, side; int sheet; };  // from the low corner of all, in units
    std::vector<Laid> sorted;                        // the squares box by box, and pieces of those that were cut
    std::vector<float> share;                        // of its square
    std::vector<int> shared;                         // which are pieces
    int given = 0;
    std::vector<int> order, leaves;
    std::vector<Box> boxes;
    std::vector<std::vector<int>> depths;
    std::vector<double> node;                    // the points on -1..1
    std::vector<float> half[2];                  // from the points of a box to those of its lower and upper half, one direction
    std::vector<std::vector<float>> along[2];    // of each square: how much each point counts, one direction
    std::vector<float> weight[2];
    std::vector<Mix> mixes;                      // of each depth
    std::vector<Place> places;
    int kinds = 0, faces = 1;
    std::vector<int> face;                       // of each sheet: itself, and the one with its other face
    std::vector<Meets> meets;                    // [kind][kind]
    std::vector<std::array<double, 2>> exact;    // of points: where they lie, in units
    std::function<double(int, int)> one_by_one;
    std::vector<int64_t> first_pair;             // of each leaf, in `close`
    std::vector<float> close;                    // the mean of 1/r between neighbours, by offset: for each face of one with each face of the other
    std::vector<float> moments, mixed, fields;
    std::vector<float> q, f;  // of each square in our own order: four values that go in, and four that come out

    void sheets_apart(double h, const std::vector<double>& thick, const Images& images) {
        for (int i = 0; i < p; i++) node.push_back(std::cos(std::numbers::pi * (i + 0.5) / p));
        if (!thick.empty() && thick.size() != height.size()) throw std::invalid_argument("not one thickness for each sheet");
        for (int a = 0; a < sheets; a++) for (int b = 0; b < sheets; b++) {
            const double ta = thick.empty() ? 0 : thick[a] / 2, tb = thick.empty() ? 0 : thick[b] / 2, d = std::abs(height[a] - height[b]);
            Apart z{{std::abs(d - ta - tb), std::abs(d - ta + tb), std::abs(d + ta - tb), d + ta + tb}, images ? images(a, b) : std::vector<Image>()};
            std::sort(z.faces.begin(), z.faces.end());
            size_t k = 0;
            const auto same = [&](double u, double v) { return std::abs(u - v) <= 1e-12 * h; };
            while (k < apart.size() && !(std::equal(z.faces.begin(), z.faces.end(), apart[k].faces.begin(), same)
                                         && std::equal(z.images.begin(), z.images.end(), apart[k].images.begin(), apart[k].images.end(), [&](const Image& u, const Image& v) { return same(u.away, v.away) && std::abs(u.times - v.times) < 1e-12; }))) k++;
            if (k == apart.size()) apart.push_back(z);
            between.push_back(int(k));
        }
    }
    void make() {
        polynomials();
        meet(0, 0);
        far_tables();
        if (one_by_one) near_pairs_of(); else near_tables();
        moments.assign(boxes.size() * size_t(pp) * sheets * kValues, 0);
        fields = mixed = moments;
        q.assign(size_t(n) * kValues * faces, 0); f = q;
    }
    // For points: a number for each pair of neighbours
    void near_pairs_of() {
        first_pair.assign(leaves.size() + 1, 0);
        for (size_t k = 0; k < leaves.size(); k++) { const Box& a = boxes[leaves[k]]; int64_t all = 0; for (int b : a.near) all += boxes[b].last - boxes[b].first; first_pair[k + 1] = first_pair[k] + all * (a.last - a.first); }
        close.resize(size_t(first_pair.back()));
        team.split(int64_t(leaves.size()), 1, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) {
            const Box& a = boxes[leaves[k]];
            float* g = &close[size_t(first_pair[k])];
            for (int i = a.first; i < a.last; i++) for (int b : a.near) for (int j = boxes[b].first; j < boxes[b].last; j++) *g++ = float(one_by_one(order[i], order[j]));
        } });
    }
    void near_points(int64_t leaf) {
        const Box& a = boxes[leaves[leaf]];
        const float* g = &close[size_t(first_pair[leaf])];
        for (int i = a.first; i < a.last; i++) {
            Four sum{};
            for (int b : a.near) for (int j = boxes[b].first; j < boxes[b].last; j++) sum += load(&q[size_t(j) * kValues]) * *g++;
            more(&f[size_t(i) * kValues], sum);
        }
    }

    static constexpr int kFiner = 16;  // squares along a box, at most
    // Boxes in boxes. One is cut in four when it holds more than `full` squares, when the smallest square in it is far smaller than the box, or when a box that touches it is far smaller: the
    // tables of what is near go as far as a box reaches, in steps of the smallest square. A square as large as its box is cut with it; it stays one for whoever asks.
    void plant(const std::vector<Square>& all, int full) {
        struct Piece { int32_t x, y, side; int sheet, owner; float share; };
        given = n;
        std::vector<std::vector<Piece>> holds(1);
        int64_t end = 1;
        for (size_t i = 0; i < all.size(); i++) {
            const Square& s = all[i];
            const int64_t side = int64_t(1) << (finest - s.level), x = s.x * side - low[0], y = s.y * side - low[1];
            end = std::max({end, x + side, y + side});
            if (end > INT32_MAX / 2) throw std::invalid_argument("squares that small, so far apart");
            holds[0].push_back({int32_t(x), int32_t(y), int32_t(side), s.sheet, int(i), 1});
        }
        int64_t side = 1; while (side < end) side *= 2;
        if (sheets > kMost) throw std::invalid_argument("too many sheets");
        for (int64_t s = side; s > 0; s /= 2) mixes.emplace_back();
        team.run(int(mixes.size()), [&](int d) { mixes[size_t(d)] = mixtures_of(double(side >> d) * unit); });
        boxes.push_back({0, 0, side, 0, 0, 0});
        std::map<std::array<int64_t, 3>, int> find{{{side, 0, 0}, 0}};
        const auto cut = [&](int at) {
            std::vector<Piece> of[4];
            const int64_t half_side = boxes[size_t(at)].side / 2, mx = boxes[size_t(at)].x + half_side, my = boxes[size_t(at)].y + half_side;
            for (const Piece& p : holds[size_t(at)]) {
                if (p.side <= half_side) { of[(p.x >= mx) + 2 * (p.y >= my)].push_back(p); continue; }
                for (int c = 0; c < 4; c++) of[c].push_back({int32_t(p.x + (c & 1) * half_side), int32_t(p.y + (c >> 1) * half_side), int32_t(half_side), p.sheet, p.owner, p.share / 4});
            }
            std::vector<Piece>().swap(holds[size_t(at)]);
            boxes[size_t(at)].parent_of = true;
            for (int c = 0; c < 4; c++) if (!of[c].empty()) {
                const Box b{boxes[size_t(at)].x + (c & 1) * half_side, boxes[size_t(at)].y + (c >> 1) * half_side, half_side, boxes[size_t(at)].depth + 1, 0, 0};
                find[{b.side, b.x, b.y}] = boxes[size_t(at)].child[c] = int(boxes.size());
                boxes.push_back(b); holds.push_back(std::move(of[c]));
            }
        };
        const auto grow = [&](size_t from) {  // cuts what is too full, from this box on
            for (size_t at = from; at < boxes.size(); at++) {
                if (boxes[at].parent_of) continue;
                int32_t smallest = INT32_MAX;
                for (const Piece& p : holds[at]) smallest = std::min(smallest, p.side);
                const int share_of = full * std::max(3, mixes[size_t(boxes[at].depth)].rank) / 3;  // what is far costs the more, the more mixtures there are
                if ((int(holds[at].size()) > share_of || (exact.empty() && boxes[at].side > kFiner * smallest)) && smallest < boxes[at].side) cut(int(at));
            }
        };
        grow(0);
        for (bool again = exact.empty(); again;) {  // boxes that touch: none more than twice as large as the other
            again = false;
            std::vector<int> small;
            for (size_t i = 0; i < boxes.size(); i++) if (!boxes[i].parent_of) small.push_back(int(i));
            std::sort(small.begin(), small.end(), [&](int a, int b) { return boxes[size_t(a)].side < boxes[size_t(b)].side; });
            for (int i : small) for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) {
                const Box b = boxes[size_t(i)];
                const int64_t x = b.x + dx * b.side, y = b.y + dy * b.side;
                if (b.parent_of || x < 0 || y < 0) continue;
                for (int64_t wide = 4 * b.side; wide <= side; wide *= 2) if (const auto f_ = find.find({wide, x / wide * wide, y / wide * wide}); f_ != find.end()) {
                    if (!boxes[size_t(f_->second)].parent_of) { const size_t next = boxes.size(); cut(f_->second); grow(next); again = true; }
                    break;
                }
            }
        }
        // One after the other, box by box
        sorted.clear();
        const std::function<void(int)> lay = [&](int at) {
            Box& b = boxes[size_t(at)];
            if (size_t(b.depth) >= depths.size()) depths.resize(size_t(b.depth) + 1);
            depths[size_t(b.depth)].push_back(at);
            b.first = int(sorted.size());
            if (b.parent_of) { for (int c : b.child) if (c >= 0) lay(c); }
            else {
                leaves.push_back(at);
                std::vector<Piece>& p = holds[size_t(at)];
                std::sort(p.begin(), p.end(), [](const Piece& s, const Piece& t) { return std::tie(t.side, s.sheet, s.y, s.x) < std::tie(s.side, t.sheet, t.y, t.x); });
                for (const Piece& s : p) { sorted.push_back({s.x, s.y, s.side, s.sheet}); if (s.share < 1) shared.push_back(int(order.size())); order.push_back(s.owner); share.push_back(s.share); }
            }
            b.last = int(sorted.size());
        };
        lay(0);
        n = int(sorted.size());
    }

    // How much each point counts at x, on -1..1
    void lagrange(double x, double* w) const { for (int i = 0; i < p; i++) { w[i] = 1; for (int j = 0; j < p; j++) if (j != i) w[i] *= (x - node[j]) / (node[i] - node[j]); } }
    void polynomials() {
        std::vector<double> w(p);
        for (int s = 0; s < 2; s++) for (int i = 0; i < p; i++) { lagrange((node[i] + (s ? 1 : -1)) / 2, w.data()); for (double v : w) half[s].push_back(float(v)); }  // [point of the half][point of the whole]
        for (auto& v : weight) v.resize(size_t(n) * p);
        team.split(int64_t(leaves.size()), 16, [&](int64_t from, int64_t to) { std::vector<double> u(p); for (int64_t k = from; k < to; k++) {
            const Box& b = boxes[leaves[k]];
            for (int i = b.first; i < b.last; i++) for (int d = 0; d < 2; d++) {
                const double side = exact.empty() ? double(sorted[i].side) / double(b.side) : 0, at = (exact.empty() ? double(d ? sorted[i].y : sorted[i].x) : exact[size_t(order[i])][size_t(d)]) / double(b.side) - double(d ? b.y : b.x) / double(b.side);
                float* to_w = &weight[d][size_t(i) * p];
                std::fill(to_w, to_w + p, 0.f);
                for (double g : {-1 / std::sqrt(3.), 1 / std::sqrt(3.)}) { lagrange(2 * (at + side * (g + 1) / 2) - 1, u.data()); for (int j = 0; j < p; j++) to_w[j] += float(u[j] / 2); }  // the mean over the square
            }
        } });
    }

    void meet(int a, int b) {  // what box b does to box a
        const int64_t sa = boxes[a].side, sb = boxes[b].side;
        if (sa == sb) {
            const int64_t ix = (boxes[b].x - boxes[a].x) / sa, iy = (boxes[b].y - boxes[a].y) / sa;
            if (std::max(std::abs(ix), std::abs(iy)) >= 2) { boxes[a].far.push_back({b, int((iy + 3) * 7 + ix + 3)}); return; }
        }
        const bool cut_a = boxes[a].parent_of && sa >= sb, cut_b = boxes[b].parent_of && sb >= sa;
        if (cut_a && cut_b) { for (int c : boxes[a].child) for (int d : boxes[b].child) if (c >= 0 && d >= 0) meet(c, d); }
        else if (cut_a) { for (int c : boxes[a].child) if (c >= 0) meet(c, b); }
        else if (cut_b) { for (int d : boxes[b].child) if (d >= 0) meet(a, d); }
        else touch(a, b);
    }
    void touch(int a, int b) { if (boxes[a].parent_of) { for (int c : boxes[a].child) if (c >= 0) touch(c, b); } else boxes[a].near.push_back(b); }

    // The largest parts of a symmetric matrix: turned until nothing is left beside the diagonal (Jacobi). `turned` gets its directions as columns.
    static std::vector<double> directions(std::vector<double> a, int n, std::vector<double>& turned) {
        turned.assign(size_t(n) * n, 0);
        for (int i = 0; i < n; i++) turned[size_t(i) * n + i] = 1;
        for (int sweep = 0; sweep < 30; sweep++) {
            double beside = 0, on = 0;
            for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) (i == j ? on : beside) += a[size_t(i) * n + j] * a[size_t(i) * n + j];
            if (beside <= 1e-30 * on) break;
            for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
                const double off = a[size_t(i) * n + j];
                if (off == 0) continue;
                const double half_ = (a[size_t(j) * n + j] - a[size_t(i) * n + i]) / (2 * off), t = (half_ >= 0 ? 1 : -1) / (std::abs(half_) + std::sqrt(half_ * half_ + 1)), c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < n; k++) { double &x = a[size_t(k) * n + i], &y = a[size_t(k) * n + j]; const double u = c * x - s * y; y = s * x + c * y; x = u; }
                for (int k = 0; k < n; k++) { double &x = a[size_t(i) * n + k], &y = a[size_t(j) * n + k]; const double u = c * x - s * y; y = s * x + c * y; x = u; }
                for (int k = 0; k < n; k++) { double &x = turned[size_t(k) * n + i], &y = turned[size_t(k) * n + j]; const double u = c * x - s * y; y = s * x + c * y; x = u; }
            }
        }
        std::vector<double> size(n);
        for (int i = 0; i < n; i++) size[i] = a[size_t(i) * n + i];
        return size;
    }

    static int near_by(int way) { return std::max(std::abs(way % 7 - 3), std::abs(way / 7 - 3)); }
    double inverse(double box, int way, int i, int j, const Apart& of) const {  // between point i of a box this large and point j of the one that lies this way
        const double x = box * (way % 7 - 3 + (node[size_t(j % p)] - node[size_t(i % p)]) / 2), y = box * (way / 7 - 3 + (node[size_t(j / p)] - node[size_t(i / p)]) / 2);
        return mean_of(of, [&](double z) { return 1 / std::sqrt(x * x + y * y + z * z); });
    }
    // Which mixtures of the sheets matter for boxes this large: what one sheet does to another at the shortest distances. Further away they are more alike still
    Mix mixtures_of(double box) const {
        Mix mix;
        std::vector<double> all(size_t(sheets) * sheets, 0), k(all), turned;
        for (int way = 0; way < 49; way++) if (near_by(way) == 2) for (int i = 0; i < pp; i += 3) for (int j = 0; j < pp; j += 3) {
            for (int a = 0; a < sheets; a++) for (int b = 0; b < sheets; b++) k[size_t(a) * sheets + b] = inverse(box, way, i, j, apart[between[size_t(a) * sheets + b]]);
            for (int a = 0; a < sheets; a++) for (int b = 0; b <= a; b++) { double sum = 0; for (int c = 0; c < sheets; c++) sum += k[size_t(a) * sheets + c] * k[size_t(b) * sheets + c]; all[size_t(a) * sheets + b] += sum; if (a != b) all[size_t(b) * sheets + a] += sum; }
        }
        const std::vector<double> size = directions(all, sheets, turned);
        const double most = *std::max_element(size.begin(), size.end());
        for (int c = 0; c < sheets; c++) if (size[c] > 1e-8 * most) { mix.rank++; for (int a = 0; a < sheets; a++) mix.part.push_back(float(turned[size_t(a) * sheets + c])); }
        return mix;
    }

    void far_tables() {
        std::vector<char> used(depths.size(), 0);
        for (const Box& b : boxes) if (!b.far.empty()) used[b.depth] = 1;
        mixes.resize(depths.size());
        for (size_t d = 0; d < depths.size(); d++) if (used[d]) mixes[d].table.resize(size_t(49) * mixes[d].rank * mixes[d].rank * pp * pp); else mixes[d] = {};
        team.run(int(depths.size()) * 49, [&](int job) {
            const int d = job / 49, way = job % 49;
            Mix& mix = mixes[d];
            const int rank = mix.rank;
            if (!rank || near_by(way) < 2) return;
            float* to = &mix.table[size_t(way) * rank * rank * pp * pp];
            std::vector<double> of(apart.size()), k(size_t(sheets) * rank);
            for (int i = 0; i < pp; i++) for (int j = 0; j < pp; j++) {
                for (size_t z = 0; z < apart.size(); z++) of[z] = inverse(double(boxes[depths[d][0]].side) * unit, way, i, j, apart[z]);
                for (int a = 0; a < sheets; a++) for (int r = 0; r < rank; r++) { double sum = 0; for (int b = 0; b < sheets; b++) sum += of[between[size_t(a) * sheets + b]] * mix.part[size_t(r) * sheets + b]; k[size_t(a) * rank + r] = sum; }
                for (int q_ = 0; q_ < rank; q_++) for (int r = 0; r < rank; r++) { double sum = 0; for (int a = 0; a < sheets; a++) sum += mix.part[size_t(q_) * sheets + a] * k[size_t(a) * rank + r]; to[((size_t(q_) * rank + r) * pp + i) * pp + j] = float(sum); }
            }
        });
    }

    // Between a square of level a and one of level b: offsets of their middles, in steps of the smaller one (and half of one more if they differ)
    void near_tables() {
        // Places of the same size on the same sheet are one kind
        std::map<std::pair<int, int>, int> number;
        const auto level_of = [&](const Laid& s) { return finest - std::countr_zero(uint32_t(s.side)); };
        for (const Laid& s : sorted) number.try_emplace({level_of(s), s.sheet}, 0);
        std::vector<std::pair<int, int>> what;
        for (auto& [key, k] : number) { k = int(what.size()); what.push_back(key); }
        kinds = int(what.size());
        places.resize(size_t(n));
        for (size_t i = 0; i < places.size(); i++) { const Laid& s = sorted[i]; places[i] = {s.x, s.y, std::countr_zero(uint32_t(s.side)), number[{level_of(s), s.sheet}]}; }
        // How far away the squares are that each kind meets as neighbours
        std::vector<int64_t> reach(size_t(kinds) * kinds, 0);
        std::vector<std::vector<int>> in(boxes.size());
        for (size_t d = depths.size(); d-- > 0;) for (int at : depths[d]) {
            std::vector<int>& k = in[size_t(at)];
            if (boxes[size_t(at)].parent_of) { for (int c : boxes[size_t(at)].child) if (c >= 0) k.insert(k.end(), in[size_t(c)].begin(), in[size_t(c)].end()); }
            else for (int i = boxes[size_t(at)].first; i < boxes[size_t(at)].last; i++) k.push_back(places[size_t(i)].kind);
            std::sort(k.begin(), k.end()); k.erase(std::unique(k.begin(), k.end()), k.end());
        }
        for (int at : leaves) for (int from : boxes[at].near) {
            const Box &a = boxes[at], &b = boxes[from];
            const int64_t far_ = std::max({std::abs(b.x + b.side - a.x), std::abs(a.x + a.side - b.x), std::abs(b.y + b.side - a.y), std::abs(a.y + a.side - b.y)});
            for (int i : in[size_t(at)]) for (int j : in[size_t(from)]) { int64_t& r = reach[size_t(i) * kinds + j]; r = std::max(r, far_); }
        }
        // Between a square of level a and one of level b: first for each distance between two sheets, then side by side for the faces that belong together
        struct Plain { int64_t reach = 0; int rows = 0; std::vector<float> of; };  // rows x rows: offsets from 0 up, x no more than y
        std::map<std::array<int, 3>, Plain> plain;
        struct Kind { int a, b; std::array<int, 4> between; int64_t reach = 0; int64_t at = 0; int rows = 0; };
        std::map<std::array<int, 6>, Kind> kind;
        meets.assign(size_t(kinds) * kinds, {});
        std::vector<Kind*> of_pair(size_t(kinds) * kinds, nullptr);
        for (int i = 0; i < kinds; i++) for (int j = 0; j < kinds; j++) if (const int64_t r = reach[size_t(i) * kinds + j]) {
            std::array<int, 4> z{-1, -1, -1, -1};
            for (int f_ = 0; f_ < faces; f_++) for (int g = 0; g < faces; g++) z[size_t(f_ * faces + g)] = between[size_t(face[size_t(f_) * sheets + what[size_t(i)].second]) * sheets + face[size_t(g) * sheets + what[size_t(j)].second]];
            const int a = what[size_t(i)].first, b = what[size_t(j)].first;
            Kind& k = kind[{a, b, z[0], z[1], z[2], z[3]}];
            k.a = a; k.b = b; k.between = z; k.reach = std::max(k.reach, r);
            of_pair[size_t(i) * kinds + j] = &k;
        }
        const auto rows = [&](int a, int b, int64_t r) { return int(r >> (finest - std::max(a, b))) + 1; };
        for (auto& [key, k] : kind) for (int z : k.between) if (z >= 0) { Plain& t = plain[{std::min(k.a, k.b), std::max(k.a, k.b), z}]; t.reach = std::max(t.reach, k.reach); }  // both ways the same
        std::vector<std::pair<std::array<int, 3>, Plain*>> all;
        for (auto& [key, t] : plain) all.push_back({key, &t});
        team.run(int(all.size()), [&](int k) {
            const auto [a, b, z_at] = all[k].first;
            Plain& t = *all[k].second;
            const double sa = unit * double(int64_t(1) << (finest - a)), sb = unit * double(int64_t(1) << (finest - b)), step = std::min(sa, sb), more = a == b ? 0 : 0.5, large = std::max(sa, sb);
            t.rows = rows(a, b, t.reach);
            t.of.resize(size_t(t.rows) * t.rows);
            for (int y = 0; y < t.rows; y++) for (int x = 0; x <= y; x++) {
                const double u = (x + more) * step, v = (y + more) * step;
                const double g = mean_of(apart[z_at], [&](double z) {
                    const double r2 = u * u + v * v + z * z;
                    return r2 > 64 * large * large ? 1 / std::sqrt(r2) * (1 + (r2 - 3 * z * z) * (sa * sa + sb * sb) / (24 * r2 * r2)) : mean_inverse(u, v, z, sa, sa, sb, sb);
                });
                t.of[size_t(y) * t.rows + x] = t.of[size_t(x) * t.rows + y] = float(g);
            }
        });
        const int each = faces * faces;
        std::vector<Kind*> list;
        int64_t size = 0;
        for (auto& [key, k] : kind) { k.rows = rows(k.a, k.b, k.reach); k.at = size; size += int64_t(4) * k.rows * k.rows; list.push_back(&k); }
        close.assign(size_t(size) * each, 0);
        team.run(int(list.size()), [&](int l) {
            const Kind& k = *list[size_t(l)];
            for (int z = 0; z < each; z++) {
                const Plain& t = plain.at({std::min(k.a, k.b), std::max(k.a, k.b), k.between[size_t(z)]});
                const int wide = 2 * k.rows;
                for (int y = 0; y < wide; y++) for (int x = 0; x < wide; x++) {
                    // offsets of the middles go from -rows up; if the sizes differ, by half a step more
                    const auto from_middle = [&](int i) { const int o = i - k.rows; return o >= 0 ? o : k.a == k.b ? -o : -o - 1; };
                    const int u = from_middle(x), v = from_middle(y);
                    if (u < t.rows && v < t.rows) close[(size_t(k.at) + size_t(y) * wide + x) * each + z] = t.of[size_t(v) * t.rows + u];
                }
            }
        });
        // From the low corner of a square to that of the other, in steps of the smaller: the place in the table. Middles are a fixed number of steps further
        for (size_t i = 0; i < of_pair.size(); i++) if (const Kind* k = of_pair[i]) {
            const int wide = 2 * k->rows, more = k->a == k->b ? 0 : k->a < k->b ? -(1 << (k->b - k->a - 1)) : (1 << (k->a - k->b - 1)) - 1;
            meets[i] = {k->at + int64_t(k->rows + more) * (wide + 1), wide};
        }
    }

    void gather(const Box& b, float* m) const {
        for (int i = b.first; i < b.last; i++) {
            const float *wx = &weight[0][size_t(i) * p], *wy = &weight[1][size_t(i) * p];
            for (int k = 0; k < faces; k++) {
                float* to = m + size_t(face[size_t(k) * sheets + sorted[i].sheet]) * pp * kValues;
                const Four v = load(&q[(size_t(i) * faces + k) * kValues]);
                for (int y = 0; y < p; y++) for (int x = 0; x < p; x++, to += kValues) more(to, v * (wy[y] * wx[x]));
            }
        }
    }
    void scatter(const Box& b, const float* l) {
        for (int i = b.first; i < b.last; i++) {
            const float *wx = &weight[0][size_t(i) * p], *wy = &weight[1][size_t(i) * p];
            for (int k = 0; k < faces; k++) {
                const float* from = l + size_t(face[size_t(k) * sheets + sorted[i].sheet]) * pp * kValues;
                Four sum{};
                for (int y = 0; y < p; y++) for (int x = 0; x < p; x++, from += kValues) sum += load(from) * (wy[y] * wx[x]);
                more(&f[(size_t(i) * faces + k) * kValues], sum);
            }
        }
    }
    // Between a box and one of its quarters: up (from the quarter to the whole) or down
    void shift(const float* from, float* to, int right, int upper, bool down) const {
        float between_[64 * kValues];
        for (int s = 0; s < sheets; s++, from += pp * kValues, to += pp * kValues) {
            std::fill(between_, between_ + pp * kValues, 0.f);
            for (int y = 0; y < p; y++) for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) {
                const float w = down ? half[right][i * p + j] : half[right][j * p + i];  // i: to, j: from
                for (int v = 0; v < kValues; v++) between_[(y * p + i) * kValues + v] += w * from[(y * p + j) * kValues + v];
            }
            for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) {
                const float w = down ? half[upper][i * p + j] : half[upper][j * p + i];
                for (int x = 0; x < p * kValues; x++) to[i * p * kValues + x] += w * between_[j * p * kValues + x];
            }
        }
    }
    void add_to(float* to, const float* from, float times) const { for (int i = 0; i < pp; i++) more(to + i * kValues, load(from + i * kValues) * times); }
    void across(const Mix& mix, const Far& w, const float* m, float* l) const {
        const float* g = &mix.table[size_t(w.table) * mix.rank * mix.rank * pp * pp];
        for (int a = 0; a < mix.rank; a++) for (int b = 0; b < mix.rank; b++) {
            const float* from = m + size_t(b) * pp * kValues;
            float* to = l + size_t(a) * pp * kValues;
            for (int i = 0; i < pp; i++, g += pp) {
                Four one{}, two{};
                int j = 0;
                for (; j + 1 < pp; j += 2) { one += load(from + j * kValues) * g[j]; two += load(from + (j + 1) * kValues) * g[j + 1]; }
                if (j < pp) one += load(from + j * kValues) * g[j];
                more(to + i * kValues, one + two);
            }
        }
    }
    // What all neighbours do to the squares of a box: up to four in a row at once, for they share the way to the place in the table
    template <int Faces> void near(const Box& a) {
        for (int i = a.first; i < a.last;) {
            const Place at = places[size_t(i)];
            const auto next = [&](int k) { const Place& o = places[size_t(i + k)]; return o.kind == at.kind && o.y == at.y && o.x == at.x + (k << at.small); };
            if (i + 3 < a.last && next(1) && next(2) && next(3)) { row<Faces, 4>(a, i); i += 4; }
            else if (i + 1 < a.last && next(1)) { row<Faces, 2>(a, i); i += 2; }
            else row<Faces, 1>(a, i++);
        }
    }
    template <int Faces, int Many> void row(const Box& a, int i) {
        const Place at = places[size_t(i)];
        const Meets* const with = &meets[size_t(at.kind) * kinds];
        Four sum[Many * Faces] = {};
        for (int b : a.near) for (int j = boxes[b].first, end = boxes[b].last; j < end; j++) {
            const Place& o = places[size_t(j)];
            const Meets& m = with[o.kind];
            const int small = std::min(at.small, o.small);
            const float* g = &close[size_t(m.at + int64_t((o.y - at.y) >> small) * m.wide + ((o.x - at.x) >> small)) * (Faces * Faces)];
            const float* const from = &q[size_t(j) * kValues * Faces];
            const int step = (Faces * Faces) << (at.small - small);  // from one to the next, in the table
            const Four u = load(from), v = Faces == 2 ? load(from + kValues * (Faces - 1)) : u;
            for (int k = 0; k < Many; k++, g -= step) {
                if constexpr (Faces == 1) sum[k] += u * g[0];
                else { sum[2 * k] += u * g[0] + v * g[1]; sum[2 * k + 1] += u * g[2] + v * g[3]; }
            }
        }
        for (int k = 0; k < Many * Faces; k++) more(&f[size_t(i) * kValues * Faces + size_t(k) * kValues], sum[k]);
    }
};
