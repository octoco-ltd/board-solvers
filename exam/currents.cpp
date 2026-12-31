// currents.cpp: is the current right in every track, via and area? Where the answer is known: Kirchhoff, symmetry, squares.
//   currents            all cases, one line each: name | cells | error | what it says | ms | remark
#include "../src/dc/currents.hpp"
#include <array>
#include <chrono>
#include <random>

static const double pi = std::acos(-1.0);

struct Case {
    Board b;
    std::vector<Terminal> pins;
    std::vector<double> amps;
    explicit Case(int layers = 1) {
        for (int i = 0; i < layers; i++) { b.layers.push_back("L" + std::to_string(i + 1)); b.thick.push_back(0.035); if (i) b.gap.push_back(1.5); }
        b.nets = {"", "N"};
    }
    void copper(Shape s, int layer = 0) { b.copper.push_back({1, layer, std::move(s)}); }
    void pin(Shape s, double a, int layer = 0) {
        const std::string name = "P." + std::to_string(pins.size() + 1);
        copper(s, layer);  // a pad is copper as well, as in a board that was read
        b.pads.push_back({name, 1, false, {layer}, {std::move(s)}, false, {}});
        pins.push_back({name, {int(b.pads.size()) - 1}});
        amps.push_back(a);
    }
    std::vector<Load> loads(int* cells, double cell = 0) const {
        const Carried a = carried(b, 1, pins, {amps}, cell);
        *cells += a.cells;
        return a.loads[0];
    }
};
static Shape track(Vec a, Vec b, double wide) { return {{a, b}, wide / 2}; }
static Shape disc(Vec m, double r) { return {{m, m}, r}; }
static Shape box(Vec m, double degrees, double x0, double y0, double x1, double y1) {
    std::vector<Vec> p{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    for (Vec& v : p) v = m + kicad::turned(v, degrees);
    return kicad::polygon(p);
}

static Shape ring(Vec m, double inner, double outer) {
    std::vector<Vec> p;
    const int n = 720;
    for (int i = 0; i <= n; i++) p.push_back(m + kicad::turned({outer, 0}, 360.0 * i / n));
    for (int i = n; i >= 0; i--) p.push_back(m + kicad::turned({inner, 0}, 360.0 * i / n));
    return kicad::polygon(p);
}

struct Tally {  // against the largest current of the net
    const char* name;
    double worst = 0, says = 0;
    int cells = 0, count = 0, outside = 0;
    std::string where;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    void add(const Load* l, double right, double across, double largest, const std::string& what) {  // across: mm2 of copper it goes through
        const double got = l ? l->amps : 0, off = l ? l->off : 0, wrong = l && std::abs(l->across / across - 1) > 1e-9 ? 1 : std::abs(got - right) / largest;
        count++; outside += wrong > off / largest; says = std::max(says, off / largest);
        if (getenv("EACH")) printf("%s: %s: %.5f, right %.5f, off by at most %.5f\n", name, what.c_str(), got, right, off);
        if (wrong > worst) { worst = wrong; where = what; }
    }
    ~Tally() {
        printf("%s | %d | %.2e | %.2e | %.1f | %d of them; outside what they say: %d; worst: %s\n", name, cells, worst, says,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), count, outside, where.c_str());
    }
};
static const Load* of(const std::vector<Load>& all, Thing::Kind kind, int index, int layer = -1) {
    for (const Load& l : all) if (l.what.kind == kind && (kind == Thing::area || l.what.index == index) && (layer < 0 || l.what.layer == layer)) return &l;
    return nullptr;
}

