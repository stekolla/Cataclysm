#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// World-space samples for 32px terrain. Work in wrapped unsigned pixel coordinates
// so crossing zero or moving far from the origin doesn't lose pixel precision.
namespace ground_surface {
constexpr int size = 32;
inline auto hash(uint32_t x, uint32_t y) -> uint32_t {
    uint32_t n = x * 0x9e3779b1u + y * 0x85ebca77u;
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return n ^ (n >> 16);
}

inline auto clamp(float f) -> float { return std::clamp(f, 0.f, 1.f); }

inline auto mix(float a, float b, float t) -> float { return a + (b - a) * t; }

// Power-of-two lattice spacing keeps even the wrap seam continuous.
template <unsigned step> auto noise(uint32_t x, uint32_t y) -> float {
    constexpr auto ease = [](float t) { return t * t * (3 - 2 * t); };
    const float u = ease(float(x % step) / step);
    const float v = ease(float(y % step) / step);
    x -= x % step;
    y -= y % step;
    return mix(mix(hash(x, y), hash(x + step, y), u),
               mix(hash(x, y + step), hash(x + step, y + step), u), v)
             / 2147483648.f
         - 1.f;
}

// Keep the fields discrete. Water has longer, horizontal groups of color.
inline auto tone(uint32_t x, uint32_t y, bool water) -> int {
    const float field =
        water ? noise<32>(x + y, 4 * y + 151) + .42f * noise<8>(x, 2 * y)
              : noise<16>(x + 63, y + 117) + .53f * noise<8>(x, 2 * y) + .26f * noise<4>(x, y);
    return field > .58f ? 3 : field < -.58f ? 1 : 2;
}

struct sample {
    int id = -1;
    int reach = 0;
    bool water = false;
    bool operator==(const sample&) const = default;
};
using patch = std::array<sample, 9>;

// Interpolate the four cells around the nearest corner. Combine contributions
// before choosing a material so a diagonal never cuts a hole in a solid bank.
struct pixel {
    int x, y;
    uint32_t world_x, world_y;
};
inline auto boundary(const patch& cells, pixel pos) -> int {
    const auto [x, y, world_x, world_y] = pos;
    const int dx = x < 16 ? -1 : 1, dy = y < 16 ? -1 : 1;
    const auto center = cells[4];
    auto a = cells[4 + dx], b = cells[4 + 3 * dy], d = cells[4 + dx + 3 * dy];
    // Don't bridge a wall, an unknown cell or an isolated material group.
    if (a.id < 0 || b.id < 0 || d.id < 0) { d = a.id < 0 ? b : a; }
    if (a.id < 0) { a = center; }
    if (b.id < 0) { b = center; }
    if (d.id < 0) { d = center; }
    if (a.id == center.id && b.id == center.id && d.id == center.id) { return center.id; }
    const float sx = std::min(x, 31 - x) + .5f, sy = std::min(y, 31 - y) + .5f;
    // B1 rounds the corners while leaving a solid core in every cell.
    // Water uses the same loose shore even against mud. Pits and slopes
    // retain a narrow rim so the hazard stays on its own cell.
    int radius = std::min({center.reach, a.reach, b.reach, d.reach});
    if (radius > 3 && (center.water || a.water || b.water || d.water)) { radius = 11; }
    const float scale = radius <= 3 ? .2f : radius <= 6 ? .45f : 1.f;
    const auto weight = [&](float distance, int direction, uint32_t u, uint32_t v) {
        if (distance >= radius + 5.1f * scale) { return 0.f; }
        const float offset =
            2.25f * noise<16>(u + 11, v + 23) + 2.f * noise<8>(u + 3, v + 5)
            + .85f * noise<4>(u, v);
        return clamp(.5f - (distance - direction * scale * offset) / (2 * radius));
    };
    const float h = weight(sx, dx, world_x, world_y);
    const float k = weight(sy, dy, world_y + 147, world_x + 69);
    std::array<float, 4> w{(1 - h) * (1 - k), h * (1 - k), (1 - h) * k, h * k};
    const std::array<int, 4> id{center.id, a.id, b.id, d.id};
    int best = 0;
    for (int i = 1; i < 4; ++i) {
        for (int j = 0; j < i; ++j) {
            if (id[i] == id[j]) {
                w[j] += w[i];
                w[i] = 0;
                break;
            }
        }
    }
    for (int i = 1; i < 4; ++i) {
        if (w[i] > w[best]) { best = i; }
    }
    return id[best];
}
} // namespace ground_surface
