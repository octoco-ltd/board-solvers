// why.cpp: does it name what takes the voltage, and is there really nothing that helps more? Against squares, and against trying everything.
//   why            all cases, one line each: name | cells | error | what it says | ms | remark
#include "../src/dc/why.hpp"
#include <chrono>
#include <random>

struct Case {
    Board b;
    std::vector<Terminal> pins;
    std::vector<double> amps;
    explicit Case(int layers) {
        for (int i = 0; i < layers; i++) { b.layers.push_back("L" + std::to_string(i + 1)); b.thick.push_back(0.035); if (i) b.gap.push_back(1.5 / (layers - 1)); }
        b.nets = {"", "N"};
    }
    void copper(Shape s, int layer) { b.copper.push_back({1, layer, std::move(s)}); }
    void track(Vec from, Vec to, double wide, int layer) { copper({{from, to}, wide / 2}, layer); }
    void via(Vec at, double drill = 0.3) {
        b.vias.push_back({1, 0, int(b.layers.size()) - 1, at, drill / 2});
        for (int l = 0; l < int(b.layers.size()); l++) copper({{at, at}, drill / 2 + 0.15}, l);
    }
    void pin(Vec at, double wide, double a, int layer) {
        Shape s = kicad::polygon({at + Vec{-wide / 2, -wide / 2}, at + Vec{wide / 2, -wide / 2}, at + Vec{wide / 2, wide / 2}, at + Vec{-wide / 2, wide / 2}});
        copper(s, layer);
        const std::string name = "P." + std::to_string(pins.size() + 1);
        b.pads.push_back({name, 1, false, {layer}, {std::move(s)}, false, {}});
        pins.push_back({name, {int(b.pads.size()) - 1}});
        amps.push_back(a);
    }
};
static double ms(std::chrono::steady_clock::time_point a) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); }

// Two long tracks of their own width on two layers, and a via between them: each takes its length over its width, and the via at least its wall.
static void row() {
    const auto start = std::chrono::steady_clock::now();
    double worst = 0;
    std::string where;
    for (const auto& [w1, w2] : {std::pair{0.2, 0.5}, {0.15, 0.15}, {1.0, 0.25}}) {
        Case c(2);
        const Vec a{10, 10}, m{30, 10}, z{30, 34};
        c.track(a, m, w1, 0); c.track(m, z, w2, 1); c.via(m);
        c.pin(a, w1, 2, 0); c.pin(z, w2, -2, 1);
        const Why y = why(c.b, {1, c.pins, c.amps, between(c.pins.size(), 1, 0)});
        const double square = 2 / (5.8e4 * 0.035);  // volts at 2 A
        // a pad as wide as its track, on its end: from its middle on it is a track, but a third of that half counts for the pad
        const double half = 0.3, right[2] = {(20 - half - w1 / 2) / w1 * square, (24 - half - w2 / 2) / w2 * square};  // from the pad's edge to the ring of the via
        for (int i : {0, 1}) for (const Cause& q : y.causes) if (q.what.kind == Thing::track && q.what.layer == i) {
            const double off = std::abs(std::abs(q.volts) - right[i]) / std::abs(y.volts);
            if (off > worst) { worst = off; char t[100]; snprintf(t, sizeof t, "%.2f and %.2f wide, track %d: %.5f V, right %.5f", w1, w2, i + 1, std::abs(q.volts), right[i]); where = t; }
        }
    }
    // a pad ends a track, whatever its shape: square, round, or with round corners
    for (int shape : {0, 1, 2}) {
        Case c(1);
        const Vec a{10, 10}, m{22, 10}, z{30, 10};
        c.track(a, m, 0.3, 0); c.track(m, z, 0.3, 0);
        c.pin(a, 0.3, 2, 0); c.pin(z, 0.3, -2, 0);
        std::vector<Shape> s;
        if (shape == 0) s = {kicad::polygon({m + Vec{-.4, -.4}, m + Vec{.4, -.4}, m + Vec{.4, .4}, m + Vec{-.4, .4}})};
        if (shape == 1) s = {{{m, m}, 0.4}};
        if (shape == 2) {
            const Vec q[4] = {m + Vec{-.3, -.3}, m + Vec{.3, -.3}, m + Vec{.3, .3}, m + Vec{-.3, .3}};
            s = {kicad::polygon({q[0], q[1], q[2], q[3]})};
            for (int i = 0; i < 4; i++) s.push_back({{q[i], q[(i + 1) % 4]}, 0.1});
        }
        for (const Shape& x : s) c.copper(x, 0);
        c.b.pads.push_back({"X.1", 1, false, {0}, s, false, {}});
        const Why y = why(c.b, {1, c.pins, c.amps, between(c.pins.size(), 1, 0)});
        int tracks = 0;
        for (const Cause& q : y.causes) if (q.what.kind == Thing::track) {
            tracks++;
            const double right = ((q.length > 10 ? 12 : 8) - 0.15 - 0.4) / 0.3 * 2 / (5.8e4 * 0.035), off = std::abs(std::abs(q.volts) - right) / std::abs(y.volts);
            if (off > worst) { worst = off; where = "a pad on the way, shape " + std::to_string(shape); }
        }
        if (tracks != 2) { worst = 1; where = std::to_string(tracks) + " tracks past a pad of shape " + std::to_string(shape) + ", not 2"; }
    }
    printf("what a row of tracks takes | 0 | %.2e | 0 | %.1f | %s\n", worst, ms(start), where.c_str());
}

