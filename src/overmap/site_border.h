#pragma once

#include "site_clearance.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

namespace site_placement {

enum class panel_kind { vertical, horizontal, corner };

struct border_panel {
    point_abs_om seam;
    panel_kind kind;

    auto operator==(const border_panel&) const -> bool = default;
    auto operator<(const border_panel& other) const -> bool {
        return std::tie(seam, kind) < std::tie(other.seam, other.kind);
    }
};

inline auto panel_at(point_abs_om area, point_om_omt tile) -> std::optional<border_panel> {
    const bool west = tile.x() < max_clearance;
    const bool east = tile.x() >= OMAPX - max_clearance;
    const bool north = tile.y() < max_clearance;
    const bool south = tile.y() >= OMAPY - max_clearance;
    if ((west || east) && (north || south)) {
        return border_panel{area + point{east, south}, panel_kind::corner};
    }
    // Leave room between independently resolved panels, not between the two sides of a panel.
    constexpr int guard = 2 * max_clearance;
    if ((west || east) && tile.y() >= guard && tile.y() < OMAPY - guard) {
        return border_panel{area + point{east, 0}, panel_kind::vertical};
    }
    if ((north || south) && tile.x() >= guard && tile.x() < OMAPX - guard) {
        return border_panel{area + point{0, south}, panel_kind::horizontal};
    }
    return std::nullopt;
}

struct border_candidate {
    std::string_view special;
    tripoint_abs_omt origin;
    om_direction::type rotation;
    std::vector<point_abs_omt> surface;
    relationship kind;
    bool large;
    std::uint32_t priority;
};

inline auto arbitrate_border(std::vector<border_candidate> candidates)
    -> std::vector<border_candidate> {
    std::ranges::sort(candidates, [](const auto& a, const auto& b) {
        if (a.priority != b.priority) { return a.priority < b.priority; }
        if (a.kind != b.kind) { return a.kind < b.kind; }
        if (a.large != b.large) { return a.large < b.large; }
        return std::tie(a.origin, a.special, a.rotation, a.surface)
             < std::tie(b.origin, b.special, b.rotation, b.surface);
    });
    std::vector<border_candidate> accepted;
    for (auto& site : candidates) {
        const auto conflicts = [&](const border_candidate& other) {
            const int clearance = gap(site.kind, site.large, other.kind, other.large);
            return std::ranges::any_of(site.surface, [&](auto p) {
                return std::ranges::any_of(other.surface, [&](auto q) {
                    return std::max(std::abs(p.x() - q.x()), std::abs(p.y() - q.y())) <= clearance;
                });
            });
        };
        if (!std::ranges::any_of(accepted, conflicts)) { accepted.push_back(std::move(site)); }
    }
    return accepted;
}

} // namespace site_placement
