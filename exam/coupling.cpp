// coupling.cpp: does the fast way to let every square feel every other one give what adding up all pairs gives?
// One line for each case: name | squares | error | limit | ms | remark
#include "../src/ac/posts.hpp"
#include "known_ac.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>

static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void say(const char* name, size_t squares, double error, double limit, double ms, const std::string& remark) { printf("%s | %zu | %.3e | %.1e | %.1f | %s\n", name, squares, error, limit, ms, remark.c_str()); fflush(stdout); }

// Tiles of 4 x 4 squares, some missing, each with squares of its own size; and some squares missing
static std::vector<Square> tiles(int across, int sheets, std::mt19937& g, int (*level)(int, int, int, std::mt19937&)) {
    std::vector<Square> all;
    for (int s = 0; s < sheets; s++) for (int y = 0; y < across; y++) for (int x = 0; x < across; x++) {
        const int l = level(x, y, across, g);
        if (g() % 7) for (int j = 0; j < 4 << l; j++) for (int i = 0; i < 4 << l; i++) if (g() % 9) all.push_back({((x - 9) << (l + 2)) + i, ((y + 3) << (l + 2)) + j, l, s});
    }
    return all;
}
static std::vector<double> values(const std::vector<Square>& all, std::mt19937& g) {  // the first two mostly one way, as in a wide track; the others every way, as in an eddy
    std::uniform_real_distribution<double> u(-1, 1);
    std::vector<double> in(all.size() * 4);
    for (size_t i = 0; i < all.size(); i++) for (int v = 0; v < 4; v++) in[i * 4 + v] = (v < 2 ? 1 + 0.3 * u(g) : u(g)) / std::pow(4., all[i].level);
    return in;
}
// The largest error of any of the four values, all squares taken together, against all pairs: at every `skip`-th square
static double against_pairs(const std::vector<Square>& all, double h, const std::vector<double>& heights, const std::vector<double>& in, const std::vector<double>& out, int skip, const std::vector<double>& thick = {}) {
    std::vector<int> at;
    for (int i = 0; i < int(all.size()); i += skip) at.push_back(i);
    std::vector<std::array<double, 4>> exact(at.size());
    std::vector<std::thread> crew;
    for (int t = 0; t < 4; t++) crew.emplace_back([&, t] { for (size_t k = t; k < at.size(); k += 4) {
        const Square& p = all[at[k]];
        const double a = h / (1 << p.level);
        std::array<double, 4> sum{};
        for (size_t j = 0; j < all.size(); j++) {
            const Square& q = all[j];
            const double b = h / (1 << q.level), x = (p.x + .5) * a - (q.x + .5) * b, y = (p.y + .5) * a - (q.y + .5) * b, large = std::max(a, b);
            const auto one = [&](double z) { const double r2 = x * x + y * y + z * z; return r2 > 400 * large * large ? 1 / std::sqrt(r2) + (r2 - 3 * z * z) * (a * a + b * b) / (24 * r2 * r2 * std::sqrt(r2)) : mean_inverse(x, y, z, a, a, b, b); };
            double g = 0;
            if (thick.empty()) g = one(heights[p.sheet] - heights[q.sheet]);
            else for (double u : {-0.5, 0.5}) for (double v : {-0.5, 0.5}) g += one(heights[p.sheet] + u * thick[p.sheet] - heights[q.sheet] - v * thick[q.sheet]) / 4;
            for (int v = 0; v < 4; v++) sum[v] += g * in[j * 4 + v];
        }
        exact[k] = sum;
    } });
    for (auto& c : crew) c.join();
    double worst = 0;
    for (int v = 0; v < 4; v++) { double off = 0, size = 0; for (size_t k = 0; k < at.size(); k++) { off += std::pow(out[size_t(at[k]) * 4 + v] - exact[k][v], 2); size += exact[k][v] * exact[k][v]; } worst = std::max(worst, std::sqrt(off / size)); }
    return worst;
}

