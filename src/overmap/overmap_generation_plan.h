#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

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
    std::uint32_t secondary_seed;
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
    return {road, flows_east == horizontal ? std::optional{river} : std::nullopt,
            border_sample(mix(seed, 4), first, second)};
}

inline auto unit_sample(std::uint32_t value) -> double { return value / 4294967296.0; }

inline auto stochastic_round(double value, std::uint32_t seed) -> int {
    const auto whole = static_cast<int>(value);
    return whole + (unit_sample(seed) < value - whole);
}

inline auto settlement_area(int radius) -> double {
    const auto diameter = 2.0 * radius + 1.0;
    return 0.75 * diameter * diameter;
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

struct road_approach {
    bool straight = false;
    bool accessible = false;
    double suitable_fraction = 0.0;
};

inline auto road_exit_offsets(
    const border& plan, double river_scale, std::span<const road_approach> first,
    std::span<const road_approach> second) -> std::vector<int> {
    const auto length = static_cast<int>(first.size());
    const auto blocked = [&](int o) { return !first[o].accessible || !second[o].accessible; };
    auto primary = road_exit_offset(plan, length, river_scale, [&](int o) {
        return !first[o].straight || !second[o].straight;
    });
    if (!primary) { primary = road_exit_offset(plan, length, river_scale, blocked); }
    if (!primary) { return {}; }

    constexpr int separation = 25;
    const auto river_width = static_cast<int>(std::max(1.0, river_scale));
    double effective_length = 0;
    std::vector<int> candidates;
    for (int o = 20; o < length - 20; ++o) {
        if (blocked(o)
            || (plan.river_offset && river_scale > 0
                && std::abs(o - *plan.river_offset) <= river_width + 1)) {
            continue;
        }
        effective_length += std::min(first[o].suitable_fraction, second[o].suitable_fraction);
        if (std::abs(o - *primary) >= separation) { candidates.push_back(o); }
    }
    const int count = stochastic_round(std::max(1.0, effective_length / 50), plan.secondary_seed);
    const auto rank = [&](int o) {
        const auto suitability = std::min(first[o].suitable_fraction, second[o].suitable_fraction);
        return suitability > 0
                 ? unit_sample(mix(plan.secondary_seed, o)) / suitability
                 : 1.0 + unit_sample(mix(plan.secondary_seed, o)) + length;
    };
    std::vector<int> result{*primary};
    while (static_cast<int>(result.size()) < count && !candidates.empty()) {
        // Prefer offsets that leave enough room for the rest of the plan.
        const auto remaining = count - static_cast<int>(result.size()) - 1;
        const auto priority = [&](int o) {
            if (remaining == 0) { return std::pair{0, rank(o)}; }
            int available = 0;
            int previous = -separation;
            for (const int other : candidates) {
                if (std::abs(o - other) >= separation && other - previous >= separation) {
                    ++available;
                    previous = other;
                }
            }
            return std::pair{-std::min(available, remaining), rank(o)};
        };
        const int chosen = *std::ranges::min_element(candidates, {}, priority);
        result.push_back(chosen);
        std::erase_if(candidates, [&](int o) { return std::abs(o - chosen) < separation; });
    }
    return result;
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
