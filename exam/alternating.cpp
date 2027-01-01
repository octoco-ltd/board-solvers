// alternating.cpp: does src/alternating.hpp give the known answers for alternating current in copper?
// Each line: name | cells | the largest error | its limit | ms | remark
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include "../src/ac/sure.hpp"
#include "../src/parts/shapes.hpp"
#include "cross_section.hpp"
#include "known_ac.hpp"

using C = std::complex<double>;
using known::bars;
static std::vector<std::string> only;
static bool asked(const std::string& name) { return only.empty() || std::any_of(only.begin(), only.end(), [&](const std::string& o) { return name.find(o) != std::string::npos; }); }
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
constexpr double kRho = 1 / 58e6;

struct Bench {  // a board in the making: nets by number from 1, everything turned round one place
    Board b;
    std::vector<Driven> nets;
    double degrees;
    Vec middle{40.03, 39.94};
    Bench(int count, std::vector<double> gaps, double turned = 0, double thick = 0.035) : degrees(turned) {
        b.gap = gaps; b.thick.assign(gaps.size() + 1, thick); b.stackup = true; b.nets = {""};
        for (size_t i = 0; i <= gaps.size(); i++) b.layers.push_back("L" + std::to_string(i + 1));
        for (int i = 1; i <= count; i++) { b.nets.push_back("N" + std::to_string(i)); nets.push_back({i, {}, {{}}}); }
    }
    Vec at(Vec v) const { return middle + kicad::turned(v, degrees); }
    Shape box(double x0, double y0, double x1, double y1) const { return kicad::polygon({at({x0, y0}), at({x1, y0}), at({x1, y1}), at({x0, y1})}); }
    void copper(int net, int layer, Shape s) { b.copper.push_back({net, layer, std::move(s)}); }
    void pin(int net, int layer, Shape s, double amps) {
        const std::string name = "P" + std::to_string(b.pads.size() + 1);
        nets[net - 1].pins.push_back({name, {int(b.pads.size())}}); nets[net - 1].amps[0].push_back(amps);
        b.pads.push_back({name, net, false, {layer}, {std::move(s)}, false, {}});
    }
};

static void line(const std::string& name, size_t cells, double error, double limit, double ms, const std::string& remark) {
    printf("%s | %zu | %.2e | %.2e | %.1f | %s\n", name.c_str(), cells, error, limit, ms, remark.c_str());
    fflush(stdout);
}
static std::string text(const char* format, auto... v) { char s[300]; snprintf(s, sizeof s, format, v...); return s; }

// A track 1 mm wide, 0.2 mm over a plane 5 mm wide that takes its current back. The difference between 20 and 10 mm of it is what each millimetre has.
static void over_a_plane(Team& team) {
    const std::string name = "a track over a plane";
    if (!asked(name)) return;
    double worst = 0, ms = 0; size_t cells = 0; std::string where; int count = 0;
    std::map<double, C> want;
    for (double f : {1e3, 1e5, 1e6, 1e7, 1e8}) { const auto v = bars({{0, 0, 1e-3, 35e-6, 60, 9, 1.}, {0, 0.2e-3, 5e-3, 35e-6, 90, 9, -1.}}, kRho, f); want[f] = v[0].volts - v[1].volts; }
    struct Try { double degrees; std::vector<double> hertz; Vec middle = {40.03, 39.94}; };  // in the middle of 40, 40 its edges lie right on the borders of cells
    for (const auto& [degrees, hertz, middle] : std::vector<Try>{{0, {1e7}, {40, 40}}, {0, {1e5, 1e8}}, {17, {1e3, 1e6, 1e8}}, {35, {1e7}}, {45, {1e6, 1e7, 1e8}}, {26, {1e8}}}) {
        std::vector<std::vector<Alternating::Answer>> got;
        for (double l : {10., 20.}) {
            Bench q(2, {0.2}, degrees);
            q.middle = middle;
            q.copper(1, 0, q.box(0, -0.5, l, 0.5)); q.copper(2, 1, q.box(0, -2.5, l, 2.5));
            q.pin(1, 0, q.box(0, -0.5, 0.2, 0.5), 1); q.pin(1, 0, q.box(l - 0.2, -0.5, l, 0.5), -1);
            q.pin(2, 1, q.box(0, -2.5, 0.2, 2.5), -1); q.pin(2, 1, q.box(l - 0.2, -2.5, l, 2.5), 1);
            const double t0 = now();
            Alternating solver(q.b, q.nets, 0.25, [](int, int, Vec) { return 1. / 16; }, team);
            got.push_back({});
            for (double f : hertz) got.back().push_back(solver.at(f, 1e-4));
            ms += now() - t0; cells = std::max(cells, solver.cells.size());
        }
        for (size_t i = 0; i < hertz.size(); i++) {
            const C z = (got[1][i].ohm[0] - got[0][i].ohm[0]) / 10e-3, w = want[hertz[i]];
            for (const auto& [off, what] : {std::pair(std::abs(z.real() / w.real() - 1), "ohms"), std::pair(std::abs(z.imag() / w.imag() - 1), "henries")}) { count++; if (!(off <= worst)) { worst = off; where = text("%s at %g Hz, %g degrees", what, hertz[i], degrees); } }
        }
    }
    line(name, cells, worst, 0.02, ms, text("%d numbers against the cross-section, worst: %s", count, where.c_str()));
}

// Two vias go through a plane that lies between two others, through a round hole each. Their field runs along that plane and drives a current out on one face, round the rim of the hole and back on the other. By formula
// for vias much further apart than the holes are wide: ohms of a square of skin / pi times the logarithm of the one over the other, on each face, and once through the thickness at each rim. What the plane adds to the ohms
static void through_a_plane(Team& team) {
    const std::string name = "a plane that two vias go through";
    if (!asked(name)) return;
    const double t0 = now(), high = 1, r = 0.15, apart = 3, far = 24, f = 1e8, pad = r + 0.1, slit = pad + 0.01, rs = std::sqrt(known::pi * f * known::mu0 * kRho);
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    for (double hole : {0.35, 0.5}) {
        double ohms[2] = {};
        for (bool with : {false, true}) {
            Bench q(with ? 2 : 1, {high / 2, high / 2}, 0);
            const Vec a{-apart / 2, 0}, b{apart / 2, 0};
            const auto round = [&](std::vector<Vec>& p, Vec at, double wide, double from, double way) { for (int i = 0; i <= 64; i++) p.push_back(q.at(at + Vec{std::cos(from + way * i * known::pi / 32), std::sin(from + way * i * known::pi / 32)} * wide)); };
            const auto disc = [&](Vec at, double r0, double r1) { std::vector<Vec> p; round(p, at, r1, 0, 1); if (r0 > 0) round(p, at, r0, 0, -1); return kicad::polygon(p); };
            const auto plane = [&](bool both, double wide) {  // with one hole or two, each cut open towards its side
                std::vector<Vec> p{q.at({-far, 0}), q.at({-far, -far}), q.at({far, -far})};
                if (both) { p.push_back(q.at({far, 0})); round(p, b, wide, 0, -1); p.push_back(q.at({far, 0})); }
                for (Vec v : {Vec{far, far}, Vec{-far, far}, Vec{-far, 0}}) p.push_back(q.at(v));
                round(p, a, wide, known::pi, -1);
                return kicad::polygon(p);
            };
            q.copper(1, 0, plane(false, slit)); q.copper(1, 0, disc(a, 0, pad)); q.copper(1, 2, q.box(-far, -far, far, far));
            if (with) q.copper(2, 1, plane(true, hole));
            for (Vec v : {a, b}) q.b.vias.push_back({1, 0, 2, q.at(v), r});
            q.pin(1, 0, disc(a, pad - 0.03, pad), 1); q.pin(1, 0, disc(a, slit, slit + 0.03), -1);
            Alternating s(q.b, q.nets, 1, [&](int, int, Vec v) { const double e = std::min(length(v - q.at(a)), length(v - q.at(b))); return e < 2 * hole ? 0.05 : std::max(0.05, (e - hole) / 3); }, team);
            ohms[with] = s.at(f, 1e-5).ohm[0].real(); cells = std::max(cells, s.cells.size());
        }
        const double want = rs * (2 / known::pi * std::log(apart / hole) + 2 * 0.035 / (2 * known::pi * hole)), off = std::abs((ohms[1] - ohms[0]) / want - 1);
        count++; if (!(off <= worst)) { worst = off; where = text("holes of %g: it adds %.4g mohm, by formula %.4g", 2 * hole, 1e3 * (ohms[1] - ohms[0]), 1e3 * want); }
    }
    line(name, cells, worst, 0.08, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
}

// Tracks wherever they lie on the grid: what 8 mm more of one has, against the cross-section. `of`: wide, thick, how far above its plane, hertz. Its ohms, or its henries
static void tracks_on_a_grid(Team& team, const std::string& name, const std::vector<std::array<double, 4>>& of, bool henries, double limit, double certain = 0.01) {
    if (!asked(name)) return;
    double worst = 0; size_t cells = 0; std::string where; int count = 0, outside = 0;
    const double t0 = now();
    for (const auto& [wide, thick, high, f] : of) {
        const auto part = [&, f = f](C z) { return henries ? z.imag() / (2 * known::pi * f) : z.real(); };
        const auto v = bars({{0, 0, wide * 1e-3, thick * 1e-3, 24, 16, 1.}, {0, (high + thick) * 1e-3, 6e-3, thick * 1e-3, 80, 12, -1.}}, kRho, f);
        const double want = part(v[0].volts - v[1].volts) * 8e-3, unit = henries ? 1e9 : 1e3;
        for (double shift : {0.0071, 0.031, 0.062, 0.094}) {
            double is = 0, says = 0;
            for (double l : {8., 16.}) {
                Bench q(2, {high + thick}, 0, thick);  // from middle to middle
                q.middle = {40, 40 + shift};
                q.copper(1, 0, Shape{{q.at({0, 0}), q.at({l, 0})}, wide / 2}); q.copper(2, 1, q.box(-3, -3, l + 3, 3));
                for (double x : {wide / 2, l - wide / 2}) for (int layer : {0, 1}) q.pin(layer + 1, layer, q.box(x - wide / 2, -wide / 2, x + wide / 2, wide / 2), (x < 1) == (layer == 0) ? 1 : -1);
                const Sure own = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, {f}}, team, certain);
                is += (l > 10 ? 1 : -1) * part(own.at[0].ohm[0]); says += henries ? own.off[0][0].reactance / (2 * known::pi * f) : own.off[0][0].ohms; cells = std::max(cells, own.solver->cells.size());
            }
            const double off = std::abs(is / want - 1);
            count++; outside += std::abs(is - want) > says;
            const std::string one = text("%g wide, %g thick, shifted by %g: %.4g %s in 8 mm, by the cross-section %.4g", wide, thick, shift, is * unit, henries ? "nH" : "mohm", want * unit);
            if (getenv("EACH")) printf("  %s: %+.1f%%, says %.1f%%\n", one.c_str(), 100 * (is / want - 1), 100 * says / want);
            if (!(off <= worst)) { worst = off; where = one; }
        }
    }
    line(name, cells, outside ? 1 : worst, limit, now() - t0, text("%d of them, %d outside what it says; worst: %s", count, outside, where.c_str()));
}
static void thick_tracks(Team& team) {
    // Two or three cells across to begin with. Two halves with the same current leave none to crowd at the edges: 2 to 18% of the ohms were missing, where it said 5%
    tracks_on_a_grid(team, "thick tracks wherever they lie on the grid", {{0.3, 0.105, 0.469, 1.5e7}, {0.127, 0.035, 0.5, 2e7}}, false, 0.05);
    // As long as the current is even through the copper, each edge of a narrow track feels the other: up to 7% of the henries were missing, the more the smaller the cells
    tracks_on_a_grid(team, "narrow thick tracks, their henries", {{0.127, 0.07, 0.2, 9.2e4}, {0.2, 0.07, 0.2, 1e5}}, true, 0.03, 0.003);
}

