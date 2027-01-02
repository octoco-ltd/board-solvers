// colours.hpp: the colours of the pictures, for the page and the stills alike. Each scale gets lighter all the way, so it can be read without seeing its hue, and the two differ in hue, so nobody takes
// the one for the other: what flows glows like copper does, and volts are blue.
#pragma once
#include "text.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

struct Colour { double r, g, b; };  // 0 to 1, as they are written in a file (sRGB)
constexpr Colour colour(int hex) { return {(hex >> 16 & 255) / 255., (hex >> 8 & 255) / 255., (hex & 255) / 255.}; }

using Scale = std::array<Colour, 7>;
inline constexpr Scale kFlows{colour(0x35160f), colour(0x6a2413), colour(0xa53b16), colour(0xdb5f1d), colour(0xfa9438), colour(0xffcb78), colour(0xfff6dd)};
inline constexpr Scale kVolts{colour(0x12233f), colour(0x1a3f6d), colour(0x2364a3), colour(0x328fd0), colour(0x5fbce6), colour(0xa5e1f0), colour(0xf2fffb)};
inline constexpr Colour kGround = colour(0x06080c), kInk = colour(0xf3f5f7), kInkToo = colour(0x98a2af), kBad = colour(0xff4b55), kUnsure = colour(0xffb938), kBetter = colour(0x5df0b0);

inline Colour mixed(Colour a, Colour b, double t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline Colour on(const Scale& s, double t) { const double x = std::clamp(t, 0., 1.) * 6; const int i = std::min(5, int(x)); return mixed(s[size_t(i)], s[size_t(i) + 1], x - i); }
inline std::string hex(Colour c) { char t[8]; std::snprintf(t, sizeof t, "#%02x%02x%02x", int(std::lround(c.r * 255)), int(std::lround(c.g * 255)), int(std::lround(c.b * 255))); return t; }
inline std::string colours_json() {
    std::string out = "{";
    for (const auto& [name, scale] : {std::pair{"amps", &kFlows}, std::pair{"volts", &kVolts}}) { out += std::string("\"") + name + "\":["; for (const Colour& c : *scale) out += (&c == scale->data() ? "\"" : ",\"") + hex(c) + "\""; out += "],"; }
    for (const auto& [name, c] : {std::pair{"ground", kGround}, std::pair{"ink", kInk}, std::pair{"ink2", kInkToo}, std::pair{"bad", kBad}, std::pair{"unsure", kUnsure}, std::pair{"better", kBetter}}) out += std::string("\"") + name + "\":\"" + hex(c) + "\",";
    out.back() = '}';
    return out;
}
