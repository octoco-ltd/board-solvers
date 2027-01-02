// matrix.hpp: small matrices that are full of numbers.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>
#include <vector>

// The eigenvalues of a small matrix, row by row: to the form of Hessenberg, then QR with shifts until one after the other stands alone
inline std::vector<std::complex<double>> eigenvalues(std::vector<std::complex<double>> a, int n) {
    using C = std::complex<double>;
    const auto A = [&](int i, int j) -> C& { return a[size_t(i * n + j)]; };
    for (int k = 1; k + 1 < n; k++) {
        int top = k;
        for (int i = k; i < n; i++) if (std::abs(A(i, k - 1)) > std::abs(A(top, k - 1))) top = i;
        if (A(top, k - 1) == C(0)) continue;
        if (top != k) { for (int j = 0; j < n; j++) std::swap(A(top, j), A(k, j)); for (int i = 0; i < n; i++) std::swap(A(i, top), A(i, k)); }
        for (int i = k + 1; i < n; i++) if (const C f = A(i, k - 1) / A(k, k - 1); f != C(0)) { for (int j = 0; j < n; j++) A(i, j) -= f * A(k, j); for (int r = 0; r < n; r++) A(r, k) += f * A(r, i); }
    }
    for (int i = 2; i < n; i++) for (int j = 0; j + 1 < i; j++) A(i, j) = 0;
    std::vector<C> out(static_cast<size_t>(n));
    int high = n - 1;
    for (int round = 0; high >= 0;) {
        int low = high;
        while (low > 0 && std::abs(A(low, low - 1)) > 1e-15 * (std::abs(A(low, low)) + std::abs(A(low - 1, low - 1)))) low--;
        if (low == high) { out[size_t(high)] = A(high, high); high--; round = 0; continue; }
        if (++round > 300) { for (int i = 0; i <= high; i++) out[size_t(i)] = A(i, i); return out; }
        const C p = A(high - 1, high - 1), q = A(high - 1, high), r = A(high, high - 1), s = A(high, high), mid = (p + s) / 2., d = std::sqrt((p - s) * (p - s) / 4. + q * r);
        const C shift = round % 11 == 10 ? s + std::abs(r) : std::abs(mid + d - s) < std::abs(mid - d - s) ? mid + d : mid - d;
        for (int i = low; i <= high; i++) A(i, i) -= shift;
        std::vector<std::pair<double, C>> turn;
        for (int k = low; k < high; k++) {
            const double size = std::hypot(std::abs(A(k, k)), std::abs(A(k + 1, k)));
            const C c0 = size > 0 ? A(k, k) / size : C(1), s0 = size > 0 ? A(k + 1, k) / size : C(0);
            for (int j = k; j <= high; j++) { const C u = A(k, j), v = A(k + 1, j); A(k, j) = std::conj(c0) * u + std::conj(s0) * v; A(k + 1, j) = -s0 * u + c0 * v; }
            turn.push_back({0, c0}); turn.push_back({0, s0});
        }
        for (int k = low; k < high; k++) { const C c0 = turn[size_t(2 * (k - low))].second, s0 = turn[size_t(2 * (k - low) + 1)].second; for (int i = low; i <= std::min(k + 1, high); i++) { const C u = A(i, k), v = A(i, k + 1); A(i, k) = u * c0 + v * s0; A(i, k + 1) = -u * std::conj(s0) + v * std::conj(c0); } }
        for (int i = low; i <= high; i++) A(i, i) += shift;
    }
    return out;
}
