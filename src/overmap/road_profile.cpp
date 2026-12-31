#include "road_profile.h"

#include "city_footprint.h"
#include "game_constants.h"
#include "line.h"
#include "om_direction.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "property_access.h"
#include "road_network.h"
#include "translations.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <optional>
#include <ranges>

namespace road_profile {
namespace {

constexpr int extent = SEEX * 2;
constexpr int middle = extent / 2;
constexpr float root_two = std::numbers::sqrt2_v<float>;
constexpr edge local_road{6, 18};
constexpr edge usual_road{4, 20, paint::dashed_yellow};
constexpr edge major_road{0, extent, paint::solid_yellow, true};
constexpr edge urban_local_road{4, 20};
constexpr edge urban_major_road{3, 21, paint::solid_yellow, true};

auto is_ordinary(const oter_t& terrain) -> bool {
    return terrain.get_type_id().str() == "road" || terrain.id == "road_nesw_manhole";
}

auto count_arms(const oter_t& terrain) -> int {
    return std::ranges::count_if(om_direction::all, [&](auto dir) {
        return terrain.has_connection(dir);
    });
}

auto in_settlement(const overmap& om, point_om_omt p) -> bool {
    return std::ranges::any_of(om.cities, [&](const city& town) {
        return om.is_island_town(town.pos)
                 ? square_dist(town.pos, p) <= town.size + town.size / 4
                 : citygen::development_footprint(town, om.pos()).contains(p);
    });
}

auto setting_at(overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain)
    -> setting {
    if (p.z() != 0 || !is_ordinary(terrain)) { return setting::legacy; }
    const auto where = buffer.get_existing_om_global(p);
    if (!where || where.om->overmap_special_at(where.local)) { return setting::legacy; }
    return in_settlement(*where.om, where.local.xy()) ? setting::urban : setting::rural;
}

auto legacy_edge(
    const oter_t& fixed, const oter_t& road, om_direction::type towards_road, setting here)
    -> edge {
    edge result = usual_road;
    result.fixed = true;
    const auto& type = fixed.get_type_id().str();
    if (type == "bridgehead_ground" || type == "damhead_ground") {
        result.markings = paint::bridge;
        return result;
    }
    if (here == setting::urban || !is_ordinary(fixed)) { return result; }
    const auto back = om_direction::opposite(towards_road);
    if (count_arms(road) == 2 && !road.has_connection(towards_road)
        && !(count_arms(fixed) == 2 && !fixed.has_connection(back))) {
        const bool left = road.has_connection(om_direction::turn_left(towards_road));
        const bool forward_is_north_or_east =
            towards_road == om_direction::type::north || towards_road == om_direction::type::east;
        if (left == forward_is_north_or_east) {
            result.first = 1;
        } else {
            result.last = extent - 1;
        }
    }
    return result;
}

auto is_property_frontage(const oter_t& terrain, om_direction::type side) -> bool {
    const auto openings = property_access::openings_for(terrain);
    return openings && std::ranges::any_of(*openings, [side](const auto& opening) {
               return opening.side == side;
           });
}

auto profile_rank(const edge& arm) -> int {
    return arm.width() == 0 ? 0 : arm.major ? 3 : arm.markings == paint::none ? 1 : 2;
}

auto connection_edge(
    overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain, om_direction::type dir,
    setting here = setting::rural) -> edge {
    if (!is_ordinary(terrain) || !terrain.has_connection(dir)) { return {}; }
    const auto q = p + om_direction::displace(dir);
    const auto& other = *buffer.ter_existing(q);
    const auto back = om_direction::opposite(dir);
    if (is_property_frontage(other, back)) { return {}; }
    const auto there = setting_at(buffer, q, other);
    const auto kind = buffer.road_class_at(p, q).value_or(road_network::road_class::unclassified);
    edge arm;
    if (there == setting::legacy) {
        const auto target = buffer.get_existing_om_global(q);
        // A property's access link is not a road arm unless the road continues into it.
        if (target && target.om->overmap_special_at(target.local)
            && !road_network::is_road(*target.om, target.local)) {
            return {};
        }
        arm = legacy_edge(other, terrain, back, here);
    } else if (here == setting::urban || there == setting::urban) {
        using enum road_network::road_class;
        arm = kind == arterial ? urban_major_road : kind == local ? urban_local_road : usual_road;
        arm.fixed = here == setting::rural;
    } else {
        using enum road_network::road_class;
        arm = kind == arterial ? major_road : kind == local ? local_road : usual_road;
    }
    arm.kind = kind;
    return arm;
}

auto fixed_edge_excludes_corner(edge arm, om_direction::type towards_corner) -> bool {
    const bool first =
        towards_corner == om_direction::type::north || towards_corner == om_direction::type::west;
    return arm.fixed && arm.width() > 0 && (first ? arm.first > 0 : arm.last < extent);
}

auto is_bend(unsigned mask) -> bool {
    return std::popcount(mask) == 2 && mask != 0b0101 && mask != 0b1010;
}

auto arm_bit(om_direction::type dir) -> unsigned { return 1U << static_cast<unsigned>(dir); }

auto rural_bend(overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain)
    -> unsigned {
    if (!is_ordinary(terrain)) { return 0; }
    unsigned arms = 0;
    for (const auto dir : om_direction::all) {
        if (terrain.has_connection(dir)) { arms |= arm_bit(dir); }
    }
    if (!is_bend(arms)) { return 0; }
    const auto where = buffer.get_existing_om_global(p);
    if (!where || !overmap::inbounds(where.local, 1)
        || setting_at(buffer, p, terrain) != setting::rural) {
        return 0;
    }
    for (const auto dir : om_direction::all) {
        const auto q = p + om_direction::displace(dir);
        const auto& other = *buffer.ter_existing(q);
        const auto back = om_direction::opposite(dir);
        const auto& type = other.get_type_id().str();
        if (is_property_frontage(other, back) || type.starts_with("dirt_road") || type == "dirtroad"
            || type.starts_with("agricultural_track")) {
            return 0;
        }
        if (!terrain.has_connection(dir)) { continue; }
        const auto kind = buffer.road_class_at(p, q);
        if (!kind || *kind == road_network::road_class::arterial || !other.has_connection(back)
            || setting_at(buffer, q, other) != setting::rural) {
            return 0;
        }
    }
    return arms;
}

auto positive_mod(int value, int period) -> int { return (value % period + period) % period; }

auto centered_distance(int across) -> int { return std::abs(2 * across - (extent - 1)); }

auto projected_half_width(int width) -> int {
    return std::min(middle - 1, static_cast<int>(std::lround(width / root_two)));
}

auto alternating_bends(unsigned here, unsigned there) -> bool { return (here | there) == 0b1111; }

auto cardinal_bevel(om_direction::type diagonal_side, int diagonal_width, int cardinal_width)
    -> int {
    const int extra = std::max(0, projected_half_width(diagonal_width) - cardinal_width / 2);
    using direction = om_direction::type;
    return diagonal_side == direction::north || diagonal_side == direction::west ? -extra : extra;
}

auto beveled_opening(edge arm, int bevel, int depth) -> edge {
    arm.first += std::min(0, bevel + depth);
    arm.last += std::max(0, bevel - depth);
    return arm;
}

auto major_bend_marking(unsigned bend, point p) -> std::optional<surface> {
    const bool north = (bend & 0b0001) != 0;
    const bool east = (bend & 0b0010) != 0;
    // Mirror to a north-to-east bend. Turn the inside stripe one square before the outside stripe.
    if (!east) { p.x = extent - 1 - p.x; }
    if (!north) { p.y = extent - 1 - p.y; }
    if (p.x == middle - 1 || p.x == middle) {
        const int turn_y = p.x == middle ? middle - 1 : middle;
        if (p.y < turn_y) { return surface::solid_ns; }
        if (p.y == turn_y) {
            return north ? (east ? surface::solid_ne : surface::solid_wn)
                         : (east ? surface::solid_es : surface::solid_sw);
        }
    }
    if ((p.y == middle - 1 && p.x > middle) || (p.y == middle && p.x >= middle)) {
        return surface::solid_ew;
    }
    return std::nullopt;
}

} // namespace

auto in_settlement(overmapbuffer& buffer, const tripoint_abs_omt& p) -> bool {
    const auto where = buffer.get_existing_om_global(p);
    return where && in_settlement(*where.om, where.local.xy());
}

auto serves_vehicle_opening(
    const overmap& om, tripoint_om_omt lot, const property_access::opening& opening) -> bool {
    const auto frontage = lot + om_direction::displace(opening.side);
    if (!overmap::inbounds(frontage) || !is_ordinary(*om.ter(frontage))
        || om.overmap_special_at(frontage) || !in_settlement(om, frontage.xy())) {
        return false;
    }
    // Urban road edges use the same widths as the mapgen road profile.
    // Only count arms linked to the built network. The property-facing
    // side remains a curb, even if the overmap terrain has a stub there.
    const auto curb = om_direction::opposite(opening.side);
    std::array<edge, 4> edges{};
    for (const auto dir : om_direction::all) {
        if (dir == curb) { continue; }
        const auto next = frontage + om_direction::displace(dir);
        const auto kind = om.road_class_at(frontage, next);
        if (!kind || !overmap::inbounds(next)) { continue; }
        auto& arm = edges[static_cast<int>(dir)];
        using enum road_network::road_class;
        arm = is_ordinary(*om.ter(next)) && !om.overmap_special_at(next)
                ? *kind == arterial ? urban_major_road
                : *kind == local
                    ? urban_local_road
                    : usual_road
                : legacy_edge(*om.ter(next), *om.ter(frontage), om_direction::opposite(dir),
                              setting::urban);
        arm.kind = *kind;
    }
    return vehicle_landing_depth(layout(edges, 0, {}, setting::urban), opening).has_value();
}

auto vehicle_landing_depth(const layout& profile, const property_access::opening& opening)
    -> std::optional<int> {
    const auto curb = om_direction::opposite(opening.side);
    const auto square_at = [curb](int along, int depth) {
        switch (curb) {
            case om_direction::type::north:
                return point{along, depth};
            case om_direction::type::east:
                return point{extent - 1 - depth, along};
            case om_direction::type::south:
                return point{along, extent - 1 - depth};
            case om_direction::type::west:
                return point{depth, along};
            default:
                return point{};
        }
    };
    // Require a full-width landing on one row of the road. This prevents
    // separate narrow projections around a turn from counting as a driveway.
    for (int depth = 0; depth <= middle; ++depth) {
        bool full_width = true;
        for (int along = opening.first; along <= opening.last; ++along) {
            if (profile.at(square_at(along, depth), point{}) == surface::roadside) {
                full_width = false;
                break;
            }
        }
        if (full_width) { return depth; }
    }
    return std::nullopt;
}

auto resolve(
    overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain,
    bool include_diagonal_geometry) -> layout {
    const auto here = setting_at(buffer, p, terrain);
    if (here == setting::legacy) { return {}; }

    std::array<edge, 4> edges{};
    for (const auto dir : om_direction::all) {
        auto& arm = edges[static_cast<int>(dir)];
        arm = connection_edge(buffer, p, terrain, dir, here);
        if (here != setting::rural || !arm.major || arm.fixed) { continue; }

        using direction = om_direction::type;
        const auto q = p + om_direction::displace(dir);
        const auto& other = *buffer.ter_existing(q);
        const bool vertical = dir == direction::north || dir == direction::south;
        const auto back = om_direction::opposite(dir);
        const auto conflicts = [&](direction side) {
            const auto here = connection_edge(buffer, p, terrain, side);
            const auto there = connection_edge(buffer, q, other, side);
            if (fixed_edge_excludes_corner(here, dir) || fixed_edge_excludes_corner(there, back)) {
                return true;
            }
            // A connected major arm can carry a corner conflict from the fourth seam.
            const auto offset = om_direction::displace(side);
            const auto far_conflicts =
                [&](edge adjacent, const tripoint_abs_omt& from, direction along) {
                    return adjacent.major
                        && fixed_edge_excludes_corner(
                               connection_edge(buffer, from, *buffer.ter_existing(from), along),
                               om_direction::opposite(side));
                };
            return far_conflicts(here, p + offset, dir) || far_conflicts(there, q + offset, back);
        };
        if (conflicts(vertical ? direction::west : direction::north)) { arm.first = 1; }
        if (conflicts(vertical ? direction::east : direction::south)) { arm.last = extent - 1; }
    }
    if (here == setting::urban || !include_diagonal_geometry) { return layout(edges, 0, {}, here); }
    const unsigned bend = rural_bend(buffer, p, terrain);
    unsigned seams = 0;
    std::array<int, 4> bevels{};
    for (const auto dir : om_direction::all) {
        const auto i = static_cast<int>(dir);
        const auto& arm = edges[i];
        if (!arm.width() || arm.fixed || arm.major) { continue; }
        const auto q = p + om_direction::displace(dir);
        const auto& other = *buffer.ter_existing(q);
        const unsigned other_bend = rural_bend(buffer, q, other);
        if (alternating_bends(bend, other_bend)) {
            seams |= arm_bit(dir);
            continue;
        }
        const auto back = om_direction::opposite(dir);
        if (!(other_bend & arm_bit(back))) { continue; }
        const auto diagonal_side = static_cast<om_direction::type>(
            std::countr_zero(other_bend ^ arm_bit(back)));
        const auto next = q + om_direction::displace(diagonal_side);
        if (alternating_bends(other_bend, rural_bend(buffer, next, *buffer.ter_existing(next)))) {
            bevels[i] = cardinal_bevel(
                diagonal_side, connection_edge(buffer, q, other, diagonal_side).width(),
                arm.width());
        }
    }
    if (std::has_single_bit(seams)) {
        const auto slanted = std::countr_zero(seams);
        const auto approach = std::countr_zero(bend ^ seams);
        const int here = cardinal_bevel(
            static_cast<om_direction::type>(slanted), edges[slanted].width(),
            edges[approach].width());
        auto& there = bevels[approach];
        // If the bends turned to opposite sides, this would already be a diagonal seam.
        if (!there || (here && std::abs(here) < std::abs(there))) { there = here; }
    }
    return layout(edges, seams, bevels);
}

layout::layout(
    std::array<edge, 4> connections, unsigned diagonal_seams, std::array<int, 4> cardinal_bevels,
    setting location)
    : edges(connections),
      location(location),
      diagonal(diagonal_seams),
      bevels(cardinal_bevels) {
    unsigned main = 0;
    unsigned occupied = 0;
    unsigned fixed = 0;
    unsigned marked = 0;
    unsigned solid = 0;
    int highest_rank = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& arm = connections[i];
        const int rank = profile_rank(arm);
        if (rank == 0) { continue; }
        strongest = std::max(strongest, arm.kind);
        const unsigned bit = 1U << i;
        if (rank > highest_rank) {
            highest_rank = rank;
            main = 0;
        }
        if (rank == highest_rank) { main |= bit; }
        occupied |= bit;
        if (arm.fixed) { fixed |= bit; }
        if (arm.markings != paint::none) { marked |= bit; }
        if (arm.major && arm.markings == paint::solid_yellow) { solid |= bit; }
    }
    arms = std::popcount(occupied);
    if (arms >= 3 && highest_rank >= 2 && std::popcount(main) == 2 && !(main & fixed)) {
        priority = main;
    }
    if (is_bend(solid)) { solid_bend = solid; }
    bend_centerline = is_bend(priority) || (occupied == marked && is_bend(occupied));
}

