// board.hpp: reads the copper of a .kicad_pcb file (KiCad 6 to 10). Without KiCad and without Gerber files.
//
// Everything ends up as two kinds of shape: a line with a round end (tracks, round pads, the rims of rounded pads) and a
// polygon (fills, square pads). Shapes of one net may overlap. Lengths in mm, x to the right, y down.
// What it can't read faithfully, it refuses.
#pragma once
#include "text.hpp"
#include <algorithm>
#include <functional>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

struct Vec { double x = 0, y = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y}; }
inline Vec operator*(Vec a, double k) { return {a.x * k, a.y * k}; }
inline double length(Vec a) { return std::sqrt(a.x * a.x + a.y * a.y); }  // not hypot: nothing here can overflow, and that takes 3% of all time

struct Shape {
    std::vector<Vec> at;  // two points: a line of radius r with round ends. More: a polygon, turning so that its area is positive
    double r = 0;
};

struct Copper { int net, layer; Shape shape; int arc = -1; };  // an arc is many short lines, all with the same number here

struct Pad {
    std::string name;             // "J1.1"
    int net;
    bool back;                    // the part sits on the underside
    std::vector<int> layers;
    std::vector<Shape> shapes;    // the same on each of its layers
    bool plated = false;          // a leg goes through; `hole` is where
    Shape hole;
    int part = -1;                // which footprint of the board: two can have one name
};

struct Via { int net, from, to; Vec at; double r; };  // r of the drill

struct Board {
    std::vector<std::string> layers;     // copper, from the top
    std::vector<double> thick, gap;      // mm: each copper layer, and from the middle of one to the middle of the next
    bool stackup = false;                // false: the thicknesses are a guess
    double solder = 0;                    // mm, under the metal of a part on its pad. 0: no metal, the current enters evenly over the pad
    double legs = 1.5e4 / 5.8e4;          // how well the leg and the solder in a part's hole conduct, copper being 1
    double plating = 0.018;              // mm of copper on the wall of a drilled hole. No board file says it
    double laminate = 0;                 // how many times more charge what lies between the layers takes than air (er), as a mean. 0: the board doesn't say
    std::vector<std::string> nets;
    std::vector<Copper> copper;
    std::vector<Pad> pads;
    std::vector<Via> vias;
    std::vector<Shape> bare_holes;       // drilled through, without copper on the wall
    std::vector<std::string> remarks;    // what an answer has to mention
    struct Doubt { std::vector<int> nets; std::string why; };
    std::vector<Doubt> doubts;           // the file has copper of these nets that isn't in here: nobody can vouch for an answer about all of them together
};

namespace kicad {

[[noreturn]] inline void refuse(const std::string& why) { throw std::runtime_error(why); }

struct Item { std::string_view text; int child = -1, next = -1; };  // a word, or a list whose first word is `text`

class File {
public:
    explicit File(std::string bytes) : all(std::move(bytes)) {
        std::vector<int> open, last;
        for (size_t p = all.starts_with("\xEF\xBB\xBF") ? 3 : 0; p < all.size();) {  // some editors put that before UTF-8
            const char c = all[p];
            if (c == ' ' || c == '\n' || c == '\t' || c == '\r') { p++; continue; }
            if (c == ')') {
                if (open.empty()) refuse("the file has a bracket too many");
                open.pop_back(); last.pop_back(); p++;
                continue;
            }
            const bool list = c == '(';
            if (list) p++;
            std::string_view word;
            if (all[p] == '"') {
                const size_t from = ++p;
                while (p < all.size() && all[p] != '"') p += all[p] == '\\' ? 2 : 1;
                if (p >= all.size()) refuse("the file stops inside a text");
                word = std::string_view(all).substr(from, p++ - from);
            } else {
                const size_t from = p;
                while (p < all.size() && !strchr_(all[p])) p++;
                word = std::string_view(all).substr(from, p - from);
            }
            const int id = int(item.size());
            item.push_back({word});
            if (!open.empty()) {
                if (last.back() < 0) item[open.back()].child = id; else item[last.back()].next = id;
                last.back() = id;
            } else if (id) refuse("the file goes on after its end");
            if (list) { open.push_back(id); last.push_back(-1); }
        }
        if (!open.empty() || item.empty()) refuse("the file isn't complete");
    }

