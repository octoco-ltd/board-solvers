// letters.hpp: text in a picture, from a TrueType file: the outline of each letter, filled by how much of each point it covers. Reads what fonts of our own have (tools/font.py), no more.
//
//   Letters thin(kThin);
//   thin.wide("J3.1 gets 23.4 V", 46)                      in points
//   thin.draw(image, "J3.1 gets 23.4 V", at, 46, colour)     at: where its line begins, on the line that the letters stand on
#pragma once
#include "image.hpp"
#include <map>

class Letters {
public:
    explicit Letters(const char* base64) : f(from_base64(base64)) {
        for (int i = 0, n = two(4); i < n; i++) { const size_t at = 12 + 16 * size_t(i); table[f.substr(at, 4)] = four(at + 8); }
        for (const char* t : {"head", "hhea", "hmtx", "cmap", "loca", "glyf"}) if (!table.contains(t)) throw std::runtime_error("the letters have no " + std::string(t));
        units = two(table["head"] + 18); large = two(table["head"] + 50); full = two(table["hhea"] + 34);
        const size_t maps = table["cmap"];
        for (int i = 0, n = two(maps + 2); i < n; i++) { const size_t at = maps + four(maps + 4 + 8 * size_t(i) + 4); if (two(at) == 4) map = at; }
        if (!map) throw std::runtime_error("the letters have no map that this program reads");
    }
    double wide(const std::string& text, double size) const { double w = 0; for (int c : letters(text)) w += step(glyph(c)); return w * size / units; }
    void draw(Image& to, const std::string& text, Vec at, double size, Colour c, double alpha = 1) const {
        const double k = size / units;
        double x = at.x;
        for (int letter : letters(text)) {
            const int g = glyph(letter);
            std::vector<Line> lines;
            outline(g, {k, 0, 0, k, x, at.y}, lines, 0);
            fill(to, lines, c, alpha);
            x += step(g) * k;
        }
    }
    // The same in lines none wider than this, broken at spaces. A space that must not be broken is \xC2\xA0
    std::vector<std::string> lines(const std::string& text, double size, double most) const {
        std::vector<std::string> all{""};
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find(' ', at), text.size());
            const std::string word = text.substr(at, end - at), both = all.back().empty() ? word : all.back() + " " + word;
            if (all.back().empty() || wide(both, size) <= most) all.back() = both; else all.push_back(word);
            at = end + 1;
        }
        return all;
    }
    // As few lines as that, and about equally long: no word stands alone at the end
    std::vector<std::string> even_lines(const std::string& text, double size, double most) const {
        const size_t many = lines(text, size, most).size();
        double less = 0;
        for (int i = 0; i < 12; i++) { const double half = (less + most) / 2; (lines(text, size, half).size() > many || widest(lines(text, size, half), size) > half ? less : most) = half; }
        return lines(text, size, most);
    }
    double widest(const std::vector<std::string>& all, double size) const { double w = 0; for (const std::string& l : all) w = std::max(w, wide(l, size)); return w; }