// A thin wire over a large sheet: how much of the current comes back within some distance of it. By formula for an endless sheet.
static void over_a_sheet(Team& team) {
    const std::string name = "a wire over a large sheet";
    if (!asked(name)) return;
    const double height = 1, half = 40, l = 80;
    double worst = 0, ms = 0; std::string where; size_t cells = 0;
    Bench q(2, {height}, 11);
    q.copper(1, 0, q.box(0, -0.1, l, 0.1)); q.copper(2, 1, q.box(-10, -half, l + 10, half));
    q.pin(1, 0, q.box(0, -0.1, 0.2, 0.1), 1); q.pin(1, 0, q.box(l - 0.2, -0.1, l, 0.1), -1);
    q.pin(2, 1, q.box(0, -0.1, 0.2, 0.1), -1); q.pin(2, 1, q.box(l - 0.2, -0.1, l, 0.1), 1);
    const double t0 = now();
    const auto away = [&](Vec at) { const Vec v = kicad::turned(at - q.middle, -q.degrees); return std::hypot(v.x - std::clamp(v.x, 0., l), v.y, height); };
    Alternating solver(q.b, q.nets, 2, [&](int net, int, Vec at) { return net ? away(at) / 3 : 0.1; }, team);
    cells = solver.cells.size();
    const known::WireOverSheet sheet{height * 1e-3, kRho / 35e-6, 0};
    for (double f : {3e4, 1e5, 1e6}) {
        const auto a = solver.at(f, 1e-4);
        for (double y : {1., 3.}) {  // over the middle 10 mm of its length
            const C got = solver.flow(a, 0, 1, q.at({l / 2 - 5, -y}), q.at({l / 2 + 5, -y}), q.at({l / 2 - 5, y})), want = known::WireOverSheet{sheet.h, sheet.sheet, f}.within(y * 1e-3);
            const double off = std::abs(got + want);
            if (!(off <= worst)) { worst = off; where = text("within %g mm at %g Hz: %.4f%+.4fj, by formula %.4f%+.4fj", y, f, -got.real(), -got.imag(), want.real(), want.imag()); }
        }
    }
    ms = now() - t0;
    line(name, cells, worst, 0.02, ms, where);
}

// The same as somebody would ask it: on a large plane the solver starts with large cells, and has to find out by itself that the current comes back in a strip under the track. Against small cells
// there from the start, which the case above holds against the cross-section. A hole or a drill far away must not change what it finds.
static void asked_over_a_plane(Team& team) {
    const std::string name = "what it says of a track over a large plane";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0, outside = 0;
    const std::vector<double> hertz{1e5, 1e6, 3e7};
    struct Try { const char* what; double wide, high, aside; bool hole; };
    for (const Try& t : {Try{"with a hole in it", 1, 0.2, 0, true}, Try{"without a hole", 1, 0.2, 0, false}, Try{"off the lattice", 1, 0.2, 0.7, true}, Try{"a narrow track far above", 0.2, 0.8, 0.3, true}}) {
        Bench q(2, {t.high + 0.035}, 0);
        q.middle = {0, 0};
        const auto box = [&](double x0, double x1) { return q.box(x0, t.aside - t.wide / 2, x1, t.aside + t.wide / 2); };
        q.copper(1, 0, box(0, 40));
        Shape plane = q.box(-1, -20, 41, 20);
        if (t.hole) { plane = kicad::polygon({{-1, -20}, {41, -20}, {41, 20}, {-1, 20}, {-1, -20}, {30, 6}, {30, 10}, {34, 10}, {34, 6}, {30, 6}}); q.b.vias.push_back({2, 0, 1, {34, -8}, 0.5}); }
        q.copper(2, 1, plane);
        for (int n : {1, 2}) { q.pin(n, n - 1, box(0, 0.5), n == 1 ? 1 : -1); q.pin(n, n - 1, box(39.5, 40), n == 1 ? -1 : 1); }
        const Alternating::Size small = [&](int net, int, Vec v) { return net == 0 ? t.wide / 8 : std::abs(v.y - t.aside) < 4 ? 0.25 : 4.; };
        Alternating fine(q.b, q.nets, 0.5, small, team);
        const Sure s = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, hertz}, team);
        cells = std::max(cells, s.solver->cells.size());
        for (size_t f = 0; f < hertz.size(); f++) {
            const C is = s.at[f].ohm[0], want = fine.at(hertz[f], 1e-3).ohm[0];
            for (const auto& [v, w, says, what] : {std::tuple(is.real(), want.real(), s.off[f][0].ohms, "ohms"), std::tuple(is.imag(), want.imag(), s.off[f][0].reactance, "henries")}) {
                const double off = std::abs(v / w - 1);
                count++; outside += std::abs(v - w) > says;
                if (getenv("EACH")) printf("  %s, %g Hz, %s: %.2f%% off, says %.2f%%\n", t.what, hertz[f], what, 100 * off, 100 * says / v);
                if (!(off <= worst)) { worst = off; where = text("%s, %s at %g Hz, says %.1f%%", t.what, what, hertz[f], 100 * says / v); }
            }
        }
    }
    line(name, cells, outside ? 1 : worst, 0.05, now() - t0, text("%d numbers, %d outside what it says; worst: %s", count, outside, where.c_str()));
}

// The same with first cells of 2 mm, as on a large board: a track over a plane, and one between two areas of a net on its own layer, which then share a cell with it. The current comes back in their
// edges, and nothing in those large cells shows that. Against small cells from the start.
static void large_cells_first(Team& team) {
    const std::string name = "what it says where it begins with large cells";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0, most = 0; std::string where; size_t cells = 0; int count = 0, outside = 0, rounds = 0;
    const std::vector<double> hertz{1e5, 1e7, 1e8};
    for (bool beside : {false, true}) for (double wide : {0.2, 1.}) {
        const double gap = beside ? wide : 0, edge = wide / 2 + gap, l = 30, far = 12;
        Bench q(2, {0.235}, 0);
        q.middle = {0.013, 0.031};
        const auto track = [&](double x0, double x1) { return q.box(x0, -wide / 2, x1, wide / 2); };
        q.copper(1, 0, track(0, l));
        if (beside) { q.copper(2, 0, q.box(-1, edge, l + 1, edge + far)); q.copper(2, 0, q.box(-1, -edge - far, l + 1, -edge)); for (double x : {-2., l + 1}) q.copper(2, 0, q.box(x, -edge - far, x + 1, edge + far)); }
        else q.copper(2, 1, q.box(-1, -far, l + 1, far));
        for (double x : {0., l - 0.2}) { q.pin(1, 0, track(x, x + 0.2), x == 0 ? 1 : -1); q.pin(2, beside ? 0 : 1, beside ? q.box(x, edge, x + 0.2, edge + 0.2) : track(x, x + 0.2), x == 0 ? -1 : 1); }
        const Alternating::Size small = [&](int net, int, Vec v) { const double y = std::max(0., std::abs(v.y - q.middle.y) - edge); return net == 0 ? wide / 6 : beside ? std::max(wide / 6, y / 5) : std::max(0.125, std::abs(v.y) / 6); };
        Alternating fine(q.b, q.nets, 0.5, small, team);
        const Sure s = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, hertz}, team, 0.01, 2, [&](Alternating&, const std::vector<Alternating::Answer>& n, double) { for (const auto& a : n) rounds = std::max(rounds, a.rounds); });
        cells = std::max(cells, s.solver->cells.size());
        for (size_t f = 0; f < hertz.size(); f++) {
            const C is = s.at[f].ohm[0], want = fine.at(hertz[f], 1e-3).ohm[0];
            most = std::max(most, std::abs(is / want - 1.));
            for (const auto& [v, w, says, what] : {std::tuple(is.real(), want.real(), s.off[f][0].ohms, "ohms"), std::tuple(is.imag(), want.imag(), s.off[f][0].reactance, "henries")}) {
                const double off = std::abs(v / w - 1);
                count++; outside += std::abs(v - w) > says;
                if (getenv("EACH")) printf("  %g wide %s, %g Hz, %s: %.2f%% off, says %.2f%%\n", wide, beside ? "between two areas" : "over a plane", hertz[f], what, 100 * off, 100 * says / v);
                if (!(off <= worst)) { worst = off; where = text("%g wide %s, %s at %g Hz, says %.1f%%", wide, beside ? "between two areas" : "over a plane", what, hertz[f], 100 * says / v); }
            }
        }
    }
    // It was asked to have the volts within 1%, and has to: that it says more doubt isn't enough
    // And cells of 2 mm beside others of 0.03 must not make the way there long
    constexpr int kRounds = 60;
    // Nor may small ones be needed everywhere: when a large cell sees what runs above it, half as many do
    constexpr size_t kCells = 70'000;
    line(name, cells, outside || most > 0.01 || rounds > kRounds || cells > kCells ? 1 : worst, 0.05, now() - t0, text("%d numbers, %d outside what it says; volts within %.2f%% where 1%% was asked; at most %d rounds (%d allowed) and %zu cells (%zu allowed); worst: %s", count, outside, 100 * most, rounds, kRounds, cells, kCells, where.c_str()));
}

