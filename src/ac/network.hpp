// network.hpp: the copper between the pins as a small network of resistors and coils that does the same at every frequency, for a circuit solver.
//
// Each piece of copper is a star: 1 A goes in at one pin and comes out at the first one, for each pin in turn. ohm[f] holds the volts that each such current makes in each star, its own and all others:
// ohms, and henries as the imaginary part.
//
// Between frequencies, and in a circuit: Z(s) = R + s L + sum over k of A_k s / (s + w_k), with all of R, L and A_k matrices that can't give off power (positive semidefinite). That is what copper can do and
// nothing else: at rest R; the faster, the more the current crowds together, so more ohms and fewer henries. Such a sum is resistors and coils with ideal transformers, so any circuit solver can take it in and it
// can never start to ring by itself. The rates w_k are fixed beforehand, close enough together for any copper; the matrices come from least squares.
#pragma once
#include "ask.hpp"

// Symmetric matrices, row by row: the values that belong to directions of their own (by Jacobi's turns). Of a: on its diagonal; v: the directions, one in each row
inline void directions(std::vector<double>& a, std::vector<double>& v, int n) {
    v.assign(size_t(n) * n, 0);
    for (int i = 0; i < n; i++) v[size_t(i) * n + i] = 1;
    double all = 0;
    for (double x : a) all += x * x;
    for (int round = 0; round < 60; round++) {
        double off = 0;
        for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) off += a[size_t(i) * n + j] * a[size_t(i) * n + j];
        if (off <= 1e-26 * all) return;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) {
            const double x = a[size_t(p) * n + q];
            if (x == 0) continue;
            const double t = (a[size_t(q) * n + q] - a[size_t(p) * n + p]) / (2 * x), tan = (t < 0 ? -1 : 1) / (std::abs(t) + std::sqrt(1 + t * t)), c = 1 / std::sqrt(1 + tan * tan), s = tan * c;
            for (int k = 0; k < n; k++) { double &u = a[size_t(k) * n + p], &w = a[size_t(k) * n + q]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
            for (int k = 0; k < n; k++) { double &u = a[size_t(p) * n + k], &w = a[size_t(q) * n + k]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
            for (int k = 0; k < n; k++) { double &u = v[size_t(p) * n + k], &w = v[size_t(q) * n + k]; const double y = u; u = c * y - s * w; w = s * y + c * w; }
        }
    }
}

class Network {
public:
    using C = std::complex<double>;
    std::vector<std::string> pins;             // of all nets, in their order; those outside of the board too
    std::vector<int> piece, star;              // of each pin: its piece of copper, and its current in the matrix (-1: the middle of a star, where that comes out)
    std::vector<double> hertz;
    std::vector<std::vector<C>> ohm;           // for each frequency: volts in star i for 1 A in star j
    int stars = 0, pieces = 0;

    // On the cells that the question itself needed. `certain`: how small a part of the volts may be left over
    Network(const Board& b, const Posed& q, const Sure& s, Team& team, double certain = 3e-3) : pins(q.pins), hertz(q.asked.hertz) {
        Asked open = q.asked;
        for (Driven& d : open.nets) d.amps.assign(1, std::vector<double>(d.pins.size(), 0.0));
        Alternating solver(b, open.nets, s.base, [&](int net, int layer, Vec at) { return (*s.sizes)(net, layer, at); }, team, Sure::kMost, {}, open.material, open.above, open.below);
        std::map<int, int> number, middle;
        for (size_t p = 0; p < pins.size(); p++) {
            const auto [at, is_new] = number.try_emplace(solver.piece[p], pieces);
            if (is_new) { pieces++; middle[at->second] = int(p); }
            piece.push_back(at->second);
            star.push_back(is_new ? -1 : stars++);
        }
        if (!stars) { ohm.assign(hertz.size(), {}); return; }
        std::vector<std::vector<double>> amps;
        for (size_t p = 0; p < pins.size(); p++) if (star[p] >= 0) { amps.emplace_back(pins.size(), 0.0); amps.back()[p] = 1; amps.back()[size_t(middle[piece[p]])] = -1; }
        solver.drive(amps);
        for (double f : hertz) {
            ohm.push_back(solver.at(f, certain).ohm);
            std::vector<C>& z = ohm.back();  // what i does to j and j to i is the same
            for (int i = 0; i < stars; i++) for (int j = 0; j < i; j++) { C &u = z[size_t(i) * stars + j], &v = z[size_t(j) * stars + i]; u = v = (u + v) / 2.; }
        }
    }

    // R, L and all A of the sum above, each stars x stars
    std::vector<double> rates;                 // 1/s: of the third term and further on
    std::vector<std::vector<double>> terms;    // R, L, A_1, A_2 ...
    double off = 0;                            // the furthest that the sum is from ohm at any of the frequencies, as a part of the largest there

