// wanted.hpp: the other way round: which turns, and how wide a track, give a coil so many henries in the space that it has.
//
//   for (const Choice& c : coils_for(file, question, 1e-5, team)) ...      the least ohms first
//
// `file` is one of shapes.hpp in which one coil has a question mark:   coil L1 round turns ? outer 40 wide ? gap 0.2 layers 1 2 inner 12
// Everything else in it counts too: a battery behind the coil, ferrite in the question. A formula says about where to look (the sheets of current of Mohan and others, IEEE J. Solid-State Circuits 34, 1999);
// how far that is off is measured with the solver, and then it looks again. Tracks no narrower than the gap: what can be etched between turns can be etched as a turn.
#pragma once
#include "ask.hpp"
#include "../parts/shapes.hpp"

struct Choice { double turns, wide, henries, off, ohms, hertz; std::string line; };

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
        std::vector<std::pair<double, double>> open;  // turns and width, by the formula
        for (double n = turns > 0 ? turns : 1; n <= (turns > 0 ? turns : 400); n += step) {
            const double most = ((least - inner) / 2 - (std::ceil(n) - 1) * gap) / std::ceil(n);
            if (wide > 0) { if (wide <= most) open.push_back({n, wide}); continue; }
            if (most < gap) break;
            if (about(n, gap) < 0.9 * want || about(n, most) > 1.1 * want) continue;
            open.push_back({n, width(n, want, gap, most)});
        }
        // Of a given width: the turns that come nearest. Else: those with the least ohms
        std::sort(open.begin(), open.end(), [&](const auto& a, const auto& b) { return wide > 0 ? std::abs(std::log(about(a.first, wide) / want)) < std::abs(std::log(about(b.first, wide) / want)) : a.first / a.second < b.first / b.second; });
        if (open.empty()) throw std::runtime_error("no number of turns gives that in this space: at " + printed("%g", gap) + " mm of track and gap it reaches from " + reach());
        std::vector<Choice> found;
        for (size_t i = 0; i < std::min<size_t>(open.size(), 4); i++) {
            auto [n, w] = open[i];
            const double most = ((least - inner) / 2 - (std::ceil(n) - 1) * gap) / std::ceil(n);
            if (!(wide > 0)) for (int round = 0; round < 3; round++) {  // the solver at 3%, then once more from what it says
                const double is = solve(n, w, 0.03).henries, next = std::clamp(width(n, want * about(n, w) / is, gap, most), gap, most);
                const bool near = std::abs(next - w) < 0.004 * w;
                w = next;
                if (near) break;
            }
            if (!(wide > 0)) w = std::max(gap, std::min(std::round(w * 100), std::floor(most * 100 + 1e-6)) / 100);
            found.push_back(solve(n, w, certain));
        }
        if (!(wide > 0)) { std::erase_if(found, [&](const Choice& c) { return std::abs(c.henries / want - 1) > 0.05; }); std::sort(found.begin(), found.end(), [](const Choice& a, const Choice& b) { return a.ohms < b.ohms; }); }
        if (found.empty()) throw std::runtime_error("no width between " + printed("%g", gap) + " mm and what fits gives that inductance");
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
    std::string reach() const {
        double low = 1e30, high = 0;
        for (int n = 1; n < 400; n++) { const double most = ((std::min(outer[0], outer.back()) - inner) / 2 - (n - 1) * gap) / n; if (most < gap) break; low = std::min(low, about(n, most)); high = std::max(high, about(n, gap)); }
        return printed("%.2g", low) + " to about " + printed("%.2g", high) + " henries";
    }
    Choice solve(double n, double w, double certain) const {
        std::string line;
        for (size_t i = 0; i < words.size(); i++) line += (i ? " " : "") + (words[i] != "?" ? words[i] : printed("%.6g", words[i - 1] == "turns" ? n : w));
        const Board b = shapes::read(before + line + "\n" + after);
        const std::vector<Posed> all = Poser(b, question).all();
        const Posed& q = all[0];
        Asked one = q.asked;
        one.hertz = {q.asked.hertz[0]};
        const Sure s = alternating(b, one, team, certain);
        const auto drive = std::find_if(q.drives.begin(), q.drives.end(), [&](const Posed::Way& d) { return question.parts[d.part].value[q.states[0]] != 0; });
        if (drive == q.drives.end()) throw std::runtime_error("the question needs the coil driven: " + name + ".1 " + name + ".2 amps 1");
        const double amps = question.parts[drive->part].value[q.states[0]], omega = 2 * std::acos(-1.0) * one.hertz[0];
        const std::complex<double> z = s.at[0].ohm[0] / (amps * amps);
        return {n, w, z.imag() / omega, s.off[0][0].reactance / (amps * amps) / omega, z.real(), one.hertz[0], line};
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
