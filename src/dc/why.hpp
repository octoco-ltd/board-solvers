// why.hpp: what takes the voltage between two pins, and what helps most?
//
// Send 1 A from the one pin to the other, through one net or through a whole circuit (see Circuit::sends). Where that current and the board's own current flow through the same copper, the
// copper takes a part of the voltage: the product of the two, over its conductance. All parts together are exactly the voltage. So
// one solve more gives the part of every track and via at once, and says where to look. Twice as much copper there takes away half of its
// part if all of the current has to go through it, and at most all of it if there are other ways. What it really takes away is
// no guess: the change is made and the net solved again, for everything whose part leaves room for a better one than the best so far.
#pragma once
#include "copper.hpp"
#include "../parts/things.hpp"
#include <memory>

struct Cause {
    int net = 0;
    Thing what;
    Vec from{}, to{};           // of a track, the two ends of the route. Of an area: where most of its part is lost
    double width = 0, length = 0;
    double volts = 0;           // its part
    double amps = 0, least = 1e30;  // through it: the most, and the least in any piece of a track that another one joins or leaves on its way
    double here = 0;            // of an area: the volts that are lost within 1.5 mm of `from`
    Vec spot{};                 // a point on it, to show
};
struct Why { double volts = 0, gap = 0; std::vector<Cause> causes; double now = 0, off = 0; };  // gap: what the parts miss, a part of 1. now: the volts as answer() has them, and how far off

// A net that the voltage is lost in: what goes into the copper at each pin, and what of that 1 A does.
struct Share {
    int net;
    std::vector<Terminal> pins;
    std::vector<double> amps, one;
    double warm = 1;  // see warmth()
    double lost(const std::vector<double>& volts) const { double all = 0; for (size_t p = 0; p < one.size(); p++) all += one[p] * volts[p]; return all * warm; }  // volts at 20 degrees
    double unsure(const Answer& a) const {
        double all = 0;
        for (double x : one) all += std::max(x, 0.0);
        const auto [low, high] = std::minmax_element(a.states[0].volts.begin(), a.states[0].volts.end());
        return a.off[0] * (*high - *low) * all * warm;
    }
};
inline std::vector<double> between(size_t pins, int pin, int against) { std::vector<double> one(pins, 0.0); one[pin] = 1; one[against] -= 1; return one; }

