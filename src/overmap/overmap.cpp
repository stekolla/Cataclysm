#include "overmap.h" // IWYU pragma: associated

#include "agriculture.h"
#include "all_enum_values.h"
#include "assign.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "catalua.h"
#include "catalua_impl.h"
#include "catalua_sol.h"
#include "character_id.h"
#include "city_footprint.h"
#include "city_layout_observer.h" // IWYU pragma: associated
#include "cube_direction.h"       // IWYU pragma: associated
#include "debug.h"
#include "distribution.h"
#include "enum_conversions.h"
#include "flood_fill.h"
#include "fluid_grid.h"
#include "fstream_utils.h"
#include "game.h"
#include "game/active_world.h"
#include "generic_factory.h"
#include "greedy_path_impl.h"
#include "init.h"
#include "json.h"
#include "line.h"
#include "map/map.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "map_iterator.h"
#include "mapgen/mapgen.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "math_defines.h"
#include "messages.h"
#include "mission_plan.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "name.h"
#include "npc.h"
#include "om_direction.h" // IWYU pragma: associated
#include "omdata.h"       // IWYU pragma: associated
#include "options.h"
#include "output.h"
#include "overmap_connection.h"
#include "overmap_generation_plan.h"
#include "overmap_label.h"
#include "overmap_location.h"
#include "overmap_noise.h"
#include "overmap_special.h" // IWYU pragma: associated
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "overmapbuffer_registry.h"
#include "planning_job.h"
#include "planning_timer.h"
#include "property_access.h"
#include "regional_plan.h"
#include "regional_roads.h"
#include "regional_settings.h"
#include "rng.h"
#include "road_path.h"
#include "rotatable_symbols.h"
#include "rural_road_routes.h"
#include "sets_intersect.h"
#include "simple_pathfinding.h"
#include "site_border.h"
#include "site_clearance.h"
#include "site_location.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "text_snippets.h"
#include "translations.h"
#include "type_id.h"
#include "type_id_implement.h"
#include "unique_site_batch.h"
#include "utils/scoped_rng.h"
#include "weighted_list.h"
#include "world.h"

#include <algorithm>
#include <atomic>
#include <bitset>
#include <cassert>
#include <chrono>
#include <cmath>
#include <coordinates.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <future>
#include <list>
#include <map/submap.h>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <ostream>
#include <point.h>
#include <queue>
#include <ranges>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>
#include <vehicle/vehicle.h>

static auto straight_path(const point_om_omt& source, om_direction::type dir, size_t len)
    -> pf::directed_path<point_om_omt>;

namespace {
constexpr auto overmap_special_spacing = 6;

enum class rural_context { none, homestead, roadside, industrial };

auto property_relationship(rural_context context) -> site_placement::relationship {
    using relation = site_placement::relationship;
    switch (context) {
        case rural_context::none:
            return relation::independent;
        case rural_context::homestead:
            return relation::homestead;
        case rural_context::roadside:
            return relation::roadside;
        case rural_context::industrial:
            return relation::industrial;
    }
    abort();
}

auto rural_context_for(const overmap_special& special, const citygen::building* migration = nullptr)
    -> rural_context {
    if (special.get_subtype() != overmap_special_subtype::fixed || special.use_absolute_spawn_loc()
        || special.has_flag("GLOBALLY_UNIQUE") || special.has_flag("BLOB")
        || !special.get_nested_specials().empty()) {
        return rural_context::none;
    }
    if (migration) {
        using placement = citygen::independent_placement;
        switch (migration->independent) {
            case placement::homestead:
                return rural_context::homestead;
            case placement::roadside:
                return rural_context::roadside;
            case placement::industrial:
                return rural_context::industrial;
            default:
                return rural_context::none;
        }
    }
    if (special.has_flag("RURAL_HOMESTEAD")) { return rural_context::homestead; }
    if (special.has_flag("RURAL_ROADSIDE")) { return rural_context::roadside; }
    if (special.has_flag("RURAL_INDUSTRIAL")) { return rural_context::industrial; }
    return rural_context::none;
}

auto rural_road_access(const overmap_special_connection& connection) -> bool {
    return connection.p.z() == 0 && connection.connection.str() == "local_road";
}

auto surface_index(point_om_omt p) -> int { return p.y() * OMAPX + p.x(); }

auto settlement_footprints(const overmap& om) -> std::vector<citygen::development_footprint> {
    std::vector<citygen::development_footprint> footprints;
    for (const auto& town : om.cities) {
        if (!om.is_island_town(town.pos)) { footprints.emplace_back(town, om.pos()); }
    }
    return footprints;
}

auto in_footprint(std::span<const citygen::development_footprint> footprints, point_om_omt p)
    -> bool {
    return std::ranges::any_of(footprints, [&](const auto& footprint) {
        return footprint.contains(p);
    });
}

template <typename Iterator> void shuffle_overmap(Iterator first, Iterator last) {
    while (last - first > 1) {
        --last;
        std::iter_swap(last, first + rng(0, static_cast<int>(last - first)));
    }
}

} // namespace


static const mongroup_id GROUP_DIMENSIONAL_SURFACE("GROUP_DIMENSIONAL_SURFACE");
static const overmap_special_id overmap_special_central_lab("Central Lab");
static const mongroup_id GROUP_WORM("GROUP_WORM");
static const mongroup_id GROUP_NEMESIS("GROUP_NEMESIS");

static const oter_type_str_id oter_type_bridge("bridge");

class map_extra;

#define dbg(x) DebugLogFL((x), DC::MapGen)

namespace {

struct isolated_city_tile {
    tripoint_om_omt pos;
    float distance = 0.0f;
};

struct isolated_city_special_placement {
    tripoint_om_omt pos;
    om_direction::type dir = om_direction::type::invalid;
};

struct isolated_city_special_placement_options {
    const overmap_special& special;
    const std::vector<isolated_city_tile>& island_tiles;
    tripoint_om_omt center;
    std::string placement;
    int land_radius = 0;
};

struct isolated_city_trim_options {
    const std::vector<isolated_city_tile>& island_tiles;
    const std::unordered_set<tripoint_om_omt>& shore_anchor_tiles;
    tripoint_om_omt center;
    int island_radius = 0;
    int shore_width = 0;
    int land_padding = 0;
    int road_padding = 0;
    int coastline_variance = 0;
};

auto random_isolated_city_size(const int base_city_size) -> int {
    auto size = rng(base_city_size - 1, base_city_size + 1);

    if (one_in(3)) { // 1/3 tiny
        size = 1;
    } else if (one_in(2)) { // 1/3 small
        size = size * 2 / 3;
    } else if (one_in(2)) { // 1/6 large
        size = size * 3 / 2;
    } else { // 1/6 huge
        size = size * 2;
    }

    return std::max(size, 1);
}

auto isolated_city_tiles_in_radius(const tripoint_om_omt& center, const int radius)
    -> std::vector<isolated_city_tile> {
    using namespace std::views;

    auto result = std::vector<isolated_city_tile>();
    result.reserve((radius * 2 + 1) * (radius * 2 + 1));

    for (const auto x : iota(center.x() - radius, center.x() + radius + 1)) {
        for (const auto y : iota(center.y() - radius, center.y() + radius + 1)) {
            const auto candidate = tripoint_om_omt(x, y, 0);
            const auto distance = trig_dist(candidate.xy(), center.xy());
            if (distance <= radius) { result.push_back({.pos = candidate, .distance = distance}); }
        }
    }

    return result;
}

auto isolated_city_special_candidate_allowed(
    const isolated_city_tile& tile, const isolated_city_special_placement_options& opts) -> bool {
    if (opts.placement == "center") { return tile.pos == opts.center; }
    if (opts.placement == "shore") {
        const auto inner_edge = std::max(0, opts.land_radius - opts.special.longest_side());
        const auto outer_edge = opts.land_radius + opts.special.longest_side();
        return tile.distance >= inner_edge && tile.distance <= outer_edge;
    }
    return tile.distance <= opts.land_radius;
}

auto isolated_city_temporary_terrain(
    const oter_id& oter, const oter_id& land_oter, const std::optional<oter_id>& shore_oter)
    -> bool {
    return oter == land_oter || (shore_oter.has_value() && oter == *shore_oter);
}

auto isolated_city_lake_column_terrain(const oter_id& oter) -> bool {
    static const oter_id lake_underwater_shore("lake_underwater_shore");
    static const oter_id lake_water_cube("lake_water_cube");
    static const oter_id lake_bed("lake_bed");

    return oter == lake_underwater_shore || oter == lake_water_cube || oter == lake_bed;
}

auto isolated_city_lake_column_or_default_terrain(const oter_id& oter, const oter_id& default_oter)
    -> bool {
    return isolated_city_lake_column_terrain(oter) || oter == default_oter;
}

auto isolated_city_shape_buffer(const int city_size) -> int {
    return std::clamp(city_size / 4 + 3, 4, 5);
}

auto isolated_city_road_buffer(const int city_size) -> int {
    return std::clamp(city_size / 6 + 1, 1, 2);
}

auto isolated_city_default_land_padding(const int city_size) -> int {
    return std::clamp(isolated_city_shape_buffer(city_size) + 1, 5, 8);
}

auto isolated_city_default_road_padding(const int city_size) -> int {
    return std::clamp(isolated_city_road_buffer(city_size) + 1, 2, 4);
}

auto isolated_city_default_coastline_variance(const int island_radius) -> int {
    return std::clamp(island_radius / 5, 2, 6);
}

auto isolated_city_coastline_adjustment(
    const tripoint_om_omt& center, const tripoint_om_omt& pos, const int variance) -> int {
    if (variance <= 0) { return 0; }

    const auto dx = static_cast<double>(pos.x() - center.x());
    const auto dy = static_cast<double>(pos.y() - center.y());
    const auto angle = std::atan2(static_cast<double>(dy), static_cast<double>(dx));
    const auto phase_a = center.x() * 0.173 + center.y() * 0.071;
    const auto phase_b = center.x() * 0.047 - center.y() * 0.139;
    const auto phase_c = center.x() * 0.031 + center.y() * 0.211;
    const auto local = pos.x() * 0.37 + pos.y() * 0.23 + phase_c;
    const auto wobble =
        std::sin(angle * 2.0 + phase_a) * 0.55 + std::sin(angle * 5.0 + phase_b) * 0.35
        + std::sin(local) * 0.10;
    return std::clamp(static_cast<int>(std::lround(wobble * variance)), -variance, variance);
}

auto isolated_city_near_development(
    const tripoint_om_omt& pos, const std::vector<tripoint_om_omt>& developed, const int distance)
    -> bool {
    namespace ranges = std::ranges;

    return ranges::any_of(developed, [&pos, distance](const tripoint_om_omt& dev) {
        return trig_dist(pos.xy(), dev.xy()) <= distance;
    });
}

auto isolated_city_nearest_development_distance(
    const tripoint_om_omt& pos, const std::vector<tripoint_om_omt>& developed)
    -> std::optional<float> {
    auto nearest = std::optional<float>();
    for (const auto& dev : developed) {
        const auto distance = trig_dist(pos.xy(), dev.xy());
        if (!nearest.has_value() || distance < *nearest) { nearest = distance; }
    }
    return nearest;
}

auto isolated_city_direction_toward(const tripoint_om_omt& from, const tripoint_om_omt& to)
    -> om_direction::type {
    const auto dx = to.x() - from.x();
    const auto dy = to.y() - from.y();
    if (std::abs(dx) > std::abs(dy)) {
        return dx > 0 ? om_direction::type::east : om_direction::type::west;
    }
    return dy > 0 ? om_direction::type::south : om_direction::type::north;
}

} // namespace

////////////////
oter_id ot_null, ot_crater, ot_field, ot_forest, ot_forest_thick, ot_forest_water, ot_river_center;

const oter_type_t oter_type_t::null_type{};

namespace io {

template <> auto enum_to_string<oter_land_use>(oter_land_use use) -> std::string {
    switch (use) {
        case oter_land_use::none:
            return "none";
        case oter_land_use::residential:
            return "residential";
        case oter_land_use::commercial:
            return "commercial";
        case oter_land_use::mixed_use:
            return "mixed_use";
        case oter_land_use::industrial:
            return "industrial";
        case oter_land_use::institutional:
            return "institutional";
        case oter_land_use::recreational:
            return "recreational";
        case oter_land_use::agricultural:
            return "agricultural";
        case oter_land_use::transportation:
            return "transportation";
        case oter_land_use::last:
            break;
    }
    debugmsg("Invalid overmap land use");
    abort();
}

template <>
auto enum_to_string<overmap_special_subtype>(overmap_special_subtype data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case overmap_special_subtype::fixed:
            return "fixed";
        case overmap_special_subtype::mutable_:
            return "mutable";
        // *INDENT-ON*
        case overmap_special_subtype::last:
            break;
    }
    debugmsg("Invalid overmap_special_subtype");
    abort();
}

template <> auto enum_to_string<om_direction::type>(om_direction::type d) -> std::string {
    switch (d) {
        // *INDENT-OFF*
        case om_direction::type::north:
            return "north";
        case om_direction::type::east:
            return "east";
        case om_direction::type::south:
            return "south";
        case om_direction::type::west:
            return "west";
        // *INDENT-ON*
        case om_direction::type::invalid:
        case om_direction::type::last:
            break;
    }
    debugmsg("Invalid om_direction");
    abort();
}

template <> auto enum_to_string<cube_direction>(cube_direction data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case cube_direction::north:
            return "north";
        case cube_direction::east:
            return "east";
        case cube_direction::south:
            return "south";
        case cube_direction::west:
            return "west";
        case cube_direction::above:
            return "above";
        case cube_direction::below:
            return "below";
        // *INDENT-ON*
        case cube_direction::last:
            break;
    }
    debugmsg("Invalid cube_direction");
    abort();
}

} // namespace io

namespace om_lines {

struct type {
    uint32_t symbol;
    size_t mapgen;
    MULTITILE_TYPE subtile;
    int rotation;
    std::string suffix;
};

const std::array<std::string, 5> mapgen_suffixes = {
    {"_straight", "_curved", "_end", "_tee", "_four_way"}};

const std::array<type, 1 + om_direction::bits> all = {{
    {UTF8_getch(LINE_XXXX_S), 4, unconnected, 0, "_isolated"}, // 0  ----
    {UTF8_getch(LINE_XOXO_S), 2, end_piece, 2, "_end_south"},  // 1  ---n
    {UTF8_getch(LINE_OXOX_S), 2, end_piece, 1, "_end_west"},   // 2  --e-
    {UTF8_getch(LINE_XXOO_S), 1, corner, 1, "_ne"},            // 3  --en
    {UTF8_getch(LINE_XOXO_S), 2, end_piece, 0, "_end_north"},  // 4  -s--
    {UTF8_getch(LINE_XOXO_S), 0, edge, 0, "_ns"},              // 5  -s-n
    {UTF8_getch(LINE_OXXO_S), 1, corner, 0, "_es"},            // 6  -se-
    {UTF8_getch(LINE_XXXO_S), 3, t_connection, 1, "_nes"},     // 7  -sen
    {UTF8_getch(LINE_OXOX_S), 2, end_piece, 3, "_end_east"},   // 8  w---
    {UTF8_getch(LINE_XOOX_S), 1, corner, 2, "_wn"},            // 9  w--n
    {UTF8_getch(LINE_OXOX_S), 0, edge, 1, "_ew"},              // 10 w-e-
    {UTF8_getch(LINE_XXOX_S), 3, t_connection, 2, "_new"},     // 11 w-en
    {UTF8_getch(LINE_OOXX_S), 1, corner, 3, "_sw"},            // 12 ws--
    {UTF8_getch(LINE_XOXX_S), 3, t_connection, 3, "_nsw"},     // 13 ws-n
    {UTF8_getch(LINE_OXXX_S), 3, t_connection, 0, "_esw"},     // 14 wse-
    {UTF8_getch(LINE_XXXX_S), 4, center, 0, "_nesw"}           // 15 wsen
}};

const size_t size = all.size();
const size_t invalid = 0;

constexpr auto rotate(size_t line, om_direction::type dir) -> size_t {
    if (dir == om_direction::type::invalid) { return line; }
    // Bitwise rotation to the left.
    return (
        ((line << static_cast<size_t>(dir))
         | (line >> (om_direction::size - static_cast<size_t>(dir))))
        & om_direction::bits);
}

constexpr auto set_segment(size_t line, om_direction::type dir) -> size_t {
    if (dir == om_direction::type::invalid) { return line; }
    return line | 1 << static_cast<size_t>(dir);
}

constexpr auto has_segment(size_t line, om_direction::type dir) -> bool {
    if (dir == om_direction::type::invalid) { return false; }
    return static_cast<bool>(line & 1 << static_cast<size_t>(dir));
}

constexpr auto is_straight(size_t line) -> bool {
    return line == 1 || line == 2 || line == 4 || line == 5 || line == 8 || line == 10;
}

static auto from_dir(om_direction::type dir) -> size_t {
    switch (dir) {
        case om_direction::type::north:
        case om_direction::type::south:
            return 5; // ns;
        case om_direction::type::east:
        case om_direction::type::west:
            return 10; // ew
        case om_direction::type::invalid:
        case om_direction::type::last:
            debugmsg("Can't retrieve a line from the invalid direction.");
    }

    return 0;
}

} // namespace om_lines


namespace {

generic_factory<oter_type_t> terrain_types("overmap terrain type");
generic_factory<oter_t> terrains("overmap terrain");
generic_factory<overmap_special> specials("overmap special");

} // namespace
IMPLEMENT_STRING_AND_INT_IDS(oter_type_t, terrain_types);
IMPLEMENT_STRING_AND_INT_IDS(oter_t, terrains);
IMPLEMENT_STRING_AND_INT_IDS(overmap_special, specials);

city::city(const point_om_omt& P, int const S): pos(P), size(S), name(Name::get(nameIsTownName)) {}

auto city::get_distance_from(const tripoint_om_omt& p) const -> int {
    return std::max(static_cast<int>(trig_dist(p, tripoint_om_omt{pos, 0})) - size, 0);
}

std::map<enum radio_type, std::string> radio_type_names = {
    {{radio_type::MESSAGE_BROADCAST, "broadcast"}, {radio_type::WEATHER_RADIO, "weather"}}};

radio_tower::radio_tower(const point_om_sm& p, int S, const std::string& M, radio_type T)
    : pos(p),
      strength(S),
      type(T),
      message(M) {
    frequency = rng(0, std::numeric_limits<int32_t>::max());
}

auto operator==(const int_id<oter_t>& lhs, const char* rhs) -> bool {
    return lhs.id().str() == rhs;
}

auto operator!=(const int_id<oter_t>& lhs, const char* rhs) -> bool { return !(lhs == rhs); }

static void set_oter_ids() // FIXME: constify
{
    ot_null = oter_str_id::NULL_ID();
    // NOT required.
    ot_crater = oter_id("crater");
    ot_field = oter_id("field");
    ot_forest = oter_id("forest");
    ot_forest_thick = oter_id("forest_thick");
    ot_forest_water = oter_id("forest_water");
    ot_river_center = oter_id("river_center");
}

void overmap_special_connection::deserialize(const JsonObject& jo) {
    mandatory(jo, false, "point", p);
    if (jo.has_string("terrain")) {
        // Legacy migration.
        // TODO: remove after BN 0.F or 0.E (or whatever it's gonna be)
        if (json_report_strict) {
            try {
                jo.throw_error(
                    "Defining connection by terrain is deprecated, use explicit 'connection' instead.",
                    "terrain");
            } catch (const JsonError& e) { debugmsg("%s", e.what()); }
        }

        if (!jo.has_member("connection")) {
            std::string t = jo.get_string("terrain");
            if (t == "sewer") {
                connection = overmap_connection_id("sewer_tunnel");
            } else if (t == "subway") {
                connection = overmap_connection_id("subway_tunnel");
            } else if (t == "forest_trail") {
                connection = overmap_connection_id("forest_trail");
            } else {
                connection = overmap_connection_id("local_road");
            }
        }
    } else {
        mandatory(jo, false, "connection", connection);
    }
    optional(jo, false, "existing", existing);
    optional(jo, false, "from", from);
}

void overmap_special_connection::finalize() {
    // If the connection has a "from" hint specified, then figure out what the
    // resulting direction from the hinted location to the connection point is,
    // and use that as the intial direction to be passed off to the connection
    // building code.
    if (from) {
        const direction calculated_direction = direction_from(*from, p);
        switch (calculated_direction) {
            case direction::NORTH:
                initial_dir = cube_direction::north;
                break;
            case direction::EAST:
                initial_dir = cube_direction::east;
                break;
            case direction::SOUTH:
                initial_dir = cube_direction::south;
                break;
            case direction::WEST:
                initial_dir = cube_direction::west;
                break;
            default:
                // The only supported directions are north/east/south/west
                // as those are the four directions that overmap connections
                // can be made in. If the direction we figured out wasn't
                // one of those, just set this as invalid. We'll provide
                // a warning to the user/developer in overmap_special::check().
                initial_dir = cube_direction::last;
                break;
        }
    }
}

void overmap_spawns::deserialize(const JsonObject& jo) {
    mandatory(jo, false, "group", group);
    mandatory(jo, false, "population", population);
}

void overmap_static_spawns::deserialize(const JsonObject& jo) {
    mandatory(jo, false, "group", group);
    const JsonArray range = jo.get_array("population");
    if (range.size() != 2) { jo.throw_error("Expected [min, max] population", "population"); }
    population = {range.get_int(0), range.get_int(1)};
    chance = jo.get_int("chance", 100);
    if (chance < 0 || chance > 100 || population.min < 0 || population.max < population.min) {
        jo.throw_error("Expected percent chance and an ordered nonnegative population range");
    }
}

auto oter_type_t::resolved_population_context() const -> std::string {
    if (!population_context.empty()) { return population_context; }
    if (land_use == oter_land_use::none) { return "uninhabitable"; }
    return io::enum_to_string(land_use);
}

auto oter_type_t::counts_as_developed() const -> bool {
    return population_context.empty() && land_use != oter_land_use::none;
}

void overmap_special_spawns::deserialize(const JsonObject& jo) {
    overmap_spawns::deserialize(jo);
    jo.read("radius", radius);
}

void overmap_specials::load(const JsonObject& jo, const std::string& src) {
    specials.load(jo, src);
}

void city_buildings::load(const JsonObject& jo, const std::string& src) {
    // Just an alias
    overmap_specials::load(jo, src);
}

void overmap_specials::finalize() {
    overmap_unique_sites::reset_world_cache();
    for (const auto& elem : specials.get_all()) {
        const_cast<overmap_special&>(elem).finalize(); // This cast is ugly, but safe.
    }
    for (const auto& elem : specials.get_all()) {
        const_cast<overmap_special&>(elem).finalize_footprint();
    }
}

void overmap_specials::finalize_mapgen_parameters() {
    for (const auto& elem : specials.get_all()) {
        // This cast is ugly, but safe.
        const_cast<overmap_special&>(elem).finalize_mapgen_parameters();
    }
}

void overmap_specials::check_consistency() { specials.check(); }

void overmap_specials::reset() {
    overmap_unique_sites::reset_world_cache();
    specials.reset();
}

auto overmap_specials::get_all() -> const std::vector<overmap_special>& {
    return specials.get_all();
}

auto overmap_specials::get_default_batch(const point_abs_om& origin, int city_size)
    -> overmap_special_batch {
    std::vector<const overmap_special*> res;

    res.reserve(specials.size());
    for (const overmap_special& elem : specials.get_all()) {
        if (elem.can_spawn(city_size)) { res.push_back(&elem); }
    }

    return overmap_special_batch(origin, res);
}

auto is_river(const oter_id& ter) -> bool { return ter->is_river(); }

auto is_river_or_lake(const oter_id& ter) -> bool {
    return ter->is_river() || ter->is_lake() || ter->is_lake_shore();
}

auto is_ot_match(const std::string& name, const oter_id& oter, const ot_match_type match_type)
    -> bool {
    static const auto is_ot = [](const std::string& otype, const oter_id& oter) {
        return otype == oter.id().str();
    };

    static const auto is_ot_type = [](const std::string& otype, const oter_id& oter) {
        // Is a match if the base type is the same which will allow for handling rotations/linear
        // features but won't incorrectly match other locations that happen to contain the
        // substring.
        return otype == oter->get_type_id().str();
    };

    static const auto is_ot_prefix = [](const std::string& otype, const oter_id& oter) {
        const size_t oter_size = oter.id().str().size();
        const size_t compare_size = otype.size();
        if (compare_size > oter_size) { return false; }

        const auto& oter_str = oter.id();
        if (oter_str.str().compare(0, compare_size, otype) != 0) { return false; }

        // check if it's a full match
        if (compare_size == oter_size) { return true; }

        // only okay for partial if next char is an underscore
        return oter_str.str()[compare_size] == '_';
    };

    static const auto is_ot_subtype = [](const std::string& otype, const oter_id& oter) {
        // Checks for any partial match.
        return strstr(oter.id().c_str(), otype.c_str());
    };

    switch (match_type) {
        case ot_match_type::exact:
            return is_ot(name, oter);
        case ot_match_type::type:
            return is_ot_type(name, oter);
        case ot_match_type::prefix:
            return is_ot_prefix(name, oter);
        case ot_match_type::contains:
            return is_ot_subtype(name, oter);
        default:
            return false;
    }
}

/*
 * load mapgen functions from an overmap_terrain json entry
 * suffix is for roads/subways/etc which have "_straight", "_curved", "_tee", "_four_way" function
 * mappings
 */
static void load_overmap_terrain_mapgens(
    const JsonObject& jo, const std::string& id_base, const std::string& suffix = "") {
    const std::string fmapkey(id_base + suffix);
    const std::string jsonkey("mapgen" + suffix);
    register_mapgen_function(fmapkey);
    if (jo.has_array(jsonkey)) {
        for (JsonObject jio : jo.get_array(jsonkey)) {
            // NOLINTNEXTLINE(cata-use-named-point-constants)
            load_and_add_mapgen_function(jio, fmapkey, point_rel_omt::zero(), point_rel_omt(1, 1));
        }
    }
}

namespace {

// Most terrain types are not properties and have no access declaration.
std::map<oter_type_str_id, std::vector<property_access::opening>> terrain_access;

void load_property_access(const JsonObject& jo, const oter_type_t& terrain) {
    if (!jo.has_member("access_openings")) { return; }
    if (terrain.is_linear() || jo.has_member("abstract")) {
        jo.throw_error("Access requires a concrete, non-linear terrain type", "access_openings");
    }
    std::vector<property_access::opening> openings;
    for (const JsonObject entry : jo.get_array("access_openings")) {
        using dir = om_direction::type;
        using property_access::mode;
        const auto side = entry.get_string("side");
        const auto d =
            side == "north"  ? dir::north
            : side == "east" ? dir::east
            : side == "south"
                ? dir::south
                : dir::west;
        if (d == dir::west && side != "west") {
            entry.throw_error("Expected north, east, south, or west", "side");
        }
        const JsonArray range = entry.get_array("range");
        if (range.size() != 2) { entry.throw_error("Expected two inclusive endpoints", "range"); }
        const int first = range.get_int(0);
        const int last = range.get_int(1);
        const int width = d == dir::north || d == dir::south ? 2 * SEEX : 2 * SEEY;
        if (first < 0 || last < first || last >= width) {
            entry.throw_error("Expected an ordered range within the tile boundary", "range");
        }
        const auto use = entry.get_string("mode");
        if (use != "pedestrian" && use != "vehicular" && use != "shared") {
            entry.throw_error("Expected pedestrian, vehicular, or shared", "mode");
        }
        if (std::ranges::any_of(openings, [&](const auto& opening) {
                return opening.side == d && first <= opening.last && opening.first <= last;
            })) {
            entry.throw_error(
                "Openings on the same side cannot overlap; use shared for both modes", "range");
        }
        const auto required = entry.get_bool("required", false);
        auto alternative = entry.get_string("alternative", "");
        if (entry.has_member("alternative") && alternative.empty()) {
            entry.throw_error("An alternative group needs a name", "alternative");
        }
        if ((required || !alternative.empty()) && use == "pedestrian") {
            entry.throw_error("Vehicle access requires a vehicular or shared opening", "mode");
        }
        if (required && !alternative.empty()) {
            entry.throw_error(
                "Choose an individual requirement or an alternative group", "alternative");
        }
        openings.push_back(
            {d, first, last,
             use == "pedestrian" ? mode::pedestrian
             : use == "vehicular"
                 ? mode::vehicular
                 : mode::shared,
             required, std::move(alternative)});
    }
    terrain_access.insert_or_assign(terrain.id, std::move(openings));
}

} // namespace

auto property_access::opening::rotated(om_direction::type rotation) const -> opening {
    using dir = om_direction::type;
    constexpr point size{2 * SEEX, 2 * SEEY};
    const auto square = [&](int index) {
        switch (side) {
            case dir::north:
                return point{index, 0};
            case dir::east:
                return point{size.x - 1, index};
            case dir::south:
                return point{index, size.y - 1};
            case dir::west:
                return point{0, index};
            default:
                assert(side == dir::west);
                return point{0, index};
        }
    };
    const auto turned = om_direction::add(side, rotation);
    const auto index = [&](int value) {
        const auto cell = square(value).rotate(om_direction::get_num_cw_rotations(rotation), size);
        return turned == dir::north || turned == dir::south ? cell.x : cell.y;
    };
    const int a = index(first);
    const int b = index(last);
    return {turned, std::min(a, b), std::max(a, b), use, required, alternative};
}

auto property_access::openings_for(const oter_t& terrain) -> std::optional<std::vector<opening>> {
    const auto found = terrain_access.find(terrain.get_type_id());
    if (found == terrain_access.end()) { return std::nullopt; }
    auto result = found->second;
    for (auto& opening : result) {
        opening = opening.rotated(static_cast<om_direction::type>(terrain.get_rotation()));
    }
    return result;
}

auto oter_type_t::get_symbol() const -> std::string { return utf32_to_utf8(symbol); }

void oter_type_t::load(const JsonObject& jo, const std::string& src) {
    const bool strict = is_strict_enabled(src);

    optional(jo, was_loaded, "sym", symbol, unicode_codepoint_from_symbol_reader, NULL_UNICODE);

    auto map_label = std::optional<std::string>{};
    if (jo.has_string("map_label")) { map_label = jo.get_string("map_label"); }

    assign(jo, "name", name, strict);
    assign(jo, "see_cost", see_cost, strict);
    assign(jo, "travel_cost", travel_cost, strict);
    assign(jo, "extras", extras, strict);
    assign(jo, "population_context", population_context, strict);
    assign(jo, "zombie_evolution_head_start_days", zombie_evolution_head_start_days, strict, 0);
    assign(jo, "spawns", static_spawns, strict);
    assign(jo, "color", color, strict);
    land_use = jo.get_enum_value("land_use", land_use);

    if (jo.has_member("looks_like")) {
        std::vector<std::string> ll;
        if (jo.has_array("looks_like")) {
            jo.read("looks_like", ll);
        } else if (jo.has_string("looks_like")) {
            const std::string one_look = jo.get_string("looks_like");
            ll.push_back(one_look);
        }
        looks_like = ll;
    } else if (jo.has_member("copy-from")) {
        looks_like.insert(looks_like.begin(), jo.get_string("copy-from"));
    }

    const auto flag_reader = make_flag_reader(oter_flags_map, "overmap terrain flag");
    optional(jo, was_loaded, "flags", flags, flag_reader);

    load_property_access(jo, *this);
    optional(jo, was_loaded, "connect_group", connect_group, string_reader{});

    if (map_label.has_value()) {
        overmap_labels::set_label(id, map_label);
    } else if (jo.has_member("copy-from")) {
        auto copy_from_id = oter_type_str_id(jo.get_string("copy-from"));
        overmap_labels::set_label(id, overmap_labels::get_label(copy_from_id));
    }

    if (has_flag(oter_flags::line_drawing)) {
        if (has_flag(oter_flags::no_rotate)) {
            jo.throw_error(R"(Mutually exclusive flags: "NO_ROTATE" and "LINEAR".)");
        }

        for (const auto& elem : om_lines::mapgen_suffixes) {
            load_overmap_terrain_mapgens(jo, id.str(), elem);
        }

        if (symbol == NULL_UNICODE) {
            // Default the sym for linear terrains to a specific value which
            // has special behaviour when using fallback ASCII tiles so as to
            // cause it to draw using the box drawing characters (see
            // load_ascii_set).
            symbol = LINE_XOXO_C;
        }
    } else {
        if (symbol == NULL_UNICODE && !jo.has_string("abstract")) {
            debugmsg("sym is not defined for overmap_terrain %s (%s)", id.c_str(), name);
        }
        if (!jo.has_string("sym") && jo.has_number("sym")) {
            debugmsg("sym is defined as number instead of string for overmap_terrain %s (%s)",
                     id.c_str(), name);
        }
        load_overmap_terrain_mapgens(jo, id.str());
    }
}

void oter_type_t::check() const {}

void oter_type_t::finalize() {
    directional_peers.clear(); // In case of a second finalization.

    if (is_rotatable()) {
        for (om_direction::type dir : om_direction::all) {
            register_terrain(oter_t(*this, dir), static_cast<size_t>(dir), om_direction::size);
        }
    } else if (has_flag(oter_flags::line_drawing)) {
        for (size_t i = 0; i < om_lines::size; ++i) {
            register_terrain(oter_t(*this, i), i, om_lines::size);
        }
    } else {
        register_terrain(oter_t(*this), 0, 1);
    }
}

void oter_type_t::register_terrain(const oter_t& peer, size_t n, size_t max_n) {
    assert(n < max_n);
    assert(peer.type_is(*this));

    directional_peers.resize(max_n);

    if (peer.id.is_valid()) {
        directional_peers[n] = peer.id.id();
        debugmsg("Can't register the new overmap terrain \"%s\". It already exists.",
                 peer.id.c_str());
    } else {
        directional_peers[n] = terrains.insert(peer).id.id();
    }
}

auto oter_type_t::get_first() const -> oter_id {
    assert(!directional_peers.empty());
    return directional_peers.front();
}

auto oter_type_t::get_rotated(om_direction::type dir) const -> oter_id {
    if (dir == om_direction::type::invalid) {
        debugmsg("Invalid rotation was asked from overmap terrain \"%s\".", id.c_str());
        return ot_null;
    } else if (dir == om_direction::type::none || !is_rotatable()) {
        return directional_peers.front();
    }
    assert(directional_peers.size() == om_direction::size);
    return directional_peers[static_cast<size_t>(dir)];
}

auto oter_type_t::get_linear(size_t n) const -> oter_id {
    if (!has_flag(oter_flags::line_drawing)) {
        debugmsg("Overmap terrain \"%s \" isn't drawn with lines.", id.c_str());
        return ot_null;
    }
    if (n >= om_lines::size) {
        debugmsg("Invalid overmap line (%d) was asked from overmap terrain \"%s\".", n, id.c_str());
        return ot_null;
    }
    assert(directional_peers.size() == om_lines::size);
    return directional_peers[n];
}

oter_t::oter_t(): oter_t(oter_type_t::null_type) {}

oter_t::oter_t(const oter_type_t& type): type(&type), id(type.id.str()), symbol(type.symbol) {}

oter_t::oter_t(const oter_type_t& type, om_direction::type dir)
    : type(&type),
      id(type.id.str() + "_" + io::enum_to_string(dir)),
      dir(dir),
      symbol(om_direction::rotate_symbol(type.symbol, dir)),
      line(om_lines::from_dir(dir)) {}

oter_t::oter_t(const oter_type_t& type, size_t line)
    : type(&type),
      id(type.id.str() + om_lines::all[line].suffix),
      symbol(om_lines::all[line].symbol),
      line(line) {}

namespace {

struct land_use_style {
    uint32_t symbol;
    nc_color color;
};

auto style_for(oter_land_use use) -> land_use_style {
    switch (use) {
        case oter_land_use::residential:
            return {'R', c_yellow};
        case oter_land_use::commercial:
            return {'C', c_light_blue};
        case oter_land_use::mixed_use:
            return {'M', c_pink};
        case oter_land_use::industrial:
            return {'I', c_brown};
        case oter_land_use::institutional:
            return {'S', c_light_cyan};
        case oter_land_use::recreational:
            return {'P', c_light_green};
        case oter_land_use::agricultural:
            return {'A', c_green};
        case oter_land_use::transportation:
            return {'T', c_light_gray};
        case oter_land_use::none:
        case oter_land_use::last:
            break;
    }
    debugmsg("No overlay style for this overmap land use");
    abort();
}

} // namespace

auto oter_t::get_symbol(bool show_land_use) const -> std::string {
    return utf32_to_utf8(
        show_land_use && type->land_use != oter_land_use::none
            ? style_for(type->land_use).symbol
            : symbol);
}

auto oter_t::get_color(bool show_land_use) const -> nc_color {
    return show_land_use && type->land_use != oter_land_use::none
             ? style_for(type->land_use).color
             : type->color;
}

auto oter_t::get_mapgen_id() const -> std::string {
    return type->has_flag(oter_flags::line_drawing)
             ? type->id.str() + om_lines::mapgen_suffixes[om_lines::all[line].mapgen]
             : type->id.str();
}

auto oter_t::get_rotated(om_direction::type dir) const -> oter_id {
    return type->has_flag(oter_flags::line_drawing)
             ? type->get_linear(om_lines::rotate(this->line, dir))
             : type->get_rotated(om_direction::add(this->dir, dir));
}

void oter_t::get_rotation_and_subtile(int& rotation, int& subtile) const {
    if (is_linear()) {
        const om_lines::type& t = om_lines::all[line];
        rotation = t.rotation;
        subtile = t.subtile;
    } else if (is_rotatable()) {
        rotation = om_direction::get_num_ccw_rotations(get_dir());
        subtile = -1;
    } else {
        rotation = 0;
        subtile = -1;
    }
}

auto oter_t::get_rotation() const -> int {
    if (is_linear()) {
        const om_lines::type& t = om_lines::all[line];
        // It turns out the rotation used for linear things is the opposite of
        // the rotation used for other things.  Sigh.
        return (4 - t.rotation) % 4;
    }
    if (is_rotatable()) { return static_cast<int>(get_dir()); }
    return 0;
}

auto oter_t::type_is(const oter_type_id& type_id) const -> bool { return type->id.id() == type_id; }

auto oter_t::type_is(const oter_type_t& type) const -> bool { return this->type == &type; }

auto oter_t::has_connection(om_direction::type dir) const -> bool {
    // TODO: It's a DAMN UGLY hack. Remove it as soon as possible.
    static const oter_str_id road_manhole("road_nesw_manhole");
    if (id == road_manhole) { return true; }
    return om_lines::has_segment(line, dir);
}

auto oter_t::is_hardcoded() const -> bool {
    // TODO: This set only exists because so does the monstrous 'if-else' statement in @ref
    // map::draw_map(). Get rid of both.
    static const std::set<std::string> hardcoded_mapgen = {
        "looted_building", // pseudo-terrain
        "mine",
        "mine_down",
        "mine_finale",
        "office_tower_1",
        "office_tower_1_entrance",
        "office_tower_1_entry",
        "office_tower_1_offices",
        "office_tower_1_lobby",
        "office_tower_1_rear",
        "office_tower_b",
        "office_tower_b_entrance",
        "office_tower_b_entry",
        "office_tower_b_offices",
        "office_tower_b_lobby",
        "office_tower_b_rear",
        "temple",
        "temple_finale",
        "temple_stairs"};

    return hardcoded_mapgen.contains(get_mapgen_id());
}

void overmap_terrains::load(const JsonObject& jo, const std::string& src) {
    terrain_types.load(jo, src);
}

void overmap_terrains::check_consistency() {
    const auto& contexts = get_mapgen_settings().population_contexts;
    for (const auto& elem : terrain_types.get_all()) {
        elem.check();
        if (!contexts.contains(elem.resolved_population_context())) {
            debugmsg("Invalid population context \"%s\" in overmap terrain \"%s\".",
                     elem.resolved_population_context(), elem.id.str());
        }
        if (elem.static_spawns.group && !elem.static_spawns.group.is_valid()) {
            debugmsg("Invalid monster group \"%s\" in spawns of \"%s\".",
                     elem.static_spawns.group.c_str(), elem.id.c_str());
        }
    }

    for (const auto& elem : terrains.get_all()) {
        const std::string mid = elem.get_mapgen_id();

        if (mid.empty()) { continue; }

        const bool exists_hardcoded = elem.is_hardcoded();

        if (has_mapgen_for(mid)) {
            if (test_mode && exists_hardcoded) {
                debugmsg(
                    "Mapgen terrain \"%s\" exists in both JSON and a hardcoded function.  Consider removing the latter.",
                    mid.c_str());
            }
        } else if (!exists_hardcoded) {
            debugmsg("No mapgen terrain exists for \"%s\".", mid.c_str());
        }
    }
}

void overmap_terrains::finalize() {
    terrain_types.finalize();

    for (const auto& elem : terrain_types.get_all()) {
        const_cast<oter_type_t&>(elem).finalize(); // This cast is ugly, but safe.
    }

    set_oter_ids();
}

void overmap_terrains::reset() {
    terrain_types.reset();
    terrains.reset();
    terrain_access.clear();
    overmap_labels::reset();
}

auto overmap_terrains::get_all() -> const std::vector<oter_t>& { return terrains.get_all(); }

static auto is_amongst_locations(
    const oter_id& oter, const cata::flat_set<overmap_location_id>& locations) -> bool {
    return std::any_of(locations.begin(), locations.end(), [&oter](const overmap_location_id& loc) {
        return loc->test(oter);
    });
}

auto overmap_special_locations::can_be_placed_on(const oter_id& oter) const -> bool {
    return is_amongst_locations(oter, locations);
}

void overmap_special_locations::deserialize(JsonIn& jsin) {
    JsonArray ja = jsin.get_array();

    if (ja.size() != 2) { ja.throw_error("expected array of size 2"); }

    ja.read(0, p, true);
    ja.read(1, locations, true);
}

void overmap_special_terrain::deserialize(JsonIn& jsin) {
    JsonObject om = jsin.get_object();
    om.read("point", p);
    om.read("overmap", terrain);
    om.read("locations", locations);
}

auto operator+(const cube_direction l, const om_direction::type r) -> cube_direction {
    return l + static_cast<int>(r);
}

auto operator+(const cube_direction d, int i) -> cube_direction {
    switch (d) {
        case cube_direction::north:
        case cube_direction::east:
        case cube_direction::south:
        case cube_direction::west:
            return static_cast<cube_direction>((static_cast<int>(d) + i) % 4);
        case cube_direction::above:
        case cube_direction::below:
            return d;
        case cube_direction::last:
            break;
    }
    debugmsg("Invalid cube_direction");
    abort();
}

auto operator-(const cube_direction l, const om_direction::type r) -> cube_direction {
    return l - static_cast<int>(r);
}

auto operator-(const cube_direction d, int i) -> cube_direction {
    switch (d) {
        case cube_direction::north:
        case cube_direction::east:
        case cube_direction::south:
        case cube_direction::west:
            return static_cast<cube_direction>((static_cast<int>(d) - i + 4) % 4);
        case cube_direction::above:
        case cube_direction::below:
            return d;
        case cube_direction::last:
            break;
    }
    debugmsg("Invalid cube_direction");
    abort();
}

auto displace(cube_direction d) -> tripoint {
    switch (d) {
        case cube_direction::north:
            return tripoint_north;
        case cube_direction::east:
            return tripoint_east;
        case cube_direction::south:
            return tripoint_south;
        case cube_direction::west:
            return tripoint_west;
        case cube_direction::above:
            return tripoint_above;
        case cube_direction::below:
            return tripoint_below;
        case cube_direction::last:
            break;
    }
    debugmsg("Invalid cube_direction");
    abort();
}

namespace {
thread_local bool planning_region = false;
thread_local fluid_grid::connection_map* planned_fluid = nullptr;
} // namespace
struct placed_connection {
    overmap_connection_id connection;
    pos_dir<tripoint_om_omt> where;
};

struct special_placement_result {
    std::vector<tripoint_om_omt> omts_used;
    std::vector<placed_connection> cons_used;
    std::vector<std::pair<om_pos_dir, std::string>> joins_used;
    bool complete = true;
};

struct planned_special_geometry {
    special_placement_result placement;
    std::map<tripoint_om_omt, oter_id> tiles;
    std::map<tripoint_rel_omt, std::unique_ptr<planned_special_geometry>> nested;
    bool record_unique = true;
};

namespace overmap_unique_sites {
namespace {

struct placement {
    overmap_special_id special;
    tripoint_om_omt origin;
    om_direction::type rotation;
    unsigned int seed;
    planned_special_geometry geometry;
    std::vector<tripoint_om_omt> footprint;
    bool large = false;
};

struct plan {
    std::map<point_abs_om, std::vector<placement>> areas;
    std::vector<overmap_special_id> failed_required;
};
using key = std::tuple<
    std::uint64_t, dimension_id, unsigned int, int, int, std::vector<overmap_special_id>>;

thread_local batch* active_batch = nullptr;
std::atomic<std::uint64_t> generation_epoch{0};

} // namespace

struct batch {
    mutable std::mutex mutex;
    std::map<key, std::shared_future<plan>> plans;
};

namespace {
batch world_cache;

auto primary_plans(unsigned int seed) -> std::vector<std::pair<key, std::shared_future<plan>>> {
    const auto lock = std::scoped_lock(world_cache.mutex);
    auto result = std::vector<std::pair<key, std::shared_future<plan>>>{};
    const auto epoch = generation_epoch.load();
    for (const auto& entry : world_cache.plans) {
        const auto& [plan_epoch, dimension, plan_seed, city_size, city_spacing, specials] =
            entry.first;
        if (plan_epoch == epoch && dimension.is_empty() && plan_seed == seed) {
            result.push_back(entry);
        }
    }
    return result;
}

void write_geometry(JsonOut& out, const planned_special_geometry& geometry) {
    out.start_object();
    out.member("record_unique", geometry.record_unique);
    out.member("complete", geometry.placement.complete);
    out.member("omts_used", geometry.placement.omts_used);
    out.member("joins_used", geometry.placement.joins_used);
    out.member("connections_used");
    out.start_array();
    for (const auto& access : geometry.placement.cons_used) {
        out.write(std::pair{access.connection, access.where});
    }
    out.end_array();
    out.member("tiles");
    out.write_as_array(geometry.tiles);
    out.member("nested");
    out.start_array();
    for (const auto& [offset, child] : geometry.nested) {
        out.start_array();
        out.write(offset);
        write_geometry(out, *child);
        out.end_array();
    }
    out.end_array();
    out.end_object();
}

auto read_geometry(const JsonObject& obj) -> planned_special_geometry {
    auto result = planned_special_geometry{};
    result.record_unique = obj.get_bool("record_unique");
    result.placement.complete = obj.get_bool("complete");
    obj.read("omts_used", result.placement.omts_used, true);
    obj.read("joins_used", result.placement.joins_used, true);
    for (const JsonValue& value : obj.get_array("connections_used")) {
        auto connection = std::pair<overmap_connection_id, om_pos_dir>{};
        value.read(connection, true);
        result.placement.cons_used.push_back({connection.first, connection.second});
    }
    for (const JsonValue& value : obj.get_array("tiles")) {
        auto tile = std::pair<tripoint_om_omt, oter_str_id>{};
        value.read(tile, true);
        if (!overmap::inbounds(tile.first) || !tile.second.is_valid()) {
            value.throw_error("Invalid terrain tile in saved unique site");
        }
        result.tiles.emplace(tile.first, tile.second.id());
    }
    for (JsonArray child : obj.get_array("nested")) {
        auto offset = tripoint_rel_omt{};
        if (child.size() != 2) { child.throw_error("Invalid nested unique site"); }
        child.read(0, offset, true);
        auto geometry = read_geometry(child.get_object(1));
        result.nested
            .emplace(offset, std::make_unique<planned_special_geometry>(std::move(geometry)));
    }
    return result;
}

void write_placement(JsonOut& out, point_abs_om area, const placement& site) {
    out.start_object();
    out.member("area", area);
    out.member("special", site.special);
    out.member("origin", site.origin);
    out.member("rotation", site.rotation);
    out.member("seed", site.seed);
    out.member("footprint", site.footprint);
    out.member("large", site.large);
    out.member("geometry");
    write_geometry(out, site.geometry);
    out.end_object();
}
} // namespace

auto make_batch() -> std::shared_ptr<batch> { return std::make_shared<batch>(); }

auto primary_cache() -> batch* { return &world_cache; }

auto primary_origins(unsigned int seed) -> std::map<overmap_special_id, tripoint_abs_omt> {
    auto result = std::map<overmap_special_id, tripoint_abs_omt>{};
    for (const auto& entry : primary_plans(seed)) {
        for (const auto& [area, sites] : entry.second.get().areas) {
            for (const auto& site : sites) {
                if (site.geometry.record_unique) {
                    result.try_emplace(site.special, project_combine(area, site.origin));
                }
            }
        }
    }
    return result;
}

void serialize_primary(JsonOut& out, unsigned int seed) {
    out.start_array();
    for (const auto& [cache_key, future] : primary_plans(seed)) {
        const auto& result = future.get();
        out.start_object();
        out.member("world_seed", seed);
        out.member("city_size", std::get<3>(cache_key));
        out.member("city_spacing", std::get<4>(cache_key));
        out.member("specials", std::get<5>(cache_key));
        out.member("failed_required", result.failed_required);
        out.member("placements");
        out.start_array();
        for (const auto& [area, sites] : result.areas) {
            for (const auto& site : sites) { write_placement(out, area, site); }
        }
        out.end_array();
        out.end_object();
    }
    out.end_array();
}

void deserialize_primary(JsonIn& in) {
    auto restored = decltype(world_cache.plans){};
    for (JsonObject obj : in.get_array()) {
        auto specials = std::vector<overmap_special_id>{};
        obj.read("specials", specials, true);
        if (!std::ranges::all_of(specials, [](const auto& id) { return id.is_valid(); })) {
            obj.throw_error("Unknown globally unique overmap special in saved plan", "specials");
        }
        auto cache_key = key{
            0,
            dimension_id{},
            obj.get_member("world_seed").get_uint(),
            obj.get_int("city_size"),
            obj.get_int("city_spacing"),
            specials};
        auto result = plan{};
        obj.read("failed_required", result.failed_required, true);
        for (JsonObject site : obj.get_array("placements")) {
            auto area = point_abs_om{};
            auto placement = overmap_unique_sites::placement{};
            site.read("area", area, true);
            site.read("special", placement.special, true);
            site.read("origin", placement.origin, true);
            site.read("footprint", placement.footprint, true);
            placement.rotation = static_cast<om_direction::type>(site.get_int("rotation"));
            placement.seed = site.get_member("seed").get_uint();
            placement.large = site.get_bool("large");
            placement.geometry = read_geometry(site.get_object("geometry"));
            if (placement.rotation < om_direction::type::north
                || placement.rotation >= om_direction::type::last
                || !overmap::inbounds(placement.origin)
                || !std::ranges::contains(specials, placement.special)) {
                site.throw_error("Invalid placement in saved unique site plan");
            }
            result.areas[area].push_back(std::move(placement));
        }
        auto promise = std::promise<plan>{};
        auto future = promise.get_future().share();
        promise.set_value(std::move(result));
        if (!restored.emplace(std::move(cache_key), std::move(future)).second) {
            obj.throw_error("Duplicate saved unique site plan");
        }
    }

    const auto lock = std::scoped_lock(world_cache.mutex);
    std::erase_if(world_cache.plans, [](const auto& entry) {
        return std::get<1>(entry.first).is_empty();
    });
    const auto epoch = generation_epoch.load();
    while (!restored.empty()) {
        auto entry = restored.extract(restored.begin());
        std::get<0>(entry.key()) = epoch;
        world_cache.plans.insert(std::move(entry));
    }
}

auto plan_count(const batch* cache) -> std::size_t {
    const auto& selected = cache ? *cache : world_cache;
    const std::scoped_lock lock(selected.mutex);
    return selected.plans.size();
}

void retry_placements() {
    // Keep the road survey for this seed. It only depends on natural terrain
    // and settlement centers, never on the choice of unique sites.
    const std::scoped_lock lock(world_cache.mutex);
    world_cache.plans.clear();
}

void reset_world_cache() {
    const std::scoped_lock lock(world_cache.mutex);
    ++generation_epoch;
    world_cache.plans.clear();
}

scoped_batch::scoped_batch(batch* active): previous(std::exchange(active_batch, active)) {}

scoped_batch::~scoped_batch() { active_batch = previous; }

} // namespace overmap_unique_sites

namespace regional_plan {
namespace {
struct reservation_context {
    const area_job& job;
    std::vector<start_reservation>& sites;
};
thread_local const reservation_context* recording = nullptr;
} // namespace
void record_prepared_start(start_reservation placement) {
    recording->sites.push_back(std::move(placement));
}
void start_reservation::serialize(JsonOut& out) const {
    out.start_object();
    out.member("special", id);
    out.member("origin", origin);
    out.member("rotation", rotation);
    out.member("seed", seed);
    out.member("town", town);
    out.member("size", size);
    out.member("preparation", preparation);
    if (geometry) {
        out.member("geometry");
        overmap_unique_sites::write_geometry(out, *geometry);
    }
    out.end_object();
}
void start_reservation::deserialize(const JsonObject& obj) {
    obj.read("special", id, true);
    obj.read("origin", origin, true);
    rotation = obj.get_int("rotation");
    seed = obj.get_member("seed").get_uint();
    obj.read("town", town, true);
    size = obj.get_int("size");
    obj.read("preparation", preparation, true);
    if (!id.is_valid() || id->has_flag("GLOBALLY_UNIQUE") || !overmap::inbounds(origin)
        || rotation < static_cast<int>(om_direction::type::north)
        || rotation >= static_cast<int>(om_direction::type::last)
        || std::ranges::
            any_of(preparation, [](const auto& tile) { return !overmap::inbounds(tile.first); })) {
        obj.throw_error("Invalid regional start reservation");
    }
    if (obj.has_member("geometry")) {
        geometry = std::make_shared<planned_special_geometry>(
            overmap_unique_sites::read_geometry(obj.get_object("geometry")));
    }
}
void start_reservation::apply(overmap& area) const {
    for (const auto& [tile, terrain] : preparation) { area.ter_set(tile, terrain); }
    const auto rng = scoped_rng(seed);
    const auto nearest = city(town, size);
    const auto placement_rng = scoped_rng(seed);
    if (area.place_special(*id, origin, static_cast<om_direction::type>(rotation), nearest, false,
                           true, geometry.get())
            .empty()) {
        throw std::runtime_error("Failed to apply reserved start " + id.str());
    }
}
} // namespace regional_plan

namespace {

struct special_trial {
    const overmap* target;
    std::map<tripoint_om_omt, oter_id> before;
    special_trial* parent = nullptr;
    bool reject_incomplete = false;
    const std::function<bool(tripoint_om_omt)>* available = nullptr;
};

thread_local special_trial* active_special_trial = nullptr;
thread_local std::optional<unsigned int> generation_world_seed;

} // namespace

struct rotated_special_footprint {
    std::vector<tripoint_rel_omt> offsets;
    tripoint_rel_omt min;
    tripoint_rel_omt max;

    auto fits(tripoint_om_omt origin) const -> bool {
        return offsets.empty()
            || (overmap::inbounds(origin + min, 1) && overmap::inbounds(origin + max, 1));
    }
};

struct overmap_special_data {
    std::vector<overmap_special_locations> locations;
    std::array<rotated_special_footprint, om_direction::size> footprints;

    virtual ~overmap_special_data() = default;
    virtual void finalize(
        const std::string& context,
        const cata::flat_set<overmap_location_id>& default_locations) = 0;
    virtual void check(const std::string& context) const = 0;
    virtual auto get_terrain_at(const tripoint_rel_omt& p) const -> const oter_str_id& = 0;
    virtual auto all_terrains() const -> std::vector<oter_str_id> = 0;
    virtual auto preview_terrains() const -> std::vector<overmap_special_terrain> = 0;
    virtual auto required_locations() const -> std::vector<overmap_special_locations> = 0;
    virtual auto place(
        overmap& om, const tripoint_om_omt& origin, om_direction::type dir,
        const overmap_special& special) const -> special_placement_result = 0;
};

namespace {

void load_special_terrain_variants(
    const JsonObject& obj, weighted_int_list<oter_str_id>& variants) {
    if (!obj.has_member("overmap_variants")) { return; }
    if (!obj.has_string("overmap")) {
        obj.throw_error("Expected a legacy terrain alongside its variants", "overmap");
    }
    variants.clear();
    for (JsonArray pair : obj.get_array("overmap_variants")) {
        if (pair.size() != 2) { pair.throw_error("Expected a terrain ID and weight"); }
        const oter_str_id id(pair.get_string(0));
        const int weight = pair.get_int(1);
        if (id.str().empty() || weight <= 0 || variants.get_specific_weight(id) > 0
            || weight > INT_MAX - variants.get_weight()) {
            pair.throw_error("Expected a distinct terrain ID and positive, bounded weight");
        }
        variants.add(id, weight);
    }
    if (variants.empty()) {
        obj.throw_error("Expected at least one terrain variant", "overmap_variants");
    }
}

void check_special_terrain_variants(
    const std::string& context, const oter_str_id& base,
    const weighted_int_list<oter_str_id>& variants) {
    for (const auto& variant : variants) {
        if (!variant.obj.is_valid()) {
            debugmsg("In %s, terrain variant \"%s\" is invalid.", context, variant.obj.c_str());
        } else if (base.is_valid()
                   && variant.obj->get_type_id()->land_use != base->get_type_id()->land_use) {
            debugmsg("In %s, terrain variant \"%s\" has different land use.", context,
                     variant.obj.c_str());
        }
    }
}

auto pick_special_terrain(
    const overmap& om, const tripoint_om_omt& location, const oter_str_id& terrain,
    const weighted_int_list<oter_str_id>& variants, om_direction::type rotation) -> oter_id {
    if (variants.empty()) { return terrain->get_rotated(rotation); }
    const auto base = om.global_base_point();
    const auto seed = generation_world_seed ? *generation_world_seed : g->get_seed();
    const auto roll = overmap_generation::sample(
        overmap_generation::mix(seed, 4231U + static_cast<unsigned>(location.z())),
        {base.x() + location.x(), base.y() + location.y()});
    return (*variants.pick(roll))->get_rotated(rotation);
}

auto matches_special_terrain(
    const oter_id& placed, om_direction::type rotation, const oter_str_id& base,
    const weighted_int_list<oter_str_id>& variants) -> bool {
    return base->get_rotated(rotation) == placed
        || std::ranges::any_of(variants, [&](const auto& choice) {
               return choice.obj->get_rotated(rotation) == placed;
           });
}

} // namespace

struct fixed_overmap_special_data: overmap_special_data {
    struct tile: overmap_special_terrain {
        weighted_int_list<oter_str_id> variants;

        tile() = default;
        explicit tile(const overmap_special_terrain& ter): overmap_special_terrain(ter) {}

        void deserialize(JsonIn& jsin) {
            const JsonObject obj = jsin.get_object();
            obj.read("point", p);
            obj.read("overmap", terrain);
            obj.read("locations", locations);
            load_special_terrain_variants(obj, variants);
        }

        auto matches(const oter_id& placed, om_direction::type rotation) const -> bool {
            return matches_special_terrain(placed, rotation, terrain, variants);
        }
    };

    std::vector<tile> terrains;
    std::vector<overmap_site::anchor> anchors;

    fixed_overmap_special_data() = default;
    explicit fixed_overmap_special_data(const overmap_special_terrain& ter): terrains{tile(ter)} {}

    void finalize(
        const std::string& /*context*/,
        const cata::flat_set<overmap_location_id>& default_locations) override {
        // If the special has default locations, then add those to the locations
        // of each of the terrains IF the terrain has no locations already.
        for (auto& t : terrains) {
            if (t.locations.empty()) { t.locations = default_locations; }
        }
    }

    void check(const std::string& context) const override {
        std::set<oter_str_id> invalid_terrains;
        std::set<tripoint_rel_omt> points;

        for (const tile& elem : terrains) {
            const oter_str_id& oter = elem.terrain;

            if (!oter.is_valid()) {
                if (!invalid_terrains.contains(oter)) {
                    // Not a huge fan of the the direct id manipulation here, but I don't know
                    // how else to do this
                    oter_str_id invalid(oter.str() + "_north");
                    if (invalid.is_valid()) {
                        debugmsg("In %s, terrain \"%s\" rotates, but is specified without a "
                                 "rotation.",
                                 context, oter.str());
                    } else {
                        debugmsg("In %s, terrain \"%s\" is invalid.", context, oter.str());
                    }
                    invalid_terrains.insert(oter);
                }
            }

            check_special_terrain_variants(context, oter, elem.variants);

            const auto& pos = elem.p;

            if (points.contains(pos)) {
                debugmsg("In %s, point %s is duplicated.", context, pos.to_string());
            } else {
                points.insert(pos);
            }

            if (elem.locations.empty()) {
                debugmsg("In %s, no location is defined for point %s or the "
                         "overall special.",
                         context, pos.to_string());
            }

            for (const auto& l : elem.locations) {
                if (!l.is_valid()) {
                    debugmsg("In %s, point %s, location \"%s\" is invalid.", context,
                             pos.to_string(), l.c_str());
                }
            }
        }
    }

    auto get_terrain_at(const tripoint_rel_omt& p) const -> const oter_str_id& override {
        const auto iter = std::
            find_if(terrains.begin(), terrains.end(), [&p](const overmap_special_terrain& elem) {
                return elem.p == p;
            });
        if (iter == terrains.end()) { return oter_str_id::NULL_ID(); }
        return iter->terrain;
    }

    auto all_terrains() const -> std::vector<oter_str_id> override {
        std::vector<oter_str_id> result;
        for (const tile& ter : terrains) {
            result.push_back(ter.terrain);
            for (const auto& variant : ter.variants) { result.push_back(variant.obj); }
        }
        return result;
    }

    auto preview_terrains() const -> std::vector<overmap_special_terrain> override {
        std::vector<overmap_special_terrain> result;
        std::copy_if(terrains.begin(), terrains.end(), std::back_inserter(result),
                     [](const overmap_special_terrain& terrain) { return terrain.p.z() == 0; });
        return result;
    }

    auto required_locations() const -> std::vector<overmap_special_locations> override {
        std::vector<overmap_special_locations> result;
        std::copy(terrains.begin(), terrains.end(), std::back_inserter(result));
        return result;
    }

    auto place(
        overmap& om, const tripoint_om_omt& origin, om_direction::type dir,
        const overmap_special& special) const -> special_placement_result override {
        special_placement_result result;

        const bool blob = special.has_flag("BLOB");

        for (const auto& elem : terrains) {
            const tripoint_om_omt location = origin + om_direction::rotate(elem.p, dir);
            result.omts_used.push_back(location);
            const oter_id tid =
                pick_special_terrain(om, location, elem.terrain, elem.variants, dir);

            om.ter_set(location, tid);

            if (blob) {
                for (int x = -2; x <= 2; x++) {
                    for (int y = -2; y <= 2; y++) {
                        const tripoint_om_omt nearby_pos = location + point(x, y);
                        if (!overmap::inbounds(nearby_pos)) { continue; }
                        if (one_in(1 + std::abs(x) + std::abs(y))
                            && !om.is_unique_site_reserved(nearby_pos)
                            && elem.can_be_placed_on(om.ter(nearby_pos))) {
                            om.ter_set(nearby_pos, tid);
                        }
                    }
                }
            }
        }

        return result;
    }
};

struct mutable_overmap_join {
    std::string id;
    std::string opposite_id;
    cata::flat_set<overmap_location_id> into_locations;
    unsigned priority;                              // NOLINT(cata-serialize)
    const mutable_overmap_join* opposite = nullptr; // NOLINT(cata-serialize)

    void deserialize(JsonIn& jin) {
        if (jin.test_string()) {
            id = jin.get_string();
        } else {
            JsonObject jo = jin.get_object();
            jo.read("id", id, true);
            jo.read("into_locations", into_locations, true);
            jo.read("opposite", opposite_id, true);
        }
    }
};

enum class join_type { mandatory, optional, available, reject, last };

template <> struct enum_traits<join_type> {
    static constexpr join_type last = join_type::last;
};

namespace io {

template <> auto enum_to_string<join_type>(join_type data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case join_type::mandatory:
            return "mandatory";
        case join_type::optional:
            return "optional";
        case join_type::available:
            return "available";
        case join_type::reject:
            return "reject";
        // *INDENT-ON*
        case join_type::last:
            break;
    }
    debugmsg("Invalid join_type");
    abort();
}

} // namespace io

struct mutable_overmap_terrain_join {
    std::string join_id;
    const mutable_overmap_join* join = nullptr; // NOLINT(cata-serialize)
    cata::flat_set<std::string> alternative_join_ids;
    cata::flat_set<const mutable_overmap_join*> alternative_joins; // NOLINT(cata-serialize)
    join_type type = join_type::mandatory;

    void finalize(
        const std::string& context,
        const std::unordered_map<std::string, mutable_overmap_join*>& joins) {
        auto join_it = joins.find(join_id);
        if (join_it != joins.end()) {
            join = join_it->second;
        } else {
            debugmsg("invalid join id %s in %s", join_id, context);
        }
        alternative_joins.clear();
        for (const std::string& alt_join_id : alternative_join_ids) {
            auto alt_join_it = joins.find(alt_join_id);
            if (alt_join_it != joins.end()) {
                alternative_joins.insert(alt_join_it->second);
            } else {
                debugmsg("invalid join id %s in %s", alt_join_id, context);
            }
        }
    }

    void deserialize(JsonIn& jin) {
        if (jin.test_string()) {
            jin.read(join_id, true);
        } else if (jin.test_object()) {
            JsonObject jo = jin.get_object();
            jo.read("id", join_id, true);
            jo.read("type", type, true);
            jo.read("alternatives", alternative_join_ids, true);
        } else {
            jin.error("Expected string or object");
        }
    }
};

using join_map = std::unordered_map<cube_direction, mutable_overmap_terrain_join>;

struct z_constraints {
    enum class constraint_type { any, range, top, bottom, offset };

    constraint_type type = constraint_type::any;
    int min = INT_MIN;
    int max = INT_MAX;

    auto check(const tripoint_om_omt& pos, const int z_min, const int z_max) const -> bool {
        switch (type) {
            case constraint_type::any:
                return true;
            case constraint_type::range:
                return pos.z() <= max && pos.z() >= min;
            case constraint_type::top:
                return pos.z() >= z_max;
            case constraint_type::bottom:
                return pos.z() <= z_min;
            case constraint_type::offset:
                return pos.z() == max + z_max || pos.z() == min + z_min;
        }
        return false;
    }

    void deserialize(JsonIn& jsin) {
        if (jsin.test_int()) {
            int v = jsin.get_int();
            min = v;
            max = v;
            type = constraint_type::range;
        } else if (jsin.test_array()) {
            JsonArray ja = jsin.get_array();
            if (ja.size() != 2) { ja.throw_error("Array should be in format [min, max]"); }
            min = ja.get_int(0);
            max = ja.get_int(1);
            type = constraint_type::range;
        } else if (jsin.test_string()) {
            std::string type_string = jsin.get_string();
            if (type_string == "top") {
                type = constraint_type::top;
            } else if (type_string == "bottom") {
                type = constraint_type::bottom;
            } else {
                jsin.error("String should be 'top' or 'bottom'");
            }
        } else if (jsin.test_object()) {
            JsonObject jo = jsin.get_object();
            jo.read("top", max, true);
            jo.read("bottom", min, true);
            type = constraint_type::offset;
            if (max == INT_MAX && min == INT_MIN) {
                jo.throw_error("Object should have at least one of 'top' and 'bottom' properties.");
            }
        } else {
            jsin.error("Unrecognized z-constraints");
        }
    }
};

struct mutable_special_connection {
    overmap_connection_id connection;

    void deserialize(const JsonObject& jo) { jo.read("connection", connection); }

    void check(const std::string& context) const {
        if (!connection.is_valid()) {
            debugmsg("invalid connection id %s in %s", connection.str(), context);
        }
    }
};

struct mutable_overmap_terrain {
    oter_str_id terrain;
    weighted_int_list<oter_str_id> variants;
    cata::flat_set<overmap_location_id> locations;
    join_map joins;
    std::map<cube_direction, mutable_special_connection> connections;

    void finalize(
        const std::string& context,
        const std::unordered_map<std::string, mutable_overmap_join*>& special_joins,
        const cata::flat_set<overmap_location_id>& default_locations) {
        if (locations.empty()) { locations = default_locations; }
        for (join_map::value_type& p : joins) {
            mutable_overmap_terrain_join& ter_join = p.second;
            ter_join.finalize(context, special_joins);
        }
    }

    void check(const std::string& context) const {
        if (!terrain.is_valid()) {
            debugmsg("invalid overmap terrain id %s in %s", terrain.str(), context);
        }
        check_special_terrain_variants(context, terrain, variants);

        if (locations.empty()) { debugmsg("In %s, no locations are defined", context); }

        for (const overmap_location_id& loc : locations) {
            if (!loc.is_valid()) {
                debugmsg("invalid overmap location id %s in %s", loc.str(), context);
            }
        }

        for (const std::pair<const cube_direction, mutable_special_connection>& p : connections) {
            p.second.check(
                string_format("connection %s in %s", io::enum_to_string(p.first), context));
        }
    }

    void deserialize(JsonIn& jin) {
        JsonObject jo = jin.get_object();
        jo.read("overmap", terrain, true);
        load_special_terrain_variants(jo, variants);
        jo.read("locations", locations);
        for (int i = 0; i != static_cast<int>(cube_direction::last); ++i) {
            cube_direction dir = static_cast<cube_direction>(i);
            std::string dir_s = io::enum_to_string(dir);
            if (jo.has_member(dir_s)) { jo.read(dir_s, joins[dir], true); }
        }
        jo.read("connections", connections);
    }
};

struct mutable_overmap_piece_candidate {
    const mutable_overmap_terrain* overmap; // NOLINT(cata-serialize)
    tripoint_om_omt pos;
    om_direction::type rot = om_direction::type::north;
};

struct mutable_overmap_placement_rule_piece {
    std::string overmap_id;
    const mutable_overmap_terrain* overmap; // NOLINT(cata-serialize)
    tripoint_rel_omt pos;
    om_direction::type rot = om_direction::type::north;

    void deserialize(const JsonObject& jo) {
        jo.read("overmap", overmap_id, true);
        jo.read("pos", pos, true);
        jo.read("rot", rot, true);
    }
};

struct mutable_overmap_placement_rule_remainder;

struct mutable_overmap_placement_rule {
    std::string name;
    std::string required_join;
    std::string scale;
    z_constraints z;
    std::optional<bool> rotate;
    std::optional<point_abs_om> om_pos;
    std::vector<mutable_overmap_placement_rule_piece> pieces;
    std::vector<overmap_special_connection> connections;
    // NOLINTNEXTLINE(cata-serialize)
    std::vector<std::pair<rel_pos_dir, const mutable_overmap_terrain_join*>> outward_joins;
    int_distribution max = int_distribution(INT_MAX);
    int weight = INT_MAX;

    auto description() const -> std::string {
        if (!name.empty()) { return name; }
        std::string first_om_id = pieces[0].overmap_id;
        if (pieces.size() == 1) {
            return first_om_id;
        } else {
            return "chunk using overmap " + first_om_id;
        }
    }

    void finalize(
        const std::string& context,
        const std::unordered_map<std::string, mutable_overmap_terrain>& special_overmaps) {
        std::unordered_map<tripoint_rel_omt, const mutable_overmap_placement_rule_piece*>
            pieces_by_pos;
        for (mutable_overmap_placement_rule_piece& piece : pieces) {
            bool inserted = pieces_by_pos.emplace(piece.pos, &piece).second;
            if (!inserted) {
                debugmsg("phase of %s has chunk with duplicated position %s", context,
                         piece.pos.to_string());
            }
            auto it = special_overmaps.find(piece.overmap_id);
            if (it == special_overmaps.end()) {
                throw std::runtime_error(string_format(
                    "phase of %s specifies overmap %s which is not defined for that special",
                    context, piece.overmap_id));
            } else {
                piece.overmap = &it->second;
            }
        }
        std::ranges::for_each(connections, &overmap_special_connection::finalize);
        outward_joins.clear();
        for (const mutable_overmap_placement_rule_piece& piece : pieces) {
            const mutable_overmap_terrain& ter = *piece.overmap;
            for (const join_map::value_type& p : ter.joins) {
                const cube_direction dir = p.first;
                const mutable_overmap_terrain_join& ter_join = p.second;
                rel_pos_dir this_side{piece.pos, dir + piece.rot};
                rel_pos_dir other_side = this_side.opposite();
                auto opposite_piece = pieces_by_pos.find(other_side.p);
                if (opposite_piece == pieces_by_pos.end()) {
                    outward_joins.emplace_back(this_side, &ter_join);
                } else if (ter_join.type != join_type::mandatory) {
                    // TODO: Validate rejects in chunks
                    continue;
                } else {
                    const std::string& opposite_join = ter_join.join->opposite_id;
                    const mutable_overmap_placement_rule_piece& other_piece =
                        *opposite_piece->second;
                    const mutable_overmap_terrain& other_om = *other_piece.overmap;

                    auto opposite_om_join = other_om.joins.find(other_side.dir - other_piece.rot);
                    if (opposite_om_join == other_om.joins.end()) {
                        debugmsg(
                            "in phase of %s, %s has adjacent pieces %s at %s and %s at "
                            "%s where the former has a join %s pointed towards the latter, "
                            "but the latter has no join pointed towards the former",
                            context, description(), piece.overmap_id, piece.pos.to_string(),
                            other_piece.overmap_id, other_piece.pos.to_string(), ter_join.join_id);
                    } else if (opposite_om_join->second.join_id != opposite_join) {
                        debugmsg(
                            "in phase of %s, %s has adjacent pieces %s at %s and %s at "
                            "%s where the former has a join %s pointed towards the latter, "
                            "expecting a matching join %s wheras the latter has the join %s "
                            "pointed towards the former",
                            context, description(), piece.overmap_id, piece.pos.to_string(),
                            other_piece.overmap_id, other_piece.pos.to_string(), ter_join.join_id,
                            opposite_join, opposite_om_join->second.join_id);
                    }
                }
            }
        }
    }
    void check(
        const std::string& context,
        const std::unordered_map<std::string, mutable_overmap_join*>& joins,
        const std::unordered_map<std::string, int_distribution>& shared) const {
        if (pieces.empty()) {
            throw std::runtime_error(
                string_format("phase of %s has chunk with zero pieces", context));
        }
        for (const auto& connection : connections) {
            if (!connection.connection.is_valid()) {
                debugmsg("invalid connection id %s in phase of %s", connection.connection.str(),
                         context);
            }
            if (connection.from && connection.initial_dir == cube_direction::last) {
                debugmsg("invalid connection direction at %s in phase of %s",
                         connection.p.to_string(), context);
            }
        }
        int min_max = max.minimum();
        if (min_max < 0) {
            debugmsg("phase of %s specifies max which might be as low as %d; this should "
                     "be a positive number",
                     context, min_max);
        }
        if (!required_join.empty()) {
            auto join = joins.find(required_join);
            if (join == joins.end()) {
                debugmsg("invalid join id %s in phase of %s", required_join, context);
            }
        }
        if (!scale.empty()) {
            auto dist = shared.find(scale);
            if (dist == shared.end()) {
                debugmsg("invalid shared multiplier %s in phase of %s", scale, context);
            }
        }
    }

    auto realise(int scale) const -> mutable_overmap_placement_rule_remainder;

    void deserialize(const JsonObject& jo) {
        jo.read("name", name);
        if (jo.has_member("overmap")) {
            pieces.emplace_back();
            jo.read("overmap", pieces.back().overmap_id, true);
        } else if (jo.has_member("chunk")) {
            jo.read("chunk", pieces);
        } else {
            jo.throw_error(R"(placement rule must specify at least one of "overmap" or "chunk")");
        }
        jo.read("connections", connections);
        jo.read("join", required_join);
        jo.read("scale", scale);
        jo.read("z", z);
        jo.read("rotate", rotate);
        jo.read("om_pos", om_pos);
        jo.read("max", max);
        jo.read("weight", weight);
    }
};

struct mutable_overmap_placement_rule_remainder {
    const mutable_overmap_placement_rule* parent;
    int max = INT_MAX;
    int weight = INT_MAX;

    auto description() const -> std::string { return parent->description(); }

    auto get_weight() const -> int { return std::min(max, weight); }

    auto is_exhausted() const -> bool { return get_weight() == 0; }

    void decrement() { --max; }

    // Inspect pieces lazily. Most candidate rotations fail on their first tile.
    auto pieces(tripoint_om_omt origin, om_direction::type rot) const {
        return parent->pieces | std::views::transform([origin, rot](const auto& piece) {
                   return mutable_overmap_piece_candidate{
                       piece.overmap, origin + rotate(piece.pos, rot), add(rot, piece.rot)};
               });
    }
};

auto mutable_overmap_placement_rule::realise(int scale) const
    -> mutable_overmap_placement_rule_remainder {
    return mutable_overmap_placement_rule_remainder{this, max.sample(scale), weight};
}

// When building a mutable overmap special we maintain a collection of
// unresolved joins.  We need to be able to index that collection in
// various ways, so it gets its own struct to maintain the relevant invariants.
class joins_tracker {
public:
    struct join {
        om_pos_dir where;
        join_type type;
        const mutable_overmap_join* join;
    };
    using iterator = std::list<join>::iterator;
    using const_iterator = std::list<join>::const_iterator;

    auto any_unresolved() const -> bool { return !unresolved.empty(); }

    auto mandatory_amount_at(const tripoint_om_omt& pos) const -> int {
        int ret = 0;
        for (iterator it : unresolved.all_at(pos)) {
            if (it->type == join_type::mandatory) { ret++; }
        }
        return ret;
    }

    auto all_unresolved_at(const tripoint_om_omt& pos) const -> std::vector<const join*> {
        std::vector<const join*> result;
        for (iterator it : unresolved.all_at(pos)) { result.push_back(&*it); }
        return result;
    }

    auto is_finished() const -> bool {
        for (const auto& join : postponed) {
            if (join.type == join_type::mandatory) { return false; }
        }
        return true;
    }

    auto any_postponed_at(const tripoint_om_omt& p) const -> bool { return postponed.any_at(p); }

    void consistency_check() const {
        if (test_mode) {
            // Enable this to check the class invariants, at the cost of more runtime
            // verify that there are no positions in common between the
            // resolved and postponed lists
            for (const join& j : postponed) {
                auto j_pos = j.where.p;
                if (unresolved.any_at(j_pos)) {
                    std::vector<iterator> unr = unresolved.all_at(j_pos);
                    if (unr.empty()) {
                        debugmsg("inconsistency between all_at and any_at");
                    } else {
                        const join& unr_j = *unr.front();
                        debugmsg("postponed and unresolved should be disjoint but are not at "
                                 "%s where unresolved has %s: %s",
                                 j_pos.to_string(), unr_j.where.p.to_string(), unr_j.join->id);
                    }
                    abort();
                }
            }
        }
    }

    enum class join_status {
        disallowed,            // Conflicts with existing join, and at least one was mandatory
        matched_available,     // Matches an existing non-mandatory join
        matched_non_available, // Matches an existing mandatory join
        mismatched_available,  // Points at an incompatible join, but both are non-mandatory
        free,                  // Doesn't point at another join at all
    };

    auto allows(const om_pos_dir& this_side, const mutable_overmap_terrain_join& this_ter_join)
        const -> join_status {
        om_pos_dir other_side = this_side.opposite();

        auto is_allowed_opposite = [&](const std::string& candidate) {
            const mutable_overmap_join& this_join = *this_ter_join.join;

            if (this_join.opposite_id == candidate) { return true; }

            for (const mutable_overmap_join* alt_join : this_ter_join.alternative_joins) {
                if (alt_join->opposite_id == candidate) { return true; }
            }

            return false;
        };

        if (const join* existing = resolved.find(other_side)) {
            join_type other_type = existing->type;
            if (is_allowed_opposite(existing->join->id)) {
                if (other_type == join_type::mandatory) {
                    return join_status::matched_non_available;
                } else if (other_type == join_type::reject
                           || this_ter_join.type == join_type::reject) {
                    return join_status::disallowed;
                } else {
                    return join_status::matched_available;
                }
            } else {
                if (other_type == join_type::mandatory
                    || this_ter_join.type == join_type::mandatory) {
                    return join_status::disallowed;
                } else {
                    return join_status::mismatched_available;
                }
            }
        } else {
            return join_status::free;
        }
    }

    void add_joins_for(
        const mutable_overmap_terrain& ter, const tripoint_om_omt& pos, om_direction::type rot,
        const std::vector<om_pos_dir>& suppressed_joins) {
        consistency_check();

        std::unordered_set<om_pos_dir> avoid(suppressed_joins.begin(), suppressed_joins.end());

        for (const std::pair<const cube_direction, mutable_overmap_terrain_join>& p : ter.joins) {
            cube_direction dir = p.first + rot;
            const mutable_overmap_terrain_join& this_side_join = p.second;

            om_pos_dir this_side{pos, dir};
            om_pos_dir other_side = this_side.opposite();

            if (const join* other_side_join = resolved.find(other_side)) {
                erase_unresolved(this_side);
                if (!avoid.contains(this_side)) {
                    used.emplace_back(other_side, other_side_join->join->id);
                    // Because of the existence of alternative joins, we don't
                    // simply add this_side_join here, we add the opposite of
                    // the opposite that was actually present (this saves us
                    // from heaving to search through the alternates to find
                    // which one actually matched).
                    used.emplace_back(this_side, other_side_join->join->opposite_id);
                }
            } else {
                // If there were postponed joins pointing into this point,
                // so we need to un-postpone them because it might now be
                // possible to satisfy them.
                restore_postponed_at(other_side.p);
                if (this_side_join.type == join_type::mandatory
                    || this_side_join.type == join_type::optional) {
                    const mutable_overmap_join* opposite_join = this_side_join.join->opposite;
                    add_unresolved(other_side, this_side_join.type, opposite_join);
                }
            }
            resolved.add(this_side, this_side_join.type, this_side_join.join);
        }
        consistency_check();
    }

    auto pick_top_priority() const -> tripoint_om_omt {
        assert(any_unresolved());
        auto priority_it = std::find_if(
            unresolved_priority_index.begin(), unresolved_priority_index.end(),
            [](const cata::flat_set<iterator, compare_iterators>& its) { return !its.empty(); });
        assert(priority_it != unresolved_priority_index.end());
        auto it = random_entry(*priority_it);
        const tripoint_om_omt& pos = it->where.p;
        assert(!postponed.any_at(pos));
        return pos;
    }
    void postpone(const tripoint_om_omt& pos) {
        consistency_check();
        for (iterator it : unresolved.all_at(pos)) {
            postponed.add(*it);
            [[maybe_unused]] const bool erased = erase_unresolved(it->where);
            assert(erased);
        }
        consistency_check();
    }
    void restore_postponed_at(const tripoint_om_omt& pos) {
        for (iterator it : postponed.all_at(pos)) {
            add_unresolved(it->where, it->type, it->join);
            postponed.erase(it);
        }
        consistency_check();
    }
    void restore_postponed() {
        consistency_check();
        for (const join& j : postponed) { add_unresolved(j.where, j.type, j.join); }
        postponed.clear();
    }

    auto all_used() const -> const std::vector<std::pair<om_pos_dir, std::string>>& { return used; }

private:
    struct indexed_joins {
        std::list<join> joins;
        std::unordered_map<om_pos_dir, iterator> position_index;

        auto begin() -> iterator { return joins.begin(); }

        auto end() -> iterator { return joins.end(); }

        auto begin() const -> const_iterator { return joins.begin(); }

        auto end() const -> const_iterator { return joins.end(); }

        auto empty() const -> bool { return joins.empty(); }

        auto count(const om_pos_dir& p) const -> bool { return position_index.contains(p); }

        auto find(const om_pos_dir& p) const -> const join* {
            auto it = position_index.find(p);
            if (it == position_index.end()) { return nullptr; }
            return &*it->second;
        }

        auto any_at(const tripoint_om_omt& pos) const -> bool {
            if (empty()) { return false; }
            for (cube_direction dir : all_enum_values<cube_direction>()) {
                if (count(om_pos_dir{pos, dir})) { return true; }
            }
            return false;
        }

        auto all_at(const tripoint_om_omt& pos) const -> std::vector<iterator> {
            std::vector<iterator> result;
            for (cube_direction dir : all_enum_values<cube_direction>()) {
                om_pos_dir key{pos, dir};
                auto pos_it = position_index.find(key);
                if (pos_it != position_index.end()) { result.push_back(pos_it->second); }
            }
            return result;
        }

        auto add(const om_pos_dir& p, const join_type& t, const mutable_overmap_join* j)
            -> iterator {
            return add({p, t, j});
        }

        auto add(const join& j) -> iterator {
            joins.push_front(j);
            auto it = joins.begin();
            [[maybe_unused]] const bool inserted = position_index.emplace(j.where, it).second;
            assert(inserted);
            return it;
        }

        void erase(const iterator it) {
            [[maybe_unused]] const size_t erased = position_index.erase(it->where);
            assert(erased);
            joins.erase(it);
        }

        void clear() {
            joins.clear();
            position_index.clear();
        }
    };

    void add_unresolved(const om_pos_dir& p, const join_type& t, const mutable_overmap_join* j) {
        iterator it = unresolved.add(p, t, j);
        unsigned priority = it->join->priority;
        if (unresolved_priority_index.size() <= priority) {
            unresolved_priority_index.resize(priority + 1);
        }
        [[maybe_unused]] const bool inserted =
            unresolved_priority_index[priority].insert(it).second;
        assert(inserted);
    }

    auto erase_unresolved(const om_pos_dir& p) -> bool {
        auto pos_it = unresolved.position_index.find(p);
        if (pos_it == unresolved.position_index.end()) { return false; }
        iterator it = pos_it->second;
        unsigned priority = it->join->priority;
        assert(priority < unresolved_priority_index.size());
        [[maybe_unused]] const size_t erased = unresolved_priority_index[priority].erase(it);
        assert(erased);
        unresolved.erase(it);
        return true;
    }

    struct compare_iterators {
        auto operator()(iterator l, iterator r) -> bool { return l->where < r->where; }
    };

    indexed_joins unresolved;
    std::vector<cata::flat_set<iterator, compare_iterators>> unresolved_priority_index;

    indexed_joins resolved;
    indexed_joins postponed;

    std::vector<std::pair<om_pos_dir, std::string>> used;
};

struct mutable_overmap_phase_remainder {
    std::vector<mutable_overmap_placement_rule_remainder> rules;

    struct satisfy_result {
        tripoint_om_omt origin;
        om_direction::type dir;
        mutable_overmap_placement_rule_remainder* rule;
        std::vector<om_pos_dir> suppressed_joins;
        // For debugging purposes it's really handy to have a record of exactly
        // what happened during placement of a mutable special when it fails,
        // so to aid that we provide a human-readable description here which is
        // only used in the event of a placement error.
        std::string description;
    };

    auto all_rules_exhausted() const -> bool {
        return std::all_of(
            rules.begin(), rules.end(), [](const mutable_overmap_placement_rule_remainder& rule) {
                return rule.is_exhausted();
            });
    }

    struct can_place_result {
        int num_context_mandatory_joins_matched;
        int num_my_non_available_matched;
        std::vector<om_pos_dir> supressed_joins;

        auto as_pair() const -> std::pair<int, int> {
            return {num_context_mandatory_joins_matched, num_my_non_available_matched};
        }

        friend auto operator==(const can_place_result& l, const can_place_result& r) -> bool {
            return l.as_pair() == r.as_pair();
        }

        friend auto operator<(const can_place_result& l, const can_place_result& r) -> bool {
            return l.as_pair() < r.as_pair();
        }
    };

    auto can_place(
        const overmap& om, const mutable_overmap_placement_rule_remainder& rule,
        const tripoint_om_omt& origin, om_direction::type dir, const joins_tracker& unresolved,
        tripoint_om_omt target, int mandatory_at_target) const -> std::optional<can_place_result> {
        const auto pieces = rule.pieces(origin, dir);
        int context_mandatory_joins_shortfall = 0;

        bool have_required_join = rule.parent->required_join.empty();
        for (const mutable_overmap_piece_candidate& piece : pieces) {
            if (!overmap::inbounds(piece.pos) || om.is_unique_site_reserved(piece.pos)
                || om.overmap_special_at(piece.pos)) {
                return std::nullopt;
            }
            if (!is_amongst_locations(om.ter(piece.pos), piece.overmap->locations)) {
                return std::nullopt;
            }
            if (unresolved.any_postponed_at(piece.pos)) { return std::nullopt; }
            if (!have_required_join) {
                for (const auto& join : piece.overmap->joins) {
                    if (join.second.join_id == rule.parent->required_join) {
                        have_required_join = true;
                        break;
                    }
                }
            }
            context_mandatory_joins_shortfall -=
                piece.pos == target
                    ? mandatory_at_target
                    : unresolved.mandatory_amount_at(piece.pos);
        }
        if (!have_required_join) { return std::nullopt; }

        int num_my_non_available_matched = 0;

        std::vector<om_pos_dir> suppressed_joins;

        for (const auto& [relative, terrain_join] : rule.parent->outward_joins) {
            const om_pos_dir pos_d{origin + rotate(relative.p, dir), relative.dir + dir};
            const mutable_overmap_terrain_join& ter_join = *terrain_join;
            const mutable_overmap_join& join = *ter_join.join;
            switch (unresolved.allows(pos_d, ter_join)) {
                case joins_tracker::join_status::disallowed:
                    return std::nullopt;
                case joins_tracker::join_status::matched_non_available:
                    ++context_mandatory_joins_shortfall;
                // fallthrough
                case joins_tracker::join_status::matched_available:
                    if (ter_join.type == join_type::mandatory) { ++num_my_non_available_matched; }
                    continue;
                case joins_tracker::join_status::mismatched_available:
                    suppressed_joins.push_back(pos_d);
                // fallthrough
                case joins_tracker::join_status::free:
                    if (join.id == rule.parent->required_join) { return std::nullopt; }
                    break;
            }
            if (ter_join.type != join_type::mandatory) { continue; }
            // Verify that the remaining joins lead to
            // suitable locations
            tripoint_om_omt neighbour = pos_d.p + displace(pos_d.dir);
            if (!overmap::inbounds(neighbour)) { return std::nullopt; }
            const oter_id& neighbour_terrain = om.ter(neighbour);
            if (!is_amongst_locations(neighbour_terrain, join.into_locations)) {
                return std::nullopt;
            }
        }
        return can_place_result{
            context_mandatory_joins_shortfall, num_my_non_available_matched, suppressed_joins};
    }

    auto satisfy(
        const overmap& om, const tripoint_om_omt& pos, const joins_tracker& unresolved,
        const bool rotatable, const int z_min, const int z_max) -> satisfy_result {
        weighted_int_list<satisfy_result> options;
        // Every rotation is anchored at the same unresolved tile.
        const int mandatory = unresolved.mandatory_amount_at(pos);

        for (mutable_overmap_placement_rule_remainder& rule : rules) {
            std::vector<satisfy_result> pos_dir_options;
            can_place_result best_result{0, 0, {}};

            if (!rule.parent->z.check(pos, z_min, z_max)) { continue; }

            for (om_direction::type dir : om_direction::all) {
                for (const auto& piece : rule.parent->pieces) {
                    const auto origin = pos - rotate(piece.pos, dir);

                    if (std::optional<can_place_result> result =
                            can_place(om, rule, origin, dir, unresolved, pos, mandatory)) {
                        if (best_result < *result) {
                            pos_dir_options.clear();
                            best_result = *result;
                        }
                        if (*result == best_result) {
                            pos_dir_options.push_back(satisfy_result{
                                origin, dir, &rule, result.value().supressed_joins, {}});
                        }
                    }
                }

                if (rule.parent->rotate ? !(*rule.parent->rotate) : !rotatable) { break; }
            }

            if (auto chosen_result = random_entry_opt(pos_dir_options)) {
                options.add(*chosen_result, rule.get_weight());
            }
        }
        // A rejected preview is ordinary search control flow. Its diagnostics
        // are never displayed, even if no rule fits.
        auto* picked = options.pick();
        if (active_special_trial && active_special_trial->reject_incomplete) {
            if (!picked) { return {{}, om_direction::type::invalid, nullptr, {}, {}}; }
            picked->rule->decrement();
            return std::move(*picked);
        }
        std::string joins_s = enumerate_as_string(
            unresolved.all_unresolved_at(pos), [](const joins_tracker::join* j) {
                return string_format("%s: %s", io::enum_to_string(j->where.dir), j->join->id);
            });

        if (picked) {
            om_direction::type dir = picked->dir;
            const mutable_overmap_placement_rule_remainder& rule = *picked->rule;
            picked->description = string_format(
                "At %s chose '%s' rot %d with neighbours N:%s E:%s S:%s W:%s and constraints "
                "%s",
                pos.to_string(), rule.description(), static_cast<int>(dir),
                om.ter(pos + point_north).id().str(), om.ter(pos + point_east).id().str(),
                om.ter(pos + point_south).id().str(), om.ter(pos + point_west).id().str(), joins_s);
            picked->rule->decrement();
            return *picked;
        } else {
            std::string rules_s = enumerate_as_string(
                rules, [](const mutable_overmap_placement_rule_remainder& rule) {
                    if (rule.is_exhausted()) {
                        return string_format("(%s)", rule.description());
                    } else {
                        return rule.description();
                    }
                });
            std::string message = string_format(
                "At %s FAILED to match on terrain %s with neighbours N:%s E:%s S:%s W:%s and "
                "constraints %s from amongst rules %s",
                pos.to_string(), om.ter(pos).id().str(), om.ter(pos + point_north).id().str(),
                om.ter(pos + point_east).id().str(), om.ter(pos + point_south).id().str(),
                om.ter(pos + point_west).id().str(), joins_s, rules_s);
            return {{}, om_direction::type::invalid, nullptr, {}, std::move(message)};
        }
    }
};

struct mutable_overmap_phase {
    std::vector<mutable_overmap_placement_rule> rules;

    auto realise(overmap& om, std::unordered_map<std::string, int> scales) const
        -> mutable_overmap_phase_remainder {
        std::vector<mutable_overmap_placement_rule_remainder> realised_rules;
        for (const mutable_overmap_placement_rule& rule : rules) {
            if (rule.om_pos && *rule.om_pos != om.pos()) { continue; }
            int scale = !rule.scale.empty() ? scales[rule.scale] : 1;
            realised_rules.push_back(rule.realise(scale));
        }
        return {realised_rules};
    }

    void deserialize(JsonIn& jin) { jin.read(rules, true); }
};

template <typename Tripoint> pos_dir<Tripoint> pos_dir<Tripoint>::opposite() const {
    switch (dir) {
        case cube_direction::north:
            return {p + tripoint_north, cube_direction::south};
        case cube_direction::east:
            return {p + tripoint_east, cube_direction::west};
        case cube_direction::south:
            return {p + tripoint_south, cube_direction::north};
        case cube_direction::west:
            return {p + tripoint_west, cube_direction::east};
        case cube_direction::above:
            return {p + tripoint_above, cube_direction::below};
        case cube_direction::below:
            return {p + tripoint_below, cube_direction::above};
        case cube_direction::last:
            break;
    }
    debugmsg("Invalid cube_direction");
    abort();
}

template <typename Tripoint> void pos_dir<Tripoint>::serialize(JsonOut& jsout) const {
    jsout.start_array();
    jsout.write(p);
    jsout.write(dir);
    jsout.end_array();
}

template <typename Tripoint> void pos_dir<Tripoint>::deserialize(JsonIn& jsin) {
    JsonArray ja = jsin.get_array();
    if (ja.size() != 2) { ja.throw_error("Expected array of size 2"); }
    ja.read(0, p);
    ja.read(1, dir);
}

template <typename Tripoint> bool pos_dir<Tripoint>::operator==(const pos_dir<Tripoint>& r) const {
    return p == r.p && dir == r.dir;
}

template <typename Tripoint> bool pos_dir<Tripoint>::operator<(const pos_dir<Tripoint>& r) const {
    return std::tie(p, dir) < std::tie(r.p, r.dir);
}

template struct pos_dir<tripoint_om_omt>;
template struct pos_dir<tripoint_rel_omt>;

struct mutable_overmap_special_data: overmap_special_data {
    std::vector<overmap_special_locations> check_for_locations;
    std::vector<mutable_overmap_join> joins_vec;
    std::unordered_map<std::string, int_distribution> shared_dist;
    std::unordered_map<std::string, mutable_overmap_join*> joins;
    std::unordered_map<std::string, mutable_overmap_terrain> overmaps;
    std::string root;
    std::vector<mutable_overmap_phase> phases;

    void finalize(
        const std::string& context,
        const cata::flat_set<overmap_location_id>& default_locations) override {
        if (check_for_locations.empty()) {
            check_for_locations.push_back(root_as_overmap_special_terrain());
        }
        joins.clear();
        for (size_t i = 0; i != joins_vec.size(); ++i) {
            mutable_overmap_join& join = joins_vec[i];
            if (join.into_locations.empty()) { join.into_locations = default_locations; }
            join.priority = i;
            joins.emplace(join.id, &join);
        }
        for (mutable_overmap_join& join : joins_vec) {
            if (join.opposite_id.empty()) {
                join.opposite_id = join.id;
                join.opposite = &join;
                continue;
            }
            auto opposite_it = joins.find(join.opposite_id);
            if (opposite_it == joins.end()) {
                // Error reported later in check()
                continue;
            }
            join.opposite = opposite_it->second;
        }
        for (std::pair<const std::string, mutable_overmap_terrain>& p : overmaps) {
            mutable_overmap_terrain& ter = p.second;
            ter.finalize(string_format("overmap %s in %s", p.first, context), joins,
                         default_locations);
        }
        for (mutable_overmap_phase& phase : phases) {
            for (mutable_overmap_placement_rule& rule : phase.rules) {
                rule.finalize(context, overmaps);
            }
        }
    }

    void check(const std::string& context) const override {
        if (joins_vec.size() != joins.size()) { debugmsg("duplicate join id in %s", context); }
        for (const mutable_overmap_join& join : joins_vec) {
            if (join.opposite) {
                if (join.opposite->opposite_id != join.id) {
                    debugmsg(
                        "in %1$s: join id %2$s specifies its opposite to be %3$s, but "
                        "the opposite of %3$s is %4$s, when it should match the "
                        "original id %2$s",
                        context, join.id, join.opposite_id, join.opposite->opposite_id);
                }
            } else {
                debugmsg("in %s: join id '%s' specified as opposite of '%s' not valid", context,
                         join.opposite_id, join.id);
            }
        }
        for (const std::pair<const std::string, mutable_overmap_terrain>& p : overmaps) {
            const mutable_overmap_terrain& ter = p.second;
            ter.check(string_format("overmap %s in %s", p.first, context));
        }
        if (!overmaps.contains(root)) {
            debugmsg("root %s is not amongst the defined overmaps for %s", root, context);
        }
        for (const mutable_overmap_phase& phase : phases) {
            for (const mutable_overmap_placement_rule& rule : phase.rules) {
                rule.check(context, joins, shared_dist);
            }
        }
    }

    auto get_terrain_at(const tripoint_rel_omt& p) const -> const oter_str_id& override {
        auto it = overmaps.find(root);
        if (p != tripoint_rel_omt::zero() || it == overmaps.end()) {
            return oter_str_id::NULL_ID();
        }
        return it->second.terrain;
    }

    auto root_as_overmap_special_terrain() const -> overmap_special_terrain {
        auto it = overmaps.find(root);
        if (it == overmaps.end()) {
            debugmsg("root '%s' is not an overmap in this special", root);
            return {};
        }
        const mutable_overmap_terrain& root_om = it->second;
        return {tripoint_rel_omt::zero(), root_om.terrain, root_om.locations};
    }

    auto all_terrains() const -> std::vector<oter_str_id> override {
        std::vector<oter_str_id> result;
        for (const auto& [name, piece] : overmaps) {
            result.push_back(piece.terrain);
            for (const auto& variant : piece.variants) { result.push_back(variant.obj); }
        }
        return result;
    }

    auto preview_terrains() const -> std::vector<overmap_special_terrain> override {
        return std::vector<overmap_special_terrain>{root_as_overmap_special_terrain()};
    }

    auto required_locations() const -> std::vector<overmap_special_locations> override {
        return check_for_locations;
    }

    // Returns a list of the points placed and a list of the joins used
    auto place(
        overmap& om, const tripoint_om_omt& origin, om_direction::type dir,
        const overmap_special& special) const -> special_placement_result override {
        std::vector<tripoint_om_omt> result;
        std::vector<placed_connection> connections_placed;

        const bool rotatable = special.is_rotatable();

        auto it = overmaps.find(root);
        if (it == overmaps.end()) {
            debugmsg("Invalid root %s", root);
            return {result, {}, {}, false};
        }

        joins_tracker unresolved;

        // This is for debugging only, it tracks a human-readable description
        // of what happened to be put in the debugmsg in the event of failure.
        const bool diagnose = !active_special_trial || !active_special_trial->reject_incomplete;
        std::vector<std::string> descriptions;

        std::unordered_map<std::string, int> scales;
        for (const auto& dist : shared_dist) { scales[dist.first] = dist.second.sample(); }

        int z_min = INT_MAX;
        int z_max = INT_MIN;

        // Helper function to add a particular mutable_overmap_terrain at a
        // particular place.
        auto add_ter =
            [&](const mutable_overmap_terrain& ter, const tripoint_om_omt& pos,
                om_direction::type rot, const std::vector<om_pos_dir>& suppressed_joins) {
                const oter_id tid = pick_special_terrain(om, pos, ter.terrain, ter.variants, rot);
                om.ter_set(pos, tid);
                unresolved.add_joins_for(ter, pos, rot, suppressed_joins);
                result.push_back(pos);
                z_min = std::min(z_min, pos.z());
                z_max = std::max(z_max, pos.z());

                // Accumulate connections to be dealt with later
                for (const std::pair<const cube_direction, mutable_special_connection>& p :
                     ter.connections) {
                    cube_direction base_dir = p.first;
                    const mutable_special_connection& conn = p.second;
                    cube_direction dir = base_dir + rot;
                    tripoint_om_omt conn_pos = pos + displace(dir);
                    if (overmap::inbounds(conn_pos)) {
                        connections_placed.push_back({conn.connection, {conn_pos, dir}});
                    }
                }
            };

        const mutable_overmap_terrain& root_omt = it->second;
        add_ter(root_omt, origin, dir, {});

        auto current_phase = phases.begin();
        mutable_overmap_phase_remainder phase_remaining = current_phase->realise(om, scales);

        while (unresolved.any_unresolved()) {
            tripoint_om_omt next_pos = unresolved.pick_top_priority();
            mutable_overmap_phase_remainder::satisfy_result satisfy_result =
                phase_remaining.satisfy(om, next_pos, unresolved, rotatable, z_min, z_max);
            if (diagnose) { descriptions.push_back(std::move(satisfy_result.description)); }
            const mutable_overmap_placement_rule_remainder* rule = satisfy_result.rule;
            if (rule) {
                const tripoint_om_omt& origin = satisfy_result.origin;
                om_direction::type rot = satisfy_result.dir;
                const auto pieces = rule->pieces(origin, rot);
                for (const mutable_overmap_piece_candidate& piece : pieces) {
                    // Once the chosen layout touches a reserved tile the entire
                    // preview is invalid. Never substitute another random piece.
                    if (active_special_trial && active_special_trial->target == &om
                        && active_special_trial->available
                        && !(*active_special_trial->available)(piece.pos)) {
                        return {{}, {}, {}, false};
                    }
                    const mutable_overmap_terrain& ter = *piece.overmap;
                    add_ter(ter, piece.pos, piece.rot, satisfy_result.suppressed_joins);
                }
                for (const auto& connection : rule->parent->connections) {
                    const auto connection_pos = origin + om_direction::rotate(connection.p, rot);
                    const auto connection_dir =
                        connection.initial_dir == cube_direction::last
                            ? cube_direction::last
                            : connection.initial_dir + rot;
                    if (overmap::inbounds(connection_pos)) {
                        connections_placed.push_back(
                            {.connection = connection.connection,
                             .where = {.p = connection_pos, .dir = connection_dir}});
                    }
                }
            } else {
                unresolved.postpone(next_pos);
            }
            if (!unresolved.any_unresolved() || phase_remaining.all_rules_exhausted()) {
                ++current_phase;
                if (current_phase == phases.end()) { break; }
                if (diagnose) {
                    descriptions.push_back(
                        string_format("## Entering phase %td", current_phase - phases.begin()));
                }
                phase_remaining = current_phase->realise(om, scales);
                unresolved.restore_postponed();
            }
        }

        const bool complete = unresolved.is_finished();
        if (!complete && diagnose) {
            // This is an error in the JSON; extract some useful info to help
            // the user debug it
            unresolved.restore_postponed();
            tripoint_om_omt p = unresolved.pick_top_priority();

            const oter_id& current_terrain = om.ter(p);
            std::string joins = enumerate_as_string(
                unresolved.all_unresolved_at(p), [](const joins_tracker::join* dir_join) {
                    return string_format(
                        "%s: %s", io::enum_to_string(dir_join->where.dir), dir_join->join->id);
                });

            debugmsg(
                "Spawn of mutable special %s had unresolved joins.  Existing terrain "
                "at %s was %s; joins were %s\nComplete record of placement follows:\n%s",
                special.id.str(), p.to_string(), current_terrain.id().str(), joins,
                join(descriptions, "\n"));

            om.add_note(p, string_format("U:R;DEBUG: unresolved joins %s at %s placing %s", joins,
                                         p.to_string(), special.id.str()));
        }

        return {result, connections_placed, unresolved.all_used(), complete};
    }
};

overmap_special::overmap_special(const overmap_special_id& i, const overmap_special_terrain& ter)
    : id(i),
      subtype_(overmap_special_subtype::fixed),
      data_{make_shared_fast<fixed_overmap_special_data>(ter)} {
    finalize_footprint();
}

auto overmap_special::can_spawn(int city_size) const -> bool {
    if (has_flag("REQUIRED_UNIQUE")) {
        return city_size != 0 || !requires_city() || !unique_fallback_terrain_.is_null();
    }
    if (get_constraints().occurrences.empty()) { return false; }

    return city_size != 0 || get_constraints().city_size.min <= city_size;
}

auto overmap_special::requires_city() const -> bool {
    return constraints_.city_size.min > 0 || constraints_.city_size.max < INT_MAX
        || constraints_.city_distance.max < INT_MAX;
}

auto overmap_special::can_belong_to_city(const tripoint_om_omt& p, const city& cit) const -> bool {
    return constraints_.city_distance.contains(cit.get_distance_from(p) - cit.size);
}

auto overmap_special::longest_side() const -> int {
    // Figure out the longest side of the special for purposes of determining our sector size
    // when attempting placements.
    const auto& req_locations = required_locations();
    if (req_locations.empty()) { return 0; }
    auto min_max_x = std::minmax_element(
        req_locations.begin(), req_locations.end(),
        [](const overmap_special_locations& lhs, const overmap_special_locations& rhs) {
            return lhs.p.x() < rhs.p.x();
        });

    auto min_max_y = std::minmax_element(
        req_locations.begin(), req_locations.end(),
        [](const overmap_special_locations& lhs, const overmap_special_locations& rhs) {
            return lhs.p.y() < rhs.p.y();
        });

    const int width = min_max_x.second->p.x() - min_max_x.first->p.x();
    const int height = min_max_y.second->p.y() - min_max_y.first->p.y();
    return std::max(width, height) + 1;
}

auto overmap_special::get_terrain_at(const tripoint_rel_omt& p) const -> const oter_str_id& {
    return data_->get_terrain_at(p);
}

auto overmap_special::matches_terrain_at(
    const tripoint_rel_omt& p, const oter_id& terrain, om_direction::type rotation) const -> bool {
    const auto* fixed = dynamic_cast<const fixed_overmap_special_data*>(data_.get());
    if (fixed) {
        const auto part = std::ranges::find(fixed->terrains, p, &overmap_special_terrain::p);
        return part != fixed->terrains.end() && part->matches(terrain, rotation);
    }
    const auto* mutable_data = dynamic_cast<const mutable_overmap_special_data*>(data_.get());
    if (mutable_data && p == tripoint_rel_omt::zero()) {
        const auto root = mutable_data->overmaps.find(mutable_data->root);
        if (root != mutable_data->overmaps.end()) {
            return matches_special_terrain(
                terrain, rotation, root->second.terrain, root->second.variants);
        }
    }
    return get_terrain_at(p)->get_rotated(rotation) == terrain;
}

auto overmap_special::site_anchors() const -> const std::vector<overmap_site::anchor>& {
    static const std::vector<overmap_site::anchor> empty;
    const auto* fixed = dynamic_cast<const fixed_overmap_special_data*>(data_.get());
    return fixed ? fixed->anchors : empty;
}

auto overmap_site::special_at_existing(overmapbuffer& buffer, const tripoint_abs_omt& tile)
    -> const overmap_special* {
    const auto where = buffer.get_existing_om_global(tile);
    const auto id = where.om ? where.om->overmap_special_at(where.local) : std::nullopt;
    return id && id->is_valid() ? &id->obj() : nullptr;
}

auto overmap_site::find_fixed(overmapbuffer& buffer, const tripoint_abs_omt& tile)
    -> std::optional<instance> {
    const auto* definition = special_at_existing(buffer, tile);
    if (!definition || definition->get_subtype() != overmap_special_subtype::fixed
        || definition->has_flag("BLOB") || !definition->get_nested_specials().empty()) {
        return std::nullopt;
    }
    const auto& footprint = definition->required_locations();
    const auto placed = buffer.ter_existing(tile);
    std::optional<instance> matched;
    for (const auto& part : footprint) {
        for (int turns = 0; turns < (definition->is_rotatable() ? 4 : 1); ++turns) {
            const auto dir = static_cast<om_direction::type>(turns);
            if (!definition->matches_terrain_at(part.p, placed, dir)) { continue; }
            const auto origin = tile - om_direction::rotate(part.p, dir);
            std::vector<tripoint_abs_omt> tiles;
            for (const auto& other : footprint) {
                const auto pos = origin + om_direction::rotate(other.p, dir);
                if (special_at_existing(buffer, pos) != definition
                    || !definition->matches_terrain_at(other.p, buffer.ter_existing(pos), dir)) {
                    break;
                }
                tiles.push_back(pos);
            }
            if (tiles.size() == footprint.size()) {
                if (matched) { return std::nullopt; }
                matched.emplace(*definition, origin, turns, std::move(tiles));
            }
        }
    }
    return matched;
}

auto overmap_site::instance::find_anchor(std::string_view id) const -> const anchor* {
    const auto& anchors = definition.site_anchors();
    const auto found = std::ranges::find(anchors, id, &anchor::id);
    return found == anchors.end() ? nullptr : &*found;
}

auto overmap_site::instance::tile_at(const anchor& landmark) const -> tripoint_abs_omt {
    return origin + om_direction::rotate(landmark.tile, static_cast<om_direction::type>(turns));
}

auto overmap_site::instance::square_at(const anchor& landmark) const
    -> std::optional<tripoint_abs_ms> {
    return landmark.square.transform([&](const point_omt_ms& local) {
        return project_to<coords::ms>(tile_at(landmark))
             + point_rel_ms(local.raw().rotate(turns, {SEEX * 2, SEEY * 2}));
    });
}

auto overmap_special::all_terrains() const -> std::vector<oter_str_id> {
    std::vector<oter_str_id> result = data_->all_terrains();

    for (const auto& nested : get_nested_specials()) {
        auto inner = nested.second->all_terrains();
        result.insert(result.end(), std::make_move_iterator(inner.begin()),
                      std::make_move_iterator(inner.end()));
    }
    return result;
}

auto overmap_special::preview_terrains() const -> std::vector<overmap_special_terrain> {
    std::vector<overmap_special_terrain> result = data_->preview_terrains();

    for (const auto& nested : get_nested_specials()) {
        for (const auto& ter : nested.second->preview_terrains()) {
            overmap_special_terrain rel_ter = ter;
            rel_ter.p += nested.first.raw();
            if (rel_ter.p.z() == 0) { result.push_back(rel_ter); }
        }
    }
    return result;
}

auto overmap_special::required_locations() const -> const std::vector<overmap_special_locations>& {
    return data_->locations;
}

auto overmap_special::footprint(om_direction::type rotation) const
    -> const rotated_special_footprint& {
    return data_->footprints[static_cast<std::size_t>(rotation)];
}

auto overmap_special::place(overmap& om, const tripoint_om_omt& origin, om_direction::type dir)
    const -> special_placement_result {
    return data_->place(om, origin, dir, *this);
}

auto overmap_special::get_args(const mapgendata& md) const -> mapgen_arguments {
    return mapgen_params_.get_args(md, mapgen_parameter_scope::overmap_special);
}

void overmap_special::load(const JsonObject& jo, const std::string& src) {
    const bool strict = is_strict_enabled(src);
    // city_building is just an alias of overmap_special
    // TODO: This comparison is a hack. Separate them properly.
    const bool is_special = jo.get_string("type", "") == "overmap_special";
    const overmap_special_subtype old_type = was_loaded ? subtype_ : overmap_special_subtype::last;

    optional(jo, was_loaded, "subtype", subtype_, overmap_special_subtype::fixed);
    optional(jo, was_loaded, "locations", default_locations_);
    optional(jo, was_loaded, "connections", connections);

    switch (subtype_) {
        case overmap_special_subtype::fixed: {
            shared_ptr_fast<fixed_overmap_special_data> fixed_data;
            if (was_loaded && old_type == subtype_) {
                auto data = std::dynamic_pointer_cast<const fixed_overmap_special_data>(data_);
                fixed_data = make_shared_fast<fixed_overmap_special_data>(*data);
            } else {
                fixed_data = make_shared_fast<fixed_overmap_special_data>();
            }

            mandatory(jo, was_loaded, "overmaps", fixed_data->terrains);
            if (jo.has_array("site_anchors")) {
                fixed_data->anchors.clear();
                for (const JsonObject& entry : jo.get_array("site_anchors")) {
                    auto id = entry.get_string("id");
                    if (id.empty() || std::ranges::any_of(fixed_data->anchors, [&](const auto& a) {
                            return a.id == id;
                        })) {
                        entry.throw_error("Expected a unique nonempty site anchor ID", "id");
                    }
                    tripoint_rel_omt tile;
                    entry.read("omt", tile, true);
                    std::optional<point_omt_ms> square;
                    if (entry.has_member("square")) {
                        point local;
                        entry.read("square", local, true);
                        if (local.x < 0 || local.y < 0 || local.x >= 2 * SEEX
                            || local.y >= 2 * SEEY) {
                            entry.throw_error(
                                "Expected a square within the anchor's overmap tile", "square");
                        }
                        square.emplace(local);
                    }
                    auto role = entry.get_string("role", "");
                    const auto is_lower = [](char c) { return c >= 'a' && c <= 'z'; };
                    if (entry.has_member("role")
                        && (!square || role.empty() || !is_lower(role.front())
                            || !std::ranges::all_of(role, [&](char c) {
                                   return is_lower(c) || (c >= '0' && c <= '9') || c == '_';
                               }))) {
                        entry.throw_error(
                            "Expected a lowercase role on a map-square anchor", "role");
                    }
                    fixed_data->anchors.push_back({std::move(id), tile, square, std::move(role)});
                }
            }
            for (const auto& anchor : fixed_data->anchors) {
                if (std::ranges::none_of(fixed_data->terrains, [&](const auto& ter) {
                        return ter.p == anchor.tile;
                    })) {
                    jo.throw_error("Site anchor " + anchor.id + " is outside the fixed footprint",
                                   "site_anchors");
                }
            }

            data_ = std::move(fixed_data);
            break;
        }
        case overmap_special_subtype::mutable_: {
            shared_ptr_fast<mutable_overmap_special_data> mutable_data;
            if (was_loaded && old_type == subtype_) {
                auto data = std::dynamic_pointer_cast<const mutable_overmap_special_data>(data_);
                mutable_data = make_shared_fast<mutable_overmap_special_data>(*data);
            } else {
                mutable_data = make_shared_fast<mutable_overmap_special_data>();
            }

            optional(jo, was_loaded, "check_for_locations", mutable_data->check_for_locations);
            for (JsonObject joc : jo.get_array("check_for_locations_area")) {
                cata::flat_set<overmap_location_id> type;
                tripoint_rel_omt from;
                tripoint_rel_omt to;
                mandatory(joc, false, "type", type);
                mandatory(joc, false, "from", from);
                mandatory(joc, false, "to", to);
                if (from.x() > to.x()) { std::swap(from.x(), to.x()); }
                if (from.y() > to.y()) { std::swap(from.y(), to.y()); }
                if (from.z() > to.z()) { std::swap(from.z(), to.z()); }
                for (int x = from.x(); x <= to.x(); x++) {
                    for (int y = from.y(); y <= to.y(); y++) {
                        for (int z = from.z(); z <= to.z(); z++) {
                            overmap_special_locations loc;
                            loc.p = tripoint_rel_omt(x, y, z);
                            loc.locations = type;
                            mutable_data->check_for_locations.push_back(loc);
                        }
                    }
                }
            }
            optional(jo, was_loaded, "shared", mutable_data->shared_dist);
            mandatory(jo, was_loaded, "joins", mutable_data->joins_vec);
            mandatory(jo, was_loaded, "overmaps", mutable_data->overmaps);
            mandatory(jo, was_loaded, "root", mutable_data->root);
            mandatory(jo, was_loaded, "phases", mutable_data->phases);

            data_ = std::move(mutable_data);
            break;
        }
        default:
            jo.throw_error(
                string_format("subtype %s not implemented", io::enum_to_string(subtype_)));
    }

    if (jo.has_array("place_nested")) {
        nested_.clear();
        JsonArray jar = jo.get_array("place_nested");
        while (jar.has_more()) {
            JsonObject joc = jar.next_object();
            std::pair<tripoint_rel_omt, overmap_special_id> nested;
            mandatory(joc, false, "point", nested.first);
            mandatory(joc, false, "special", nested.second);
            nested_.insert(nested);
        }
    }

    if (is_special) {
        mandatory(jo, was_loaded, "occurrences", constraints_.occurrences);

        assign(jo, "city_sizes", constraints_.city_size, strict);
        assign(jo, "city_distance", constraints_.city_distance, strict);
    }

    assign(jo, "spawns", monster_spawns_, strict);

    assign(jo, "rotate", rotatable_, strict);
    assign(jo, "flags", flags_, strict);
    if (has_flag("SPANS_OVERMAPS")) {
        const auto* fixed = dynamic_cast<const fixed_overmap_special_data*>(data_.get());
        if (fixed && std::ranges::any_of(fixed->terrains, [](const auto& part) {
                return !part.variants.empty();
            })) {
            jo.throw_error("Fixed terrain variants cannot span overmaps", "overmaps");
        }
    }
    if ((subtype_ != overmap_special_subtype::fixed && jo.has_member("site_anchors"))
        || (!site_anchors().empty() && (has_flag("BLOB") || !nested_.empty()))) {
        jo.throw_error(
            "Site anchors require a fixed special without BLOB or nested specials", "site_anchors");
    }
    assign(jo, "unique_search_radius", unique_search_radius_, strict, 0, 16);
    optional(jo, was_loaded, "unique_fallback_terrain", unique_fallback_terrain_);

    if (jo.has_object("absolute_spawn_loc")) {
        const auto& obj = jo.get_object("absolute_spawn_loc");
        optional(obj, was_loaded, "do_absolute_spawn_loc", use_absolute_spawn_loc_, true);
        if (obj.has_member("x")) {
            absolute_spawn_loc_ = point_abs_om(obj.get_int("x"), obj.get_int("y"));
        }
    }

    if (has_flag("ENDGAME")) {
        use_absolute_spawn_loc_ = true;
        absolute_spawn_loc_ = point_abs_om(0, 0);
    }

    if (jo.has_array("dimensions")) {
        dimensions_.clear();
        for (const std::string& dim : jo.get_array("dimensions")) { dimensions_.push_back(dim); }
    }

    // Another hack
    if (!is_special) { flags_.insert("ELECTRIC_GRID"); }
}

auto overmap_special::can_spawn_in_dimension(
    const dimension_id& dim_id, bool dim_inherits_base) const -> bool {
    if (dimensions_.empty()) {
        // No filter: allowed in primary ("") and in dims with inherit_base_mapgen.
        return dim_id.is_empty() || dim_inherits_base;
    }
    return std::ranges::find(dimensions_, dim_id.str()) != dimensions_.end();
}

void overmap_special::finalize() {
    const_cast<overmap_special_data&>(*data_)
        .finalize("overmap special " + id.str(), default_locations_);

    for (auto& elem : connections) { elem.finalize(); }
}

void overmap_special::finalize_footprint() {
    auto& data = const_cast<overmap_special_data&>(*data_);
    data.locations.clear();
    auto ancestors = std::vector<overmap_special_id>{id};
    const auto gather =
        [&](auto&& gather, const overmap_special& special, tripoint offset) -> void {
        for (auto& location : special.data_->required_locations()) {
            location.p += offset;
            data.locations.push_back(std::move(location));
        }
        for (const auto& [tile, child] : special.nested_) {
            // Consistency checking reports invalid and recursive definitions.
            if (!child.is_valid() || std::ranges::contains(ancestors, child)) { continue; }
            ancestors.push_back(child);
            gather(gather, *child, offset + tile.raw());
            ancestors.pop_back();
        }
    };
    gather(gather, *this, tripoint{});
    for (const auto rotation : om_direction::all) {
        auto& shape = data.footprints[static_cast<std::size_t>(rotation)];
        shape.offsets.clear();
        shape.offsets.reserve(data.locations.size());
        for (const auto& location : data.locations) {
            shape.offsets.push_back(om_direction::rotate(location.p, rotation));
        }
        if (shape.offsets.empty()) { continue; }
        shape.min = shape.max = shape.offsets.front();
        for (const auto& p : shape.offsets) {
            shape.min = tripoint_rel_omt{
                std::min(shape.min.x(), p.x()), std::min(shape.min.y(), p.y()),
                std::min(shape.min.z(), p.z())};
            shape.max = tripoint_rel_omt{
                std::max(shape.max.x(), p.x()), std::max(shape.max.y(), p.y()),
                std::max(shape.max.z(), p.z())};
        }
    }
}

void overmap_special::finalize_mapgen_parameters() {
    // Extract all the map_special-scoped params from the constituent terrains
    // and put them here
    std::string context = string_format("overmap_special %s", id.str());
    for (oter_str_id& t : all_terrains()) {
        std::string mapgen_id = t->get_mapgen_id();
        mapgen_params_.check_and_merge(get_map_special_params(mapgen_id), context);
    }
}

void overmap_special::check() const {
    if (has_flag("SPANS_OVERMAPS")
        && (!has_flag("GLOBALLY_UNIQUE") || subtype_ != overmap_special_subtype::fixed
            || has_flag("BLOB") || has_flag("ELECTRIC_GRID") || has_flag("FLUID_GRID")
            || !connections.empty() || !nested_.empty() || monster_spawns_.group
            || !mapgen_params_.params_for_scope(mapgen_parameter_scope::overmap_special).map.empty()
            || std::ranges::any_of(required_locations(), [](const auto& location) {
                   return location.p.x() < -OMAPX || location.p.x() > OMAPX
                       || location.p.y() < -OMAPY || location.p.y() > OMAPY;
               }))) {
        debugmsg("Unsupported definition for spanning overmap special %s", id.str());
    }
    if (!unique_fallback_terrain_.is_null()
        && (!has_flag("GLOBALLY_UNIQUE") || !unique_fallback_terrain_.is_valid())) {
        debugmsg("Invalid unique_fallback_terrain on overmap special %s", id.str());
    }
    if ((has_flag("REQUIRED_UNIQUE") || has_flag("ON_DEMAND_UNIQUE"))
        && (!has_flag("GLOBALLY_UNIQUE")
            || (has_flag("REQUIRED_UNIQUE") && has_flag("ON_DEMAND_UNIQUE")))) {
        debugmsg("Conflicting unique-site placement flags on %s", id.str());
    }
    data_->check(string_format("overmap special %s", id.str()));

    for (const auto& elem : connections) {
        const oter_str_id& ter = get_terrain_at(elem.p);
        if (!ter.is_null()) {
            debugmsg("In overmap special \"%s\", connection at %s overwrites terrain.", id,
                     elem.p.to_string());
        }
        if (!elem.connection.is_valid()) {
            debugmsg("In overmap special \"%s\", connection at %s has invalid id \"%s\".", id,
                     elem.p.to_string(), elem.connection);
        }

        if (elem.from) {
            // The only supported directions are north/east/south/west
            // as those are the four directions that overmap connections
            // can be made in. If the direction we figured out wasn't
            // one of those, warn the user/developer.
            const direction calculated_direction = direction_from(*elem.from, elem.p);
            switch (calculated_direction) {
                case direction::NORTH:
                case direction::EAST:
                case direction::SOUTH:
                case direction::WEST:
                    continue;
                default:
                    debugmsg(
                        "In overmap special \"%s\", connection %s is not directly north, east, south or west of the defined \"from\" %s.",
                        id, elem.p.to_string(), elem.from->to_string());
                    break;
            }
        }
    }

    // Make sure nested specials doesn't loop back to parents
    std::function<std::optional<
        overmap_special_id>(const overmap_special_id, std::unordered_set<overmap_special_id>)>
        check_recursion =
            [&check_recursion](
                const overmap_special_id special, std::unordered_set<overmap_special_id> parents)
        -> std::optional<overmap_special_id> {
        for (const auto& nested : special->get_nested_specials()) {
            if (parents.contains(nested.second)) {
                return nested.second;
            } else {
                std::unordered_set<overmap_special_id> copy = parents;
                copy.insert(nested.second);
                std::optional<overmap_special_id> recures = check_recursion(nested.second, copy);
                if (recures) { return *recures; }
            }
        }
        return std::nullopt;
    };
    std::unordered_set<overmap_special_id> parents{id};
    std::optional<overmap_special_id> recurse = check_recursion(id, parents);
    if (recurse) {
        debugmsg("In overmap special \"%s\", nested special \"%s\" places itself recursively.", id,
                 *recurse);
    }
}

// *** BEGIN overmap FUNCTIONS ***
overmap::overmap(const point_abs_om& p, const dimension_id& dim_id): loc(p), dimension_id_(dim_id) {
    init_layers();
}

overmap::overmap(overmap&&) noexcept = default;
overmap::~overmap() = default;

auto overmap::populate(
    const dimension_id& dim_id, const overmap_generation::inputs& inputs,
    overmap_special_batch& enabled_specials) -> void {
    try {
        open(dim_id, inputs, enabled_specials);
    } catch (const std::exception& err) {
        load_failed = true;
        debugmsg("overmap %s failed to load: %s", loc.to_string(), err.what());
    }
}

auto overmap::populate(const dimension_id& dim_id, const overmap_generation::inputs& inputs)
    -> void {
    auto enabled_specials = default_specials(inputs.city_size);
    const auto cache = overmap_unique_sites::scoped_batch(&overmap_unique_sites::world_cache);
    populate(dim_id, inputs, enabled_specials);
}

auto overmap::default_specials(int city_size) const -> overmap_special_batch {
    auto enabled_specials = overmap_specials::get_default_batch(loc, city_size);
    const overmap_feature_flag_settings& overmap_feature_flag =
        get_mapgen_settings().overmap_feature_flag;

    const bool should_blacklist = !overmap_feature_flag.blacklist.empty();
    const bool should_whitelist = !overmap_feature_flag.whitelist.empty();

    // Remove any items that have a flag that is present in the blacklist.
    if (should_blacklist) {
        for (auto it = enabled_specials.begin(); it != enabled_specials.end();) {
            if (cata::sets_intersect(
                    overmap_feature_flag.blacklist, it->special_details->get_flags())) {
                it = enabled_specials.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Remove any items which do not have any of the flags from the whitelist.
    if (should_whitelist) {
        for (auto it = enabled_specials.begin(); it != enabled_specials.end();) {
            if (cata::sets_intersect(
                    overmap_feature_flag.whitelist, it->special_details->get_flags())) {
                ++it;
            } else {
                it = enabled_specials.erase(it);
            }
        }
    }

    return enabled_specials;
}

auto overmap::planned_unique_area(
    const dimension_id& dimension, const overmap_generation::inputs& inputs,
    const overmap_special_id& id) -> std::optional<point_abs_om> {
    if (!inputs.allows_generation) { return std::nullopt; }
    // The terrain layers alone exceed the browser's 2 MiB stack.
    const auto scratch = std::make_unique<overmap>(point_abs_om{}, dimension);
    auto enabled = scratch->default_specials(inputs.city_size);
    if (std::ranges::none_of(enabled, [&](const auto& entry) {
            return entry.special_details->id == id;
        })) {
        return std::nullopt;
    }
    auto query = unique_site_query{id, std::nullopt};
    const auto cache = overmap_unique_sites::scoped_batch(&overmap_unique_sites::world_cache);
    scratch->generate(enabled, inputs, generation_stage::unique_sites, &query);
    return query.area;
}

auto overmap::get_default_terrain(int z) const -> oter_id {
    if (z == 0) {
        return get_mapgen_settings().default_oter.id();
    } else {
        // // TODO: Get rid of the hard-coded ids.
        static const oter_str_id open_air("open_air");
        static const oter_str_id empty_rock("empty_rock");

        return z > 0 ? open_air.id() : empty_rock.id();
    }
}

void overmap::init_layers() {
    for (int k = 0; k < OVERMAP_LAYERS; ++k) {
        const oter_id tid = get_default_terrain(k - OVERMAP_DEPTH);

        for (int i = 0; i < OMAPX; ++i) {
            for (int j = 0; j < OMAPY; ++j) {
                layer[k].terrain[i][j] = tid;
                layer[k].visible[i][j] = false;
                layer[k].explored[i][j] = false;
                layer[k].path[i][j] = false;
            }
        }
    }
}

void overmap::ter_set(const tripoint_om_omt& p, const oter_id& id) {
    if (!inbounds(p)) {
        /// TODO: Add a debug message reporting this, but currently there are way too many place
        /// that would trigger it.
        return;
    }

    auto& tile = layer[p.z() + OVERMAP_DEPTH].terrain[p.x()][p.y()];
    for (auto* trial = active_special_trial; trial; trial = trial->parent) {
        if (trial->target == this) { trial->before.try_emplace(p, tile); }
    }
    tile = id;
}

auto overmap::commit_city_access(const std::function<bool()>& build) -> bool {
    const auto cache_before = connection_cache;
    const auto exits_before = connections_out;
    auto trial = special_trial{this, {}, active_special_trial};
    {
        const auto restore_trial = restore_on_out_of_scope(active_special_trial);
        active_special_trial = &trial;
        if (build() && std::ranges::none_of(trial.before, [&](const auto& edit) {
                const auto& [tile, previous] = edit;
                return ter(tile) != previous
                    && (unique_site_tiles.contains(tile)
                        || overmap_special_placements.contains(tile));
            })) {
            return true;
        }
    }
    for (const auto& [tile, terrain] : trial.before) { ter_set(tile, terrain); }
    connection_cache = cache_before;
    connections_out = exits_before;
    return false;
}

auto overmap::ter(const tripoint_om_omt& p) const -> const oter_id& {
    if (!inbounds(p)) {
        /// TODO: Add a debug message reporting this, but currently there are way too many place
        /// that would trigger it.
        return ot_null;
    }

    return layer[p.z() + OVERMAP_DEPTH].terrain[p.x()][p.y()];
}

auto overmap::join_used_at(const om_pos_dir& p) -> std::string* {
    auto it = joins_used.find(p);
    if (it == joins_used.end()) { return nullptr; }
    return &it->second;
}

auto overmap::mapgen_args(const tripoint_om_omt& p) -> std::optional<mapgen_arguments>* {
    auto it = mapgen_args_index.find(p);
    if (it == mapgen_args_index.end()) { return nullptr; }
    return &mapgen_arg_storage[it->second];
}

auto overmap::get_mapgen_args_slot(const tripoint_om_omt& p) -> overmap::mapgen_args_slot {
    auto it = mapgen_args_index.find(p);
    if (it == mapgen_args_index.end()) { return {}; }
    const int idx = it->second;
    return {&mapgen_arg_storage[idx], &mapgen_args_init_flags_[idx], idx};
}

void overmap::sync_mapgen_args_init_flags() {
    mapgen_args_init_flags_.assign(mapgen_arg_storage.size(), 0);
    for (size_t i = 0; i < mapgen_arg_storage.size(); ++i) {
        if (mapgen_arg_storage[i].has_value()) { mapgen_args_init_flags_[i] = 1; }
    }
}

auto overmap::seen(const tripoint_om_omt& p) -> bool& {
    if (!inbounds(p)) {
        nullbool = false;
        return nullbool;
    }
    return layer[p.z() + OVERMAP_DEPTH].visible[p.x()][p.y()];
}

auto overmap::seen(const tripoint_om_omt& p) const -> bool {
    if (!inbounds(p)) { return false; }
    return layer[p.z() + OVERMAP_DEPTH].visible[p.x()][p.y()];
}

auto overmap::explored(const tripoint_om_omt& p) -> bool& {
    if (!inbounds(p)) {
        nullbool = false;
        return nullbool;
    }
    return layer[p.z() + OVERMAP_DEPTH].explored[p.x()][p.y()];
}

auto overmap::is_explored(const tripoint_om_omt& p) const -> bool {
    if (!inbounds(p)) { return false; }
    return layer[p.z() + OVERMAP_DEPTH].explored[p.x()][p.y()];
}

auto overmap::path(const tripoint_om_omt& p) -> bool& {
    if (!inbounds(p)) {
        nullbool = false;
        return nullbool;
    }
    return layer[p.z() + OVERMAP_DEPTH].path[p.x()][p.y()];
}

auto overmap::is_path(const tripoint_om_omt& p) const -> bool {
    if (!inbounds(p)) { return false; }
    return layer[p.z() + OVERMAP_DEPTH].path[p.x()][p.y()];
}

auto overmap::mongroup_check(const mongroup& candidate) const -> bool {
    const auto matching_range = zg.equal_range(
        project_remain<coords::om>(candidate.abs_pos).remainder_tripoint);
    return std::find_if(matching_range.first, matching_range.second,
                        [candidate](const std::pair<tripoint_om_sm, mongroup>& match) {
                            // This is extra strict since we're using it to test serialization.
                            return candidate.type == match.second.type
                                && candidate.abs_pos == match.second.abs_pos
                                && candidate.radius == match.second.radius
                                && candidate.population == match.second.population
                                && candidate.target == match.second.target
                                && candidate.interest == match.second.interest
                                && candidate.dying == match.second.dying
                                && candidate.horde == match.second.horde
                                && candidate.diffuse == match.second.diffuse;
                        })
        != matching_range.second;
}

auto overmap::monster_check(const std::pair<tripoint_om_sm, monster>& candidate) const -> bool {
    const auto matching_range = monster_map->equal_range(candidate.first);
    return std::find_if(matching_range.first, matching_range.second,
                        [candidate](const std::pair<tripoint_om_sm, monster>& match) {
                            return candidate.second.bub_pos() == match.second.bub_pos()
                                && candidate.second.type == match.second.type;
                        })
        != matching_range.second;
}

void overmap::insert_npc(const shared_ptr_fast<npc>& who) {
    npcs.push_back(who);
    g->set_npcs_dirty();
}

auto overmap::erase_npc(const character_id& id) -> shared_ptr_fast<npc> {
    const auto iter = std::find_if(npcs.begin(), npcs.end(), [id](const shared_ptr_fast<npc>& n) {
        return n->getID() == id;
    });
    if (iter == npcs.end()) { return nullptr; }
    auto ptr = *iter;
    npcs.erase(iter);
    g->set_npcs_dirty();
    return ptr;
}

auto overmap::get_npcs(const std::function<bool(const npc&)>& predicate) const
    -> std::vector<shared_ptr_fast<npc>> {
    std::vector<shared_ptr_fast<npc>> result;
    for (const auto& g : npcs) {
        if (predicate(*g)) { result.push_back(g); }
    }
    return result;
}

auto overmap::has_note(const tripoint_om_omt& p) const -> bool {
    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) { return false; }

    for (const om_note& i : layer[p.z() + OVERMAP_DEPTH].notes) {
        if (i.p == p.xy()) { return true; }
    }
    return false;
}

auto overmap::has_note_with_danger_radius(const tripoint_om_omt& p) const -> std::optional<int> {
    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) { return std::nullopt; }

    for (const om_note& i : layer[p.z() + OVERMAP_DEPTH].notes) {
        if (i.p == p.xy()) {
            if (i.dangerous) {
                return i.danger_radius;
            } else {
                break;
            }
        }
    }
    return std::nullopt;
}

auto overmap::is_marked_dangerous(const tripoint_om_omt& p) const -> bool {
    for (const om_note& i : layer[p.z() + OVERMAP_DEPTH].notes) {
        if (!i.dangerous) {
            continue;
        } else if (p.xy() == i.p) {
            return true;
        }
        const int radius = i.danger_radius;
        if (i.danger_radius == 0 && i.p != p.xy()) { continue; }
        for (int x = -radius; x <= radius; x++) {
            for (int y = -radius; y <= radius; y++) {
                const tripoint_om_omt rad_point = tripoint_om_omt(i.p, p.z()) + point(x, y);
                if (p.xy() == rad_point.xy()) { return true; }
            }
        }
    }
    return false;
}

auto overmap::all_notes(int z) const -> const std::vector<om_note>& {
    static const std::vector<om_note> fallback;

    if (z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT) { return fallback; }

    return layer[z + OVERMAP_DEPTH].notes;
}

auto overmap::note(const tripoint_om_omt& p) const -> const std::string& {
    static const std::string fallback{};

    const auto& notes = all_notes(p.z());
    const auto it = std::find_if(begin(notes), end(notes), [&](const om_note& n) {
        return n.p == p.xy();
    });

    return (it != std::end(notes)) ? it->text : fallback;
}

void overmap::add_note(const tripoint_om_omt& p, std::string message) {
    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) {
        debugmsg("Attempting to add not to overmap for blank layer %d", p.z());
        return;
    }

    auto& notes = layer[p.z() + OVERMAP_DEPTH].notes;
    const auto it = std::find_if(begin(notes), end(notes), [&](const om_note& n) {
        return n.p == p.xy();
    });

    if (it == std::end(notes)) {
        notes.emplace_back(om_note{std::move(message), p.xy()});
    } else if (!message.empty()) {
        it->text = std::move(message);
    } else {
        notes.erase(it);
    }
}

void overmap::mark_note_dangerous(const tripoint_om_omt& p, int radius, bool is_dangerous) {
    for (auto& i : layer[p.z() + OVERMAP_DEPTH].notes) {
        if (p.xy() == i.p) {
            i.dangerous = is_dangerous;
            i.danger_radius = radius;
            return;
        }
    }
}

void overmap::delete_note(const tripoint_om_omt& p) { add_note(p, std::string{}); }

auto overmap::find_notes(const int z, const std::string& text) -> std::vector<point_abs_omt> {
    std::vector<point_abs_omt> note_locations;
    map_layer& this_layer = layer[z + OVERMAP_DEPTH];
    for (const auto& note : this_layer.notes) {
        if (match_include_exclude(note.text, text)) {
            note_locations.push_back(project_combine(pos(), note.p));
        }
    }
    return note_locations;
}

auto overmap::has_extra(const tripoint_om_omt& p) const -> bool {
    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) { return false; }

    for (auto& i : layer[p.z() + OVERMAP_DEPTH].extras) {
        if (i.p == p.xy()) { return true; }
    }
    return false;
}

auto overmap::extra(const tripoint_om_omt& p) const -> const string_id<map_extra>& {
    static const string_id<map_extra> fallback{};

    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) { return fallback; }

    const auto& extras = layer[p.z() + OVERMAP_DEPTH].extras;
    const auto it = std::find_if(begin(extras), end(extras), [&](const om_map_extra& n) {
        return n.p == p.xy();
    });

    return (it != std::end(extras)) ? it->id : fallback;
}

void overmap::add_extra(const tripoint_om_omt& p, const string_id<map_extra>& id) {
    if (p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) {
        debugmsg("Attempting to add not to overmap for blank layer %d", p.z());
        return;
    }

    auto& extras = layer[p.z() + OVERMAP_DEPTH].extras;
    const auto it = std::find_if(begin(extras), end(extras), [&](const om_map_extra& n) {
        return n.p == p.xy();
    });

    if (it == std::end(extras)) {
        extras.emplace_back(om_map_extra{id, p.xy()});
    } else if (!id.is_null()) {
        it->id = id;
    } else {
        extras.erase(it);
    }
}

void overmap::delete_extra(const tripoint_om_omt& p) {
    add_extra(p, string_id<map_extra>::NULL_ID());
}

auto overmap::find_extras(const int z, const std::string& text) -> std::vector<point_abs_omt> {
    std::vector<point_abs_omt> extra_locations;
    map_layer& this_layer = layer[z + OVERMAP_DEPTH];
    for (const auto& extra : this_layer.extras) {
        const std::string extra_text = extra.id.c_str();
        if (match_include_exclude(extra_text, text)) {
            extra_locations.push_back(project_combine(pos(), extra.p));
        }
    }
    return extra_locations;
}

auto overmap::inbounds(const tripoint_om_omt& p, int clearance) -> bool {
    static constexpr tripoint_om_omt overmap_boundary_min(0, 0, -OVERMAP_DEPTH);
    static constexpr tripoint_om_omt overmap_boundary_max(OMAPX, OMAPY, OVERMAP_HEIGHT + 1);

    static constexpr half_open_cuboid<tripoint_om_omt>
        overmap_boundaries(overmap_boundary_min, overmap_boundary_max);
    half_open_cuboid<tripoint_om_omt> stricter_boundaries = overmap_boundaries;
    stricter_boundaries.shrink(tripoint(clearance, clearance, 0));

    return stricter_boundaries.contains(p);
}

auto overmap::scent_at(const tripoint_abs_omt& loc) const -> const scent_trace& {
    static const scent_trace null_scent;
    const auto& scent_found = scents.find(loc);
    if (scent_found != scents.end()) { return scent_found->second; }
    return null_scent;
}

void overmap::set_scent(const tripoint_abs_omt& loc, const scent_trace& new_scent) {
    // TODO: increase strength of scent trace when applied repeatedly in a short timespan.
    scents[loc] = new_scent;
}

namespace {

constexpr auto boundary_neighbors = std::array{point_north, point_east, point_south, point_west};
constexpr int inland_depth = 24;
constexpr std::size_t destination_approach_tiles = 3;

auto road_area(point_abs_om p) -> regional_roads::area {
    const auto base = project_to<coords::omt>(p).raw();
    return {base, base + point{OMAPX - 1, OMAPY - 1}};
}

auto planned_road_trip(std::span<const regional_roads::route* const> routes, point from, point to)
    -> int {
    struct approach {
        const regional_roads::route* route;
        int index;
        int access;
    };
    const auto approaches = [&](point at) {
        std::vector<approach> nearest;
        int best = 64;
        for (const auto* route : routes) {
            std::pair<int, int> match{INT_MAX, 0};
            for (int i = 0; i < std::ssize(route->path); ++i) {
                match = std::min(match, {manhattan_dist(at, route->path[i]), i});
            }
            if (match.first > 64) { continue; }
            best = std::min(best, match.first);
            nearest.push_back({route, match.second, match.first});
        }
        std::erase_if(nearest, [&](const auto& entry) { return entry.access > best + 8; });
        return nearest;
    };
    const auto starts = approaches(from);
    const auto finishes = approaches(to);
    int estimate = INT_MAX;
    using hop = std::pair<int, point>;
    std::map<point, int> distances;
    std::priority_queue<hop, std::vector<hop>, std::greater<>> pending;
    const auto push = [&](point at, int cost) {
        const auto [it, fresh] = distances.try_emplace(at, cost);
        if (fresh || cost < it->second) {
            it->second = cost;
            pending.emplace(cost, at);
        }
    };
    for (const auto& start : starts) {
        push(start.route->first, start.access + start.index);
        push(start.route->last,
             start.access + static_cast<int>(start.route->path.size()) - 1 - start.index);
        for (const auto& finish : finishes) {
            if (start.route == finish.route) {
                estimate = std::min(
                    estimate, start.access + std::abs(start.index - finish.index) + finish.access);
            }
        }
    }
    while (!pending.empty()) {
        const auto [cost, at] = pending.top();
        pending.pop();
        if (cost >= estimate || distances.at(at) != cost) { continue; }
        for (const auto& finish : finishes) {
            if (at == finish.route->first) {
                estimate = std::min(estimate, cost + finish.index + finish.access);
            }
            if (at == finish.route->last) {
                estimate = std::min(
                    estimate,
                    cost + static_cast<int>(finish.route->path.size()) - 1 - finish.index
                        + finish.access);
            }
        }
        for (const auto* route : routes) {
            const int length = static_cast<int>(route->path.size()) - 1;
            if (route->first == at) { push(route->last, cost + length); }
            if (route->last == at) { push(route->first, cost + length); }
        }
    }
    return estimate == INT_MAX ? 2 * manhattan_dist(from, to) + 32 : estimate;
}

auto neighboring_settlements(regional_roads::planner* roads, point_abs_om area)
    -> std::vector<city> {
    if (!roads) { return {}; }
    const auto here = road_area(area);
    constexpr point extent{OMAPX, OMAPY};
    std::vector<city> towns;
    for (const auto& town : roads->settlements_in({here.min - extent, here.max + extent})) {
        if (!here.contains(town.position)) {
            towns.emplace_back(point_om_omt(town.position - here.min), town.size);
        }
    }
    return towns;
}

template <typename Read, typename Write>
void paint_river(
    double scale, point_om_omt from, point_om_omt to, const Read& read, const Write& write);

template <typename Write, typename River>
void paint_rivers(
    double scale, const std::array<std::optional<point_om_omt>, 4>& crossings, const Write& write,
    const River& river);

template <typename Read, typename Write, typename River, typename Depth>
void paint_lakes(
    const overmap_lake_settings& lake, point_abs_omt base, unsigned int seed, const Read& read,
    const Write& write, const River& river, const Depth& depth);

template <typename Suitable>
auto settlement_candidates(
    point_abs_om position, const mapgen_settings& config, const overmap_generation::inputs& inputs,
    unsigned int seed, const Suitable& suitable) -> std::vector<city>;

template <typename Candidates>
auto settlement_sites(point_abs_om position, unsigned int seed, const Candidates& candidates)
    -> std::vector<city>;

auto settlement_gap(const city& a, const city& b) -> int;

template <typename Visit> auto survey_lake_origins(int minimum, const Visit& visit) -> bool {
    // Every qualifying lake must intersect a surveyed line or cross a border.
    const auto stride = 1 + static_cast<int>(std::sqrt(minimum - 1));
    for (int x = 0; x < OMAPX; ++x) {
        const int step = x % stride == 0 || x == OMAPX - 1 ? 1 : stride;
        for (int y = 0;; y = std::min(y + step, OMAPY - 1)) {
            if (visit(point_om_omt{x, y})) { return true; }
            if (y == OMAPY - 1) { break; }
        }
    }
    return false;
}

class lake_site_query {
public:
    lake_site_query(point_abs_omt base, unsigned int seed, const overmap_lake_settings& settings)
        : noise(base, seed),
          threshold(settings.noise_threshold_lake),
          minimum(static_cast<std::size_t>(std::max(1, settings.lake_size_min))) {}

    auto contains(point_om_omt site) -> bool {
        if (threshold <= 0) { return false; }
        if (const auto at = classified.find(site); at != classified.end()) { return at->second; }
        if (!noise.above(site, threshold)) { return false; }

        auto wet = std::vector<point_om_omt>{site};
        auto seen = std::unordered_set<point_om_omt>{site};
        bool qualifies = false;
        for (std::size_t i = 0;; ++i) {
            if (wet.size() >= minimum) {
                qualifies = true;
                break;
            }
            if (i == wet.size()) { break; }
            for (const auto d : boundary_neighbors) {
                const auto next = wet[i] + d;
                if (seen.insert(next).second && noise.above(next, threshold)) {
                    wet.push_back(next);
                }
            }
        }
        for (const auto p : wet) { classified.emplace(p, qualifies); }
        return qualifies;
    }

private:
    om_noise::om_noise_layer_lake noise;
    double threshold;
    std::size_t minimum;
    std::unordered_map<point_om_omt, bool> classified;
};

template <typename Apply>
void for_road_segment(
    const regional_roads::route& route, regional_roads::area bounds, const Apply& apply) {
    const auto line = std::span(route.path);
    for (std::size_t i = 0; i < line.size();) {
        if (!bounds.contains(line[i])) {
            ++i;
            continue;
        }
        const auto first = i++;
        while (i < line.size() && bounds.contains(line[i])) { ++i; }
        apply(line.subspan(first, i - first), first != 0, i != line.size());
    }
}

auto reserve_road_approaches(
    std::span<const regional_roads::route* const> routes, regional_roads::area bounds,
    std::vector<tripoint_om_omt>* exits = nullptr) -> std::unordered_set<tripoint_om_omt> {
    auto reserved = std::unordered_set<tripoint_om_omt>();
    for (const auto* route : routes) {
        for_road_segment(*route, bounds, [&](std::span<const point> line, bool enters, bool leaves) {
            const auto reserve = [&](bool reverse) {
                const auto endpoint = tripoint_om_omt(
                    point_om_omt((reverse ? line.back() : line.front()) - bounds.min), 0);
                if (exits && !std::ranges::contains(*exits, endpoint)) {
                    exits->push_back(endpoint);
                }
                for (std::size_t i = 0; i < std::min(line.size(), destination_approach_tiles);
                     ++i) {
                    const auto p = line[reverse ? line.size() - 1 - i : i] - bounds.min;
                    reserved.emplace(p.x, p.y, 0);
                    reserved.emplace(p.x, p.y, 1);
                }
            };
            if (enters) { reserve(false); }
            if (leaves) { reserve(true); }
        });
    }
    return reserved;
}

auto edge_tile(std::size_t side, int offset) -> point_om_omt {
    const auto tiles = std::array{
        point_om_omt{offset, 0}, point_om_omt{OMAPX - 1, offset}, point_om_omt{offset, OMAPY - 1},
        point_om_omt{0, offset}};
    return tiles[side];
}

struct surveyed_border {
    std::vector<int> offsets;
    std::array<std::vector<tripoint_om_omt>, 2> approaches;
    bool complete = false;
};

auto river_crossings(point_abs_om region, unsigned int seed)
    -> std::array<std::optional<point_om_omt>, 4> {
    auto crossings = std::array<std::optional<point_om_omt>, 4>{};
    for (std::size_t side = 0; side < boundary_neighbors.size(); ++side) {
        const auto neighbor = region + boundary_neighbors[side];
        const auto border = overmap_generation::
            plan_border(seed, {region.x(), region.y()}, {neighbor.x(), neighbor.y()}, OMAPX);
        if (border.river_offset) { crossings[side] = edge_tile(side, *border.river_offset); }
    }
    return crossings;
}

auto trace_regional_rivers(point_abs_om position, unsigned int seed, const mapgen_settings& config)
    -> std::bitset<OMAPX * OMAPY> {
    auto rivers = std::bitset<OMAPX * OMAPY>();
    const auto field = oter_id(config.default_oter);
    const auto channel = oter_id("river_center");
    const auto read = [&](point_om_omt p) {
        return overmap::inbounds(p) && rivers.test(surface_index(p)) ? channel : field;
    };
    const auto write = [&](point_om_omt p, oter_id) {
        if (overmap::inbounds(p)) { rivers.set(surface_index(p)); }
    };
    const auto river = [&](point_om_omt from, point_om_omt to) {
        paint_river(config.river_scale, from, to, read, write);
    };
    const auto random = scoped_rng(overmap_generation::sample(seed, {position.x(), position.y()}));
    paint_rivers(config.river_scale, river_crossings(position, seed), write, river);
    return rivers;
}

using border_surveys = std::map<std::pair<point_abs_om, point_abs_om>, surveyed_border>;
// A generation and its detached unique-site previews share the dimension and seed.
thread_local border_surveys* active_border_surveys = nullptr;

auto survey_road_border(
    point_abs_om loc, std::size_t side, unsigned int world_seed,
    const overmap_generation::border& border, const mapgen_settings& config, bool primary_only)
    -> const surveyed_border& {
    const auto neighbor = loc + boundary_neighbors[side];
    const bool reversed = neighbor < loc;
    const auto [it, added] = active_border_surveys->try_emplace(
        std::pair{std::min(loc, neighbor), std::max(loc, neighbor)});
    auto& shared = it->second;
    if (shared.complete || (!added && primary_only)) { return shared; }
    const auto opposite = (side + 2) % boundary_neighbors.size();
    const auto local_base = project_to<coords::omt>(loc);
    const auto neighbor_base = project_to<coords::omt>(neighbor);
    if (primary_only) {
        const auto threshold = config.overmap_lake.noise_threshold_lake;
        const om_noise::om_noise_layer_lake here(local_base, world_seed);
        const om_noise::om_noise_layer_lake there(neighbor_base, world_seed);
        const auto primary =
            overmap_generation::road_exit_offset(border, OMAPX, config.river_scale, [&](int o) {
                if (threshold <= 0) { return false; }
                for (int d = 0; d <= inland_depth; ++d) {
                    if (here.noise_at(edge_tile(side, o) - boundary_neighbors[side] * d) > threshold
                        || there.noise_at(edge_tile(opposite, o) - boundary_neighbors[opposite] * d)
                               > threshold) {
                        return true;
                    }
                }
                return false;
            });
        if (primary) {
            shared.offsets.push_back(*primary);
            return shared;
        }
    }

    using strip = std::array<std::array<bool, OMAPX>, inland_depth + 1>;
    struct surveyed_edge {
        std::array<overmap_generation::road_approach, OMAPX> offsets{};
        std::array<std::array<point, OMAPX>, inland_depth + 1> next{};
    };
    const auto survey = [&](point_abs_omt base, std::size_t edge) {
        surveyed_edge result;
        const om_noise::om_noise_layer_lake lake(base, world_seed);
        const auto threshold = config.overmap_lake.noise_threshold_lake;
        strip flooded{};
        bool any_flooded = false;
        for (int o = 1; o < OMAPX - 1; ++o) {
            bool straight = true;
            for (int d = 0; d <= inland_depth; ++d) {
                const auto p = edge_tile(edge, o) - boundary_neighbors[edge] * d;
                flooded[d][o] = threshold > 0.0 && lake.noise_at(p) > threshold;
                straight &= !flooded[d][o];
            }
            result.offsets[o] = {straight, straight, 0.0};
            any_flooded |= !straight;
        }
        if (!any_flooded) { return result; }

        strip visited{};
        std::vector<point> pending;
        const auto visit = [&](point p, point next) {
            if (p.x < 1 || p.x >= OMAPX - 1 || p.y < 1 || p.y > inland_depth || flooded[p.y][p.x]
                || visited[p.y][p.x]) {
                return;
            }
            visited[p.y][p.x] = true;
            result.next[p.y][p.x] = next;
            pending.push_back(p);
        };
        for (int o = 1; o < OMAPX - 1; ++o) {
            const point p{o, inland_depth};
            visit(p, p);
        }
        for (std::size_t i = 0; i < pending.size(); ++i) {
            const auto p = pending[i];
            if (p.y == 1) { result.offsets[p.x].accessible = !flooded[0][p.x]; }
            for (const auto dir : boundary_neighbors) { visit(p + dir, p); }
        }
        return result;
    };
    const auto walk_approach =
        [&](const surveyed_edge& survey, int o, std::size_t edge, auto visit) {
            for (auto p = point{o, 1};;) {
                visit(p, edge_tile(edge, p.x) - boundary_neighbors[edge] * p.y);
                if (p.y == inland_depth) { break; }
                p = survey.offsets[o].straight ? p + point_south : survey.next[p.y][p.x];
            }
        };
    const auto assess_land =
        [&](surveyed_edge& here, const surveyed_edge& there, point_abs_omt base, std::size_t side,
            const overmap_generation::border& border) {
            const om_noise::om_noise_layer_forest forest(base, world_seed);
            const auto& woods = config.overmap_forest;
            const int river_margin = static_cast<int>(std::max(1.0, config.river_scale)) + 1;
            std::array<std::array<std::int8_t, OMAPX>, inland_depth + 1> suitability{};
            for (int o = 20; o < OMAPX - 20; ++o) {
                if (!here.offsets[o].accessible || !there.offsets[o].accessible
                    || (config.river_scale > 0 && border.river_offset
                        && std::abs(o - *border.river_offset) <= river_margin)) {
                    continue;
                }
                int suitable = 0;
                int length = 0;
                walk_approach(here, o, side, [&](point cell, point_om_omt p) {
                    auto& at = suitability[cell.y][cell.x];
                    if (!at) {
                        at = woods.noise_threshold_forest <= 0
                                  || forest.noise_at(p) <= std::min(
                                         woods.noise_threshold_forest,
                                         woods.noise_threshold_forest_thick)
                               ? 1
                               : -1;
                    }
                    suitable += at > 0;
                    ++length;
                });
                here.offsets[o].suitable_fraction = static_cast<double>(suitable) / length;
            }
        };
    auto here = survey(local_base, side);
    auto there = survey(neighbor_base, opposite);
    if (primary_only) {
        if (const auto primary =
                overmap_generation::road_exit_offset(border, OMAPX, config.river_scale, [&](int o) {
                    return !here.offsets[o].accessible || !there.offsets[o].accessible;
                })) {
            shared.offsets.push_back(*primary);
        }
        return shared;
    }
    assess_land(here, there, local_base, side, border);
    assess_land(there, here, neighbor_base, opposite, border);
    shared.offsets = overmap_generation::
        road_exit_offsets(border, config.river_scale, here.offsets, there.offsets);
    const auto record = [&](const auto& surveyed, std::size_t edge, auto& tiles) {
        for (const int o : shared.offsets) {
            tiles.emplace_back(edge_tile(edge, o), 0);
            walk_approach(surveyed, o, edge, [&](point, point_om_omt p) {
                tiles.emplace_back(p, 0);
                tiles.emplace_back(p, 1);
            });
        }
    };
    record(here, side, shared.approaches[reversed]);
    record(there, opposite, shared.approaches[!reversed]);
    shared.complete = true;
    return shared;
}

} // namespace

namespace {
enum special_zone : int { special_land, special_underground, special_lake, special_river, zones };

struct special_population {
    const float density = get_option<float>("SPECIALS_DENSITY");
    std::array<float, zones> area_needed{};
    float reference_land_demand = 0;
    cata::flat_set<overmap_location_id> land_locations;
    std::unordered_map<overmap_special_id, special_zone> locations;
    std::unordered_map<overmap_special_id, int> surface_areas;
    std::map<oter_id, bool> terrain_matches;

    void add(const overmap_special& special, bool count_demand,
             std::optional<int> remaining = std::nullopt) {
        static const overmap_location_id water("water");
        cata::flat_set<overmap_location_id> surface;
        int above = 0;
        int below = 0;
        for (const auto& location : special.required_locations()) {
            if (location.p.z() == 0) {
                ++above;
                surface.insert(location.locations.begin(), location.locations.end());
            } else {
                ++below;
            }
        }
        const auto zone =
            special.has_flag("LAKE")                            ? special_lake
            : special.has_flag("RIVER") || surface.count(water) ? special_river
            : above                                             ? special_land
                                                                : special_underground;
        if (zone == special_land) { land_locations.insert(surface.begin(), surface.end()); }
        const int area = zone == special_underground ? below : above;
        surface_areas.emplace(special.id, area);
        locations.emplace(special.id, zone);
        if (!count_demand) { return; }
        const auto& o = special.get_constraints().occurrences;
        const float average =
            remaining ? static_cast<float>(*remaining)
            : special.has_flag("UNIQUE")
                ? (o.max > 0 ? static_cast<float>(o.min) / o.max : 0)
                : (static_cast<float>(o.min) + o.max) / 2;
        const int spacing = zone == special_underground ? 0 : overmap_special_spacing;
        const double demand = std::pow(std::sqrt(area) + spacing, 2.0) * average;
        area_needed[zone] += demand * density;
        if (zone == special_land) { reference_land_demand += demand; }
    }

    auto reference_land_rate(int points) const -> float {
        constexpr float area = OMAPX * OMAPY;
        return (points / area) * (reference_land_demand > area ? area / reference_land_demand : 1);
    }

    auto normalize(const std::array<int, zones>& points) const -> std::array<float, zones> {
        constexpr float area = OMAPX * OMAPY;
        auto ratio = std::array<float, zones>{};
        for (int i = 0; i < special_river; ++i) {
            const float crowd = area_needed[i] > area ? area / area_needed[i] : 1;
            ratio[i] = (points[i] / area) * crowd * density;
        }
        ratio[special_river] = ratio[special_underground];
        return ratio;
    }

    auto terrain_zone(oter_id terrain) const -> special_zone {
        return terrain->is_lake() ? special_lake
             : terrain->is_river()
                 ? special_river
                 : special_underground;
    }

    auto land_candidate(oter_id terrain) -> bool {
        const auto [it, inserted] = terrain_matches.try_emplace(terrain, false);
        if (inserted) { it->second = is_amongst_locations(terrain, land_locations); }
        return it->second;
    }
};

auto occurrence_upper(const overmap_special& special, float rate) -> float {
    const auto& o = special.get_constraints().occurrences;
    return std::max(static_cast<float>(o.min), o.max * rate);
}

auto roll_special_occurrences(const overmap_special& special, float rate, bool absolute) -> int {
    const auto& o = special.get_constraints().occurrences;
    if (special.has_flag("UNIQUE")) { return absolute || x_in_y(o.min, o.max) ? 1 : 0; }
    return roll_remainder(rng_float(o.min, occurrence_upper(special, absolute ? 1 : rate)));
}

auto estimate_city_allowances(
    const overmap& om, overmap_special_batch& enabled, const citygen::settings& catalog,
    unsigned int seed) -> citygen::occurrence_allowances {
    citygen::occurrence_allowances allowances;
    regional_plan::phase_timer elapsed;
    special_population population;
    for (const auto& placement : enabled) {
        const auto& special = *placement.special_details;
        if (special.has_flag("GLOBALLY_UNIQUE")) { continue; }
        const auto* migrated = catalog.migration(special.id);
        if (!migrated) {
            population.add(special, true);
        } else if (allowances.try_emplace(migrated->occurrence_from, 0).second) {
            population.add(migrated->occurrence_from.obj(), true);
        }
    }
    if (allowances.empty()) { return allowances; }
    const auto footprints = settlement_footprints(om);
    std::vector<bool> provisional(OMAPX * OMAPY);
    for (const auto& footprint : footprints) {
        const auto bounds = footprint.bounds();
        for (int y = std::max(0, bounds.p_min.y()); y < std::min(OMAPY, bounds.p_max.y()); ++y) {
            for (int x = std::max(0, bounds.p_min.x()); x < std::min(OMAPX, bounds.p_max.x());
                 ++x) {
                const point_om_omt p{x, y};
                if (footprint.contains(p)) { provisional[surface_index(p)] = true; }
            }
        }
    }
    std::array<int, zones> points{};
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            const tripoint_om_omt p{x, y, 0};
            const auto terrain = om.ter(p);
            const auto zone = population.terrain_zone(terrain);
            ++points[zone];
            if (zone == special_underground && population.land_candidate(terrain)
                && !provisional[surface_index(p.xy())]) {
                ++points[special_land];
            }
        }
    }
    const auto rate = population.normalize(points);
    const auto rng = scoped_rng(overmap_generation::mix(seed, 114));
    for (auto& [id, limit] : allowances) {
        limit = roll_special_occurrences(id.obj(), rate[population.locations.at(id)], false);
    }
    return allowances;
}
} // namespace

namespace regional_plan {
area_job::area_job(point_abs_om pos, const overmap_generation::inputs& options)
    : inputs(options),
      map(std::make_unique<overmap>(pos, dimension_id{})),
      batch(map->default_specials(options.city_size)) {}

auto area_job::step() -> bool {
    if (phase == stage::complete) { return true; }
    const auto cache = overmap_unique_sites::scoped_batch(overmap_unique_sites::primary_cache());
    const auto restore = restore_on_out_of_scope(planned_fluid);
    planned_fluid = &fluid;
    map->generate(batch, inputs, overmap::generation_stage::regional_preview, nullptr, this);
    return phase == stage::complete;
}

void area_job::reserve(
    std::vector<start_reservation>& sites, bool missions, const tripoint_abs_omt& center,
    std::map<start_location_id, tripoint_abs_omt>& choices) {
    const auto restore = restore_on_out_of_scope(planned_fluid);
    planned_fluid = &fluid;
    const auto restore_preview = restore_on_out_of_scope(planning_region);
    const auto restore_recording = restore_on_out_of_scope(recording);
    planning_region = true;
    const reservation_context context{*this, sites};
    recording = &context;
    if (missions) {
        mission_plan::reserve_missing(*map, inputs.world_seed);
    } else {
        start_locations::reserve_missing_starts(*map, center, choices);
    }
}

void area_job::replay(const std::vector<start_reservation>& sites) {
    const auto restore = restore_on_out_of_scope(planned_fluid);
    const auto restore_preview = restore_on_out_of_scope(planning_region);
    planned_fluid = &fluid;
    planning_region = true;
    for (const auto& site : sites) { site.apply(*map); }
}
void area_job::activate(overmap& live) {
    // The preview never publishes gameplay state. Commit only after the
    // caller has ruled out an existing world file and a live map.
    if (!fluid.empty()) { fluid_grid::connections_for(live) = std::move(fluid); }
    for (const auto& [id, p] : overmap_unique_sites::primary_origins(inputs.world_seed)) {
        if (project_to<coords::om>(p.xy()) == live.pos()) {
            get_primary_overmapbuffer().add_unique_special(id, p);
        }
    }
    const auto rng = scoped_rng(inputs.world_seed);
    rng_get_engine() = draws;
    live.place_mongroups();
    live.place_radios();
    live.connection_cache.reset();
}
} // namespace regional_plan

void overmap::generate(
    overmap_special_batch& enabled_specials, const overmap_generation::inputs& inputs,
    generation_stage stage, unique_site_query* query, regional_plan::area_job* job) {
    const auto& config = get_mapgen_settings();
    if (!inputs.allows_generation) {
        dbg(DL::Info) << "overmap::generate skipped for dimension '" << dimension_id_.str() << "'";
        return;
    }

    regional_plan::phase_timer timer;
    const auto restore_preview = restore_on_out_of_scope(planning_region);
    if (stage == generation_stage::regional_preview) { planning_region = true; }
    const auto restore_seed = restore_on_out_of_scope(generation_world_seed);
    generation_world_seed = inputs.world_seed;
    auto dimension_seed = inputs.world_seed;
    for (const auto byte : dimension_id_.str()) {
        dimension_seed = overmap_generation::mix(dimension_seed, static_cast<unsigned char>(byte));
    }
    const auto generation_rng = scoped_rng(
        overmap_generation::sample(dimension_seed, {loc.x(), loc.y()}));
    const auto subtype_cache = overmap_connection::scoped_subtype_cache();

    dbg(DL::Info) << "overmap::generate start";

    connection_cache = overmap_connection_cache{};
    auto& roads = connections_out[overmap_connection_id("local_road")];
    using phase = regional_plan::area_job::stage;
    regional_plan::layout_state local_state;
    auto& state = job ? job->layout : local_state;
    auto& [secondary, approaches, clearance, neighboring_previews, planned_city_count,
           required_access, allowances, has_destination_roads] = state;
    if (job && job->phase != phase::terrain) { rng_get_engine() = job->draws; }
    const auto pause = [&](phase next) {
        if (!job) { return false; }
        job->draws = rng_get_engine();
        job->phase = next;
        return true;
    };
    border_surveys local_surveys;
    const auto restore_surveys = restore_on_out_of_scope(active_border_surveys);
    const bool preview = stage == generation_stage::settlement_sites;
    if (!preview || !active_border_surveys) { active_border_surveys = &local_surveys; }
    const auto survey_started = std::chrono::steady_clock::now();
    const int reference_size =
        config.city_spec.city_size >= 0 ? config.city_spec.city_size : inputs.city_size;
    const int city_spacing =
        config.city_spec.city_spacing >= 0 ? config.city_spec.city_spacing : inputs.city_spacing;
    if (!job || job->phase == phase::terrain) {
        for (std::size_t side = 0; side < boundary_neighbors.size(); ++side) {
            if (reference_size > 0) { break; }
            const auto neighbor = loc + boundary_neighbors[side];
            const auto border = overmap_generation::plan_border(
                dimension_seed, {loc.x(), loc.y()}, {neighbor.x(), neighbor.y()}, OMAPX);
            const auto& shared =
                survey_road_border(loc, side, inputs.world_seed, border, config, preview);
            if (!shared.offsets.empty()) {
                roads.emplace_back(edge_tile(side, shared.offsets.front()), 0);
            }
            if (preview) { continue; }
            const auto& local = shared.approaches[neighbor < loc];
            approaches.insert(local.begin(), local.end());
            for (const auto o : shared.offsets | std::views::drop(1)) {
                secondary.emplace_back(edge_tile(side, o), 0);
            }
        }
        if (stage == generation_stage::complete && road_network::observe_regional_roads) {
            road_network::regional_road_metrics metrics;
            metrics.milliseconds =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - survey_started)
                    .count();
            road_network::observe_regional_roads(*this, "boundary_survey", metrics);
        }
        place_rivers(river_crossings(loc, dimension_seed));
        select_cities(inputs, dimension_seed);
        if (config.overmap_lake.noise_threshold_lake > 0.0) { place_lakes(inputs.world_seed); }
        if (config.overmap_forest.noise_threshold_forest > 0.0) {
            // Vegetation writes only the surface. Preserve the post-swamp RNG
            // state as well, so a cache hit never changes a later placement.
            auto* cache = regional_plan::vegetation_cache::active;
            if (cache && dimension_id_.is_empty() && planning_region) {
                if (cache->areas.size() >= 48 && !cache->areas.contains(loc)) {
                    cache->areas.erase(cache->areas.begin());
                }
                auto [it, fresh] = cache->areas.try_emplace(loc);
                auto& entry = it->second;
                auto& surface = layer[OVERMAP_DEPTH].terrain;
                if (fresh) {
                    place_forests(inputs.world_seed);
                    place_swamps(inputs.world_seed);
                    entry.draws = rng_get_engine();
                    for (int x = 0; x < OMAPX; ++x) {
                        std::copy_n(surface[x], OMAPY, entry.surface[x]);
                    }
                } else {
                    for (int x = 0; x < OMAPX; ++x) {
                        std::copy_n(entry.surface[x], OMAPY, surface[x]);
                    }
                    rng_get_engine() = entry.draws;
                }
            } else {
                place_forests(inputs.world_seed);
                place_swamps(inputs.world_seed);
            }
        }
        if (preview) { return; }

        timer.mark("natural");
        if (pause(phase::network)) { return; }
    }
    if (!job || job->phase == phase::network) {
        struct surface_preview {
            std::optional<std::vector<regional_roads::settlement>> towns;
            std::optional<std::vector<city>> settlement_candidates;
            std::optional<std::bitset<OMAPX * OMAPY>> rivers;
            std::unique_ptr<lake_site_query> lakes;
            std::vector<const regional_roads::ground*> costs;
        };
        struct terrain_cache {
            std::map<point_abs_om, surface_preview> areas;
            // Node addresses stay valid as new ground types are encountered.
            std::map<oter_id, regional_roads::ground> ground_types;
            point_abs_om last;
            surface_preview* recent = nullptr;

            auto at(point_abs_om pos) -> surface_preview& {
                if (!recent || last != pos) {
                    last = pos;
                    recent = &areas[pos];
                }
                return *recent;
            }
        };
        struct preview_work {
            int river_traces = 0;
            int settlement_queries = 0;
            double river_ms = 0;
            double settlement_ms = 0;
        };
        static thread_local preview_work* preview_observer = nullptr;
        auto destination_roads = std::shared_ptr<regional_roads::planner>();
        auto planned = std::vector<const regional_roads::route*>();
        if (reference_size > 0) {
            // Cold route queries construct extra previews. Their random draws must
            // not shift forest trails, city lots or special placements on replay.
            const auto route_preview_rng = scoped_rng(overmap_generation::mix(dimension_seed, 717));
            const auto started = std::chrono::steady_clock::now();
            const auto cache_key = std::tuple{
                overmap_unique_sites::generation_epoch.load(), dimension_id_, inputs.world_seed,
                inputs.city_size, inputs.city_spacing};
            struct shared_cache {
                std::mutex mutex;
                std::optional<decltype(cache_key)> key;
                point_abs_om center;
                std::shared_ptr<regional_roads::planner> planner;
            };
            static auto cached = shared_cache();
            const auto make_planner = [&] {
                const auto terrain = std::make_shared<terrain_cache>();
                const auto base_water_at =
                    [terrain, mapgen = &config, inputs, dimension_seed,
                     field = oter_id(config.default_oter), channel = oter_id("river_center"),
                     lake = oter_id("lake_surface")](point_abs_om position, point_om_omt p) {
                        auto& entry = terrain->at(position);
                        if (!entry.lakes && mapgen->overmap_lake.noise_threshold_lake > 0) {
                            entry.lakes = std::make_unique<lake_site_query>(
                                project_to<coords::omt>(position), inputs.world_seed,
                                mapgen->overmap_lake);
                        }
                        if (entry.lakes && entry.lakes->contains(p)) { return lake; }
                        if (mapgen->river_scale == 0) { return field; }
                        if (!entry.rivers) {
                            const auto started =
                                preview_observer
                                    ? std::chrono::steady_clock::now()
                                    : std::chrono::steady_clock::time_point{};
                            entry.rivers = trace_regional_rivers(position, dimension_seed, *mapgen);
                            if (preview_observer) {
                                ++preview_observer->river_traces;
                                preview_observer->river_ms +=
                                    std::chrono::duration<double, std::milli>(
                                        std::chrono::steady_clock::now() - started)
                                        .count();
                            }
                        }
                        return entry.rivers->test(surface_index(p)) ? channel : field;
                    };
                const auto cost_for = [terrain, dimension_seed](oter_id tile) {
                    const auto [at, inserted] = terrain->ground_types.try_emplace(tile);
                    if (inserted) {
                        const auto random = scoped_rng(dimension_seed);
                        const auto cache = overmap_connection::scoped_subtype_cache();
                        const auto* subtype =
                            overmap_connection_id("local_road")->pick_subtype_for(tile);
                        at->second =
                            subtype && !tile->is_lake() && !tile->is_lake_shore()
                                ? regional_roads::
                                      ground{subtype->basic_cost, subtype->allows_turns()}
                                : regional_roads::ground{-1, false};
                    }
                    return &at->second;
                };
                return std::make_shared<regional_roads::planner>(
                    regional_roads::
                        settings{dimension_seed, reference_size, city_spacing, {OMAPX, OMAPY}},
                    [terrain, base_water_at, mapgen = &config, inputs,
                     dimension_seed](regional_roads::area bounds) {
                        const auto started =
                            preview_observer
                                ? std::chrono::steady_clock::now()
                                : std::chrono::steady_clock::time_point{};
                        auto found = std::vector<regional_roads::settlement>();
                        const auto candidates =
                            [&](point_abs_om position) -> const std::vector<city>& {
                            auto& cached = terrain->areas[position].settlement_candidates;
                            if (!cached) {
                                cached = settlement_candidates(
                                    position, *mapgen, inputs, dimension_seed, [&](point_om_omt p) {
                                        return base_water_at(position, p) == mapgen->default_oter;
                                    });
                            }
                            return *cached;
                        };
                        const auto first = project_to<coords::om>(point_abs_omt(bounds.min));
                        const auto last = project_to<coords::om>(point_abs_omt(bounds.max));
                        for (int y = first.y(); y <= last.y(); ++y) {
                            for (int x = first.x(); x <= last.x(); ++x) {
                                const auto position = point_abs_om{x, y};
                                auto& cached = terrain->areas[position].towns;
                                if (!cached) {
                                    const auto base = road_area(position).min;
                                    auto& sites = cached.emplace();
                                    for (const auto& town :
                                         settlement_sites(position, dimension_seed, candidates)) {
                                        sites.push_back({base + town.pos.raw(), town.size});
                                    }
                                }
                                for (const auto& town : *cached) {
                                    if (bounds.contains(town.position)) { found.push_back(town); }
                                }
                            }
                        }
                        if (preview_observer) {
                            ++preview_observer->settlement_queries;
                            preview_observer->settlement_ms +=
                                std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started)
                                    .count();
                        }
                        return found;
                    },
                    [terrain, base_water_at, cost_for, seed = inputs.world_seed,
                     forest_threshold = config.overmap_forest.noise_threshold_forest,
                     thick_threshold = config.overmap_forest.noise_threshold_forest_thick,
                     field = oter_id(config.default_oter), forest = oter_id("forest"),
                     thick_forest = oter_id("forest_thick")](point p) {
                        const auto cell = project_remain<coords::om>(point_abs_omt(p));
                        // Both levels of the route search use the same seed-based
                        // construction costs. Materializing one overmap must not
                        // change how a later search crosses its edge.
                        auto& tiles = terrain->at(cell.quotient).costs;
                        if (tiles.empty()) { tiles.resize(OMAPX * OMAPY); }
                        auto& cost = tiles[surface_index(cell.remainder)];
                        if (!cost) {
                            auto tile = base_water_at(cell.quotient, cell.remainder);
                            if (tile == field && forest_threshold > 0) {
                                const auto base = project_to<coords::omt>(cell.quotient);
                                const auto noise =
                                    om_noise::om_noise_layer_forest(base, seed)
                                        .noise_at(cell.remainder);
                                if (noise > thick_threshold) {
                                    tile = thick_forest;
                                } else if (noise > forest_threshold) {
                                    tile = forest;
                                }
                            }
                            cost = cost_for(tile);
                        }
                        return *cost;
                    });
            };
            {
                const auto guard = std::scoped_lock(cached.mutex);
                // Bound the retained cache without making its exploration window part of planning.
                if (!cached.key || *cached.key != cache_key
                    || square_dist(cached.center, loc) > 4) {
                    cached.planner = make_planner();
                    cached.key.emplace(cache_key);
                    cached.center = loc;
                }
                destination_roads = cached.planner;
            }
            const auto bounds = road_area(loc);
            auto work = regional_roads::planning_work{};
            auto previews = preview_work{};
            const bool observe = static_cast<bool>(road_network::observe_regional_roads);
            {
                const auto restore = restore_on_out_of_scope(preview_observer);
                preview_observer = observe ? &previews : nullptr;
                if (!query) {
                    planned = destination_roads->routes_in(bounds, observe ? &work : nullptr);
                }
            }
            approaches = reserve_road_approaches(planned, bounds, &roads);
            if (observe) {
                auto metrics = road_network::regional_road_metrics{};
                metrics.candidates = static_cast<int>(planned.size());
                metrics.crossings_committed = static_cast<int>(roads.size());
                metrics.routes_unresolved = work.failed_refinements;
                metrics.milliseconds =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - started)
                        .count();
                road_network::observe_regional_roads(*this, "destination_planning", metrics);
                const auto report =
                    [&](std::string_view stage, int attempts, int expansions, double ms) {
                        auto detail = road_network::regional_road_metrics{};
                        detail.routing_attempts = attempts;
                        detail.expansions = expansions;
                        detail.milliseconds = ms;
                        road_network::observe_regional_roads(*this, stage, detail);
                    };
                report("destination_lock_wait", 0, 0, work.lock_wait_ms);
                report("destination_river_traces", previews.river_traces, 0, previews.river_ms);
                report("destination_settlement_queries", previews.settlement_queries, 0,
                       previews.settlement_ms);
                report("destination_coarse_search", work.coarse_searches, work.coarse_expansions,
                       work.coarse_ms);
                report("destination_exact_search", work.exact_searches, work.exact_expansions,
                       work.exact_ms);
                report("destination_detour_search", work.detour_searches, work.detour_expansions,
                       work.detour_ms);
                report("destination_shortcut_selection", 0, 0, work.shortcut_ms);
                report("destination_fallback_selection", work.fallback_queries, 0,
                       work.fallback_ms);
            }
        }
        timer.mark("roadplan");
        if (!query && config.forest_trail.chance > 0) { place_forest_trails(); }
        {
            const auto started = std::chrono::steady_clock::now();
            const auto restore_defer = restore_on_out_of_scope(defer_unique_connections);
            defer_unique_connections = true;
            place_planned_uniques(
                enabled_specials, inputs, dimension_seed, destination_roads.get(), clearance,
                query);
            if (road_network::observe_regional_roads) {
                auto metrics = road_network::regional_road_metrics{};
                metrics.milliseconds =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - started)
                        .count();
                road_network::observe_regional_roads(*this, "unique_site_planning", metrics);
            }
        }
        if (query) { return; }
        timer.mark("sites");
        neighboring_previews = [&] {
            const auto preview_rng = scoped_rng(overmap_generation::mix(dimension_seed, 718));
            return neighboring_settlements(destination_roads.get(), loc);
        }();
        has_destination_roads = static_cast<bool>(destination_roads);
        if (destination_roads) {
            build_destination_roads(planned, dimension_seed);
        } else {
            place_roads(dimension_seed);
        }
        // Failed mainland proposals may move or be omitted while the
        // road network is still detached and before local development.
        planned_city_count = cities.size();
        for (const auto& connection : pending_unique_connections) {
            if (connection.endpoint.z() != 0 || connection.connection.str() != "local_road") {
                continue;
            }
            for (const auto dir : om_direction::all) {
                const auto site = overmap_special_at(
                    connection.endpoint + om_direction::displace(dir));
                if (site && (*site)->has_flag("REQUIRED_UNIQUE")) {
                    required_access[*site].push_back(connection.endpoint);
                    break;
                }
            }
        }
        connect_unique_road_access(dimension_seed);
        timer.mark("roads");
        if (pause(phase::settlements)) { return; }
    }
    if (!job || job->phase == phase::settlements) {
        allowances = estimate_city_allowances(
            *this, enabled_specials, config.city_spec.neighborhoods,
            overmap_generation::sample(dimension_seed, {loc.x(), loc.y()}));
        place_cities(dimension_seed, allowances, approaches);
        place_isolated_cities(inputs, dimension_seed, allowances);
        if (!required_access.empty()) { connect_unique_road_access(dimension_seed); }
        connect_unique_infrastructure(dimension_seed);
        if (!has_destination_roads) { connect_secondary_roads(secondary, dimension_seed); }
        if (reference_size > 0 && !required_access.empty()) {
            const auto physical = road_network::label_components(*this);
            const auto regional = road_network::destination_components(*this, physical);
            for (const auto& [id, entrances] : required_access) {
                if (std::ranges::none_of(entrances, [&](auto entrance) {
                        const auto found = physical.find(entrance);
                        return found != physical.end() && regional.contains(found->second);
                    })) {
                    throw regional_plan::placement_failure(
                        "Could not connect required overmap special " + id.str()
                            + " to the regional roads",
                        id);
                }
            }
        }
        timer.mark("towns");
        if (pause(phase::properties)) { return; }
    }
    place_specials(
        enabled_specials, inputs, approaches, dimension_seed, allowances,
        std::span<const city>(cities).first(planned_city_count), neighboring_previews, clearance);
    // Optional regional lake columns fill untouched underground default terrain below lakes.
    place_lake_columns();
    if (config.forest_trail.chance > 0) { place_forest_trailheads(inputs.city_size); }

    polish_rivers(nullptr, nullptr, nullptr, nullptr);
    unique_site_tiles.clear();
    prune_neighborhoods();
    std::erase_if(road_classes_, [&](const auto& entry) {
        return !road_class_at(entry.first.first, entry.first.second);
    });
    verify_settlement_roads();
    if (citygen::observe_layout) {
        citygen::observe_layout(*this, citygen::layout_stage::complete, {}, neighborhoods_);
    }

    timer.mark("specials");
    if (pause(phase::complete) || stage == generation_stage::regional_preview) { return; }
    if (dimension_id_ == dimension_id()) { regional_plan::apply_start_reservations(*this); }
    // Place the monsters, now that the terrain is laid out
    place_mongroups();
    place_radios();

    connection_cache.reset();

    dbg(DL::Info) << "overmap::generate done";
}

void overmap::build_destination_roads(
    std::span<const regional_roads::route* const> routes, unsigned int seed) {
    const auto started = std::chrono::steady_clock::now();
    auto metrics = road_network::regional_road_metrics{};
    const auto bounds = road_area(loc);
    const auto& road = *overmap_connection_id("local_road");
    classified_roads_ = true;
    const auto allowed = [&](tripoint_om_omt p) {
        return !is_unique_site_reserved(p) && !is_unique_site_reserved(p + tripoint_above)
            && !overmap_special_placements.contains(p)
            && !overmap_special_placements.contains(p + tripoint_above);
    };
    const auto elevated = [&](tripoint_om_omt p) {
        return !road.has(ter(p)) && road_network::is_road(*this, p + tripoint_above);
    };
    const auto physical_link = [&](tripoint_om_omt a, tripoint_om_omt b) {
        return road_network::linked(*this, a, b)
            || road_network::linked(*this, a + tripoint_above, b + tripoint_above);
    };
    const auto can_use_bridge = [&](tripoint_om_omt a, tripoint_om_omt b) {
        const bool first = elevated(a);
        const bool second = elevated(b);
        if (first && second) { return physical_link(a, b); }
        if (!first && !second) { return true; }
        const auto head = first ? a : b;
        const auto land = first ? b : a;
        return road_network::linked(*this, head, head + tripoint_above)
            && head + om_direction::displace(ter(head)->get_dir()) == land;
    };
    const auto direction = [](point delta) {
        for (const auto dir : om_direction::all) {
            if (om_direction::displace(dir) == delta) { return dir; }
        }
        return om_direction::type::invalid;
    };
    for (const auto* route : routes) {
        const auto route_rng = scoped_rng(overmap_generation::sample(
            overmap_generation::sample(seed, {route->first.x, route->first.y}),
            {route->last.x, route->last.y}));
        const auto subtype_cache = overmap_connection::scoped_subtype_cache();
        for_road_segment(*route, bounds, [&](std::span<const point> line, bool enters, bool leaves) {
            ++metrics.candidates;
            const auto start = point_om_omt(line.front() - bounds.min);
            const auto end = point_om_omt(line.back() - bounds.min);
            const char* failure = "no usable path";
            auto obstruction = start;
            const auto usable_path = [&](const pf::directed_path<point_om_omt>& path) {
                if (path.nodes.size() < 2) { return false; }
                auto previous = path.nodes.front().pos;
                for (const auto& node : path.nodes) {
                    const auto p = tripoint_om_omt(node.pos, 0);
                    const bool bridge = elevated(p);
                    if (!allowed(p) || (!bridge && !road.pick_subtype_for(ter(p)))
                        || (previous != node.pos && !can_use_bridge({previous, 0}, p))) {
                        failure = "unusable terrain";
                        obstruction = p.xy();
                        return false;
                    }
                    previous = node.pos;
                }
                return true;
            };
            const auto pave = [&](const pf::directed_path<point_om_omt>& path) {
                // Leave existing bridge terrain untouched; pave only the runs between spans.
                for (std::size_t i = 0; i < path.nodes.size();) {
                    if (elevated({path.nodes[i].pos, 0})) {
                        ++i;
                        continue;
                    }
                    const auto first = i++;
                    while (i < path.nodes.size() && !elevated({path.nodes[i].pos, 0})) { ++i; }
                    auto run = pf::directed_path<point_om_omt>();
                    run.nodes.assign(path.nodes.begin() + first, path.nodes.begin() + i);
                    const auto incoming =
                        first == 0 ? cube_direction::last
                                   : cube_direction::north + path.nodes[first - 1].dir;
                    if (!build_connection(road, run, 0, incoming)) { return false; }
                }
                return true;
            };
            const auto build = [&](const pf::directed_path<point_om_omt>& path) {
                ++metrics.routing_attempts;
                if (!usable_path(path)) { return false; }
                if (!commit_city_access([&] {
                        failure = "road builder rejected the path or modified protected terrain";
                        if (!pave(path)) { return false; }
                        if ((enters && !road_network::exits_at(*this, {start, 0}))
                            || (leaves && !road_network::exits_at(*this, {end, 0}))) {
                            failure = "missing outward connection";
                            obstruction =
                                enters && !road_network::exits_at(*this, {start, 0}) ? start : end;
                            return false;
                        }
                        if (!road_network::has_route(*this, {start, 0}, {end, 0})) {
                            failure = "segment endpoints not connected";
                            obstruction = start;
                            return false;
                        }
                        return true;
                    })) {
                    return false;
                }
                classify_road_path(path, route->kind);
                ++metrics.routes_built;
                metrics.tiles_built += static_cast<int>(path.nodes.size());
                return true;
            };
            auto path = pf::directed_path<point_om_omt>();
            for (std::size_t i = 0; i < line.size(); ++i) {
                path.nodes.emplace_back(
                    point_om_omt(line[i] - bounds.min),
                    i + 1 == line.size()
                        ? om_direction::type::invalid
                        : direction(line[i + 1] - line[i]));
            }
            // Sharing and repair must leave reserved crossing approaches in place.
            const auto first = enters ? destination_approach_tiles - 1 : 0;
            const auto tail = leaves ? destination_approach_tiles - 1 : 0;
            const bool movable = line.size() > first + tail + 1;
            const auto last = movable ? line.size() - 1 - tail : first;
            const auto local = [&](point p) {
                return tripoint_om_omt(point_om_omt(p - bounds.min), 0);
            };
            const int envelope = 2 * manhattan_dist(route->first, route->last);
            const bool arterial = route->kind == road_network::road_class::arterial;
            const auto step_cost = [&](point a, point b, bool turn) {
                const auto prev = local(a);
                const auto next = local(b);
                if (!inbounds(next, 1) || !allowed(next) || !can_use_bridge(prev, next)
                    || manhattan_dist(b, route->first) + manhattan_dist(b, route->last) > envelope) {
                    return -1;
                }
                const auto* next_type = road.pick_subtype_for(ter(next));
                const auto* prev_type = road.pick_subtype_for(ter(prev));
                if ((!next_type && !elevated(next))
                    || (turn && (!prev_type || !prev_type->allows_turns()))) {
                    return -1;
                }
                return 1 + (next_type ? next_type->basic_cost : 0)
                     + (turn ? (arterial ? 3 : 1) : 0);
            };
            const auto with_interior = [&](std::span<const point> interior) {
                auto fixed = pf::directed_path<point_om_omt>();
                fixed.nodes
                    .insert(fixed.nodes.end(), path.nodes.begin(), path.nodes.begin() + first);
                for (std::size_t i = 0; i + 1 < interior.size(); ++i) {
                    fixed.nodes.emplace_back(
                        local(interior[i]).xy(), direction(interior[i + 1] - interior[i]));
                }
                fixed.nodes.insert(fixed.nodes.end(), path.nodes.begin() + last, path.nodes.end());
                return fixed;
            };
            const auto arrival = enters && movable ? line[first] - line[first - 1] : point{};
            if (movable) {
                // The regional plan is independent of construction order. Reuse actual
                // pavement here, including roads that had to move during local repair.
                const auto shared = regional_roads::share_parallel_path(
                    line.subspan(first, last - first + 1), arrival,
                    [&](point a, point b) { return physical_link(local(a), local(b)); },
                    [&](point a, point b, bool turn) {
                        if (std::ranges::contains(line.first(first), b)
                            || std::ranges::contains(line.last(tail), b)) {
                            return -1;
                        }
                        return step_cost(a, b, turn);
                    },
                    &metrics.expansions);
                if (!shared.empty() && build(with_interior(shared))) { return; }
            }
            if (build(path)) { return; }

            if (movable) {
                const auto from = line[first];
                const auto to = line[last];
                for (int width : {4, inland_depth}) {
                    auto ribbon = std::bitset<OMAPX * OMAPY>();
                    for (const auto p : line.subspan(first, last - first + 1)) {
                        const auto center = p - bounds.min;
                        for (int y = std::max(1, center.y - width);
                             y <= std::min(OMAPY - 2, center.y + width); ++y) {
                            for (int x = std::max(1, center.x - width);
                                 x <= std::min(OMAPX - 2, center.x + width); ++x) {
                                ribbon.set(surface_index({x, y}));
                            }
                        }
                    }
                    ++metrics.routing_attempts;
                    const auto repaired = regional_roads::repair_path(
                        from, to, arrival,
                        [&](point a, point b, bool turn) {
                            const auto next = local(b);
                            return inbounds(next, 1) && ribbon.test(surface_index(next.xy()))
                                     ? step_cost(a, b, turn)
                                     : -1;
                        },
                        &metrics.expansions);
                    if (repaired.size() >= 2 && build(with_interior(repaired))) { return; }
                }
            }
            ++metrics.routes_unresolved;
            DebugLog(DL::Warn, DC::MapGen)
                << "Unresolved destination road " << route->first.to_string() << " to "
                << route->last.to_string() << " in " << loc.to_string() << " from "
                << start.to_string() << " to " << end.to_string() << ": " << failure << " at "
                << obstruction.to_string() << " (" << ter({obstruction, 0}).id().str() << ")";
        });
    }
    if (road_network::observe_regional_roads) {
        metrics.milliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        road_network::observe_regional_roads(*this, "destination_construction", metrics);
    }

    if (std::ranges::any_of(cities, [&](const city& town) { return !is_island_town(town.pos); })) {
        regional_plan::phase_timer repair_timer;
        const auto repair_started = std::chrono::steady_clock::now();
        auto repairs = road_network::regional_road_metrics{};
        // The regional plan fixes both sides of each crossing. A town can
        // join one of these components through physical links, including bridges.
        auto connected_roads = road_network::roads_from_exits(*this);
        std::bitset<OMAPX * OMAPY> connected;
        for (const auto p : connected_roads) { connected.set(surface_index(p)); }
        const auto has_access = [&](point_om_omt p) { return connected.test(surface_index(p)); };
        const auto needs_access = [&](const city& town) {
            return !is_island_town(town.pos) && !has_access(town.pos);
        };
        if (std::ranges::any_of(cities, needs_access)) {
            const auto repair_rng = scoped_rng(
                overmap_generation::sample(seed, {loc.x(), loc.y()}));
            const auto repair_cache = overmap_connection::scoped_subtype_cache();
            // Edge contracts, existing elevated spans and reserved properties
            // are immutable during the local repair.
            const auto fixed_approaches = reserve_road_approaches(routes, bounds);
            std::vector<std::pair<tripoint_om_omt, oter_id>> fixed_terrain;
            for (const auto p : fixed_approaches) { fixed_terrain.emplace_back(p, ter(p)); }
            const auto usable = [&](tripoint_om_omt p) {
                return inbounds(p, 1) && allowed(p) && !fixed_approaches.contains(p)
                    && ter(p + tripoint_above) == get_default_terrain(1);
            };
            const auto connect = [&](point_om_omt start, int reach, int max_contacts) {
                if (has_access(start)) { return true; }
                if (!usable({start, 0}) || !road.can_start_at(ter({start, 0}))) { return false; }
                std::vector<point_om_omt> contacts;
                for (const auto p : connected_roads) {
                    if (manhattan_dist(start, p) <= reach && usable({p, 0}) && road.has(ter({p, 0}))
                        && ter({p, 0})->is_linear()) {
                        contacts.push_back(p);
                    }
                }
                std::ranges::sort(contacts, {}, [start](auto p) {
                    return std::pair{manhattan_dist(start, p), p};
                });
                std::vector<point_om_omt> attempted;
                for (const auto target : contacts) {
                    if (std::ranges::any_of(attempted, [&](auto p) {
                            return manhattan_dist(p, target) < 4;
                        })) {
                        continue;
                    }
                    attempted.push_back(target);
                    const auto route_rng = scoped_rng(overmap_generation::sample(
                        overmap_generation::sample(seed, {start.x(), start.y()}),
                        {target.x(), target.y()}));
                    const auto cache = overmap_connection::scoped_subtype_cache();
                    const auto permitted = [&](tripoint_om_omt p) {
                        return usable(p)
                            && manhattan_dist(start, p.xy()) + manhattan_dist(p.xy(), target)
                                   <= reach;
                    };
                    ++repairs.routing_attempts;
                    const auto path = lay_out_connection(road, start, target, 0, false, permitted);
                    std::set<tripoint_om_omt> reached;
                    if (path.nodes.size() >= 2 && commit_city_access([&] {
                            if (!build_connection(road, path, 0)
                                || !std::ranges::all_of(fixed_terrain, [&](const auto& entry) {
                                       return ter(entry.first) == entry.second;
                                   })) {
                                return false;
                            }
                            reached = road_network::reachable(*this, {start, 0});
                            return reached.contains({target, 0});
                        })) {
                        classify_road_path(path, road_network::road_class::collector);
                        repairs.tiles_built += static_cast<int>(path.nodes.size());
                        ++repairs.routes_built;
                        for (const auto p : reached) {
                            if (p.z() == 0 && !has_access(p.xy())) {
                                connected.set(surface_index(p.xy()));
                                connected_roads.push_back(p.xy());
                            }
                        }
                        return true;
                    }
                    if (std::ssize(attempted) == max_contacts) { break; }
                }
                return false;
            };

            // Relocation is replayed from the unchanged town proposals and
            // road plan. It never changes an endpoint in a neighboring overmap.
            const auto move_to_road = [&](city& town, int reach) {
                std::vector<point_om_omt> candidates;
                for (const auto p : connected_roads) {
                    if (manhattan_dist(town.pos, p) <= reach && usable({p, 0})
                        && road.has(ter({p, 0})) && ter({p, 0})->is_linear()) {
                        candidates.push_back(p);
                    }
                }
                std::ranges::sort(candidates, {}, [&](auto p) {
                    return std::pair{manhattan_dist(town.pos, p), p};
                });
                const auto suitable = [&](point_om_omt center) {
                    city proposal = town;
                    proposal.pos = center;
                    const auto footprint = citygen::development_footprint(proposal, loc);
                    const auto area = footprint.bounds();
                    // Stay beyond the maximum town gap from every border.
                    // Neighboring town proposals can therefore stay frozen.
                    constexpr int border_gap = 10;
                    if (!inbounds(area.p_min, border_gap)
                        || !inbounds(area.p_max - point{1, 1}, border_gap)) {
                        return false;
                    }
                    if (std::ranges::any_of(cities, [&](const city& other) {
                            return &other != &town
                                && footprint.within_gap(
                                    citygen::development_footprint(other, loc),
                                    settlement_gap(town, other));
                        })) {
                        return false;
                    }
                    for (const auto p :
                         point_range<point_om_omt>(area.p_min, area.p_max - point{1, 1})) {
                        if (footprint.contains(p)
                            && (!allowed({p, 0}) || fixed_approaches.contains({p, 0}))) {
                            return false;
                        }
                    }
                    return true;
                };
                const auto nearest = std::ranges::find_if(candidates, suitable);
                if (nearest == candidates.end()) { return false; }
                DebugLog(DL::Info, DC::MapGen)
                    << "Relocated settlement in " << loc.to_string() << " from "
                    << town.pos.to_string() << " to " << nearest->to_string();
                town.pos = *nearest;
                ++repairs.settlements_relocated;
                return true;
            };
            for (auto& town : cities) {
                if (!needs_access(town)) { continue; }
                ++repairs.candidates;
                if (connect(town.pos, 24, 4) || move_to_road(town, 12)) { continue; }
                // Reuse other regional corridors inside this overmap before
                // rejecting a town. Shared crossings and neighboring areas
                // are unchanged by this wider attempt.
                if (!connect(town.pos, 56, 8)) { move_to_road(town, 24); }
            }
            std::erase_if(cities, [&](const city& town) {
                if (!needs_access(town)) { return false; }
                ++repairs.settlements_omitted;
                DebugLog(DL::Warn, DC::MapGen)
                    << "Omitted settlement with no regional road access in " << loc.to_string()
                    << " at " << town.pos.to_string();
                return true;
            });
        }
        repair_timer.mark("settlement_access");
        if (road_network::observe_regional_roads) {
            repairs.milliseconds =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - repair_started)
                    .count();
            road_network::observe_regional_roads(*this, "settlement_access", repairs);
        }
    }
}

static void elevate_bridges(
    overmap& om, const std::vector<point_om_omt>& bridge_points,
    const std::string& bridge_overpass_id, const std::string& bridge_under_id,
    const std::string& bridgehead_ground_id, const std::string& bridgehead_ramp_id,
    const std::string& bridge_center_id, const std::string& bridge_flat_ew_id,
    const std::string& bridge_flat_ns_id) {
    // Check bridgeheads and 1-tile-long bridges
    std::vector<std::pair<point_om_omt, om_direction::type>> bridgehead_points;
    std::set<point_om_omt> flatten_points;
    std::pair<point_om_omt, om_direction::type> center_point;
    int spot = 0;
    const int len = std::size(bridge_points);
    for (const point_om_omt& bp : bridge_points) {
        tripoint_om_omt bp_om(bp, 0);

        const oter_id& ot_here = om.ter(bp_om);
        const std::string& type_here = ot_here->get_type_id().str();
        const om_direction::type dir = oter_get_rotation_dir(ot_here);
        if (dir == om_direction::type::invalid) {
            // Shouldn't happen
            debugmsg("Potential bridgehead %s at %s has invalid rotation.", ot_here.id(),
                     bp_om.to_string());
            continue;
        }
        point vec = om_direction::displace(dir);
        const bool is_bridge_fwd = is_ot_match(type_here, om.ter(bp_om + vec), ot_match_type::type);
        const bool is_bridge_bck = is_ot_match(type_here, om.ter(bp_om - vec), ot_match_type::type);

        if (is_bridge_fwd ^ is_bridge_bck) {
            om_direction::type ramp_facing = is_bridge_fwd ? om_direction::opposite(dir) : dir;
            bridgehead_points.emplace_back(bp, ramp_facing);
        } else if (!is_bridge_fwd && !is_bridge_bck) {
            flatten_points.emplace(bp);
        } else if ((len / 2 == spot)) {
            center_point = {bp, dir};
        }
        spot++;
    }
    // Flatten 1-tile-long bridges
    for (const point_om_omt& bp : flatten_points) {
        tripoint_om_omt p(bp, 0);
        om_direction::type rot = oter_get_rotation_dir(om.ter(p));
        if (rot == om_direction::type::east || rot == om_direction::type::west) {
            om.ter_set(p, oter_id(bridge_flat_ew_id));
        } else {
            om.ter_set(p, oter_id(bridge_flat_ns_id));
        }
    }
    // Put bridge points
    for (const point_om_omt& bp : bridge_points) {
        if (flatten_points.contains(bp)) { continue; }
        tripoint_om_omt p(bp, 0);
        const std::string& rot_sfx = oter_get_rotation_string(om.ter(p));
        om.ter_set(p + tripoint_above, oter_id(bridge_overpass_id + rot_sfx));
        om.ter_set(p, oter_id(bridge_under_id + rot_sfx));
    }
    // Put bridgeheads
    for (const std::pair<point_om_omt, om_direction::type>& bhp : bridgehead_points) {
        tripoint_om_omt p(bhp.first, 0);
        const std::string& dir_suffix = om_direction::all_suffixes[static_cast<int>(bhp.second)];
        om.ter_set(p, oter_id(bridgehead_ground_id + dir_suffix));
        om.ter_set(p + tripoint_above, oter_id(bridgehead_ramp_id + dir_suffix));
    }
    if (!bridge_center_id.empty()) {
        tripoint_om_omt p(center_point.first, 0);
        om.ter_set(p, oter_id(bridge_center_id
                              + om_direction::all_suffixes[static_cast<int>(center_point.second)]));
    }
}

auto overmap::find_terrain(const std::string& term, int zlevel) -> std::vector<point_abs_omt> {
    std::vector<point_abs_omt> found;
    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            tripoint_om_omt p(x, y, zlevel);
            if (seen(p) && lcmatch(ter(p)->get_name(), term)) {
                found.push_back(project_combine(pos(), p.xy()));
            }
        }
    }
    return found;
}

auto overmap::get_nearest_city(const tripoint_om_omt& p) const -> const city& {
    int distance = 999;
    const city* res = nullptr;
    for (const auto& elem : cities) {
        const int dist = elem.get_distance_from(p);
        if (dist < distance) {
            distance = dist;
            res = &elem;
        }
    }
    if (res != nullptr) { return *res; }
    static city invalid_city;
    return invalid_city;
}

auto overmap::find_random_omt(const std::pair<std::string, ot_match_type>& target) const
    -> tripoint_om_omt {
    std::vector<tripoint_om_omt> valid;
    for (int i = 0; i < OMAPX; i++) {
        for (int j = 0; j < OMAPY; j++) {
            for (int k = -OVERMAP_DEPTH; k <= OVERMAP_HEIGHT; k++) {
                tripoint_om_omt p(i, j, k);
                if (is_ot_match(target.first, ter(p), target.second)) { valid.push_back(p); }
            }
        }
    }
    return random_entry(valid, tripoint_om_omt(tripoint_min));
}

void overmap::process_mongroups() {
    for (auto it = zg.begin(); it != zg.end();) {
        mongroup& mg = it->second;
        if (mg.dying) {
            mg.population = (mg.population * 4) / 5;
            mg.radius = (mg.radius * 9) / 10;
        }
        if (mg.empty()) {
            zg.erase(it++);
        } else {
            ++it;
        }
    }
}

void overmap::clear_mon_groups() { zg.clear(); }

void overmap::clear_overmap_special_placements() { overmap_special_placements.clear(); }
void overmap::clear_cities() {
    cities.clear();
    neighborhoods_.clear();
    generated_neighborhood_tiles_.clear();
}
void overmap::clear_connections_out() { connections_out.clear(); }

static std::map<std::string, std::string> oter_id_migrations;

void overmap::load_oter_id_migration(const JsonObject& jo) {
    const bool old_directions = jo.get_bool("old_directions", false);
    const bool new_directions = jo.get_bool("new_directions", false);

    for (const JsonMember& kv : jo.get_object("oter_ids")) {
        if (old_directions) {
            for (const std::string& suffix : om_direction::all_suffixes) {
                oter_id_migrations.emplace(
                    kv.name() + suffix,
                    new_directions ? kv.get_string() + suffix : kv.get_string());
            }
        } else {
            oter_id_migrations.emplace(kv.name(), kv.get_string());
        }
    }
}

void overmap::reset_oter_id_migrations() { oter_id_migrations.clear(); }

auto overmap::is_oter_id_obsolete(const std::string& oterid) -> bool {
    return oter_id_migrations.contains(oterid);
}

void overmap::migrate_oter_ids(const std::unordered_map<tripoint_om_omt, std::string>& points) {
    for (const auto& [pos, old_id] : points) {
        const oter_str_id new_id = oter_str_id(oter_id_migrations.at(old_id));
        const tripoint_abs_sm pos_abs = project_to<coords::sm>(project_combine(this->pos(), pos));

        if (new_id.is_valid()) {
            DebugLog(DL::Warn, DC::Map)
                << "migrated oter_id '" << old_id << "' at " << pos_abs << " to '" << new_id.str()
                << "'";

            ter_set(pos, new_id);
        } else {
            debugmsg("oter_id migration defined from '%s' to invalid ter_id '%s'", old_id,
                     new_id.str());
        }
    }
}

void overmap::place_special_forced(
    const overmap_special_id& special_id, const tripoint_om_omt& p, om_direction::type dir) {
    static city invalid_city;
    place_special(*special_id, p, dir, invalid_city, false, true);
}

void overmap::move_nemesis() {
    // Keep moved groups out of the iteration.
    decltype(zg) tmpzg;
    for (std::multimap<tripoint_om_sm, mongroup>::iterator it = zg.begin(); it != zg.end();) {
        mongroup& mg = it->second;
        if (!mg.is_nemesis()) {
            ++it;
            continue;
        }

        // Decrease movement chance according to the terrain we're currently on.
        auto local_pos = project_remain<coords::om>(mg.abs_pos).remainder_tripoint;
        const oter_id& walked_into = ter(project_to<coords::omt>(local_pos));
        int movement_chance = 1;
        if (walked_into == ot_forest || walked_into == ot_forest_water) {
            movement_chance = 3;
        } else if (walked_into == ot_forest_thick) {
            movement_chance = 6;
        } else if (walked_into == ot_river_center) {
            movement_chance = 10;
        }

        if (one_in(movement_chance) && rng(0, 200) < mg.avg_speed()) {
            if (mg.abs_pos.x() > mg.nemesis_target.x()) { mg.abs_pos.x()--; }
            if (mg.abs_pos.x() < mg.nemesis_target.x()) { mg.abs_pos.x()++; }
            if (mg.abs_pos.y() > mg.nemesis_target.y()) { mg.abs_pos.y()--; }
            if (mg.abs_pos.y() < mg.nemesis_target.y()) { mg.abs_pos.y()++; }

            if (project_to<coords::om>(mg.abs_pos) == project_to<coords::om>(mg.nemesis_target)) {
                point_abs_om omp;
                tripoint_om_sm local_sm;
                std::tie(omp, local_sm) = project_remain<coords::om>(mg.abs_pos);

                local_pos.y() = local_sm.y();
                local_pos.x() = local_sm.x();

                // Erase the group at its old location, add the group with the new location
                tmpzg.insert(std::pair<tripoint_om_sm, mongroup>(local_pos, mg));
                zg.erase(it++);
                break;
            }
        } else {
            break;
        }
        break;
    }
    // and now back into the monster group map.
    zg.insert(tmpzg.begin(), tmpzg.end());
}

auto overmap::remove_nemesis() -> bool {
    for (std::multimap<tripoint_om_sm, mongroup>::iterator it = zg.begin(); it != zg.end();) {
        mongroup& mg = it->second;
        if (mg.is_nemesis()) {
            zg.erase(it++);
            return true;
        }
        ++it;
    }
    return false;
}

void overmap::signal_nemesis(const tripoint_abs_sm& p_abs_sm) {
    for (std::pair<const tripoint_om_sm, mongroup>& elem : zg) {
        mongroup& mg = elem.second;

        if (mg.is_nemesis()) {
            mg.set_target(p_abs_sm);
            mg.set_nemesis_target(p_abs_sm);
        }
    }
}

void overmap::place_forest_trails() {
    const forest_trail_settings& forest_trail = get_mapgen_settings().forest_trail;
    std::unordered_set<point_om_omt> visited;

    const auto is_forest = [&](const point_om_omt& p) {
        if (!inbounds(p, 1)) { return false; }
        const auto current_terrain = ter(tripoint_om_omt(p, 0));
        return current_terrain == "forest" || current_terrain == "forest_thick"
            || current_terrain == "forest_water";
    };

    for (int i = 0; i < OMAPX; i++) {
        for (int j = 0; j < OMAPY; j++) {
            tripoint_om_omt seed_point(i, j, 0);

            oter_id oter = ter(seed_point);
            if (!is_ot_match("forest", oter, ot_match_type::prefix)) { continue; }

            // If we've already visited this point, we don't need to
            // process it since it's already part of another forest.
            if (visited.contains(seed_point.xy())) { continue; }

            // Get the contiguous forest from this point.
            std::vector<point_om_omt> forest_points =
                ff::point_flood_fill_4_connected(seed_point.xy(), visited, is_forest);

            // If we don't have enough points to build a trail, move on.
            if (forest_points.empty()
                || forest_points.size() < static_cast<std::vector<point>::size_type>(
                       forest_trail.minimum_forest_size)) {
                continue;
            }

            // If we don't rng a forest based on our settings, move on.
            if (!one_in(forest_trail.chance)) { continue; }

            // Get the north and south most points in the forest.
            auto north_south_most = std::minmax_element(
                forest_points.begin(), forest_points.end(),
                [](const point_om_omt& lhs, const point_om_omt& rhs) { return lhs.y() < rhs.y(); });

            // Get the west and east most points in the forest.
            auto west_east_most = std::minmax_element(
                forest_points.begin(), forest_points.end(),
                [](const point_om_omt& lhs, const point_om_omt& rhs) { return lhs.x() < rhs.x(); });

            // We'll use these points later as points that are guaranteed to be
            // at a boundary and will form a good foundation for the trail system.
            point_om_omt northmost = *north_south_most.first;
            point_om_omt southmost = *north_south_most.second;
            point_om_omt westmost = *west_east_most.first;
            point_om_omt eastmost = *west_east_most.second;

            // Do a simplistic calculation of the center of the forest (rather than
            // calculating the actual centroid--it's not that important) to have another
            // good point to form the foundation of the trail system.
            point_om_omt
                center(westmost.x() + (eastmost.x() - westmost.x()) / 2,
                       northmost.y() + (southmost.y() - northmost.y()) / 2);

            point_om_omt center_point = center;

            // Because we didn't do the centroid of a concave polygon, there's no
            // guarantee that our center point is actually within the bounds of the
            // forest. Just find the point within our set that is closest to our
            // center point and use that.
            point_om_omt actual_center_point = *std::min_element(
                forest_points.begin(), forest_points.end(),
                [&center_point](const point_om_omt& lhs, const point_om_omt& rhs) {
                    return square_dist(lhs, center_point) < square_dist(rhs, center_point);
                });

            // Figure out how many random points we'll add to our trail system, based on the forest
            // size and our configuration.
            int max_random_points =
                forest_trail.random_point_min
                + forest_points.size() / forest_trail.random_point_size_scalar;
            max_random_points = std::min(max_random_points, forest_trail.random_point_max);

            // Start with the center...
            std::vector<point_om_omt> chosen_points = {actual_center_point};

            // ...and then add our random points.
            int random_point_count = 0;
            shuffle_overmap(forest_points.begin(), forest_points.end());
            for (auto& random_point : forest_points) {
                if (random_point_count >= max_random_points) { break; }
                random_point_count++;
                chosen_points.emplace_back(random_point);
            }

            // Add our north/south/west/east-most points based on our configuration.
            if (one_in(forest_trail.border_point_chance)) { chosen_points.emplace_back(northmost); }
            if (one_in(forest_trail.border_point_chance)) { chosen_points.emplace_back(southmost); }
            if (one_in(forest_trail.border_point_chance)) { chosen_points.emplace_back(westmost); }
            if (one_in(forest_trail.border_point_chance)) { chosen_points.emplace_back(eastmost); }

            // Finally, connect all the points and make a forest trail out of them.
            const overmap_connection_id forest_trail("forest_trail");
            connect_closest_points(chosen_points, 0, *forest_trail);
        }
    }
}

void overmap::place_forest_trailheads(int city_size) {
    const auto& trail = get_mapgen_settings().forest_trail;
    // No trailheads if there are no cities.
    if (city_size <= 0) { return; }

    // Trailheads may be placed if all of the following are true:
    // 1. we're at a forest_trail_end_north/south/west/east,
    // 2. we're within trailhead_road_distance from an existing road
    // 3. rng rolls a success for our trailhead_chance from the configuration
    // 4. the trailhead special we've picked can be placed in the selected location

    const auto trailhead_close_to_road = [&](const tripoint_om_omt& trailhead) {
        bool close = false;
        for (const tripoint_om_omt& nearby_point :
             closest_points_first(trailhead, trail.trailhead_road_distance)) {
            if (check_ot("road", ot_match_type::contains, nearby_point)) { close = true; }
        }
        return close;
    };

    const auto try_place_trailhead_special =
        [&](const tripoint_om_omt& trail_end, const om_direction::type& dir) {
            const tripoint_om_omt potential_trailhead = trail_end + om_direction::displace(dir, 1);
            overmap_special_id trailhead = trail.trailheads.pick();
            if (one_in(trail.trailhead_chance) && trailhead_close_to_road(potential_trailhead)
                && can_place_special(*trailhead, potential_trailhead, dir, false)) {
                const city& nearest_city = get_nearest_city(potential_trailhead);
                place_special(*trailhead, potential_trailhead, dir, nearest_city, false, false);
            }
        };

    for (int i = 2; i < OMAPX - 2; i++) {
        for (int j = 2; j < OMAPY - 2; j++) {
            const tripoint_om_omt p(i, j, 0);
            oter_id oter = ter(p);
            if (is_ot_match("forest_trail_end", oter, ot_match_type::prefix)) {
                try_place_trailhead_special(p, oter->get_dir());
            }
        }
    }
}

void overmap::place_forests(unsigned int world_seed) {
    const auto& forest_settings = get_mapgen_settings().overmap_forest;
    const oter_id default_oter_id(get_mapgen_settings().default_oter);
    const oter_id forest("forest");
    const oter_id forest_thick("forest_thick");

    const om_noise::om_noise_layer_forest f(global_base_point(), world_seed);

    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            const tripoint_om_omt p(x, y, 0);
            const oter_id& oter = ter(p);

            // At this point in the process, we only want to consider converting the terrain into
            // a forest if it's currently the default terrain type (e.g. a field).
            if (oter != default_oter_id) { continue; }

            const float n = f.noise_at(p.xy());

            // If the noise here meets our threshold, turn it into a forest.
            if (n > forest_settings.noise_threshold_forest_thick) {
                ter_set(p, forest_thick);
            } else if (n > forest_settings.noise_threshold_forest) {
                ter_set(p, forest);
            }
        }
    }
}

namespace {
template <typename Read, typename Write, typename River, typename Depth>
void paint_lakes(
    const overmap_lake_settings& lake, point_abs_omt base, unsigned int seed, const Read& read,
    const Write& write, const River& river, const Depth& depth) {
    const om_noise::om_noise_layer_lake f(base, seed);
    const auto inbounds = [](point_om_omt p) { return overmap::inbounds(p); };

    auto samples = std::vector<std::int8_t>(OMAPX * OMAPY, -1);
    const auto is_lake = [&](const point_om_omt& p) {
        if (!inbounds(p)) { return f.above(p, lake.noise_threshold_lake); }
        auto& sample = samples[surface_index(p)];
        if (sample < 0) { sample = f.above(p, lake.noise_threshold_lake); }
        return sample != 0;
    };

    const oter_id lake_surface("lake_surface");
    const oter_id lake_shore("lake_shore");

    std::unordered_set<point_om_omt> visited;
    auto origins = std::vector<point_om_omt>();

    // An accepted lake must hit a surveyed line or a border: the holes between the lines
    // are smaller than the minimum lake, and a lake extending outside must cross a border.
    const auto minimum = std::max(1, lake.lake_size_min);
    const auto origin_order = [](point_om_omt p) { return std::pair{p.x(), p.y()}; };
    survey_lake_origins(minimum, [&](point_om_omt p) {
        if (!visited.contains(p) && is_lake(p)) {
            const auto component = ff::point_flood_fill_4_connected(p, visited, is_lake);
            if (component.size() >= static_cast<std::size_t>(minimum)) {
                auto first = p;
                for (const auto at : component) {
                    if (inbounds(at) && origin_order(at) < origin_order(first)) { first = at; }
                }
                origins.push_back(first);
            }
        }
        return false;
    });

    // Preserve the original x-major origin and flood order, including lake outlet tie-breaks.
    std::ranges::sort(origins, {}, origin_order);
    visited.clear();
    for (const auto seed_point : origins) {
        const auto lake_points = ff::point_flood_fill_4_connected(seed_point, visited, is_lake);
        const auto lake_set =
            std::unordered_set<point_om_omt>(lake_points.begin(), lake_points.end());

        // Iterate through all of our lake points, rejecting the ones that are out of bounds.
        // Rivers count as part of the lake for shore detection. Check only neighbors
        // outside the lake set, since painting the lake won't change their terrain.
        for (auto& p : lake_points) {
            if (!inbounds(p)) { continue; }

            bool shore = false;
            for (int ni = -1; ni <= 1 && !shore; ni++) {
                for (int nj = -1; nj <= 1 && !shore; nj++) {
                    const point_om_omt n = p + point(ni, nj);
                    if (!lake_set.contains(n) && !(inbounds(n) && read(n)->is_river())) {
                        shore = true;
                    }
                }
            }

            write(p, shore ? lake_shore : lake_surface);
            depth(p, shore);
        }

        // We're going to attempt to connect some points on this lake to the nearest river.
        const auto connect_lake_to_closest_river = [&](const point_om_omt& lake_connection_point) {
            int closest_distance = -1;
            point_om_omt closest_point;
            for (int x = 0; x < OMAPX; x++) {
                for (int y = 0; y < OMAPY; y++) {
                    const auto p = point_om_omt{x, y};
                    if (!read(p)->is_river()) { continue; }
                    const int distance = square_dist(lake_connection_point, p);
                    if (distance < closest_distance || closest_distance < 0) {
                        closest_point = p;
                        closest_distance = distance;
                    }
                }
            }

            if (closest_distance > 0) { river(closest_point, lake_connection_point); }
        };

        // Get the north and south most points in our lake.
        auto north_south_most = std::minmax_element(
            lake_points.begin(), lake_points.end(),
            [](const point_om_omt& lhs, const point_om_omt& rhs) { return lhs.y() < rhs.y(); });

        point_om_omt northmost = *north_south_most.first;
        point_om_omt southmost = *north_south_most.second;

        // It's possible that our northmost/southmost points in the lake are not on this
        // overmap, because our lake may extend across multiple overmaps.
        if (inbounds(northmost)) { connect_lake_to_closest_river(northmost); }

        if (inbounds(southmost)) { connect_lake_to_closest_river(southmost); }
    }
}

template <typename Write, typename River>
void paint_rivers(
    double scale, const std::array<std::optional<point_om_omt>, 4>& crossings, const Write& write,
    const River& river) {
    if (scale == 0.0) { return; }
    const auto width = static_cast<int>(std::max(1.0, scale));
    const auto inward = std::array{point_south, point_west, point_north, point_east};
    const auto river_center = oter_id("river_center");
    auto inland = std::array<std::optional<point_om_omt>, 4>{};
    for (std::size_t side = 0; side < crossings.size(); ++side) {
        if (!crossings[side]) { continue; }
        const auto normal = inward[side];
        const auto tangent = point{normal.y, normal.x};
        const auto inset = std::min(width, 16) + 2;
        for (auto depth = 0; depth <= inset; ++depth) {
            for (auto offset = -width; offset <= width; ++offset) {
                write(*crossings[side] + depth * normal + offset * tangent, river_center);
            }
        }
        inland[side] = *crossings[side] + inset * normal;
    }

    const auto source = inland[0] ? inland[0] : inland[3];
    if (!source) { return; }
    for (const auto side : {1, 2}) {
        if (inland[side]) { river(*source, *inland[side]); }
    }
    if (!inland[1] && !inland[2]) { river(*source, point_om_omt{OMAPX / 2, OMAPY / 2}); }
}
} // namespace

void overmap::place_lakes(unsigned int world_seed) {
    const auto& config = get_mapgen_settings();
    const auto& lake = config.overmap_lake;
    const oter_id underwater_shore("lake_underwater_shore");
    const oter_id water_cube("lake_water_cube");
    const oter_id lake_bed("lake_bed");
    paint_lakes(
        lake, global_base_point(), world_seed, [&](point_om_omt p) { return ter({p, 0}); },
        [&](point_om_omt p, oter_id id) { ter_set({p, 0}, id); },
        [&](point_om_omt from, point_om_omt to) {
            if (cities.empty()) {
                place_river(from, to);
                return;
            }
            // Stage the optional outlet so we never leave a cut channel or flood a town.
            auto outlet = std::vector<std::pair<point_om_omt, oter_id>>();
            paint_river(
                config.river_scale, from, to, [&](point_om_omt p) { return ter({p, 0}); },
                [&](point_om_omt p, oter_id id) { outlet.emplace_back(p, id); });
            if (std::ranges::any_of(cities, [&](const city& town) {
                    return std::ranges::
                               find(outlet, town.pos, &std::pair<point_om_omt, oter_id>::first)
                        != outlet.end();
                })) {
                return;
            }
            for (const auto& [p, id] : outlet) { ter_set({p, 0}, id); }
        },
        [&](point_om_omt p, bool shore) {
            for (int z = -1; z > lake.lake_depth; --z) {
                ter_set({p, z}, shore ? underwater_shore : water_cube);
            }
            if (!shore || lake.lake_depth <= -1) {
                ter_set({p, lake.lake_depth}, shore ? underwater_shore : lake_bed);
            }
        });
}

void overmap::place_rivers(const std::array<std::optional<point_om_omt>, 4>& crossings) {
    paint_rivers(
        get_mapgen_settings().river_scale, crossings,
        [&](point_om_omt p, oter_id id) { ter_set({p, 0}, id); },
        [&](point_om_omt from, point_om_omt to) { place_river(from, to); });
}

auto overmap::place_lake_columns() -> void {
    const auto& surface_column = get_mapgen_settings().overmap_lake.lake_surface_column_oters;
    const auto& shore_column = get_mapgen_settings().overmap_lake.lake_shore_column_oters;
    if (surface_column.empty() && shore_column.empty()) { return; }

    const auto place_column =
        [this](const tripoint_om_omt& surface, const std::vector<oter_str_id>& column) {
            using namespace std::views;

            for (const auto offset : iota(0, static_cast<int>(column.size()))) {
                const auto z = -offset - 1;
                if (z < -OVERMAP_DEPTH) { break; }

                const auto column_pos = tripoint_om_omt(surface.xy(), z);
                const auto target = oter_id(column[offset]);
                if (target.is_valid() && !is_unique_site_reserved(column_pos)
                    && ter(column_pos) == get_default_terrain(z)) {
                    ter_set(column_pos, target);
                }
            }
        };

    using namespace std::views;
    for (const auto x : iota(0, OMAPX)) {
        for (const auto y : iota(0, OMAPY)) {
            const auto surface = tripoint_om_omt(x, y, 0);
            const auto& surface_oter = ter(surface);
            if (surface_oter->is_lake()) {
                place_column(surface, surface_column);
            } else if (surface_oter->is_lake_shore()) {
                place_column(surface, shore_column);
            }
        }
    }
}

void overmap::place_swamps(unsigned int world_seed) {
    const auto& forest = get_mapgen_settings().overmap_forest;
    // Buffer our river terrains by a variable radius and increment a counter for the location each
    // time it's included in a buffer. It's a floodplain that we'll then intersect later with some
    // noise to adjust how frequently it occurs.
    std::vector<std::vector<int>> floodplain(OMAPX, std::vector<int>(OMAPY, 0));
    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            const tripoint_om_omt pos(x, y, 0);
            if (is_ot_match("river", ter(pos), ot_match_type::contains)) {
                const auto radius =
                    rng(forest.river_floodplain_buffer_distance_min,
                        forest.river_floodplain_buffer_distance_max);
                for (const auto& p : closest_points_generator(pos.xy(), radius)) {
                    if (!inbounds(p)) { continue; }
                    floodplain[p.x()][p.y()] += 1;
                }
            }
        }
    }

    const oter_id forest_water("forest_water");

    // Get a layer of noise to use in conjunction with our river buffered floodplain.
    const om_noise::om_noise_layer_floodplain f(global_base_point(), world_seed);

    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            const tripoint_om_omt pos(x, y, 0);
            // If this location isn't a forest, there's nothing to do here. We'll only grow swamps
            // in existing forest terrain.
            if (!is_ot_match("forest", ter(pos), ot_match_type::contains)) { continue; }

            // If this was a part of our buffered floodplain, and the noise here meets the
            // threshold, and the one_in rng triggers, then we should flood this location and make
            // it a swamp.
            const auto noise = f.noise_at(pos.xy());
            const bool should_flood =
                floodplain[x][y] > 0 && !one_in(floodplain[x][y])
                && noise > forest.noise_threshold_swamp_adjacent_water;

            // If this location meets our isolated swamp threshold, regardless of floodplain values,
            // we'll make it into a swamp.
            const bool should_isolated_swamp = noise > forest.noise_threshold_swamp_isolated;
            if (should_flood || should_isolated_swamp) { ter_set(pos, forest_water); }
        }
    }
}

namespace {
template <typename Read, typename Write>
void paint_river(
    double scale, point_om_omt pa, point_om_omt pb, const Read& read, const Write& write) {
    const oter_id river_center("river_center");
    int river_chance = static_cast<int>(std::max(1.0, 1.0 / scale));
    int river_scale = static_cast<int>(std::max(1.0, scale));
    point_om_omt p2(pa);
    do {
        p2.x() += rng(-1, 1);
        p2.y() += rng(-1, 1);
        if (p2.x() < 0) { p2.x() = 0; }
        if (p2.x() > OMAPX - 1) { p2.x() = OMAPX - 1; }
        if (p2.y() < 0) { p2.y() = 0; }
        if (p2.y() > OMAPY - 1) { p2.y() = OMAPY - 1; }
        for (int i = -1 * river_scale; i <= 1 * river_scale; i++) {
            for (int j = -1 * river_scale; j <= 1 * river_scale; j++) {
                const auto p = p2 + point(j, i);
                if (overmap::inbounds(p, 1)) {
                    if (!read(p)->is_lake() && one_in(river_chance)) { write(p, river_center); }
                }
            }
        }
        if (pb.x() > p2.x()
            && (rng(0, static_cast<int>(OMAPX * 1.2) - 1) < pb.x() - p2.x()
                || (rng(0, static_cast<int>(OMAPX * 0.2) - 1) > pb.x() - p2.x()
                    && rng(0, static_cast<int>(OMAPY * 0.2) - 1) > std::abs(pb.y() - p2.y())))) {
            p2.x()++;
        }
        if (pb.x() < p2.x()
            && (rng(0, static_cast<int>(OMAPX * 1.2) - 1) < p2.x() - pb.x()
                || (rng(0, static_cast<int>(OMAPX * 0.2) - 1) > p2.x() - pb.x()
                    && rng(0, static_cast<int>(OMAPY * 0.2) - 1) > std::abs(pb.y() - p2.y())))) {
            p2.x()--;
        }
        if (pb.y() > p2.y()
            && (rng(0, static_cast<int>(OMAPY * 1.2) - 1) < pb.y() - p2.y()
                || (rng(0, static_cast<int>(OMAPY * 0.2) - 1) > pb.y() - p2.y()
                    && rng(0, static_cast<int>(OMAPX * 0.2) - 1) > std::abs(p2.x() - pb.x())))) {
            p2.y()++;
        }
        if (pb.y() < p2.y()
            && (rng(0, static_cast<int>(OMAPY * 1.2) - 1) < p2.y() - pb.y()
                || (rng(0, static_cast<int>(OMAPY * 0.2) - 1) > p2.y() - pb.y()
                    && rng(0, static_cast<int>(OMAPX * 0.2) - 1) > std::abs(p2.x() - pb.x())))) {
            p2.y()--;
        }
        p2.x() += rng(-1, 1);
        p2.y() += rng(-1, 1);
        if (p2.x() < 0) { p2.x() = 0; }
        if (p2.x() > OMAPX - 1) { p2.x() = OMAPX - 2; }
        if (p2.y() < 0) { p2.y() = 0; }
        if (p2.y() > OMAPY - 1) { p2.y() = OMAPY - 1; }
        for (int i = -1 * river_scale; i <= 1 * river_scale; i++) {
            for (int j = -1 * river_scale; j <= 1 * river_scale; j++) {
                // We don't want our riverbanks touching the edge of the map for many reasons
                const auto p = p2 + point(j, i);
                if (overmap::inbounds(p, 1)) {
                    if (!read(p)->is_lake() && one_in(river_chance)) { write(p, river_center); }
                }
            }
        }
    } while (pb != p2);
}

auto settlement_gap(const city& a, const city& b) -> int {
    return std::max(a.size, b.size) >= 10 ? 10 : 6;
}

template <typename Suitable>
auto settlement_candidates(
    point_abs_om position, const mapgen_settings& baseline,
    const overmap_generation::inputs& inputs, unsigned int seed, const Suitable& suitable)
    -> std::vector<city> {
    const auto& city_spec = baseline.city_spec;
    const int op_city_size = city_spec.city_size >= 0 ? city_spec.city_size : inputs.city_size;
    if (op_city_size <= 0) { return {}; }
    const int op_city_spacing =
        city_spec.city_spacing >= 0 ? city_spec.city_spacing : inputs.city_spacing;
    const auto area_seed = overmap_generation::sample(seed, {position.x(), position.y()});
    const int slots = overmap_generation::stochastic_round(
        OMAPX * OMAPY * overmap_generation::settlement_density(op_city_size, op_city_spacing),
        overmap_generation::mix(area_seed, 0x73697465U));
    if (slots == 0) { return {}; }
    const auto& woods = baseline.overmap_forest;
    const auto forest =
        om_noise::om_noise_layer_forest(project_to<coords::omt>(position), inputs.world_seed);
    const auto forest_threshold =
        std::min(woods.noise_threshold_forest, woods.noise_threshold_forest_thick);
    auto sites = std::vector<city>();
    auto footprints = std::vector<citygen::development_footprint>();
    constexpr int max_gap = 10;
    constexpr int bucket_width = 16;
    constexpr int columns = (OMAPX + bucket_width - 1) / bucket_width;
    constexpr int rows = (OMAPY + bucket_width - 1) / bucket_width;
    auto buckets = std::array<std::vector<int>, columns * rows>();
    const auto any_bucket = [&](const auto& bounds, int pad, const auto& check) {
        for (int y = std::max(0, bounds.p_min.y() - pad) / bucket_width;
             y <= std::min(OMAPY - 1, bounds.p_max.y() - 1 + pad) / bucket_width; ++y) {
            for (int x = std::max(0, bounds.p_min.x() - pad) / bucket_width;
                 x <= std::min(OMAPX - 1, bounds.p_max.x() - 1 + pad) / bucket_width; ++x) {
                if (check(buckets[y * columns + x])) { return true; }
            }
        }
        return false;
    };
    enum class viability : std::uint8_t { unchecked, dry, unsuitable };
    auto centers = std::vector<viability>(slots > 24 ? OMAPX * OMAPY : 0);
    const auto is_suitable = [&](point_om_omt p) {
        const auto dry = [&] {
            return (woods.noise_threshold_forest <= 0 || forest.noise_at(p) <= forest_threshold)
                && suitable(p);
        };
        if (centers.empty()) { return dry(); }
        auto& cached = centers[surface_index(p)];
        if (cached == viability::unchecked) {
            cached = dry() ? viability::dry : viability::unsuitable;
        }
        return cached == viability::dry;
    };
    // Share the search budget among slots in crowded previews rather than resampling the same
    // rejected land for every town.
    const int max_center_trials = std::clamp((OMAPX * OMAPY / 2) / slots, 128, 1024);
    for (int slot = 0; slot < slots; ++slot) {
        const auto slot_seed = overmap_generation::mix(area_seed, slot);
        city town;
        {
            const auto size_rng = scoped_rng(overmap_generation::mix(slot_seed, 1));
            const int ticket = rng(0, 99);
            town.size = overmap_generation::settlement_size(
                op_city_size, ticket,
                overmap_generation::unit_sample(overmap_generation::mix(slot_seed, 3)));
        }
        const auto selection_rng = scoped_rng(overmap_generation::mix(slot_seed, 2));
        const int margin = overmap_generation::settlement_radius(town.size);
        if (margin * 2 >= std::min(OMAPX, OMAPY)) { continue; }
        for (int trial = 0; trial < max_center_trials; ++trial) {
            town.pos = {rng(margin, OMAPX - 1 - margin), rng(margin, OMAPY - 1 - margin)};
            if (!is_suitable(town.pos)) { continue; }
            const auto footprint = citygen::development_footprint(town, position);
            const auto bounds = footprint.bounds();
            if (!overmap::inbounds(bounds.p_min)
                || !overmap::inbounds(bounds.p_max - point{1, 1})) {
                continue;
            }
            if (any_bucket(bounds, 0, [&](const auto& entries) {
                    return std::ranges::any_of(entries, [&](int i) {
                        return footprint.within_gap(footprints[i], settlement_gap(sites[i], town));
                    });
                })) {
                continue;
            }
            any_bucket(bounds, max_gap, [&](auto& entries) {
                entries.push_back(static_cast<int>(sites.size()));
                return false;
            });
            sites.push_back(town);
            footprints.push_back(footprint);
            break;
        }
    }
    return sites;
}

template <typename Candidates>
auto settlement_sites(point_abs_om position, unsigned int seed, const Candidates& candidates)
    -> std::vector<city> {
    const auto rank = [&](point_abs_om area, const city& town) {
        const auto at = project_combine(area, town.pos);
        return std::pair{overmap_generation::sample(seed, {at.x(), at.y()}), at};
    };
    std::vector<city> selected;
    for (const auto& town : candidates(position)) {
        const auto footprint = citygen::development_footprint(town, position);
        const auto bounds = footprint.bounds();
        const auto priority = rank(position, town);
        bool separated = true;
        // Compare proposals, not accepted towns: a preview never recursively requests neighbors.
        for (int dy = -1; dy <= 1 && separated; ++dy) {
            if ((dy < 0 && bounds.p_min.y() >= 10) || (dy > 0 && OMAPY - bounds.p_max.y() >= 10)) {
                continue;
            }
            for (int dx = -1; dx <= 1 && separated; ++dx) {
                if ((dx == 0 && dy == 0) || (dx < 0 && bounds.p_min.x() >= 10)
                    || (dx > 0 && OMAPX - bounds.p_max.x() >= 10)) {
                    continue;
                }
                const auto neighbor = position + point{dx, dy};
                separated = std::ranges::none_of(candidates(neighbor), [&](const auto& other) {
                    return rank(neighbor, other) < priority
                        && footprint.within_gap(
                            citygen::development_footprint(other, neighbor),
                            settlement_gap(town, other));
                });
            }
        }
        if (separated) { selected.push_back(town); }
    }
    return selected;
}
} // namespace

void overmap::place_river(point_om_omt pa, point_om_omt pb) {
    paint_river(
        get_mapgen_settings().river_scale, pa, pb, [&](point_om_omt p) { return ter({p, 0}); },
        [&](point_om_omt p, oter_id id) { ter_set({p, 0}, id); });
}

auto regional_plan::survey_towns(const overmap_generation::inputs& inputs) -> town_plan {
    const auto seed = inputs.world_seed;
    const auto scoped = scoped_rng(seed);
    const auto& config = get_mapgen_settings();
    std::map<point_abs_om, std::vector<city>> proposals;
    const auto candidates = [&](point_abs_om position) -> const std::vector<city>& {
        auto [at, fresh] = proposals.try_emplace(position);
        if (fresh) {
            auto lakes =
                lake_site_query(project_to<coords::omt>(position), seed, config.overmap_lake);
            const auto rivers =
                config.river_scale == 0
                    ? std::bitset<OMAPX * OMAPY>{}
                    : trace_regional_rivers(position, seed, config);
            at->second = settlement_candidates(position, config, inputs, seed, [&](point_om_omt p) {
                return !rivers.test(surface_index(p)) && !lakes.contains(p);
            });
        }
        return at->second;
    };
    town_plan plan;
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            const auto pos = point_abs_om{x, y};
            auto& sites = plan[pos];
            for (const auto& town : settlement_sites(pos, seed, candidates)) {
                sites.emplace_back(town.pos, town.size);
            }
        }
    }
    return plan;
}

void overmap::select_cities(const overmap_generation::inputs& inputs, unsigned int seed) {
    const auto& config = get_mapgen_settings();
    const auto city_rng = scoped_rng(
        overmap_generation::mix(overmap_generation::sample(seed, {loc.x(), loc.y()}), 721));
    if (dimension_id_.is_empty() && planning_region) {
        if (const auto* towns = regional_plan::towns_at(loc)) {
            cities.clear();
            for (const auto& [center, size] : *towns) { cities.emplace_back(center, size); }
            return;
        }
    }
    std::map<point_abs_om, std::vector<city>> proposals;
    const auto candidates = [&](point_abs_om position) -> const std::vector<city>& {
        const auto [at, inserted] = proposals.try_emplace(position);
        if (inserted) {
            auto lakes = lake_site_query(
                project_to<coords::omt>(position), inputs.world_seed, config.overmap_lake);
            const auto rivers =
                position == loc || config.river_scale == 0
                    ? std::bitset<OMAPX * OMAPY>{}
                    : trace_regional_rivers(position, seed, config);
            at->second = settlement_candidates(position, config, inputs, seed, [&](point_om_omt p) {
                const bool dry =
                    position == loc
                        ? ter({p, 0}) == config.default_oter
                        : !rivers.test(surface_index(p));
                return dry && !lakes.contains(p);
            });
        }
        return at->second;
    };
    cities = settlement_sites(loc, seed, candidates);
}

void overmap::place_cities(
    unsigned int seed, citygen::occurrence_allowances& allowances,
    const std::unordered_set<tripoint_om_omt>& approaches) {
    const auto& local_road = *overmap_connection_id("local_road");
    const auto sewer_tunnel = overmap_connection_id("sewer_tunnel");
    std::vector<citygen::settlement_plan> plans;
    std::vector<std::set<point_om_omt>> layouts;
    std::vector<std::set<tripoint_om_omt>> road_components;
    const auto seed_for = [&](const city& town) {
        return overmap_generation::sample(
            overmap_generation::sample(seed, {loc.x(), loc.y()}), {town.pos.x(), town.pos.y()});
    };
    const auto component_at = [&](point_om_omt center) -> const std::set<tripoint_om_omt>& {
        const tripoint_om_omt root{center, 0};
        const auto filled = std::ranges::find_if(road_components, [&](const auto& component) {
            return component.contains(root);
        });
        return filled != road_components.end()
                 ? *filled
                 : road_components.emplace_back(road_network::reachable(*this, root));
    };
    for (const auto& town : cities) {
        auto& streets = layouts.emplace_back();
        const auto footprint = citygen::development_footprint(town, pos());
        for (const auto p : component_at(town.pos)) {
            if (p.z() == 0 && local_road.has(ter(p)) && footprint.owns(cities, p.xy())) {
                streets.insert(p.xy());
            }
        }
        if (streets.empty() && inbounds(town.pos, 1) && !unique_site_tiles.contains({town.pos, 0})
            && !overmap_special_placements.contains({town.pos, 0})) {
            // An unresolved town still gets local access, never a fabricated arterial.
            const auto fallback_rng = scoped_rng(overmap_generation::mix(seed_for(town), 1));
            const auto cache = overmap_connection::scoped_subtype_cache();
            for (const auto dir : om_direction::all) {
                const auto path = lay_out_street(local_road, town.pos, dir, 2);
                if (path.nodes.size() > 1
                    && commit_city_access([&] { return build_connection(local_road, path, 0); })) {
                    road_components.clear();
                    for (const auto& node : path.nodes) { streets.insert(node.pos); }
                    break;
                }
            }
        }
        plans.push_back(plan_city(town, streets, seed_for(town)));
    }
    auto claims = approaches;
    const bool reserve = std::ranges::any_of(allowances, [](const auto& entry) {
        return entry.second > 0;
    });
    if (reserve) {
        std::vector<std::size_t> order(cities.size());
        std::iota(order.begin(), order.end(), 0);
        std::ranges::sort(order, std::less{}, [&](std::size_t i) { return cities[i].pos; });
        auto unreserved = allowances;
        for (const auto i : order) {
            const auto& town = cities[i];
            std::set<point_om_omt> connected;
            for (const auto p : component_at(town.pos)) {
                if (p.z() == 0 && local_road.has(ter(p))) { connected.insert(p.xy()); }
            }
            if (connected.empty()) { connected = layouts[i]; }
            reserve_city_properties(town, plans[i], connected, unreserved, claims, seed_for(town));
            for (const auto& property : plans[i].properties) {
                --unreserved.at(property.entry->occurrence_from);
            }
        }
    }
    road_components.clear();
    if (citygen::observe_layout) {
        citygen::observe_layout(*this, citygen::layout_stage::districts, plans, {});
    }
    for (size_t i = 0; i < cities.size(); ++i) {
        const auto& town = cities[i];
        auto& streets = layouts[i];
        const auto town_seed = seed_for(town);
        {
            const auto road_rng = scoped_rng(overmap_generation::mix(town_seed, 1));
            const auto road_cache = overmap_connection::scoped_subtype_cache();
            build_city_blocks(town, plans[i], streets);
            std::vector<point_om_omt> junctions;
            for (const auto p : streets) {
                const auto id = ter({p, 0});
                if (id->type_is(oter_type_id("road")) && id->get_line() == 15
                    && !unique_site_tiles.contains({p, -1})
                    && !overmap_special_placements.contains({p, -1})
                    && !unique_site_tiles.contains({p, 0})
                    && !overmap_special_placements.contains({p, 0}) && !claims.contains({p, -1})
                    && std::ranges::all_of(om_direction::all, [&](auto dir) {
                           return road_network::
                               linked(*this, {p, 0}, {p + om_direction::displace(dir), 0});
                       })) {
                    junctions.push_back(p);
                }
            }
            if (junctions.empty() && town.size >= 5) {
                dbg(DL::Info) << "No sewer junction for settlement at " << town.pos.to_string();
            }
            std::ranges::sort(junctions, {}, [&](point_om_omt p) {
                return std::tuple{manhattan_dist(town.pos, p), p};
            });
            for (const auto p : junctions) {
                if (p != junctions.front() && !one_in(8)) { continue; }
                if (!commit_city_access([&] {
                        ter_set({p, 0}, oter_id("road_nesw_manhole"));
                        ter_set({p, -1}, oter_id("sewer_isolated"));
                        if (connection_cache && !pending_unique_connections.empty()) {
                            connection_cache->add(sewer_tunnel, -1, p);
                        }
                        if (p == junctions.front()) { return true; }
                        const auto path = lay_out_connection(
                            *sewer_tunnel, junctions.front(), p, -1, false, [&](auto tile) {
                                return !unique_site_tiles.contains(tile)
                                    && !overmap_special_placements.contains(tile)
                                    && !claims.contains(tile);
                            });
                        return build_connection(*sewer_tunnel, path, -1);
                    })) {
                    dbg(DL::Warn) << "Failed sewer connection at " << p.to_string();
                }
            }
        }
    }
    if (citygen::observe_layout) {
        citygen::observe_layout(*this, citygen::layout_stage::streets, plans, {});
    }
    std::vector<std::vector<citygen::neighborhood>> reserved(cities.size());
    for (std::size_t i = 0; i < cities.size(); ++i) {
        reserved[i] = commit_city_properties(cities[i], plans[i], layouts[i], allowances, claims);
    }
    for (size_t i = 0; i < cities.size(); ++i) {
        const auto& town = cities[i];
        const auto footprint = citygen::development_footprint(town, pos());
        for (const auto p : road_network::reachable(*this, {town.pos, 0})) {
            if (p.z() == 0 && local_road.has(ter(p)) && footprint.owns(cities, p.xy())) {
                layouts[i].insert(p.xy());
            }
        }
        auto districts = develop_city(
            town, local_road, layouts[i], seed_for(town), allowances, &plans[i],
            std::move(reserved[i]));
        std::ranges::move(districts, std::back_inserter(neighborhoods_));
    }
}

void overmap::place_isolated_cities(
    const overmap_generation::inputs& inputs, unsigned int seed,
    citygen::occurrence_allowances& allowances) {
    const auto& baseline = get_mapgen_settings();
    namespace ranges = std::ranges;

    const auto& config = baseline.isolated_city;
    if (!config.enabled) { return; }

    const auto configured_city_size = config.city_size >= 0 ? config.city_size : inputs.city_size;
    const auto maximum_city_size =
        config.max_city_size >= 0 ? config.max_city_size : std::numeric_limits<int>::max();
    const auto city_size = std::min(configured_city_size, maximum_city_size);
    if (city_size <= 0 || maximum_city_size < config.min_city_size) { return; }

    const auto city_spacing =
        std::max(config.city_spacing >= 0 ? config.city_spacing : inputs.city_spacing, 0);

    const auto base_oter_str =
        config.base_oter.str().empty() ? baseline.default_oter : config.base_oter;
    const auto has_shore_oter = !config.shore_oter.str().empty();
    if (!base_oter_str.is_valid() || !config.land_oter.is_valid()
        || (has_shore_oter && !config.shore_oter.is_valid()) || !config.center_oter.is_valid()
        || !config.road_connection.is_valid()
        || !ranges::all_of(
            config.required_specials, [](const auto& anchor) { return anchor.special.is_valid(); })
        || !ranges::all_of(config.optional_specials, [](const auto& anchor) {
               return anchor.special.is_valid();
           })) {
        debugmsg(
            "Invalid isolated_city settings: base_oter=%s land_oter=%s "
            "shore_oter=%s center_oter=%s road_connection=%s",
            base_oter_str.c_str(), config.land_oter.c_str(), config.shore_oter.c_str(),
            config.center_oter.c_str(), config.road_connection.c_str());
        return;
    }

    const auto base_oter = oter_id(base_oter_str);
    const auto land_oter = oter_id(config.land_oter);
    const auto center_oter = oter_id(config.center_oter);
    const auto shore_oter =
        has_shore_oter ? std::optional<oter_id>(oter_id(config.shore_oter)) : std::nullopt;
    const auto& road_connection = *config.road_connection;
    const auto sewer_tunnel_id = overmap_connection_id("sewer_tunnel");
    const auto& sewer_tunnel = *sewer_tunnel_id;
    const auto road_manhole = oter_id("road_nesw_manhole");
    const auto sewer_isolated = oter_id("sewer_isolated");

    // Mainland property commits consume a varying number of draws before this pass.
    const auto island_rng = scoped_rng(
        overmap_generation::mix(overmap_generation::sample(seed, {loc.x(), loc.y()}), 0x69736c65U));
    const auto omts_per_overmap = static_cast<double>(OMAPX * OMAPY);
    const auto city_map_coverage_ratio = 1.0 / std::pow(2.0, city_spacing);
    const auto omts_per_city = (city_size * 2 + 1) * (city_size * 2 + 1) * 3 / 4.0;
    const auto num_cities = roll_remainder(
        omts_per_overmap * city_map_coverage_ratio / omts_per_city);

    const auto max_radius = std::min(OMAPX, OMAPY) / 2 - 2;
    if (max_radius <= 0) { return; }

    const auto find_special_placement = [this](const isolated_city_special_placement_options& opts)
        -> std::optional<isolated_city_special_placement> {
        auto candidates = std::vector<tripoint_om_omt>();
        const auto special_radius = opts.special.longest_side();

        if (opts.placement == "shore") {
            const auto outer_edge = opts.land_radius + special_radius;
            candidates.reserve((outer_edge * 2 + 1) * (outer_edge * 2 + 1));
            using namespace std::views;
            for (const auto x :
                 iota(opts.center.x() - outer_edge, opts.center.x() + outer_edge + 1)) {
                for (const auto y :
                     iota(opts.center.y() - outer_edge, opts.center.y() + outer_edge + 1)) {
                    const auto candidate = tripoint_om_omt(x, y, 0);
                    const auto distance = trig_dist(candidate.xy(), opts.center.xy());
                    if (distance <= outer_edge) { candidates.push_back(candidate); }
                }
            }
        } else {
            candidates.reserve(opts.island_tiles.size());
            for (const auto& tile : opts.island_tiles) {
                if (isolated_city_special_candidate_allowed(tile, opts)) {
                    candidates.push_back(tile.pos);
                }
            }
        }

        shuffle_overmap(candidates.begin(), candidates.end());
        for (const auto& candidate : candidates) {
            if (opts.placement == "shore") {
                const auto inward = isolated_city_direction_toward(candidate, opts.center);
                const auto dir = om_direction::opposite(inward);
                if (can_place_special(opts.special, candidate, dir, false)) {
                    return isolated_city_special_placement{.pos = candidate, .dir = dir};
                }
                const auto fallback_dir = random_special_rotation(opts.special, candidate, false);
                if (fallback_dir != om_direction::type::invalid) {
                    return isolated_city_special_placement{.pos = candidate, .dir = fallback_dir};
                }
                continue;
            }
            const auto dir = random_special_rotation(opts.special, candidate, false);
            if (dir != om_direction::type::invalid) {
                return isolated_city_special_placement{.pos = candidate, .dir = dir};
            }
        }
        return std::nullopt;
    };

    const auto anchor_applies =
        [](const isolated_city_special_settings& anchor, const int size, const int island_radius) {
            return size >= anchor.min_city_size && island_radius >= anchor.min_island_radius
                && (anchor.max_city_size < 0 || size <= anchor.max_city_size)
                && (anchor.max_island_radius < 0 || island_radius <= anchor.max_island_radius);
        };

    const auto trim_island_to_city_shape =
        [this, &base_oter, &land_oter, &shore_oter,
         &road_connection](const isolated_city_trim_options& opts) {
            auto structure_tiles = std::vector<tripoint_om_omt>();
            auto road_tiles = std::vector<tripoint_om_omt>();
            structure_tiles.reserve(opts.island_tiles.size());
            road_tiles.reserve(opts.island_tiles.size());
            for (const auto& tile : opts.island_tiles) {
                if (opts.shore_anchor_tiles.contains(tile.pos)) { continue; }
                const auto& current_oter = ter(tile.pos);
                if (current_oter != base_oter
                    && !isolated_city_temporary_terrain(current_oter, land_oter, shore_oter)) {
                    if (road_connection.can_start_at(current_oter)) {
                        road_tiles.push_back(tile.pos);
                    } else {
                        structure_tiles.push_back(tile.pos);
                    }
                }
            }

            if (structure_tiles.empty() && road_tiles.empty()) { return; }

            if (structure_tiles.empty()) { structure_tiles = road_tiles; }

            const auto land_buffer = opts.land_padding;
            const auto road_buffer = opts.road_padding;
            const auto protected_structure_distance =
                land_buffer > 0
                    ? std::max(1, land_buffer - std::max(2, opts.coastline_variance / 3))
                    : 0;
            const auto protected_road_distance = road_buffer > 0 ? std::max(1, road_buffer - 1) : 0;
            auto retained_land_tiles = std::unordered_set<tripoint_om_omt>();
            for (const auto& tile : opts.island_tiles) {
                const auto& current_oter = ter(tile.pos);
                if (!isolated_city_temporary_terrain(current_oter, land_oter, shore_oter)) {
                    continue;
                }
                const auto structure_distance =
                    isolated_city_nearest_development_distance(tile.pos, structure_tiles);
                const auto road_distance =
                    isolated_city_nearest_development_distance(tile.pos, road_tiles);
                const auto coastline_adjustment = isolated_city_coastline_adjustment(
                    opts.center, tile.pos, opts.coastline_variance);
                const auto near_structure =
                    structure_distance.has_value()
                    && *structure_distance <= std::max(
                           protected_structure_distance, land_buffer + coastline_adjustment);
                const auto protected_structure =
                    structure_distance.has_value()
                    && *structure_distance <= protected_structure_distance;
                const auto protected_road =
                    road_distance.has_value() && *road_distance <= protected_road_distance;
                const auto road_adjustment = coastline_adjustment / 2;
                const auto near_adjusted_road =
                    road_distance.has_value()
                    && *road_distance
                           <= std::max(protected_road_distance, road_buffer + road_adjustment);
                if (protected_structure || protected_road || near_structure || near_adjusted_road) {
                    ter_set(tile.pos, land_oter);
                    retained_land_tiles.insert(tile.pos);
                } else {
                    ter_set(tile.pos, base_oter);
                }
            }

            const auto retained_land_neighbor_count =
                [&retained_land_tiles](const tripoint_om_omt& pos) {
                    using namespace std::views;

                    auto result = 0;
                    for (const auto dx : iota(-1, 2)) {
                        for (const auto dy : iota(-1, 2)) {
                            if (dx == 0 && dy == 0) { continue; }
                            if (retained_land_tiles.contains(pos + point_rel_omt(dx, dy))) {
                                result += 1;
                            }
                        }
                    }
                    return result;
                };

            const auto protected_retained_land =
                [&structure_tiles, &road_tiles, protected_structure_distance,
                 protected_road_distance](const tripoint_om_omt& pos) {
                    const auto structure_distance =
                        isolated_city_nearest_development_distance(pos, structure_tiles);
                    const auto road_distance =
                        isolated_city_nearest_development_distance(pos, road_tiles);
                    return (structure_distance.has_value()
                            && *structure_distance <= protected_structure_distance)
                        || (road_distance.has_value() && *road_distance <= protected_road_distance);
                };

            using namespace std::views;
            for (const auto pass : iota(0, 2)) {
                auto carved_tiles = std::vector<tripoint_om_omt>();
                for (const auto& tile : opts.island_tiles) {
                    if (ter(tile.pos) != land_oter || !retained_land_tiles.contains(tile.pos)) {
                        continue;
                    }
                    const auto neighbor_count = retained_land_neighbor_count(tile.pos);
                    if (neighbor_count >= 8 || protected_retained_land(tile.pos)) { continue; }

                    auto carve_chance = 0;
                    if (neighbor_count <= 2) {
                        carve_chance = 1;
                    } else if (neighbor_count <= 3) {
                        carve_chance = 3;
                    } else if (pass > 0 && neighbor_count <= 4) {
                        carve_chance = 5;
                    }
                    if (carve_chance > 0 && one_in(carve_chance)) {
                        carved_tiles.push_back(tile.pos);
                    }
                }
                for (const auto& tile : carved_tiles) {
                    ter_set(tile, base_oter);
                    retained_land_tiles.erase(tile);
                }
            }

            auto solid_tiles = std::vector<tripoint_om_omt>();
            solid_tiles.reserve(opts.island_tiles.size());
            const auto is_shore_oter = [&shore_oter](const oter_id& oter) {
                return shore_oter.has_value() && oter == *shore_oter;
            };
            for (const auto& tile : opts.island_tiles) {
                if (opts.shore_anchor_tiles.contains(tile.pos)) { continue; }
                const auto& current_oter = ter(tile.pos);
                if (current_oter != base_oter && !is_shore_oter(current_oter)) {
                    solid_tiles.push_back(tile.pos);
                }
            }

            const auto clear_submerged_lake_column = [this](const tripoint_om_omt& surface) {
                using namespace std::views;

                for (const auto z : iota(-OVERMAP_DEPTH, 0)) {
                    const auto column_pos = tripoint_om_omt(surface.xy(), z);
                    if (!is_unique_site_reserved(column_pos)
                        && isolated_city_lake_column_terrain(ter(column_pos))) {
                        ter_set(column_pos, get_default_terrain(z));
                    }
                }
            };
            for (const auto& tile : solid_tiles) { clear_submerged_lake_column(tile); }

            if (!shore_oter.has_value() || opts.shore_width <= 0) { return; }

            const auto set_submerged_lake_shore_column = [this](const tripoint_om_omt& surface) {
                using namespace std::views;

                static const oter_id lake_underwater_shore("lake_underwater_shore");
                const auto shore_depth =
                    std::max(-OVERMAP_DEPTH, get_mapgen_settings().overmap_lake.lake_depth);
                for (const auto z : iota(shore_depth, 0)) {
                    const auto column_pos = tripoint_om_omt(surface.xy(), z);
                    const auto& current_oter = ter(column_pos);
                    if (!is_unique_site_reserved(column_pos)
                        && isolated_city_lake_column_or_default_terrain(
                            current_oter, get_default_terrain(z))) {
                        ter_set(column_pos, lake_underwater_shore);
                    }
                }
            };

            auto shore_scan_radius = opts.island_radius + opts.shore_width;
            for (const auto& tile : solid_tiles) {
                shore_scan_radius = std::max(
                    shore_scan_radius,
                    static_cast<int>(std::ceil(trig_dist(tile.xy(), opts.center.xy())))
                        + opts.shore_width);
            }
            const auto shore_scan_tiles =
                isolated_city_tiles_in_radius(opts.center, shore_scan_radius);

            for (const auto& tile : shore_scan_tiles) {
                if (!inbounds(tile.pos)) { continue; }
                const auto is_shore_anchor_tile = opts.shore_anchor_tiles.contains(tile.pos);
                if (is_unique_site_reserved(tile.pos) || ter(tile.pos) != base_oter
                    || (overmap_special_placements.contains(tile.pos) && !is_shore_anchor_tile)) {
                    continue;
                }
                if (isolated_city_near_development(tile.pos, solid_tiles, opts.shore_width)) {
                    ter_set(tile.pos, *shore_oter);
                    set_submerged_lake_shore_column(tile.pos);
                }
            }
        };

    const auto connect_anchor_to_city_roads =
        [this,
         &road_connection](const city& town, const std::vector<tripoint_om_omt>& anchor_tiles) {
            auto anchor_footprint = std::unordered_set<tripoint_om_omt>();
            auto candidates = std::vector<tripoint_om_omt>();
            auto candidate_set = std::unordered_set<tripoint_om_omt>();
            for (const auto& tile : anchor_tiles) {
                if (tile.z() == 0) { anchor_footprint.insert(tile); }
            }
            for (const auto& tile : anchor_footprint) {
                for (const auto dir : om_direction::all) {
                    const auto candidate = tile + om_direction::displace(dir);
                    if (!inbounds(candidate) || candidate.z() != 0
                        || anchor_footprint.contains(candidate)
                        || overmap_special_placements.contains(candidate)
                        || !road_connection.can_start_at(ter(candidate))) {
                        continue;
                    }
                    if (candidate_set.insert(candidate).second) { candidates.push_back(candidate); }
                }
            }

            namespace ranges = std::ranges;
            ranges::sort(candidates, {}, [&town](const auto& candidate) {
                return std::tuple{trig_dist(candidate.xy(), town.pos), candidate.x(), candidate.y(),
                                  candidate.z()};
            });
            return ranges::
                any_of(candidates, [this, &town, &road_connection](const auto& candidate) {
                    const auto build = [&] {
                        return build_connection(
                            town.pos, candidate.xy(), candidate.z(), road_connection, false);
                    };
                    return unique_site_tiles.empty() ? build() : commit_city_access(build);
                });
        };

    auto layer_backup_p = std::make_unique<std::array<map_layer, OVERMAP_LAYERS>>();
    auto& layer_backup = *layer_backup_p;

    const auto max_placement_attempts = std::max(OMAPX + OMAPY, num_cities * 200);
    auto placed = 0;
    auto placement_attempts = 0;
    auto skipped_small = 0;
    auto skipped_center = 0;
    auto skipped_occupied = 0;
    auto failed_required_anchor = 0;
    auto failed_anchor_connection = 0;

    while (placed < num_cities && placement_attempts < max_placement_attempts) {
        placement_attempts += 1;

        auto town = city();
        const auto size = std::min(random_isolated_city_size(city_size), maximum_city_size);
        if (size < config.min_city_size) {
            skipped_small += 1;
            continue;
        }

        const auto land_padding =
            config.land_padding >= 0
                ? config.land_padding
                : isolated_city_default_land_padding(size);
        const auto road_padding =
            config.road_padding >= 0
                ? config.road_padding
                : isolated_city_default_road_padding(size);
        const auto wanted_radius = config.island_radius >= 0 ? config.island_radius : size * 2 + 5;
        const auto min_radius = std::min(size + 3, max_radius);
        const auto island_radius = std::clamp(wanted_radius, min_radius, max_radius);
        const auto shore_width =
            shore_oter.has_value() ? std::clamp(config.shore_width, 0, island_radius) : 0;
        const auto land_radius = island_radius - shore_width;
        const auto coastline_variance =
            config.coastline_variance >= 0
                ? config.coastline_variance
                : isolated_city_default_coastline_variance(island_radius);
        const auto city_generation_radius = std::clamp(
            std::max(island_radius,
                     size * 2 + land_padding + shore_width + std::max(2, coastline_variance / 2)),
            min_radius, max_radius);
        const auto city_shape_outer_radius = size + land_padding;
        const auto city_shape_radius = std::min(land_radius, city_shape_outer_radius);
        const auto center = tripoint_om_omt(
            rng(city_generation_radius + 1, OMAPX - city_generation_radius - 2),
            rng(city_generation_radius + 1, OMAPY - city_generation_radius - 2), 0);

        if (ter(center) != base_oter
            || (center_oter == road_manhole && is_unique_site_reserved(center + tripoint_below))) {
            skipped_center += 1;
            continue;
        }

        const auto island_tiles = isolated_city_tiles_in_radius(center, city_generation_radius);
        if (!ranges::all_of(island_tiles, [this, &base_oter](const isolated_city_tile& tile) {
                return ter(tile.pos) == base_oter && !is_unique_site_reserved(tile.pos);
            })) {
            skipped_occupied += 1;
            continue;
        }

        layer_backup = layer;
        const auto overmap_special_placements_backup = overmap_special_placements;
        const auto joins_used_backup = joins_used;
        const auto mapgen_arg_storage_backup = mapgen_arg_storage;
        const auto mapgen_args_index_backup = mapgen_args_index;
        const auto mapgen_args_init_flags_backup = mapgen_args_init_flags_;
        const auto connections_out_backup = connections_out;
        const auto connection_cache_backup = connection_cache;
        const auto electric_grid_backup = electric_grid_connections;
        auto monster_groups_backup = zg;
        const auto neighborhood_tiles_backup = generated_neighborhood_tiles_;
        const auto restore_placement_state = [&]() {
            layer = layer_backup;
            overmap_special_placements = overmap_special_placements_backup;
            joins_used = joins_used_backup;
            mapgen_arg_storage = mapgen_arg_storage_backup;
            mapgen_args_index = mapgen_args_index_backup;
            mapgen_args_init_flags_ = mapgen_args_init_flags_backup;
            connections_out = connections_out_backup;
            connection_cache = connection_cache_backup;
            electric_grid_connections = electric_grid_backup;
            zg = std::move(monster_groups_backup);
            generated_neighborhood_tiles_ = neighborhood_tiles_backup;
        };

        const auto placement_land_radius =
            shore_oter.has_value() ? city_generation_radius - 1 : city_generation_radius;
        for (const auto& tile : island_tiles) {
            const auto tile_oter =
                shore_oter.has_value() && tile.distance > placement_land_radius
                    ? *shore_oter
                    : land_oter;
            ter_set(tile.pos, tile_oter);
        }

        town.pos = center.xy();
        town.size = size;

        ter_set(center, center_oter);
        if (center_oter == road_manhole) {
            ter_set(center + tripoint_below, sewer_isolated);
            if (connection_cache && !pending_unique_connections.empty()) {
                connection_cache->add(sewer_tunnel_id, -1, center.xy());
            }
        }

        auto shore_anchor_tiles = std::unordered_set<tripoint_om_omt>();
        auto anchor_placements = std::vector<std::vector<tripoint_om_omt>>();
        auto delayed_required_anchors = std::vector<isolated_city_special_settings>();
        auto delayed_optional_anchors = std::vector<isolated_city_special_settings>();

        const auto place_anchor = [&](const isolated_city_special_settings& anchor) {
            if (!anchor_applies(anchor, size, island_radius)) { return true; }
            const auto& special = *anchor.special;
            const auto placement_radius =
                anchor.placement == "shore" ? island_radius : city_shape_radius;
            const auto placement = find_special_placement(
                {.special = special,
                 .island_tiles = island_tiles,
                 .center = center,
                 .placement = anchor.placement,
                 .land_radius = placement_radius});
            if (!placement.has_value()) { return false; }
            const auto placed_tiles =
                place_special(special, placement->pos, placement->dir, town, false, false);
            anchor_placements.push_back(placed_tiles);
            if (anchor.placement == "shore") {
                for (const auto& placed_tile : placed_tiles) {
                    if (placed_tile.z() == 0) { shore_anchor_tiles.insert(placed_tile); }
                }
            }
            return true;
        };

        auto required_specials_placed = true;
        for (const auto& anchor : config.required_specials) {
            if (anchor.placement == "shore") {
                delayed_required_anchors.push_back(anchor);
                continue;
            }
            if (!place_anchor(anchor)) {
                required_specials_placed = false;
                failed_required_anchor += 1;
                break;
            }
        }
        if (!required_specials_placed) {
            restore_placement_state();
            continue;
        }

        for (const auto& anchor : config.optional_specials) {
            if (!anchor_applies(anchor, size, island_radius) || anchor.chance <= 0) { continue; }
            if (anchor.placement == "shore") {
                delayed_optional_anchors.push_back(anchor);
                continue;
            }
            if (anchor.chance >= 100 || x_in_y(anchor.chance, 100)) { place_anchor(anchor); }
        }

        auto sewers = std::vector<tripoint_om_omt>();
        auto streets = std::set<point_om_omt>{town.pos};
        const auto town_seed = overmap_generation::sample(
            overmap_generation::sample(seed, {loc.x(), loc.y()}), {town.pos.x(), town.pos.y()});
        {
            const auto road_rng = scoped_rng(overmap_generation::mix(town_seed, 1));
            const auto road_cache = overmap_connection::scoped_subtype_cache();
            const auto start_dir = om_direction::random();
            auto cur_dir = start_dir;
            do {
                build_city_street(road_connection, town.pos, size, cur_dir, streets, sewers);
            } while ((cur_dir = om_direction::turn_right(cur_dir)) != start_dir);
            for (const auto& sewer : sewers) {
                build_connection(town.pos, sewer.xy(), sewer.z(), sewer_tunnel, false);
            }
        }
        // A required shore anchor can still cause this island's development to roll back.
        std::vector<citygen::property_placement> placements;
        auto districts = [&] {
            const auto restore = restore_on_out_of_scope(citygen::observe_placement);
            if (citygen::observe_placement) {
                citygen::observe_placement =
                    [&](const overmap&, const city&, citygen::property_placement placement) {
                        placements.push_back(std::move(placement));
                    };
            }
            return develop_city(town, road_connection, streets, town_seed, allowances);
        }();

        const auto anchor_shore_width = std::min(shore_width, 1);
        trim_island_to_city_shape(
            {.island_tiles = island_tiles,
             .shore_anchor_tiles = shore_anchor_tiles,
             .center = center,
             .island_radius = city_generation_radius,
             .shore_width = anchor_shore_width,
             .land_padding = land_padding,
             .road_padding = road_padding,
             .coastline_variance = coastline_variance});

        for (const auto& anchor : delayed_required_anchors) {
            if (!place_anchor(anchor)) {
                required_specials_placed = false;
                failed_required_anchor += 1;
                break;
            }
        }
        if (!required_specials_placed) {
            restore_placement_state();
            continue;
        }

        for (const auto& anchor : delayed_optional_anchors) {
            if (anchor.chance >= 100 || x_in_y(anchor.chance, 100)) { place_anchor(anchor); }
        }

        for (const auto& anchor_tiles : anchor_placements) {
            if (!connect_anchor_to_city_roads(town, anchor_tiles)) {
                failed_anchor_connection += 1;
            }
        }

        trim_island_to_city_shape(
            {.island_tiles = island_tiles,
             .shore_anchor_tiles = shore_anchor_tiles,
             .center = center,
             .island_radius = city_generation_radius,
             .shore_width = shore_width,
             .land_padding = land_padding,
             .road_padding = road_padding,
             .coastline_variance = coastline_variance});

        island_towns_.insert(town.pos);
        if (config.register_city) { cities.push_back(town); }
        std::ranges::move(districts, std::back_inserter(neighborhoods_));
        for (auto& placement : placements) {
            citygen::observe_placement(*this, town, std::move(placement));
        }
        placed += 1;
        placement_attempts = 0;
    }

    if (num_cities > 0 && placed == 0) {
        dbg(DL::Info) << "isolated city placement failed"
                      << ": wanted=" << num_cities << " attempts=" << placement_attempts
                      << " skipped_small=" << skipped_small << " skipped_center=" << skipped_center
                      << " skipped_occupied=" << skipped_occupied
                      << " failed_required_anchor=" << failed_required_anchor
                      << " failed_anchor_connection=" << failed_anchor_connection;
    }
}

void overmap::build_city_street(
    const overmap_connection& connection, const point_om_omt& p, int cs, om_direction::type dir,
    std::set<point_om_omt>& streets, std::vector<tripoint_om_omt>& sewers, int block_width,
    const std::function<bool(point_om_omt)>& allowed) {
    int c = cs;
    int croad = cs;

    if (dir == om_direction::type::invalid) {
        debugmsg("Invalid road direction.");
        return;
    }

    const auto street_path = lay_out_street(connection, p, dir, cs + 1, allowed);

    if (street_path.nodes.size() <= 1) {
        return; // Don't bother.
    }
    // Build the actual street.
    if (!commit_city_access([&] { return build_connection(connection, street_path, 0); })) {
        return;
    }
    for (const auto& node : street_path.nodes) { streets.insert(node.pos); }
    const auto from = std::next(street_path.nodes.begin());
    const auto to = street_path.nodes.end();

    // Alternate wide and thin blocks
    int new_width = block_width == 2 ? rng(3, 5) : 2;

    for (auto iter = from; iter != to; ++iter) {
        --c;

        const tripoint_om_omt rp(iter->pos, 0);
        if (c >= 2 && c < croad - block_width) {
            croad = c;
            int left = cs - rng(1, 3);
            int right = cs - rng(1, 3);

            // Remove 1 length road nubs
            if (left == 1) { left++; }
            if (right == 1) { right++; }

            build_city_street(connection, iter->pos, left, om_direction::turn_left(dir), streets,
                              sewers, new_width, allowed);
            build_city_street(connection, iter->pos, right, om_direction::turn_right(dir), streets,
                              sewers, new_width, allowed);

            const oter_id& oter = ter(rp);
            // TODO: Get rid of the hardcoded terrain ids.
            if (one_in(8) && oter->get_line() == 15 && oter->type_is(oter_type_id("road"))
                && !unique_site_tiles.contains(rp + tripoint_below)
                && !overmap_special_placements.contains(rp + tripoint_below)) {
                ter_set(rp, oter_id("road_nesw_manhole"));
                ter_set(rp + tripoint_below, oter_id("sewer_isolated"));
                sewers.push_back(rp + tripoint_below);
            }
        }
    }

    // If we're big, make a right turn at the edge of town.
    // Seems to make little neighborhoods.
    cs -= rng(1, 3);

    if (cs >= 2 && c == 0) {
        const auto& last_node = street_path.nodes.back();
        const auto rnd_dir = om_direction::turn_random(dir);
        build_city_street(connection, last_node.pos, cs, rnd_dir, streets, sewers, 2, allowed);
        if (one_in(5)) {
            build_city_street(connection, last_node.pos, cs, om_direction::opposite(rnd_dir),
                              streets, sewers, new_width, allowed);
        }
    }
}

auto overmap::lay_out_connection(
    const overmap_connection& connection, const point_om_omt& source, const point_om_omt& dest,
    int z, const bool must_be_unexplored,
    const std::function<bool(const tripoint_om_omt&)>& route_allowed, bool arterial,
    bool allow_forest_trails) const -> pf::directed_path<point_om_omt> {
    const auto forest = allow_forest_trails ? oter_id("forest") : oter_id{};
    const auto terrain_at = [&](tripoint_om_omt p) -> const oter_id& {
        const auto& terrain = ter(p);
        return allow_forest_trails && is_ot_match("forest_trail", terrain, ot_match_type::prefix)
                 ? forest
                 : terrain;
    };
    // A route visits thousands of tiles but only a handful of terrain
    // types. Cache the connection rules for this search only. Building the
    // next road may reset the weighted choice of subtype.
    struct road_rule {
        int terrain = -1;
        const overmap_connection::subtype* subtype = nullptr;
        bool existing = false;
        bool turns = false;
        bool orthogonal = false;
    };
    std::array<road_rule, 64> rules{};
    const auto rule_for = [&](oter_id id) -> road_rule {
        auto& rule = rules[static_cast<unsigned>(id.to_i()) % rules.size()];
        if (rule.terrain != id.to_i()) {
            const auto* subtype = connection.pick_subtype_for(id);
            rule = {id.to_i(), subtype, subtype && connection.has(id),
                    subtype && subtype->allows_turns(), subtype && subtype->is_orthogonal()};
        }
        return rule;
    };
    std::bitset<OMAPX * OMAPY> protected_tiles;
    for (const auto& tile : unique_site_tiles) {
        if (tile.z() == z && inbounds(tile)) { protected_tiles.set(surface_index(tile.xy())); }
    }
    const auto estimate =
        [&](pf::directed_node<point_om_omt> cur,
            std::optional<pf::directed_node<point_om_omt>> prev) {
            const auto tile = tripoint_om_omt(cur.pos, z);
            if (route_allowed && !route_allowed(tile)) { return pf::node_score::rejected; }
            if (protected_tiles.test(surface_index(tile.xy()))) { return pf::node_score::rejected; }
            const auto& id = terrain_at(tile);

            const auto rule = rule_for(id);
            const auto* subtype = rule.subtype;

            if (!subtype) {
                return pf::node_score::rejected; // No option for this terrain.
            }

            const bool existing_connection = rule.existing;

            // Only do this check if it needs to be unexplored and there isn't already a connection.
            if (must_be_unexplored && !existing_connection) {
                // If this must be unexplored, check if we've already got a submap generated.
                const bool existing_submap = is_omt_generated(tripoint_om_omt(cur.pos, z));

                // If there is an existing submap, this area has already been explored and this
                // isn't a valid placement.
                if (existing_submap) { return pf::node_score::rejected; }
            }

            if (existing_connection && id->is_rotatable() && cur.dir != om_direction::type::invalid
                && !om_direction::are_parallel(id->get_dir(), cur.dir)) {
                return pf::node_score::rejected; // Can't intersect.
            }

            if (prev && prev->dir != om_direction::type::invalid && prev->dir != cur.dir) {
                // Direction has changed.
                const oter_id& prev_id = terrain_at(tripoint_om_omt(prev->pos, z));
                if (!rule_for(prev_id).turns) { return pf::node_score::rejected; }
            }

            if (prev && prev->dir == om_direction::type::invalid
                && cur.dir != om_direction::type::invalid) {
                // Non-linear connections starting near overmap border should always be
                // perpendicular to that border
                const oter_id& prev_id = terrain_at(tripoint_om_omt(prev->pos, z));

                if (!connection.can_start_at(prev_id) && !inbounds(cur.pos, 1)
                    && inbounds(
                        prev->pos + om_direction::displace(om_direction::opposite(cur.dir), 1))) {
                    return pf::node_score::rejected;
                }
            }

            int score = rule.orthogonal ? manhattan_dist(dest, cur.pos) : trig_dist(dest, cur.pos);
            if (!existing_connection) {
                // Prefer existing connections
                score *= 5;
            }
            if (!inbounds(cur.pos, 1)) {
                // Roads running next to overmap edge often looks unnatural and weird, better avoid
                // them
                score *= 2;
            }

            const int turn =
                arterial && prev && prev->dir != om_direction::type::invalid && prev->dir != cur.dir
                    ? 3
                    : 0;
            int continuation = 0;
            if (arterial && prev && existing_connection) {
                const tripoint_om_omt previous{prev->pos, z};
                const auto edge = road_classes_.find(road_network::canonical_edge(previous, tile));
                if (edge != road_classes_.end()
                    && edge->second == road_network::road_class::arterial
                    && road_network::linked(*this, previous, tile)) {
                    continuation = 2;
                }
            }
            return pf::node_score(subtype->basic_cost + turn, std::max(0, score - continuation));
        };

    return pf::detail::greedy_path<
        point_om_omt>(source.raw(), dest.raw(), {OMAPX, OMAPY}, estimate);
}

static auto straight_path(const point_om_omt& source, om_direction::type dir, size_t len)
    -> pf::directed_path<point_om_omt> {
    pf::directed_path<point_om_omt> res;
    if (len == 0) { return res; }
    point_om_omt p = source;
    res.nodes.reserve(len);
    for (size_t i = 0; i + 1 < len; ++i) {
        res.nodes.emplace_back(p, dir);
        p += om_direction::displace(dir);
    }
    res.nodes.emplace_back(p, om_direction::type::invalid);
    return res;
}

auto overmap::lay_out_street(
    const overmap_connection& connection, const point_om_omt& source, om_direction::type dir,
    size_t len, const std::function<bool(point_om_omt)>& allowed) const
    -> pf::directed_path<point_om_omt> {
    const tripoint_om_omt from(source, 0);
    // See if we need to make another one "step" further.
    const tripoint_om_omt en_pos = from + om_direction::displace(dir, len + 1);
    if (inbounds(en_pos, 1) && connection.has(ter(en_pos))) { ++len; }

    size_t actual_len = 0;

    while (actual_len < len) {
        const tripoint_om_omt pos = from + om_direction::displace(dir, actual_len);

        if (!inbounds(pos, 1) || (allowed && !allowed(pos.xy())) || unique_site_tiles.contains(pos)
            || overmap_special_placements.contains(pos)) {
            break; // Don't approach overmap bounds.
        }

        const oter_id& ter_id = ter(pos);

        if (ter_id->is_river() || !connection.pick_subtype_for(ter_id)) { break; }

        bool collided = false;
        int collisions = 0;
        for (int i = -1; i <= 1; i++) {
            if (collided) { break; }
            for (int j = -1; j <= 1; j++) {
                const tripoint_om_omt checkp = pos + tripoint(i, j, 0);

                if (checkp != pos + om_direction::displace(dir, 1)
                    && checkp != pos + om_direction::displace(om_direction::opposite(dir), 1)
                    && checkp != pos) {
                    if (is_ot_match("road", ter(checkp), ot_match_type::type)) { collisions++; }
                }
            }

            // Stop roads from running right next to eachother
            if (collisions >= 3) {
                collided = true;
                break;
            }
        }
        if (collided) { break; }

        ++actual_len;

        if (actual_len > 1 && connection.has(ter_id)) {
            break; // Stop here.
        }
    }

    return straight_path(source, dir, actual_len);
}

auto overmap_connection_cache::get_all(const overmap_connection_id& id, const int z)
    -> const std::vector<point_om_omt>& {
    auto outer = cache.find(id);
    if (outer != cache.end()) {
        auto inner = outer->second.find(z);
        if (inner != outer->second.end()) { return inner->second; }
    }
    // Return an empty vector if the keys do not exist
    static const std::vector<point_om_omt> empty;
    return empty;
}

auto overmap_connection_cache::get_closests(
    const overmap_connection_id& id, const int z, const point_om_omt& pos)
    -> std::vector<point_om_omt> {
    // connect_special tries at most eleven origins. Keep their exact ordering
    // without sorting or copying every cached street in a dense settlement.
    const auto& points = get_all(id, z);
    std::vector<point_om_omt> sorted(std::min<std::size_t>(11, points.size()));
    std::partial_sort_copy(
        points.begin(), points.end(), sorted.begin(), sorted.end(), [&pos](auto a, auto b) {
            const auto rank = [&pos](const auto& closest) {
                return std::tuple{rl_dist(pos, closest), closest.x(), closest.y()};
            };
            return rank(a) < rank(b);
        });

    return sorted;
}

void overmap_connection_cache::add(
    const overmap_connection_id& id, const int z, const point_om_omt& pos) {
    auto outer = cache.find(id);
    if (outer == cache.end()) {
        outer = cache.emplace(id, std::map<int, std::vector<point_om_omt>>{}).first;
    }
    auto inner = outer->second.find(z);
    if (inner == outer->second.end()) {
        inner = outer->second.emplace(z, std::vector<point_om_omt>{}).first;
    }
    inner->second.push_back(pos);
}

auto overmap::build_connection(
    const overmap_connection& connection, const pf::directed_path<point_om_omt>& path, int z,
    const cube_direction initial_dir) -> bool {
    if (path.nodes.empty()) { return false; }
    if (!unique_site_tiles.empty() && std::ranges::any_of(path.nodes, [&](const auto& node) {
            return is_unique_site_reserved({node.pos, z});
        })) {
        return false;
    }

    om_direction::type prev_dir =
        om_direction::from_cube(initial_dir, "Up and down connections not yet supported");

    const pf::directed_node<point_om_omt> start = path.nodes.front();
    const pf::directed_node<point_om_omt> end = path.nodes.back();
    const bool surface_road = z == 0 && connection.id.str() == "local_road";

    // Clear the cache before laying a road so that roads are consistent and new road types
    // are randomly chosen per road, not per load / game
    connection.clear_subtype_cache();

    for (const auto& node : path.nodes) {
        const tripoint_om_omt pos(node.pos, z);
        const oter_id& ter_id = ter(pos);
        const om_direction::type new_dir = node.dir;
        const overmap_connection::subtype* subtype = connection.pick_subtype_for(ter_id);

        if (!subtype) {
            debugmsg("No suitable subtype of connection \"%s\" found for \"%s\".",
                     connection.id.c_str(), ter_id.id().c_str());
            return false;
        }

        if (subtype->terrain->is_linear()) {
            size_t new_line = connection.has(ter_id) ? ter_id->get_line() : 0;

            if (new_dir != om_direction::type::invalid) {
                new_line = om_lines::set_segment(new_line, new_dir);
            }

            if (prev_dir != om_direction::type::invalid) {
                new_line = om_lines::set_segment(new_line, om_direction::opposite(prev_dir));
            }

            for (const om_direction::type dir : om_direction::all) {
                const tripoint_om_omt np(pos + om_direction::displace(dir));

                if (inbounds(np)) {
                    const oter_id& near_id = ter(np);

                    if (connection.has(near_id)) {
                        if (near_id->is_linear()) {
                            const size_t near_line = near_id->get_line();
                            const auto back = om_direction::opposite(dir);
                            if (surface_road) {
                                const auto parallel_axis = om_lines::from_dir(
                                    om_direction::turn_left(dir));
                                // Adjacent through-roads need an explicit cross-link.
                                // Preserve links already specified by either tile.
                                if ((new_line & near_line & parallel_axis) == parallel_axis
                                    && !om_lines::has_segment(new_line, dir)
                                    && !om_lines::has_segment(near_line, back)) {
                                    continue;
                                }
                            }

                            if (om_lines::is_straight(near_line)
                                || om_lines::has_segment(near_line, new_dir)) {
                                // Mutual connection.
                                const size_t new_near_line = om_lines::set_segment(near_line, back);
                                if (new_near_line == near_line || !is_unique_site_reserved(np)) {
                                    ter_set(np, near_id->get_type_id()->get_linear(new_near_line));
                                    new_line = om_lines::set_segment(new_line, dir);
                                }
                            }
                        } else if (near_id->is_rotatable()
                                   && om_direction::are_parallel(dir, near_id->get_dir())) {
                            new_line = om_lines::set_segment(new_line, dir);
                        }
                    }
                } else if ((pos.xy() == start.pos || pos.xy() == end.pos)
                           && (!classified_roads_ || connection.id.str() != "local_road"
                               || std::ranges::contains(connections_out[connection.id], pos))) {
                    // Only automatically connect to out of bounds locations if we're the start or
                    // end of this path.
                    new_line = om_lines::set_segment(new_line, dir);

                    // Add this connection point to our connections out.
                    std::vector<tripoint_om_omt>& outs = connections_out[connection.id];
                    const auto existing_out =
                        std::find_if(outs.begin(), outs.end(), [pos](const tripoint_om_omt& c) {
                            return c == pos;
                        });
                    if (existing_out == outs.end()) { outs.emplace_back(pos); }
                }
            }

            if (new_line == om_lines::invalid) {
                debugmsg("Invalid path for connection \"%s\".", connection.id.c_str());
                return false;
            }

            ter_set(pos, subtype->terrain->get_linear(new_line));
        } else if (new_dir != om_direction::type::invalid) {
            ter_set(pos, subtype->terrain->get_rotated(new_dir));
        } else if (prev_dir != om_direction::type::invalid) {
            ter_set(pos, subtype->terrain->get_rotated(prev_dir));
        }

        prev_dir = new_dir;
    }


    if (connection_cache) { connection_cache->add(connection.id, z, start.pos); }
    // Elevate bridges here so each bridge get's it's own type
    // That way all bridges in an overmap (or more) are not just of one type
    if (surface_road) {
        std::vector<point_om_omt> bridge_points;
        std::string name;
        bool has_bridge = false;
        for (const auto& node : path.nodes) {
            const tripoint_om_omt pos(node.pos, z);
            if (ter(pos)->has_flag(oter_flags::is_bridge)) {
                name = ter(pos)->get_type_id().str();
                bridge_points.emplace_back(pos.xy());
                has_bridge = true;
            }
        }
        if (!has_bridge) { return true; }
        if (oter_str_id(name + "_center_under_north").is_valid()) {
            elevate_bridges(
                *this, bridge_points, name + "_road", name + "_under", name + "head_ground",
                name + "head_ramp", name + "_center_under", "road_ew", "road_ns");
        } else {
            elevate_bridges(*this, bridge_points, name + "_road", name + "_under",
                            name + "head_ground", name + "head_ramp", "", "road_ew", "road_ns");
        }
    }
    return true;
}

auto overmap::build_connection(
    const point_om_omt& source, const point_om_omt& dest, int z,
    const overmap_connection& connection, const bool must_be_unexplored,
    const cube_direction initial_dir) -> bool {
    return build_connection(
        connection, lay_out_connection(connection, source, dest, z, must_be_unexplored), z,
        initial_dir);
}

void overmap::connect_closest_points(
    const std::vector<point_om_omt>& points, int z, const overmap_connection& connection) {
    if (points.size() == 1) { return; }
    for (size_t i = 0; i < points.size(); ++i) {
        int closest = -1;
        int k = 0;
        for (size_t j = i + 1; j < points.size(); j++) {
            const int distance = trig_dist(points[i], points[j]);
            if (distance < closest || closest < 0) {
                closest = distance;
                k = j;
            }
        }
        if (closest > 0) {
            // Use a pointer so it definitely will keep changes
            build_connection(points[i], points[k], z, connection, false);
        }
    }
}

auto overmap::check_ot(
    const std::string& otype, ot_match_type match_type, const tripoint_om_omt& p) const -> bool {
    /// TODO: this check should be done by the caller. Probably.
    if (!inbounds(p)) { return false; }
    const oter_id& oter = ter(p);
    return is_ot_match(otype, oter, match_type);
}

auto overmap::check_overmap_special_type(
    const overmap_special_id& id, const tripoint_om_omt& location) const -> bool {
    // Try and find the special associated with this location.
    auto found_id = overmap_special_placements.find(location);

    // There was no special here, so bail.
    if (found_id == overmap_special_placements.end()) { return false; }

    // Return whether the found special was a match with our requested id.
    return found_id->second == id;
}

auto overmap::overmap_special_at(const tripoint_om_omt& p) const
    -> std::optional<overmap_special_id> {
    auto it = overmap_special_placements.find(p);

    if (it == overmap_special_placements.end()) { return std::nullopt; }

    return it->second;
}

void overmap::polish_rivers(
    const overmap* north, const overmap* east, const overmap* south, const overmap* west) {
    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            const tripoint_om_omt p = {x, y, 0};

            if (is_unique_site_reserved(p)
                || !is_ot_match("river", ter(p), ot_match_type::prefix)) {
                continue;
            }

            // For ungenerated overmaps we're assuming that terra incognita is covered by water, and
            // leaving polishing to its mapgen
            bool water_north =
                y != 0 ? is_river_or_lake(ter({x, y - 1, 0}))
                : north != nullptr
                    ? is_river_or_lake(north->ter({x, OMAPY - 1, 0}))
                    : true;
            bool water_west =
                x != 0 ? is_river_or_lake(ter({x - 1, y, 0}))
                : west != nullptr
                    ? is_river_or_lake(west->ter({OMAPX - 1, y, 0}))
                    : true;
            bool water_south =
                y != OMAPY - 1 ? is_river_or_lake(ter({x, y + 1, 0}))
                : south != nullptr
                    ? is_river_or_lake(south->ter({x, 0, 0}))
                    : true;
            bool water_east =
                x != OMAPX - 1 ? is_river_or_lake(ter({x + 1, y, 0}))
                : east != nullptr
                    ? is_river_or_lake(east->ter({0, y, 0}))
                    : true;

            if (water_west) {
                if (water_north) {
                    if (water_south) {
                        if (water_east) {
                            // River on N, S, E, W;
                            // but we might need to take a "bite" out of the corner
                            if ((x > 0 && y > 0 && !is_river_or_lake(ter({x - 1, y - 1, 0})))
                                || (x > 0 && y == 0 && north != nullptr
                                    && !is_river_or_lake(north->ter({x - 1, OMAPY - 1, 0})))
                                || (x == 0 && y > 0 && west != nullptr
                                    && !is_river_or_lake(west->ter({OMAPX - 1, y - 1, 0})))) {
                                ter_set(p, oter_id("river_c_not_nw"));
                            } else if (
                                (x < OMAPX - 1 && y > 0
                                 && !is_river_or_lake(ter({x + 1, y - 1, 0})))
                                || (x < OMAPX - 1 && y == 0 && north != nullptr
                                    && !is_river_or_lake(north->ter({x + 1, OMAPY - 1, 0})))
                                || (x == OMAPX - 1 && y > 0 && east != nullptr
                                    && !is_river_or_lake(east->ter({0, y - 1, 0})))) {
                                ter_set(p, oter_id("river_c_not_ne"));
                            } else if (
                                (x > 0 && y < OMAPY - 1
                                 && !is_river_or_lake(ter({x - 1, y + 1, 0})))
                                || (x > 0 && y == OMAPY - 1 && south != nullptr
                                    && !is_river_or_lake(south->ter({x - 1, 0, 0})))
                                || (x == 0 && y < OMAPY - 1 && west != nullptr
                                    && !is_river_or_lake(west->ter({OMAPX - 1, y + 1, 0})))) {
                                ter_set(p, oter_id("river_c_not_sw"));
                            } else if (
                                (x < OMAPX - 1 && y < OMAPY - 1
                                 && !is_river_or_lake(ter({x + 1, y + 1, 0})))
                                || (x < OMAPX - 1 && y == OMAPY - 1 && south != nullptr
                                    && !is_river_or_lake(south->ter({x + 1, 0, 0})))
                                || (x == OMAPX - 1 && y < OMAPY - 1 && east != nullptr
                                    && !is_river_or_lake(east->ter({0, y + 1, 0})))) {
                                ter_set(p, oter_id("river_c_not_se"));
                            } else {
                                ter_set(p, oter_id("river_center"));
                            }
                        } else {
                            ter_set(p, oter_id("river_east"));
                        }
                    } else {
                        if (water_east) {
                            ter_set(p, oter_id("river_south"));
                        } else {
                            ter_set(p, oter_id("river_se"));
                        }
                    }
                } else {
                    if (water_south) {
                        if (water_east) {
                            ter_set(p, oter_id("river_north"));
                        } else {
                            ter_set(p, oter_id("river_ne"));
                        }
                    } else { // Means it's swampy
                        ter_set(p, oter_id("forest_water"));
                    }
                }
            } else {
                if (water_north) {
                    if (water_south) {
                        if (water_east) {
                            ter_set(p, oter_id("river_west"));
                        } else { // Should never happen
                            ter_set(p, oter_id("forest_water"));
                        }
                    } else {
                        if (water_east) {
                            ter_set(p, oter_id("river_sw"));
                        } else { // Should never happen
                            ter_set(p, oter_id("forest_water"));
                        }
                    }
                } else {
                    if (water_south) {
                        if (water_east) {
                            ter_set(p, oter_id("river_nw"));
                        } else { // Should never happen
                            ter_set(p, oter_id("forest_water"));
                        }
                    } else { // Should never happen
                        ter_set(p, oter_id("forest_water"));
                    }
                }
            }
        }
    }
}

auto om_direction::name(type dir) -> std::string {
    static const std::array<std::string, size + 1> names = {
        {translate_marker("invalid"), translate_marker("north"), translate_marker("east"),
         translate_marker("south"), translate_marker("west")}};
    return _(names[static_cast<size_t>(dir) + 1]);
}

// new x = (x-c.x)*cos() - (y-c.y)*sin() + c.x
// new y = (x-c.x)*sin() + (y-c.y)*cos() + c.y
// r1x = 0*x - 1*y = -1*y, r1y = 1*x + y*0 = x
// r2x = -1*x - 0*y = -1*x , r2y = x*0 + y*-1 = -1*y
// r3x = x*0 - (-1*y) = y, r3y = x*-1 + y*0 = -1*x
// c=0,0, rot90 = (-y, x); rot180 = (-x, y); rot270 = (y, -x)
/*
    (0,0)(1,0)(2,0) 90 (0,0)(0,1)(0,2)       (-2,0)(-1,0)(0,0)
    (0,1)(1,1)(2,1) -> (-1,0)(-1,1)(-1,2) -> (-2,1)(-1,1)(0,1)
    (0,2)(1,2)(2,2)    (-2,0)(-2,1)(-2,2)    (-2,2)(-1,2)(0,2)
*/

auto om_direction::rotate(point p, type dir) -> point {
    switch (dir) {
        case om_direction::type::invalid:
        case om_direction::type::last:
            debugmsg("Invalid overmap rotation (%d).", static_cast<int>(dir));
        // Intentional fallthrough.
        case om_direction::type::north:
            break; // No need to do anything.
        case om_direction::type::east:
            return point(-p.y, p.x);
        case om_direction::type::south:
            return point(-p.x, -p.y);
        case om_direction::type::west:
            return point(p.y, -p.x);
    }
    return p;
}

auto om_direction::rotate(const tripoint& p, type dir) -> tripoint {
    return tripoint(rotate({p.xy()}, dir), p.z);
}

auto om_direction::rotate_symbol(uint32_t sym, type dir) -> uint32_t {
    return rotatable_symbols::get(sym, static_cast<int>(dir));
}

auto om_direction::displace(type dir, int dist) -> point { return rotate({0, -dist}, dir); }

inline auto rotate_internal(om_direction::type dir, int step) -> om_direction::type {
    if (dir == om_direction::type::invalid) {
        debugmsg("Can't rotate an invalid overmap rotation.");
        return dir;
    }
    step = step % om_direction::size;
    return static_cast<om_direction::type>((static_cast<int>(dir) + step) % om_direction::size);
}

auto om_direction::add(type dir1, type dir2) -> om_direction::type {
    return rotate_internal(dir1, static_cast<int>(dir2));
}

auto om_direction::turn_left(type dir) -> om_direction::type {
    return rotate_internal(dir, -static_cast<int>(size) / 4);
}

auto om_direction::turn_right(type dir) -> om_direction::type {
    return rotate_internal(dir, static_cast<int>(size) / 4);
}

auto om_direction::turn_random(type dir) -> om_direction::type {
    return rng(0, 1) ? turn_left(dir) : turn_right(dir);
}

auto om_direction::opposite(type dir) -> om_direction::type {
    return rotate_internal(dir, static_cast<int>(size) / 2);
}

auto om_direction::random() -> om_direction::type { return static_cast<type>(rng(0, size - 1)); }

auto om_direction::are_parallel(type dir1, type dir2) -> bool {
    return dir1 == dir2 || dir1 == opposite(dir2);
}

auto om_direction::from_cube(cube_direction c, const std::string& error_msg) -> om_direction::type {
    switch (c) {
        case cube_direction::north:
            return om_direction::type::north;
        case cube_direction::east:
            return om_direction::type::east;
        case cube_direction::south:
            return om_direction::type::south;
        case cube_direction::west:
            return om_direction::type::west;
        case cube_direction::above:
        case cube_direction::below:
            debugmsg(error_msg);
        // fallthrough
        case cube_direction::last:
            return om_direction::type::invalid;
    }
    debugmsg("Invalid cube_direction");
    return om_direction::type::invalid;
}

auto overmap::random_special_rotation(
    const overmap_special& special, const tripoint_om_omt& p, const bool must_be_unexplored) const
    -> om_direction::type {
    std::array<om_direction::type, om_direction::size> rotations;
    const auto first = rotations.begin();
    auto last = first;

    int top_score = 0; // Maximal number of existing connections (roads).
    // Try to find the most suitable rotation: satisfy as many connections as possible with the
    // existing terrain.
    for (om_direction::type r : om_direction::all) {
        int score = 0; // Number of existing connections when rotated by 'r'.
        bool valid = true;

        for (const auto& con : special.connections) {
            const tripoint_om_omt rp = p + om_direction::rotate(con.p, r);
            if (!inbounds(rp)) {
                valid = false;
                break;
            }
            const oter_id& oter = ter(rp);

            if (belongs_to_connection(con.connection, oter)) {
                ++score; // Found another one satisfied connection.
            } else if (!oter || con.existing || !con.connection->can_start_at(oter)) {
                valid = false;
                break;
            }
        }

        if (valid && score >= top_score) {
            if (score > top_score) {
                top_score = score;
                last = first; // New top score. Forget previous rotations.
            }
            *last = r;
            ++last;
        }

        if (!special.is_rotatable()) { break; }
    }

    // Pick first valid rotation at random.
    shuffle_overmap(first, last);
    const auto rotation = std::find_if(first, last, [&](om_direction::type elem) {
        return can_place_special(special, p, elem, must_be_unexplored);
    });

    return rotation != last ? *rotation : om_direction::type::invalid;
}

namespace {

enum class ag_family { crop, livestock, orchard, storage, procedural };

struct agricultural_definition {
    std::string_view id;
    ag_family family;
    int legacy_count;
};

// Successful placements in the common 20-overmap calibration sample.
constexpr std::array agricultural_catalog{
    agricultural_definition{"Farm", ag_family::crop, 23},
    agricultural_definition{"Farm_2side", ag_family::crop, 22},
    agricultural_definition{"Farm_stills", ag_family::crop, 23},
    agricultural_definition{"farm_lot_forest", ag_family::crop, 25},
    agricultural_definition{"farm_horse", ag_family::livestock, 26},
    agricultural_definition{"Dairy Farm", ag_family::livestock, 28},
    agricultural_definition{"Apple Orchard", ag_family::orchard, 44},
    agricultural_definition{"farm_lot_wired_2x3", ag_family::storage, 20},
    agricultural_definition{"farm_lot_empty_3x2", ag_family::storage, 29},
    agricultural_definition{"farm_lot_2x4", ag_family::storage, 23},
    agricultural_definition{"Farm Mutable", ag_family::procedural, 20},
};

auto agricultural_entry(const overmap_special_id& id) -> const agricultural_definition* {
    const auto it = std::ranges::find(agricultural_catalog, id.str(), &agricultural_definition::id);
    return it == agricultural_catalog.end() ? nullptr : &*it;
}

} // namespace

auto overmap::can_place_special(
    const overmap_special& special, const tripoint_om_omt& p, om_direction::type dir,
    const bool must_be_unexplored) const -> bool {
    assert(dir != om_direction::type::invalid);

    if (!special.id) { return false; }

    if ((!active_special_trial || active_special_trial->target != this)
        && special.has_flag("GLOBALLY_UNIQUE")
        && get_overmapbuffer(dimension_id_).contains_unique_special(special.id)) {
        return false;
    }

    const auto& footprint = special.footprint(dir);
    if (!footprint.fits(p)) { return false; }
    const auto& locations = special.required_locations();
    // Scenario and mission repairs run after the ordinary placement pass, including
    // prepared starts that bypass the property overlay entirely.
    const auto* repair = regional_plan::recording;
    const bool large_repair =
        repair && repair->job.map.get() == this
        && std::ranges::count_if(footprint.offsets, [](const auto& offset) {
               return offset.z() == 0;
           }) >= site_placement::large_surface_area;
    for (std::size_t i = 0; i < locations.size(); ++i) {
        const auto tile = p + footprint.offsets[i];
        if (large_repair && tile.z() == 0
            && repair->job.layout.clearance.near_landmark(tile.xy())) {
            return false;
        }
        if (unique_site_tiles.contains(tile)) { return false; }
        const auto& terrain = ter(tile);
        if (!(locations[i].can_be_placed_on(terrain)
              || (tile.z() != 0 && terrain == get_default_terrain(tile.z())))) {
            return false;
        }
        if (must_be_unexplored && is_omt_generated(tile)) { return false; }
    }
    return true;
}

// checks around the selected point to see if the special can be placed there
auto overmap::place_special(
    const overmap_special& special, const tripoint_om_omt& p, om_direction::type dir,
    const city& cit, const bool must_be_unexplored, const bool force,
    const planned_special_geometry* plan, bool surface_connections_prepared,
    bool all_connections_prepared) -> std::vector<tripoint_om_omt> {
    assert(dir != om_direction::type::invalid);
    if (!force) { assert(can_place_special(special, p, dir, must_be_unexplored)); }

    if (!planning_region && (!plan || plan->record_unique) && special.has_flag("GLOBALLY_UNIQUE")) {
        if (!get_overmapbuffer(dimension_id_)
                 .add_unique_special(special.id, project_combine(loc, p))) {
            dbg(DL::Warn) << "Refused a duplicate placement of unique site " << special.id.str();
            return {};
        }
    }

    const bool grid = special.has_flag("ELECTRIC_GRID");
    auto* fluid_connections =
        special.has_flag("FLUID_GRID")
            ? (planning_region ? planned_fluid : &fluid_grid::connections_for(*this))
            : nullptr;

    auto result = plan ? plan->placement : special.place(*this, p, dir);
    if (plan) {
        for (const auto& [tile, terrain] : plan->tiles) { ter_set(tile, terrain); }
    }

    // Mapgen consults the matched join on each face, including alternate and vertical joins.
    for (const auto& [face, join] : result.joins_used) { joins_used.insert_or_assign(face, join); }

    // Combine fixed connections with mutable
    for (const overmap_special_connection& elem : special.connections) {
        if (all_connections_prepared) { break; }
        const tripoint_om_omt rp = p + om_direction::rotate(elem.p, dir);
        if (surface_connections_prepared && rp.z() == 0 && elem.connection.str() == "local_road") {
            continue;
        }
        cube_direction initial_dir = elem.initial_dir;
        if (initial_dir != cube_direction::last) { initial_dir = initial_dir + dir; }
        result.cons_used.push_back({elem.connection, {rp, initial_dir}});
    }

    // Place connection
    for (const placed_connection& elem : result.cons_used) {
        if (all_connections_prepared) { break; }
        if (!elem.connection) { continue; }
        const auto town = cit ? std::optional{cit.pos} : std::nullopt;
        const auto access =
            pending_unique_connection{elem.connection, elem.where.p, elem.where.dir, town};
        if (defer_unique_connections) {
            pending_unique_connections.push_back(access);
        } else {
            regional_plan::phase_timer connection_timer;
            connect_special(access, must_be_unexplored, result.omts_used);
            connection_timer.mark("special_links");
        }
    }

    // Link grid and mapgens
    const int args_index = mapgen_arg_storage.size();
    mapgen_arg_storage.emplace_back();
    mapgen_args_init_flags_.push_back(0);
    for (const tripoint_om_omt& location : result.omts_used) {
        mapgen_args_index[location] = args_index;
        overmap_special_placements[location] = special.id;
        if (grid || fluid_connections) {
            for (size_t i = 0; i < six_cardinal_directions.size(); i++) {
                const tripoint_om_omt other = location + six_cardinal_directions[i];
                if (std::find(result.omts_used.begin(), result.omts_used.end(), other)
                    != result.omts_used.end()) {
                    if (grid) { electric_grid_connections[location].set(i, true); }
                    if (fluid_connections) { (*fluid_connections)[location].set(i, true); }
                }
            }
        }
    }

    // Place spawns.
    const overmap_special_spawns& spawns = special.get_monster_spawns();
    if (spawns.group) {
        const int pop = rng(spawns.population.min, spawns.population.max);
        const int rad = rng(spawns.radius.min, spawns.radius.max);
        add_mon_group(
            mongroup(spawns.group, project_combine(pos(), project_to<coords::sm>(p)), rad, pop));
    }

    const auto place_nested =
        [&](const auto& offset, const overmap_special_id& child,
            const planned_special_geometry* nested_plan) {
            const auto tile = p + om_direction::rotate(offset, dir);
            if (nested_plan || can_place_special(*child, tile, dir, false)) {
                const auto written = place_special(
                    *child, tile, dir, get_nearest_city(tile), false, nested_plan != nullptr,
                    nested_plan);
                result.omts_used.insert(result.omts_used.end(), written.begin(), written.end());
            }
        };
    if (plan) {
        for (const auto& [offset, child] : plan->nested) {
            place_nested(offset, special.get_nested_specials().at(offset), child.get());
        }
    } else {
        for (const auto& [offset, child] : special.get_nested_specials()) {
            place_nested(offset, child, nullptr);
        }
    }

    return result.omts_used;
}

auto overmap::connect_special(
    const pending_unique_connection& access, bool must_be_unexplored,
    const std::vector<tripoint_om_omt>& site_tiles) -> bool {
    const auto& [id, endpoint, direction, town] = access;
    const auto& connection = *id;
    if (is_unique_site_reserved(endpoint) || !connection.can_start_at(ter(endpoint))) {
        return false;
    }
    const auto build = [&](auto&& attempt) {
        return unique_site_tiles.empty() ? attempt() : commit_city_access(attempt);
    };
    // A route through the site can overwrite a crossing or rotate a station away from
    // its stairs. build_connection also branches adjacent straight lines automatically.
    // Protect the sides without a port so those branches cannot split the site's tracks.
    // The pathfinder never changes z. Use the same flat index as the
    // property mask instead of hashing every visited neighbor.
    std::bitset<OMAPX * OMAPY> reserved;
    const auto reserve = [&](tripoint_om_omt tile) {
        if (inbounds(tile)) { reserved.set(surface_index(tile.xy())); }
    };
    for (const auto& tile : site_tiles) {
        if (tile.z() != endpoint.z()) { continue; }
        reserve(tile);
        const auto& terrain = ter(tile);
        if (connection.has(terrain) && terrain->is_linear()) {
            for (const auto dir : om_direction::all) {
                if (!om_lines::has_segment(terrain->get_line(), dir)) {
                    reserve(tile + om_direction::displace(dir));
                }
            }
        }
    }
    const auto permitted = [&](const tripoint_om_omt& tile) {
        return tile == endpoint || !reserved.test(surface_index(tile.xy()));
    };
    // A trapped connector can otherwise exhaust the map once per source.
    // Check the exit from the property before trying distant road origins.
    // Use a separate subtype scope so the probe does not consume route rolls.
    const auto has_exit = [&] {
        const auto probe_rng = scoped_rng(0);
        const auto probe_cache = overmap_connection::scoped_subtype_cache();
        return std::ranges::any_of(om_direction::all, [&](auto dir) {
            const auto adjacent = endpoint + om_direction::displace(dir);
            return inbounds(adjacent) && permitted(adjacent) && !is_unique_site_reserved(adjacent)
                && connection.pick_subtype_for(ter(adjacent));
        });
    };
    const bool trapped = planning_region && !has_exit();
    const auto link = [&](point_om_omt from) {
        if (trapped) { return false; }
        return build([&] {
            const auto path = lay_out_connection(
                connection, from, endpoint.xy(), endpoint.z(), must_be_unexplored, permitted);
            return build_connection(connection, path, endpoint.z(), direction);
        });
    };
    if (town && connection.get_layout() == overmap_connection_layout::city && link(*town)) {
        return true;
    }
    int attempts = 0;
    if (!trapped && connection_cache) {
        for (const auto& from : connection_cache->get_closests(id, endpoint.z(), endpoint.xy())) {
            if (link(from)) { return true; }
        }
    } else if (!trapped) {
        for (const auto& from : closest_points_first(endpoint, OMAPX)) {
            if (!inbounds(from) || std::ranges::contains(site_tiles, from)
                || !check_ot(connection.default_terrain.str(), ot_match_type::type, from)) {
                continue;
            }
            if (link(from.xy())) { return true; }
            if (++attempts > 10) { break; }
        }
    }
    if (direction == cube_direction::last) { return false; }
    pf::directed_path<point_om_omt> stub;
    stub.nodes.emplace_back(
        endpoint.xy(),
        om_direction::opposite(
            om_direction::from_cube(direction, "Up and down connections not yet supported")));
    return build([&] { return build_connection(connection, stub, endpoint.z()); });
}

void overmap::connect_unique_infrastructure(unsigned int seed) {
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    for (auto access : pending_unique_connections) {
        const auto& p = access.endpoint;
        if (p.z() != 0 && access.town && !access.connection->has(ter({*access.town, p.z()}))) {
            access.town.reset();
        }
        const auto rng = scoped_rng(
            overmap_generation::sample(overmap_generation::mix(area_seed, p.z()), {p.x(), p.y()}));
        const auto subtypes = overmap_connection::scoped_subtype_cache();
        if (!connect_special(access, false, {})) {
            dbg(DL::Warn) << "Failed unique site connection " << access.connection.str() << " in "
                          << loc.to_string() << " at " << p.to_string();
        }
    }
    pending_unique_connections.clear();
}
// Inside empty rock spawn some ores maybe
void overmap::spawn_ores(const tripoint_abs_omt& p) {
    // One in 15 at lowest level, goes up as you get closer to surface. Dig deep!
    if (one_in(65 - abs(5 * p.z()))) {
        std::string depth;
        switch (p.z()) {
            case -1:
            case -2:
            case -3: {
                depth = "shallow";
                break;
            }
            case -4:
            case -5:
            case -6:
            case -7: {
                depth = "medium";
                break;
            }
            case -8:
            case -9:
            case -10: {
                depth = "deep";
                break;
            }
            default: {
                depth = "how";
            }
        }
        weighted_int_list<std::string> ores;
        // ore_depth_to_rate in overmap.h
        for (const auto& [k, v] : ore_depth_to_rate.at(depth)) { ores.add(k, v); }
        std::string chosen = ores.pick()->c_str();
        std::vector<std::string> directions{"_north", "_east", "_south", "_west"};
        auto& owning_omb = get_overmapbuffer(dimension_id_);
        tripoint_om_omt local_pos = owning_omb.get_om_global(p).local;
        const auto target_sub(project_to<coords::sm>(p));
        std::string note_text(chosen);
        std::ranges::replace(note_text, '_', ' ');
        add_note(local_pos, string_format("Signs of %s ore nearby.", note_text));
        if (!(MAPBUFFER_REGISTRY.get(dimension_id_).lookup_submap(target_sub))) {
            // No overmap to replace, set the terrain and bail.
            ter_set(local_pos, oter_id("omt_ore_vein_" + chosen + directions[rand() % 4]));
            return;
        }
        /* Theres already overmap there, crap, hacky replace time!
         * begin edited editmap code TODO: Should probably just make this a
         * function, if there is one, I couldnt find it. Bascially "regenerates" an OM tile.
         */
        map& here = get_map();
        owning_omb.ter_set(p, oter_id("omt_ore_vein_" + chosen + directions[rand() % 4]));
        mapbuffer generated_buffer;
        generated_buffer.set_dimension_id(dimension_id_);
        mapgen_constructor generated_map(generated_buffer);
        generated_map.generate(p, calendar::turn);

        here.set_transparency_cache_dirty(p.z());
        here.set_outside_cache_dirty(p.z());
        here.set_floor_cache_dirty(p.z());
        here.set_absorption_cache_dirty(p.z());
        here.set_pathfinding_cache_dirty(p.z());
        here.set_suspension_cache_dirty(p.z());

        here.clear_vehicle_cache();
        here.clear_vehicle_list(p.z());

        for (const auto offset :
             point_range<point_omt_sm>(point_omt_sm::zero(), point_omt_sm(1, 1))) {
            const auto dest_pos = target_sub + offset.raw();

            submap* destsm = MAPBUFFER_REGISTRY.get(dimension_id_).lookup_submap(dest_pos);
            submap* srcsm = generated_buffer.lookup_submap_in_memory(dest_pos);
            if (destsm == nullptr || srcsm == nullptr) { continue; }

            submap::swap(*destsm, *srcsm);

            for (auto& veh : destsm->vehicles) { veh->abs_sm_pos = dest_pos; }

            if (!destsm->spawns.empty()) { // trigger spawnpoints
                here.spawn_monsters(true);
            }
        }

        // Since we cleared the vehicle cache of the whole z-level (not just the generate map), we
        // add it back here
        for (const auto x : std::views::iota(0, here.getmapsize())) {
            for (const auto y : std::views::iota(0, here.getmapsize())) {
                const auto dest_pos = tripoint_bub_sm(x, y, p.z());
                const submap* destsm = here.get_mapbuffer().lookup_submap_in_memory(
                    map_local_to_abs(here, dest_pos));
                here.update_vehicle_list(destsm, p.z()); // update real map's vcaches
            }
        }

        here.reset_vehicle_cache();
        /* end edited editmap code*/
    }
}

namespace {

struct rural_frontage {
    struct slot {
        tripoint_om_omt road;
        bool arterial;
        bool collector;
        bool junction;
        std::uint32_t patch;
        std::uint32_t order;
    };
    std::vector<slot> homestead_slots;
    std::vector<slot> industrial_slots;
    std::vector<slot> arterial_slots;
    std::vector<bool> connected = std::vector<bool>(OMAPX * OMAPY);
    const std::bitset<OMAPX * OMAPY>& developed;

    rural_frontage(const overmap& om, const std::bitset<OMAPX * OMAPY>& developed)
        : developed(developed) {
        static const overmap_connection_id road("local_road");
        const auto components = road_network::label_components(om);
        const auto destinations = road_network::destination_components(om, components);
        const auto seed = overmap_generation::sample(0, {om.pos().x(), om.pos().y()});
        for (const auto& [p, component] : components) {
            if (p.z() != 0 || !destinations.contains(component) || !overmap::inbounds(p, 2)
                || !om.ter(p)->is_linear() || !road->has(om.ter(p)) || om.overmap_special_at(p)
                || developed.test(surface_index(p.xy()))) {
                continue;
            }
            connected[surface_index(p.xy())] = true;
            const auto patch = road_network::rural_frontage_patch(seed, p.xy());
            int degree = 0;
            bool arterial = false;
            bool collector = false;
            for (const auto direction : om_direction::all) {
                const auto edge = om.road_class_at(p, p + om_direction::displace(direction));
                if (edge) {
                    ++degree;
                    arterial |= *edge == road_network::road_class::arterial;
                    collector |= *edge == road_network::road_class::collector;
                }
            }
            const auto entry =
                slot{p,           arterial, collector,
                     degree >= 3, patch,    overmap_generation::sample(seed, {p.x(), p.y()})};
            if (patch % 3 != 0) { homestead_slots.push_back(entry); }
            industrial_slots.push_back(entry);
            if (arterial) { arterial_slots.push_back(entry); }
        }
        std::ranges::sort(homestead_slots, {}, [](const auto& s) {
            return std::tuple{s.arterial, !s.collector, s.patch, s.order, s.road};
        });
        std::ranges::sort(industrial_slots, {}, [](const auto& s) {
            return std::tuple{!s.collector, !s.arterial, !s.junction, s.patch, s.order, s.road};
        });
        std::ranges::sort(arterial_slots, {}, [](const auto& s) {
            return std::tuple{!s.junction, s.patch, s.order, s.road};
        });
    }

    auto has_road(tripoint_om_omt p) const -> bool {
        return p.z() == 0 && overmap::inbounds(p) && connected[surface_index(p.xy())];
    }
};

struct special_city_limits {
    struct settlement {
        const city* town;
        point_rel_omt shift;
        citygen::development_footprint footprint;
        bool qualifies;
    };

    const overmap_special& special;
    std::vector<settlement> footprints;
    bool need_city;
    bool check_minimum;
    int max_per_city = 0;
    std::unordered_map<const city*, int> counts;

    special_city_limits(
        const overmap_special& special, point_abs_om area, std::span<const city> local,
        std::span<const city> neighbors, int amount)
        : special(special),
          need_city(special.requires_city()),
          check_minimum(special.get_constraints().city_distance.min > 0) {
        if (!need_city && !check_minimum) { return; }
        footprints.reserve(local.size() + neighbors.size());
        for (const auto towns : {local, neighbors}) {
            for (const auto& town : towns) {
                const auto cell = project_remain<coords::om>(project_combine(area, town.pos));
                auto planned = town;
                planned.pos = cell.remainder;
                const bool qualifies =
                    !need_city || special.get_constraints().city_size.contains(town.size);
                footprints.push_back(
                    {&town, point_rel_omt(town.pos.raw() - planned.pos.raw()),
                     citygen::development_footprint(planned, cell.quotient), qualifies});
                if (need_city && qualifies) { counts.emplace(&town, 0); }
            }
        }
        if (!counts.empty()) {
            max_per_city = (amount + static_cast<int>(counts.size()) - 1) / counts.size();
        }
    }

    auto choose(tripoint_om_omt p) const -> std::optional<const city*> {
        if (!need_city && !check_minimum) { return nullptr; }
        const auto& distance = special.get_constraints().city_distance;
        const city* nearest = nullptr;
        int best = INT_MAX;
        for (const auto& entry : footprints) {
            const auto tile = p.xy() - entry.shift;
            const auto bounds = entry.footprint.bounds();
            const int cutoff = std::
                max(std::max(0, distance.min) - 1,
                    entry.qualifies ? std::min(distance.max, best - 1) : -1);
            if (cutoff < 0 || bounds.p_min.x() - tile.x() > cutoff
                || bounds.p_min.y() - tile.y() > cutoff || tile.x() - bounds.p_max.x() >= cutoff
                || tile.y() - bounds.p_max.y() >= cutoff) {
                continue;
            }
            const int gap = entry.footprint.distance_to(tile);
            if (gap < distance.min) { return std::nullopt; }
            if (gap < best && gap <= distance.max && entry.qualifies) {
                best = gap;
                nearest = entry.town;
            }
            if (best == distance.min && !check_minimum) { break; }
        }
        if (need_city && (!nearest || counts.at(nearest) >= max_per_city)) { return std::nullopt; }
        return nearest;
    }

    void record(const city* nearest) {
        if (need_city) { ++counts.at(nearest); }
    }
};

} // namespace

// Points list maintaining custom order, and allowing fast removal by coordinates
struct specials_overlay {
    // Candidate order is immutable. A bit per tile tracks claims without
    // allocating and unlinking one list node for every surface cell.
    std::span<const tripoint_om_omt> order;
    std::bitset<OMAPX * OMAPY> available;
    std::optional<rural_frontage> rural;
    const std::unordered_set<tripoint_om_omt>* road_approaches = nullptr;
    const std::vector<bool>* agricultural_land = nullptr;
    site_placement::surface_clearance* clearance = nullptr;
    std::optional<std::span<const city>> planned_cities;
    std::span<const city> neighboring_towns;
    special_city_limits* city_limits = nullptr;
    std::map<overmap_special_id, std::vector<point_om_omt>>* placed_families = nullptr;
    overmap_special_id family;
    rural_context context = rural_context::none;
    bool require_frontage = false;
    bool skip_frontage = false;
    std::optional<point_abs_omt> start_center;

    explicit specials_overlay(std::vector<tripoint_om_omt>& points): order(points) {
        shuffle_overmap(points.begin(), points.end());
        for (auto p : order) { available.set(surface_index(p.xy())); }
    }
    auto contains(tripoint_om_omt p) const -> bool {
        return overmap::inbounds(p) && available.test(surface_index(p.xy()));
    }
    void erase(tripoint_om_omt p) {
        if (overmap::inbounds(p)) { available.reset(surface_index(p.xy())); }
    }
    auto reserves_road(tripoint_om_omt p) const -> bool {
        return (road_approaches && road_approaches->contains(p))
            || (agricultural_land && p.z() == 0 && overmap::inbounds(p)
                && (*agricultural_land)[surface_index(p.xy())]);
    }

    auto overlaps_clearance(tripoint_om_omt p, site_placement::relationship kind, bool large) const
        -> bool {
        return clearance && p.z() == 0 && overmap::inbounds(p)
            && clearance->blocks(p.xy(), kind, large);
    }

    void claim_property(std::span<const tripoint_om_omt> tiles, rural_context kind) {
        if (!clearance) { return; }
        std::vector<point_om_omt> surface;
        for (const auto dest : tiles) {
            if (dest.z() == 0 && overmap::inbounds(dest)) { surface.push_back(dest.xy()); }
        }
        std::ranges::sort(surface, std::less{});
        const auto duplicates = std::ranges::unique(surface);
        surface.erase(duplicates.begin(), duplicates.end());
        clearance->claim(surface, property_relationship(kind));
    }
};

namespace {

auto rural_site_fits(
    const overmap& om, const overmap_special& special, const specials_overlay& points,
    rural_context context, tripoint_om_omt origin, om_direction::type rotation,
    std::span<const overmap_special_locations> locations, const auto& has_access,
    bool must_be_unexplored = false) -> bool {
    const auto& frontage = *points.rural;
    if (!overmap::inbounds(origin, 1) || frontage.developed.test(surface_index(origin.xy()))) {
        return false;
    }
    const auto kind = property_relationship(context);
    const bool large =
        std::ranges::count_if(locations, [](const auto& location) { return location.p.z() == 0; })
        >= site_placement::large_surface_area;
    const bool access = std::ranges::all_of(special.connections, [&](const auto& con) {
        const auto at = origin + om_direction::rotate(con.p, rotation);
        return overmap::inbounds(at) && !om.is_unique_site_reserved(at)
            && !om.overmap_special_at(at)
            && (rural_road_access(con) ? has_access(at)
                : con.existing         ? belongs_to_connection(con.connection, om.ter(at))
                                       : con.connection->can_start_at(om.ter(at)));
    });
    return access
        && std::ranges::none_of(
               locations,
               [&](const auto& location) {
                   const auto at = origin + om_direction::rotate(location.p, rotation);
                   return !overmap::inbounds(at, 1) || points.reserves_road(at)
                       || om.overmap_special_at(at) || om.is_unique_site_reserved(at)
                       || (at.z() == 0
                           && (points.overlaps_clearance(at, kind, large)
                               || road_network::is_road(om, at)
                               || frontage.developed.test(surface_index(at.xy()))));
               })
        && om.can_place_special(special, origin, rotation, must_be_unexplored);
}

void prepare_rural_access(
    overmap& om, const overmap_special& special, tripoint_om_omt origin,
    om_direction::type rotation) {
    for (const auto& con : special.connections) {
        if (!rural_road_access(con) || con.initial_dir == cube_direction::last) { continue; }
        const auto at = origin + om_direction::rotate(con.p, rotation);
        const auto toward_site = om_direction::opposite(
            om_direction::from_cube(con.initial_dir + rotation, "Expected surface road access"));
        const auto& road = om.ter(at);
        om.ter_set(
            at,
            road->get_type_id()->get_linear(om_lines::set_segment(road->get_line(), toward_site)));
    }
}

struct reservation_trial {
    planned_special_geometry geometry;
    std::map<tripoint_om_omt, oter_id> before;
};

/// Preview the full terrain write set, including mutable and nested pieces.
auto preview_reservation(
    overmap& preview, const overmap_special& special, tripoint_om_omt origin,
    om_direction::type rotation, unsigned int seed, const std::vector<tripoint_om_omt>& preparation,
    bool reject_incomplete = false, const std::function<bool(tripoint_om_omt)>& available = {})
    -> reservation_trial {
    auto result = reservation_trial{};
    auto trial =
        special_trial{.target = &preview, .before = {}, .reject_incomplete = reject_incomplete};
    trial.available = available ? &available : nullptr;
    const auto rollback_on_failure = on_out_of_scope([&] {
        for (const auto& [tile, terrain] : trial.before) { preview.ter_set(tile, terrain); }
    });
    const auto restore_trial = restore_on_out_of_scope(active_special_trial);
    active_special_trial = &trial;
    for (const auto& tile : preparation) {
        preview.ter_set(tile, special.unique_fallback_terrain().id());
        result.geometry.tiles.emplace(tile, preview.ter(tile));
    }
    const auto placement_rng = scoped_rng(seed);
    // A standalone preview needs one undo log. Nested pieces still need
    // separate write sets for replay, including overlaps with their parent.
    if (preparation.empty() && special.get_nested_specials().empty()) {
        result.geometry.placement = special.place(preview, origin, rotation);
        for (const auto& [where, previous] : trial.before) {
            result.geometry.tiles.emplace(where, preview.ter(where));
        }
        result.before.swap(trial.before);
        return result;
    }
    const auto plan_geometry =
        [&](auto&& plan_geometry, const overmap_special& definition, tripoint_om_omt tile,
            planned_special_geometry& geometry) -> void {
        auto writes = special_trial{
            .target = &preview,
            .before = {},
            .parent = active_special_trial,
            .reject_incomplete = reject_incomplete,
            .available = trial.available};
        const auto restore_writes = restore_on_out_of_scope(active_special_trial);
        active_special_trial = &writes;
        geometry.placement = definition.place(preview, tile, rotation);
        for (const auto& [where, previous] : writes.before) {
            geometry.tiles.insert_or_assign(where, preview.ter(where));
        }
        const auto& children = definition.get_nested_specials();
        auto offsets = std::vector<tripoint_rel_omt>();
        for (const auto& [offset, child] : children) { offsets.push_back(offset); }
        std::ranges::sort(offsets, {}, [](const auto& offset) {
            return std::tuple{offset.x(), offset.y(), offset.z()};
        });
        for (const auto& offset : offsets) {
            const auto& child = *children.at(offset);
            const auto child_tile = tile + om_direction::rotate(offset, rotation);
            if (!preview.can_place_special(child, child_tile, rotation, false)) { continue; }
            auto child_plan = std::make_unique<planned_special_geometry>();
            plan_geometry(plan_geometry, child, child_tile, *child_plan);
            geometry.placement.complete &= child_plan->placement.complete;
            geometry.nested.emplace(offset, std::move(child_plan));
        }
    };
    plan_geometry(plan_geometry, special, origin, result.geometry);
    result.before.swap(trial.before);
    return result;
}

} // namespace

auto overmap::preview_city_property(
    const overmap_special& special, tripoint_om_omt origin, om_direction::type rotation,
    unsigned int seed, std::vector<tripoint_om_omt>& tiles,
    std::vector<tripoint_om_omt>* road_endpoints)
    -> std::shared_ptr<const planned_special_geometry> {
    if (!can_place_special(special, origin, rotation, false)) { return {}; }
    auto trial = preview_reservation(*this, special, origin, rotation, seed, {}, true);
    for (const auto& [tile, terrain] : trial.before) { ter_set(tile, terrain); }
    if (!trial.geometry.placement.complete || trial.geometry.placement.omts_used.empty()) {
        return {};
    }
    if (road_endpoints) {
        for (const auto& con : special.connections) {
            if (rural_road_access(con)) {
                road_endpoints->push_back(origin + om_direction::rotate(con.p, rotation));
            }
        }
        for (const auto& con : trial.geometry.placement.cons_used) {
            if (con.where.p.z() == 0 && con.connection.str() == "local_road") {
                road_endpoints->push_back(con.where.p);
            }
        }
    }
    tiles = trial.geometry.placement.omts_used;
    for (const auto& [tile, terrain] : trial.geometry.tiles) { tiles.push_back(tile); }
    std::ranges::sort(tiles, std::less{});
    const auto duplicates = std::ranges::unique(tiles);
    tiles.erase(duplicates.begin(), duplicates.end());
    return std::make_shared<const planned_special_geometry>(std::move(trial.geometry));
}

auto overmap::prepare_city_connections(
    const overmap_special& special, tripoint_om_omt origin, om_direction::type rotation,
    const city& town, const planned_special_geometry& geometry,
    const std::unordered_set<tripoint_om_omt>& reservations) -> bool {
    const auto prepare = [&](const overmap_connection_id& id, tripoint_om_omt endpoint,
                             cube_direction direction, bool existing) {
        if (!id || !inbounds(endpoint, 1) || is_unique_site_reserved(endpoint)
            || geometry.tiles.contains(endpoint)) {
            return false;
        }
        const auto& connection = *id;
        if (endpoint.z() == 0 && id.str() == "local_road") {
            if (!connection.has(ter(endpoint))
                || std::ranges::none_of(om_direction::all, [&](const auto dir) {
                       return road_network::
                           linked(*this, endpoint, endpoint + om_direction::displace(dir));
                   })) {
                return false;
            }
            if (direction != cube_direction::last && ter(endpoint)->is_linear()) {
                const auto toward_site = om_direction::opposite(
                    om_direction::from_cube(direction, "Expected surface road access"));
                const auto& terrain = ter(endpoint);
                ter_set(endpoint,
                        terrain->get_type_id()->get_linear(
                            om_lines::set_segment(terrain->get_line(), toward_site)));
            }
            return true;
        }
        if (connection.has(ter(endpoint))) { return true; }
        if (existing || !connection.can_start_at(ter(endpoint))) { return false; }
        const auto permitted = [&](tripoint_om_omt p) {
            return inbounds(p, 1) && !is_unique_site_reserved(p) && !geometry.tiles.contains(p)
                && !reservations.contains(p) && !overmap_special_placements.contains(p);
        };
        const auto connect = [&](point_om_omt from) {
            const auto path =
                lay_out_connection(connection, from, endpoint.xy(), endpoint.z(), false, permitted);
            return path.nodes.size() > 1 && commit_city_access([&] {
                       return build_connection(connection, path, endpoint.z(), direction);
                   });
        };
        int attempts = 0;
        const int radius = std::clamp(2 * town.size, 10, 48);
        for (const auto& from : closest_points_first(endpoint, radius)) {
            if (!permitted(from) || !connection.has(ter(from))) { continue; }
            if (connect(from.xy())) { return true; }
            if (++attempts == 5) { break; }
        }
        if (endpoint.z() < 0 && direction != cube_direction::last && permitted(endpoint)) {
            pf::directed_path<point_om_omt> stub;
            stub.nodes.emplace_back(
                endpoint.xy(),
                om_direction::opposite(
                    om_direction::from_cube(direction, "Expected underground site access")));
            return build_connection(connection, stub, endpoint.z());
        }
        return false;
    };
    return std::ranges::all_of(
               special.connections,
               [&](const auto& connection) {
                   const auto direction =
                       connection.initial_dir == cube_direction::last
                           ? cube_direction::last
                           : connection.initial_dir + rotation;
                   return prepare(
                       connection.connection, origin + om_direction::rotate(connection.p, rotation),
                       direction, connection.existing);
               })
        && std::ranges::all_of(geometry.placement.cons_used, [&](const auto& connection) {
               return prepare(
                   connection.connection, connection.where.p, connection.where.dir, false);
           });
}

auto overmap::place_special_custom(
    const overmap_special& special, std::vector<tripoint_om_omt>& points, unsigned int world_seed)
    -> int {
    if (load_failed) { return 0; }
    const auto restore_seed = restore_on_out_of_scope(generation_world_seed);
    generation_world_seed = world_seed;
    if (!special.has_flag("GLOBALLY_UNIQUE")) {
        auto target = std::make_unique<specials_overlay>(points);
        return place_special_attempt(special, 1, *target, true);
    }

    auto seed = world_seed;
    for (const auto byte : dimension_id_.str()) {
        seed = overmap_generation::mix(seed, static_cast<unsigned char>(byte));
    }
    for (const auto byte : special.id.str()) {
        seed = overmap_generation::mix(seed, static_cast<unsigned char>(byte));
    }
    seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    const auto placement_rng = scoped_rng(seed);
    const auto subtype_cache = overmap_connection::scoped_subtype_cache();
    const auto city_limits = special_city_limits(special, pos(), cities, {}, 1);
    const auto settlements = settlement_footprints(*this);
    auto properties = std::map<int, std::vector<point_om_omt>>();
    for (const auto& [tile, instance] : mapgen_args_index) {
        if (tile.z() == 0 && !road_network::is_road(*this, tile)
            && !in_footprint(settlements, tile.xy())) {
            properties[instance].push_back(tile.xy());
        }
    }
    auto clearance = site_placement::surface_clearance();
    for (const auto& [instance, tiles] : properties) {
        clearance.claim(tiles, site_placement::relationship::independent);
    }
    // On-demand sites were not participants in the frozen border reservations.
    clearance.enable_border();
    shuffle_overmap(points.begin(), points.end());
    for (const auto& origin : points) {
        const auto& city = get_nearest_city(origin);
        if (!city_limits.choose(origin)) { continue; }
        const auto rotation = random_special_rotation(special, origin, true);
        if (rotation == om_direction::type::invalid) { continue; }

        const auto site_seed = overmap_generation::sample(seed, {origin.x(), origin.y()});
        auto trial = preview_reservation(*this, special, origin, rotation, site_seed, {}, true);
        for (const auto& [tile, terrain] : trial.before) { ter_set(tile, terrain); }
        const bool large =
            std::ranges::
                count_if(trial.before, [](const auto& change) { return change.first.z() == 0; })
            >= site_placement::large_surface_area;
        if (!trial.geometry.placement.complete || trial.geometry.placement.omts_used.empty()
            || std::ranges::any_of(trial.before, [&](const auto& change) {
                   const auto& tile = change.first;
                   return !inbounds(tile, 1) || overmap_special_placements.contains(tile)
                       || is_unique_site_reserved(tile) || is_omt_generated(tile)
                       || (tile.z() == 0
                           && (road_network::is_road(*this, tile)
                               || clearance.blocks(
                                   tile.xy(), site_placement::relationship::independent, large)));
               })) {
            continue;
        }

        const auto application_rng = scoped_rng(site_seed);
        return !place_special(special, origin, rotation, city, true, true, &trial.geometry).empty();
    }
    return 0;
}

auto overmap::place_special_attempt(
    const overmap_special& special, const int max, specials_overlay& points,
    const bool must_be_unexplored) -> int {
    if (max < 1) { return 0; }

    std::optional<special_city_limits> local_limits;
    auto& limits =
        points.city_limits
            ? *points.city_limits
            : local_limits.emplace(special, pos(), points.planned_cities.value_or(cities),
                                   points.neighboring_towns, max);
    if (limits.need_city && limits.counts.empty()) { return 0; }

    const bool large =
        std::ranges::
            count_if(special.required_locations(), [](const auto& loc) { return loc.p.z() == 0; })
        >= site_placement::large_surface_area;
    constexpr int sample_size = 8;
    constexpr int position_limit = 512;
    struct candidate {
        tripoint_om_omt origin;
        tripoint_om_omt anchor;
        om_direction::type rotation;
        const city* town;
        rural_context context;
        int score;
    };
    auto sample = std::vector<candidate>();
    sample.reserve(sample_size);
    const auto seed_for = [&](tripoint_om_omt origin, om_direction::type rotation) {
        const auto absolute = project_combine(pos(), origin.xy());
        const auto seed = overmap_generation::
            mix(generation_world_seed.value_or(0), static_cast<unsigned>(rotation));
        return overmap_generation::sample(seed, {absolute.x(), absolute.y()});
    };
    // Fixed, non-spreading properties write exactly their rotated footprint.
    // Select their terrain variants only once, when the lot is committed.
    const bool direct =
        !regional_plan::recording && special.get_subtype() == overmap_special_subtype::fixed
        && special.get_nested_specials().empty() && !special.has_flag("BLOB");
    const auto blocked = [&](tripoint_om_omt tile, rural_context context, bool actual_large) {
        return !inbounds(tile, 1) || points.reserves_road(tile) || is_unique_site_reserved(tile)
            || overmap_special_at(tile) || (must_be_unexplored && is_omt_generated(tile))
            || (tile.z() == 0 && road_network::is_road(*this, tile))
            || points.overlaps_clearance(tile, property_relationship(context), actual_large);
    };
    const auto consider =
        [&](tripoint_om_omt origin, tripoint_om_omt anchor, om_direction::type rotation,
            const city* town, rural_context context, int score) {
            if (std::ssize(sample) == sample_size) { return; }
            if (points.start_center
                && std::ranges::any_of(special.footprint(rotation).offsets, [&](const auto& offset) {
                       const auto tile = project_combine(pos(), (origin + offset).xy());
                       const auto delta = tile - *points.start_center;
                       return delta.x() * delta.x() + delta.y() * delta.y()
                            > start_locations::start_radius * start_locations::start_radius;
                   })) {
                return;
            }
            for (const auto& con : special.connections) {
                const auto endpoint = origin + om_direction::rotate(con.p, rotation);
                if (belongs_to_connection(con.connection, ter(endpoint))) { score += 6; }
            }
            if (points.placed_families) {
                const auto previous = points.placed_families->find(points.family);
                if (previous != points.placed_families->end()) {
                    int distance = 24;
                    for (auto placed : previous->second) {
                        distance = std::min(distance, square_dist(origin.xy(), placed));
                    }
                    score += context == rural_context::none ? distance / 2 : (24 - distance) / 4;
                }
            }
            sample.push_back({origin, anchor, rotation, town, context, score});
        };
    const auto commit = [&] {
        if (sample.empty()) { return false; }
        const int best = std::ranges::max(sample | std::views::transform(&candidate::score));
        shuffle_overmap(sample.begin(), sample.end());
        std::ranges::stable_sort(sample, {}, [&](const auto& site) {
            return std::max(0, best - 2 - site.score);
        });
        for (const auto& site : sample) {
            if (!limits.choose(site.origin)) { continue; }
            const auto seed = seed_for(site.origin, site.rotation);
            reservation_trial trial;
            if (direct) {
                const auto& offsets = special.footprint(site.rotation).offsets;
                if (offsets.empty() || std::ranges::any_of(offsets, [&](const auto& offset) {
                        return blocked(site.origin + offset, site.context, large);
                    })) {
                    continue;
                }
            } else {
                trial =
                    preview_reservation(*this, special, site.origin, site.rotation, seed, {}, true);
                for (const auto& [tile, previous] : trial.before) { ter_set(tile, previous); }
                const bool actual_large =
                    std::ranges::count_if(
                        trial.before, [](const auto& change) { return change.first.z() == 0; })
                    >= site_placement::large_surface_area;
                if (!trial.geometry.placement.complete || trial.geometry.placement.omts_used.empty()
                    || std::ranges::any_of(trial.before, [&](const auto& change) {
                           return blocked(change.first, site.context, actual_large);
                       })) {
                    continue;
                }
            }
            const auto nearest =
                !limits.need_city && !limits.check_minimum
                    ? &get_nearest_city(site.origin)
                    : site.town;
            const bool preferred = site.context != rural_context::none;
            if (preferred) { prepare_rural_access(*this, special, site.origin, site.rotation); }
            const auto rng = scoped_rng(seed);
            const auto result = place_special(
                special, site.origin, site.rotation,
                nearest && inbounds(tripoint_om_omt{nearest->pos, 0}) ? *nearest : city{},
                must_be_unexplored, false, direct ? nullptr : &trial.geometry, preferred);
            if (result.empty()) { continue; }
            if (regional_plan::recording) {
                const bool valid_town = nearest && inbounds(tripoint_om_omt{nearest->pos, 0});
                regional_plan::recording->sites.push_back(
                    {special.id,
                     site.origin,
                     static_cast<int>(site.rotation),
                     seed,
                     valid_town ? nearest->pos : point_om_omt{},
                     valid_town ? nearest->size : -1,
                     {},
                     std::make_shared<planned_special_geometry>(std::move(trial.geometry))});
            }
            limits.record(nearest);
            if (points.placed_families) {
                (*points.placed_families)[points.family].push_back(site.origin.xy());
            }
            auto footprint = result;
            for (const auto& [tile, before] : trial.before) { footprint.push_back(tile); }
            points.claim_property(footprint, site.context);
            for (const auto dest : footprint) {
                if (dest.z() == 0) { points.erase(dest); }
            }
            points.erase(site.anchor);
            return true;
        }
        return false;
    };
    int placed = 0;
    const auto& locations = special.required_locations();
    const auto surface = std::ranges::find_if(locations, [](const auto& location) {
        return location.p.z() == 0;
    });
    const auto root = std::ranges::find_if(locations, [](const auto& loc) {
        return loc.p == tripoint_rel_omt{};
    });
    const auto primary = std::ranges::find_if(special.connections, rural_road_access);
    const auto full = [&] { return std::ssize(sample) == sample_size; };
    while (placed < max) {
        sample.clear();
        int examined = 0;
        if (points.rural && !points.skip_frontage && points.context != rural_context::none
            && primary != special.connections.end() && surface != locations.end()) {
            const auto& frontage = *points.rural;
            const auto context = points.context;
            const auto& slots =
                context == rural_context::roadside ? frontage.arterial_slots
                : context == rural_context::industrial
                    ? frontage.industrial_slots
                    : frontage.homestead_slots;
            for (const auto& slot : slots) {
                if (++examined > position_limit || full()) { break; }
                for (const auto rotation : om_direction::all) {
                    if (rotation != om_direction::type::north && !special.is_rotatable()) { break; }
                    const auto origin = slot.road - om_direction::rotate(primary->p, rotation);
                    const auto anchor = origin + om_direction::rotate(surface->p, rotation);
                    if (!inbounds(anchor, 1) || !points.contains(anchor)
                        || !surface->can_be_placed_on(ter(anchor))) {
                        continue;
                    }
                    const auto nearest = limits.choose(origin);
                    if (nearest
                        && rural_site_fits(
                            *this, special, points, context, origin, rotation, locations,
                            [&](auto at) {
                                return frontage.has_road(at) && road_network::is_road(*this, at);
                            },
                            must_be_unexplored)) {
                        consider(origin, anchor, rotation, *nearest, context,
                                 (slot.collector ? 3 : 0) + (slot.junction ? 2 : 0));
                    }
                }
            }
            if (commit()) {
                ++placed;
                continue;
            }
        }
        if (points.require_frontage) { break; }
        sample.clear();
        examined = 0;
        const auto check = [&](tripoint_om_omt origin, om_direction::type planned, int score) {
            if (root != locations.end()
                && (!root->can_be_placed_on(ter(origin)) || overmap_special_at(origin)
                    || points.reserves_road(origin)
                    || points.overlaps_clearance(
                        origin, site_placement::relationship::independent, large))) {
                return;
            }
            const auto nearest = limits.choose(origin);
            if (!nearest) { return; }
            const auto rotation =
                planned == om_direction::type::invalid
                    ? random_special_rotation(special, origin, must_be_unexplored)
                    : planned;
            if (rotation == om_direction::type::invalid
                || (planned != om_direction::type::invalid
                    && !can_place_special(special, origin, rotation, must_be_unexplored))
                || std::ranges::any_of(special.footprint(rotation).offsets, [&](const auto& offset) {
                       const auto tile = origin + offset;
                       return points.reserves_road(tile) || overmap_special_at(tile)
                           || points.overlaps_clearance(
                               tile, site_placement::relationship::independent, large);
                   })) {
                return;
            }
            for (const auto dir : om_direction::all) {
                const auto near = origin + om_direction::displace(dir);
                if (inbounds(near) && ter(near) == ter(origin)) { ++score; }
            }
            consider(origin, origin, rotation, *nearest, rural_context::none, score);
        };
        if (points.clearance) {
            for (const auto& [id, origin, rotation] : points.clearance->border_origins) {
                if (full()) { break; }
                if (id == special.id.str() && points.contains(origin)) {
                    check(origin, rotation, 3);
                }
            }
        }
        for (const auto origin : points.order) {
            if (!points.contains(origin)) { continue; }
            if ((!must_be_unexplored && ++examined > position_limit) || full()) { break; }
            check(origin, om_direction::type::invalid, 0);
        }
        if (!commit()) { break; }
        ++placed;
    }
    return placed;
}

void overmap::place_planned_uniques(
    overmap_special_batch& enabled_specials, const overmap_generation::inputs& inputs,
    unsigned int dimension_seed, regional_roads::planner* destination_roads,
    site_placement::surface_clearance& clearance, unique_site_query* query) {
    using relation = site_placement::relationship;
    auto specials = std::vector<overmap_special_placement*>();
    for (auto& entry : enabled_specials) {
        if (entry.special_details->has_flag("GLOBALLY_UNIQUE")
            && !entry.special_details->has_flag("ON_DEMAND_UNIQUE")) {
            specials.push_back(&entry);
        }
    }
    constexpr std::array<std::string_view, 6> major_quest_sites{
        "evac_center", "ranch_camp", "hub_01", "Necropolis", "Central Lab", "bandit_camp"};
    constexpr int major_site_separation = 180;
    constexpr int unique_site_separation = 60;
    const auto configured_city_size = get_mapgen_settings().city_spec.city_size;
    const auto city_size = configured_city_size >= 0 ? configured_city_size : inputs.city_size;
    const auto priority = [](const overmap_special_placement* entry) {
        const auto& special = *entry->special_details;
        constexpr std::array<std::string_view, 8>
            quests{"evac_center",         "hub_01",     "Occupied Chem Lab", "ranch_camp",
                   "Occupied Lumbermill", "Necropolis", "Central Lab",       "bandit_camp"};
        const auto rank = std::ranges::find(quests, special.id.str()) - quests.begin();
        return std::tuple{!special.has_flag("REQUIRED_UNIQUE"), !special.use_absolute_spawn_loc(),
                          rank, special.id.str()};
    };
    std::ranges::sort(specials, {}, priority);
    const auto anchor = [](const overmap_special& special) {
        return special.use_absolute_spawn_loc() ? special.absolute_spawn_loc() : point_abs_om{};
    };
    const auto radius = [](const overmap_special& special) {
        const auto search = special.use_absolute_spawn_loc() ? 0 : special.unique_search_radius();
        return search + (special.has_flag("SPANS_OVERMAPS") ? 1 : 0);
    };
    const auto covers = [&](const overmap_special& special, point_abs_om position) {
        return square_dist(anchor(special).raw(), position.raw()) <= radius(special);
    };
    auto needed = std::vector<overmap_special_placement*>();
    for (auto* entry : specials | std::views::reverse) {
        const auto& special = *entry->special_details;
        const auto conflicts_with_needed = [&](const auto* lower) {
            const auto& other = *lower->special_details;
            return square_dist(anchor(special).raw(), anchor(other).raw())
                <= radius(special) + radius(other) + 1;
        };
        if (square_dist(anchor(special).raw(), loc.raw()) <= radius(special) + 1
            || std::ranges::any_of(needed, conflicts_with_needed)) {
            needed.push_back(entry);
        }
    }
    const auto resolve_once = [&, dimension = dimension_id_](int revision, bool expand) {
        auto plan = overmap_unique_sites::plan{};
        struct area_preview {
            std::shared_ptr<overmap> terrain;
            std::unordered_set<tripoint_om_omt> reserved;
            std::unordered_set<tripoint_om_omt> occupied;
            std::unique_ptr<site_placement::surface_clearance> clearance;
            std::bitset<OMAPX * OMAPY> settled;
            std::optional<std::bitset<OMAPX * OMAPY>> mainland;
            std::optional<std::vector<city>> neighboring_towns;
            std::unordered_map<tripoint_om_omt, oter_id> edits;
            std::array<bool, 4> surveyed{};
        };
        auto areas = std::map<point_abs_om, area_preview>();
        auto recent = std::list<point_abs_om>();
        const auto get_area = [&](const point_abs_om& position) -> area_preview& {
            constexpr auto max_cached_previews = 4;
            auto& area = areas[position];
            if (area.terrain) {
                recent.splice(recent.begin(), recent, std::ranges::find(recent, position));
            } else {
                if (recent.size() == max_cached_previews) {
                    areas.at(recent.back()).terrain.reset();
                    recent.pop_back();
                }
                area.terrain = std::make_shared<overmap>(position, dimension);
                auto preview_batch = overmap_special_batch(position);
                area.terrain->generate(preview_batch, inputs, generation_stage::settlement_sites);
                for (const auto& town : settlement_footprints(*area.terrain)) {
                    const auto bounds = town.bounds();
                    for (int y = std::max(0, bounds.p_min.y());
                         y < std::min(OMAPY, bounds.p_max.y()); ++y) {
                        for (int x = std::max(0, bounds.p_min.x());
                             x < std::min(OMAPX, bounds.p_max.x()); ++x) {
                            const auto tile = point_om_omt{x, y};
                            if (town.contains(tile)) { area.settled.set(surface_index(tile)); }
                        }
                    }
                }
                for (const auto& exit :
                     area.terrain->connections_out.at(overmap_connection_id("local_road"))) {
                    area.occupied.insert(exit);
                }
                for (const auto& [tile, terrain] : area.edits) {
                    area.terrain->ter_set(tile, terrain);
                }
                recent.push_front(position);
            }
            return area;
        };

        const auto reserved_approach =
            [&](area_preview& area, point_abs_om region, tripoint_om_omt tile) {
                if (tile.z() != 0 && tile.z() != 1) { return false; }
                const std::array
                    depth{tile.y(), OMAPX - 1 - tile.x(), OMAPY - 1 - tile.y(), tile.x()};
                if (destination_roads) {
                    if (std::ranges::min(depth) >= static_cast<int>(destination_approach_tiles)) {
                        return area.occupied.contains(tile);
                    }
                    if (!area.surveyed[0]) {
                        const auto bounds = road_area(region);
                        const auto routes = destination_roads->routes_in(bounds);
                        const auto approach = reserve_road_approaches(routes, bounds);
                        area.occupied.insert(approach.begin(), approach.end());
                        area.surveyed.fill(true);
                    }
                    return area.occupied.contains(tile);
                }
                for (std::size_t side = 0; side < depth.size(); ++side) {
                    if (depth[side] > inland_depth || area.surveyed[side]) { continue; }
                    const auto neighbor = region + boundary_neighbors[side];
                    const auto border = overmap_generation::plan_border(
                        dimension_seed, {region.x(), region.y()}, {neighbor.x(), neighbor.y()},
                        OMAPX);
                    const auto& shared = survey_road_border(
                        region, side, inputs.world_seed, border, get_mapgen_settings(), false);
                    const auto& approach = shared.approaches[neighbor < region];
                    area.occupied.insert(approach.begin(), approach.end());
                    area.surveyed[side] = true;
                }
                return area.occupied.contains(tile);
            };

        const auto occupied = [](const area_preview& area, tripoint_om_omt tile, bool large) {
            return area.reserved.contains(tile) || area.occupied.contains(tile)
                || (tile.z() == 0
                    && (area.settled.test(surface_index(tile.xy()))
                        || (area.clearance
                            && area.clearance->blocks(tile.xy(), relation::independent, large))));
        };
        const auto reserve =
            [&](point_abs_om region, std::span<const tripoint_om_omt> footprint, bool large) {
                auto& local = areas.at(region).reserved;
                local.insert(footprint.begin(), footprint.end());
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        std::vector<point_om_omt> surface;
                        const point shift{-dx * OMAPX, -dy * OMAPY};
                        constexpr int gap = site_placement::max_clearance;
                        for (const auto tile : footprint) {
                            const auto p = tile.xy() + shift;
                            if (tile.z() == 0 && p.x() >= -gap && p.x() < OMAPX + gap
                                && p.y() >= -gap && p.y() < OMAPY + gap) {
                                surface.push_back(p);
                            }
                        }
                        if (surface.empty()) { continue; }
                        auto& target = areas[region + point{dx, dy}].clearance;
                        if (!target) {
                            target = std::make_unique<site_placement::surface_clearance>();
                        }
                        target->claim(surface, relation::independent, large);
                    }
                }
            };

        for (auto* entry : needed | std::views::reverse) {
            const auto& special = *entry->special_details;
            const auto fixed = special.use_absolute_spawn_loc();
            const auto required = special.has_flag("REQUIRED_UNIQUE");
            const auto spans = special.has_flag("SPANS_OVERMAPS");
            const auto& chance = special.get_constraints().occurrences;
            auto seed = dimension_seed;
            for (const auto byte : special.id.str()) {
                seed = overmap_generation::mix(seed, static_cast<unsigned char>(byte));
            }

            const auto center = anchor(special);
            const auto max_radius = radius(special) - static_cast<int>(spans);
            const int preferred = fixed ? 0 : required ? std::min(1, max_radius) : max_radius;
            const int limit = expand ? max_radius : preferred;
            if (revision > 0 && required && (!fixed || revision >= 2)) {
                seed = overmap_generation::mix(seed, revision);
            }
            auto search = std::vector<point_abs_om>();
            for (auto y = -limit; y <= limit; ++y) {
                for (auto x = -limit; x <= limit; ++x) { search.push_back(center + point{x, y}); }
            }
            const auto tier = [&](point_abs_om area) {
                return square_dist(center, area) <= preferred ? 0 : square_dist(center, area);
            };
            const auto placed_site = [&](std::string_view id) -> std::optional<point_abs_omt> {
                for (const auto& [area, sites] : plan.areas) {
                    for (const auto& site : sites) {
                        if (site.special.str() == id && site.geometry.record_unique) {
                            return project_combine(area, site.origin.xy());
                        }
                    }
                }
                return std::nullopt;
            };
            const auto refugee_center = placed_site("evac_center");
            const auto id = std::string_view(special.id.str());
            const bool major = std::ranges::contains(major_quest_sites, id);
            auto separation_sites = std::vector<std::pair<tripoint_abs_omt, int>>();
            for (const auto& [area, sites] : plan.areas) {
                for (const auto& site : sites) {
                    const auto other = std::string_view(site.special.str());
                    if (!site.geometry.record_unique
                        || (id == "ranch_camp" && other == "evac_center")
                        || (id == "evac_center" && other == "ranch_camp")) {
                        continue;
                    }
                    const auto separation =
                        major && std::ranges::contains(major_quest_sites, other)
                            ? major_site_separation
                            : unique_site_separation;
                    separation_sites.emplace_back(
                        project_combine(area, tripoint_om_omt(site.origin.xy(), 0)),
                        separation * separation);
                }
            }
            const auto parent =
                id == "Occupied Lumbermill" ? placed_site("ranch_camp")
                : id == "ranch_camp" || id == "Occupied Chem Lab"
                    ? refugee_center
                    : std::nullopt;
            const auto regional_rank = [&](point_abs_om area) {
                const auto random = overmap_generation::sample(seed, {area.x(), area.y()});
                const auto corner = project_to<coords::omt>(area);
                const auto center = corner + point{OMAPX / 2, OMAPY / 2};
                const int travel = parent ? square_dist(*parent, center) : 0;
                const int priority = parent ? travel / 80 : 0;
                return std::tuple{tier(area), priority, random, area};
            };
            std::ranges::sort(search, {}, regional_rank);

            std::optional<point_abs_omt> owen;
            if (id == "hub_01") {
                for (const auto& [area, sites] : plan.areas) {
                    for (const auto& site : sites) {
                        if (site.special.str() != "evac_center") { continue; }
                        for (const auto& [tile, terrain] : site.geometry.tiles) {
                            if (is_ot_match("evac_center_18", terrain, ot_match_type::type)) {
                                owen = project_combine(area, tile.xy());
                            }
                        }
                    }
                }
            }

            const auto& locations = special.required_locations();
            auto surface_checks = std::vector<std::size_t>();
            auto other_checks = std::vector<std::size_t>();
            for (std::size_t i = 0; i < locations.size(); ++i) {
                (locations[i].p.z() == 0 ? surface_checks : other_checks).push_back(i);
            }
            const bool large = surface_checks.size() >= site_placement::large_surface_area;
            auto screening_tiles = std::vector<std::size_t>();
            if (large) {
                for (const int flip : {-1, 1}) {
                    const auto corners =
                        std::ranges::minmax_element(surface_checks, {}, [&](std::size_t i) {
                            return locations[i].p.x() + flip * locations[i].p.y();
                        });
                    screening_tiles.push_back(*corners.min);
                    screening_tiles.push_back(*corners.max);
                }
            }
            auto rectangles = std::array<half_open_rectangle<point_rel_omt>, om_direction::size>{};
            const bool rectangular =
                large && special.get_subtype() == overmap_special_subtype::fixed
                && std::ranges::all_of(
                    surface_checks,
                    [&](std::size_t i) {
                        return std::ranges::equal(
                            locations[i].locations, locations[surface_checks.front()].locations);
                    })
                && std::ranges::all_of(om_direction::all, [&](auto rotation) {
                       const auto& offsets = special.footprint(rotation).offsets;
                       const auto corners = [&](auto coordinate) {
                           return std::ranges::minmax(
                               surface_checks | std::views::transform([&](std::size_t i) {
                                   return coordinate(offsets[i]);
                               }));
                       };
                       const auto xs = corners([](const auto& p) { return p.x(); });
                       const auto ys = corners([](const auto& p) { return p.y(); });
                       rectangles[static_cast<std::size_t>(rotation)] =
                           {{xs.min, ys.min}, {xs.max + 1, ys.max + 1}};
                       return (xs.max - xs.min + 1) * (ys.max - ys.min + 1)
                           == std::ssize(surface_checks);
                   });
            const auto terrain_fits =
                [&](const overmap& preview, tripoint_om_omt tile,
                    const overmap_special_locations& location) {
                    const auto& terrain = preview.ter(tile);
                    return location.can_be_placed_on(terrain)
                        || (tile.z() != 0 && terrain == preview.get_default_terrain(tile.z()));
                };
            const auto fallback_fits =
                [&](const oter_id& terrain, const overmap_special_locations& location) {
                    return !terrain->is_linear() && !is_river_or_lake(terrain)
                        && location.can_be_placed_on(special.unique_fallback_terrain().id());
                };
            static const auto lake_surface = overmap_location_id("lake_surface");
            const bool needs_lake = !spans && std::ranges::any_of(locations, [&](const auto& loc) {
                return loc.p.z() == 0 && loc.locations.size() == 1
                    && *loc.locations.begin() == lake_surface;
            });
            const auto try_spanning_site =
                [&](point_abs_om owner, tripoint_om_omt origin, om_direction::type rotation,
                    bool fallback) {
                    const auto& shape = special.footprint(rotation);
                    if (locations.empty() || origin.z() + shape.min.z() < -OVERMAP_DEPTH
                        || origin.z() + shape.max.z() > OVERMAP_HEIGHT) {
                        return false;
                    }
                    const auto cell_at = [&](std::size_t i) {
                        return project_remain<coords::om>(
                            project_combine(owner, origin + shape.offsets[i]));
                    };
                    auto& owner_area = areas.at(owner);
                    for (std::size_t i = 0; i < locations.size(); ++i) {
                        const auto cell = cell_at(i);
                        const auto tile = cell.remainder_tripoint;
                        auto& area =
                            cell.quotient == owner && owner_area.terrain
                                ? owner_area
                                : get_area(cell.quotient);
                        if (occupied(area, tile, large)
                            || (!terrain_fits(*area.terrain, tile, locations[i])
                                && !(fallback
                                     && fallback_fits(area.terrain->ter(tile), locations[i])))
                            || reserved_approach(area, cell.quotient, tile)) {
                            return false;
                        }
                    }
                    auto fragments = std::map<point_abs_om, planned_special_geometry>();
                    for (std::size_t i = 0; i < locations.size(); ++i) {
                        const auto cell = cell_at(i);
                        const auto tile = cell.remainder_tripoint;
                        auto& geometry = fragments[cell.quotient];
                        geometry.placement.omts_used.push_back(tile);
                        geometry.tiles.emplace(
                            tile, special.get_terrain_at(locations[i].p)->get_rotated(rotation));
                    }
                    for (auto& [region, geometry] : fragments) {
                        auto& area = get_area(region);
                        for (const auto& [tile, terrain] : geometry.tiles) {
                            area.edits.insert_or_assign(tile, terrain);
                            area.terrain->ter_set(tile, terrain);
                        }
                        geometry.record_unique = region == owner;
                        const auto first = geometry.placement.omts_used.front();
                        auto footprint = geometry.placement.omts_used;
                        reserve(region, footprint, large);
                        plan.areas[region].push_back(
                            {special.id, first, rotation, 0, std::move(geometry),
                             std::move(footprint), large});
                    }
                    return true;
                };

            const auto try_area = [&](const point_abs_om& position, bool fallback) {
                if (needs_lake && !fallback) {
                    const auto& lake = get_mapgen_settings().overmap_lake;
                    if (lake.noise_threshold_lake <= 0) { return false; }
                    auto water =
                        lake_site_query(project_to<coords::omt>(position), inputs.world_seed, lake);
                    if (!survey_lake_origins(std::max(1, lake.lake_size_min), [&](point_om_omt p) {
                            return water.contains(p);
                        })) {
                        return false;
                    }
                }
                auto& area = get_area(position);
                const auto terrain = area.terrain;
                auto& preview = *terrain;
                // Preserve settlement footprints even when the final fallback relaxes city limits.
                const bool relax_city_limits =
                    (city_size == 0 || fallback) && required
                    && !special.unique_fallback_terrain().is_null();
                const bool needs_neighbors =
                    !relax_city_limits
                    && (special.requires_city() || special.get_constraints().city_distance.min > 0);
                if (needs_neighbors && !area.neighboring_towns) {
                    area.neighboring_towns = neighboring_settlements(destination_roads, position);
                }
                const auto neighbors =
                    needs_neighbors
                        ? std::span<const city>(*area.neighboring_towns)
                        : std::span<const city>{};
                const auto city_limits =
                    special_city_limits(special, position, preview.cities, neighbors, 1);
                if (!relax_city_limits && city_limits.need_city && city_limits.counts.empty()) {
                    return false;
                }
                const auto fits_city_limits = [&](tripoint_om_omt origin) {
                    return relax_city_limits || city_limits.choose(origin).has_value();
                };
                constexpr int stride = OMAPX + 1;
                auto blocked = std::vector<int>();
                if (rectangular && !fallback) {
                    // Sum blocked surface tiles over any rotated rectangle in constant time.
                    blocked.resize(stride * (OMAPY + 1));
                    const auto& location = locations[surface_checks.front()];
                    auto allowed = std::unordered_map<oter_id, bool>();
                    for (int y = 0; y < OMAPY; ++y) {
                        int row = 0;
                        for (int x = 0; x < OMAPX; ++x) {
                            const auto tile = tripoint_om_omt{x, y, 0};
                            const auto terrain = preview.ter(tile);
                            const auto [it, fresh] = allowed.try_emplace(terrain);
                            if (fresh) { it->second = location.can_be_placed_on(terrain); }
                            row += !it->second || occupied(area, tile, large);
                            const int above = y * stride + x + 1;
                            blocked[above + stride] = blocked[above] + row;
                        }
                    }
                }
                const auto local_seed =
                    overmap_generation::sample(seed, {position.x(), position.y()});
                auto candidates = std::vector<point_om_omt>();
                candidates.reserve((OMAPX - 2) * (OMAPY - 2));
                for (auto y = 1; y + 1 < OMAPY; ++y) {
                    for (auto x = 1; x + 1 < OMAPX; ++x) { candidates.emplace_back(x, y); }
                }
                const auto site_rng = scoped_rng(local_seed);
                const auto site_connections = overmap_connection::scoped_subtype_cache();
                shuffle_overmap(candidates.begin(), candidates.end());
                auto rotations = om_direction::all;
                if (special.is_rotatable()) { shuffle_overmap(rotations.begin(), rotations.end()); }
                struct finalist {
                    tripoint_om_omt origin;
                    om_direction::type rotation;
                    std::vector<tripoint_om_omt> preparation;
                    bool near_seam;
                    int score = 0;

                    auto rank() const { return std::pair{near_seam, score}; }
                };
                std::vector<finalist> finalists;
                std::vector<finalist> seam_finalists;
                constexpr int shortlist_size = 8;

                // A legal driveway can still be on a pocket of land cut off by a
                // lake. Screen these out before spending a whole placement attempt.
                // This coarse test allows river crossings. The actual road builder
                // still verifies spans, turns and all reserved approaches.
                const bool check_access =
                    required && !fallback && destination_roads && !preview.cities.empty()
                    && std::ranges::any_of(special.connections, rural_road_access);
                if (check_access && !area.mainland) {
                    auto& land = area.mainland.emplace();
                    std::bitset<OMAPX * OMAPY> visited;
                    auto pending = std::vector<point_om_omt>();
                    const auto add = [&](point_om_omt p) {
                        if (!inbounds(p, 1)) { return; }
                        const auto index = surface_index(p);
                        if (visited.test(index)) { return; }
                        visited.set(index);
                        const auto tile = preview.ter({p, 0});
                        if (tile->is_lake() || tile->is_lake_shore()) { return; }
                        land.set(index);
                        pending.push_back(p);
                    };
                    for (const auto& town : preview.cities) { add(town.pos); }
                    for (std::size_t i = 0; i < pending.size(); ++i) {
                        for (auto dir : om_direction::all) {
                            add(pending[i] + om_direction::displace(dir));
                        }
                    }
                }
                const auto rejected = regional_plan::rejected_origin(special.id);
                constexpr int optional_position_budget = 2048;
                const auto budget =
                    required || fixed || needs_lake || spans
                        ? std::ssize(candidates)
                        : std::min<std::ptrdiff_t>(optional_position_budget, std::ssize(candidates));
                for (const auto& point : candidates | std::views::take(budget)) {
                    const auto origin = tripoint_om_omt(point, 0);
                    if (rejected && *rejected == project_combine(position, origin)) { continue; }
                    if (!separation_sites.empty()) {
                        const auto absolute = project_combine(position, origin);
                        if (std::ranges::any_of(separation_sites, [&](const auto& site) {
                                return trig_dist_squared(absolute, site.first) < site.second;
                            })) {
                            continue;
                        }
                    }
                    if (spans && !fits_city_limits(origin)) { continue; }
                    for (const auto rotation : rotations) {
                        if (!special.is_rotatable() && rotation != om_direction::type::north) {
                            continue;
                        }
                        if (spans) {
                            if (try_spanning_site(position, origin, rotation, fallback)) {
                                return true;
                            }
                            continue;
                        }
                        const auto& shape = special.footprint(rotation);
                        if (!shape.fits(origin)) { continue; }
                        if (owen
                            && square_dist(
                                   *owen,
                                   project_combine(
                                       position,
                                       point
                                           + om_direction::rotate(tripoint_rel_omt{1, 0, 0}, rotation)
                                                 .xy()))
                                   > 240) {
                            continue;
                        }
                        bool needs_preparation = false;
                        const auto fits_at = [&](std::size_t i) {
                            const auto tile = origin + shape.offsets[i];
                            if (occupied(area, tile, large)) { return false; }
                            if (terrain_fits(preview, tile, locations[i])) { return true; }
                            if (!fallback || !fallback_fits(preview.ter(tile), locations[i])) {
                                return false;
                            }
                            needs_preparation = true;
                            return true;
                        };
                        if (!blocked.empty()) {
                            const auto rect = rectangles[static_cast<std::size_t>(rotation)];
                            const auto lo = point + rect.p_min;
                            const auto hi = point + rect.p_max;
                            const auto at = [&](int x, int y) { return blocked[y * stride + x]; };
                            if (at(hi.x(), hi.y()) - at(lo.x(), hi.y()) - at(hi.x(), lo.y())
                                    + at(lo.x(), lo.y())
                                || !std::ranges::all_of(other_checks, fits_at)) {
                                continue;
                            }
                        } else if (
                            !std::ranges::all_of(screening_tiles, fits_at)
                            || !std::ranges::all_of(
                                std::views::iota(std::size_t{0}, locations.size()), fits_at)) {
                            continue;
                        }
                        if (!fits_city_limits(origin)) { break; }
                        // Keep seam candidates as a fallback; verifying an approach there can
                        // require refining regional routes outside the current overmap.
                        const auto min = origin + shape.min;
                        const auto max = origin + shape.max;
                        const auto depth = std::min(
                            {min.x(), min.y(), OMAPX - 1 - max.x(), OMAPY - 1 - max.y()});
                        const bool near_seam =
                            destination_roads
                            && depth < static_cast<int>(destination_approach_tiles);
                        auto& shortlist = near_seam ? seam_finalists : finalists;
                        if (std::ssize(shortlist) == shortlist_size) { continue; }
                        const auto connections_fit =
                            std::ranges::all_of(special.connections, [&](const auto& connection) {
                                const auto tile =
                                    origin + om_direction::rotate(connection.p, rotation);
                                if (!inbounds(tile, 1) || area.reserved.contains(tile)) {
                                    return false;
                                }
                                const auto& terrain = preview.ter(tile);
                                if (belongs_to_connection(connection.connection, terrain)) {
                                    return true;
                                }
                                return !connection.existing && terrain
                                    && connection.connection->can_start_at(terrain);
                            });
                        if (!connections_fit) { continue; }
                        if (check_access
                            && std::ranges::none_of(special.connections, [&](const auto& link) {
                                   if (!rural_road_access(link)) { return false; }
                                   const auto port =
                                       origin + om_direction::rotate(link.p, rotation);
                                   return area.mainland->test(surface_index(port.xy()));
                               })) {
                            continue;
                        }

                        auto preparation = std::vector<tripoint_om_omt>();
                        if (needs_preparation) {
                            for (std::size_t i = 0; i < locations.size(); ++i) {
                                const auto tile = origin + shape.offsets[i];
                                if (!terrain_fits(preview, tile, locations[i])) {
                                    preparation.push_back(tile);
                                }
                            }
                        }
                        shortlist.push_back({origin, rotation, std::move(preparation), near_seam});
                        break;
                    }
                    if (std::ssize(finalists) == shortlist_size) { break; }
                }
                std::ranges::move(seam_finalists, std::back_inserter(finalists));

                const bool has_surface_access =
                    std::ranges::any_of(special.connections, rural_road_access);
                auto route_bounds = road_area(position);
                if (parent) {
                    route_bounds.min.x = std::min(route_bounds.min.x, parent->x());
                    route_bounds.min.y = std::min(route_bounds.min.y, parent->y());
                    route_bounds.max.x = std::max(route_bounds.max.x, parent->x());
                    route_bounds.max.y = std::max(route_bounds.max.y, parent->y());
                }
                const auto routes =
                    has_surface_access && destination_roads && !finalists.empty()
                        ? destination_roads->backbone_routes_in(route_bounds)
                        : std::vector<const regional_roads::route*>{};
                for (auto& site : finalists) {
                    const auto target = project_combine(position, site.origin.xy());
                    const auto entrance =
                        std::ranges::find_if(special.connections, rural_road_access);
                    const auto road_point =
                        entrance == special.connections.end()
                            ? target
                            : project_combine(
                                  position,
                                  (site.origin + om_direction::rotate(entrance->p, site.rotation))
                                      .xy());
                    int access = has_surface_access && destination_roads ? 80 : 0;
                    for (const auto* route : routes) {
                        for (auto p : route->path) {
                            const auto distance = manhattan_dist(road_point.raw(), p);
                            access = std::min(access, distance);
                        }
                    }
                    const int trip =
                        parent ? planned_road_trip(routes, parent->raw(), road_point.raw()) : 0;
                    const int travel =
                        id == "ranch_camp" ? std::max({0, 30 - trip, trip - 80}) : trip / 4;
                    site.score = 3 * access + travel;
                    if (!major) {
                        int dispersion = 60;
                        for (const auto& [other_area, placements] : plan.areas) {
                            for (const auto& other : placements) {
                                dispersion = std::min(
                                    dispersion,
                                    square_dist(target,
                                                project_combine(other_area, other.origin.xy())));
                            }
                        }
                        site.score -= dispersion / 3;
                    }
                    if (id == "Occupied Lumbermill" && refugee_center) {
                        site.score +=
                            planned_road_trip(routes, refugee_center->raw(), road_point.raw()) / 8;
                    }
                }
                std::ranges::stable_sort(finalists, {}, &finalist::rank);
                for (const auto& site : finalists) {
                    const auto origin = site.origin;
                    const auto rotation = site.rotation;
                    const auto& shape = special.footprint(rotation);
                    if (std::ranges::any_of(shape.offsets, [&](const auto& offset) {
                            return reserved_approach(area, position, origin + offset);
                        })) {
                        continue;
                    }
                    const auto placement_seed =
                        overmap_generation::sample(local_seed, {origin.x(), origin.y()});
                    auto trial = preview_reservation(
                        preview, special, origin, rotation, placement_seed, site.preparation, true);
                    auto& geometry = trial.geometry;
                    const bool actual_large =
                        std::ranges::count_if(
                            trial.before, [](const auto& change) { return change.first.z() == 0; })
                        >= site_placement::large_surface_area;
                    const auto conflicts = [&](const auto& change) {
                        return !inbounds(change.first, 1)
                            || occupied(area, change.first, actual_large)
                            || reserved_approach(area, position, change.first);
                    };
                    if (!geometry.placement.complete || geometry.placement.omts_used.empty()
                        || std::ranges::any_of(trial.before, conflicts)) {
                        for (const auto& [tile, terrain] : trial.before) {
                            preview.ter_set(tile, terrain);
                        }
                        continue;
                    }

                    auto footprint = std::vector<tripoint_om_omt>();
                    footprint.reserve(shape.offsets.size() + trial.before.size());
                    for (const auto& offset : shape.offsets) {
                        footprint.push_back(origin + offset);
                    }
                    for (const auto& [tile, terrain] : trial.before) {
                        footprint.push_back(tile);
                        area.edits.insert_or_assign(tile, preview.ter(tile));
                    }
                    std::ranges::sort(footprint, std::less{});
                    const auto duplicates = std::ranges::unique(footprint);
                    footprint.erase(duplicates.begin(), duplicates.end());
                    reserve(position, footprint, large || actual_large);
                    const auto mark_access =
                        [&](auto&& mark_access, const auto& definition, auto at, const auto& part)
                        -> void {
                        for (const auto& connection : definition.connections) {
                            area.occupied.insert(at + om_direction::rotate(connection.p, rotation));
                        }
                        for (const auto& connection : part.placement.cons_used) {
                            area.occupied.insert(connection.where.p);
                        }
                        for (const auto& [offset, child] : part.nested) {
                            mark_access(mark_access, *definition.get_nested_specials().at(offset),
                                        at + om_direction::rotate(offset, rotation), *child);
                        }
                    };
                    mark_access(mark_access, special, origin, geometry);
                    plan.areas[position].push_back(
                        {special.id, origin, rotation, placement_seed, std::move(geometry),
                         std::move(footprint), large || actual_large});
                    return true;
                }
                return false;
            };

            bool available = required || fixed;
            // Aggregate the original 5x5 availability rolls without attaching them to new
            // geography.
            for (int y = -2; !available && y <= 2; ++y) {
                for (int x = -2; !available && x <= 2; ++x) {
                    const auto roll =
                        overmap_generation::sample(overmap_generation::mix(seed, 1), {x, y});
                    available =
                        chance.min > 0 && chance.max > 0
                        && static_cast<std::uint64_t>(roll) * chance.max
                               < (std::uint64_t{1} << 32) * chance.min;
                }
            }
            if (!available) { continue; }
            const auto started = std::chrono::steady_clock::now();
            constexpr int optional_area_budget = 12;
            const auto area_budget =
                required || fixed || needs_lake || spans
                    ? std::ssize(search)
                    : std::min<std::ptrdiff_t>(optional_area_budget, std::ssize(search));
            auto placed = std::ranges::
                any_of(search | std::views::take(area_budget), [&](const auto& position) {
                    return try_area(position, false);
                });
            if (!placed && required && expand && !special.unique_fallback_terrain().is_null()) {
                placed = std::ranges::any_of(search, [&](const auto& position) {
                    return try_area(position, true);
                });
            }
            if (!query && road_network::observe_regional_roads) {
                auto metrics = road_network::regional_road_metrics{};
                metrics.milliseconds =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - started)
                        .count();
                road_network::
                    observe_regional_roads(*this, "unique_site/" + special.id.str(), metrics);
            }
            if (!placed && required) {
                plan.failed_required.push_back(special.id);
                if (!expand) { break; }
            }
        }
        return plan;
    };
    const auto resolve = [&] {
        // Reusing a saved plan must leave the same RNG state as computing it.
        const auto plan_rng = scoped_rng(overmap_generation::mix(dimension_seed, 719));
        const int revision = regional_plan::placement_revision();
        auto plan = resolve_once(revision, false);
        if (plan.failed_required.empty()) { return plan; }
        plan = resolve_once(revision + 1, false);
        if (plan.failed_required.empty()) { return plan; }
        return resolve_once(revision, true);
    };

    const auto reserve_borders = [&](const overmap_unique_sites::plan& plan) {
        using site_placement::border_panel;
        using site_placement::panel_kind;
        using site_placement::border_candidate;

        const auto& config = get_mapgen_settings();
        const auto& catalog = config.city_spec.neighborhoods;
        auto definitions = std::vector<const overmap_special*>();
        for (const auto& entry : enabled_specials) {
            const auto* special = entry.special_details;
            const auto* migration = catalog.migration(special->id);
            if (!special->has_flag("GLOBALLY_UNIQUE") && !special->use_absolute_spawn_loc()
                && special->get_constraints().occurrences.max > 0
                && special->get_subtype() == overmap_special_subtype::fixed
                && special->get_nested_specials().empty() && !special->has_flag("BLOB")
                && (!migration || migration->independent != citygen::independent_placement::none)) {
                definitions.push_back(special);
            }
        }
        if (definitions.empty()) { return; }
        std::ranges::sort(definitions, {}, [](const auto* special) { return special->id.str(); });
        clearance.enable_border();

        struct border_area {
            std::vector<city> towns;
            std::vector<citygen::development_footprint> settlements;
            std::unordered_set<tripoint_om_omt> reserved;
            std::unordered_set<point_om_omt> roads;
            std::bitset<OMAPX * OMAPY> rivers;
            std::optional<lake_site_query> lakes;
            std::unique_ptr<site_placement::surface_clearance> unique_clearance;
        };
        std::map<point_abs_om, border_area> areas;
        const auto survey = [&](point_abs_om area) -> border_area& {
            auto [entry, fresh] = areas.try_emplace(area);
            auto& out = entry->second;
            if (!fresh) { return out; }
            const auto bounds = road_area(area);
            out.rivers = trace_regional_rivers(area, dimension_seed, config);
            if (config.overmap_lake.noise_threshold_lake > 0) {
                out.lakes
                    .emplace(project_to<coords::omt>(area), inputs.world_seed, config.overmap_lake);
            }
            if (destination_roads) {
                constexpr point extent{OMAPX, OMAPY};
                for (const auto& town : destination_roads->settlements_in(
                         {bounds.min - extent, bounds.max + extent})) {
                    out.towns.emplace_back(point_om_omt(town.position - bounds.min), town.size);
                    if (bounds.contains(town.position)) {
                        out.settlements.emplace_back(out.towns.back(), area);
                    }
                }
                for (const auto* route : destination_roads->backbone_routes_in(bounds)) {
                    for (const auto tile : route->path) {
                        if (bounds.contains(tile)) {
                            out.roads.insert(point_om_omt(tile - bounds.min));
                        }
                    }
                }
            }
            if (const auto here = plan.areas.find(area); here != plan.areas.end()) {
                for (const auto& site : here->second) {
                    out.reserved.insert(site.footprint.begin(), site.footprint.end());
                }
            }
            for (const auto& [neighbor, sites] : plan.areas) {
                if (square_dist(neighbor, area) > 1) { continue; }
                const point
                    shift{(neighbor.x() - area.x()) * OMAPX, (neighbor.y() - area.y()) * OMAPY};
                for (const auto& site : sites) {
                    std::vector<point_om_omt> surface;
                    for (const auto tile : site.footprint) {
                        if (tile.z() == 0) { surface.push_back(tile.xy() + shift); }
                    }
                    if (surface.empty()) { continue; }
                    if (!out.unique_clearance) {
                        out.unique_clearance =
                            std::make_unique<site_placement::surface_clearance>();
                    }
                    out.unique_clearance->claim_landmark(surface, site.large);
                }
            }
            return out;
        };
        const auto propose = [&](std::vector<border_candidate>& candidates,
                                 const border_panel& panel, point_abs_om area) {
            auto& preview = survey(area);
            const auto forest =
                om_noise::om_noise_layer_forest(project_to<coords::omt>(area), inputs.world_seed);
            const auto terrain_at = [&](tripoint_om_omt tile) {
                if (tile.z() != 0) { return get_default_terrain(tile.z()); }
                if (preview.lakes && preview.lakes->contains(tile.xy())) {
                    static const oter_id lake("lake_surface");
                    return lake;
                }
                if (preview.rivers.test(surface_index(tile.xy()))) {
                    static const oter_id river("river_center");
                    return river;
                }
                const auto noise = forest.noise_at(tile.xy());
                if (config.overmap_forest.noise_threshold_forest > 0
                    && noise > config.overmap_forest.noise_threshold_forest) {
                    static const oter_id light("forest");
                    static const oter_id dense("forest_thick");
                    return noise > config.overmap_forest.noise_threshold_forest_thick
                             ? dense
                             : light;
                }
                return get_default_terrain(0);
            };
            const auto salt = overmap_generation::sample(
                overmap_generation::mix(dimension_seed, static_cast<unsigned>(panel.kind)),
                {panel.seam.x(), panel.seam.y()});
            const auto seed = overmap_generation::sample(salt, {area.x(), area.y()});
            const int start = static_cast<int>(candidates.size());
            constexpr int depth = site_placement::max_clearance;
            const auto edge_coordinate = [](int cell, int seam, int width, int offset) {
                return cell < seam ? width - 1 - offset : offset;
            };
            for (int attempt = 0; attempt < 96 && std::ssize(candidates) < start + 12; ++attempt) {
                const auto sx = overmap_generation::sample(seed, {attempt, 0});
                const auto sy = overmap_generation::sample(seed, {attempt, 1});
                const auto roll = overmap_generation::sample(seed, {attempt, 2});
                const auto* special = definitions[roll % definitions.size()];
                const int x =
                    panel.kind == panel_kind::horizontal
                        ? 2 * depth + sx % (OMAPX - 4 * depth)
                        : edge_coordinate(area.x(), panel.seam.x(), OMAPX, 1 + sx % (depth - 1));
                const int y =
                    panel.kind == panel_kind::vertical
                        ? 2 * depth + sy % (OMAPY - 4 * depth)
                        : edge_coordinate(area.y(), panel.seam.y(), OMAPY, 1 + sy % (depth - 1));
                const auto origin = tripoint_om_omt{x, y, 0};
                const auto rotation =
                    special->is_rotatable()
                        ? om_direction::all[sx % om_direction::size]
                        : om_direction::type::north;
                const auto& shape = special->footprint(rotation);
                if (!shape.fits(origin)) { continue; }
                const auto* migration = catalog.migration(special->id);
                const auto kind =
                    agricultural_entry(special->id)
                        ? relation::farm
                        : property_relationship(rural_context_for(*special, migration));
                const bool large =
                    std::ranges::
                        count_if(shape.offsets, [](const auto& offset) { return offset.z() == 0; })
                    >= site_placement::large_surface_area;
                auto surface = std::vector<point_abs_omt>();
                bool touches = false;
                const auto fits = [&](std::size_t i) {
                    const auto tile = origin + shape.offsets[i];
                    if (preview.reserved.contains(tile)
                        || !special->required_locations()[i].can_be_placed_on(terrain_at(tile))) {
                        return false;
                    }
                    if (tile.z() != 0) { return true; }
                    if (preview.roads.contains(tile.xy())
                        || in_footprint(preview.settlements, tile.xy())
                        || (preview.unique_clearance
                            && preview.unique_clearance->blocks(tile.xy(), kind, large))) {
                        return false;
                    }
                    if (site_placement::touches_border(tile.xy())) {
                        if (site_placement::panel_at(area, tile.xy()) != panel) { return false; }
                        touches = true;
                    }
                    surface.push_back(project_combine(area, tile.xy()));
                    return true;
                };
                if (!std::ranges::
                        all_of(std::views::iota(std::size_t{0}, shape.offsets.size()), fits)
                    || !touches) {
                    continue;
                }
                const auto limits = special_city_limits(*special, area, preview.towns, {}, 1);
                if (!limits.choose(origin)) { continue; }
                const bool connects =
                    std::ranges::all_of(special->connections, [&](const auto& con) {
                        const auto endpoint = origin + om_direction::rotate(con.p, rotation);
                        if (!inbounds(endpoint, 1) || preview.reserved.contains(endpoint)) {
                            return false;
                        }
                        if (con.p.z() == 0 && rural_road_access(con)
                            && preview.roads.contains(endpoint.xy())) {
                            return true;
                        }
                        const auto terrain = terrain_at(endpoint);
                        return belongs_to_connection(con.connection, terrain)
                            || (!con.existing && con.connection->can_start_at(terrain));
                    });
                if (!connects) { continue; }
                candidates.push_back(
                    {special->id.str(), project_combine(area, origin), rotation, std::move(surface),
                     kind, large,
                     overmap_generation::
                         sample(salt, {x + area.x() * OMAPX, y + area.y() * OMAPY})});
            }
        };
        for (const auto kind : {panel_kind::vertical, panel_kind::horizontal, panel_kind::corner}) {
            const int axis_x = kind == panel_kind::horizontal ? 0 : 1;
            const int axis_y = kind == panel_kind::vertical ? 0 : 1;
            for (int y = 0; y <= axis_y; ++y) {
                for (int x = 0; x <= axis_x; ++x) {
                    const auto panel = border_panel{loc + point{x, y}, kind};
                    std::vector<border_candidate> candidates;
                    for (int sy = -axis_y; sy <= 0; ++sy) {
                        for (int sx = -axis_x; sx <= 0; ++sx) {
                            propose(candidates, panel, panel.seam + point{sx, sy});
                        }
                    }
                    for (const auto& site :
                         site_placement::arbitrate_border(std::move(candidates))) {
                        const auto owner = project_remain<coords::om>(site.origin);
                        if (owner.quotient != loc) { continue; }
                        clearance.border_origins
                            .emplace_back(site.special, owner.remainder_tripoint, site.rotation);
                        for (const auto tile : site.surface) {
                            const auto cell = project_remain<coords::om>(tile);
                            if (site_placement::touches_border(cell.remainder)) {
                                clearance.permit_border(cell.remainder, site.kind, site.large);
                            }
                        }
                    }
                }
            }
        }
    };

    const auto apply = [&](const overmap_unique_sites::plan& plan) {
        if (query) {
            for (const auto& [area, sites] : plan.areas) {
                if (std::ranges::any_of(sites, [&](const auto& site) {
                        return site.special == query->id && site.geometry.record_unique;
                    })) {
                    query->area = area;
                    return;
                }
            }
            return;
        }
        const auto started = std::chrono::steady_clock::now();
        reserve_borders(plan);
        if (road_network::observe_regional_roads) {
            auto metrics = road_network::regional_road_metrics{};
            metrics.milliseconds =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started)
                    .count();
            road_network::observe_regional_roads(*this, "property_border_planning", metrics);
        }
        for (const auto& [position, sites] : plan.areas) {
            if (square_dist(position, loc) > 1) { continue; }
            const point shift{(position.x() - loc.x()) * OMAPX, (position.y() - loc.y()) * OMAPY};
            for (const auto& site : sites) {
                std::vector<point_om_omt> surface;
                for (const auto tile : site.footprint) {
                    if (tile.z() == 0) { surface.push_back(tile.xy() + shift); }
                }
                clearance.claim_landmark(surface, site.large);
            }
        }
        const auto definition_for = [&](const overmap_special_id& id) {
            const auto entry = std::ranges::find_if(needed, [&](const auto* candidate) {
                return candidate->special_details->id == id;
            });
            assert(entry != needed.end());
            return *entry;
        };
        for (const auto& id : plan.failed_required) {
            if (covers(*definition_for(id)->special_details, loc)) {
                throw regional_plan::placement_failure(
                    "No valid reservation for required overmap special " + id.str());
            }
        }
        const auto found = plan.areas.find(loc);
        if (found == plan.areas.end()) { return; }
        for (const auto& site : found->second) {
            auto& entry = *definition_for(site.special);
            const auto& special = *entry.special_details;
            unique_site_tiles.insert(site.footprint.begin(), site.footprint.end());
            const auto rng = scoped_rng(site.seed);
            const bool spanning = special.has_flag("SPANS_OVERMAPS");
            const auto placed = place_special(
                special, site.origin, site.rotation,
                spanning ? city{} : get_nearest_city(site.origin), false, true, &site.geometry);
            entry.instances_placed += spanning ? site.geometry.record_unique : !placed.empty();
        }
    };

    if (needed.empty()) {
        apply(overmap_unique_sites::plan{});
        return;
    }

    auto* batch = overmap_unique_sites::active_batch;
    if (!batch || std::ranges::any_of(needed, [](const auto* entry) {
            const auto* def = entry->special_details;
            return !def->id.is_valid() || &def->id.obj() != def;
        })) {
        apply(resolve());
        return;
    }

    std::vector<overmap_special_id> ordered;
    for (const auto* entry : needed | std::views::reverse) {
        ordered.push_back(entry->special_details->id);
    }
    auto key = overmap_unique_sites::key{
        overmap_unique_sites::generation_epoch.load(),
        dimension_id_,
        inputs.world_seed,
        inputs.city_size,
        inputs.city_spacing,
        std::move(ordered)};
    std::packaged_task<overmap_unique_sites::plan()> produce;
    std::shared_future<overmap_unique_sites::plan> result;
    {
        const std::scoped_lock lock(batch->mutex);
        if (const auto it = batch->plans.find(key); it != batch->plans.end()) {
            result = it->second;
        } else {
            produce = std::packaged_task<overmap_unique_sites::plan()>(resolve);
            result = produce.get_future().share();
            batch->plans.emplace(std::move(key), result);
        }
    }
    // The settlement preview stage never requests a plan.
    if (produce.valid()) { produce(); }
    apply(result.get());
}

auto agriculture::choose_parcel(
    std::span<const point_om_omt> available, std::span<const point_om_omt> frontage, int budget,
    bool north_south_rows, unsigned int seed) -> std::optional<parcel> {
    if (available.empty() || frontage.empty() || budget < 6) { return std::nullopt; }
    auto lo = available.front().raw();
    auto hi = lo;
    for (const auto p : available) {
        lo = {std::min(lo.x, p.x()), std::min(lo.y, p.y())};
        hi = {std::max(hi.x, p.x()), std::max(hi.y, p.y())};
    }
    // Pad on each side so a rectangle can share an edge with frontage outside the field.
    lo -= point{2, 2};
    hi += point{1, 1};
    const auto stride = hi.x - lo.x + 1;
    const auto index = [&](point p) { return (p.y - lo.y) * stride + p.x - lo.x; };
    std::vector<std::array<int, 2>> sums(stride * (hi.y - lo.y + 1));
    for (const auto p : available) { sums[index(p.raw())][0] = 1; }
    for (const auto p : frontage) {
        if (p.x() > lo.x && p.y() > lo.y && p.x() <= hi.x && p.y() <= hi.y) {
            sums[index(p.raw())][1] = 1;
        }
    }
    for (int y = lo.y + 1; y <= hi.y; ++y) {
        for (int x = lo.x + 1; x <= hi.x; ++x) {
            const auto i = index({x, y});
            for (int k = 0; k < 2; ++k) {
                sums[i][k] += sums[i - 1][k] + sums[i - stride][k] - sums[i - stride - 1][k];
            }
        }
    }
    const auto count = [&](point first, point last, int k) {
        const point before = first - point{1, 1};
        return sums[index(last)][k] - sums[index({before.x, last.y})][k]
             - sums[index({last.x, before.y})][k] + sums[index(before)][k];
    };
    const auto size_sample = overmap_generation::mix(seed, 1231);
    const int max_width = 4 + size_sample % 7;
    const int max_length = 6 + (size_sample / 7) % 7;
    const auto max_size =
        north_south_rows ? point{max_width, max_length} : point{max_length, max_width};
    std::optional<parcel> best;
    std::tuple<int, unsigned int, point, point> best_score{};
    for (const auto p : available) {
        const auto first = p.raw();
        const auto reach = first + max_size;
        // Both the rectangle and any frontage it can touch lie in this box.
        if (count(first - point{1, 1}, {std::min(reach.x, hi.x), std::min(reach.y, hi.y)}, 1)
            == 0) {
            continue;
        }
        const auto room = hi - first;
        const int width_limit = std::min(max_width, north_south_rows ? room.x : room.y);
        const int length_limit = std::min(max_length, north_south_rows ? room.y : room.x);
        for (int width = 2; width <= width_limit; ++width) {
            const int affordable = std::min(length_limit, budget / width);
            for (int length = std::max(3, width - 2); length <= affordable; ++length) {
                const auto size = north_south_rows ? point{width, length} : point{length, width};
                const auto last = first + size - point{1, 1};
                const int area = width * length;
                // Extending a rectangle with a missing tile cannot make it fit.
                if (count(first, last, 0) != area) { break; }
                const int contact = std::max(
                    {count({first.x - 1, first.y}, {first.x - 1, last.y}, 1),
                     count({last.x + 1, first.y}, {last.x + 1, last.y}, 1),
                     count({first.x, first.y - 1}, {last.x, first.y - 1}, 1),
                     count({first.x, last.y + 1}, {last.x, last.y + 1}, 1)});
                if (contact == 0) { continue; }
                const auto tie = overmap_generation::
                    sample(overmap_generation::mix(seed, width * 16 + length), {first.x, first.y});
                const auto score = std::tuple{area * 2 + contact * 5, tie, first, size};
                if (!best || score > best_score) {
                    best = parcel{p, p + size};
                    best_score = score;
                }
            }
        }
    }
    return best;
}

namespace {

using ag_direction = om_direction::type;

enum class agricultural_land { unsuitable, field, forest_edge };

struct agricultural_frontage {
    point_om_omt road;
    ag_direction inward;
    std::optional<point_om_omt> branch = std::nullopt;
};

struct agricultural_variant {
    overmap_special_placement* entry;
    const agricultural_definition* definition;
    special_city_limits limits;
    std::array<tripoint_rel_omt, om_direction::size> endpoints;
    std::array<std::vector<ag_direction>, om_direction::size> rotations;
    std::array<const rotated_special_footprint*, om_direction::size> footprints;
};

auto agricultural_variants(
    overmap_special_batch& batch, point_abs_om area, std::span<const city> planned_cities,
    std::span<const city> neighbors, const auto& footprint)
    -> std::array<std::vector<agricultural_variant>, 2> {
    std::array<std::vector<agricultural_variant>, 2> result;
    for (auto& entry : batch) {
        const auto& special = *entry.special_details;
        const auto* def = agricultural_entry(special.id);
        if (!def) { continue; }
        const bool procedural = def->family == ag_family::procedural;
        const auto connection = std::ranges::find_if(special.connections, rural_road_access);
        if (!procedural && connection == special.connections.end()) { continue; }
        // The mutable farm exposes its north-facing root connection in the placement preview.
        const auto endpoint = procedural ? tripoint_rel_omt{0, -1, 0} : connection->p;
        auto variant = agricultural_variant{
            &entry, def, special_city_limits(special, area, planned_cities, neighbors, 1),
            {},     {},  {}};
        if (variant.limits.need_city && variant.limits.counts.empty()) { continue; }
        for (const auto rotation : om_direction::all) {
            if (rotation != ag_direction::north && !special.is_rotatable()) { break; }
            const auto& shape = footprint(special, rotation);
            const auto r = static_cast<int>(rotation);
            const auto rotated_endpoint = om_direction::rotate(endpoint, rotation);
            variant.endpoints[r] = rotated_endpoint;
            variant.footprints[r] = &shape;
            for (const auto inward : om_direction::all) {
                const bool faces_frontage =
                    procedural ? inward == om_direction::add(ag_direction::south, rotation)
                    : connection->initial_dir != cube_direction::last
                        ? inward
                              == om_direction::opposite(om_direction::from_cube(
                                  connection->initial_dir + rotation, "Expected farm road access"))
                        : std::ranges::contains(
                              shape.offsets, rotated_endpoint + om_direction::displace(inward));
                if (faces_frontage) {
                    variant.rotations[static_cast<int>(inward)].push_back(rotation);
                }
            }
        }
        result[def->family == ag_family::storage].push_back(std::move(variant));
    }
    return result;
}

auto agricultural_frontages(const overmap& om, const std::vector<agricultural_land>& land)
    -> std::vector<agricultural_frontage> {
    static const overmap_connection_id road("local_road");
    const auto components = road_network::label_components(om);
    const auto destinations = road_network::destination_components(om, components);

    std::vector<agricultural_frontage> result;
    for (const auto& [p, component] : components) {
        if (p.z() != 0 || !destinations.contains(component) || !overmap::inbounds(p, 2)) {
            continue;
        }
        const auto& terrain = om.ter(p);
        if (!terrain->is_linear() || !road->has(terrain) || om.overmap_special_at(p)) { continue; }
        for (const auto inward : om_direction::all) {
            const auto across = om_direction::displace(inward);
            if (terrain->get_line() == om_lines::from_dir(om_direction::turn_right(inward))
                && land[surface_index((p + across).xy())] != agricultural_land::unsuitable) {
                result.push_back({p.xy(), inward});
            }
        }
    }
    return result;
}

using agricultural_writes = std::map<point_om_omt, oter_id>;

auto cultivated_tile(oter_id terrain) -> bool {
    static const oter_type_str_id orchard("orchard_tree_apple");
    const auto& type = *terrain->get_type_id();
    return type.id == orchard
        || (type.land_use == oter_land_use::agricultural
            && type.has_flag(oter_flags::sound_absorption_open));
}

auto developed_agricultural_tile(oter_id terrain) -> bool {
    static const oter_type_str_id orchard("orchard_tree_apple");
    static const oter_type_str_id pond("pond_field");
    const auto& type = *terrain->get_type_id();
    return type.land_use != oter_land_use::transportation && type.id != orchard && type.id != pond;
}

auto agricultural_track_has_opening(const oter_t& terrain, ag_direction toward) -> bool {
    static const oter_type_str_id straight("dirt_road");
    static const oter_type_str_id forest("dirt_road_forest");
    static const oter_type_str_id junction("dirt_road_3way");
    const auto& type = terrain.get_type_id();
    if (type == straight || type == forest) {
        return om_direction::are_parallel(terrain.get_dir(), toward);
    }
    if (type == junction) { return terrain.get_dir() != toward; }
    const auto openings = property_access::openings_for(terrain);
    return openings && std::ranges::any_of(*openings, [&](const auto& opening) {
               return opening.side == toward && opening.first <= 13 && opening.last >= 10
                   && opening.use != property_access::mode::pedestrian;
           });
}

void plant_parcel(
    agricultural_writes& writes, const agriculture::parcel& parcel, ag_family family,
    bool north_south_rows) {
    static const oter_type_str_id crop_row("farmland_straight");
    static const oter_type_str_id crop_end("farmland_U");
    static const oter_type_str_id hay_row("hayfield_straight");
    static const oter_type_str_id hay_end("hayfield_end");
    static const oter_type_str_id apple("orchard_tree_apple");
    const auto rows = north_south_rows ? ag_direction::north : ag_direction::west;
    for (const auto p : point_range<point_om_omt>(parcel.p_min, parcel.p_max - point{1, 1})) {
        const int row_pos = north_south_rows ? p.y() : p.x();
        const int first = north_south_rows ? parcel.p_min.y() : parcel.p_min.x();
        const int last = (north_south_rows ? parcel.p_max.y() : parcel.p_max.x()) - 1;
        const bool end = row_pos == first || row_pos == last;
        // The unrotated headland closes at its north edge and opens into the rows south of it.
        const auto rotation = row_pos == last ? om_direction::opposite(rows) : rows;
        const auto& type =
            family == ag_family::orchard ? apple
            : family == ag_family::livestock
                ? (end ? hay_end : hay_row)
                : (end ? crop_end : crop_row);
        writes.emplace(p, type->get_rotated(family == ag_family::orchard ? rows : rotation));
    }
}

struct agricultural_property {
    const agricultural_variant* variant;
    tripoint_om_omt origin;
    ag_direction rotation;
    unsigned int seed;
    planned_special_geometry geometry;
    std::vector<tripoint_om_omt> footprint;
    std::vector<point_om_omt> developed;
    agricultural_writes tracks;
    int cultivated;
};

auto plan_agricultural_property(
    overmap& om, const agricultural_variant& variant, const agricultural_frontage& slot,
    ag_direction rotation, int depth, int acreage, const std::vector<agricultural_land>& land,
    const auto& reserved, unsigned int seed, const site_placement::surface_clearance& clearance)
    -> std::optional<agricultural_property> {
    static const oter_type_str_id dirt_track("agricultural_track");
    static const oter_type_str_id track_tee("agricultural_track_tee");
    const auto& special = *variant.entry->special_details;
    const auto family = variant.definition->family;
    const auto step = om_direction::displace(slot.inward);
    const tripoint_om_omt attachment{slot.branch.value_or(slot.road), 0};
    const auto endpoint = attachment + step * depth;
    const auto origin = endpoint - variant.endpoints[static_cast<int>(rotation)];
    const auto land_at = [&](tripoint_om_omt p) {
        return overmap::inbounds(p, 1) ? land[surface_index(p.xy())] : agricultural_land::unsuitable;
    };
    const auto available = [&](tripoint_om_omt p) {
        return overmap::inbounds(p, 1)
            && (p.z() != 0 || land[surface_index(p.xy())] != agricultural_land::unsuitable)
            && !reserved(p) && !om.is_unique_site_reserved(p) && !om.overmap_special_at(p);
    };
    constexpr auto kind = site_placement::relationship::farm;
    const auto& shape = *variant.footprints[static_cast<int>(rotation)];
    const auto& offsets = shape.offsets;
    const auto& locations = special.required_locations();
    const auto cannot_claim = [&](std::size_t i) {
        const auto tile = origin + offsets[i];
        return !available(tile)
            || (tile.z() == 0 && clearance.blocks(tile.xy(), kind, false)
                && developed_agricultural_tile(special.get_terrain_at(locations[i].p).id()));
    };
    if (!overmap::inbounds(origin, 1) || !available(endpoint + step)
        || (family != ag_family::procedural && !shape.fits(origin))) {
        return std::nullopt;
    }
    for (auto p = attachment + step; p != endpoint + step; p += step) {
        if (land_at(p) != agricultural_land::field || !available(p)) { return std::nullopt; }
    }
    if (!variant.limits.choose(origin)
        || (family != ag_family::procedural
            && std::ranges::any_of(std::views::iota(std::size_t{0}, offsets.size()), cannot_claim))
        || !om.can_place_special(special, origin, rotation, false)) {
        return std::nullopt;
    }
    agricultural_writes tracks;
    const auto track_terrain = depth > 0 ? dirt_track->get_rotated(slot.inward) : oter_id{};
    for (auto p = attachment + step; depth > 0 && p != endpoint + step; p += step) {
        tracks.emplace(p.xy(), track_terrain);
    }
    const auto fits = [&](tripoint_om_omt p) {
        return available(p) && (p.z() != 0 || !tracks.contains(p.xy()));
    };
    auto trial = preview_reservation(om, special, origin, rotation, seed, {}, true, fits);
    const auto& geometry = trial.geometry;
    std::vector<point_om_omt> surface;
    std::vector<tripoint_om_omt> occupied;
    int cultivated = 0;
    const bool complete = geometry.placement.complete && !geometry.placement.omts_used.empty();
    for (const auto& [tile, terrain] : trial.before) {
        if (complete && cultivated <= acreage) {
            occupied.push_back(tile);
            if (tile.z() == 0) {
                const auto after = om.ter(tile);
                if (developed_agricultural_tile(after)) { surface.push_back(tile.xy()); }
                cultivated += cultivated_tile(after);
            }
        }
        om.ter_set(tile, terrain);
    }
    const bool large = surface.size() >= site_placement::large_surface_area;
    if (!complete || cultivated > acreage
        || std::ranges::any_of(trial.before, [&](const auto& change) { return !fits(change.first); })
        || std::ranges::any_of(surface, [&](point_om_omt tile) {
               return clearance.blocks(tile, kind, large);
           })) {
        return std::nullopt;
    }
    if (family == ag_family::procedural
        && !std::ranges::any_of(geometry.placement.cons_used, [&](const auto& con) {
               return con.where.p == endpoint && con.connection.str() == "local_road"
                   && con.where.dir != cube_direction::last
                   && om_direction::opposite(om_direction::from_cube(
                          con.where.dir, "Expected procedural farm road access"))
                          == slot.inward;
           })) {
        return std::nullopt;
    }
    if ((depth > 0 || slot.branch) && family != ag_family::procedural) {
        const auto site = geometry.tiles.find(endpoint + step);
        if (site == geometry.tiles.end()
            || !agricultural_track_has_opening(*site->second, om_direction::opposite(slot.inward))) {
            return std::nullopt;
        }
    }
    if (slot.branch) {
        tracks.emplace(*slot.branch, track_tee->get_rotated(om_direction::opposite(slot.inward)));
    }
    return agricultural_property{
        &variant,
        origin,
        rotation,
        seed,
        std::move(trial.geometry),
        std::move(occupied),
        std::move(surface),
        std::move(tracks),
        cultivated};
}

void commit_agricultural_property(
    overmap& om, const agricultural_property& property, const auto& claim,
    site_placement::surface_clearance& clearance) {
    for (const auto& [p, terrain] : property.tracks) {
        om.ter_set({p, 0}, terrain);
        claim(p);
    }
    const auto placement_rng = scoped_rng(property.seed);
    // The prepared entrance is sufficient; secondary mutable exits must not route public roads.
    const auto tiles = om.place_special(
        *property.variant->entry->special_details, property.origin, property.rotation, city{},
        false, true, &property.geometry, true, true);
    for (const auto tile : tiles) {
        if (tile.z() == 0) { claim(tile.xy()); }
    }
    clearance.claim(property.developed, site_placement::relationship::farm,
                    property.developed.size() >= site_placement::large_surface_area);
    ++property.variant->entry->instances_placed;
}

void develop_agriculture(
    overmap& om, overmap_special_batch& batch, const std::vector<agricultural_land>& land,
    std::vector<bool>& claimed, double density, unsigned int seed,
    site_placement::surface_clearance& clearance, std::span<const city> planned_cities,
    std::span<const city> neighbors, const auto& footprint) {
    if (density <= 0) { return; }
    const auto variants =
        agricultural_variants(batch, om.pos(), planned_cities, neighbors, footprint);
    if (variants[0].empty() && variants[1].empty()) { return; }
    constexpr double tract_rate = 0.024;
    constexpr double farm_rate = 0.85;
    constexpr double storage_rate = 0.50;
    constexpr int minimum_parcel = 6;
    constexpr auto use_weights = [] {
        std::array<int, 5> weights{};
        for (const auto& entry : agricultural_catalog) {
            if (entry.family != ag_family::storage) {
                weights[static_cast<int>(entry.family)] += entry.legacy_count;
            }
        }
        return weights;
    }();
    const auto slots = agricultural_frontages(om, land);
    std::vector<std::bitset<om_direction::size>> road_sides(OMAPX * OMAPY);
    for (const auto& slot : slots) {
        road_sides[surface_index(slot.road)].set(static_cast<int>(slot.inward));
    }
    std::vector<bool> fallow(OMAPX * OMAPY);
    const auto fields_reached = [&](const agricultural_frontage& slot, std::size_t capacity) {
        const auto step = om_direction::displace(slot.inward);
        const auto first = slot.road + step;
        std::vector<point_om_omt> field;
        field.reserve(capacity);
        std::bitset<OMAPX * OMAPY> visited;
        const auto add = [&](point_om_omt p) {
            if (field.size() == capacity || !overmap::inbounds(p, 1)) { return; }
            const auto i = surface_index(p);
            const auto offset = p - slot.road;
            if (!fallow[i] && land[i] == agricultural_land::field
                && offset.x() * step.x + offset.y() * step.y > 0 && !visited.test(i)) {
                visited.set(i);
                field.push_back(p);
            }
        };
        add(first);
        for (std::size_t i = 0; i < field.size() && field.size() < capacity; ++i) {
            const auto p = field[i];
            for (const auto dir : om_direction::all) { add(p + om_direction::displace(dir)); }
        }
        return field;
    };
    struct tract_candidate {
        agricultural_frontage slot;
        unsigned int seed;
        int reach;
    };
    std::vector<tract_candidate> candidates;
    for (const auto& slot : slots) {
        const auto abs = project_combine(om.pos(), slot.road);
        const auto salt = overmap_generation::mix(seed, 1731 + static_cast<int>(slot.inward));
        const auto sample = overmap_generation::sample(salt, {abs.x(), abs.y()});
        if (overmap_generation::unit_sample(sample) >= tract_rate) { continue; }
        const auto reach = fields_reached(slot, 120).size();
        if (reach >= minimum_parcel) {
            candidates.push_back({slot, sample, static_cast<int>(reach)});
        }
    }
    std::ranges::sort(candidates, {}, [](const auto& candidate) {
        return std::
            tuple{-candidate.reach, candidate.seed, candidate.slot.road, candidate.slot.inward};
    });
    const auto roll = [](unsigned int seed, unsigned int salt, double probability) {
        return overmap_generation::unit_sample(overmap_generation::mix(seed, salt)) < probability;
    };

    for (const auto& [slot, tract_seed, reach] : candidates) {
        // The legacy family mix selects land use before looking for a building.
        auto ticket =
            overmap_generation::mix(tract_seed, 5)
            % std::accumulate(use_weights.begin(), use_weights.end(), 0);
        int use_index = 0;
        while (ticket >= static_cast<unsigned int>(use_weights[use_index])) {
            ticket -= use_weights[use_index++];
        }
        const auto use = static_cast<ag_family>(use_index);
        const bool mixed = use == ag_family::procedural;
        const auto family = mixed ? ag_family::crop : use;
        const bool complex = mixed || (family == ag_family::crop && roll(tract_seed, 6, 0.16));
        const auto field_sample = overmap_generation::mix(tract_seed, 4);
        auto field = fields_reached(slot, 176 + field_sample % 65);
        const double coverage = 0.18 + 0.39 * overmap_generation::unit_sample(field_sample);
        const double capacity =
            complex && field.size() >= 140 ? std::max(coverage, 0.49) : coverage;
        const int budget = static_cast<int>(
            field.size() * std::min(1.0, capacity * std::sqrt(density)));
        const bool north_south_rows = static_cast<int>(slot.inward) % 2 == 0;
        std::vector<point_om_omt> attachment{slot.road};
        const auto primary =
            agriculture::choose_parcel(field, attachment, budget, north_south_rows, tract_seed);
        if (!primary) { continue; }

        const bool want_storage = roll(tract_seed, 8, storage_rate * density);
        const auto across = om_direction::displace(slot.inward);
        const auto along = om_direction::displace(om_direction::turn_right(slot.inward));
        const auto project = [&](point_om_omt p, point axis) {
            const auto offset = p - slot.road;
            return offset.x() * axis.x + offset.y() * axis.y;
        };
        const auto far_corner = primary->p_max - point{1, 1};
        const auto sides = std::minmax(
            {project(primary->p_min, along), project(far_corner, along)});
        const int track_limit =
            std::min(12, std::max(project(primary->p_min, across), project(far_corner, across)));
        std::vector<agricultural_frontage> entrances;
        // Keep access on either side of the main field rather than bisecting it.
        for (int setback = 1; setback <= 4; ++setback) {
            for (const int offset : {sides.first - setback, sides.second + setback}) {
                const auto road = slot.road + along * offset;
                if (overmap::inbounds(road, 2)
                    && road_sides[surface_index(road)].test(static_cast<int>(slot.inward))) {
                    entrances.push_back({road, slot.inward});
                }
            }
        }
        entrances.push_back(slot);
        std::set<tripoint_om_omt> reserved;
        const auto try_property =
            [&](ag_family use, std::span<const agricultural_frontage> entrances,
                const site_placement::surface_clearance& property_clearance, int acreage,
                int first_depth = 0) -> std::optional<agricultural_property> {
            std::vector<const agricultural_variant*> choices;
            int total = 0;
            for (const auto& variant : variants[use == ag_family::storage]) {
                if (variant.definition->family != use) { continue; }
                choices.push_back(&variant);
                total += variant.definition->legacy_count;
            }
            const bool complex = use == ag_family::procedural;
            const auto unavailable = [&](tripoint_om_omt p) {
                return reserved.contains(p)
                    || (p.z() == 0
                        && (fallow[surface_index(p.xy())]
                            || (!complex && primary->contains(p.xy()))));
            };
            auto property_seed = overmap_generation::mix(tract_seed, 70 + static_cast<int>(use));
            while (!choices.empty()) {
                int ticket = property_seed % total;
                const auto picked = std::ranges::find_if(choices, [&](const auto* choice) {
                    ticket -= choice->definition->legacy_count;
                    return ticket < 0;
                });
                const auto& variant = **picked;
                choices.erase(picked);
                total -= variant.definition->legacy_count;
                const int last_depth = complex ? track_limit : std::min(track_limit, 5);
                for (int depth = complex ? 3 : first_depth; depth <= last_depth; ++depth) {
                    for (const auto& entrance : entrances) {
                        if (entrance.branch && depth > 1) { continue; }
                        const auto& rotations =
                            variant.rotations[static_cast<int>(entrance.inward)];
                        for (std::size_t turn = 0; turn < rotations.size(); ++turn) {
                            const auto rotation =
                                rotations[(turn + property_seed) % rotations.size()];
                            if (auto plan = plan_agricultural_property(
                                    om, variant, entrance, rotation, depth, acreage, land,
                                    unavailable,
                                    overmap_generation::mix(property_seed, depth * 4 + turn),
                                    property_clearance)) {
                                return plan;
                            }
                        }
                    }
                }
                property_seed = overmap_generation::mix(property_seed, 1);
            }
            return std::nullopt;
        };
        const auto reserve = [&](const agricultural_property& plan) {
            for (const auto p : plan.footprint) { reserved.insert(p); }
            for (const auto& [p, terrain] : plan.tracks) { reserved.insert({p, 0}); }
        };
        std::optional<agricultural_property> farm;
        if (roll(tract_seed, 7, farm_rate * density)) {
            if (complex && budget >= 64) {
                farm = try_property(ag_family::procedural, entrances, clearance, budget);
            }
            if (!farm) { farm = try_property(family, entrances, clearance, budget); }
            if (farm) { reserve(*farm); }
        }
        std::optional<agricultural_property> storage;
        if (want_storage) {
            const auto share_access = [&](const agricultural_property& farm) {
                auto storage_clearance = clearance;
                storage_clearance.claim(farm.developed, site_placement::relationship::farm);
                std::vector<agricultural_frontage> branches;
                for (const auto& [p, terrain] : farm.tracks) {
                    branches.push_back({slot.road, om_direction::turn_left(slot.inward), p});
                    branches.push_back({slot.road, om_direction::turn_right(slot.inward), p});
                }
                std::ranges::stable_sort(branches, {}, [&](const auto& entrance) {
                    return project(*entrance.branch, across);
                });
                return try_property(
                    ag_family::storage, branches, storage_clearance, budget - farm.cultivated);
            };
            if (farm && !farm->tracks.empty()) { storage = share_access(*farm); }
            if (!storage && farm && farm->tracks.empty() && budget >= 64) {
                // Add inland access only if the resulting track can serve both properties.
                reserved.clear();
                if (auto shared = try_property(family, entrances, clearance, budget, 3)) {
                    reserve(*shared);
                    storage = share_access(*shared);
                    if (storage) { farm = std::move(shared); }
                }
                if (!storage) {
                    reserved.clear();
                    reserve(*farm);
                }
            }
            if (!storage) {
                auto storage_clearance = clearance;
                if (farm) {
                    storage_clearance.claim(farm->developed, site_placement::relationship::farm);
                }
                storage = try_property(
                    ag_family::storage, entrances, storage_clearance,
                    budget - (farm ? farm->cultivated : 0));
            }
            if (storage) { reserve(*storage); }
        }

        const auto cultivated = (farm ? farm->cultivated : 0) + (storage ? storage->cultivated : 0);
        auto remaining = budget - cultivated;
        for (const auto p : reserved) {
            if (p.z() == 0) { attachment.push_back(p.xy()); }
        }
        std::erase_if(field, [&](point_om_omt p) { return reserved.contains({p, 0}); });
        agricultural_writes parcels;
        const auto area = [](const agriculture::parcel& parcel) {
            const auto size = parcel.p_max - parcel.p_min;
            return size.x() * size.y();
        };
        const bool primary_fits = std::ranges::none_of(reserved, [&](tripoint_om_omt p) {
            return p.z() == 0 && primary->contains(p.xy());
        });
        for (unsigned int i = 0; remaining >= minimum_parcel; ++i) {
            const auto parcel =
                i == 0 && primary_fits && area(*primary) <= remaining
                    ? primary
                    : agriculture::choose_parcel(field, attachment, remaining, north_south_rows,
                                                 overmap_generation::mix(tract_seed, i));
            if (!parcel) { break; }
            const auto use = mixed && i % 3 == 1 ? ag_family::livestock : family;
            plant_parcel(parcels, *parcel, use, north_south_rows);
            remaining -= area(*parcel);
            std::erase_if(field, [&](point_om_omt p) {
                if (parcel->contains(p)) {
                    attachment.push_back(p);
                    return true;
                }
                return false;
            });
        }
        const auto claim = [&](point_om_omt p) {
            claimed[surface_index(p)] = true;
            // Leave a strip of countryside between independently selected tracts.
            for (int dy = -3; dy <= 3; ++dy) {
                for (int dx = std::abs(dy) - 3; dx <= 3 - std::abs(dy); ++dx) {
                    const auto q = p + point{dx, dy};
                    if (overmap::inbounds(q)) { fallow[surface_index(q)] = true; }
                }
            }
        };
        if (farm) { commit_agricultural_property(om, *farm, claim, clearance); }
        if (storage) { commit_agricultural_property(om, *storage, claim, clearance); }
        for (const auto& [p, terrain] : parcels) {
            om.ter_set({p, 0}, terrain);
            claim(p);
        }
    }
}

} // namespace

void overmap::place_specials(
    overmap_special_batch& enabled_specials, const overmap_generation::inputs& inputs,
    const std::unordered_set<tripoint_om_omt>& approaches, unsigned int seed,
    citygen::occurrence_allowances& allowances, std::span<const city> planned_cities,
    std::span<const city> neighboring_previews, site_placement::surface_clearance& clearance) {
    const auto& spec = get_mapgen_settings().city_spec;
    const auto migration = [&](const overmap_special& special) {
        return spec.neighborhoods.migration(special.id);
    };
    const auto eligible = [&](const overmap_special& special) {
        if (special.has_flag("GLOBALLY_UNIQUE")) { return false; }
        const auto* entry = migration(special);
        return !entry
            || (entry->independent != citygen::independent_placement::none
                && allowances.contains(entry->occurrence_from));
    };
    regional_plan::phase_timer elapsed;
    special_population population;
    std::set<overmap_special_id> counted;
    for (const auto& iter : enabled_specials) {
        const overmap_special& special = *iter.special_details;
        if (!eligible(special)) { continue; }
        const auto* entry = migration(special);
        population
            .add(special, !entry || counted.insert(entry->occurrence_from).second,
                 entry ? std::optional{allowances.at(entry->occurrence_from)} : std::nullopt);
    }

    // Larger local specials place first. Give fixed overmap sites priority.
    const auto current_om = pos();
    const auto local_priority = [&](const overmap_special_placement& placement) {
        const auto& special = *placement.special_details;
        const auto area = population.surface_areas.find(special.id);
        auto weight = area == population.surface_areas.end() ? 0 : area->second;
        if (special.use_absolute_spawn_loc() && special.at_absolute_spawn_loc(current_om)) {
            weight *= 1000;
        }
        return std::tuple{-weight, special.id.str()};
    };
    std::sort(enabled_specials.begin(), enabled_specials.end(), [&](const auto& a, const auto& b) {
        return local_priority(a) < local_priority(b);
    });

    // Prepare vectors of points for all zones
    std::array<std::vector<tripoint_om_omt>, zones> zone_points;
    for (int x = 0; x < OMAPX; x++) {
        for (int y = 0; y < OMAPY; y++) {
            const tripoint_om_omt p = {x, y, 0};
            const oter_id& t = ter(p);

            const auto current = population.terrain_zone(t);
            zone_points[current].push_back(p);
            if (current == special_underground && population.land_candidate(t)) {
                zone_points[special_land].push_back(p);
            }
        }
    }

    std::array<int, zones> point_counts{};
    for (int i = 0; i < zones; ++i) { point_counts[i] = zone_points[i].size(); }
    const auto zone_ratio = population.normalize(point_counts);

    const auto already_placed = [&](const overmap_special& special) {
        return std::ranges::any_of(overmap_special_placements, [&](const auto& placement) {
            return placement.second == special.id;
        });
    };
    const auto footprints = settlement_footprints(*this);
    std::bitset<OMAPX * OMAPY> developed;
    for (const auto& footprint : footprints) {
        const auto bounds = footprint.bounds();
        for (int y = std::max(0, bounds.p_min.y()); y < std::min(OMAPY, bounds.p_max.y()); ++y) {
            for (int x = std::max(0, bounds.p_min.x()); x < std::min(OMAPX, bounds.p_max.x());
                 ++x) {
                if (footprint.contains({x, y})) { developed.set(surface_index({x, y})); }
            }
        }
    }
    auto protected_surface = developed;
    const auto protect = [&](tripoint_om_omt p) {
        if ((p.z() == 0 || p.z() == 1) && inbounds(p)) {
            protected_surface.set(surface_index(p.xy()));
        }
    };
    for (const auto p : unique_site_tiles) { protect(p); }
    for (const auto& [p, terrain] : generated_neighborhood_tiles_) { protect({p, 0}); }
    const auto protect_specials = [&] {
        for (const auto& [p, special] : overmap_special_placements) { protect(p); }
    };
    std::vector<bool> agricultural_claims(OMAPX * OMAPY);
    const auto blocked = [&](tripoint_om_omt p) {
        assert(p.z() == 0 && inbounds(p));
        const auto index = surface_index(p.xy());
        return protected_surface.test(index) || agricultural_claims[index];
    };

    std::array<std::unique_ptr<specials_overlay>, zones> zone_overlay;
    std::map<overmap_special_id, std::vector<point_om_omt>> placed_families;
    for (int i = 0; i < zones; ++i) {
        zone_overlay[i] = std::make_unique<specials_overlay>(zone_points[i]);
        zone_overlay[i]->road_approaches = &approaches;
        zone_overlay[i]->planned_cities = planned_cities;
        zone_overlay[i]->neighboring_towns = neighboring_previews;
        zone_overlay[i]->clearance = &clearance;
        zone_overlay[i]->placed_families = &placed_families;
    }
    // An area-local unique rolled outside the starting circle would
    // prevent the start repair pass from placing its only eligible copy.
    std::optional<point_abs_omt> start_center;
    std::set<overmap_special_id> unique_starts;
    if (planning_region && dimension_id_.is_empty() && loc == point_abs_om{}) {
        const auto origins = overmap_unique_sites::primary_origins(inputs.world_seed);
        const auto center = origins.find(overmap_special_id("evac_center"));
        if (center != origins.end()) {
            start_center = center->second.xy();
            unique_starts = start_locations::area_unique_starts();
        }
    }
    const auto place_independently = [&](overmap_special_placement& iter) {
        const overmap_special& special = *iter.special_details;
        const auto* migrated = migration(special);
        auto* remaining = migrated ? &allowances.at(migrated->occurrence_from) : nullptr;
        const auto current = population.locations.at(special.id);
        const auto absolute =
            special.use_absolute_spawn_loc() && special.at_absolute_spawn_loc(current_om);
        const int amount =
            remaining ? *remaining
            : special.has_flag("UNIQUE") && already_placed(special)
                ? 0
                : roll_special_occurrences(special, zone_ratio[current], absolute);
        auto& overlay = *zone_overlay[current];
        overlay.family = migrated ? migrated->occurrence_from : special.id;
        overlay.context = rural_context_for(special, migrated);
        overlay.require_frontage = migrated && overlay.context != rural_context::none;
        if (unique_starts.contains(special.id)) { overlay.start_center = start_center; }
        const int placed = place_special_attempt(special, amount, overlay, false);
        overlay.start_center.reset();
        iter.instances_placed += placed;
        if (remaining) { *remaining -= placed; }
    };
    const auto fixed_here = [&](const overmap_special& special) {
        return special.use_absolute_spawn_loc() && special.at_absolute_spawn_loc(current_om);
    };
    for (auto& entry : enabled_specials) {
        if (eligible(*entry.special_details) && fixed_here(*entry.special_details)) {
            place_independently(entry);
        }
    }

    protect_specials();
    if (std::ranges::any_of(enabled_specials, [&](const auto& entry) {
            return eligible(*entry.special_details)
                && agricultural_entry(entry.special_details->id);
        })) {
        const auto baseline_rate = population.reference_land_rate(point_counts[special_land]);
        const auto density = baseline_rate > 0 ? zone_ratio[special_land] / baseline_rate : 1.0;
        static const overmap_location_id field("field");
        static const overmap_location_id forest_edge("forest_edge");
        std::vector<agricultural_land> land(OMAPX * OMAPY);
        for (const auto p :
             point_range<point_om_omt>(point_om_omt::zero(), point_om_omt(OMAPX - 1, OMAPY - 1))) {
            const tripoint_om_omt at{p, 0};
            if (blocked(at) || approaches.contains(at)) { continue; }
            const auto terrain = ter(at);
            land[surface_index(p)] =
                field->test(terrain) ? agricultural_land::field
                : forest_edge->test(terrain)
                    ? agricultural_land::forest_edge
                    : agricultural_land::unsuitable;
        }
        develop_agriculture(
            *this, enabled_specials, land, agricultural_claims, density, seed, clearance,
            planned_cities, neighboring_previews,
            [](const overmap_special& special, ag_direction rotation) -> const auto& {
                return special.footprint(rotation);
            });
        for (auto& overlay : zone_overlay) { overlay->agricultural_land = &agricultural_claims; }
    }

    elapsed.mark("agriculture");
    auto& land = *zone_overlay[special_land];
    struct rural_request {
        overmap_special_placement& entry;
        rural_context context;
        special_city_limits limits;
        int remaining;
        int* shared;
        int minimum;
        unsigned int seed;

        void record(int count) {
            entry.instances_placed += count;
            remaining -= count;
            minimum = std::max(0, minimum - count);
            if (shared) { *shared -= count; }
        }
    };
    std::vector<rural_request> requests;
    const auto rural_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    for (auto& entry : enabled_specials) {
        const auto& special = *entry.special_details;
        if (!eligible(special) || fixed_here(special) || agricultural_entry(special.id)) {
            continue;
        }
        const auto* migrated = migration(special);
        const auto context = rural_context_for(special, migrated);
        if (context == rural_context::none || population.locations.at(special.id) != special_land
            || !std::ranges::any_of(special.connections, rural_road_access)) {
            place_independently(entry);
            continue;
        }

        auto salt = overmap_generation::mix(rural_seed, 0x66726f6eU);
        for (const unsigned char c : special.id.str()) { salt = overmap_generation::mix(salt, c); }
        const auto random = scoped_rng(salt);
        auto* shared = migrated ? &allowances.at(migrated->occurrence_from) : nullptr;
        const auto amount =
            shared ? *shared
            : special.has_flag("UNIQUE") && already_placed(special)
                ? 0
                : roll_special_occurrences(special, zone_ratio[special_land], false);
        if (amount <= 0) { continue; }
        if (!land.rural) { land.rural.emplace(*this, developed); }
        auto& request = requests.emplace_back(rural_request{
            entry, context,
            special_city_limits(special, pos(), planned_cities, neighboring_previews, amount),
            amount, shared,
            migrated ? 0 : std::min(amount, special.get_constraints().occurrences.min), salt});
        land.context = context;
        land.family = migrated ? migrated->occurrence_from : special.id;
        land.require_frontage = true;
        land.city_limits = &request.limits;
        request.record(place_special_attempt(special, amount, land, false));
        land.city_limits = nullptr;
    }
    protect_specials();

    elapsed.mark("frontage");
    struct rural_offer {
        rural_request& request;
        tripoint_om_omt origin;
        tripoint_om_omt anchor;
        om_direction::type rotation;
        const city* town;
        unsigned int seed;
        reservation_trial trial;
        half_open_rectangle<point_om_omt> bounds;
    };
    std::vector<rural_offer> offers;
    std::vector<road_network::rural_road_site> sites;
    const auto unserved = [](const rural_request& request) {
        return request.context != rural_context::roadside && request.remaining > 0
            && (!request.shared || *request.shared > 0);
    };
    if (std::ranges::any_of(requests, unserved)) {
        auto& frontage = *land.rural;
        constexpr int spur_reach = 10;
        std::vector<unsigned char> distance(OMAPX * OMAPY, spur_reach + 1);
        std::vector<point_om_omt> pending;
        for (const auto p :
             point_range<point_om_omt>(point_om_omt::zero(), point_om_omt(OMAPX - 1, OMAPY - 1))) {
            if (frontage.has_road({p, 0})) {
                distance[surface_index(p)] = 0;
                pending.push_back(p);
            }
        }
        for (std::size_t i = 0; i < pending.size(); ++i) {
            const auto p = pending[i];
            const int next = distance[surface_index(p)] + 1;
            if (next > spur_reach) { continue; }
            for (const auto direction : boundary_neighbors) {
                const auto q = p + direction;
                if (inbounds(q) && next < distance[surface_index(q)]) {
                    distance[surface_index(q)] = next;
                    pending.push_back(q);
                }
            }
        }
        // The road survey only tests candidates here. Every trial rolls its writes back.
        std::vector<signed char> paveable(OMAPX * OMAPY, -1);
        const auto may_pave = [&](tripoint_om_omt p) -> bool {
            if (!inbounds(p, 2)) { return false; }
            const auto index = surface_index(p.xy());
            if (distance[index] > spur_reach) { return false; }
            auto& cached = paveable[index];
            if (cached < 0) {
                static const overmap_location_id field("field");
                static const overmap_location_id forest("forest");
                static const overmap_connection_id road("local_road");
                const auto terrain = ter(p);
                cached = !blocked(p) && !land.reserves_road(p) && !road_network::is_road(*this, p)
                      && (field->test(terrain) || forest->test(terrain))
                      && road->can_start_at(terrain);
            }
            return cached != 0;
        };
        const auto frontage_seed = overmap_generation::sample(0, {loc.x(), loc.y()});
        for (auto& request : requests) {
            const auto& special = *request.entry.special_details;
            if (!unserved(request)
                || !std::ranges::all_of(special.connections, rural_road_access)) {
                continue;
            }
            const auto& primary = special.connections.front();
            const auto& locations = special.required_locations();
            const auto surface = std::ranges::find_if(locations, [](const auto& location) {
                return location.p.z() == 0;
            });
            if (surface == locations.end()) { continue; }
            const int alternatives = 8 * std::min(4, request.remaining);
            int sampled = 0;
            int examined = 0;
            int previewed = 0;
            for (const auto anchor : land.order) {
                if (!land.contains(anchor)) { continue; }
                if (sampled == alternatives || ++examined > 1024 || previewed >= 48) { break; }
                if (!inbounds(anchor, 1) || !surface->can_be_placed_on(ter(anchor))
                    || distance[surface_index(anchor.xy())] > spur_reach) {
                    continue;
                }
                for (const auto rotation : om_direction::all) {
                    if (rotation != om_direction::type::north && !special.is_rotatable()) { break; }
                    const auto origin = anchor - om_direction::rotate(surface->p, rotation);
                    const auto entrance = origin + om_direction::rotate(primary.p, rotation);
                    if (!may_pave(entrance)
                        || (request.context == rural_context::homestead
                            && road_network::rural_frontage_patch(frontage_seed, entrance.xy()) % 3
                                   == 0)) {
                        continue;
                    }
                    const auto nearest = request.limits.choose(origin);
                    if (!nearest
                        || !rural_site_fits(
                            *this, special, land, request.context, origin, rotation, locations,
                            [&](auto at) { return frontage.has_road(at) || may_pave(at); })) {
                        continue;
                    }
                    auto site = road_network::rural_road_site{origin.xy(), entrance.xy(), {}};
                    const auto placement_seed =
                        overmap_generation::sample(request.seed, {origin.x(), origin.y()});
                    ++previewed;
                    auto trial = preview_reservation(
                        *this, special, origin, rotation, placement_seed, {}, true);
                    auto lo = point_om_omt(OMAPX, OMAPY);
                    auto hi = point_om_omt::zero();
                    for (const auto& [tile, before] : trial.before) {
                        if (tile.z() == 0) {
                            site.surface.push_back(tile.xy());
                            lo = {std::min(lo.x(), tile.x()), std::min(lo.y(), tile.y())};
                            hi = {std::max(hi.x(), tile.x() + 1), std::max(hi.y(), tile.y() + 1)};
                        }
                        ter_set(tile, before);
                    }
                    const bool large = site.surface.size() >= site_placement::large_surface_area;
                    if (!trial.geometry.placement.complete
                        || trial.geometry.placement.omts_used.empty()
                        || std::ranges::contains(site.surface, entrance.xy())
                        || std::ranges::any_of(trial.before, [&](const auto& change) {
                               const auto tile = change.first;
                               return !inbounds(tile, 1) || land.reserves_road(tile)
                                   || is_unique_site_reserved(tile) || overmap_special_at(tile)
                                   || (tile.z() == 0 && blocked(tile))
                                   || land.overlaps_clearance(
                                       tile, property_relationship(request.context), large);
                           })) {
                        if (previewed >= 48) { break; }
                        continue;
                    }
                    offers.push_back(
                        {request,
                         origin,
                         anchor,
                         rotation,
                         *nearest,
                         placement_seed,
                         std::move(trial),
                         {lo, hi}});
                    sites.push_back(std::move(site));
                    ++sampled;
                    break;
                }
            }
        }
    }

    const auto fits = [&](int id, std::span<const int> selected, std::span<const point_om_omt> path) {
        const auto& offer = offers[id];
        const auto& request = offer.request;
        const auto& special = *request.entry.special_details;
        int same_request = 0;
        int same_allowance = 0;
        int same_city = 0;
        for (const int earlier : selected) {
            const auto& other = offers[earlier];
            same_request += &request == &other.request;
            same_allowance += request.shared && request.shared == other.request.shared;
            same_city += &request == &other.request && offer.town == other.town;
            const auto& a = sites[id].surface;
            const auto& b = sites[earlier].surface;
            const int gap = site_placement::gap(
                property_relationship(request.context),
                a.size() >= site_placement::large_surface_area,
                property_relationship(other.request.context),
                b.size() >= site_placement::large_surface_area);
            const auto& bounds = offer.bounds;
            const auto& other_bounds = other.bounds;
            if (bounds.p_min.x() - other_bounds.p_max.x() >= gap
                || other_bounds.p_min.x() - bounds.p_max.x() >= gap
                || bounds.p_min.y() - other_bounds.p_max.y() >= gap
                || other_bounds.p_min.y() - bounds.p_max.y() >= gap) {
                continue;
            }
            if (std::ranges::any_of(a, [&](auto p) {
                    return std::ranges::any_of(b, [&](auto q) { return square_dist(p, q) <= gap; });
                })) {
                return false;
            }
        }
        const auto nearest = request.limits.choose(offer.origin);
        const bool large = sites[id].surface.size() >= site_placement::large_surface_area;
        return nearest && *nearest == offer.town && same_request < request.remaining
            && (!request.shared || same_allowance < *request.shared)
            && (!request.limits.need_city
                || request.limits.counts.at(offer.town) + same_city < request.limits.max_per_city)
            && land.contains(offer.anchor)
            && std::ranges::none_of(
                   offer.trial.before,
                   [&](const auto& change) {
                       const auto [tile, before] = change;
                       return ter(tile) != before || land.reserves_road(tile)
                           || overmap_special_at(tile)
                           || land.overlaps_clearance(
                               tile, property_relationship(request.context), large);
                   })
            && rural_site_fits(
                   *this, special, land, request.context, offer.origin, offer.rotation,
                   special.required_locations(),
                   [&](auto p) {
                       return land.rural->has_road(p) || std::ranges::contains(path, p.xy());
                   });
    };
    const auto commit = [&](int id) {
        const auto& offer = offers[id];
        auto& request = offer.request;
        const auto& special = *request.entry.special_details;
        const auto random = scoped_rng(offer.seed);
        prepare_rural_access(*this, special, offer.origin, offer.rotation);
        const auto tiles = place_special(
            special, offer.origin, offer.rotation, city{}, false, false, &offer.trial.geometry,
            true, true);
        assert(!tiles.empty());
        for (const auto tile : tiles) { protect(tile); }
        auto footprint = tiles;
        for (const auto& [tile, before] : offer.trial.before) { footprint.push_back(tile); }
        land.claim_property(footprint, request.context);
        for (const auto tile : footprint) {
            if (tile.z() == 0) { land.erase(tile); }
        }
        land.erase(offer.anchor);
        request.limits.record(offer.town);
        request.record(1);
    };
    elapsed.mark("offers");
    place_regional_roads(
        spec.city_size >= 0 ? spec.city_size : inputs.city_size,
        spec.city_spacing >= 0 ? spec.city_spacing : inputs.city_spacing,
        {sites, [&](int id) { return unserved(offers[id].request); }, fits, commit}, blocked,
        rural_seed);

    elapsed.mark("access_roads");
    land.skip_frontage = true;
    land.require_frontage = false;
    for (auto& request : requests) {
        if (request.minimum == 0) { continue; }
        const auto random = scoped_rng(overmap_generation::mix(request.seed, 2));
        land.context = request.context;
        const auto* migrated = migration(*request.entry.special_details);
        land.family = migrated ? migrated->occurrence_from : request.entry.special_details->id;
        land.city_limits = &request.limits;
        request.record(
            place_special_attempt(*request.entry.special_details, request.minimum, land, false));
    }
    land.city_limits = nullptr;
    elapsed.mark("rural_fallback");
}

void overmap::place_mongroups() {
    for (const auto& [tile, special] : overmap_special_placements) {
        if (special == overmap_special_central_lab && tile.z() == 0
            && ter(tile) == "central_lab_entrance") {
            add_mon_group(
                mongroup(GROUP_DIMENSIONAL_SURFACE,
                         project_to<coords::sm>(project_combine(pos(), tile)), 5, 30));
        }
    }

    // Place the "put me anywhere" groups
    int numgroups = rng(0, 3);
    for (int i = 0; i < numgroups; i++) {
        auto offset = tripoint_om_sm(rng(0, OMAPX * 2 - 1), rng(0, OMAPY * 2 - 1), 0);
        add_mon_group(
            mongroup(GROUP_WORM, project_combine(pos(), offset), rng(20, 40), rng(30, 50)));
    }
}

void overmap::place_nemesis(const tripoint_abs_omt p) {
    mongroup nemesis(GROUP_NEMESIS, project_to<coords::sm>(p), 1, 1);
    nemesis.horde = true;
    nemesis.horde_behaviour = "nemesis";
    add_mon_group(nemesis);
}

auto overmap::global_base_point() const -> point_abs_omt { return project_to<coords::omt>(loc); }

void overmap::place_radios() {
    auto strength = []() { return rng(RADIO_MIN_STRENGTH, RADIO_MAX_STRENGTH); };
    std::string message;
    for (int i = 0; i < OMAPX; i++) {
        for (int j = 0; j < OMAPY; j++) {
            tripoint_om_omt pos_omt(i, j, 0);
            point_om_sm pos_sm = project_to<coords::sm>(pos_omt.xy());

            // Since location have id such as "radio_tower_1_north", we must check the beginning of
            // the id
            if (is_ot_match("radio_tower", ter(pos_omt), ot_match_type::prefix)) {
                if (one_in(3)) {
                    radios.emplace_back(pos_sm, strength(), "", radio_type::WEATHER_RADIO);
                } else {
                    message = SNIPPET.expand(
                        SNIPPET.random_from_category("radio_archive")
                            .value_or(translation())
                            .translated());
                    radios.emplace_back(pos_sm, strength(), message);
                }
            } else if (is_ot_match("lmoe", ter(pos_omt), ot_match_type::prefix)) {
                message = string_format(
                    _("This is automated emergency shelter beacon %d%d."
                      "  Supplies, amenities and shelter are stocked."),
                    i, j);
                radios.emplace_back(pos_sm, strength() / 2, message);
            } else if (is_ot_match("fema_entrance", ter(pos_omt), ot_match_type::prefix)) {
                message = string_format(
                    _("This is FEMA camp %d%d."
                      "  Supplies are limited, please bring supplemental food, water, and bedding."
                      "  This is FEMA camp %d%d.  A designated long-term emergency shelter."),
                    i, j, i, j);
                radios.emplace_back(pos_sm, strength(), message);
            } else if (ter(pos_omt) == "central_lab_entrance"
                       && overmap_special_at(pos_omt) == overmap_special_central_lab) {
                std::string message = _(
                    "If you can hear this message, the probe to 021XC is functioning correctly.");
                // Repeat the message on different frequencies
                for (int i = 0; i < 10; i++) {
                    radios.emplace_back(pos_sm, RADIO_MAX_STRENGTH, message);
                }
            }
        }
    }
}

auto overmap::open(
    const dimension_id& dim_id, const overmap_generation::inputs& inputs,
    overmap_special_batch& enabled_specials) -> void {
    const auto ter_reader = [&](std::istream& fin) {
        overmap::unserialize(fin, string_format("overmap terrain %d.%d", loc.x(), loc.y()));
    };

    if (get_active_world()->read_overmap(dim_id.str(), loc, ter_reader)) {
        const auto plr_reader = [&](std::istream& fin) {
            overmap::
                unserialize_view(fin, string_format("overmap visibility %d.%d", loc.x(), loc.y()));
        };
        get_active_world()->read_overmap_player_visibility(dim_id.str(), loc, plr_reader);
    } else {
        generate(enabled_specials, inputs);
    }
}

// Note: this may throw io errors from std::ofstream
auto overmap::save(const dimension_id& dim_id) const -> void {
    if (load_failed) { return; }
    get_active_world()
        ->write_overmap_player_visibility(dim_id.str(), loc, [&](std::ostream& stream) {
            serialize_view(stream);
        });

    get_active_world()->write_overmap(dim_id.str(), loc, [&](std::ostream& stream) {
        serialize(stream);
    });
}

void overmap::save() const {
    // Legacy overload: delegates to the dim-aware version using the
    // currently-active dimension.  Not safe for background threads; use
    // save(dim_id) instead when calling from worker contexts.
    save(g_active_dimension_id);
}

void overmap::add_mon_group(const mongroup& group) {
    // Monster groups: the old system had large groups (radius > 1),
    // the new system transforms them into groups of radius 1, this also
    // makes the diffuse setting obsolete (as it only controls how the radius
    // is interpreted) - it's only used when adding monster groups with function.
    if (group.radius == 1) {
        zg.insert(std::pair<tripoint_om_sm, mongroup>(
            project_remain<coords::om>(group.abs_pos).remainder_tripoint, group));
        return;
    }
    // diffuse groups use a circular area, non-diffuse groups use a rectangular area
    const int rad = std::max<int>(0, group.radius);
    const double total_area = group.diffuse ? std::pow(rad + 1, 2) : (rad * rad * M_PI + 1);
    const double pop = std::max<int>(0, group.population);
    for (int x = -rad; x <= rad; x++) {
        for (int y = -rad; y <= rad; y++) {
            const int dist =
                group.diffuse
                    ? square_dist(point(x, y), point_zero)
                    : trig_dist(point(x, y), point_zero);
            if (dist > rad) { continue; }
            // Population on a single submap, *not* a integer
            double pop_here;
            if (rad == 0) {
                pop_here = pop;
            } else if (group.diffuse) {
                pop_here = pop / total_area;
            } else {
                // non-diffuse groups are more dense towards the center.
                // This computation is delicate, be careful and see
                // https://github.com/CleverRaven/Cataclysm-DDA/issues/26941
                pop_here = (static_cast<double>(rad - dist) / rad) * pop / total_area;
            }
            if (pop_here > pop || pop_here < 0) {
                dbg(DL::Error) << "overmap::add_mon_group: " << group.type.str()
                               << " - invalid population here: " << pop_here;
            }
            int p = std::max(0, static_cast<int>(std::floor(pop_here)));
            if (pop_here - p != 0) {
                // in case the population is something like 0.2, randomly add a
                // single population unit, this *should* on average give the correct
                // total population.
                const int mod = static_cast<int>(10000.0 * (pop_here - p));
                if (x_in_y(mod, 10000)) { p++; }
            }
            if (p == 0) { continue; }
            // Exact copy to keep all important values, only change what's needed
            // for a single-submap group.
            mongroup tmp(group);
            tmp.radius = 1;
            tmp.abs_pos += point(x, y);
            tmp.population = p;
            // This *can* create groups outside of the area of this overmap.
            // As this function is called during generating the overmap, the
            // neighboring overmaps might not have been generated and one can't access
            // them through the overmapbuffer as this would trigger generating them.
            // This would in turn to lead to a call to this function again.
            // To avoid this, the overmapbuffer checks the monster groups when loading
            // an overmap and moves groups with out-of-bounds position to another overmap.
            add_mon_group(tmp);
        }
    }
}

void overmap::for_each_npc(const std::function<void(npc&)>& callback) {
    for (auto& guy : npcs) { callback(*guy); }
}

void overmap::for_each_npc(const std::function<void(const npc&)>& callback) const {
    for (auto& guy : npcs) { callback(*guy); }
}

auto overmap::find_npc(const character_id& id) const -> shared_ptr_fast<npc> {
    for (const auto& guy : npcs) {
        if (guy->getID() == id) { return guy; }
    }
    return nullptr;
}

auto overmap::is_omt_generated(const tripoint_om_omt& loc) const -> bool {
    // Detached jobs describe fresh terrain. Looking up submaps here can perform
    // a storage read per footprint cell and make a replay depend on exploration.
    if (planning_region || !inbounds(loc)) { return false; }

    // Location is local to this overmap, but we need global submap coordinates
    // for the mapbuffer lookup.
    tripoint_abs_sm global_sm_loc = project_to<coords::sm>(project_combine(pos(), loc));

    // TODO: fix point types
    const bool is_generated =
        MAPBUFFER_REGISTRY.get(dimension_id_).lookup_submap(global_sm_loc) != nullptr;

    return is_generated;
}

void overmap::set_electric_grid_connections(
    const tripoint_om_omt& p, const std::bitset<six_cardinal_directions.size()>& connections) {
    electric_grid_connections[p] = connections;
    for (size_t i = 0; i < six_cardinal_directions.size(); i++) {
        tripoint_om_omt other_p = p + six_cardinal_directions[i];
        tripoint_abs_omt other_p_global = project_combine(pos(), other_p);
        overmap_with_local_coords other =
            get_overmapbuffer(dimension_id_).get_om_global(other_p_global);
        size_t opposite_direction = i + ((i % 2) ? -1 : 1);
        other.om->electric_grid_connections[other.local][opposite_direction] = connections[i];
    }
}

auto overmap_specials::create_building_from(const oter_type_str_id& base) -> overmap_special_id {
    const overmap_special_id new_id("FakeSpecial_" + base.str());
    if (new_id.is_valid()) { return new_id; }
    // TODO: Get rid of the hard-coded ids.
    static const overmap_location_id land("land");
    static const overmap_location_id swamp("swamp");

    overmap_special_terrain ter;
    ter.terrain = base.obj().get_first().id();
    ter.locations.insert(land);
    ter.locations.insert(swamp);

    overmap_special new_special(new_id, ter);

    new_special.set_flag("ELECTRIC_GRID");

    return specials.insert(new_special).id;
}

namespace io {
template <> auto enum_to_string<ot_match_type>(ot_match_type data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case ot_match_type::exact:
            return "EXACT";
        case ot_match_type::type:
            return "TYPE";
        case ot_match_type::prefix:
            return "PREFIX";
        case ot_match_type::contains:
            return "CONTAINS";
        // *INDENT-ON*
        case ot_match_type::num_ot_match_type:
            break;
    }
    debugmsg("Invalid ot_match_type");
    abort();
}
} // namespace io

constexpr tripoint_abs_omt overmap::invalid_tripoint;

auto oter_no_dir(const oter_id& oter) -> std::string {
    std::string base_oter_id = oter.id().c_str();
    size_t oter_len = base_oter_id.size();
    if (oter_len > 7) {
        if (base_oter_id.substr(oter_len - 6, 6) == "_south") {
            return base_oter_id.substr(0, oter_len - 6);
        } else if (base_oter_id.substr(oter_len - 6, 6) == "_north") {
            return base_oter_id.substr(0, oter_len - 6);
        }
    }
    if (oter_len > 6) {
        if (base_oter_id.substr(oter_len - 5, 5) == "_west") {
            return base_oter_id.substr(0, oter_len - 5);
        } else if (base_oter_id.substr(oter_len - 5, 5) == "_east") {
            return base_oter_id.substr(0, oter_len - 5);
        }
    }
    return base_oter_id;
}

auto oter_get_rotation_dir(const oter_id& oter) -> om_direction::type {
    for (const om_direction::type& rot : om_direction::all) {
        const std::string& rot_s = om_direction::get_suffix(rot);
        if (oter.id().str().ends_with(rot_s)) { return rot; }
    }
    return om_direction::type::invalid;
}

auto oter_get_rotations(const oter_id& oter) -> int {
    return om_direction::get_num_cw_rotations(oter_get_rotation_dir(oter));
}

auto oter_get_rotation_string(const oter_id& oter) -> const std::string& {
    return om_direction::get_suffix(oter_get_rotation_dir(oter));
}

auto belongs_to_connection(const overmap_connection_id& id, const oter_id& oter) -> bool {
    return is_ot_match(id->default_terrain.str(), oter, ot_match_type::type);
}
