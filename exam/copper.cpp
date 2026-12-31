// copper.cpp: is the resistance of a piece of copper right? Shapes whose resistance a formula gives.
//   copper      one line for each: "name | cells | relative error | how far off it says it can be | ms | remark"
// All of it in "squares": resistance times the sheet's conductance.
#include "../src/dc/copper.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <string>

static const double pi = std::acos(-1.0);

static Shape box(Vec middle, double degrees, double x0, double y0, double x1, double y1) {
    std::vector<Vec> p;
    for (Vec q : {Vec{x0, y0}, Vec{x1, y0}, Vec{x1, y1}, Vec{x0, y1}}) p.push_back(middle + kicad::turned(q, degrees));
    return kicad::polygon(p);
}

// Only the cases whose names were given, or all.
static std::vector<std::string> only;
static bool asked(const std::string& name) { return only.empty() || std::any_of(only.begin(), only.end(), [&](const std::string& o) { return o.starts_with(name); }); }

struct Case {
    Board b;
    std::vector<Terminal> pins;
    explicit Case(int layers = 1) {
        for (int i = 0; i < layers; i++) { b.layers.push_back("layer " + std::to_string(i)); b.thick.push_back(0.035); if (i) b.gap.push_back(1.5); }
        b.nets = {"", "N"};
    }
    void copper(Shape s, int layer = 0) { b.copper.push_back({1, layer, std::move(s)}); }
    void pin(std::vector<Shape> s, int layer = 0) {
        for (const Shape& x : s) copper(x, layer);
        const std::string name = "P" + std::to_string(pins.size() + 1);
        pins.push_back({name, {int(b.pads.size())}});
        b.pads.push_back({name, 1, false, {layer}, std::move(s), false, {}});
    }
    // Resistance from the first pin to the second, in squares, as everybody gets it. It starts with cells twice this size.
    double squares(double cell, int* cells = nullptr, double* off = nullptr, double certain = 0.005) const {
        const Answer a = answer(b, 1, pins, {{1, -1}}, 2 * cell, certain);
        if (cells) *cells = a.cells;
        if (off) *off = a.off[0];
        return -a.states[0].volts[1] * 5.8e4 * 0.035;
    }
    void check(const char* name, double exact, double cell, const char* remark = "") const {
        if (!asked(name)) return;
        const auto t = std::chrono::steady_clock::now();
        int n = 0;
        double off = 0;
        try {
            const double r = squares(cell, &n, &off);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
            printf("%s, cells of %g | %d | %.2e | %.2e | %.1f | %.5f squares, exact %.5f. %s\n", name, cell, n, std::abs(r / exact - 1), off, ms, r, exact, remark);
        } catch (const std::exception& e) { printf("%s, cells of %g | %d | inf | 0 | 0 | %s\n", name, cell, n, e.what()); }
    }
};

// Current enters evenly along a pad of length p at each end, so each pad counts for a third of its length.
static void strip(double degrees, double width, double cell) {
    const double l = 12, p = 1;
    Case c;
    const Vec m{20.013, 17.007};
    c.copper(box(m, degrees, -l / 2, -width / 2, l / 2, width / 2));
    c.pin({box(m, degrees, -l / 2, -width / 2, -l / 2 + p, width / 2)});
    c.pin({box(m, degrees, l / 2 - p, -width / 2, l / 2, width / 2)});
    char name[80];
    snprintf(name, sizeof name, "strip %g wide at %g degrees", width, degrees);
    c.check(name, (l - 2 * p + 2 * p / 3) / width, cell);
}

// Straight tracks at every slope. Those that are a nanometre off level are the trap: boards that were drawn in another
// program have them, and then a track's width must not be rounded to whole scan lines.
static void strips() {
    std::mt19937 dice(7);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0;
    int cells = 0, outside = 0, count = 0;
    std::string where;
    const auto t = std::chrono::steady_clock::now();
    for (double degrees : {0., 5e-6, 1e-4, 0.01, 0.03, 0.1, 0.3, 1., 2., 4., 7., 12., 20., 33., 45., 60., 80., 89.99, 90.}) for (int k = 0; k < 20; k++) {
        const double width = any(0.08, 0.4), l = 14, p = 1, cell = any(0.05, 0.2);
        Case c;
        const Vec m{20 + any(0, 1), 17 + any(0, 1)};
        const double a = degrees * pi / 180;
        const Vec d = Vec{std::cos(a), -std::sin(a)} * (l / 2);  // y points down
        c.copper({{m - d, m + d}, width / 2});
        c.pin({box(m, degrees, -l / 2, -width / 2, -l / 2 + p, width / 2)});
        c.pin({box(m, degrees, l / 2 - p, -width / 2, l / 2, width / 2)});
        int n = 0;
        double off = 0;
        double wrong = 1;  // also when it says that it can't
        try { wrong = std::abs(c.squares(cell, &n, &off) / ((l - 2 * p + 2 * p / 3) / width) - 1); } catch (const std::exception&) {}
        if (getenv("EACH")) printf("%g\t%.4f\t%.4f\t%.3e\t%.3e\n", degrees, width, cell, wrong, off);
        cells += n; count++; outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; char q[120]; snprintf(q, sizeof q, "%g wide at %g degrees, cells of %.3f", width, degrees, cell); where = q; }
    }
    printf("straight tracks | %d | %.2e | %.2e | %.1f | %d tracks, worst: %s; outside what it says: %d\n", cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), count, where.c_str(), outside);
}

// Tracks that go to and fro, turned at random, with any cell to start with up to the largest the program takes by itself. A turn
// tighter than a cell is the trap: seen in cells the two legs meet too early, and nothing in the cells shows it.
static void meanders() {
    std::mt19937 dice(11);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0;
    int cells = 0, outside = 0, count = 0;
    std::string where;
    const auto t = std::chrono::steady_clock::now();
    const auto track = [&](double w, double gap, double leg, int legs, double p, double degrees, Vec m, double cell) {
        Case c;
        for (int i = 0; i < legs; i++) {
            const double x = i * (w + gap), y = i % 2 ? 0 : leg - w;
            c.copper(box(m, degrees, x, 0, x + w, leg));
            if (i + 1 < legs) c.copper(box(m, degrees, x, y, x + 2 * w + gap, y + w));
        }
        const double end = (legs - 1) * (w + gap), from = legs % 2 ? leg - p : 0;
        c.pin({box(m, degrees, 0, 0, w, p)});
        c.pin({box(m, degrees, end, from, end + w, from + p)});
        // A right angle counts for 0.5587 of a square, if the next is far enough away. Nearer than a track's width they feel each
        // other (by 0.02 squares at 0.6 of it, 0.05 at a third: so said cells of every size alike), and this isn't the answer.
        const double angle = 1 - 2 * std::log(2.0) / pi, right = (2 * (leg - w - p + p / 3) + (legs - 2) * (leg - 2 * w)) / w + (legs - 1) * (2 * angle + gap / w);
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(cell / 2, &n, &off) / right - 1); } catch (const std::exception&) {}
        if (getenv("EACH")) printf("meander: %d legs of %.2f, %.3f wide, %.3f apart, %.0f degrees, cells of %.2f: %.3e, says %.3e, %d cells\n", legs, leg, w, gap, degrees, cell, wrong, off, n);
        cells += n; count++; outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; char q[160]; snprintf(q, sizeof q, "%d legs, %.3f wide, %.3f apart at %.0f degrees, cells of %.2f", legs, w, gap, degrees, cell); where = q; }
    };
    // Three that were 5.8%, 1.2% and 0.3% off, far outside their bars; the first two with the cells the program takes by itself.
    track(0.12, 0.18, 2.2, 250, 0.5, 90, {103.6, 103.7}, 0);
    track(0.15, 0.15, 30, 60, 1, 0, {50.3, 47.2}, 0);
    track(0.262305, 0.298606, 7.695217, 9, 0.5, 52.777718, {20.972351, 17.179794}, 0.600000);  // the end of a turn against larger cells
    for (int k = 0; k < 60; k++) {
        const double w = any(0.08, 0.25), gap = w * any(1, 2), leg = any(1.5, 12), degrees = k % 3 ? any(0, 90) : 0, cell = k % 2 ? 0.6 : any(0.1, 0.6);
        const int legs = k % 6 == 5 ? 60 + k : k % 4 ? 2 + k % 9 : 2;  // the long ones are nets too large to have every cell halved
        track(w, gap, leg, legs, 0.5, degrees, {20 + any(0, 1), 17 + any(0, 1)}, cell);
    }
    printf("meanders | %d | %.2e | %.2e | %.1f | %d tracks to and fro, worst: %s; outside what it says: %d\n", cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), count, where.c_str(), outside);
}