// What one net takes of the voltage, and which things in it. The most first.
inline Why why(const Board& b, const Share& share, double cell = 0, double certain = 0.005, int threads = 1) {
    const auto& [net, pins, amps, one, warm] = share;
    Cut cut;
    const Answer now = answer(b, net, pins, {amps}, cell, certain, threads, true, &cut);
    Sparse solver(threads);
    Conductor c(b, net, cut.copper, cut.cell, pins, cut.level, &solver.helpers());
    const std::vector<State> s = c.solve(pins, {amps, one}, solver);
    const std::vector<double> &u = c.volts[0], &v = c.volts[1];
    Why all;
    all.volts = share.lost(s[0].volts);
    all.now = share.lost(now.states[0].volts); all.off = share.unsure(now);
    Places places(b, net);
    const std::vector<int> route = routes_of(b, net);
    std::map<std::pair<int, int>, Cause> found;
    std::map<int, std::array<double, 2>> along;                             // of each track: amps times mm, and mm
    std::map<int, std::map<std::pair<int, int>, double>> spots;             // of each area: the volts in each square millimetre
    const auto cause = [&](Thing::Kind kind, int index, int layer) -> Cause& {
        if (kind == Thing::area) index = layer;                              // all filled areas of a layer together
        if (kind == Thing::track) index = route[index];
        Cause& t = found[{kind, index}];
        t.net = share.net;
        t.what = {kind, index, layer};
        return t;
    };
    std::map<std::pair<int64_t, int64_t>, int> via_at;
    const auto spot = [](Vec p) { return std::pair(std::llround(p.x * 1e3), std::llround(p.y * 1e3)); };
    for (int i : cut.copper.vias) via_at[spot(b.vias[i].at)] = i;
    const auto put = [&](int layer, Vec at, double volts, Vec flow) {        // flow: amps times mm
        auto [kind, index] = places.at(layer, at);
        if (kind == Thing::via) {
            const auto i = via_at.find(spot(b.copper[index].shape.at[0]));
            if (i == via_at.end()) kind = Thing::area; else index = i->second;
        }
        cause(kind, index, layer).volts += volts;
        if (kind == Thing::track) {
            const Shape& t = b.copper[index].shape;
            const Vec d = (t.at[1] - t.at[0]) * (1 / length(t.at[1] - t.at[0]));
            along[index][0] += flow.x * d.x + flow.y * d.y;
        }
        if (kind == Thing::area) spots[layer][{int(std::floor(at.x)), int(std::floor(at.y))}] += volts;
        return std::pair(kind, index);
    };
    const Moments full{1, 0.5, 0.5, 1. / 3, 1. / 3};
    double sum = 0;
    for (const Conductor::Element& e : c.elements) {
        const Conductor::Piece& p = c.pieces[e.piece];
        const double sheet = c.material.copper * b.thick[p.layer], size = c.h / (1 << p.level), x = e.size > 1 ? 0.5 : p.m.x / p.m.a, y = e.size > 1 ? 0.5 : p.m.y / p.m.a, side = e.size * size, area = (e.size > 1 ? 1 : p.m.a) * side * side;
        double k[4][4], volts = 0;
        Conductor::stiffness(e.size > 1 ? full : p.m, sheet, k);
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) volts += (i <= j ? k[i][j] : k[j][i]) * u[e.corner[i]] * v[e.corner[j]];
        const double *w = u.data();
        const int* n = e.corner;
        const Vec slope{((w[n[1]] - w[n[0]]) * (1 - y) + (w[n[3]] - w[n[2]]) * y) / side, ((w[n[2]] - w[n[0]]) * (1 - x) + (w[n[3]] - w[n[1]]) * x) / side};
        const auto [kind, index] = put(p.layer, {c.origin.x + p.x * size + x * side, c.origin.y + p.y * size + y * side}, volts, slope * (-sheet * area));
        if (kind == Thing::track) along[index][1] += area / (2 * b.copper[index].shape.r);
        sum += volts;
    }
    std::vector<const Conductor::Joint*> hole_of(c.rims.size(), nullptr);
    const size_t straight = c.joints.size() - cut.copper.straight.size();
    for (size_t i = 0; i < c.joints.size(); i++) {
        const Conductor::Joint& j = c.joints[i];
        const double through = j.siemens * (u[c.rims[j.a].hub] - u[c.rims[j.b].hub]), volts = through * (v[c.rims[j.a].hub] - v[c.rims[j.b].hub]);
        sum += volts;
        if (i >= straight) {
            const Stretch& q = cut.copper.straight[i - straight];
            const auto [kind, index] = put(q.layer, (q.a + q.b) * 0.5, volts, (q.b - q.a) * through);
            if (kind == Thing::track) along[index][1] += length(q.b - q.a);
            continue;
        }
        hole_of[j.a] = hole_of[j.b] = &j;
        Cause& t = cause(j.via >= 0 ? Thing::via : Thing::leg, j.via >= 0 ? j.via : j.pad, c.rims[j.a].layer);
        t.volts += volts;
        t.amps = std::max(t.amps, std::abs(through));
    }
    for (size_t i = 0; i < c.rims.size(); i++) {  // what goes through a leg from side to side
        const Conductor::Rim& r = c.rims[i];
        double mean[2] = {0, 0}, volts = 0;
        for (const auto& [n, w] : r.around.share) { mean[0] += w * (u[n] - u[r.hub]); mean[1] += w * (v[n] - v[r.hub]); }
        volts += (r.tie(c.material.copper * b.thick[r.layer]) - r.siemens) * mean[0] * mean[1];
        if (r.siemens > 0) for (const Conductor::Part& p : r.around.parts) {
            double one = 0, two = 0, whole = 0;
            for (int k = 0; k < 4; k++) { const int n = c.pieces[p.piece].corner[k]; one += p.w[k] * (u[n] - u[r.hub]); two += p.w[k] * (v[n] - v[r.hub]); whole += p.w[k]; }
            volts += r.siemens / r.around.all * one * two / whole;
        }
        sum += volts;
        if (const Conductor::Joint* j = hole_of[i]) cause(j->via >= 0 ? Thing::via : Thing::leg, j->via >= 0 ? j->via : j->pad, r.layer).volts += volts;
        else { const Conductor::Piece& p = c.pieces[r.around.parts[0].piece]; const double size = c.h / (1 << p.level); put(r.layer, {c.origin.x + (p.x + 0.5) * size, c.origin.y + (p.y + 0.5) * size}, volts, {}); }
    }
    sum *= warm;
    for (auto& [key, t] : found) t.volts *= warm;
    for (auto& [layer, all] : spots) for (auto& [at, volts] : all) volts *= warm;
    all.gap = std::abs(sum - all.volts) / std::max(std::abs(all.volts), 1e-300);
    if (all.volts != 0 && !(all.gap < 1e-6)) throw std::runtime_error("the parts of the voltage don't add up to it");
    // where they are
    std::map<int, std::vector<int>> tracks;
    for (int i = 0; i < int(b.copper.size()); i++) if (b.copper[i].net == net && b.copper[i].shape.at.size() == 2 && length(b.copper[i].shape.at[1] - b.copper[i].shape.at[0]) > 1e-6) tracks[route[i]].push_back(i);
    for (auto& [key, t] : found) {
        if (t.what.kind == Thing::track) {
            const std::vector<int>& mine = tracks[t.what.index];
            std::map<std::pair<int64_t, int64_t>, std::pair<int, Vec>> ends;
            for (int i : mine) {
                const Shape& s = b.copper[i].shape;
                t.length += length(s.at[1] - s.at[0]); t.width = 2 * s.r;
                for (Vec p : s.at) { auto& e = ends[spot(p)]; e.first++; e.second = p; }
                if (const auto a = along.find(i); a != along.end() && a->second[1] > 0) { const double q = std::abs(a->second[0] / a->second[1]); t.amps = std::max(t.amps, q); t.least = std::min(t.least, q); }
            }
            t.from = b.copper[mine[0]].shape.at[0]; t.to = b.copper[mine.back()].shape.at[1];
            double longest = -1;
            for (int i : mine) if (const auto& at = b.copper[i].shape.at; length(at[1] - at[0]) > longest) { longest = length(at[1] - at[0]); t.spot = (at[0] + at[1]) * 0.5; }
            int n = 0;
            for (const auto& [at, e] : ends) if (e.first == 1 && n < 2) (n++ ? t.to : t.from) = e.second;
        } else if (t.what.kind == Thing::via) t.from = t.to = b.vias[t.what.index].at;
        else if (t.what.kind == Thing::pad || t.what.kind == Thing::leg) t.from = t.to = b.pads[t.what.index].plated ? b.pads[t.what.index].hole.at[0] : b.pads[t.what.index].shapes[0].at[0];
        else for (const auto& [at, volts] : spots[t.what.layer]) {
            double near = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (const auto q = spots[t.what.layer].find({at.first + dx, at.second + dy}); q != spots[t.what.layer].end()) near += q->second;
            if (std::abs(near) > std::abs(t.here)) { t.here = near; t.from = t.to = {at.first + 0.5, at.second + 0.5}; }
        }
        if (t.what.kind != Thing::track) t.spot = t.from;
        all.causes.push_back(t);
    }
    const double way = all.volts < 0 ? -1 : 1;
    std::sort(all.causes.begin(), all.causes.end(), [&](const Cause& x, const Cause& y) { return x.volts * way > y.volts * way; });
    return all;
}

