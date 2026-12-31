// sparse.hpp: solves A x = b where A is symmetric, positive definite and nearly all zeros.
// Every solver here ends in such a set: copper cut into cells, heat, circuits.
//
//   Sparse s;
//   s.analyse(a);   // once for a pattern: in which order to eliminate, and where every number goes
//   s.analyse(a, map);   // the same, when each unknown has a place on a map: much faster for a large board
//   s.factor(a);    // once for a set of values; throws if they have no certain answer
//   s.solve(x);     // once for each right-hand side, in place
//
// How: a large map is halved again and again, each time along the line that crosses the fewest unknowns. Those go last, so
// the two halves have nothing to do with each other. What is left at the end of the halving is put in order by minimum
// degree. Unknowns that are eliminated together form one dense block (a "front"). Each front takes over what its children
// left, eliminates its own columns and hands the rest to its parent. So all the arithmetic happens in dense matrices, and
// separate branches run at once.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// The lower triangle by columns, the diagonal included. An entry may appear twice: both count.
struct Symmetric {
    int n = 0;
    std::vector<int64_t> start;  // n + 1
    std::vector<int> row;
    std::vector<double> value;
};

// ---------------------------------------------------------------- threads

// How many threads to use where nobody says so. In large machines half of the cores are often slow ones, or not there at all but one core that counts as two.
inline int cores() { const int all = int(std::thread::hardware_concurrency()); return all <= 4 ? std::max(1, all) : std::clamp(all / 2, 4, 8); }

// All threads of the program are one crew. A Team is the right to ask for so many of them, for one step at a time. Who is free helps where the most waits for it: first the step of the
// longest job, then the next one. So jobs that each have steps of their own can run side by side, and while one is busy with something that can't be shared, the others go on.
class Team {
public:
    explicit Team(int size) : most(std::max(1, size)) { crew().grow(most - 1); }
    int size() const { return most; }

    // Calls f(0) to f(jobs - 1), each once, on whoever is free. If one throws, the ones not yet started are left out, and the first exception comes out here once everybody has stopped.
    void run(int jobs, const std::function<void(int)>& f) const {
        if (most == 1 || jobs < 2) { for (int i = 0; i < jobs; i++) f(i); return; }
        Batch b{&f, jobs, most, false, turn};
        crew().run(b);
    }
    // The same for long jobs that share out steps of their own, the longest first: while one of those has something to share, that goes before the next job.
    void each(int jobs, const std::function<void(int)>& f) const {
        if (most == 1 || jobs < 2) { for (int i = 0; i < jobs; i++) f(i); return; }
        Batch b{&f, jobs, most, true, 0};
        crew().run(b);
    }
    // The same for a range: f(from, to), in pieces of at least `least`.
    void split(int64_t size, int64_t least, const std::function<void(int64_t, int64_t)>& f) const {
        const int parts = int(std::clamp<int64_t>(size / std::max<int64_t>(1, least), 1, this->size() * 4));
        run(this->size() == 1 ? 1 : parts, [&, all = this->size() == 1 ? 1 : parts](int i) { f(size * i / all, size * (i + 1) / all); });
    }

private:
    struct Batch {
        const std::function<void(int)>* f;
        int jobs, most;
        bool lasting;     // long jobs
        int turn;         // of the long job that this is a step of: the longest is 0
        std::atomic<int> next{0};
        std::atomic<int> inside{0};  // threads at work in it. Changes only under the lock, and so does what follows
        std::exception_ptr trouble = nullptr;
        bool open() const { return next < jobs && inside < most; }
    };
    class Crew {
    public:
        ~Crew() {
            { std::lock_guard hold(lock); stop = true; news++; }
            wake.notify_all();
            for (auto& h : helpers) h.join();
        }
        void grow(int size) {
            if (count >= size) return;
            std::lock_guard hold(lock);
            while (int(helpers.size()) < size) helpers.emplace_back([this] { help(nullptr); });
            count = int(helpers.size());
        }
        void run(Batch& b) {
            {
                std::lock_guard hold(lock);
                all.push_back(&b);
                b.inside = b.lasting ? 0 : 1;
                tell();
            }
            if (b.lasting) help(&b);
            else {
                share(b);
                for (int i = 0; i < kAwake && b.inside > 1; i++) std::this_thread::yield();
                std::unique_lock hold(lock);
                b.inside--;
                done.wait(hold, [&] { return b.inside == 0; });
            }
            {
                std::lock_guard hold(lock);
                all.erase(std::find(all.begin(), all.end(), &b));
            }
            if (b.trouble) std::rethrow_exception(b.trouble);
        }

    private:
        static constexpr int kAwake = 100;  // the next work often comes right after: only then to sleep
        void tell() { news++; if (asleep) wake.notify_all(); }
        void share(Batch& b) {
            const int before = std::exchange(turn, b.turn);
            try {
                for (int i; (i = b.next++) < b.jobs;) {
                    if (b.lasting) turn = i;
                    (*b.f)(i);
                    if (b.lasting) break;  // first see who needs help
                }
            } catch (...) {
                std::lock_guard hold(lock);
                if (!b.trouble) b.trouble = std::current_exception();
                b.next = b.jobs;
            }
            turn = before;
        }
        // Where there is something to do, under the lock: a step before a long job, and of the steps that of the longest job. Who waits for `own` begins no long job of others.
        Batch* find(const Batch* own) const {
            Batch* best = nullptr;
            for (Batch* b : all) if (b->open() && !(own && b->lasting && b != own) && (!best || std::pair(b->lasting, b->turn) < std::pair(best->lasting, best->turn))) best = b;
            return best;
        }
        // Works on whatever there is: for ever, or until all of `own` is done.
        void help(Batch* own) {
            std::unique_lock hold(lock);
            while (!stop) {
                if (Batch* b = find(own)) {
                    b->inside++;
                    hold.unlock();
                    share(*b);
                    hold.lock();
                    if (--b->inside == 0) { if (b->lasting) tell(); else done.notify_all(); }
                    continue;
                }
                if (own && own->next >= own->jobs && own->inside == 0) return;
                const int64_t seen = news;
                hold.unlock();
                for (int i = 0; i < kAwake && news == seen; i++) std::this_thread::yield();
                hold.lock();
                asleep++;
                wake.wait(hold, [&] { return news != seen; });
                asleep--;
            }
        }
        std::vector<std::thread> helpers;
        std::vector<Batch*> all;
        std::mutex lock;
        std::condition_variable wake, done;
        std::atomic<int64_t> news{0};
        std::atomic<int> count{0};
        int asleep = 0;
        bool stop = false;
    };
    static Crew& crew() { static Crew one; return one; }
    static inline thread_local int turn = 0;
    int most;
};

// ---------------------------------------------------------------- dense arithmetic (columns, one after the other)

