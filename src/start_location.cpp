#include "start_location.h"

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "coordinates.h"
#include "debug.h"
#include "enum_conversions.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "int_id.h"
#include "json.h"
#include "map/field_type.h"
#include "map/level_cache.h"
#include "map/map.h"
#include "map/mapbuffer_registry.h"
#include "map/mapdata.h"
#include "map_iterator.h"
#include "mapgen/map_extras.h"
#include "mapgen/mapgen_constructor.h"
#include "options.h"
#include "output.h"
#include "overmap/overmap.h"
#include "overmap/overmap_connection.h"
#include "overmap/overmap_generation_plan.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/regional_plan.h"
#include "overmap/road_path.h"
#include "player.h"
#include "pldata.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "scenario.h"
#include "string_id.h"
#include "type_id_implement.h"
#include "utils/scoped_rng.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

class item;

static const efftype_id effect_bleed("bleed");

namespace {
generic_factory<start_location> all_start_locations("start locations");
} // namespace

IMPLEMENT_STRING_AND_INT_IDS(start_location, all_start_locations);

std::string start_location::name() const { return _name.translated(); }

int start_location::targets_count() const { return _omt_types.size(); }

std::pair<std::string, ot_match_type> start_location::random_target() const {
    return random_entry(_omt_types);
}

const std::set<std::string>& start_location::flags() const { return _flags; }

auto start_location::matches(const oter_id& terrain) const -> bool {
    return std::ranges::any_of(_omt_types, [&](const auto& target) {
        return is_ot_match(target.first, terrain, target.second);
    });
}

void start_location::load(const JsonObject& jo, const std::string&) {
    mandatory(jo, was_loaded, "name", _name);
    std::string ter;
    ot_match_type ter_match_type = ot_match_type::type;
    for (const JsonValue entry : jo.get_array("terrain")) {
        if (entry.test_string()) {
            ter = entry.get_string();
        } else {
            JsonObject jot = entry.get_object();
            ter = jot.get_string("om_terrain");
            ter_match_type =
                jot.get_enum_value<ot_match_type>("om_terrain_match_type", ter_match_type);
        }
        _omt_types.emplace_back(ter, ter_match_type);
    }
    optional(jo, was_loaded, "flags", _flags, auto_flags_reader<>{});

    if (jo.has_object("absolute_place_location")) {
        const auto& obj = jo.get_object("absolute_place_location");
        absolute_place_location = point_abs_om(obj.get_int("x"), obj.get_int("y"));
    } else if (!was_loaded) {
        absolute_place_location = point_abs_om(0, 0);
    }
}

void start_location::check() const {}

void start_location::finalize() {}

// check if tile at p should be boarded with some kind of furniture.
static void add_boardable(
    const map& m, const tripoint_bub_ms& p, std::vector<tripoint_bub_ms>& vec) {
    if (m.has_furn(p)) {
        // Don't need to board this up, is already occupied
        return;
    }
    if (m.ter(p) != t_floor) {
        // Other terrain (door, wall, ...), not boarded either
        return;
    }
    if (m.is_outside(p)) {
        // Don't board up the outside
        return;
    }
    if (std::ranges::contains(vec, p)) {
        // Already registered to be boarded
        return;
    }
    vec.push_back(p);
}

static void board_up(map& m, const tripoint_range<tripoint_bub_ms>& range) {
    std::vector<tripoint_bub_ms> furnitures1;
    std::vector<tripoint_bub_ms> furnitures2;
    std::vector<tripoint_bub_ms> boardables;
    for (const tripoint_bub_ms& p : range) {
        bool must_board_around = false;
        const ter_id t = m.ter(p);
        if (t == t_window_domestic || t == t_window || t == t_window_no_curtains) {
            // Windows are always to the outside and must be boarded
            must_board_around = true;
            m.ter_set(p, t_window_boarded);
        } else if (t == t_door_c || t == t_door_locked || t == t_door_c_peep) {
            // Only board up doors that lead to the outside
            if (m.is_outside(p + tripoint_north) || m.is_outside(p + tripoint_south)
                || m.is_outside(p + tripoint_east) || m.is_outside(p + tripoint_west)) {
                m.ter_set(p, t_door_boarded);
                must_board_around = true;
            } else {
                // internal doors are opened instead
                m.ter_set(p, t_door_o);
            }
        }
        if (must_board_around) {
            // Board up the surroundings of the door/window
            for (const tripoint_bub_ms& neigh : points_in_radius(p, 1)) {
                if (neigh == p) { continue; }
                add_boardable(m, neigh, boardables);
            }
        }
    }
    // Find all furniture that can be used to board up some place
    for (const tripoint_bub_ms& p : range) {
        if (std::ranges::contains(boardables, p)) { continue; }
        if (!m.has_furn(p)) { continue; }
        // If the furniture is movable and the character can move it, use it to barricade
        // get_avatar() is workable here as NPCs by definition are not starting the game.  (Let's
        // hope.)
        ///\EFFECT_STR determines what furniture might be used as a starting area barricade
        if (m.furn(p).obj().is_movable() && m.furn(p).obj().move_str_req < get_avatar().get_str()) {
            if (m.furn(p).obj().movecost == 0) {
                // Obstacles are better, prefer them
                furnitures1.push_back(p);
            } else {
                furnitures2.push_back(p);
            }
        }
    }
    while ((!furnitures1.empty() || !furnitures2.empty()) && !boardables.empty()) {
        const auto fp = random_entry_removed(furnitures1.empty() ? furnitures2 : furnitures1);
        const auto bp = random_entry_removed(boardables);
        m.furn_set(bp, m.furn(fp));
        m.furn_set(fp, f_null);
        auto destination_items = m.i_at(bp);
        for (detached_ptr<item>& moved_item : m.i_clear(fp)) {
            destination_items.insert(std::move(moved_item));
        };
    }
}

