// packed.hpp: many numbers in little text, for a page that holds its own data, and for a picture file. Knows neither boards nor pictures.
//
//   deflated(bytes)            as zlib writes it (RFC 1950 and 1951): what a browser, Python and a PNG file can read
//   inflated(bytes)            and back. What isn't that is refused
//   packed(numbers)            16-bit numbers, each as its difference to the one before: first the low bytes, then the high ones, deflated, as base64
//   unpacked(text)             and back
//   packed_bytes(numbers)      the same for 8-bit numbers, which stay as they are
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace deflate {

// What a length or a distance is written as: a code, and so many more bits
struct Step { int from, more; };
inline constexpr std::array<Step, 29> kLength{{{3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}, {8, 0}, {9, 0}, {10, 0}, {11, 1}, {13, 1}, {15, 1}, {17, 1}, {19, 2}, {23, 2}, {27, 2}, {31, 2}, {35, 3}, {43, 3}, {51, 3}, {59, 3}, {67, 4}, {83, 4}, {99, 4}, {115, 4}, {131, 5}, {163, 5}, {195, 5}, {227, 5}, {258, 0}}};
inline constexpr std::array<Step, 30> kAway{{{1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 1}, {7, 1}, {9, 2}, {13, 2}, {17, 3}, {25, 3}, {33, 4}, {49, 4}, {65, 5}, {97, 5}, {129, 6}, {193, 6}, {257, 7}, {385, 7}, {513, 8}, {769, 8}, {1025, 9}, {1537, 9}, {2049, 10}, {3073, 10}, {4097, 11}, {6145, 11}, {8193, 12}, {12289, 12}, {16385, 13}, {24577, 13}}};
inline constexpr std::array<int, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
template <size_t n> int code_of(const std::array<Step, n>& steps, int v) { int k = int(n) - 1; while (steps[size_t(k)].from > v) k--; return k; }

// How many bits each symbol gets (Huffman), none more than `most`. At least two of them get some, for every reader takes that
inline std::vector<int> lengths(std::vector<uint64_t> often, int most) {
    for (size_t i = 0, have = size_t(std::count_if(often.begin(), often.end(), [](uint64_t n) { return n > 0; })); have < 2; i++) if (!often[i]) { often[i] = 1; have++; }
    struct Node { uint64_t often; int left, right; };
    std::vector<Node> node;
    std::vector<int> symbol;  // of each leaf
    for (size_t i = 0; i < often.size(); i++) if (often[i]) symbol.push_back(int(i));
    std::stable_sort(symbol.begin(), symbol.end(), [&](int a, int b) { return often[size_t(a)] < often[size_t(b)]; });
    for (int s : symbol) node.push_back({often[size_t(s)], -1, -1});
    const size_t leaves = node.size();
    size_t leaf = 0, joined = leaves;  // both lines are sorted: the rarest is at the head of one of them
    const auto rarest = [&] { return int(joined >= node.size() || (leaf < leaves && node[leaf].often <= node[joined].often) ? leaf++ : joined++); };
    for (size_t i = 1; i < leaves; i++) { const int a = rarest(), b = rarest(); node.push_back({node[size_t(a)].often + node[size_t(b)].often, a, b}); }
    std::vector<int> deep(node.size(), 0), count(64, 0);
    for (size_t i = node.size(); i-- > leaves;) deep[size_t(node[i].left)] = deep[size_t(node[i].right)] = deep[i] + 1;
    for (size_t i = 0; i < leaves; i++) count[size_t(std::min(deep[i], most))]++;
    // Those that were too long were cut to `most`: others get longer until all fit again
    uint64_t room = 0;
    for (int l = 1; l <= most; l++) room += uint64_t(count[size_t(l)]) << (most - l);
    for (; room > uint64_t(1) << most; room--) {
        count[size_t(most)]--;
        int l = most - 1;
        while (!count[size_t(l)]) l--;
        count[size_t(l)]--; count[size_t(l) + 1] += 2;
    }
    std::vector<int> out(often.size(), 0);
    size_t next = 0;
    for (int l = most; l > 0; l--) for (int k = 0; k < count[size_t(l)]; k++) out[size_t(symbol[next++])] = l;
    return out;
}
inline std::vector<uint32_t> codes(const std::vector<int>& length) {  // as the standard numbers them
    std::array<uint32_t, 17> count{}, next{};
    for (int l : length) if (l) count[size_t(l)]++;
    for (size_t l = 1; l < 17; l++) next[l] = (next[l - 1] + (l > 1 ? count[l - 1] : 0)) << 1;
    std::vector<uint32_t> out(length.size(), 0);
    for (size_t i = 0; i < length.size(); i++) if (const int l = length[i]) { uint32_t c = next[size_t(l)]++; for (int b = 0; b < l; b++) out[i] |= (c >> b & 1) << (l - 1 - b); }
    return out;
}

class Writer {
public:
    std::string out;
    void bits(uint32_t v, int n) { held |= uint64_t(v) << many; many += n; while (many >= 8) { out += char(held & 255); held >>= 8; many -= 8; } }
    void end() { if (many) bits(0, 8 - many); }

    void all(std::string_view in) {
        constexpr int kWindow = 1 << 15, kTries = 48;
        const int n = int(in.size());
        std::vector<int> head(1 << 15, -1), before(kWindow, -1);
        const auto key = [&](int i) { return size_t((uint32_t(uint8_t(in[size_t(i)])) | uint32_t(uint8_t(in[size_t(i) + 1])) << 8 | uint32_t(uint8_t(in[size_t(i) + 2])) << 16) * 2654435761u >> 17); };
        const auto put = [&](int i) { if (i + 2 < n) { int& h = head[key(i)]; before[size_t(i & (kWindow - 1))] = h; h = i; } };
        struct Found { int length = 0, away = 0; };
        const auto look = [&](int i) {
            Found best;
            if (i + 2 >= n) return best;
            const int most = std::min(258, n - i);
            for (int k = head[key(i)], tries = kTries; k >= 0 && i - k <= kWindow - 1 && tries--; k = before[size_t(k & (kWindow - 1))]) {
                if (best.length && in[size_t(k + best.length)] != in[size_t(i + best.length)]) continue;
                int l = 0;
                while (l < most && in[size_t(k + l)] == in[size_t(i + l)]) l++;
                if (l > best.length) { best = {l, i - k}; if (l == most) break; }
            }
            return best.length >= 3 ? best : Found{};
        };
        std::vector<Found> said;  // length 0: the byte in `away`
        Found now = n ? look(0) : Found{};
        for (int i = 0; i < n;) {
            put(i);
            const Found next = now.length && now.length < 64 && i + 1 < n ? look(i + 1) : Found{};
            if (now.length && next.length <= now.length) {
                said.push_back(now);
                for (int k = 1; k < now.length; k++) put(i + k);
                i += now.length;
                if (i < n) now = look(i);
            } else {
                said.push_back({0, uint8_t(in[size_t(i)])});
                const bool looked = now.length && now.length < 64 && i + 1 < n;
                i++;
                if (i < n) now = looked ? next : look(i);
            }
            if (said.size() == 1 << 16) { block(said, i >= n); said.clear(); if (i >= n) return; }
        }
        block(said, true);
    }

private:
    uint64_t held = 0;
    int many = 0;
    template <class Said> void block(const std::vector<Said>& said, bool last) {
        std::vector<uint64_t> often(286, 0), often_away(30, 0);
        often[256] = 1;
        for (const auto& [l, a] : said) if (l) { often[size_t(257 + code_of(kLength, l))]++; often_away[size_t(code_of(kAway, a))]++; } else often[size_t(a)]++;
        const std::vector<int> length = lengths(often, 15), length_away = lengths(often_away, 15);
        const std::vector<uint32_t> code = codes(length), code_away = codes(length_away);
        // The lengths themselves are packed too: runs of zeros and of the same one
        struct Run { int code, more, bits; };
        std::vector<Run> runs;
        std::vector<int> both = length;
        both.insert(both.end(), length_away.begin(), length_away.end());
        for (size_t i = 0; i < both.size();) {
            size_t k = i;
            while (k < both.size() && both[k] == both[i]) k++;
            size_t left = k - i;
            if (both[i] == 0) for (; left >= 3; left -= std::min<size_t>(left, 138)) { const int m = int(std::min<size_t>(left, 138)); runs.push_back(m > 10 ? Run{18, m - 11, 7} : Run{17, m - 3, 3}); }
            else { runs.push_back({both[i], 0, 0}); left--; for (; left >= 3; left -= std::min<size_t>(left, 6)) runs.push_back({16, int(std::min<size_t>(left, 6)) - 3, 2}); }
            for (; left; left--) runs.push_back({both[i], 0, 0});
            i = k;
        }
        std::vector<uint64_t> often_run(19, 0);
        for (const Run& r : runs) often_run[size_t(r.code)]++;
        const std::vector<int> length_run = lengths(often_run, 7);
        const std::vector<uint32_t> code_run = codes(length_run);
        bits(last, 1); bits(2, 2); bits(286 - 257, 5); bits(30 - 1, 5); bits(19 - 4, 4);
        for (int k : kOrder) bits(uint32_t(length_run[size_t(k)]), 3);
        for (const Run& r : runs) { bits(code_run[size_t(r.code)], length_run[size_t(r.code)]); if (r.bits) bits(uint32_t(r.more), r.bits); }
        const auto say = [&](int s) { bits(code[size_t(s)], length[size_t(s)]); };
        for (const auto& [l, a] : said) {
            if (!l) { say(a); continue; }
            const int c = code_of(kLength, l), d = code_of(kAway, a);
            say(257 + c); bits(uint32_t(l - kLength[size_t(c)].from), kLength[size_t(c)].more);
            bits(code_away[size_t(d)], length_away[size_t(d)]); bits(uint32_t(a - kAway[size_t(d)].from), kAway[size_t(d)].more);
        }
        say(256);
    }
};

inline uint32_t sum(std::string_view s) {  // Adler-32
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < s.size();) { for (const size_t end = std::min(i + 5552, s.size()); i < end; i++) { a += uint8_t(s[i]); b += a; } a %= 65521; b %= 65521; }
    return b << 16 | a;
}

