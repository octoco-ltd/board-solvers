// supply.hpp: the ohms that a chip sees at its supply pins, at every frequency between the lowest and the highest of the question: where are the peaks, and what makes them?
//
// The copper is worked out once, as a network between the pins (network.hpp). With the parts on it that is a small circuit, solved here at thousands of frequencies.
#pragma once
#include "network.hpp"

class Supply {
public:
    using C = std::complex<double>;
    struct Peak { double hertz, size, from, to; int coil, farads; double off = 0; };  // where it is highest; between which frequencies it is above 0.7 of that; whose coil and whose farads swing there: a part of the question, -1: the copper
    // Who draws: the amps of every drive of the question at the same time, and which of them is the chip that is asked about. What it sees are its volts for each of its own amps
    struct Load { std::vector<double> amps; size_t chip; double ohms = 1, coil = 1; };  // ohms and coil: what the copper has, as a part of what was worked out
    double unsure = 0;           // how far off the ohms of the copper can be, as a part of them

    Supply(const Board& b, const Posed& q, Team& team, double certain, double base) : posed(q), copper(b, q, team, certain, base) {
        unsure = copper.unsure + copper.off + 0.01;
        // what flows into a pin, and which volts it has: against its piece of copper, or a point outside
        size_t outside = 0;
        for (size_t p = 0; p < q.pins.size(); p++) rest.push_back(copper.here[p] < 0 ? copper.pieces + int(outside++) : copper.piece[size_t(copper.here[p])]);
        points = size_t(copper.pieces) + outside;
    }
    double low() const { return copper.hertz.front(); }
    double high() const { return copper.hertz.back(); }

    // Ohms that the chip sees, and the amps in each part for each amp of the chip
    C ohms(double hertz, const Load& load, std::vector<C>* amps = nullptr) const {
        // Unknown: the amps in each part, then the volts of each piece of copper and each point outside. For each part: its volts are those of its two pins. For each piece: what flows into it comes out
        const size_t parts = posed.parts.size(), n = parts + points, wide = n + 1;
        const std::vector<C> z = posed.asked.ohms(hertz);
        std::vector<C> m(n * wide);
        const size_t stars = size_t(copper.stars);
        std::vector<C> each(stars * stars);
        for (size_t i = 0; i < stars; i++) for (size_t j = 0; j < stars; j++) { const C all = copper.sum(hertz, int(i), int(j)); each[i * stars + j] = {all.real() * load.ohms, all.imag() * load.coil}; }
        const auto star = [&](int pin) { return copper.here[size_t(pin)] < 0 ? -1 : copper.star[size_t(copper.here[size_t(pin)])]; };
        const auto across = [&](int a, int b) { return star(a) < 0 || star(b) < 0 ? C(0) : each[size_t(star(a)) * stars + size_t(star(b))]; };  // volts at pin a for 1 A into pin b
        const auto volts = [&](int a, int from, int to) { return across(a, to) - across(a, from); };  // for 1 A out of the copper at `from` and into it at `to`
        std::vector<std::pair<Posed::Way, double>> drives;
        for (size_t d = 0; d < posed.drives.size(); d++) if (load.amps[d] != 0) drives.push_back({posed.drives[d], load.amps[d] / load.amps[load.chip]});
        for (size_t k = 0; k < parts; k++) {
            const Posed::Way& w = posed.parts[k];
            C* const row = &m[k * wide];
            for (size_t j = 0; j < parts; j++) row[j] = volts(w.from, posed.parts[j].from, posed.parts[j].to) - volts(w.to, posed.parts[j].from, posed.parts[j].to);
            row[k] -= z[k];
            row[parts + size_t(rest[size_t(w.from)])] += 1.; row[parts + size_t(rest[size_t(w.to)])] -= 1.;
            for (const auto& [drive, a] : drives) row[n] -= a * (volts(w.from, drive.from, drive.to) - volts(w.to, drive.from, drive.to));
        }
        const auto flows = [&](const Posed::Way& w, size_t column, double sign) {
            if (rest[size_t(w.from)] == rest[size_t(w.to)]) return;
            m[(parts + size_t(rest[size_t(w.to)])) * wide + column] += sign; m[(parts + size_t(rest[size_t(w.from)])) * wide + column] -= sign;
        };
        for (size_t k = 0; k < parts; k++) flows(posed.parts[k], k, 1);
        for (const auto& [drive, a] : drives) flows(drive, n, -a);
        solve(m, n);
        const Posed::Way& chip = posed.drives[load.chip];
        C v = m[(parts + size_t(rest[size_t(chip.from)])) * wide + n] - m[(parts + size_t(rest[size_t(chip.to)])) * wide + n];
        for (const auto& [drive, a] : drives) v += a * (volts(chip.from, drive.from, drive.to) - volts(chip.to, drive.from, drive.to));
        for (size_t k = 0; k < parts; k++) v += (volts(chip.from, posed.parts[k].from, posed.parts[k].to) - volts(chip.to, posed.parts[k].from, posed.parts[k].to)) * m[k * wide + n];
        if (amps) { amps->clear(); for (size_t k = 0; k < parts; k++) amps->push_back(m[k * wide + n]); }
        return -v;
    }