// Parts between nets, against the laws they obey. A track over a plane, driven at the one end and closed at the other: by a pin's current of its own, by a part, or by two parts side by side.
static void parts(Team& team) {
    const std::string name = "parts between nets";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    const auto same = [&](C got, C want, C size, const char* what, double f) { count++; const double off = std::abs(got - want) / std::abs(size); if (!(off <= worst)) { worst = off; where = text("%s at %g Hz", what, f); } };
    const auto board = [](bool given) {
        Bench q(2, {0.2}, 20);
        q.copper(1, 0, q.box(0, -0.5, 10, 0.5)); q.copper(2, 1, q.box(-1, -2.5, 11, 2.5));
        q.pin(1, 0, q.box(0, -0.5, 0.2, 0.5), 1); q.pin(1, 0, q.box(9.8, -0.5, 10, 0.5), given ? -1 : 0);
        q.pin(2, 1, q.box(0, -0.5, 0.2, 0.5), -1); q.pin(2, 1, q.box(9.8, -0.5, 10, 0.5), given ? 1 : 0);
        return q;
    };
    const auto size = [](int, int, Vec) { return 0.125; };
    const Bench a = board(true), b = board(false);
    Alternating direct(a.b, a.nets, 0.5, size, team), one(b.b, b.nets, 0.5, size, team, 4, {{1, 3}}), two(b.b, b.nets, 0.5, size, team, 4, {{1, 3}, {1, 3}});
    cells = direct.cells.size();
    for (double f : {1e4, 1e6, 3e7}) {
        const C w(0, 2 * known::pi * f), coil = 0.01 + w * 2e-9, cap = 0.02 + 1. / (w * 1e-7);
        const auto want = direct.at(f, 1e-6);
        const C line = want.ohm[0];
        const auto shorted = one.at(f, 1e-6, {0}), closed = one.at(f, 1e-6, {coil}), both = two.at(f, 1e-6, {coil, cap});
        same(shorted.ohm[0], line, line, "a part of 0 ohms", f);
        same(closed.ohm[0] - coil, line, line, "a coil at the end", f);
        const C beside = coil * cap / (coil + cap), all = line + beside;
        same(both.ohm[0], all, std::abs(line) + std::abs(coil), "a coil and a capacitor at the end", f);
        same(both.through[0][0], cap / (coil + cap), std::max(1., std::abs(cap / (coil + cap))), "what the coil takes", f);
        same(both.through[0][0] + both.through[0][1], 1, 1, "all that comes back", f);
        same(both.volts[0][1] - both.volts[0][3], beside, std::abs(coil) , "the volts across both", f);
        same(both.volts[0][0] - both.volts[0][2], all, std::abs(line) + std::abs(coil), "the volts at the drive", f);
    }
    line(name, cells, worst, 1e-3, now() - t0, text("%d numbers, worst: %s", count, where.c_str()));
}

// Frequencies between two that were solved, put together from those: against solving each of them. 1 A into each pin of a plane and out at its first one, and the same in a plane below it.
static void in_between(Team& team) {
    const std::string name = "frequencies between two that were solved";
    if (!asked(name)) return;
    const double t0 = now();
    Bench q(2, {0.2}, 20);
    q.copper(1, 0, q.box(0, 0, 20, 14)); q.copper(2, 1, q.box(-2, -2, 22, 9)); q.copper(2, 1, q.box(-2, 9, 9.5, 16));
    for (Vec p : {Vec{3, 3}, Vec{16, 4}, Vec{9, 12}}) { q.pin(1, 0, q.box(p.x, p.y, p.x + 0.6, p.y + 0.6), 0); q.pin(2, 1, q.box(p.x - 1, p.y - 0.2, p.x - 0.6, p.y + 0.6), 0); }
    const size_t states = 4;
    for (size_t n = 0; n < 2; n++) { q.nets[n].amps.assign(states, std::vector<double>(3, 0.0)); for (size_t k = 1; k < 3; k++) { q.nets[n].amps[2 * n + k - 1][0] = -1; q.nets[n].amps[2 * n + k - 1][k] = 1; } }
    Alternating a(q.b, q.nets, 0.5, [](int, int, Vec) { return 1.; }, team);
    a.keep_faces();
    Alternating::Family family;
    for (double f : {1e8, 1e5}) { auto z = a.at(f, 5e-3, {}, nullptr, false, true); family.learn(z); }
    double worst = 0; std::string where; int outside = 0, count = 0;
    for (double f : {3e6, 6e5, 2e7, 2e5, 5e7}) {
        Alternating::Between says{0, 0};
        const std::vector<C> got = a.between(family, f, {5e-3, 0.05}, says), want = a.at(f, 1e-5).ohm;
        for (size_t i = 0; i < states; i++) for (size_t j = 0; j < states; j++) {
            const C g = got[i * states + j], z = want[i * states + j], own = want[i * states + i], other = want[j * states + j];
            const double all = std::abs(g - z) / std::sqrt(std::abs(own * other)), ohms = std::abs(g.real() - z.real()) / std::sqrt(own.real() * other.real());
            count++;
            if (all > says.volts + 1e-4 || ohms > says.ohms + 1e-3) outside++;
            if (!(std::max(all, ohms / 10) <= worst)) { worst = std::max(all, ohms / 10); where = text("%g Hz, %zu and %zu: %.2g, it says %.2g; the ohms alone %.2g, it says %.2g", f, i, j, all, says.volts, ohms, says.ohms); }
        }
    }
    line(name, a.cells.size(), outside ? 1 : worst, 5e-3, now() - t0, text("%d numbers, %d outside what it says; worst: %s", count, outside, where.c_str()));
}

// The leg of a part and the wall of a via as the frequency rises: a round wire is known exactly, and a tube so thin that it could be rolled out flat is a sheet with the field on one side
static void round_things() {
    const std::string name = "a leg and a via as the frequency rises";
    if (!asked(name)) return;
    double worst = 0; std::string where; int count = 0;
    for (double f = 1e3; f < 2e9; f *= 3) for (double r : {0.1, 0.3, 0.6}) {
        const double w = 2 * known::pi * f;
        const C wire = Alternating::in_a_wire(r, 5.8e4, w) * kRho / (known::pi * r * r * 1e-6), want = known::round_wire(r * 1e-3, kRho, f);
        const C g = std::sqrt(C(0, w * known::mu0 / kRho)), wall = Alternating::in_a_tube(1e9, 0.025, 5.8e4, w) * kRho / 25e-6, sheet = g * kRho * (1. + std::exp(-2. * g * 25e-6)) / (1. - std::exp(-2. * g * 25e-6));
        for (const auto& [got, is] : {std::pair(wire, want), std::pair(wall, sheet)}) { count++; const double off = std::abs(got / is - 1.); if (!(off <= worst)) { worst = off; where = text("%g mm at %g Hz", r, f); } }
    }
    line(name, 0, worst, 1e-9, 0, text("%d of them, worst: %s", count, where.c_str()));
}

// A wall that is round for real: its own equation, followed in small steps from the inside, where no field is, to the outside
static void round_walls() {
    const std::string name = "the wall of a via is round";
    if (!asked(name)) return;
    double worst = 0; std::string where; int count = 0;
    for (double f = 1e3; f < 2e9; f *= 3) for (double r : {0.05, 0.1, 0.15, 0.4}) for (double wall : {0.018, 0.025, 0.05}) {
        const double w = 2 * known::pi * f;
        const C g2(0, w * 4e-10 * known::pi * 5.8e4);  // for each mm2
        const int steps = 4000;
        const double h = wall / steps;
        C u = 1, du = 0;
        const auto bends = [&](double at, C v, C dv) { return g2 * v - dv / at; };
        for (int i = 0; i < steps; i++) {
            const double at = r + i * h;
            const C a1 = du, b1 = bends(at, u, du), a2 = du + h / 2 * b1, b2 = bends(at + h / 2, u + h / 2 * a1, a2), a3 = du + h / 2 * b2, b3 = bends(at + h / 2, u + h / 2 * a2, a3), a4 = du + h * b3, b4 = bends(at + h, u + h * a3, a4);
            u += h / 6 * (a1 + 2. * a2 + 2. * a3 + a4); du += h / 6 * (b1 + 2. * b2 + 2. * b3 + b4);
        }
        // times the steady ohms: volts at its skin over all the current, which is what goes round it
        const C is = g2 * u / (2 * known::pi * (r + wall) * du) * (known::pi * wall * (2 * r + wall)), got = Alternating::in_a_tube(r, wall, 5.8e4, w);
        count++; const double off = std::abs(got / is - 1.); if (!(off <= worst)) { worst = off; where = text("inside %g, wall %g mm at %g Hz: %.4f %+.4fi times, exactly %.4f %+.4fi", r, wall, f, got.real(), got.imag(), is.real(), is.imag()); }
    }
    line(name, 0, worst, 1e-4, 0, text("%d of them, worst: %s", count, where.c_str()));
}

