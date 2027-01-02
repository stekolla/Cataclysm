#pragma once

#include "coordinates.h"
#include "game_constants.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace om_direction {
enum class type : int;
}

namespace site_placement {

enum class relationship : std::size_t { independent, homestead, roadside, industrial, farm, count };

constexpr int large_surface_area = 16;
constexpr int max_clearance = 10;
// Unique sites are known on both sides of a seam before ordinary lots compete.
constexpr int landmark_clearance = 24;

constexpr auto touches_border(point_om_omt tile) -> bool {
    return tile.x() < max_clearance || tile.x() >= OMAPX - max_clearance || tile.y() < max_clearance
        || tile.y() >= OMAPY - max_clearance;
}

constexpr auto gap(relationship a, bool large_a, relationship b, bool large_b) -> int {
    if (a == b && a != relationship::independent) { return 2; }
    return large_a || large_b ? max_clearance : 6;
}

class surface_clearance {
public:
    auto blocks(point_om_omt tile, relationship kind, bool large) const -> bool {
        const auto mask = index(kind, large);
        return (large && kind != relationship::farm && near_landmark(tile))
            || reserved_[mask][tile.y()].test(tile.x())
            || (border_ && touches_border(tile) && !(*border_)[mask][tile.y()].test(tile.x()));
    }

    void enable_border() { border_.emplace(); }

    void permit_border(point_om_omt tile, relationship kind, bool large) {
        (*border_)[index(kind, false)][tile.y()].set(tile.x());
        if (large) { (*border_)[index(kind, true)][tile.y()].set(tile.x()); }
    }

    std::vector<std::tuple<std::string_view, tripoint_om_omt, om_direction::type>> border_origins;

    void claim(std::span<const point_om_omt> tiles, relationship kind) {
        claim(tiles, kind, tiles.size() >= large_surface_area);
    }

    void claim_landmark(std::span<const point_om_omt> tiles, bool large) {
        claim(tiles, relationship::independent, large);
        mark(tiles, landmark_clearance, landmarks_);
    }

    // Repairs can use ordinary frontage even when independent rural lots cannot.
    auto near_landmark(point_om_omt tile) const -> bool {
        return landmarks_[tile.y()].test(tile.x());
    }

    void claim(std::span<const point_om_omt> tiles, relationship kind, bool large) {
        if (tiles.empty()) { return; }
        const auto reserve = [&](int clearance) {
            rows buffer{};
            const auto [top, bottom] = mark(tiles, clearance, buffer);
            if (top > bottom) { return; }
            for (std::size_t k = 0; k < static_cast<std::size_t>(relationship::count); ++k) {
                for (const bool other_large : {false, true}) {
                    const auto other = static_cast<relationship>(k);
                    if (gap(kind, large, other, other_large) != clearance) { continue; }
                    auto& target = reserved_[index(other, other_large)];
                    for (int y = top; y <= bottom; ++y) { target[y] |= buffer[y]; }
                }
            }
        };
        if (kind != relationship::independent) { reserve(2); }
        if (!large) { reserve(6); }
        reserve(max_clearance);
    }

private:
    using rows = std::array<std::bitset<OMAPX>, OMAPY>;
    static auto mark(std::span<const point_om_omt> tiles, int clearance, rows& buffer)
        -> std::pair<int, int> {
        int top = OMAPY;
        int bottom = -1;
        for (const auto tile : tiles) {
            const int first_row = std::max(0, tile.y() - clearance);
            const int last_row = std::min(OMAPY - 1, tile.y() + clearance);
            if (first_row > last_row || tile.x() + clearance < 0 || tile.x() - clearance >= OMAPX) {
                continue;
            }
            const auto& columns = column_masks(clearance)[tile.x() + clearance];
            top = std::min(top, first_row);
            bottom = std::max(bottom, last_row);
            for (int y = first_row; y <= last_row; ++y) { buffer[y] |= columns; }
        }
        return {top, bottom};
    }

    static auto column_masks(int clearance) -> std::span<const std::bitset<OMAPX>> {
        static const auto build = [](int radius) {
            std::array<std::bitset<OMAPX>, OMAPX + 2 * landmark_clearance> masks;
            for (int i = 0; i < OMAPX + 2 * radius; ++i) {
                const int first = std::max(0, i - 2 * radius);
                const int last = std::min(OMAPX - 1, i);
                masks[i] = (std::bitset<OMAPX>().set() << first)
                         & (std::bitset<OMAPX>().set() >> (OMAPX - 1 - last));
            }
            return masks;
        };
        static const auto clustered = build(2);
        static const auto independent = build(6);
        static const auto standalone = build(max_clearance);
        if (clearance == 2) { return clustered; }
        if (clearance == 6) { return independent; }
        static const auto landmark = build(landmark_clearance);
        return clearance == landmark_clearance ? landmark : standalone;
    }

    static constexpr auto index(relationship kind, bool large) -> std::size_t {
        return static_cast<std::size_t>(kind) * 2 + large;
    }

    using masks = std::array<rows, static_cast<std::size_t>(relationship::count) * 2>;
    rows landmarks_{};
    masks reserved_{};
    std::optional<masks> border_;
};

} // namespace site_placement
