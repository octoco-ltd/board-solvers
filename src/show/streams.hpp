// streams.hpp: the lines that the current follows on one layer, each as long as the copper lets it be. They keep their distance, less where more flows. The page does the same (streams in src/parts/stage.hpp).
#pragma once
#include "scene.hpp"
#include <numbers>

// From a to b in mm. time: how many lights further on it is. line: a number of its own, 0 to 1. ahead: as an angle
struct Piece { Vec a, b; double time_a, time_b, line, ahead; };

class Streams {
public:
    // high: what the scale ends at. rows: how many lines beside each other fit on the whole board
    Streams(const Scene& scene, const Scene::Layer& layer, double top, int only, double rows) : s(scene), l(layer), high(top), least(top * 0.0015), net(only), W(s.grid.wide), H(s.grid.tall), along(std::max(W, H)), close(along / rows) {
        const size_t n = size_t(W) * size_t(H);
        taken.assign(n, 0); edge.assign(n, 0);
        been.assign(size_t((W + kTrack - 1) / kTrack) * size_t((H + kTrack - 1) / kTrack), {0, 0});
        const auto near = [&](size_t p, int dx, int dy, double c) {
            const int x = int(p % size_t(W)) + dx, y = int(p / size_t(W)) + dy;
            if (x < 0 || y < 0 || x >= W || y >= H) return c / 2;
            const size_t t = size_t(y) * size_t(W) + size_t(x);
            return l.value[t] < 0 || l.net[t] != l.net[p] ? c / 2 : edge[t] + c;
        };
        for (size_t i = 0; i < l.cells.size(); i++) { const size_t p = l.cells[i]; edge[p] = float(std::min({near(p, -1, 0, 1), near(p, 0, -1, 1), near(p, -1, -1, 1.414), near(p, 1, -1, 1.414)})); }
        for (size_t i = l.cells.size(); i-- > 0;) { const size_t p = l.cells[i]; edge[p] = std::min(edge[p], float(std::min({near(p, 1, 0, 1), near(p, 0, 1, 1), near(p, 1, 1, 1.414), near(p, -1, 1, 1.414)}))); }
    }
    std::vector<Piece> all() {
        std::vector<Piece> out;
        const size_t n = l.cells.size();
        if (!n || !(high > 0)) return out;
        size_t prime = 7919;
        while (n % prime == 0) prime += 2;
        int many = 0;
        for (size_t i = 0, c = 0; i < n; i++, c = (c + prime * 131) % n) {  // places to start from, in an order that is the same each time but looks like none
            size_t p = l.cells[c];
            if (taken[p] || flows(p) < 2 * least || (net >= 0 && l.net[p] != net)) continue;
            const double want = std::min(12., distance(flows(p)) / 2);
            for (int k = 0; k < 24 && edge[p] < want; k++) {  // to the middle of a thin track
                size_t best = p;
                for (const auto& [dx, dy] : std::array<std::pair<int, int>, 8>{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}}) {
                    const int x = int(p % size_t(W)) + dx, y = int(p / size_t(W)) + dy;
                    if (x < 0 || y < 0 || x >= W || y >= H) continue;
                    if (const size_t t = size_t(y) * size_t(W) + size_t(x); l.value[t] >= 0 && l.net[t] == l.net[p] && edge[t] > edge[best]) best = t;
                }
                if (best == p) break;
                p = best;
            }
            if (taken[p]) continue;
            const Vec start{double(p % size_t(W)) + 0.5, double(p / size_t(W)) + 0.5};
            const Here h = here(start, {0, 0});
            if (h.much < 2 * least) continue;
            id++;
            met(start, 0);
            const std::vector<Stop> on = from(start, 1, h.way), back = from(start, -1, h.way);
            std::vector<Stop> line;
            for (size_t k = back.size(); k-- > 1;) { line.push_back(back[k]); line.back().time *= -1; if (s.alternating()) line.back().ahead += std::numbers::pi; }
            line.insert(line.end(), on.begin(), on.end());
            if (line.size() < 2) { taken[p] = 2; continue; }
            for (const Stop& q : line) keep(q);
            if (line.back().time - line.front().time < 3) continue;
            const double own = std::fmod(many++ * 0.61803398875, 1.), light = along * 0.17;  // steps between two lights where it is fastest
            const auto mm = [&](Vec v) { return Vec{s.grid.left, s.grid.top} + v * s.grid.step; };
            for (size_t k = 1; k < line.size(); k++) out.push_back({mm(line[k - 1].at), mm(line[k].at), line[k - 1].time / light, line[k].time / light, own, (line[k - 1].ahead + line[k].ahead) / 2});
        }
        return out;
    }