// Something to change on the board, and what that leaves of the voltage.
struct Change {
    enum How { twice_as_wide, second_via, twice_the_copper } how;  // the last: on the whole layer
    Cause cause;
    double volts = 0, off = 0;  // what is left of it, and how far off that can be
    Vec at{};                   // of a second via: where, and how wide its copper is
    double ring = 0, wide = 0;   // its ring, and how wide the copper is from the first via to it
    bool room = true;  // for that via. false: a hole, or a track, pad or via of another net, is in the way everywhere
};
inline constexpr double kHelps = 1e-3;  // what takes away less isn't worth a word
struct Changes { Why why; double off = 0; int tried = 0; std::vector<Change> best; };  // off: of the voltage as it is

// How far a point lies outside a shape. In it: less than nothing, or nothing.
inline double outside(const Shape& s, Vec p) {
    double least = 1e30;
    bool in = false;
    for (size_t i = 0, n = s.at.size(); i < (n == 2 ? 1 : n); i++) {
        const Vec a = s.at[i], b = s.at[(i + 1) % n], d = b - a, v = p - a;
        const double whole = d.x * d.x + d.y * d.y, t = whole > 0 ? std::clamp((v.x * d.x + v.y * d.y) / whole, 0.0, 1.0) : 0;
        least = std::min(least, length(v - d * t));
        if (n > 2 && (a.y > p.y) != (b.y > p.y) && p.x < d.x * (p.y - a.y) / d.y + a.x) in = !in;
    }
    return in ? 0 : least - s.r;
}

