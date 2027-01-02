#include "city_footprint.h"
#include "city_layout_observer.h"
#include "debug.h"
#include "line.h"
#include "om_direction.h"
#include "overmap.h"
#include "overmap_connection.h"
#include "overmap_generation_plan.h"
#include "overmap_location.h"
#include "overmap_special.h"
#include "regional_settings.h"
#include "rng.h"
#include "road_profile.h"
#include "simple_pathfinding.h"
#include "utils/scoped_rng.h"
#include "weighted_list.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <tuple>
#include <unordered_map>

namespace {
struct frontage {
    point_om_omt land;
    point_om_omt road;
    om_direction::type facing;
    road_network::road_class street_class;
};

struct unit {
    std::vector<point_om_omt> tiles;
    std::vector<frontage> slots;
};

struct district {
    const citygen::profile* profile;
    const citygen::district_role* role;
    citygen::neighborhood result;
    const std::set<point_om_omt>* pad = nullptr;
};

struct property_pose {
    tripoint_om_omt origin;
    om_direction::type rotation;
};

auto is_surface_road_access(const overmap_special_connection& connection) -> bool {
    return connection.p.z() == 0 && connection.connection.str() == "local_road";
}

auto vehicle_frontage_fits(
    const overmap& om, const citygen::building& entry, const property_pose& pose,
    const auto& connected_street) -> bool {
    const auto served = [&](const auto& requirement) {
        const auto& [offset, original] = requirement;
        const auto opening = original.rotated(pose.rotation);
        const auto lot = pose.origin + om_direction::rotate(offset, pose.rotation);
        return connected_street(lot.xy() + om_direction::displace(opening.side))
            && road_profile::serves_vehicle_opening(om, lot, opening);
    };
    for (auto it = entry.vehicle_frontage.begin(); it != entry.vehicle_frontage.end(); ++it) {
        const auto& opening = it->second;
        if (opening.required) {
            if (!served(*it)) { return false; }
        } else if (
            std::none_of(entry.vehicle_frontage.begin(), it,
                         [&](const auto& earlier) {
                             return earlier.second.alternative == opening.alternative;
                         })
            && std::none_of(it, entry.vehicle_frontage.end(), [&](const auto& other) {
                   return other.second.alternative == opening.alternative && served(other);
               })) {
            return false;
        }
    }
    return true;
}

auto try_property_pose(const citygen::building& entry, const frontage& slot, const auto& accept)
    -> bool {
    const bool rotatable = entry.special->is_rotatable();
    const auto facing = rotatable ? slot.facing : om_direction::type::north;
    for (const auto& con : entry.special->connections) {
        if (!is_surface_road_access(con)) { continue; }
        auto rotation = facing;
        do {
            const property_pose pose{
                tripoint_om_omt{slot.road, 0} - om_direction::rotate(con.p, rotation), rotation};
            if (std::ranges::any_of(
                    entry.surface,
                    [&](const auto& offset) {
                        return pose.origin + om_direction::rotate(offset, rotation)
                            == tripoint_om_omt{slot.land, 0};
                    })
                && accept(pose)) {
                return true;
            }
            rotation = om_direction::turn_right(rotation);
        } while (rotatable && rotation != facing);
    }
    for (const auto& [offset, opening] : entry.vehicle_frontage) {
        auto rotation = facing;
        do {
            if (om_direction::add(opening.side, rotation) == slot.facing
                && accept(property_pose{
                    tripoint_om_omt{slot.land, 0} - om_direction::rotate(offset, rotation),
                    rotation})) {
                return true;
            }
            rotation = om_direction::turn_right(rotation);
        } while (rotatable && rotation != facing);
    }
    const tripoint_rel_omt origin_offset{};
    const auto anchor = std::ranges::find(entry.surface, origin_offset);
    const auto& frontage_offset =
        anchor != entry.surface.end()
            ? *anchor
            : *std::ranges::min_element(entry.surface, {}, [](const auto& p) {
                  return std::tuple{p.y(), std::abs(p.x()), p.x()};
              });
    auto rotation = facing;
    do {
        if (accept(property_pose{
                tripoint_om_omt{slot.land, 0} - om_direction::rotate(frontage_offset, rotation),
                rotation})) {
            return true;
        }
        rotation = om_direction::turn_right(rotation);
    } while (
        rotatable && rotation != facing
        && entry.special->get_subtype() == overmap_special_subtype::mutable_);
    return false;
}

template <typename T> void shuffle_slots(std::vector<T>& slots) {
    for (int last = static_cast<int>(slots.size()) - 1; last > 0; --last) {
        std::swap(slots[last], slots[rng(0, last)]);
    }
}

auto compatible(const citygen::building& building, const citygen::profile& profile) -> bool {
    return !profile.excluded_forms.contains(building.form)
        && std::ranges::any_of(profile.mix, [&](const auto& choice) {
               return choice.role == building.role;
           });
}

auto remaining_allowance(
    const citygen::building& entry, const citygen::occurrence_allowances& allowances) -> int {
    const auto it = allowances.find(entry.occurrence_from);
    return it == allowances.end() ? 0 : it->second;
}

auto spans_for(const std::set<std::pair<int, int>>& yx) -> std::vector<citygen::row_span> {
    std::vector<citygen::row_span> spans;
    for (const auto& [y, x] : yx) {
        if (!spans.empty() && spans.back().y == y && spans.back().last_x + 1 == x) {
            spans.back().last_x = x;
        } else {
            spans.push_back({y, x, x});
        }
    }
    return spans;
}

struct surface_access {
    const overmap_connection* connection;
    pf::directed_path<point_om_omt> path;
    cube_direction direction;
};

constexpr int junction_spacing = 4;

// Count occupied ground tiles, so upper floors and empty courtyards do not
// disqualify otherwise compact properties. Apply the same limits to reserved
// anchors, saved pads and ordinary infill.
auto fits_settlement(const citygen::building& entry, int size) -> bool {
    const auto area = entry.surface.size();
    if (area >= 16) { return size >= 10; }
    if (area >= 6) { return size >= 6; }
    return area < 4 || size >= 4;
}

auto preferred_size(const std::array<int, 2>& range) -> int { return (range[0] + range[1]) / 2; }

auto city_land(oter_id terrain) -> bool {
    static const overmap_location_id land("land");
    return !terrain->is_linear() && land->test(terrain);
}

constexpr int small_town_size = 5;

auto square_radius(const city& town) -> int {
    return overmap_generation::settlement_radius(town.size);
}
} // namespace

citygen::development_footprint::development_footprint(const city& town, point_abs_om area)
    : center_(town.pos),
      area_(area) {
    const int radius = square_radius(town);
    if (town.size <= small_town_size) {
        bounds_ = rectangles_[0] =
            {center_ - point(radius, radius), center_ + point(radius + 1, radius + 1)};
        return;
    }

    // Derive the footprint seed from saved coordinates so local mapgen can reproduce it.
    const auto seed = overmap_generation::
        sample(overmap_generation::sample(0, {area.x(), area.y()}), {center_.x(), center_.y()});
    const auto roll = [&](unsigned int key, unsigned int count) {
        return static_cast<int>(overmap_generation::mix(seed, key) % count);
    };
    const auto percent = [](int size, int scale) { return (size * scale + 50) / 100; };
    const int diameter = 2 * radius + 1;
    const int length = percent(diameter, 118 + roll(0, 31));
    const bool transpose = roll(1, 2) == 0;
    const auto corner = [&](int along, int across) {
        return center_ + (transpose ? point(across, along) : point(along, across));
    };
    const int sides = town.size >= 9 && roll(2, 2) ? 2 : 1;

    struct extension {
        int start;
        int width;
        int depth;
    };
    std::array<extension, 2> wings{};
    int added_area = 0;
    for (int i = 0; i < sides; ++i) {
        const unsigned int key = 3 + 3 * i;
        const int width = percent(length, 52 + roll(key, 15));
        const int start = (length - width) * roll(key + 1, 5) / 4;
        const int depth =
            percent(diameter, sides == 1 ? 22 + roll(key + 2, 17) : 20 + roll(key + 2, 9));
        wings[i] = {start, width, depth};
        added_area += width * depth;
    }

    // Each wing overlaps the full width of the core and protrudes on its own side.
    // Only its protruding area counts against the original square's area budget.
    const int width = (diameter * diameter - added_area + length / 2) / length;
    const int left = -length / 2;
    const int top = -width / 2;
    const int bottom = top + width;
    const bool flip = roll(9, 2) == 0;
    rectangles_[0] = {corner(left, top), corner(left + length, bottom)};
    int min_across = top;
    int max_across = bottom;
    for (int i = 0; i < sides; ++i) {
        const auto [start, span, depth] = wings[i];
        const bool upper = (i == 0) == flip;
        const int lo = upper ? top - depth : top;
        const int hi = upper ? bottom : bottom + depth;
        rectangles_[i + 1] = {corner(left + start, lo), corner(left + start + span, hi)};
        min_across = std::min(min_across, lo);
        max_across = std::max(max_across, hi);
    }
    bounds_ = {corner(left, min_across), corner(left + length, max_across)};
}

auto citygen::development_footprint::contains(point_om_omt p) const -> bool {
    return bounds_.contains(p)
        && std::ranges::any_of(rectangles_, [&](const auto& rect) { return rect.contains(p); });
}

auto citygen::development_footprint::distance_to(point_om_omt p) const -> int {
    int distance = std::numeric_limits<int>::max();
    for (const auto& rect : rectangles_) {
        if (rect.p_min.x() >= rect.p_max.x() || rect.p_min.y() >= rect.p_max.y()) { continue; }
        const int dx = std::max({rect.p_min.x() - p.x(), p.x() - rect.p_max.x() + 1, 0});
        const int dy = std::max({rect.p_min.y() - p.y(), p.y() - rect.p_max.y() + 1, 0});
        distance = std::min(distance, std::max(dx, dy));
    }
    return distance;
}