namespace dense {

// a * b + c, rounded once. Only where the chip has it: elsewhere it would be a slow call.
#if defined(__aarch64__) || defined(__FMA__)
inline double fused(double a, double b, double c) { return __builtin_fma(a, b, c); }
#else
inline double fused(double a, double b, double c) { return a * b + c; }
#endif

// Nearly all the time goes into these two loops. They are written so that FTLC keeps everything but a and c in registers
// and uses the fused operation: 47 Gflop/s on one core of an M3, where a tile of 8 x 4 sums gave 19.
// Four columns of c (n rows) -= four columns of a times b: b[4 * k + j] is for column k of a and column j of c.
inline void sweep4(int n, const double* __restrict a, int64_t la, const double* b, double* __restrict c, int64_t lc) {
    const double *__restrict a0 = a, *__restrict a1 = a + la, *__restrict a2 = a + 2 * la, *__restrict a3 = a + 3 * la;
    double *__restrict c0 = c, *__restrict c1 = c + lc, *__restrict c2 = c + 2 * lc, *__restrict c3 = c + 3 * lc;
    const double b00 = -b[0], b10 = -b[1], b20 = -b[2], b30 = -b[3], b01 = -b[4], b11 = -b[5], b21 = -b[6], b31 = -b[7];
    const double b02 = -b[8], b12 = -b[9], b22 = -b[10], b32 = -b[11], b03 = -b[12], b13 = -b[13], b23 = -b[14], b33 = -b[15];
    for (int i = 0; i < n; i++) {
        const double x0 = a0[i], x1 = a1[i], x2 = a2[i], x3 = a3[i];
        c0[i] = fused(x3, b03, fused(x2, b02, fused(x1, b01, fused(x0, b00, c0[i]))));
        c1[i] = fused(x3, b13, fused(x2, b12, fused(x1, b11, fused(x0, b10, c1[i]))));
        c2[i] = fused(x3, b23, fused(x2, b22, fused(x1, b21, fused(x0, b20, c2[i]))));
        c3[i] = fused(x3, b33, fused(x2, b32, fused(x1, b31, fused(x0, b30, c3[i]))));
    }
}
inline void sweep1(int n, const double* __restrict a, int64_t la, const double* b, double* __restrict c) {
    const double *__restrict a0 = a, *__restrict a1 = a + la, *__restrict a2 = a + 2 * la, *__restrict a3 = a + 3 * la;
    const double b0 = -b[0], b1 = -b[4], b2 = -b[8], b3 = -b[12];
    for (int i = 0; i < n; i++) c[i] = fused(a3[i], b3, fused(a2[i], b2, fused(a1[i], b1, fused(a0[i], b0, c[i]))));
}
inline void sweep(int n, const double* __restrict a, double b, double* __restrict c) {
    const double f = -b;
    for (int i = 0; i < n; i++) c[i] = fused(a[i], f, c[i]);
}

// c (m x n) -= a (m x k) times the transpose of b (n x k). With `lower`, what lies above the diagonal of c is of no use
// to anyone: it may or may not be changed.
inline void subtract(int m, int n, int k, const double* a, int64_t lda, const double* b, int64_t ldb, double* c,
                     int64_t ldc, bool lower) {
    constexpr int kDeep = 64, kRows = 192;  // a block of a this large stays in the first cache
    if (m <= 0 || n <= 0 || k <= 0) return;
    if (k < 3 || n < 3) {
        for (int j = 0; j < n; j++)
            for (int p = 0; p < k; p++) { const int top = lower ? j : 0; sweep(m - top, a + top + p * lda, b[j + p * ldb], c + top + j * ldc); }
        return;
    }
    thread_local std::vector<double> store;
    const size_t need = size_t(n + 3) * kDeep + size_t(kRows) * kDeep;
    if (store.size() < need) store.resize(need);
    double *const pa = store.data(), *const pb = pa + kRows * kDeep;
    for (int p = 0; p < k; p += kDeep) {
        const int deep = std::min(kDeep, k - p), full = (deep + 3) / 4 * 4;  // columns that aren't there count as zeros
        for (int j = 0; j < n; j += 4)
            for (int q = 0; q < full; q++) for (int r = 0; r < 4; r++) pb[j * full + 4 * q + r] = q < deep && j + r < n ? b[j + r + (p + q) * ldb] : 0;
        const bool as_is = full == deep && int64_t(m) * deep <= kRows * kDeep;
        for (int i = 0; i < m; i += kRows) {
            const int high = std::min(kRows, m - i);
            const double* from = a + i + p * lda;
            int64_t la = lda;
            if (!as_is) {
                for (int q = 0; q < full; q++) for (int r = 0; r < high; r++) pa[q * kRows + r] = q < deep ? from[r + q * lda] : 0;
                from = pa; la = kRows;
            }
            for (int j = 0; j < n; j += 4) {
                if (lower && j >= i + high) break;
                const int top = lower ? std::max(0, j - i) : 0;
                double* to = c + i + top + j * ldc;
                const double* by = pb + j * full;
                if (n - j >= 4) for (int q = 0; q < full; q += 4) sweep4(high - top, from + top + q * la, la, by + 4 * q, to, ldc);
                else for (int r = 0; r < n - j; r++) for (int q = 0; q < full; q += 4) sweep1(high - top, from + top + q * la, la, by + 4 * q + r, to + r * ldc);
            }
        }
    }
}

// The same, with the columns of c shared out over the team when it is worth waking it.
inline void subtract(Team* team, int m, int n, int k, const double* a, int64_t lda, const double* b, int64_t ldb,
                     double* c, int64_t ldc, bool lower) {
    if (!team || team->size() == 1 || double(m) * n * k < 1e6) return subtract(m, n, k, a, lda, b, ldb, c, ldc, lower);
    const int parts = std::min(team->size() * 4, std::max(1, n / 16));
    std::vector<int> cut(parts + 1, 0);
    for (int i = 1; i < parts; i++) {  // equal work: under a diagonal the first columns are the longest
        const double share = double(i) / parts, t = double(n) / m;
        const double at = lower ? (1 - std::sqrt(1 - share * t * (2 - t))) / t : share;
        cut[i] = std::max(cut[i - 1], std::min(n, int(at * n) / 4 * 4));
    }
    cut[parts] = n;
    team->run(parts, [&](int i) {
        const int from = cut[i], width = cut[i + 1] - from, top = lower ? from : 0;
        subtract(m - top, width, k, a + top, lda, b + from, ldb, c + top + from * ldc, ldc, lower);
    });
}

// The rows below a finished diagonal block: x (m x k) times the inverse of the transpose of l (k x k).
inline void follow(int m, int k, const double* l, int64_t ldl, double* x, int64_t ldx) {
    if (k > 8) {
        const int left = (k / 2 + 7) / 8 * 8;
        follow(m, left, l, ldl, x, ldx);
        subtract(m, k - left, left, x, ldx, l + left, ldl, x + left * ldx, ldx, false);
        return follow(m, k - left, l + left + left * ldl, ldl, x + left * ldx, ldx);
    }
    for (int j = 0; j < k; j++) {
        double* to = x + j * ldx;
        for (int p = 0; p < j; p++) sweep(m, x + p * ldx, l[j + p * ldl], to);
        const double over = 1 / l[j + j * ldl];
        for (int i = 0; i < m; i++) to[i] *= over;
    }
}

// Cholesky of the first k columns of a (m x k), the diagonal block on top. Returns the first column that has no positive
// pivot, or -1.
inline int eliminate(Team* team, int m, int k, double* a, int64_t lda, const double* smallest) {
    if (team && team->size() > 1 && k <= 64 && m - k > 200) {
        if (const int bad = eliminate(nullptr, k, k, a, lda, smallest); bad >= 0) return bad;
        team->split(m - k, 64, [&](int64_t from, int64_t to) { follow(int(to - from), k, a, lda, a + k + from, lda); });
        return -1;
    }
    if (k > 8) {
        const int left = (k / 2 + 7) / 8 * 8;
        if (const int bad = eliminate(team, m, left, a, lda, smallest); bad >= 0) return bad;
        double* rest = a + left + left * lda;
        subtract(team, m - left, k - left, left, a + left, lda, a + left, lda, rest, lda, true);
        const int bad = eliminate(team, m - left, k - left, rest, lda, smallest + left);
        return bad < 0 ? -1 : bad + left;
    }
    for (int j = 0; j < k; j++) {
        double* to = a + j * lda;
        for (int p = 0; p < j; p++) sweep(m - j, a + j + p * lda, a[j + p * lda], to + j);
        if (!(to[j] > smallest[j])) return j;
        const double root = std::sqrt(to[j]), over = 1 / root;
        to[j] = root;
        for (int i = j + 1; i < m; i++) to[i] *= over;
    }
    return -1;
}

}  // namespace dense

// ---------------------------------------------------------------- the order of elimination

