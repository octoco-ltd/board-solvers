// text.hpp: names as every program can read them.
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

inline std::string printed(const char* format, double v) { char t[64]; snprintf(t, sizeof t, format, v); return t; }

namespace told {  // numbers on a picture: three digits are enough there, the facts have them all
inline std::string plain(double v) {
    const double a = std::abs(v);
    if (!(a > 0)) return "0";
    std::string t = a >= 100 ? printed("%.0f", v) : a >= 1 ? printed("%#.3g", v) : printed("%.3g", v);
    if (t.back() == '.') t.pop_back();
    return t;
}
inline std::string with(double v, const char* unit) {
    if (!std::isfinite(v)) return "unknown";
    if (v == 0) return std::string("0 ") + unit;
    constexpr std::array<const char*, 9> kBy{"f", "p", "n", "µ", "m", "", "k", "M", "G"};
    int e = std::clamp(int(std::floor(std::log10(std::abs(v)) / 3 + 1e-9)), -5, 3);
    if (std::abs(v) / std::pow(1000., e) >= 999.5 && e < 3) e++;
    return plain(v / std::pow(1000., e)) + " " + kBy[size_t(e + 5)] + unit;
}
}  // namespace told

// By the numbers in them: U2 before U10
inline bool counts_before(const std::string& a, const std::string& b) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            size_t k = i, l = j;
            while (k < a.size() && digit(a[k])) k++;
            while (l < b.size() && digit(b[l])) l++;
            const auto bare = [](std::string t) { t.erase(0, std::min(t.find_first_not_of('0'), t.size())); return t; };
            const std::string x = bare(a.substr(i, k - i)), y = bare(b.substr(j, l - j));
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            i = k; j = l;
        } else { if (a[i] != b[j]) return a[i] < b[j]; i++; j++; }
    }
    return a.size() - i < b.size() - j;
}
// How many letters have to change to make the one the other, capitals or not
inline size_t apart(const std::string& a, const std::string& b) {
    const auto low = [](char c) { return std::tolower((unsigned char)c); };
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) row[j] = j;
    for (size_t i = 1; i <= a.size(); i++) {
        size_t slant = std::exchange(row[0], i);
        for (size_t j = 1; j <= b.size(); j++) slant = std::exchange(row[j], std::min({row[j] + 1, row[j - 1] + 1, slant + (low(a[i - 1]) != low(b[j - 1]))}));
    }
    return row[b.size()];
}
// "1, 2, 3 and 45 more": so many of them at most
inline std::string some_of(const std::vector<std::string>& all, size_t most = 12) {
    std::string t;
    const size_t n = all.size() > most ? most : all.size();
    for (size_t i = 0; i < n; i++) t += (i ? ", " : "") + all[i];
    return t + (all.size() > n ? " and " + std::to_string(all.size() - n) + " more" : "");
}
// Those that are most like a name that isn't there: what somebody meant may be among them
inline std::vector<std::string> like(const std::string& name, std::vector<std::string> all, size_t most = 8) {
    std::sort(all.begin(), all.end(), counts_before);
    all.erase(std::unique(all.begin(), all.end()), all.end());
    std::vector<std::pair<size_t, size_t>> by;
    for (size_t i = 0; i < all.size(); i++) by.push_back({all[i].find(name) != std::string::npos ? 1 : 2 * apart(name, all[i]), i});
    std::stable_sort(by.begin(), by.end());
    std::vector<std::string> best;
    for (size_t i = 0; i < std::min(most, by.size()); i++) best.push_back(all[by[i].second]);
    return best;
}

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