    const Item& operator[](int i) const { if (i < 0) refuse("the file lacks a part that every board has"); return item[i]; }
    // the first list called `name` inside i, or -1
    int find(int i, std::string_view name) const {
        for (int c = i < 0 ? -1 : item[i].child; c >= 0; c = item[c].next) if (item[c].text == name) return c;
        return -1;
    }
    std::string_view word(int i, int k = 0) const {  // the k-th thing after the name
        if (i < 0) return {};
        int c = item[i].child;
        while (k-- > 0 && c >= 0) c = item[c].next;
        return c < 0 ? std::string_view() : item[c].text;
    }
    double number(int i, int k = 0, double without = NAN) const {
        const std::string_view w = word(i, k);
        if (w.empty()) { if (std::isnan(without)) refuse("a number is missing"); return without; }
        char* end;
        const double v = strtod(w.data(), &end);  // the text goes on with a space or a bracket
        if (end != w.data() + w.size() || !std::isfinite(v)) refuse("not a number: " + std::string(w));
        return v;
    }
    Vec point(int i) const {
        const Vec p{number(i, 0), number(i, 1)};
        if (std::abs(p.x) > 2200 || std::abs(p.y) > 2200) refuse("something lies at " + std::string(word(i, 0)) + " " + std::string(word(i, 1)) + " mm: no KiCad board is larger than 2147 mm");
        return p;
    }

private:
    static bool strchr_(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '(' || c == ')' || c == '"'; }
    std::string all;
    std::vector<Item> item;
};

inline double area(const std::vector<Vec>& p) {
    double s = 0;
    for (size_t i = 0; i < p.size(); i++) { const Vec a = p[i], b = p[(i + 1) % p.size()]; s += a.x * b.y - b.x * a.y; }
    return s / 2;
}

inline Shape polygon(std::vector<Vec> p) {
    if (area(p) < 0) std::reverse(p.begin(), p.end());
    return {std::move(p), 0};
}

// Points on the arc from a over m to b, close enough that the copper is off by less than 0.2 µm.
inline std::vector<Vec> arc(Vec a, Vec m, Vec b) {
    const double d = 2 * (a.x * (m.y - b.y) + m.x * (b.y - a.y) + b.x * (a.y - m.y));
    if (std::abs(d) < 1e-9) return {a, b};
    const double aa = a.x * a.x + a.y * a.y, mm = m.x * m.x + m.y * m.y, bb = b.x * b.x + b.y * b.y;
    const Vec c{(aa * (m.y - b.y) + mm * (b.y - a.y) + bb * (a.y - m.y)) / d, (aa * (b.x - m.x) + mm * (a.x - b.x) + bb * (m.x - a.x)) / d};
    const double r = length(a - c), pi = std::acos(-1.0), from = std::atan2(a.y - c.y, a.x - c.x);
    const auto turn = [&](Vec p) { double t = std::atan2(p.y - c.y, p.x - c.x) - from; while (t < 0) t += 2 * pi; return t; };
    double sweep = turn(b);
    if (turn(m) > sweep) sweep -= 2 * pi;
    const int parts = std::max(2, int(std::ceil(std::abs(sweep) / (2 * std::acos(std::max(0.0, 1 - 2e-4 / std::max(r, 2e-4)))))));
    std::vector<Vec> p;
    for (int i = 0; i <= parts; i++) { const double t = from + sweep * i / parts; p.push_back({c.x + r * std::cos(t), c.y + r * std::sin(t)}); }
    p.front() = a; p.back() = b;
    return p;
}

inline std::vector<Vec> circle(Vec m, double r) {  // closed: the last point is the first
    const int parts = std::max(8, int(std::ceil(std::acos(-1.0) / std::acos(std::max(0.0, 1 - 2e-4 / std::max(r, 2e-4))))));
    std::vector<Vec> p;
    for (int i = 0; i <= parts; i++) { const double t = 2 * std::acos(-1.0) * (i % parts) / parts; p.push_back({m.x + r * std::cos(t), m.y + r * std::sin(t)}); }
    return p;
}

// KiCad turns against the clock as seen on the screen, where y goes down.
inline bool inside(Vec p, const Shape& s) {
    int turns = 0;  // either way: an outline may cross itself
    for (size_t i = 0, j = s.at.size() - 1; i < s.at.size(); j = i++)
        if ((s.at[i].y > p.y) != (s.at[j].y > p.y) && p.x < (s.at[j].x - s.at[i].x) * (p.y - s.at[i].y) / (s.at[j].y - s.at[i].y) + s.at[i].x) turns += s.at[i].y > p.y ? 1 : -1;
    return turns && s.at.size() > 2;
}
// Do two shapes share any copper?
inline bool overlap(const Shape& a, const Shape& b) {
    if (a.at.empty() || b.at.empty()) return false;
    if (inside(a.at[0], b) || inside(b.at[0], a)) return true;
    const auto away = [](Vec p, Vec q, Vec o) {  // a point from a line
        const Vec d = q - p, e = o - p;
        const double l = d.x * d.x + d.y * d.y;
        return length(e - d * (l > 0 ? std::clamp((e.x * d.x + e.y * d.y) / l, 0.0, 1.0) : 0));
    };
    const auto side = [](Vec p, Vec q, Vec o) { return (q.x - p.x) * (o.y - p.y) - (q.y - p.y) * (o.x - p.x); };
    const auto lines = [](const Shape& s) { return s.at.size() > 2 ? s.at.size() : 1; };  // of a polygon the last one closes it
    for (size_t i = 0; i < lines(a); i++) for (size_t j = 0; j < lines(b); j++) {
        const Vec p = a.at[i], q = a.at[(i + 1) % a.at.size()], u = b.at[j], v = b.at[(j + 1) % b.at.size()];
        if (std::min({away(p, q, u), away(p, q, v), away(u, v, p), away(u, v, q)}) < a.r + b.r - 1e-6) return true;
        if (side(p, q, u) * side(p, q, v) < 0 && side(u, v, p) * side(u, v, q) < 0) return true;
    }
    return false;
}
inline Vec turned(Vec p, double degrees) {
    const double t = degrees * std::acos(-1.0) / 180, c = std::cos(t), s = std::sin(t);
    return {p.x * c + p.y * s, -p.x * s + p.y * c};
}

}  // namespace kicad