// Short tracks and thin vias: a second via, against the same board with that via and its copper drawn by hand.
static void second() {
    const auto start = std::chrono::steady_clock::now();
    double worst = 0;
    std::string where = "none was named";
    int named = 0;
    for (double turn : {0., 30.}) for (double drill : {0.2, 0.3}) {
        const Vec a = kicad::turned({-1.6, 0}, turn) + Vec{20, 20}, m{20, 20}, z = kicad::turned({1.6, 0}, turn) + Vec{20, 20};
        const auto board = [&] {
            Case c(2);
            c.track(a, m, 0.3, 0); c.track(m, z, 0.3, 1); c.via(m, drill);
            c.pin(a, 0.3, 2, 0); c.pin(z, 0.3, -2, 1);
            return c;
        };
        const Case c = board();
        for (const Change& q : changes(c.b, {{1, c.pins, c.amps, between(c.pins.size(), 1, 0)}}, 8).best) if (q.how == Change::second_via) {
            Case by_hand = board();
            by_hand.via(q.at, drill);
            for (int l : {0, 1}) by_hand.track(m, q.at, drill + 0.3, l);
            const double right = answer(by_hand.b, 1, by_hand.pins, {by_hand.amps}).states[0].volts[1], before = answer(c.b, 1, c.pins, {c.amps}).states[0].volts[1];
            const double off = std::abs(q.volts - right) / std::abs(before);
            named++;
            if (off >= worst) { worst = off; char t[120]; snprintf(t, sizeof t, "drill %.1f, turned %.0f: it takes away %.0f%%", drill, turn, 100 * (1 - right / before)); where = t; }
        }
    }
    printf("a second via | 0 | %.2e | 0 | %.1f | %d of 4 named; worst: %s\n", named == 4 ? worst : 1, ms(start), named, where.c_str());
}

