// supply.hpp: the ohms that a chip sees at its supply pins, at every frequency between the lowest and the highest of the question: where are the peaks, and what makes them?
//
// The copper is worked out once, as a network between the pins (network.hpp). With the parts on it that is a small circuit, solved here at thousands of frequencies.
#pragma once
#include "network.hpp"

class Supply {
public:
    using C = std::complex<double>;
    struct Peak { double hertz, size, from, to; int coil, farads; };  // where it is highest; between which frequencies it is above 0.7 of that; whose coil and whose farads swing there: a part of the question, -1: the copper
    double unsure = 0;           // how far off the ohms can be, as a part of them

    Supply(const Board& b, const Posed& q, Team& team, double certain, double base) : posed(q), copper(b, q, team, certain, base) {
        unsure = copper.unsure + copper.off + 0.01;
        // what flows into a pin, and which volts it has: against its piece of copper, or a point outside
        size_t outside = 0;
        for (size_t p = 0; p < q.pins.size(); p++) rest.push_back(copper.here[p] < 0 ? copper.pieces + int(outside++) : copper.piece[size_t(copper.here[p])]);
        points = size_t(copper.pieces) + outside;
    }
    double low() const { return copper.hertz.front(); }
    double high() const { return copper.hertz.back(); }

    // Ohms at drive `d` for its current alone, and the amps in each part
    C ohms(double hertz, size_t d, std::vector<C>* amps = nullptr) const {
        // Unknown: the amps in each part, then the volts of each piece of copper and each point outside. For each part: its volts are those of its two pins. For each piece: what flows into it comes out
        const size_t parts = posed.parts.size(), n = parts + points, wide = n + 1;
        const std::vector<C> z = posed.asked.ohms(hertz);
        std::vector<C> m(n * wide);
        const size_t stars = size_t(copper.stars);
        std::vector<C> each(stars * stars);
        for (size_t i = 0; i < stars; i++) for (size_t j = 0; j < stars; j++) each[i * stars + j] = copper.sum(hertz, int(i), int(j));
        const auto star = [&](int pin) { return copper.here[size_t(pin)] < 0 ? -1 : copper.star[size_t(copper.here[size_t(pin)])]; };
        const auto across = [&](int a, int b) { return star(a) < 0 || star(b) < 0 ? C(0) : each[size_t(star(a)) * stars + size_t(star(b))]; };  // volts at pin a for 1 A into pin b
        const Posed::Way& drive = posed.drives[d];
        const auto volts = [&](int a, int from, int to) { return across(a, to) - across(a, from); };  // for 1 A out of the copper at `from` and into it at `to`
        for (size_t k = 0; k < parts; k++) {
            const Posed::Way& w = posed.parts[k];
            C* const row = &m[k * wide];
            for (size_t j = 0; j < parts; j++) row[j] = volts(w.from, posed.parts[j].from, posed.parts[j].to) - volts(w.to, posed.parts[j].from, posed.parts[j].to);
            row[k] -= z[k];
            row[parts + size_t(rest[size_t(w.from)])] += 1.; row[parts + size_t(rest[size_t(w.to)])] -= 1.;
            row[n] = -(volts(w.from, drive.from, drive.to) - volts(w.to, drive.from, drive.to));
        }
        const auto flows = [&](const Posed::Way& w, size_t column, double sign) {
            if (rest[size_t(w.from)] == rest[size_t(w.to)]) return;
            m[(parts + size_t(rest[size_t(w.to)])) * wide + column] += sign; m[(parts + size_t(rest[size_t(w.from)])) * wide + column] -= sign;
        };
        for (size_t k = 0; k < parts; k++) flows(posed.parts[k], k, 1);
        flows(drive, n, -1);
        solve(m, n);
        C v = volts(drive.from, drive.from, drive.to) - volts(drive.to, drive.from, drive.to) + m[(parts + size_t(rest[size_t(drive.from)])) * wide + n] - m[(parts + size_t(rest[size_t(drive.to)])) * wide + n];
        for (size_t k = 0; k < parts; k++) v += (volts(drive.from, posed.parts[k].from, posed.parts[k].to) - volts(drive.to, posed.parts[k].from, posed.parts[k].to)) * m[k * wide + n];
        if (amps) { amps->clear(); for (size_t k = 0; k < parts; k++) amps->push_back(m[k * wide + n]); }
        return -v;
    }

