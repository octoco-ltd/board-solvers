// caption.hpp: the words on a still: what it says in large, what matters with a number that is found again on the board, names, the scale, and what answered. Every number comes from the page, none is worked out here.
//
//   const Plan plan = planned(scene, wish, words, 2400, 1350);      where things go: what the eye has to leave free
//   const std::vector<Said> marks = caption(image, scene, space, view, plan, words, letters);
#pragma once
#include "letters.hpp"
#include "space.hpp"

// What is said, and in which words
struct Words {
    std::string title, value, note, sure, tone = "plain";  // value: in large under the title, where the title alone has no number
    std::vector<Scene::Look> looks;                         // what to mark on the board, and to list
    bool list = true;
    bool none = false;                                      // no words at all
};
// Where things go. All lengths in points of a page that is 1200 wide (600 if it is higher than wide), times `k`
struct Plan {
    double k;
    bool tall;
    View::Room room;
    double column, line;      // how wide the column of words is, and the height of a line of the list
    double title = 46;
    size_t rows = 0;          // of the list that fit
    double list = 0, curve = 0;  // where they begin; 0: no curve
};
struct Letter { Letters thin, strong; };

namespace on_still {
inline Colour tone(const std::string& t) { return t == "bad" ? kBad : t == "unsure" ? kUnsure : t == "better" ? kBetter : kInk; }
// Spaces that a line should not break at: before a unit, and between a number and what it belongs to
inline std::string held(std::string t) {
    for (const char* unit : {" V", " mV", " µV", " Ω", " mΩ", " kΩ", " µΩ", " A", " mA", " A/mm²", " mm", " to "}) for (size_t i = 0; (i = t.find(unit, i)) != std::string::npos; i += 2) {
        const size_t end = i + std::string(unit).size();
        if (std::string(unit) == " to " || end == t.size() || t[end] == ' ' || t[end] == ',' || t[end] == ';') t.replace(i, 1, "\xC2\xA0");
    }
    return t;
}
}  // namespace on_still

inline Plan planned(const Scene& s, const Words& words, const Letter& a, int wide, int tall) {
    Plan p{};
    p.tall = wide < 1.15 * tall;
    p.k = p.tall ? wide / 600. : std::min(wide / 1200., tall / 560.);
    const double w = wide / p.k, h = tall / p.k;
    if (words.none) { const double m = 0.05 * std::min(wide, tall); p.room = {m, m, m, m}; return p; }
    p.column = p.tall ? w - 72 : 330; p.line = 35;
    p.title = p.tall ? 44 : 46;
    while (p.title > 26 && a.thin.lines(on_still::held(words.title), p.title, p.column).size() > 2) p.title -= 2;
    const double head = 78 + p.title * 1.06 * double(a.thin.lines(on_still::held(words.title), p.title, p.column).size()) + (words.value.empty() ? 0 : p.title * 1.06) + 21 * double(a.strong.lines(on_still::held(words.note), 16, p.column).size()) + (words.sure.empty() ? 0 : 20);
    const bool curve = s.curve.size() > 1;
    if (p.tall) {
        // Under each other: title, board, scale, list
        p.rows = words.list ? std::min<size_t>(words.looks.size(), h > 900 ? 6 : 4) : 0;
        const double below = 46 + double(p.rows) * p.line + (p.rows ? 14 : 0) + (curve ? 104 : 0) + 62;
        p.room = {30 * p.k, 30 * p.k, (head + 34) * p.k, (below + 6) * p.k};
        p.curve = curve ? h - below + 62 : 0;
        p.list = h - 46 - double(p.rows) * p.line;
    } else {
        p.list = head + 20;
        const double foot = h - 62 - (curve ? 120 : 0);
        p.rows = words.list ? std::min({words.looks.size(), size_t(8), size_t(std::max(0., (foot - p.list) / p.line))}) : 0;
        p.curve = curve ? foot + 14 : 0;
        p.room = {(40 + p.column + 62) * p.k, 48 * p.k, 46 * p.k, 92 * p.k};
    }
    return p;
}

struct Said { size_t number; Scene::Look look; std::optional<Vec> at; };  // at: in points of the picture