    C sum(double hertz, int i, int j) const {
        const C s(0, 2 * 3.14159265358979323846 * hertz);
        C z = 0;
        for (size_t k = 0; k < terms.size(); k++) z += term(k, s) * terms[k][size_t(i) * stars + j];
        return z;
    }
    void fit() {
        const double two_pi = 2 * 3.14159265358979323846, low = two_pi * hertz.front() / 3, high = two_pi * hertz.back() * 3;
        const int many = std::max(2, 1 + int(std::ceil(2.5 * std::log10(high / low))));
        rates.clear();
        for (int k = 0; k < many; k++) rates.push_back(low * std::pow(high / low, double(k) / (many - 1)));
        const size_t n = size_t(stars), kinds = 2 + rates.size();
        terms.assign(kinds, std::vector<double>(n * n, 0));
        if (!stars) return;
        // Every star counts alike, and every frequency: volts are measured against those of the star itself
        std::vector<double> scale(n), weigh;
        const size_t mid = hertz.size() / 2;
        for (size_t i = 0; i < n; i++) scale[i] = 1 / std::sqrt(std::abs(ohm[mid][i * n + i]));
        for (const auto& z : ohm) { double most = 0; for (size_t i = 0; i < n; i++) most = std::max(most, std::abs(z[i * n + i]) * scale[i] * scale[i]); weigh.push_back(1 / most); }
        // Each kind of term in its own unit, so that all numbers are near 1
        std::vector<double> unit(kinds, 1);
        for (size_t k = 0; k < kinds; k++) { double all = 0; for (size_t f = 0; f < hertz.size(); f++) all += std::norm(term(k, C(0, two_pi * hertz[f])) * weigh[f]); unit[k] = 1 / std::sqrt(all); }
        std::vector<double> gram(kinds * kinds);
        std::vector<std::vector<double>> right(kinds, std::vector<double>(n * n, 0));
        for (size_t f = 0; f < hertz.size(); f++) {
            std::vector<C> of;
            for (size_t k = 0; k < kinds; k++) of.push_back(term(k, C(0, two_pi * hertz[f])) * weigh[f] * unit[k]);
            for (size_t k = 0; k < kinds; k++) {
                for (size_t l = 0; l < kinds; l++) gram[k * kinds + l] += (std::conj(of[k]) * of[l]).real();
                for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) right[k][i * n + j] += (std::conj(of[k]) * ohm[f][i * n + j] * (weigh[f] * scale[i] * scale[j])).real();
            }
        }
        // Least squares, and no term may give off power: by turns the best without that rule and the nearest that keeps it (ADMM)
        constexpr double pull = 0.02;
        std::vector<double> solve(kinds * 2 * kinds);  // (gram + pull)^-1
        for (size_t k = 0; k < kinds; k++) { for (size_t l = 0; l < kinds; l++) solve[k * 2 * kinds + l] = gram[k * kinds + l] + (k == l ? pull : 0); solve[k * 2 * kinds + kinds + k] = 1; }
        for (size_t p = 0; p < kinds; p++) {
            const double one = 1 / solve[p * 2 * kinds + p];
            for (size_t j = 0; j < 2 * kinds; j++) solve[p * 2 * kinds + j] *= one;
            for (size_t i = 0; i < kinds; i++) if (i != p) { const double q = solve[i * 2 * kinds + p]; for (size_t j = 0; j < 2 * kinds; j++) solve[i * 2 * kinds + j] -= q * solve[p * 2 * kinds + j]; }
        }
        std::vector<std::vector<double>> best(kinds, std::vector<double>(n * n, 0)), kept = best, push = best;
        for (int round = 0; round < 400; round++) {
            for (size_t e = 0; e < n * n; e++) for (size_t k = 0; k < kinds; k++) {
                double v = 0;
                for (size_t l = 0; l < kinds; l++) v += solve[k * 2 * kinds + kinds + l] * (right[l][e] + pull * (kept[l][e] - push[l][e]));
                best[k][e] = v;
            }
            double moved = 0, size = 0;
            for (size_t k = 0; k < kinds; k++) {
                std::vector<double> a(n * n), v, was = kept[k];
                for (size_t e = 0; e < n * n; e++) a[e] = best[k][e] + push[k][e];
                std::vector<double> d = a;
                directions(d, v, stars);
                std::fill(kept[k].begin(), kept[k].end(), 0.0);
                for (size_t m = 0; m < n; m++) if (const double x = d[m * n + m]; x > 0) for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) kept[k][i * n + j] += x * v[m * n + i] * v[m * n + j];
                for (size_t e = 0; e < n * n; e++) { push[k][e] = a[e] - kept[k][e]; moved = std::max(moved, std::abs(kept[k][e] - was[e])); size = std::max(size, std::abs(kept[k][e])); }
            }
            if (moved < 1e-7 * size) break;
        }
        for (size_t k = 0; k < kinds; k++) for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) terms[k][i * n + j] = kept[k][i * n + j] * unit[k] / (scale[i] * scale[j]);
        off = 0;
        for (size_t f = 0; f < hertz.size(); f++) for (int i = 0; i < stars; i++) for (int j = 0; j < stars; j++) off = std::max(off, std::abs(sum(hertz[f], i, j) - ohm[f][size_t(i) * n + size_t(j)]) * scale[size_t(i)] * scale[size_t(j)] * weigh[f]);
    }

private:
    C term(size_t k, C s) const { return k == 0 ? C(1) : k == 1 ? s : s / (s + rates[k - 2]); }
};
