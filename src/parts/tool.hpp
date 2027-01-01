// tool.hpp: what every program does in the same way for whoever calls it, and that is mostly an agent: help in pieces, and never a word written over a board.
#pragma once
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

constexpr size_t kScreen = 30;  // lines

// --help says the first piece, which names the others; --help question says that one. Returns whether it was asked for that
struct Help { const char *name, *text; };
inline bool helped(int argc, char** argv, const std::vector<Help>& pieces) {
    for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
        size_t k = 0;
        for (size_t p = 0; i + 1 < argc && p < pieces.size(); p++) if (!std::strcmp(argv[i + 1], pieces[p].name)) k = p;
        const char* text = pieces[k].text;
        fputs(text + (*text == '\n'), stdout);
        return true;
    }
    return false;
}

// Is there a value behind option `i`? Another option isn't one: "--answer --all" would write a file of that name
inline bool given(int argc, char** argv, int i) { return i + 1 < argc && std::strncmp(argv[i + 1], "--", 2); }

// Writes a file, but never one that belongs to a board's design, nor one that was read
inline void may_write(const std::string& path, const std::vector<std::string>& read) {
    namespace fs = std::filesystem;
    std::error_code none;
    for (const std::string& r : read) if (fs::equivalent(path, r, none)) throw std::runtime_error("won't write over " + r + ": that is what it reads");
    if (fs::path(path).extension().string().starts_with(".kicad")) throw std::runtime_error("won't write " + path + ": that name belongs to a KiCad design");
}
inline void write(const std::string& path, const std::string& text, const std::vector<std::string>& read) {
    may_write(path, read);
    std::ofstream f(path, std::ios::binary);
    if (!f.write(text.data(), std::streamsize(text.size())).flush()) throw std::runtime_error("can't write " + path);
}
