// around.hpp: what lies round the copper that a question is about, so that somebody recognizes the board in its picture: the edge of the board, its parts with their names, and all other copper.
// Only for the eye: no answer hangs on it, so what can't be read is left out without a word.
#pragma once
#include "covered.hpp"
#include "facts.hpp"
#include "packed.hpp"
#include "threads.hpp"

struct Around {
    struct Part { std::string name; bool back; std::array<Vec, 4> box; };
    std::vector<std::vector<Vec>> outline;  // lines, each of two points or more. One that closes ends where it began
    std::vector<Part> parts;
};

// The edge of a board comes as single lines and arcs, in any order and either way round: those that meet become one
inline std::vector<std::vector<Vec>> joined(std::vector<std::vector<Vec>> left) {
    const auto meet = [](Vec a, Vec b) { return length(a - b) < 0.02; };
    std::vector<std::vector<Vec>> all;
    while (!left.empty()) {
        std::vector<Vec> line = std::move(left.back());
        left.pop_back();
        for (int end = 0; end < 2; end++, std::reverse(line.begin(), line.end()))  // first on from the one end, then from the other
            for (size_t i = 0; i < left.size() && !(line.size() > 2 && meet(line.front(), line.back()));) {
                std::vector<Vec>& q = left[i];
                if (meet(line.back(), q.back())) std::reverse(q.begin(), q.end());
                if (!meet(line.back(), q.front())) { i++; continue; }
                line.insert(line.end(), q.begin() + 1, q.end());
                left.erase(left.begin() + ptrdiff_t(i));
                i = 0;
            }
        if (line.size() > 2 && meet(line.front(), line.back())) line.back() = line.front();
        all.push_back(std::move(line));
    }
    return all;
}

inline Around around(const Board& b, std::string text) {
    Around all;
    std::map<std::string, std::array<Vec, 2>> by_pads;  // a part that draws no body: round its pads
    const auto grow = [](std::array<Vec, 2>& q, Vec v, double r) { q[0] = {std::min(q[0].x, v.x - r), std::min(q[0].y, v.y - r)}; q[1] = {std::max(q[1].x, v.x + r), std::max(q[1].y, v.y + r)}; };
    constexpr std::array<Vec, 2> kNothing{{{1e30, 1e30}, {-1e30, -1e30}}};
    const auto corners = [](const std::array<Vec, 2>& q) { return std::array<Vec, 4>{{q[0], {q[1].x, q[0].y}, q[1], {q[0].x, q[1].y}}}; };
    const size_t first = text.find_first_not_of(" \t\r\n\xEF\xBB\xBF");
    std::map<std::string, size_t> named;
    if (first != std::string::npos && text[first] == '(') {
        const kicad::File f(std::move(text));
        // The line that one thing drawn in the file is
        const auto line = [&](int c, std::string_view kind) {
            std::vector<Vec> p;
            const auto at = [&](const char* name) { return f.point(f.find(c, name)); };
            if (kind.ends_with("_line")) p = {at("start"), at("end")};
            else if (kind.ends_with("_arc") && f.find(c, "mid") >= 0) p = kicad::arc(at("start"), at("mid"), at("end"));
            else if (kind.ends_with("_rect")) { const Vec s = at("start"), e = at("end"); p = {s, {e.x, s.y}, e, {s.x, e.y}, s}; }
            else if (kind.ends_with("_circle")) { const Vec m = at("center"); p = kicad::circle(m, length(at("end") - m)); if (!p.empty()) p.push_back(p[0]); }
            else if (kind.ends_with("_poly")) { for (int q = f[f.find(c, "pts")].child; q >= 0; q = f[q].next) if (f[q].text == "xy") p.push_back(f.point(q)); if (!p.empty()) p.push_back(p[0]); }
            return p;
        };
        for (int c = f[0].child; c >= 0; c = f[c].next) try {
            const std::string_view kind = f[c].text;
            if (kind.starts_with("gr_") && f.word(f.find(c, "layer")) == "Edge.Cuts") { if (std::vector<Vec> p = line(c, kind); p.size() > 1) all.outline.push_back(std::move(p)); continue; }
            if (kind != "footprint") continue;
            const int at = f.find(c, "at");
            const Vec origin = f.point(at);
            const double angle = f.number(at, 2, 0);
            std::string name;
            std::array<Vec, 2> body = kNothing, yard = kNothing;
            for (int p = f[c].child; p >= 0; p = f[p].next) try {
                const std::string_view what = f[p].text, on = f.word(f.find(p, "layer"));
                if (what == "property" && f.word(p) == "Reference") name = std::string(f.word(p, 1));
                else if (what == "fp_text" && f.word(p) == "reference") name = std::string(f.word(p, 1));
                else if (what.starts_with("fp_") && !what.starts_with("fp_text")) {
                    const bool edge = on == "Edge.Cuts";
                    if (!edge && !on.ends_with(".Fab") && !on.ends_with(".CrtYd")) continue;
                    std::vector<Vec> q = line(p, what);
                    if (edge) { for (Vec& v : q) v = origin + kicad::turned(v, angle); if (q.size() > 1) all.outline.push_back(std::move(q)); }
                    else for (Vec v : q) grow(on.ends_with(".Fab") ? body : yard, v, 0);
                }
            } catch (const std::exception&) {}
            if (body[0].x > body[1].x) body = yard;
            if (name.empty() || body[0].x > body[1].x) continue;
            Around::Part part{readable(name), f.word(f.find(c, "layer")) == "B.Cu", corners(body)};
            for (Vec& v : part.box) v = origin + kicad::turned(v, angle);
            named[part.name] = all.parts.size();
            all.parts.push_back(std::move(part));
        } catch (const std::exception&) {}
    }
    for (const Pad& p : b.pads) {
        const std::string part = p.name.substr(0, p.name.rfind('.'));
        if (part.empty() || named.contains(part)) continue;
        for (const Shape& s : p.shapes) for (Vec v : s.at) grow(by_pads.try_emplace(part, kNothing).first->second, v, s.r);
    }
    all.outline = joined(std::move(all.outline));
    for (const auto& [name, q] : by_pads) all.parts.push_back({name, std::none_of(b.pads.begin(), b.pads.end(), [&](const Pad& p) { return !p.back && p.name.starts_with(name + "."); }), corners(q)});
    return all;
}

