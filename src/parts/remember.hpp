// remember.hpp: an answer that was worked out once isn't worked out again. For when one track of a board changes and the
// other nets don't.
//
//   Memory m("build/fan.memory");           // reads it, if it is there and was written by this same program
//   Fingerprint f; f.add(...); f.add(...);  // of everything the answer depends on, down to the last bit
//   if (const auto* was = m.find(f.key())) ... else m.put(f.key(), numbers);
//   m.save();
//
// A program that was changed in any way forgets everything: its fingerprint is a part of the file. So does a damaged file.
#pragma once
#include "tool.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifdef __APPLE__
extern "C" int _NSGetExecutablePath(char*, uint32_t*);
#endif

using Key = std::pair<uint64_t, uint64_t>;

class Fingerprint {
public:
    void add(uint64_t v) {
        a = turn((a ^ v) * 0x9e3779b97f4a7c15ull, 29) * 0xbf58476d1ce4e5b9ull;
        b = (turn(b + v * 0xc2b2ae3d27d4eb4full, 31) ^ a) * 0x94d049bb133111ebull;
    }
    void add(int v) { add(uint64_t(int64_t(v))); }
    void add(double v) { uint64_t bits; std::memcpy(&bits, &v, 8); add(bits); }
    void add(std::string_view s) {
        add(uint64_t(s.size()));
        for (size_t i = 0; i < s.size(); i += 8) { uint64_t v = 0; std::memcpy(&v, s.data() + i, std::min<size_t>(8, s.size() - i)); add(v); }
    }
    Key key() const { Fingerprint f = *this; for (int i = 0; i < 3; i++) f.add(uint64_t(i)); return {f.a, f.b}; }

private:
    static uint64_t turn(uint64_t v, int by) { return v << by | v >> (64 - by); }
    uint64_t a = 0x243f6a8885a308d3ull, b = 0x13198a2e03707344ull;
};

class Memory {
public:
    Memory() = default;  // remembers nothing
    explicit Memory(std::string file) : path(std::move(file)) {
        const std::string me = program();
        if (me.empty()) { path.clear(); return; }  // it can't tell whether it was changed
        Fingerprint f;
        f.add(std::string_view(me));
        self = f.key();
        const std::string all = bytes_of(path);
        const auto word = [&](size_t i) { uint64_t v; std::memcpy(&v, all.data() + 8 * i, 8); return v; };
        const size_t n = all.size() / 8;
        if (all.size() % 8 || n < 7 || !all.starts_with(kMemoryStart)) return;  // three words that say what it is, two of the program, and two at the end over all of it
        Fingerprint sum;
        sum.add(std::string_view(all).substr(0, 8 * (n - 2)));
        if (Key{word(3), word(4)} != self || Key{word(n - 2), word(n - 1)} != sum.key()) return;
        for (size_t i = 5; i + 3 <= n - 2;) {
            const size_t size = word(i + 2);
            if (size > n - 2 - (i + 3)) { known.clear(); return; }
            std::vector<double> v(size);
            std::memcpy(v.data(), all.data() + 8 * (i + 3), 8 * size);
            known[{word(i), word(i + 1)}] = {std::move(v), false};
            i += 3 + size;
        }
    }
    explicit operator bool() const { return !path.empty(); }
    // Safe to call from several threads. The numbers stay where they are.
    const std::vector<double>* find(Key k) {
        const std::lock_guard hold(door);
        const auto at = known.find(k);
        if (at == known.end()) return nullptr;
        at->second.used = true;
        return &at->second.numbers;
    }
    void put(Key k, std::vector<double> numbers) {
        const std::lock_guard hold(door);
        known[k] = {std::move(numbers), true};
        changed = true;
    }
    // What this run used is always kept; older answers as long as there is room, so that going back to an earlier board is quick too.
    bool save(size_t room = size_t(64) << 20) {  // false: it couldn't be written
        if (path.empty() || !changed) return true;
        std::string all = kMemoryStart;
        const auto word = [&](uint64_t v) { all.append(reinterpret_cast<const char*>(&v), 8); };
        word(self.first); word(self.second);
        for (const bool used : {true, false}) for (const auto& [k, e] : known) if (e.used == used && (used || all.size() < room)) {
            word(k.first); word(k.second); word(e.numbers.size());
            all.append(reinterpret_cast<const char*>(e.numbers.data()), 8 * e.numbers.size());
        }
        Fingerprint sum;
        sum.add(std::string_view(all));
        const Key end = sum.key();
        word(end.first); word(end.second);
        const std::string fresh = path + ".new";  // so that a run that is stopped halfway leaves no half file
        std::ofstream f(fresh, std::ios::binary);
        f.write(all.data(), std::streamsize(all.size()));
        f.close();
        if (f && !std::rename(fresh.c_str(), path.c_str())) return true;
        std::remove(fresh.c_str());
        return false;
    }

private:
    struct Entry { std::vector<double> numbers; bool used = false; };
    static std::string bytes_of(const std::string& file) {
        std::ifstream f(file, std::ios::binary | std::ios::ate);
        if (!f) return {};
        std::string s(size_t(std::max<std::streamoff>(0, f.tellg())), '\0');
        f.seekg(0);
        f.read(s.data(), std::streamsize(s.size()));
        return f ? s : std::string();
    }
    static std::string program() {
#ifdef __APPLE__
        std::string at(4096, '\0');
        uint32_t size = uint32_t(at.size());
        return _NSGetExecutablePath(at.data(), &size) ? std::string() : bytes_of(at.c_str());
#else
        return bytes_of("/proc/self/exe");
#endif
    }
    std::string path;
    Key self{};
    std::map<Key, Entry> known;
    std::mutex door;
    bool changed = false;
};