inline Board read_kicad(std::string bytes) {
    using namespace kicad;
    const File f(std::move(bytes));
    if (f[0].text != "kicad_pcb") refuse("this isn't a KiCad board");
    const double version = f.number(f.find(0, "version"), 0, 0);
    if (version < 20211014) refuse("this board was saved by a KiCad older than 6: open it in a newer one and save it");
    Board b;

    // the layers, and how thick everything is
    std::map<std::string, int, std::less<>> layer;
    for (int c = f[f.find(0, "layers")].child; c >= 0; c = f[c].next) {
        const std::string name(f.word(c));
        if (name.size() > 3 && name.ends_with(".Cu")) b.layers.push_back(name);
    }
    // the file lists them in an order of its own: top, inner by number, bottom
    const auto depth = [](const std::string& s) { return s == "F.Cu" ? 0 : s == "B.Cu" ? 1000 : s.starts_with("In") ? atoi(s.c_str() + 2) : 999; };
    std::sort(b.layers.begin(), b.layers.end(), [&](const std::string& x, const std::string& y) { return depth(x) < depth(y); });
    const int count = int(b.layers.size());
    if (!count) refuse("the board has no copper layer");
    for (int i = 0; i < count; i++) layer[b.layers[i]] = i;
    const double whole = f.number(f.find(f.find(0, "general"), "thickness"), 0, 1.6);
    b.thick.assign(count, 0.035);
    b.gap.assign(count - 1, count > 1 ? (whole - 0.035) / (count - 1) : 0);
    if (count > 1 && !(b.gap[0] > 0)) refuse("the board is " + std::to_string(whole) + " mm thick");
    if (const int setup = f.find(0, "setup"), stack = setup < 0 ? -1 : f.find(setup, "stackup"); stack >= 0) {
        int at = -1;
        double between = 0, all_between = 0, weighed = 0;
        std::string missing;  // what has no thickness since the last copper
        for (int c = f[stack].child; c >= 0; c = f[c].next) {
            if (f[c].text != "layer") continue;
            const int t = f.find(c, "thickness");
            const auto known = layer.find(f.word(c));
            if (known == layer.end()) {
                for (int k = f[c].child; k >= 0; k = f[k].next) if (f[k].text == "thickness") between += f.number(k);
                if (at >= 0 && at < count - 1) if (const int e = f.find(c, "epsilon_r"); e >= 0 && t >= 0) { all_between += f.number(t); weighed += f.number(t) * f.number(e); }
                if (t < 0) missing = std::string(f.word(c));
                continue;
            }
            if (t < 0) refuse("the stackup gives no thickness for " + known->first);
            if (known->second != at + 1) refuse("the stackup doesn't list every copper layer once, from the top");
            const double thick = b.thick[known->second] = f.number(t);
            if (!(thick >= 0.001 && thick <= 1)) refuse("the stackup makes " + known->first + " " + std::string(f.word(t)) + " mm thick: copper is 0.001 to 1 mm");
            if (at >= 0 && !missing.empty()) refuse("the stackup gives no thickness for " + missing + ", which lies between two copper layers");
            if (at >= 0 && !(between > 0)) refuse("the stackup has nothing between " + b.layers[at] + " and " + known->first);
            missing.clear();
            if (at >= 0) b.gap[at] = between + (b.thick[at] + b.thick[known->second]) / 2;
            at = known->second;
            between = 0;
        }
        if (at != count - 1) refuse("the stackup doesn't list every copper layer");
        b.stackup = true;
        if (all_between > 0 && weighed / all_between >= 1 && weighed / all_between < 100) b.laminate = weighed / all_between;
    } else b.remarks.push_back("the board has no stackup: copper taken as 35 µm on every layer");

    // the nets: by number in older files, by name since KiCad 10
    std::map<std::string, int, std::less<>> net;
    std::map<int, std::string> numbered;
    b.nets.push_back("");
    net[""] = 0;
    const auto net_called = [&](std::string_view name) {
        const auto it = net.find(name);
        if (it != net.end()) return it->second;
        const int id = int(b.nets.size());
        std::string plain;
        for (size_t i = 0; i < name.size(); i++) { if (name[i] == '\\' && i + 1 < name.size()) i++; plain += name[i]; }
        b.nets.push_back(readable(plain));
        net.emplace(std::string(name), id);
        return id;
    };
    for (int c = f[0].child; c >= 0; c = f[c].next)
        if (f[c].text == "net") numbered[int(f.number(c))] = std::string(f.word(c, 1));
    std::map<int, int> strange;                  // nets that aren't in the list, and how many things are on each
    std::map<std::string, int> nowhere;          // the same for copper layers and tracks
    const auto net_of = [&](int i) {
        const int n = f.find(i, "net");
        if (n < 0) return 0;
        if (numbered.empty()) return net_called(f.word(n));
        const auto it = numbered.find(int(f.number(n)));
        if (it == numbered.end()) strange[int(f.number(n))]++;
        return it == numbered.end() ? 0 : net_called(it->second);
    };
    const auto copper_layer = [&](std::string_view name) { const auto it = layer.find(name); return it == layer.end() ? -1 : it->second; };
    // A pad or via can have its own size on each layer (a "padstack"). What is written at i is for the front.
    const auto on_layer = [&](int i, int l) {
        const int stack = f.find(i, "padstack");
        if (stack < 0 || l == 0) return i;
        int inner = -1;
        for (int c = f[stack].child; c >= 0; c = f[c].next) {
            if (f[c].text != "layer") continue;
            if (f.word(c) == b.layers[l]) return c;
            if (f.word(c) == "Inner" && l + 1 < int(b.layers.size())) inner = c;
        }
        return inner >= 0 ? inner : i;
    };
    const auto layers_of = [&](int list) {
        std::vector<int> on;
        for (int c = list < 0 ? -1 : f[list].child; c >= 0; c = f[c].next) {
            const std::string_view w = f[c].text;
            if (w == "*.Cu") { on.clear(); for (int i = 0; i < count; i++) on.push_back(i); break; }
            if (w == "F&B.Cu") { on = {0, count - 1}; break; }
            if (const int i = copper_layer(w); i >= 0) on.push_back(i);
        }
        return on;
    };
    const auto on_copper = [&](int i) {  // of any item: `layer` for one, `layers` for several, such as copper with the mask open over it
        std::vector<int> on = layers_of(f.find(i, "layers"));
        if (const int one = f.find(i, "layer"); one >= 0) if (const int l = copper_layer(f.word(one)); l >= 0) on.push_back(l);
        return on;
    };
    const auto points = [&](int list) {
        std::vector<Vec> p;
        for (int c = list < 0 ? -1 : f[list].child; c >= 0; c = f[c].next) {
            if (f[c].text == "xy") p.push_back(f.point(c));
            else if (f[c].text == "arc") { const auto a = arc(f.point(f.find(c, "start")), f.point(f.find(c, "mid")), f.point(f.find(c, "end"))); p.insert(p.end(), a.begin(), a.end()); }
        }
        return p;
    };
    const auto along = [&](const std::vector<Vec>& p, double r, auto add) { for (size_t i = 0; i + 1 < p.size(); i++) add(Shape{{p[i], p[i + 1]}, r}); };

    // A rectangle, x and y being half its size: corners cut off by k, the others round.
    const auto cut_corners = [](Vec m, double x, double y, double r, double k, std::array<bool, 4> cut) {
        std::vector<Vec> p;
        const double u[4] = {-1, 1, 1, -1}, v[4] = {-1, -1, 1, 1}, half = std::sqrt(0.5);
        for (int i = 0; i < 4; i++) {
            const Vec c{m.x + u[i] * x, m.y + v[i] * y};
            const double by = cut[i] ? k : r;
            // coming from the corner before: first the point on that side, then the one on the next
            const Vec in = i % 2 ? Vec{c.x - u[i] * by, c.y} : Vec{c.x, c.y - v[i] * by}, out = i % 2 ? Vec{c.x, c.y - v[i] * by} : Vec{c.x - u[i] * by, c.y};
            if (by <= 1e-9) p.push_back(c);
            else if (cut[i]) { p.push_back(in); p.push_back(out); }
            else { const Vec o{c.x - u[i] * r, c.y - v[i] * r}; for (Vec q : arc(in, {o.x + u[i] * r * half, o.y + v[i] * r * half}, out)) p.push_back(q); }
        }
        return p;
    };

    // copper drawn by hand: lines, polygons, circles and rectangles on a copper layer
    const auto drawing = [&](int c, std::string_view kind, auto place, auto add) {
        const int width_at = f.find(c, "stroke") >= 0 ? f.find(f.find(c, "stroke"), "width") : f.find(c, "width");
        const double r = f.number(width_at, 0, 0) / 2;
        if (r < 0) refuse("copper is drawn " + std::string(f.word(width_at)) + " mm wide");
        const std::string_view fill = f.word(f.find(c, "fill")), dash = f.word(f.find(f.find(c, "stroke"), "type"));
        if (kind == "gr_bbox" || kind == "gr_vector") return;  // notes for the editor
        if (r > 0 && !dash.empty() && dash != "solid" && dash != "default") refuse("copper drawn as a dashed line");
        if (fill.find("hatch") != fill.npos) refuse("copper drawn with a hatched fill");
        // files that don't say so: a polygon is full, a rectangle or circle is a line
        const bool full = fill == "yes" || fill == "solid" || (fill.empty() && kind.ends_with("_poly"));
        std::vector<Vec> p;
        if (kind.ends_with("_line")) p = {f.point(f.find(c, "start")), f.point(f.find(c, "end"))};
        else if (kind.ends_with("_arc")) p = arc(f.point(f.find(c, "start")), f.point(f.find(c, "mid")), f.point(f.find(c, "end")));
        else if (kind.ends_with("_rect")) { 
            const Vec s = f.point(f.find(c, "start")), e = f.point(f.find(c, "end"));
            const double x0 = std::min(s.x, e.x), x1 = std::max(s.x, e.x), y0 = std::min(s.y, e.y), y1 = std::max(s.y, e.y);
            p = cut_corners({(x0 + x1) / 2, (y0 + y1) / 2}, (x1 - x0) / 2, (y1 - y0) / 2, f.number(f.find(c, "radius"), 0, 0), 0, {});
        }
        else if (kind.ends_with("_poly")) p = points(f.find(c, "pts"));
        else if (kind.ends_with("_circle")) {
            const Vec m = f.point(f.find(c, "center")), e = f.point(f.find(c, "end"));
            const double R = length(e - m);
            if (full) { add(Shape{{place(m), place(m)}, R + r}); return; }
            p = circle(m, R);
            for (Vec& q : p) q = place(q);
            along(p, r, add);
            return;
        } else refuse("copper drawn as " + std::string(kind));
        for (Vec& q : p) q = place(q);
        const bool closed = kind.ends_with("_rect") || kind.ends_with("_poly");
        if (closed && full) add(polygon(p));
        if (closed) p.push_back(p[0]);
        if (r > 0) along(p, r, add);
    };
    const auto here = [](Vec p) { return p; };

    int unfilled = 0, filled = 0, left_out = 0;
    std::map<int, std::array<int, 2>> zones_of;  // each net: how many zones hold no copper, and how many do
    std::map<int, int> off_board;                // each net: tracks on a layer that isn't there
    // Two nets that a net tie joins are one piece of copper: from the end of this function on they are one net.
    std::vector<int> tied;
    const auto root = [&](int net) { while (int(tied.size()) <= net) tied.push_back(int(tied.size())); while (tied[net] != net) net = tied[net]; return net; };
    std::vector<std::pair<Copper, std::string>> loose;  // copper drawn in a footprint, away from its pads
    std::vector<size_t> fills;  // which of b.copper are zones
    const auto zone = [&](int c) {  // its filled copper is in board coordinates, also inside a footprint
        if (f.find(c, "keepout") >= 0) return;
        const int n = net_of(c);
        bool any = false;
        for (int p = f[c].child; p >= 0; p = f[p].next) {
            if (f[p].text != "filled_polygon") continue;
            any = true;
            std::vector<int> on = on_copper(p);
            if (on.empty() && f.find(p, "layer") < 0) on = on_copper(c);
            for (int l : on) { fills.push_back(b.copper.size()); b.copper.push_back({n, l, polygon(points(f.find(p, "pts")))}); }
        }
        filled += any;
        if (n && !on_copper(c).empty()) zones_of[n][any]++;
        // KiCad 10 no longer writes this; before that its absence means a fill with a thick edge
        if (any && version < 20250000 && f.word(f.find(c, "filled_areas_thickness")) != "no") refuse("fills drawn with a thick edge: fill the zones again in a newer KiCad and save");
        if (!any && n && !on_copper(c).empty()) unfilled++;
    };
    // "Remove unused layers": the ring of a via or pad is only there on layers where something joins it.
    struct Ring { size_t from, to; int net, layer; Vec at; double r; };  // copper[from] up to copper[to]
    std::vector<Ring> maybe;
    const auto says = [&](int i, const char* what) { const int k = f.find(i, what); return k >= 0 && f.word(k) != "no"; };
    const auto unused = [&](int i, int l, int lo, int hi, size_t from, int n, Vec at, double r) {
        const int zones = f.find(i, "zone_layer_connections");
        if (!says(i, "remove_unused_layers") || zones < 0 || ((l == lo || l == hi) && says(i, "keep_end_layers"))) return;
        for (int l2 : layers_of(zones)) if (l2 == l) return;
        maybe.push_back({from, b.copper.size(), n, l, at, r});
    };
    std::set<std::tuple<int, int, int, double, double, double, double>> spots;  // of the vias: net, layers, place, drill, size
    int doubled = 0;
    for (int c = f[0].child; c >= 0; c = f[c].next) {
        const std::string_view kind = f[c].text;
        if (kind == "segment" || kind == "arc") {
            const std::vector<int> on = on_copper(c);
            if (on.empty()) { nowhere[std::string(f.word(f.find(c, "layer")))]++; off_board[net_of(c)]++; continue; }
            const double r = f.number(f.find(c, "width")) / 2;
            if (!(r >= 0)) refuse("a track is " + std::string(f.word(f.find(c, "width"))) + " mm wide");
            const Vec s = f.point(f.find(c, "start")), e = f.point(f.find(c, "end"));
            const int n = net_of(c);
            const int which = kind == "arc" ? c : -1;
            for (int l : on) along(which >= 0 ? arc(s, f.point(f.find(c, "mid")), e) : std::vector<Vec>{s, e}, r, [&](Shape x) { b.copper.push_back({n, l, std::move(x), which}); });
        } else if (kind == "via") {
            const std::vector<int> on = layers_of(f.find(c, "layers"));
            if (on.size() < 2) refuse("a via that joins fewer than two layers");
            if (f.find(c, "backdrill") >= 0 || f.find(c, "tertiary_drill") >= 0) refuse("a via that is drilled open from one side (back-drilled)");
            const auto [lo, hi] = std::minmax_element(on.begin(), on.end());
            const Vec at = f.point(f.find(c, "at"));
            const int n = net_of(c);
            const double drill = f.number(f.find(c, "drill")) / 2;
            if (!spots.insert({n, *lo, *hi, at.x, at.y, drill, f.number(f.find(c, "size"))}).second) { doubled++; continue; }  // one hole, so one wall
            for (int l = *lo; l <= *hi; l++) {
                const double r = f.number(f.find(on_layer(c, l), "size")) / 2;
                if (!(drill > 0 && drill < r)) refuse("the via at " + std::string(f.word(f.find(c, "at"))) + " " + std::string(f.word(f.find(c, "at"), 1)) + " is drilled " + std::string(f.word(f.find(c, "drill"))) + " mm wide in copper of " + std::to_string(2 * r) + " mm");
                b.copper.push_back({n, l, {{at, at}, r}});
                unused(c, l, *lo, *hi, b.copper.size() - 1, n, at, r);
            }
            b.vias.push_back({n, *lo, *hi, at, drill});
        } else if (kind == "zone") zone(c);
        else if (kind.starts_with("gr_") && kind != "gr_text" && kind != "gr_text_box") {
            const std::vector<int> on = on_copper(c);
            const int n = on.empty() ? 0 : net_of(c);
            for (int l : on) drawing(c, kind, here, [&](Shape x) { b.copper.push_back({n, l, std::move(x)}); });
        } else if (kind == "footprint") {
            const int at = f.find(c, "at");
            const Vec origin = f.point(at);
            const double angle = f.number(at, 2, 0);
            std::string name;
            std::vector<Copper> drawn;  // KiCad puts copper drawn in a footprint on no net
            const size_t first_pad = b.pads.size();
            for (int p = f[c].child; p >= 0; p = f[p].next) {
                if (f[p].text == "property" && f.word(p) == "Reference") name = std::string(f.word(p, 1));
                if (f[p].text == "fp_text" && f.word(p) == "reference") name = std::string(f.word(p, 1));
            }
            for (int p = f[c].child; p >= 0; p = f[p].next) {
                if (f[p].text.starts_with("fp_") && f[p].text != "fp_text" && f[p].text != "fp_text_box") {
                    for (int l : on_copper(p))
                        drawing(p, f[p].text, [&](Vec q) { return origin + turned(q, angle); }, [&](Shape x) { drawn.push_back({0, l, std::move(x)}); });
                    continue;
                }
                if (f[p].text == "zone") { zone(p); continue; }
                if (f[p].text != "pad") { left_out += !on_copper(p).empty() && f.find(p, "hide") < 0; continue; }
                const std::string_view type = f.word(p, 1);
                const int where = f.find(p, "at"), drill = f.find(p, "drill");
                const Vec middle = origin + turned(f.point(where), angle);
                const double own = f.number(where, 2, 0);
                Vec shift;
                if (drill >= 0) if (const int o = f.find(drill, "offset"); o >= 0) shift = f.point(o);
                if (f.find(p, "backdrill") >= 0 || f.find(p, "tertiary_drill") >= 0) refuse("pad " + name + "." + std::string(f.word(p, 0)) + " is drilled open from one side (back-drilled)");
                Pad pad{readable(name + "." + std::string(f.word(p, 0))), net_of(p), f.word(f.find(c, "layer")) == "B.Cu", layers_of(f.find(p, "layers")), {}, false, {}, c};
                if (drill >= 0 && f.word(drill) != "offset") {  // a pad without a hole can still have an offset
                    const bool slot = f.word(drill) == "oval";
                    const double w = f.number(drill, slot, 0), h = slot ? f.number(drill, 2, w) : w, r = std::min(w, h) / 2;
                    if (r < 0) refuse("the hole of pad " + pad.name + " is less than nothing wide");
                    const Vec half = w > h ? Vec{(w - h) / 2, 0} : Vec{0, (h - w) / 2};
                    pad.hole = {{middle + turned(half * -1, own), middle + turned(half, own)}, r};
                    pad.plated = r > 0 && type != "np_thru_hole";
                    if (!pad.plated && r > 0) {
                        b.bare_holes.push_back(pad.hole);
                        const int size = f.find(p, "size");
                        if (f.number(size) <= w + 1e-6 && f.number(size, 1, 0) <= h + 1e-6) continue;  // the pad is all hole
                    }
                }
                const auto shapes_at = [&](int i, std::string_view form) {  // i: the pad itself, or what its stack says for a layer
                    std::vector<Shape> out;
                    Vec by = i == p ? shift : Vec{};
                    if (const int o = f.find(i, "offset"); o >= 0) by = f.point(o);
                    const auto place = [&](Vec q) { return middle + turned(q + by, own); };
                    const int size = f.find(i, "size");
                    const double w = f.number(size), h = f.number(size, 1, w);
                    if (w < 0 || h < 0) refuse("pad " + pad.name + " is " + std::string(f.word(size)) + " by " + std::string(f.word(size, 1)) + " mm");
                    const auto rectangle = [&](double x, double y, double r) {  // x, y: half the size
                        if (r > 0) {
                            const Vec q[4] = {place({-x + r, -y + r}), place({x - r, -y + r}), place({x - r, y - r}), place({-x + r, y - r})};
                            for (int i = 0; i < 4; i++) out.push_back({{q[i], q[(i + 1) % 4]}, r});
                            if (x - r > 1e-9 && y - r > 1e-9) out.push_back(polygon({q[0], q[1], q[2], q[3]}));
                        } else out.push_back(polygon({place({-x, -y}), place({x, -y}), place({x, y}), place({-x, y})}));
                    };
                    if (form == "circle") out.push_back({{place({0, 0}), place({0, 0})}, w / 2});
                    else if (form == "oval") {
                        const Vec half = w > h ? Vec{(w - h) / 2, 0} : Vec{0, (h - w) / 2};
                        out.push_back({{place(half * -1), place(half)}, std::min(w, h) / 2});
                    } else if (form == "rect") rectangle(w / 2, h / 2, 0);
                    else if (form == "roundrect") {
                        // half of the narrower side is all a corner can be rounded or cut off: KiCad takes more for that, and so do we
                        const double r = std::min(w, h) * std::min(f.number(f.find(i, "roundrect_rratio"), 0, 0.25), 0.5);
                        const int cut = f.find(i, "chamfer"), ratio = f.find(i, "chamfer_ratio");
                        if (cut >= 0 && ratio >= 0 && f.number(ratio) > 0) {
                            std::array<bool, 4> corner{};
                            for (int q = f[cut].child; q >= 0; q = f[q].next) corner[f[q].text == "top_left" ? 0 : f[q].text == "top_right" ? 1 : f[q].text == "bottom_right" ? 2 : 3] = true;
                            std::vector<Vec> q = cut_corners({}, w / 2, h / 2, r, std::min(w, h) * std::min(f.number(ratio), 0.5), corner);
                            for (Vec& v : q) v = place(v);
                            out.push_back(polygon(q));
                        } else rectangle(w / 2, h / 2, r);
                    } else if (form == "trapezoid") {
                        const int d = f.find(i, "rect_delta");
                        const double dy = f.number(d, 0, 0) / 2, dx = f.number(d, 1, 0) / 2, x = w / 2, y = h / 2;
                        out.push_back(polygon({place({-x - dx, y + dy}), place({-x + dx, -y - dy}), place({x - dx, -y + dy}), place({x + dx, y - dy})}));
                    } else if (form == "custom") {
                        if (f.word(f.find(f.find(i, "options"), "anchor")) == "rect") rectangle(w / 2, h / 2, 0);
                        else out.push_back({{place({0, 0}), place({0, 0})}, w / 2});
                        const int drawn = f.find(i, "primitives");
                        for (int q = drawn < 0 ? -1 : f[drawn].child; q >= 0; q = f[q].next)
                            drawing(q, f[q].text, place, [&](Shape x) { out.push_back(std::move(x)); });
                    } else refuse("pad " + pad.name + " has the shape " + std::string(form));
                    return out;
                };
                for (int l : pad.layers) {
                    const int i = on_layer(p, l);
                    const auto shapes = shapes_at(i, i == p ? f.word(p, 2) : f.word(f.find(i, "shape")));
                    const size_t from = b.copper.size();
                    double reach = 0;
                    for (const Shape& s : shapes) { b.copper.push_back({pad.net, l, s}); for (Vec v : s.at) reach = std::max(reach, length(v - middle) + s.r); }
                    if (pad.plated) unused(p, l, 0, count - 1, from, pad.net, middle, reach);
                    if (l == pad.layers.front()) pad.shapes = shapes;
                }
                if (type != "np_thru_hole") b.pads.push_back(std::move(pad));  // round a bare hole there can be copper, but no pin
            }
            // A net tie, or a closed solder bridge: KiCad lists the pads that may touch, each group as one text: "1, 2".
            std::map<std::string, int> group;  // of each pad, by its number
            std::map<int, int> together;       // of each net: another one that a group joins to it
            const std::function<int(int)> with = [&](int net) { const auto at = together.find(net); return at == together.end() || at->second == net ? net : with(at->second); };
            if (const int ties = f.find(c, "net_tie_pad_groups"); ties >= 0) {
                int count = 0;
                for (int q = f[ties].child; q >= 0; q = f[q].next, count++) {
                    std::string number;
                    const std::string_view all = f[q].text;
                    for (size_t k = 0; k <= all.size(); k++) if (k == all.size() || all[k] == ',') { if (!number.empty()) group.emplace(number, count); number.clear(); } else if (all[k] != ' ') number += all[k];
                }
                for (size_t p = first_pad; p < b.pads.size(); p++) for (size_t q = first_pad; q < p; q++) {
                    const Pad &one = b.pads[p], &two = b.pads[q];
                    if (!one.net || !two.net || one.net == two.net) continue;
                    const auto at = group.find(one.name.substr(one.name.rfind('.') + 1)), other = group.find(two.name.substr(two.name.rfind('.') + 1));
                    if (at == group.end() || other == group.end() || at->second != other->second) continue;
                    together[with(one.net)] = with(two.net);
                    // the pads themselves can touch
                    if (std::any_of(one.layers.begin(), one.layers.end(), [&](int l) { return std::find(two.layers.begin(), two.layers.end(), l) != two.layers.end(); }) &&
                        std::any_of(one.shapes.begin(), one.shapes.end(), [&](const Shape& s) { return std::any_of(two.shapes.begin(), two.shapes.end(), [&](const Shape& t) { return overlap(s, t); }); })) tied[root(one.net)] = root(two.net);
                }
            }
            // Copper drawn over a pad is joined to it, whatever the file says, and so is what is drawn over that. If it reaches
            // pads of two nets it joins those. Without such a list that is a mistake, and can't be left to a guess.
            std::vector<std::vector<int>> on(drawn.size());
            const auto add = [&](size_t i, int net) { const bool fresh = std::find(on[i].begin(), on[i].end(), net) == on[i].end(); if (fresh) on[i].push_back(net); return fresh; };
            for (size_t i = 0; i < drawn.size(); i++) for (size_t p = first_pad; p < b.pads.size(); p++) {
                const Pad& pad = b.pads[p];
                if (!pad.net || std::find(pad.layers.begin(), pad.layers.end(), drawn[i].layer) == pad.layers.end()) continue;
                if (std::any_of(pad.shapes.begin(), pad.shapes.end(), [&](const Shape& s) { return overlap(s, drawn[i].shape); })) add(i, pad.net);
            }
            for (bool more = drawn.size() > 1; more;) {
                more = false;
                for (size_t i = 0; i < drawn.size(); i++) for (size_t j = 0; j < drawn.size(); j++)
                    if (i != j && !on[i].empty() && drawn[i].layer == drawn[j].layer && on[j] != on[i] && overlap(drawn[i].shape, drawn[j].shape))
                        for (int net : std::vector<int>(on[i])) more = add(j, net) || more;
            }
            for (size_t i = 0; i < drawn.size(); i++) {
                if (on[i].size() == 1) drawn[i].net = on[i][0];
                if (on[i].empty()) loose.push_back({drawn[i], name});
                if (on[i].size() > 1 && std::all_of(on[i].begin(), on[i].end(), [&](int net) { return with(net) == with(on[i][0]); })) {
                    for (int net : on[i]) tied[root(net)] = root(on[i][0]);
                    drawn[i].net = on[i][0];
                } else if (on[i].size() > 1) {
                    std::sort(on[i].begin(), on[i].end());
                    std::string all;
                    for (size_t k = 0; k < on[i].size(); k++) all += (!k ? "" : k + 1 < on[i].size() ? ", " : " and ") + b.nets[on[i][k]];
                    const std::string says = "copper drawn in " + name + " joins " + all + ": it is left out";
                    if (std::find(b.remarks.begin(), b.remarks.end(), says) == b.remarks.end()) { b.remarks.push_back(says); b.doubts.push_back({on[i], says}); }
                }
                b.copper.push_back(std::move(drawn[i]));
            }
        } else left_out += !on_copper(c).empty();
    }
    if (!maybe.empty()) {
        // which of those rings does a track, a pad, a drawing or another ring of the same net reach? Zones say so themselves.
        const auto key = [](int n, int l, int x, int y) { return ((uint64_t(uint32_t(n)) * 64 + l) * 1000003 + uint32_t(x)) * 1000003 + uint32_t(y); };
        std::unordered_multimap<uint64_t, int> near;
        std::vector<int> own(b.copper.size(), -1);  // the ring it is part of; -2: a zone
        for (size_t k : fills) own[k] = -2;
        std::vector<char> joined(maybe.size(), 0);
        double widest = 0;
        for (int i = 0; i < int(maybe.size()); i++) {
            const Ring& m = maybe[i];
            near.emplace(key(m.net, m.layer, int(std::floor(m.at.x)), int(std::floor(m.at.y))), i);
            for (size_t k = m.from; k < m.to; k++) own[k] = i;
            widest = std::max(widest, m.r);
        }
        for (size_t k = 0; k < b.copper.size(); k++) {
            const Copper& c = b.copper[k];
            if (!c.net || own[k] == -2) continue;
            Vec p = c.shape.at[0], q = c.shape.at.back();
            double r = c.shape.r;
            if (c.shape.at.size() > 2) {  // the circle round it is enough: a ring too many does no harm
                Vec low = p, high = p;
                for (Vec v : c.shape.at) { low = {std::min(low.x, v.x), std::min(low.y, v.y)}; high = {std::max(high.x, v.x), std::max(high.y, v.y)}; }
                p = q = (low + high) * 0.5; r = length(high - low) / 2;
            }
            const double reach = r + widest;
            const int steps = 1 + int(length(q - p));
            for (int i = 0; i <= steps; i++) {
                const Vec at = p + (q - p) * (double(i) / steps);
                for (int y = int(std::floor(at.y - reach - 0.5)); y <= int(std::floor(at.y + reach + 0.5)); y++) for (int x = int(std::floor(at.x - reach - 0.5)); x <= int(std::floor(at.x + reach + 0.5)); x++)
                    for (auto [a, end] = near.equal_range(key(c.net, c.layer, x, y)); a != end; ++a) {
                        if (a->second == own[k]) continue;
                        const Ring& m = maybe[a->second];
                        const Vec d = q - p;
                        const double t = length(d) > 0 ? std::clamp(((m.at.x - p.x) * d.x + (m.at.y - p.y) * d.y) / (d.x * d.x + d.y * d.y), 0.0, 1.0) : 0;
                        if (length(p + d * t - m.at) < r + m.r - 1e-6) joined[a->second] = 1;
                    }
            }
        }
        size_t to = 0;
        for (size_t k = 0; k < b.copper.size(); k++) if (own[k] < 0 || joined[own[k]]) { if (to != k) b.copper[to] = std::move(b.copper[k]); to++; }
        b.copper.resize(to);
    }
    // Such copper can still lie over a track or a zone. KiCad calls that a short to no net; here it is said and left out.
    const auto bounds = [](const Shape& s) {
        Vec low = s.at[0], high = low;
        for (Vec v : s.at) { low = {std::min(low.x, v.x), std::min(low.y, v.y)}; high = {std::max(high.x, v.x), std::max(high.y, v.y)}; }
        return std::pair(low - Vec{s.r, s.r}, high + Vec{s.r, s.r});
    };
    Vec least{1e30, 1e30}, most{-1e30, -1e30};  // round all of it: most copper lies elsewhere
    for (const auto& [mine, name] : loose) if (!mine.shape.at.empty()) {
        const auto [low, high] = bounds(mine.shape);
        least = {std::min(least.x, low.x), std::min(least.y, low.y)}; most = {std::max(most.x, high.x), std::max(most.y, high.y)};
    }
    if (least.x < most.x) for (const Copper& c : b.copper) {
        if (!c.net) continue;
        const auto [from, to] = bounds(c.shape);
        if (from.x > most.x || from.y > most.y || to.x < least.x || to.y < least.y) continue;
        for (const auto& [mine, name] : loose) {
            if (mine.layer != c.layer || mine.shape.at.empty()) continue;
            const auto [low, high] = bounds(mine.shape);
            if (from.x > high.x || from.y > high.y || to.x < low.x || to.y < low.y) continue;
            const std::string says = "copper drawn in " + name + " lies on copper of " + b.nets[c.net] + ": it is left out";
            if (std::find(b.remarks.begin(), b.remarks.end(), says) == b.remarks.end() && overlap(mine.shape, c.shape)) b.remarks.push_back(says);
        }
    }
    std::map<int, std::vector<int>> one;
    for (int net = 0; net < int(tied.size()); net++) one[root(net)].push_back(net);
    std::erase_if(one, [](const auto& q) { return q.second.size() == 1; });
    for (const auto& [first, nets] : one) {
        std::string all;
        for (int net : nets) all += (all.empty() ? "" : "+") + b.nets[net];
        b.remarks.push_back("a net tie joins " + all + ": they are one net here");
        b.nets[first] = all;
    }
    if (!one.empty()) {
        for (Copper& c : b.copper) c.net = root(c.net);
        for (Pad& p : b.pads) p.net = root(p.net);
        for (Via& v : b.vias) v.net = root(v.net);
        for (Board::Doubt& d : b.doubts) for (int& net : d.nets) net = root(net);
    }
    const auto many = [](int n, const std::string& one, const std::string& more) { return std::to_string(n) + (n == 1 ? one : more); };
    for (const auto& [name, n] : nowhere) b.remarks.push_back(many(n, " track is left out: it lies", " tracks are left out: they lie") + " on " + name + ", which this board doesn't have");
    for (const auto& [number, n] : strange) b.remarks.push_back(many(n, " thing is", " things are") + " on net " + std::to_string(number) + ", which this board doesn't list: " + (n == 1 ? "it counts" : "they count") + " as copper on no net");
    for (const Via& v : b.vias) for (const Shape& q : b.bare_holes) if (const Vec d = q.at[1] - q.at[0], u = v.at - q.at[0]; length(u - d * (length(d) > 0 ? std::clamp((u.x * d.x + u.y * d.y) / (d.x * d.x + d.y * d.y), 0.0, 1.0) : 0)) + v.r <= q.r + 1e-9) {
        char t[60];
        snprintf(t, sizeof t, "the via at %.6g %.6g lies in", v.at.x, v.at.y);
        b.remarks.push_back(std::string(t) + " a hole without copper on its wall: it joins nothing");
    }
    if (doubled) b.remarks.push_back(many(doubled, " via lies on another just like it: it counts", " vias lie on others just like them: they count") + " once");
    if (left_out) b.remarks.push_back(std::to_string(left_out) + " texts or other things drawn on copper layers are left out: they are on no net");
    for (const auto& [net, n] : zones_of) if (n[0] && !n[1]) b.doubts.push_back({{root(net)}, (n[0] == 1 ? "the only copper zone of " : "none of the " + std::to_string(n[0]) + " copper zones of ") + b.nets[size_t(root(net))] + (n[0] == 1 ? " holds no copper" : " holds copper") + ": press B in KiCad's board editor and save"});
    for (const auto& [net, n] : off_board) if (net > 0) b.doubts.push_back({{root(net)}, many(n, " track of ", " tracks of ") + b.nets[size_t(root(net))] + (n == 1 ? " lies" : " lie") + " on a layer that this board doesn't have"});
    if (unfilled && !filled) refuse("the copper zones aren't filled: press B in KiCad's board editor and save");
    if (unfilled) b.remarks.push_back(std::to_string(unfilled) + " of " + std::to_string(unfilled + filled) + " copper zones hold no copper: if that is wrong, press B in KiCad's board editor and save");
    return b;
}