auto citygen::development_footprint::within_gap(const development_footprint& other, int gap) const
    -> bool {
    const auto shift =
        (project_to<coords::omt>(other.area_) - project_to<coords::omt>(area_)).raw();
    const auto nearby = [&](const auto& a, const auto& b) {
        return a.p_min.x() < a.p_max.x() && b.p_min.x() < b.p_max.x()
            && a.p_min.x() - b.p_max.x() - shift.x < gap
            && b.p_min.x() + shift.x - a.p_max.x() < gap
            && a.p_min.y() - b.p_max.y() - shift.y < gap
            && b.p_min.y() + shift.y - a.p_max.y() < gap;
    };
    return nearby(bounds_, other.bounds_) && std::ranges::any_of(rectangles_, [&](const auto& a) {
               return std::ranges::any_of(other.rectangles_, [&](const auto& b) {
                   return nearby(a, b);
               });
           });
}

auto citygen::development_footprint::owns(std::span<const city> towns, point_om_omt p) const
    -> bool {
    if (!contains(p)) { return false; }
    const auto town_rank = std::tuple{square_dist(center_, p), center_};
    return std::ranges::none_of(towns, [&](const auto& other) {
        const int distance = square_dist(other.pos, p);
        return distance <= 2 * square_radius(other) + 1
            && std::tuple{distance, other.pos} < town_rank
            && development_footprint(other, area_).contains(p);
    });
}

auto overmap::plan_city(const city& town, const std::set<point_om_omt>& streets, unsigned int seed)
    const -> citygen::settlement_plan {
    const auto& config = get_mapgen_settings().city_spec.neighborhoods;
    constexpr int chunk_size = 4;
    const auto footprint = citygen::development_footprint(town, pos());
    const auto [min, max] = footprint.bounds();
    std::set<point_om_omt> vacant;
    for (int y = min.y(); y < max.y(); ++y) {
        for (int x = min.x(); x < max.x(); ++x) {
            const auto p = point_om_omt(x, y);
            const tripoint_om_omt tile{p, 0};
            if (inbounds(tile, 1) && city_land(ter(tile)) && !ter(tile)->is_lake()
                && !ter(tile)->is_lake_shore() && !streets.contains(p)
                && !unique_site_tiles.contains(tile) && !overmap_special_placements.contains(tile)
                && footprint.owns(cities, p)) {
                vacant.insert(p);
            }
        }
    }
    if (vacant.empty()) { return {}; }

    std::map<point_om_omt, int> unit_at;
    std::vector<std::vector<point_om_omt>> units;
    const auto chunk = [](point_om_omt p) { return point(p.x() / chunk_size, p.y() / chunk_size); };
    for (const auto p : vacant) {
        if (!unit_at.try_emplace(p, units.size()).second) { continue; }
        auto& cells = units.emplace_back(1, p);
        for (size_t i = 0; i < cells.size(); ++i) {
            for (const auto dir : om_direction::all) {
                const auto q = cells[i] + om_direction::displace(dir);
                if (chunk(q) == chunk(p) && vacant.contains(q)
                    && unit_at.try_emplace(q, units.size() - 1).second) {
                    cells.push_back(q);
                }
            }
        }
    }
    std::vector<citygen::allocation_unit> graph(units.size());
    const auto extent = max - min;
    std::vector<int> contact_distance(units.size(), extent.x() + extent.y());
    std::vector<int> main_class(units.size(), 0);
    for (size_t i = 0; i < units.size(); ++i) {
        auto& node = graph[i];
        node.area = static_cast<int>(units[i].size());
        for (const auto p : units[i]) {
            for (const auto street : streets) {
                contact_distance[i] = std::min(contact_distance[i], manhattan_dist(p, street));
            }
            for (const auto dir : om_direction::all) {
                const auto delta = om_direction::displace(dir);
                auto q = p + delta;
                if (streets.contains(q)) {
                    for (const auto along : om_direction::all) {
                        const auto kind =
                            road_class_at({q, 0}, {q + om_direction::displace(along), 0});
                        if (kind) {
                            main_class[i] = std::max(main_class[i], static_cast<int>(*kind));
                        }
                    }
                    q += delta;
                }
                const auto next = unit_at.find(q);
                if (next != unit_at.end() && next->second != static_cast<int>(i)) {
                    node.neighbors.push_back(next->second);
                }
            }
        }
        std::ranges::sort(node.neighbors);
        node.neighbors
            .erase(std::unique(node.neighbors.begin(), node.neighbors.end()), node.neighbors.end());
    }

    // Land without even a coarse connection to the backbone cannot make up a recipe's capacity.
    std::vector<int> reachable;
    std::vector<bool> seen(units.size(), false);
    for (size_t i = 0; i < units.size(); ++i) {
        if (contact_distance[i] == 1) {
            seen[i] = true;
            reachable.push_back(i);
        }
    }
    for (size_t i = 0; i < reachable.size(); ++i) {
        for (int next : graph[reachable[i]].neighbors) {
            if (!seen[next]) {
                seen[next] = true;
                reachable.push_back(next);
            }
        }
    }
    const int area = std::accumulate(reachable.begin(), reachable.end(), 0, [&](int sum, int i) {
        return sum + graph[i].area;
    });
    const auto allocation_rng = scoped_rng(overmap_generation::mix(seed, 2));
    for (const auto& recipe : config.recipes) {
        if (town.size < recipe.minimum_size) { continue; }
        citygen::settlement_plan plan;
        std::vector<citygen::allocation_seed> seeds;
        std::set<std::string> selected;
        std::set<int> taken;
        bool viable = true;
        for (const auto& role : recipe.districts) {
            const int budget = area * role.share / 100;
            if (budget >= role.minimum_area) {
                for (const auto& name : role.ordered_profiles(selected)) {
                    const auto& profile = config.profiles.at(name);
                    const bool core = seeds.empty();
                    auto choices = reachable;
                    const auto center = core ? town.pos : units[seeds.front().unit].front();
                    std::ranges::sort(choices, {}, [&](int i) {
                        const int distance = manhattan_dist(units[i].front(), center);
                        const int depth = preferred_size(profile.block_depth);
                        return std::tuple{
                            core ? contact_distance[i] : std::abs(contact_distance[i] - depth),
                            core || role.edge ? -main_class[i] : 0,
                            role.edge ? -distance : distance, -graph[i].area, i};
                    });
                    const auto choose = std::ranges::find_if(choices, [&](int i) {
                        return !taken.contains(i) && contact_distance[i] <= town.size + 1
                            && (recipe.districts.size() == 1 || graph[i].area >= 2);
                    });
                    if (choose == choices.end()) { continue; }
                    taken.insert(*choose);
                    selected.insert(name);
                    seeds.push_back({*choose, budget});
                    plan.districts.push_back({&profile, &role, budget, {}});
                    break;
                }
            }
            if ((plan.districts.empty() || plan.districts.back().role != &role) && !role.optional) {
                viable = false;
                break;
            }
        }
        if (!viable || seeds.empty()) { continue; }
        const auto claims = citygen::grow(graph, seeds);
        std::vector<int> claimed(plan.districts.size(), 0);
        for (size_t i = 0; i < units.size(); ++i) {
            if (claims[i] >= 0) { claimed[claims[i]] += graph[i].area; }
        }
        for (size_t i = 0; i < claimed.size(); ++i) {
            if (claimed[i] < plan.districts[i].role->minimum_area
                && !plan.districts[i].role->optional) {
                viable = false;
            }
        }
        if (!viable) { continue; }
        for (const auto& [p, i] : unit_at) {
            const int owner = claims[i];
            if (owner >= 0 && claimed[owner] >= plan.districts[owner].role->minimum_area) {
                plan.owners.emplace(p, owner);
            }
        }
        // Preserve a pad only when an actual eligible large site can face an existing road.
        for (const auto& [p, owner] : plan.owners) {
            auto& district = plan.districts[owner];
            if (!district.pad.empty() || preferred_size(district.kind->block_depth) < 4) {
                continue;
            }
            for (const auto facing : om_direction::all) {
                if (!streets.contains(p + om_direction::displace(facing))) { continue; }
                for (const auto& entry : config.catalog) {
                    if ((entry.migrated() && !entry.retain_infill) || entry.surface.size() < 6
                        || entry.surface.size() > static_cast<size_t>(district.budget)
                        || !fits_settlement(entry, town.size)
                        || config.weight(entry, town.size) <= 0
                        || !compatible(entry, *district.kind)
                        || (!district.kind->characteristic.empty()
                            && !entry.preferences.contains(district.kind->characteristic))) {
                        continue;
                    }
                    const frontage
                        slot{p, p + om_direction::displace(facing), facing,
                             road_network::road_class::local};
                    if (try_property_pose(entry, slot, [&](const property_pose& pose) {
                            const auto& [origin, rotation] = pose;
                            if (!vehicle_frontage_fits(
                                    *this, entry, pose, [&](auto p) { return streets.contains(p); })
                                || std::ranges::any_of(
                                    entry.special->connections,
                                    [&](const auto& con) {
                                        const auto at =
                                            origin + om_direction::rotate(con.p, rotation);
                                        return (con.existing || is_surface_road_access(con))
                                            && !belongs_to_connection(con.connection, ter(at));
                                    })
                                || !std::ranges::all_of(
                                    entry.footprint,
                                    [&](const auto& offset) {
                                        const auto at =
                                            origin + om_direction::rotate(offset, rotation);
                                        const auto claim = plan.owners.find(at.xy());
                                        return !unique_site_tiles.contains(at)
                                            && !overmap_special_placements.contains(at)
                                            && (at.z() != 0
                                                || (claim != plan.owners.end()
                                                    && claim->second == owner));
                                    })
                                || !can_place_special(*entry.special, origin, rotation, false)) {
                                return false;
                            }
                            for (const auto& offset : entry.surface) {
                                district.pad.insert(
                                    (origin + om_direction::rotate(offset, rotation)).xy());
                            }
                            return true;
                        })) {
                        break;
                    }
                }
                if (!district.pad.empty()) { break; }
            }
        }
        plan.initial_streets = streets;
        return plan;
    }
    return {};
}

