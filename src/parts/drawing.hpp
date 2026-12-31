// drawing.hpp: a picture of what the copper of a board has: values at points on a grid, on every layer, and those as JSON for the page round them (page.hpp). Knows no physics.
//
// A point of the picture is what the middle of that spot has. In each state it has a value that starts at 0, and where asked for another one before it with a least and a most of its own.
// Who builds on it says what those are, and which net each point belongs to.
#pragma once
#include "cells.hpp"
#include "facts.hpp"
#include <algorithm>
#include <cstdint>

class Drawing {
public:
    struct Layer { std::vector<int> net; std::vector<std::vector<float>> of; };  // of each point: which net (-1: none), and the values of each state after each other
    std::vector<Layer> layers;
    Vec origin;
    double step = 0.1;
    int wide = 0, tall = 0;

    // `nets`: whose copper there is to draw. `volts`: two values in each state, the volts and then what flows; else only what flows. `points`: no more than about so many of them, over all layers and states
    Drawing(const Board& b, const std::vector<int>& nets, size_t many, bool volts, double points) : board(b), states(many), values(volts ? 2 : 1) {
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        double copper = 0;
        for (const Copper& c : b.copper) if (std::find(nets.begin(), nets.end(), c.net) != nets.end()) {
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
        for (size_t l = 0; l < b.layers.size(); l++) layers.push_back({std::vector<int>(size_t(wide) * tall, -1), std::vector<std::vector<float>>(values * states, std::vector<float>(size_t(wide) * tall, 0.f))});
    }

    // `put(number of the point, where it is)` for every point from `low` to `high`. A point right on the border of two cells, or on the edge of a track, would belong to none of them or to both, as it is
    // rounded: so all lie a nanometre aside
    template <class Put> void each(Vec low, Vec high, Put&& put) const {
        const Vec aside{1.3e-6, 1.7e-6};
        const auto at = [&](double from, int i, double by) { return from + (i + 0.5) * step + by; };
        const auto first = [&](double low, double from, double by) { int i = std::max(0, int((low - from) / step - 0.5) - 1); while (at(from, i, by) < low) i++; return i; };
        for (int y = first(low.y, origin.y, aside.y); y < tall && at(origin.y, y, aside.y) < high.y; y++)
            for (int x = first(low.x, origin.x, aside.x); x < wide && at(origin.x, x, aside.x) < high.x; x++) put(size_t(y) * wide + x, Vec{at(origin.x, x, aside.x), at(origin.y, y, aside.y)});
    }

    // A drilled hole or a slot has no copper: those of the vias, plated pads and bare holes of a net. After its points are drawn
    void drill_holes(const NetCopper& c) {
        for (int i : c.vias) for (int l = board.vias[i].from; l <= board.vias[i].to; l++) drill(l, {{board.vias[i].at}, board.vias[i].r});
        for (int l = 0; l < int(layers.size()); l++) {
            for (int i : c.pads) if (board.pads[i].plated) drill(l, board.pads[i].hole);
            for (const Shape* q : c.bare_holes) drill(l, *q);
        }
    }

    // The points of a net by layer, row by row: [row, first column, how many, net] of each piece of a row, and then of all of those in that order the values in each state. As base64 of 16-bit
    // numbers, low byte first. Volts: least + (most - least) * x / 65535. What flows: dense * (x / 65535)^2. `names`: of the nets, by their number here. `more`: further members, each with its comma
    std::string json(const std::vector<std::string>& names, const std::string& more = "") const {
        std::string out = "{\"step\":" + printed("%.6g", step) + ",\"left\":" + printed("%.6g", origin.x) + ",\"top\":" + printed("%.6g", origin.y) + ",\"wide\":" + std::to_string(wide) + ",\"tall\":" + std::to_string(tall) + ",\"nets\":[";
        for (size_t n = 0; n < names.size(); n++) out += (n ? "," : "") + in_quotes(names[n]);
        out += "]" + more + ",\"layers\":[";
        const bool volts = values == 2;
        for (size_t l = 0; l < layers.size(); l++) {
            const Layer& a = layers[l];
            std::vector<uint16_t> runs;
            std::vector<std::vector<uint16_t>> packed(values * states);
            std::vector<double> least(states, 0), most(states, 0), dense(states, 0);
            for (size_t i = 0; i < a.net.size(); i++) if (a.net[i] >= 0) for (size_t s = 0; s < states; s++) {
                if (volts) { least[s] = std::min(least[s], double(a.of[2 * s][i])); most[s] = std::max(most[s], double(a.of[2 * s][i])); }
                dense[s] = std::max(dense[s], double(a.of[values * s + values - 1][i]));
            }
            for (int y = 0; y < tall; y++) for (int x = 0; x < wide;) {
                const size_t row = size_t(y) * wide;
                const int net = a.net[row + x];
                int end = x + 1;
                while (end < wide && a.net[row + end] == net) end++;
                if (net >= 0) {
                    for (int v : {y, x, end - x, net}) runs.push_back(uint16_t(v));
                    for (int i = x; i < end; i++) for (size_t s = 0; s < states; s++) {
                        if (volts) packed[2 * s].push_back(most[s] > least[s] ? uint16_t(std::lround((a.of[2 * s][row + i] - least[s]) / (most[s] - least[s]) * 65535)) : 0);
                        packed[values * s + values - 1].push_back(dense[s] > 0 ? uint16_t(std::lround(std::sqrt(a.of[values * s + values - 1][row + i] / dense[s]) * 65535)) : 0);
                    }
                }
                x = end;
            }
            out += std::string(l ? "," : "") + "{\"name\":" + in_quotes(board.layers[l]) + ",\"runs\":\"" + base64(runs) + "\",\"states\":[";
            for (size_t s = 0; s < states; s++) {
                out += std::string(s ? "," : "") + "{";
                if (volts) out += "\"least\":" + printed("%.9g", least[s]) + ",\"most\":" + printed("%.9g", most[s]) + ",";
                out += "\"dense\":" + printed("%.9g", dense[s]);
                if (volts) out += ",\"volts\":\"" + base64(packed[2 * s]) + "\"";
                out += ",\"amps\":\"" + base64(packed[values * s + values - 1]) + "\"}";
            }
            out += "]}";
        }
        return out + "]}";
    }

protected:
    const Board& board;
    const size_t states, values;  // values: in each state

private:
    void drill(int layer, const Shape& q) {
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