auto layout::diagonal_at(point p, point origin) const -> surface {
    const int slanted = std::countr_zero(diagonal);
    int other = 0;
    for (; other < 4; ++other) {
        if (other != slanted && edges[other].width()) { break; }
    }
    const bool through = !std::has_single_bit(diagonal);
    const int slope = (slanted + other) % 4 == 3 ? -1 : 1;
    const auto depth = std::array{p.y, extent - 1 - p.x, extent - 1 - p.y, p.x};
    const auto across = std::array{p.x, p.y, p.x, p.y};
    const auto position = origin + p;
    const auto cardinal_phase = [&](int side) {
        return positive_mod(side % 2 == 0 ? position.y : -position.x - 1, 4);
    };
    for (int side = 0; side < 4; ++side) {
        if (depth[side] != 0) { continue; }
        const bool on_diagonal = diagonal & (1U << side);
        auto arm = beveled_opening(edges[side], bevels[side], 0);
        if (on_diagonal) {
            const int half = projected_half_width(arm.width());
            arm.first = middle - half;
            arm.last = middle + half;
        }
        if (across[side] < arm.first || across[side] >= arm.last) { return surface::roadside; }
        const point seam =
            origin
            + (side % 2 == 0 ? point{middle, side == 2 ? extent : 0}
                             : point{side == 1 ? extent : 0, middle});
        const bool dash =
            on_diagonal ? positive_mod(seam.x + slope * seam.y, 8) >= 2 : cardinal_phase(side) != 0;
        return arm.markings == paint::dashed_yellow && centered_distance(across[side]) == 1 && dash
                 ? surface::yellow
                 : surface::pavement;
    }

    const float u = depth[slanted] + 0.5f - middle;
    const float v = depth[other] + (through ? 0.5f : 0.0f);
    const float distance = (u + v) / root_two;
    const float diagonal_width = edges[slanted].width() / 2.0f;
    const float other_width = edges[other].width() / 2.0f;
    const float along =
        std::clamp((depth[other] - depth[slanted] + middle) / (2.0f * middle), 0.0f, 1.0f);
    if (through) {
        if (std::abs(distance) > std::lerp(other_width, diagonal_width, along)) {
            return surface::roadside;
        }
    } else {
        if (std::abs(distance) > diagonal_width) { return surface::roadside; }
        // Join the outside shoulders with a straight bevel. The inside shoulder meets
        // the straight strip on the other side of the cardinal seam.
        const float shoulder = diagonal_width / root_two;
        if (v < shoulder && u > std::lerp(other_width, shoulder, v / shoulder)) {
            return surface::roadside;
        }
    }
    const bool marked =
        edges[!through || along >= 0.5f ? slanted : other].markings == paint::dashed_yellow;
    const bool dash = positive_mod(position.x + slope * position.y, 8) >= 2;
    return marked && dash && std::abs(distance) <= 1 ? surface::yellow : surface::pavement;
}