void start_location::prepare_map(map& m, const int& z) const {
    if (flags().contains("BOARDED")) {
        m.build_outside_cache(z);
        board_up(m, m.points_on_zlevel(z));
    } else {
        m.translate(t_window_domestic, t_curtains);
    }
}

tripoint_abs_omt start_location::find_player_initial_location() const {
    if (regional_plan::ready()) {
        const auto planned = regional_plan::start(id);
        if (!planned) { return overmap::invalid_tripoint; }
        // Materialize the selected area before local mapgen reads the starting tile.
        const auto actual = get_primary_overmapbuffer().ter(*planned);
        if (!matches(actual)) {
            throw std::runtime_error(
                "Start " + id.str() + " at " + planned->to_string() + " expected "
                + regional_plan::terrain(*planned)->id().str() + " but found " + actual.id().str());
        }
        return *planned;
    }
    // Spiral out from the world origin scanning for a compatible starting location,
    // creating overmaps as necessary.
    const int radius = 3;
    std::vector<point_abs_om> overmaps = closest_points_first(absolute_place_location, radius);
    // Shuffle 8 first ones after (0,0) so that (0,0) retains priority, but if not so that we don't
    // always start at (1,0)
    std::shuffle(overmaps.begin() + 1, overmaps.begin() + 8, rng_get_engine());
    for (const point_abs_om& omp : overmaps) {
        overmap& omap = get_primary_overmapbuffer().get(omp);
        const tripoint_om_omt omtstart = omap.find_random_omt(random_target());
        if (omtstart.raw() != tripoint_min) { return project_combine(omp, omtstart); }
    }
    // Still no location, let's spawn one
    static const tripoint_om_omt om_mid{OMAPX / 2, OMAPY / 2, 0};

    // Check terrains where we're allowed to spawn
    for (const auto& loc : _omt_types) {

        // Look for special having that terrain
        for (const auto& special : overmap_specials::get_all()) {
            if (special.has_flag("RESTRICTED")) { continue; }

            const auto& terrains = special.all_terrains();
            if (std::ranges::none_of(terrains, [&loc](const oter_str_id& t) {
                    return is_ot_match(loc.first, t, loc.second);
                })) {
                continue;
            }

            // Look for place where it can be spawned
            // If there's not a single matching spot in whole overmap - most likely
            // that special is bad, no need to check all other overmaps for same thing
            const point_abs_om& omp = random_entry(overmaps);
            const tripoint_abs_omt abs_mid = project_combine(omp, om_mid);
            if (get_primary_overmapbuffer().place_special(special.id, abs_mid, 0, OMAPX / 2)) {

                omt_find_params find_params{};
                find_params.types.emplace_back(loc.first, loc.second);
                find_params.search_range = {0, OMAPX / 2};
                find_params.search_layers = omt_find_all_layers;

                // Now try to find what we spawned
                const tripoint_abs_omt start =
                    get_primary_overmapbuffer().find_closest(abs_mid, find_params);
                if (start != overmap::invalid_tripoint) { return start; }
            }
        }
    }
    // Should never happen, if it does we messed up.
    popup(
        _("Unable to generate a valid starting location %s [%s] in a radius of %d overmaps, please report this failure."),
        name(), id.str(), radius);
    return overmap::invalid_tripoint;
}

void start_location::prepare_map(const tripoint_abs_omt& omtstart) const {
    // Now prepare the initial map (change terrain etc.)
    const tripoint_abs_sm player_location = project_to<coords::sm>(omtstart);
    map player_start(2);
    player_start.load(player_location.xy(), false);
    prepare_map(player_start, omtstart.z());
}

/** Helper for place_player
 * Flood-fills the area from a given point, then returns the area it found.
 * Considers unpassable tiles passable if they can be bashed down or opened.
 * Will return INT_MAX if it reaches upstairs or map edge.
 * We can't really use map::route here, because it expects a destination
 * Maybe TODO: Allow "picking up" items or parts of bashable furniture
 *             and using them to help with bash attempts.
 */
