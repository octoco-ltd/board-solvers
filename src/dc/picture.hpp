// picture.hpp: where in the copper the volts are and where the current flows, as points on a grid, and a page that shows them.
//
// Every net is solved once more on the cells that gave its answer. A point of the picture is what the middle of that spot has, in the copper that the
// board has there: the numbers are those of the answer, only rounded to 1 in 65,535 of the most.
#pragma once
#include "copper.hpp"
#include "../parts/facts.hpp"
#include "../parts/things.hpp"
#include <numeric>

struct Drawn { int net; std::vector<Terminal> pins; std::vector<std::vector<double>> amps; };  // of each state

class Picture {
public:
    // `points`: no more than about so many of them, over all layers
    Picture(const Board& b, const std::vector<Drawn>& nets, const std::vector<double>& warm, double cell, double certain, int threads, double points = 1.5e6) : board(b), states(warm.size()) {
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        double copper = 0;
        for (const Copper& c : b.copper) if (std::any_of(nets.begin(), nets.end(), [&](const Drawn& n) { return n.net == c.net; })) {
            Vec from = c.shape.at[0], to = from;
            for (Vec v : c.shape.at) { from = {std::min(from.x, v.x), std::min(from.y, v.y)}; to = {std::max(to.x, v.x), std::max(to.y, v.y)}; }
            low = {std::min(low.x, from.x - c.shape.r), std::min(low.y, from.y - c.shape.r)}; high = {std::max(high.x, to.x + c.shape.r), std::max(high.y, to.y + c.shape.r)};
            copper += (to.x - from.x + 2 * c.shape.r) * (to.y - from.y + 2 * c.shape.r);
        }
        if (low.x > high.x) throw std::runtime_error("there is no copper to draw");
        const Vec all = high - low;
        step = std::clamp(std::sqrt(std::min(copper, all.x * all.y * double(b.layers.size())) * double(states) / points), 0.05, 1.0);
        origin = low;
        wide = int(std::ceil(all.x / step)); tall = int(std::ceil(all.y / step));
        for (size_t l = 0; l < b.layers.size(); l++) layers.push_back({std::vector<int>(size_t(wide) * tall, -1), std::vector<std::vector<float>>(2 * states, std::vector<float>(size_t(wide) * tall, 0.f))});
        for (const Drawn& n : nets) draw(n, warm, cell, certain, threads);
    }

    // The points of a net by layer, row by row: [row, first column, how many, net] of each piece of a row, and then of all of those in that order the volts
    // and the A/mm2 in each state. As base64 of 16-bit numbers, low byte first. Volts: least + (most - least) * x / 65535. A/mm2: most * (x / 65535)^2.
    std::string json(const std::vector<std::string>& names) const {
        std::string out = "{\"step\":" + printed("%.6g", step) + ",\"left\":" + printed("%.6g", origin.x) + ",\"top\":" + printed("%.6g", origin.y) + ",\"wide\":" + std::to_string(wide) + ",\"tall\":" + std::to_string(tall) + ",\"nets\":[";
        for (size_t n = 0; n < names.size(); n++) out += (n ? "," : "") + in_quotes(names[n]);
        out += "],\"layers\":[";
        for (size_t l = 0; l < layers.size(); l++) {
            const Layer& a = layers[l];
            std::vector<uint16_t> runs;
            std::vector<std::vector<uint16_t>> values(2 * states);
            std::vector<double> least(states, 0), most(states, 0), dense(states, 0);
            for (size_t i = 0; i < a.net.size(); i++) if (a.net[i] >= 0) for (size_t s = 0; s < states; s++) {
                least[s] = std::min(least[s], double(a.of[2 * s][i])); most[s] = std::max(most[s], double(a.of[2 * s][i])); dense[s] = std::max(dense[s], double(a.of[2 * s + 1][i]));
            }
            for (int y = 0; y < tall; y++) for (int x = 0; x < wide;) {
                const size_t row = size_t(y) * wide;
                const int net = a.net[row + x];
                int end = x + 1;
                while (end < wide && a.net[row + end] == net) end++;
                if (net >= 0) {
                    for (int v : {y, x, end - x, net}) runs.push_back(uint16_t(v));
                    for (int i = x; i < end; i++) for (size_t s = 0; s < states; s++) {
                        values[2 * s].push_back(most[s] > least[s] ? uint16_t(std::lround((a.of[2 * s][row + i] - least[s]) / (most[s] - least[s]) * 65535)) : 0);
                        values[2 * s + 1].push_back(dense[s] > 0 ? uint16_t(std::lround(std::sqrt(a.of[2 * s + 1][row + i] / dense[s]) * 65535)) : 0);
                    }
                }
                x = end;
            }
            out += std::string(l ? "," : "") + "{\"name\":" + in_quotes(board.layers[l]) + ",\"runs\":\"" + base64(runs) + "\",\"states\":[";
            for (size_t s = 0; s < states; s++) out += std::string(s ? "," : "") + "{\"least\":" + printed("%.9g", least[s]) + ",\"most\":" + printed("%.9g", most[s]) + ",\"dense\":" + printed("%.9g", dense[s]) +
                ",\"volts\":\"" + base64(values[2 * s]) + "\",\"amps\":\"" + base64(values[2 * s + 1]) + "\"}";
            out += "]}";
        }
        return out + "]}";
    }

private:
    struct Layer { std::vector<int> net; std::vector<std::vector<float>> of; };  // of each point: which net (-1: none), and in each state its volts and A/mm2
    const Board& board;
    const size_t states;
    Vec origin;
    double step = 0.1;
    int wide = 0, tall = 0, drawn = 0;
    std::vector<Layer> layers;

