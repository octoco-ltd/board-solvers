// tool.hpp: what every program does in the same way for whoever calls it, and that is mostly an agent: help in pieces, and never a word written over a board,
// or over any other file that none of our programs wrote.
#pragma once
#include <cctype>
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

// The first file that two of these outputs name, however its path is written: the second would write over the first. Empty names stand for no output
inline std::string written_twice(const std::vector<std::string>& outputs) {
    namespace fs = std::filesystem;
    std::error_code none;
    const auto whole = [&](const std::string& path) { return fs::weakly_canonical(fs::absolute(path, none), none); };
    for (size_t i = 0; i < outputs.size(); i++) for (size_t j = 0; j < i; j++) if (!outputs[i].empty() && !outputs[j].empty() && (whole(outputs[i]) == whole(outputs[j]) || fs::equivalent(outputs[i], outputs[j], none))) return outputs[i];
    return "";
}

inline constexpr const char* kMemoryStart = "board-solvers memory v1\n";  // 24 bytes: how a memory of ours begins (remember.hpp)

// Is there nothing to lose in this file: it is empty, or it begins as one of our programs writes: an answer as JSON, the page of a picture, a network for SPICE or a memory
inline bool ours(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string start(1 << 15, '\0');  // names of boards and questions come before what tells an answer
    f.read(start.data(), std::streamsize(start.size()));
    start.resize(size_t(f.gcount()));
    const auto has = [&](const char* words) { return start.find(words) != std::string::npos; };
    return start.empty() || (start.starts_with("{\"board\":\"") && has("\"states\":[")) || start.starts_with("{\"facts\":[\n{\"fact\":\"") || (start.starts_with("{\"before\":\"") && has("\"facts\":[")) ||
           start.starts_with("<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n<title>Copper</title>") ||  // page.hpp
           start.starts_with("* The copper between ") || start.starts_with(kMemoryStart);  // the first: network.hpp
}

// Writes a file, but never one that belongs to a board's design, nor one that was read, nor any that holds what somebody else put there
inline void may_write(const std::string& path, const std::vector<std::string>& read) {
    namespace fs = std::filesystem;
    std::error_code none;
    for (const std::string& r : read) if (fs::equivalent(path, r, none)) throw std::runtime_error("won't write over " + r + ": that is what it reads");
    fs::path end = path;  // the file that gets written: where the links of the path lead, whether there is something yet or not
    for (int i = 0; i < 40 && fs::is_symlink(end, none); i++) {
        const fs::path to = fs::read_symlink(end, none);
        end = to.is_absolute() ? to : end.parent_path() / to;
    }
    for (const fs::path& name : {fs::path(path), end}) {
        std::string kind = name.extension().string();
        for (char& c : kind) c = char(std::tolower((unsigned char)c));  // Windows and a Mac open it in capitals too
        if (kind.starts_with(".kicad")) throw std::runtime_error("won't write " + path + ": " + (name == fs::path(path) ? "that name" : "it leads to " + name.string() + ", and that name") + " belongs to a KiCad design");
    }
    if (fs::is_regular_file(path, none) && !ours(path)) throw std::runtime_error("won't write over " + path + ": it holds something that none of these programs wrote. Give another name, or delete that file first");
}
inline void write(const std::string& path, const std::string& text, const std::vector<std::string>& read) {
    may_write(path, read);
    std::ofstream f(path, std::ios::binary);
    if (!f.write(text.data(), std::streamsize(text.size())).flush()) throw std::runtime_error("can't write " + path);
}