void overmap::reserve_city_properties(
    const city& town, citygen::settlement_plan& plan, const std::set<point_om_omt>& roads,
    const citygen::occurrence_allowances& allowances, std::unordered_set<tripoint_om_omt>& claims,
    unsigned int seed) {
    const auto& config = get_mapgen_settings().city_spec.neighborhoods;
    const auto footprint = citygen::development_footprint(town, pos());
    const auto& road = *overmap_connection_id("local_road");
    const auto rng = scoped_rng(overmap_generation::mix(seed, 62));
    const auto road_cache = overmap_connection::scoped_subtype_cache();
    auto available = allowances;
    std::vector<citygen::development_footprint> other_footprints;
    for (const auto& other : cities) {
        if (other.pos != town.pos) { other_footprints.emplace_back(other, pos()); }
    }
    const auto other_town = [&](point_om_omt p) {
        return std::ranges::any_of(other_footprints, [&](const auto& other) {
            return other.contains(p);
        });
    };
    const auto free = [&](tripoint_om_omt p) {
        return inbounds(p, 1) && !claims.contains(p) && !is_unique_site_reserved(p)
            && !overmap_special_placements.contains(p)
            && (p.z() != 0
                || (city_land(ter(p)) && !ter(p)->is_lake() && !ter(p)->is_lake_shore()
                    && !ter(p)->is_river() && !road_network::is_road(*this, p)));
    };
    const auto near_road = [&](point_om_omt p) {
        return std::ranges::any_of(om_direction::all, [&](const auto dir) {
            return roads.contains(p + om_direction::displace(dir));
        });
    };
    for (std::size_t i = 0; i < plan.districts.size(); ++i) {
        const int owner = static_cast<int>(i);
        auto& district = plan.districts[i];
        std::set<point_om_omt> allocated;
        for (const auto& [p, index] : plan.owners) {
            if (index == owner) { allocated.insert(p); }
        }
        if (allocated.empty()) { continue; }
        const auto can_use = [&](point_om_omt p) {
            if (plan.protected_surface.contains(p)) { return false; }
            return footprint.contains(p) ? allocated.contains(p) : !other_town(p);
        };
        const auto release =
            [&](citygen::reserved_property& property, const std::set<point_om_omt>& used,
                int transferred) {
                if (transferred == 0) { return true; }
                if (static_cast<int>(allocated.size()) - transferred
                    < district.role->minimum_area) {
                    return false;
                }
                auto kept = allocated;
                std::vector<point_om_omt> candidates;
                for (const auto p : allocated) {
                    if (!used.contains(p) && !near_road(p) && !district.pad.contains(p)
                        && !plan.protected_surface.contains(p)) {
                        candidates.push_back(p);
                    }
                }
                std::ranges::sort(candidates, {}, [&](auto p) {
                    return std::tuple{-manhattan_dist(p, town.pos), p};
                });
                const auto neighbors = [&](point_om_omt p) {
                    std::vector<point_om_omt> result;
                    for (const auto dir : om_direction::all) {
                        const auto delta = om_direction::displace(dir);
                        const auto q = p + delta;
                        const auto next = roads.contains(q) ? q + delta : q;
                        if (kept.contains(next)) { result.push_back(next); }
                    }
                    return result;
                };
                for (const auto p : candidates) {
                    const auto adjacent = neighbors(p);
                    kept.erase(p);
                    if (adjacent.size() > 1) {
                        auto reached = std::set<point_om_omt>{adjacent.front()};
                        auto queue = std::vector<point_om_omt>{adjacent.front()};
                        for (std::size_t n = 0; n < queue.size(); ++n) {
                            for (const auto q : neighbors(queue[n])) {
                                if (reached.insert(q).second) { queue.push_back(q); }
                            }
                        }
                        if (!std::ranges::all_of(adjacent, [&](auto q) {
                                return reached.contains(q);
                            })) {
                            kept.insert(p);
                            continue;
                        }
                    }
                    property.released.push_back(p);
                    if (--transferred == 0) { return true; }
                }
                return false;
            };
        std::vector<const citygen::building*> eligible;
        for (const auto& entry : config.catalog) {
            if (entry.migrated() && (entry.needs_reservation() || entry.fringe)
                && compatible(entry, *district.kind) && fits_settlement(entry, town.size)
                && entry.special->get_constraints().city_size.contains(town.size)
                && remaining_allowance(entry, available) > 0
                && (entry.anchor_only || config.weight(entry, town.size) > 0)
                && std::ssize(entry.surface) <= district.budget) {
                eligible.push_back(&entry);
            }
        }
        if (eligible.empty()) { continue; }
        const auto [lower, upper] = footprint.bounds();
        const auto road_rank = [&](point_om_omt p) {
            int rank = 0;
            for (const auto dir : om_direction::all) {
                const auto kind = road_class_at({p, 0}, {p + om_direction::displace(dir), 0});
                if (kind) { rank = std::max(rank, static_cast<int>(*kind)); }
            }
            return rank;
        };
        std::vector<point_om_omt> frontage_roads;
        for (const auto p : roads) {
            constexpr int verge = 3;
            if (p.x() >= lower.x() - verge && p.x() < upper.x() + verge
                && p.y() >= lower.y() - verge && p.y() < upper.y() + verge) {
                frontage_roads.push_back(p);
            }
        }
        std::ranges::sort(frontage_roads, {}, [&](auto p) {
            const auto distance = manhattan_dist(town.pos, p);
            return std::tuple{-road_rank(p), district.role->edge ? -distance : distance, p};
        });
        const auto try_slot = [&](const frontage& slot, const std::vector<point_om_omt>& access)
            -> std::optional<citygen::reserved_property> {
            std::vector<citygen::reserved_property> fits;
            citygen::building_pool anchors;
            citygen::building_pool regular;
            for (const auto* entry : eligible) {
                try_property_pose(*entry, slot, [&](const property_pose& pose) {
                    citygen::reserved_property
                        property{entry, owner, pose.origin, pose.rotation, {}, {}, access, {}};
                    if (!std::ranges::all_of(entry->footprint, [&](const auto offset) {
                            const auto p =
                                pose.origin + om_direction::rotate(offset, pose.rotation);
                            return free(p) && (p.z() != 0 || can_use(p.xy()));
                        })) {
                        return false;
                    }
                    if (!vehicle_frontage_fits(*this, *entry, pose, [&](auto p) {
                            return roads.contains(p);
                        })) {
                        return false;
                    }
                    std::vector<tripoint_om_omt> road_ends;
                    property.geometry = preview_city_property(
                        *entry->special, pose.origin, pose.rotation,
                        overmap_generation::sample(seed, {pose.origin.x(), pose.origin.y()}),
                        property.tiles, &road_ends);
                    if (!property.geometry || !std::ranges::all_of(road_ends, [&](auto p) {
                            return roads.contains(p.xy()) || p.xy() == slot.road;
                        })) {
                        return false;
                    }
                    std::set<point_om_omt> used;
                    for (const auto tile : property.tiles) {
                        if (!free(tile)) { return false; }
                        if (tile.z() != 0) { continue; }
                        if (!can_use(tile.xy())) { return false; }
                        used.insert(tile.xy());
                    }
                    const bool outside = std::ranges::any_of(used, [&](auto p) {
                        return !footprint.contains(p);
                    });
                    const bool peripheral = std::ranges::any_of(used, [&](auto p) {
                        return std::ranges::any_of(om_direction::all, [&](auto dir) {
                            return !footprint.contains(p + om_direction::displace(dir));
                        });
                    });
                    const bool fringe = outside || !entry->interior;
                    if (fringe && (!entry->fringe || !peripheral)) { return false; }
                    const bool belongs = std::ranges::any_of(used, [&](auto p) {
                        return allocated.contains(p)
                            || std::ranges::any_of(om_direction::all, [&](auto dir) {
                                   return allocated.contains(p + om_direction::displace(dir));
                               });
                    });
                    if (!belongs) { return false; }
                    for (const auto p : access | std::views::drop(1)) {
                        if (!used.insert(p).second) { return false; }
                    }
                    const int transferred = std::ranges::count_if(used, [&](auto p) {
                        return !allocated.contains(p);
                    });
                    if (std::ssize(used) > district.budget
                        || !release(property, used, transferred)) {
                        return false;
                    }
                    if (entry->anchor_only) {
                        anchors.add(*entry, remaining_allowance(*entry, available));
                    } else {
                        regular.add(*entry, config.weight(*entry, town.size));
                    }
                    fits.push_back(std::move(property));
                    return true;
                });
            }
            const auto* winner = anchors.pick();
            if (!winner) { winner = regular.pick(); }
            if (!winner) { return std::nullopt; }
            return std::move(*std::ranges::find(fits, winner, &citygen::reserved_property::entry));
        };
        std::optional<citygen::reserved_property> chosen;
        const auto search = [&](bool extend) {
            constexpr int max_frontage_trials = 160;
            int trials = 0;
            for (const auto p : frontage_roads) {
                for (const auto dir : om_direction::all) {
                    auto access = std::vector<point_om_omt>{p};
                    const auto delta = om_direction::displace(dir);
                    const int reach = extend ? district.kind->block_depth.back() : 1;
                    for (int step = 1; step <= reach; ++step) {
                        const auto end = p + delta * step;
                        if (extend) {
                            if (!free({end, 0}) || !can_use(end)
                                || !road.can_start_at(ter({end, 0}))) {
                                break;
                            }
                            access.push_back(end);
                        }
                        for (const auto face : om_direction::all) {
                            if ((!extend && face != dir)
                                || (extend && face == om_direction::opposite(dir))) {
                                continue;
                            }
                            const auto land = access.back() + om_direction::displace(face);
                            if (!free({land, 0}) || !can_use(land)) { continue; }
                            if (++trials > max_frontage_trials) { return false; }
                            chosen = try_slot(
                                {land, access.back(), om_direction::opposite(face),
                                 road_network::road_class::local},
                                access);
                            if (chosen) { return true; }
                        }
                    }
                }
            }
            return false;
        };
        if (!search(false) && !search(true)) { continue; }
        for (const auto tile : chosen->tiles) {
            claims.insert(tile);
            if (tile.z() == 0) { plan.protected_surface.insert(tile.xy()); }
        }
        for (const auto p : chosen->access | std::views::drop(1)) {
            claims.insert({p, 0});
            plan.protected_surface.insert(p);
        }
        for (const auto p : chosen->released) {
            plan.owners.erase(p);
            plan.protected_surface.insert(p);
        }
        --available.at(chosen->entry->occurrence_from);
        plan.properties.push_back(std::move(*chosen));
    }
}