class Reader {
public:
    explicit Reader(std::string_view from) : in(from) {}
    std::string out;
    void all() {
        if (in.size() < 6 || (in[0] & 15) != 8 || (uint32_t(uint8_t(in[0])) * 256 + uint8_t(in[1])) % 31 || in[1] & 32) bad();
        at = 2;
        for (bool last = false; !last;) {
            last = bits(1);
            const uint32_t kind = bits(2);
            if (kind == 0) stored();
            else if (kind == 1) {
                std::vector<int> length(288, 8);
                for (size_t i = 144; i < 280; i++) length[i] = i < 256 ? 9 : 7;
                block(Tree(length), Tree(std::vector<int>(30, 5)));
            } else if (kind == 2) {
                const size_t n = bits(5) + 257, m = bits(5) + 1, k = bits(4) + 4;
                std::vector<int> small(19, 0), both;
                for (size_t i = 0; i < k; i++) small[size_t(kOrder[i])] = int(bits(3));
                const Tree tree(small);
                while (both.size() < n + m) {
                    const int s = one(tree);
                    if (s < 16) { both.push_back(s); continue; }
                    if (s == 16 && both.empty()) bad();
                    const int what = s == 16 ? both.back() : 0;
                    for (size_t i = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7); i--;) both.push_back(what);
                }
                if (both.size() > n + m) bad();
                block(Tree({both.begin(), both.begin() + long(n)}), Tree({both.begin() + long(n), both.end()}));
            } else bad();
        }
        at -= size_t(many / 8);  // whole bytes that were taken too many
        if (at + 4 > in.size()) bad();
        uint32_t want = 0;
        for (int i = 0; i < 4; i++) want = want << 8 | uint8_t(in[at + size_t(i)]);
        if (want != sum(out)) bad();
    }