// Random nets of tracks, vias and filled areas on two layers: the best change that it names against every change there is.
static void everything() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(11);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, says = 0, promise = 0;
    int tried = 0, there = 0, nets = 0, outside = 0;
    std::string where;
    for (int k = 0; k < 20; k++) {
        Case c(k < 14 ? 2 : 3);
        if (k < 14) {
        // a ladder: two rails, one on each layer, with a via at every rung, a loop of tracks and here and there a filled area
        const int n = 3 + int(any(0, 3));
        std::vector<Vec> top, low;
        for (int i = 0; i < n; i++) { top.push_back({10 + 6.0 * i, 10 + any(-1, 1)}); low.push_back({10 + 6.0 * i, 16 + any(-1, 1)}); }
        for (int i = 0; i + 1 < n; i++) { c.track(top[i], top[i + 1], any(0.15, 0.8), 0); c.track(low[i], low[i + 1], any(0.15, 0.8), 1); }
        for (int i = 0; i < n; i++) if (i == 0 || i + 1 == n || any(0, 1) < 0.7) {
            const Vec m = top[i] + (low[i] - top[i]) * any(0.3, 0.7);
            c.track(top[i], m, any(0.15, 0.5), 0); c.track(m, low[i], any(0.15, 0.5), 1); c.via(m, any(0.2, 0.5));
        }
        if (k % 2) { const Vec m = low[1]; c.copper(kicad::polygon({m + Vec{-2, -1}, m + Vec{3, -1}, m + Vec{3, 2}, m + Vec{-2, 2}}), 1); }
        c.pin(top[0], 0.8, 2, 0);
        c.pin(low[n - 1], 0.8, -1.5, 1);
        c.pin(top[n - 1], 0.6, -0.5, 0);
        } else {  // one track and then two side by side: the first takes the most, but to widen one of the two takes away more
            const double wide = any(0.2, 0.4), first = any(0.4, 0.6);
            const Vec a{10, 10}, m{10 + first * any(0.27, 0.31) * 30 / wide, 10}, z = m + Vec{30, 0};
            c.track(a, m, first, 0);
            for (int l : {1, 2}) c.track(m, z, wide, l);
            for (Vec p : {m, z}) c.via(p, 0.8);
            c.pin(a, first, 2, 0);
            c.pin(z, 0.8, -2, 0);
        }
        const Changes best = changes(c.b, {{1, c.pins, c.amps, between(c.pins.size(), 1, 0)}}, 1, 0, 0.005, 1);  // one thread: it tries one at a time, and has to know when to stop
        if (best.best.empty()) { outside++; continue; }
        const double whole = std::abs(best.why.volts);
        // everything there is
        std::vector<Change> all;
        const std::vector<int> route = routes_of(c.b, 1);
        for (int i = 0; i < int(c.b.copper.size()); i++) if (const Shape& s = c.b.copper[i].shape; s.at.size() == 2 && length(s.at[1] - s.at[0]) > 0 && route[i] == i) all.push_back({Change::twice_as_wide, {1, {Thing::track, i, c.b.copper[i].layer}}});
        for (int i = 0; i < int(c.b.vias.size()); i++) { all.push_back({Change::second_via, {1, {Thing::via, i, 0}}}); beside(c.b, 1, Places(c.b, 1), all.back()); }
        for (int l = 0; l < int(c.b.layers.size()); l++) all.push_back({Change::twice_the_copper, {1, {Thing::area, -1, l}}});
        Team team(6);
        team.run(int(all.size()), [&](int i) {
            const Answer a = answer(changed(c.b, all[i]), 1, c.pins, {c.amps});
            all[i].volts = std::abs(a.states[0].volts[1]);
        });
        const Change& right = *std::min_element(all.begin(), all.end(), [](const Change& x, const Change& y) { return x.volts < y.volts; });
        const double off = (std::abs(best.best[0].volts) - right.volts) / whole;  // how much more the best one would have taken away
        nets++; tried += best.tried; there += int(all.size()); says = std::max(says, best.best[0].off / whole);
        outside += off > best.best[0].off / whole;
        promise = std::max(promise, right.volts / whole);
        if (off > worst) { worst = off; where = "net " + std::to_string(k); }
    }
    printf("nothing helps more | 0 | %.2e | %.2e | %.1f | %d nets; outside what they say: %d; it tried %d of the %d changes there are; the best leaves at most %.0f%%; %s\n", worst, says, ms(start), nets, outside, tried, there, 100 * promise, where.c_str());
}