static int rate_location(
    map& m, const tripoint_bub_ms& p, const bool must_be_inside, const int bash_str,
    const int attempt, std::vector<int>& checked, int checked_sy) {
    if ((must_be_inside && m.is_outside(p)) || m.impassable(p)
        || checked[p.x() * checked_sy + p.y()] > 0) {
        return 0;
    }

    // Vector that will be used as a stack
    std::vector<tripoint_bub_ms> st;
    st.reserve(checked.size());
    st.push_back(p);

    // If not checked yet and either can be moved into, can be bashed down or opened,
    // add it on the top of the stack.
    const auto maybe_add = [&](const tripoint_bub_ms& pt, const tripoint_bub_ms& from) {
        if (checked[pt.x() * checked_sy + pt.y()] >= attempt) { return; }

        if (m.passable(pt) || m.bash_resistance(pt) <= bash_str
            || m.can_open_door(&get_avatar(), pt, !m.is_outside(from))) {
            st.push_back(pt);
        }
    };

    int area = 0;
    while (!st.empty()) {
        area++;
        const auto cur = st.back();
        st.pop_back();

        checked[cur.x() * checked_sy + cur.y()] = attempt;
        if (cur.x() == 0 || cur.x() == g_mapsize_x - 1 || cur.y() == 0 || cur.y() == g_mapsize_y - 1
            || m.has_flag("GOES_UP", cur)) {
            return INT_MAX;
        }

        for (const tripoint& delta : eight_horizontal_neighbors) {
            auto pt = cur + delta;
            pt.z() = p.z();
            maybe_add(pt, cur);
        }
    }

    return area;
}

void start_location::place_player(player& u, const int& z) const {
    // Need the "real" map with it's inside/outside cache and the like.
    map& m = get_player_map();
    // Start us off somewhere in the center of the map
    u.setpos(tripoint_bub_ms(g_half_mapsize_x, g_half_mapsize_y, z));
    m.invalidate_map_cache(z);
    m.build_map_cache(z);
    const bool must_be_inside = !flags().contains("ALLOW_OUTSIDE");
    ///\EFFECT_STR allows player to start behind less-bashable furniture and terrain
    // TODO: Allow using items here
    const int bash = u.get_str();

    // Remember biggest found location
    // Sometimes it may be impossible to automatically found an ideal location
    // but the player may be more creative than this algorithm and do away with just "good"
    int best_rate = 0;
    // In which attempt did this area get checked?
    // We can overwrite earlier attempts, but not start in them
    auto& start_lc = m.access_cache(z);
    const int checked_sy = start_lc.cache_y;
    auto checked = std::vector<int>(static_cast<size_t>(start_lc.cache_x) * checked_sy, 0);

    bool found_good_spot = false;
    // Try some random points at start

    int tries = 0;
    const auto check_spot = [&](const tripoint_bub_ms& pt) {
        tries++;
        const int rate = rate_location(m, pt, must_be_inside, bash, tries, checked, checked_sy);
        if (best_rate < rate) {
            best_rate = rate;
            u.setpos(pt);
            if (rate == INT_MAX) { found_good_spot = true; }
        }
    };

    while (!found_good_spot && tries < 100) {
        tripoint_bub_ms rand_point(
            g_half_mapsize_x + rng(0, SEEX * 2 - 1), g_half_mapsize_y + rng(0, SEEY * 2 - 1),
            u.bub_pos().z());
        check_spot(rand_point);
    }
    // If we haven't got a good location by now, screw it and brute force it
    // This only happens in exotic locations (deep of a science lab), but it does happen
    if (!found_good_spot) {
        tripoint_bub_ms tmp = u.bub_pos();
        int& x = tmp.x();
        int& y = tmp.y();
        for (x = 0; x < g_mapsize_x; x++) {
            for (y = 0; y < g_mapsize_y; y++) { check_spot(tmp); }
        }
    }

    if (!found_good_spot) { debugmsg("Could not find a good starting place for character"); }
}

void start_location::burn(
    const tripoint_abs_omt& /*omtstart*/, const size_t count, const int rad) const {
    // Ignite flammable interior tiles on the live reality-bubble map (g->m). A
    // throwaway single-z detached map cannot model the z+1 roof level its outside cache
    // depends on, so build_outside_cache() ends up marking every tile "outside" and
    // burn() selects nothing (see #9169). g->m is a full multi-z map, so its outside
    // cache is computed correctly here, mirroring how the sibling place_player() works.
    map& m = get_map();
    const tripoint_bub_ms u = get_avatar().bub_pos();
    // Make sure the outside cache is current for the player's z (a no-op if already built).
    m.build_outside_cache(u.z());
    const tripoint_bub_ms from(u.x() - SEEX, u.y() - SEEY, u.z());
    const tripoint_bub_ms to(u.x() + SEEX, u.y() + SEEY, u.z());
    std::vector<tripoint_bub_ms> valid;
    for (const tripoint_bub_ms& p : m.points_in_rectangle(from, to)) {
        if (!(m.has_flag_ter("DOOR", p) || m.has_flag_ter("OPENCLOSE_INSIDE", p) || m.is_outside(p)
              || (p.x() >= u.x() - rad && p.x() <= u.x() + rad && p.y() >= u.y() - rad
                  && p.y() <= u.y() + rad))) {
            if (m.ter(p).obj().is_flammable() || m.furn(p).obj().is_flammable()) {
                valid.push_back(p);
            }
        }
    }
    std::shuffle(valid.begin(), valid.end(), rng_get_engine());
    for (size_t i = 0; i < std::min(count, valid.size()); i++) {
        m.add_field(valid[i], fd_fire, 3);
    }
}