// A ring of flat track with a narrow slit, and a pin on both sides of it
struct Ring {
    double r, wide, height; Vec middle;
    void on(Bench& q, int net, int layer, double amps) const {
        const double slit = 0.01 / r, pin = 0.04 / r;
        const auto arc = [&](double from, double to) {
            std::vector<Vec> p;
            const int n = std::max(2, int(std::ceil((to - from) * 40)));
            for (int i = 0; i <= n; i++) { const double u = from + (to - from) * i / n; p.push_back(q.at(middle + Vec{std::cos(u), std::sin(u)} * (r + wide / 2))); }
            for (int i = n; i >= 0; i--) { const double u = from + (to - from) * i / n; p.push_back(q.at(middle + Vec{std::cos(u), std::sin(u)} * (r - wide / 2))); }
            return kicad::polygon(p);
        };
        const double end = 2 * known::pi - slit / 2;
        q.copper(net, layer, arc(slit / 2, end));
        q.pin(net, layer, arc(slit / 2, slit / 2 + pin), amps); q.pin(net, layer, arc(end - pin, end), -amps);
    }
};
// Coils of one turn: what one induces in the other, further apart and shifted, and what a sheet of copper that nobody drives does to one. All by formula.
static void rings(Team& team) {
    const double t0 = now();
    if (asked("what one ring induces in another")) {
        double worst = 0; std::string where; size_t cells = 0; int count = 0;
        for (const auto& [a, b, high, aside] : {std::array{10., 10., 1.5, 0.}, std::array{10., 6., 3., 0.}, std::array{10., 10., 2., 5.}, std::array{8., 5., 1., 9.}, std::array{6., 6., 1.5, 20.}}) {
            Bench q(2, {high}, 13);
            Ring{a, 0.3, 0, {0, 0}}.on(q, 1, 0, 1); Ring{b, 0.3, 0, {aside, 0}}.on(q, 2, 1, 0);
            Alternating s(q.b, q.nets, 0.4, [](int, int, Vec) { return 0.1; }, team);
            cells = std::max(cells, s.cells.size());
            for (double f : {1e3, 1e6}) {
                const auto z = s.at(f, 1e-5);
                const double got = (z.volts[0][2] - z.volts[0][3]).imag() / (2 * known::pi * f), want = known::rings(a * 1e-3, b * 1e-3, high * 1e-3, aside * 1e-3), off = std::abs(got / want - 1);
                if (getenv("EACH")) printf("  %g %g %g %g at %g: %.5g nH, by formula %.5g, %.2f%%\n", a, b, high, aside, f, got * 1e9, want * 1e9, 100 * (got / want - 1));
                count++; if (!(off <= worst)) { worst = off; where = text("%g and %g mm, %g over it, %g aside: %.4g nH, by formula %.4g", a, b, high, aside, got * 1e9, want * 1e9); }
            }
        }
        line("what one ring induces in another", cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
    }
    if (asked("a ring over a copper sheet")) {
        const double t1 = now();
        double worst = 0; std::string where; size_t cells = 0; int count = 0;
        const double r = 10, high = 1.5, wide = 0.3, sheet = kRho / 35e-6;
        Bench alone(1, {high}, 0), over(2, {high}, 0);
        Ring{r, wide, 0, {0, 0}}.on(alone, 1, 0, 1); Ring{r, wide, 0, {0, 0}}.on(over, 1, 0, 1);
        over.copper(2, 1, over.box(-40, -40, 40, 40));
        const auto size = [&](int net, int, Vec at) { return net ? std::max(0.5, std::hypot(std::abs(length(at - over.middle) - r), high) / 3) : 0.1; };
        Alternating s0(alone.b, alone.nets, 2, size, team), s1(over.b, over.nets, 2, size, team);
        cells = s1.cells.size();
        for (double f : {1e4, 1e5, 1e6, 1e7}) {
            const C got = s1.at(f, 1e-5).ohm[0] - s0.at(f, 1e-5).ohm[0], want = known::ring_over_copper(r * 1e-3, high * 1e-3, sheet, f);
            const double off = std::abs(got - want) / std::abs(want);
            if (getenv("EACH")) printf("  %g Hz: %.5g%+.5gj mohm, by formula %.5g%+.5gj\n", f, got.real() * 1e3, got.imag() * 1e3, want.real() * 1e3, want.imag() * 1e3);
            count++; if (!(off <= worst)) { worst = off; where = text("%g Hz: %.4g%+.4gj mohm, by formula %.4g%+.4gj", f, got.real() * 1e3, got.imag() * 1e3, want.real() * 1e3, want.imag() * 1e3); }
        }
        line("a ring over a copper sheet", cells, worst, 0.02, now() - t1, text("%d of them, worst: %s", count, where.c_str()));
    }
}

// Two tracks side by side on one layer, their currents the same way or against each other
static Bench two_tracks(double wide, double gap, double degrees, double way, double l, double moved) {
    Bench q(2, {1.5}, degrees);
    q.middle = q.middle + kicad::turned({0, moved}, degrees);
    for (int n : {1, 2}) {
        const double y = (n == 1 ? -1 : 1) * (wide + gap) / 2, i = n == 1 ? 1 : way, e = wide / 4;
        q.copper(n, 0, q.box(0, y - wide / 2, l, y + wide / 2)); q.pin(n, 0, q.box(0, y - wide / 2, e, y + wide / 2), i); q.pin(n, 0, q.box(l - e, y - wide / 2, l, y + wide / 2), -i);
    }
    return q;
}
static C two_bars(double wide, double gap, double way, double hertz) {  // volts for each metre, by their cross-section
    const auto v = bars({{0, 0, wide * 1e-3, 35e-6, 60, 9, 1.}, {(wide + gap) * 1e-3, 0, wide * 1e-3, 35e-6, 60, 9, way}}, kRho, hertz);
    return v[0].volts + way * v[1].volts;
}

// Against their cross-section: the current crowds to the far or to the near edges. Where the tracks lie on the cells must not matter: the first place is on its own what this case always asked, and at 45 degrees
// against each other, where most hangs on how an edge cuts the cells, three more places have to pass on their own too
static void side_by_side(Team& team) {
    const std::string name = "two tracks side by side";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    for (const auto& [wide, gap, degrees] : {std::array{0.5, 0.2, 0.}, std::array{0.2, 0.15, 30.}, std::array{1., 0.3, 45.}}) for (double way : {-1., 1.}) {
        const double l0 = 10 * (wide + gap), side = 0.5 / std::exp2(std::ceil(std::log2(5 / wide)));
        const std::vector<double> hertz{1e5, 1e6, 1e7, 1e8};
        const int places = degrees == 45 && way < 0 ? 4 : 1;
        for (int p = 0; p < places; p++) {
            std::vector<C> z[2];
            for (int k : {0, 1}) {
                const Bench q = two_tracks(wide, gap, degrees, way, (k + 1) * l0, p * side * std::sqrt(0.5) / places);
                Alternating s(q.b, q.nets, 0.5, [&, wide = wide](int, int, Vec) { return wide / 10; }, team);
                cells = std::max(cells, s.cells.size());
                for (double f : hertz) z[k].push_back(s.at(f, 1e-5).ohm[0]);
            }
            for (size_t f = 0; f < hertz.size(); f++) {
                const C got = (z[1][f] - z[0][f]) / (l0 * 1e-3), want = two_bars(wide, gap, way, hertz[f]);
                if (getenv("EACH")) printf("  %g wide, %g between, %+g, %g degrees, place %d, %g Hz: ohms %+.2f%% henries %+.2f%%\n", wide, gap, way, degrees, p, hertz[f], 100 * (got.real() / want.real() - 1), 100 * (got.imag() / want.imag() - 1));
                // with both the same way the field goes on for ever, so the henries of a piece hang on its length: then only the ohms
                for (const auto& [off, what] : {std::pair(std::abs(got.real() / want.real() - 1), "ohms"), std::pair(way < 0 ? std::abs(got.imag() / want.imag() - 1) : 0, "henries")}) { count++; if (!(off <= worst)) { worst = off; where = text("%s at %g Hz, %g wide, %g between, %s, %g degrees, place %d", what, hertz[f], wide, gap, way < 0 ? "against each other" : "the same way", degrees, p); } }
            }
        }
    }
    line(name, cells, worst, 0.02, now() - t0, text("%d numbers against the cross-section, worst: %s", count, where.c_str()));
}

// A track close over the edge of a plane that ends under its middle: the volts of both nearly cancel, so the little that is left over of the equations hides more than elsewhere. With low and high
// frequencies in one question it was 37% off in the ohms. Against the cross-section, and never further off than it says. The two ends come from finer cells
static void at_the_rim(Team& team) {
    const std::string name = "a track over the rim of its plane";
    if (!asked(name)) return;
    const double t0 = now(), wide = 0.2, high = 0.085, half = 3, l = 10, e = 0.1;
    double worst = 0, loose = 0; std::string where; size_t cells = 0; int count = 0, outside = 0;
    const std::vector<double> hertz{1e5, 1e7, 1e8};
    for (double degrees : {0., 31.}) {
        const auto board = [&](double long_) {
            Bench q(2, {high}, degrees);
            q.copper(1, 0, q.box(0, -wide / 2, long_, wide / 2)); q.copper(2, 1, q.box(0, 0, long_, 2 * half));
            for (double x : {0., long_ - e}) { q.pin(1, 0, q.box(x, -wide / 2, x + e, wide / 2), x == 0 ? 1 : -1); q.pin(2, 1, q.box(x, 0, x + e, wide), x == 0 ? -1 : 1); }
            return q;
        };
        std::vector<C> ends[2];
        for (int k : {0, 1}) {
            const Bench q = board(l / 2 * (k + 1));
            const auto small = [&](int net, int, Vec v) { const double y = kicad::turned(v - q.middle, -q.degrees).y; return net < 1 ? wide / 12 : std::max(wide / 12, (y - wide / 2) / 5); };
            Alternating fine(q.b, q.nets, 0.5, small, team);
            for (double f : hertz) ends[k].push_back(fine.at(f, 1e-4).ohm[0]);
        }
        const Bench q = board(l);
        const Sure s = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, hertz}, team);
        cells = std::max(cells, s.solver->cells.size());
        // Here the volts of the two currents nearly cancel, so what is left over in the equations hides more than elsewhere. Solved from nothing and only until little is left, the ohms have to stand still all the same
        loose = std::max(loose, std::abs(s.solver->at(1e8, 2e-2).ohm[0].real() / s.solver->at(1e8, 1e-5).ohm[0].real() - 1));
        for (size_t f = 0; f < hertz.size(); f++) {
            const auto v = bars({{0, 0, wide * 1e-3, 35e-6, 40, 9, 1.}, {half * 1e-3, -high * 1e-3, 2 * half * 1e-3, 35e-6, 150, 9, -1.}}, kRho, hertz[f]);
            const C want = (v[0].volts - v[1].volts) * (l * 1e-3) + 2. * ends[0][f] - ends[1][f], is = s.at[f].ohm[0];
            for (const auto& [v1, w, says, what] : {std::tuple(is.real(), want.real(), s.off[f][0].ohms, "ohms"), std::tuple(is.imag(), want.imag(), s.off[f][0].reactance, "henries")}) {
                const double off = std::abs(v1 / w - 1);
                count++; outside += std::abs(v1 - w) > says || says > 0.1 * w;
                if (getenv("EACH")) printf("  %g degrees, %g Hz, %s: %.4g, %.2f%% off, says %.2f%%\n", degrees, hertz[f], what, w, 100 * off, 100 * says / w);
                if (!(off <= worst)) { worst = off; where = text("%s at %g Hz, %g degrees, says %.1f%%", what, hertz[f], degrees, 100 * says / w); }
            }
        }
    }
    line(name, cells, outside || loose > 2e-3 ? 1 : worst, 0.05, now() - t0, text("%d numbers, %d outside what it says; solved only roughly the ohms are within %.2f%% (0.2%% allowed); worst: %s", count, outside, 100 * loose, where.c_str()));
}