    void draw(const Drawn& n, const std::vector<double>& warm, double cell, double certain, int threads) {
        const int which = drawn++;
        Cut cut;
        answer(board, n.net, n.pins, n.amps, cell, certain, threads, true, &cut);
        Sparse solver(threads);
        Conductor c(board, n.net, cut.copper, cut.cell, n.pins, cut.level, &solver.helpers(), {}, true);
        c.solve(n.pins, n.amps, solver);
        const Places places(board, n.net);
        // Volts are against the first pin on that piece of the copper, as in the answer. Copper that no pin is joined to has none.
        std::vector<int> group(size_t(c.corners));
        std::iota(group.begin(), group.end(), 0);
        const auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
        for (const Conductor::Element& e : c.elements) for (int i : e.corner) group[root(i)] = root(e.corner[0]);
        for (int i = 0; i < c.corners; i++) if (c.between[i].a >= 0) group[root(i)] = root(c.between[i].a);
        for (const Conductor::Rim& r : c.rims) for (const auto& [i, w] : r.around.share) group[root(i)] = root(r.hub);
        for (const Conductor::Joint& j : c.joints) group[root(c.rims[j.a].hub)] = root(c.rims[j.b].hub);
        std::map<int, std::vector<double>> zeros;
        for (size_t t = 0; t < n.pins.size(); t++) if (auto& z = zeros[root(c.corner_of(t))]; z.empty()) for (size_t s = 0; s < states; s++) z.push_back(c.level_of(t, s));
        // A point right on the border of two cells, or on the edge of a track, would belong to none of them or to both, as it is rounded: so all lie a nanometre aside
        const Vec aside{1.3e-6, 1.7e-6};
        const auto each = [&](Vec low, Vec high, auto&& put) {
            const auto at = [&](double from, int i, double by) { return from + (i + 0.5) * step + by; };
            const auto first = [&](double low, double from, double by) { int i = std::max(0, int((low - from) / step - 0.5) - 1); while (at(from, i, by) < low) i++; return i; };
            for (int y = first(low.y, origin.y, aside.y); y < tall && at(origin.y, y, aside.y) < high.y; y++)
                for (int x = first(low.x, origin.x, aside.x); x < wide && at(origin.x, x, aside.x) < high.x; x++) put(size_t(y) * wide + x, Vec{at(origin.x, x, aside.x), at(origin.y, y, aside.y)});
        };
        for (const Conductor::Element& e : c.elements) {
            const Conductor::Piece& p = c.pieces[e.piece];
            const double size = c.h / (1 << p.level), side = e.size * size;
            const Vec low{c.origin.x + p.x * size, c.origin.y + p.y * size};
            const bool full = e.size > 1 || p.m.a > 1 - 1e-9;
            const auto known = zeros.find(root(e.corner[0]));
            if (known == zeros.end()) continue;
            const std::vector<double>& zero = known->second;
            each(low, low + Vec{side, side}, [&](size_t i, Vec at) {
                if (!full && (!places.copper(p.layer, at) || c.piece_at(p, at) != e.piece)) return;  // a cell can hold copper on both sides of a slit
                const double x = (at.x - low.x) / side, y = (at.y - low.y) / side;
                Layer& to = layers[p.layer];
                to.net[i] = which;
                const int* k = e.corner;
                for (size_t s = 0; s < states; s++) {
                    const double *u = c.volts[s].data(), a = u[k[0]], b = u[k[1]], d = u[k[2]], f = u[k[3]];
                    const Vec slope{((b - a) * (1 - y) + (f - d) * y) / side, ((d - a) * (1 - x) + (f - b) * x) / side};
                    to.of[2 * s][i] = float((a * (1 - x) * (1 - y) + b * x * (1 - y) + d * (1 - x) * y + f * x * y - zero[s]) * warm[s]);
                    to.of[2 * s + 1][i] = float(c.material.copper * length(slope));
                }
            });
        }
        const size_t straight = c.joints.size() - cut.copper.straight.size();
        for (size_t j = straight; j < c.joints.size(); j++) {  // the stretches that a formula gives
            const Stretch& q = cut.copper.straight[j - straight];
            const double whole = length(q.b - q.a);
            const Vec d = (q.b - q.a) * (1 / whole);
            const auto known = zeros.find(root(c.rims[c.joints[j].a].hub));
            if (known == zeros.end()) continue;
            const std::vector<double>& zero = known->second;
            each({std::min(q.a.x, q.b.x) - q.r, std::min(q.a.y, q.b.y) - q.r}, {std::max(q.a.x, q.b.x) + q.r, std::max(q.a.y, q.b.y) + q.r}, [&](size_t i, Vec at) {
                const Vec from = at - q.a;
                const double x = from.x * d.x + from.y * d.y;
                if (x < 0 || x > whole || std::abs(from.y * d.x - from.x * d.y) > q.r) return;
                Layer& to = layers[q.layer];
                to.net[i] = which;
                for (size_t s = 0; s < states; s++) {
                    const double a = c.volts[s][c.rims[c.joints[j].a].hub], b = c.volts[s][c.rims[c.joints[j].b].hub];
                    to.of[2 * s][i] = float((a + (b - a) * x / whole - zero[s]) * warm[s]);
                    to.of[2 * s + 1][i] = float(c.material.copper * std::abs(b - a) / whole);
                }
            });
        }
        for (int i : cut.copper.vias) for (int l = board.vias[i].from; l <= board.vias[i].to; l++) drill(l, {{board.vias[i].at}, board.vias[i].r});
        for (int l = 0; l < int(layers.size()); l++) {
            for (int i : cut.copper.pads) if (board.pads[i].plated) drill(l, board.pads[i].hole);
            for (const Shape* q : cut.copper.bare_holes) drill(l, *q);
        }
    }
    void drill(int layer, const Shape& q) {  // a drilled hole or a slot has no copper
        const Vec a = q.at[0], d = q.at.back() - a;
        const double whole = d.x * d.x + d.y * d.y;
        for (int y = std::max(0, int((std::min(a.y, a.y + d.y) - q.r - origin.y) / step)); y < tall && origin.y + y * step < std::max(a.y, a.y + d.y) + q.r; y++)
            for (int x = std::max(0, int((std::min(a.x, a.x + d.x) - q.r - origin.x) / step)); x < wide && origin.x + x * step < std::max(a.x, a.x + d.x) + q.r; x++) {
                const Vec v = origin + Vec{x + 0.5, y + 0.5} * step - a;
                if (length(v - d * (whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0.0)) < q.r) layers[layer].net[size_t(y) * wide + x] = -1;
            }
    }
    static std::string base64(const std::vector<uint16_t>& v) {
        static const char* of = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string bytes, out;
        for (uint16_t x : v) { bytes += char(x & 255); bytes += char(x >> 8); }
        for (size_t i = 0; i < bytes.size(); i += 3) {
            uint32_t x = uint32_t(uint8_t(bytes[i])) << 16;
            if (i + 1 < bytes.size()) x |= uint32_t(uint8_t(bytes[i + 1])) << 8;
            if (i + 2 < bytes.size()) x |= uint8_t(bytes[i + 2]);
            out += of[x >> 18]; out += of[(x >> 12) & 63]; out += i + 1 < bytes.size() ? of[(x >> 6) & 63] : '='; out += i + 2 < bytes.size() ? of[x & 63] : '=';
        }
        return out;
    }
};