void start_location::add_map_extra(
    const tripoint_abs_omt& omtstart, const string_id<map_extra>& map_extra) const {
    mapgen_constructor m(MAPBUFFER_REGISTRY.get(mapbuffer_registry::primary_dimension_id()));
    m.load(omtstart);
    MapExtras::apply_function(map_extra, m, omtstart);
}

void start_location::handle_heli_crash(player& u) const {
    bool no_body_parts_damaged = true;
    while (no_body_parts_damaged) {
        for (const bodypart_id& bp : u.get_all_body_parts(true)) {
            if (bp == bodypart_id("head") || bp == bodypart_id("torso")) {
                continue; // Skip head + torso for balance reasons.
            }
            const int roll = rng(1, 8);
            switch (roll) {
                // Damage + Bleed
                case 1:
                case 2:
                    u.add_effect(effect_bleed, 6_minutes, bp.id());
                /* fallthrough */
                case 3:
                case 4:
                // Just damage
                case 5: {
                    const int maxHp = u.get_hp_max(bp);
                    // Body part health will range from 33% to 66% with occasional bleed
                    const int dmg = rng(maxHp / 3, maxHp * 2 / 3);
                    u.apply_damage(nullptr, bp, dmg);
                    no_body_parts_damaged = false;
                    break;
                }
                // No damage
                default:
                    break;
            }
        }
    }
}

static void add_monsters(
    const tripoint_abs_omt& omtstart, const mongroup_id& type, float expected_points) {
    mapgen_constructor m(MAPBUFFER_REGISTRY.get(mapbuffer_registry::primary_dimension_id()));
    m.load(omtstart);
    // place_spawns internally multiplies density by rng(10, 50)
    const float density = expected_points / ((10 + 50) / 2.0);
    m.place_spawns(type, 1, point_omt_ms::zero(), point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), density);
}

void start_location::surround_with_monsters(
    const tripoint_abs_omt& omtstart, const mongroup_id& type, float expected_points) const {
    for (const tripoint_abs_omt& p : points_in_radius(omtstart, 1)) {
        if (p != omtstart) { add_monsters(p, type, roll_remainder(expected_points / 8.0f)); }
    }
}

void start_locations::load(const JsonObject& jo, const std::string& src) {
    all_start_locations.load(jo, src);
}

void start_locations::finalize_all() {
    all_start_locations.finalize();
    for (const start_location& start_loc : all_start_locations.get_all()) {
        const_cast<start_location&>(start_loc).finalize();
    }
}

void start_locations::check_consistency() { all_start_locations.check(); }

void start_locations::reset() { all_start_locations.reset(); }

const std::vector<start_location>& start_locations::get_all() {
    return all_start_locations.get_all();
}

auto start_locations::available(const scenario& scen) -> std::vector<start_location_id> {
    auto locations = scen.allowed_start_locations();
    if (regional_plan::ready()) {
        std::erase_if(locations, [](const auto& id) { return !regional_plan::start(id); });
    }
    return locations;
}

auto start_locations::area_unique_starts() -> std::set<overmap_special_id> {
    struct sources {
        std::set<overmap_special_id> local_uniques;
        bool alternative = false;
    };
    auto by_start = std::map<start_location_id, sources>();
    auto matches = std::unordered_map<oter_id, std::vector<start_location_id>>();
    for (const auto& special : overmap_specials::get_all()) {
        if (special.has_flag("RESTRICTED")
            || !special.can_spawn_in_dimension(dimension_id(), false)) {
            continue;
        }
        const bool local_unique =
            special.has_flag("UNIQUE") && !special.has_flag("GLOBALLY_UNIQUE");
        for (const auto& terrain : special.all_terrains()) {
            if (!terrain.is_valid()) { continue; }
            auto [entry, inserted] = matches.try_emplace(terrain.id());
            if (inserted) {
                for (const auto& start : get_all()) {
                    if (start.matches(terrain.id())) { entry->second.push_back(start.id); }
                }
            }
            for (const auto& id : entry->second) {
                auto& source = by_start[id];
                if (local_unique) {
                    source.local_uniques.insert(special.id);
                } else {
                    source.alternative = true;
                }
            }
        }
    }
    const bool cities = get_option<int>("CITY_SIZE") > 0;
    auto result = std::set<overmap_special_id>();
    for (const auto& scen : scenario::get_all()) {
        if (scen.scen_is_blacklisted() || (!cities && scen.has_flag("CITY_START"))) { continue; }
        const auto& locations = scen.allowed_start_locations();
        if (!std::ranges::all_of(locations, [&](const auto& id) {
                const auto source = by_start.find(id);
                return source != by_start.end() && !source->second.alternative
                    && !source->second.local_uniques.empty();
            })) {
            continue;
        }
        for (const auto& id : locations) {
            const auto& specials = by_start.at(id).local_uniques;
            result.insert(specials.begin(), specials.end());
        }
    }
    return result;
}

