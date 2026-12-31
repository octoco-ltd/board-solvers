// equations.cpp: is the equation solver right? Sets with an answer that a formula gives.
//   equations            all of them: one line each, "name | unknowns | worst error | ms to prepare, factor, solve"
//
// A grid of equal resistors with its edge held at 0 V, fed with a current that follows a sine in every direction, has
// that same sine as its voltages, divided by a known number. So the exact answer is known at any size.
#include "../src/parts/sparse.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <random>

using Clock = std::chrono::steady_clock;
static double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

struct Entries {  // collects connections, gives the lower triangle
    int n;
    std::vector<int> i, j;
    std::vector<double> g, diagonal;
    explicit Entries(int size) : n(size), diagonal(size, 0.0) {}
    void connect(int a, int b, double conductance) {
        diagonal[a] += conductance; diagonal[b] += conductance;
        i.push_back(std::max(a, b)); j.push_back(std::min(a, b)); g.push_back(-conductance);
    }
    void ground(int a, double conductance) { diagonal[a] += conductance; }
    Symmetric matrix() const {
        Symmetric s;
        s.n = n; s.start.assign(n + 1, 0);
        for (int c = 0; c < n; c++) s.start[c + 1]++;
        for (int c : j) s.start[c + 1]++;
        for (int c = 0; c < n; c++) s.start[c + 1] += s.start[c];
        s.row.resize(s.start[n]); s.value.resize(s.start[n]);
        std::vector<int64_t> to(s.start.begin(), s.start.end() - 1);
        for (int c = 0; c < n; c++) { s.row[to[c]] = c; s.value[to[c]++] = diagonal[c]; }
        for (size_t k = 0; k < i.size(); k++) { s.row[to[j[k]]] = i[k]; s.value[to[j[k]]++] = g[k]; }
        return s;
    }
};

// Not a number, or no end to it, is as wrong as can be. std::max would skip it.
static double wrong(double off) { return std::isfinite(off) ? std::abs(off) : INFINITY; }

static double check(const char* name, const Symmetric& a, const std::vector<double>& b, const std::vector<double>& exact, int threads) {
    Sparse s(threads);
    const auto t0 = Clock::now(); s.analyse(a);
    const auto t1 = Clock::now(); s.factor(a);
    const auto t2 = Clock::now();
    std::vector<double> x(b);
    s.solve(x.data());
    const auto t3 = Clock::now();
    double worst = 0, largest = 0;
    for (int i = 0; i < a.n; i++) { worst = std::max(worst, wrong(x[i] - exact[i])); largest = std::max(largest, std::abs(exact[i])); }
    printf("%s | %d | %.1e | %.1f %.1f %.1f | %.1f million numbers, %.2f billion multiplications, %d fronts\n", name, a.n,
           worst / largest, ms(t0, t1), ms(t1, t2), ms(t2, t3), s.entries() / 1e6, s.work() / 1e9, s.fronts());
    fflush(stdout);
    return worst / largest;
}

static void grid(int nx, int ny, int nz, int threads) {
    const int n = nx * ny * nz;
    Entries e(n);
    std::vector<double> b(n), exact(n);
    const double pi = std::acos(-1.0), ax = pi * 3 / (nx + 1), ay = pi * 2 / (ny + 1), az = pi / (nz + 1);
    const double lambda = 4 * std::pow(std::sin(ax / 2), 2) + 4 * std::pow(std::sin(ay / 2), 2) + (nz > 1 ? 4 * std::pow(std::sin(az / 2), 2) : 0);
    for (int z = 0, i = 0; z < nz; z++)
        for (int y = 0; y < ny; y++)
            for (int x = 0; x < nx; x++, i++) {
                if (x + 1 < nx) e.connect(i, i + 1, 1);
                if (y + 1 < ny) e.connect(i, i + nx, 1);
                if (z + 1 < nz) e.connect(i, i + nx * ny, 1);
                e.ground(i, (x == 0) + (x == nx - 1) + (y == 0) + (y == ny - 1) + (nz > 1 ? (z == 0) + (z == nz - 1) : 0));
                exact[i] = std::sin(ax * (x + 1)) * std::sin(ay * (y + 1)) * (nz > 1 ? std::sin(az * (z + 1)) : 1);
                b[i] = lambda * exact[i];
            }
    char name[64];
    snprintf(name, sizeof name, nz > 1 ? "grid %d x %d x %d" : "grid %d x %d", nx, ny, nz);
    check(name, e.matrix(), b, exact, threads);
}

