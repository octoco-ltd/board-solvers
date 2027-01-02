// eye.hpp: where somebody stands who looks at the board, and what they see of it where. All in mm of the board: x to the right, y down as in KiCad, z up. The page has the same eye (look in src/parts/stage.hpp).
#pragma once
#include "../parts/board.hpp"
#include <array>
#include <numbers>
#include <optional>

struct Eye {
    double x = 0, y = 0, z = 0;  // what it looks at
    double yaw = 0, tilt = 0;    // tilt 0: straight from above
    double size = 100;           // mm that fit in the height of the picture, as far away as what it looks at
};

class View {
public:
    using Three = std::array<double, 3>;
    struct Room { double left = 0, right = 0, top = 0, bottom = 0; };  // points at each side that are for something else: what it looks at is in the middle of what's left
    struct Spot { Vec at; double away; };

    View(const Eye& q, int w, int h, Room room) : wide(w), tall(h), tilt(q.tilt) {
        const double s = std::sin(q.tilt), c = std::cos(q.tilt), a = std::sin(q.yaw), b = std::cos(q.yaw);
        back = {s * a, s * b, c}; right = {b, -a, 0}; up = {-c * a, -c * b, s};
        distance = q.size / 2 * kFar;
        e = {q.x + back[0] * distance, q.y + back[1] * distance, q.z + back[2] * distance};
        fx = kFar * tall / wide; fy = kFar;
        sx = (room.left - room.right) / wide; sy = (room.bottom - room.top) / tall;
    }
    Spot spot(Vec v, double z) const {
        const Three u{v.x - e[0], v.y - e[1], z - e[2]};
        const double w = std::max(-dot(u, back), 1e-3);
        return {{((fx * dot(u, right) / w + sx) * 0.5 + 0.5) * wide, (0.5 - (fy * dot(u, up) / w + sy) * 0.5) * tall}, w};
    }
    // The way from the eye through this point of the picture
    Three ray(double px, double py) const {
        const double x = (px / wide * 2 - 1 - sx) / fx, y = (1 - py / tall * 2 - sy) / fy;
        return {right[0] * x + up[0] * y - back[0], right[1] * x + up[1] * y - back[1], up[2] * y - back[2]};
    }
    // Where it meets the plane at this height, if it does
    std::optional<Vec> on(double px, double py, double z) const {
        const Three d = ray(px, py);
        const double f = (z - e[2]) / d[2];
        if (!(f > 0) || !std::isfinite(f)) return {};
        return Vec{e[0] + d[0] * f, e[1] + d[1] * f};
    }
    double points(double away) const { return tall / 2. * fy / away; }  // for each mm, so far away

    const int wide, tall;
    const double tilt;  // as of the eye
    double distance;
    Three e;  // the eye itself
private:
    static inline const double kFar = 1 / std::tan(0.25);
    Three back, right, up;
    double fx, fy, sx, sy;
    static double dot(const Three& a, const Three& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
};

// Where to stand so that this box, between these heights, fills the free room
inline Eye fitting(Eye q, Vec low, Vec high, double z0, double z1, int wide, int tall, const View::Room& room) {
    q.x = (low.x + high.x) / 2; q.y = (low.y + high.y) / 2; q.z = (z0 + z1) / 2;
    q.size = 2 * std::max(high.x - low.x, high.y - low.y);
    const double w = std::max(60., wide - room.left - room.right), h = std::max(60., tall - room.top - room.bottom);
    for (int n = 0; n < 14; n++) {
        const View v(q, wide, tall, room);
        Vec a{1e9, 1e9}, b{-1e9, -1e9};
        for (double z : {z0, z1}) for (Vec c : {low, Vec{high.x, low.y}, high, Vec{low.x, high.y}}) { const Vec p = v.spot(c, z).at; a = {std::min(a.x, p.x), std::min(a.y, p.y)}; b = {std::max(b.x, p.x), std::max(b.y, p.y)}; }
        const double per = q.size / tall, dx = ((a.x + b.x) / 2 - (room.left + w / 2)) * per, dy = ((a.y + b.y) / 2 - (room.top + h / 2)) * per, s = std::sin(q.tilt), c = std::cos(q.tilt), i = std::sin(q.yaw), j = std::cos(q.yaw);
        q.x += j * dx + c * i * dy; q.y += -i * dx + c * j * dy; q.z -= s * dy;
        q.size *= std::pow(std::max((b.x - a.x) / w, (b.y - a.y) / h), 0.9);
    }
    return q;
}