// Approximate minimum degree (Amestoy, Davis and Duff, 1996): always eliminate the unknown with the fewest neighbours.
// The graph after eliminations is kept as "elements": one list of neighbours for each eliminated unknown. Unknowns with
// the same neighbours are treated as one. `adjacent` holds both directions of every connection, without the diagonal.
// The last `kept` unknowns are neighbours like all others, but aren't eliminated here.
struct Elimination {
    std::vector<int> front;              // of each unknown: with which others it is eliminated
    std::vector<int> wide, tall, up;     // of each front: columns, rows (about), and the front that takes over the rest, or -1
};
inline Elimination minimum_degree(int n, const std::vector<int64_t>& start, const std::vector<int>& adjacent, int kept = 0) {
    const int inner = n - kept;
    enum : int { kNone = -1 };
    std::vector<int> list(adjacent.size() + adjacent.size() / 5 + n + 1);
    std::copy(adjacent.begin(), adjacent.end(), list.begin());
    int64_t free = int64_t(adjacent.size());
    std::vector<int64_t> at(start.begin(), start.end() - 1);
    std::vector<int> length(n), elements(n, 0), size(n, 1), degree(n), into(n, kNone);
    std::vector<int> head(n + 1, kNone), next(n, kNone), before(n, kNone), bucket(n, kNone), hash(n, 0);
    std::vector<int64_t> mark(n, 1);
    std::vector<char> is_element(n, 0);
    std::vector<int> pivots;
    pivots.reserve(n);
    int64_t stamp = 2;
    int lowest = 0, eliminated = 0;

    const auto link = [&](int i, int d) {
        next[i] = head[d]; before[i] = kNone;
        if (head[d] != kNone) before[head[d]] = i;
        head[d] = i;
        lowest = std::min(lowest, d);
    };
    const auto unlink = [&](int i) {
        if (i >= inner) return;
        if (next[i] != kNone) before[next[i]] = before[i];
        if (before[i] != kNone) next[before[i]] = next[i];
        else head[degree[i]] = next[i];
    };
    // Unknowns connected to nearly everything (a net that touches every cell) go last: they would slow every step down.
    const int crowded = std::max(16, int(10 * std::sqrt(double(n))));
    std::vector<int> last;
    for (int i = 0; i < n; i++) {
        length[i] = degree[i] = int(start[i + 1] - start[i]);
        if (i >= inner) continue;
        if (degree[i] > crowded) { last.push_back(i); size[i] = 0; eliminated++; }
        else link(i, degree[i]);
    }

    while (eliminated < inner) {
        while (head[lowest] == kNone) lowest++;
        const int me = head[lowest];
        unlink(me);
        int mine = size[me];
        eliminated += mine;
        size[me] = -mine;
        // the neighbours of me: those of its elements and its own
        if (elements[me] > 0) {
            int64_t need = length[me];
            for (int e = 0; e < elements[me]; e++) need += length[list[at[me] + e]];
            if (free + need > int64_t(list.size())) {  // squeeze out what is no longer used
                std::vector<int> alive;
                for (int i = 0; i < n; i++) if (length[i] > 0) alive.push_back(i);
                std::sort(alive.begin(), alive.end(), [&](int a, int b) { return at[a] < at[b]; });
                int64_t to = 0;
                for (int i : alive) {
                    const int64_t from = at[i];
                    at[i] = to;
                    for (int k = 0; k < length[i]; k++) list[to++] = list[from + k];
                }
                free = to;
                if (free + need > int64_t(list.size())) list.resize(size_t(free + need + (free + need) / 4));
            }
        }
        int64_t first, end;
        int around = 0;
        const auto gather = [&](int64_t from, int count) {
            for (int64_t p = from; p < from + count; p++) {
                const int i = list[p];
                if (size[i] <= 0) continue;
                around += size[i];
                size[i] = -size[i];
                list[end++] = i;
                unlink(i);
            }
        };
        if (elements[me] == 0) {
            first = end = at[me];
            gather(at[me], length[me]);
        } else {
            first = end = free;
            const int64_t from = at[me];
            for (int e = 0; e < elements[me]; e++) {
                const int old = list[from + e];
                gather(at[old], length[old]);
                into[old] = me; mark[old] = 0; length[old] = 0;
            }
            gather(from + elements[me], length[me] - elements[me]);
            free = end;
        }
        at[me] = first; length[me] = int(end - first); degree[me] = around;
        is_element[me] = 1;
        pivots.push_back(me);

        // how much of every other element lies outside me
        for (int64_t p = first; p < end; p++) {
            const int i = list[p], weight = -size[i];
            for (int e = 0; e < elements[i]; e++) {
                const int other = list[at[i] + e];
                if (mark[other] >= stamp) mark[other] -= weight;
                else if (mark[other] != 0) mark[other] = degree[other] + stamp - weight;
            }
        }
        // new degrees, and a sum over each list by which equal ones are found
        for (int64_t p = first; p < end; p++) {
            const int i = list[p];
            const int64_t from = at[i];
            int64_t to = from;
            int64_t degrees = 0;
            uint32_t sum = 0;
            for (int e = 0; e < elements[i]; e++) {
                const int other = list[from + e];
                if (mark[other] == 0) continue;
                const int64_t outside = mark[other] - stamp;
                if (outside > 0) { degrees += outside; list[to++] = other; sum += uint32_t(other); }
                else { into[other] = me; mark[other] = 0; length[other] = 0; }
            }
            const int kept = int(to - from);
            const int64_t own = from + elements[i], stop = from + length[i];
            const int64_t variables = to;
            for (int64_t q = own; q < stop; q++) {
                const int j = list[q];
                if (size[j] <= 0) continue;
                degrees += size[j]; list[to++] = j; sum += uint32_t(j);
            }
            if (degrees == 0 && i < inner) {  // nothing left but me: it goes together with me
                into[i] = me;
                around += size[i]; mine -= size[i]; eliminated -= size[i];
                size[i] = 0; length[i] = 0;
                continue;
            }
            degree[i] = int(std::min<int64_t>(degree[i], degrees));
            // me comes first in its list of elements; there is room, because me or one of its elements was in it
            list[to] = list[variables];
            list[variables] = list[from];
            list[from] = me;
            elements[i] = kept + 1;
            length[i] = int(to - from) + 1;
            const int slot = int(sum % uint32_t(n));
            hash[i] = slot;
            next[i] = bucket[slot];
            bucket[slot] = i;
        }
        degree[me] = around;
        stamp += around + int64_t(n) + 1;

        // unknowns with the same lists become one
        for (int64_t p = first; p < end; p++) {
            if (size[list[p]] >= 0) continue;
            const int slot = hash[list[p]];
            int i = bucket[slot];
            bucket[slot] = kNone;
            for (; i != kNone && next[i] != kNone; i = next[i], stamp++) {
                for (int k = 1; k < length[i]; k++) mark[list[at[i] + k]] = is_element[list[at[i] + k]] && mark[list[at[i] + k]] == 0 ? 0 : stamp;
                int previous = i;
                for (int j = next[i]; j != kNone;) {
                    bool same = length[j] == length[i] && elements[j] == elements[i] && (i < inner) == (j < inner);
                    for (int k = 1; same && k < length[i]; k++) same = mark[list[at[j] + k]] == stamp;
                    if (!same) { previous = j; j = next[j]; continue; }
                    into[j] = i;
                    size[i] += size[j];
                    size[j] = 0; length[j] = 0;
                    j = next[previous] = next[j];
                }
            }
        }
        // back into the lists by degree
        int64_t to = first;
        for (int64_t p = first; p < end; p++) {
            const int i = list[p];
            if (size[i] >= 0) continue;
            const int weight = size[i] = -size[i];
            degree[i] = std::max(0, std::min(degree[i] + around - weight, n - eliminated - weight));
            if (i < inner) link(i, degree[i]);
            list[to++] = i;
        }
        size[me] = mine;
        length[me] = int(to - first);
        if (elements[me] > 0) free = to;
        elements[me] = 0;
        if (length[me] == 0) mark[me] = 0;
    }

    // every unknown follows the pivot it went with
    Elimination e;
    const int fronts = int(pivots.size());
    std::vector<int> place(n, kNone), chain;
    for (int k = 0; k < fronts; k++) place[pivots[k]] = k;
    for (int i : last) place[i] = fronts;
    e.front.resize(inner);
    e.wide.assign(fronts + !last.empty(), 0); e.tall = e.wide; e.up.assign(e.wide.size(), kNone);
    for (int i = 0; i < inner; i++) {
        int r = i;
        chain.clear();
        while (place[r] == kNone) { chain.push_back(r); r = into[r]; }
        for (int c : chain) place[c] = place[r];
        e.wide[e.front[i] = place[i]]++;
    }
    for (int k = 0; k < fronts; k++) {
        e.tall[k] = e.wide[k] + degree[pivots[k]] + int(last.size());
        if (into[pivots[k]] != kNone) e.up[k] = place[into[pivots[k]]];
    }
    if (!last.empty()) e.tall[fronts] = e.wide[fronts];
    return e;
}

// ---------------------------------------------------------------- the solver

class Sparse {
public:
    // trust: how much doubt() is accepted. An answer can be off by about 1e-16 times the doubt, a part of 1. Only a caller
    // that corrects its answers itself should ask for more.
    explicit Sparse(int threads = 0, double trust = 1e12)
        : team(threads > 0 ? threads : cores()), trust(trust) {}
    ~Sparse() { drop(); for (auto& [size, at] : spare) std::free(at); std::free(value); }
    Sparse(const Sparse&) = delete;
    Sparse& operator=(const Sparse&) = delete;