namespace {

using start_locations::start_radius;
constexpr int road_access_radius = 3;

auto in_start_radius(const tripoint_abs_omt& center, const tripoint_abs_omt& p) -> bool {
    const auto delta = p.xy() - center.xy();
    return delta.x() * delta.x() + delta.y() * delta.y() <= start_radius * start_radius;
}

// Road distances are used for ranking only. A matching terrain remains eligible without a road.
class start_road_distances {
    static constexpr int radius = start_radius + road_access_radius;
    static constexpr int width = 2 * radius + 1;
    static constexpr int unvisited = -1;
    tripoint_abs_omt center;
    std::vector<int> distances = std::vector<int>(width * width, unvisited);

    static auto in_bounds(point p) -> bool {
        return std::abs(p.x) <= radius && std::abs(p.y) <= radius;
    }

    static auto index(point p) -> int { return (p.y + radius) * width + p.x + radius; }

public:
    explicit start_road_distances(const tripoint_abs_omt& origin): center(origin.xy(), 0) {
        using entry = std::pair<int, tripoint_abs_omt>;
        std::priority_queue<entry, std::vector<entry>, std::greater<>> pending;
        std::unordered_map<tripoint_abs_omt, int> decks;
        const auto terrain = [](tripoint_abs_omt p) {
            return regional_plan::terrain(p).value_or(oter_id{});
        };
        const auto offer = [&](tripoint_abs_omt p, int steps) {
            const auto offset = (p.xy() - center.xy()).raw();
            if (!in_bounds(offset)) { return; }
            auto& distance =
                p.z() == 0 ? distances[index(offset)]
                           : decks.try_emplace(p, unvisited).first->second;
            if (distance >= 0 && distance <= steps) { return; }
            distance = steps;
            pending.emplace(steps, p);
        };
        for (int y = -road_access_radius; y <= road_access_radius; ++y) {
            for (int x = -road_access_radius; x <= road_access_radius; ++x) {
                const auto p = center + point(x, y);
                if (is_ot_match("road", terrain(p), ot_match_type::type)) {
                    offer(p, std::max(std::abs(x), std::abs(y)));
                }
            }
        }
        while (!pending.empty()) {
            const auto [steps, p] = pending.top();
            pending.pop();
            const int best =
                p.z() == 0 ? distances[index((p.xy() - center.xy()).raw())] : decks.at(p);
            if (steps != best || steps == start_radius) { continue; }
            road_network::visit_neighbors(p, terrain, [&](tripoint_abs_omt next) {
                offer(next, steps + (next.z() == p.z()));
            });
        }
    }

    auto penalty(const tripoint_abs_omt& p) const -> int {
        const auto offset = (p.xy() - center.xy()).raw();
        auto best = INT_MAX;
        for (int y = -road_access_radius; y <= road_access_radius; ++y) {
            for (int x = -road_access_radius; x <= road_access_radius; ++x) {
                const auto road = offset + point(x, y);
                if (!in_bounds(road)) { continue; }
                const int travelled = distances[index(road)];
                if (travelled == unvisited) { continue; }
                best = std::min(best, travelled + std::max(std::abs(x), std::abs(y)));
            }
        }
        return best == INT_MAX ? best : std::max({0, 60 - best, best - start_radius});
    }
};

using planned_starts = std::map<start_location_id, tripoint_abs_omt>;

auto needs_start(const scenario& scen, const planned_starts& starts, bool cities) -> bool {
    return !scen.scen_is_blacklisted() && (cities || !scen.has_flag("CITY_START"))
        && std::ranges::none_of(scen.allowed_start_locations(), [&](const auto& id) {
               return starts.contains(id);
           });
}

} // namespace

