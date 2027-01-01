// facts.hpp: every line that a solver says, as text for people and as JSON for programs. Written once, so the two can't differ.
//
//   Facts facts;
//   facts.add("pin").s("   ", "name", "J1.1").s("  net ", "net", "/BUS").n("  volts ", "volts", -0.0123, "%.6g").say();
//     pin   J1.1  net /BUS  volts -0.0123
//     {"fact":"pin","name":"J1.1","net":"/BUS","volts":-0.0123}
//
//   facts.screen(30, {"limit", "why", "part"});    no more lines of text than fit on a screen: one of each kind, then these kinds, in this order, and of one kind those with the highest rank().
//                                                  A line that must() be there, or a note that says that something isn't in this answer, comes before all of them and is never left out
//   facts.out();                                   says them, in the order in which they came, and how many it kept back. JSON has all of them
#pragma once
#include "text.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include <set>

inline std::string in_quotes(const std::string& s) {
    std::string q = "\"";
    for (unsigned char c : readable(s)) {
        if (c == '"' || c == '\\') { q += '\\'; q += char(c); }
        else if (c < 0x20 || c == '<') { char t[8]; snprintf(t, sizeof t, "\\u%04x", c); q += t; }  // < too: a page can hold it as it is
        else q += char(c);
    }
    return q + '"';
}
inline std::string printed(const char* format, double v) { char t[64]; snprintf(t, sizeof t, format, v); return t; }

// A format with the fewest digits, `least` or more, that prints this number unlike each of these that differs from it: 1e+06, and 1.0001e+06 beside it
inline std::string apart_from(const std::vector<double>& all, double v, int least = 4) {
    char format[8];
    for (int digits = least;; digits++) {
        snprintf(format, sizeof format, "%%.%dg", digits);
        const std::string as = printed(format, v);
        if (digits >= 17 || strtod(as.c_str(), nullptr) == v || std::none_of(all.begin(), all.end(), [&](double u) { return u != v && printed(format, u) == as; })) return format;
    }
}

class Facts {
public:
    std::vector<std::string> all;  // as JSON
    class Fact {
    public:
        Fact(Facts& to, const char* kind) : facts(to), kind(kind), line(kind), json("{\"fact\":" + in_quotes(kind)) {}
        Fact& s(const std::string& before, const char* key, const std::string& v) { line += before + v; if (*key) json += ",\"" + std::string(key) + "\":" + in_quotes(v); return *this; }
        Fact& n(const std::string& before, const char* key, double v, const char* format = "%g") {
            const std::string t = printed(format, v);
            last = v; digits = format[1] == '.' ? atoi(format + 2) : 6;
            if (!std::isnan(v)) line += before + t;
            json += ",\"" + std::string(key) + "\":" + (std::isfinite(v) ? t : "null");
            return *this;
        }
        // How far off the figure before this can be. Rounded up, and with what was lost when that figure was rounded. 0 only if it was given.
        Fact& off(const char* key, double v) {
            const auto last_digit = [](double x, int kept) { return x != 0 && std::isfinite(x) ? std::pow(10, std::floor(std::log10(std::abs(x))) - kept + 1) : 0.0; };
            if (v > 0 && std::isfinite(v)) { v += last_digit(last, digits) / 2; const double step = last_digit(v, 2); v = std::ceil(v / step - 1e-6) * step; }
            return n("  off by at most ", key, v, "%.2g");
        }
        Fact& only(const char* key, const std::string& value) { json += ",\"" + std::string(key) + "\":" + value; return *this; }  // for programs, as JSON
        Fact& text(const std::string& t) { line += t; return *this; }                                                    // for people
        Fact& rank(double v) { weight = v; return *this; }  // which of its kind matter most
        Fact& must() { kept_in = true; return *this; }      // whether the rest can be trusted: on a screen before all else, and never cut
        void say() { facts.say(line, kind, weight, kept_in); facts.all.push_back(json + "}"); }
    private:
        Facts& facts;
        const std::string kind;
        std::string line, json;
        double weight = 0;
        bool kept_in = false;
        double last = 0;  // the figure before, and its digits
        int digits = 6;
    };
    Fact add(const char* kind) { return {*this, kind}; }
    void screen(size_t lines, std::vector<std::string> first) { most = lines; order = std::move(first); }
    void out() {
        std::vector<size_t> turn(kept.size());
        for (size_t i = 0; i < turn.size(); i++) turn[i] = i;
        if (kept.size() > most) {
            const auto place = [&](const std::string& kind) { return std::find(order.begin(), order.end(), kind) - order.begin(); };
            std::stable_sort(turn.begin(), turn.end(), [&](size_t a, size_t b) { const auto x = place(kept[a].kind), y = place(kept[b].kind); return x != y ? x < y : kept[a].weight > kept[b].weight; });
            // What says whether the rest can be trusted, all of it. Then one line of each kind, so that none pushes out all others. Then by the order
            std::vector<size_t> chosen;
            std::vector<char> in(kept.size(), 0);
            std::set<std::string> had;
            const auto take = [&](size_t i) { if (!in[i]) { in[i] = 1; chosen.push_back(i); } };
            for (size_t i : turn) if (kept[i].must) take(i);
            for (size_t i : turn) if (chosen.size() < most - 1 && !kept[i].must && had.insert(kept[i].kind).second) take(i);
            for (size_t i : turn) if (chosen.size() < most - 1) take(i);
            turn = std::move(chosen);
            std::sort(turn.begin(), turn.end());
        }
        std::stable_partition(turn.begin(), turn.end(), [&](size_t i) { return kept[i].must; });
        for (size_t i : turn) puts(kept[i].line.c_str());
        if (kept.size() > turn.size()) printf("more  %zu lines: --all says them, --answer a.json has them for a program\n", kept.size() - turn.size());
        kept.clear();
    }
private:
    struct Line { std::string line, kind; double weight; bool must; };
    void say(const std::string& line, const std::string& kind, double weight, bool must) {
        if (most) kept.push_back({line, kind, weight, must || (kind == "note" && line.find("isn't in this answer") != std::string::npos)});
        else puts(line.c_str());
    }
    size_t most = 0;  // 0: all of them, as they come
    std::vector<std::string> order;
    std::vector<Line> kept;
};