// A second via like the first one goes beside it: as near as other holes allow, where no track, pad or via of another net lies, and there where the net has most copper already.
// From the first to the second runs a straight piece of copper that has to miss the holes, and to keep 0.15 mm from other nets as well: as wide as the via's ring, or,
// where no place allows that, 0.2 mm wide. Where the first via itself is nearer to another net than that, the copper may come as near as it is.
// 0.25 mm between two holes everybody can drill. The filled areas of other nets make room when they are filled again.
inline void beside(const Board& b, int net, const Places& places, Change& c) {
    const Via v = b.vias[c.cause.what.index];
    const double pi = std::acos(-1.0), between = 0.25, clear = 0.15, first = 2 * v.r + between, reach = 4 * first;
    c.ring = 0;
    for (const Copper& q : b.copper) if (q.net == net && q.shape.at.size() == 2 && length(q.shape.at[0] - v.at) < 1e-6 && length(q.shape.at[1] - v.at) < 1e-6) c.ring = std::max(c.ring, q.shape.r);
    if (!(c.ring > v.r)) c.ring = v.r + 0.15;
    // what is near enough to be in the way. theirs: round the new via. beside_it: where the copper to it goes, on the layers where the first via has some
    std::vector<Shape> holes, theirs, beside_it;
    const double far = reach + c.ring + clear;
    std::vector<char> laid(b.layers.size(), 0);
    for (int l = v.from; l <= v.to; l++) laid[size_t(l)] = places.copper(l, v.at);
    const auto other = [&](const Shape& s, bool under) { if (outside(s, v.at) < far) { theirs.push_back(s); if (under) beside_it.push_back(s); } };
    for (const Via& q : b.vias) if (q.from <= v.to && q.to >= v.from && length(q.at - v.at) < far + q.r) holes.push_back({{q.at, q.at}, q.r});
    for (const Pad& q : b.pads) {
        if (q.plated && outside(q.hole, v.at) < far) holes.push_back(q.hole);
        if (q.net != net && std::any_of(q.layers.begin(), q.layers.end(), [&](int l) { return l >= v.from && l <= v.to; }))
            for (const Shape& s : q.shapes) other(s, std::any_of(q.layers.begin(), q.layers.end(), [&](int l) { return laid[size_t(l)]; }));
    }
    for (const Shape& q : b.bare_holes) if (outside(q, v.at) < far) holes.push_back(q);
    for (const Copper& q : b.copper) if (q.net != net && q.layer >= v.from && q.layer <= v.to && q.shape.at.size() == 2) other(q.shape, laid[size_t(q.layer)]);
    const auto free = [&](const std::vector<Shape>& of, Vec at, double room) { return std::all_of(of.begin(), of.end(), [&](const Shape& s) { return outside(s, at) >= room - 1e-9; }); };
    const auto joins = [&](Vec at, double half) {  // does a piece of copper of twice that width get there?
        const auto misses = [&](const Shape& s, double near) { return !kicad::overlap({{v.at, at}, near}, s); };
        return std::all_of(holes.begin(), holes.end(), [&](const Shape& s) { return (length(s.at[0] - v.at) < 1e-6 && length(s.at[1] - v.at) < 1e-6) || misses(s, half); }) &&
               std::all_of(beside_it.begin(), beside_it.end(), [&](const Shape& s) { return misses(s, std::min(half + clear, std::max(outside(s, v.at), half))); });
    };
    c.room = false;
    for (double half : {c.ring, std::min(c.ring, 0.1)}) for (double away = first; away <= reach && !c.room; away += first / 4) {
        int most = -1;
        for (int k = 0; k < 64; k++) {
            const Vec at = v.at + Vec{std::cos(k * pi / 32), std::sin(k * pi / 32)} * away;
            if (!free(holes, at, v.r + between) || !free(theirs, at, c.ring + clear) || !joins(at, half)) continue;
            int has = 0;
            for (int l = v.from; l <= v.to; l++) for (int i = 0; i < 8; i++) has += places.copper(l, at + Vec{std::cos(i * pi / 4), std::sin(i * pi / 4)} * c.ring);
            if (has > most) { most = has; c.at = at; c.wide = 2 * half; c.room = true; }
        }
    }
}

// The board with that change. A wider track can come too near to what lies beside it: whether there is room for that is for whoever draws it.
inline Board changed(Board b, const Change& c) {
    const Thing& t = c.cause.what;
    const int net = c.cause.net;
    if (c.how == Change::twice_the_copper) {  // what lies between the layers stays as it is
        for (int l : {t.layer - 1, t.layer}) if (l >= 0 && l < int(b.gap.size())) b.gap[l] += b.thick[t.layer] / 2;
        b.thick[t.layer] *= 2;
    }
    if (c.how == Change::twice_as_wide) {
        const std::vector<int> route = routes_of(b, net);
        for (int i = 0; i < int(b.copper.size()); i++) if (b.copper[i].net == net && route[i] == t.index && b.copper[i].shape.at.size() == 2) b.copper[i].shape.r *= 2;
    }
    if (c.how == Change::second_via) {  // with copper from the one to the other on every layer where the first has any
        const Via v = b.vias[t.index];
        const Places places(b, net);
        for (int l = v.from; l <= v.to; l++) if (places.copper(l, v.at)) b.copper.push_back({net, l, {{v.at, c.at}, c.wide / 2}});
        b.vias.push_back({net, v.from, v.to, c.at, v.r});
    }
    return b;
}