inline std::vector<Said> caption(Image& to, const Scene& s, const Space& space, const View& v, const Plan& p, const Words& words, const Letter& a) {
    using namespace on_still;
    const double k = p.k, w = to.wide / k, h = to.tall / k;
    const bool volts = space.wanted().volts;
    const auto text = [&](const Letters& l, const std::string& t, double x, double y, double size, Colour c, double alpha = 1) { l.draw(to, t, Vec{x, y} * k, size * k, c, alpha); };
    const auto right = [&](const Letters& l, const std::string& t, double x, double y, double size, Colour c, double alpha = 1) { text(l, t, x - l.wide(t, size), y, size, c, alpha); };
    const auto rule = [&](double x0, double y, double x1, double alpha) { to.line(Vec{x0, y} * k, Vec{x1, y} * k, std::max(1., 0.8 * k), {0.55, 0.64, 0.76}, alpha); };
    // On the board itself a name needs some dark round it
    const auto name = [&](const Letters& l, const std::string& t, Vec m, double size, Colour c, double alpha) {
        const double half = l.wide(t, size * k) / 2;
        for (int i = 0; i < 12; i++) { const double turn = i * std::numbers::pi / 6; l.draw(to, t, m + Vec{std::cos(turn) * 1.7 * k - half, std::sin(turn) * 1.7 * k + size * k * 0.35}, size * k, kGround, 0.22 * alpha); }
        l.draw(to, t, m + Vec{-half, size * k * 0.35}, size * k, c, alpha);
    };
    std::vector<Said> said;
    const auto spot = [&](const Scene::Look& l) { return v.spot(*l.at, space.height[size_t(l.layer)]).at; };
    const size_t most = words.list && !words.none ? p.rows : words.looks.size();
    for (size_t i = 0; i < std::min(most, words.looks.size()); i++) { const Scene::Look& l = words.looks[i]; said.push_back({i + 1, l, l.at ? std::optional(spot(l)) : std::nullopt}); }

    // Behind the words it gets dark, where a close look fills all of the picture
    if (!words.none) {
        const double edge = p.tall ? p.room.top : p.room.left, soft = 190 * k;
        for (int y = 0; y < to.tall; y++) for (int x = 0; x < to.wide; x++) {
            const double in = p.tall ? std::max((edge + soft * 0.3 - y) / soft, (y - to.tall + p.room.bottom + soft * 0.3) / soft) : std::max((edge + soft * 0.35 - x) / soft, (y - to.tall + p.room.bottom + soft * 0.1) / soft);
            if (const double t = std::clamp(in, 0., 1.); t > 0) Image::over(to(x, y), kGround, 0.9 * t * t * (3 - 2 * t));
        }
    }

    // Names of parts, those asked about first; rings and numbers before them
    struct Taken { Vec at; double w, h; };
    std::vector<Taken> taken;
    const auto clash = [&](Vec m, double x, double y) { return std::any_of(taken.begin(), taken.end(), [&](const Taken& t) { return std::abs(t.at.x - m.x) < t.w + x && std::abs(t.at.y - m.y) < t.h + y; }); };
    const auto seen = [&](Vec m) { return words.none ? m.x > 0 && m.y > 0 && m.x < to.wide && m.y < to.tall : m.x > (p.tall ? 0 : p.room.left - 50 * k) && m.x < to.wide - 8 * k && m.y > (p.tall ? p.room.top - 30 * k : 8 * k) && m.y < to.tall - p.room.bottom + 10 * k; };
    std::vector<std::pair<Vec, const Said*>> pills;
    if (!words.none) for (const Said& q : said) if (q.at) {
        const bool alone = !words.list;
        const std::string t = alone ? q.look.value : std::to_string(q.number);
        const Letters& l = alone ? a.thin : a.strong;
        const double size = alone ? 24 : 13, x = alone ? l.wide(t, size) / 2 + 15 : 11.5, y = alone ? 19 : 11.5;
        const Colour c = tone(q.look.tone);
        Vec m = *q.at - Vec{0, (alone ? 62 : 31) * k};
        for (int n = 0; n < 10 && clash(m, (x + 2) * k, (y + 2) * k); n++) m.y -= 27 * k;
        taken.push_back({m, x * k, y * k});
        const double ring = (alone ? 9 : 3.6) * k;
        to.line(*q.at - Vec{0, ring}, m + Vec{0, (y + 1) * k}, 1.3 * k, c, alone ? 1 : 0.7);
        to.ring(*q.at, ring, 1.5 * k, c, alone ? 1 : 0.85);
        pills.push_back({m, &q});
    }
    for (const auto& [m, one] : pills) {  // over all lines that lead to them
        const Said& q = *one;
        const bool alone = !words.list;
        const std::string t = alone ? q.look.value : std::to_string(q.number);
        const Letters& l = alone ? a.thin : a.strong;
        const double size = alone ? 24 : 13, x = alone ? l.wide(t, size) / 2 + 15 : 11.5, y = alone ? 19 : 11.5;
        const Colour c = tone(q.look.tone);
        if (alone) { to.ring(*q.at, 20 * k, 1.2 * k, c, 0.35); to.pill(m, 2 * x * k, 2 * y * k, y * k, c, 1); text(l, t, m.x / k - l.wide(t, size) / 2, m.y / k + size * 0.35, size, kGround); }
        else { to.pill(m, 2 * x * k, 2 * y * k, y * k, kGround, 0.94); to.pill(m, 2 * x * k, 2 * y * k, y * k, c, q.look.tone == "plain" ? 0.45 : 1, 1.3 * k); text(l, t, m.x / k - l.wide(t, size) / 2, m.y / k + size * 0.36, size, c); }
    }
    if (!words.none) for (const bool asked : {true, false}) for (const Scene::Part& q : s.parts) if (q.asked == asked) {
        const size_t l = q.back ? s.layers.size() - 1 : 0;
        const double per = v.points(v.distance), r = std::min(length(q.box[1] - q.box[0]), length(q.box[2] - q.box[1]));
        if (space.there[l] < 0.25 || (!asked && r * per < 56 * k)) continue;
        const Vec m = v.spot((q.box[0] + q.box[2]) * 0.5, space.height[l] + (asked && space.wanted().apart ? space.tall(q) : 0)).at;
        const Letters& f = a.strong;
        const double size = asked ? 15 : 12.5, half = f.wide(q.name, size * k) / 2;
        if (!seen(m) || clash(m, half + 4 * k, 0.6 * size * k)) continue;
        taken.push_back({m, half, 0.5 * size * k});
        name(f, q.name, m, size, asked ? colour(0xdfeaf8) : kInkToo, asked ? 0.95 : 0.55);
    }
    if (words.none) return said;

    // Which layer is which: at the corner of each that is furthest to the left. From the top they lie on each other
    const auto corner = [&](size_t l) { Vec best{1e30, 0}; for (const auto& o : s.outline) for (Vec c : o) if (const Vec q = v.spot(c, space.height[l]).at; q.x < best.x) best = q; if (best.x > 1e29) for (Vec c : {space.low, Vec{space.high.x, space.low.y}, space.high, Vec{space.low.x, space.high.y}}) if (const Vec q = v.spot(c, space.height[l]).at; q.x < best.x) best = q; return best; };
    if (space.wanted().apart && s.layers.size() > 1) for (size_t l = 0; l < s.layers.size(); l++) {
        if (space.there[l] < 0.1) continue;
        const Vec c = corner(l);
        const double wide = a.strong.wide(s.layers[l].name, 14 * k), x = std::max(c.x - 10 * k - wide, (p.tall ? 12 * k : p.room.left - 56 * k));
        if (c.x > (p.tall ? 0 : p.room.left - 20 * k) && seen({std::max(c.x, p.room.left), c.y})) name(a.strong, s.layers[l].name, {x + wide / 2, c.y + 1}, 14, colour(0xc3cedb), 0.3 + 0.7 * space.there[l]);
    }

    // What it says
    const double x = p.tall ? 36 : 40;
    double y = 46;
    text(a.strong, s.board, x, y, 14, kInk);
    const std::string state = s.alternating() ? told::with(s.now_hertz(), "Hz") + (s.states.size() > 1 ? ", state " + s.state_name() : "") : s.states.size() > 1 ? "state " + s.state_name() : "direct current";
    text(a.strong, state, x + a.strong.wide(s.board + "  ", 14), y, 14, kInkToo);
    y += 14;
    for (const std::string& l : a.thin.even_lines(held(words.title), p.title, p.column)) text(a.thin, l, x - 1, y += p.title * 1.06, p.title, kInk);
    if (!words.value.empty()) text(a.thin, words.value, x - 1, y += p.title * 1.06, p.title, tone(words.tone));
    y += 8;
    for (const std::string& l : a.strong.even_lines(held(words.note), 16, p.column)) text(a.strong, l, x, y += 21, 16, kInkToo);
    if (!words.sure.empty()) text(a.strong, words.sure, x, y += 20, 13.5, kInkToo, 0.8);

    // What matters, by number
    if (p.rows) {
        double line = p.list;
        for (size_t i = 0; i < p.rows; i++, line += p.line) {
            const Scene::Look& l = words.looks[i];
            const Colour c = tone(l.tone);
            rule(x, line, x + p.column, 0.20);
            const double base = line + p.line * 0.66, room = p.column - 26 - a.thin.wide(l.value, 21) - 12;
            std::string t = l.title;
            if (a.strong.wide(t, 15) > room) { while (!t.empty() && a.strong.wide(t + "…", 15) > room) { t.pop_back(); while (!t.empty() && (uint8_t(t.back()) & 0xC0) == 0x80) t.pop_back(); } t += "…"; }
            text(a.strong, std::to_string(i + 1), x, base, 13, l.tone == "plain" ? kInkToo : c, l.tone == "plain" ? 0.7 : 1);
            text(a.strong, t, x + 26, base, 15, l.tone == "plain" ? colour(0xc3cad3) : kInk);
            right(a.thin, l.value, x + p.column, base + 1, 21, c);
        }
    }

    // What is seen over frequency, and where this picture stands on it
    if (p.curve > 0) {
        const double x0 = x + 4, x1 = x + p.column - 4, y0 = p.curve + 26, y1 = p.curve + 84, from = std::log(s.hertz.front()), to_ = std::log(s.hertz.back());
        double low = 1e300, high = 0;
        for (double q : s.curve) { low = std::min(low, q); high = std::max(high, q); }
        const auto at = [&](size_t i) { return Vec{x0 + (x1 - x0) * (std::log(s.hertz[i]) - from) / (to_ - from), high > low ? y1 - (y1 - y0) * std::log(s.curve[i] / low) / std::log(high / low) : (y0 + y1) / 2}; };
        const size_t now = size_t(s.state) % s.hertz.size();
        for (size_t i = 1; i < s.curve.size(); i++) to.line(at(i - 1) * k, at(i) * k, 1.6 * k, kInkToo, 0.9);
        for (size_t i = 0; i < s.curve.size(); i++) to.pill(at(i) * k, 5 * k, 5 * k, 2.5 * k, i == now ? kInk : kInkToo);
        const Vec n = at(now);
        to.line((n + Vec{0, 7}) * k, Vec{n.x, y1 + 6} * k, k, kInk, 0.45);
        to.pill(n * k, 11 * k, 11 * k, 5.5 * k, kFlows[4]);
        const std::string t = told::with(s.curve[now], "Ω");
        const double half = a.strong.wide(t, 14) / 2;
        text(a.strong, t, std::clamp(n.x - half, x0, x1 - 2 * half), n.y - 12, 14, kInk);
        const std::string first = told::with(s.hertz.front(), "Hz"), last = told::with(s.hertz.back(), "Hz");
        text(a.strong, first, x0, y1 + 21, 12.5, kInkToo); right(a.strong, last, x1, y1 + 21, 12.5, kInkToo);
    }

    // The scale
    const double s0 = p.tall ? 36 : p.room.left / k - 20, s1 = p.tall ? w - 36 : w - 40, sy = p.tall ? h - p.room.bottom / k + 22 : h - 54;
    for (int i = int(s0 * k); i < int(s1 * k); i++) { const Colour c = on(volts ? kVolts : kFlows, (i + 0.5 - s0 * k) / ((s1 - s0) * k)); for (int j = int(sy * k); j < int((sy + 5) * k); j++) if (i >= 0 && i < to.wide && j >= 0 && j < to.tall) to(i, j) = {float(c.r), float(c.g), float(c.b), 1}; }
    const auto tick = [&](double part, const std::string& t) { const double at = s0 + (s1 - s0) * part, half = a.strong.wide(t, 13) / 2; text(a.strong, t, std::clamp(at - half, s0, s1 - 2 * half), sy + 22, 13, kInkToo); };
    if (volts) { tick(0, "0"); tick(0.5, told::with(space.top / 2, "V")); tick(1, told::with(space.top, "V") + " voltage drop"); }
    else { const auto flows = [&](double v) { return s.alternating() ? told::with(v, "A/mm") : told::plain(v) + " A/mm²"; }; tick(0, "0"); tick(0.5, flows(space.top / 4)); tick(1, flows(space.top) + " and above"); }

    // What answered. And from the top: how long a few mm are
    const double foot = h - 18;
    text(a.strong, s.by, x, foot, 11.5, kInkToo, 0.62);
    if (!space.wanted().apart) {
        const double per = v.points(v.distance) / k;
        double mm = 1;
        for (double m : {2., 5., 10., 20., 50., 100.}) if (m * per < 130) mm = m;
        const double x0 = s0, x1 = x0 + mm * per;
        to.line(Vec{x0, foot - 4} * k, Vec{x1, foot - 4} * k, 1.4 * k, kInkToo, 0.8);
        for (double e : {x0, x1}) to.line(Vec{e, foot - 8} * k, Vec{e, foot} * k, 1.4 * k, kInkToo, 0.8);
        text(a.strong, printed("%g", mm) + " mm", x1 + 8, foot, 12, kInkToo);
    }
    return said;
}