void overmap::build_city_blocks(
    const city& town, const citygen::settlement_plan& plan, std::set<point_om_omt>& streets) {
    if (plan.owners.empty()) { return; }
    const auto& road = *overmap_connection_id("local_road");
    const auto cache = overmap_connection::scoped_subtype_cache();
    const auto footprint = citygen::development_footprint(town, pos());
    const auto owner_at = [&](point_om_omt p) {
        const auto at = plan.owners.find(p);
        return at == plan.owners.end() ? -1 : at->second;
    };
    const auto roadable = [&](point_om_omt p) {
        const tripoint_om_omt at{p, 0};
        if (!inbounds(at, 1) || !footprint.owns(cities, p) || unique_site_tiles.contains(at)
            || plan.protected_surface.contains(p) || overmap_special_placements.contains(at)
            || !city_land(ter(at)) || ter(at)->is_lake() || ter(at)->is_lake_shore()
            || !road.can_start_at(ter(at))) {
            return false;
        }
        const int owner = owner_at(p);
        return owner < 0 || !plan.districts[owner].pad.contains(p);
    };
    const auto linked = [&](point_om_omt p, point_om_omt q) {
        return road_network::linked(*this, {p, 0}, {q, 0});
    };
    const auto degree = [&](point_om_omt p) {
        return std::ranges::count_if(om_direction::all, [&](auto dir) {
            return linked(p, p + om_direction::displace(dir));
        });
    };
    const auto near_junction = [&](point_om_omt p) {
        std::vector<std::pair<point_om_omt, int>> queue{{p, 0}};
        std::set<point_om_omt> visited{p};
        for (size_t i = 0; i < queue.size(); ++i) {
            const auto [at, distance] = queue[i];
            if (distance && degree(at) >= 3) { return true; }
            if (distance + 1 == junction_spacing) { continue; }
            for (const auto dir : om_direction::all) {
                const auto q = at + om_direction::displace(dir);
                if (linked(at, q) && visited.insert(q).second) {
                    queue.emplace_back(q, distance + 1);
                }
            }
        }
        return false;
    };
    const auto tile_index = [](point_om_omt p) { return p.y() * OMAPX + p.x(); };
    std::vector<bool> street_tiles(OMAPX * OMAPY);
    for (const auto p : streets) { street_tiles[tile_index(p)] = true; }
    const auto is_street = [&](point_om_omt p) {
        return inbounds(p) && street_tiles[tile_index(p)];
    };
    std::vector<int> distances(OMAPX * OMAPY, -1);
    std::vector<point_om_omt> frontier;
    size_t expanded = 0;
    const auto reset_distances = [&] {
        for (const auto p : frontier) { distances[tile_index(p)] = -1; }
        frontier.clear();
        expanded = 0;
    };
    const auto path_distance_at_most = [&](point_om_omt from, point_om_omt to, int limit) {
        if (frontier.empty() || from != frontier.front()) {
            reset_distances();
            frontier.push_back(from);
            distances[tile_index(from)] = 0;
        }
        const auto target = tile_index(to);
        // Continue the same search for other candidates from this street tile.
        while (distances[target] < 0 && expanded < frontier.size()) {
            const auto p = frontier[expanded];
            const int distance = distances[tile_index(p)];
            if (distance >= limit) { break; }
            ++expanded;
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (!inbounds(q) || distances[tile_index(q)] >= 0 || !linked(p, q)) { continue; }
                distances[tile_index(q)] = distance + 1;
                frontier.push_back(q);
            }
        }
        return distances[target] >= 0 && distances[target] <= limit;
    };
    const auto frontage_available = [&](point_om_omt p) {
        return owner_at(p) >= 0 && city_land(ter({p, 0}));
    };
    std::vector<bool> frontage_marks(OMAPX * OMAPY);
    std::vector<point_om_omt> added_frontage;
    const auto gain = [&](const std::vector<point_om_omt>& points) {
        for (const auto p : points) { frontage_marks[tile_index(p)] = true; }
        int lost = 0;
        for (const auto p : points) {
            if (is_street(p)) { continue; }
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (is_street(q) && frontage_available(p)) {
                    ++lost;
                    break;
                }
            }
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (!inbounds(q) || frontage_marks[tile_index(q)] || !frontage_available(q)) {
                    continue;
                }
                if (std::ranges::none_of(om_direction::all, [&](auto side) {
                        return is_street(q + om_direction::displace(side));
                    })) {
                    frontage_marks[tile_index(q)] = true;
                    added_frontage.push_back(q);
                }
            }
        }
        const int added = static_cast<int>(added_frontage.size());
        for (const auto p : points) { frontage_marks[tile_index(p)] = false; }
        for (const auto p : added_frontage) { frontage_marks[tile_index(p)] = false; }
        added_frontage.clear();
        return added - lost;
    };
    const auto link_mask = [&](point_om_omt p) {
        unsigned mask = 0;
        for (const auto dir : om_direction::all) {
            if (linked(p, p + om_direction::displace(dir))) { mask |= 1u << static_cast<int>(dir); }
        }
        return mask;
    };
    const auto commit = [&](const std::vector<point_om_omt>& points, road_network::road_class kind) {
        std::vector<unsigned> before;
        pf::directed_path<point_om_omt> path;
        for (size_t i = 0; i < points.size(); ++i) {
            const auto p = points[i];
            auto direction = om_direction::type::invalid;
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (i + 1 < points.size() && q == points[i + 1]) { direction = dir; }
            }
            // A straight street needs room for frontage between it and the next
            // street. A single offset at a bend or junction is still legitimate.
            if (i > 0 && i + 1 < points.size() && path.nodes.back().dir == direction) {
                for (const auto side :
                     {om_direction::turn_left(direction), om_direction::turn_right(direction)}) {
                    const auto offset = om_direction::displace(side);
                    if (linked(p + offset, points[i - 1] + offset)
                        && linked(p + offset, points[i + 1] + offset)) {
                        return false;
                    }
                }
            }
            before.push_back(link_mask(p));
            path.nodes.emplace_back(p, direction);
        }
        if (!commit_city_access([&] {
                if (!build_connection(road, path, 0)) { return false; }
                for (size_t i = 0; i < points.size(); ++i) {
                    const auto p = points[i];
                    const auto after = link_mask(p);
                    unsigned planned = 0;
                    if (i + 1 < points.size()) {
                        planned |= 1u << static_cast<int>(path.nodes[i].dir);
                    }
                    if (i > 0) {
                        planned |=
                            1u << static_cast<int>(om_direction::opposite(path.nodes[i - 1].dir));
                    }
                    // The general connection builder also joins adjacent roads. Those
                    // extra links were not checked for block geometry or frontage.
                    if ((after & planned) != planned || (after & ~(before[i] | planned))
                        || (std::popcount(before[i]) < 3 && std::popcount(after) >= 3
                            && near_junction(p))) {
                        return false;
                    }
                }
                return true;
            })) {
            return false;
        }
        classify_road_path(path, kind);
        streets.insert(points.begin(), points.end());
        for (const auto p : points) { street_tiles[tile_index(p)] = true; }
        reset_distances();
        return true;
    };
    const auto profile_for =
        [&](point_om_omt from, om_direction::type dir) -> const citygen::profile* {
        const auto p = from + om_direction::displace(dir);
        if (const int owner = owner_at(p); owner >= 0) { return plan.districts[owner].kind; }
        for (const auto side : {om_direction::turn_left(dir), om_direction::turn_right(dir)}) {
            const auto q = p + om_direction::displace(side);
            if (frontage_available(q)) { return plan.districts[owner_at(q)].kind; }
        }
        return nullptr;
    };
    int max_link_width = 0;
    int max_link_depth = 0;
    for (const auto& district : plan.districts) {
        max_link_width = std::max(max_link_width, district.kind->block_length[1] + 1);
        max_link_depth = std::max(max_link_depth, district.kind->block_depth[1] + 1);
    }
    struct candidate {
        std::vector<point_om_omt> points;
        bool loop;
        bool shortcut;
        int benefit;
        int departure;
        int dimension_error;
        int shape_cost;
        int offset_cost;
    };
    const auto serves = [&](point_om_omt street, point_om_omt branch) {
        std::array<int, 4> districts;
        std::ranges::transform(om_direction::all, districts.begin(), [&](auto dir) {
            const auto p = street + om_direction::displace(dir);
            return p != branch && frontage_available(p) ? owner_at(p) : -1;
        });
        return districts;
    };
    const auto shortcut = [&](const std::vector<point_om_omt>& path, bool loop, bool collectors) {
        if (loop) { return false; }
        const auto from = path.front();
        const auto to = path.back();
        const bool from_backbone = !collectors && plan.initial_streets.contains(from);
        const bool to_backbone = !collectors && plan.initial_streets.contains(to);
        const auto first = serves(from, path[1]);
        const auto last = serves(to, path[path.size() - 2]);
        const bool useful =
            (from_backbone
             && (to_backbone || std::ranges::any_of(last, [](int id) { return id >= 0; })))
            || std::ranges::any_of(first, [&](int a) {
                   return a >= 0
                       && (to_backbone
                           || std::ranges::any_of(last, [&](int b) { return b >= 0 && a != b; }));
               });
        return useful
            && !path_distance_at_most(
                   from, to, static_cast<int>(path.size()) - 1 + junction_spacing);
    };
    const auto collector_frontage = [&](const std::vector<point_om_omt>& path) {
        const int a = owner_at(path[1]);
        const int b = owner_at(path[path.size() - 2]);
        return a >= 0 && b >= 0 && a != b;
    };
    const auto needed_frontage = [](bool collectors, bool loop) {
        if (collectors) { return 12; }
        return loop ? 4 : 8;
    };
    const auto deviation = [](int steps, const std::array<int, 2>& preference) {
        const int tiles = steps - 1;
        return std::max({0, preference[0] - tiles, tiles - preference[1]});
    };
    const auto short_leg = [](int steps) { return std::max(0, junction_spacing - steps); };
    const auto candidates = [&](bool collectors) {
        std::vector<candidate> result;
        std::vector<std::int8_t> roadability(OMAPX * OMAPY, -1);
        const auto can_pave = [&](point_om_omt p) {
            if (!inbounds(p, 1)) { return false; }
            auto& cached = roadability[tile_index(p)];
            if (cached < 0) { cached = roadable(p); }
            return cached != 0;
        };
        std::unordered_map<point_om_omt, bool> blocked_junctions;
        const auto blocked_junction = [&](point_om_omt p) {
            const auto [it, inserted] = blocked_junctions.try_emplace(p);
            if (inserted) { it->second = degree(p) < 3 && near_junction(p); }
            return it->second;
        };
        std::unordered_map<point_om_omt, std::array<int, 4>> offsets;
        const auto offset_cost = [&](point_om_omt p, om_direction::type branch) {
            auto& costs = offsets.try_emplace(p, std::array{-2, -2, -2, -2}).first->second;
            auto& cost = costs[static_cast<int>(branch)];
            if (cost != -2) { return cost; }
            const auto bit = [](om_direction::type dir) { return 1u << static_cast<int>(dir); };
            const auto left = om_direction::turn_left(branch);
            const auto right = om_direction::turn_right(branch);
            const auto through = bit(left) | bit(right);
            const auto opposing_tee = through | bit(om_direction::opposite(branch));
            const auto links = link_mask(p);
            if (links == opposing_tee) { return cost = -1; }
            cost = 0;
            if (links != through) { return cost; }
            // Only look along the same straight street, not through the wider network.
            for (const auto dir : {left, right}) {
                const auto delta = om_direction::displace(dir);
                for (int step = 1; step <= junction_spacing + 2; ++step) {
                    const auto adjacent = link_mask(p + delta * step);
                    if (adjacent == opposing_tee) {
                        cost = std::max(cost, junction_spacing + 3 - step);
                    }
                    if (adjacent != through) { break; }
                }
            }
            return cost;
        };
        const auto contact = [&](point_om_omt p) { return is_street(p) && road.has(ter({p, 0})); };
        for (const auto from : streets) {
            if (!road.has(ter({from, 0})) || blocked_junction(from)) { continue; }
            const int departure = degree(from);
            for (const auto dir : om_direction::all) {
                const auto across = om_direction::displace(dir);
                if (!can_pave(from + across)) { continue; }
                const auto* profile = profile_for(from, dir);
                const auto add =
                    [&](const std::vector<point_om_omt>& path, bool loop, int dimension_error,
                        int shape_cost, om_direction::type return_branch) {
                        const auto to = path.back();
                        const int steps = static_cast<int>(path.size()) - 1;
                        if (steps < junction_spacing || blocked_junction(to)) { return; }
                        const bool saves_distance = shortcut(path, loop, collectors);
                        if (collectors && !loop && !saves_distance && !collector_frontage(path)) {
                            return;
                        }
                        const int service = gain(path);
                        if (!saves_distance && service < needed_frontage(collectors, loop)) {
                            return;
                        }
                        result.push_back(
                            {path, loop, saves_distance, service, departure, dimension_error,
                             shape_cost, offset_cost(from, dir) + offset_cost(to, return_branch)});
                    };
                std::vector<point_om_omt> line{from};
                const int max_width = profile ? profile->block_length[1] + 1 : max_link_width;
                const int max_depth = profile ? profile->block_depth[1] + 1 : max_link_depth;
                for (int step = 1; step <= std::max(max_width, max_depth); ++step) {
                    const auto q = from + across * step;
                    line.push_back(q);
                    if (contact(q)) {
                        add(line, false, profile ? deviation(step, profile->block_length) : 0, 0,
                            om_direction::opposite(dir));
                        break;
                    }
                    if (!can_pave(q)) { break; }
                    if (step > max_depth) { continue; }
                    for (const auto along_dir :
                         {om_direction::turn_left(dir), om_direction::turn_right(dir)}) {
                        const auto along = om_direction::displace(along_dir);
                        auto side = line;
                        for (int width = 1; width <= max_width; ++width) {
                            const auto corner = q + along * width;
                            side.push_back(corner);
                            const int error =
                                profile ? deviation(step, profile->block_depth)
                                              + deviation(width, profile->block_length)
                                        : 0;
                            if (contact(corner)) {
                                add(side, false, error, 1 + short_leg(step) + short_leg(width),
                                    om_direction::opposite(along_dir));
                                break;
                            }
                            if (!can_pave(corner)) { break; }
                            if (!profile || width < junction_spacing
                                || step < profile->block_depth[0] + 1) {
                                continue;
                            }
                            // Allow a winding frontage to close a block, but prefer the
                            // return leg to meet the same axis as the departure.
                            for (int back = 1; back <= step + 2; ++back) {
                                const auto to = corner - across * back;
                                if (contact(to)) {
                                    if (back >= 2) {
                                        auto loop = side;
                                        for (int i = 1; i <= back; ++i) {
                                            loop.push_back(corner - across * i);
                                        }
                                        add(loop, true,
                                            error + deviation(back, profile->block_depth),
                                            2 + std::abs(step - back) + short_leg(step)
                                                + short_leg(back),
                                            dir);
                                    }
                                    break;
                                }
                                if (!can_pave(to)) { break; }
                            }
                        }
                    }
                }
            }
        }
        std::ranges::sort(result, {}, [](const auto& entry) {
            return std::tuple{
                entry.offset_cost > 0,
                entry.shape_cost != 0,
                entry.offset_cost + entry.shape_cost + entry.dimension_error,
                !entry.shortcut,
                -entry.benefit,
                -entry.departure,
                entry.points.size(),
                entry.points.front(),
                entry.points.back()};
        });
        return result;
    };
    const auto plan_links = [&](bool collectors) {
        for (const auto& next : candidates(collectors)) {
            if ((degree(next.points.front()) < 3 && near_junction(next.points.front()))
                || (degree(next.points.back()) < 3 && near_junction(next.points.back()))
                || !std::ranges::all_of(next.points.begin() + 1, next.points.end() - 1, roadable)) {
                continue;
            }
            const bool serves_frontage =
                (!collectors || next.loop || collector_frontage(next.points))
                && gain(next.points) >= needed_frontage(collectors, next.loop);
            if (!serves_frontage && !shortcut(next.points, next.loop, collectors)) { continue; }
            commit(
                next.points,
                collectors ? road_network::road_class::collector : road_network::road_class::local);
        }
    };
    if (town.size >= 6 && plan.districts.size() > 1) { plan_links(true); }
    const auto [min, max] = footprint.bounds();
    const auto extent = max - min;
    const int diameter = std::max(extent.x(), extent.y());
    for (int pass = 0; town.size >= 3 && pass <= diameter / junction_spacing; ++pass) {
        const auto previous = streets.size();
        plan_links(false);
        if (streets.size() == previous) { break; }
    }
    const auto existing = streets;
    for (const auto from : existing) {
        const auto branches = degree(from);
        if (!road.has(ter({from, 0})) || branches < 2 || (branches < 3 && near_junction(from))) {
            continue;
        }
        for (const auto dir : om_direction::all) {
            const auto delta = om_direction::displace(dir);
            const auto* profile = profile_for(from, dir);
            if (!profile) { continue; }
            const int length = std::min({town.size, preferred_size(profile->block_length), 5});
            std::vector<point_om_omt> stub{from};
            for (int step = 1; step <= length && roadable(from + delta * step); ++step) {
                stub.push_back(from + delta * step);
            }
            bool built = false;
            while (stub.size() >= 2) {
                if (gain(stub) >= (town.size > 2 ? 3 : 1)
                    && commit(stub, road_network::road_class::local)) {
                    built = true;
                    break;
                }
                stub.pop_back();
            }
            if (built) { break; }
        }
    }
}