private:
    struct Tree {
        std::array<int, 17> count{};
        std::vector<int> symbol;
        explicit Tree(const std::vector<int>& length) {
            for (int l : length) count[size_t(l)]++;
            count[0] = 0;
            std::array<int, 18> from{};
            for (size_t l = 1; l < 17; l++) from[l + 1] = from[l] + count[l];
            symbol.resize(size_t(from[17]));
            for (size_t i = 0; i < length.size(); i++) if (length[i]) symbol[size_t(from[size_t(length[i])]++)] = int(i);
        }
    };
    std::string_view in;
    size_t at = 0;
    uint64_t held = 0;
    int many = 0;
    [[noreturn]] static void bad() { throw std::runtime_error("packed numbers that can't be read: the file was cut off or changed"); }
    uint32_t bits(int n) {
        while (many < n) { if (at >= in.size()) bad(); held |= uint64_t(uint8_t(in[at++])) << many; many += 8; }
        const uint32_t v = uint32_t(held & ((uint64_t(1) << n) - 1));
        held >>= n; many -= n;
        return v;
    }
    int one(const Tree& t) {
        int code = 0, first = 0, index = 0;
        for (size_t l = 1; l < 17; l++) {
            code |= int(bits(1));
            if (code - first < t.count[l]) return t.symbol[size_t(index + code - first)];
            index += t.count[l]; first = (first + t.count[l]) << 1; code <<= 1;
        }
        bad();
    }
    void stored() {
        at -= size_t(many / 8); held = 0; many = 0;
        if (at + 4 > in.size()) bad();
        const size_t n = uint8_t(in[at]) | size_t(uint8_t(in[at + 1])) << 8;
        at += 4;
        if (at + n > in.size()) bad();
        out.append(in.substr(at, n)); at += n;
    }
    void block(const Tree& tree, const Tree& away) {
        for (;;) {
            const int s = one(tree);
            if (s < 256) { out += char(s); continue; }
            if (s == 256) return;
            if (s > 285) bad();
            const Step l = kLength[size_t(s - 257)];
            const int n = l.from + int(bits(l.more)), d = one(away);
            if (d > 29) bad();
            const size_t back = size_t(kAway[size_t(d)].from) + bits(kAway[size_t(d)].more);
            if (back > out.size()) bad();
            for (int i = 0; i < n; i++) out += out[out.size() - back];
        }
    }
};

}  // namespace deflate