int main() {
    std::mt19937 g(2026);
    std::uniform_real_distribution<double> u(0, 1);
    {   // the mean of 1/r between two rectangles: what one does at a point is known by hand; that along the other in pieces, small ones at the edges of the first
        double worst = 0; std::string where; int many = 0;
        const double t0 = now();
        for (int k = 0; k < 60; k++, many++) {
            const double a = 0.2 + u(g), b = 0.2 + u(g), c = 0.2 + u(g), d = 0.2 + u(g), z = k % 3 == 0 ? 0 : k % 3 == 1 ? 0.02 : u(g), x = k % 5 == 0 ? (a + c) / 2 : 2 * u(g) - 1, y = k % 5 < 2 ? 0 : 2 * u(g) - 1;
            const auto at_point = [&](double px, double py) {
                const auto corner = [z](double s, double t) { const double r = std::sqrt(s * s + t * t + z * z); return (t != 0 ? t * std::asinh(s / std::hypot(t, z)) : 0) + (s != 0 ? s * std::asinh(t / std::hypot(s, z)) : 0) - (z != 0 ? z * std::atan(s * t / (z * r)) : 0); };
                return corner(px + c / 2, py + d / 2) - corner(px - c / 2, py + d / 2) - corner(px + c / 2, py - d / 2) + corner(px - c / 2, py - d / 2);
            };
            const auto pieces = [](double from, double to, std::vector<double> at) {  // cut at the edges of the other, and smaller and smaller towards them
                std::vector<double> cuts = {from, to};
                for (double e : at) for (double w = 1; w > 1e-7; w /= 4) for (double s : {-w, w}) if (e + s > from && e + s < to) cuts.push_back(e + s);
                for (double e : at) if (e > from && e < to) cuts.push_back(e);
                std::sort(cuts.begin(), cuts.end());
                return cuts;
            };
            static std::vector<double> gx, gw;
            if (gx.empty()) known::gauss(6, gx, gw);
            const auto xs = pieces(x - a / 2, x + a / 2, {-c / 2, c / 2}), ys = pieces(y - b / 2, y + b / 2, {-d / 2, d / 2});
            double sum = 0;
            for (size_t i = 1; i < xs.size(); i++) for (size_t j = 1; j < ys.size(); j++) for (int m = 0; m < 6; m++) for (int n = 0; n < 6; n++)
                sum += gw[m] * gw[n] / 4 * (xs[i] - xs[i - 1]) * (ys[j] - ys[j - 1]) * at_point((xs[i] + xs[i - 1] + gx[m] * (xs[i] - xs[i - 1])) / 2, (ys[j] + ys[j - 1] + gx[n] * (ys[j] - ys[j - 1])) / 2);
            const double error = std::abs(mean_inverse(x, y, z, a, b, c, d) / (sum / (a * b * c * d)) - 1);
            if (!(error <= worst)) { worst = error; char q[100]; snprintf(q, sizeof q, "worst: %.3g %.3g %.3g apart", x, y, z); where = q; }
        }
        say("the mean of 1/r between two rectangles", many, worst, 1e-7, now() - t0, where);
    }
    const std::vector<double> z = {0, 0.035, 0.2, 0.235, 1.4, 1.435};
    Team team(6);
    const struct { const char* name; int across, sheets; int (*level)(int, int, int, std::mt19937&); } kinds[] = {
        {"squares of one size", 14, 4, [](int, int, int, std::mt19937&) { return 1; }},
        {"squares of every size, mixed", 9, 4, [](int, int, int, std::mt19937& g) { return int(g() % 4); }},
        {"a board that is fine in one place", 14, 6, [](int x, int y, int n, std::mt19937&) { const double d = std::hypot(x - n / 3., y - n / 2.) / n; return d < 0.07 ? 5 : d < 0.14 ? 2 : 0; }}};
    for (const auto& k : kinds) {
        const auto all = tiles(k.across, k.sheets, g, k.level);
        const std::vector<double> heights(z.begin(), z.begin() + k.sheets), in = values(all, g);
        std::vector<double> out(in.size());
        const double t0 = now();
        Coupling c(all, 0.25, heights, team);
        const double t1 = now();
        c.add(in.data(), out.data());
        const double t2 = now();
        say(k.name, all.size(), against_pairs(all, 0.25, heights, in, out, int(all.size() / 900)), 1e-3, t2 - t0, "made in " + std::to_string(int(t1 - t0)) + " ms");
    }
    {   // sheets with a thickness, one without among them: each square is half on one face and half on the other
        const auto all = tiles(9, 4, g, [](int, int, int, std::mt19937& g) { return int(g() % 4); });
        const std::vector<double> heights = {0, 0.2, 0.31, 1.5}, thick = {0.035, 0, 0.12, 0.4}, in = values(all, g);
        std::vector<double> out(in.size());
        const double t0 = now();
        Coupling(all, 0.25, heights, team, thick).add(in.data(), out.data());
        const double t1 = now();
        say("sheets with a thickness", all.size(), against_pairs(all, 0.25, heights, in, out, int(all.size() / 900), thick), 1e-3, t1 - t0, "");
    }
    {   // the two faces of the same copper: the same squares on two sheets each, which it does at once
        auto all = tiles(9, 2, g, [](int, int, int, std::mt19937& g) { return int(g() % 4); });
        const size_t half = all.size();
        for (size_t i = 0; i < half; i++) { Square s = all[i]; s.sheet += 2; all.push_back(s); }
        const std::vector<double> heights = {0, 0.2, 0.035, 0.27}, in = values(all, g);
        std::vector<double> out(in.size());
        const double t0 = now();
        Coupling(all, 0.25, heights, team).add(in.data(), out.data());
        const double t1 = now();
        say("the two faces of the same copper", all.size(), against_pairs(all, 0.25, heights, in, out, int(all.size() / 900)), 1e-3, t1 - t0, "");
    }
    {   // planes in large squares, and between them tracks in small ones: inside of the sum the large ones are cut there
        std::vector<Square> all;
        for (int s : {0, 3}) for (int y = 0; y < 30; y++) for (int x = 0; x < 30; x++) if (g() % 9) all.push_back({x, y, 0, s});
        for (int s : {1, 2}) for (int y = 0; y < 12; y++) for (int x = 0; x < 480; x++) if (g() % 9) all.push_back(s == 1 ? Square{x, 200 + y, 4, s} : Square{300 + y, x, 4, s});
        const std::vector<double> heights = {0, 0.2, 0.235, 0.435}, in = values(all, g);
        std::vector<double> out(in.size());
        const double t0 = now();
        Coupling(all, 0.5, heights, team).add(in.data(), out.data());
        const double t1 = now();
        say("tracks in small squares between planes in large ones", all.size(), against_pairs(all, 0.5, heights, in, out, int(all.size() / 1500)), 1e-3, t1 - t0, "");
    }
    {   // vias of a large board: in rows along its edges, in fields, and anywhere, between any two of its layers; the current goes up in some and down in others
        const std::vector<double> z = {0, 0.1, 0.25, 0.8, 1.35, 1.5, 1.6};
        std::vector<Post> all;
        for (int i = 0; i < 6000; i++) {
            const int a = int(g() % 7), b = (a + 1 + int(g() % 6)) % 7, kind = i % 3;
            const double x = kind == 0 ? 100 * u(g) : kind == 1 ? 40 + 0.8 * double(i / 3 % 45) : 0.5 * double(i / 3 % 200), y = kind == 0 ? 80 * u(g) : kind == 1 ? 30 + 0.8 * double(i / 135) : i % 2 ? 0.3 : 79.7;
            all.push_back({x, y, 0.1 + 0.1 * u(g), z[size_t(std::min(a, b))], z[size_t(std::max(a, b))]});
        }
        std::vector<std::complex<double>> in, out(all.size()), exact(all.size());
        for (size_t i = 0; i < all.size(); i++) in.push_back({1 + u(g), 2 * u(g) - 1});
        Posts many(all, team);
        const double t0 = now();
        many.add(in, out);
        const double t1 = now();
        double off = 0, size = 0;
        for (size_t i = 0; i < all.size(); i += 5) { for (size_t j = 0; j < all.size(); j++) exact[i] += henries(all[i], all[j]) * in[j]; off += std::norm(out[i] - exact[i]); size += std::norm(exact[i]); }
        say("the vias of a large board", all.size(), std::sqrt(off / size), 1e-3, t1 - t0, "");
    }
    {   // one square, two, five; and far apart
        double worst = 0; int many = 0;
        for (int n : {1, 2, 5, 30}) for (int far : {3, 1000, 200000}) {
            std::vector<Square> all;
            for (int i = 0; i < n; i++) { const int l = int(g() % 5); const Square s{int(g() % (far << l)) - (far << l) / 2, int(g() % (far << l)), l, int(g() % 2)}; bool free = true;
                for (const Square& t : all) { const double a = 1. / (1 << s.level), b = 1. / (1 << t.level); free &= s.sheet != t.sheet || s.x * a >= (t.x + 1) * b || t.x * b >= (s.x + 1) * a || s.y * a >= (t.y + 1) * b || t.y * b >= (s.y + 1) * a; }
                if (free) all.push_back(s); }
            const auto in = values(all, g);
            std::vector<double> out(in.size());
            Coupling(all, 1, {0, 1.5}, team).add(in.data(), out.data());
            worst = std::max(worst, against_pairs(all, 1, {0, 1.5}, in, out, 1)); many++;
        }
        say("few squares, near and far", many, worst, 1e-3, 0, "");
    }
    {   // a large board: against itself with more points
        const auto all = tiles(80, 4, g, [](int x, int y, int n, std::mt19937&) { return int(std::max(0., 3 - std::hypot(x - n / 3., y - n / 2.) / (n / 20.))); });
        const std::vector<double> heights(z.begin(), z.begin() + 4), in = values(all, g);
        std::vector<double> out(in.size()), finer(in.size());
        const double t0 = now();
        Coupling c(all, 0.25, heights, team);
        const double t1 = now();
        double best = 1e30;
        for (int k = 0; k < 5; k++) { std::fill(out.begin(), out.end(), 0.); const double t = now(); c.add(in.data(), out.data()); best = std::min(best, now() - t); }
        Coupling(all, 0.25, heights, team, {}, {}, 6).add(in.data(), finer.data());
        double worst = 0;
        for (int v = 0; v < 4; v++) { double off = 0, size = 0; for (size_t i = 0; i < all.size(); i++) { off += std::pow(out[i * 4 + v] - finer[i * 4 + v], 2); size += finer[i * 4 + v] * finer[i * 4 + v]; } worst = std::max(worst, std::sqrt(off / size)); }
        say("a large board, all at once", all.size(), worst, 1e-3, best, "made in " + std::to_string(int(t1 - t0)) + " ms");
    }
}