auto overmap::commit_city_properties(
    const city& town, citygen::settlement_plan& plan, std::set<point_om_omt>& streets,
    citygen::occurrence_allowances& allowances, std::unordered_set<tripoint_om_omt>& claims)
    -> std::vector<citygen::neighborhood> {
    const auto& road = *overmap_connection_id("local_road");
    std::vector<citygen::neighborhood> results;
    for (const auto& property : plan.properties) {
        const auto& entry = *property.entry;
        const auto& district = plan.districts[property.owner];
        const bool has_access = property.access.size() > 1;
        for (const auto& tile : property.tiles) { claims.erase(tile); }
        for (const auto p : property.access | std::views::drop(1)) { claims.erase({p, 0}); }
        pf::directed_path<point_om_omt> access;
        if (has_access) {
            for (std::size_t i = 0; i < property.access.size(); ++i) {
                auto dir = om_direction::type::invalid;
                if (i + 1 < property.access.size()) {
                    const auto delta = property.access[i + 1] - property.access[i];
                    const auto match = std::ranges::find_if(om_direction::all, [&](auto direction) {
                        return om_direction::displace(direction) == delta.raw();
                    });
                    if (match != om_direction::all.end()) { dir = *match; }
                }
                access.nodes.emplace_back(property.access[i], dir);
            }
        }
        const bool ready =
            remaining_allowance(entry, allowances) > 0
            && std::ranges::none_of(
                property.tiles,
                [&](auto p) {
                    return claims.contains(p) || is_unique_site_reserved(p)
                        || overmap_special_placements.contains(p)
                        || (p.z() == 0 && (!city_land(ter(p)) || road_network::is_road(*this, p)));
                })
            && can_place_special(*entry.special, property.origin, property.rotation, false)
            && commit_city_access([&] {
                   return (!has_access
                           || (build_connection(road, access, 0)
                               && std::ranges::adjacent_find(
                                      access.nodes,
                                      [&](auto& a, auto& b) {
                                          return !road_network::
                                              linked(*this, {a.pos, 0}, {b.pos, 0});
                                      })
                                      == access.nodes.end()))
                       && prepare_city_connections(
                              *entry.special, property.origin, property.rotation, town,
                              *property.geometry, claims)
                       && vehicle_frontage_fits(
                              *this, entry, {property.origin, property.rotation}, [&](auto p) {
                                  return streets.contains(p)
                                      || std::ranges::contains(property.access, p);
                              });
               });
        if (!ready) {
            for (const auto& tile : property.tiles) {
                if (tile.z() == 0) { plan.protected_surface.erase(tile.xy()); }
            }
            for (const auto p : property.access | std::views::drop(1)) {
                plan.protected_surface.erase(p);
            }
            for (const auto p : property.released) {
                plan.owners.emplace(p, property.owner);
                plan.protected_surface.erase(p);
            }
            continue;
        }
        const auto written = place_special(
            *entry.special, property.origin, property.rotation, town, false, false,
            property.geometry.get(), true, true);
        if (written.empty()) {
            debugmsg("Prepared settlement property '%s' wrote no tiles", entry.id);
            continue;
        }
        --allowances.at(entry.occurrence_from);
        if (has_access) {
            classify_road_path(access, road_network::road_class::local);
            streets.insert(property.access.begin(), property.access.end());
        }
        auto& result = results.emplace_back();
        result.profile = district.kind->id;
        result.center = town.pos;
        result.target_area = district.budget;
        const auto role = io::enum_to_string(entry.role);
        ++result.attempts[role];
        ++result.placements[role];
        std::set<std::pair<int, int>> assigned;
        for (const auto& tile : written) {
            if (tile.z() != 0) { continue; }
            assigned.emplace(tile.y(), tile.x());
            generated_neighborhood_tiles_.emplace(tile.xy(), ter(tile));
        }
        for (const auto p : property.access | std::views::drop(1)) {
            assigned.emplace(p.y(), p.x());
            generated_neighborhood_tiles_.emplace(p, ter({p, 0}));
        }
        result.spans = spans_for(assigned);
        if (citygen::observe_placement) {
            citygen::observe_placement(
                *this, town,
                {entry.id, entry.role, district.kind->id, property.origin,
                 om_direction::get_num_cw_rotations(property.rotation) * 90});
        }
    }
    return results;
}