    // How far off those can be: what the copper can be off, for all that flows through it with this drive
    double off(double hertz, size_t d) const {
        std::vector<C> amps, into(size_t(copper.stars));
        const double size = std::abs(ohms(hertz, d, &amps));
        const auto flows = [&](const Posed::Way& w, C i) { for (const auto& [pin, sign] : {std::pair(w.to, 1.), std::pair(w.from, -1.)}) if (const int h = copper.here[size_t(pin)]; h >= 0 && copper.star[size_t(h)] >= 0) into[size_t(copper.star[size_t(h)])] += sign * i; };
        for (size_t k = 0; k < amps.size(); k++) flows(posed.parts[k], amps[k]);
        flows(posed.drives[d], 1);
        double sum = 0;
        for (size_t i = 0; i < into.size(); i++) for (size_t j = 0; j < into.size(); j++) sum += std::abs(into[i] * into[j] * copper.sum(hertz, int(i), int(j)));
        return unsure * sum + 1e-3 * size;
    }

    std::vector<double> frequencies() const {  // 200 for each decade: a peak as narrow as 1 in 100 is seen
        const int n = std::max(2, int(200 * std::log10(high() / low())));
        std::vector<double> f;
        for (int i = 0; i <= n; i++) f.push_back(low() * std::pow(high() / low(), double(i) / n));
        return f;
    }
    // The places where it goes from below `most` to above it and back
    std::vector<std::array<double, 2>> over(const std::vector<double>& f, const std::vector<double>& size, size_t d, double most) const {
        std::vector<std::array<double, 2>> all;
        const auto between = [&](double a, double b) { for (int i = 0; i < 30; i++) { const double m = std::sqrt(a * b); ((std::abs(ohms(m, d)) > most) == (std::abs(ohms(a, d)) > most) ? a : b) = m; } return std::sqrt(a * b); };
        for (size_t i = 0; i < f.size(); i++) {
            const bool now = size[i] > most, was = i && size[i - 1] > most;
            if (now && !was) all.push_back({i ? between(f[i - 1], f[i]) : f[0], f.back()});
            if (!now && was) all.back()[1] = between(f[i - 1], f[i]);
        }
        return all;
    }
    std::vector<Peak> peaks(const std::vector<double>& f, const std::vector<double>& size, size_t d) const {
        std::vector<Peak> all;
        const auto at = [&](double hertz) { return std::abs(ohms(hertz, d)); };
        for (size_t i = 1; i + 1 < f.size(); i++) if (size[i] > size[i - 1] && size[i] >= size[i + 1]) {
            double a = f[i - 1], b = f[i + 1];
            for (int k = 0; k < 40; k++) { const double x = std::pow(a, 0.618) * std::pow(b, 0.382), y = std::pow(a, 0.382) * std::pow(b, 0.618); if (at(x) > at(y)) b = y; else a = x; }
            Peak p{std::sqrt(a * b), 0, f.front(), f.back(), -1, -1};
            std::vector<C> amps;
            p.size = std::abs(ohms(p.hertz, d, &amps));
            for (size_t k = i; k-- > 0;) if (size[k] < p.size * std::sqrt(0.5)) { p.from = f[k]; break; }
            for (size_t k = i; k < f.size(); k++) if (size[k] < p.size * std::sqrt(0.5)) { p.to = f[k]; break; }
            // What swings to and fro: the most volts times amps in a coil, and in farads. What the copper has of its own, all of it together
            const std::vector<C> z = posed.asked.ohms(p.hertz);
            double most = 0, least = 0, all_of_them = 0;
            for (size_t k = 0; k < z.size(); k++) if (posed.parts[k].part != Posed::npos) {
                const double swings = z[k].imag() * std::norm(amps[k]);
                all_of_them += swings;
                if (swings > most) { most = swings; p.coil = int(k); }
                if (swings < least) { least = swings; p.farads = int(k); }
            }
            if (ohms(p.hertz, d).imag() - all_of_them > most) p.coil = -1;
            all.push_back(p);
        }
        return all;
    }

private:
    static void solve(std::vector<C>& m, size_t n) {  // by elimination, the largest first. A row of nothing: that volts are measured from there
        const size_t wide = n + 1;
        double largest = 0;
        for (const C& c : m) largest = std::max(largest, std::abs(c));
        for (size_t p = 0; p < n; p++) {
            size_t best = p;
            for (size_t i = p + 1; i < n; i++) if (std::norm(m[i * wide + p]) > std::norm(m[best * wide + p])) best = i;
            if (best != p) std::swap_ranges(&m[p * wide], &m[p * wide] + wide, &m[best * wide]);
            if (std::abs(m[p * wide + p]) < 1e-12 * largest) { for (size_t j = 0; j < wide; j++) m[p * wide + j] = j == p ? 1. : 0.; }
            const C one = 1. / m[p * wide + p];
            for (size_t i = 0; i < n; i++) if (i != p) if (const C q = m[i * wide + p] * one; q != C(0)) for (size_t j = p; j < wide; j++) m[i * wide + j] -= q * m[p * wide + j];
        }
        for (size_t p = 0; p < n; p++) m[p * wide + n] /= m[p * wide + p];
    }
    const Posed& posed;
    Network copper;
    std::vector<int> rest;  // of each pin: which volts it hangs on
    size_t points = 0;
};
