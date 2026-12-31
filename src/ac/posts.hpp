// posts.hpp: straight wires that all stand upright, such as vias and the legs of parts: the volts that each induces in all others, by the formula of Neumann.
//
//   Posts posts(all, team);
//   posts.add(in, out);        out[i] += the sum over j of henries(i, j) * in[j]: A in, and volts for each radian per second out
//   posts.own(i)               henries of one on its own
//
// A few hundred: all pairs. More, as in the planes of a large board: those close by one by one, the others in groups (coupling.hpp).
#pragma once
#include <complex>
#include "../parts/coupling.hpp"

struct Post { double x, y, r, low, high; };  // mm

inline double henries(double d, double a0, double a1, double b0, double b1) {  // between two wires along z, d apart, from a0 to a1 and from b0 to b1
    constexpr double mu = 4e-10 * std::numbers::pi;  // H/mm
    const auto f = [&](double u) { return u * std::asinh(u / d) - std::sqrt(u * u + d * d); };
    return mu / (4 * std::numbers::pi) * (f(a1 - b0) - f(a1 - b1) - f(a0 - b0) + f(a0 - b1));
}
inline double henries(const Post& a, const Post& b) { return henries(std::max(std::hypot(a.x - b.x, a.y - b.y), a.r), a.low, a.high, b.low, b.high); }

class Posts {
public:
    using C = std::complex<double>;
    Posts(std::vector<Post> all, Team& team, size_t few = 1000) : posts(std::move(all)), team(team) {
        const size_t n = posts.size();
        if (n <= few) {
            each.resize(n * n);
            team.split(int64_t(n), 16, [&](int64_t from, int64_t to) { for (size_t i = size_t(from); i < size_t(to); i++) for (size_t j = 0; j < n; j++) each[i * n + j] = henries(posts[i], posts[j]); });
            return;
        }
        // From afar a post is two points on it, those of Gauss, each with half of its length. No box is smaller than the longest post, so that this holds for boxes that don't touch
        std::map<std::pair<double, double>, int> sheet;
        std::vector<double> height, thick;
        std::vector<int> on;
        std::vector<std::array<double, 2>> at;
        double longest = 0;
        for (const Post& p : posts) {
            const auto [i, is_new] = sheet.try_emplace({p.low, p.high}, int(height.size()));
            if (is_new) { height.push_back((p.low + p.high) / 2); thick.push_back(std::abs(p.high - p.low) / std::sqrt(3.)); }
            on.push_back(i->second); at.push_back({p.x, p.y});
            longest = std::max(longest, std::abs(p.high - p.low));
        }
        grouped = std::make_unique<Coupling>(at, on, std::max(longest, 0.5), height, thick, [&](int i, int j) { return henries(posts[size_t(i)], posts[size_t(j)]) / (kFar * long_(i) * long_(j)); }, team);
        four.resize(4 * n); back.resize(4 * n);
    }
    double own(size_t i) const { return henries(posts[i], posts[i]); }
    void add(const std::vector<C>& in, std::vector<C>& out) {
        const size_t n = posts.size();
        if (!grouped) {
            team.split(int64_t(n), 32, [&](int64_t from, int64_t to) { for (size_t i = size_t(from); i < size_t(to); i++) {
                double re = 0, im = 0;
                for (size_t j = 0; j < n; j++) { const double m = each[i * n + j]; re += m * in[j].real(); im += m * in[j].imag(); }
                out[i] += C(re, im);
            } });
            return;
        }
        for (size_t i = 0; i < n; i++) { four[4 * i] = in[i].real() * long_(int(i)); four[4 * i + 1] = in[i].imag() * long_(int(i)); }
        std::fill(back.begin(), back.end(), 0.);
        grouped->add(four.data(), back.data());
        for (size_t i = 0; i < n; i++) out[i] += C(back[4 * i], back[4 * i + 1]) * (kFar * long_(int(i)));
    }
private:
    static constexpr double kFar = 1e-10;  // H/mm: mu / 4 pi
    double long_(int i) const { return posts[size_t(i)].high - posts[size_t(i)].low; }  // with its sign, as the current counts
    std::vector<Post> posts;
    Team& team;
    std::vector<double> each, four, back;
    std::unique_ptr<Coupling> grouped;
};