auto overmap::develop_city(
    const city& town, const overmap_connection& road, const std::set<point_om_omt>& streets,
    unsigned int seed, citygen::occurrence_allowances& allowances,
    const citygen::settlement_plan* plan, std::vector<citygen::neighborhood> results)
    -> std::vector<citygen::neighborhood> {
    const auto& config = get_mapgen_settings().city_spec.neighborhoods;
    const auto weight = [&](const citygen::building& entry) {
        if (!fits_settlement(entry, town.size)) { return 0; }
        if (entry.migrated() && !entry.retain_infill
            && (!plan || entry.needs_reservation() || !entry.interior
                || !entry.special->get_constraints().city_size.contains(town.size)
                || remaining_allowance(entry, allowances) <= 0)) {
            return 0;
        }
        return config.weight(entry, town.size);
    };
    const auto allocation_rng = scoped_rng(overmap_generation::mix(seed, 2));
    const auto local_cache = overmap_connection::scoped_subtype_cache();
    const auto footprint = citygen::development_footprint(town, pos());
    const auto vacant = [&](point_om_omt p) {
        const tripoint_om_omt tile{p, 0};
        return inbounds(p, 1) && city_land(ter(tile)) && !streets.contains(p)
            && (!plan
                || (footprint.owns(cities, p) && !ter(tile)->is_lake()
                    && !ter(tile)->is_lake_shore() && !plan->protected_surface.contains(p)))
            && !overmap_special_placements.contains(tile) && !unique_site_tiles.contains(tile)
            && !generated_neighborhood_tiles_.contains(p);
    };
    const auto planned_owner = [&](point_om_omt p) {
        if (!plan) { return -1; }
        const auto it = plan->owners.find(p);
        return it == plan->owners.end() ? -1 : it->second;
    };
    const auto frontage_allowed = [&](point_om_omt land, point_om_omt street) {
        // Subdivision streets do not open new lots outside the provisional plan.
        return !plan || plan->owners.empty() || planned_owner(land) >= 0
            || plan->initial_streets.contains(street);
    };
    const auto adjacent_road = [&](point_om_omt p, om_direction::type dir) {
        const auto other = p + om_direction::displace(dir);
        return streets.contains(other) && road_network::linked(*this, {p, 0}, {other, 0});
    };
    const auto facing_class = [&](point_om_omt p, om_direction::type side) {
        auto kind = road_network::road_class::local;
        for (const auto dir : {om_direction::turn_left(side), om_direction::turn_right(side)}) {
            const auto next = p + om_direction::displace(dir);
            if (const auto edge = road_class_at({p, 0}, {next, 0})) {
                kind = std::max(kind, *edge);
            }
        }
        return kind;
    };
    const auto degree = [&](point_om_omt p) {
        return std::ranges::count_if(om_direction::all, [&](auto dir) {
            return adjacent_road(p, dir);
        });
    };

    // Group each side of straight streets into short runs; shared corner lots go to the first run.
    std::vector<unit> units;
    std::map<point_om_omt, int> unit_at;
    std::set<point_om_omt> seen_frontage;
    for (const auto& street : streets) {
        if (!road.has(ter({street, 0}))) { continue; }
        for (const auto side : om_direction::all) {
            const auto across = om_direction::displace(side);
            if (!vacant(street + across) || !frontage_allowed(street + across, street)
                || seen_frontage.contains(street + across)) {
                continue;
            }
            unit next;
            const int owner = planned_owner(street + across);
            const auto add = [&](point_om_omt from) {
                const auto p = from + across;
                if (!vacant(p) || planned_owner(p) != owner || !frontage_allowed(p, from)
                    || !seen_frontage.insert(p).second) {
                    return false;
                }
                unit_at.emplace(p, static_cast<int>(units.size()));
                next.tiles.push_back(p);
                next.slots.push_back(
                    {p, from, om_direction::opposite(side), facing_class(from, side)});
                return true;
            };
            add(street);
            if (degree(street) == 2) {
                for (const auto along :
                     {om_direction::turn_left(side), om_direction::turn_right(side)}) {
                    auto current = street;
                    while (next.slots.size() < 5 && adjacent_road(current, along)) {
                        current += om_direction::displace(along);
                        if (degree(current) != 2 || !adjacent_road(current, along)
                            || !add(current)) {
                            break;
                        }
                    }
                }
            }
            units.push_back(std::move(next));
        }
    }
    if (units.empty()) { return results; }

    // All frontage has priority over rear tiles. Grow two more layers into buildable terrain.
    std::vector<point_om_omt> frontier;
    for (const auto& [p, index] : unit_at) { frontier.push_back(p); }
    for (int depth = 0; depth < 2; ++depth) {
        auto next = std::vector<point_om_omt>();
        for (const auto& p : frontier) {
            const int index = unit_at.at(p);
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (vacant(q) && planned_owner(q) == planned_owner(p)
                    && unit_at.emplace(q, index).second) {
                    next.push_back(q);
                    units[index].tiles.push_back(q);
                }
            }
        }
        frontier = std::move(next);
    }

    std::vector<citygen::allocation_unit> graph(units.size());
    for (size_t i = 0; i < units.size(); ++i) {
        graph[i].area = static_cast<int>(units[i].tiles.size());
    }
    const auto add_edge = [&](int i, point_om_omt q) {
        const auto match = unit_at.find(q);
        if (match != unit_at.end() && match->second != i) {
            graph[i].neighbors.push_back(match->second);
        }
    };
    for (const auto& [p, i] : unit_at) {
        for (const auto dir : om_direction::all) {
            const auto delta = om_direction::displace(dir);
            const auto q = p + delta;
            add_edge(i, q);
            if (streets.contains(q) && road.has(ter({q, 0}))) { add_edge(i, q + delta); }
        }
    }
    for (auto& node : graph) {
        std::ranges::sort(node.neighbors);
        node.neighbors
            .erase(std::unique(node.neighbors.begin(), node.neighbors.end()), node.neighbors.end());
    }

    const auto fit =
        [&](const citygen::building& entry, const property_pose& pose, const auto& allowed) {
            if (!std::ranges::all_of(entry.footprint, [&](const auto& offset) {
                    const auto p = pose.origin + om_direction::rotate(offset, pose.rotation);
                    return !overmap_special_placements.contains(p) && !unique_site_tiles.contains(p)
                        && (p.z() != 0 || (allowed(p.xy()) && vacant(p.xy())));
                })) {
                return false;
            }
            return std::ranges::all_of(
                       entry.special->connections,
                       [&](const auto& con) {
                           const auto p = pose.origin + om_direction::rotate(con.p, pose.rotation);
                           return inbounds(p, 1)
                               && (!con.existing || belongs_to_connection(con.connection, ter(p)));
                       })
                && can_place_special(*entry.special, pose.origin, pose.rotation, false)
                && vehicle_frontage_fits(*this, entry, pose, [&](auto p) {
                       return streets.contains(p);
                   });
        };
    const auto try_pose =
        [&](const citygen::building& entry, const frontage& slot, const auto& allowed,
            const auto& accept) {
            return try_property_pose(entry, slot, [&](const property_pose& pose) {
                return fit(entry, pose, allowed) && accept(pose);
            });
        };

    const auto characteristic_fits =
        [&](const citygen::profile& profile, const frontage& slot, const auto& allowed) {
            return std::ranges::any_of(config.catalog, [&](const auto& entry) {
                return weight(entry) > 0 && compatible(entry, profile)
                    && (profile.characteristic.empty()
                        || entry.preferences.contains(profile.characteristic))
                    && try_pose(entry, slot, allowed, [](const auto&) { return true; });
            });
        };
    std::vector<int> owners;
    std::vector<district> districts;
    if (plan) {
        auto slots_per_owner = std::vector<int>(plan->districts.size(), 0);
        for (const auto& next : units) {
            const int owner = planned_owner(next.slots.front().land);
            if (owner >= 0) { slots_per_owner[owner] += next.slots.size(); }
        }
        std::vector<int> survived(plan->districts.size(), -1);
        for (size_t i = 0; i < plan->districts.size(); ++i) {
            const auto& next = plan->districts[i];
            if (!slots_per_owner[i]) { continue; }
            const auto allows = [&](auto p) {
                return planned_owner(p) == static_cast<int>(i)
                    && (unit_at.contains(p) || next.pad.contains(p));
            };
            if (plan->districts.size() > 1 && !std::ranges::any_of(units, [&](const auto& u) {
                    return allows(u.slots.front().land)
                        && std::ranges::any_of(u.slots, [&](const auto& slot) {
                               return characteristic_fits(*next.kind, slot, allows);
                           });
                })) {
                continue;
            }
            survived[i] = static_cast<int>(districts.size());
            citygen::neighborhood result;
            result.profile = next.kind->id;
            result.center = town.pos;
            result.target_area = next.budget;
            districts.push_back({next.kind, next.role, std::move(result), &next.pad});
        }
        for (const auto& next : units) {
            const int owner = planned_owner(next.slots.front().land);
            owners.push_back(owner < 0 ? -1 : survived[owner]);
        }
    }
    // Keep the frontage-first recipe for island towns and for an ordinary town with no viable plan.
    if (districts.empty()) {
        for (const auto& recipe : config.recipes) {
            if (town.size < recipe.minimum_size) { continue; }
            districts.clear();
            std::vector<citygen::allocation_seed> seeds;
            std::set<std::string> selected;
            auto seed_taken = std::vector<bool>(units.size(), false);
            bool viable = true;
            for (const auto& role : recipe.districts) {
                const auto budget = static_cast<int>(unit_at.size()) * role.share / 100;
                if (budget < role.minimum_area) {
                    if (role.optional) { continue; }
                    viable = false;
                    break;
                }
                std::vector<int> choices(units.size());
                std::iota(choices.begin(), choices.end(), 0);
                const bool center =
                    recipe.districts.size() > 1 && &role == &recipe.districts.front();
                const auto focus =
                    seeds.empty() ? town.pos : units[seeds.front().unit].slots.front().road;
                const auto& preferred_profile = config.profiles.at(role.profiles.front().id);
                const bool quiet_housing =
                    preferred_profile.excluded_forms.contains("apartments")
                    && std::ranges::max_element(
                           preferred_profile.mix, {}, &citygen::mix_entry::weight)
                               ->role
                           == oter_land_use::residential;
                const auto order = [&](int i) {
                    const auto& slot = units[i].slots.front();
                    const auto distance = manhattan_dist(slot.road, focus);
                    const auto branches = degree(slot.road);
                    const auto kind = static_cast<int>(slot.street_class);
                    return std::tuple{
                        quiet_housing         ? kind
                        : center || role.edge ? -kind
                        : slot.street_class == road_network::road_class::collector
                            ? -1
                            : 0,
                        center ? -branches
                        : quiet_housing && branches > 2
                            ? 1
                            : 0,
                        role.edge ? -distance : distance, i};
                };
                std::ranges::sort(choices, {}, order);
                bool seeded = false;
                for (const auto& id : role.ordered_profiles(selected)) {
                    const auto& profile = config.profiles.at(id);
                    for (const int i : choices) {
                        if (seed_taken[i]) { continue; }
                        const auto nearby = [&](point_om_omt p) {
                            const auto k = unit_at.find(p);
                            return k != unit_at.end() && !seed_taken[k->second]
                                && (k->second == i
                                    || std::ranges::binary_search(graph[i].neighbors, k->second));
                        };
                        if (recipe.districts.size() > 1
                            && !std::ranges::any_of(units[i].slots, [&](const auto& slot) {
                                   return characteristic_fits(profile, slot, nearby);
                               })) {
                            continue;
                        }
                        citygen::neighborhood result;
                        result.profile = id;
                        result.center = town.pos;
                        result.target_area = budget;
                        districts.push_back({&profile, &role, std::move(result)});
                        selected.insert(id);
                        seeds.push_back({i, budget});
                        seed_taken[i] = true;
                        seeded = true;
                        break;
                    }
                    if (seeded) { break; }
                }
                if (!seeded && !role.optional) {
                    viable = false;
                    break;
                }
            }
            if (!viable || districts.empty()) { continue; }
            owners = citygen::grow(graph, seeds);
            for (size_t i = 0; i < districts.size(); ++i) {
                const auto owner = static_cast<int>(i);
                auto area = 0;
                bool has_fit = recipe.districts.size() == 1;
                const auto in_district = [&](point_om_omt p) {
                    const auto k = unit_at.find(p);
                    return k != unit_at.end() && owners[k->second] == owner;
                };
                for (size_t j = 0; j < units.size(); ++j) {
                    if (owners[j] != owner) { continue; }
                    area += graph[j].area;
                    has_fit =
                        has_fit || std::ranges::any_of(units[j].slots, [&](const auto& slot) {
                            return characteristic_fits(*districts[i].profile, slot, in_district);
                        });
                }
                if (has_fit && area >= districts[i].role->minimum_area) { continue; }
                if (!districts[i].role->optional) {
                    viable = false;
                    break;
                }
                std::ranges::replace(owners, owner, -1);
            }
            if (viable) { break; }
            districts.clear();
        }
    }
    if (districts.empty()) { return results; }
    if (plan) {
        std::vector<int> frontier;
        for (size_t i = 0; i < owners.size(); ++i) {
            if (owners[i] >= 0 && !districts[owners[i]].role->edge) {
                frontier.push_back(static_cast<int>(i));
            }
        }
        for (size_t i = 0; i < frontier.size(); ++i) {
            for (const auto neighbor : graph[frontier[i]].neighbors) {
                if (owners[neighbor] < 0) {
                    owners[neighbor] = owners[frontier[i]];
                    frontier.push_back(neighbor);
                }
            }
        }
    } else {
        const auto initial_owners = owners;
        auto remaining_area = std::vector<int>();
        for (const auto& district : districts) {
            remaining_area.push_back(district.result.target_area);
        }
        for (size_t i = 0; i < units.size(); ++i) {
            if (owners[i] >= 0) { remaining_area[owners[i]] -= graph[i].area; }
        }
        for (size_t i = 0; i < units.size(); ++i) {
            if (owners[i] != -1) { continue; }
            for (const auto other : graph[i].neighbors) {
                const int neighbor = initial_owners[other];
                if (neighbor < 0 || districts[neighbor].role->edge
                    || remaining_area[neighbor] < graph[i].area) {
                    continue;
                }
                owners[i] = neighbor;
                remaining_area[neighbor] -= graph[i].area;
                break;
            }
        }
    }

    for (size_t district_index = 0; district_index < districts.size(); ++district_index) {
        auto& district = districts[district_index];
        const auto owner = static_cast<int>(district_index);
        std::vector<frontage> slots;
        for (size_t i = 0; i < units.size(); ++i) {
            if (owners[i] == owner) {
                slots.insert(slots.end(), units[i].slots.begin(), units[i].slots.end());
            }
        }
        if (slots.empty()) { continue; }
        const auto belongs = [&](point_om_omt p) {
            const auto k = unit_at.find(p);
            return k != unit_at.end() && owners[k->second] == owner;
        };
        std::set<std::pair<int, int>> assigned;
        const auto district_seed = overmap_generation::
            mix(overmap_generation::mix(seed, 5), static_cast<unsigned int>(district_index));

        const auto place_at = [&](const citygen::building& entry, const frontage& slot,
                                  const property_pose& pose, const auto& allowed) {
            const auto& [origin, rotation] = pose;
            std::vector<surface_access> access;
            const auto planning_cache = overmap_connection::scoped_subtype_cache();
            const auto planning_rng = scoped_rng(
                overmap_generation::sample(district_seed, {slot.land.x(), slot.land.y()}));
            std::shared_ptr<const planned_special_geometry> geometry;
            if (entry.migrated() && !entry.retain_infill) {
                if (remaining_allowance(entry, allowances) <= 0) { return false; }
                std::vector<tripoint_om_omt> tiles;
                geometry = preview_city_property(
                    *entry.special, origin, rotation,
                    overmap_generation::sample(district_seed, {origin.x(), origin.y()}), tiles);
                if (!geometry || !commit_city_access([&] {
                        return prepare_city_connections(
                            *entry.special, origin, rotation, town, *geometry, {});
                    })) {
                    return false;
                }
            }
            for (const auto& con : entry.special->connections) {
                if (geometry) { break; }
                if (!is_surface_road_access(con)) { continue; }
                const auto p = origin + om_direction::rotate(con.p, rotation);
                if (belongs_to_connection(con.connection, ter(p))) { continue; }
                if (con.existing) { return false; }
                const auto route_ok = [&](const tripoint_om_omt& tile) {
                    return (streets.contains(tile.xy())
                            || (allowed(tile.xy()) && (vacant(tile.xy()) || road.has(ter(tile)))))
                        && !overmap_special_placements.contains(tile)
                        && !generated_neighborhood_tiles_.contains(tile.xy())
                        && std::ranges::none_of(entry.surface, [&](const auto& part) {
                               return origin + om_direction::rotate(part, rotation) == tile;
                           });
                };
                if (!con.connection->can_start_at(ter(p))) { return false; }
                auto path =
                    lay_out_connection(*con.connection, slot.road, p.xy(), 0, false, route_ok);
                if (path.nodes.empty()) { return false; }
                const auto direction =
                    con.initial_dir == cube_direction::last
                        ? cube_direction::last
                        : con.initial_dir + rotation;
                access.push_back({&*con.connection, std::move(path), direction});
            }
            if (!access.empty() && !commit_city_access([&] {
                    return std::ranges::all_of(
                               access,
                               [&](const auto& connector) {
                                   const auto& nodes = connector.path.nodes;
                                   if (!build_connection(*connector.connection, connector.path, 0,
                                                         connector.direction)) {
                                       return false;
                                   }
                                   return !plan
                                       || std::ranges::adjacent_find(nodes, [&](const auto& a,
                                                                                const auto& b) {
                                              return !road_network::
                                                  linked(*this, {a.pos, 0}, {b.pos, 0});
                                          }) == nodes.end();
                               })
                        && fit(entry, pose, allowed);
                })) {
                return false;
            }
            // Only the winning fit writes terrain. Reuse the special's underground and grid
            // logic.
            const auto written = place_special(
                *entry.special, origin, rotation, town, false, false, geometry.get(), true,
                static_cast<bool>(geometry));
            if (written.empty()) { return false; }
            if (entry.migrated() && remaining_allowance(entry, allowances) > 0) {
                --allowances.at(entry.occurrence_from);
            }
            for (const auto& p : written) {
                if (p.z() != 0) { continue; }
                assigned.emplace(p.y(), p.x());
                generated_neighborhood_tiles_.emplace(p.xy(), ter(p));
            }
            ++district.result.placements[io::enum_to_string(entry.role)];
            if (citygen::observe_placement) {
                citygen::observe_placement(
                    *this, town,
                    {entry.id, entry.role, district.profile->id, origin,
                     om_direction::get_num_cw_rotations(rotation) * 90});
            }
            return true;
        };
        const auto place =
            [&](const citygen::building& entry, const frontage& slot, const auto& allowed) {
                return try_pose(entry, slot, allowed, [&](const property_pose& pose) {
                    return place_at(entry, slot, pose, allowed);
                });
            };

        std::vector<const citygen::mix_entry*> opportunities;
        {
            const auto mix_rng = scoped_rng(overmap_generation::mix(district_seed, 3));
            const auto& mix = district.profile->mix;
            auto sorted_mix = std::vector<const citygen::mix_entry*>();
            for (const auto& choice : mix) { sorted_mix.push_back(&choice); }
            shuffle_slots(sorted_mix);
            const auto total =
                std::accumulate(mix.begin(), mix.end(), 0, [](int sum, auto& choice) {
                    return sum + choice.weight;
                });
            const int count = static_cast<int>(slots.size());
            std::ranges::stable_sort(sorted_mix, [&](auto a, auto b) {
                return (count * a->weight) % total > (count * b->weight) % total;
            });
            for (const auto* choice : sorted_mix) {
                opportunities.insert(opportunities.end(), count * choice->weight / total, choice);
            }
            size_t i = 0;
            while (opportunities.size() < slots.size()) {
                opportunities.push_back(sorted_mix[i++]);
            }
            const auto reserved =
                std::ranges::find(results, district.profile->id, &citygen::neighborhood::profile);
            if (reserved != results.end()) {
                const auto spent = std::ranges::find_if(opportunities, [&](const auto* choice) {
                    return reserved->placements.contains(io::enum_to_string(choice->role));
                });
                if (spent != opportunities.end()) { opportunities.erase(spent); }
            }
            shuffle_slots(opportunities);

            auto nonres = [](const auto* choice) {
                return choice->role == oter_land_use::commercial
                    || choice->role == oter_land_use::institutional;
            };
            if (districts.size() == 1 && slots.size() >= 3
                && std::ranges::none_of(opportunities, nonres)) {
                const auto choice = std::ranges::find_if(mix, [&](const auto& entry) {
                    return nonres(&entry);
                });
                if (choice != mix.end()) { opportunities.back() = &*choice; }
            }
            shuffle_slots(slots);
            citygen::building_pool anchors;
            citygen::building_pool pad_anchors;
            for (const auto& entry : config.catalog) {
                if (entry.surface.size() < 3 || !compatible(entry, *district.profile)
                    || !std::ranges::any_of(opportunities, [&](const auto* choice) {
                           return choice->role == entry.role;
                       })) {
                    continue;
                }
                anchors.add(entry, weight(entry));
                if (district.pad && entry.surface.size() >= 6
                    && entry.surface.size() <= district.pad->size()
                    && (district.profile->characteristic.empty()
                        || entry.preferences.contains(district.profile->characteristic))) {
                    pad_anchors.add(entry, weight(entry));
                }
            }
            const auto try_anchor = [&](const citygen::building_pool& candidates, bool use_pad) {
                for (int attempt = 0; attempt < 5; ++attempt) {
                    const auto* candidate = candidates.pick();
                    if (!candidate) { break; }
                    const auto& entry = *candidate;
                    const auto slot = std::ranges::find_if(slots, [&](const auto& s) {
                        if (use_pad && !district.pad->contains(s.land)) { return false; }
                        const bool can_use_rear_land =
                            entry.surface.size() > 9
                            && entry.surface.size()
                                   <= static_cast<size_t>(district.result.target_area);
                        const auto allowed = [&](point_om_omt p) {
                            if (use_pad) { return district.pad->contains(p); }
                            const auto k = unit_at.find(p);
                            if (k != unit_at.end() && owners[k->second] >= 0) {
                                return owners[k->second] == owner;
                            }
                            // Only the winning oversized property claims unallocated land.
                            return can_use_rear_land && square_dist(p, s.land) <= town.size;
                        };
                        return place(entry, s, allowed);
                    });
                    if (slot == slots.end()) { continue; }
                    ++district.result.attempts[io::enum_to_string(entry.role)];
                    opportunities.erase(std::ranges::find_if(opportunities, [&](const auto* c) {
                        return c->role == entry.role;
                    }));
                    return true;
                }
                return false;
            };
            if (!try_anchor(pad_anchors, true)) { try_anchor(anchors, false); }
        }

        struct property_pools {
            citygen::building_pool all;
            citygen::building_pool preferred;
            weighted_int_list<const citygen::mix_entry*> fallback;
        };
        const auto& mix = district.profile->mix;
        std::vector<property_pools> pools(mix.size());
        for (size_t i = 0; i < mix.size(); ++i) {
            const auto& choice = mix[i];
            auto& pool = pools[i];
            for (const auto& entry : config.catalog) {
                if (entry.role != choice.role
                    || district.profile->excluded_forms.contains(entry.form)) {
                    continue;
                }
                pool.all.add(entry, weight(entry));
                if (!choice.preference.empty() && entry.preferences.contains(choice.preference)) {
                    pool.preferred.add(entry, weight(entry));
                }
            }
            for (const auto& other : mix) {
                if (other.role != choice.role) { pool.fallback.add(&other, other.weight); }
            }
        }

        const auto infill_rng = scoped_rng(overmap_generation::mix(district_seed, 4));
        const auto choose_property = [&](const citygen::mix_entry& choice, const frontage& slot) {
            ++district.result.attempts[io::enum_to_string(choice.role)];
            const auto try_subset = [&](const citygen::building_pool& candidates) {
                for (int attempt = 0; attempt < 5; ++attempt) {
                    const auto* entry = candidates.pick();
                    if (!entry) { break; }
                    if (place(*entry, slot, belongs)) { return true; }
                }
                return false;
            };
            const auto& pool = pools[&choice - mix.data()];
            return (!choice.preference.empty() && x_in_y(choice.preferred_chance, 100)
                    && try_subset(pool.preferred))
                || try_subset(pool.all);
        };
        const auto main_role =
            std::ranges::max_element(district.profile->mix, {}, &citygen::mix_entry::weight)->role;
        const bool quiet_housing =
            main_role == oter_land_use::residential
            && district.profile->excluded_forms.contains("apartments");
        std::ranges::sort(slots, {}, [&](const auto& slot) {
            const auto kind = static_cast<int>(slot.street_class);
            return std::
                tuple{quiet_housing ? kind : -kind, manhattan_dist(slot.road, town.pos), slot.land};
        });
        if (districts.size() == 1) {
            const auto center = std::ranges::find_if(opportunities, [](const auto* entry) {
                return entry->role == oter_land_use::commercial
                    || entry->role == oter_land_use::institutional;
            });
            if (center != opportunities.end()) { std::iter_swap(center, opportunities.begin()); }
        }
        size_t opportunity = 0;
        for (const auto& slot : slots) {
            if (opportunity == opportunities.size()) { break; }
            if (!vacant(slot.land)) { continue; }
            const auto& choice = *opportunities[opportunity++];
            if (choose_property(choice, slot)) { continue; }
            const auto& pool = pools[&choice - mix.data()];
            if (const auto other = pool.fallback.pick()) { choose_property(**other, slot); }
        }
        if (assigned.empty()) { continue; }
        for (const auto& slot : slots) {
            if (vacant(slot.land)) {
                assigned.emplace(slot.land.y(), slot.land.x());
                generated_neighborhood_tiles_.emplace(slot.land, ter({slot.land, 0}));
            }
        }
        const auto earlier =
            std::ranges::find(results, district.result.profile, &citygen::neighborhood::profile);
        if (earlier == results.end()) {
            district.result.spans = spans_for(assigned);
            results.push_back(std::move(district.result));
        } else {
            for (const auto& span : earlier->spans) {
                for (int x = span.first_x; x <= span.last_x; ++x) { assigned.emplace(span.y, x); }
            }
            earlier->spans = spans_for(assigned);
            for (const auto& [role, count] : district.result.attempts) {
                earlier->attempts[role] += count;
            }
            for (const auto& [role, count] : district.result.placements) {
                earlier->placements[role] += count;
            }
        }
    }
    return results;
}

auto overmap::neighborhood_at(const point_om_omt& p) const -> const citygen::neighborhood* {
    const auto it = std::ranges::find_if(neighborhoods_, [&](const auto& district) {
        return std::ranges::any_of(district.spans, [&](const auto& span) {
            return span.y == p.y() && span.first_x <= p.x() && p.x() <= span.last_x;
        });
    });
    return it == neighborhoods_.end() ? nullptr : &*it;
}

void overmap::prune_neighborhoods() {
    for (auto& district : neighborhoods_) {
        std::set<std::pair<int, int>> retained;
        for (const auto& span : district.spans) {
            for (int x = span.first_x; x <= span.last_x; ++x) {
                const point_om_omt p{x, span.y};
                if (const auto it = generated_neighborhood_tiles_.find(p);
                    it != generated_neighborhood_tiles_.end() && ter({p, 0}) == it->second) {
                    retained.emplace(span.y, x);
                }
            }
        }
        district.spans = spans_for(retained);
    }
    std::erase_if(neighborhoods_, [](const auto& district) { return district.spans.empty(); });
    generated_neighborhood_tiles_.clear();
}
