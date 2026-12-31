// text.hpp: names as every program can read them.
#pragma once
#include <string>

// A letter of 2 to 4 bytes, by the table of the Unicode standard (3-7), stays. Bytes that are none, as in a file of an old editor, become the mark for that.
inline std::string readable(const std::string& s) {
    std::string q;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { q += s[i]; continue; }
        const auto next = [&](size_t k) { return i + k < s.size() ? (unsigned char)s[i + k] : 0u; };
        const size_t n = c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool good = n && next(1) >= (c == 0xE0 ? 0xA0u : c == 0xF0 ? 0x90u : 0x80u) && next(1) <= (c == 0xED ? 0x9Fu : c == 0xF4 ? 0x8Fu : 0xBFu);
        for (size_t k = 2; good && k < n; k++) good = (next(k) & 0xC0) == 0x80;
        if (good) { q.append(s, i, n); i += n - 1; } else q += "\xEF\xBF\xBD";
    }
    return q;
}