// What helps most, `count` of them. No more than `tries` are tried. The currents stay as they are.
inline Changes changes(const Board& b, const std::vector<Share>& shares, int count = 3, double cell = 0, double certain = 0.005, int threads = 1, int tries = 24) {
    Changes all;
    std::vector<std::pair<double, double>> now;
    for (const Share& q : shares) {
        Why one = why(b, q, cell, certain, threads);
        now.push_back({one.now, one.off});
        all.why.volts += one.volts; all.why.gap = std::max(all.why.gap, one.gap);
        all.why.causes.insert(all.why.causes.end(), one.causes.begin(), one.causes.end());
    }
    const double way = all.why.volts < 0 ? -1 : 1;
    std::stable_sort(all.why.causes.begin(), all.why.causes.end(), [&](const Cause& x, const Cause& y) { return x.volts * way > y.volts * way; });
    if (count < 1) return all;
    std::map<int, std::unique_ptr<Places>> places;
    for (const Share& q : shares) places[q.net] = std::make_unique<Places>(b, q.net);
    std::vector<std::pair<double, Change>> open;  // the part that it works on
    std::vector<double> on(b.layers.size(), 0.0);
    std::vector<const Cause*> area(b.layers.size(), nullptr);
    for (const Cause& c : all.why.causes) {
        if (c.what.kind == Thing::track) open.push_back({c.volts * way, {Change::twice_as_wide, c}});
        if (c.what.kind == Thing::via) { open.push_back({c.volts * way, {Change::second_via, c}}); }
        if (c.what.kind != Thing::via && c.what.kind != Thing::leg) on[c.what.layer] += c.volts * way;
        if (c.what.kind == Thing::area && !area[c.what.layer]) area[c.what.layer] = &c;
    }
    for (int l = 0; l < int(on.size()); l++) if (on[l] > 0) {
        Cause c = area[l] ? *area[l] : Cause{};
        c.what = {Thing::area, -1, l}; c.volts = on[l] * way;
        open.push_back({on[l], {Change::twice_the_copper, c}});
    }
    std::stable_sort(open.begin(), open.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    // of each net what it takes, and how far off that can be
    const auto takes = [&](const Board& board, const Share& q, int with) {
        const Answer a = answer(board, q.net, q.pins, {q.amps}, cell, certain, with);
        return std::pair(q.lost(a.states[0].volts) * way, q.unsure(a));
    };
    double volts = 0;
    for (auto& [v, off] : now) { v *= way; volts += v; all.off += off; }
    Team team(threads);
    const auto better = [](const Change& x, const Change& y) { return std::abs(x.volts) < std::abs(y.volts); };  // past zero it is a voltage again
    for (size_t from = 0; from < open.size() && all.tried < tries;) {
        // New copper lies where there was none, so it can take a little more than the part of what it lies beside
        if (all.best.size() >= size_t(count) && 1.25 * open[from].first < volts - std::abs(all.best[size_t(count) - 1].volts)) break;
        const size_t to = std::min({open.size(), from + size_t(std::max(threads, 1)), from + size_t(tries - all.tried)});
        std::vector<Change> round(to - from, Change{});
        team.each(int(to - from), [&](int i) {
            Change c = open[from + size_t(i)].second;
            if (c.how == Change::second_via) beside(b, c.cause.net, *places[c.cause.net], c);
            if (!c.room) { round[size_t(i)] = c; return; }
            const Board other = changed(b, c);
            for (size_t k = 0; k < shares.size(); k++) {
                const auto [v, off] = c.how == Change::twice_the_copper || shares[k].net == c.cause.net ? takes(other, shares[k], threads) : now[k];
                c.volts += v; c.off += off;
            }
            round[size_t(i)] = c;
        });
        all.tried += int(to - from);
        for (const Change& c : round) if (c.room && std::abs(c.volts) < (1 - kHelps) * std::abs(volts)) all.best.push_back(c);
        std::sort(all.best.begin(), all.best.end(), better);
        from = to;
    }
    if (all.best.size() > size_t(count)) all.best.resize(size_t(count));
    for (Change& c : all.best) c.volts *= way;
    return all;
}