    Team& helpers() { return team; }
    int unknowns() const { return n; }
    int fronts() const { return int(first.size()) - 1; }
    int64_t entries() const { return n ? begin.back() : 0; }  // numbers in the factor
    double work() const { return total; }                     // multiplications to make it
    double doubt() const { return unsure; }                   // how much rounding can grow (the condition number), about

    // map: x and y of every unknown, one after the other. Any place gives the right answer; true ones give it sooner.
    void analyse(const Symmetric& a, const std::vector<float>& map = {}) {
        ready = false;
        drop();
        n = 0;  // nothing analysed until it is done
        if (a.n < 0 || a.start.size() != size_t(a.n) + 1 || a.start[0] != 0 || a.row.size() != size_t(a.start[a.n]))
            throw std::invalid_argument("not a triangle by columns");
        for (int j = 0; j < a.n; j++) if (a.start[j + 1] < a.start[j]) throw std::invalid_argument("not a triangle by columns");
        if (!map.empty() && map.size() != 2 * size_t(a.n)) throw std::invalid_argument("not two numbers for each unknown");
        for (float v : map) if (!std::isfinite(v)) throw std::invalid_argument("a place on the map that isn't a number");
        const int size = a.n;
        const Neighbours near = mirror(a);
        halve(size, near, map);
        order_regions(near);
        number_fronts(size);
        n = size;
        places(a);
        share_out();
        regions.clear();
        start_seen = a.start;
        row_seen = a.row;
    }

    void factor(const Symmetric& a) {
        ready = false;
        if (a.n != n || a.start != start_seen || a.row != row_seen) throw std::invalid_argument("the pattern isn't the analysed one");
        if (a.value.size() != a.row.size()) throw std::invalid_argument("not one value for each entry");
        if (room < begin.back()) {
            std::free(value);
            value = static_cast<double*>(std::malloc(size_t(begin.back()) * sizeof(double)));
            room = value ? begin.back() : 0;
            if (!value) throw std::bad_alloc();
        }
        smallest.assign(n, 0.0);
        std::vector<double> scale(n);
        team.split(begin.back(), 1 << 18, [&](int64_t from, int64_t to) { std::memset(value + from, 0, size_t(to - from) * sizeof(double)); });
        team.split(n, 5000, [&](int64_t from, int64_t to) {  // two entries of one place are in the same column, so nobody else adds there
            for (int64_t j = from; j < to; j++) {
                double own = 0;
                for (int64_t p = a.start[j]; p < a.start[j + 1]; p++) {
                    value[where[p]] += a.value[p];
                    if (a.row[p] == j) own += a.value[p];
                }
                scale[j] = std::sqrt(std::abs(own));
                smallest[position[j]] = std::abs(own) * 1e-14;  // less than this left of a diagonal is surely rounding
            }
        });
        failed = -1;
        try {
            team.run(int(branches.size()), [&](int i) {
                for (int f = branches[i].first; f <= branches[i].second && failed < 0; f++) if (owner[f] == i) front(f, nullptr);
            });
            for (int f : top) if (failed < 0) front(f, &team);
        } catch (...) { drop(); throw; }
        if (failed >= 0) {
            drop();
            throw std::runtime_error("no positive pivot at unknown " + std::to_string(order[failed]));
        }
        ready = true;
        try { judge(scale); } catch (...) { ready = false; throw; }
        if (!(unsure <= trust)) {
            ready = false;
            throw std::runtime_error("these equations have no certain answer: something is held by nothing, or nearly so");
        }
    }

    // x holds `columns` right-hand sides of n numbers, one after the other, and gets the answers.
    void solve(double* x, int columns = 1) {
        if (!ready) throw std::logic_error("solve() needs a factor() that went well");
        // Up to four at once walk through the factor as one: that costs little more than one by itself. Each comes out the same, to the last digit, whatever is beside it.
        const int blocks = (columns + 3) / 4;
        const auto block = [&](int i, Team* with) {
            double* from = x + int64_t(4) * i * n;
            switch (std::min(4, columns - 4 * i)) {
                case 1: return answer<1>(from, with);
                case 2: return answer<2>(from, with);
                case 3: return answer<3>(from, with);
                default: return answer<4>(from, with);
            }
        };
        if (blocks >= team.size()) team.run(blocks, [&](int i) { block(i, nullptr); });
        else for (int i = 0; i < blocks; i++) block(i, &team);
    }

private:
    static constexpr int kRegion = 12000;    // unknowns that minimum degree puts in order by itself
    static constexpr double kEven = 0.25;    // the smaller half has at least this part

    int rows(int f) const { return first[f + 1] - first[f] + int(row_begin[f + 1] - row_begin[f]); }

    // ---- solving

    // `kAll` right-hand sides side by side: y[i * kAll + c] is unknown i of number c.
    // What lies at `end` or beyond goes to `far`, where the rows are those of front `last`.
    template <int kAll> void down(int f, double* y, double* part, int end, double* far = nullptr, int last = 0) const {
        const int k = first[f + 1] - first[f], m = rows(f), r = m - k;
        const double* l = value + begin[f];
        double* own = y + int64_t(first[f]) * kAll;
        const int* below = row.data() + row_begin[f];
        std::fill(part, part + size_t(r) * kAll, 0.0);
        for (int j = 0; j < k; j++, l += m) {
            double v[kAll];
            for (int c = 0; c < kAll; c++) v[c] = own[j * kAll + c] /= l[j];
            for (int i = j + 1; i < k; i++) for (int c = 0; c < kAll; c++) own[i * kAll + c] -= l[i] * v[c];
            const double* low = l + k;
            for (int i = 0; i < r; i++) for (int c = 0; c < kAll; c++) part[i * kAll + c] += low[i] * v[c];
        }
        int i = 0;
        for (; i < r && below[i] < end; i++) for (int c = 0; c < kAll; c++) y[int64_t(below[i]) * kAll + c] -= part[i * kAll + c];
        const int *all = row.data() + row_begin[last], *at = all, *stop = row.data() + row_begin[last + 1];
        for (; i < r; i++) { at = std::lower_bound(at, stop, below[i]); for (int c = 0; c < kAll; c++) far[(at - all) * kAll + c] -= part[i * kAll + c]; }
    }
    template <int kAll> void up(int f, double* y, double* part) const {
        const int k = first[f + 1] - first[f], m = rows(f), r = m - k;
        double* own = y + int64_t(first[f]) * kAll;
        const int* below = row.data() + row_begin[f];
        for (int i = 0; i < r; i++) for (int c = 0; c < kAll; c++) part[i * kAll + c] = y[int64_t(below[i]) * kAll + c];
        for (int j = k - 1; j >= 0; j--) {
            const double* l = value + begin[f] + int64_t(j) * m;
            const double* low = l + k;
            double s[kAll];
            for (int c = 0; c < kAll; c++) s[c] = own[j * kAll + c];
            for (int i = j + 1; i < k; i++) for (int c = 0; c < kAll; c++) s[c] -= l[i] * own[i * kAll + c];
            for (int i = 0; i < r; i++) for (int c = 0; c < kAll; c++) s[c] -= low[i] * part[i * kAll + c];
            for (int c = 0; c < kAll; c++) own[j * kAll + c] = s[c] / l[j];
        }
    }
    // With a team, separate branches at once: what a branch hands to the rest is added up afterwards.
    template <int kAll> void answer(double* b, Team* with) {
        std::vector<double> y(size_t(n) * kAll), part(size_t(widest) * kAll);
        const auto in = [&](int i) { for (int c = 0; c < kAll; c++) y[size_t(i) * kAll + c] = b[order[i] + int64_t(c) * n]; };
        const auto out = [&](int i) { for (int c = 0; c < kAll; c++) b[order[i] + int64_t(c) * n] = y[size_t(i) * kAll + c]; };
        if (!with || with->size() == 1 || n < 5000) {
            for (int i = 0; i < n; i++) in(i);
            for (int f = 0; f < fronts(); f++) down<kAll>(f, y.data(), part.data(), n);
            for (int f = fronts() - 1; f >= 0; f--) up<kAll>(f, y.data(), part.data());
            for (int i = 0; i < n; i++) out(i);
            return;
        }
        const int count = int(branches.size());
        std::vector<std::vector<double>> hands(count);
        with->run(count, [&](int i) {
            const auto [lo, hi] = branches[i];
            const int end = first[hi + 1];
            for (int f = lo; f <= hi; f++) if (owner[f] == i) for (int k = first[f]; k < first[f + 1]; k++) in(k);
            hands[i].assign(size_t(row_begin[hi + 1] - row_begin[hi]) * kAll, 0.0);  // rows beyond the branch are all rows of its last front
            std::vector<double> mine(size_t(widest) * kAll);
            for (int f = lo; f <= hi; f++) if (owner[f] == i) down<kAll>(f, y.data(), mine.data(), end, hands[i].data(), hi);
        });
        for (int f : top) for (int k = first[f]; k < first[f + 1]; k++) in(k);
        for (int i = 0; i < count; i++) {
            const int64_t from = row_begin[branches[i].second];
            for (size_t p = 0; p < hands[i].size(); p++) y[size_t(row[from + int64_t(p / kAll)]) * kAll + p % kAll] += hands[i][p];
        }
        for (int f : top) down<kAll>(f, y.data(), part.data(), n);
        for (int t = int(top.size()) - 1; t >= 0; t--) up<kAll>(top[t], y.data(), part.data());
        with->run(count, [&](int i) {
            std::vector<double> mine(size_t(widest) * kAll);
            for (int f = branches[i].second; f >= branches[i].first; f--) if (owner[f] == i) up<kAll>(f, y.data(), mine.data());
        });
        with->split(n, 20000, [&](int64_t from, int64_t to) { for (int64_t i = from; i < to; i++) out(int(i)); });
    }