auto start_locations::plan(const tripoint_abs_omt& refugee_center) -> planned_starts {
    const start_road_distances roads(refugee_center);
    using ranking = std::tuple<bool, int, unsigned int, tripoint_abs_omt>;
    auto preferred = std::map<start_location_id, ranking>();
    auto matches = std::unordered_map<oter_id, std::vector<start_location_id>>();
    const auto seed = g->get_seed();
    const auto consider = [&](const tripoint_abs_omt& p, const oter_id& terrain) {
        const bool nearby = in_start_radius(refugee_center, p);
        if (!nearby) {
            const auto special = regional_plan::special_at(p);
            if (!special || !(*special)->has_flag("GLOBALLY_UNIQUE")) { return; }
        }
        auto [it, inserted] = matches.try_emplace(terrain);
        if (inserted) {
            for (const auto& loc : get_all()) {
                if (loc.matches(terrain)) { it->second.push_back(loc.id); }
            }
        }
        if (it->second.empty()) { return; }
        const auto roll = overmap_generation::
            sample(overmap_generation::mix(seed, static_cast<unsigned int>(p.z())), {p.x(), p.y()});
        const auto rank = ranking(!nearby, roads.penalty(p), roll, p);
        for (const auto& loc : it->second) {
            auto [best, first] = preferred.try_emplace(loc, rank);
            if (!first && rank < best->second) { best->second = rank; }
        }
    };
    for (int y = -start_radius; y <= start_radius; ++y) {
        for (int x = -start_radius; x <= start_radius; ++x) {
            if (x * x + y * y > start_radius * start_radius) { continue; }
            const auto p = tripoint_abs_omt(refugee_center.xy() + point(x, y), 0);
            if (const auto terrain = regional_plan::terrain(p)) { consider(p, *terrain); }
        }
    }
    regional_plan::visit_special_tiles(consider);
    auto result = planned_starts();
    for (const auto& [id, rank] : preferred) { result.emplace(id, std::get<3>(rank)); }
    return result;
}

auto start_locations::covered(const planned_starts& starts) -> bool {
    const bool cities = get_option<int>("CITY_SIZE") > 0;
    return std::ranges::none_of(scenario::get_all(), [&](const auto& scen) {
        return needs_start(scen, starts, cities);
    });
}

void start_locations::check_coverage(const planned_starts& starts) {
    std::string missing;
    const bool cities = get_option<int>("CITY_SIZE") > 0;
    for (const auto& scen : scenario::get_all()) {
        if (!needs_start(scen, starts, cities)) { continue; }
        missing += " " + scen.ident().str();
    }
    if (!missing.empty()) {
        throw regional_plan::placement_failure(
            "No regional start for seed " + std::to_string(g->get_seed()) + missing);
    }
}