static Shape disc(Vec m, double r) { return {{m, m}, r}; }

// Squares between the disc of radius a, where the current enters evenly, and the ring from b to c, where it leaves evenly.
static double disc_to_ring(double a, double b, double c, double inner_sheet = 1) {
    const double d = c * c - b * b, lg = std::log(c / b);
    const double ring = (2 / d) * (c * c * (c * c / 2 * lg - d / 4) - ((c * c * c * c - b * b * b * b) / 8 - b * b * d / 4)) / d;
    return (1 / (4 * inner_sheet) + std::log(b / a) + ring) / (2 * pi);
}
static std::vector<Shape> ring(Vec m, double b, double c) {
    std::vector<Vec> p;
    const int n = 720;
    for (int i = 0; i <= n; i++) p.push_back({m.x + c * std::cos(2 * pi * i / n), m.y + c * std::sin(2 * pi * i / n)});
    for (int i = n; i >= 0; i--) p.push_back({m.x + b * std::cos(2 * pi * i / n), m.y + b * std::sin(2 * pi * i / n)});
    return {kicad::polygon(p)};
}

// All current goes through one via, often far smaller than a cell. It crowds into a spot that the cells round it don't show.
static void vias() {
    std::mt19937 dice(11), other(12);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto t0 = std::chrono::steady_clock::now();
    constexpr int kVias = 60;
    for (int k = 0; k < kVias; k++) {
        const double r = std::exp(any(std::log(0.04), std::log(0.4))), t = k % 3 ? 0.018 : std::uniform_real_distribution<double>(0.005, 0.05)(other), cell = any(0.05, 0.3), wide = k % 2 ? 20 : 5;
        Case c(2);
        c.b.plating = t;
        const Vec m{30 + any(0, 1), 29 + any(0, 1)};
        c.copper(disc(m, wide), 0); c.copper(disc(m, wide), 1);
        c.b.vias.push_back({1, 0, 1, m, r});
        c.pin(ring(m, wide - 1, wide), 0);
        c.pin(ring(m, wide - 1, wide), 1);
        const double exact = 2 * disc_to_ring(r, wide - 1, wide, 1e30) + 0.035 * 1.5 / (pi * (2 * r + t) * t);
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(cell, &n, &off) / exact - 1); } catch (const std::exception&) {}
        if (getenv("EACH")) printf("%.3f\t%.3f\t%.3e\t%.3e\t%d\n", r, 2 * cell, wrong, off, n);
        cells += n; outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; char q[80]; snprintf(q, sizeof q, "%.3f mm in cells of %.3f", r, 2 * cell); where = q; }
    }
    printf("one via | %d | %.2e | %.2e | %.1f | %d vias, worst: radius %s; outside what it says: %d\n", cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), kVias, where.c_str(), outside);
}

// Bessel's I0, I1, K0 and K1, without the exponential that they grow or fall by.
static double bessel_i(int n, double x) {
    double sum = 0;
    const int steps = 4000;
    for (int k = 0; k < steps; k++) { const double t = pi * (k + 0.5) / steps; sum += std::exp(x * (std::cos(t) - 1)) * std::cos(n * t); }
    return sum / steps;
}
static double bessel_k(int n, double x) {
    double sum = 0;
    const double end = std::acosh(1 + 40 / x), step = end / 4000;
    for (int k = 0; k < 4000; k++) { const double t = (k + 0.5) * step; sum += std::exp(-x * (std::cosh(t) - 1)) * std::cosh(n * t); }
    return sum * step;
}

// Parts soldered to their pads. Their metal is at one voltage, and the solder under it lets the current through: it leaves the pad within a few tenths of
// a millimetre. Tracks with a pad at each end and often a third part over them, that takes nothing but shunts what passes; and a round pad in a disc.
// Copper of 15 to 35 cm with pads of up to 5 cm: only the tracks. There all of the solder conducts so well that a rounding error in the equations is a leak.
static void parts(const char* name, int kParts, double times) {
    std::mt19937 dice(17);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kParts; i++) {
        const int k = times > 1 ? 2 * i + 1 : i;
        Case c;
        c.b.solder = k % 3 ? 0.05 : std::exp(any(std::log(0.01), std::log(0.3)));
        const double melt = std::sqrt(5.8e4 * 0.035 * c.b.solder / 7.6e3), degrees = k % 4 ? any(0, 90) : 0, cell = times > 1 ? any(0.25, 0.4) : any(0.05, 0.3);
        const Vec m{20 + any(0, 1), 17 + any(0, 1)};
        double exact;
        char what[120];
        if (k % 2) {
            const double l = times * any(6, 14), w = times * std::exp(any(std::log(times > 1 ? 0.8 : 0.15), std::log(times > 1 ? 2 : 3))), p = times * any(0.3, times > 1 ? 2 : 1.5), q = times * any(0.3, 2);
            c.copper(box(m, degrees, -l / 2, -w / 2, l / 2, w / 2));
            c.pin({box(m, degrees, -l / 2, -w / 2, -l / 2 + p, w / 2)});
            c.pin({box(m, degrees, l / 2 - p, -w / 2, l / 2, w / 2)});
            const bool over_it = k % 4 == 1;
            if (over_it) c.pin({box(m, degrees, -q / 2, -w / 2, q / 2, w / 2)});
            exact = (l - 2 * p + 2 * melt / std::tanh(p / melt) + (over_it ? 2 * melt * std::tanh(q / 2 / melt) - q : 0)) / w;
            snprintf(what, sizeof what, "track %.2f wide, pads %.2f long%s, solder %.3f, cells of %.2f", w, p, over_it ? ", a part over it" : "", c.b.solder, cell);
        } else {
            const double r = std::exp(any(std::log(0.15), std::log(2))), out = any(4, 8), wide = 1, x = r / melt, near = (out - wide) / melt, far = out / melt;
            c.copper(disc(m, out));
            c.pin({disc(m, r)});
            c.pin(ring(m, out - wide, out));
            // the copper against the metal: under the pad as I0, under the ring as I0 and K0 so that nothing leaves at its far edge
            const double fall = bessel_i(1, far) / bessel_k(1, far) * std::exp(2 * (far - near));
            exact = (bessel_i(0, x) / bessel_i(1, x) / x + (bessel_i(0, near) + fall * bessel_k(0, near)) / (fall * bessel_k(1, near) - bessel_i(1, near)) / near + std::log((out - wide) / r)) / (2 * pi);
            snprintf(what, sizeof what, "round pad of %.2f in a disc, solder %.3f, cells of %.2f", r, c.b.solder, cell);
        }
        int n = 0;
        double off = 0, wrong = 1;
        try {
            std::vector<double> amps(c.pins.size(), 0.0);
            amps[0] = 1; amps[1] = -1;
            const Answer a = answer(c.b, 1, c.pins, {amps}, 2 * cell, 0.005);
            n = a.cells; off = a.off[0]; wrong = std::abs(-a.states[0].volts[1] * 5.8e4 * 0.035 / exact - 1);
        } catch (const std::exception&) {}
        if (getenv("EACH")) printf("%s: %.3e, says %.3e, %d cells\n", what, wrong, off, n);
        cells += n; outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; where = what; }
    }
    printf("%s | %d | %.2e | %.2e | %.1f | %d shapes, worst: %s; outside what it says: %d\n", name, cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), kParts, where.c_str(), outside);
}