// A tree of tracks. What flows in each is what its far side takes, whatever its length, width or slope.
static void trees() {
    Tally tally{"every track of a tree"};
    std::mt19937 dice(5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    for (int k = 0; k < 40; k++) {
        Case c;
        const double turn = k % 2 ? any(0, 90) : 0;
        const Vec m{50 + any(0, 1), 50 + any(0, 1)};
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        // a trunk with branches to both sides, and from some of those a twig
        const int n = 3 + int(any(0, 5));
        const double every = any(2.5, 5), trunk = any(0.25, 1.2);
        std::vector<double> takes, right;
        std::vector<std::pair<Vec, Vec>> tracks;
        std::vector<double> wide;
        double all = 0;
        for (int i = 0; i < n; i++) {
            const double a = any(0.1, 1), twig = any(0, 1) < 0.5 ? any(0.1, 1) : 0, w = any(0.12, 0.5), l = std::max(any(1.5, 4), (trunk / 2 + 2 * w) / 0.6) * (i % 2 ? 1 : -1), lean = any(-0.5, 0.5);
            takes.push_back(a + twig); all += a + twig;
            const Vec foot = at(i * every, 0), half = at(i * every + lean * 0.5, l * 0.6), end = at(i * every + lean, l);
            if (twig > 0) {
                tracks.push_back({foot, half}); right.push_back(a + twig); wide.push_back(w);
                tracks.push_back({half, end}); right.push_back(a); wide.push_back(w);
                const Vec far = half + kicad::turned({1.4, 0}, turn);
                tracks.push_back({half, far}); right.push_back(twig); wide.push_back(any(0.12, 0.3));
                c.pin(disc(far, 0.05), -twig);
            } else { tracks.push_back({foot, end}); right.push_back(a); wide.push_back(w); }
            c.pin(disc(end, 0.05), -a);
        }
        c.pin(disc(at(-3, 0), 0.05), all);
        double left = all;
        for (int i = 0; i < n; i++) { tracks.push_back({at(i ? (i - 1) * every : -3, 0), at(i * every, 0)}); right.push_back(left); wide.push_back(trunk); left -= takes[i]; }
        const int first = int(c.b.copper.size());
        for (size_t i = 0; i < tracks.size(); i++) c.copper(track(tracks[i].first, tracks[i].second, wide[i]));
        const std::vector<Load> loads = c.loads(&tally.cells);
        for (size_t i = 0; i < tracks.size(); i++) {
            const Load* l = of(loads, Thing::track, first + int(i));
            char what[120];
            snprintf(what, sizeof what, "net %d, track %d of %d, %.2f wide", k, int(i), int(tracks.size()), wide[i]);
            tally.add(l, right[i], wide[i] * 0.035, all, what);
        }
    }
}
// A track that goes to and fro, with less copper than air between its legs: all of the current is in every leg, whatever lies next to it.
static void to_and_fro() {
    Tally tally{"a track to and fro"};
    for (double turn : {0., 20.}) for (double wide : {0.1, 0.25}) for (double gap : {0.09, 0.2}) for (double tall : {5 * wide, 1.5}) {  // so short that no formula takes the place of a leg, and longer
        Case c;
        const Vec m{20.03, 19.98};
        const int legs = 9;
        const double every = wide + gap;
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        for (int i = 0; i < legs; i++) c.copper(track(at(i * every, 0), at(i * every, tall), wide));
        for (int i = 0; i + 1 < legs; i++) c.copper(track(at(i * every, i % 2 ? 0 : tall), at((i + 1) * every, i % 2 ? 0 : tall), wide));
        c.pin(disc(at(0, 0), 0.04), 1);
        c.pin(disc(at((legs - 1) * every, tall), 0.04), -1);
        const std::vector<Load> loads = c.loads(&tally.cells, tall < 1.5 ? 0.3 : 0);  // the short ones with cells that are wider than what lies between two legs
        for (int i = 0; i < legs; i++) {
            char what[120];
            snprintf(what, sizeof what, "%.2f wide, %.2f between, %.2f long, turned %.0f, leg %d", wide, gap, tall, turn, i);
            tally.add(of(loads, Thing::track, i), 1, wide * 0.035, 1, what);
        }
    }
}
// A track leaves another at a sharp angle and soon turns again, with cells hardly smaller than what lies between the fork and the turn: as #RESET on
// NVIDIA's Jetson Nano, where the current of the other track was counted as well.
static void forks() {
    Tally tally{"short tracks at a fork"};
    for (double turn : {0., 90., 17.}) for (double angle : {30., 45., 60.}) for (double leg : {0.5, 0.57, 0.8}) for (double cell : {0.26, 0.17}) {
        Case c;
        const double wide = 0.15;
        const Vec m{20.03, 19.98}, d = kicad::turned({1, 0}, 90 - angle), fork{0, 0}, bend = d * leg;
        const auto at = [&](Vec p) { return m + kicad::turned(p, turn); };
        c.copper(track(at({0, 6}), at({0, -6}), wide));
        c.copper(track(at(fork), at(bend), wide));
        c.copper(track(at(bend), at(bend + Vec{1.5, 0}), wide));
        c.pin(disc(at({0, 6}), 0.05), 1);
        c.pin(disc(at({0, -6}), 0.05), -0.9);
        c.pin(disc(at(bend + Vec{1.5, 0}), 0.05), -0.1);
        const std::vector<Load> loads = c.loads(&tally.cells, cell);
        for (int i : {0, 1, 2}) {
            char what[120];
            snprintf(what, sizeof what, "%.0f degrees, %.2f long, cells of %.2f, turned %.0f, track %d", angle, leg, cell, turn, i);
            tally.add(of(loads, Thing::track, i), i ? 0.1 : 1, wide * 0.035, 1, what);
        }
    }
}
// Vias at the same distance from the middle of two round plates: each carries the same. Through a third plate that takes nothing.
static void circle() {
    Tally tally{"vias in a circle"};
    for (int n : {3, 7, 12}) for (int layers : {2, 3}) {
        Case c(layers);
        const Vec m{20.03, 19.98};
        for (int l : {0, layers - 1}) c.copper(disc(m, 6), l);
        for (int i = 0; i < n; i++) c.b.vias.push_back({1, 0, layers - 1, m + kicad::turned({2.5, 0}, 360.0 * i / n + 7), 0.15});
        c.pin(disc(m, 0.5), 3);
        c.pin(disc(m, 0.5), -3, layers - 1);
        const std::vector<Load> loads = c.loads(&tally.cells);
        for (int i = 0; i < n; i++) { const Load* l = of(loads, Thing::via, i); tally.add(l, 3.0 / n, pi * (0.168 * 0.168 - 0.15 * 0.15), 3, std::to_string(n) + " vias, " + std::to_string(layers) + " layers, via " + std::to_string(i)); }
    }
}
// Vias anywhere between two large round plates, the current in at one place above and out at another below. How it divides follows from the voltage that a point gives in
// a round plate (Neumann's function: the point and its mirror image). It hardly shows in the heat, so cells that are fine for that can be far too large for this (CHASSIS on CERN's VME WREN was 6% off).
static void anywhere() {
    Tally tally{"vias anywhere in a plane"};
    std::mt19937 dice(5);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    for (int k = 0; k < 24; k++) {
        const double R = any(30, 60), r = any(0.1, 0.2), plating = 0.018;
        const int n = 2 + k % 7;
        const Vec m{70.03, 69.98};
        std::vector<Vec> at;  // the way in, the way out, the vias
        while (int(at.size()) < n + 2) {
            const Vec p{any(-R, R), any(-R, R)};
            bool fits = length(p) < R - 4;
            for (const Vec& q : at) fits = fits && length(p - q) > 3;
            if (fits) at.push_back(p);
        }
        // It comes and goes through a long narrow track and a via: nearly all heat is there, so for the heat alone nothing in the plates matters.
        Case c(4);
        c.copper(disc(m, R), 1); c.copper(disc(m, R), 2);
        for (int i = 0; i < n; i++) c.b.vias.push_back({1, 1, 2, m + at[size_t(i + 2)], r});
        for (int end : {0, 1}) {
            const Vec here = m + at[size_t(end)], far = here + Vec{0, end ? -25. : 25.};
            c.b.vias.push_back({1, end ? 2 : 0, end ? 3 : 1, here, r});
            c.copper(track(here, far, 0.2 + 2 * r), end ? 3 : 0);
            c.pin(disc(far, 0.1), end ? -1 : 1, end ? 3 : 0);
        }
        const auto volts = [&](Vec p, Vec q) {  // at p, for 1 A at q, in squares
            const Vec d = p - q, mirror{R * R - p.x * q.x - p.y * q.y, p.x * q.y - p.y * q.x};
            return -(std::log(std::max(length(d), r) / R) + std::log(length(mirror) / (R * R))) / (2 * pi) + (length(p) * length(p) + length(q) * length(q)) / (4 * pi * R * R);
        };
        // For each via: the volts above less those below are what its wall takes. And together they carry all of it.
        std::vector<std::vector<double>> rows(size_t(n + 1), std::vector<double>(size_t(n + 2), 0.0));
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) rows[i][j] = 2 * volts(at[size_t(i + 2)], at[size_t(j + 2)]);
            rows[i][i] += 0.035 * 1.5 / (pi * (2 * r + plating) * plating);
            rows[i][n] = 1; rows[n][i] = 1;
            rows[i][n + 1] = volts(at[size_t(i + 2)], at[0]) + volts(at[size_t(i + 2)], at[1]);
        }
        rows[n][n + 1] = 1;
        for (int i = 0; i <= n; i++) {
            int best = i;
            for (int j = i; j <= n; j++) if (std::abs(rows[j][i]) > std::abs(rows[best][i])) best = j;
            std::swap(rows[i], rows[best]);
            for (int j = 0; j <= n; j++) if (j != i) { const double f = rows[j][i] / rows[i][i]; for (int q = i; q <= n + 1; q++) rows[j][q] -= f * rows[i][q]; }
        }
        const std::vector<Load> loads = c.loads(&tally.cells);
        for (int i = 0; i < n; i++) {
            char what[120];
            snprintf(what, sizeof what, "board %d, %d vias of %.2f, via %d", k, n, 2 * r, i);
            tally.add(of(loads, Thing::via, i), std::abs(rows[i][n + 1] / rows[i][i]), pi * (2 * r + plating) * plating, 1, what);
        }
    }
}
// A closed loop of one width with a pin on two of its sides: what flows each way is by the squares of the other. The pins are as wide as the
// track and the current enters evenly over them, so it counts from their middle; a corner is 0.5587 of a square between its inner edges.
static void two_ways() {
    Tally tally{"two ways round"};
    for (double turn : {0., 33.}) for (double w : {0.15, 0.3, 0.8}) for (double tall : {6., 20.}) {
        Case c;
        const Vec m{30.03, 29.98};
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        const double wide = 15, in = w / 2, end = 1.5 * w;  // each corner is a box of its own, with legs as long as the track is wide
        for (int k = 0; k < 4; k++) {
            const double x = k & 1 ? wide : 0, y = k & 2 ? tall : 0, s = k & 1 ? -1 : 1, t = k & 2 ? -1 : 1;
            c.copper(box(m, turn, std::min(x - s * in, x + s * end), y - in, std::max(x - s * in, x + s * end), y + in));
            c.copper(box(m, turn, x - in, std::min(y - t * in, y + t * end), x + in, std::max(y - t * in, y + t * end)));
        }
        // the first pin low on the side on the left, the second one low on the side at the bottom: one corner between them, or three
        const double up = 0.4 * tall, right = 0.3 * wide, half = 0.05;
        const std::vector<std::pair<Vec, Vec>> sides{{{0, w}, {0, tall - w}}, {{w, 0}, {wide - w, 0}}, {{wide, w}, {wide, tall - w}}, {{w, tall}, {wide - w, tall}}};  // their round ends lie in the corners
        for (const auto& [a, b] : sides) c.copper(track(at(a.x, a.y), at(b.x, b.y), w));
        c.pin(box(m, turn, -in, up - half, in, up + half), 2);
        c.pin(box(m, turn, right - half, -in, right + half, in), -2);
        const double near = (up - in + right - in) / w + 0.5587, far = (2 * (wide - w) + 2 * (tall - w)) / w + 4 * 0.5587 - near;
        const std::vector<Load> loads = c.loads(&tally.cells);
        int seen = 0;
        for (int i = 0; i < int(c.b.copper.size()); i++) if (c.b.copper[i].shape.at.size() == 2) {
            char what[120];
            snprintf(what, sizeof what, "%.2f wide, %.0f tall, turned %.0f, side %d", w, tall, turn, seen);
            tally.add(of(loads, Thing::track, i), 2 * (seen++ < 2 ? far : near) / (near + far), w * 0.035, 2, what);
        }
    }
}
// Two plates and a neck between them, all one filled area: the most for each millimetre is in the neck.
static void necks() {
    Tally tally{"a neck in an area"};
    for (double turn : {0., 21., 45.}) for (double wide : {0.15, 0.3, 0.5}) {
        Case c;
        const Vec m{20.03, 19.98};
        std::vector<Vec> p{{0, 0}, {5, 0}, {5, 3}, {9, 3}, {9, 0}, {14, 0}, {14, 6}, {9, 6}, {9, 3 + wide}, {5, 3 + wide}, {5, 6}, {0, 6}};
        for (Vec& v : p) v = m + kicad::turned(v, turn);
        c.copper(kicad::polygon(p));
        c.pin(box(m, turn, 0, 0, 1, 6), 2);
        c.pin(box(m, turn, 13, 0, 14, 6), -2);
        const std::vector<Load> loads = c.loads(&tally.cells);
        const Load* l = of(loads, Thing::area, -1);
        char what[80];
        snprintf(what, sizeof what, "%.1f wide, turned %.0f", wide, turn);
        const Vec where = l ? kicad::turned(l->at - m, -turn) : Vec{};
        const bool there = where.x > 4.7 && where.x < 9.3 && where.y > 2.7 && where.y < 3.3 + wide;
        tally.add(there ? l : nullptr, 2 / wide, 0.035, 2 / wide, what);
    }
}