private:
    struct Line { Vec a, b; };
    struct Turn { double xx, xy, yx, yy, x, y; Vec of(double u, double v) const { return {x + xx * u + xy * v, y - yx * u - yy * v}; } };  // fonts count upward, pictures downward
    std::string f;
    std::map<std::string, size_t> table;
    size_t map = 0;
    int units = 1000, large = 0, full = 0;

    int byte(size_t i) const { if (i >= f.size()) throw std::runtime_error("the letters end too soon"); return uint8_t(f[i]); }
    int two(size_t i) const { return byte(i) << 8 | byte(i + 1); }
    int signed_two(size_t i) const { return int16_t(two(i)); }
    size_t four(size_t i) const { return size_t(two(i)) << 16 | size_t(two(i + 2)); }
    static std::vector<int> letters(const std::string& s) {  // UTF-8, as text.hpp leaves it
        std::vector<int> all;
        for (size_t i = 0; i < s.size();) {
            const int c = uint8_t(s[i]), n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            int v = n == 1 ? c : c & (0xFF >> (n + 1));
            for (int k = 1; k < n && i + size_t(k) < s.size(); k++) v = v << 6 | (uint8_t(s[i + size_t(k)]) & 63);
            all.push_back(v == 0xA0 ? ' ' : v);
            i += size_t(n);
        }
        return all;
    }
    int glyph(int letter) const {
        const int pieces = two(map + 6) / 2;
        const size_t ends = map + 14, starts = ends + 2 * size_t(pieces) + 2, shifts = starts + 2 * size_t(pieces), ranges = shifts + 2 * size_t(pieces);
        for (int i = 0; i < pieces; i++) if (const size_t k = 2 * size_t(i); letter <= two(ends + k)) {
            if (letter < two(starts + k)) return 0;
            const int range = two(ranges + k);
            if (!range) return (letter + two(shifts + k)) & 0xFFFF;
            const int g = two(ranges + k + size_t(range) + 2 * size_t(letter - two(starts + k)));
            return g ? (g + two(shifts + k)) & 0xFFFF : 0;
        }
        return 0;
    }
    double step(int g) const { return two(table.at("hmtx") + 4 * size_t(std::min(g, full - 1))); }
    void outline(int g, const Turn& t, std::vector<Line>& lines, int deep) const {
        const size_t where = table.at("loca"), a = large ? four(where + 4 * size_t(g)) : 2 * size_t(two(where + 2 * size_t(g))), b = large ? four(where + 4 * size_t(g) + 4) : 2 * size_t(two(where + 2 * size_t(g) + 2));
        if (a == b || deep > 4) return;
        size_t at = table.at("glyf") + a;
        const int rings = signed_two(at);
        at += 10;
        if (rings < 0) {  // made of other letters, such as é
            for (int flags = 32; flags & 32;) {
                flags = two(at);
                const int of = two(at + 2);
                at += 4;
                const double x = flags & 1 ? signed_two(at) : int8_t(byte(at)), y = flags & 1 ? signed_two(at + 2) : int8_t(byte(at + 1));
                at += flags & 1 ? 4 : 2;
                double xx = 1, xy = 0, yx = 0, yy = 1;
                const auto part = [&] { const double v = signed_two(at) / 16384.; at += 2; return v; };
                if (flags & 8) xx = yy = part(); else if (flags & 64) { xx = part(); yy = part(); } else if (flags & 128) { xx = part(); yx = part(); xy = part(); yy = part(); }
                outline(of, {t.xx * xx + t.xy * yx, t.xx * xy + t.xy * yy, t.yx * xx + t.yy * yx, t.yx * xy + t.yy * yy, t.x + t.xx * x + t.xy * y, t.y - t.yx * x - t.yy * y}, lines, deep + 1);
            }
            return;
        }
        std::vector<int> ends;
        for (int i = 0; i < rings; i++, at += 2) ends.push_back(two(at));
        at += 2 + size_t(two(at));
        const size_t many = ends.empty() ? 0 : size_t(ends.back()) + 1;
        std::vector<int> flags;
        while (flags.size() < many) { const int q = byte(at++); flags.push_back(q); if (q & 8) for (int n = byte(at++); n > 0 && flags.size() < many; n--) flags.push_back(q); }
        std::vector<Vec> p(many);
        for (const auto& [shorter, same, upright] : {std::tuple{2, 16, false}, std::tuple{4, 32, true}}) {
            int v = 0;
            for (size_t i = 0; i < many; i++) {
                if (flags[i] & shorter) { const int d = byte(at++); v += flags[i] & same ? d : -d; } else if (!(flags[i] & same)) { v += signed_two(at); at += 2; }
                (upright ? p[i].y : p[i].x) = v;
            }
        }
        size_t from = 0;
        for (int end : ends) {  // rings of points on the line and of ones that it bends towards
            const size_t n = size_t(end) + 1 - from;
            const auto point = [&](size_t i) { const Vec v = p[from + i % n]; return t.of(v.x, v.y); };
            const auto on = [&](size_t i) { return (flags[from + i % n] & 1) != 0; };
            if (n > 1) {
                size_t first = 0;
                while (first < n && !on(first)) first++;
                Vec now = first < n ? point(first) : (point(0) + point(n - 1)) * 0.5;
                if (first == n) first = n - 1;
                for (size_t i = first + 1; i <= first + n; i++) {
                    if (on(i)) { lines.push_back({now, point(i)}); now = point(i); continue; }
                    const Vec bend = point(i), to = on(i + 1) ? point(i + 1) : (bend + point(i + 1)) * 0.5, start = now;
                    const int steps = std::clamp(int(std::ceil(std::sqrt(length(start - bend * 2 + to)) * 1.5)), 2, 24);
                    for (int k = 1; k <= steps; k++) { const double s = double(k) / steps; const Vec q = start * ((1 - s) * (1 - s)) + bend * (2 * s * (1 - s)) + to * (s * s); lines.push_back({now, q}); now = q; }
                    if (on(i + 1)) i++;
                }
            }
            from = size_t(end) + 1;
        }
    }
    // Each line adds, to the points of its rows, how much of them lies right of it. Summed along a row that is how much of each point lies inside
    static void fill(Image& to, const std::vector<Line>& lines, Colour c, double alpha) {
        if (lines.empty()) return;
        Vec low{1e30, 1e30}, high{-1e30, -1e30};
        for (const Line& l : lines) for (Vec v : {l.a, l.b}) { low = {std::min(low.x, v.x), std::min(low.y, v.y)}; high = {std::max(high.x, v.x), std::max(high.y, v.y)}; }
        const int left = int(std::floor(low.x)), top = int(std::floor(low.y)), w = int(std::ceil(high.x)) - left + 2, h = int(std::ceil(high.y)) - top + 1;
        std::vector<double> sum(size_t(w) * size_t(h), 0);
        for (const Line& l : lines) {
            if (l.a.y == l.b.y) continue;
            const double way = l.a.y < l.b.y ? 1 : -1;
            const Vec a = (way > 0 ? l.a : l.b) - Vec{double(left), double(top)}, b = (way > 0 ? l.b : l.a) - Vec{double(left), double(top)};
            const double slope = (b.x - a.x) / (b.y - a.y);
            for (int y = int(a.y); y < h && y < b.y; y++) {
                const double y0 = std::max(a.y, double(y)), y1 = std::min(b.y, double(y + 1)), high_ = (y1 - y0) * way;
                if (!(y1 > y0)) continue;
                double x0 = a.x + (y0 - a.y) * slope, x1 = a.x + (y1 - a.y) * slope;
                if (x0 > x1) std::swap(x0, x1);
                double* const row = &sum[size_t(y) * size_t(w)];
                const int i0 = int(x0), i1 = int(x1);
                if (i0 == i1) { const double right = 1 - ((x0 + x1) / 2 - i0); row[i0] += high_ * right; row[i0 + 1] += high_ * (1 - right); continue; }
                double before = 0;  // how much of the points up to here lies right of the line
                for (int i = i0; i <= i1; i++) {
                    const double e0 = std::max(x0, double(i)), e1 = std::min(x1, double(i + 1)), part = (e1 - e0) / (x1 - x0);
                    const double here = part * (1 - ((e0 + e1) / 2 - i));
                    row[i] += high_ * (here + before);
                    before = part - here;
                }
                row[i1 + 1] += high_ * before;
            }
        }
        for (int y = 0; y < h; y++) {
            double all = 0;
            for (int x = 0; x < w; x++) {
                all += sum[size_t(y) * size_t(w) + size_t(x)];
                if (const double k = std::min(1., std::abs(all)); k > 0.002 && x + left >= 0 && x + left < to.wide && y + top >= 0 && y + top < to.tall) Image::over(to(x + left, y + top), c, alpha * k);
            }
        }
    }
};