// A long oval pad has the shape of a track, and current enters all along it. Evenly: then the current at x is the part of the pad that lies before x, and what is
// lost follows from how wide it is there. With metal on it: against the same without any formula for straight copper. Alone, and between two tracks of the net.
static void long_ovals() {
    double worst = 0, over = 0;
    int cells = 0, outside = 0, count = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (double wide : {0.3, 0.5, 1.2}) for (double times : {5., 9., 25.}) for (double turn : {0., 25.}) for (int more : {0, 1, 2}) {
        Case c;
        c.b.solder = more == 2 ? 0.05 : 0;
        const double l = wide * times, r = wide / 2, lead = 2.5, p = 0.5;
        const Vec m{20.03, 19.98};
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        c.pin({{{at(-l / 2 + r, 0), at(l / 2 - r, 0)}, r}});
        c.copper(box(m, turn, l / 2 - r, -r, l / 2 + lead, r));
        c.pin({box(m, turn, l / 2 + lead - p, -r, l / 2 + lead, r)});
        if (more == 1) for (int side : {-1, 1}) { c.copper({{at(l / 2 + lead - r, 0), at(l / 2 + lead - r, side * (wide + 0.4))}, r}); c.copper({{at(l / 2 + lead - r, side * (wide + 0.4)), at(-l / 2, side * (wide + 0.4))}, r}); }
        double exact = (lead - p + p / 3) / wide, before = 0;
        constexpr int kSteps = 20000;
        const double area = (l - wide) * wide + pi * r * r, dx = l / kSteps;
        for (int i = 0; i < kSteps; i++) {
            const double x = (i + 0.5) * dx, past = std::max({r - x, x - (l - r), 0.0}), across = 2 * std::sqrt(r * r - past * past);
            const double here = (before + across * dx / 2) / area;
            exact += here * here / (x > l - r ? wide : across) * dx;
            before += across * dx;
        }
        int n = 0;
        double off = 0, wrong = 1, plain = 0;
        try {
            const double got = c.squares(0.1, &n, &off);
            plain = -answer(c.b, 1, c.pins, {{1, -1}}, 0.2, 0.001, 1, false).states[0].volts[1] * 5.8e4 * 0.035;
            wrong = std::abs(got / plain - 1);
            outside += wrong > off;
            if (more == 0) wrong = std::max(wrong, std::abs(got / exact - 1));  // the two tracks beside it take a little of the current at their end
        } catch (const std::exception&) { outside++; }
        cells += n; count++;
        if (getenv("EACH")) printf("oval %g x %g turned %g, %d: %.3e, says %.3e; without formulas %.5f, exact %.5f squares\n", l, wide, turn, more, wrong, off, plain, exact);
        if (wrong > worst) { worst = wrong; over = off; char q[90]; snprintf(q, sizeof q, "%g x %g turned %g%s", l, wide, turn, more == 2 ? ", with metal" : more ? ", tracks beside it" : ""); where = q; }
    }
    printf("long oval pads | %d | %.2e | %.2e | %.1f | %d of them, worst: %s; outside what it says: %d\n", cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), count, where.c_str(), outside);
}

// The leg of a part joins two discs, and all current goes through it.
static void legs() {
    double worst = 0, over = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (double conducts : {0.1, 1.5e4 / 5.8e4, 0.5, 1.0}) for (double r : {0.2, 0.55}) for (double high : {0.2, 1.5}) {
        Case c(2);
        c.b.legs = conducts; c.b.gap[0] = high;
        const Vec m{30.2, 29.1};
        for (int l : {0, 1}) { c.copper(disc(m, 5), l); c.pin(ring(m, 4, 5), l); }
        Pad leg;
        leg.name = "L"; leg.net = 1; leg.layers = {0, 1}; leg.plated = true; leg.hole = {{m, m}, r};
        c.b.pads.push_back(leg);
        const double exact = 2 * disc_to_ring(r, 4, 5, 1e30) + 0.035 * high / (conducts * pi * r * r);
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(0.1, &n, &off) / exact - 1); } catch (const std::exception&) {}
        cells += n; outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; char q[90]; snprintf(q, sizeof q, "hole of %.1f, %.1f high, conducts %.0f%%", 2 * r, high, 100 * conducts); where = q; }
    }
    printf("legs of any metal | %d | %.2e | %.2e | %.1f | worst: %s; outside what it says: %d\n", cells, worst, over,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), where.c_str(), outside);
}

// Straight stretches of track are left to a formula. Every net again without it, and more precise: with branches, vias, tracks
// that lie half on each other, plates across a track, and a hole in one.
static void stretches() {
    std::mt19937 dice(23);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0, formulas = 0;
    int cells = 0, outside = 0;
    std::string where;
    double time = 0;
    constexpr int kNets = 80;
    for (int k = 0; k < kNets; k++) {
        Case c(2);
        std::vector<Vec> at{{20 + any(0, 1), 17 + any(0, 1)}};
        double way = k % 4 ? any(0, 360) : 90 * int(any(0, 4)), w = any(0.08, 0.4);
        const int legs = 1 + k % 5, extra = k % 6;
        for (int i = 0; i < legs; i++) {
            const Vec d{std::cos(way * pi / 180), std::sin(way * pi / 180)};
            at.push_back(at.back() + d * any(1.5, 9));
            c.copper({{at[i], at[i + 1]}, w / 2});
            if (i + 1 < legs) { way += any(20, 100) * (i % 2 ? 1 : -1); if (k % 3 == 0) w = any(0.08, 0.4); }
        }
        const Vec a = at[legs - 1], e = at[legs], d = (e - a) * (1 / length(e - a)), n{-d.y, d.x}, m = a + (e - a) * any(0.35, 0.65);
        const auto end = [&](Vec q) { c.copper({{q, q}, 0.3}); c.pin({{{q, q}, 0.25}}); };
        end(at[0]);
        Vec last = e;
        if (extra == 1) { const Vec q = m + n * any(2, 4); c.copper({{m, q}, any(0.05, 0.2)}); end(q); }                        // a branch
        if (extra == 2) c.copper({{m + n * (0.3 * w), m + n * (0.3 * w) + d * any(0.5, 2)}, any(0.05, 0.2)});                       // another half on it
        if (extra == 3) c.copper(box(m, std::atan2(d.y, d.x) * 180 / pi + any(-30, 30), -0.7, -1.2, 0.5, any(-0.02, 1.5)));       // a plate that covers it, or only just touches it
        if (extra == 4) { const Vec q = m + n * any(2, 5); c.copper({{m, m}, 0.3}); c.copper({{m, m}, 0.3}, 1); c.b.vias.push_back({1, 0, 1, m, 0.12}); c.copper({{m, q}, 0.1}, 1); c.copper({{q, q}, 0.3}, 1); c.copper({{q, q}, 0.3}); c.b.vias.push_back({1, 0, 1, q, 0.15}); last = e; c.copper({{q, e}, 0.08}); }  // round by the other side
        if (extra == 5) c.b.bare_holes.push_back({{m + n * (0.55 * w), m + n * (0.55 * w)}, 0.3 * w});                             // a hole that eats into it
        end(last);
        const double cell = k % 2 ? 0 : any(0.1, 0.6);
        std::vector<double> amps(c.pins.size(), -1.0 / double(c.pins.size() - 1));
        amps[0] = 1;
        int count = 0;
        double off = 0, wrong = 1;  // also when it says that it can't
        try {
            const auto t = std::chrono::steady_clock::now();
            const Answer with = answer(c.b, 1, c.pins, {amps}, cell);
            time += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
            count = with.cells; off = with.off[0];
            const Answer plain = answer(c.b, 1, c.pins, {amps}, cell, 0.001, 1, false);
            wrong = std::abs(with.states[0].heat / plain.states[0].heat - 1);
            const auto [low, high] = std::minmax_element(plain.states[0].volts.begin(), plain.states[0].volts.end());
            for (size_t i = 0; i < amps.size(); i++) wrong = std::max(wrong, std::abs(with.states[0].volts[i] - plain.states[0].volts[i]) / (*high - *low));
        } catch (const std::exception&) {}
        for (const Stretch& q : copper_of(c.b, 1, 0.2).straight) formulas += length(q.b - q.a) / (2 * q.r) / kNets;
        cells += count; outside += wrong > off;
        if (getenv("EACH")) printf("stretch %d: %d legs, extra %d, cells of %.2f: %.3e, says %.3e, %d cells\n", k, legs, extra, cell, wrong, off, count);
        if (wrong > worst) { worst = wrong; over = off; char q[90]; snprintf(q, sizeof q, "net %d, %d legs, extra %d, cells of %.2f", k, legs, extra, cell); where = q; }
    }
    printf("straight stretches | %d | %.2e | %.2e | %.1f | %d nets, on average %.0f squares by formula, worst: %s; outside what it says: %d\n", cells, worst, over, time, kNets, formulas, where.c_str(), outside);
}

