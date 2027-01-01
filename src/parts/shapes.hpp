// shapes.hpp: copper from its measures, such as a coil by its turns, width and gap. It becomes the same board as one from a KiCad file, so every solver takes both.
// What the file can hold is what --help shapes says, right below.
#pragma once
#include "board.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <stdexcept>

inline const char* const kShapes = R"help(
stack  0.035 1.5 0.035                      copper, laminate, copper ... from the top down, in mm. Air is laminate too
coil   L1  round   turns 10  outer 43  wide 0.8  gap 0.2  layers 1 2  at 0 0
coil   L2  square  turns 5   outer 30 40  wide 0.5  gap 0.3  layers 3      a second coil, on its own layer; outer 30 40: a rectangle
area   BAT  layer 4  -20 -20  20 -20  20 20  -20 20                        any flat shape by its corners: here a sheet of metal
track  SIG  layer 1  wide 0.2  0 0  10 0  10 5                             a line of tracks from point to point
via    SIG  10 5  drill 0.3  layers 1 2
pad    U1.1 SIG  layer 1  0 0  size 0.6 0.4                                where current can go in or out

A coil L1 has the pins L1.1, at its outer end on the first of its layers, and L1.2 at its other end. On several layers it goes in on the first, through a via, out on the second, and so on, always
round the same way, so that all of them help each other. turns: on each layer. outer: over the copper; of a round coil the mean over all directions, as it gets narrower all along. The inner size follows:
outer - 2 (turns wide + (turns - 1) gap). inner 12: at least so much has to stay free in the middle, or it is refused.
)help";

