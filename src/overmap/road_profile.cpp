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
#include <cstdlib>
#include <optional>
#include <ranges>

namespace road_profile {
namespace {

constexpr int extent = SEEX * 2;
constexpr int middle = extent / 2;
constexpr edge local_road{6, 18};
constexpr edge usual_road{4, 20, paint::dashed_yellow};
constexpr edge major_road{0, extent, paint::solid_yellow, true};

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

auto is_rural(overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain) -> bool {
    if (p.z() != 0 || !is_ordinary(terrain)) { return false; }
    const auto where = buffer.get_existing_om_global(p);
    return where && !where.om->overmap_special_at(where.local)
        && !in_settlement(*where.om, where.local.xy());
}

auto legacy_edge(const oter_t& fixed, const oter_t& rural, om_direction::type towards_rural)
    -> edge {
    edge result = usual_road;
    result.fixed = true;
    const auto& type = fixed.get_type_id().str();
    if (type == "bridgehead_ground" || type == "damhead_ground") {
        result.markings = paint::bridge;
        return result;
    }
    if (!is_ordinary(fixed)) { return result; }
    const auto back = om_direction::opposite(towards_rural);
    if (count_arms(rural) == 2 && !rural.has_connection(towards_rural)
        && !(count_arms(fixed) == 2 && !fixed.has_connection(back))) {
        const bool left = rural.has_connection(om_direction::turn_left(towards_rural));
        const bool forward_is_north_or_east =
            towards_rural == om_direction::type::north || towards_rural == om_direction::type::east;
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
    return arm.width() == 0 ? 0
         : arm.major        ? 3
         : !arm.fixed && arm.width() == local_road.width()
             ? 1
             : 2;
}

auto connection_edge(
    overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain, om_direction::type dir)
    -> edge {
    if (!is_ordinary(terrain) || !terrain.has_connection(dir)) { return {}; }
    const auto q = p + om_direction::displace(dir);
    const auto& other = *buffer.ter_existing(q);
    const auto back = om_direction::opposite(dir);
    if (is_property_frontage(other, back)) { return {}; }
    if (!is_rural(buffer, q, other)) {
        const auto target = buffer.get_existing_om_global(q);
        // A property's access link is not a road arm unless the road continues into it.
        if (target && target.om->overmap_special_at(target.local)
            && !road_network::is_road(*target.om, target.local)) {
            return {};
        }
        return legacy_edge(other, terrain, back);
    }
    const auto kind = buffer.road_class_at(p, q);
    if (kind == road_network::road_class::arterial) { return major_road; }
    return kind == road_network::road_class::local ? local_road : usual_road;
}

auto excludes_corner(edge arm, om_direction::type towards_corner) -> bool {
    const bool first =
        towards_corner == om_direction::type::north || towards_corner == om_direction::type::west;
    return arm.width() > 0 && (first ? arm.first > 0 : arm.last < extent);
}

auto is_bend(unsigned mask) -> bool {
    return std::popcount(mask) == 2 && mask != 0b0101 && mask != 0b1010;
}

auto positive_mod(int value, int period) -> int { return (value % period + period) % period; }

auto centered_distance(int across) -> int { return std::abs(2 * across - (extent - 1)); }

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

auto resolve(overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain) -> layout {
    if (!is_rural(buffer, p, terrain)) { return {}; }

    std::array<edge, 4> edges{};
    for (const auto dir : om_direction::all) {
        auto& arm = edges[static_cast<int>(dir)];
        arm = connection_edge(buffer, p, terrain, dir);
        if (!arm.major) { continue; }

        using direction = om_direction::type;
        const auto q = p + om_direction::displace(dir);
        const auto& other = *buffer.ter_existing(q);
        const bool vertical = dir == direction::north || dir == direction::south;
        const auto back = om_direction::opposite(dir);
        const auto conflicts = [&](direction side) {
            const auto here = connection_edge(buffer, p, terrain, side);
            const auto there = connection_edge(buffer, q, other, side);
            if (excludes_corner(here, dir) || excludes_corner(there, back)) { return true; }
            // A connected major arm can carry a corner conflict from the fourth seam.
            const auto offset = om_direction::displace(side);
            const auto far_conflicts =
                [&](edge adjacent, const tripoint_abs_omt& from, direction along) {
                    return adjacent.major
                        && excludes_corner(
                               connection_edge(buffer, from, *buffer.ter_existing(from), along),
                               om_direction::opposite(side));
                };
            return far_conflicts(here, p + offset, dir) || far_conflicts(there, q + offset, back);
        };
        if (conflicts(vertical ? direction::west : direction::north)) { arm.first = 1; }
        if (conflicts(vertical ? direction::east : direction::south)) { arm.last = extent - 1; }
    }
    return layout(edges);
}

layout::layout(std::array<edge, 4> connections): edges(connections), rural(true) {
    unsigned main = 0;
    unsigned occupied = 0;
    unsigned fixed = 0;
    unsigned marked = 0;
    unsigned solid = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& arm = edges[i];
        const int rank = profile_rank(arm);
        if (rank == 0) { continue; }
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

auto layout::at(point p, point origin) const -> surface {
    const std::array across{p.x, p.y, p.x, p.y};
    const std::array depth{p.y, extent - 1 - p.x, extent - 1 - p.y, p.x};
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
            if (d > middle + 3) {
                first += d - middle - 3;
                last -= d - middle - 3;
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
            if (j == i || edges[j].width() == 0) { continue; }
            if ((depth[j] == 0 || (d >= 2 && depth[j] == 1))
                && (across[j] < edges[j].first || across[j] >= edges[j].last)) {
                overlaps_throat = true;
            }
        }
        if (overlaps_throat) { continue; }
        if (result == surface::roadside) { result = surface::pavement; }

        if ((priority != 0 && !on_priority && d != 0)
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
            result == surface::pavement && arm.major && (a == 5 || a == 18)
            && (solid_bend == 0 || d < 4) && positive_mod(phase, 6) < 3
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
    switch (highest_rank) {
        case 1:
            return _("Small road");
        case 2:
            return _("Road");
        case 3:
            return _("Major road");
        default:
            return {};
    }
}

auto layout::sprite() const -> std::string {
    if (!rural) { return {}; }
    switch (highest_rank) {
        case 1:
            return "om_rural_road_small";
        case 3:
            return "om_rural_road_major";
        default:
            return {};
    }
}

} // namespace road_profile
