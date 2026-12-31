// network.hpp: the copper between the pins as a small network, and what follows from it when a part changes.
//
// Each piece of copper is a star: 1 A goes in at one pin and comes out at the first one, for each pin in turn. ohm[f] holds the volts that each such current makes in each star, its own and all others:
// ohms, and henries as the imaginary part. With that, every question about the parts between the pins is a few dozen equations: leave one out, put a second one beside it, or take another value.
#pragma once
#include "ask.hpp"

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

    struct Closed { std::vector<C> volts, through; };  // at each pin, and through each part
    // With parts between the pins, each so many ohms at this frequency, and with these currents out of the copper at `from` and back into it at `to`. Infinite ohms: the part isn't there
    Closed with(size_t f, const std::vector<Posed::Way>& parts, const std::vector<C>& ohms, const std::vector<Posed::Way>& drives, const std::vector<double>& amps) const {
        std::vector<size_t> there;
        for (size_t k = 0; k < parts.size(); k++) if (std::isfinite(ohms[k].real()) && std::isfinite(ohms[k].imag())) there.push_back(k);
        // unknown: the current through each part, then the volts in the middle of each star
        const size_t n = there.size() + size_t(pieces), row = n + 1;
        std::vector<C> m(n * row), given(static_cast<size_t>(stars));
        const auto matrix = [&](int i, int j) { return i < 0 || j < 0 ? C(0) : ohm[f][size_t(i) * stars + j]; };
        std::vector<C> into(static_cast<size_t>(pieces));
        for (size_t d = 0; d < drives.size(); d++) for (const auto& [pin, sign] : {std::pair(drives[d].from, -1.), std::pair(drives[d].to, 1.)}) { if (star[pin] >= 0) given[star[pin]] += sign * amps[d]; into[piece[pin]] += sign * amps[d]; }
        const auto of_given = [&](int pin) { C v = 0; for (int j = 0; j < stars; j++) v += matrix(star[pin], j) * given[j]; return v; };
        for (size_t a = 0; a < there.size(); a++) {  // volts from its first pin to its second: ohms times amps
            const Posed::Way& p = parts[there[a]];
            m[a * row + a] -= ohms[there[a]];
            for (const auto& [pin, sign] : {std::pair(p.from, 1.), std::pair(p.to, -1.)}) {
                m[a * row + there.size() + piece[pin]] += sign;
                m[a * row + n] -= sign * of_given(pin);
                for (size_t c = 0; c < there.size(); c++) { const Posed::Way& o = parts[there[c]]; m[a * row + c] += sign * (matrix(star[pin], star[o.to]) - matrix(star[pin], star[o.from])); }
            }
        }
        std::vector<int> joined(static_cast<size_t>(pieces));
        std::iota(joined.begin(), joined.end(), 0);
        const auto root = [&](int i) { while (joined[i] != i) i = joined[i] = joined[joined[i]]; return i; };
        for (size_t k : there) joined[root(piece[parts[k].from])] = root(piece[parts[k].to]);
        for (int g = 0; g < pieces; g++) {  // what goes into a piece comes out of it. One of all that hang together is 0 V
            C* r = &m[(there.size() + g) * row];
            if (root(g) == g) { r[there.size() + g] = 1; continue; }
            for (size_t c = 0; c < there.size(); c++) { const Posed::Way& o = parts[there[c]]; if (piece[o.to] == g) r[c] += 1; if (piece[o.from] == g) r[c] -= 1; }
            r[n] = -into[g];
        }
        for (int g = 0; g < pieces; g++) { C all = 0; double size = 0; for (int h = 0; h < pieces; h++) if (root(h) == root(g)) { all += into[h]; size += std::abs(into[h]); } if (std::abs(all) > 1e-9 * size) throw std::runtime_error("without that part the current can't come back"); }
        solve(m, n);
        Closed c{std::vector<C>(pins.size()), std::vector<C>(parts.size())};
        std::vector<C> all = given;
        for (size_t a = 0; a < there.size(); a++) { const C i = m[a * row + n]; c.through[there[a]] = i; const Posed::Way& p = parts[there[a]]; if (star[p.to] >= 0) all[star[p.to]] += i; if (star[p.from] >= 0) all[star[p.from]] -= i; }
        for (size_t p = 0; p < pins.size(); p++) { C v = m[(there.size() + piece[p]) * row + n]; for (int j = 0; j < stars; j++) v += matrix(star[p], j) * all[j]; c.volts[p] = v; }
        return c;
    }

private:
    static void solve(std::vector<C>& m, size_t n) {  // n rows of n + 1; the answer ends up in the last column
        const size_t row = n + 1;
        for (size_t p = 0; p < n; p++) {
            size_t best = p;
            for (size_t i = p + 1; i < n; i++) if (std::abs(m[i * row + p]) > std::abs(m[best * row + p])) best = i;
            if (!(std::abs(m[best * row + p]) > 0)) throw std::runtime_error("the parts leave their currents open: two of 0 ohms side by side, or a piece that nothing holds");
            if (best != p) std::swap_ranges(m.begin() + std::ptrdiff_t(p * row), m.begin() + std::ptrdiff_t((p + 1) * row), m.begin() + std::ptrdiff_t(best * row));
            for (size_t i = 0; i < n; i++) if (i != p) if (const C q = m[i * row + p] / m[p * row + p]; q != C(0)) for (size_t j = p; j < row; j++) m[i * row + j] -= q * m[p * row + j];
        }
        for (size_t p = 0; p < n; p++) m[p * row + n] /= m[p * row + p];
    }
};