// A zone with rows of round openings, as under a chip with balls, drawn the way KiCad fills it: one outline, with a cut of no
// width into each row. They can be smaller than the first cells. For a square field of round openings the conductance is known
// (Perrins, McKenzie and McPhedran, 1979). The program picks its own first cells. The last two planes have openings far smaller than those,
// with so much copper between them that no neck gives them away: only the edge of copper within a cell does.
static void openings() {
    std::mt19937 dice(5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, most = 0;
    int cells = 0, outside = 0, count = 0;
    std::string where;
    const auto t = std::chrono::steady_clock::now();
    for (int k = 0; k < 8; k++) {
        static constexpr double usual[] = {0.5, 0.6, 0.65};
        const double pitch = k < 6 ? usual[k % 3] : 0.4, d = k < 6 ? pitch * any(0.5, 0.8) : any(0.13, 0.16), degrees = k < 3 || k == 6 ? 0 : any(0, 90), end = 3;
        const int columns = 60, rows = 30, parts = 24;
        const double w = columns * pitch, l = rows * pitch;
        const Vec m{50 + any(0, 1), 50 + any(0, 1)};
        std::vector<Vec> p{{-end, l}, {w + end, l}, {w + end, 0}, {-end, 0}};
        for (int j = 0; j < rows; j++) {
            const double y = (j + 0.5) * pitch;
            p.push_back({-end, y});
            for (int side : {-1, 1}) for (int i = 0; i < columns; i++) for (int q = 0; q <= parts; q++)
                p.push_back({((side < 0 ? i : columns - 1 - i) + 0.5) * pitch + side * d / 2 * std::cos(pi * q / parts), y + side * d / 2 * std::sin(pi * q / parts)});
            p.push_back({-end, y});
        }
        for (Vec& q : p) q = m + kicad::turned(q, degrees);
        Case c;
        c.copper(kicad::polygon(p));
        c.pin({box(m, degrees, -end, 0, -end + 1, l)});
        c.pin({box(m, degrees, w + end - 1, 0, w + end, l)});
        // a circle of 48 sides has a little less area than a round one: counted with that
        const double f = parts * std::sin(pi / parts) * d * d / 4 / (pitch * pitch);
        const double open = 1 - 2 * f / (1 + f - 0.305827 * std::pow(f, 4) / (1 - 1.402958 * std::pow(f, 8)) - 0.013362 * std::pow(f, 8));
        const double right = (w / open + 2 * (end - 1) + 2. / 3) / l;
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(0, &n, &off) / right - 1); } catch (const std::exception&) {}
        if (getenv("EACH")) printf("openings of %.3f every %.2f at %.0f degrees: %.3e, says %.3e, %d cells\n", d, pitch, degrees, wrong, off, n);
        cells += n; count++; outside += wrong > off; most = std::max(most, off);
        if (wrong > worst) { worst = wrong; char q[160]; snprintf(q, sizeof q, "openings of %.2f every %.2f at %.0f degrees", d, pitch, degrees); where = q; }
    }
    printf("fields of openings | %d | %.2e | %.2e | %.1f | %d planes, %d outside what it says; worst: %s\n", cells, outside ? 1 : worst, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), count, outside, where.c_str());
}
// Shapes without a formula, against a calculation that starts from cells of 0.05 mm and is five times as precise. `idle`: with
// copper far away that no current passes, so that the net is large and the first cells are too: 0.6 mm.
template <class F> static void against_fine(const char* name, int count, bool idle, F make) {
    std::mt19937 dice(3);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, most = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto t = std::chrono::steady_clock::now();
    for (int k = 0; k < count; k++) {
        Case c(2);
        char what[160];
        make(k, any, c, what, sizeof what);
        const Answer fine = answer(c.b, 1, c.pins, {{1, -1}}, 0.05, 0.001);
        if (idle) for (int i = 0; i < 5; i++) c.copper(box({40, 80}, 0, 0, 2 * i, 130, 2 * i + 1));
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(0, &n, &off) / (-fine.states[0].volts[1] * 5.8e4 * 0.035) - 1); } catch (const std::exception&) {}
        if (getenv("EACH")) printf("%s: %s: %.3e, says %.3e, the fine one %.3e, %d cells\n", name, what, wrong, off, fine.off[0], n);
        cells += n; outside += wrong > off + fine.off[0]; most = std::max(most, off);
        if (wrong > worst) { worst = wrong; where = what; }
    }
    printf("%s | %d | %.2e | %.2e | %.1f | %d shapes, %d outside what it says; worst: %s\n", name, cells, outside ? 1 : worst, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), count, outside, where.c_str());
}
// A slit far narrower than a cell, from one side into a strip: 4 / pi ln(1 / cos(pi depth / 2 wide)) squares more (conformal mapping). What lies on its two sides must not
// be joined, however it is turned. With copper far away, so that the first cells are large.
static void hairline_slits() {
    std::mt19937 dice(9);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, most = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto t = std::chrono::steady_clock::now();
    for (int k = 0; k < 40; k++) {
        Case c;
        const Vec m{40.07, 39.91};
        const double w = std::exp(any(std::log(1), std::log(8))), l = 3 * w, p = w / 2, slit = 0.001, deep = any(0.15, 0.85) * w, degrees = any(0, 360);
        std::vector<Vec> all{{-l, 0}, {-slit / 2, 0}, {-slit / 2, deep}, {slit / 2, deep}, {slit / 2, 0}, {l, 0}, {l, w}, {-l, w}};
        for (Vec& q : all) q = m + kicad::turned(q, degrees);
        c.copper(kicad::polygon(all));
        c.pin({box(m, degrees, -l, 0, -l + p, w)});
        c.pin({box(m, degrees, l - p, 0, l, w)});
        for (int i = 0; i < 5; i++) c.copper(box({40, 80}, 0, 0, 2 * i, 130, 2 * i + 1));
        const double right = 2 * (l - p + p / 3) / w + 4 / pi * std::log(1 / std::cos(pi * deep / 2 / w)) + slit / (w - deep) - slit / w;
        int n = 0;
        double off = 0;
        const double wrong = std::abs(c.squares(0, &n, &off) / right - 1);
        char what[160];
        snprintf(what, sizeof what, "%.2f wide, %.2f deep, at %.0f degrees", w, deep, degrees);
        if (getenv("EACH")) printf("%s: %.3e, says %.3e, %d cells\n", what, wrong, off, n);
        cells += n; outside += wrong > off; most = std::max(most, off);
        if (wrong > worst) { worst = wrong; where = what; }
    }
    printf("slits of a micrometre | %d | %.2e | %.2e | %.1f | %d of them, outside what it says: %d; worst: %s\n", cells, worst, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), 40, outside, where.c_str());
}
// A plate with a slanting slit from one side. Copper is seen on lines 0.075 mm apart in the first cells.
static void slits() {
    against_fine("slits in a large net", 48, true, [](int k, auto any, Case& c, char* what, size_t room) {
        const double wide = std::array{0.045, 0.055, 0.065, 0.075, 0.1, 0.15, 0.2, 0.3}[k % 8], degrees = any(0, 90), deep = any(1, 3.4), at = any(4, 8);
        const Vec m{40 + any(0, 1), 40 + any(0, 1)};
        std::vector<Vec> p{{0, 0}, {at, 0}, {at, deep}, {at + wide, deep}, {at + wide, 0}, {12, 0}, {12, 4}, {0, 4}};
        for (Vec& q : p) q = m + kicad::turned(q, degrees);
        c.copper(kicad::polygon(p));
        c.pin({box(m, degrees, 0, 0, 0.6, 4)});
        c.pin({box(m, degrees, 11.4, 0, 12, 4)});
        snprintf(what, room, "%.3f wide, %.2f deep at %.0f degrees", wide, deep, degrees);
    });
}
// Tracks much narrower than the first cells, that turn sharply or branch: one cell holds a whole bend.
static void narrow() {
    against_fine("narrow tracks in a large net", 60, true, [](int k, auto any, Case& c, char* what, size_t room) {
        const double w = 0.08 * std::pow(2.5, any(0, 1)), leg = any(1.5, 7), degrees = k % 2 ? any(0, 90) : 0;
        const int n = 3 + int(any(0, 9));
        const Vec m{40 + any(0, 1), 40 + any(0, 1)};
        std::vector<Vec> at{{0, 0}};
        const auto track = [&](Vec a, Vec b) { c.copper({{m + kicad::turned(a, degrees), m + kicad::turned(b, degrees)}, w / 2}); };
        if (k % 3 < 2) {  // to and fro at a sharp angle
            const double half = any(4, 40) * pi / 180;
            for (int i = 0; i < n; i++) { at.push_back(at.back() + Vec{leg * std::sin(half), (i % 2 ? -1 : 1) * leg * std::cos(half)}); track(at[i], at[i + 1]); }
            snprintf(what, room, "%d legs of %.2f, %.3f wide, %.0f degrees between, turned %.0f", n, leg, w, 2 * half * 180 / pi, degrees);
        } else {  // two rails and rungs between them
            const double every = any(0.6, 2);
            for (int i = 0; i < n; i++) { track({i * every, 0}, {i * every, leg / 3}); if (i) { track({(i - 1) * every, 0}, {i * every, 0}); track({(i - 1) * every, leg / 3}, {i * every, leg / 3}); } }
            at.push_back({(n - 1) * every, leg / 3});
            snprintf(what, room, "a ladder of %d rungs every %.2f, %.3f wide, turned %.0f", n, every, w, degrees);
        }
        for (Vec p : {at.front(), at.back()}) c.pin({disc(m + kicad::turned(p, degrees), w / 2)});
    });
}
// Two planes and a via whose hole cuts through the edge of one of them, so that only a part of its wall touches.
static void at_edge() {
    against_fine("a via at the edge of a plane", 40, false, [](int k, auto any, Case& c, char* what, size_t room) {
        const double r = 0.06 * std::pow(5, any(0, 1)), inside = any(-0.9, 1.2) * r, degrees = k % 2 ? any(0, 90) : 0;
        const Vec m{40 + any(0, 1), 40 + any(0, 1)}, p = m + kicad::turned({6 - inside, any(1, 4)}, degrees);
        c.copper(box(m, degrees, 0, 0, 6, 5), 0);
        c.copper(box(m, degrees, 0, 0, 9, 5), 1);
        c.b.vias.push_back({1, 0, 1, p, r});
        if (k % 4 > 1) for (int l : {0, 1}) c.copper(disc(p, r + 0.12), l);
        c.pin({box(m, degrees, 0, 0, 0.6, 5)}, 0);
        c.pin({box(m, degrees, 0, 0, 0.6, 5)}, 1);
        snprintf(what, room, "radius %.3f, its middle %.3f inside the edge, %s ring, turned %.0f", r, inside, k % 4 > 1 ? "with a" : "no", degrees);
    });
}

