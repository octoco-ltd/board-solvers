// areas.cpp: do we see the copper that KiCad sees? The area on each layer in mm2, each net by itself, holes not cut out.
//   areas board.kicad_pcb        one line for each layer: "layer | mm2"
#include "../src/dc/copper.hpp"
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>

int main(int argc, char** argv) try {
    std::ifstream in(argc > 1 ? argv[1] : "", std::ios::binary);
    if (!in) throw std::runtime_error("no such file");
    std::stringstream text;
    text << in.rdbuf();
    Board b = read_kicad(text.str());
    b.vias.clear(); b.bare_holes.clear();
    for (Pad& p : b.pads) p.plated = false;
    std::vector<char> has(b.nets.size(), 0);
    for (const Copper& c : b.copper) has[c.net] = 1;
    std::vector<double> total(b.layers.size(), 0.0);
    std::mutex lock;
    Team team(6);
    team.run(int(b.nets.size()), [&](int n) {
        if (!has[n]) return;
        std::vector<double> mine(b.layers.size(), 0.0);
        const Conductor c(b, n, 0.2, {});
        for (const auto& p : c.pieces) mine[p.layer] += p.m.a * 0.04;
        const std::lock_guard guard(lock);
        for (size_t l = 0; l < mine.size(); l++) total[l] += mine[l];
    });
    for (size_t l = 0; l < total.size(); l++) printf("%s | %.4f\n", b.layers[l].c_str(), total[l]);
    for (const std::string& r : b.remarks) fprintf(stderr, "note  %s\n", r.c_str());
} catch (const std::exception& e) { fprintf(stderr, "can't: %s\n", e.what()); return 1; }