// As JSON: {"left", "top", "step", "wide", "tall", "layers": [{"ours", "others"}, ...], "outline": [[x, y, ...], ...], "parts": [{"name", "back", "box": [8 numbers]}, ...]}. ours, others: how much of each point
// of the grid is copper of `nets`, and of all other ones: row by row, 255 is all of it, packed (packed.hpp)
inline std::string json(const Around& all, const Board& b, const std::vector<int>& nets, const Team& team, double points = 1.2e7) {
    Vec low{1e30, 1e30}, high{-1e30, -1e30};
    const auto take = [&](Vec v, double r) { low = {std::min(low.x, v.x - r), std::min(low.y, v.y - r)}; high = {std::max(high.x, v.x + r), std::max(high.y, v.y + r)}; };
    for (const Copper& c : b.copper) for (Vec v : c.shape.at) take(v, c.shape.r);
    for (const auto& line : all.outline) for (Vec v : line) take(v, 0);
    const Vec size = high - low;
    const double step = std::max({0.04, std::sqrt(size.x * size.y * double(b.layers.size()) / points), std::max(size.x, size.y) / 4000});
    const int wide = int(std::ceil(size.x / step)) + 1, tall = int(std::ceil(size.y / step)) + 1;
    std::vector<std::string> layers(2 * b.layers.size());
    team.run(int(layers.size()), [&](int i) {
        const int l = i / 2;
        const bool ours = i % 2 == 0;
        Covered copper(low, step, wide, tall);
        for (const Copper& c : b.copper) if (c.layer == l && (std::find(nets.begin(), nets.end(), c.net) != nets.end()) == ours) copper.add(c.shape);
        for (const Via& v : b.vias) if (v.from <= l && l <= v.to) copper.take({{v.at}, v.r});
        for (const Pad& p : b.pads) if (p.plated) copper.take(p.hole);
        for (const Shape& s : b.bare_holes) copper.take(s);
        layers[size_t(i)] = packed_bytes(copper.parts());
    });
    const auto number = [](double v) { return printed("%.6g", v); };
    std::string out = "{\"step\":" + number(step) + ",\"left\":" + number(low.x) + ",\"top\":" + number(low.y) + ",\"wide\":" + std::to_string(wide) + ",\"tall\":" + std::to_string(tall) + ",\"layers\":[";
    for (size_t l = 0; l < b.layers.size(); l++) out += std::string(l ? "," : "") + "{\"ours\":\"" + layers[2 * l] + "\",\"others\":\"" + layers[2 * l + 1] + "\"}";
    out += "],\"outline\":[";
    for (size_t i = 0; i < all.outline.size(); i++) { out += i ? ",[" : "["; for (size_t k = 0; k < all.outline[i].size(); k++) out += (k ? "," : "") + number(all.outline[i][k].x) + "," + number(all.outline[i][k].y); out += "]"; }
    out += "],\"parts\":[";
    for (size_t i = 0; i < all.parts.size(); i++) {
        out += std::string(i ? "," : "") + "{\"name\":" + in_quotes(all.parts[i].name) + ",\"back\":" + (all.parts[i].back ? "true" : "false") + ",\"box\":[";
        for (size_t k = 0; k < 4; k++) out += (k ? "," : "") + number(all.parts[i].box[k].x) + "," + number(all.parts[i].box[k].y);
        out += "]}";
    }
    return out + "]}";
}