// What a track picks up that lies beside another one over the same plane, from strong to weak, with the cells that the solver chooses: against the cross-section, and never further off than it says.
// Little comes across, and nothing that the driven loop needs shows which cells matter for that: with cells for that loop alone it was up to 28% off. The two ends come from finer cells
static void picked_up(Team& team) {
    const std::string name = "what a track picks up from another";
    if (!asked(name)) return;
    const double t0 = now(), half = 2.5, l = 20;
    double worst = 0, least = 1e9; std::string where; size_t cells = 0; int count = 0, outside = 0;
    const std::vector<double> hertz{1e5, 3e6, 1e8};
    for (const auto& [wide, gap, high, degrees] : {std::array{0.3, 0.2, 0.235, 0.}, std::array{0.5, 1.5, 0.235, 0.}, std::array{0.3, 1.2, 0.135, 27.}}) {
        const double first = -(wide + gap) / 2, second = -first, e = 0.2;
        const auto board = [&, wide = wide, high = high, degrees = degrees](double long_) {
            Bench q(3, {high}, degrees);
            for (int n : {1, 2}) q.copper(n, 0, q.box(0, (n == 1 ? first : second) - wide / 2, long_, (n == 1 ? first : second) + wide / 2));
            q.copper(3, 1, q.box(0, -half, long_, half));
            for (int n : {1, 2}) for (bool far_end : {false, true}) {  // the second track has an amp of its own only in the silent state
                const double y = n == 1 ? first : second, x = far_end ? long_ - e : 0, amps = (far_end ? -1 : 1) * (n == 1 ? 1. : 0.);
                q.pin(n, 0, q.box(x, y - wide / 2, x + e, y + wide / 2), amps); q.pin(3, 1, q.box(x, y - wide / 2, x + e, y + wide / 2), -amps);
            }
            q.nets[0].amps.push_back({0, 0}); q.nets[1].amps.push_back({1, -1}); q.nets[2].amps.push_back({0, 0, -1, 1});
            return q;
        };
        std::vector<C> ends[2];
        for (int k : {0, 1}) {
            const Bench q = board(l / 2 * (k + 1));
            const auto small = [&, wide = wide, high = high](int net, int, Vec v) { const double y = kicad::turned(v - q.middle, -q.degrees).y; return net < 2 ? wide / 10 : std::max(high / 4, (std::min(std::abs(y - first), std::abs(y - second)) - wide / 2) / 5); };
            Alternating fine(q.b, q.nets, 0.5, small, team);
            for (double f : hertz) ends[k].push_back(fine.at(f, 1e-4).ohm[1]);
        }
        const Bench q = board(l);
        Asked ask{q.nets, {}, [](double) { return std::vector<C>(); }, hertz};
        ask.across = {{0, 1}}; ask.silent = 1;
        const Sure s = alternating(q.b, ask, team);
        cells = std::max(cells, s.solver->cells.size());
        for (size_t f = 0; f < hertz.size(); f++) {
            const auto v = bars({{first * 1e-3, 0, wide * 1e-3, 35e-6, 24, 7, 1.}, {second * 1e-3, 0, wide * 1e-3, 35e-6, 24, 7, 0.}, {0, -high * 1e-3, 2 * half * 1e-3, 35e-6, 150, 7, -1.}}, kRho, hertz[f]);
            const C want = (v[1].volts - v[2].volts) * (l * 1e-3) + 2. * ends[0][f] - ends[1][f], is = s.at[f].ohm[1];
            const double off = std::abs(is - want) / std::abs(want), says = s.off_across[f][0] / std::abs(want);
            count++; outside += off > says || says > 0.15;
            least = std::min(least, std::abs(want) / std::abs(s.at[f].ohm[0]));
            if (getenv("EACH")) printf("  %g wide, %g between, middle %g over that of the plane, %g Hz: %.4g ohms, %.2f%% off, says %.2f%%; the long piece by finer cells %.2f%%\n", wide, gap, high, hertz[f], std::abs(want), 100 * off, 100 * says, 100 * std::abs((ends[1][f] - ends[0][f]) / (v[1].volts - v[2].volts) / (l / 2 * 1e-3) - 1.));
            if (!(off <= worst)) { worst = off; where = text("%g wide, %g between, at %g Hz, says %.1f%%", wide, gap, hertz[f], 100 * says); }
        }
    }
    line(name, cells, outside ? 1 : worst, 0.03, now() - t0, text("%d numbers, %d outside what it says, down to %.2g%% of what drives the other; worst: %s", count, outside, 100 * least, where.c_str()));
}

// The same against each other, with the cells that the solver chooses, wherever the tracks lie on them: is any number further off than it says? The two ends come from finer cells. The narrowest two
// lie in one square of the first cells, and at 100 kHz their field is a small part of what drives them: nothing else asks for finer cells there
static void facing_edges(Team& team) {
    const std::string name = "what it says between two edges";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0, outside = 0;
    const std::vector<double> hertz{1e5, 1e6, 1e7, 1e8};
    for (const auto& [wide, gap, degrees] : {std::array{1., 0.3, 45.}, std::array{0.5, 0.2, 0.}, std::array{0.2, 0.15, 10.}, std::array{1., 0.3, 30.}, std::array{0.8, 0.125, 22.}, std::array{1.95, 0.125, 7.}, std::array{0.15, 0.2, 0.}}) {
        const double l = 10 * (wide + gap);
        std::vector<C> z[2], want;
        for (int k : {0, 1}) { const Bench q = two_tracks(wide, gap, degrees, -1, (k + 1) * l / 2, 0.0125); Alternating s(q.b, q.nets, 0.5, [&, wide = wide, gap = gap](int, int, Vec) { return std::min(gap, wide) / 12; }, team); for (double f : hertz) z[k].push_back(s.at(f, 1e-5).ohm[0]); }
        for (size_t f = 0; f < hertz.size(); f++) want.push_back(z[1][f] + (two_bars(wide, gap, -1, hertz[f]) - (z[1][f] - z[0][f]) / (l / 2 * 1e-3)) * (l * 1e-3));
        for (double moved : {0., 0.01, 0.0281}) {
            const Bench q = two_tracks(wide, gap, degrees, -1, l, moved);
            const Sure s = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, hertz}, team);
            cells = std::max(cells, s.solver->cells.size());
            for (size_t f = 0; f < hertz.size(); f++) for (bool ohms : {true, false}) {
                const C is = s.at[f].ohm[0];
                const double v = ohms ? is.real() : is.imag(), w = ohms ? want[f].real() : want[f].imag(), off = std::abs(v / w - 1), says = (ohms ? s.off[f][0].ohms : s.off[f][0].reactance) / v;
                count++; outside += off > says;
                if (getenv("EACH")) printf("  %g wide, %g between, %g degrees, moved %g, %g Hz, %s: %.2f%% off, says %.2f%%%s\n", wide, gap, degrees, moved, hertz[f], ohms ? "ohms" : "henries", 100 * off, 100 * says, off > says ? "  OUTSIDE" : "");
                if (!(off <= worst)) { worst = off; where = text("%s at %g Hz, %g wide, %g between, %g degrees, says %.1f%%", ohms ? "ohms" : "henries", hertz[f], wide, gap, degrees, 100 * says); }
            }
        }
    }
    line(name, cells, outside ? 1 : worst, 0.07, now() - t0, text("%d numbers, %d outside what it says; worst: %s", count, outside, where.c_str()));
}