    // How far rounding can carry the answer. A pivot can't tell: what is left of it may be the rounding of other, larger
    // ones. So: let the factor answer a question that asks for a bit of everything, every unknown counted by its own
    // diagonal, and see how much larger the answer is. A second and third time only where the first looks suspicious.
    void judge(const std::vector<double>& scale) {
        unsure = 1;
        if (!n) return;
        std::vector<double> x(n);
        uint64_t seed = 88172645463325252u;
        double before = 0;
        for (int i = 0; i < n; i++) {
            seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
            x[i] = scale[i] * (0.75 + 0.5 * double(seed >> 11) / 9007199254740992.0);
            before += x[i] * x[i];
        }
        if (!(before <= 1e300)) { unsure = INFINITY; return; }
        for (int round = 0; round < 4; round++) {
            for (int i = 0; i < n; i++) x[i] *= scale[i] / std::sqrt(before);
            solve(x.data());
            // One by one too: a small piece that hangs on nothing disappears in the total of a large sound one. In a network
            // of resistors this is the largest row of the inverse, so nearly the exact number.
            if (!round) for (int i = 0; i < n; i++) if (const double one = std::abs(x[i]) * std::sqrt(before); !(one <= unsure)) unsure = one;
            if (std::isnan(unsure)) { unsure = INFINITY; return; }
            double after = 0;
            for (int i = 0; i < n; i++) { x[i] *= scale[i]; after += x[i] * x[i]; }
            const double grown = std::sqrt(after), last = unsure;
            if (!(grown <= 1e300)) { unsure = INFINITY; return; }
            unsure = std::max(unsure, grown);
            if (unsure < 1e9 || (round && grown < 2 * last)) return;
            before = after;
        }
    }

    // ---- the pattern

    struct Neighbours { std::vector<int64_t> from, to; std::vector<int> list; };  // of unknown i: list[from[i]] up to list[to[i]]

    Neighbours mirror(const Symmetric& a) {
        const int size = a.n, parts = team.size() == 1 ? 1 : std::min(team.size(), 1 + size / 5000);
        const auto cut = [&](int k) { return int(int64_t(size) * k / parts); };
        // how many each column gives to each row, part by part, so that the order doesn't depend on who comes first
        std::vector<std::vector<int>> gives(parts);
        std::atomic<bool> wrong{false};
        team.run(parts, [&](int k) {
            gives[k].assign(size, 0);
            for (int j = cut(k); j < cut(k + 1); j++) for (int64_t p = a.start[j]; p < a.start[j + 1]; p++) {
                const int i = a.row[p];
                if (i < j || i >= size) { wrong = true; return; }
                if (i != j) gives[k][i]++;
            }
        });
        if (wrong) throw std::invalid_argument("only the lower triangle, please");
        Neighbours near;
        near.from.resize(size + 1); near.to.resize(size);
        int64_t sum = 0;
        for (int i = 0; i < size; i++) {
            near.from[i] = sum;
            for (auto& g : gives) { const int count = g[i]; g[i] = int(sum - near.from[i]); sum += count; }
            near.to[i] = sum;            // the column's own entries come after what others give
            sum += a.start[i + 1] - a.start[i];
        }
        near.from[size] = sum;
        near.list.resize(size_t(sum));
        team.run(parts, [&](int k) {
            for (int j = cut(k); j < cut(k + 1); j++) for (int64_t p = a.start[j]; p < a.start[j + 1]; p++)
                if (const int i = a.row[p]; i != j) near.list[near.from[i] + gives[k][i]++] = j;
        });
        team.split(size, 5000, [&](int64_t lo, int64_t hi) {
            for (int64_t j = lo; j < hi; j++) {
                int64_t end = near.to[j];
                for (int64_t p = a.start[j]; p < a.start[j + 1]; p++) if (a.row[p] != j) near.list[end++] = a.row[p];
                int* const b = near.list.data() + near.from[j];
                int* const e = near.list.data() + end;
                if (!std::is_sorted(b, e)) std::sort(b, e);
                near.to[j] = near.from[j] + (std::unique(b, e) - b);  // each neighbour once
            }
        });
        return near;
    }

    // A part of the map. Its unknowns are order[from] up to order[to]: first those of its halves, from `cut` on the line between
    // them. One that isn't halved has only its own.
    struct Region {
        int from = 0, to = 0, cut = 0, a = -1, b = -1;
        float box[4] = {};                     // x and y from, x and y to
        std::vector<int> begins, up;           // its fronts: first columns and parents, counted from its start; -1: none; -2 - k: the line of region k
        std::vector<int64_t> row_begin;
        std::vector<int> row;                  // rows below, as places in the order
        std::vector<std::pair<int, int>> open; // fronts in it (region, front) that hand on to a line further out
        int front = 0;                         // the number of its first front
        int64_t rows = 0;                      // and of its first row
    };