// Holes with copper near their edge that doesn't touch it, in a large net: cells of 0.6 mm. A via that lies all the way in a wider one was drilled away, however little is left between
// the two edges. And a via that passes a plane of its own net through an opening isn't joined to that plane.
static void near_misses() {
    std::mt19937 dice(31);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, most = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; k < 60; k++) {
        Case c(3);
        const Vec m{20 + any(0, 1), 20 + any(0, 1)};
        const double r = any(0.05, 0.2), gap = std::exp(any(std::log(0.005), std::log(0.15))), t = 0.018;
        char what[120];
        double exact = 0;
        c.copper(disc(m, 5), 0); c.copper(disc(m, 5), 2);
        for (int i = 0; i < 5; i++) c.copper(box({40, 80}, 0, 0, 2 * i, 130, 2 * i + 1));
        if (k % 2) {
            const double aside = any(0, 0.15), wide = r + aside + gap, turn = any(0, 2 * pi);
            c.copper(disc(m, 5), 1);
            c.b.vias.push_back({1, 0, 2, m + Vec{std::cos(turn), std::sin(turn)} * aside, r});
            c.b.vias.push_back({1, 0, 2, m, wide});
            c.pin(ring(m, 4, 5), 0);
            c.pin(ring(m, 4, 5), 2);
            // half way down the plane in between is at the same voltage all over: it changes nothing
            exact = 2 * disc_to_ring(wide, 4, 5, 1e30) + 0.035 * 3 / (pi * (2 * wide + t) * t);
            snprintf(what, sizeof what, "a via of %.3f in one of %.3f, %.3f between them", r, wide, gap);
        } else {
            for (const Shape& s : ring(m, r + gap, 5)) c.copper(s, 1);
            c.b.vias.push_back({1, 0, 2, m, r});
            c.pin(ring(m, 4, 5), 0);
            c.pin(ring(m, 4, 5), 2);
            c.pin(ring(m, 4, 5), 1);
            exact = 2 * disc_to_ring(r, 4, 5, 1e30) + 0.035 * 3 / (pi * (2 * r + t) * t);
            snprintf(what, sizeof what, "a via of %.3f through an opening %.3f wider", r, gap);
        }
        int n = 0;
        double off = 0, wrong = 1;
        try {
            std::vector<double> amps(c.pins.size(), 0.0);
            amps[0] = 1; amps[1] = -1;
            const Answer a = answer(c.b, 1, c.pins, {amps});
            n = a.cells; off = a.off[0]; wrong = std::abs(-a.states[0].volts[1] * 5.8e4 * 0.035 / exact - 1);
            if (c.pins.size() == 3 && a.first[2] != 2) wrong = 1;  // it says that they are joined
        } catch (const std::exception&) {}
        if (getenv("EACH")) printf("%s: %.3e, says %.3e, %d cells\n", what, wrong, off, n);
        cells += n; outside += wrong > off; most = std::max(most, off);
        if (wrong > worst) { worst = wrong; where = what; }
    }
    printf("holes that copper only comes near | %d | %.2e | %.2e | %.1f | 60 of them, outside what it says: %d; worst: %s\n", cells, worst, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), outside, where.c_str());
}

// Legs in slots, that join two plates: level, upright and slanting, in cells of any size. How a board lies changes nothing, so each has to give what the same shape gives when it is turned by
// 37 degrees, in fine cells.
static void slots() {
    std::mt19937 dice(37);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, most = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; k < 36; k++) {
        const double r = any(0.2, 0.6), l = any(0.5, 3.5), lies = std::array{0., 90., any(0, 90)}[size_t(k % 3)], degrees = k % 4 ? 0 : 90, ring = any(0.02, 0.5);
        const Vec m{30 + any(0, 1), 30 + any(0, 1)}, at{any(-1, 1), any(-0.5, 0.5)};
        const auto make = [&](double turned) {
            Case c(2);
            const auto put = [&](Vec q) { return m + kicad::turned(at + q, turned); };
            const Vec half = kicad::turned({l / 2, 0}, lies);
            for (int layer : {0, 1}) {
                if (k % 2) c.copper(box(m, turned, -6, -4, 6, 4), layer);  // a plate, or two arms that end in a ring round the slot
                else { c.copper({{m + kicad::turned({layer ? 6. : -6., 0}, turned), put({0, 0})}, 0.4}, layer); c.copper({{put(half * -1), put(half)}, r + ring}, layer); }
            }
            c.pin({box(m, turned, -6, -0.4, -5.6, 0.4)}, 0);
            c.pin({box(m, turned, 5.6, -0.4, 6, 0.4)}, 1);
            Pad leg;
            leg.name = "L"; leg.net = 1; leg.layers = {0, 1}; leg.plated = true; leg.hole = {{put(half * -1), put(half)}, r};
            c.b.pads.push_back(leg);
            return c;
        };
        const Case fine = make(37);
        const Answer right = answer(fine.b, 1, fine.pins, {{1, -1}}, 0.1, 0.001);
        Case c = make(degrees);
        if (k % 5 == 0) for (int i = 0; i < 5; i++) c.copper(box({40, 80}, 0, 0, 2 * i, 130, 2 * i + 1));  // in a large net
        int n = 0;
        double off = 0, wrong = 1;
        try { wrong = std::abs(c.squares(0, &n, &off) / (-right.states[0].volts[1] * 5.8e4 * 0.035) - 1); } catch (const std::exception&) {}
        char what[120];
        snprintf(what, sizeof what, "slot of %.2f by %.2f at %.0f degrees, %s, turned %.0f", 2 * r, l + 2 * r, lies, k % 2 ? "in a plate" : "with a ring", degrees);
        if (getenv("EACH")) printf("%s: %.3e, says %.3e, the fine one %.3e, %d cells\n", what, wrong, off, right.off[0], n);
        cells += n; outside += wrong > off + right.off[0]; most = std::max(most, off);
        if (wrong > worst) { worst = wrong; where = what; }
    }
    printf("legs in slots | %d | %.2e | %.2e | %.1f | 36 of them, outside what it says: %d; worst: %s\n", cells, worst, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), outside, where.c_str());
}