auto start_locations::reserve_missing_starts(
    overmap& area, const tripoint_abs_omt& refugee_center, planned_starts& starts) -> bool {
    if (covered(starts)) { return false; }
    const auto city_size = get_option<int>("CITY_SIZE");
    const auto seed = g->get_seed();
    const auto area_seed = overmap_generation::sample(seed, {area.pos().x(), area.pos().y()});
    const auto corner = project_to<coords::omt>(area.pos());
    const auto center = (refugee_center.xy() - corner).raw();
    const int min_x = std::max(1, center.x - start_radius);
    const int min_y = std::max(1, center.y - start_radius);
    const int max_x = std::min(OMAPX - 2, center.x + start_radius);
    const int max_y = std::min(OMAPY - 2, center.y + start_radius);
    if (min_x > max_x || min_y > max_y) { return false; }

    const auto enabled = [&] {
        auto result = std::set<overmap_special_id>();
        auto ordinary = area.default_specials(city_size);
        for (const auto& entry : ordinary) { result.insert(entry.special_details->id); }
        return result;
    }();
    const auto& settings = get_mapgen_settings();
    const auto& city_catalog = settings.city_spec.neighborhoods.catalog;
    auto city_buildings = std::set<overmap_special_id>();
    if (city_size > 0 && !area.cities.empty()) {
        for (const auto& entry : city_catalog) {
            if (entry.migrated() || !entry.special.is_valid()) { continue; }
            const auto& features = settings.overmap_feature_flag;
            const auto filter_matches = [&](const auto& filter) {
                return std::ranges::any_of(filter, [&](const auto& flag) {
                    return entry.special->has_flag(flag);
                });
            };
            if (filter_matches(features.blacklist)
                || (!features.whitelist.empty() && filter_matches(features.whitelist))) {
                continue;
            }
            city_buildings.insert(entry.special);
        }
    }
    auto specials = std::vector<const overmap_special*>();
    for (const auto& special : overmap_specials::get_all()) {
        if (!special.has_flag("GLOBALLY_UNIQUE") && !special.has_flag("RESTRICTED")
            && (enabled.contains(special.id) || city_buildings.contains(special.id))
            && special.can_spawn_in_dimension(area.get_dimension_id(), false)) {
            specials.push_back(&special);
        }
    }
    std::ranges::sort(specials, {}, [](const auto* special) {
        return std::pair(special->longest_side(), special->id.str());
    });

    const auto field = oter_id("field");
    const auto forest = oter_id("forest");
    const auto forest_thick = oter_id("forest_thick");
    const auto forest_water = oter_id("forest_water");
    const auto lake_surface = oter_id("lake_surface");
    const auto lake_shore = oter_id("lake_shore");
    const auto replacements =
        std::array{field, forest, forest_thick, forest_water, lake_surface, lake_shore};
    struct candidate_origin {
        tripoint_om_omt position;
        int distance_squared;
    };
    auto natural_origins = std::vector<candidate_origin>();
    auto nearest_towns = std::vector<const city*>(OMAPX * OMAPY);
    const auto nearest_town = [&](tripoint_om_omt p) -> const city& {
        auto& cached = nearest_towns[p.y() * OMAPX + p.x()];
        if (!cached) { cached = &area.get_nearest_city(p); }
        return *cached;
    };
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const auto d = point(x, y) - center;
            const auto squared = d.x * d.x + d.y * d.y;
            if (squared <= start_radius * start_radius) {
                natural_origins.push_back({{x, y, 0}, squared});
            }
        }
    }
    auto frontage_origins = std::optional<std::vector<candidate_origin>>();
    const auto frontage = [&]() -> const std::vector<candidate_origin>& {
        if (!frontage_origins) {
            frontage_origins.emplace();
            for (const auto& candidate : natural_origins) {
                const auto p = candidate.position;
                if (!std::ranges::any_of(four_adjacent_offsets, [&](point dir) {
                        return road_network::is_road(area, p + dir);
                    })) {
                    continue;
                }
                const auto& town = nearest_town(p);
                if (town && town.get_distance_from(p) <= town.size) {
                    frontage_origins->push_back(candidate);
                }
            }
        }
        return *frontage_origins;
    };
    const auto try_prepared_site =
        [&](const overmap_special& special, const std::vector<tripoint_om_omt>& points) {
            // The finalized footprint includes nested columns below island sites.
            // Only fixed footprints can be checked in full before preparing the terrain.
            const auto fixed = [](auto&& self, const overmap_special& part) -> bool {
                return part.get_subtype() == overmap_special_subtype::fixed
                    && !part.has_flag("SPANS_OVERMAPS") && !part.has_flag("BLOB")
                    && std::ranges::all_of(part.get_nested_specials(), [&](const auto& child) {
                           return child.second.is_valid()
                               && !child.second->has_flag("GLOBALLY_UNIQUE")
                               && self(self, *child.second);
                       });
            };
            if (!fixed(fixed, special)) { return false; }
            const auto& locations = special.required_locations();
            if (locations.empty()) { return false; }
            auto preparation = std::vector<std::tuple<tripoint_om_omt, oter_id, oter_id>>();
            preparation.reserve(locations.size());
            for (const auto& p : points) {
                const auto& town = nearest_town(p);
                const auto& allowed_city_size = special.get_constraints().city_size;
                if ((allowed_city_size.min > 0 || allowed_city_size.max < INT_MAX)
                    && !allowed_city_size.contains(town.size)) {
                    continue;
                }
                for (const auto rotation : om_direction::all) {
                    if (!special.is_rotatable() && rotation != om_direction::type::north) { break; }
                    const bool connects =
                        std::ranges::all_of(special.connections, [&](const auto& connection) {
                            const auto tile = p + om_direction::rotate(connection.p, rotation);
                            if (!overmap::inbounds(tile, 1) || !connection.connection
                                || area.is_unique_site_reserved(tile)
                                || area.overmap_special_at(tile)) {
                                return false;
                            }
                            const auto terrain = area.ter(tile);
                            return belongs_to_connection(connection.connection, terrain)
                                || (!connection.existing
                                    && connection.connection->can_start_at(terrain));
                        });
                    if (!connects) { continue; }
                    preparation.clear();
                    const bool clear = std::ranges::all_of(locations, [&](const auto& location) {
                        const auto tile = p + om_direction::rotate(location.p, rotation);
                        if (!overmap::inbounds(tile, 2) || area.overmap_special_at(tile)
                            || area.is_omt_generated(tile)) {
                            return false;
                        }
                        const auto terrain = area.ter(tile);
                        if (terrain->is_linear()
                            || (tile.z() == 0 && road_network::is_road(area, tile))) {
                            return false;
                        }
                        if (tile.z() != 0) { return terrain == area.get_default_terrain(tile.z()); }
                        if (std::ranges::find(replacements, terrain) == replacements.end()) {
                            return false;
                        }
                        if (location.can_be_placed_on(terrain)) { return true; }
                        if (is_river_or_lake(terrain)) { return false; }
                        const auto substitute =
                            std::ranges::find_if(replacements, [&](const auto& id) {
                                return location.can_be_placed_on(id);
                            });
                        if (substitute == replacements.end()) { return false; }
                        preparation.emplace_back(tile, terrain, *substitute);
                        return true;
                    });
                    if (!clear) { continue; }
                    for (const auto& [tile, before, replacement] : preparation) {
                        area.ter_set(tile, replacement);
                    }
                    const auto placement_seed =
                        overmap_generation::sample(area_seed, {p.x(), p.y()});
                    const auto placement_rng = scoped_rng(placement_seed);
                    if (area.can_place_special(special, p, rotation, true)
                        && !area.place_special(special, p, rotation, town, true, false).empty()) {
                        regional_plan::start_reservation reservation{
                            special.id,
                            p,
                            static_cast<int>(rotation),
                            placement_seed,
                            town.pos,
                            town.size,
                            {},
                            {}};
                        for (const auto& [tile, before, replacement] : preparation) {
                            reservation.preparation.emplace_back(tile, replacement);
                        }
                        regional_plan::record_prepared_start(std::move(reservation));
                        return true;
                    }
                    for (const auto& [tile, before, replacement] : preparation) {
                        area.ter_set(tile, before);
                    }
                }
            }
            return false;
        };

    auto attempted = std::set<overmap_special_id>();
    auto present = std::set<overmap_special_id>();
    for (const auto& [tile, owner] : area.overmap_special_placements) { present.insert(owner); }
    auto terrain_catalog = std::map<overmap_special_id, std::vector<oter_str_id>>();
    auto eligible = std::unordered_map<oter_id, std::vector<start_location_id>>();
    bool changed = false;
    for (const auto& scen : scenario::get_all()) {
        if (!needs_start(scen, starts, city_size > 0)) { continue; }
        for (const auto* special : specials) {
            if (attempted.contains(special->id)) { continue; }
            if (special->has_flag("UNIQUE") && present.contains(special->id)) { continue; }
            auto [terrains, first_lookup] = terrain_catalog.try_emplace(special->id);
            if (first_lookup) { terrains->second = special->all_terrains(); }
            const auto matches_scenario = [&](const oter_str_id& terrain) {
                return terrain.is_valid()
                    && std::ranges::any_of(scen.allowed_start_locations(), [&](const auto& id) {
                           return id->matches(terrain.id());
                       });
            };
            if (!std::ranges::any_of(terrains->second, matches_scenario)) { continue; }
            attempted.insert(special->id);
            // Leave enough room for every rotation of the footprint within the start radius.
            int margin = 0;
            for (const auto& location : special->required_locations()) {
                margin = std::max(margin, std::abs(location.p.x()) + std::abs(location.p.y()));
            }
            const int placement_radius = start_radius - margin;
            if (placement_radius <= 0) { continue; }
            auto points = std::vector<tripoint_om_omt>();
            const auto& source =
                city_buildings.contains(special->id) ? frontage() : natural_origins;
            for (const auto& origin : source) {
                if (origin.distance_squared <= placement_radius * placement_radius) {
                    points.push_back(origin.position);
                }
            }
            if (points.empty()) { continue; }
            auto special_seed = area_seed;
            for (const auto byte : special->id.str()) {
                special_seed =
                    overmap_generation::mix(special_seed, static_cast<unsigned char>(byte));
            }
            const auto placement_rng = scoped_rng(special_seed);
            const auto road_edge_count = area.road_classes_.size();
            auto candidates = points;
            if (area.place_special_custom(*special, candidates, seed) == 0) {
                std::shuffle(points.begin(), points.end(), rng_get_engine());
                if (!city_buildings.contains(special->id) && !special->connections.empty()) {
                    // Try already serviced origins first before preparing a site
                    // that needs its own approach.
                    const auto frontage_for = [&](tripoint_om_omt p) {
                        return std::ranges::any_of(om_direction::all, [&](const auto rotation) {
                            if (!special->is_rotatable() && rotation != om_direction::type::north) {
                                return false;
                            }
                            return std::ranges::
                                any_of(special->connections, [&](const auto& connection) {
                                    if (connection.p.z() != 0
                                        || connection.connection.str() != "local_road") {
                                        return false;
                                    }
                                    const auto tile =
                                        p + om_direction::rotate(connection.p, rotation);
                                    return road_network::is_road(area, tile);
                                });
                        });
                    };
                    std::stable_partition(points.begin(), points.end(), frontage_for);
                }
                if (!try_prepared_site(*special, points)) { continue; }
            }
            if (road_edge_count != area.road_classes_.size()) { frontage_origins.reset(); }
            changed = true;
            // A single placement can satisfy multiple scenarios.
            auto found = planned_starts();
            auto placed_ids = std::set<overmap_special_id>();
            const auto record_ids = [&](auto&& self, const overmap_special& part) -> void {
                if (!placed_ids.insert(part.id).second) { return; }
                for (const auto& [offset, child] : part.get_nested_specials()) {
                    if (child.is_valid()) { self(self, *child); }
                }
            };
            record_ids(record_ids, *special);
            for (const auto& [tile, owner] : area.overmap_special_placements) {
                if (!placed_ids.contains(owner)) { continue; }
                present.insert(owner);
                const auto p = project_combine(area.pos(), tile);
                if (!in_start_radius(refugee_center, p)) { continue; }
                const auto terrain = area.ter(tile);
                auto [options, fresh] = eligible.try_emplace(terrain);
                if (fresh) {
                    for (const auto& loc : get_all()) {
                        if (loc.matches(terrain)) { options->second.push_back(loc.id); }
                    }
                }
                for (const auto& id : options->second) {
                    auto [candidate, first] = found.try_emplace(id, p);
                    if (!first && p < candidate->second) { candidate->second = p; }
                }
            }
            starts.merge(found);
            if (!needs_start(scen, starts, city_size > 0)) { break; }
        }
    }
    return changed;
}