// Current from a round pad in a wide round plate: at a distance r it is the current over 2 pi r. The most of it over 1 mm is right beside the pad.
static void round_a_pad() {
    Tally tally{"the area round a pad"};
    for (double r : {0.6, 1.0, 2.5}) {
        Case c;
        const Vec m{20.03, 19.98};
        c.copper(disc(m, 9));
        c.pin(disc(m, r), 3);
        c.pin(ring(m, 8, 9), -3);
        double right = 0;
        for (int turn = 0; turn < 12; turn++) for (double x = r - 0.05; x < r + 0.3; x += 0.05) {  // the mean over a square of 1 mm, of what isn't pad; in its middle a spot of 0.2 mm of which a quarter or more isn't
            const Vec at = kicad::turned({x, 0}, turn * 7.5);
            Vec flow{};
            double area = 0;
            for (double v = -0.495; v < 0.5; v += 0.01) for (double u = -0.495; u < 0.5; u += 0.01) if (const Vec p = at + Vec{u, v}; length(p) > r) { flow = flow + p * (3 / (2 * pi * length(p) * length(p))); area += 1; }
            right = std::max(right, length(flow) / area);
        }
        const std::vector<Load> loads = c.loads(&tally.cells);
        const Load* l = of(loads, Thing::area, -1);
        tally.add(l, right, 0.035, right, "radius " + std::to_string(r));
    }
}