auto layout::at(point p, point origin) const -> surface {
    if (is_diagonal()) { return diagonal_at(p, origin); }
    const std::array across{p.x, p.y, p.x, p.y};
    const std::array depth{p.y, extent - 1 - p.x, extent - 1 - p.y, p.x};
    for (int side = 0; side < 4; ++side) {
        if (!bevels[side]) { continue; }
        const auto& arm = edges[side];
        const auto opening = beveled_opening(arm, bevels[side], depth[side]);
        const int a = across[side];
        if ((a >= opening.first && a < arm.first) || (a >= arm.last && a < opening.last)) {
            return surface::pavement;
        }
    }
    const bool priority_bend = priority != 0 && bend_centerline;
    surface result = surface::roadside;
    for (int i = 0; i < 4; ++i) {
        const auto& arm = edges[i];
        if (arm.width() == 0) { continue; }
        const int a = across[i];
        const int d = depth[i];
        const auto& opposite = edges[(i + 2) % 4];
        const bool on_priority = (priority & (1U << i)) != 0;
        int first = arm.first;
        int last = arm.last;
        int limit = middle - 1;
        if ((arms == 2 || (on_priority && !priority_bend)) && opposite.width()) {
            // Keep the seam flat for two rows, then blend both approaches into the same width.
            const int blend = std::clamp(d - 1, 0, middle - 2);
            const int steps = 2 * (middle - 2);
            first = (first * (steps - blend) + opposite.first * blend) / steps;
            last = (last * (steps - blend) + opposite.last * blend + steps - 1) / steps;
        } else if (arms == 1) {
            limit += 8;
            if (location == setting::rural && d > middle + 3) {
                first += d - middle - 3;
                last -= d - middle - 3;
            }
        } else if (location == setting::urban) {
            if (arms == 2) {
                // Carry each arm to the far curb of the other to form a square bend.
                const auto& clockwise = edges[(i + 1) % 4];
                const auto& counterclockwise = edges[(i + 3) % 4];
                const auto& turning = clockwise.width() ? clockwise : counterclockwise;
                const bool from_low = i == 0 || i == 3;
                limit = from_low ? turning.last - 1 : extent - 1 - turning.first;
            }
        } else {
            limit += arm.width() / 2;
            // Round the back of a bend and the unused quadrant of a junction.
            if (d >= middle
                && centered_distance(a) * centered_distance(a)
                           + (2 * (d - middle) + 1) * (2 * (d - middle) + 1)
                       > arm.width() * arm.width()) {
                continue;
            }
        }
        if (d > limit || a < first || a >= last) { continue; }
        bool overlaps_throat = false;
        for (int j = 0; j < 4; ++j) {
            const auto& branch = edges[j];
            if (j == i || branch.width() == 0) { continue; }
            // At a smaller branch's opening, the arterial still owns its curb.
            if (location == setting::rural && arm.major && !branch.major && !branch.fixed) {
                continue;
            }
            if ((depth[j] == 0 || (d >= 2 && depth[j] == 1))
                && (across[j] < branch.first || across[j] >= branch.last)) {
                overlaps_throat = true;
            }
        }
        if (overlaps_throat) { continue; }
        if (result == surface::roadside) { result = surface::pavement; }

        if ((priority != 0 && !on_priority && d >= (location == setting::urban ? 3 : 1))
            || (priority_bend && on_priority && d >= middle)
            || (priority == 0 && arms >= 3 && d >= 4) || (arms == 1 && d >= middle)
            || (arms == 2 && !opposite.width() && d >= middle - (bend_centerline ? 0 : 1))) {
            continue;
        }
        const int phase = i % 2 == 0 ? origin.y + p.y : origin.x + p.x;
        const int yellow_phase = i % 2 == 0 ? phase : -phase - 1;
        const bool center = a == middle - 1 || a == middle;
        if (center && arm.markings == paint::solid_yellow) {
            result = i % 2 == 0 ? surface::solid_ns : surface::solid_ew;
        } else if (
            center && positive_mod(yellow_phase, 4) != 0
            && (arm.markings == paint::dashed_yellow || (arm.markings == paint::bridge && d > 0))) {
            result = surface::yellow;
        } else if (
            result == surface::pavement && location == setting::rural && arm.major && !arm.fixed
            && (a == 5 || a == 18) && (solid_bend == 0 || d < 4) && positive_mod(phase, 6) < 3
            && (opposite.width() || arms != 2 || d < middle - 1)
            && (!opposite.width() || opposite.major || d < 7)) {
            result = i % 2 == 0 ? surface::white_ns : surface::white_ew;
        }
    }
    if (result != surface::roadside) {
        if (solid_bend != 0) {
            if (const auto marking = major_bend_marking(solid_bend, p)) { return *marking; }
        }
        if (bend_centerline && centered_distance(p.x) == 1 && centered_distance(p.y) == 1) {
            return surface::yellow;
        }
    }
    return result;
}

auto layout::name() const -> std::string {
    switch (strongest) {
        case road_network::road_class::local:
            return _("Small Road");
        case road_network::road_class::collector:
            return _("Road");
        case road_network::road_class::arterial:
            return _("Major Road");
        case road_network::road_class::unclassified:
            return location == setting::rural && arms > 0 ? _("Road") : std::string{};
    }
    return {};
}

auto layout::sprite() const -> std::string {
    switch (strongest) {
        case road_network::road_class::local:
            return "om_rural_road_small";
        case road_network::road_class::arterial:
            return "om_rural_road_major";
        default:
            return {};
    }
}

} // namespace road_profile
