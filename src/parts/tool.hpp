// tool.hpp: what every program does in the same way for whoever calls it, and that is mostly an agent: help in pieces, and never a word written over a board,
// or over any other file that none of our programs wrote.
#pragma once
#include "text.hpp"
#include <cctype>
#include <cmath>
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

// Where the answer goes as JSON, once that file may be written. When there is no answer, the one of the run before must not stay there: a program that reads only that file would take it for this one's
inline std::string& answer_file() { static std::string path; return path; }

// No answer, and why. What nobody can vouch for begins with "can't tell" by itself
inline int cant(const std::exception& e) {
    const std::string why = e.what();
    if (!answer_file().empty()) { std::string in_json; for (char c : readable(why)) { if (c == '"' || c == '\\') in_json += '\\'; if ((unsigned char)c >= 0x20) in_json += c; } std::ofstream(answer_file()) << "{\"facts\":[\n{\"fact\":\"missing\",\"why\":\"" << in_json << "\"}\n]}\n"; }
    fflush(stdout);
    fprintf(stderr, "%s%s\n", why.starts_with("can't tell") ? "" : "can't: ", why.c_str());
    return 1;
}

// The words behind a program's name. Each option is asked for once, and what is left are files:
//     Called to("ac", argc, argv);
//     const double certain = to.number("--certain", 1, 0.3, 20);
//     const auto files = to.rest(2, "ac board.kicad_pcb question.txt [--check]");
//     if (to.wrong()) return 2;          it has said what, and what is allowed instead
class Called {
public:
    Called(std::string program, int argc, char** argv) : name(std::move(program)), word(argv + 1, argv + argc), used(word.size(), 0) {}
    bool flag(const std::string& option) { bool there = false; for (size_t i = 0; i < word.size(); i++) if (!used[i] && word[i] == option) used[i] = there = true; known.push_back(option); return there; }
    std::string text(const std::string& option, const char* what) { const std::vector<std::string> all = several(option, what, 1); return all.empty() ? "" : all.back(); }
    double number(const std::string& option, double without, double from, double to, bool whole = false) {
        const std::string range = (whole ? "a whole number from " : "a number from ") + printed("%g", from) + " to " + printed("%g", to);
        const std::vector<std::string> all = several(option, range.c_str(), 1);
        return all.empty() ? without : number_in(option, all.back(), range, from, to, whole);
    }
    double number_in(const std::string& option, const std::string& w, const std::string& range, double from, double to, bool whole) {
        char* end;
        const double v = strtod(w.c_str(), &end);
        if (end == w.c_str() || *end || !(v >= from && v <= to) || (whole && v != std::floor(v))) { say(option + " takes " + range + ", not " + w); return from; }
        return v;
    }
    // Another option isn't a value: "--answer --all" would write a file of that name
    std::vector<std::string> several(const std::string& option, const char* what, size_t most = size_t(-1)) {
        known.push_back(option);
        std::vector<std::string> all;
        for (size_t i = 0; i < word.size(); i++) if (!used[i] && word[i] == option) {
            used[i] = 1;
            size_t n = 0;
            while (n < most && i + 1 < word.size() && !word[i + 1].starts_with("--")) { all.push_back(word[++i]); used[i] = 1; n++; }
            if (!n) say(option + " needs " + what + " behind it");
        }
        return all;
    }
    std::vector<std::string> rest(size_t many, const std::string& usage) {  // after all options
        std::vector<std::string> files;
        for (size_t i = 0; i < word.size(); i++) if (!used[i]) {
            if (word[i].starts_with("--")) say("there is no option " + word[i] + ". Nearest to that: " + some_of(like(word[i], known, 4)));
            else files.push_back(word[i]);
        }
        if (!bad && files.size() != many) say(std::to_string(many) + (many == 1 ? " file is" : " files are") + " needed, and " + (files.empty() ? "none" : std::to_string(files.size())) + (files.size() == 1 ? " is" : " are") + " given" + (files.size() > many ? ": " + some_of(files) : ""));
        if (bad) fprintf(stderr, "%s: %s --help says all of it\n", usage.c_str(), name.c_str());
        return files;
    }
    void say(const std::string& what) { bad = true; fprintf(stderr, "%s: %s\n", name.c_str(), what.c_str()); }
    bool wrong() const { return bad; }
private:
    const std::string name;
    const std::vector<std::string> word;
    std::vector<char> used;
    std::vector<std::string> known;
    bool bad = false;
};

// The first file that two of these outputs name, however its path is written: the second would write over the first. Empty names stand for no output
inline std::string written_twice(const std::vector<std::string>& outputs) {
    namespace fs = std::filesystem;
    std::error_code none;
    const auto whole = [&](const std::string& path) { return fs::weakly_canonical(fs::absolute(path, none), none); };
    for (size_t i = 0; i < outputs.size(); i++) for (size_t j = 0; j < i; j++) if (!outputs[i].empty() && !outputs[j].empty() && (whole(outputs[i]) == whole(outputs[j]) || fs::equivalent(outputs[i], outputs[j], none))) return outputs[i];
    return "";
}

inline constexpr const char* kMemoryStart = "board-solvers memory v1\n";  // 24 bytes: how a memory of ours begins (remember.hpp)
inline constexpr const char* kStillMark = "board-solvers still";              // what a PNG file of ours says of itself (image.hpp)

// Is there nothing to lose in this file: it is empty, or it begins as one of our programs writes: an answer as JSON, the page of a picture, a still of it, a network for SPICE or a memory
inline bool ours(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string start(1 << 15, '\0');  // names of boards and questions come before what tells an answer
    f.read(start.data(), std::streamsize(start.size()));
    start.resize(size_t(f.gcount()));
    const auto has = [&](const char* words) { return start.find(words) != std::string::npos; };
    return start.empty() || (start.starts_with("{\"board\":\"") && has("\"states\":[")) || start.starts_with("{\"facts\":[\n{\"fact\":\"") || (start.starts_with("{\"before\":\"") && has("\"facts\":[")) ||
           (start.starts_with("<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1") && start.substr(0, 200).find("\">\n<title>Copper</title>\n") != std::string::npos) ||  // page.hpp
           (start.starts_with("\x89PNG\r\n\x1a\n") && start.substr(0, 100).find(kStillMark) != std::string::npos) || start.starts_with("* The copper between ") || start.starts_with(kMemoryStart);  // the first: network.hpp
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