// A ring with ferrite behind it: a thick block, a thin sheet, and one on each side. What that adds to its henries, by formula
static void with_ferrite(Team& team) {
    const std::string name = "a ring with ferrite behind it";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    const double r = 10, f = 1e4;
    const auto henries = [&](Ferrite above, Ferrite below) {
        Bench q(1, {0.5}, 0);
        Ring{r, 0.3, 0, {0, 0}}.on(q, 1, 0, 1);
        Alternating s(q.b, q.nets, 0.4, [](int, int, Vec) { return 0.05; }, team, 4, {}, {}, above, below);
        cells = std::max(cells, s.cells.size());
        return s.at(f, 1e-5).ohm[0].imag() / (2 * known::pi * f);
    };
    const double alone = henries({}, {});
    struct Try { Ferrite above, below; };
    for (const Try& t : {Try{{}, {0.6, 100, 2000}}, Try{{}, {0.6, 100, 20}}, Try{{}, {0.6, 0.5, 100}}, Try{{0.4, 0.2, 60}, {}}, Try{{3, 1, 100}, {0.6, 1, 100}}, Try{{1, 0.3, 50}, {2, 5, 500}}}) {
        const double below = t.below.thick > 0 ? (0.5 + 0.035 / 2 + t.below.away) * 1e-3 : 1, above = t.above.thick > 0 ? (0.035 / 2 + t.above.away) * 1e-3 : 1;
        const auto from = [](const Ferrite& s) { return [&s](double k) { return s.thick > 0 ? known::from_ferrite(k, s.thick * 1e-3, s.mu) : 0.; }; };
        const double got = henries(t.above, t.below) - alone, want = known::ring_between(r * 1e-3, above, below, 1 / (2 * known::pi), from(t.above), from(t.below)).imag(), off = std::abs(got / want - 1);
        const std::string what = text("above %g thick at %g, mu %g; below %g at %g, mu %g", t.above.thick, t.above.away, t.above.mu, t.below.thick, t.below.away, t.below.mu);
        if (getenv("EACH")) printf("  %s: +%.5g nH to %.5g, by formula %.5g\n", what.c_str(), got * 1e9, alone * 1e9, want * 1e9);
        count++; if (!(off <= worst)) { worst = off; where = text("%s: %.4g nH more, by formula %.4g", what.c_str(), got * 1e9, want * 1e9); }
    }
    line(name, cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
}

// Loops of a track, and of vias and planes, against their formulas
static void loops(Team& team) {
    if (asked("a rectangle of track")) {
        const double t0 = now();
        double worst = 0; std::string where; size_t cells = 0; int count = 0;
        for (const auto& [a, b, wide, degrees] : {std::array{30., 20., 0.3, 0.}, std::array{12., 40., 0.5, 30.}, std::array{10., 10., 0.2, 45.}}) {
            Bench q(1, {1.5}, degrees);
            const double w = wide / 2, x = a / 2, y = b / 2, slit = 0.01;
            q.copper(1, 0, q.box(-x - w, -y - w, x + w, -y + w)); q.copper(1, 0, q.box(-x - w, -y - w, -x + w, y + w)); q.copper(1, 0, q.box(x - w, -y - w, x + w, y + w));
            q.copper(1, 0, q.box(-x - w, y - w, -slit / 2, y + w)); q.copper(1, 0, q.box(slit / 2, y - w, x + w, y + w));
            q.pin(1, 0, q.box(slit / 2, y - w, slit / 2 + 0.05, y + w), 1); q.pin(1, 0, q.box(-slit / 2 - 0.05, y - w, -slit / 2, y + w), -1);
            Alternating s(q.b, q.nets, 0.5, [&](int, int, Vec) { return wide / 6; }, team);
            cells = std::max(cells, s.cells.size());
            const double got = s.at(1e3, 1e-5).ohm[0].imag() / (2 * known::pi * 1e3);
            // four bars with an even current, and what opposite sides take from each other
            const double want = 2 * (known::bar_itself(a * 1e-3, wide * 1e-3, 35e-6) + known::bar_itself(b * 1e-3, wide * 1e-3, 35e-6) - known::wires(a * 1e-3, b * 1e-3) - known::wires(b * 1e-3, a * 1e-3)), off = std::abs(got / want - 1);
            if (getenv("EACH")) printf("  %g x %g, %g wide: %.5g nH, by formula %.5g\n", a, b, wide, got * 1e9, want * 1e9);
            count++; if (!(off <= worst)) { worst = off; where = text("%g x %g mm, %g wide: %.4g nH, by formula %.4g", a, b, wide, got * 1e9, want * 1e9); }
        }
        line("a rectangle of track", cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
    }
    if (asked("volts between two places of one track")) {  // a piece of one side of a rectangle: its own coil, and what the rest of the loop adds, with leads that leave at right angles
        const double t0 = now(), a = 40, b = 25, wide = 0.4, w = wide / 2, x = a / 2, y = b / 2, slit = 0.01;
        double worst = 0; std::string where; size_t cells = 0; int count = 0;
        for (const auto& [from, to] : {std::array{-10., 10.}, std::array{-15., -5.}, std::array{2., 14.}}) {
            Bench q(1, {1.5}, 20);
            q.copper(1, 0, q.box(-x - w, -y - w, x + w, -y + w)); q.copper(1, 0, q.box(-x - w, -y - w, -x + w, y + w)); q.copper(1, 0, q.box(x - w, -y - w, x + w, y + w));
            q.copper(1, 0, q.box(-x - w, y - w, -slit / 2, y + w)); q.copper(1, 0, q.box(slit / 2, y - w, x + w, y + w));
            q.pin(1, 0, q.box(slit / 2, y - w, slit / 2 + 0.05, y + w), 1); q.pin(1, 0, q.box(-slit / 2 - 0.05, y - w, -slit / 2, y + w), -1);
            for (double at : {from, to}) q.pin(1, 0, q.box(at - 0.05, -y - w, at + 0.05, -y + w), 0);
            Alternating s(q.b, q.nets, 0.5, [&](int, int, Vec) { return wide / 6; }, team);
            cells = std::max(cells, s.cells.size());
            const auto z = s.at(1e4, 1e-6);
            // between parallel wires, one from 0 to l and the other from u to v, d aside
            const auto both = [](double l, double u, double v, double d) { const auto g = [&](double t) { return t * std::asinh(t / d) - std::hypot(t, d); }; return known::mu0 / (4 * known::pi) * 1e-3 * (g(v) - g(v - l) - g(u) + g(u - l)); };
            const double l = to - from, near = wide * 0.2235 + 0.035 * 0.2235;  // the mean distance of a bar to itself
            const double left = both(l, -x - from, 0, near), right = both(l, l, x - from, near), far = both(l, -x - from, x - from, b);
            const double got = (z.volts[0][2] - z.volts[0][3]).imag() / (2 * known::pi * 1e4), want = -(known::bar_itself(l * 1e-3, wide * 1e-3, 35e-6) + left + right - far);
            if (getenv("EACH")) printf("  %g to %g: %.5g nH, by formula %.5g\n", from, to, got * 1e9, want * 1e9);
            const double off = std::abs(std::abs(got / want) - 1);
            count++; if (!(off <= worst)) { worst = off; where = text("from %g to %g mm: %.4g nH, by formula %.4g", from, to, std::abs(got) * 1e9, std::abs(want) * 1e9); }
        }
        line("volts between two places of one track", cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
    }
    // From one round pad to another, on two large planes, and back on the other plane. Where it spreads out it changes most from cell to cell
    struct Spread { double high, r, apart, part; };
    const Spread shapes[] = {{0.4, 0.5, 6, 4}, {0.2, 0.3, 4, 6}, {1.5, 0.8, 5, 5}};
    const auto bench = [](const Spread& s) {
        Bench q(2, {s.high}, 20);
        const auto disc = [&](Vec at) { std::vector<Vec> p; for (int i = 0; i < 64; i++) p.push_back(q.at(at + Vec{std::cos(i * known::pi / 32), std::sin(i * known::pi / 32)} * s.r)); return kicad::polygon(p); };
        const double far = 40;
        const Vec a{-s.apart / 2, 0}, b{s.apart / 2, 0};
        for (int n : {1, 2}) { q.copper(n, n - 1, q.box(-far, -far, far, far)); q.pin(n, n - 1, disc(a), n == 1 ? 1 : -1); q.pin(n, n - 1, disc(b), n == 1 ? -1 : 1); }
        return q;
    };
    const auto formula = [](const Spread& s, double f) { return known::spreading(s.r * 1e-3, s.apart * 1e-3, 35e-6, s.high * 1e-3, kRho, f); };
    if (asked("current that spreads between planes")) {  // on small cells, and on ones twice as large
        const double t0 = now();
        double worst = 0; std::string where; size_t cells = 0; int count = 0;
        for (double larger : {1, 2}) for (const Spread& p : shapes) {
            const Bench q = bench(p);
            const Vec a = q.at({-p.apart / 2, 0}), b = q.at({p.apart / 2, 0});
            Alternating s(q.b, q.nets, 1, [&](int, int, Vec at) { return larger * std::max(p.r, std::min(length(at - a), length(at - b))) / p.part; }, team);
            cells = std::max(cells, s.cells.size());
            for (double f : {1e5, 3e6, 1e8}) {
                const C got = s.at(f, 1e-4).ohm[0], want = formula(p, f);
                const double off = std::abs(got - want) / std::abs(want);
                count++; if (!(off <= worst)) { worst = off; where = text("%g mm high, pads of %g, %g apart, %g Hz: %.4g%+.4gj mohm, by formula %.4g%+.4gj, %zu cells", p.high, 2 * p.r, p.apart, f, got.real() * 1e3, got.imag() * 1e3, want.real() * 1e3, want.imag() * 1e3, s.cells.size()); }
            }
        }
        line("current that spreads between planes", cells, worst, 0.01, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
    }
    if (asked("what it says of current that spreads")) {  // the same as somebody would ask it: ohms and henries each on their own, against how far off it says they can be
        const double t0 = now();
        double worst = 0; std::string where; size_t cells = 0; int count = 0, outside = 0;
        const std::vector<double> hertz = {1e5, 1e6, 2e6, 5e6, 1e7, 1e8};
        for (const Spread& p : shapes) {
            const Bench q = bench(p);
            const Sure s = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, hertz}, team);
            cells = std::max(cells, s.solver->cells.size());
            for (size_t f = 0; f < hertz.size(); f++) {
                const C got = s.at[f].ohm[0], want = formula(p, hertz[f]);
                for (const auto& [g, w, says, what] : {std::tuple(got.real(), want.real(), s.off[f][0].ohms, "ohms"), std::tuple(got.imag(), want.imag(), s.off[f][0].reactance, "henries")}) {
                    const double off = std::abs(g / w - 1);
                    count++; outside += std::abs(g - w) > says;
                    if (getenv("EACH")) printf("  %g high, %g Hz, %s: %.4g, by formula %.4g, %.2f%% off, says %.2f%%\n", p.high, hertz[f], what, g * 1e3, w * 1e3, 100 * off, 100 * says / std::abs(g));
                    if (!(off <= worst)) { worst = off; where = text("%s, %g mm high, pads of %g, %g apart, %g Hz: %.4g mohm, by formula %.4g, says %.2g%%", what, p.high, 2 * p.r, p.apart, hertz[f], g * 1e3, w * 1e3, 100 * says / std::abs(g)); }
                }
            }
        }
        line("what it says of current that spreads", cells, outside ? 1 : worst, 0.05, now() - t0, text("%d numbers, %d outside what it says; worst: %s", count, outside, where.c_str()));
    }
    const std::string pair = "two vias between planes", in_ohms = pair + ", their ohms";
    if (asked(pair) || asked(in_ohms)) {  // down the one and up the other. The drive sits in a ring-shaped slit round the first
        const double t0 = now();
        double worst = 0, ohms = 0; std::string where, ohms_where; size_t cells = 0; int count = 0, outside = 0;
        for (const auto& [high, r, apart] : {std::array{1.5, 0.15, 4.}, std::array{0.8, 0.25, 2.}, std::array{1., 0.1, 8.}}) {
            count++;
            Bench q(1, {high}, 0);
            const auto disc = [&](Vec at, double r0, double r1) {  // or a ring
                std::vector<Vec> p;
                for (int i = 0; i <= 64; i++) p.push_back(q.at(at + Vec{std::cos(i * known::pi / 32), std::sin(i * known::pi / 32)} * r1));
                if (r0 > 0) for (int i = 64; i >= 0; i--) p.push_back(q.at(at + Vec{std::cos(i * known::pi / 32), std::sin(i * known::pi / 32)} * r0));
                return kicad::polygon(p);
            };
            const Vec a{-apart / 2, 0}, b{apart / 2, 0};
            const double pad = r + 0.1, slit = pad + 0.01, far = 45;
            std::vector<Vec> plane;  // with a round opening, cut open towards the left
            for (Vec v : {Vec{-far, 0}, Vec{-far, -far}, Vec{far, -far}, Vec{far, far}, Vec{-far, far}, Vec{-far, 0}}) plane.push_back(q.at(v));
            for (int i = 0; i <= 64; i++) plane.push_back(q.at(a + Vec{-std::cos(i * known::pi / 32), std::sin(i * known::pi / 32)} * slit));
            q.copper(1, 0, kicad::polygon(plane)); q.copper(1, 0, disc(a, 0, pad)); q.copper(1, 1, q.box(-far, -far, far, far));
            for (Vec v : {a, b}) q.b.vias.push_back({1, 0, 1, q.at(v), r});
            q.pin(1, 0, disc(a, pad - 0.03, pad), 1); q.pin(1, 0, disc(a, slit, slit + 0.03), -1);
            const auto size = [&](int, int, Vec at) { return std::max(0.032, std::min(length(at - q.at(a)), length(at - q.at(b))) / 6); };
            const double out = r + q.b.plating;  // the field begins at the outside of the wall
            if (asked(pair)) {
                Alternating s(q.b, q.nets, 1, size, team);
                cells = std::max(cells, s.cells.size());
                const double f = 1e6; const auto z = s.at(f, 1e-5);
                // in planes this thin the current is even through the copper: they are apart by a third of its thickness less than their middles
                const double got = z.ohm[0].imag() / (2 * known::pi * f), want = known::via_pair(out * 1e-3, apart * 1e-3, (high - 0.035 / 3) * 1e-3, false), off = std::abs(got / want - 1);
                if (getenv("EACH")) printf("  %g high, holes of %g, %g apart: %.5g nH, by formula %.5g, %zu cells, %d rounds, %.0f and %.0f ms\n", high, 2 * r, apart, got * 1e9, want * 1e9, s.cells.size(), z.rounds, z.ms_begin, z.ms_rounds);
                if (!(off <= worst)) { worst = off; where = text("%g mm high, holes of %g, %g apart: %.4g nH, by formula %.4g", high, 2 * r, apart, got * 1e9, want * 1e9); }
            }
            if (!asked(in_ohms)) continue;
            // The ohms once the current keeps to the skin: then it spreads between two round holes in a sheet as in any sheet, and goes down the walls, a little more where they face each other. On the cells that the
            // solver chooses. (The field of the vias themselves keeps it on the inner faces of the planes: without that it came out 13 to 23% too low)
            const double skin = std::sqrt(1 / (known::pi * 1e8 * 4e-7 * known::pi * 5.8e7)), rs = 1 / (5.8e7 * skin), close = 1 / std::sqrt(1 - std::pow(2 * out / apart, 2));
            const double by_formula = rs / (2 * known::pi) * (std::acosh((apart * apart - 2 * out * out) / (2 * out * out)) + std::acosh((apart * apart - slit * slit - out * out) / (2 * slit * out)) + std::log(pad / out) + 2 * high / out * close);
            const Sure own = alternating(q.b, {q.nets, {}, [](double) { return std::vector<C>(); }, {1e8}}, team);
            const double is = own.at[0].ohm[0].real(), says = own.off[0][0].ohms, wrong = std::abs(is / by_formula - 1);
            if (getenv("EACH")) printf("    100 MHz: %.4g +- %.2g mohm on %zu cells, by formula %.4g\n", is * 1e3, says * 1e3, own.solver->cells.size(), by_formula * 1e3);
            outside += std::abs(is - by_formula) > says + 0.02 * by_formula;  // by so much the formula itself can be off: its planes never end, and have no thickness
            if (!(wrong <= ohms)) { ohms = wrong; ohms_where = text("%.4g +- %.2g mohm, by formula %.4g", is * 1e3, says * 1e3, by_formula * 1e3); }
        }
        if (asked(pair)) line(pair, cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
        if (asked(in_ohms)) line(in_ohms, cells, outside ? 1 : ohms, 0.05, now() - t0, text("%d of them at 100 MHz, %d outside what it says; worst: %s", count, outside, ohms_where.c_str()));
    }
}

// Coils from their measures, against rings and straight bars that all feel each other. At a frequency where the current is still even across each track
static void coils(Team& team) {
    const std::string name = "coils from their measures";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    struct Try { const char* shape; double turns, across, high, wide, gap; int layers; double between; };
    for (const Try& q : {Try{"round", 10, 40, 40, 0.8, 0.4, 1, 1}, Try{"round", 15, 14, 14, 0.15, 0.15, 2, 0.5}, Try{"square", 5, 30, 30, 0.5, 0.5, 1, 1}, Try{"square", 4, 50, 30, 0.5, 0.4, 2, 1.5}, Try{"square", 6, 20, 20, 0.3, 0.3, 2, 0.4}, Try{"round", 3, 60, 60, 1.5, 1, 4, 0.3}}) {
        std::string file = "stack 0.035", on;
        for (int i = 1; i < std::max(2, q.layers); i++) file += text(" %g 0.035", q.between);
        for (int i = 1; i <= q.layers; i++) on += " " + std::to_string(i);
        const std::string line_of = text("coil L1 %s turns %g outer %g", q.shape, q.turns, q.across) + (q.across != q.high ? text(" %g", q.high) : "") + text(" wide %g gap %g layers", q.wide, q.gap) + on;
        const Board b = shapes::read(file + "\n" + line_of + "\n");
        Asked a;
        a.nets = {{1, {{"L1.1", {0}}, {"L1.2", {1}}}, {{1, -1}}}};
        a.hertz = {2e3};
        const Sure got = alternating(b, a, team);
        cells = std::max(cells, got.solver->cells.size());
        const double pitch = q.wide + q.gap, apart = q.between + 0.035;
        double want;
        if (q.shape[0] == 'r') {
            // The turns get narrower on the way in and wider on the way out: so the tracks of two layers cross over once in each turn. The mean over one turn
            want = 0;
            for (double t = 0.05; t < 1; t += 0.1) {
                std::vector<known::Turn> turns;
                for (int l = 0; l < q.layers; l++) for (int k = 0; k < int(q.turns); k++) turns.push_back({((q.across - q.wide) / 2 + pitch / 2 - pitch * (k + (l % 2 ? 1 - t : t))) * 1e-3, l * apart * 1e-3});
                want += known::coil_of_rings(turns, q.wide * 1e-3, 35e-6) / 10;
            }
        } else {
            std::vector<known::Point> way;
            for (const Copper& c : b.copper) { const auto put = [&](Vec v) { way.push_back({v.x * 1e-3, v.y * 1e-3, c.layer * apart * 1e-3}); }; if (way.empty() || way.back().z != c.layer * apart * 1e-3) put(c.shape.at[0]); put(c.shape.at[1]); }
            want = known::way_of_bars(way, q.wide * 1e-3, 35e-6);
        }
        const double is = got.at[0].ohm[0].imag() / (2 * known::pi * 2e3), off = std::abs(is / want - 1), says = got.off[0][0].reactance / got.at[0].ohm[0].imag();
        if (getenv("EACH")) printf("  %s: %.5g uH, by formula %.5g: %+.2f%%, says %.2f%%; %.4g ohm; %zu cells, %d rounds, %.0f ms\n", line_of.c_str(), is * 1e6, want * 1e6, 100 * (is / want - 1), 100 * says, got.at[0].ohm[0].real(), got.solver->cells.size(), got.rounds, now() - t0);
        count++; if (!(off <= worst)) { worst = off; where = text("%s: %.4g uH, by formula %.4g", line_of.c_str(), is * 1e6, want * 1e6); }
    }
    line(name, cells, worst, 0.02, now() - t0, text("%d of them, worst: %s", count, where.c_str()));
}

// Coils on circuit boards that somebody built and measured
static void measured_coils(Team& team) {
    const std::string name = "coils that somebody measured";
    if (!asked(name)) return;
    const double t0 = now();
    double worst = 0; std::string where; size_t cells = 0; int count = 0;
    const auto compare = [&](const std::string& what, double is, double measured, double unit, const char* in) {
        const double off = std::abs(is / measured - 1);
        if (getenv("EACH")) printf("  %s: %.4g %s, measured %.4g: %+.1f%%\n", what.c_str(), is * unit, in, measured * unit, 100 * (is / measured - 1));
        count++; if (!(off <= worst)) { worst = off; where = text("%s: %.4g %s, measured %.4g", what.c_str(), is * unit, in, measured * unit); }
    };
    const auto solve = [&](const std::string& shape, double hertz, bool two) {
        const Board b = shapes::read(shape);
        Asked a;
        a.nets = {{1, {{"1", {0}}, {"2", {1}}}, two ? std::vector<std::vector<double>>{{1, -1}, {0, 0}} : std::vector<std::vector<double>>{{1, -1}}}};
        if (two) a.nets.push_back({2, {{"3", {2}}, {"4", {3}}}, {{0, 0}, {1, -1}}});
        a.hertz = {hertz};
        const Sure got = alternating(b, a, team);
        cells = std::max(cells, got.solver->cells.size());
        return got.at[0].ohm;
    };
    {   // Texas Instruments, LDC Reference Coils User's Guide (SNOU136), coil J: 35 turns on each of two layers; sizes from their own Gerber files (SNOR023), measured with an HP 4194A at 100 kHz, far below its resonance
        const auto z = solve("stack 0.0356 1.4834 0.0356\ncoil J round turns 35 outer 29.31 wide 0.1524 gap 0.1524 layers 1 2\n", 1e5, false);
        compare("TI coil J", z[0].imag() / (2 * known::pi * 1e5), 77.6e-6, 1e6, "uH");
        compare("TI coil J", z[0].real(), 14.0, 1, "ohm");
    }
    // Maass and others, BioMedical Engineering OnLine 2017: coils of 8 and 3 turns facing each other at some distances
    for (const auto& [away, both] : {std::pair(0.3, 0.953e-6), std::pair(2., 0.673e-6), std::pair(5., 0.413e-6), std::pair(10., 0.207e-6)}) {
        const double f = 1e6, w = 2 * known::pi * f;
        const auto z = solve(text("stack 0.035 %g 0.035\ncoil A round turns 8 outer 28.6 wide 0.25 gap 0.33 layers 1\ncoil B round turns 3 outer 28.6 wide 0.25 gap 0.33 layers 2\n", away), f, true);
        if (away == 0.3) { compare("8 turns", z[0].imag() / w, 2.530e-6, 1e6, "uH"); compare("3 turns", z[3].imag() / w, 0.590e-6, 1e6, "uH"); }
        compare(text("8 and 3 turns %g mm apart", away), std::abs(z[1].imag()) / w, both, 1e6, "uH");
    }
    line(name, cells, worst, 0.1, now() - t0, text("%d numbers of 2 sources, worst: %s", count, where.c_str()));
}

// Made-up loops: a wire with bends and perhaps a via to the other side, over one or two planes that may have a slot across its way. Is it as sure as it says? Against cells that
// are small wherever the shape says that they matter, chosen without any of what the solver uses to find them.
static void made_up(Team& team) {
    const std::string name = "made-up loops";
    if (!asked(name)) return;
    std::mt19937 dice(getenv("SEED") ? unsigned(atoi(getenv("SEED"))) : 3u);
    const auto any = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
    const auto spread = [&](double a, double b) { return a * std::pow(b / a, any(0, 1)); };
    const int count = getenv("COUNT") ? atoi(getenv("COUNT")) : 10;
    double worst = 0, most = 0, ms = 0; size_t cells = 0; int outside = 0, numbers = 0; std::string where;
    for (int k = 0; k < count; k++) {
        const double wide = spread(0.1, 1.5), high = spread(0.1, 1.5), degrees = k % 3 ? any(-45, 45) : 45. * (k % 2);
        const bool via = k % 4 == 1, two = k % 4 == 3, slot = k % 5 < 2;
        Bench q(2, via || two ? std::vector<double>{high, 0.5, high} : std::vector<double>{high}, degrees);
        const int layers = int(q.b.layers.size()), last = via ? layers - 1 : 0;
        // the way of the wire: legs of some length, with bends of up to a right angle
        std::vector<Vec> way{{0, 0}};
        double turn = 0;
        const int legs = 1 + int(any(0, 3.99));
        for (int i = 0; i < legs; i++) { way.push_back(way.back() + kicad::turned({spread(2, 10) + 2 * wide, 0}, turn)); turn = std::clamp(turn + any(-90, 90), -100., 100.); }
        const size_t down = via ? size_t(legs + 1) / 2 : way.size();  // from here on the other side
        Vec low{0, 0}, up{0, 0};
        for (Vec v : way) { low = {std::min(low.x, v.x), std::min(low.y, v.y)}; up = {std::max(up.x, v.x), std::max(up.y, v.y)}; }
        for (size_t i = 0; i + 1 < way.size(); i++) {  // drawn as a track, or as an area: that looks the same, but nothing says that it is narrow
            const Vec along = (way[i + 1] - way[i]) * (wide / 2 / length(way[i + 1] - way[i])), over{-along.y, along.x}, a = way[i] - along, b = way[i + 1] + along;
            q.copper(1, i >= down ? last : 0, k % 5 == 4 ? kicad::polygon({q.at(a - over), q.at(b - over), q.at(b + over), q.at(a + over)}) : Shape{{q.at(way[i]), q.at(way[i + 1])}, wide / 2});
        }
        const double pad = std::max(0.3, wide / 2 + 0.05), rim = 2 + 3 * high;
        if (via && down < way.size()) q.b.vias.push_back({1, 0, layers - 1, q.at(way[down]), 0.12});
        const auto round = [&](Vec at, double r) { return Shape{{q.at(at), q.at(at)}, r}; };
        q.copper(1, 0, round(way[0], pad)); q.copper(1, last, round(way.back(), pad));
        // the planes, with a slot across the middle of the first leg and an opening round the via
        for (int l = 1; l < std::max(2, via || two ? 3 : 2); l++) {
            const Vec middle = (way[0] + way[1]) * 0.5, along = (way[1] - way[0]) * (1 / length(way[1] - way[0])), over{-along.y, along.x};
            const double half = any(0.2, 0.6), reach = any(1, 1.8) * wide + 0.5;
            std::vector<Vec> plane{{low.x - rim, low.y - rim}, {up.x + rim, low.y - rim}, {up.x + rim, up.y + rim}, {low.x - rim, up.y + rim}};
            if (slot && l == 1) {  // cut open from the left edge of the plane, then along the slot and back
                const Vec in{low.x - rim, low.y - rim / 2};
                plane.insert(plane.end(), {in, middle - over * reach - along * half, middle - over * reach + along * half, middle + over * reach + along * half, middle + over * reach - along * half, middle - over * reach - along * half, in});
            }
            for (Vec& v : plane) v = q.at(v);
            q.copper(2, l, kicad::polygon(plane));
        }
        if (via || two) for (Vec v : {way[0] + Vec{-1, 0}, way.back() + Vec{1, 0.5}}) q.b.vias.push_back({2, 1, 2, q.at(v), 0.15});
        const auto disc = [&](Vec at, double r) { std::vector<Vec> p; for (int i = 0; i < 24; i++) p.push_back(q.at(at + Vec{std::cos(i * known::pi / 12), std::sin(i * known::pi / 12)} * r)); return kicad::polygon(p); };
        q.pin(1, 0, disc(way[0], 0.9 * pad), 1); q.pin(1, last, disc(way.back(), 0.9 * pad), -1);
        q.pin(2, 1, disc(way[0], 0.9 * pad), -1); q.pin(2, via ? 2 : 1, disc(way.back(), 0.9 * pad), 1);
        Asked a;
        a.nets = q.nets; a.hertz = {spread(1e4, 1e6), spread(3e6, 1e8)};
        const std::string what = text("%d: %.2f wide%s, %.2f high, %d legs%s%s%s, %.0f degrees", k, wide, k % 5 == 4 ? " as an area" : "", high, legs, via ? ", a via" : "", two ? ", two planes" : "", slot ? ", a slot" : "", degrees);
        const double t0 = now();
        const Sure got = alternating(q.b, a, team);
        ms += now() - t0; cells = std::max(cells, got.solver->cells.size());
        const auto aside = [&](Vec at) { double least = 1e9; for (size_t i = 0; i + 1 < way.size(); i++) { const Vec p = q.at(way[i]), d = q.at(way[i + 1]) - p, m = at - p; least = std::min(least, length(m - d * std::clamp((m.x * d.x + m.y * d.y) / (d.x * d.x + d.y * d.y), 0., 1.))); } return std::max(0., least - wide / 2); };
        Alternating fine(q.b, q.nets, 0.5, [&](int net, int, Vec at) { return net ? std::max(high, aside(at)) / 3 : std::max(0.0125, std::min(wide / 10, 0.4 * high)); }, team);
        for (size_t f = 0; f < a.hertz.size(); f++) {
            const C z = got.at[f].ohm[0], w = fine.at(a.hertz[f], 1e-4).ohm[0];
            const auto one = [&](double is, double want, double says, double also, const char* of) {
                const double off = std::abs(is / want - 1), may = (says + also) / std::abs(want);
                numbers++; outside += off > may; most = std::max(most, says / std::abs(is));
                if (getenv("EACH")) printf("  %s at %.3g Hz, %s: %.5g, fine %.5g: %.2f%%, says %.2f and %.2f%%%s\n", what.c_str(), a.hertz[f], of, is, want, 100 * (is / want - 1), 100 * says / std::abs(is), 100 * also / std::abs(want), off > may ? "  OUTSIDE" : "");
                if (!(off <= worst)) { worst = off; where = text("%s at %.3g Hz, %s", what.c_str(), a.hertz[f], of); }
            };
            // with ten cells across, tracks over planes come within 0.6% and 0.3% of their cross-section
            one(z.real(), w.real(), got.off[f][0].ohms, 0.006 * w.real(), "ohms");
            one(z.imag(), w.imag(), got.off[f][0].reactance, 0.003 * w.imag(), "henries");
        }
        if (getenv("EACH")) { printf("  %zu cells in %d rounds, the fine one %zu; %.0f ms\n", got.solver->cells.size(), got.rounds, fine.cells.size(), now() - t0); fflush(stdout); }
    }
    line(name, cells, outside ? 1 : worst, 0.05, ms, text("%d numbers, %d outside what it says, which is at most %.1f%%; worst: %s", numbers, outside, 100 * most, where.c_str()));
}

// The clock wire of our alarm controller, 0.12 mm wide and 120 mm long on three layers: how much of its current comes back in the ground within 2 mm of it, where it runs straight.
// One line for each frequency: hertz, that part, ohms, henries, rounds, ms, cells
static void gander(const char* path, const std::vector<double>& hertz, Team& team) {
    std::ifstream file(path); std::stringstream all; all << file.rdbuf();
    const Board b = read_kicad(all.str());
    const auto pad = [&](const char* n) { for (size_t i = 0; i < b.pads.size(); i++) if (b.pads[i].name == n) return Terminal{n, {int(i)}}; throw std::runtime_error(n); };
    const auto net = [&](const char* n) { return int(std::find(b.nets.begin(), b.nets.end(), n) - b.nets.begin()); };
    const int clock = net("/Controller and radios/SCK");
    std::vector<double> z{0};
    for (double g : b.gap) z.push_back(z.back() + g);
    std::vector<std::pair<int, Shape>> wire;
    for (const auto& c : b.copper) if (c.net == clock && c.shape.at.size() == 2 && length(c.shape.at[1] - c.shape.at[0]) > 0) wire.push_back({c.layer, c.shape});
    const auto away = [&](int l, Vec p) {
        double least = 1e9;
        for (const auto& [k, w] : wire) { const Vec d = w.at[1] - w.at[0], q = p - w.at[0]; const double s = std::clamp((q.x * d.x + q.y * d.y) / (d.x * d.x + d.y * d.y), 0., 1.); least = std::min(least, std::hypot(length(q - d * s), z[l] - z[k])); }
        return least;
    };
    const double t0 = now();
    Alternating solver(b, {{clock, {pad("U1.17"), pad("U2.18")}, {{1, -1}}}, {net("GND"), {pad("U2.12"), pad("U2.20"), pad("U2.22"), pad("U1.57")}, {{1 / 3., 1 / 3., 1 / 3., -1}}}}, 1,
                       [&](int k, int l, Vec at) { return k ? std::max(0.13, away(l, at) / 1.4) : 0.0313; }, team);
    const double begin = now() - t0;
    for (double f : hertz) {
        const double t1 = now();
        const auto a = solver.at(f);
        const C near = solver.flow(a, 0, 1, {66, -0.05}, {78, -0.05}, {66, 3.95}), whole = solver.flow(a, 0, 1, {66, -200}, {78, -200}, {66, 200});
        printf("%g %.5f %.5g %.5g %d %.1f %zu\n", f, near.real() / whole.real(), a.ohm[0].real(), a.ohm[0].imag() / (2 * known::pi * f), a.rounds, now() - t1, solver.cells.size());
    }
    fprintf(stderr, "cells in %.0f ms\n", begin);
}

int main(int argc, char** argv) {
    if (argc > 3 && !strcmp(argv[1], "gander")) {
        Team team(std::max(1, std::min(8, int(std::thread::hardware_concurrency()))));
        std::vector<double> hertz;
        for (int i = 3; i < argc; i++) hertz.push_back(atof(argv[i]));
        gander(argv[2], hertz, team);
        return 0;
    }
    only.assign(argv + 1, argv + argc);
    Team team(std::max(1, std::min(8, int(std::thread::hardware_concurrency()))));
    over_a_plane(team);
    thick_tracks(team);
    through_a_plane(team);
    asked_over_a_plane(team);
    large_cells_first(team);
    over_a_sheet(team);
    parts(team);
    in_between(team);
    rings(team);
    with_ferrite(team);
    side_by_side(team);
    facing_edges(team);
    picked_up(team);
    at_the_rim(team);
    loops(team);
    made_up(team);
    round_things();
    round_walls();
    coils(team);
    measured_coils(team);
}