// An oval pad is no track: in it the current grows from one end to the other.
static void ovals() {
    Tally tally{"an oval pad is no track"};
    for (double turn : {0., 25.}) {
        Case c;
        const Vec m{20.03, 19.98};
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        c.pin(track(at(0, 0), at(1.4, 0), 0.6), 1);
        c.copper(track(at(1.4, 0), at(6, 0), 0.3));
        c.pin(disc(at(6, 0), 0.1), -1);
        const std::vector<Load> loads = c.loads(&tally.cells);
        tally.add(of(loads, Thing::track, 1), 1, 0.3 * 0.035, 1, "the track");
        const Load* pad = of(loads, Thing::track, 0);
        tally.count++; tally.outside += pad != nullptr;
    }
    // Long ones, with and without metal, alone and with a track of the net beside them that carries nothing
    for (double turn : {0., 25.}) for (double long_ : {3., 10., 20.}) for (int more : {0, 1, 2, 3}) {
        Case c;
        c.b.solder = more % 2 ? 0.05 : 0;
        const Vec m{20.03, 19.98};
        const auto at = [&](double x, double y) { return m + kicad::turned({x, y}, turn); };
        c.pin(track(at(0, 0), at(long_ - 0.5, 0), 0.5), 1);
        c.copper(track(at(long_ - 0.5, 0), at(long_ + 4, 0), 0.3));
        c.pin(disc(at(long_ + 4, 0), 0.1), -1);
        if (more > 1) { c.copper(track(at(long_ + 4, 0), at(long_ + 4, 1.2), 0.3)); c.copper(track(at(long_ + 4, 1.2), at(0, 1.2), 0.3)); }
        const std::vector<Load> loads = c.loads(&tally.cells);
        tally.add(of(loads, Thing::track, 1), 1, 0.3 * 0.035, 1, "the track at a pad of " + std::to_string(long_));
        const Load* pad = of(loads, Thing::track, 0);
        tally.count++; tally.outside += pad != nullptr;
    }
}

