// image.hpp: a picture in memory: points with colours, what is drawn on them in the plane, and how it becomes a PNG file. Knows nothing of boards.
//
//   Image all(2400, 1350);
//   all.line(a, b, wide, colour, alpha); all.ring(at, r, wide, ...); all.pill(at, wide, tall, ...)      with smooth edges, in points
//   write(path, png(all), ...)
#pragma once
#include "../parts/board.hpp"
#include "../parts/colours.hpp"
#include "../parts/packed.hpp"
#include "../parts/threads.hpp"
#include <array>

struct Image {
    struct Point { float r = 0, g = 0, b = 0, a = 0; };  // its colour is already multiplied by a: how much of what lies behind it covers
    int wide, tall;
    std::vector<Point> at;
    Image(int w, int h) : wide(w), tall(h), at(size_t(w) * size_t(h)) {}
    Point& operator()(int x, int y) { return at[size_t(y) * size_t(wide) + size_t(x)]; }
    const Point& operator()(int x, int y) const { return at[size_t(y) * size_t(wide) + size_t(x)]; }

    static void over(Point& p, Colour c, double alpha) {
        const float a = float(std::clamp(alpha, 0., 1.)), rest = 1 - a;
        p = {p.r * rest + float(c.r) * a, p.g * rest + float(c.g) * a, p.b * rest + float(c.b) * a, p.a * rest + a};
    }
    // Every point of this box that `cover` says how much of is covered, 0 to 1
    template <class Cover> void fill(double left, double top, double right, double bottom, Colour c, double alpha, const Cover& cover) {
        for (int y = std::max(0, int(std::floor(top))); y < std::min(tall, int(std::ceil(bottom)) + 1); y++)
            for (int x = std::max(0, int(std::floor(left))); x < std::min(wide, int(std::ceil(right)) + 1); x++)
                if (const double k = std::clamp(cover(x + 0.5, y + 0.5), 0., 1.); k > 0) over((*this)(x, y), c, alpha * k);
    }
    void line(Vec a, Vec b, double w, Colour c, double alpha = 1, double dash = 0) {
        const double r = w / 2, whole = std::max(1e-9, length(b - a));
        const Vec d = (b - a) * (1 / whole);
        fill(std::min(a.x, b.x) - r - 1, std::min(a.y, b.y) - r - 1, std::max(a.x, b.x) + r + 1, std::max(a.y, b.y) + r + 1, c, alpha, [&](double x, double y) {
            const Vec v = Vec{x, y} - a;
            const double along = v.x * d.x + v.y * d.y, off = std::abs(v.y * d.x - v.x * d.y);
            if (dash > 0 && std::fmod(along, 2 * dash) > dash) return 0.;
            return std::min(std::clamp(r + 0.5 - off, 0., std::min(1., w)), std::clamp(std::min(along, whole - along) + 0.5, 0., 1.));
        });
    }
    void ring(Vec m, double r, double w, Colour c, double alpha = 1) {
        fill(m.x - r - w, m.y - r - w, m.x + r + w, m.y + r + w, c, alpha, [&](double x, double y) { return w / 2 + 0.5 - std::abs(length(Vec{x, y} - m) - r); });
    }
    // A box with corners as round as `r`, its middle at m. edge: only its border, so wide
    void pill(Vec m, double w, double h, double r, Colour c, double alpha = 1, double edge = 0) {
        fill(m.x - w / 2 - 2 - edge, m.y - h / 2 - 2 - edge, m.x + w / 2 + 2 + edge, m.y + h / 2 + 2 + edge, c, alpha, [&](double x, double y) {
            const double a = std::abs(x - m.x) - w / 2 + r, b = std::abs(y - m.y) - h / 2 + r, out = std::hypot(std::max(a, 0.), std::max(b, 0.)) + std::min(std::max(a, b), 0.) - r;
            return edge > 0 ? edge / 2 + 0.5 - std::abs(out) : 0.5 - out;
        });
    }
};

// As the PNG standard has it, each row as its difference to what lies left of it, above it or both, whichever leaves the least. `note`: a line of text in the file, by which our programs know their own
inline std::string png(const Image& all, const std::string& note, const Team& team) {
    const size_t row = size_t(all.wide) * 3;
    std::vector<uint8_t> plain(row * size_t(all.tall));
    team.split(all.tall, 16, [&](int64_t from, int64_t to) {
        for (int64_t i = from * all.wide; i < to * all.wide; i++) { const Image::Point& p = all.at[size_t(i)]; const float c[3] = {p.r, p.g, p.b}; for (size_t k = 0; k < 3; k++) plain[size_t(i) * 3 + k] = uint8_t(std::lround(std::clamp(c[k], 0.f, 1.f) * 255)); }
    });
    std::string rows((row + 1) * size_t(all.tall), '\0');
    team.split(all.tall, 16, [&](int64_t from, int64_t to) {
        std::array<std::vector<uint8_t>, 5> as;
        for (auto& v : as) v.resize(row);
        for (int64_t y = from; y < to; y++) {
            const uint8_t* const now = &plain[size_t(y) * row];
            int best = 0;
            uint64_t least = ~uint64_t(0);
            for (int kind = 0; kind < 5; kind++) {
                uint64_t much = 0;
                for (size_t i = 0; i < row; i++) {
                    const int a = i >= 3 ? now[i - 3] : 0, b = y ? now[i - row] : 0, c = y && i >= 3 ? now[i - row - 3] : 0, p = a + b - c, da = std::abs(p - a), db = std::abs(p - b), dc = std::abs(p - c);
                    const int guess = kind == 0 ? 0 : kind == 1 ? a : kind == 2 ? b : kind == 3 ? (a + b) / 2 : da <= db && da <= dc ? a : db <= dc ? b : c;
                    const uint8_t v = as[size_t(kind)][i] = uint8_t(now[i] - guess);
                    much += v < 128 ? v : 256u - v;
                }
                if (much < least) { least = much; best = kind; }
            }
            rows[size_t(y) * (row + 1)] = char(best);
            std::copy(as[size_t(best)].begin(), as[size_t(best)].end(), rows.begin() + ptrdiff_t(size_t(y) * (row + 1) + 1));
        }
    });
    static const std::array<uint32_t, 256> kSums = [] { std::array<uint32_t, 256> t{}; for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } return t; }();
    const auto four = [](uint32_t v) { return std::string{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    std::string out = "\x89PNG\r\n\x1a\n";
    const auto piece = [&](const std::string& kind, const std::string& data) {
        uint32_t sum = 0xFFFFFFFFu;
        for (const std::string* s : {&kind, &data}) for (char c : *s) sum = kSums[(sum ^ uint8_t(c)) & 255] ^ (sum >> 8);
        out += four(uint32_t(data.size())) + kind + data + four(~sum);
    };
    piece("IHDR", four(uint32_t(all.wide)) + four(uint32_t(all.tall)) + std::string("\x08\x02\x00\x00\x00", 5));
    piece("tEXt", std::string("Software") + '\0' + note);
    piece("IDAT", deflated(rows));
    piece("IEND", "");
    return out;
}