// More than fits in memory: then less sure, but still right as far as it says. And when even that doesn't fit, it says so.
static void too_large() {
    Case c;
    const Vec m{40.02, 39.97};
    c.copper(box(m, 0, 0, 0, 20, 12));
    for (int i = 0; i < 30; i++) for (int j = 0; j < 18; j++) c.b.bare_holes.push_back({{m + Vec{0.5 + i * 0.65, 0.5 + j * 0.65}, m + Vec{0.5 + i * 0.65, 0.5 + j * 0.65}}, 0.2});
    c.pin({box(m, 0, 0, 0, 0.2, 12)});
    c.pin({box(m, 0, 19.8, 0, 20, 12)});
    const auto t = std::chrono::steady_clock::now();
    const double usual = most_bytes;
    int n = 0, n2 = 0;
    double off = 0, off2 = 0, wrong = 1;
    bool refused = false;
    const double right = c.squares(0, &n, &off, 0.002);
    most_bytes = 1e8;
    try { wrong = std::abs(c.squares(0, &n2, &off2, 0.002) / right - 1); } catch (const std::exception&) {}
    most_bytes = 1e6;
    try { c.squares(0, &n2, &off2, 0.002); } catch (const std::exception& e) { refused = std::string(e.what()).find("takes more than 1 MB") != std::string::npos; }
    most_bytes = usual;
    printf("more than fits in memory | %d | %.2e | %.2e | %.1f | with 100 MB: %d cells, against %d; with 1 MB it %s\n", n2, refused && off2 > off ? std::max(0.0, wrong - off) : 1, off2,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), n2, n, refused ? "refuses" : "GIVES AN ANSWER");
}

// Pads and copper much smaller than the cells the solver begins with: all of it lies in one or two of those. In a large net, for in a small one every cell is halved.
static void small_pads() {
    std::mt19937 dice(23);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    double worst = 0, over = 0;
    int cells = 0, outside = 0;
    std::string where;
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; k < 60; k++) {
        Case c;
        c.b.solder = 0.05;
        const double melt = std::sqrt(5.8e4 * 0.035 * c.b.solder / 7.6e3), cell = any(0.2, 0.3), r = any(0.03, 0.1), out = any(0.4, 1.2), wide = any(0.1, 0.4) * out, x = r / melt, near = (out - wide) / melt, far = out / melt;
        const Vec m{20 + any(0, 2.4), 17 + any(0, 2.4)};
        c.copper(disc(m, out));
        for (int i = 0; i < 40; i++) c.copper(box({m.x + 5, m.y}, 0, 0, i, 40, i + 0.5));  // a large net: a small one would halve every cell
        c.pin({disc(m, r)});
        c.pin(ring(m, out - wide, out));
        const double fall = bessel_i(1, far) / bessel_k(1, far) * std::exp(2 * (far - near));
        const double exact = (bessel_i(0, x) / bessel_i(1, x) / x + (bessel_i(0, near) + fall * bessel_k(0, near)) / (fall * bessel_k(1, near) - bessel_i(1, near)) / near + std::log((out - wide) / r)) / (2 * pi);
        double off = 0, wrong = 1;
        try {
            const Answer a = answer(c.b, 1, c.pins, {{1, -1}}, 2 * cell, 0.005);
            cells += a.cells; off = a.off[0]; wrong = std::abs(-a.states[0].volts[1] * 5.8e4 * 0.035 / exact - 1);
        } catch (const std::exception& e) { if (getenv("EACH")) printf("%s\n", e.what()); }
        if (getenv("EACH")) printf("small pad %.3f in a disc of %.2f, ring %.2f, cells of %.2f: %.3e, says %.3e\n", r, out, wide, cell, wrong, off);
        outside += wrong > off;
        if (wrong > worst) { worst = wrong; over = off; where = "a small round pad of " + std::to_string(r) + " in a disc of " + std::to_string(out) + ", cells of " + std::to_string(cell); }
    }
    printf("small pads in large cells | %d | %.2e | %.2e | %.1f | 60 shapes, worst: %s; outside what it says: %d\n", cells, worst, over, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), where.c_str(), outside);
}

// A slit that stops just short of the edge, all current through what is left there: 0.02 to 0.11 mm, about as far as from one scan line to the next in a cell of 0.6 (0.0375 mm). In the cells the solver begins with, for what
// falls apart there it never looks at again.
static void thin_necks() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(11);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    int necks = 0, broken = 0;
    long long cells = 0;
    std::string where;
    for (int k = 0; k < 1200; k++) {
        Case c;
        const double neck = any(0.02, 0.11), slit = any(0.028, 0.08), l = any(3, 6), high = any(0.8, 1.5), low = any(0.8, 1.5), degrees = 90 * int(any(0, 4)) + (k % 2 ? any(-15, 15) : any(0, 90)), lean = k % 3 ? 0 : any(-0.3, 0.3), slope = any(-0.6, 0.6);
        const bool round = k % 4;
        const Vec m{40 + any(0, 0.6), 40 + any(0, 0.6)};
        // the edge the slit runs up to leans: it is at x = slope * (y - low - slit / 2)
        const auto edge = [&](double y) { return slope * (y - low - slit / 2); };
        const double end = neck * std::sqrt(1 + slope * slope) + (round ? slit / 2 * (std::sqrt(1 + slope * slope) - 1) : std::abs(slope) * slit / 2);
        std::vector<Vec> q{{edge(0), 0}, {l, 0}, {l, low + lean}};
        if (round) for (int j = 0; j <= 12; j++) { const double t = j * std::acos(-1.0) / 12; q.push_back({end + slit / 2 * (1 - std::sin(t)), low + slit / 2 * (1 - std::cos(t))}); }
        else { q.push_back({end, low}); q.push_back({end, low + slit}); }
        for (Vec v : {Vec{l, low + slit + lean}, Vec{l, low + slit + high}, Vec{edge(low + slit + high), low + slit + high}}) q.push_back(v);
        for (Vec& v : q) v = m + kicad::turned(v, degrees);
        c.copper(kicad::polygon(q));
        c.pin({box(m, degrees, l - 0.3, 0.05, l - 0.05, 0.25)});
        c.pin({box(m, degrees, l - 0.3, low + slit + high - 0.25, l - 0.05, low + slit + high - 0.05)});
        if (k % 5 == 4) {  // or a hole drilled in a strip, that leaves as little on both sides
            const double r = any(0.3, 1.5), wide = 2 * (r + any(0.012, 0.05)), turn = 90 * int(any(0, 4)) + any(-3, 3);
            c = Case();
            c.copper(box(m, turn, -4, -wide / 2, 4, wide / 2));
            c.pin({box(m, turn, -3.9, -0.1, -3.7, 0.1)}); c.pin({box(m, turn, 3.7, -0.1, 3.9, 0.1)});
            c.b.bare_holes.push_back({{m, m}, r});
        }
        Conductor first(c.b, 1, 0.6, c.pins);
        std::vector<unsigned char> level = first.narrow_places();
        first.thin_copper(copper_of(c.b, 1), level);
        Conductor begin(c.b, 1, 0.6, c.pins, level);
        cells += int(begin.elements.size());
        necks++;
        Sparse solver(1);
        bool whole = begin.alone.empty();
        if (whole) try { begin.solve(c.pins, {{1, -1}}, solver, 0); } catch (const std::exception&) { whole = false; }
        if (!whole && !broken++) where = " the first: neck " + std::to_string(k) + ", " + std::to_string(neck) + " wide at " + std::to_string(int(degrees)) + " degrees, slit " + std::to_string(slit);
    }
    printf("thin necks | %lld | %.2e | 0 | %.1f | %d necks beside a slit, broken: %d;%s\n", cells, double(broken) / necks, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), necks, broken, where.c_str());
}

