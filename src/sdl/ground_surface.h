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

inline auto bend(uint32_t x, uint32_t y) -> float {
    return std::clamp(
        .89f * noise<32>(x + 11, y + 23) + .65f * noise<16>(x + 3, y + 5) + .31f * noise<4>(x, y),
        -1.f, 1.f);
}

inline auto tone(uint32_t x, uint32_t y) -> int {
    x += 513;
    y += 321;
    const auto u = x + int(24 * noise<64>(x, y) + 7 * noise<16>(x, y) + 3 * noise<4>(x, y));
    const auto v = y + int(24 * noise<64>(y, x) + 7 * noise<16>(y, x) + 3 * noise<4>(y, x));
    const float f = .92f * noise<128>(u, v) + .36f * noise<64>(u, v) + .12f * noise<16>(x, y);
    return std::clamp(int(std::round(f * 3)), -3, 3);
}

struct sample {
    int id = -1;
    int reach = 0;
    bool operator==(const sample&) const = default;
};
using patch = std::array<sample, 9>;

struct contact {
    int neighbor;
    float gap;
};

// Interpolate the four cells around the nearest corner. Combine contributions
// before choosing a material so a diagonal never cuts a hole in a solid bank.
struct pixel {
    int x, y;
    uint32_t world_x, world_y;
};
inline auto boundary(const patch& cells, pixel pos) -> contact {
    const auto [x, y, world_x, world_y] = pos;
    const int dx = x < 16 ? -1 : 1, dy = y < 16 ? -1 : 1;
    const auto center = cells[4];
    auto a = cells[4 + dx], b = cells[4 + 3 * dy], d = cells[4 + dx + 3 * dy];
    // Don't bridge a wall, an unknown cell or an isolated material group.
    if (a.id < 0 || b.id < 0 || d.id < 0) { d = a.id < 0 ? b : a; }
    if (a.id < 0) { a = center; }
    if (b.id < 0) { b = center; }
    if (d.id < 0) { d = center; }
    if (a.id == center.id && b.id == center.id && d.id == center.id) { return {-1, 0}; }
    const float sx = std::min(x, 31 - x) + .5f, sy = std::min(y, 31 - y) + .5f;
    const float nx = clamp((16 - sx) / 6), ny = clamp((16 - sy) / 6);
    const float width = std::min(
        {float(center.reach), mix(11, a.reach, nx), mix(11, b.reach, ny),
         mix(11, d.reach, nx * ny)});
    const float band = width <= 3 ? 11 : 14;
    const float h = nx * clamp(.5f - (sx - dx * width * bend(world_x, world_y)) / (2 * band));
    const float k =
        ny * clamp(.5f - (sy - dy * width * bend(world_y + 147, world_x + 69)) / (2 * band));
    std::array<float, 4> w{(1 - h) * (1 - k), h * (1 - k), (1 - h) * k, h * k};
    const std::array<int, 4> id{center.id, a.id, b.id, d.id};
    int best = 1;
    for (int i = 1; i < 4; ++i) {
        for (int j = 0; j < i; ++j) {
            if (id[i] == id[j]) {
                w[j] += w[i];
                w[i] = 0;
                break;
            }
        }
    }
    for (int i = 2; i < 4; ++i) {
        if (w[i] > w[best]) { best = i; }
    }
    return {w[best] > 0 ? id[best] : -1, w[best] - w[0]};
}
} // namespace ground_surface