    // Everything between the lowest and the highest frequency: the ohms at each, the peaks among them, and how far off the largest can be. That is what becomes of it when the copper has as much more
    // or less as it can be off: near a peak the ohms at one frequency change by far more, but the peak only moves a little
    struct Seen { std::vector<double> hertz, size; std::vector<Peak> peaks; size_t top; double off; };
    Seen seen(const Load& load, Team& team) const {
        Seen s = swept(load, team);
        s.off = 1e-3 * s.size[s.top];
        for (Peak& p : s.peaks) p.off = 1e-3 * p.size;
        for (double ohms : {1 - unsure, 1 + unsure}) for (double coil : {1 - unsure, 1 + unsure}) {
            Load other = load;
            other.ohms = ohms; other.coil = coil;
            const Seen t = swept(other, team);
            s.off = std::max(s.off, std::abs(t.size[t.top] - s.size[s.top]));
            for (Peak& p : s.peaks) {  // the same one is the nearest
                const Peak* same = nullptr;
                for (const Peak& q : t.peaks) if (!same || std::abs(std::log(q.hertz / p.hertz)) < std::abs(std::log(same->hertz / p.hertz))) same = &q;
                p.off = std::max(p.off, std::abs((same && std::abs(std::log(same->hertz / p.hertz)) < 4 * unsure ? same->size : std::abs(this->ohms(p.hertz, other))) - p.size));
            }
        }
        return s;
    }

    std::vector<double> frequencies() const {  // 200 for each decade: a peak as narrow as 1 in 100 is seen
        const int n = std::max(2, int(200 * std::log10(high() / low())));
        std::vector<double> f;
        for (int i = 0; i <= n; i++) f.push_back(low() * std::pow(high() / low(), double(i) / n));
        return f;
    }
    // The places where it goes from below `most` to above it and back
    std::vector<std::array<double, 2>> over(const Seen& s, const Load& load, double most) const {
        const std::vector<double>&f = s.hertz, &size = s.size;
        std::vector<std::array<double, 2>> all;
        const auto between = [&](double a, double b) { for (int i = 0; i < 30; i++) { const double m = std::sqrt(a * b); ((std::abs(ohms(m, load)) > most) == (std::abs(ohms(a, load)) > most) ? a : b) = m; } return std::sqrt(a * b); };
        for (size_t i = 0; i < f.size(); i++) {
            const bool now = size[i] > most, was = i && size[i - 1] > most;
            if (now && !was) all.push_back({i ? between(f[i - 1], f[i]) : f[0], f.back()});
            if (!now && was) all.back()[1] = between(f[i - 1], f[i]);
        }
        return all;
    }

private:
    Seen swept(const Load& load, Team& team) const {
        Seen s{frequencies(), {}, {}, 0, 0};
        s.size.resize(s.hertz.size());
        team.run(int(s.size.size()), [&](int i) { s.size[size_t(i)] = std::abs(ohms(s.hertz[size_t(i)], load)); });
        s.peaks = peaks(s.hertz, s.size, load);
        for (const Peak& x : s.peaks) {  // the tip of a narrow one lies between two of them, and may be all of it that is too much
            const auto at = std::upper_bound(s.hertz.begin(), s.hertz.end(), x.hertz);
            s.size.insert(s.size.begin() + (at - s.hertz.begin()), x.size); s.hertz.insert(at, x.hertz);
        }
        s.top = size_t(std::max_element(s.size.begin(), s.size.end()) - s.size.begin());
        return s;
    }
    std::vector<Peak> peaks(const std::vector<double>& f, const std::vector<double>& size, const Load& load) const {
        std::vector<Peak> all;
        const auto at = [&](double hertz) { return std::abs(ohms(hertz, load)); };
        for (size_t i = 1; i + 1 < f.size(); i++) if (size[i] > size[i - 1] && size[i] >= size[i + 1]) {
            double a = f[i - 1], b = f[i + 1];
            for (int k = 0; k < 40; k++) { const double x = std::pow(a, 0.618) * std::pow(b, 0.382), y = std::pow(a, 0.382) * std::pow(b, 0.618); if (at(x) > at(y)) b = y; else a = x; }
            Peak p{std::sqrt(a * b), 0, f.front(), f.back(), -1, -1};
            std::vector<C> amps;
            p.size = std::abs(ohms(p.hertz, load, &amps));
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
            if (ohms(p.hertz, load).imag() - all_of_them > most) p.coil = -1;
            all.push_back(p);
        }
        return all;
    }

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