// Large cells next to small ones, any way they can lie: worse than a solver ever chooses them. Strips that are cut right through, at any slant, have to stay apart, and tracks that turn on the spot in one piece.
static void cut_or_whole() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(4);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    int cut = 0, leaks = 0, whole = 0, broken = 0;
    long long cells = 0;
    std::string where;
    const auto joined = [&](Case& c) {
        Conductor first(c.b, 1, 0.6, c.pins);
        std::vector<unsigned char> level(first.level.size());
        for (auto& v : level) v = (unsigned char)(dice() % 4);
        Conductor mixed(c.b, 1, 0.6, c.pins, level);
        cells += int(mixed.elements.size());
        if (!mixed.alone.empty()) return false;
        Sparse solver(1);
        try { mixed.solve(c.pins, {{1, -1}}, solver, 0); } catch (const std::exception&) { return false; }
        return true;
    };
    for (double slit : {0.05, 0.02, 0.005, 0.002, 0.001}) for (int k = 0; k < 60; k++) {
        const double w = 6, l = 2 * w, degrees = any(0, 360), lean = any(-0.5, 0.5) * w;
        Case c;
        const Vec m{40.07, 39.91};
        std::vector<Vec> left{{-l, 0}, {-slit / 2 - lean, 0}, {-slit / 2 + lean, w}, {-l, w}}, right{{slit / 2 - lean, 0}, {l, 0}, {l, w}, {slit / 2 + lean, w}};
        for (auto* q : {&left, &right}) for (Vec& v : *q) v = m + kicad::turned(v, degrees);
        c.copper(kicad::polygon(left)); c.copper(kicad::polygon(right));
        c.pin({box(m, degrees, -l, 0, -l + w / 2, w)});
        c.pin({box(m, degrees, l - w / 2, 0, l, w)});
        cut++;
        if (joined(c)) { leaks++; if (where.empty()) where = "leaks at " + std::to_string(int(degrees)) + " degrees, slit " + std::to_string(slit); }
    }
    for (int k = 0; k < 600; k++) {  // to and fro, each turn an arc whose inside is a point or nearly
        Case c;
        const double wide = any(0.1, 0.25), degrees = k % 2 ? 90.0 * int(any(0, 4)) : any(0, 360), apart = wide * any(1.2, 3), high = any(1, 2), r = wide / 2 * any(1, 1.4);
        const Vec m{40 + any(0, 0.6), 40 + any(0, 0.6)};
        const auto at = [&](Vec v) { return m + kicad::turned(v, degrees); };
        const auto line = [&](Vec a, Vec b) { c.copper({{at(a), at(b)}, wide / 2}); };
        const int legs = 6;
        for (int i = 0; i < legs; i++) {
            const double x = i * apart, up = i % 2 ? -1 : 1;
            line({x, r}, {x, high - r});
            if (i + 1 == legs) break;
            const double y = up > 0 ? high - r : r, r2 = std::min(r, apart / 2);
            Vec last{x, y};
            for (int j = 1; j <= 8; j++) { const double t = j * std::acos(-1.0) / 16; const Vec q{x + r2 * (1 - std::cos(t)), y + up * r2 * std::sin(t)}; line(last, q); last = q; }
            const Vec across{x + apart - r2, y + up * r2};
            line(last, across); last = across;
            for (int j = 1; j <= 8; j++) { const double t = j * std::acos(-1.0) / 16; const Vec q{x + apart - r2 + r2 * std::sin(t), y + up * r2 * std::cos(t)}; line(last, q); last = q; }
        }
        c.pin({box(m, degrees, -wide / 2, r, wide / 2, r + wide)});
        const double x = (legs - 1) * apart;
        c.pin({box(m, degrees, x - wide / 2, high / 2, x + wide / 2, high / 2 + wide)});
        whole++;
        if (!joined(c)) { broken++; if (broken == 1) where += " broken: " + std::to_string(k) + ", " + std::to_string(wide) + " wide at " + std::to_string(int(degrees)) + " degrees"; }
    }
    int necks = 0;
    for (int k = 0; k < 600; k++) {  // a slit from one end that stops short of the other: all current goes round its end
        Case c;
        const double neck = any(0.12, 0.8), slit = any(0.05, 0.3), l = any(4, 12), high = any(0.6, 1.5), low = any(0.6, 1.5), degrees = 90 * int(any(0, 4)) + (k % 2 ? any(-10, 10) : any(0, 90)), lean = k % 3 ? 0 : any(-0.3, 0.3);
        const Vec m{40 + any(0, 0.6), 40 + any(0, 0.6)};
        std::vector<Vec> q{{0, 0}, {l, 0}, {l, low + lean}, {neck, low}, {neck, low + slit}, {l, low + slit + lean}, {l, low + slit + high}, {0, low + slit + high}};
        for (Vec& v : q) v = m + kicad::turned(v, degrees);
        c.copper(kicad::polygon(q));
        c.pin({box(m, degrees, l - 0.3, 0.05, l - 0.05, 0.25)});
        c.pin({box(m, degrees, l - 0.3, low + slit + high - 0.25, l - 0.05, low + slit + high - 0.05)});
        necks++;
        if (!joined(c)) { broken++; if (broken == 1) where += " broken: neck " + std::to_string(k) + ", " + std::to_string(neck) + " wide at " + std::to_string(int(degrees)) + " degrees"; }
    }
    printf("cut or whole | %lld | %.2e | 0 | %.1f | %d strips cut through, joined: %d; %d tracks and %d necks, broken: %d;%s\n", cells, broken ? 1. : double(leaks) / cut, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), cut, leaks, whole, necks, broken, where.c_str());
}

