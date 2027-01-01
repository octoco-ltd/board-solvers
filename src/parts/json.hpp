// json.hpp: reads the answers that our programs write (facts.hpp). Small, and strict: what isn't JSON is refused with its place.
#pragma once
#include <cmath>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct Json {
    enum Kind { nothing, yes_or_no, number, text, list, object } kind = nothing;
    double value = 0;                    // of a number; 1 or 0 for true and false
    std::string word;
    std::vector<Json> all;               // of a list
    std::map<std::string, Json> of;      // of an object
    const Json* get(const std::string& key) const { const auto f = of.find(key); return f == of.end() ? nullptr : &f->second; }
    std::string str(const std::string& key) const { const Json* j = get(key); return j && j->kind == text ? j->word : ""; }
    double num(const std::string& key, double without = NAN) const { const Json* j = get(key); return j && j->kind == number ? j->value : without; }

    static Json read(const std::string& s) { size_t at = 0; Json j = one(s, at, 0); space(s, at); if (at != s.size()) bad(s, at); return j; }
private:
    [[noreturn]] static void bad(const std::string& s, size_t at) { throw std::runtime_error("no JSON at character " + std::to_string(at) + ": " + s.substr(at, 20)); }
    static void space(const std::string& s, size_t& at) { while (at < s.size() && (s[at] == ' ' || s[at] == '\n' || s[at] == '\t' || s[at] == '\r')) at++; }
    static std::string quoted(const std::string& s, size_t& at) {
        std::string out;
        for (at++; at < s.size() && s[at] != '"'; at++) {
            if (s[at] != '\\') { out += s[at]; continue; }
            if (++at >= s.size()) bad(s, at);
            const char c = s[at];
            if (c == 'u') {
                const std::string four = s.substr(at + 1, 4);
                char* end;
                const long u = strtol(four.c_str(), &end, 16);
                if (four.size() < 4 || *end) bad(s, at);
                if (u < 0x80) out += char(u); else if (u < 0x800) { out += char(0xc0 | u >> 6); out += char(0x80 | (u & 63)); } else { out += char(0xe0 | u >> 12); out += char(0x80 | (u >> 6 & 63)); out += char(0x80 | (u & 63)); }
                at += 4;
            } else out += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
        }
        if (at >= s.size()) bad(s, at);
        at++;
        return out;
    }
    static Json one(const std::string& s, size_t& at, int deep) {
        space(s, at);
        if (at >= s.size() || deep > 60) bad(s, at);
        Json j;
        if (s[at] == '"') { j.kind = text; j.word = quoted(s, at); return j; }
        if (s[at] == '{' || s[at] == '[') {
            const char close = s[at] == '{' ? '}' : ']';
            j.kind = close == '}' ? object : list;
            at++; space(s, at);
            if (at < s.size() && s[at] == close) { at++; return j; }
            for (;;) {
                space(s, at);
                if (j.kind == object) {
                    if (at >= s.size() || s[at] != '"') bad(s, at);
                    const std::string key = quoted(s, at);
                    space(s, at);
                    if (at >= s.size() || s[at++] != ':') bad(s, at - 1);
                    j.of[key] = one(s, at, deep + 1);
                } else j.all.push_back(one(s, at, deep + 1));
                space(s, at);
                if (at < s.size() && s[at] == ',') { at++; continue; }
                if (at < s.size() && s[at] == close) { at++; return j; }
                bad(s, at);
            }
        }
        for (const char* w : {"null", "true", "false"}) if (!s.compare(at, std::string(w).size(), w)) { at += std::string(w).size(); j.kind = *w == 'n' ? nothing : yes_or_no; j.value = *w == 't'; return j; }
        char* end;
        j.value = strtod(s.c_str() + at, &end); j.kind = number;
        if (end == s.c_str() + at) bad(s, at);
        at = size_t(end - s.c_str());
        return j;
    }
};
