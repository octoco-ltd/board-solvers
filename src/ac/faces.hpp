// faces.hpp: upright currents beside flat copper, such as vias between planes. Their field lies along the copper and pushes what flows there to the face that it comes in at.
//
//   Faces faces(flats, posts, team);
//   faces.add(amps, more, volts, along);   amps: of each post. more: of each flat, what its upper face carries more than its lower one, times its area: x and y, real and imaginary.
//                                          volts: gets half of what the upper face has more, for each A. along: what those flats do to the posts in return
//
// Both in units of mu / 4 pi, for each radian per second. In copper no volts are left along z: what an upright current induces there, the potential takes back. So the upper face lies a * thick higher than
// the lower one, where a is the potential of that upright current, and the slope of a along the copper drives a current out through one face and back through the other.
// A post from afar is smooth: boxes of copper feel it at 4 x 4 points, as in coupling.hpp, and only flats close to a post one by one. A box holds the copper of all layers. Where it is much wider than all of them are
// high, three heights do for all: on a board of ten layers with 14,000 vias that takes a third of the time.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>
#include "../parts/threads.hpp"
#include "posts.hpp"

struct Flat { double x, y, side, z, thick; };  // a square, its low corner, in the middle of its copper

class Faces {
public:
    using C = std::complex<double>;
    Faces(std::vector<Flat> all, const std::vector<Post>& posts, Team& team) : flats(std::move(all)), team(team) {
        for (const Post& p : posts) { px.push_back(float(p.x)); py.push_back(float(p.y)); low.push_back(float(p.low)); high.push_back(float(p.high)); }
        for (int i = 0; i < 4; i++) node[i] = std::cos(std::numbers::pi * (i + 0.5) / 4);
        for (int h : {0, 1}) for (int i = 0; i < 4; i++) { const std::array<float, 4> w = at((h ? 0.5 : -0.5) + node[i] / 2); for (int j = 0; j < 4; j++) half[h][i][j] = w[size_t(j)]; }
        for (const Flat& f : flats) height.push_back(f.z);
        std::sort(height.begin(), height.end()); height.erase(std::unique(height.begin(), height.end()), height.end());
        for (const Flat& f : flats) sheet.push_back(int(std::lower_bound(height.begin(), height.end(), f.z) - height.begin()));
        if (flats.empty() || posts.empty()) return;
        // Three heights for all of them, and how much each counts at each layer
        const double middle = (height.front() + height.back()) / 2, up = std::max(1e-9, (height.back() - height.front()) / 2);
        for (int i = 0; i < 3; i++) three[i] = middle + up * std::cos(std::numbers::pi * (i + 0.5) / 3);
        for (double z : height) { std::array<float, 3> w; for (int i = 0; i < 3; i++) { double v = 1; for (int j = 0; j < 3; j++) if (j != i) v *= (z - three[j]) / (three[i] - three[j]); w[size_t(i)] = float(v); } lift.push_back(w); }
        order.resize(flats.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
        std::vector<int> every(posts.size());
        for (size_t j = 0; j < every.size(); j++) every[j] = int(j);
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (const Flat& f : flats) { x0 = std::min(x0, f.x); y0 = std::min(y0, f.y); x1 = std::max(x1, f.x + f.side); y1 = std::max(y1, f.y + f.side); }
        plant({(x0 + x1) / 2, (y0 + y1) / 2, std::max(x1 - x0, y1 - y0) / 2 * 1.0001, 0, int(order.size())}, every, 0);
        for (size_t b = 0; b < boxes.size(); b++) if (boxes[b].stay > boxes[b].first) leaves.push_back(int(b));
        int64_t pairs = 0;
        for (int b : leaves) { boxes[size_t(b)].pair = pairs; pairs += int64_t(boxes[size_t(b)].near.size()) * (boxes[size_t(b)].stay - boxes[size_t(b)].first); }
        slope.resize(size_t(pairs));
        where.resize(order.size());
        team.split(int64_t(leaves.size()), 4, [&](int64_t a, int64_t e) { for (int64_t k = a; k < e; k++) {
            const Box& b = boxes[size_t(leaves[size_t(k)])];
            auto* s = slope.data() + b.pair;
            for (int i = b.first; i < b.stay; i++) {
                const Flat& f = flats[size_t(order[size_t(i)])];
                where[size_t(i)] = {at((f.x + f.side / 2 - b.x) / b.half), at((f.y + f.side / 2 - b.y) / b.half)};
                for (int j : b.near) {
                    const Post& p = posts[size_t(j)];
                    double v[4];  // at its corners: what the mean slope over the square is made of
                    for (int c = 0; c < 4; c++) { const double d = std::max(std::hypot(f.x + f.side * (c & 1) - p.x, f.y + f.side * (c >> 1) - p.y), p.r); v[c] = std::asinh((f.z - p.low) / d) + std::asinh((p.high - f.z) / d); }
                    *s++ = {float((v[1] - v[0] + v[3] - v[2]) / (2 * f.side)), float((v[2] - v[0] + v[3] - v[1]) / (2 * f.side))};
                }
            }
        } });
        holds.resize(boxes.size() * height.size()); feels.resize(holds.size());
    }
    // volts[i]: {x real, x imaginary, y real, y imaginary}
    void add(const std::vector<C>& amps, const std::vector<std::array<double, 4>>& more, std::vector<std::array<double, 4>>& volts, std::vector<C>& along) {
        if (boxes.empty()) return;
        const size_t layers = height.size();
        // Up: of each box, its flats as 4 x 4 points on each layer
        for (size_t d = depths.size(); d-- > 0;) team.split(int64_t(depths[d].size()), 8, [&](int64_t a, int64_t e) { for (int64_t k = a; k < e; k++) {
            const size_t me = size_t(depths[d][size_t(k)]);
            const Box& b = boxes[me];
            for (size_t l = 0; l < layers; l++) if (b.has >> l & 1) holds[me * layers + l] = {};
            for (int i = b.first; i < b.stay; i++) { Points& m = holds[me * layers + size_t(sheet[size_t(order[size_t(i)])])]; const auto& [u, v] = where[size_t(i)]; const double t = thick_of(i); const auto& q = more[size_t(order[size_t(i)])]; for (size_t y = 0; y < 4; y++) for (size_t x = 0; x < 4; x++) for (size_t c = 0; c < 4; c++) m[4 * y + x][c] += u[x] * v[y] * float(q[c] * t); }
            for (int c = 0; c < 4; c++) if (const int child = b.child[c]; child >= 0) for (size_t l = 0; l < layers; l++) if (boxes[size_t(child)].has >> l & 1) shift(holds[size_t(child) * layers + l], holds[me * layers + l], c, false);
        } });
        // Across, both ways at once; and one by one what is near
        std::atomic<size_t> next{0}, next_leaf{0};
        std::vector<std::vector<C>> back(size_t(team.size()), std::vector<C>(amps.size()));
        team.run(team.size(), [&](int share) {
            std::vector<C>& to = back[size_t(share)];
            std::vector<float> x, y, lo, hi, gx, gy, re, im, sum_re, sum_im;
            for (size_t k; (k = next++) < boxes.size();) {
                const Box& b = boxes[k];
                for (size_t l = 0; l < layers; l++) if (b.has >> l & 1) feels[k * layers + l] = {};
                const size_t n = b.far.size(), wide = (n + 3) / 4 * 4;
                if (!n) continue;
                for (auto* v : {&x, &y, &lo, &hi, &gx, &gy, &re, &im}) v->assign(wide, 0);
                sum_re.assign(wide, 0); sum_im.assign(wide, 0);
                for (size_t j = 0; j < n; j++) { const size_t p = size_t(b.far[j]); x[j] = float(b.x) - px[p]; y[j] = float(b.y) - py[p]; re[j] = float(amps[p].real()); im[j] = float(amps[p].imag()); }
                const auto at_height = [&](double z, const Points& m, Points& f) {
                    for (size_t j = 0; j < n; j++) { const size_t p = size_t(b.far[j]); lo[j] = float(z) - low[p]; hi[j] = high[p] - float(z); }
                    for (size_t q = 0; q < 16; q++) {
                        const float ox = float(node[q & 3] * b.half), oy = float(node[q >> 2] * b.half);
                        float *const ax = gx.data(), *const ay = gy.data(); const float *const xs = x.data(), *const ys = y.data(), *const u = lo.data(), *const v = hi.data();
                        for (size_t j = 0; j < n; j++) { const float dx = xs[j] + ox, dy = ys[j] + oy, r2 = dx * dx + dy * dy, s = -(u[j] / std::sqrt(r2 + u[j] * u[j]) + v[j] / std::sqrt(r2 + v[j] * v[j])) / r2; ax[j] = s * dx; ay[j] = s * dy; }
                        Four s0{}, s1{}, s2{}, s3{};  // four posts at a time
                        const auto& w = m[q];
                        for (size_t j = 0; j < n; j += 4) {
                            const Four x4 = load(ax + j), y4 = load(ay + j), r4 = load(re.data() + j), i4 = load(im.data() + j);
                            s0 += x4 * r4; s1 += x4 * i4; s2 += y4 * r4; s3 += y4 * i4;
                            keep(sum_re.data() + j, load(sum_re.data() + j) + x4 * w[0] + y4 * w[2]); keep(sum_im.data() + j, load(sum_im.data() + j) + x4 * w[1] + y4 * w[3]);
                        }
                        const auto all_of = [](Four v) { return v[0] + v[1] + v[2] + v[3]; };
                        f[q] = {all_of(s0), all_of(s1), all_of(s2), all_of(s3)};
                    }
                };
                if (std::popcount(b.has) > 3 && b.half > 0.9 * (height.back() - height.front())) {
                    for (size_t h = 0; h < 3; h++) {
                        Points m{}, f;
                        for (size_t l = 0; l < layers; l++) if (b.has >> l & 1) for (size_t q = 0; q < 16; q++) for (size_t c = 0; c < 4; c++) m[q][c] += lift[l][h] * holds[k * layers + l][q][c];
                        at_height(three[h], m, f);
                        for (size_t l = 0; l < layers; l++) if (b.has >> l & 1) for (size_t q = 0; q < 16; q++) for (size_t c = 0; c < 4; c++) feels[k * layers + l][q][c] += lift[l][h] * f[q][c];
                    }
                } else for (size_t l = 0; l < layers; l++) if (b.has >> l & 1) at_height(height[l], holds[k * layers + l], feels[k * layers + l]);
                for (size_t j = 0; j < n; j++) to[size_t(b.far[j])] += C(sum_re[j], sum_im[j]);
            }
            for (size_t k; (k = next_leaf++) < leaves.size();) {
                const Box& b = boxes[size_t(leaves[k])];
                const auto* s = slope.data() + b.pair;
                for (int i = b.first; i < b.stay; i++) {
                    const double t = thick_of(i);
                    const auto& q = more[size_t(order[size_t(i)])];
                    const C mx(q[0] * t, q[1] * t), my(q[2] * t, q[3] * t);
                    C vx = 0, vy = 0;
                    for (int j : b.near) { const auto [gx_, gy_] = *s++; vx += amps[size_t(j)] * double(gx_); vy += amps[size_t(j)] * double(gy_); to[size_t(j)] += mx * double(gx_) + my * double(gy_); }
                    auto& o = volts[size_t(order[size_t(i)])];
                    o[0] += vx.real() * t; o[1] += vx.imag() * t; o[2] += vy.real() * t; o[3] += vy.imag() * t;
                }
            }
        });
        for (const auto& b : back) for (size_t j = 0; j < along.size(); j++) along[j] += b[j];
        // Down
        for (size_t d = 0; d < depths.size(); d++) team.split(int64_t(depths[d].size()), 8, [&](int64_t a, int64_t e) { for (int64_t k = a; k < e; k++) {
            const size_t me = size_t(depths[d][size_t(k)]);
            const Box& b = boxes[me];
            for (int c = 0; c < 4; c++) if (const int child = b.child[c]; child >= 0) for (size_t l = 0; l < layers; l++) if (boxes[size_t(child)].has >> l & 1) shift(feels[me * layers + l], feels[size_t(child) * layers + l], c, true);
            for (int i = b.first; i < b.stay; i++) {
                const Points& f = feels[me * layers + size_t(sheet[size_t(order[size_t(i)])])];
                const auto& [u, v] = where[size_t(i)];
                const double t = thick_of(i);
                auto& o = volts[size_t(order[size_t(i)])];
                float s[4] = {};
                for (size_t y = 0; y < 4; y++) for (size_t x = 0; x < 4; x++) for (size_t c = 0; c < 4; c++) s[c] += u[x] * v[y] * f[4 * y + x][c];
                for (size_t c = 0; c < 4; c++) o[c] += double(s[c]) * t;
            }
        } });
    }
private:
    using Points = std::array<std::array<float, 4>, 16>;
    typedef float Four __attribute__((vector_size(16)));
    static Four load(const float* p) { Four v; __builtin_memcpy(&v, p, sizeof v); return v; }
    static void keep(float* p, Four v) { __builtin_memcpy(p, &v, sizeof v); }
    struct Box { double x, y, half; int first, last; int child[4] = {-1, -1, -1, -1}; int stay = 0; uint64_t has = 0; int64_t pair = 0; std::vector<int> far = {}, near = {}; };  // first to stay: its own flats, and the others in its quarters. has: a bit for each layer with copper in it
    static constexpr int kFew = 24;
    std::vector<Flat> flats;
    Team& team;
    std::vector<float> px, py, low, high;
    double node[4], three[3];
    float half[2][4][4];  // [lower or upper half][its point][point of the whole]
    std::vector<double> height;                 // of each layer
    std::vector<std::array<float, 3>> lift;     // and how much each of the three heights counts there
    std::vector<int> sheet, order, leaves;      // sheet: of each flat. leaves: boxes with flats of their own
    std::vector<Box> boxes;
    std::vector<std::vector<int>> depths;
    std::vector<std::array<std::array<float, 4>, 2>> where;  // of each flat in our order: how much each point of its box counts
    std::vector<std::array<float, 2>> slope;                 // of the potential of a post near it, along x and y
    std::vector<Points> holds, feels;                        // of each box, on each layer

    double thick_of(int i) const { return -flats[size_t(order[size_t(i)])].thick / 2; }
    std::array<float, 4> at(double x) const {  // how much each of four points counts at x, from -1 to 1
        std::array<float, 4> w;
        for (int i = 0; i < 4; i++) { double v = 1; for (int j = 0; j < 4; j++) if (j != i) v *= (x - node[j]) / (node[i] - node[j]); w[size_t(i)] = float(v); }
        return w;
    }
    void shift(const Points& from, Points& to, int child, bool down) const {  // between the points of a box and those of one of its quarters
        const auto &hx = half[child & 1], &hy = half[child >> 1];
        Points mid{};
        for (size_t y = 0; y < 4; y++) for (size_t a = 0; a < 4; a++) for (size_t b = 0; b < 4; b++) for (size_t c = 0; c < 4; c++) mid[4 * y + a][c] += (down ? hx[a][b] : hx[b][a]) * from[4 * y + b][c];
        for (size_t a = 0; a < 4; a++) for (size_t b = 0; b < 4; b++) for (size_t x = 0; x < 4; x++) for (size_t c = 0; c < 4; c++) to[4 * a + x][c] += (down ? hy[a][b] : hy[b][a]) * mid[4 * b + x][c];
    }
    int plant(Box b, const std::vector<int>& some, size_t depth) {
        for (int j : some) (std::max(std::abs(px[size_t(j)] - b.x), std::abs(py[size_t(j)] - b.y)) >= 3 * b.half ? b.far : b.near).push_back(j);
        // What is wider than a quarter of this box stays here: a large square of a plane lies under small ones of a track, and a box smaller than it would take a post that it feels closely for one far away
        const bool all = b.near.empty() || b.last - b.first <= kFew || depth > 30;
        b.stay = all ? b.last : int(std::stable_partition(order.begin() + b.first, order.begin() + b.last, [&](int i) { return flats[size_t(i)].side > b.half; }) - order.begin());
        for (int i = b.first; i < b.last; i++) b.has |= uint64_t(1) << sheet[size_t(order[size_t(i)])];
        const int me = int(boxes.size());
        boxes.push_back(b);
        if (depths.size() <= depth) depths.emplace_back();
        depths[depth].push_back(me);
        if (b.stay == b.last) return me;
        const auto part = [&](int from, int to, bool second, double middle) { return int(std::stable_partition(order.begin() + from, order.begin() + to, [&](int i) { const Flat& f = flats[size_t(i)]; return (second ? f.y : f.x) + f.side / 2 < middle; }) - order.begin()); };
        const int y = part(b.stay, b.last, true, b.y), x0 = part(b.stay, y, false, b.x), x1 = part(y, b.last, false, b.x), ends[5] = {b.stay, x0, y, x1, b.last};
        for (int c = 0; c < 4; c++) if (ends[c] < ends[c + 1]) { const int k = plant({b.x + (c & 1 ? .5 : -.5) * b.half, b.y + (c >> 1 ? .5 : -.5) * b.half, b.half / 2, ends[c], ends[c + 1]}, b.near, depth + 1); boxes[size_t(me)].child[c] = k; }
        return me;
    }
};