// A row of parts, soldered to pads that short tracks join: often shorter than a cell, so that one cell holds the edge of both its pads. Metal lets most of
// the current in right at that edge. Each part takes some of it, so every track carries what the parts after it take.
static void between_parts() {
    Tally tally{"short tracks between parts"};
    std::mt19937 dice(31);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    for (int k = 0; k < 24; k++) {
        Case c;
        c.b.solder = 0.05;
        const int parts = 3 + k % 4;
        const double wide = any(0.1, 0.4), degrees = k % 3 ? any(0, 90) : 0;
        const Vec along = kicad::turned({1, 0}, degrees);
        std::vector<double> takes;
        double all = 0;
        for (int i = 1; i < parts; i++) { takes.push_back(k % 2 ? any(0, 1) : i == parts - 1); all += takes.back(); }
        Vec m{20 + any(0, 1), 17 + any(0, 1)};
        std::vector<Vec> middle;
        std::vector<double> reach;
        for (int i = 0; i < parts; i++) {  // round and square pads in turn, and pads that lie at another angle than the track
            // a long lead before the first of them takes most of the voltage, so the cells round the parts stay large
            const double r = any(0.2, 0.6), gap = i == 1 && k % 4 ? any(40, 150) : wide * any(0.55, 3);
            if (i) m = m + along * (reach.back() + gap + r);
            middle.push_back(m); reach.push_back(r);
            c.pin((k + i) % 2 ? disc(m, r) : box(m, degrees + (k % 5 ? 0 : any(-20, 20)), -r, -r, r, r), i ? -takes[size_t(i) - 1] : all);
        }
        const int first = int(c.b.copper.size());
        for (int i = 1; i < parts; i++) c.copper(track(middle[size_t(i) - 1], middle[size_t(i)], wide));
        const std::vector<Load> loads = c.loads(&tally.cells, k % 2 ? 0 : any(0.1, 0.6));
        double left = all;
        for (int i = 1; i < parts; i++) {
            if (const Load* l = of(loads, Thing::track, first + i - 1)) tally.add(l, left, wide * 0.035, all, "net " + std::to_string(k) + ", track " + std::to_string(i) + ", " + std::to_string(wide).substr(0, 4) + " wide");
            left -= takes[size_t(i) - 1];
        }
    }
}