    void halve(int size, const Neighbours& near, const std::vector<float>& map) {
        order.resize(size);
        std::iota(order.begin(), order.end(), 0);
        regions.assign(1, {});
        Region& all = regions[0];
        all.to = all.cut = size;
        levels.assign({0, 1});
        if (map.empty() || size <= kRegion) return;
        for (int k = 0; k < 2; k++) {
            all.box[k] = INFINITY; all.box[k + 2] = -INFINITY;
            for (int i = 0; i < size; i++) { all.box[k] = std::min(all.box[k], map[2 * size_t(i) + k]); all.box[k + 2] = std::max(all.box[k + 2], map[2 * size_t(i) + k]); }
            if (!std::isfinite(all.box[k]) || !std::isfinite(all.box[k + 2])) throw std::invalid_argument("a place that is no number");
        }
        constexpr int kBins = 512;
        // for every line across the box: unknowns before it, and those that touch it from below and from above
        struct Count { int here[2][kBins + 1] = {}, below[2][kBins + 1] = {}, above[2][kBins + 1] = {}; };
        struct Line { int axis = -1, cut = 0, side = 0; };
        const auto bin = [&](const Region& r, int k, int i) {
            return std::clamp(int((map[2 * size_t(i) + k] - r.box[k]) * (kBins / std::max(r.box[k + 2] - r.box[k], 1e-30f))), 0, kBins - 1);
        };
        std::vector<int> in(size, 0);  // in: the region an unknown is in, or -1 on a line
        for (int low = 0, high = 1; low < high; low = high, high = int(regions.size())) {
            struct Job { int region, from, to; };
            std::vector<Job> jobs;
            for (int r = low; r < high; r++) {
                const Region& q = regions[r];
                if (q.to - q.from <= kRegion) continue;
                const int parts = 1 + (q.to - q.from) / 30000;
                for (int k = 0; k < parts; k++) jobs.push_back({r, q.from + int(int64_t(q.to - q.from) * k / parts), q.from + int(int64_t(q.to - q.from) * (k + 1) / parts)});
            }
            if (jobs.empty()) break;
            std::vector<Count> counts(jobs.size());
            team.run(int(jobs.size()), [&](int j) {
                const Job& job = jobs[j];
                const Region& q = regions[job.region];
                Count& c = counts[j];
                for (int p = job.from; p < job.to; p++) {
                    const int i = order[p];
                    float least[2] = {map[2 * size_t(i)], map[2 * size_t(i) + 1]}, most[2] = {least[0], least[1]};
                    int l[2] = {i, i}, m[2] = {i, i};
                    for (int64_t e = near.from[i]; e < near.to[i]; e++) {
                        const int o = near.list[e];
                        if (in[o] != job.region) continue;
                        for (int k = 0; k < 2; k++) {
                            const float v = map[2 * size_t(o) + k];
                            if (v < least[k]) { least[k] = v; l[k] = o; }
                            if (v > most[k]) { most[k] = v; m[k] = o; }
                        }
                    }
                    for (int k = 0; k < 2; k++) {
                        const int at = bin(q, k, i);
                        c.here[k][at]++;
                        c.below[k][at]++; c.below[k][bin(q, k, m[k])]--;
                        c.above[k][bin(q, k, l[k])]++; c.above[k][at]--;
                    }
                }
            });
            std::vector<Line> line(high - low);
            for (size_t j = 0; j < jobs.size();) {
                const int r = jobs[j].region, whole = regions[r].to - regions[r].from;
                Count& c = counts[j];
                for (j++; j < jobs.size() && jobs[j].region == r; j++)
                    for (int k = 0; k < 2; k++) for (int b = 0; b < kBins; b++) { c.here[k][b] += counts[j].here[k][b]; c.below[k][b] += counts[j].below[k][b]; c.above[k][b] += counts[j].above[k][b]; }
                double least = INFINITY;
                for (int k = 0; k < 2; k++) {
                    int left = 0, on[2] = {0, 0};
                    for (int b = 1; b < kBins; b++) {
                        left += c.here[k][b - 1]; on[0] += c.below[k][b - 1]; on[1] += c.above[k][b - 1];
                        for (int side = 0; side < 2; side++) {
                            const int small = std::min(left - (side ? 0 : on[0]), whole - left - (side ? on[1] : 0));
                            if (small < kEven * whole) continue;
                            if (const double cost = on[side] / std::sqrt(double(small) / whole); cost < least) { least = cost; line[r - low] = {k, b, side}; }
                        }
                    }
                }
            }
            // which side each lies on, or on the line: piece by piece, and put together in the same order
            struct Sides { std::vector<int> a, b, on; };
            std::vector<Sides> sides(jobs.size());
            team.run(int(jobs.size()), [&](int j) {
                const Job& job = jobs[j];
                const Line cut = line[job.region - low];
                const Region& q = regions[job.region];
                if (cut.axis < 0) return;
                Sides& mine = sides[j];
                mine.a.reserve(size_t(job.to - job.from)); mine.b.reserve(size_t(job.to - job.from));
                for (int p = job.from; p < job.to; p++) {
                    const int i = order[p];
                    const bool right = bin(q, cut.axis, i) >= cut.cut;
                    bool touches = false;
                    if (right == bool(cut.side))
                        for (int64_t e = near.from[i]; e < near.to[i] && !touches; e++) touches = in[near.list[e]] == job.region && (bin(q, cut.axis, near.list[e]) >= cut.cut) != right;
                    (touches ? mine.on : right ? mine.b : mine.a).push_back(i);
                }
            });
            struct Sizes { int a = 0, b = 0; };
            std::vector<Sizes> sizes(high - low);
            for (size_t j = 0; j < jobs.size(); j++) { sizes[jobs[j].region - low].a += int(sides[j].a.size()); sizes[jobs[j].region - low].b += int(sides[j].b.size()); }
            for (int r = low; r < high; r++) {
                const Line cut = line[r - low];
                if (cut.axis < 0) continue;
                Region a, b;
                const Region& q = regions[r];
                a.from = q.from; a.to = a.cut = b.from = q.from + sizes[r - low].a; b.to = b.cut = b.from + sizes[r - low].b;
                std::copy(q.box, q.box + 4, a.box); std::copy(q.box, q.box + 4, b.box);
                a.box[cut.axis + 2] = b.box[cut.axis] = q.box[cut.axis] + (q.box[cut.axis + 2] - q.box[cut.axis]) * (float(cut.cut) / kBins);
                regions[r].cut = b.to; regions[r].a = int(regions.size()); regions[r].b = regions[r].a + 1;
                regions.push_back(std::move(a)); regions.push_back(std::move(b));
            }
            std::vector<std::array<int, 3>> to(jobs.size());  // where each piece goes: before the line, beyond it, on it
            for (size_t j = 0; j < jobs.size(); j++) {
                const Region& q = regions[jobs[j].region];
                if (q.a < 0) continue;
                if (!j || jobs[j - 1].region != jobs[j].region) to[j] = {q.from, regions[q.b].from, q.cut};
                else to[j] = {to[j - 1][0] + int(sides[j - 1].a.size()), to[j - 1][1] + int(sides[j - 1].b.size()), to[j - 1][2] + int(sides[j - 1].on.size())};
            }
            team.run(int(jobs.size()), [&](int j) {
                const Region& q = regions[jobs[j].region];
                if (q.a < 0) return;
                const auto put = [&](const std::vector<int>& list, int at, int region) { std::copy(list.begin(), list.end(), order.begin() + at); for (int i : list) in[i] = region; };
                put(sides[j].a, to[j][0], q.a); put(sides[j].b, to[j][1], q.b); put(sides[j].on, to[j][2], -1);
            });
            levels.push_back(int(regions.size()));
        }
    }

    void order_regions(const Neighbours& near) {
        const int size = int(order.size());
        position.resize(size);
        team.split(size, 20000, [&](int64_t from, int64_t to) { for (int64_t k = from; k < to; k++) position[order[k]] = int(k); });
        std::vector<int> whole, halved;
        for (int r = 0; r < int(regions.size()); r++) (regions[r].a < 0 ? whole : halved).push_back(r);
        std::sort(whole.begin(), whole.end(), [&](int x, int y) { return regions[x].to - regions[x].from > regions[y].to - regions[y].from; });
        team.run(int(whole.size()), [&](int k) { order_whole(whole[k], near); });
        // the lines between: the smallest regions first
        for (int l = int(levels.size()) - 2; l >= 0; l--)
            team.run(levels[l + 1] - levels[l], [&](int k) { if (regions[levels[l] + k].a >= 0) line_between(levels[l] + k, near); });
    }

