// net.cpp: direct current in a network of resistors, voltage sources and current sources, read from a SPICE file.
//   net grid.spice                 every voltage: "name volts" on standard output
//   net grid.spice --check known   compares with a file of known voltages instead
// The summary goes to standard error. It exits 1, with the reason, when it can't give an answer.
//
// It reads R, V, I, comments, .op and .end. Anything else in the file is refused, not skipped. As in SPICE, capitals don't
// count, gnd is ground, m is milli and meg is mega, and line 1 is the title: it has to be a comment here, so that no part
// gets lost there. Names are printed in small letters.
//
// Copper that hangs on something through a very large resistance loses that resistance in rounding. So the answer is put
// back into the resistors one by one, and what doesn't add up is solved for and added, until nothing changes any more.
#include "parts/sparse.hpp"
#include <chrono>
#include <cstdio>
#include <numeric>
#include <string_view>

[[noreturn]] static void refuse(const std::string& why) { fprintf(stderr, "can't: %s\n", why.c_str()); std::exit(1); }

static std::string read(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) refuse(std::string("no file ") + path);
    std::string s;
    char part[1 << 16];
    for (size_t k; (k = fread(part, 1, sizeof part, f)) > 0;) s.append(part, k);
    fclose(f);
    return s;
}

class Names {  // a number for every name
public:
    Names() : slot(1 << 16, -1) {}
    int find(std::string_view s) const { return slot[seek(s)]; }
    int add(std::string_view s) {
        const size_t at = seek(s);
        if (slot[at] >= 0) return slot[at];
        const int id = int(name.size());
        name.push_back(s);
        slot[at] = id;
        if (name.size() * 2 > slot.size()) {
            slot.assign(slot.size() * 4, -1);
            for (int i = 0; i < int(name.size()); i++) slot[seek(name[i])] = i;
        }
        return id;
    }
    std::vector<std::string_view> name;

private:
    size_t seek(std::string_view s) const {
        uint64_t h = 1469598103934665603u;
        for (char c : s) h = (h ^ uint8_t(c)) * 1099511628211u;
        size_t at = (h ^ h >> 29) & (slot.size() - 1);
        while (slot[at] >= 0 && name[slot[at]] != s) at = (at + 1) & (slot.size() - 1);
        return at;
    }
    std::vector<int> slot;
};

// A number, then perhaps a factor, then perhaps a unit: 4.7, 4.7k, 4.7kohm. Not 2k2 or 4,7k.
static double number(std::string_view s) {
    const std::string t(s);
    const size_t digits = t.find_first_not_of("0123456789.+-e");
    const std::string head = t.substr(0, digits);
    char* end;
    double v = strtod(head.c_str(), &end);
    const std::string_view tail = std::string_view(t).substr(digits == std::string::npos ? t.size() : digits);
    bool fine = !t.empty() && *end == 0 && digits != 0;
    for (char c : tail) fine = fine && c >= 'a' && c <= 'z';
    if (!fine) refuse("not a number: " + t);
    if (tail.starts_with("meg")) v *= 1e6;
    else if (tail.starts_with("mil")) v *= 25.4e-6;
    else if (!tail.empty()) switch (tail[0]) {
        case 't': v *= 1e12; break; case 'g': v *= 1e9; break; case 'k': v *= 1e3; break; case 'm': v *= 1e-3; break;
        case 'u': v *= 1e-6; break; case 'n': v *= 1e-9; break; case 'p': v *= 1e-12; break; case 'f': v *= 1e-15; break;
        case 'a': refuse(t + ": some programs read this a as 1e-18, leave it out");
        default: break;  // a unit, such as v or ohm
    }
    if (!std::isfinite(v)) refuse("not a number: " + t);
    return v;
}

static std::string small_letters(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}

struct Part { int a, b; double value; };

