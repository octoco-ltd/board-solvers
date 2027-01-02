// order.hpp: many equations at once that aren't symmetric, as those of a circuit: A x = b. The order is worked out once, and after that only the numbers change.
//
//   Lopsided a(n, entries);          where A has numbers: pairs of row and column, each once
//   a.factor(values);                in the order of the entries. Finds its pivots the first time, and keeps them as long as they are good enough
//   a.solve(b);  a.solve_turned(b);  b becomes x; the other one is for the transposed of A
//
// A pivot that was large when the order was made can be tiny later, when a switch goes from a milliohm to a hundred megohms. So each one is compared with its column while it is used again.
#pragma once
#include "../parts/sparse.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <vector>

struct Entry { int row, column; };
template <class T> class Lopsided {
public:
    int ordered = 0;  // how often it looked for pivots

    Lopsided() = default;
    Lopsided(int size, const std::vector<Entry>& e) : n(size), place(e.size()) {
        start.assign(size_t(n) + 1, 0);
        for (const Entry& q : e) start[size_t(q.column) + 1]++;
        std::partial_sum(start.begin(), start.end(), start.begin());
        std::vector<int> at(start.begin(), start.end() - 1);
        row.resize(e.size());
        for (size_t k = 0; k < e.size(); k++) { place[k] = at[size_t(e[k].column)]++; row[size_t(place[k])] = e[k].row; }
        in_order();
        a.resize(e.size()); x.assign(size_t(n), T(0)); mark.assign(size_t(n), -1);
    }
    // Returns false when it is singular; `stuck` is then the unknown that nothing holds
    int stuck = -1;
    bool factor(const std::vector<T>& values) {
        for (size_t k = 0; k < place.size(); k++) a[size_t(place[k])] = values[k];
        return (ready && again()) || afresh();
    }
    void solve(std::vector<T>& b) const {
        std::vector<T>& y = work(b.size());
        for (int i = 0; i < n; i++) y[size_t(pivot_of[size_t(i)])] = b[size_t(i)];
        for (int k = 0; k < n; k++) if (const T v = y[size_t(k)]; v != T(0)) for (int p = lower[size_t(k)]; p < lower[size_t(k) + 1]; p++) y[size_t(lrow[size_t(p)])] -= lval[size_t(p)] * v;
        for (int k = n; k-- > 0;) {
            const T v = y[size_t(k)] = y[size_t(k)] / diagonal[size_t(k)];
            if (v != T(0)) for (int p = upper[size_t(k)]; p < upper[size_t(k) + 1]; p++) y[size_t(urow[size_t(p)])] -= uval[size_t(p)] * v;
        }
        for (int k = 0; k < n; k++) b[size_t(column[size_t(k)])] = y[size_t(k)];
    }
    void solve_turned(std::vector<T>& b) const {
        std::vector<T>& y = work(b.size());
        for (int k = 0; k < n; k++) {
            T v = b[size_t(column[size_t(k)])];
            for (int p = upper[size_t(k)]; p < upper[size_t(k) + 1]; p++) v -= uval[size_t(p)] * y[size_t(urow[size_t(p)])];
            y[size_t(k)] = v / diagonal[size_t(k)];
        }
        for (int k = n; k-- > 0;) { T v = y[size_t(k)]; for (int p = lower[size_t(k)]; p < lower[size_t(k) + 1]; p++) v -= lval[size_t(p)] * y[size_t(lrow[size_t(p)])]; y[size_t(k)] = v; }
        for (int i = 0; i < n; i++) b[size_t(i)] = y[size_t(pivot_of[size_t(i)])];
    }
    // The determinant: the logarithm of its size, and which way it points. Both orders count: each pair that changed places turns it round
    struct Turn { double size; std::complex<double> way; };
    Turn determinant() const {
        Turn t{0, 1};
        for (int k = 0; k < n; k++) { const std::complex<double> d = diagonal[size_t(k)]; t.size += std::log(std::abs(d)); t.way *= d / std::abs(d); }
        const auto odd = [&](const std::vector<int>& to) { std::vector<char> seen(size_t(n), 0); bool turned = false; for (int i = 0; i < n; i++) for (int j = i, many = 0; !seen[size_t(j)]; j = to[size_t(j)], many++) { seen[size_t(j)] = 1; if (many) turned = !turned; } return turned; };
        if (odd(pivot_of) != odd(column)) t.way = -t.way;
        return t;
    }
    size_t filled() const { return lrow.size() + urow.size() + size_t(n); }
private:
    int n = 0;
    std::vector<int> start, row, place;           // A by columns, and where each entry went
    std::vector<T> a;
    std::vector<int> column;                      // which column comes k-th
    std::vector<int> row_of;                      // of each column: the row that it would like as its pivot
    std::vector<int> pivot_of;                    // of each row: which pivot it is
    std::vector<int> lower, lrow, upper, urow;    // L without its ones and U without its diagonal, by columns. Rows are numbers of pivots, rising in U
    std::vector<T> lval, uval, diagonal;
    bool ready = false;
    std::vector<T> x;
    std::vector<int> mark;
    static std::vector<T>& work(size_t size) { thread_local std::vector<T> y; y.assign(size, T(0)); return y; }

    // A row for each column, one where it has a number: a voltage source says nothing of its own amps, so its row goes with the volts of its node, and its amps with the node's row (a path that frees a row: Kuhn 1955)
    void rows_for_columns() {
        row_of.assign(size_t(n), -1);
        std::vector<int> column_of(size_t(n), -1);
        for (int j = 0; j < n; j++) for (int p = start[size_t(j)]; p < start[size_t(j) + 1]; p++) if (row[size_t(p)] == j) { row_of[size_t(j)] = j; column_of[size_t(j)] = j; }
        std::vector<int> seen(size_t(n), -1), from(static_cast<size_t>(n)), go;
        for (int j = 0; j < n; j++) if (row_of[size_t(j)] < 0) {
            go.assign(1, j);
            int end = -1;
            for (size_t k = 0; k < go.size() && end < 0; k++) for (int p = start[size_t(go[k])]; p < start[size_t(go[k]) + 1] && end < 0; p++) if (const int i = row[size_t(p)]; seen[size_t(i)] != j) { seen[size_t(i)] = j; from[size_t(i)] = go[k]; if (column_of[size_t(i)] < 0) end = i; else go.push_back(column_of[size_t(i)]); }
            while (end >= 0) { const int c = from[size_t(end)], was = row_of[size_t(c)]; row_of[size_t(c)] = end; column_of[size_t(end)] = c; end = c == j ? -1 : was; }
        }
        // (one that gets none: the equations are singular, and the numbers will say so)
    }
    // Which column first: always the unknown that has the fewest neighbours left, as if A were symmetric. Its neighbours then hang together
    void in_order() {
        rows_for_columns();
        std::vector<int> with(size_t(n), -1);  // of each row: its column
        for (int j = 0; j < n; j++) if (row_of[size_t(j)] >= 0) with[size_t(row_of[size_t(j)])] = j;
        std::vector<std::vector<int>> near(static_cast<size_t>(n));
        for (int j = 0; j < n; j++) for (int p = start[size_t(j)]; p < start[size_t(j) + 1]; p++) if (const int i = with[size_t(row[size_t(p)])]; i >= 0 && i != j) { near[size_t(i)].push_back(j); near[size_t(j)].push_back(i); }
        for (auto& v : near) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); }
        std::vector<int64_t> at{0};
        std::vector<int> all;
        for (const auto& v : near) { all.insert(all.end(), v.begin(), v.end()); at.push_back(int64_t(all.size())); }
        const Elimination e = minimum_degree(n, at, all);
        column.resize(size_t(n)); std::iota(column.begin(), column.end(), 0);
        std::stable_sort(column.begin(), column.end(), [&](int a_, int b) { return e.front[size_t(a_)] < e.front[size_t(b)]; });
    }
    bool afresh() {
        ordered++; ready = false;
        pivot_of.assign(size_t(n), -1);
        lower.assign(1, 0); upper.assign(1, 0); lrow.clear(); urow.clear(); lval.clear(); uval.clear(); diagonal.assign(size_t(n), T(0));
        std::fill(x.begin(), x.end(), T(0)); std::fill(mark.begin(), mark.end(), -1);
        std::vector<int> found, stack, from(static_cast<size_t>(n));
        for (int k = 0; k < n; k++) {
            const int j = column[size_t(k)];
            // Which rows this column gets: those of A, and from each that is a pivot already those of its column in L. In such an order that what is needed comes first
            found.clear();
            for (int p = start[size_t(j)]; p < start[size_t(j) + 1]; p++) {
                if (mark[size_t(row[size_t(p)])] == k) continue;
                stack.assign(1, row[size_t(p)]); mark[size_t(row[size_t(p)])] = k; from[size_t(row[size_t(p)])] = 0;
                while (!stack.empty()) {
                    const int i = stack.back(), q = pivot_of[size_t(i)];
                    bool deeper = false;
                    if (q >= 0) for (int& s = from[size_t(i)]; lower[size_t(q)] + s < lower[size_t(q) + 1];) { const int next = lrow[size_t(lower[size_t(q)] + s++)]; if (mark[size_t(next)] != k) { mark[size_t(next)] = k; from[size_t(next)] = 0; stack.push_back(next); deeper = true; break; } }
                    if (!deeper) { found.push_back(i); stack.pop_back(); }
                }
            }
            for (int p = start[size_t(j)]; p < start[size_t(j) + 1]; p++) x[size_t(row[size_t(p)])] = a[size_t(p)];
            for (size_t f = found.size(); f-- > 0;) { const int q = pivot_of[size_t(found[f])]; if (q < 0) continue; const T v = x[size_t(found[f])]; if (v != T(0)) for (int p = lower[size_t(q)]; p < lower[size_t(q) + 1]; p++) x[size_t(lrow[size_t(p)])] -= lval[size_t(p)] * v; }
            double most = 0;
            int best = -1;
            for (int i : found) if (pivot_of[size_t(i)] < 0 && std::abs(x[size_t(i)]) > most) { most = std::abs(x[size_t(i)]); best = i; }
            if (best < 0 || !(most > 1e-300) || !std::isfinite(most)) { stuck = j; for (int i : found) x[size_t(i)] = T(0); return false; }
            if (const int r = row_of[size_t(j)]; r >= 0 && mark[size_t(r)] == k && pivot_of[size_t(r)] < 0 && std::abs(x[size_t(r)]) >= 1e-3 * most) best = r;  // the order was made for this one
            const T d = x[size_t(best)];
            pivot_of[size_t(best)] = k; diagonal[size_t(k)] = d;
            for (int i : found) { if (const int q = pivot_of[size_t(i)]; q >= 0) { if (q != k) { urow.push_back(q); uval.push_back(x[size_t(i)]); } } else { lrow.push_back(i); lval.push_back(x[size_t(i)] / d); } x[size_t(i)] = T(0); }
            lower.push_back(int(lrow.size())); upper.push_back(int(urow.size()));
        }
        for (int& i : lrow) i = pivot_of[size_t(i)];
        std::vector<int> by;  // U's rows rising: then it can be worked out again from top to bottom
        for (int k = 0; k < n; k++) {
            const int s = upper[size_t(k)], e = upper[size_t(k) + 1];
            by.resize(size_t(e - s)); std::iota(by.begin(), by.end(), s);
            std::sort(by.begin(), by.end(), [&](int p, int q) { return urow[size_t(p)] < urow[size_t(q)]; });
            std::vector<int> r; std::vector<T> v;
            for (int p : by) { r.push_back(urow[size_t(p)]); v.push_back(uval[size_t(p)]); }
            std::copy(r.begin(), r.end(), urow.begin() + s); std::copy(v.begin(), v.end(), uval.begin() + s);
        }
        return ready = true;
    }
    bool again() {
        T* const w = x.data();
        for (int k = 0; k < n; k++) {
            const int j = column[size_t(k)];
            for (int p = start[size_t(j)]; p < start[size_t(j) + 1]; p++) w[pivot_of[size_t(row[size_t(p)])]] = a[size_t(p)];
            for (int p = upper[size_t(k)]; p < upper[size_t(k) + 1]; p++) {
                const int q = urow[size_t(p)];
                const T v = w[q];
                w[q] = T(0); uval[size_t(p)] = v;
                if (v != T(0)) for (int s = lower[size_t(q)]; s < lower[size_t(q) + 1]; s++) w[lrow[size_t(s)]] -= lval[size_t(s)] * v;
            }
            const T d = w[k];
            w[k] = T(0);
            double most = std::abs(d);
            for (int p = lower[size_t(k)]; p < lower[size_t(k) + 1]; p++) most = std::max(most, double(std::abs(w[lrow[size_t(p)]])));
            const bool good = std::abs(d) >= 1e-3 * most && most > 1e-300 && std::isfinite(most);
            for (int p = lower[size_t(k)]; p < lower[size_t(k) + 1]; p++) { T& v = w[lrow[size_t(p)]]; if (good) lval[size_t(p)] = v / d; v = T(0); }
            if (!good) { std::fill(x.begin(), x.end(), T(0)); return false; }
            diagonal[size_t(k)] = d;
        }
        return true;
    }
};
