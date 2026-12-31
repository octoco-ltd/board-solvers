// every_net.cpp: a whole board at once. In every net 1 A enters at one pin and leaves evenly at all others.
//   every_net board.kicad_pcb [--slowest 5]     the slowest nets too, on standard error
//   every_net board.kicad_pcb --memory build/x  keeps the answers: the next run only works out what changed
//   every_net board.kicad_pcb --finer 0         is each bar honest? Every net again, five times as precise, from net number 0 by size.
//                                               One line: "nets | outside their bar | worst error | cells | their names"
// One line: "nets | cells | ms to read | ms to solve | worst gap between power and heat | two cell sizes differ: half of the nets under,
// 95% under, worst | nets with pins that no copper joins | pins with a leg that no copper joins"
#include "../src/currents.hpp"
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>

using Clock = std::chrono::steady_clock;
static double ms(Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); }

struct Result {
    int net;
    std::vector<Terminal> pins;
    double size = 0, ms = 0, off = 0, mismatch = 0;
    size_t cells = 0;
    int rounds = 0;
    State state;
    std::vector<Load> loads;
    std::string trouble;
    std::vector<std::string> alone;
};

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    const auto start = Clock::now();
    Board b = read_kicad(text.str());
    b.solder = 0.05;  // a part on every pad, as in dc
    const double reading = ms(start);
    std::vector<std::map<std::string, Terminal>> pins(b.nets.size());
    for (int i = 0; i < int(b.pads.size()); i++) {
        const Pad& p = b.pads[i];
        if (p.net <= 0 || (p.layers.empty() && !p.plated)) continue;
        Terminal& t = pins[p.net][p.name];
        t.name = p.name;
        t.pads.push_back(i);
    }
    std::vector<Result> all;
    for (int n = 1; n < int(b.nets.size()); n++) {
        if (pins[n].size() < 2) continue;
        Result r{n, {}, edge_of(b, n)};
        for (auto& [name, t] : pins[n]) r.pins.push_back(t);
        all.push_back(std::move(r));
    }
    std::sort(all.begin(), all.end(), [](const Result& x, const Result& y) { return x.size > y.size; });
    const auto begin = Clock::now();
    const int threads = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 8);
    double share = 0;
    for (const Result& r : all) share += r.size / threads;
    double certain = 0.005, finer = 0;  // 0: the solver picks the first cells; else so much of what it would pick
    Memory memory = argc == 4 && std::string(argv[2]) == "--memory" ? Memory(argv[3]) : Memory();
    const auto work = [&](Result& r, int with) {
        const auto from = Clock::now();
        try {
            std::vector<double> amps(r.pins.size(), -1.0 / double(r.pins.size() - 1));
            amps[0] = 1;
            Carried a = remembered(memory, b, r.net, r.pins, {amps}, finer * std::clamp(6 * r.size / 12500, 0.1, 0.6), certain, with);
            r.cells = a.cells; r.mismatch = a.mismatch; r.alone = a.alone; r.off = a.off[0]; r.rounds = a.rounds; r.state = a.states[0]; r.loads = std::move(a.loads[0]);
        } catch (const std::exception& e) { r.trouble = e.what(); }
        r.ms = ms(from);
    };
    // one net that would keep the rest waiting gets all the threads for itself
    const auto solve = [&] {
        size_t large = 0;
        while (large < all.size() && all[large].size > share) work(all[large++], threads);
        Team team(std::clamp(int(std::thread::hardware_concurrency()), 1, 16));  // the rest don't need each other: the slow cores help as well
        team.run(int(all.size() - large), [&](int i) { work(all[large + i], 1); });
    };
    if (argc == 4 && std::string(argv[2]) == "--finer") {
        all.erase(all.begin(), all.begin() + std::min<size_t>(all.size(), atoi(argv[3])));
        solve();
        std::vector<Result> usual = all;
        certain = 0.001;
        finer = 0.6;  // other first cells as well: else both could miss the same thing
        solve();
        int outside = 0, compared = 0;
        double worst = 0;
        size_t cells = 0;
        std::string names;
        std::tuple<int, int, double> tally[3]{};  // tracks, vias and legs, areas: how many, how many further off than they say, the worst
        for (size_t i = 0; i < all.size(); i++) {
            const Result &r = usual[i], &fine = all[i];
            cells += r.cells;
            if (!r.trouble.empty() || !fine.trouble.empty()) continue;
            double wrong = std::abs(r.state.heat / fine.state.heat - 1), most = 0;
            const auto [low, high] = std::minmax_element(fine.state.volts.begin(), fine.state.volts.end());
            for (size_t t = 0; t < r.pins.size(); t++) most = std::max(most, std::abs(r.state.volts[t] - fine.state.volts[t]));
            wrong = std::max(wrong, most / (*high - *low));
            compared++;
            std::map<Thing, const Load*> right;
            double densest = 0;
            for (const Load& l : fine.loads) { right[l.what] = &l; if (l.what.kind == Thing::area) densest = std::max(densest, l.amps); }
            for (const Load& l : r.loads) {  // against the 1 A that goes in; an area against the most loaded one of the net
                const auto f = right.find(l.what);
                if (f == right.end()) { if (getenv("EACH")) printf("gone: kind %d %d in %s\n", int(l.what.kind), l.what.index, b.nets[r.net].c_str()); continue; }
                const bool area = l.what.kind == Thing::area;
                const double scale = area ? std::max(densest, 0.01) : 1, off = std::abs(l.amps - f->second->amps) / scale;
                auto& [n, out, most] = tally[area ? 2 : l.what.kind == Thing::track ? 0 : 1];
                n++; most = std::max(most, off);
                if (off > (l.off + f->second->off) / scale) { out++; if (getenv("EACH")) printf("%s %s at %.2f %.2f layer %d: %.4f A, right %.4f, says %.4f\n", b.nets[r.net].c_str(), area ? "area" : l.what.kind == Thing::track ? "track" : "via", l.at.x, l.at.y, l.what.layer, l.amps, f->second->amps, l.off); }
            }
            worst = std::max(worst, wrong);
            if (wrong <= r.off) continue;
            outside++;
            char q[60];
            snprintf(q, sizeof q, " %.2f%% off, says %.2f%%", 100 * wrong, 100 * r.off);
            names += (names.empty() ? "" : "; ") + b.nets[r.net] + q;
        }
        printf("%d | %d | %.2e | %zu | %s\n", compared, outside, worst, cells, names.c_str());
        for (int k = 0; k < 3; k++) printf("%s | %d | %d | %.2e\n", std::array{"tracks", "vias", "areas"}[k], std::get<0>(tally[k]), std::get<1>(tally[k]), std::get<2>(tally[k]));
        return 0;
    }
    solve();
    memory.save();
    const double solving = ms(begin);
    size_t cells = 0;
    double mismatch = 0;
    std::vector<double> off{0};
    std::string apart, alone, other;
    for (const Result& r : all) {
        cells += r.cells;
        mismatch = std::max(mismatch, r.mismatch);
        if (r.trouble.empty()) off.push_back(r.off);
        else if (r.trouble.starts_with("no copper joins")) apart += (apart.empty() ? "" : "; ") + b.nets[r.net];
        else other += "; " + b.nets[r.net] + ": " + r.trouble;
        for (const std::string& a : r.alone) alone += (alone.empty() ? "" : "; ") + a;
    }
    if (!other.empty()) throw std::runtime_error(other.substr(2));
    std::sort(off.begin(), off.end());
    printf("%zu | %zu | %.0f | %.0f | %.1e | %.2e %.2e %.2e | %s | %s\n", all.size(), cells, reading, solving, mismatch, off[off.size() / 2],
           off[off.size() * 95 / 100], off.back(), apart.c_str(), alone.c_str());
    if (argc == 4 && !memory) {
        std::sort(all.begin(), all.end(), [](const Result& x, const Result& y) { return x.ms > y.ms; });
        for (int i = 0; i < std::min(atoi(argv[3]), int(all.size())); i++)
            fprintf(stderr, "    %-24s %5zu pins, %8zu cells in %d rounds, %6.0f ms, off by at most %.2g%%\n", b.nets[all[i].net].c_str(),
                    all[i].pins.size(), all[i].cells, all[i].rounds, all[i].ms, 100 * all[i].off);
    }
} catch (const std::exception& e) { fprintf(stderr, "can't: %s\n", e.what()); return 1; }