int main(int argc, char** argv) {
    only.assign(argv + 1, argv + argc);
    for (double degrees : {0., 30., 45., 17.}) strip(degrees, 0.5, 0.2);
    for (double degrees : {0., 30., 71.}) strip(degrees, 0.15, 0.25);
    if (asked("straight tracks")) strips();
    if (asked("meanders")) meanders();
    if (asked("straight stretches")) stretches();
    if (asked("fields of openings")) openings();
    if (asked("slits in a large net")) slits();
    if (asked("narrow tracks in a large net")) narrow();
    if (asked("a via at the edge of a plane")) at_edge();
    if (asked("one via")) vias();
    if (asked("parts on their pads")) parts("parts on their pads", 60, 1);
    if (asked("pads as large as a hand")) parts("pads as large as a hand", 16, 25);
    if (asked("long oval pads")) long_ovals();
    if (asked("slits of a micrometre")) hairline_slits();
    if (asked("cut or whole")) cut_or_whole();
    if (asked("thin necks")) thin_necks();
    if (asked("small pads in large cells")) small_pads();
    if (asked("holes that copper only comes near")) near_misses();
    if (asked("legs of any metal")) legs();
    if (asked("legs in slots")) slots();
    if (asked("more than fits in memory")) too_large();
    for (double cell : {0.2, 0.1}) {
        Case c;
        const Vec m{10.03, 9.98};
        c.copper(disc(m, 5));
        c.pin({disc(m, 0.6)});
        c.pin(ring(m, 4, 5));
        c.check("disc to ring", disc_to_ring(0.6, 4, 5), cell);
    }
    for (double cell : {0.2, 0.1}) for (double degrees : {0., 25.}) {  // a right angle counts for 1 - 2 ln 2 / pi = 0.5587 of a square
        Case c;
        const Vec m{10.07, 9.91};
        const double w = 1, l = 6, p = 1;
        c.copper(box(m, degrees, 0, 0, l + w, w));
        c.copper(box(m, degrees, 0, 0, w, l + w));
        c.pin({box(m, degrees, l + w - p, 0, l + w, w)});
        c.pin({box(m, degrees, 0, l + w - p, w, l + w)});
        char name[80];
        snprintf(name, sizeof name, "right angle at %g degrees", degrees);
        c.check(name, 2 * (l - p + p / 3) / w + 1 - 2 * std::log(2.0) / pi, cell);
    }
    // From narrow to wide (Hall, 1967). The formula is for a step on one side. A step on both sides is two of those side by
    // side, each half as wide: the same squares twice in parallel, so half the extra resistance.
    for (double cell : {0.2, 0.1}) for (int sides : {1, 2}) {
        Case c;
        const Vec m{10.07, 9.91};
        const double a = 0.4, b = 1.2, l = 6, p = 1, down = sides == 2 ? 0.5 : 0;
        c.copper(box(m, 0, -l, -a * down, 0, a * (1 - down)));
        c.copper(box(m, 0, 0, -b * down, l, b * (1 - down)));
        c.pin({box(m, 0, -l, -a * down, -l + p, a * (1 - down))});
        c.pin({box(m, 0, l - p, -b * down, l, b * (1 - down))});
        const double step = ((a * a + b * b) / (a * b) * std::log((b + a) / (b - a)) - 2 * std::log(4 * a * b / (b * b - a * a))) / pi / sides;
        c.check(sides == 1 ? "step on one side" : "step on both sides", (l - p + p / 3) / a + (l - p + p / 3) / b + step, cell);
    }
    for (double cell : {0.2, 0.1}) {  // two discs on two layers, joined by a via in the middle
        Case c(2);
        const Vec m{10.03, 9.98};
        const double r = 0.2, t = 0.018;
        c.copper(disc(m, 5), 0); c.copper(disc(m, 5), 1);
        c.b.vias.push_back({1, 0, 1, m, r});
        c.pin(ring(m, 4, 5), 0);
        c.pin(ring(m, 4, 5), 1);
        const double wall = pi * (2 * r + t) * t;
        c.check("two discs and a via", 2 * disc_to_ring(r, 4, 5, 1e30) + 0.035 * 1.5 / wall, cell);
    }
    for (double cell : {0.2, 0.1}) {  // the same through a layer in between that the via only passes: its wall is twice as long
        Case c(3);
        const Vec m{10.03, 9.98};
        const double r = 0.2, t = 0.018;
        c.copper(disc(m, 5), 0); c.copper(disc(m, 5), 2);
        c.b.vias.push_back({1, 0, 2, m, r});
        c.pin(ring(m, 4, 5), 0);
        c.pin(ring(m, 4, 5), 2);
        c.check("a via past a layer", 2 * disc_to_ring(r, 4, 5, 1e30) + 0.035 * 3 / (pi * (2 * r + t) * t), cell);
    }
    // A small via that lands on a larger one, as stacked vias do: the wide one is filled and has a lid, and the current goes through the lid from the one wall to the
    // other. Also when it lands beside the middle. And a small via that lies in a larger hole all the way adds nothing: it was drilled away.
    for (double aside : {0.0, 0.04}) for (bool all_the_way : {false, true}) {
        Case c(3);
        const Vec m{10.03, 9.98};
        const double r = 0.05, wide = 0.12, t = 0.018;
        c.b.gap = {0.1, 1.2};
        c.copper(disc(m, 5), 0); c.copper(disc(m, 0.4), 1); c.copper(disc(m, 5), 2);
        c.b.vias.push_back({1, 0, all_the_way ? 2 : 1, m + Vec{aside, 0}, r});
        c.b.vias.push_back({1, all_the_way ? 0 : 1, 2, m, wide});
        c.pin(ring(m, 4, 5), 0);
        c.pin(ring(m, 4, 5), 2);
        const auto wall = [&](double r) { return pi * (2 * r + t) * t; };
        const double lid = std::acosh((r * r + wide * wide - aside * aside) / (2 * r * wide)) / (2 * pi);
        c.check((std::string(all_the_way ? "a via inside another" : "a via on a wider one") + (aside > 0 ? ", beside its middle" : "")).c_str(), all_the_way ? 2 * disc_to_ring(wide, 4, 5, 1e30) + 0.035 * 1.3 / wall(wide)
            : disc_to_ring(r, 4, 5, 1e30) + disc_to_ring(wide, 4, 5, 1e30) + 0.035 * 0.1 / wall(r) + lid + 0.035 * 1.2 / wall(wide), 0.1);
    }
    if (asked("a contact of a micrometre")) {   // Two plates of 4 x 12 that touch over a micrometre, far less than the smallest cell: 5 2/3 squares, and the neck by formula.
        // It can't be sure of that, but it has to know it. And two squares whose corners overlap by 10 nm: it has to come to an end.
        const double wide = 0.001, right = (24 - 2 + 2.0 / 3) / 4 + 2 / pi * std::log(1 / std::sin(pi * wide / 8));
        Case c, d;
        const Vec m{20.03, 9.98};
        const double slit = 1e-5;
        c.copper(box(m, 0, -12, -2, -slit, 2)); c.copper(box(m, 0, slit, -2, 12, 2)); c.copper(box(m, 0, -1e-4, -wide / 2, 1e-4, wide / 2));
        c.pin({box(m, 0, -12, -2, -11, 2)}); c.pin({box(m, 0, 11, -2, 12, 2)});
        d.copper(box(m, 0, 0, 0, 5, 5)); d.copper(box(m, 0, 5 - slit, 5 - slit, 10, 10));
        d.pin({box(m, 0, 0, 0, 1, 1)}); d.pin({box(m, 0, 9, 9, 10, 10)});
        const auto t = std::chrono::steady_clock::now();
        int n = 0, n2 = 0;
        double off = 0, off2 = 1, wrong = 1;
        try { wrong = std::abs(c.squares(0.2, &n, &off) / right - 1); } catch (const std::exception&) { wrong = 0; }  // to refuse is right as well
        try { d.squares(0.2, &n2, &off2); } catch (const std::exception&) {}
        printf("a contact of a micrometre | %d | %.2e | %.2e | %.1f | corners over 10 nm: sure within %.0f%%\n", n + n2, off2 > 0.01 ? wrong : 1.0, off,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(), 100 * off2);
    }
    {   // a hairpin: two tracks 0.1 mm apart in the same cells must not touch. No formula: against what cells of
        // 0.02 mm gave, within 0.03%, on 30 December 2026. A fixed number, so that a fault in all cells alike shows too
        Case c;
        const Vec m{10.07, 9.91};
        for (double y : {0.0, 0.3}) c.copper(box(m, 20, 0, y, 10, y + 0.2));
        c.copper(box(m, 20, 9.8, 0, 10, 0.5));
        c.pin({box(m, 20, 0, 0, 0.5, 0.2)});
        c.pin({box(m, 20, 0, 0.3, 0.5, 0.5)});
        const double fine = 96.2588;
        c.check("hairpin", fine, 0.1, "Exact: here a fixed number, from cells of 0.02");
        c.check("hairpin", fine, 0.05, "Exact: here a fixed number, from cells of 0.02");
    }
    if (asked("mixed sizes")) {   // Tiles with cells of different sizes side by side, at random. Finer cells can only give the current more freedom, so
        // every mixture lies between all coarse and all fine. Copper cut or shorted where two sizes meet would not.
        uint64_t seed = 7;
        const auto random = [&](int n) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return int(seed % n); };
        std::vector<Case> cases;
        const Vec m{10.07, 9.91};
        for (double turn : {0., 20., 45., 90., 200.}) {
            Case c(2);  // a hairpin of two tracks 0.1 mm apart, through a via to a plane with a slot and a hole, back up
            for (double y : {0.0, 0.3}) c.copper(box(m, turn, 0, y, 10, y + 0.2));
            c.copper(box(m, turn, 9.8, 0, 10, 0.5));
            c.pin({box(m, turn, 0, 0, 0.5, 0.2)});
            c.b.vias.push_back({1, 0, 1, m + kicad::turned({0.4, 0.4}, turn), 0.1});
            c.copper(box(m, turn, -1, -3, 11, 0.9), 1); c.copper(box(m, turn, -1, 1.2, 11, 4), 1);
            c.copper(box(m, turn, 7, 0.8, 7.3, 1.3), 1);
            c.b.bare_holes.push_back({{m + kicad::turned({8, 2}, turn), m + kicad::turned({9, 3}, turn)}, 0.4});
            c.pin({box(m, turn, 9, 3.2, 10.5, 3.8)}, 1);
            cases.push_back(std::move(c));
        }
        const auto start = std::chrono::steady_clock::now();
        int tries = 0, largest = 0;
        double most = 0;
        for (const Case& c : cases) for (double cell : {0.8, 0.37}) {
            const auto ohms = [&](std::vector<unsigned char> levels) {
                Conductor q(c.b, 1, cell, c.pins, std::move(levels));
                Sparse solver(1);
                const double r = -q.solve(c.pins, {{1, -1}}, solver)[0].volts[1];
                largest = std::max(largest, int(q.elements.size()));
                return r;
            };
            const size_t tiles = Conductor(c.b, 1, cell, c.pins).level.size();
            const double low = ohms({}), high = ohms(std::vector<unsigned char>(tiles, 3));
            for (int t = 0; t < 40; t++) {
                std::vector<unsigned char> levels(tiles);
                const int rare = t < 30 ? 1 + random(6) : 40;  // and a few with very small cells right beside the largest
                for (auto& v : levels) v = random(rare) ? 0 : random(t < 30 ? 4 : 7);
                const double r = ohms(levels), over = std::max(low / r - 1, r / high - 1);
                if (getenv("EACH") && over > 5e-4) printf("mixture %d: %.6g, coarse %.6g, fine %.6g\n", tries, r, low, high);
                tries++;
                most = std::max(most, over);
            }
        }
        printf("mixed sizes | %d | %.1e | 0.001 | %.0f | %d mixtures, each between all coarse and all fine\n", largest, most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), tries);
    }
    if (asked("two loose pieces")) {   // two pieces that don't touch: it has to say so
        Case c;
        c.pin({box({10, 10}, 0, 0, 0, 1, 1)});
        c.pin({box({12, 10}, 0, 0, 0, 1, 1)});
        try { c.squares(0.2); puts("two loose pieces | 0 | WRONG | 0 | 0 | it gave an answer"); }
        catch (const std::exception& e) { printf("two loose pieces | 0 | refused | 0 | 0 | %s\n", e.what()); }
    }
}
