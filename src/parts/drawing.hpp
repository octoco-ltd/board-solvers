// drawing.hpp: a picture of what the copper of a board has: values at points on a grid, on every layer, and those as JSON for the page round them (page.hpp). Knows no physics.
//
// A point of the picture is what the middle of that spot has. In each state it has a value that starts at 0, and where asked for another one before it with a least and a most of its own.
// It also has the way in which that value points, and where it swings how far ahead it runs. Who builds on it says what those are, and which net each point belongs to.
// Two more things carry something from one place to another: a shaft goes from layer to layer, and a hop leads from pin to pin through a part.
#pragma once
#include "cells.hpp"
#include "facts.hpp"
#include "packed.hpp"
#include "threads.hpp"
#include <algorithm>
#include <complex>
#include <cstdint>
#include <numbers>

// What passes, in each state: above 0 from the upper layer to the lower one. ahead: degrees, from -90 to 90; empty where nothing swings
struct Shaft { Vec at; double r; int from, to, net; bool leg; std::vector<double> amps, ahead; };
// The same through a part: above 0 from its first pin to its second one
struct Hop { std::string from, to; Vec a, b; int on, below; std::vector<double> amps, ahead; };  // on, below: the layers of the two pins

class Drawing {
public:
    struct Layer { std::vector<int> net; std::vector<std::vector<float>> of; std::vector<std::vector<uint8_t>> way, ahead; };  // of each point: which net (-1: none), and the values of each state after each other
    std::vector<Layer> layers;
    std::vector<Shaft> shafts;
    std::vector<Hop> hops;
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
        step = std::max(step, std::max(all.x, all.y) / 4000);  // what every graphics chip takes as one picture
        origin = low;
        wide = int(std::ceil(all.x / step)); tall = int(std::ceil(all.y / step));
        for (size_t l = 0; l < b.layers.size(); l++) layers.push_back({std::vector<int>(size_t(wide) * tall, -1), std::vector<std::vector<float>>(values * states, std::vector<float>(size_t(wide) * tall, 0.f)),
            std::vector<std::vector<uint8_t>>(states, std::vector<uint8_t>(size_t(wide) * tall, 0)), std::vector<std::vector<uint8_t>>(volts ? 0 : states, std::vector<uint8_t>(size_t(wide) * tall, 128))});
    }

    // A whole turn is 256: 0 along x, 64 along y, which goes down
    static uint8_t turn(double x, double y) { return uint8_t(std::lround(std::atan2(y, x) / (2 * std::numbers::pi) * 256) & 255); }
    // What swings goes to and fro along an ellipse, and that is nearly always a narrow one. This is its long way, as x and y at the moment when that is longest, and by how much (degrees, -90 to 90) that moment
    // comes before the one in which what drives it all is at its most
    struct Swing { double x, y, ahead; };
    static Swing swing(std::complex<double> x, std::complex<double> y) {
        const double half = std::arg(x * x + y * y) / 2;
        const std::complex<double> back = std::polar(1., -half);
        return {(x * back).real(), (y * back).real(), half * 180 / std::numbers::pi};
    }
    static uint8_t ahead(double degrees) { return uint8_t(std::clamp(std::lround(degrees / 180 * 256) + 128, 0L, 255L)); }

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

    // All numbers packed (packed.hpp). Of each layer "runs": the points that have a value, in pieces of a row: all rows after each other, then all first columns, how many, and which net.
    // And in the order of those pieces the values in each state. Volts: least + (most - least) * x / 65535. What flows: dense * (x / 65535)^2.
    // "way": where it flows to, 256 being a whole turn. "ahead": (x - 128) / 256 * 180 degrees. `names`: of the nets, by their number here. `more`: further members, each with its comma
    std::string json(const std::vector<std::string>& names, const Team& team, const std::string& more = "") const {
        const auto number = [](double v) { return printed("%.6g", v); };
        std::string out = "{\"step\":" + number(step) + ",\"left\":" + number(origin.x) + ",\"top\":" + number(origin.y) + ",\"wide\":" + std::to_string(wide) + ",\"tall\":" + std::to_string(tall) + ",\"nets\":[";
        for (size_t n = 0; n < names.size(); n++) out += (n ? "," : "") + in_quotes(names[n]);
        out += "]" + more + ",\"gaps\":[";
        for (size_t l = 0; l < board.gap.size(); l++) out += (l ? "," : "") + number(board.gap[l]);
        const auto list = [&](const char* name, const std::vector<double>& v) { std::string t = std::string(",\"") + name + "\":["; for (size_t i = 0; i < v.size(); i++) t += (i ? "," : "") + (std::isfinite(v[i]) ? number(v[i]) : "0"); return t + "]"; };
        out += "],\"shafts\":[";
        for (size_t i = 0; i < shafts.size(); i++) {
            const Shaft& q = shafts[i];
            out += std::string(i ? "," : "") + "{\"at\":[" + number(q.at.x) + "," + number(q.at.y) + "],\"r\":" + number(q.r) + ",\"from\":" + std::to_string(q.from) + ",\"to\":" + std::to_string(q.to) + ",\"net\":" + std::to_string(q.net) + (q.leg ? ",\"leg\":true" : "")
                + list("amps", q.amps) + (q.ahead.empty() ? "" : list("ahead", q.ahead)) + "}";
        }
        out += "],\"hops\":[";
        for (size_t i = 0; i < hops.size(); i++) {
            const Hop& q = hops[i];
            out += std::string(i ? "," : "") + "{\"from\":" + in_quotes(q.from) + ",\"to\":" + in_quotes(q.to) + list("a", {q.a.x, q.a.y, double(q.on)}) + list("b", {q.b.x, q.b.y, double(q.below)}) + list("amps", q.amps) + (q.ahead.empty() ? "" : list("ahead", q.ahead)) + "}";
        }
        std::vector<std::string> each_layer(layers.size());
        team.run(int(layers.size()), [&](int l) { each_layer[size_t(l)] = of_layer(l, team); });
        out += "],\"layers\":[";
        for (size_t l = 0; l < layers.size(); l++) out += (l ? "," : "") + each_layer[l];
        return out + "]}";
    }