namespace shapes {

// The middle of the track of one layer, from the outer end to the inner one, round against the clock
inline std::vector<Vec> spiral(bool round, double turns, double across, double high, double wide, double gap) {
    const double pitch = wide + gap, a = (across - wide) / 2, b = (high - wide) / 2, pi = std::acos(-1.0);
    std::vector<Vec> way;
    if (round) {  // its first turn lies as far out as a ring of that size would: it begins half a pitch outside of that and ends as much inside
        const int n = std::max(12, int(std::ceil(turns * 90)));
        for (int i = 0; i <= n; i++) { const double t = turns * i / n, r = a + pitch / 2 - pitch * t; way.push_back({r * std::cos(2 * pi * t), r * std::sin(2 * pi * t)}); }
        return way;
    }
    // Four sides to a turn. The last side of each turn stops one pitch short, where the next one begins
    way.push_back({-a, -b});
    for (int k = 0; k < int(std::ceil(turns - 1e-9)); k++) {
        const double x = a - k * pitch, y = b - k * pitch, left = std::min(1.0, turns - k);
        const Vec corner[5] = {way.back(), {x, -y}, {x, y}, {-x, y}, {-x, -y + pitch}};
        for (int i = 1; i <= 4; i++) {
            const double part = std::clamp(left * 4 - (i - 1), 0.0, 1.0);
            if (part > 0) way.push_back(corner[i - 1] + (corner[i] - corner[i - 1]) * part);
        }
    }
    return way;
}

inline Board read(const std::string& text) {
    Board b;
    b.nets = {""};
    std::map<std::string, int> net;
    const auto net_of = [&](const std::string& name) { const auto [at, is_new] = net.try_emplace(name, int(b.nets.size())); if (is_new) b.nets.push_back(name); return at->second; };
    std::istringstream in(text);
    std::string line;
    for (int number = 1; std::getline(in, line); number++) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::vector<std::string> w;
        for (std::string x; words >> x;) w.push_back(x);
        if (w.empty()) continue;
        const auto wrong = [&](const std::string& why) -> std::runtime_error { return std::runtime_error("line " + std::to_string(number) + ": " + why); };
        const auto value = [&](const std::string& x) { char* end = nullptr; const double v = strtod(x.c_str(), &end); if (end == x.c_str() || *end || !std::isfinite(v)) throw wrong("not a number: " + x); return v; };
        // The words of a line: names, each with the numbers behind it. Numbers before the first name stand under ""
        std::map<std::string, std::vector<double>> of;
        const auto take = [&](size_t from, const std::vector<std::string>& known) {
            std::string name;
            for (size_t i = from; i < w.size(); i++) {
                char* end = nullptr;
                strtod(w[i].c_str(), &end);
                if (end != w[i].c_str() && !*end) of[name].push_back(value(w[i]));
                else { if (std::find(known.begin(), known.end(), w[i]) == known.end() || !of.try_emplace(w[i]).second) throw wrong(w[0] + " doesn't take " + w[i] + ", or not twice"); name = w[i]; }
            }
        };
        const auto one = [&](const std::string& name, double least) { const auto& v = of[name]; if (v.size() != 1 || !(v[0] >= least)) throw wrong(w[0] + " needs " + name + " with one number" + (least > 0 ? " above 0" : "")); return v[0]; };
        const auto layer = [&](double v) { if (v != std::floor(v) || v < 1 || v > double(b.layers.size())) throw wrong("there is no layer " + std::to_string(int(v)) + ": the line with stack has to come first, and layers count from 1 at the top"); return int(v) - 1; };
        if (w[0] == "stack") {
            take(1, {});
            const auto& v = of[""];
            if (!b.layers.empty() || v.size() % 2 == 0 || std::any_of(v.begin(), v.end(), [](double x) { return !(x > 0); })) throw wrong("stack once, with the thickness of copper, laminate, copper ... in mm");
            for (size_t i = 0; i < v.size(); i += 2) { b.layers.push_back(std::to_string(i / 2 + 1)); b.thick.push_back(v[i]); }
            for (size_t i = 1; i < v.size(); i += 2) b.gap.push_back(v[i] + (v[i - 1] + v[i + 1]) / 2);
            b.stackup = true;
        } else if (w[0] == "coil") {
            if (w.size() < 3 || (w[2] != "round" && w[2] != "square")) throw wrong("coil, its name, and round or square");
            take(3, {"turns", "outer", "wide", "gap", "layers", "at", "inner"});
            const bool round = w[2] == "round";
            const double turns = one("turns", 1e-9), wide = one("wide", 1e-9), gap = turns >= 1 ? one("gap", 1e-9) : 0;
            const auto& size = of["outer"];
            if (size.empty() || size.size() > (round ? 1u : 2u) || !(size[0] > 0) || !(size.back() > 0)) throw wrong("coil needs outer with its size over the copper" + std::string(round ? "" : ", or two for a rectangle"));
            if (const double inner = std::min(size[0], size.back()) - 2 * (std::ceil(turns) * wide + (std::ceil(turns) - 1) * gap); !(inner > 0) || (!of["inner"].empty() && inner < of["inner"][0] - 1e-9)) throw wrong("that many turns don't fit into its outer size" + std::string(of["inner"].empty() ? "" : " and leave the middle free"));
            const auto& at = of["at"];
            if (at.size() != 0 && at.size() != 2) throw wrong("at needs two numbers");
            const Vec middle = at.empty() ? Vec{0, 0} : Vec{at[0], at[1]};
            std::vector<int> on;
            for (double v : of["layers"]) on.push_back(layer(v));
            if (on.empty()) on.push_back(layer(1));
            if (!round && on.size() > 1 && turns != std::floor(turns)) throw wrong("a square coil on several layers takes whole turns");
            if (!round && on.size() > 2 && size[0] != size.back()) throw wrong("a rectangle goes on one or two layers");
            for (size_t i = 0; i < on.size(); i++) if (std::count(on.begin(), on.end(), on[i]) > 1) throw wrong("each layer once");
            const int n = net_of(w[1]);
            // The next layer is its mirror image, walked the other way: out instead of in, and still round the same way. A square coil first goes one step further in, so that its via stays clear of
            // the innermost turn of the other layer
            std::vector<Vec> way = spiral(round, turns, size[0], size.back(), wide, gap);
            if (!round && on.size() > 1) way.push_back(way.back() + Vec{wide + gap, 0});
            Vec last{};
            const auto disc = [&](const std::string& name, int l, Vec v) { b.pads.push_back({name, n, false, {l}, {{{v, v}, wide / 2}}, false, {}}); };
            for (size_t k = 0; k < on.size(); k++) {
                std::vector<Vec> here = way;
                if (k % 2) {
                    std::reverse(here.begin(), here.end());
                    const Vec e = way.back();
                    const double l2 = e.x * e.x + e.y * e.y;
                    for (Vec& v : here) {  // round: in the line through the middle and the inner end. Square: in the diagonal. A rectangle: left to right, and the way to there is one side more
                        if (round) { const double t = 2 * (v.x * e.x + v.y * e.y) / l2; v = e * t - v; }
                        else if (size[0] == size.back()) v = {v.y, v.x};
                        else v = {-v.x, v.y};
                    }
                }
                for (Vec& v : here) v = v + middle;
                if (k == 0) disc(w[1] + ".1", on[0], here.front());
                else {
                    b.vias.push_back({n, std::min(on[k - 1], on[k]), std::max(on[k - 1], on[k]), last, std::min(0.15, wide / 4)});
                    if (length(here.front() - last) > 1e-9) b.copper.push_back({n, on[k], {{last, here.front()}, wide / 2}});
                }
                for (size_t i = 0; i + 1 < here.size(); i++) b.copper.push_back({n, on[k], {{here[i], here[i + 1]}, wide / 2}});
                last = here.back();
            }
            disc(w[1] + ".2", on.back(), last);
        } else if (w[0] == "area" || w[0] == "track") {
            if (w.size() < 3) throw wrong(w[0] + " needs the name of its net, its layer and its points");
            // the points come last: after layer 1, or after wide 0.2
            take(2, w[0] == "area" ? std::vector<std::string>{"layer"} : std::vector<std::string>{"layer", "wide"});
            std::string end;
            for (const std::string& x : w) if (x == "layer" || x == "wide") end = x;
            if (end.empty() || of[end].empty()) throw wrong(w[0] + " needs its layer" + (w[0] == "track" ? " and how wide it is" : ""));
            std::vector<double> flat(of[end].begin() + 1, of[end].end());
            of[end].resize(1);
            const int l = layer(one("layer", 1)), n = net_of(w[1]);
            if (flat.size() % 2 || flat.size() < (w[0] == "area" ? 6u : 4u)) throw wrong(w[0] == "area" ? "area needs three corners or more, each with x and y" : "track needs two points or more, each with x and y");
            std::vector<Vec> p;
            for (size_t i = 0; i < flat.size(); i += 2) p.push_back({flat[i], flat[i + 1]});
            if (w[0] == "area") b.copper.push_back({n, l, kicad::polygon(p)});
            else for (size_t i = 0; i + 1 < p.size(); i++) b.copper.push_back({n, l, {{p[i], p[i + 1]}, one("wide", 1e-9) / 2}});
        } else if (w[0] == "via") {
            if (w.size() < 3) throw wrong("via needs the name of its net");
            take(2, {"drill", "layers"});
            const auto& at = of[""]; const auto& on = of["layers"];
            if (at.size() != 2 || on.size() != 2 || on[0] == on[1]) throw wrong("via needs its place, its drill and two layers");
            b.vias.push_back({net_of(w[1]), std::min(layer(on[0]), layer(on[1])), std::max(layer(on[0]), layer(on[1])), {at[0], at[1]}, one("drill", 1e-9) / 2});
        } else if (w[0] == "pad") {
            if (w.size() < 4) throw wrong("pad needs its name and the name of its net");
            take(3, {"layer", "size"});
            const auto& size = of["size"];
            std::vector<double> at = of[""];
            if (at.empty() && of["layer"].size() == 3) { at.assign(of["layer"].begin() + 1, of["layer"].end()); of["layer"].resize(1); }
            if (at.size() != 2 || size.size() != 2 || !(size[0] > 0 && size[1] > 0)) throw wrong("pad needs its place and size with two numbers");
            const Vec m{at[0], at[1]}, h{size[0] / 2, size[1] / 2};
            b.pads.push_back({w[1], net_of(w[2]), false, {layer(one("layer", 1))}, {kicad::polygon({{m.x - h.x, m.y - h.y}, {m.x + h.x, m.y - h.y}, {m.x + h.x, m.y + h.y}, {m.x - h.x, m.y + h.y}})}, false, {}});
        } else throw wrong("a line begins with stack, coil, area, track, via or pad, not " + w[0]);
    }
    if (b.copper.empty() && b.pads.empty()) throw std::runtime_error("no copper in it");
    // Copper of two nets that touches is one net, and then the answer would be about something else than what is asked
    // A via on its way through an area of another net: on a board that has a hole there, with room round the via
    constexpr double kRoom = 0.2;
    for (const Via& v : b.vias) for (Copper& c : b.copper) if (c.net != v.net && c.layer >= v.from && c.layer <= v.to && c.shape.at.size() > 2 && kicad::inside(v.at, c.shape)) {
        const double r = v.r + kRoom;
        double least = 1e30;  // from the via to the rim of the area
        for (size_t i = 0, j = c.shape.at.size() - 1; i < c.shape.at.size(); j = i++) {
            const Vec d = c.shape.at[i] - c.shape.at[j], u = v.at - c.shape.at[j];
            least = std::min(least, length(u - d * std::clamp((u.x * d.x + u.y * d.y) / std::max(1e-12, d.x * d.x + d.y * d.y), 0., 1.)));
        }
        char place[80];
        snprintf(place, sizeof place, " at %.4g %.4g", v.at.x, v.at.y);
        if (least < r + 0.01) throw std::runtime_error("a via of " + b.nets[size_t(v.net)] + place + " goes through " + b.nets[size_t(c.net)] + " on layer " + b.layers[size_t(c.layer)] + ", closer to its rim than the 0.2 mm that a via needs: give that area a hole or another shape");
        // There and back along one line, which takes nothing away, and round the hole the other way than the area
        const Vec first = c.shape.at[0];
        c.shape.at.push_back(first);
        for (int i = 0; i <= 32; i++) { const double t = -std::acos(-1.0) * i / 16; c.shape.at.push_back(v.at + Vec{std::cos(t), std::sin(t)} * r); }
        c.shape.at.push_back(first);
        const std::string says = "vias of " + b.nets[size_t(v.net)] + " go through " + b.nets[size_t(c.net)] + ": that gets a hole round each, 0.2 mm wider on all sides than the via";
        if (std::find(b.remarks.begin(), b.remarks.end(), says) == b.remarks.end()) b.remarks.push_back(says);
    }
    struct Piece { int net, layer; const Shape* shape; Vec low, high; };
    std::vector<Piece> all;
    const auto piece = [&](int net, int layer, const Shape& s) { Piece p{net, layer, &s, {1e30, 1e30}, {-1e30, -1e30}}; for (Vec v : s.at) { p.low = {std::min(p.low.x, v.x - s.r), std::min(p.low.y, v.y - s.r)}; p.high = {std::max(p.high.x, v.x + s.r), std::max(p.high.y, v.y + s.r)}; } all.push_back(p); };
    for (const Copper& c : b.copper) piece(c.net, c.layer, c.shape);
    for (const Pad& p : b.pads) for (int k : p.layers) for (const Shape& s : p.shapes) piece(p.net, k, s);
    std::sort(all.begin(), all.end(), [](const Piece& x, const Piece& y) { return x.low.x < y.low.x; });
    for (size_t i = 0; i < all.size(); i++) for (size_t j = i + 1; j < all.size() && all[j].low.x < all[i].high.x; j++) if (const Piece &p = all[i], &q = all[j]; p.net != q.net && p.layer == q.layer && p.low.y < q.high.y && p.high.y > q.low.y && kicad::overlap(*p.shape, *q.shape)) {
        char place[80];
        snprintf(place, sizeof place, " near %.4g %.4g", std::max(p.low.x, q.low.x), std::max(p.low.y, q.low.y));
        throw std::runtime_error("copper of " + b.nets[size_t(p.net)] + " and of " + b.nets[size_t(q.net)] + " touches on layer " + b.layers[size_t(p.layer)] + place + ": give both the same name, or leave room between them");
    }
    return b;
}
}  // namespace shapes

// A KiCad file or a file of shapes
inline Board read_board(std::string text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);  // some editors put that before UTF-8
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first != std::string::npos && text[first] == '(') return read_kicad(std::move(text));
    return shapes::read(text);
}