private:
    struct Stop { Vec at; double time, much, ahead; };
    struct Here { Vec way; double much = 0, ahead = 0; };
    static constexpr int kTrack = 3;
    const Scene& s;
    const Scene::Layer& l;
    const double high, least;
    const int net, W, H;
    const double along, close;  // steps along the board, and between two lines
    std::vector<uint8_t> taken;  // 2: no line comes here any more. 1: none starts here
    std::vector<float> edge;     // steps to the edge of the copper
    std::vector<std::pair<int, int>> been;  // by which line, and at which of its steps
    int id = 0;

    double flows(size_t p) const { return l.J(size_t(l.value[p])); }
    double pull(double j) const { return 0.16 + 0.84 * std::sqrt(std::min(1., j / high)); }  // how fast, against the fastest
    double distance(double j) const { return close * std::clamp(0.55 / std::sqrt(std::min(1., j / high)), 0.8, 2.6); }
    // Which way it flows between four points, and how much. `like`: where it came from: what swings has no way of its own, only a line
    Here here(Vec at, Vec like) const {
        const int i = int(std::floor(at.x - 0.5)), j = int(std::floor(at.y - 0.5));
        const double f = at.x - 0.5 - i, g = at.y - 0.5 - j;
        double u = 0, v = 0, sum = 0, all = 0, ahead = 0;
        for (int k = 0; k < 4; k++) {
            const int a = i + (k & 1), b = j + (k >> 1);
            if (a < 0 || b < 0 || a >= W || b >= H) continue;
            const size_t p = size_t(b) * size_t(W) + size_t(a);
            if (l.value[p] < 0 || (net >= 0 && l.net[p] != net)) continue;
            const size_t n = size_t(l.value[p]);
            const double w = (k & 1 ? f : 1 - f) * (k >> 1 ? g : 1 - g), m = l.J(n), turn = l.way[n] / 128. * std::numbers::pi;
            double c = std::cos(turn), d = std::sin(turn), q = s.alternating() ? (l.ahead[n] - 128) / 256. * std::numbers::pi : 0;
            if (s.alternating()) { if (like.x == 0 && like.y == 0) like = {c, d}; if (c * like.x + d * like.y < 0) { c = -c; d = -d; q += std::numbers::pi; } }
            u += c * w * m; v += d * w * m; ahead += q * w * m; sum += w * m; all += w;
        }
        const double r = std::hypot(u, v);
        if (!(sum > 0) || !(r > sum * 0.2)) return {};
        return {{u / r, v / r}, sum / all, ahead / sum};
    }
    // Where the line itself has been: one that turns in a ring, or winds inward, ends when it meets its own track
    bool met(Vec v, int n) {
        auto& [line, step] = been[size_t(v.y / kTrack) * size_t((W + kTrack - 1) / kTrack) + size_t(v.x / kTrack)];
        if (line == id) return std::abs(step - n) > 14;
        line = id; step = n;
        return false;
    }
    std::vector<Stop> from(Vec v, int way, Vec start) {
        std::vector<Stop> out;
        const bool swings = s.alternating();
        Vec last = start * way, told = last;
        double time = 0;
        int since = 0;
        Here h;
        for (int n = 0; n < 6 * int(along); n++) {
            h = here(v, swings ? last : Vec{0, 0});
            if (h.much < least) break;
            const double half = swings ? 1 : way;
            const Here mid = here(v + h.way * (0.5 * half), swings ? h.way : Vec{0, 0});
            if (mid.much < least) break;
            Vec go = mid.way * half;
            const int x = int(v.x), y = int(v.y);
            const size_t k = size_t(y) * size_t(W) + size_t(x);
            if (edge[k] < 2.1f) {  // what is rounded off must not lead it out of a thin track
                const auto e = [&](int a, int b) { return a < 0 || b < 0 || a >= W || b >= H ? 0. : double(edge[size_t(b) * size_t(W) + size_t(a)]); };
                go = go + Vec{e(x + 1, y) - e(x - 1, y), e(x, y + 1) - e(x, y - 1)} * 0.12;
            }
            if (n && last.x * go.x + last.y * go.y < -0.2) break;
            const double size = length(go);
            if (since >= 4 || n == 0 || go.x * told.x + go.y * told.y < 0.995 * size) { out.push_back({v, time, mid.much, mid.ahead}); since = 0; told = go * (1 / size); }
            v = v + go; last = go; since++; time += 1 / pull(mid.much);
            if (v.x < 0 || v.y < 0 || v.x >= W || v.y >= H) break;
            const size_t p = size_t(v.y) * size_t(W) + size_t(v.x);
            if (l.value[p] < 0 || taken[p] > 1 || met(v, (n + 1) * way)) break;
        }
        if (since && !out.empty()) out.push_back({v - last, time - 1, out.back().much, out.back().ahead});
        return out;
    }
    void keep(const Stop& q) {
        const int x = int(q.at.x), y = int(q.at.y);
        const float e = edge[size_t(y) * size_t(W) + size_t(x)];
        const double room = std::min(distance(q.much), 1.6 * (e > 0 ? double(e) : 1.) + 1);
        const int R = int(std::ceil(room));
        for (int b = std::max(0, y - R); b <= std::min(H - 1, y + R); b++) for (int a = std::max(0, x - R); a <= std::min(W - 1, x + R); a++) {
            const double d = double(a - x) * (a - x) + double(b - y) * (b - y);
            if (d > room * room) continue;
            uint8_t& t = taken[size_t(b) * size_t(W) + size_t(a)];
            t = std::max(t, uint8_t(d < room * room / 4 ? 2 : 1));
        }
    }
};