// Three tracks that meet, and the volts between the ends of two of them: the current along the first draws one way, along the second the other.
// To make one wider helps until the volts pass zero, and past it can leave more than there was. By squares, for every such net, which changes help and which most.
static void through_zero() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    int nets = 0, wrong = 0, turned = 0;
    double worst = 0;
    std::string where;
    for (int k = 0; k < 40; k++) {
        Case c(1);
        const Vec a{10, 10}, m{30, 10}, z{50, 10}, y{30, 40};
        const double w1 = any(0.2, 0.6), w2 = any(0.2, 0.6), one = any(0.3, 2), two = any(0.3, 2);
        c.track(a, m, w1, 0); c.track(m, z, w2, 0); c.track(m, y, 0.3, 0);
        c.pin(a, w1, one, 0); c.pin(z, w2, two, 0); c.pin(y, 0.3, -one - two, 0);
        const double square = 1 / (5.8e4 * 0.035), first = 20 / w1 * one * square, second = 20 / w2 * two * square, now = second - first;  // the ends where they meet and at the pads: under 2% of each, left out
        // twice as wide leaves half of its part. Thicker copper halves all of it
        const double left[3] = {second - first / 2, second / 2 - first, now / 2};
        const double part = std::max(first, second);
        if (std::abs(std::abs(left[0]) - std::abs(now)) < 0.05 * part || std::abs(std::abs(left[1]) - std::abs(now)) < 0.05 * part) continue;  // too near to tell by squares
        nets++;
        const Changes says = changes(c.b, {{1, c.pins, c.amps, between(c.pins.size(), 1, 0)}}, 8);
        turned += left[0] * now < 0 || left[1] * now < 0;
        int help = 1, named = 0;
        for (int i : {0, 1}) help += std::abs(left[i]) < std::abs(now);
        double before = 0;
        std::string bad;
        for (const Change& q : says.best) {
            if (q.how == Change::twice_as_wide && q.cause.to.y > 11) continue;  // the third carries no part of it
            named++;
            const double right = q.how == Change::twice_the_copper ? left[2] : left[q.cause.spot.x > 30];
            worst = std::max(worst, std::abs(q.volts - right) / part);
            if (std::abs(q.volts) > std::abs(now) * 1.02) bad = "names one that makes it larger";
            if (std::abs(q.volts) < before - 1e-12) bad = "the best isn't first";
            before = std::abs(q.volts);
        }
        if (named != help) bad = "names " + std::to_string(named) + " that help, there are " + std::to_string(help);
        if (!bad.empty()) { wrong++; where = "net " + std::to_string(k) + ": " + bad; }
    }
    printf("volts that pass zero | 0 | %.2e | 0 | %.1f | %d nets, wrong: %d; %d where a change turns them round; %s\n", wrong ? 1 : worst, ms(start), nets, wrong, turned, where.c_str());
}

// Twice the copper on a layer: what lies between the layers stays as thick as it is, so the middles of the layers move apart and the walls of the vias get longer.
static void thicker() {
    const auto start = std::chrono::steady_clock::now();
    double worst = 0;
    int named = 0;
    std::string where = "none was named";
    for (double copper : {0.035, 0.07, 0.105}) for (double between_them : {0.1, 0.3}) {
        const auto board = [&](int twice) {
            Case c(3);
            const double t[3] = {copper * (twice == 0 ? 2 : 1), copper * (twice == 1 ? 2 : 1), copper * (twice == 2 ? 2 : 1)};
            c.b.thick = {t[0], t[1], t[2]};
            c.b.gap = {between_them + (t[0] + t[1]) / 2, between_them + (t[1] + t[2]) / 2};
            const Vec a{10, 10}, m{11.2, 10}, z{12.4, 10};
            c.track(a, m, 0.5, 0); c.track(m, z, 0.5, 2); c.via(m, 0.2);
            c.pin(a, 0.5, 3, 0); c.pin(z, 0.5, -3, 2);
            return c;
        };
        const Case c = board(-1);
        const double before = std::abs(answer(c.b, 1, c.pins, {c.amps}, 0, 1e-3).states[0].volts[1]);
        for (const Change& q : changes(c.b, {{1, c.pins, c.amps, between(c.pins.size(), 1, 0)}}, 9, 0, 1e-3).best) if (q.how == Change::twice_the_copper) {
            const Case by_hand = board(q.cause.what.layer);
            const double right = answer(by_hand.b, 1, by_hand.pins, {by_hand.amps}, 0, 1e-3).states[0].volts[1], off = std::abs(q.volts - right) / before;
            named++;
            if (off >= worst) { worst = off; char t[120]; snprintf(t, sizeof t, "%.3f mm of copper, %.1f mm between the layers, twice on layer %d", copper, between_them, q.cause.what.layer + 1); where = t; }
        }
    }
    printf("twice the copper | 0 | %.2e | 0 | %.1f | %d named; worst: %s\n", named >= 12 ? worst : 1, ms(start), named, where.c_str());
}

static Vec b_via(const Board& b, const Change& q) { return b.vias[size_t(q.cause.what.index)].at; }

