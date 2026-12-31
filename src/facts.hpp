// facts.hpp: every line that a solver says, as text for people and as JSON for programs. Written once, so the two can't differ.
//
//   Facts facts;
//   facts.add("pin").s("   ", "name", "J1.1").s("  net ", "net", "/BUS").n("  volts ", "volts", -0.0123, "%.6g").say();
//     pin   J1.1  net /BUS  volts -0.0123
//     {"fact":"pin","name":"J1.1","net":"/BUS","volts":-0.0123}
#pragma once
#include "text.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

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

class Facts {
public:
    std::vector<std::string> all;  // as JSON
    class Fact {
    public:
        Fact(Facts& to, const char* kind) : facts(to), line(kind), json("{\"fact\":" + in_quotes(kind)) {}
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
        void say() { puts(line.c_str()); facts.all.push_back(json + "}"); }
    private:
        Facts& facts;
        std::string line, json;
        double last = 0;  // the figure before, and its digits
        int digits = 6;
    };
    Fact add(const char* kind) { return {*this, kind}; }
};
