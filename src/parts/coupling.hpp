// coupling.hpp: every square feels every other one, by 1/distance, without adding up all pairs. Knows no physics.
//
//   Coupling all(squares, h, heights, team);      squares of side h / 2^level on flat sheets at these heights
//   Coupling all(squares, h, heights, team, thick);    a sheet can also be two faces so far apart, each with half of what the square holds; what it feels is then the mean of both
//   Coupling all(squares, h, heights, team, thick, images);    what lies behind the sheets can answer with images of them: images(a, b) lists how far away they are, and how strong
//   all.add(in, out);                             out[i] = sum over j of in[j] * (the mean of 1/r between a point of i and one of j), four values for each square at once
//
// Far away a group of squares is a few numbers: what it does at 4 x 4 points of the box round it, on every sheet (Chebyshev interpolation, the "black-box" fast multipole
// method of Fong and Darve, 2009). Boxes are cut in four until few squares are left. Two boxes with at least one between them talk through those points; neighbours by exact
// integrals, which are the same for every pair that lies the same way, so they are worked out once.
// From afar sheets close together look alike: of all sheets only the few mixtures are passed across that matter at the distance of that size of box.
#pragma once
#include <algorithm>
#include <array>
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
    Coupling(const std::vector<Square>& squares, double h, const std::vector<double>& heights, Team& team, const std::vector<double>& thick = {}, const Images& images = {}, int points = 4, int full = 25)
        : team(team), n(int(squares.size())), sheets(int(heights.size())), p(points), pp(points * points), height(heights) {
        for (const Square& s : squares) finest = std::max(finest, s.level);
        unit = h / (1 << finest);
        for (const Square& s : squares) { const int side = 1 << (finest - s.level); low[0] = std::min<int64_t>(low[0], int64_t(s.x) * side); low[1] = std::min<int64_t>(low[1], int64_t(s.y) * side); }
        // Boxes lie on the lattice of the largest squares, so that no square crosses a border
        const int64_t largest = int64_t(1) << finest;
        for (int64_t& v : low) v = (v >= 0 ? v / largest : -((-v + largest - 1) / largest)) * largest;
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
        plant(squares, full);
        polynomials();
        meet(0, 0);
        far_tables();
        near_tables();
        moments.assign(boxes.size() * size_t(pp) * sheets * kValues, 0);
        fields = mixed = moments;
        q.assign(size_t(n) * kValues, 0); f = q;
    }

    void add(const double* in, double* out) {
        const size_t each = size_t(pp) * sheets * kValues;
        team.split(n, 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) for (int v = 0; v < kValues; v++) q[size_t(i) * kValues + v] = float(in[size_t(order[i]) * kValues + v]); });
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
            std::fill(f.begin() + size_t(b.first) * kValues, f.begin() + size_t(b.last) * kValues, 0.f);
            scatter(b, &fields[size_t(leaves[k]) * each]);
            for (int from_box : b.near) near(b, boxes[from_box]);
        } });
        team.split(n, 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) for (int v = 0; v < kValues; v++) out[size_t(order[i]) * kValues + v] += f[size_t(i) * kValues + v]; });
    }
    size_t box_count() const { return boxes.size(); }
    double near_pairs() const { double all = 0; for (int a : leaves) for (int b : boxes[a].near) all += double(boxes[a].last - boxes[a].first) * (boxes[b].last - boxes[b].first); return all; }
    const std::vector<int> mixtures() const { std::vector<int> all; for (const Mix& m : mixes) all.push_back(m.rank); return all; }
    double far_pairs() const { double all = 0; for (const Box& b : boxes) all += double(b.far.size()); return all; }

