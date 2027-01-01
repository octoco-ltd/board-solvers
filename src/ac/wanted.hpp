// wanted.hpp: the other way round: which turns, and how wide a track, give a coil so many henries in the space that it has.
//
//   for (const Choice& c : coils_for(file, question, 1e-5, team)) ...      the least ohms first
//
// `file` is one of shapes.hpp in which one coil has a question mark:   coil L1 round turns ? outer 40 wide ? gap 0.2 layers 1 2 inner 12
// Everything else in it counts too: a battery behind the coil, ferrite in the question. A formula says about where to look (the sheets of current of Mohan and others, IEEE J. Solid-State Circuits 34, 1999);
// how far that is off is measured with the solver, and then it looks again, also for other numbers of turns: with metal behind a coil it takes more turns than the formula says, with ferrite fewer.
// Tracks no narrower than the gap: what can be etched between turns can be etched as a turn.
#pragma once
#include "ask.hpp"
#include "../parts/shapes.hpp"
#include <map>

struct Choice { double turns, wide, henries, off, ohms, off_ohms, hertz; std::string line; };

class Wanted {
public:
    Wanted(const std::string& file, const Loads& l, Team& helpers) : question(l), team(helpers) {
        std::istringstream in(file);
        for (std::string one; std::getline(in, one);) {
            if (one.substr(0, one.find('#')).find('?') == std::string::npos) { (words.empty() ? before : after) += one + "\n"; continue; }
            if (!words.empty()) throw std::runtime_error("only one coil can have a question mark");
            std::istringstream w(one.substr(0, one.find('#')));
            for (std::string x; w >> x;) words.push_back(x);
        }
        if (words.size() < 4 || words[0] != "coil") throw std::runtime_error("--want needs a file with one coil that has a question mark: coil L1 round turns ? outer 40 wide ? gap 0.2");
        name = words[1]; round = words[2] == "round";
        for (size_t i = 3; i < words.size(); i++) if (words[i] == "?" && words[i - 1] != "turns" && words[i - 1] != "wide") throw std::runtime_error("a question mark can stand for turns and for wide, not for " + words[i - 1]);
        gap = number("gap"); outer = numbers("outer"); layers = std::max<size_t>(1, numbers("layers").size());
        const auto free = numbers("inner");
        if (outer.empty() || !(gap > 0)) throw std::runtime_error("the coil needs its outer size and its gap");
        inner = free.empty() ? 0.1 * std::min(outer[0], outer.back()) : free[0];
    }
    std::vector<Choice> all(double want, double certain) {
        const double turns = number("turns"), wide = number("wide"), step = round && !(wide <= 0) ? 0.25 : 1, least = std::min(outer[0], outer.back());
        const auto most = [&](double n) { return ((least - inner) / 2 - (std::ceil(n) - 1) * gap) / std::ceil(n); };  // the widest track of so many turns
        std::vector<double> fits;  // all numbers of turns that go into the space, the fewest first
        for (double n = turns > 0 ? turns : 1; n <= (turns > 0 ? turns : 400); n += step) {
            if (wide > 0) { if (wide <= most(n)) fits.push_back(n); continue; }
            if (most(n) < gap) break;
            fits.push_back(n);
        }
        // What the solver said of each number of turns that was tried (got), and how many times the henries of the formula those are (times). That counts for other turns too: it goes
        // by how wide the turns lie together, more than by how many they are
        std::map<double, double> got, times;
        const auto filled = [&](double n, double w) { return std::ceil(n) * (w + gap); };
        const auto factor = [&](double n, double w) {
            if (times.empty()) return 1.0;
            const double x = filled(n, w);
            const auto hi = times.lower_bound(x);
            if (hi == times.end()) return std::prev(hi)->second;
            if (hi == times.begin()) return hi->second;
            const auto lo = std::prev(hi);
            return lo->second + (hi->second - lo->second) * (x - lo->first) / (hi->first - lo->first);
        };
        const auto est = [&](double n, double w) { return factor(n, w) * about(n, w); };
        const auto off = [&](double is) { return std::abs(std::log(std::max(is, 1e-300) / want)); };
        // The turns that can give it by the formula, as far as the solver has put that right. Of a given width: those that come nearest. Else: those with the least ohms
        const auto length = [&](double n, double w) { return n * ((outer[0] + outer.back()) / 2 - std::ceil(n) * (w + gap)) / w; };  // of the track over its width, as the ohms are: by the square
        const auto picks = [&](bool again) {
            std::vector<std::pair<double, double>> open;  // turns and width
            for (double n : fits) {
                if (wide > 0) open.push_back({n, wide});
                else if (est(n, gap) >= 0.9 * want && est(n, most(n)) <= 1.1 * want) {
                    double low = gap, high = most(n);
                    for (int i = 0; i < 50; i++) { const double mid = (low + high) / 2; (est(n, mid) > want ? low : high) = mid; }
                    open.push_back({n, (low + high) / 2});
                }
            }
            std::sort(open.begin(), open.end(), [&](const auto& a, const auto& b) { return wide > 0 ? off(est(a.first, wide)) < off(est(b.first, wide)) : again ? length(a.first, a.second) < length(b.first, b.second) : a.first / a.second < b.first / b.second; });
            return open;
        };
        std::vector<Choice> found;
        const auto attempt = [&](double n, double w) {
            bool stuck = false;  // at the narrowest or the widest track, and still far from it
            if (!(wide > 0)) for (int round = 0; round < 3; round++) {  // the solver at 3%, then once more from what it says
                const double is = solve(n, w, 0.03).henries;
                const double k = is / about(n, w); times[filled(n, w)] = k; got[n] = is;
                const double next = std::clamp(width(n, want / k, gap, most(n)), gap, most(n));
                const bool near = std::abs(next - w) < 0.004 * w;
                stuck = near && (next == gap || next == most(n)) && std::abs(is / want - 1) > 0.09;
                w = next;
                if (near) break;
            }
            if (stuck) return;  // it would be left out in the end anyway
            if (!(wide > 0)) w = std::max(gap, std::min(std::round(w * 100), std::floor(most(n) * 100 + 1e-6)) / 100);
            found.push_back(solve(n, w, certain));
            got[n] = found.back().henries; times[filled(n, w)] = got[n] / about(n, w);
        };
        auto open = picks(false);
        if (open.empty() && !fits.empty()) {
            // The formula knows of nothing round the coil. Ferrite can give a few times as much as it says and metal takes away: where it isn't further off than that, the solver is asked once
            double low = 1e30, high = 0;
            for (double n : fits) { low = std::min(low, about(n, wide > 0 ? wide : most(n))); high = std::max(high, about(n, wide > 0 ? wide : gap)); }
            if (want > low / 4 && want < 4 * high) {
                const double n = want > high ? fits.back() : fits.front();
                attempt(n, want > high ? gap : most(n));
                open = picks(false);
            }
        }
        if (open.empty() && found.empty()) throw std::runtime_error("no number of turns gives that in this space: at " + printed("%g", gap) + " mm of track and gap it reaches from " + reach());
        for (size_t i = 0; i < std::min<size_t>(open.size(), 4); i++) if (!got.contains(open[i].first)) attempt(open[i].first, open[i].second);
        // Then what the solver said is put into the formula, and it looks again: one number of turns at a time
        while (got.size() < 12) {
            open = picks(true);
            if (open.size() > 4) open.resize(4);
            // Is it there? Within 5%; or, of a given width, between two numbers of turns that lie next to each other
            bool there = std::any_of(found.begin(), found.end(), [&](const Choice& c) { return std::abs(c.henries / want - 1) <= 0.05; });
            if (wide > 0) for (size_t i = 0; i + 1 < fits.size(); i++) there |= got.contains(fits[i]) && got.contains(fits[i + 1]) && (got[fits[i]] - want) * (got[fits[i + 1]] - want) <= 0;
            // Where something near the coil makes the formula more than a tenth off, other turns may be better than those that it found
            const bool misled = std::any_of(times.begin(), times.end(), [](const auto& t) { return std::abs(t.second - 1) > 0.1; });
            double shortest = 1e30, nearest = 1e30;  // of what is found: its length over its width, and how far off the henries are
            for (const Choice& c : found) { if (std::abs(c.henries / want - 1) <= 0.05) shortest = std::min(shortest, length(c.turns, c.wide)); nearest = std::min(nearest, off(c.henries)); }
            const std::pair<double, double>* next = nullptr;
            for (const auto& o : open) if (!next && !got.contains(o.first) && (!there || (misled && (wide > 0 ? off(est(o.first, wide)) < nearest - 0.02 : length(o.first, o.second) < 0.95 * shortest)))) next = &o;
            if (next) { attempt(next->first, next->second); continue; }
            if (there || got.empty()) break;
            // Every width of the turns tried gives too little: more turns, a quarter more at a time, as many as go in. Too much: fewer. Some of each: one in between
            double below = 0, above = 1e30;  // the most turns that gave too little, and the fewest that gave too much
            for (const auto& [n, is] : got) { if (is < want) below = std::max(below, n); else above = std::min(above, n); }
            std::vector<double> left;
            for (double n : fits) if (!got.contains(n) && n > (below > 0 ? below : 0) && n < above) left.push_back(n);
            if (left.empty()) break;
            const size_t by = std::min(left.size() - 1, size_t((below == 0 ? above : below) / 4));
            const double n = below == 0 ? left[left.size() - 1 - by] : above == 1e30 ? left[by] : left[left.size() / 2];
            attempt(n, wide > 0 ? wide : std::clamp(width(n, want / factor(n, gap), gap, most(n)), gap, most(n)));
        }
        if (wide > 0) std::stable_sort(found.begin(), found.end(), [&](const Choice& a, const Choice& b) { return off(a.henries) < off(b.henries); });
        else { std::erase_if(found, [&](const Choice& c) { return std::abs(c.henries / want - 1) > 0.05; }); std::sort(found.begin(), found.end(), [](const Choice& a, const Choice& b) { return a.ohms < b.ohms; }); }
        if (found.size() > 4) found.resize(4);
        if (found.empty()) throw std::runtime_error("no width between " + printed("%g", gap) + " mm and what fits gives that inductance" + nearest_of(got, want));
        return found;
    }

private:
    std::vector<double> numbers(const std::string& key) const {
        std::vector<double> v;
        const auto at = std::find(words.begin(), words.end(), key);
        for (auto i = at; i != words.end() && ++i != words.end();) { char* end; const double x = strtod(i->c_str(), &end); if (end == i->c_str() || *end) break; v.push_back(x); }
        return v;
    }
    double number(const std::string& key) const { const auto v = numbers(key); return v.empty() ? 0 : v[0]; }
    double about(double n, double w) const {  // henries
        const double thick = std::ceil(n) * w + (std::ceil(n) - 1) * gap, out = std::sqrt(outer[0] * outer.back()), in = std::max(0.02 * out, out - 2 * thick), mean = (out + in) / 2 * 1e-3, fill = (out - in) / (out + in);
        const double c = round ? 0.5 * (std::log(2.46 / fill) + 0.2 * fill * fill) : 0.635 * (std::log(2.07 / fill) + 0.18 * fill + 0.13 * fill * fill);
        return 4e-7 * std::acos(-1.0) * n * n * double(layers * layers) * mean * c;
    }
    double width(double n, double want, double low, double high) const {  // wider: less room in the middle, fewer henries
        for (int k = 0; k < 50; k++) { const double mid = (low + high) / 2; (about(n, mid) > want ? low : high) = mid; }
        return (low + high) / 2;
    }
    static std::string nearest_of(const std::map<double, double>& got, double want) {
        std::pair<double, double> best{0, 0};
        for (const auto& [n, is] : got) if (!best.first || std::abs(std::log(is / want)) < std::abs(std::log(best.second / want))) best = {n, is};
        return best.first ? ": the nearest that was tried, " + printed("%g", best.first) + " turns, gives " + printed("%.2g", best.second) + " henries" : "";
    }
    std::string reach() const {
        double low = 1e30, high = 0;
        for (int n = 1; n < 400; n++) { const double most = ((std::min(outer[0], outer.back()) - inner) / 2 - (n - 1) * gap) / n; if (most < gap) break; low = std::min(low, about(n, most)); high = std::max(high, about(n, gap)); }
        return printed("%.2g", low) + " to about " + printed("%.2g", high) + " henries";
    }
    Choice solve(double n, double w, double certain) const {
        std::string line;
        for (size_t i = 0; i < words.size(); i++) line += (i ? " " : "") + (words[i] != "?" ? words[i] : printed("%.10g", words[i - 1] == "turns" ? n : w));  // six digits can round the widest track up, past what fits
        const Board b = shapes::read(before + line + "\n" + after);
        const std::vector<Posed> all = Poser(b, question, team).all();
        const Posed& q = all[0];
        Asked one = q.asked;
        one.hertz = {q.asked.hertz[0]};
        const Sure s = alternating(b, one, team, certain);
        const auto drive = std::find_if(q.drives.begin(), q.drives.end(), [&](const Posed::Way& d) { return question.parts[d.part].value[q.states[0]] != 0; });
        if (drive == q.drives.end()) throw std::runtime_error("the question needs the coil driven: " + name + ".1 " + name + ".2 amps 1");
        const double amps = question.parts[drive->part].value[q.states[0]], omega = 2 * std::acos(-1.0) * one.hertz[0];
        const std::complex<double> z = s.at[0].ohm[0] / (amps * amps);
        return {n, w, z.imag() / omega, s.off[0][0].reactance / (amps * amps) / omega, z.real(), s.off[0][0].ohms / (amps * amps), one.hertz[0], line};
    }
    const Loads& question;
    Team& team;
    std::string before, after, name;
    std::vector<std::string> words;
    std::vector<double> outer;
    double gap = 0, inner = 0;
    size_t layers = 1;
    bool round = true;
};