int main(int argc, char** argv) {
    const int threads = argc > 1 ? atoi(argv[1]) : 0;
    {   // a cube of 1 ohm resistors, corner to corner: 5/6 ohm. The far corner is ground.
        Entries e(7);
        for (int i = 0; i < 8; i++)
            for (int d = 1; d < 8; d *= 2)
                if (const int k = i ^ d; k > i) { if (k == 7) e.ground(i, 1); else e.connect(i, k, 1); }
        std::vector<double> b(7, 0.0), exact = {5. / 6, 1. / 2, 1. / 2, 1. / 3, 1. / 2, 1. / 3, 1. / 3};
        b[0] = 1;
        check("cube of resistors", e.matrix(), b, exact, threads);
    }
    {   // a chain of 100,000 resistors of 1 ohm, 1 A in at the end
        const int n = 100000;
        Entries e(n);
        std::vector<double> b(n, 0.0), exact(n);
        for (int i = 0; i < n; i++) { exact[i] = i + 1; if (i) e.connect(i - 1, i, 1); else e.ground(0, 1); }
        b[n - 1] = 1;
        check("chain", e.matrix(), b, exact, threads);
    }
    {   // a star: one point connected to 50,000 others, each with its own way to ground
        const int n = 50001;
        Entries e(n);
        std::vector<double> b(n, 0.0), exact(n);
        for (int i = 1; i < n; i++) { e.connect(0, i, 1); e.ground(i, 1); }
        b[0] = 25000;
        exact[0] = 1;
        for (int i = 1; i < n; i++) exact[i] = 0.5;
        check("star", e.matrix(), b, exact, threads);
    }
    grid(7, 5, 1, threads);
    grid(200, 150, 1, threads);
    grid(1000, 1000, 1, threads);
    grid(12, 11, 10, threads);
    grid(40, 40, 40, threads);
    {   // 3,000 sets of every shape, small enough to go wrong in every way: pick the answer first, then make b from it
        uint64_t seed = 1;
        const auto random = [&] { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return double(seed >> 11) / 9007199254740992.0; };
        double worst = 0;
        int unknowns = 0;
        for (int round = 0; round < 3000; round++) {
            const int n = 1 + int(random() * (round % 10 ? 60 : 900)), kind = round % 5;
            Entries e(n);
            const auto r = [&](int k) { return int(random() * k); };
            const auto g = [&] { return std::pow(10.0, 4 * random() - 2); };
            const auto tie = [&](int a, int b) { if (a != b) e.connect(a, b, g()); };
            if (kind == 0) for (int k = 0; k < 2 * n; k++) tie(r(n), r(n));                                     // anything
            if (kind == 1) for (int k = 0; k < n; k++) { tie(k, r(n)); tie(k, std::min(n - 1, k + 1)); }        // a line with jumps
            if (kind == 2) for (int c = 0; c < n; c += 9) for (int i = c; i < std::min(n, c + 12); i++) for (int j = c; j < i; j++) tie(i, j);  // clumps
            if (kind == 3) for (int k = 1; k < n; k++) { tie(0, k); tie(k, r(n)); if (k > 3) tie(1 + k % 3, k); }  // a few points that touch all
            if (kind == 4) for (int k = 0; k < n / 2; k++) tie(r(n), r(n));                                     // many loose pieces
            for (int k = 0; k < n; k++) e.ground(k, 0.01 * g());
            const Symmetric a = e.matrix();
            std::vector<double> x(n), b(n, 0.0);
            for (double& v : x) v = 2 * random() - 1;
            for (int c = 0; c < n; c++)
                for (int64_t q = a.start[c]; q < a.start[c + 1]; q++) {
                    b[a.row[q]] += a.value[q] * x[c];
                    if (a.row[q] != c) b[c] += a.value[q] * x[a.row[q]];
                }
            static Sparse solver(threads);  // the same one again and again, as an agent would
            solver.analyse(a); solver.factor(a); solver.factor(a); solver.solve(b.data());
            for (int i = 0; i < n; i++) worst = std::max(worst, wrong(b[i] - x[i]));
            unknowns += n;
        }
        printf("3,000 random sets | %d | %.1e | 0 0 0 |\n", unknowns, worst);
    }
    {   // a map only says in which order to work: whatever is on it, the answer stays the same
        std::mt19937 dice(3);
        const auto random = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(dice); };
        double worst = 0;
        int unknowns = 0, refused = 0;
        for (int round = 0; round < 24; round++) {
            const int nx = 90 + 25 * (round / 6), ny = 170, n = nx * ny;  // larger than one region, so it does get halved
            Entries e(n);
            for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) {
                const int i = y * nx + x;
                if (x) e.connect(i - 1, i, std::pow(10.0, random(-1, 1)));
                if (y) e.connect(i - nx, i, std::pow(10.0, random(-1, 1)));
                if (round % 2 && random(0, 1) < 0.01) e.connect(i, int(random(0, n - 1)), 1);  // and some that jump
                e.ground(i, 0.01);
            }
            std::vector<float> map;
            for (int i = 0; i < n; i++) {
                const float x = float(i % nx), y = float(i / nx);
                const std::pair<float, float> at[] = {{x, y}, {float(random(0, 1)), float(random(0, 1))}, {7, 7}, {x * 1e30f, -y}, {x, 0}, {float(int(x) / 40), float(int(y) / 40)}};
                map.push_back(at[round % 6].first); map.push_back(at[round % 6].second);
            }
            const Symmetric a = e.matrix();
            std::vector<double> x(n), b(n, 0.0);
            for (double& v : x) v = random(-1, 1);
            for (int c = 0; c < n; c++) for (int64_t q = a.start[c]; q < a.start[c + 1]; q++) { b[a.row[q]] += a.value[q] * x[c]; if (a.row[q] != c) b[c] += a.value[q] * x[a.row[q]]; }
            static Sparse solver(threads);
            solver.analyse(a, map); solver.factor(a); solver.solve(b.data());
            for (int i = 0; i < n; i++) worst = std::max(worst, wrong(b[i] - x[i]));
            unknowns += n;
            if (round < 3) {
                if (round == 0) map.pop_back(); else map[1234] = round == 1 ? NAN : INFINITY;
                try { solver.analyse(a, map); } catch (const std::invalid_argument&) { refused++; }
            }
        }
        printf("24 sets with a map | %d | %.1e | 0 0 0 |\n", unknowns, worst);
        printf("a map that is no map | 3 | %s | 0 0 0 | answered %d of 3\n", refused == 3 ? "refused" : "WRONG", 3 - refused);
    }
    {   // Loose pieces in the holes of a grid, with a map, on 1 to 4 threads. Each unknown is held to 0 by 0.001.
        double worst = 0;
        int unknowns = 0;
        for (int side : {100, 150, 400}) for (int piece : {1, 3}) for (int team = 1; team <= 4; team++) {
            std::vector<int> id(size_t(side) * side, -1);
            std::vector<float> map;
            int n = 0;
            for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
                const int u = x % 20 - 5, v = y % 20;
                if (v >= 9 && v <= 11 && u >= -1 && u <= piece && !(v == 10 && u >= 0 && u < piece)) continue;  // the hole round it
                id[size_t(y) * side + x] = n++;
                map.push_back(float(x)); map.push_back(float(y));
            }
            Entries e(n);
            for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
                const int i = id[size_t(y) * side + x];
                if (i < 0) continue;
                e.ground(i, 1e-3);
                if (x && id[size_t(y) * side + x - 1] >= 0) e.connect(id[size_t(y) * side + x - 1], i, 1);
                if (y && id[size_t(y - 1) * side + x] >= 0) e.connect(id[size_t(y - 1) * side + x], i, 1);
            }
            const Symmetric a = e.matrix();
            const auto known = [](int i) { return 0.3 + 0.1 * (i % 13); };
            std::vector<double> x(n, 0.0);
            for (int c = 0; c < n; c++) for (int64_t q = a.start[c]; q < a.start[c + 1]; q++) { x[a.row[q]] += a.value[q] * known(c); if (a.row[q] != c) x[c] += a.value[q] * known(a.row[q]); }
            try {
                Sparse solver(team);
                solver.analyse(a, map); solver.factor(a); solver.solve(x.data());
            } catch (const std::exception&) { worst = INFINITY; }  // it has an answer
            for (int i = 0; i < n; i++) worst = std::max(worst, wrong(x[i] - known(i)));
            unknowns += n;
        }
        printf("loose pieces with a map | %d | %.1e | 0 0 0 |\n", unknowns, worst);
    }
    {   // equations that come in pieces, some places more than once and some held at zero: against adding them up one by one
        const int n = 300, pieces = 37;
        uint64_t seed = 11;
        const auto dice = [&](int most) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return int(seed % uint64_t(most)); };
        std::vector<Terms> given(pieces);
        std::vector<double> sum(size_t(n) * n, 0.0);
        for (int k = 0; k < 40000; k++) {
            const int i = dice(n + 5) - 5, j = dice(n + 5) - 5;
            const double v = dice(2001) - 1000;  // whole numbers: adding them up in any order is exact
            given[dice(pieces - 1)].add(i, j, v);  // the last piece stays empty
            if (i >= 0 && j >= 0) sum[size_t(std::max(i, j)) * n + std::min(i, j)] += v;
        }
        double worst = 0;
        for (int with : {1, 3, 8}) {
            Team team(with);
            std::vector<Terms> again = given;
            const Symmetric a = matrix_of(again, n, team);
            std::vector<double> left = sum;
            if (a.n != n || a.start.size() != size_t(n) + 1) worst = INFINITY;
            else for (int c = 0; c < n; c++) for (int64_t q = a.start[c]; q < a.start[c + 1]; q++) {
                if (a.row[q] < c || (q > a.start[c] && a.row[q] <= a.row[q - 1])) worst = INFINITY;  // the lower triangle, every place once
                left[size_t(a.row[q]) * n + c] -= a.value[q];
            }
            for (double v : left) worst = std::max(worst, std::abs(v));
        }
        printf("equations in pieces | %d | %.1e | 0 0 0 |\n", n, worst);
    }
    {   // nothing holds these three points: there is no answer, and it has to say so
        Entries e(3);
        e.connect(0, 1, 1); e.connect(1, 2, 1);
        Sparse s(threads);
        const Symmetric a = e.matrix();
        s.analyse(a);
        try { s.factor(a); puts("floating | 3 | WRONG | 0 0 0 |"); }
        catch (const std::exception& x) { printf("floating | 3 | refused | 0 0 0 | %s\n", x.what()); }
    }
    const auto refuses = [](const char* name, int tries, int answered) {
        printf("%s | %d | %s | 0 0 0 | answered %d of %d\n", name, tries, answered ? "WRONG" : "refused", answered, tries);
    };
    {   // the same with large and small grids and uneven values: what is left of the last pivot is then other pivots' rounding
        uint64_t seed = 7;
        const auto random = [&] { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return double(seed >> 11) / 9007199254740992.0; };
        Sparse s(threads);
        const auto answers = [&](int side, double decades, double ground) {
            Entries e(side * side);
            const auto g = [&] { return decades ? std::pow(10.0, decades * (2 * random() - 1)) : 0.5 + random(); };
            for (int i = 0; i < side * side; i++) {
                if (i % side + 1 < side) e.connect(i, i + 1, g());
                if (i + side < side * side) e.connect(i, i + side, g());
            }
            if (ground != 0) e.ground(side * side / 2, ground);
            const Symmetric a = e.matrix();
            s.analyse(a);
            try { s.factor(a); return 1; } catch (const std::runtime_error&) { return 0; }
        };
        int even = 0, uneven = 0, small = 0, negative = 0, sound = 0;
        for (int i = 0; i < 100; i++) {
            even += answers(100, 0, 0);
            uneven += answers(100, 3, 0);
            small += answers(2, 3, 0);
            negative += answers(60, 0, -1e-14);
            sound += answers(60, 0, 1);
        }
        refuses("floating grids", 100, even);
        refuses("floating grids, uneven", 100, uneven);
        refuses("floating squares", 100, small);
        refuses("held by less than nothing", 100, negative);
        printf("held grids | 100 | %s | 0 0 0 | answered %d of 100, and has to\n", sound == 100 ? "answered" : "WRONG", sound);
    }
    {   // a small piece that hangs on next to nothing, beside a large sound sheet: refuse, or be right
        int wrong_ones = 0, tries = 0;
        Sparse s(threads);
        for (double link : {10., 1e-5}) for (double hold : {1e-12, 1e-19, 0.}) for (int side : {100, 300}) {
            const int n = side * side + 2;
            Entries e(n);
            for (int i = 0; i < side * side; i++) {
                if (i % side + 1 < side) e.connect(i, i + 1, 2000);
                if (i + side < side * side) e.connect(i, i + side, 2000);
            }
            e.ground(0, 2000);
            e.connect(n - 2, n - 1, link);
            std::vector<double> b(n, 0.0);
            for (int i : {n - 2, n - 1}) { e.ground(i, hold); b[i] = hold; }  // each held at 1 V
            tries++;
            const Symmetric a = e.matrix();
            s.analyse(a);
            try { s.factor(a); s.solve(b.data()); if (!(wrong(b[n - 1] - 1) < 1e-3) || hold == 0) wrong_ones++; } catch (const std::runtime_error&) {}
        }
        refuses("a small loose piece", tries, wrong_ones);
    }
    {   // several right-hand sides at once, and couplings of both signs
        uint64_t seed = 99;
        const auto random = [&] { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return double(seed >> 11) / 9007199254740992.0; };
        double worst = 0;
        int unknowns = 0;
        for (int round = 0; round < 300; round++) {
            const int n = 2 + int(random() * 300), columns = 1 + round % 5;
            Entries e(n);
            for (int k = 0; k < 3 * n; k++) {
                const int i = int(random() * n), j = int(random() * n);
                if (i == j) continue;
                const double g = random() + 0.01;
                e.connect(i, j, g);
                if (k % 2) e.g.back() = g;  // pulls the other way: still positive definite, the diagonal is as large
            }
            for (int i = 0; i < n; i++) e.ground(i, 0.1);
            const Symmetric a = e.matrix();
            std::vector<double> x(size_t(n) * columns), b(x.size(), 0.0);
            for (double& v : x) v = 2 * random() - 1;
            for (int k = 0; k < columns; k++) for (int c = 0; c < n; c++) for (int64_t q = a.start[c]; q < a.start[c + 1]; q++) {
                b[size_t(k) * n + a.row[q]] += a.value[q] * x[size_t(k) * n + c];
                if (a.row[q] != c) b[size_t(k) * n + c] += a.value[q] * x[size_t(k) * n + a.row[q]];
            }
            Sparse s(threads);
            s.analyse(a); s.factor(a); s.solve(b.data(), columns);
            for (size_t i = 0; i < x.size(); i++) worst = std::max(worst, wrong(b[i] - x[i]));
            unknowns += n;
        }
        printf("300 random sets, both signs, 1 to 5 at once | %d | %.1e | 0 0 0 |\n", unknowns, worst);
    }
    {   // used in the wrong way: it has to say so
        const Symmetric one{4, {0, 3, 5, 7, 8}, {0, 1, 2, 1, 3, 2, 3, 3}, {3, -1, -1, 3, -1, 3, -1, 3}};
        Symmetric other = one, brief = one, bad = one;
        other.start = {0, 3, 5, 7, 8}; other.row = {0, 1, 3, 1, 2, 2, 3, 3};
        brief.value.pop_back();
        bad.value[0] = -3;
        int answered = 0, tries = 0;
        std::vector<double> x(4, 1.0);
        const auto throws = [&](auto f) { tries++; try { f(); answered++; } catch (const std::exception&) {} };
        Sparse s(threads);
        throws([&] { s.solve(x.data()); });
        s.analyse(one);
        throws([&] { s.solve(x.data()); });
        throws([&] { s.factor(other); });
        throws([&] { s.factor(brief); });
        s.factor(one); s.solve(x.data());
        throws([&] { s.factor(bad); });
        throws([&] { s.solve(x.data()); });
        s.factor(one); s.solve(x.data());
        refuses("used in the wrong way", tries, answered);
    }
    {   // a job that throws, on any thread: the exception comes out, everybody has stopped, and the team works on
        int lost = 0, tries = 0;
        for (int size : {1, 2, 6}) {
            Team team(size);
            for (int bad = 0; bad < 40; bad++) {
                std::atomic<int> inside{0};
                tries++;
                try {
                    team.run(40, [&](int i) { inside++; if (i == bad) { inside--; throw std::bad_alloc(); } std::this_thread::yield(); inside--; });
                    lost++;
                } catch (const std::bad_alloc&) { if (inside) lost++; }
                std::atomic<int> sum{0};
                team.run(40, [&](int i) { sum += i; });
                if (sum != 780) lost++;
            }
        }
        refuses("a job that fails", tries, lost);
    }
    {   // Long jobs that share out steps of their own. Every step once, also where one of them fails; and while a job has nothing to share, the others go on: here the first one
        // waits for the second to begin, and a step for another step beside it. Alone each would wait for ever.
        int lost = 0, tries = 0;
        const auto wait = [&](const std::atomic<int>& what, int until) {
            const auto from = std::chrono::steady_clock::now();
            while (what < until) { if (std::chrono::steady_clock::now() - from > std::chrono::seconds(5)) return false; std::this_thread::yield(); }
            return true;
        };
        for (int size : {2, 3, 4, 7}) for (int round = 0; round < 60; round++) {
            const Team team(size);
            const int bad = round % 3 ? -1 : round % 12;  // this job fails, in one of its steps
            std::array<std::atomic<int>, 12> steps{}, whole{};
            std::atomic<int> begun{0}, beside{0}, late{0};
            bool out = false;
            tries++;
            try {
                team.each(12, [&](int job) {
                    begun++;
                    if (job == 0 && !wait(begun, 2)) late++;
                    team.run(30, [&](int step) {
                        if (job == bad && step == 7) throw std::bad_alloc();
                        if (job == 0 && bad != 0 && step < 2) { beside++; if (!wait(beside, 2)) late++; }
                        steps[size_t(job)] += step + 1;
                    });
                    whole[size_t(job)]++;
                });
            } catch (const std::bad_alloc&) { out = true; }
            bool right = out == (bad >= 0) && !late;
            for (size_t job = 0; job < 12; job++) {
                if (bad < 0) right = right && whole[job] == 1 && steps[job] == 465;
                else if (whole[job]) right = right && int(job) != bad && whole[job] == 1 && steps[job] == 465;
            }
            lost += !right;
            if (late) break;  // it waited long enough
        }
        refuses("jobs inside jobs", tries, lost);
    }
}