// Vias among other holes and other nets' copper: a second one needs 0.2 mm from hole to hole, and shouldn't lie on another net's track while there is a place where it doesn't.
static void room() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(8);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    int named = 0, holes = 0, crossed = 0, silent = 0, cut = 0;
    double least = 1e30;
    for (int k = 0; k < 60; k++) {
        Case c(2);
        c.b.nets.push_back("M");
        const Vec a{17, 20}, m{20, 20}, z{23, 20};
        c.track(a, m, 0.6, 0); c.track(m, z, 0.6, 1); c.via(m, 0.2);
        c.pin(a, 0.6, 2, 0); c.pin(z, 0.6, -2, 1);
        struct Hole { Vec a, b; double r; };
        std::vector<Hole> drilled{{m, m, 0.1}};
        const auto apart = [](const Hole& x, Vec p) { const Vec d = x.b - x.a, v = p - x.a; const double q = d.x * d.x + d.y * d.y, t = q > 0 ? std::clamp((v.x * d.x + v.y * d.y) / q, 0.0, 1.0) : 0; return length(v - d * t) - x.r; };
        // all round it at 0.45 to 0.8 mm: vias of its own net and of another, legs in round and long holes, holes without copper
        const int n = 3 + int(any(0, 5));
        for (int i = 0; i < n; i++) {
            const double turn = 2 * std::acos(-1.0) * (i + any(-0.3, 0.3)) / n;
            const Vec p = m + Vec{std::cos(turn), std::sin(turn)} * any(0.45, 0.8);
            const int kind = int(any(0, 4));
            const int net = any(0, 1) < 0.5 ? 1 : 2;
            if (kind == 0) { c.b.vias.push_back({net, 0, 1, p, 0.1}); for (int l : {0, 1}) c.b.copper.push_back({net, l, {{p, p}, 0.2}}); drilled.push_back({p, p, 0.1}); }
            else if (kind == 3) { c.b.bare_holes.push_back({{p, p}, 0.15}); drilled.push_back({p, p, 0.15}); }
            else {
                const Vec q = kind == 1 ? p : p + (p - m) * 0.8;
                const Shape ring{{p, q}, 0.22};
                for (int l : {0, 1}) c.b.copper.push_back({net, l, ring});
                c.b.pads.push_back({"H" + std::to_string(i) + ".1", net, false, {0, 1}, {ring}, true, {{p, q}, 0.12}});
                drilled.push_back({p, q, 0.12});
            }
        }
        std::vector<Hole> theirs;  // tracks of the other net past it, on the one side
        if (k % 2) { const double turn = any(0, 360); const Vec u = m + kicad::turned({-3, 0.75}, turn), v = m + kicad::turned({3, 0.75}, turn); c.b.copper.push_back({2, int(k / 2) % 2, {{u, v}, 0.1}}); theirs.push_back({u, v, 0.1}); }
        bool has = false;
        for (const Change& q : changes(c.b, {{1, c.pins, c.amps, between(c.pins.size(), 1, 0)}}, 9).best) if (q.how == Change::second_via && length(b_via(c.b, q) - m) < 1e-9) {
            has = true;
            named++;
            double near = 1e30, side = 1e30;
            for (const Hole& h : drilled) near = std::min(near, apart(h, q.at) - 0.1);
            for (const Hole& h : theirs) side = std::min(side, apart(h, q.at) - q.ring);
            least = std::min(least, near);
            // the copper from the one to the other: no hole and no track of the other net may lie on it
            bool over = false;
            for (const Hole& h : drilled) if (length(h.a - m) > 1e-9 || length(h.b - m) > 1e-9) over |= kicad::overlap({{m, q.at}, q.wide / 2}, {{h.a, h.b}, h.r});
            for (const Hole& h : theirs) over |= kicad::overlap({{m, q.at}, q.wide / 2}, {{h.a, h.b}, h.r});
            over |= !(q.wide >= 0.2 - 1e-9);  // and it is no thread
            cut += over;
            holes += near < 0.2 - 1e-9;
            crossed += side < 0.1 - 1e-9;
        }
        silent += !has;
    }
    printf("room for a second via | 0 | %.2e | 0 | %.1f | %d of 60 named; nearer than 0.2 mm to a hole: %d, the nearest %.3f; on another net's track: %d; copper to it over a hole or another net: %d\n", holes || crossed || cut || silent > 6 ? 1. : 0., ms(start), named, holes, least, crossed, cut);
}

int main() { row(); second(); everything(); through_zero(); thicker(); room(); }