    // A region that isn't halved: minimum degree, with the unknowns on the lines round it as neighbours that stay.
    void order_whole(int number, const Neighbours& near) {
        Region& r = regions[number];
        const int m = r.to - r.from;
        std::vector<int> edge;
        std::vector<int64_t> start(m + 1, 0);
        for (int k = 0; k < m; k++) {
            const int i = order[r.from + k];
            for (int64_t p = near.from[i]; p < near.to[i]; p++) if (const int q = position[near.list[p]]; q < r.from || q >= r.to) edge.push_back(q);
            start[k + 1] = start[k] + near.to[i] - near.from[i];
        }
        std::sort(edge.begin(), edge.end());
        edge.erase(std::unique(edge.begin(), edge.end()), edge.end());
        const int all = m + int(edge.size());
        std::vector<int> adjacent(static_cast<size_t>(start[m]));
        std::vector<std::vector<int>> back(edge.size());
        for (int k = 0; k < m; k++) {
            const int i = order[r.from + k];
            int64_t to = start[k];
            for (int64_t p = near.from[i]; p < near.to[i]; p++) {
                int q = position[near.list[p]];
                if (q >= r.from && q < r.to) q -= r.from;
                else { q = int(std::lower_bound(edge.begin(), edge.end(), q) - edge.begin()); back[q].push_back(k); q += m; }
                adjacent[to++] = q;
            }
        }
        for (const auto& b : back) { adjacent.insert(adjacent.end(), b.begin(), b.end()); start.push_back(int64_t(adjacent.size())); }
        const Elimination e = minimum_degree(all, start, adjacent, all - m);
        const std::vector<int> fresh = joined(e, r);
        // the columns in their new order, and the rows of every front
        const int fronts = int(r.begins.size()) - 1;
        std::vector<int> to(r.begins.begin(), r.begins.end() - 1), now(all), old(m), mine(m), of(m), head(fronts, -1), next(fronts, -1), seen(all, -1);
        std::vector<int> turn(m), count(e.wide.size() + 1, 0);  // within a front: the order in which they were found
        for (int i = 0; i < m; i++) count[e.front[i] + 1]++;
        for (size_t f = 0; f < e.wide.size(); f++) count[f + 1] += count[f];
        for (int i = 0; i < m; i++) turn[count[e.front[i]]++] = i;
        for (int i : turn) { const int f = fresh[e.front[i]], at = to[f]++; now[i] = at; mine[at] = i; of[at] = f; }
        for (int i = m; i < all; i++) now[i] = i;
        for (int i = 0; i < m; i++) old[i] = order[r.from + mine[i]];
        for (int i = 0; i < m; i++) { order[r.from + i] = old[i]; position[old[i]] = r.from + i; }
        for (int f = 0; f < fronts; f++) if (r.up[f] >= 0) { next[f] = head[r.up[f]]; head[r.up[f]] = f; }
        r.row_begin.assign(1, 0);
        for (int f = 0; f < fronts; f++) {
            const int end = r.begins[f + 1];
            const size_t from = r.row.size();
            const auto add = [&](int i) { if (i >= end && seen[i] != f) { seen[i] = f; r.row.push_back(i); } };
            for (int j = r.begins[f]; j < end; j++) for (int64_t p = start[mine[j]]; p < start[mine[j] + 1]; p++) add(now[adjacent[p]]);
            for (int c = head[f]; c >= 0; c = next[c]) for (int64_t p = r.row_begin[c]; p < r.row_begin[c + 1]; p++) add(r.row[p]);
            std::sort(r.row.begin() + from, r.row.end());
            r.row_begin.push_back(int64_t(r.row.size()));
            if (r.up[f] >= 0 || from == r.row.size()) continue;
            if (r.row[from] >= m) { r.open.push_back({number, f}); continue; }
            const int up = r.up[f] = of[r.row[from]];
            next[f] = head[up]; head[up] = f;
        }
        for (int& i : r.row) i = i < m ? r.from + i : edge[i - m];
    }

    // The unknowns on the line between two halves: one front. It takes over what is left of both halves, also what only
    // touches lines further out: so the fronts of a region always come right before the front they go to.
    void line_between(int number, const Neighbours& near) {
        Region& r = regions[number];
        if (r.cut == r.to) {  // the halves don't touch
            r.begins = {0}; r.row_begin = {0};
            for (int half : {r.a, r.b}) r.open.insert(r.open.end(), regions[half].open.begin(), regions[half].open.end());
            return;
        }
        r.begins = {0, r.to - r.cut};
        r.up = {-1};
        for (int k = r.cut; k < r.to; k++)
            for (int64_t p = near.from[order[k]]; p < near.to[order[k]]; p++) if (const int q = position[near.list[p]]; q >= r.to) r.row.push_back(q);
        for (int half : {r.a, r.b}) for (const auto& [g, f] : regions[half].open) {
            Region& c = regions[g];
            c.up[f] = -2 - number;
            const auto from = c.row.begin() + c.row_begin[f], to = c.row.begin() + c.row_begin[f + 1];
            r.row.insert(r.row.end(), std::lower_bound(from, to, r.to), to);
        }
        std::sort(r.row.begin(), r.row.end());
        r.row.erase(std::unique(r.row.begin(), r.row.end()), r.row.end());
        r.row_begin = {0, int64_t(r.row.size())};
        r.open = {{number, 0}};
    }

    static std::vector<int> children_first(const std::vector<int>& parent) {
        const int n = int(parent.size());
        std::vector<int> head(n, -1), next(n, -1), post, stack;
        post.reserve(n);
        for (int i = n - 1; i >= 0; i--) if (parent[i] >= 0) { next[i] = head[parent[i]]; head[parent[i]] = i; }
        for (int r = 0; r < n; r++) {
            if (parent[r] >= 0) continue;
            stack.push_back(r);
            while (!stack.empty()) {
                const int i = stack.back(), child = head[i];
                if (child < 0) { stack.pop_back(); post.push_back(i); }
                else { head[i] = next[child]; stack.push_back(child); }
            }
        }
        return post;
    }

    // Small fronts join their parent even if that stores some zeros: a few wasted multiplications cost less than the
    // bookkeeping. Returns the new number of each front; first columns and parents go to the region.
    static std::vector<int> joined(const Elimination& e, Region& r) {
        const int m = int(e.wide.size());
        std::vector<int> goes(m), wide(e.wide), tall(e.tall);
        std::iota(goes.begin(), goes.end(), 0);
        std::vector<double> zeros(m, 0);
        std::vector<int> begin(m + 1, 0), kids(m);
        for (int f = 0; f < m; f++) if (e.up[f] >= 0) begin[e.up[f] + 1]++;
        for (int f = 0; f < m; f++) begin[f + 1] += begin[f];
        std::vector<int> to(begin.begin(), begin.end() - 1);
        for (int f = 0; f < m; f++) if (e.up[f] >= 0) kids[to[e.up[f]]++] = f;
        for (int f = 0; f < m; f++) {  // children come before parents: a front is final, but for its own children, when its parent looks at it
            std::sort(kids.begin() + begin[f], kids.begin() + begin[f + 1], [&](int a, int b) { return wide[a] != wide[b] ? wide[a] > wide[b] : a < b; });
            for (int k = begin[f]; k < begin[f + 1]; k++) {
                const int c = kids[k];
                const double wc = wide[c], wf = wide[f], tf = tall[f];
                const double extra = std::max(0.0, wc * (wc + tf - tall[c]));  // zeros that the child's columns would get
                const double all = zeros[c] + zeros[f] + extra, wider = wc + wf, held = wider * (wc + tf) - wider * wider / 2;
                const bool join = extra == 0 || wider <= 4 || (wider <= 16 && all < 0.5 * held) || (wider <= 48 && all < 0.12 * held) || all < 0.04 * held;
                if (!join) continue;
                goes[c] = f; wide[f] += wide[c]; tall[f] += wide[c]; zeros[f] = all;
            }
        }
        for (int f = m - 1; f >= 0; f--) if (goes[f] != f) goes[f] = goes[goes[f]];
        std::vector<int> kept, index(m, -1);
        for (int f = 0; f < m; f++) if (goes[f] == f) { index[f] = int(kept.size()); kept.push_back(f); }
        std::vector<int> above(kept.size(), -1);
        for (size_t k = 0; k < kept.size(); k++) if (e.up[kept[k]] >= 0) above[k] = index[goes[e.up[kept[k]]]];
        const std::vector<int> post = children_first(above);
        std::vector<int> fresh(kept.size()), number(m);
        for (int k = 0; k < int(post.size()); k++) fresh[post[k]] = k;
        r.begins.assign(kept.size() + 1, 0);
        r.up.assign(kept.size(), -1);
        for (size_t k = 0; k < kept.size(); k++) { r.begins[fresh[k] + 1] = wide[kept[k]]; if (above[k] >= 0) r.up[fresh[k]] = fresh[above[k]]; }
        for (size_t k = 0; k < kept.size(); k++) r.begins[k + 1] += r.begins[k];
        for (int f = 0; f < m; f++) number[f] = fresh[index[goes[f]]];
        return number;
    }

