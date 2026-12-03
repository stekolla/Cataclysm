#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <span>

namespace overmap_generation {

/// Inputs captured for the target dimension before generation starts.
struct inputs {
    unsigned int world_seed;
    int city_size;
    int city_spacing;
    bool allows_generation = true;
};

struct position {
    int x;
    int y;
    auto operator<=>(const position&) const = default;
};

// Use fixed-width unsigned arithmetic so the same inputs sample identically on each build.
inline auto mix(std::uint32_t seed, std::uint32_t value) -> std::uint32_t {
    auto result = seed ^ value;
    result ^= result >> 16;
    result *= 0x7feb352dU;
    result ^= result >> 15;
    result *= 0x846ca68bU;
    return result ^ (result >> 16);
}

// The caller supplies a seed specific to the dimension and feature being planned.
inline auto sample(std::uint32_t seed, position site) -> std::uint32_t {
    return mix(mix(seed, static_cast<std::uint32_t>(site.x)), static_cast<std::uint32_t>(site.y));
}

inline auto border_sample(std::uint32_t seed, position first, position second) -> std::uint32_t {
    if (second < first) { std::swap(first, second); }
    return sample(sample(seed, first), second);
}

struct border {
    int road_offset;
    std::optional<int> river_offset;
};

/// Rivers flow south or east. Each downstream area picks which upstream edge feeds it.
inline auto plan_border(std::uint32_t seed, position first, position second, int length) -> border {
    if (second < first) { std::swap(first, second); }
    const bool horizontal = first.y == second.y;
    const auto span = length - 40;
    const auto river = 20 + static_cast<int>(border_sample(mix(seed, 1), first, second) % span);
    // Place the road in the opposite half of the edge, with room for the riverbank.
    const auto half = span / 2;
    const auto road =
        20 + (river - 20 < half ? half + 10 : 0)
        + static_cast<int>(border_sample(mix(seed, 2), first, second) % (half - 10));
    const auto flows_east = (sample(mix(seed, 3), second) & 1U) != 0;
    return {road, flows_east == horizontal ? std::optional{river} : std::nullopt};
}

/// Find the first road exit clear of the riverbank and dry on both sides of the border.
template <typename IsFlooded>
auto road_exit_offset(const border& plan, int length, double river_scale, IsFlooded is_flooded)
    -> std::optional<int> {
    const auto span = length - 40;
    const auto river_width = static_cast<int>(std::max(1.0, river_scale));
    for (auto step = 0; step < span; ++step) {
        const auto offset = 20 + (plan.road_offset - 20 + step) % span;
        if (plan.river_offset && river_scale > 0.0
            && std::abs(offset - *plan.river_offset) <= river_width + 1) {
            continue;
        }
        if (!is_flooded(offset)) { return offset; }
    }
    return std::nullopt;
}

// Resolve a special against the reservations of specials already processed in priority order.
// Normal candidates are in search order. Fallback candidates are considered only after those.
template <typename Site, typename Check>
auto choose_site(std::span<const Site> candidates, std::span<const Site> fallbacks, Check fits)
    -> std::optional<Site> {
    for (const auto sites : {candidates, fallbacks}) {
        const auto found = std::ranges::find_if(sites, fits);
        if (found != sites.end()) { return *found; }
    }
    return std::nullopt;
}

} // namespace overmap_generation