// What lies at a point: a track, an area, or nothing. The answer comes from a grid of squares that each know their own edges. Here it is counted out edge by edge, for areas with
// openings and tracks drawn in round numbers, as boards are, at points in round numbers and at others.
static void what_lies_where() {
    std::mt19937 dice(41);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    const auto step = [&](int from, int to) { return 0.05 * std::uniform_int_distribution<int>(from, to)(dice); };
    int points = 0, wrong = 0;
    std::string where = "-";
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; k < 40; k++) {
        Board b;
        b.layers = {"F.Cu"}; b.thick = {0.035}; b.nets = {"", "N"};
        const double wide = 8 + 2 * (k % 3), tall = 8;
        // an area with rows of openings, each tied to its lower edge by a bridge of no width, as KiCad writes them
        std::vector<Vec> p{{0, 0}};
        for (double x = 0.5; x < wide - 1; x += 1) {
            double y = 0.3;
            std::vector<Vec> back;
            p.push_back({x, 0});
            for (int i = 0; i < 6 && y < tall - 1.3; i++) {
                const double w = step(2, 12), h = step(2, 16);
                p.push_back({x, y});
                if (dice() % 2) { p.push_back({x, y + h}); p.push_back({x + w, y + h}); p.push_back({x + w, y}); }
                else { p.push_back({x, y + h}); p.push_back({x + h / 2, y + h / 2}); }  // a triangle, with edges at 45 degrees
                p.push_back({x, y});
                back.push_back({x, y});
                y += h + step(2, 10);
            }
            for (size_t i = back.size(); i-- > 0;) p.push_back(back[i]);
            p.push_back({x, 0});
        }
        for (Vec q : {Vec{wide, 0}, Vec{wide, tall}, Vec{0, tall}}) p.push_back(q);
        b.copper.push_back({1, 0, kicad::polygon(p)});
        for (int i = 0; i < 6; i++) b.copper.push_back({1, 0, {{{step(0, 200), step(0, 200)}, {step(0, 200), step(0, 200)}}, step(1, 5)}});
        const Places places(b, 1);
        for (int i = 0; i < 4000; i++) {
            const Vec at = i % 2 ? Vec{step(-10, 220), step(-10, 180)} : Vec{any(-0.5, 11), any(-0.5, 9)};
            const bool area = kicad::inside(at, b.copper[0].shape);
            double near = 1e30;  // to the middle of the nearest track, in half its widths
            for (size_t t = 1; t < b.copper.size(); t++) {
                const Shape& q = b.copper[t].shape;
                const Vec d = q.at[1] - q.at[0], v = at - q.at[0];
                const double all = d.x * d.x + d.y * d.y;
                near = std::min(near, length(v - d * (all > 0 ? std::clamp((v.x * d.x + v.y * d.y) / all, 0.0, 1.0) : 0.0)) / q.r);
            }
            bool on_edge = std::abs(near - 1) < 1e-9 || std::abs(near - 1.5) < 1e-9;  // there both answers are right
            for (size_t j = 0; j < p.size(); j++) {
                const Vec from = p[j], d = p[(j + 1) % p.size()] - from, v = at - from;
                const double all = d.x * d.x + d.y * d.y;
                on_edge = on_edge || length(v - d * (all > 0 ? std::clamp((v.x * d.x + v.y * d.y) / all, 0.0, 1.0) : 0.0)) < 1e-9;
            }
            if (on_edge) continue;
            points++;
            const bool copper = places.copper(0, at), right = area || near < 1;
            const Thing::Kind kind = places.at(0, at).first;
            if (copper == right && (area ? kind == Thing::area : near < 1.5 ? kind == Thing::track || kind == Thing::via : kind == Thing::area)) continue;
            if (!wrong++) { char what[120]; snprintf(what, sizeof what, "board %d at %.3f %.3f: %s", k, at.x, at.y, copper == right ? "another thing" : right ? "there is copper" : "there is none"); where = what; }
        }
    }
    printf("what lies at a point | %d | %.2e | 0 | %.1f | %d points; outside what they say: %d; worst: %s\n", points, double(wrong) / points,
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), points, wrong, where.c_str());
}

int main() { what_lies_where(); between_parts(); ovals(); trees(); to_and_fro(); forks(); circle(); anywhere(); two_ways(); necks(); round_a_pad(); }