protected:
    const Board& board;
    const size_t states, values;  // values: in each state

private:
    std::string of_layer(int l, const Team& team) const {
        const Layer& a = layers[size_t(l)];
        struct Run { int row, from, many, net; };
        std::vector<Run> runs;
        size_t count = 0;
        for (int y = 0; y < tall; y++) for (int x = 0; x < wide;) {
            const size_t row = size_t(y) * wide;
            const int net = a.net[row + x];
            int end = x + 1;
            while (end < wide && a.net[row + end] == net) end++;
            if (net >= 0) { runs.push_back({y, x, end - x, net}); count += size_t(end - x); }
            x = end;
        }
        std::vector<uint16_t> told;
        for (int Run::* what : {&Run::row, &Run::from, &Run::many, &Run::net}) for (const Run& r : runs) told.push_back(uint16_t(r.*what));
        const auto in_order = [&]<class V>(V, const auto& of) { std::vector<V> v; v.reserve(count); for (const Run& r : runs) for (size_t i = size_t(r.row) * wide + r.from, end = i + r.many; i < end; i++) v.push_back(of(i)); return v; };
        std::vector<std::string> each(states);
        team.run(int(states), [&](int state) {
            const size_t s = size_t(state);
            const std::vector<float>& flows = a.of[values * s + values - 1];
            double least = 0, most = 0, dense = 0;
            for (const Run& r : runs) for (size_t i = size_t(r.row) * wide + r.from, end = i + r.many; i < end; i++) {
                if (values == 2) { least = std::min(least, double(a.of[2 * s][i])); most = std::max(most, double(a.of[2 * s][i])); }
                dense = std::max(dense, double(flows[i]));
            }
            std::string& q = each[s];
            q = "{";
            if (values == 2) q += "\"least\":" + printed("%.9g", least) + ",\"most\":" + printed("%.9g", most) + ",\"volts\":\"" + packed(in_order(uint16_t(), [&](size_t i) { return most > least ? uint16_t(std::lround((a.of[2 * s][i] - least) / (most - least) * 65535)) : uint16_t(0); })) + "\",";
            q += "\"dense\":" + printed("%.9g", dense) + ",\"amps\":\"" + packed(in_order(uint16_t(), [&](size_t i) { return dense > 0 ? uint16_t(std::lround(std::sqrt(flows[i] / dense) * 65535)) : uint16_t(0); })) + "\"";
            q += ",\"way\":\"" + packed_bytes(in_order(uint8_t(), [&](size_t i) { return a.way[s][i]; })) + "\"";
            if (!a.ahead.empty()) q += ",\"ahead\":\"" + packed_bytes(in_order(uint8_t(), [&](size_t i) { return a.ahead[s][i]; })) + "\"";
            q += "}";
        });
        std::string out = "{\"name\":" + in_quotes(board.layers[size_t(l)]) + ",\"runs\":\"" + packed(told) + "\",\"states\":[";
        for (size_t s = 0; s < states; s++) out += (s ? "," : "") + each[s];
        return out + "]}";
    }
    void drill(int layer, const Shape& q) {
        const Vec a = q.at[0], d = q.at.back() - a;
        const double whole = d.x * d.x + d.y * d.y;
        for (int y = std::max(0, int((std::min(a.y, a.y + d.y) - q.r - origin.y) / step)); y < tall && origin.y + y * step < std::max(a.y, a.y + d.y) + q.r; y++)
            for (int x = std::max(0, int((std::min(a.x, a.x + d.x) - q.r - origin.x) / step)); x < wide && origin.x + x * step < std::max(a.x, a.x + d.x) + q.r; x++) {
                const Vec v = origin + Vec{x + 0.5, y + 0.5} * step - a;
                if (length(v - d * (whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0.0)) < q.r) layers[layer].net[size_t(y) * wide + x] = -1;
            }
    }
};
