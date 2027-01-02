#include "avatar.h"
#include "catch/catch.hpp"
#include "character_id.h"
#include "filesystem.h"
#include "game.h"
#include "game/active_world.h"
#include "game_constants.h"
#include "json.h"
#include "map/map.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "map/mapdata.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "mapgen/mapgendata.h"
#include "options.h"
#include "overmap/agriculture.h"
#include "overmap/city_footprint.h"
#include "overmap/city_layout_observer.h"
#include "overmap/overmap.h"
#include "overmap/overmap_connection.h"
#include "overmap/overmap_generation_plan.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "overmap/property_access.h"
#include "overmap/regional_roads.h"
#include "overmap/road_network.h"
#include "overmap/road_profile.h"
#include "overmap/rural_road_routes.h"
#include "overmap/simple_pathfinding.h"
#include "overmap/site_border.h"
#include "overmap/site_clearance.h"
#include "overmap/unique_site_batch.h"
#include "rng.h"
#include "start_location.h"
#include "state_helpers.h"
#include "trap.h"
#include "utils/scoped_rng.h"
#include "world.h"
#include "world_type.h"
#include "worldfactory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <future>
#include <iostream>
#include <map>
#include <numbers>
#include <ranges>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

namespace {

using overmap_generation::position;

constexpr auto world_seed = 71432U;

TEST_CASE("agricultural parcels fit contiguous land and acreage", "[unit][overmap][agriculture]") {
    const auto rectangle = [](point_om_omt origin, int width, int length) {
        std::vector<point_om_omt> tiles;
        for (int y = 0; y < length; ++y) {
            for (int x = 0; x < width; ++x) { tiles.push_back(origin + point{x, y}); }
        }
        return tiles;
    };
    const auto area = [](const agriculture::parcel& parcel) {
        const auto size = parcel.p_max - parcel.p_min;
        return size.x() * size.y();
    };
    const auto access = rectangle({0, -1}, 10, 1);
    auto open = rectangle({0, 0}, 10, 12);
    const auto large = agriculture::choose_parcel(open, access, 100, true, world_seed);
    REQUIRE(large);
    CHECK(area(*large) > 16);
    CHECK(area(*large) <= 100);
    const auto small = agriculture::choose_parcel(open, access, 6, true, world_seed);
    REQUIRE(small);
    CHECK(area(*small) == 6);

    std::ranges::reverse(open);
    const auto repeated = agriculture::choose_parcel(open, access, 100, true, world_seed);
    REQUIRE(repeated);
    CHECK(repeated->p_min == large->p_min);
    CHECK(repeated->p_max == large->p_max);

    SECTION("adjoining rectangles favor a broad shared edge") {
        const auto neighbor = rectangle({-1, 0}, 1, 8);
        const auto adjoining = agriculture::choose_parcel(open, neighbor, 24, true, world_seed);
        REQUIRE(adjoining);
        CHECK(adjoining->p_min.x() == 0);
        CHECK(adjoining->p_max.y() - adjoining->p_min.y() >= 6);
    }

    SECTION("a protected strip and a narrow frontage constrain expansion") {
        auto pocket = rectangle({0, 0}, 2, 4);
        const auto disconnected = rectangle({0, 5}, 10, 12);
        pocket.insert(pocket.end(), disconnected.begin(), disconnected.end());
        const auto parcel = agriculture::choose_parcel(pocket, access, 100, true, world_seed);
        REQUIRE(parcel);
        CHECK(parcel->p_min == point_om_omt{0, 0});
        CHECK(parcel->p_max == point_om_omt{2, 4});
        std::erase(pocket, point_om_omt{1, 2});
        CHECK_FALSE(agriculture::choose_parcel(pocket, access, 100, true, world_seed));
    }
}

TEST_CASE("vehicle openings need a full-width road landing", "[unit][mapgen][roads]") {
    using om_direction::type;
    using property_access::mode;
    const road_profile::edge lane{4, 20};
    const road_profile::edge closed{};
    const road_profile::layout
        street({closed, lane, closed, lane}, 0, {}, road_profile::setting::urban);
    const road_profile::layout
        bend({lane, lane, closed, closed}, 0, {}, road_profile::setting::urban);
    const property_access::opening wide{type::north, 2, 21, mode::shared, true};
    const property_access::opening narrow{type::north, 8, 15, mode::shared, true};
    CHECK(road_profile::vehicle_landing_depth(street, wide) == 4);
    CHECK_FALSE(road_profile::vehicle_landing_depth(bend, wide));
    CHECK(road_profile::vehicle_landing_depth(bend, narrow).has_value());
    CHECK_FALSE(road_profile::vehicle_landing_depth({}, narrow));
}

TEST_CASE(
    "rural road geometry carries widths and paint through rotations", "[unit][mapgen][roads]") {
    using road_profile::paint;
    using road_profile::surface;
    const road_profile::edge small{6, 18};
    const road_profile::edge collector{4, 20, paint::dashed_yellow};
    const road_profile::edge major{0, 24, paint::solid_yellow, true};
    const auto row = [](const road_profile::layout& road, int arm, int depth) {
        std::array<surface, 24> result{};
        for (int x = 0; x < 24; ++x) {
            result[x] = road.at(point{x, depth}.rotate(arm, {24, 24}), {});
        }
        return result;
    };
    const auto width = [](const auto& cross_section) {
        return std::ranges::count_if(cross_section, [](auto tile) {
            return tile != surface::roadside;
        });
    };

    for (int arm = 0; arm < 4; ++arm) {
        CAPTURE(arm);
        std::array<road_profile::edge, 4> edges{};
        edges[arm] = major;
        edges[(arm + 2) % 4] = small;
        const road_profile::layout road(edges);
        CHECK(width(row(road, arm, 0)) == 24);
        CHECK(width(row(road, (arm + 2) % 4, 0)) == 12);
        CHECK(width(row(road, arm, 11)) == width(row(road, (arm + 2) % 4, 11)));
        CHECK(width(row(road, arm, 11)) > 12);
        CHECK(width(row(road, arm, 11)) < 24);
        CHECK(std::ranges::count(row(road, (arm + 2) % 4, 0), surface::pavement) == 12);
    }

    const road_profile::edge major_east_branch{0, 23, paint::solid_yellow, true};
    const road_profile::layout tee({major_east_branch, small, collector, {}});
    CHECK(width(row(tee, 0, 0)) == 23);
    CHECK(width(row(tee, 1, 0)) == 12);
    CHECK(width(row(tee, 2, 0)) == 16);
    CHECK(row(tee, 0, 0)[11] == surface::solid_ns);
    CHECK(row(tee, 0, 0)[12] == surface::solid_ns);
    CHECK(row(tee, 0, 0)[5] == surface::white_ns);
    CHECK(row(tee, 0, 0)[18] == surface::white_ns);
    CHECK(row(tee, 0, 6)[11] == surface::pavement);
    CHECK(row(tee, 0, 6)[5] == surface::pavement);

    const road_profile::layout priority({major, small, major, {}});
    CHECK(priority.priority_connections() == 0b0101U);
    for (int y = 0; y < 24; ++y) {
        CAPTURE(y);
        CHECK(width(row(priority, 0, y)) == 24);
    }
    for (int y : {4, 11, 12, 18}) {
        CAPTURE(y);
        CHECK(priority.at({11, y}, {0, -11}) == surface::solid_ns);
        CHECK(priority.at({12, y}, {0, -11}) == surface::solid_ns);
    }
    CHECK(priority.at({5, 11}, {0, -11}) == surface::white_ns);
    CHECK(priority.at({5, 14}, {0, -11}) == surface::pavement);
    CHECK(priority.at({0, 12}, {}) == surface::pavement);

    const road_profile::edge major_two_branches{1, 23, paint::solid_yellow, true};
    const road_profile::layout cross({major_two_branches, small, major_two_branches, collector});
    CHECK(cross.at({1, 11}, {}) == surface::pavement);
    CHECK(cross.at({11, 11}, {}) == surface::solid_ns);
    const road_profile::layout equal_major(
        {major_two_branches, major, major_two_branches, collector});
    CHECK(equal_major.priority_connections() == 0U);
    CHECK(equal_major.at({11, 11}, {}) == surface::pavement);

    const road_profile::layout collector_tee({small, collector, {}, collector});
    CHECK(collector_tee.priority_connections() == 0b1010U);
    CHECK(collector_tee.at({11, 11}, {}) == surface::pavement);
    CHECK(collector_tee.at({12, 11}, {}) == surface::yellow);

    const std::array
        turns{surface::solid_ne, surface::solid_es, surface::solid_sw, surface::solid_wn};
    for (int arm = 0; arm < 4; ++arm) {
        CAPTURE(arm);
        std::array<road_profile::edge, 4> edges{};
        edges[arm] = major;
        edges[(arm + 1) % 4] = major;
        edges[(arm + 2) % 4] = small;
        const road_profile::layout major_bend(edges);
        const auto at = [&](point local) { return major_bend.at(local.rotate(arm, {24, 24}), {}); };
        const auto vertical = arm % 2 == 0 ? surface::solid_ns : surface::solid_ew;
        const auto horizontal = arm % 2 == 0 ? surface::solid_ew : surface::solid_ns;
        CHECK(at({11, 6}) == vertical);
        CHECK(at({12, 6}) == vertical);
        CHECK(at({12, 11}) == turns[arm]);
        CHECK(at({11, 12}) == turns[arm]);
        CHECK(at({17, 11}) == horizontal);
        CHECK(at({17, 12}) == horizontal);
        const auto branch = row(major_bend, (arm + 2) % 4, 0);
        CHECK(std::ranges::all_of(branch.begin() + 6, branch.begin() + 18, [](surface tile) {
            return tile != surface::roadside;
        }));
        CHECK(at({11, 19}) == surface::pavement);
    }

    const road_profile::layout straight({major, {}, major, {}});
    for (int y = -7; y <= 7; ++y) {
        CAPTURE(y);
        const int painted = (y % 6 + 6) % 6 < 3;
        CHECK(straight.at({5, 1}, {0, y - 1}) == (painted ? surface::white_ns : surface::pavement));
        CHECK(
            straight.at({18, 1}, {0, y - 1}) == (painted ? surface::white_ns : surface::pavement));
        CHECK(straight.at({11, 1}, {0, y - 1}) == surface::solid_ns);
    }
}

TEST_CASE("diagonal roads keep their width and bevel both shoulders", "[unit][mapgen][roads]") {
    using road_profile::paint;
    using road_profile::surface;
    constexpr road_profile::edge small{6, 18};
    constexpr road_profile::edge collector{4, 20, paint::dashed_yellow};
    for (unsigned side = 0; side < 4; ++side) {
        for (const auto road : {small, collector}) {
            CAPTURE(side, road.width());
            const unsigned exit = (side + 1) % 4;
            const unsigned reciprocal = (exit + 2) % 4;
            std::array<road_profile::edge, 4> arms{};
            arms[side] = arms[exit] = road;
            const auto both = (1U << side) | (1U << exit);
            const road_profile::layout diagonal(arms, both);
            const int extra = std::lround(road.width() / std::numbers::sqrt2) - road.width() / 2;
            std::array<int, 4> bevels{};
            bevels[side] = exit == 1 || exit == 2 ? extra : -extra;
            const road_profile::layout transition(arms, 1U << exit, bevels);
            const unsigned approach_side = (side + 2) % 4;
            std::array<road_profile::edge, 4> straight_arms{};
            straight_arms[side] = straight_arms[approach_side] = road;
            bevels[approach_side] = bevels[side];
            bevels[side] = 0;
            const road_profile::layout approach(straight_arms, 0, bevels);
            std::array<road_profile::edge, 4> next_arms{};
            next_arms[reciprocal] = next_arms[approach_side] = road;
            const road_profile::layout next(next_arms, (1U << reciprocal) | (1U << approach_side));
            const auto rotate = [=](point p) { return p.rotate(side, {24, 24}); };
            const point offset = (rotate({1, 0}) - rotate({0, 0})) * 24;
            const point north = (rotate({0, 0}) - rotate({0, 1})) * 24;
            const point origin{-48, 24};

            // Both shoulders advance monotonically through the join, not out and back.
            int previous_first = road.first;
            int previous_last = road.last;
            for (int y = -4; y <= 3; ++y) {
                int first = 24;
                int last = 0;
                for (int x = 0; x < 24; ++x) {
                    const auto square =
                        y < 0 ? approach.at(rotate({x, 24 + y}), origin + north)
                              : transition.at(rotate({x, y}), origin);
                    if (square == surface::roadside) { continue; }
                    first = std::min(x, first);
                    last = x + 1;
                }
                CAPTURE(y, first, last);
                REQUIRE(first < last);
                CHECK((first == previous_first || first == previous_first + 1));
                CHECK((last == previous_last || last == previous_last + 1));
                previous_first = first;
                previous_last = last;
            }

            // Sample a full row across two tiles so the width check cannot clip the shoulders.
            int paved = 0;
            for (int x = 0; x < 24; ++x) {
                paved += diagonal.at(rotate({x, 11}), origin) != surface::roadside;
                paved += next.at(rotate({x, 11}), origin + offset) != surface::roadside;
            }
            CHECK(paved / std::numbers::sqrt2 == Approx(road.width()).margin(1));
        }
    }
}

// The mapgen resolver reads reciprocal links and classifications from the world's overmap buffer.
TEST_CASE("rural mapgen joins only consecutive eligible bends", "[integration][mapgen][roads]") {
    const auto dim = dimension_id("test_diagonal_roads");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& roads = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {2 * OMAPX - 1, 2 * OMAPY - 1, 1};
    roads.set_pocket_info(pocket);
    const point_abs_om area{};
    auto batch = overmap_special_batch(area);
    roads.create_custom_overmap(area, batch);
    auto& om = roads.get(area);
    const std::array
        path{tripoint_om_omt{19, 19, 0}, tripoint_om_omt{20, 19, 0}, tripoint_om_omt{20, 20, 0},
             tripoint_om_omt{21, 20, 0}, tripoint_om_omt{21, 21, 0}, tripoint_om_omt{22, 21, 0}};
    const std::array terrain{"road_ew", "road_sw", "road_ne", "road_sw", "road_ne", "road_ew"};
    for (std::size_t i = 0; i < path.size(); ++i) { om.ter_set(path[i], oter_id(terrain[i])); }
    om.ter_set(path.front() + tripoint{-1, 0, 0}, oter_id("road_ew"));
    om.ter_set(path.back() + tripoint{1, 0, 0}, oter_id("road_ew"));
    const auto profile = [&](std::size_t i) {
        return road_profile::resolve(roads, project_combine(area, path[i]), *om.ter(path[i]));
    };
    SECTION("pavement meets at both joins and paint meets across the diagonal seam") {
        mapgen_constructor scratch(MAPBUFFER_REGISTRY.get(dim));
        const auto build = [&](int index, int x) {
            const auto pos = project_combine(area, path[index]);
            scratch.reset_scratch_omt(pos, ter_id("t_dirt"), f_null, tr_null);
            const auto seed = scoped_rng(99);
            auto dat = mapgendata(pos, scratch, calendar::turn, nullptr, roads);
            mapgen_road(dat);
            std::array<int, 24> result{};
            for (int y = 0; y < 24; ++y) {
                const auto t = scratch.ter(point_omt_ms{x, y});
                result[y] = t == t_pavement_y ? 2 : t == t_pavement ? 1 : 0;
            }
            return result;
        };
        for (const int index : {0, 2, 4}) {
            CAPTURE(index);
            const auto left = build(index, 23);
            const auto right = build(index + 1, 0);
            for (int y = 0; y < 24; ++y) { CHECK((left[y] > 0) == (right[y] > 0)); }
            if (index == 2) {
                CHECK(left == right);
                CHECK(std::ranges::contains(left, 2));
            }
            CHECK(build(index + 1, 0) == right);
            CHECK(build(index, 23) == left);
        }
    }
    SECTION("a bridge preserves its approach without canceling the diagonal") {
        REQUIRE(profile(1).is_diagonal());
        om.ter_set(path[0], oter_id("bridgehead_ground_east"));
        CHECK_FALSE(profile(1).is_diagonal());
        CHECK(profile(1).edges[3].markings == road_profile::paint::bridge);
        CHECK(profile(2).is_diagonal());
        CHECK(profile(3).is_diagonal());
    }
}

// The mapgen resolver reads classifications and settlement footprints from the world's overmap.
TEST_CASE("urban street profiles meet the rural approach", "[integration][mapgen][roads]") {
    const auto dim = dimension_id("test_urban_road_seam");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& roads = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {2 * OMAPX - 1, 2 * OMAPY - 1, 1};
    roads.set_pocket_info(pocket);
    const point_abs_om area{};
    auto batch = overmap_special_batch(area);
    roads.create_custom_overmap(area, batch);
    auto& om = roads.get(area);
    const tripoint_om_omt junction{30, 30, 0};
    om.cities.emplace_back(junction.xy(), 4);
    const auto absolute = [&](tripoint_om_omt p) { return project_combine(area, p); };
    auto country = junction + tripoint_east;
    while (road_profile::in_settlement(roads, absolute(country))) { country += tripoint_east; }
    const auto city_edge = country + tripoint_west;
    REQUIRE(city_edge != junction);

    om.ter_set(junction, oter_id("road_nesw"));
    om.ter_set(junction + tripoint_west, oter_id("road_ew"));
    om.ter_set(junction + tripoint_south, oter_id("road_ns"));
    const auto bend = junction + tripoint_north;
    om.ter_set(bend, oter_id("road_es"));
    om.ter_set(bend + tripoint_east, oter_id("road_ew"));
    std::stringstream metadata;
    {
        JsonOut js(metadata);
        js.start_object();
        js.member("road_network");
        js.start_object();
        js.member("version", 1);
        js.member("island_towns", std::vector<point_om_omt>{});
        js.member("edges");
        js.start_array();
        using enum road_network::road_class;
        const auto write_edge =
            [&](tripoint_om_omt a, tripoint_om_omt b, road_network::road_class kind) {
                js.start_array();
                const auto [first, last] = road_network::canonical_edge(a, b);
                js.write(first);
                js.write(last);
                js.write(static_cast<int>(kind));
                js.end_array();
            };
        write_edge(junction + tripoint_west, junction, arterial);
        write_edge(junction, junction + tripoint_south, collector);
        for (auto p = junction; p != country + tripoint_east; p += tripoint_east) {
            const auto next = p + tripoint_east;
            om.ter_set(next, oter_id("road_ew"));
            write_edge(p, next, arterial);
        }
        js.end_array();
        js.end_object();
        js.end_object();
    }
    om.unserialize(metadata, "urban pavement fixture");

    mapgen_constructor scratch(MAPBUFFER_REGISTRY.get(dim));
    const auto generate = [&](tripoint_om_omt tile) {
        const auto p = absolute(tile);
        scratch.reset_scratch_omt(p, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(p, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
    };
    const auto at = [&](int x, int y) { return scratch.ter(point_omt_ms{x, y}); };
    generate(junction);
    for (int x = 4; x < 20; ++x) { CHECK(at(x, 0) == t_pavement); }
    CHECK(at(3, 0) == t_sidewalk);
    CHECK(at(20, 0) == t_sidewalk);
    CHECK(at(11, 23) == t_pavement_y);
    CHECK(at(11, 12) == ter_id("t_pavement_y_solid_ew"));

    generate(bend);
    CHECK(at(4, 4) == t_pavement);
    CHECK(at(3, 4) == t_sidewalk);
    CHECK(at(4, 3) == t_sidewalk);

    std::array<ter_id, 24> city_opening;
    generate(city_edge);
    for (int y = 0; y < 24; ++y) { city_opening[y] = at(23, y); }
    generate(country);
    for (int y = 3; y < 21; ++y) {
        const auto expected = y == 11 || y == 12 ? ter_id("t_pavement_y_solid_ew") : t_pavement;
        CHECK(city_opening[y] == expected);
        CHECK(at(0, y) == expected);
    }
    CHECK(city_opening[2] == t_sidewalk);
    CHECK(city_opening[21] == t_sidewalk);
    CHECK(at(0, 2) != t_pavement);
    CHECK(at(0, 21) != t_pavement);
    CHECK(at(23, 2) == t_pavement);
    CHECK(at(23, 21) == t_pavement);
}

TEST_CASE("mapgen filters vehicle footprints before placement", "[data][mapgen][roads]") {
    mapbuffer buffer;
    mapgen_constructor scratch(buffer);
    const vproto_id bike("bicycle_test");
    const point_omt_ms anchor{12, 12};
    const auto seed = scoped_rng(99);
    scratch.reset_scratch_omt(tripoint_abs_omt{}, ter_id("t_dirt"), f_null, tr_null);
    scratch.ter_set(anchor, t_pavement);
    const auto allowed = [](const ter_id& id) { return id == t_pavement; };
    scratch.with_vehicle_terrain(allowed, [&] {
        CHECK_FALSE(scratch.add_vehicle(bike, anchor, 45_degrees));
    });
    CHECK(scratch.get_vehicles().empty());
    scratch.reset_scratch_omt(tripoint_abs_omt{}, t_pavement, f_null, tr_null);
    scratch.with_vehicle_terrain(allowed, [&] {
        auto* const placed = scratch.add_vehicle(bike, anchor, 45_degrees);
        REQUIRE(placed);
        CHECK_FALSE(scratch.add_vehicle(bike, anchor, 45_degrees));
        CHECK(scratch.get_vehicles() == std::vector{placed});
    });
}

// Production road mapgen resolves crossing metadata through two overmaps in the same world.
TEST_CASE(
    "rural road mapgen agrees across overmap boundaries", "[integration][overmap][mapgen][roads]") {
    const auto dim = dimension_id("test_rural_road_seam");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& roads = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {4 * OMAPX - 1, 2 * OMAPY - 1, 1};
    roads.set_pocket_info(pocket);
    const std::array areas{point_abs_om{0, 0}, point_abs_om{1, 0}};
    const std::array sides{tripoint_om_omt{OMAPX - 1, 20, 0}, tripoint_om_omt{0, 20, 0}};
    int branch = -1;
    bool major_branch = false;
    bool far_turn = false;
    SECTION("straight crossing") {}
    SECTION("narrow branch from the west") { branch = 0; }
    SECTION("narrow branch from the east") { branch = 1; }
    SECTION("major branch") {
        branch = 0;
        major_branch = true;
        SECTION("no corner conflict") {}
        SECTION("narrow turn at the far side of the corner") { far_turn = true; }
    }
    for (int i = 0; i < 2; ++i) {
        auto batch = overmap_special_batch(areas[i]);
        roads.create_custom_overmap(areas[i], batch);
        auto& om = roads.get(areas[i]);
        om.ter_set(sides[i], oter_id(i == branch ? "road_new" : "road_ew"));
        om.ter_set(sides[i] + (i == 0 ? tripoint_west : tripoint_east), oter_id("road_ew"));
        const auto north = sides[i] + tripoint_north;
        auto& exits = om.connections_out[overmap_connection_id("local_road")];
        exits.push_back(sides[i]);
        if (far_turn) {
            om.ter_set(north, oter_id(i == 0 ? "road_es" : "road_end_east"));
            exits.push_back(north);
        } else if (i == branch) {
            om.ter_set(north, oter_id("road_end_north"));
        }
        const auto out = sides[i] + (i == 0 ? tripoint_east : tripoint_west);
        const auto [a, b] = road_network::canonical_edge(sides[i], out);
        std::stringstream metadata;
        {
            JsonOut js(metadata);
            js.start_object();
            js.member("road_network");
            js.start_object();
            js.member("version", 1);
            js.member("island_towns", std::vector<point_om_omt>{});
            js.member("edges");
            js.start_array();
            js.start_array();
            js.write(a);
            js.write(b);
            js.write(static_cast<int>(road_network::road_class::arterial));
            js.end_array();
            if (i == branch && major_branch) {
                const auto [from, to] = road_network::canonical_edge(sides[i], north);
                js.start_array();
                js.write(from);
                js.write(to);
                js.write(static_cast<int>(road_network::road_class::arterial));
                js.end_array();
            }
            js.end_array();
            js.end_object();
            js.end_object();
        }
        om.unserialize(metadata, "rural road crossing fixture");
    }
    const auto left = project_combine(areas[0], sides[0]);
    const auto right = project_combine(areas[1], sides[1]);
    REQUIRE(roads.road_class_at(left, right) == road_network::road_class::arterial);
    REQUIRE(roads.road_class_at(right, left) == road_network::road_class::arterial);
    if (far_turn) {
        REQUIRE(roads.road_class_at(left + tripoint_north, right + tripoint_north)
                == road_network::road_class::local);
    }

    mapgen_constructor scratch(MAPBUFFER_REGISTRY.get(dim));
    const auto build = [&](int i) {
        const auto pos = project_combine(areas[i], sides[i]);
        scratch.reset_scratch_omt(pos, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(pos, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
        std::array<ter_id, 24> result{};
        for (int y = 0; y < 24; ++y) { result[y] = scratch.ter(point_omt_ms(i == 0 ? 23 : 0, y)); }
        return result;
    };
    const auto west = build(0);
    const auto east = build(1);
    CHECK(build(1) == east);
    CHECK(build(0) == west);
    const ter_id solid_yellow("t_pavement_y_solid_ew");
    for (const auto& edge : {west, east}) {
        CHECK(edge.front() == t_pavement);
        CHECK(edge.back() == t_pavement);
        for (int y = 1; y < 23; ++y) {
            CAPTURE(y);
            if (y == 11 || y == 12) {
                CHECK(edge[y] == solid_yellow);
            } else {
                CHECK((edge[y] == t_pavement || edge[y] == ter_id("t_pavement_w_ew")));
            }
        }
    }
    CHECK(west[5] == t_pavement);
    CHECK(east[5] == ter_id("t_pavement_w_ew"));

    if (branch >= 0 && !major_branch) {
        const auto pos = project_combine(areas[branch], sides[branch] + tripoint_north);
        scratch.reset_scratch_omt(pos, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(pos, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
        for (int x = 0; x < 24; ++x) {
            CAPTURE(x);
            CHECK((scratch.ter(point_omt_ms{x, 23}) == t_pavement) == (x >= 6 && x < 18));
        }
    }
}

// Production mapgen needs the active world's overmap and its recorded road classifications.
TEST_CASE(
    "rural property gates connect without reshaping the road", "[integration][mapgen][roads]") {
    const auto dim = dimension_id("test_rural_frontage");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& roads = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {2 * OMAPX - 1, 2 * OMAPY - 1, 1};
    roads.set_pocket_info(pocket);
    const auto area = point_abs_om{};
    auto batch = overmap_special_batch(area);
    roads.create_custom_overmap(area, batch);
    auto& om = roads.get(area);
    const tripoint_om_omt street{20, 20, 0};
    const auto property = street + tripoint_north;
    auto scratch = mapgen_constructor(MAPBUFFER_REGISTRY.get(dim));
    const auto build = [&](const char* road, const char* place) {
        om.ter_set(street, oter_id(road));
        om.ter_set(property, oter_id(place));
        const auto p = project_combine(area, street);
        scratch.reset_scratch_omt(p, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(p, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
    };
    const auto at = [&](int x, int y) { return scratch.ter(point_omt_ms(x, y)); };

    SECTION("through road") {
        om.ter_set(street, oter_id("road_ew"));
        om.ter_set(street + tripoint_west, oter_id("road_ew"));
        om.ter_set(street + tripoint_east, oter_id("road_ew"));
        std::istringstream metadata(R"({"road_network":{"version":1,"island_towns":[],
            "edges":[[[19,20,0],[20,20,0],3],[[20,20,0],[21,20,0],3]]}})");
        om.unserialize(metadata, "rural frontage fixture");
        build("road_ew", "field");
        REQUIRE(
            roads.road_class_at(
                project_combine(area, street), project_combine(area, street + tripoint_east))
            == road_network::road_class::arterial);
        std::array<ter_id, 24 * 24> baseline;
        for (int y = 0; y < 24; ++y) {
            for (int x = 0; x < 24; ++x) { baseline[y * 24 + x] = at(x, y); }
        }
        CHECK(at(12, 11).id().str() == "t_pavement_y_solid_ew");
        build("road_new", "test_two_driveways_north");
        for (int y = 0; y < 24; ++y) {
            for (int x = 0; x < 24; ++x) {
                CAPTURE(x, y);
                CHECK(at(x, y) == baseline[y * 24 + x]);
            }
        }
        const auto adjacent = project_combine(area, street + tripoint_east);
        scratch.reset_scratch_omt(adjacent, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(adjacent, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
        CHECK(at(0, 0) == t_pavement);
        CHECK(at(0, 23) == t_pavement);
    }

    SECTION("road end") {
        om.ter_set(street + tripoint_south, oter_id("road_ns"));
        std::istringstream metadata(
            R"({"road_network":{"version":1,"island_towns":[],"edges":[]}})");
        om.unserialize(metadata, "rural frontage fixture");
        build("road_ns", "test_two_driveways_north");
        CHECK(at(2, 0) == t_pavement);
        CHECK(at(21, 0) == t_pavement);
        CHECK(at(12, 0) != t_pavement);
        CHECK(at(12, 12) == t_pavement);
        CHECK(at(2, 12) != t_pavement);
        CHECK(at(21, 12) != t_pavement);
        CHECK(at(6, 23) == t_pavement);
        CHECK(at(5, 23) != t_pavement);
    }
}

TEST_CASE("destination_roads_discover_a_through_route", "[unit][overmap][regional_roads]") {
    const auto towns = std::
        array{regional_roads::settlement{{-24, -7}, 8}, regional_roads::settlement{{23, -7}, 5}};
    const auto settings = regional_roads::settings{world_seed, 8, 3, {16, 16}};
    const auto surface = [](point p) {
        if (p.x != -8) { return regional_roads::ground{0, true}; }
        return p.y == -6 ? regional_roads::ground{9, false} : regional_roads::ground{-1, false};
    };
    const auto index = [&](int width, point origin) {
        const auto bucket_at = [=](point p) {
            const auto cell = [=](int x) { return x / width - (x % width < 0); };
            return point{cell(p.x - origin.x), cell(p.y - origin.y)};
        };
        auto buckets = std::map<point, std::vector<regional_roads::settlement>>();
        for (const auto& town : towns) { buckets[bucket_at(town.position)].push_back(town); }
        return [buckets = std::move(buckets), bucket_at](regional_roads::area bounds) {
            auto result = std::vector<regional_roads::settlement>();
            const auto cells = regional_roads::area{bucket_at(bounds.min), bucket_at(bounds.max)};
            for (const auto& [cell, records] : buckets) {
                if (!cells.contains(cell)) { continue; }
                for (const auto& town : records) {
                    if (bounds.contains(town.position)) { result.push_back(town); }
                }
            }
            return result;
        };
    };
    auto west_first = regional_roads::planner(settings, index(9, {0, 0}), surface);
    auto east_first = regional_roads::planner(settings, index(16, {11, -9}), surface);
    const auto west = regional_roads::area{{-16, -16}, {-1, -1}};
    const auto east = regional_roads::area{{0, -16}, {15, -1}};
    const auto left = west_first.routes_in(west);
    const auto right = east_first.routes_in(east);
    REQUIRE(left.size() == 1);
    REQUIRE(right.size() == 1);
    CHECK(left.front()->first == towns.front().position);
    CHECK(left.front()->last == towns.back().position);
    CHECK(left.front()->path == right.front()->path);
    CHECK(west_first.routes_in(east) == left);
    CHECK(east_first.routes_in(west) == right);
    const auto& path = left.front()->path;
    REQUIRE(std::ranges::find(path, point{-8, -6}) != path.end());
    const auto seam = std::ranges::find_if(path, [](point p) { return p.x == -1; });
    REQUIRE(seam != path.end());
    REQUIRE(seam + 1 != path.end());
    CHECK(*(seam + 1) == *seam + point_east);
}

TEST_CASE(
    "destination_road_fallback_bypasses_an_infeasible_witness", "[unit][overmap][regional_roads]") {
    const auto towns = std::array{
        regional_roads::settlement{{-6, 8}, 8}, regional_roads::settlement{{6, 8}, 3},
        regional_roads::settlement{{18, 8}, 4}};
    auto planner = regional_roads::planner(
        {world_seed, 8, 3, {32, 32}},
        [&](regional_roads::area bounds) {
            auto result = std::vector<regional_roads::settlement>();
            for (const auto& town : towns) {
                if (bounds.contains(town.position)) { result.push_back(town); }
            }
            return result;
        },
        [&](point p) {
            const auto middle = towns[1].position;
            return std::abs(p.x - middle.x) + std::abs(p.y - middle.y) == 1
                     ? regional_roads::ground{-1, false}
                     : regional_roads::ground{0, true};
        },
        [](point) { return regional_roads::ground{0, true}; });
    const auto routes = planner.routes_in({{-20, 0}, {25, 24}});
    REQUIRE(routes.size() == 1);
    CHECK(routes.front()->first == towns.front().position);
    CHECK(routes.front()->last == towns.back().position);
    CHECK_FALSE(routes.front()->shortcut);
}

TEST_CASE(
    "destination_road_shortcut_uses_backbone_travel_length", "[unit][overmap][regional_roads]") {
    const auto towns = std::array{
        regional_roads::settlement{{20, 20}, 8}, regional_roads::settlement{{60, 20}, 3},
        regional_roads::settlement{{40, 49}, 4}};
    bool missing_link = false;
    SECTION("independent corridor") {}
    SECTION("short missing link between existing approaches") { missing_link = true; }
    int furthest_lookup = 0;
    auto planner = regional_roads::planner(
        {world_seed, 8, 3, {4096, 4096}},
        [&](regional_roads::area bounds) {
            furthest_lookup = std::max(furthest_lookup, bounds.max.x);
            auto result = std::vector<regional_roads::settlement>();
            for (const auto& town : towns) {
                if (bounds.contains(town.position)) { result.push_back(town); }
            }
            return result;
        },
        [missing_link](point p) {
            // Both approaches share the stem to the third town.
            // Eight missing steps on the direct route would force a 70-step trip.
            if (missing_link) {
                const bool valid =
                    (p.y == 20 && 20 <= p.x && p.x <= 60)
                    || ((p.x == 36 || p.x == 44) && 20 <= p.y && p.y <= 35)
                    || (p.y == 35 && 36 <= p.x && p.x <= 44)
                    || (p.x == 40 && 35 <= p.y && p.y <= 49);
                return regional_roads::ground{valid ? 0 : -1, valid};
            }
            const bool valid =
                20 <= p.x && p.x <= 60 && 20 <= p.y && p.y <= 49
                && (p.x == 20 || p.x == 60 || p.y == 20 || p.y == 49);
            return regional_roads::ground{valid ? 0 : -1, valid};
        });
    const auto routes = planner.routes_in({{0, 0}, {119, 119}});
    REQUIRE(routes.size() == 3);
    const auto& shortcut = *routes.back();
    CHECK(shortcut.shortcut);
    CHECK(shortcut.first == towns[0].position);
    CHECK(shortcut.last == towns[1].position);
    CHECK(shortcut.path.size() == 41);
    CHECK(furthest_lookup < 4096);
}

TEST_CASE(
    "destination_road_repair_keeps_the_approach_and_detours", "[unit][overmap][regional_roads]") {
    const auto entry = point{1, 2};
    const auto target = point{8, 2};
    const auto protected_site = regional_roads::area{{4, 1}, {6, 3}};
    const auto interior = regional_roads::area{{1, 1}, {9, 4}};
    const auto path = regional_roads::repair_path(
        entry, target, point_east,
        [&](point from, point to, bool turn) {
            return !interior.contains(to) || protected_site.contains(to) || (from == entry && turn)
                     ? -1
                     : 1;
        },
        nullptr);
    REQUIRE(path.size() == 12);
    CHECK(path.front() == entry);
    CHECK(path[1] == entry + point_east);
    CHECK(path.back() == target);
    CHECK(std::ranges::none_of(path, [&](point p) { return protected_site.contains(p); }));
}

TEST_CASE("destination_road_plans_a_shared_corridor", "[unit][overmap][regional_roads]") {
    const auto towns = std::array{
        regional_roads::settlement{{20, 20}, 8}, regional_roads::settlement{{60, 20}, 3},
        regional_roads::settlement{{20, 22}, 4}, regional_roads::settlement{{60, 22}, 4}};
    const auto sites = [&](regional_roads::area bounds) {
        auto result = std::vector<regional_roads::settlement>();
        for (const auto& town : towns) {
            if (bounds.contains(town.position)) { result.push_back(town); }
        }
        return result;
    };
    const auto ground = [](point) { return regional_roads::ground{0, true}; };
    const auto settings = regional_roads::settings{world_seed, 8, 3, {256, 256}};
    auto north_first = regional_roads::planner(settings, sites, ground);
    auto south_first = regional_roads::planner(settings, sites, ground);
    const auto north = regional_roads::area{{18, 16}, {62, 20}};
    const auto south = regional_roads::area{{18, 21}, {62, 24}};
    const auto north_routes = north_first.routes_in(north);
    const auto south_routes = south_first.routes_in(south);
    const auto between = [&](const auto& routes, std::size_t a, std::size_t b) {
        return std::ranges::find_if(routes, [&](const auto* line) {
            return line->first == towns[a].position && line->last == towns[b].position;
        });
    };
    const auto arterial = between(north_routes, 0, 1);
    const auto collector = between(south_routes, 2, 3);
    REQUIRE(arterial != north_routes.end());
    REQUIRE(collector != south_routes.end());
    CHECK((*arterial)->kind == road_network::road_class::arterial);
    CHECK((*collector)->kind == road_network::road_class::collector);
    CHECK(std::ranges::search((*collector)->path, (*arterial)->path).size()
          == (*arterial)->path.size());
    const auto south_later = north_first.routes_in(south);
    const auto later = between(south_later, 2, 3);
    REQUIRE(later != south_later.end());
    CHECK((*later)->path == (*collector)->path);
}

TEST_CASE("destination_road_shares_an_adjacent_run", "[unit][overmap][regional_roads]") {
    auto planned = std::vector<point>();
    for (int y = 1; y <= 9; ++y) { planned.emplace_back(2, y); }
    const auto existing_road = regional_roads::area{{1, 2}, {1, 8}};
    const auto linked = [&](point a, point b) {
        return existing_road.contains(a) && existing_road.contains(b);
    };
    const auto interior = regional_roads::area{{1, 1}, {2, 9}};
    const auto cost = [&](point from, point to, bool turn) {
        return !interior.contains(to) || (from == planned.front() && turn) ? -1 : 1;
    };

    SECTION("One shared road preserves the endpoints and incoming approach") {
        const auto path =
            regional_roads::share_parallel_path(planned, point_south, linked, cost, nullptr);
        REQUIRE(path.size() >= 2);
        CHECK(path.front() == planned.front());
        CHECK(path[1] == planned[1]);
        CHECK(path.back() == planned.back());
        for (int y = 3; y <= 7; ++y) {
            CHECK(std::ranges::contains(path, point{1, y}));
            CHECK_FALSE(std::ranges::contains(path, point{2, y}));
        }
    }

    SECTION("The original route remains available when the shared road cannot be reached") {
        const auto blocked_cost = [&](point from, point to, bool turn) {
            return existing_road.contains(to) ? -1 : cost(from, to, turn);
        };
        CHECK(
            regional_roads::share_parallel_path(planned, point_south, linked, blocked_cost, nullptr)
                .empty());
    }
}

TEST_CASE("parallel_roads_keep_explicit_junctions", "[data][overmap][regional_roads]") {
    using om_direction::type;
    auto terrain = overmap(point_abs_om{});
    const auto& road = *overmap_connection_id("local_road");
    const auto cache = overmap_connection::scoped_subtype_cache();
    const auto seeded_rng = scoped_rng(world_seed);
    auto new_road = pf::directed_path<point_om_omt>();
    const auto field = oter_id("field");
    const auto existing_road = oter_id("road_ns");
    for (int y = 2; y <= 8; ++y) {
        terrain.ter_set({2, y, 0}, field);
        terrain.ter_set({3, y, 0}, existing_road);
        new_road.nodes.emplace_back(point_om_omt{2, y}, y < 8 ? type::south : type::invalid);
    }
    REQUIRE(terrain.build_connection(road, new_road, 0));
    CHECK(road_network::linked(terrain, {2, 4, 0}, {2, 5, 0}));
    CHECK_FALSE(road_network::linked(terrain, {2, 4, 0}, {3, 4, 0}));
    CHECK_FALSE(road_network::linked(terrain, {2, 5, 0}, {3, 5, 0}));

    auto junction = pf::directed_path<point_om_omt>();
    junction.nodes.emplace_back(point_om_omt{2, 4}, type::east);
    junction.nodes.emplace_back(point_om_omt{3, 4});
    REQUIRE(terrain.build_connection(road, junction, 0));
    CHECK(road_network::linked(terrain, {2, 4, 0}, {3, 4, 0}));
    CHECK_FALSE(road_network::linked(terrain, {2, 5, 0}, {3, 5, 0}));
}

using terrain_row = std::vector<int>;
using terrain_grid = std::vector<terrain_row>;

auto generate_overmap_fixture(std::array<int, 2> order, bool reload) -> terrain_grid {
    constexpr auto width = 8;
    const auto required_fallback = position{0, 5};
    const auto required = overmap_generation::choose_site<
        position>({}, std::span{&required_fallback, 1}, [](position) { return true; });
    REQUIRE(required == required_fallback);

    terrain_grid terrain(2);
    for (const auto x : order) {
        const auto current = position{x, 0};
        const auto neighbor = position{1 - x, 0};
        const auto river = static_cast<int>(
            overmap_generation::
                border_sample(overmap_generation::mix(world_seed, 1), current, neighbor)
            % width);
        const auto road = static_cast<int>(
            overmap_generation::
                border_sample(overmap_generation::mix(world_seed, 2), current, neighbor)
            % width);
        // The required reservation is already available to road routing. A crossing at its
        // row can route around the reserved interior site without moving the border crossing.
        const auto road_interior =
            current.x == required->x && road == required->y ? (road + 1) % width : road;
        const auto optional_candidates = std::array{*required, position{x, road_interior}};
        const auto optional = overmap_generation::choose_site<
            position>(optional_candidates, {}, [&](position site) {
            return site != required && site.x == x && site.y == road_interior && x == 1;
        });

        // Record the border terrain, interior road, and reservation coordinates together.
        auto& row = terrain[x];
        row.resize(width);
        row[river] |= 1;
        row[road] |= 2;
        row.push_back(road_interior);
        row.push_back(x == required->x ? required->y : -1);
        row.push_back(optional ? optional->y : -1);

        if (reload && x == order.front()) {
            std::stringstream save;
            JsonOut(save).write(terrain);
            terrain.clear();
            REQUIRE(JsonIn(save).read(terrain, true));
        }
    }
    return terrain;
}

auto check_overmap_fixture() -> void {
    const auto forward = generate_overmap_fixture({0, 1}, false);
    CHECK(generate_overmap_fixture({1, 0}, false) == forward);
    CHECK(generate_overmap_fixture({0, 1}, true) == forward);
    CHECK(generate_overmap_fixture({1, 0}, true) == forward);
    const auto expected = terrain_grid{
        {1, 0, 0, 0, 0, 2, 0, 0, 6, 5, -1},
        {1, 0, 0, 0, 0, 2, 0, 0, 5, -1, 5},
    };
    CHECK(forward == expected);
}

} // namespace

/// Verify shared crossings, reservation priority, and a JSON round trip in both generation orders.
TEST_CASE("overmap_generation_plan_prototype", "[unit]") { check_overmap_fixture(); }

/// Run the identical fixture through the browser test executable.
TEST_CASE("overmap_generation_plan_prototype_browser", "[wasm]") { check_overmap_fixture(); }

/// Pin seeded crossings in either neighbor order with dry, partially flooded, and flooded edges.
TEST_CASE("seeded_overmap_crossing_offsets", "[unit]") {
    const auto check =
        [](std::uint32_t seed, position first, position second, std::optional<int> river,
           std::optional<int> road, double river_scale, auto is_flooded) {
            CAPTURE(seed, first.x, first.y, second.x, second.y, river_scale);
            for (const auto reversed : {false, true}) {
                CAPTURE(reversed);
                const auto plan = overmap_generation::
                    plan_border(seed, reversed ? second : first, reversed ? first : second, OMAPX);
                CHECK(plan.river_offset == river);
                CHECK(overmap_generation::road_exit_offset(plan, OMAPX, river_scale, is_flooded)
                      == road);
            }
        };
    const auto dry = [](int) { return false; };
    const auto flooded_until_river = [](int offset) { return offset < 95; };
    check(world_seed, {-1, 0}, {0, 0}, 97, 45, 2.0, dry);
    check(world_seed, {-1, 0}, {0, 0}, 97, 101, 2.0, flooded_until_river);
    check(world_seed, {-1, 0}, {0, 0}, 97, 95, 0.0, flooded_until_river);
    check(world_seed, {0, -1}, {0, 0}, std::nullopt, 55, 2.0, dry);
    check(0, {-4, -4}, {-4, -3}, 41, 20, 2.0, [](int offset) { return offset >= 134; });
    check(1, {5, -7}, {6, -7}, 122, std::nullopt, 2.0, [](int) { return true; });
}

TEST_CASE("shared_road_crossings_use_developable_land_on_both_sides", "[unit]") {
    using overmap_generation::road_approach;
    std::array<road_approach, OMAPX> open;
    open.fill({true, true, 1.0});
    auto forested = open;
    forested.fill({true, true, 0.0});
    const auto plan = overmap_generation::plan_border(world_seed, {-1, 0}, {0, 0}, OMAPX);
    const auto reversed = overmap_generation::plan_border(world_seed, {0, 0}, {-1, 0}, OMAPX);
    const auto primary = overmap_generation::road_exit_offset(plan, OMAPX, 2.0, [](int) {
        return false;
    });
    REQUIRE(primary);
    const auto developed = overmap_generation::road_exit_offsets(plan, 2.0, open, open);
    REQUIRE(developed.size() > 1);
    CHECK(developed.front() == *primary);
    CHECK(developed == overmap_generation::road_exit_offsets(reversed, 2.0, open, open));
    for (std::size_t i = 0; i < developed.size(); ++i) {
        for (std::size_t j = i + 1; j < developed.size(); ++j) {
            CHECK(std::abs(developed[i] - developed[j]) >= 25);
        }
    }
    CHECK(overmap_generation::road_exit_offsets(plan, 2.0, open, forested)
          == std::vector<int>{*primary});
    CHECK(overmap_generation::road_exit_offsets(reversed, 2.0, forested, open)
          == std::vector<int>{*primary});
    std::array<road_approach, OMAPX> shore{};
    CHECK(overmap_generation::road_exit_offsets(plan, 2.0, open, shore).empty());
    shore[*primary] = {false, true, 0.5};
    CHECK(overmap_generation::road_exit_offsets(plan, 2.0, open, shore)
          == std::vector<int>{*primary});
}

namespace {

struct overmap_snapshot {
    std::vector<oter_id> terrain;
    std::string neighborhoods;
    std::vector<std::pair<road_network::edge, road_network::road_class>> primary_roads;
    std::vector<tripoint_om_omt> special_tiles;
    std::vector<tripoint_om_omt> nonfixed_tiles;
    bool found_conflict = false;
    std::vector<tripoint_om_omt> spanning_tiles;
    std::vector<tripoint_om_omt> script_only_tiles;
};

auto snapshot(const overmap& om, const overmap_special_id& special) -> overmap_snapshot {
    const auto nonfixed = overmap_special_id("test_seeded_nonfixed_site");
    const auto conflicting = overmap_special_id("test_seeded_conflicting_site");
    const auto spanning = overmap_special_id("test_seeded_spanning_site");
    const auto script_only = overmap_special_id("test_seeded_script_only");
    auto result = overmap_snapshot{};
    std::ostringstream assignments;
    JsonOut(assignments).write(om.neighborhoods());
    result.neighborhoods = std::move(assignments).str();
    result.terrain.reserve(OMAPX * OMAPY * OVERMAP_LAYERS);
    for (auto z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z) {
        for (auto y = 0; y < OMAPY; ++y) {
            for (auto x = 0; x < OMAPX; ++x) {
                const auto tile = tripoint_om_omt{x, y, z};
                result.terrain.push_back(om.ter(tile));
                if ((z == 0 || z == 1) && road_network::is_road(om, tile)) {
                    for (const auto& next :
                         {tile + tripoint_east, tile + tripoint_south, tile + tripoint_above}) {
                        const auto kind = om.road_class_at(tile, next);
                        if (kind && *kind >= road_network::road_class::collector) {
                            result.primary_roads
                                .emplace_back(road_network::edge{tile, next}, *kind);
                        }
                    }
                }
                const auto placement = om.overmap_special_at(tile);
                if (placement == special) { result.special_tiles.push_back(tile); }
                if (placement == nonfixed) { result.nonfixed_tiles.push_back(tile); }
                if (placement == conflicting) { result.found_conflict = true; }
                if (placement == spanning) { result.spanning_tiles.push_back(tile); }
                if (placement == script_only) { result.script_only_tiles.push_back(tile); }
            }
        }
    }
    return result;
}

auto generate_live_overmaps(std::array<int, 2> order, bool reload, bool share_unique_sites)
    -> std::array<overmap_snapshot, 2> {
    const auto dim = dimension_id("test_seeded_overmap");
    auto seed = 0U;
    for (const auto byte : dim.str()) {
        seed = overmap_generation::mix(seed, static_cast<unsigned char>(byte));
    }
    const auto west = overmap_generation::plan_border(seed, {-1, 0}, {0, 0}, OMAPX);
    const auto upstream = west.river_offset ? point_abs_om{-1, 0} : point_abs_om{0, -1};
    const auto positions = std::array{point_abs_om{0, 0}, upstream};
    auto* const original_world = get_active_world()->info;
    auto& gameplay_rng = rng_get_engine();
    const auto restore_rng = restore_on_out_of_scope(gameplay_rng);
    auto info = WORLDINFO();
    info.world_name = "test_seeded_overmap_" + get_pid_string();
    info.active_mod_order = original_world->active_mod_order;
    info.initialize_seed("0");
    REQUIRE_FALSE(dir_exist(info.folder_path()));
    const auto cleanup = on_out_of_scope([&] {
        unload_overmapbuffer_dimension(dim);
        world_generator->set_active_world(original_world);
        CHECK(remove_tree(info.folder_path()));
    });
    REQUIRE(info.save());
    world_generator->set_active_world(&info);

    const auto reload_buffer = [&] {
        // The game saves the unique ledger in the master file, not each overmap file.
        std::ostringstream saved;
        JsonOut writer(saved);
        get_overmapbuffer(dim).serialize_placed_unique_specials(writer);
        unload_overmapbuffer_dimension(dim);
        world_generator->set_active_world(&info);
        std::istringstream input(saved.str());
        JsonIn reader(input);
        get_overmapbuffer(dim).deserialize_placed_unique_specials(reader);
    };

    const auto special = overmap_special_id("test_seeded_overmap_site");
    REQUIRE(special.is_valid());
    const auto nonfixed = overmap_special_id("test_seeded_nonfixed_site");
    REQUIRE(nonfixed.is_valid());
    const auto conflicting = overmap_special_id("test_seeded_conflicting_site");
    REQUIRE(conflicting.is_valid());
    const auto spanning = overmap_special_id("test_seeded_spanning_site");
    REQUIRE(spanning.is_valid());
    const auto script_only = overmap_special_id("test_seeded_script_only");
    REQUIRE(script_only.is_valid());
    REQUIRE(west.river_offset);
    const auto restore_observer = restore_on_out_of_scope(citygen::observe_layout);
    std::map<point_abs_om, std::vector<citygen::layout_stage>> observed;
    if (reload) {
        citygen::observe_layout =
            [&](const overmap& om, citygen::layout_stage stage, const auto&, const auto&) {
                observed[om.pos()].push_back(stage);
            };
    }
    const auto unique_sites = share_unique_sites ? overmap_unique_sites::make_batch() : nullptr;
    const auto use_unique_sites = overmap_unique_sites::scoped_batch(unique_sites.get());
    auto results = std::array<overmap_snapshot, 2>();
    for (const auto index : order) {
        const auto pos = positions[index];
        auto batch = overmap_special_batch(
            pos,
            {&nonfixed.obj(), &conflicting.obj(), &special.obj(), &spanning.obj(),
             &script_only.obj()});
        const auto before = gameplay_rng;
        auto& buffer = get_overmapbuffer(dim);
        buffer.create_custom_overmap(pos, batch);
        auto* const om = buffer.get_existing(pos);
        REQUIRE(om != nullptr);
        if (reload) {
            const auto stages = std::vector{
                citygen::layout_stage::districts, citygen::layout_stage::streets,
                citygen::layout_stage::complete};
            CHECK(observed[pos] == stages);
            CHECK(observed.size() == (pos == positions[order.front()] ? 1 : 2));
        }
        CHECK(gameplay_rng == before);
        results[index] = snapshot(*om, special);
        CHECK_FALSE(results[index].found_conflict);
        CHECK(results[index].script_only_tiles.empty());
        REQUIRE(results[index].spanning_tiles.size() == 1);
        const auto fragment = project_combine(pos, results[index].spanning_tiles.front());
        CHECK(buffer.place_special(spanning, fragment, 0, 1));

        if (reload && index == order.front()) {
            om->save(dim);
            REQUIRE(get_active_world()->overmap_exists(dim.str(), pos));
            reload_buffer();
            const auto& reloaded = get_overmapbuffer(dim).get(pos);
            const auto loaded = snapshot(reloaded, special);
            CHECK(loaded.special_tiles == results[index].special_tiles);
            CHECK(loaded.nonfixed_tiles == results[index].nonfixed_tiles);
            CHECK(loaded.neighborhoods == results[index].neighborhoods);
            CHECK(loaded.primary_roads == results[index].primary_roads);
            CHECK_FALSE(loaded.found_conflict);
            CHECK(loaded.spanning_tiles == results[index].spanning_tiles);
            const auto terrain_matches = loaded.terrain == results[index].terrain;
            CHECK(terrain_matches);
        }

        // Simulate unrelated draws between requests for new terrain.
        rng_bits();
    }
    const auto planned =
        west.river_offset ? west : overmap_generation::plan_border(seed, {0, -1}, {0, 0}, OMAPX);
    REQUIRE(planned.river_offset);
    const auto& downstream = get_overmapbuffer(dim).get(positions[0]);
    const auto& upstream_om = get_overmapbuffer(dim).get(positions[1]);
    const auto edge_pair = [&](int offset) {
        return west.river_offset
                 ? std::array{tripoint_om_omt{0, offset, 0}, tripoint_om_omt{OMAPX - 1, offset, 0}}
                 : std::array{tripoint_om_omt{offset, 0, 0}, tripoint_om_omt{offset, OMAPY - 1, 0}};
    };
    const auto water = edge_pair(*planned.river_offset);
    const auto local_road = overmap_connection_id("local_road");
    const auto check_crossing = [&](const overmap& om, std::size_t side) {
        const auto& water_tile = om.ter(water[side]);
        CAPTURE(side, water_tile.id().str());
        CHECK((water_tile->is_river() || water_tile->is_lake() || water_tile->is_lake_shore()));
        auto exits = std::vector<int>();
        const auto found = om.connections_out.find(local_road);
        if (found == om.connections_out.end()) { return exits; }
        for (const auto& tile : found->second) {
            const auto offset = west.river_offset ? tile.y() : tile.x();
            if (tile != edge_pair(offset)[side]) { continue; }
            CAPTURE(tile, om.ter(tile).id().str());
            const auto inward =
                west.river_offset
                    ? (side == 0 ? tripoint_east : tripoint_west)
                    : (side == 0 ? tripoint_south : tripoint_north);
            std::vector<std::string> approach;
            for (int step = 1; step <= 6; ++step) {
                approach.push_back(om.ter(tile + inward * step).id().str());
            }
            CAPTURE(approach);
            CHECK(local_road->has(om.ter(tile)));
            CHECK(road_network::exits_at(om, tile));
            exits.push_back(offset);
        }
        return exits;
    };
    const auto downstream_exits = check_crossing(downstream, 0);
    const auto upstream_exits = check_crossing(upstream_om, 1);
    CHECK(downstream_exits == upstream_exits);
    auto& buffer = get_overmapbuffer(dim);
    for (std::size_t i = 0; i < downstream_exits.size(); ++i) {
        const auto offset = downstream_exits[i];
        const auto tiles = edge_pair(offset);
        const auto kind = buffer.road_class_at(
            project_combine(positions[0], tiles[0]), project_combine(positions[1], tiles[1]));
        REQUIRE(kind);
        CHECK(*kind >= road_network::road_class::collector);
        CHECK(road_network::reachable(downstream, tiles[0]).size() > 2);
        CHECK(road_network::reachable(upstream_om, tiles[1]).size() > 2);
    }
    const auto missing = point_abs_om{10, 10};
    const auto unknown = project_combine(missing, tripoint_om_omt{25, 25, 0});
    REQUIRE_FALSE(buffer.has(missing));
    CHECK_FALSE(buffer.road_class_at(unknown, unknown + tripoint_east));
    CHECK_FALSE(buffer.has(missing));
    REQUIRE(results[0].special_tiles.size() == 1);
    CHECK(downstream.ter(results[0].special_tiles.front()).id()
          == oter_str_id("test_seeded_reservation_marker"));
    CHECK(results[1].special_tiles.empty());
    REQUIRE(results[0].nonfixed_tiles.size() == 2);
    CHECK(results[1].nonfixed_tiles.empty());
    const auto root = results[0].nonfixed_tiles.front();
    const auto nested = root + tripoint_below;
    CHECK(downstream.overmap_special_at(nested) == overmap_special_id("test_seeded_nested_site"));
    const auto& basement = downstream.ter(nested).id();
    CHECK((basement == oter_str_id("test_seeded_reservation_marker")
           || basement == oter_str_id("test_seeded_fallback_ground")));
    const auto components = road_network::label_components(downstream);
    const auto entrance = root + tripoint_north;
    REQUIRE(components.contains(entrance));
    CHECK(std::ranges::any_of(downstream.connections_out.at(local_road), [&](auto exit) {
        return components.contains(exit) && components.at(entrance) == components.at(exit);
    }));
    const auto sewer = overmap_connection_id("sewer_tunnel");
    const auto sewer_access = entrance + tripoint_below;
    REQUIRE(sewer->has(downstream.ter(sewer_access)));
    CHECK(std::ranges::any_of(om_direction::all, [&](auto direction) {
        return sewer->has(downstream.ter(sewer_access + om_direction::displace(direction)));
    }));
    REQUIRE(results[0].spanning_tiles.size() == 1);
    CHECK(results[1].spanning_tiles == results[0].spanning_tiles);
    CHECK_FALSE(std::ranges::contains(results[0].nonfixed_tiles, results[0].special_tiles.front()));
    const auto site = project_combine(positions[0], results[0].nonfixed_tiles.front());
    CHECK(buffer.place_special(nonfixed, site, 0, 1));
    const auto after_script = snapshot(buffer.get(positions[0]), special);
    CHECK(after_script.nonfixed_tiles == results[0].nonfixed_tiles);
    const auto terrain_matches = after_script.terrain == results[0].terrain;
    CHECK(terrain_matches);
    constexpr auto script_radius = 20;
    const auto rng_before_request = gameplay_rng;
    REQUIRE(buffer.place_special(script_only, site, 0, script_radius));
    CHECK(gameplay_rng == rng_before_request);
    for (auto index = 0; index < 2; ++index) {
        const auto& om = buffer.get(positions[index]);
        results[index] = snapshot(om, special);
        if (reload && !results[index].script_only_tiles.empty()) { om.save(dim); }
    }
    REQUIRE(results[0].script_only_tiles.size() + results[1].script_only_tiles.size() == 2);
    if (reload) { reload_buffer(); }
    auto& reopened = get_overmapbuffer(dim);
    CHECK(reopened.place_special(script_only, site, 0, script_radius));
    for (auto index = 0; index < 2; ++index) {
        if (results[index].script_only_tiles.empty()) { continue; }
        const auto repeated = snapshot(reopened.get(positions[index]), special);
        CHECK(repeated.script_only_tiles == results[index].script_only_tiles);
        const auto repeated_terrain_matches = repeated.terrain == results[index].terrain;
        CHECK(repeated_terrain_matches);
    }

    // Keep the saved terrain but simulate a neighbor written before road classifications existed.
    auto& legacy = reopened.get(positions[1]);
    std::istringstream legacy_metadata("{}");
    legacy.unserialize(legacy_metadata, "legacy neighbor without road metadata");
    for (const auto offset : downstream_exits) {
        const auto tiles = edge_pair(offset);
        const auto from = project_combine(positions[0], tiles[0]);
        const auto to = project_combine(positions[1], tiles[1]);
        CHECK(reopened.road_class_at(from, to) == road_network::road_class::unclassified);
        CHECK(reopened.road_class_at(to, from) == road_network::road_class::unclassified);
        legacy.ter_set(tiles[1], oter_id("field"));
        CHECK_FALSE(reopened.road_class_at(from, to));
        CHECK_FALSE(reopened.road_class_at(to, from));
    }
    return results;
}

auto check_live_overmap_fixture() -> void {
    const auto forward = generate_live_overmaps({0, 1}, false, false);
    const auto reverse = generate_live_overmaps({1, 0}, true, true);
    for (auto index = 0; index < 2; ++index) {
        CAPTURE(index);
        CHECK(reverse[index].special_tiles == forward[index].special_tiles);
        CHECK(reverse[index].nonfixed_tiles == forward[index].nonfixed_tiles);
        CHECK(reverse[index].spanning_tiles == forward[index].spanning_tiles);
        CHECK(reverse[index].script_only_tiles == forward[index].script_only_tiles);
        CHECK(reverse[index].neighborhoods == forward[index].neighborhoods);
        CHECK(reverse[index].primary_roads == forward[index].primary_roads);
        const auto terrain_matches = reverse[index].terrain == forward[index].terrain;
        CHECK(terrain_matches);
    }
    auto digest = std::uint64_t{14695981039346656037ULL};
    const auto append = [&](std::uint32_t value) { digest = (digest ^ value) * 1099511628211ULL; };
    for (const auto& om : forward) {
        for (const auto& tile : om.terrain) {
            for (const auto ch : tile.id().str()) { append(static_cast<unsigned char>(ch)); }
            append(0);
        }
        for (const auto* tiles :
             {&om.special_tiles, &om.nonfixed_tiles, &om.spanning_tiles, &om.script_only_tiles}) {
            append(static_cast<std::uint32_t>(tiles->size()));
            for (const auto& site : *tiles) {
                append(site.x());
                append(site.y());
                append(site.z());
            }
        }
    }
    std::cout << "Live overmap terrain and placement digest: " << digest << '\n';
}

auto check_world_seed_character_reload() -> void {
    const auto start = project_to<coords::omt>(get_avatar().abs_pos());
    auto* const original_world = get_active_world()->info;
    REQUIRE(original_world->world_seed.has_value());
    const auto last_world_name = world_generator->last_world_name;
    const auto last_character_name = world_generator->last_character_name;
    const auto restore_world = on_out_of_scope([&] {
        world_generator->set_active_world(original_world);
        g->setup(false);
        g->place_player_overmap(start);
        clear_all_state();
        world_generator->last_world_name = last_world_name;
        world_generator->last_character_name = last_character_name;
        world_generator->save_last_world_info();
    });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();

    const auto first = point_abs_om{8, 8};
    const auto next = first + point_east;
    const auto script_only = overmap_special_id("test_seeded_script_only");
    REQUIRE(script_only.is_valid());

    const auto run = [&](bool reload) {
        // World setup clears the mission registry. Start with an avatar that has no
        // references to missions from the previous world.
        auto& player = get_avatar();
        player = avatar();
        player.name = "Seed test avatar";
        player.set_body();

        auto created = WORLDINFO();
        created.world_name = "test_seed_lifecycle_" + get_pid_string();
        REQUIRE_FALSE(dir_exist(created.folder_path()));
        const auto clean_folder = on_out_of_scope([&] {
            world_generator->set_active_world(original_world);
            CHECK(remove_tree(created.folder_path()));
        });
        created.active_mod_order = original_world->active_mod_order;
        created.initialize_seed("fault-lines-seed");
        created.reset_advanced_settings();
        created.cycle_difficulty(1);
        created.cycle_difficulty(1);
        const auto expected = created.world_seed;
        REQUIRE(expected.has_value());
        REQUIRE(created.save());

        auto stored = WORLDINFO();
        stored.world_name = created.world_name;
        stored.active_mod_order = created.active_mod_order;
        REQUIRE(stored.load_options());
        CHECK(stored.world_seed == expected);
        CHECK(stored.seed_label() == "fault-lines-seed");
        CHECK(stored.difficulty_id() == "extinction");
        world_generator->set_active_world(&stored);
        g->setup(false);
        CHECK(g->get_seed() == *expected);

        auto& omb = get_primary_overmapbuffer();
        auto batch = overmap_special_batch(first, {});
        omb.create_custom_overmap(first, batch);
        const auto& initial = omb.get(first);
        const auto center = tripoint_om_omt{OMAPX / 2, OMAPY / 2, 0};
        const auto player_site = project_combine(first, center);
        g->place_player_overmap(player_site);

        const auto candidates = closest_points_first(center, 0, 40);
        const auto land = std::ranges::find_if(candidates, [&](const auto& tile) {
            return initial.ter(tile).id() == oter_str_id("field");
        });
        REQUIRE(land != candidates.end());
        const auto request = project_combine(first, *land);
        constexpr int search_radius = 22;
        REQUIRE(omb.place_special(script_only, request, 0, search_radius));
        const auto before_reload = snapshot(initial, script_only);
        REQUIRE(before_reload.script_only_tiles.size() == 2);
        CHECK_FALSE(omb.has(next));

        if (reload) {
            const auto character = save_t::from_save_id(get_avatar().get_save_id());
            REQUIRE(g->save(false));
            REQUIRE(stored.save_exists(character));

            auto reopened = WORLDINFO();
            reopened.world_name = created.world_name;
            reopened.active_mod_order = created.active_mod_order;
            REQUIRE(reopened.load_options());
            world_generator->set_active_world(&reopened);
            g->setup(false);
            REQUIRE(g->load(character));
            CHECK(g->get_seed() == *expected);
            CHECK(get_option<int>("MONSTER_RESILIENCE") == 150);
            auto& loaded = get_primary_overmapbuffer();
            CHECK(loaded.contains_unique_special(script_only));
            REQUIRE(loaded.place_special(script_only, request, 0, search_radius));
            const auto after_reload = snapshot(loaded.get(first), script_only);
            CHECK(after_reload.script_only_tiles == before_reload.script_only_tiles);
            const auto same_terrain = after_reload.terrain == before_reload.terrain;
            CHECK(same_terrain);
            CHECK_FALSE(loaded.has(next));

            world_generator->set_active_world(&stored);
        }

        // A draw from gameplay RNG before requesting the new overmap must leave it unchanged.
        rng_bits();
        auto adjacent = overmap_special_batch(next, {});
        auto& loaded = get_primary_overmapbuffer();
        loaded.create_custom_overmap(next, adjacent);
        return snapshot(loaded.get(next), script_only).terrain;
    };

    const auto uninterrupted = run(false);
    const auto after_reload = run(true);
    const auto same_terrain = after_reload == uninterrupted;
    CHECK(same_terrain);
    auto digest = std::uint64_t{14695981039346656037ULL};
    for (const auto& tile : after_reload) {
        for (const auto byte : tile.id().str()) {
            digest = (digest ^ static_cast<unsigned char>(byte)) * 1099511628211ULL;
        }
        digest *= 1099511628211ULL;
    }
    std::cout << "World seed character reload terrain digest: " << digest << '\n';
}

} // namespace

/// Generate live terrain and a fixed unique, then reload from the world map database.
TEST_CASE("live_overmap_seed_stream_and_storage", "[integration][overmap]") {
    check_live_overmap_fixture();
}

/// Full generation and unique-placement previews use the supplied inputs even if world settings
/// differ.
TEST_CASE("overmap_generation_uses_explicit_world_inputs", "[integration][overmap]") {
    auto* const original_world = get_active_world()->info;
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    const auto dim = dimension_id("test_seeded_overmap");
    auto info = WORLDINFO();
    info.world_name = "test_explicit_overmap_inputs_" + get_pid_string();
    info.active_mod_order = original_world->active_mod_order;
    REQUIRE_FALSE(dir_exist(info.folder_path()));
    const auto cleanup = on_out_of_scope([&] {
        unload_overmapbuffer_dimension(dim);
        world_generator->set_active_world(original_world);
        CHECK(remove_tree(info.folder_path()));
    });
    REQUIRE(info.save());
    world_generator->set_active_world(&info);

    const auto required = overmap_special_id("test_seeded_overmap_site");
    const auto nonfixed = overmap_special_id("test_seeded_nonfixed_site");
    REQUIRE(required.is_valid());
    REQUIRE(nonfixed.is_valid());
    const auto pos = point_abs_om{0, 0};
    const auto inputs = overmap_generation::inputs{0, 4, 2};
    const auto cache = overmap_unique_sites::make_batch();
    const auto generate_at =
        [&](overmap_generation::inputs requested, const dimension_id& dimension,
            point_abs_om location, overmap_unique_sites::batch* plans) {
            const auto use_cache = overmap_unique_sites::scoped_batch(plans);
            auto om = std::make_unique<overmap>(location, dimension);
            auto batch = overmap_special_batch(location, {&required.obj(), &nonfixed.obj()});
            om->populate(dimension, requested, batch);
            return om;
        };
    const auto generate =
        [&](overmap_generation::inputs requested, unsigned int seed, int city_size,
            int city_spacing) {
            unload_overmapbuffer_dimension(dim);
            info.world_seed = seed;
            info.WORLD_OPTIONS.at("CITY_SIZE").setValue(city_size);
            info.WORLD_OPTIONS.at("CITY_SPACING").setValue(city_spacing);
            return generate_at(requested, dim, pos, cache.get());
        };
    const auto baseline = [&] {
        const auto restore_observer = restore_on_out_of_scope(road_network::observe_regional_roads);
        std::vector<point_abs_om> backbone_passes;
        road_network::observe_regional_roads =
            [&](const overmap& om, std::string_view stage, auto) {
                if (stage == "destination_construction") { backbone_passes.push_back(om.pos()); }
            };
        const auto area =
            generate(inputs, inputs.world_seed, inputs.city_size, inputs.city_spacing);
        REQUIRE_FALSE(area->cities.empty());
        for (const auto& town : area->cities) {
            const auto under = area->ter({town.pos, 0});
            CAPTURE(town.pos);
            const bool flooded = under->is_river() || under->is_lake() || under->is_lake_shore();
            CHECK_FALSE(flooded);
        }
        auto result = snapshot(*area, required);
        CHECK(backbone_passes == std::vector{pos});
        return result;
    }();
    const auto actual = snapshot(*generate(inputs, 71432, 12, 5), required);
    unload_overmapbuffer_dimension(dim);
    const auto detached_origin = generate_at(inputs, dim, pos, nullptr);
    const auto uncached = snapshot(*detached_origin, required);
    CHECK(overmap_unique_sites::plan_count(cache.get()) == 1);
    REQUIRE_FALSE(baseline.special_tiles.empty());
    REQUIRE_FALSE(baseline.nonfixed_tiles.empty());
    CHECK(actual.special_tiles == baseline.special_tiles);
    CHECK(actual.nonfixed_tiles == baseline.nonfixed_tiles);
    const auto terrain_matches = actual.terrain == baseline.terrain;
    CHECK(terrain_matches);
    const auto uncached_matches = uncached.terrain == baseline.terrain;
    CHECK(uncached_matches);

    const auto no_towns = generate({inputs.world_seed, 0, inputs.city_spacing}, 71432, 12, 5);
    CHECK(overmap_unique_sites::plan_count(cache.get()) == 2);
    CHECK(no_towns->cities.empty());
    CHECK(no_towns->neighborhoods().empty());
    const auto& exits = no_towns->connections_out.at(overmap_connection_id("local_road"));
    REQUIRE(exits.size() >= 2);
    REQUIRE(road_network::exits_at(*no_towns, exits.back()));
    CHECK(std::ranges::
              count_if(exits, [&](auto exit) { return road_network::exits_at(*no_towns, exit); })
          >= 2);
    const auto reachable = road_network::reachable(*no_towns, exits.back());
    for (const auto& exit : exits) {
        CAPTURE(exit);
        if (!road_network::exits_at(*no_towns, exit)) {
            // Even allowing travel across rivers and protected sites, lake pockets cannot join.
            std::set<tripoint_om_omt> visited{exit};
            std::vector<tripoint_om_omt> flood{exit};
            for (std::size_t i = 0; i < flood.size(); ++i) {
                for (auto direction : om_direction::all) {
                    auto next = flood[i] + om_direction::displace(direction);
                    if (overmap::inbounds(next, 1) && !no_towns->ter(next)->is_lake()
                        && visited.insert(next).second) {
                        flood.push_back(next);
                    }
                }
            }
            CAPTURE(flood.size());
            CHECK_FALSE(std::ranges::any_of(flood, [&](auto tile) {
                return reachable.contains(tile);
            }));
            continue;
        }
        CHECK(reachable.contains(exit));
    }

    const auto neighbor = point_abs_om{-1, 0};
    const auto detached_neighbor = generate_at(inputs, dim, neighbor, nullptr);
    for (const auto& town : detached_origin->cities) {
        if (detached_origin->is_island_town(town.pos)) { continue; }
        const auto footprint = citygen::development_footprint(town, pos);
        for (const auto* area : {detached_origin.get(), detached_neighbor.get()}) {
            for (const auto& other : area->cities) {
                if (&town == &other || area->is_island_town(other.pos)) { continue; }
                CAPTURE(town.pos, other.pos, area->pos());
                const auto gap = std::max(town.size, other.size) >= 10 ? 10 : 6;
                CHECK_FALSE(
                    footprint.within_gap(citygen::development_footprint(other, area->pos()), gap));
            }
        }
    }
    const auto cold_neighbor = snapshot(*detached_neighbor, required);
    unload_overmapbuffer_dimension(dim);
    get_overmapbuffer(dim);
    const auto concurrent = overmap_unique_sites::make_batch();
    auto first = std::async(std::launch::async, [&] {
        return generate_at(inputs, dim, neighbor, concurrent.get());
    });
    auto second = std::async(std::launch::async, [&] {
        return generate_at(inputs, dim, pos, concurrent.get());
    });
    const auto first_result = snapshot(*first.get(), required);
    const auto second_result = snapshot(*second.get(), required);
    CHECK(overmap_unique_sites::plan_count(concurrent.get()) == 1);
    const auto neighbor_matches = first_result.terrain == cold_neighbor.terrain;
    const auto origin_matches = second_result.terrain == baseline.terrain;
    CHECK(neighbor_matches);
    CHECK(origin_matches);
    CHECK(first_result.nonfixed_tiles == cold_neighbor.nonfixed_tiles);
    CHECK(second_result.nonfixed_tiles == baseline.nonfixed_tiles);

    CHECK(overmap_unique_sites::plan_count() == 0);
    unload_overmapbuffer_dimension(dim);
    auto& buffer = get_overmapbuffer(dim);
    buffer.get(pos);
    CHECK(overmap_unique_sites::plan_count() == 1);
    buffer.generate({neighbor, point_abs_om{0, -1}});
    CHECK(overmap_unique_sites::plan_count() == 1);
    world_generator->set_active_world(&info);
    CHECK(overmap_unique_sites::plan_count() == 0);
}

/// A background request and a unique preview both follow their target dimension's policy.
TEST_CASE("overmap_generation_follows_target_dimension", "[integration][overmap]") {
    const auto restore_swapping_dimensions = restore_on_out_of_scope(g->swapping_dimensions);
    clear_all_state();
    auto* const original_world = get_active_world()->info;
    const auto start = project_to<coords::omt>(get_avatar().abs_pos());
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    const auto generating = dimension_id("test_seeded_overmap");
    const auto disabled = dimension_id("test_no_overmap_generation_1");
    const auto disabled_type = world_type_id("test_no_overmap_generation");
    REQUIRE(disabled_type.is_valid());
    REQUIRE_FALSE(disabled_type->generate_overmap);

    auto info = WORLDINFO();
    info.world_name = "test_target_dimension_" + get_pid_string();
    info.active_mod_order = original_world->active_mod_order;
    info.initialize_seed("0");
    REQUIRE_FALSE(dir_exist(info.folder_path()));
    const auto remove_world = on_out_of_scope([&] {
        if (dir_exist(info.folder_path())) { CHECK(remove_tree(info.folder_path())); }
    });
    REQUIRE(info.save());
    const auto cleanup = on_out_of_scope([&] {
        g->discard_game_session();
        world_generator->set_active_world(original_world);
        g->setup();
        g->place_player_overmap(start);
        MAPBUFFER_REGISTRY.unload_dimension(disabled);
        unload_overmapbuffer_dimension(disabled);
        unload_overmapbuffer_dimension(generating);
        clear_all_state();
    });
    g->discard_game_session();
    world_generator->set_active_world(&info);
    g->setup();
    g->place_player_overmap(start);
    const auto origin_submap = tripoint_abs_sm(get_map().get_abs_sub(), start.z());

    const auto required = overmap_special_id("test_seeded_overmap_site");
    const auto nonfixed = overmap_special_id("test_seeded_nonfixed_site");
    REQUIRE(required.is_valid());
    REQUIRE(nonfixed.is_valid());
    const auto generate = [&] {
        unload_overmapbuffer_dimension(generating);
        auto& buffer = get_overmapbuffer(generating);
        const auto pos = point_abs_om{0, 0};
        auto batch = overmap_special_batch(pos, {&required.obj(), &nonfixed.obj()});
        buffer.create_custom_overmap(pos, batch);
        const auto* result = buffer.get_existing(pos);
        REQUIRE(result != nullptr);
        return snapshot(*result, required);
    };
    const auto baseline = generate();
    REQUIRE_FALSE(baseline.special_tiles.empty());
    REQUIRE_FALSE(baseline.nonfixed_tiles.empty());

    REQUIRE(g->travel_to_dimension(disabled, disabled_type, std::nullopt, origin_submap));
    const auto while_disabled_is_active = generate();
    const auto terrain_matches = while_disabled_is_active.terrain == baseline.terrain;
    CHECK(terrain_matches);
    CHECK(while_disabled_is_active.special_tiles == baseline.special_tiles);
    CHECK(while_disabled_is_active.nonfixed_tiles == baseline.nonfixed_tiles);

    REQUIRE(g->travel_to_dimension(dimension_id(), world_type_id(), std::nullopt, origin_submap));
    auto& buffer = get_overmapbuffer(disabled);
    const auto pos = point_abs_om{4, -4};
    REQUIRE_FALSE(buffer.has(pos));
    const auto blank = overmap(pos, disabled);
    buffer.generate({pos});
    const auto* result = buffer.get_existing(pos);
    REQUIRE(result != nullptr);
    const auto remains_blank =
        snapshot(*result, required).terrain == snapshot(blank, required).terrain;
    CHECK(remains_blank);
}

/// Bounds on the target buffer are enough to suppress procedural generation.
TEST_CASE("overmap_generation_skips_bounded_target_buffer", "[integration][overmap]") {
    const auto dim = dimension_id("test_bounded_overmap_generation");
    const auto cleanup = on_out_of_scope([&] { unload_overmapbuffer_dimension(dim); });
    const auto required = overmap_special_id("test_seeded_overmap_site");
    REQUIRE(required.is_valid());
    auto& buffer = get_overmapbuffer(dim);
    auto pocket = pocket_dimension_data();
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    buffer.set_pocket_info(pocket);

    const auto pos = point_abs_om{0, 0};
    const auto blank = overmap(pos, dim);
    const auto location = project_combine(pos, tripoint_om_omt{OMAPX / 2, OMAPY / 2, 0});
    CHECK(buffer.neighborhood_at(location) == nullptr);
    CHECK_FALSE(buffer.has(pos));
    auto batch = overmap_special_batch(pos, {&required.obj()});
    buffer.create_custom_overmap(pos, batch);
    const auto* result = buffer.get_existing(pos);
    REQUIRE(result != nullptr);
    const auto actual = snapshot(*result, required);
    CHECK(actual.special_tiles.empty());
    CHECK(buffer.neighborhood_at(location) == nullptr);
    const auto remains_blank = actual.terrain == snapshot(blank, required).terrain;
    CHECK(remains_blank);
}

TEST_CASE("development_footprint_gap_uses_global_tiles_and_wings", "[unit][overmap]") {
    const auto area = point_abs_om{-1, 2};
    const auto neighbor = area + point_east;
    const auto west = citygen::development_footprint(city{{OMAPX - 4, 40}, 1}, area);
    const auto east = citygen::development_footprint(city{{5, 40}, 1}, neighbor);
    CHECK_FALSE(west.within_gap(east, 6));
    CHECK(west.within_gap(east, 7));
    CHECK(east.within_gap(west, 7));
    CHECK_FALSE(west.within_gap(east, 0));

    const auto center = point_om_omt(OMAPX / 2, OMAPY / 2);
    const auto town = city{center, 12};
    const auto extended = citygen::development_footprint(town, area);
    const auto bounds = extended.bounds();
    const int radius = overmap_generation::settlement_radius(town.size);
    std::optional<point_om_omt> wing;
    for (int y = bounds.p_min.y(); y < bounds.p_max.y() && !wing; ++y) {
        for (int x = bounds.p_min.x(); x < bounds.p_max.x(); ++x) {
            const auto p = point_om_omt{x, y};
            if (square_dist(p, center) > radius && extended.contains(p)) {
                wing = p;
                break;
            }
        }
    }
    REQUIRE(wing);
    const auto overlap = citygen::development_footprint(city{*wing, 0}, area);
    CHECK(extended.within_gap(overlap, 0));
    CHECK(extended.distance_to(*wing) == 0);
}

TEST_CASE("site_clearance_uses_exact_surface_tiles", "[unit][overmap]") {
    using relation = site_placement::relationship;
    auto clearance = site_placement::surface_clearance();
    const std::array footprint{point_om_omt(10, 10), point_om_omt(10, 24), point_om_omt(24, 24)};
    clearance.claim(footprint, relation::farm);

    CHECK(clearance.blocks(point_om_omt(12, 12), relation::farm, false));
    CHECK_FALSE(clearance.blocks(point_om_omt(13, 13), relation::farm, false));
    CHECK(clearance.blocks(point_om_omt(16, 16), relation::independent, false));
    CHECK_FALSE(clearance.blocks(point_om_omt(17, 17), relation::independent, false));
    CHECK(clearance.blocks(point_om_omt(17, 17), relation::independent, true));

    const std::array neighbor{point_om_omt(-5, -2)};
    clearance.claim(neighbor, relation::independent, true);
    CHECK(clearance.blocks(point_om_omt(5, 8), relation::farm, false));
    CHECK_FALSE(clearance.blocks(point_om_omt(6, 8), relation::farm, false));

    // A small landmark on the far side of a seam still protects its surroundings
    // from a large complex without excluding ordinary lots or agriculture.
    const std::array landmark{point_om_omt(-1, 80)};
    clearance.claim_landmark(landmark, false);
    const point_om_omt edge{site_placement::landmark_clearance - 1, 80};
    CHECK(clearance.blocks(edge, relation::independent, true));
    CHECK_FALSE(clearance.blocks(edge + point_east, relation::independent, true));
    CHECK_FALSE(clearance.blocks(edge, relation::independent, false));
    CHECK_FALSE(clearance.blocks(edge, relation::farm, true));
}

TEST_CASE(
    "border_sites_arbitrate_opposing_corners_independently_of_input_order", "[unit][overmap]") {
    using namespace site_placement;
    const auto northwest = point_abs_om{-1, -1};
    const auto southeast = point_abs_om{};
    const point_om_omt nw_tile{OMAPX - 2, OMAPY - 2};
    const point_om_omt se_tile{1, 1};
    REQUIRE(panel_at(northwest, nw_tile) == panel_at(southeast, se_tile));
    REQUIRE(panel_at(northwest, nw_tile)->kind == panel_kind::corner);
    const auto proposal =
        [](point_abs_om area, point_om_omt tile, relationship kind, unsigned priority) {
            return border_candidate{
                {},
                project_combine(area, tripoint_om_omt(tile, 0)),
                om_direction::type::north,
                {project_combine(area, tile)},
                kind,
                false,
                priority};
        };
    const auto first = proposal(northwest, nw_tile, relationship::farm, 1);
    const auto opposing = proposal(southeast, se_tile, relationship::independent, 2);
    const auto compatible = proposal(southeast, se_tile, relationship::farm, 3);
    auto forward = arbitrate_border({first, opposing, compatible});
    const auto reverse = arbitrate_border({compatible, opposing, first});
    REQUIRE(forward.size() == 2);
    REQUIRE(reverse.size() == 2);
    CHECK(forward[0].origin == first.origin);
    CHECK(forward[1].kind == relationship::farm);
    CHECK(reverse[0].origin == forward[0].origin);
    CHECK(reverse[1].kind == forward[1].kind);
}

TEST_CASE("unique_site_ledger_keeps_committed_coordinates", "[unit][overmap]") {
    auto ledger = overmapbuffer();
    const auto id = overmap_special_id("test_recorded_unique");
    const auto origin = tripoint_abs_omt{-107, 193, -1};
    REQUIRE(ledger.add_unique_special(id, origin));
    CHECK_FALSE(ledger.add_unique_special(id, origin + point_east));
    std::ostringstream saved;
    JsonOut writer(saved);
    ledger.serialize_placed_unique_specials(writer);

    std::istringstream input(saved.str());
    JsonIn reader(input);
    auto loaded = overmapbuffer();
    loaded.deserialize_placed_unique_specials(reader);
    CHECK(loaded.contains_unique_special(id));
    std::ostringstream serialized_again;
    JsonOut second_writer(serialized_again);
    loaded.serialize_placed_unique_specials(second_writer);
    CHECK(serialized_again.str() == saved.str());
    std::istringstream record(saved.str());
    JsonIn record_reader(record);
    const JsonObject entry = record_reader.get_array().get_object(0);
    CHECK(entry.get_string("id") == id.str());
    tripoint_abs_omt saved_origin;
    REQUIRE(entry.read("origin", saved_origin));
    CHECK(saved_origin == origin);
}

// Placement records the unique site's owner in the active world's dimension buffer.
TEST_CASE(
    "unique site lookups honor explicit layers and ranges", "[integration][overmap][mission]") {
    const auto dim = dimension_id("test_unique_site_lookup");
    const auto cleanup = on_out_of_scope([&] { unload_overmapbuffer_dimension(dim); });
    auto& buffer = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {3 * OMAPX - 1, 2 * OMAPY - 1, 1};
    buffer.set_pocket_info(pocket);
    const point_abs_om area{2, 0};
    auto batch = overmap_special_batch(area);
    buffer.create_custom_overmap(area, batch);
    const auto special = overmap_special_id("test_seeded_script_only");
    const tripoint_om_omt destination{20, 20, 0};
    REQUIRE_FALSE(
        buffer.get(area)
            .place_special(*special, destination, om_direction::type::north, city{}, false, true)
            .empty());

    const tripoint_abs_omt origin{20, 20, -1};
    omt_find_params params;
    params.existing_only = true;
    params.types.emplace_back("test_seeded_reservation_marker", ot_match_type::type);
    CHECK(buffer.find_unique_special(special, origin, params).empty());
    params.search_layers = {0, 0};
    params.search_range = {0, OMAPX};
    CHECK(buffer.find_unique_special(special, origin, params).empty());
    params.search_range = {0, 0};
    const auto results = buffer.find_unique_special(special, origin, params);
    REQUIRE_FALSE(results.empty());
    CHECK(results.front() == project_combine(area, destination));
}

// Production road mapgen resolves settlement context through the target world's overmap buffer.
TEST_CASE(
    "settlement_roadside_surfaces_join_at_road_tile_boundaries", "[integration][overmap][mapgen]") {
    const auto rng = scoped_rng(1);
    const auto dim = dimension_id("test_settlement_corner");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& roads = get_overmapbuffer(dim);
    auto pocket = pocket_dimension_data();
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {2 * OMAPX - 1, 2 * OMAPY - 1, 1};
    roads.set_pocket_info(pocket);
    const auto area = point_abs_om{};
    auto batch = overmap_special_batch(area);
    roads.create_custom_overmap(area, batch);
    auto& om = roads.get(area);
    const auto center = point_om_omt(OMAPX / 2, OMAPY / 2);
    const auto& town = om.cities.emplace_back(center, 8);
    const auto footprint = citygen::development_footprint(town, area);
    const int beyond_square = town.size + town.size / 4 + 1;
    const auto fringe = [&](auto direction) {
        return center + om_direction::displace(direction) * beyond_square;
    };
    const auto approach = std::ranges::find_if(om_direction::all, [&](auto direction) {
        return footprint.contains(fringe(direction));
    });
    REQUIRE(approach != std::ranges::end(om_direction::all));
    const auto corner = tripoint_om_omt(fringe(*approach), 0);

    auto scratch = mapgen_constructor(MAPBUFFER_REGISTRY.get(dim));
    const auto build = [&](const tripoint_om_omt& tile) {
        const auto pos = project_combine(area, tile);
        scratch.reset_scratch_omt(pos, ter_id("t_dirt"), f_null, tr_null);
        auto dat = mapgendata(pos, scratch, calendar::turn, nullptr, roads);
        mapgen_road(dat);
    };
    const auto paved = [](const ter_id& id) { return id == t_pavement || id == t_pavement_y; };
    constexpr auto extent = point{2 * SEEX, 2 * SEEY};
    const auto terrain = [&](point p, int rotation) {
        return scratch.ter(point_omt_ms(p.rotate(rotation, extent)));
    };
    const auto check_edge = [&](int rotation, int y) {
        int road_width = 0;
        int sidewalks = 0;
        for (int x = 0; x < extent.x; ++x) {
            const auto id = terrain({x, y}, rotation);
            road_width += x >= 4 && x < extent.x - 4 && paved(id);
            sidewalks += (x < 4 || x >= extent.x - 4) && id == t_sidewalk;
        }
        CHECK(road_width == 16);
        CHECK(sidewalks == 8);
    };
    const auto corners =
        std::array{oter_id("road_ne"), oter_id("road_es"), oter_id("road_sw"), oter_id("road_wn")};
    const auto straights = std::array{oter_id("road_ns"), oter_id("road_ew")};
    for (const auto north : om_direction::all) {
        const auto east = om_direction::turn_right(north);
        const int rotation = static_cast<int>(north);
        CAPTURE(rotation);
        for (const auto dir : om_direction::all) {
            om.ter_set(corner + om_direction::displace(dir), oter_id("field"));
        }
        om.ter_set(corner, corners[rotation]);
        const auto north_tile = corner + om_direction::displace(north);
        const auto east_tile = corner + om_direction::displace(east);
        om.ter_set(north_tile, straights[rotation % 2]);
        om.ter_set(east_tile, straights[(rotation + 1) % 2]);

        build(corner);
        check_edge(rotation, 0);
        check_edge((rotation + 1) % 4, 0);
        CHECK(terrain({extent.x - 4, 3}, rotation) == t_sidewalk);
        CHECK(terrain({3, extent.y - 4}, rotation) == t_sidewalk);
        CHECK(paved(terrain({4, extent.y - 5}, rotation)));

        build(north_tile);
        check_edge(rotation, extent.y - 1);
        build(east_tile);
        check_edge((rotation + 1) % 4, extent.y - 1);
    }

    const tripoint_om_omt junction(center, 0);
    const auto approach_tile = junction + om_direction::displace(om_direction::type::north);
    for (const auto tile : {junction, approach_tile}) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) { om.ter_set(tile + point(x, y), oter_id("field")); }
        }
    }
    om.ter_set(junction, oter_id("road_new"));
    om.ter_set(approach_tile, oter_id("road_ns"));
    for (const bool approach_first : {true, false}) {
        if (approach_first) {
            build(approach_tile);
            check_edge(0, extent.y - 1);
        }
        build(junction);
        check_edge(0, 0);
        CHECK(terrain({0, extent.y - 1}, 0) == t_sidewalk);
        CHECK(terrain({extent.x - 1, extent.y - 1}, 0) == t_sidewalk);
        if (!approach_first) {
            build(approach_tile);
            check_edge(0, extent.y - 1);
        }
    }

    om.cities.clear();
    build(junction);
    CHECK(terrain({0, 0}, 0) != t_sidewalk);
    build(approach_tile);
    CHECK(terrain({0, extent.y - 1}, 0) != t_sidewalk);
    om.ter_set(corner, oter_id("road_ne"));
    build(corner);
    CHECK_FALSE(paved(terrain({4, extent.y - 5}, 0)));

    // A sustained change on the north face and an isolated different frontage on the south.
    std::istringstream frontage(R"({"neighborhoods":[
        {"profile":"upper_income","center":[90,109],"spans":[[109,90,94],[111,90,92],[111,94,99]]},
        {"profile":"industrial","center":[95,109],"spans":[[109,95,99],[111,93,93]]}
    ]})");
    om.unserialize(frontage, "road block frontage");
    REQUIRE(om.neighborhoods().size() == 2);
    for (int x = 89; x <= 100; ++x) {
        om.ter_set({x, 109, 0}, oter_id("forest"));
        om.ter_set({x, 110, 0}, x >= 90 && x <= 99 ? oter_id("road_ew") : oter_id("field"));
        om.ter_set({x, 111, 0}, oter_id("forest"));
    }
    const auto shoulder = [&](int x, bool north) {
        std::array<ter_id, 4> cells;
        for (int i = 0; i < 4; ++i) { cells[i] = terrain({x, north ? i : extent.y - 1 - i}, 0); }
        return cells;
    };
    build({90, 110, 0});
    const auto south = shoulder(12, false);
    const auto west_north = shoulder(12, true);
    build({99, 110, 0});
    const auto east_north = shoulder(12, true);
    const std::array walk{t_sidewalk, t_sidewalk, t_sidewalk, t_sidewalk};
    for (const bool west_to_east : {true, false}) {
        for (int i = 0; i < 10; ++i) {
            const int x = west_to_east ? 90 + i : 99 - i;
            CAPTURE(x, west_to_east);
            build({x, 110, 0});
            CHECK(shoulder(12, false) == south);
            CHECK(shoulder(12, true) == (x < 95 ? west_north : east_north));
            if (x != 90) {
                CHECK(shoulder(0, false) == south);
                CHECK(shoulder(0, true) == (x == 95 ? walk : x < 95 ? west_north : east_north));
            }
            if (x != 99) {
                CHECK(shoulder(extent.x - 1, false) == south);
                CHECK(
                    shoulder(extent.x - 1, true)
                    == (x == 94  ? walk
                        : x < 95 ? west_north
                                 : east_north));
            }
            int road_width = 0;
            for (int y = 4; y < extent.y - 4; ++y) { road_width += paved(terrain({12, y}, 0)); }
            CHECK(road_width == 16);
        }
    }

    const tripoint_om_omt street{92, 110, 0};
    const auto property = street + om_direction::displace(om_direction::type::north);
    const auto cross_section = [&](int x) {
        std::array<ter_id, extent.y> cells;
        for (int y = 0; y < extent.y; ++y) { cells[y] = terrain({x, y}, 0); }
        return cells;
    };
    om.ter_set(property, oter_id("test_no_property_access_east"));
    build(street);
    const auto old_section = cross_section(18);
    const auto outside = cross_section(17);

    om.ter_set(property, oter_id("test_property_access_east"));
    for (const bool property_first : {true, false}) {
        const auto draw_property = [&] {
            const auto pos = project_combine(area, property);
            scratch.reset_scratch_omt(pos, ter_id("t_dirt"), f_null, tr_null);
            mapgendata dat(pos, scratch, calendar::turn, nullptr, roads);
            REQUIRE(run_mapgen_func(dat.terrain_type()->get_mapgen_id(), dat));
        };
        if (property_first) { draw_property(); }
        build(street);
        CHECK(cross_section(17) == outside);
        for (int x = 18; x <= 21; ++x) {
            const auto driveway = shoulder(x, true);
            CHECK(driveway == std::array{t_sidewalk, t_sidewalk, t_pavement, t_pavement});
        }
        const auto new_section = cross_section(18);
        CHECK(std::equal(new_section.begin() + 4, new_section.end(), old_section.begin() + 4));
        if (!property_first) { draw_property(); }
    }
}

/// Exercise the same live overmap storage path in the browser.
TEST_CASE("live_overmap_seed_stream_and_storage_browser", "[wasm]") {
    check_live_overmap_fixture();
}

/// Reopen world metadata and load a character before generating an adjacent overmap.
TEST_CASE("world_seed_character_reload", "[integration][overmap][save]") {
    check_world_seed_character_reload();
}

/// Run the same seeded character save and load through Chromium.
TEST_CASE("world_seed_character_reload_browser", "[wasm]") { check_world_seed_character_reload(); }
