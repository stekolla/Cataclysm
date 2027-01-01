#include "mission_plan.h"

#include "game.h"
#include "json.h"
#include "line.h"
#include "mission.h"
#include "options.h"
#include "overmap/city_footprint.h"
#include "overmap/om_direction.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_generation_plan.h"
#include "overmap/overmap_special.h"
#include "overmap/regional_plan.h"
#include "overmap/road_network.h"
#include "overmap/site_clearance.h"
#include "overmap/site_location.h"
#include "profession.h"
#include "regional_settings.h"
#include "scenario.h"
#include "sets_intersect.h"
#include "start_location.h"
#include "utils/scoped_rng.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace mission_plan {
namespace {
using key = std::pair<mission_type_id, tripoint_abs_omt>;

struct request {
    const mission_target_requirement* requirement;
    std::vector<overmap_special_id> specials;
};

auto requests = std::map<key, request>();
auto targets = std::map<key, tripoint_abs_omt>();
auto matches = std::unordered_map<oter_id, std::vector<key>>();
auto seed = 0u;

auto range(const mission_target_params& target) -> int {
    return target.search_range.value_or(ordinary_search_range);
}

void add(const mission_type_id& id, tripoint_abs_omt from) {
    if (!id.is_valid() || !id->planned_target) { return; }
    const auto& requirement = *id->planned_target;
    const auto& params = requirement.target;
    if (params.must_see || (!params.origin_u && !params.plan_from_special)) { return; }
    if (params.overmap_special && params.overmap_special->is_valid()
        && params.overmap_special->obj().has_flag("GLOBALLY_UNIQUE")) {
        // The world already reserves these identities and their exact footprints.
        return;
    }
    from.z() = params.z.value_or(from.z());
    requests.try_emplace({id, from}, request{&requirement, {}});
}

auto covers_area(const key& key, const request& request, point_abs_om pos) -> bool {
    const auto corner = project_to<coords::omt>(pos);
    const auto& from = key.second;
    const auto x = std::max({0, corner.x() - from.x(), from.x() - corner.x() - OMAPX + 1});
    const auto y = std::max({0, corner.y() - from.y(), from.y() - corner.y() - OMAPY + 1});
    return std::max(x, y) <= range(request.requirement->target);
}

auto valid_landmarks(
    const mission_target_requirement& requirement, tripoint_abs_omt pos, const auto& terrain,
    const auto& special_at) -> bool {
    if (requirement.landmarks.empty() && requirement.terminal_anchor.empty()) { return true; }
    auto reference = pos + requirement.target.offset.value_or(tripoint_rel_omt{});
    const auto reference_terrain = terrain(reference);
    if (!reference_terrain) { return false; }
    const auto rotation = oter_get_rotation_dir(*reference_terrain);
    for (const auto& landmark : requirement.landmarks) {
        if (!landmark.site_anchor.empty()) { continue; }
        const auto offset =
            rotation == om_direction::type::invalid
                ? landmark.offset
                : om_direction::rotate(landmark.offset, rotation);
        const auto placed = terrain(reference + offset);
        if (!placed || !is_ot_match(landmark.terrain, *placed, ot_match_type::type)
            || oter_get_rotation_dir(*placed) != rotation) {
            return false;
        }
    }
    const bool named =
        !requirement.terminal_anchor.empty()
        || std::ranges::any_of(requirement.landmarks, [](const auto& landmark) {
               return !landmark.site_anchor.empty();
           });
    if (!named) { return true; }
    const auto id = special_at(reference);
    if (!id || !id->is_valid() || (*id)->get_subtype() != overmap_special_subtype::fixed
        || (*id)->has_flag("BLOB") || !(*id)->get_nested_specials().empty()) {
        return false;
    }
    const auto& definition = id->obj();
    const auto has_anchor = [&](const std::string& name, bool needs_square) {
        const auto& anchors = definition.site_anchors();
        const auto found = std::ranges::find(anchors, name, &overmap_site::anchor::id);
        return found != anchors.end() && (!needs_square || found->square.has_value());
    };
    if ((!requirement.terminal_anchor.empty() && !has_anchor(requirement.terminal_anchor, true))
        || std::ranges::any_of(requirement.landmarks, [&](const auto& landmark) {
               return !landmark.site_anchor.empty() && !has_anchor(landmark.site_anchor, false);
           })) {
        return false;
    }
    // The same complete, unambiguous rotated footprint is required at assignment.
    const auto& footprint = definition.required_locations();
    int fits = 0;
    for (const auto& part : footprint) {
        for (const auto dir : om_direction::all) {
            if (!definition.is_rotatable() && dir != om_direction::type::north) { break; }
            if (!definition.matches_terrain_at(part.p, *reference_terrain, dir)) { continue; }
            const auto origin = reference - om_direction::rotate(part.p, dir);
            if (std::ranges::all_of(footprint, [&](const auto& other) {
                    const auto tile = origin + om_direction::rotate(other.p, dir);
                    const auto actual = terrain(tile);
                    return actual && special_at(tile) == id
                        && definition.matches_terrain_at(other.p, *actual, dir);
                })) {
                if (++fits > 1) { return false; }
            }
        }
    }
    return fits == 1;
}

auto rank(const key& key, const mission_target_params& params, tripoint_abs_omt p) {
    const auto roll = overmap_generation::sample(seed, {p.x(), p.y()});
    return std::tuple{params.random ? roll : 0u, square_dist(key.second.xy(), p.xy()), p};
}

void consider(
    tripoint_abs_omt p, oter_id id, const auto& terrain, const auto& special_at,
    const key* only = nullptr, const std::vector<key>* locked = nullptr) {
    auto [it, inserted] = matches.try_emplace(id);
    if (inserted) {
        for (const auto& [key, entry] : requests) {
            const auto& params = entry.requirement->target;
            if (is_ot_match(params.overmap_terrain, id, params.overmap_terrain_match_type)) {
                it->second.push_back(key);
            }
        }
    }
    for (const auto& key : it->second) {
        if ((only && key != *only)
            || (locked && std::binary_search(locked->begin(), locked->end(), key))) {
            continue;
        }
        const auto& entry = requests.at(key);
        const auto& params = entry.requirement->target;
        const auto distance = square_dist(key.second.xy(), p.xy());
        if (p.z() != key.second.z() || distance < params.min_distance || distance > range(params)
            || (params.overmap_special && special_at(p) != params.overmap_special)) {
            continue;
        }
        const auto previous = targets.find(key);
        if (previous != targets.end()
            && rank(key, params, previous->second) <= rank(key, params, p)) {
            continue;
        }
        // A nearby random encounter can rewrite the whole tile. Keep separate
        // encounters apart while allowing fixed sites to serve compatible quests.
        if (std::ranges::any_of(targets, [&](const auto& existing) {
                return existing.second == p && existing.first.first != key.first
                    && (params.random || requests.at(existing.first).requirement->target.random);
            })) {
            continue;
        }
        if (valid_landmarks(*entry.requirement, p, terrain, special_at)) {
            targets.insert_or_assign(key, p);
        }
    }
}

void sample_terrain(const key& key, const auto& terrain, const auto& specials) {
    const auto& [quest, from] = key;
    const auto& params = requests.at(key).requirement->target;
    if (params.overmap_special || params.overmap_terrain.empty() || targets.contains(key)) {
        return;
    }
    const auto reach = range(params);
    const auto width = 2 * reach + 1;
    if (const auto center = terrain(from)) { consider(from, *center, terrain, specials, &key); }
    constexpr int samples = 192;
    for (int i = 0; i < samples && !targets.contains(key); ++i) {
        const auto x = static_cast<int>(overmap_generation::sample(seed, {i, from.x()}) % width);
        const auto y = static_cast<int>(overmap_generation::sample(seed, {from.y(), i}) % width);
        const auto p = from + point{x - reach, y - reach};
        if (const auto id = terrain(p)) { consider(p, *id, terrain, specials, &key); }
    }
}

auto can_reserve(const overmap_special& site) -> bool {
    const auto& settings = get_mapgen_settings();
    const auto& filters = settings.overmap_feature_flag;
    if (cata::sets_intersect(filters.blacklist, site.get_flags())
        || (!filters.whitelist.empty()
            && !cata::sets_intersect(filters.whitelist, site.get_flags()))) {
        return false;
    }
    const int city_size =
        settings.city_spec.city_size >= 0
            ? settings.city_spec.city_size
            : get_option<int>("CITY_SIZE");
    if (city_size == 0 && site.requires_city()) { return false; }
    if (site.can_spawn(city_size)) { return true; }
    // An explicit quest reservation can use a city catalog entry with no
    // independent occurrences. This does not change ambient spawn allowances.
    return city_size > 0 && !site.has_flag("GLOBALLY_UNIQUE")
        && std::ranges::any_of(settings.city_spec.neighborhoods.catalog, [&](const auto& entry) {
               return entry.special == site.id;
           });
}

auto matching_specials(const mission_target_params& params) -> std::vector<overmap_special_id> {
    if (params.overmap_special) {
        return params.overmap_special->is_valid() && can_reserve(params.overmap_special->obj())
                 ? std::vector{*params.overmap_special}
                 : std::vector<overmap_special_id>{};
    }
    auto result = std::vector<overmap_special_id>();
    for (const auto& site : overmap_specials::get_all()) {
        if (site.has_flag("GLOBALLY_UNIQUE") || site.has_flag("RESTRICTED")) { continue; }
        if (std::ranges::any_of(site.all_terrains(), [&](const auto& terrain) {
                return is_ot_match(
                    params.overmap_terrain, terrain.id(), params.overmap_terrain_match_type);
            })) {
            if (can_reserve(site)) { result.push_back(site.id); }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

auto supplies_floor(const overmap_special& special, const mission_target_params& params, int z)
    -> bool {
    if (special.get_subtype() != overmap_special_subtype::fixed
        || !special.get_nested_specials().empty()) {
        return true;
    }
    return std::ranges::any_of(special.required_locations(), [&](const auto& part) {
        if (part.p.z() != z) { return false; }
        const auto& type = special.get_terrain_at(part.p);
        return type.is_valid() && std::ranges::any_of(om_direction::all, [&](const auto rotation) {
                   return (special.is_rotatable() || rotation == om_direction::type::north)
                       && is_ot_match(params.overmap_terrain, type->get_rotated(rotation),
                                      params.overmap_terrain_match_type);
               });
    });
}

auto protects_claims(
    const overmap_special& special, tripoint_om_omt origin,
    const std::set<tripoint_om_omt>& protected_tiles) -> bool {
    for (const auto rotation : om_direction::all) {
        if (!special.is_rotatable() && rotation != om_direction::type::north) { break; }
        for (const auto& part : special.required_locations()) {
            const auto tile = origin + om_direction::rotate(part.p, rotation);
            if (!overmap::inbounds(tile) || site_placement::touches_border(tile.xy())
                || protected_tiles.contains(tile)) {
                return false;
            }
        }
    }
    return true;
}
} // namespace

void reset() {
    requests.clear();
    targets.clear();
    matches.clear();
}

void prepare() {
    reset();
    seed = g->get_seed();
    for (const auto& quest : mission_type::get_all()) {
        if (!quest.planned_target || !quest.planned_target->target.plan_from_special) { continue; }
        if (const auto anchor = regional_plan::origin(
                *quest.planned_target->target.plan_from_special)) {
            add(quest.id, *anchor);
        }
    }
    for (const auto& scen : scenario::get_all()) {
        if (scen.scen_is_blacklisted()
            || (get_option<int>("CITY_SIZE") == 0 && scen.has_flag("CITY_START"))) {
            continue;
        }
        auto missions = std::set<mission_type_id>(scen.missions().begin(), scen.missions().end());
        for (const auto& prof : scen.permitted_professions()) {
            if (prof.is_valid()) {
                missions.insert(prof->missions().begin(), prof->missions().end());
            }
        }
        for (const auto& loc : scen.allowed_start_locations()) {
            if (const auto start = regional_plan::start(loc)) {
                for (const auto& quest : missions) { add(quest, *start); }
            }
        }
    }
    if (requests.empty()) { return; }
    regional_plan::visit_special_tiles([](tripoint_abs_omt p, oter_id id) {
        consider(p, id, regional_plan::terrain, regional_plan::special_at);
    });
    auto special_cache = std::map<mission_type_id, std::vector<overmap_special_id>>();
    for (auto& [key, entry] : requests) {
        if (targets.contains(key)) { continue; }
        sample_terrain(key, regional_plan::terrain, regional_plan::special_at);
        if (targets.contains(key)) { continue; }
        auto [it, fresh] = special_cache.try_emplace(key.first);
        if (fresh) { it->second = matching_specials(entry.requirement->target); }
        entry.specials = it->second;
    }
}

auto fallback_areas() -> std::vector<point_abs_om> {
    auto ordered = std::vector<std::tuple<bool, int, int, point_abs_om>>();
    for (int y = -regional_plan::radius; y <= regional_plan::radius; ++y) {
        for (int x = -regional_plan::radius; x <= regional_plan::radius; ++x) {
            const auto pos = point_abs_om{x, y};
            int needs = 0;
            int distance = 0;
            const auto center = project_to<coords::omt>(pos) + point{OMAPX / 2, OMAPY / 2};
            for (const auto& [key, entry] : requests) {
                if (targets.contains(key) || entry.specials.empty()
                    || !covers_area(key, entry, pos)) {
                    continue;
                }
                ++needs;
                distance += square_dist(center, key.second.xy());
            }
            if (needs > 0) {
                const bool unprepared = !regional_plan::terrain(tripoint_abs_omt(center, 0));
                ordered.emplace_back(unprepared, -needs, distance, pos);
            }
        }
    }
    std::ranges::sort(ordered);
    auto result = std::vector<point_abs_om>();
    for (const auto& entry : ordered) { result.push_back(std::get<3>(entry)); }
    return result;
}

auto reserve_missing(overmap& area, unsigned int world_seed) -> bool {
    const auto terrain = [&](tripoint_abs_omt p) -> std::optional<oter_id> {
        const auto cell = project_remain<coords::om>(p);
        return cell.quotient == area.pos()
                 ? std::optional{area.ter(cell.remainder_tripoint)}
                 : regional_plan::terrain(p);
    };
    const auto special_at = [&](tripoint_abs_omt p) {
        const auto cell = project_remain<coords::om>(p);
        return cell.quotient == area.pos()
                 ? area.overmap_special_at(cell.remainder_tripoint)
                 : regional_plan::special_at(p);
    };
    const auto collect = [&](const std::optional<overmap_special_id>& placed = std::nullopt) {
        auto locked = std::vector<key>();
        locked.reserve(targets.size());
        for (const auto& [claim, destination] : targets) { locked.push_back(claim); }
        for (const auto& [tile, special] : area.overmap_special_placements) {
            if (placed && special != *placed) { continue; }
            consider(project_combine(area.pos(), tile), area.ter(tile), terrain, special_at,
                     nullptr, &locked);
        }
    };
    const auto corner = project_to<coords::omt>(area.pos());
    if (!regional_plan::terrain(tripoint_abs_omt(corner, 0))) { collect(); }
    if (covered()) { return false; }
    auto road_tiles = std::set<tripoint_om_omt>();
    for (const auto& [edge, kind] : area.road_classes_) {
        for (const auto tile : {edge.first, edge.second}) {
            if (tile.z() == 0 && overmap::inbounds(tile)
                && !site_placement::touches_border(tile.xy())) {
                road_tiles.insert(tile);
            }
        }
    }
    auto towns = std::vector<std::pair<int, citygen::development_footprint>>();
    towns.reserve(area.cities.size());
    for (const auto& town : area.cities) {
        towns.emplace_back(town.size, citygen::development_footprint(town, area.pos()));
    }
    auto protected_tiles = std::set<tripoint_om_omt>();
    const auto protect = [&](tripoint_abs_omt tile) {
        const auto cell = project_remain<coords::om>(tile);
        if (cell.quotient == area.pos()) { protected_tiles.insert(cell.remainder_tripoint); }
    };
    for (const auto& start : start_locations::get_all()) {
        if (const auto tile = regional_plan::start(start.id)) { protect(*tile); }
    }
    bool changed = false;
    for (const auto& [key, entry] : requests) {
        if (targets.contains(key) || !covers_area(key, entry, area.pos())) { continue; }
        sample_terrain(key, terrain, special_at);
        if (targets.contains(key)) { continue; }
        const auto& params = entry.requirement->target;
        for (const auto& [claim, tile] : targets) { protect(tile); }
        const auto center = (key.second.xy() - corner).raw();
        auto local_seed = overmap_generation::sample(world_seed, {area.pos().x(), area.pos().y()});
        for (const unsigned char byte : key.first.str()) {
            local_seed = overmap_generation::mix(local_seed, byte);
        }
        auto ordered_roads = std::vector<tripoint_om_omt>();
        for (const auto& id : entry.specials) {
            const auto& special = id.obj();
            if (!supplies_floor(special, params, key.second.z())) { continue; }
            const auto& limits = special.get_constraints();
            const bool needs_city = special.requires_city();
            if (needs_city && std::ranges::none_of(towns, [&](const auto& town) {
                    return limits.city_size.contains(town.first);
                })) {
                continue;
            }
            const int footprint = special.longest_side();
            const int max = range(params) - footprint;
            const int min = params.min_distance == 0 ? 0 : params.min_distance + footprint;
            if (max < min) { continue; }
            const int left = std::max(1, center.x - max);
            const int right = std::min(OMAPX - 2, center.x + max);
            const int top = std::max(1, center.y - max);
            const int bottom = std::min(OMAPY - 2, center.y + max);
            if (right < left || bottom < top) { continue; }
            const auto suits_city = [&](point_om_omt pos) {
                if (!needs_city && limits.city_distance.min <= 0) { return true; }
                bool qualifies = !needs_city;
                for (const auto& [size, footprint] : towns) {
                    const bool valid_size = limits.city_size.contains(size);
                    const int reach = std::
                        max(limits.city_distance.min - 1,
                            !qualifies && valid_size ? limits.city_distance.max : -1);
                    if (reach < 0) { continue; }
                    const auto bounds = footprint.bounds();
                    if (bounds.p_min.x() - pos.x() > reach || bounds.p_min.y() - pos.y() > reach
                        || pos.x() - bounds.p_max.x() >= reach
                        || pos.y() - bounds.p_max.y() >= reach) {
                        continue;
                    }
                    const auto gap = footprint.distance_to(pos);
                    if (gap < limits.city_distance.min) { return false; }
                    qualifies |= valid_size && gap <= limits.city_distance.max;
                }
                return qualifies;
            };
            const auto acceptable = [&](tripoint_om_omt origin) {
                return origin.x() >= left && origin.x() <= right && origin.y() >= top
                    && origin.y() <= bottom && square_dist(origin.xy().raw(), center) >= min
                    && protects_claims(special, origin, protected_tiles) && suits_city(origin.xy());
            };
            const auto rng = scoped_rng(local_seed);
            const auto surface_road = [](const overmap_special_connection& connection) {
                return connection.p.z() == 0 && connection.connection.str() == "local_road";
            };
            const bool has_surface_road = std::ranges::any_of(special.connections, surface_road);
            const auto geometry_fits = [&](tripoint_om_omt origin, bool require_frontage) {
                return std::ranges::any_of(om_direction::all, [&](const auto rotation) {
                    if ((!special.is_rotatable() && rotation != om_direction::type::north)
                        || (require_frontage
                            && std::ranges::none_of(special.connections, [&](const auto& connection) {
                                   return surface_road(connection)
                                       && road_network::is_road(
                                              area,
                                              origin + om_direction::rotate(connection.p, rotation));
                               }))) {
                        return false;
                    }
                    return area.can_place_special(special, origin, rotation, true);
                });
            };
            const auto& settings = get_mapgen_settings().city_spec;
            if (!special.can_spawn(
                    settings.city_size >= 0 ? settings.city_size : get_option<int>("CITY_SIZE"))
                && special.connections.empty()) {
                // Catalog-only shops must have a street and a town even when
                // their definition has no explicit connector.
                auto lots = std::vector<tripoint_om_omt>();
                auto fringe = std::vector<tripoint_om_omt>();
                auto visited = std::set<tripoint_om_omt>();
                constexpr int fringe_gap = 4;
                for (auto road : road_tiles) {
                    for (const auto dir : om_direction::all) {
                        const auto tile = road + om_direction::displace(dir);
                        if (!visited.insert(tile).second || !acceptable(tile)) { continue; }
                        int gap = fringe_gap + 1;
                        for (const auto& [size, town] : towns) {
                            const auto bounds = town.bounds();
                            if (bounds.p_min.x() - tile.x() > fringe_gap
                                || bounds.p_min.y() - tile.y() > fringe_gap
                                || tile.x() - bounds.p_max.x() >= fringe_gap
                                || tile.y() - bounds.p_max.y() >= fringe_gap) {
                                continue;
                            }
                            gap = std::min(gap, town.distance_to(tile.xy()));
                            if (gap == 0) { break; }
                        }
                        if (gap <= fringe_gap && geometry_fits(tile, false)) {
                            (gap == 0 ? lots : fringe).push_back(tile);
                        }
                    }
                }
                if ((!lots.empty() && area.place_special_custom(special, lots, world_seed) > 0)
                    || (!fringe.empty()
                        && area.place_special_custom(special, fringe, world_seed) > 0)) {
                    changed = true;
                    collect(id);
                    break;
                }
                continue;
            }
            if (has_surface_road) {
                if (ordered_roads.empty()) {
                    ordered_roads.assign(road_tiles.begin(), road_tiles.end());
                    std::ranges::sort(ordered_roads, {}, [&](tripoint_om_omt road) {
                        return std::pair{square_dist(road.xy().raw(), center), road};
                    });
                }
                auto fronts = std::vector<tripoint_om_omt>();
                constexpr int frontage_limit = 48;
                for (const auto road : ordered_roads) {
                    for (const auto& connection : special.connections) {
                        if (!surface_road(connection)) { continue; }
                        for (const auto rotation : om_direction::all) {
                            if (!special.is_rotatable() && rotation != om_direction::type::north) {
                                break;
                            }
                            const auto origin = road - om_direction::rotate(connection.p, rotation);
                            if (std::ranges::contains(fronts, origin) || !acceptable(origin)
                                || !area.can_place_special(special, origin, rotation, true)) {
                                continue;
                            }
                            fronts.push_back(origin);
                            if (std::ssize(fronts) == frontage_limit) { break; }
                        }
                        if (std::ssize(fronts) == frontage_limit) { break; }
                    }
                    if (std::ssize(fronts) == frontage_limit) { break; }
                }
                if (!fronts.empty() && area.place_special_custom(special, fronts, world_seed) > 0) {
                    changed = true;
                    collect(id);
                    break;
                }
            }
            auto tried = std::set<point>();
            auto points = std::vector<tripoint_om_omt>();
            constexpr int samples = 256;
            for (int i = 0; i < samples; ++i) {
                const auto x =
                    left
                    + static_cast<int>(
                        overmap_generation::sample(local_seed, {i, 0}) % (right - left + 1));
                const auto y =
                    top
                    + static_cast<int>(
                        overmap_generation::sample(local_seed, {i, 1}) % (bottom - top + 1));
                const auto local = point{x, y};
                const auto origin = tripoint_om_omt{x, y, 0};
                if (tried.insert(local).second && acceptable(origin)) { points.push_back(origin); }
            }
            if (!points.empty() && area.place_special_custom(special, points, world_seed) > 0) {
                changed = true;
                collect(id);
                break;
            }
            // Before developing another area, check this area for a compatible
            // lot the sparse sample missed. Cap the expensive placement trials,
            // not the cheap geometry checks. Keep road-dependent repairs on
            // existing frontage.
            points.clear();
            constexpr int repair_limit = 48;
            const int width = right - left + 1;
            const int height = bottom - top + 1;
            const auto x_offset = overmap_generation::sample(local_seed, {left, top}) % width;
            const auto y_offset = overmap_generation::sample(local_seed, {right, bottom}) % height;
            for (int row = 0; row < height && std::ssize(points) < repair_limit; ++row) {
                const int y = top + static_cast<int>((row + y_offset) % height);
                for (int col = 0; col < width && std::ssize(points) < repair_limit; ++col) {
                    const int x = left + static_cast<int>((col + x_offset) % width);
                    const auto origin = tripoint_om_omt{x, y, 0};
                    if (!tried.contains(origin.xy().raw()) && acceptable(origin)
                        && geometry_fits(origin, has_surface_road)) {
                        points.push_back(origin);
                    }
                }
            }
            if (!points.empty() && area.place_special_custom(special, points, world_seed) > 0) {
                changed = true;
                collect(id);
                break;
            }
        }
    }
    return changed;
}

auto covered() -> bool { return targets.size() == requests.size(); }

auto missing() -> std::vector<std::string> {
    auto result = std::vector<std::string>();
    for (const auto& [key, entry] : requests) {
        if (!targets.contains(key)) {
            result.push_back(
                key.first.str() + " from " + key.second.to_string() + " needs "
                + entry.requirement->target.overmap_terrain);
        }
    }
    return result;
}

auto quest_target(const mission_type_id& quest, tripoint_abs_omt origin)
    -> std::optional<tripoint_abs_omt> {
    const auto it = targets.find({quest, origin});
    return it == targets.end() ? std::nullopt : std::optional{it->second};
}

void serialize(JsonOut& out) {
    out.start_array();
    for (const auto& [key, target] : targets) {
        out.start_object();
        out.member("mission", key.first);
        out.member("from", key.second);
        out.member("target", target);
        out.end_object();
    }
    out.end_array();
}

void deserialize(JsonIn& in) {
    reset();
    for (const auto obj : in.get_array()) {
        const auto entry = obj.get_object();
        auto id = mission_type_id();
        auto from = tripoint_abs_omt();
        auto target = tripoint_abs_omt();
        entry.read("mission", id, true);
        entry.read("from", from, true);
        entry.read("target", target, true);
        if (!id.is_valid() || target.z() < -OVERMAP_DEPTH || target.z() > OVERMAP_HEIGHT
            || !targets.emplace(key{id, from}, target).second) {
            entry.throw_error("Invalid regional mission reservation");
        }
    }
}
} // namespace mission_plan