    // The fronts of all regions in one row, children before parents.
    void number_fronts(int size) {
        std::vector<int> by(regions.size());
        std::iota(by.begin(), by.end(), 0);
        const auto begins_at = [&](const Region& r) { return r.a < 0 ? r.from : r.cut; };
        std::sort(by.begin(), by.end(), [&](int x, int y) {  // an empty one has no fronts: where it comes doesn't matter
            const int p = begins_at(regions[x]), q = begins_at(regions[y]);
            return p != q ? p < q : regions[x].to != regions[y].to ? regions[x].to < regions[y].to : x > y;
        });
        int m = 0;
        int64_t below = 0;
        for (int g : by) { Region& r = regions[g]; r.front = m; r.rows = below; m += int(r.up.size()); below += int64_t(r.row.size()); }
        first.assign(m + 1, size);
        parent_front.assign(m, -1);
        row_begin.assign(m + 1, below);
        row.resize(size_t(below));
        front_of.resize(size);
        team.run(int(by.size()), [&](int k) {
            const Region& r = regions[by[k]];
            for (int f = 0; f < int(r.up.size()); f++) {
                const int from = begins_at(r) + r.begins[f], to = begins_at(r) + r.begins[f + 1];
                first[r.front + f] = from;
                row_begin[r.front + f] = r.rows + r.row_begin[f];
                if (r.up[f] >= 0) parent_front[r.front + f] = r.front + r.up[f];
                if (r.up[f] < -1) parent_front[r.front + f] = regions[-2 - r.up[f]].front;  // a line
                std::fill(front_of.begin() + from, front_of.begin() + to, r.front + f);
            }
            std::copy(r.row.begin(), r.row.end(), row.begin() + r.rows);
        });
        begin.assign(m + 1, 0);
        weight.assign(m, 0);
        child_begin.assign(m + 1, 0);
        total = 0; widest = 1;
        for (int f = 0; f < m; f++) {
            if (parent_front[f] >= 0) child_begin[parent_front[f] + 1]++;
            const double k = first[f + 1] - first[f], t = rows(f);
            begin[f + 1] = begin[f] + int64_t(k) * int64_t(t);
            widest = std::max(widest, int(t));
            weight[f] = k * (t * t - t * k + k * k / 3);
            total += weight[f];
        }
        for (int f = 0; f < m; f++) child_begin[f + 1] += child_begin[f];
        child.resize(child_begin[m]);
        std::vector<int> to(child_begin.begin(), child_begin.end() - 1);
        for (int f = 0; f < m; f++) if (parent_front[f] >= 0) child[to[parent_front[f]]++] = f;
        // where the rows of a front are in its parent
        relative.resize(row.size());
        team.split(m, 200, [&](int64_t lo, int64_t hi) {
            for (int64_t f = lo; f < hi; f++) {
                const int up = parent_front[f];
                if (up < 0) continue;
                const int own = first[up], k = first[up + 1] - own;
                const int* high = row.data() + row_begin[up];
                int64_t h = 0;
                for (int64_t p = row_begin[f]; p < row_begin[f + 1]; p++) {
                    if (row[p] < own + k) { relative[p] = row[p] - own; continue; }
                    while (high[h] != row[p]) h++;
                    relative[p] = int(h) + k;
                }
            }
        });
        left_over.assign(m, {});
    }

    void places(const Symmetric& a) {
        where.resize(a.row.size());
        team.split(n, 5000, [&](int64_t from, int64_t to) {
            for (int64_t j = from; j < to; j++)
                for (int64_t p = a.start[j]; p < a.start[j + 1]; p++) {
                    int c = position[j], r = position[a.row[p]];
                    if (r < c) std::swap(r, c);
                    const int f = front_of[c], k = first[f + 1] - first[f];
                    int64_t at = r - first[f];
                    if (at >= k) {
                        const auto b = row.begin() + row_begin[f], e = row.begin() + row_begin[f + 1];
                        at = k + (std::lower_bound(b, e, r) - b);
                    }
                    where[p] = begin[f] + int64_t(c - first[f]) * rows(f) + at;
                }
        });
    }

    // Branches of the tree that don't touch each other, small enough that nobody waits long for the last one.
    void share_out() {
        const int m = fronts();
        std::vector<double> under(weight);
        std::vector<int> lowest(m);
        for (int f = 0; f < m; f++) {
            lowest[f] = f;
            for (int i = child_begin[f]; i < child_begin[f + 1]; i++) lowest[f] = std::min(lowest[f], lowest[child[i]]);
        }
        for (int f = 0; f < m; f++) {
            under[f] += 200.0 * rows(f);
            if (parent_front[f] >= 0) under[parent_front[f]] += under[f];
        }
        branches.clear();
        top.clear();
        double all = 0;
        for (int f = 0; f < m; f++) if (parent_front[f] < 0) all += under[f];
        const double limit = team.size() > 1 ? all / (6 * team.size()) : 2 * all + 1;
        std::vector<std::pair<double, int>> cut;
        for (int f = 0; f < m; f++) {
            if (under[f] > limit) top.push_back(f);
            else if (parent_front[f] < 0 || under[parent_front[f]] > limit) cut.push_back({under[f], f});
        }
        std::sort(cut.rbegin(), cut.rend());
        // Loose pieces can be numbered in between the fronts of another branch, so a branch isn't all there is from first to last.
        owner.assign(m, -1);
        for (const auto& [w, f] : cut) { owner[f] = int(branches.size()); branches.push_back({lowest[f], f}); }
        for (int f = m - 1; f >= 0; f--) if (owner[f] < 0 && parent_front[f] >= 0) owner[f] = owner[parent_front[f]];
    }

    // ---- the numbers

    // Large blocks are used again: fresh memory costs more than the arithmetic in it.
    struct Block { double* at = nullptr; size_t size = 0; };
    Block take(size_t size) {
        if (size >= 8192) {
            std::lock_guard hold(shelf);
            auto it = spare.lower_bound(size);
            if (it != spare.end() && it->first <= 3 * size) { const Block b{it->second, it->first}; spare.erase(it); return b; }
        }
        const Block b{static_cast<double*>(std::malloc(size * sizeof(double))), size};
        if (!b.at) throw std::bad_alloc();
        return b;
    }
    void give(Block& b) {
        if (b.size >= 8192) { std::lock_guard hold(shelf); spare.insert({b.size, b.at}); }
        else std::free(b.at);
        b = {};
    }
    void drop() { for (Block& u : left_over) if (u.at) give(u); }

    void front(int f, Team* with) {
        const int k = first[f + 1] - first[f], m = rows(f), r = m - k;
        double* l = value + begin[f];
        if (r) left_over[f] = take(size_t(r) * r);
        double* u = left_over[f].at;
        // columns from..to of this front: what the children left there
        const auto gather = [&](int from, int to) {
            for (int j = std::max(from, k); j < to; j++) std::memset(u + int64_t(j - k) * (r + 1), 0, size_t(m - j) * sizeof(double));
            for (int c = child_begin[f]; c < child_begin[f + 1]; c++) {
                const int g = child[c], size = int(row_begin[g + 1] - row_begin[g]);
                const int* at = relative.data() + row_begin[g];
                for (int j = int(std::lower_bound(at, at + size, from) - at); j < size && at[j] < to; j++) {
                    const double* s = left_over[g].at + int64_t(j) * size;
                    double* d = at[j] < k ? l + int64_t(at[j]) * m : u + int64_t(at[j] - k) * r - k;
                    for (int i = j; i < size; i++) d[at[i]] += s[i];
                }
            }
        };
        if (with && m > 300) with->run(m / 32, [&](int i) { gather(i * 32, i + 1 == m / 32 ? m : (i + 1) * 32); });
        else gather(0, m);
        for (int c = child_begin[f]; c < child_begin[f + 1]; c++) if (left_over[child[c]].at) give(left_over[child[c]]);
        const int bad = dense::eliminate(with, m, k, l, m, smallest.data() + first[f]);
        if (bad >= 0) { int none = -1; failed.compare_exchange_strong(none, first[f] + bad); return; }
        dense::subtract(with, r, r, k, l + k, m, l + k, m, u, r, true);
    }

    Team team;
    double trust;
    int n = 0, widest = 1;
    double total = 0, unsure = 1;
    bool ready = false;                          // there is a factor to solve with
    std::vector<int64_t> start_seen;             // the pattern that was analysed
    std::vector<int> row_seen;
    std::vector<Region> regions;                 // level by level, while analysing
    std::vector<int> levels;
    std::vector<int> order, position;            // new to old, old to new
    std::vector<int> first, parent_front;        // first column of each front
    std::vector<int> front_of;                   // of each column
    std::vector<int> child_begin, child, row, relative;
    std::vector<int64_t> row_begin, begin, where;
    std::vector<double> smallest, weight;
    double* value = nullptr;                     // the factor, and room for how many numbers
    int64_t room = 0;
    std::vector<Block> left_over;                // what a front hands to its parent
    std::multimap<size_t, double*> spare;
    std::mutex shelf;
    std::vector<std::pair<int, int>> branches;  // first and last front
    std::vector<int> owner;                     // of each front: its branch, or -1 for the top
    std::vector<int> top;
    std::atomic<int> failed{-1};
};