private:
    struct Far { int box, table; };
    struct Box { int64_t x, y, side; int depth, first, last, run = 0, runs = 0; int child[4] = {-1, -1, -1, -1}; bool parent_of = false; std::vector<Far> far = {}; std::vector<int> near = {}; };
    struct Run { int64_t x, y; int level, sheet, first, count; };  // squares side by side
    struct Mix { int rank = 0; std::vector<float> part, table; };  // of one size of box: rank mixtures of the sheets [mixture][sheet], and what they do to each other [way][to][from][point][point]
    static constexpr int kMost = 128;  // sheets
    struct Table { int64_t reach = 0; int rows = 0, wide = 0; std::vector<float> of; };  // by offset, in steps of the smaller of the two squares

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
    std::vector<Square> sorted;
    std::vector<int> order, leaves;
    std::vector<Box> boxes;
    std::vector<Run> runs;
    std::vector<std::vector<int>> depths;
    std::vector<double> node;                    // the points on -1..1
    std::vector<float> half[2];                  // from the points of a box to those of its lower and upper half, one direction
    std::vector<std::vector<float>> along[2];    // of each square: how much each point counts, one direction
    std::vector<float> weight[2];
    std::vector<Mix> mixes;                      // of each depth
    std::map<std::array<int, 3>, Table> near_of;
    std::vector<const Table*> table_at;
    int levels = 0;
    std::vector<float> moments, mixed, fields;
    std::vector<float> q, f;  // of each square in our own order: four values that go in, and four that come out

    int64_t side_of(const Square& s) const { return int64_t(1) << (finest - s.level); }
    int64_t x_of(const Square& s) const { return s.x * side_of(s) - low[0]; }
    int64_t y_of(const Square& s) const { return s.y * side_of(s) - low[1]; }

    void plant(const std::vector<Square>& all, int full) {
        std::vector<std::pair<uint64_t, int>> keys(n);
        int64_t end = 1;
        team.split(n, 4096, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) {
            const auto spread = [](uint64_t v) { v &= 0xffffffff; v = (v | v << 16) & 0x0000ffff0000ffff; v = (v | v << 8) & 0x00ff00ff00ff00ff; v = (v | v << 4) & 0x0f0f0f0f0f0f0f0f; v = (v | v << 2) & 0x3333333333333333; return (v | v << 1) & 0x5555555555555555; };
            keys[i] = {spread(uint64_t(x_of(all[i]))) | spread(uint64_t(y_of(all[i]))) << 1, int(i)};
        } });
        for (const Square& s : all) end = std::max({end, x_of(s) + side_of(s), y_of(s) + side_of(s)});
        std::sort(keys.begin(), keys.end());
        order.resize(n); sorted.resize(n);
        for (int i = 0; i < n; i++) { order[i] = keys[i].second; sorted[i] = all[order[i]]; }
        int64_t side = 1; while (side < end) side *= 2;
        boxes.push_back({0, 0, side, 0, 0, n});
        for (size_t at = 0; at < boxes.size(); at++) {
            Box b = boxes[at];
            if (size_t(b.depth) >= depths.size()) depths.emplace_back();
            depths[b.depth].push_back(int(at));
            int64_t biggest = 1, smallest = b.side;
            for (int i = b.first; i < b.last; i++) { biggest = std::max(biggest, side_of(sorted[i])); smallest = std::min(smallest, side_of(sorted[i])); }
            // Also few squares get a box that isn't much larger than they are: the tables of what is near go as far as a box reaches
            if ((b.last - b.first > full * sheets || b.side > 16 * smallest) && biggest * 2 <= b.side) {
                int from = b.first;
                for (int c = 0; c < 4; c++) {
                    const int64_t half_side = b.side / 2, x = b.x + (c & 1) * half_side, y = b.y + (c >> 1) * half_side;
                    int to = from;
                    while (to < b.last && x_of(sorted[to]) >= x && x_of(sorted[to]) < x + half_side && y_of(sorted[to]) >= y && y_of(sorted[to]) < y + half_side) to++;
                    if (to > from) { boxes[at].child[c] = int(boxes.size()); boxes[at].parent_of = true; boxes.push_back({x, y, half_side, b.depth + 1, from, to}); }
                    from = to;
                }
            } else leaves.push_back(int(at));
        }
        for (int at : leaves) {
            Box& b = boxes[at];
            std::vector<int> by(b.last - b.first);
            for (size_t i = 0; i < by.size(); i++) by[i] = b.first + int(i);
            std::sort(by.begin(), by.end(), [&](int i, int j) { const Square &s = sorted[i], &t = sorted[j]; return std::tie(s.sheet, s.level, s.y, s.x) < std::tie(t.sheet, t.level, t.y, t.x); });
            std::vector<Square> s; std::vector<int> o;
            for (int i : by) { s.push_back(sorted[i]); o.push_back(order[i]); }
            std::copy(s.begin(), s.end(), sorted.begin() + b.first); std::copy(o.begin(), o.end(), order.begin() + b.first);
        }
        std::sort(leaves.begin(), leaves.end(), [&](int a, int b) { return boxes[a].first < boxes[b].first; });
        for (int at : leaves) {
            Box& b = boxes[at];
            b.run = int(runs.size());
            for (int i = b.first; i < b.last; i++) {
                const Square& s = sorted[i];
                if (i > b.first) if (const Square& t = sorted[i - 1]; t.sheet == s.sheet && t.level == s.level && t.y == s.y && t.x + 1 == s.x) { runs.back().count++; continue; }
                runs.push_back({x_of(s), y_of(s), s.level, s.sheet, i, 1});
            }
            b.runs = int(runs.size()) - b.run;
        }
        for (size_t d = depths.size(); d-- > 0;) for (int at : depths[d]) {  // of a larger box: the runs of all in it, which lie one after the other
            Box& b = boxes[at];
            if (b.parent_of) { b.run = INT32_MAX; for (int c : b.child) if (c >= 0) { b.run = std::min(b.run, boxes[c].run); b.runs += boxes[c].runs; } }
        }
    }

    // How much each point counts at x, on -1..1
    void lagrange(double x, double* w) const { for (int i = 0; i < p; i++) { w[i] = 1; for (int j = 0; j < p; j++) if (j != i) w[i] *= (x - node[j]) / (node[i] - node[j]); } }
    void polynomials() {
        for (int i = 0; i < p; i++) node.push_back(std::cos(std::numbers::pi * (i + 0.5) / p));
        std::vector<double> w(p);
        for (int s = 0; s < 2; s++) for (int i = 0; i < p; i++) { lagrange((node[i] + (s ? 1 : -1)) / 2, w.data()); for (double v : w) half[s].push_back(float(v)); }  // [point of the half][point of the whole]
        for (auto& v : weight) v.resize(size_t(n) * p);
        team.split(int64_t(leaves.size()), 16, [&](int64_t from, int64_t to) { std::vector<double> u(p); for (int64_t k = from; k < to; k++) {
            const Box& b = boxes[leaves[k]];
            for (int i = b.first; i < b.last; i++) for (int d = 0; d < 2; d++) {
                const double side = double(side_of(sorted[i])) / double(b.side), at = double((d ? y_of(sorted[i]) - b.y : x_of(sorted[i]) - b.x)) / double(b.side);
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

    void far_tables() {
        if (sheets > kMost) throw std::invalid_argument("too many sheets");
        mixes.resize(depths.size());
        const auto inverse = [&](int d, int way, int i, int j, const Apart& of) {
            const double side = double(boxes[depths[d][0]].side) * unit, x = side * (way % 7 - 3 + (node[j % p] - node[i % p]) / 2), y = side * (way / 7 - 3 + (node[j / p] - node[i / p]) / 2);
            return mean_of(of, [&](double z) { return 1 / std::sqrt(x * x + y * y + z * z); });
        };
        const auto near_by = [](int way) { return std::max(std::abs(way % 7 - 3), std::abs(way / 7 - 3)); };
        std::vector<char> used(depths.size(), 0);
        for (const Box& b : boxes) if (!b.far.empty()) used[b.depth] = 1;
        team.run(int(depths.size()), [&](int d) {
            // Which mixtures: what one sheet does to another at the shortest distances that go this way. Further away they are more alike still.
            if (!used[d]) return;
            std::vector<double> all(size_t(sheets) * sheets, 0), k(all), turned;
            for (int way = 0; way < 49; way++) if (near_by(way) == 2) for (int i = 0; i < pp; i += 3) for (int j = 0; j < pp; j += 3) {
                for (int a = 0; a < sheets; a++) for (int b = 0; b < sheets; b++) k[size_t(a) * sheets + b] = inverse(d, way, i, j, apart[between[size_t(a) * sheets + b]]);
                for (int a = 0; a < sheets; a++) for (int b = 0; b <= a; b++) { double sum = 0; for (int c = 0; c < sheets; c++) sum += k[size_t(a) * sheets + c] * k[size_t(b) * sheets + c]; all[size_t(a) * sheets + b] += sum; if (a != b) all[size_t(b) * sheets + a] += sum; }
            }
            const std::vector<double> size = directions(all, sheets, turned);
            const double most = *std::max_element(size.begin(), size.end());
            Mix& mix = mixes[d];
            for (int c = 0; c < sheets; c++) if (size[c] > 1e-8 * most) { mix.rank++; for (int a = 0; a < sheets; a++) mix.part.push_back(float(turned[size_t(a) * sheets + c])); }
            mix.table.resize(size_t(49) * mix.rank * mix.rank * pp * pp);
        });
        team.run(int(depths.size()) * 49, [&](int job) {
            const int d = job / 49, way = job % 49;
            Mix& mix = mixes[d];
            const int rank = mix.rank;
            if (!rank || near_by(way) < 2) return;
            float* to = &mix.table[size_t(way) * rank * rank * pp * pp];
            std::vector<double> of(apart.size()), k(size_t(sheets) * rank);
            for (int i = 0; i < pp; i++) for (int j = 0; j < pp; j++) {
                for (size_t z = 0; z < apart.size(); z++) of[z] = inverse(d, way, i, j, apart[z]);
                for (int a = 0; a < sheets; a++) for (int r = 0; r < rank; r++) { double sum = 0; for (int b = 0; b < sheets; b++) sum += of[between[size_t(a) * sheets + b]] * mix.part[size_t(r) * sheets + b]; k[size_t(a) * rank + r] = sum; }
                for (int q_ = 0; q_ < rank; q_++) for (int r = 0; r < rank; r++) { double sum = 0; for (int a = 0; a < sheets; a++) sum += mix.part[size_t(q_) * sheets + a] * k[size_t(a) * rank + r]; to[((size_t(q_) * rank + r) * pp + i) * pp + j] = float(sum); }
            }
        });
    }

    // Between a square of level a and one of level b: offsets of their middles, in steps of the smaller one (and half of one more if they differ)
    void near_tables() {
        levels = finest + 1;
        table_at.assign(size_t(levels) * levels * apart.size(), nullptr);
        for (int at : leaves) for (int from : boxes[at].near) {
            const Box &a = boxes[at], &b = boxes[from];
            const int64_t reach = std::max({std::abs(b.x + b.side - a.x), std::abs(a.x + a.side - b.x), std::abs(b.y + b.side - a.y), std::abs(a.y + a.side - b.y)});
            for (int i = a.run; i < a.run + a.runs; i++) {
                if (i > a.run && runs[i].level == runs[i - 1].level && runs[i].sheet == runs[i - 1].sheet) continue;
                for (int j = b.run; j < b.run + b.runs; j++) {
                    if (j > b.run && runs[j].level == runs[j - 1].level && runs[j].sheet == runs[j - 1].sheet) continue;
                    Table& t = near_of[{runs[i].level, runs[j].level, between[size_t(runs[i].sheet) * sheets + runs[j].sheet]}];
                    t.reach = std::max(t.reach, reach);
                }
            }
        }
        std::vector<std::pair<std::array<int, 3>, Table*>> all;
        for (auto& [key, t] : near_of) { all.push_back({key, &t}); table_at[(size_t(key[0]) * levels + key[1]) * apart.size() + key[2]] = &t; }
        team.run(int(all.size()), [&](int k) {
            const auto [a, b, z_at] = all[k].first;
            Table& t = *all[k].second;
            const double sa = unit * double(int64_t(1) << (finest - a)), sb = unit * double(int64_t(1) << (finest - b)), step = std::min(sa, sb), more = a == b ? 0 : 0.5;
            const int64_t cells = t.reach >> (finest - std::max(a, b));
            t.rows = int(cells) + 1; t.wide = 2 * t.rows;
            t.of.resize(size_t(t.wide) * t.wide);
            for (int y = 0; y < t.rows; y++) for (int x = 0; x <= y; x++) {
                const double u = (x + more) * step, v = (y + more) * step, large = std::max(sa, sb);
                const double g = mean_of(apart[z_at], [&](double z) {
                    const double r2 = u * u + v * v + z * z;
                    return r2 > 64 * large * large ? 1 / std::sqrt(r2) * (1 + (r2 - 3 * z * z) * (sa * sa + sb * sb) / (24 * r2 * r2)) : mean_inverse(u, v, z, sa, sa, sb, sb);
                });
                const auto put = [&](int i, int j) { if (i >= -t.rows && i < t.rows && j >= -t.rows && j < t.rows) t.of[size_t(j + t.rows) * t.wide + i + t.rows] = float(g); };
                const int nx = a == b ? -x : -x - 1, ny = a == b ? -y : -y - 1;
                for (int i : {x, nx}) for (int j : {y, ny}) { put(i, j); put(j, i); }
            }
        });
    }

    void gather(const Box& b, float* m) const {
        for (int i = b.first; i < b.last; i++) {
            const float *wx = &weight[0][size_t(i) * p], *wy = &weight[1][size_t(i) * p];
            float* to = m + size_t(sorted[i].sheet) * pp * kValues;
            const Four v = load(&q[size_t(i) * kValues]);
            for (int y = 0; y < p; y++) for (int x = 0; x < p; x++, to += kValues) more(to, v * (wy[y] * wx[x]));
        }
    }
    void scatter(const Box& b, const float* l) {
        for (int i = b.first; i < b.last; i++) {
            const float *wx = &weight[0][size_t(i) * p], *wy = &weight[1][size_t(i) * p];
            const float* from = l + size_t(sorted[i].sheet) * pp * kValues;
            Four sum{};
            for (int y = 0; y < p; y++) for (int x = 0; x < p; x++, from += kValues) sum += load(from) * (wy[y] * wx[x]);
            more(&f[size_t(i) * kValues], sum);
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
    void near(const Box& a, const Box& b) {
        for (int i = a.run; i < a.run + a.runs; i++) for (int j = b.run; j < b.run + b.runs; j++) {
            const Run &r = runs[i], &s = runs[j];
            const Table& t = *table_at[(size_t(r.level) * levels + s.level) * apart.size() + between[size_t(r.sheet) * sheets + s.sheet]];
            const int small = finest - std::max(r.level, s.level);
            // offsets from the first of a to the first of b, in steps of the smaller; if they differ the middle of the small one is half a step past a line of that lattice
            const int64_t half_r = (int64_t(1) << (finest - r.level)), half_s = (int64_t(1) << (finest - s.level));
            const auto steps = [&](int64_t from, int64_t to) { const int64_t twice = 2 * to + half_s - 2 * from - half_r; return r.level == s.level ? twice >> (small + 1) : (twice - (int64_t(1) << small)) >> (small + 1); };
            const int64_t dx = steps(r.x, s.x) + t.rows, dy = steps(r.y, s.y) + t.rows;
            const float* row = &t.of[size_t(dy) * t.wide];
            const int64_t mine = half_r >> small, theirs = half_s >> small;  // from one square to the next, in the table
            const float* from = &q[size_t(s.first) * kValues];
            float* to = &f[size_t(r.first) * kValues];
            int k = 0;
            for (; k + 3 < r.count; k += 4, to += 4 * kValues) {
                const float *g = row + dx - k * mine, *g1 = g - mine, *g2 = g1 - mine, *g3 = g2 - mine;
                Four a0{}, a1{}, a2{}, a3{};
                for (int m = 0; m < s.count; m++) { const Four v = load(from + m * kValues); const int64_t at = m * theirs; a0 += v * g[at]; a1 += v * g1[at]; a2 += v * g2[at]; a3 += v * g3[at]; }
                more(to, a0); more(to + 4, a1); more(to + 8, a2); more(to + 12, a3);
            }
            for (; k < r.count; k++, to += kValues) {
                const float* g = row + dx - k * mine;
                Four a{};
                for (int m = 0; m < s.count; m++) a += load(from + m * kValues) * g[m * theirs];
                more(to, a);
            }
        }
    }
};