int main(int argc, char** argv) try {
    if (argc != 2 && !(argc == 4 && !strcmp(argv[2], "--check"))) { fputs("net grid.spice [--check known]\n", stderr); return 2; }
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const auto t0 = Clock::now();
    const std::string text = small_letters(read(argv[1]));
    Names names, parts;
    names.add("0");
    std::vector<Part> resistors, sources, currents;
    for (size_t p = 0, line = 1; p < text.size(); line++) {
        size_t end = text.find('\n', p);
        if (end == std::string::npos) end = text.size();
        std::string_view word[6];
        int words = 0;
        for (size_t q = p; q < end && words < 6;) {
            while (q < end && std::isspace(uint8_t(text[q]))) q++;
            const size_t from = q;
            while (q < end && !std::isspace(uint8_t(text[q]))) q++;
            if (q > from) word[words++] = std::string_view(text).substr(from, q - from);
        }
        p = end + 1;
        if (!words || word[0][0] == '*') continue;
        if (line == 1) refuse("line 1 is the title in SPICE, and would be skipped: start with a comment, * and some words");
        const char kind = word[0][0];
        if (kind == '.') {
            if (word[0] == ".op") continue;
            if (word[0] == ".end") break;
            refuse("line " + std::to_string(line) + ": " + std::string(word[0]));
        }
        if ((kind != 'r' && kind != 'v' && kind != 'i') || words != 4)
            refuse("line " + std::to_string(line) + " isn't a resistor or a source with one value");
        if (parts.add(word[0]) != int(resistors.size() + sources.size() + currents.size()))
            refuse("line " + std::to_string(line) + ": there is another " + std::string(word[0]));
        const auto point = [&](std::string_view w) { return names.add(w == "gnd" ? "0" : w); };
        const Part part{point(word[1]), point(word[2]), number(word[3])};
        (kind == 'r' ? resistors : kind == 'v' ? sources : currents).push_back(part);
    }
    const int points = int(names.name.size());
    if (points < 2) refuse("there is no circuit in this file");

    // Points joined by 0 ohm or 0 V are one. Every other voltage source has to hold its point against ground.
    std::vector<int> same(points);
    std::iota(same.begin(), same.end(), 0);
    const auto root = [&](int i) { while (same[i] != i) i = same[i] = same[same[i]]; return i; };
    const auto join = [&](int a, int b) { a = root(a); b = root(b); same[std::max(a, b)] = std::min(a, b); };
    for (const Part& v : sources) if (v.value == 0) join(v.a, v.b);
    for (const Part& r : resistors) {
        if (r.value < 0) refuse("a negative resistor");
        if (r.value == 0) join(r.a, r.b);
    }
    constexpr double kFree = 1e300;
    std::vector<double> volt(points, kFree);
    volt[0] = 0;
    for (const Part& v : sources) {
        if (v.value == 0) continue;
        const int a = root(v.a), b = root(v.b);
        if (a && b) refuse("a voltage source between two points that aren't ground");
        if (a == b) refuse("a voltage source that is short-circuited");
        double& at = volt[a ? a : b];
        const double value = a ? v.value : -v.value;
        if (at != kFree && at != value) refuse("two different voltages on one point");
        at = value;
    }
    std::vector<int> unknown(points, -1);
    int n = 0;
    for (int i = 0; i < points; i++) if (root(i) == i && volt[i] == kFree) unknown[i] = n++;

    // The set of equations: what flows in at every point flows out again.
    Symmetric a;
    a.n = n; a.start.assign(n + 1, 0);
    std::vector<double> diagonal(n, 0.0), feed(n, 0.0);
    std::vector<int> group(points);  // is every point held by something?
    std::iota(group.begin(), group.end(), 0);
    const auto held = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
    for (const Part& r : resistors) {
        const int i = root(r.a), j = root(r.b), x = unknown[i], y = unknown[j];
        if (i == j) continue;
        const double g = 1 / r.value;
        if (x >= 0) diagonal[x] += g;
        if (y >= 0) diagonal[y] += g;
        if (x >= 0 && y >= 0) a.start[std::min(x, y) + 1]++;
        else if (x >= 0) feed[x] += g * volt[j];
        else if (y >= 0) feed[y] += g * volt[i];
        const int u = held(x >= 0 ? i : 0), v = held(y >= 0 ? j : 0);
        group[std::max(u, v)] = std::min(u, v);
    }
    for (const Part& c : currents) {  // SPICE: the current leaves the first point and comes back at the second
        const int x = unknown[root(c.a)], y = unknown[root(c.b)];
        if (x >= 0) feed[x] -= c.value;
        if (y >= 0) feed[y] += c.value;
    }
    for (int i = 0; i < points; i++)
        if (unknown[i] >= 0 && held(i) != 0) refuse("nothing holds the voltage of " + std::string(names.name[i]));
    for (int c = 0; c < n; c++) a.start[c + 1] += a.start[c] + 1;
    a.row.resize(a.start[n]); a.value.resize(a.start[n]);
    std::vector<int64_t> to(a.start.begin(), a.start.end() - 1);
    for (int c = 0; c < n; c++) { a.row[to[c]] = c; a.value[to[c]++] = diagonal[c]; }
    for (const Part& r : resistors) {
        const int x = unknown[root(r.a)], y = unknown[root(r.b)];
        if (x < 0 || y < 0 || x == y) continue;
        int64_t& at = to[std::min(x, y)];
        a.row[at] = std::max(x, y); a.value[at++] = -1 / r.value;
    }
    const auto t1 = Clock::now();
    Sparse solver(0, 4e15);  // it corrects its own answers, so it can take more than others. Above this they were found wrong
    if (n) solver.analyse(a);
    const auto t2 = Clock::now();
    if (n) solver.factor(a);
    const auto t3 = Clock::now();
    std::vector<double> x(feed);
    if (n) solver.solve(x.data());

    // Pieces that have no unknown in common are judged by themselves: a large current in one says nothing about another.
    std::vector<int> piece(n);
    std::iota(piece.begin(), piece.end(), 0);
    const auto piece_of = [&](int i) { while (piece[i] != i) i = piece[i] = piece[piece[i]]; return i; };
    std::vector<Part> wires;
    for (const Part& r : resistors) {
        const int i = root(r.a), j = root(r.b), u = unknown[i], v = unknown[j];
        if (i == j || (u < 0 && v < 0)) continue;
        wires.push_back({i, j, r.value});
        if (u >= 0 && v >= 0) { const int p = piece_of(u), q = piece_of(v); piece[std::max(p, q)] = std::min(p, q); }
    }
    for (int i = 0; i < n; i++) piece[i] = piece_of(i);
    std::vector<double> given(n, 0.0), rest(n), most_amps(n), rounding(n);
    for (const Part& c : currents) {
        const int u = unknown[root(c.a)], v = unknown[root(c.b)];
        if (u >= 0) given[u] -= c.value;
        if (v >= 0) given[v] += c.value;
    }
    const auto volts = [&](int i) { return unknown[i] < 0 ? volt[i] : x[unknown[i]]; };
    const auto lost = [&] {  // the current that each point gains or loses, resistor by resistor
        rest = given;
        for (const Part& w : wires) {
            const int u = unknown[w.a], v = unknown[w.b];
            const double amps = (volts(w.a) - volts(w.b)) / w.value;
            if (u >= 0) rest[u] -= amps;
            if (v >= 0) rest[v] += amps;
        }
    };
    int rounds = 0;
    double off = 0;  // the largest part of its piece's voltage that an answer can still be off
    std::vector<double> step(n), size(n), before(n, 1.0);
    for (bool settled = n == 0; !settled;) {
        if (++rounds > 20) refuse("the voltages don't settle: something hangs on far too large a resistance");
        lost();
        solver.solve(rest.data());
        std::fill(step.begin(), step.end(), 0.0);
        std::fill(size.begin(), size.end(), 0.0);
        for (int i = 0; i < n; i++) {
            x[i] += rest[i];
            if (!std::isfinite(x[i])) refuse("the voltages have no bound");
            step[piece[i]] = std::max(step[piece[i]], std::abs(rest[i]));
            size[piece[i]] = std::max(size[piece[i]], std::abs(x[i]));
        }
        settled = true;
        off = 0;
        for (int i = 0; i < n; i++) {
            if (piece[i] != i || step[i] == 0) continue;
            const double now = step[i] / size[i], shrinks = now / before[i], left = rounds > 1 && shrinks < 0.5 ? now * shrinks / (1 - shrinks) : now;
            off = std::max(off, std::min(now, left));
            if (now > 1e-12 && left > 1e-12) {
                if (rounds > 1 && shrinks >= 0.5) refuse("the voltages don't settle: something hangs on far too large a resistance");
                settled = false;
            }
            before[i] = std::max(now, 1e-300);
        }
    }
    const auto t4 = Clock::now();

    off = std::max(off, 2.2e-16);

    // Its own check: does what flows in at every point flow out again? Against the largest current at that point.
    lost();
    for (const Part& w : wires) {
        const double amps = std::abs(volts(w.a) - volts(w.b)) / w.value, fuzz = (std::abs(volts(w.a)) + std::abs(volts(w.b))) / w.value * 1e-15;
        for (int u : {unknown[w.a], unknown[w.b]})
            if (u >= 0) { most_amps[u] = std::max(most_amps[u], amps); rounding[u] += fuzz; }
    }
    for (int i = 0; i < n; i++) {
        const double allowed = 1e-9 * std::max(most_amps[i], std::abs(given[i])) + rounding[i];
        if (!(std::abs(rest[i]) <= allowed)) refuse("the currents don't add up at " + std::string(names.name[std::find(unknown.begin(), unknown.end(), i) - unknown.begin()]));
    }
    const auto value = [&](int i) { return volts(root(i)); };

    fprintf(stderr, "unknowns %d | read %.0f ms, prepare %.0f, factor %.0f, solve %.0f | numbers %lld | corrected %d times, off by at most %.1e of the voltage\n", n,
            ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4), (long long)solver.entries(), rounds, off);
    if (argc == 2) {
        for (int i = 1; i < points; i++) printf("%.*s %.12g\n", int(names.name[i].size()), names.name[i].data(), value(i));
        return 0;
    }
    const std::string known = small_letters(read(argv[3]));
    int compared = 0, missing = 0;
    double most = 0, sum = 0;
    std::string_view where = "-";
    for (size_t p = 0; p < known.size();) {
        size_t end = known.find('\n', p);
        if (end == std::string::npos) end = known.size();
        const std::string_view line = std::string_view(known).substr(p, end - p);
        p = end + 1;
        const size_t gap = line.find_first_of(" \t");
        if (gap == std::string_view::npos || line[0] == '*') continue;
        const size_t from = line.find_first_not_of(" \t", gap);
        if (from == std::string_view::npos) continue;
        size_t stop = line.find_first_of(" \t\r", from);
        if (stop == std::string_view::npos) stop = line.size();
        const int i = names.find(line.substr(0, gap));
        if (i < 0) { missing++; continue; }
        double d = std::abs(value(i) - number(line.substr(from, stop - from)));
        if (!std::isfinite(d)) d = INFINITY;
        compared++; sum += d;
        if (d > most) { most = d; where = names.name[i]; }
    }
    printf("compared %d | worst %.2e V at %.*s | average %.2e V | not in the network %d\n", compared, most,
           int(where.size()), where.data(), compared ? sum / compared : 0, missing);
} catch (const std::exception& e) { refuse(e.what()); }
