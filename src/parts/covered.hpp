// covered.hpp: how much of each point of a grid lies under shapes, so that an edge can be drawn where it is and not where the grid is. Knows neither copper nor boards.
//
//   Covered all(origin, step, wide, tall);
//   all.add(shape); all.take(hole);
//   all.part(i)        of point i, 0 to 255
//
// Each point is 16 places, 4 by 4. Shapes may lie on each other: a place is covered or it isn't, so nothing counts twice and no seam shows between two that touch.
#pragma once
#include "board.hpp"
#include <bit>

class Covered {
public:
    const Vec origin;
    const double step;
    const int wide, tall;
    Covered(Vec from, double size, int w, int t) : origin(from), step(size), wide(w), tall(t), places(size_t(w) * size_t(t), 0) {}

    void add(const Shape& s) { each(s, [](uint16_t& at, uint16_t bits) { at = uint16_t(at | bits); }); }
    void take(const Shape& s) { each(s, [](uint16_t& at, uint16_t bits) { at = uint16_t(at & ~bits); }); }
    uint8_t part(size_t i) const { return uint8_t(std::popcount(places[i]) * 255 / 16); }
    std::vector<uint8_t> parts() const { std::vector<uint8_t> all(places.size()); for (size_t i = 0; i < all.size(); i++) all[i] = part(i); return all; }

private:
    std::vector<uint16_t> places;

    template <class Do> void each(const Shape& s, const Do& change) {
        if (s.at.empty()) return;
        const double fine = step / 4;
        double low = 1e30, high = -1e30;
        for (Vec v : s.at) { low = std::min(low, v.y - s.r); high = std::max(high, v.y + s.r); }
        const int first = std::max(0, int(std::ceil((low - origin.y) / fine - 0.5))), last = std::min(4 * tall - 1, int(std::floor((high - origin.y) / fine - 0.5)));
        if (first > last) return;
        if (s.at.size() <= 2) {
            for (int y = first; y <= last; y++) if (const auto [from, to] = across(s, origin.y + (y + 0.5) * fine); from <= to) line(y, from, to, change);
            return;
        }
        // A polygon: all its sides once, each into the lines that it passes
        std::vector<std::vector<double>> passes(size_t(last - first + 1));
        for (size_t i = 0; i < s.at.size(); i++) {
            Vec a = s.at[i], b = s.at[(i + 1) % s.at.size()];
            if (a.y > b.y) std::swap(a, b);
            const int from = std::max(first, int(std::ceil((a.y - origin.y) / fine - 0.5))), to = std::min(last, int(std::ceil((b.y - origin.y) / fine - 0.5)) - 1);
            for (int y = from; y <= to; y++) passes[size_t(y - first)].push_back(a.x + (b.x - a.x) * ((origin.y + (y + 0.5) * fine - a.y) / (b.y - a.y)));
        }
        for (int y = first; y <= last; y++) {
            std::vector<double>& x = passes[size_t(y - first)];
            std::sort(x.begin(), x.end());
            for (size_t i = 0; i + 1 < x.size(); i += 2) line(y, x[i], x[i + 1], change);
        }
    }
    // Where a line with round ends is at this height: from, to. It bulges nowhere inward, so that is one piece
    static std::pair<double, double> across(const Shape& s, double y) {
        const Vec a = s.at[0], b = s.at.back();
        double from = 1e30, to = -1e30;
        const auto take = [&](double x) { from = std::min(from, x); to = std::max(to, x); };
        for (Vec v : {a, b}) if (const double d = s.r * s.r - (y - v.y) * (y - v.y); d >= 0) { take(v.x - std::sqrt(d)); take(v.x + std::sqrt(d)); }
        if (const double whole = length(b - a); whole > 0) {
            const Vec n{-(b.y - a.y) / whole * s.r, (b.x - a.x) / whole * s.r};
            const Vec corner[4] = {a + n, b + n, b - n, a - n};
            for (int i = 0; i < 4; i++) { const Vec p = corner[i], q = corner[(i + 1) % 4]; if ((p.y <= y) != (q.y <= y)) take(p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y)); }
        }
        return {from, to};
    }
    template <class Do> void line(int y, double from, double to, const Do& change) {
        const double fine = step / 4;
        const int a = std::max(0, int(std::ceil((from - origin.x) / fine - 0.5))), b = std::min(4 * wide, int(std::ceil((to - origin.x) / fine - 0.5)));  // up to b, without it
        if (a >= b) return;
        uint16_t* const row = &places[size_t(y / 4) * size_t(wide)];
        const int shift = 4 * (y % 4);
        for (int x = a / 4; x <= (b - 1) / 4; x++) {
            const int l = std::max(a - 4 * x, 0), h = std::min(b - 4 * x, 4);
            change(row[x], uint16_t(((1 << h) - (1 << l)) << shift));
        }
    }
};