inline std::string deflated(std::string_view bytes) {
    deflate::Writer w;
    w.out = "\x78\x9c";
    w.all(bytes);
    w.end();
    const uint32_t s = deflate::sum(bytes);
    for (int i = 24; i >= 0; i -= 8) w.out += char(s >> i & 255);
    return std::move(w.out);
}
inline std::string inflated(std::string_view bytes) { deflate::Reader r(bytes); r.all(); return std::move(r.out); }

inline constexpr std::string_view k64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
inline std::string base64(std::string_view bytes) {
    std::string out;
    out.reserve(bytes.size() * 4 / 3 + 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const auto at = [&](size_t k) { return i + k < bytes.size() ? uint32_t(uint8_t(bytes[i + k])) : 0u; };
        const uint32_t x = at(0) << 16 | at(1) << 8 | at(2);
        out += k64[x >> 18]; out += k64[x >> 12 & 63]; out += i + 1 < bytes.size() ? k64[x >> 6 & 63] : '='; out += i + 2 < bytes.size() ? k64[x & 63] : '=';
    }
    return out;
}
inline std::string from_base64(std::string_view text) {
    std::array<int8_t, 256> of;
    of.fill(-1);
    for (size_t i = 0; i < 64; i++) of[uint8_t(k64[i])] = int8_t(i);
    std::string out;
    uint32_t held = 0;
    int many = 0;
    for (char c : text) {
        if (c == '=') break;
        if (of[uint8_t(c)] < 0) throw std::runtime_error("packed numbers that can't be read: the file was changed");
        held = held << 6 | uint32_t(of[uint8_t(c)]); many += 6;
        if (many >= 8) { many -= 8; out += char(held >> many & 255); }
    }
    return out;
}

// Neighbours are nearly alike, so their differences are small: 0, -1, 1, -2, 2 ... become 0, 1, 2, 3, 4 ..., and most high bytes are 0
inline std::string packed(const std::vector<uint16_t>& v) {
    std::string bytes(2 * v.size(), '\0');
    uint16_t before = 0;
    for (size_t i = 0; i < v.size(); i++) {
        const int16_t d = int16_t(uint16_t(v[i] - before));
        const uint16_t z = uint16_t(uint16_t(d) << 1 ^ uint16_t(d >> 15));
        bytes[i] = char(z & 255); bytes[v.size() + i] = char(z >> 8);
        before = v[i];
    }
    return base64(deflated(bytes));
}
inline std::vector<uint16_t> unpacked(std::string_view text) {
    const std::string bytes = inflated(from_base64(text));
    std::vector<uint16_t> v(bytes.size() / 2);
    uint16_t before = 0;
    for (size_t i = 0; i < v.size(); i++) {
        const uint16_t z = uint16_t(uint8_t(bytes[i]) | uint8_t(bytes[v.size() + i]) << 8);
        v[i] = before = uint16_t(before + (z >> 1 ^ uint16_t(-(z & 1))));
    }
    return v;
}
inline std::string packed_bytes(const std::vector<uint8_t>& v) { return base64(deflated({reinterpret_cast<const char*>(v.data()), v.size()})); }
inline std::vector<uint8_t> unpacked_bytes(std::string_view text) { const std::string b = inflated(from_base64(text)); return {b.begin(), b.end()}; }
