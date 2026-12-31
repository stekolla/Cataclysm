#include "../src/overmap/overmap.h"
#include "../src/overmap/overmapbuffer.h"
#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "debug.h"
#include "enums.h"
#include "filesystem.h"
#include "fluid_grid.h"
#include "game.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "game_constants.h"
#include "item.h"
#include "json.h"
#include "map/map.h"
#include "map_helpers.h"
#include "numeric_interval.h"
#include "options.h"
#include "overmap/city_neighborhood.h"
#include "overmap/cube_direction.h"
#include "overmap/electric_grid_connection.h"
#include "overmap/omdata.h"
#include "overmap/overmap_generation_plan.h"
#include "overmap/overmap_special.h"
#include "overmap/overmap_types.h"
#include "overmap/property_access.h"
#include "regional_settings.h"
#include "rng.h"
#include "state_helpers.h"
#include "type_id.h"
#include "ui/game_ui_constants.h"
#include "units_volume.h"
#include "utils/scoped_rng.h"
#include "world.h"

#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <sstream>
#include <vector>

TEST_CASE(
    "property access follows the placed terrain rotation", "[data][overmap][property_access]") {
    using direction = om_direction::type;
    using property_access::mode;
    using property_access::opening;
    const oter_str_id rotated("test_property_access_east");
    const oter_str_id empty("test_no_property_access_north");
    const oter_str_id undeclared("test_overridden_land_use");
    REQUIRE(rotated.is_valid());
    REQUIRE(empty.is_valid());
    REQUIRE(undeclared.is_valid());

    const auto openings = property_access::openings_for(*rotated);
    REQUIRE(openings.has_value());
    const std::vector<opening> expected{
        {direction::south, 18, 21, mode::shared}, {direction::north, 23, 23, mode::pedestrian}};
    CHECK(*openings == expected);
    const auto no_openings = property_access::openings_for(*empty);
    REQUIRE(no_openings.has_value());
    CHECK(no_openings->empty());
    CHECK_FALSE(property_access::openings_for(*undeclared).has_value());
}

TEST_CASE("property access rejects invalid boundary ranges", "[unit][overmap][property_access]") {
    const auto declaration = GENERATE(
        R"([{"side":"north","range":[22,24],"mode":"vehicular"}])",
        R"([{"side":"north","range":[6,9],"mode":"pedestrian","required":true}])",
        R"([{"side":"north","range":[6,9],"mode":"shared","required":true,"alternative":"drive"}])",
        R"([{"side":"north","range":[6,9],"mode":"shared","alternative":""}])",
        R"([{"side":"north","range":[3,6],"mode":"vehicular"},{"side":"north","range":[6,8],"mode":"pedestrian"}])");
    std::istringstream input(std::string("{\"access_openings\":") + declaration + "}");
    JsonIn json(input);
    oter_type_t terrain;
    CHECK_THROWS_AS(terrain.load(json.get_object(), "test_data"), JsonError);
}

TEST_CASE(
    "fixed special access variants retain placement identity", "[data][overmap][property_access]") {
    const overmap_special_id id("test_property_access_variant");
    REQUIRE(id.is_valid());
    auto om = std::make_unique<overmap>(point_abs_om{});
    const tripoint_om_omt origin{50, 52, 0};
    const auto direction = om_direction::type::east;
    const auto placed = om->place_special(*id, origin, direction, city{}, false, true);
    REQUIRE(placed == std::vector<tripoint_om_omt>{origin});
    CHECK(om->overmap_special_at(origin) == id);
    CHECK(om->ter(origin) == oter_id("test_property_access_east"));
    CHECK(id->matches_terrain_at(tripoint_rel_omt::zero(), om->ter(origin), direction));
    CHECK(id->matches_terrain_at(
        tripoint_rel_omt::zero(), oter_id("test_no_property_access_east"), direction));
}

TEST_CASE(
    "mutable special access variants retain their joins", "[data][overmap][property_access]") {
    const overmap_special_id id("test_mutable_property_access_variant");
    REQUIRE(id.is_valid());
    auto om = std::make_unique<overmap>(point_abs_om{});
    const tripoint_om_omt origin{50, 52, 0};
    const tripoint_om_omt end{51, 52, 0};
    om->ter_set(end, oter_id("field"));
    const auto direction = om_direction::type::east;
    const auto placed = om->place_special(*id, origin, direction, city{}, false, true);
    REQUIRE(placed == std::vector<tripoint_om_omt>{origin, end});
    const auto* outgoing = om->join_used_at({origin, cube_direction::east});
    const auto* incoming = om->join_used_at({end, cube_direction::west});
    REQUIRE(outgoing != nullptr);
    REQUIRE(incoming != nullptr);
    CHECK(*outgoing == "extension");
    CHECK(*incoming == "extension");
    CHECK(om->join_used_at({origin, cube_direction::north}) == nullptr);
    CHECK(om->overmap_special_at(origin) == id);
    CHECK(om->ter(origin) == oter_id("test_property_access_east"));
    CHECK(id->matches_terrain_at(tripoint_rel_omt::zero(), om->ter(origin), direction));
    CHECK(id->matches_terrain_at(
        tripoint_rel_omt::zero(), oter_id("test_no_property_access_east"), direction));
}

TEST_CASE(
    "overmap land use changes display without changing terrain behavior",
    "[data][overmap][land_use]") {
    const auto inherited = oter_str_id("test_inherited_land_use");
    const auto overridden = oter_str_id("test_overridden_land_use");
    REQUIRE(inherited.is_valid());
    REQUIRE(overridden.is_valid());

    CHECK(inherited->get_symbol(true) != inherited->get_symbol());
    CHECK(inherited->get_color(true) != inherited->get_color());
    CHECK(overridden->get_symbol(true) == overridden->get_symbol());
    CHECK(overridden->get_color(true) == overridden->get_color());

    for (const auto& terrain : {inherited, overridden}) {
        CHECK(terrain->has_flag(oter_flags::wooded));
        CHECK(terrain->has_flag(oter_flags::sound_absorption_forest));
    }
}

TEST_CASE(
    "neighborhoods grow through contiguous frontage within their budgets",
    "[unit][overmap][city]") {
    const std::vector<citygen::allocation_unit>
        units{{2, {1, 2}}, {2, {0, 3}}, {3, {0}}, {1, {1, 4}}, {2, {3}}, {1, {}}};
    const std::vector<citygen::allocation_seed> seeds{{0, 4}, {4, 4}};
    const std::vector<int> expected{0, 0, -1, 1, 1, -1};
    CHECK(citygen::grow(units, seeds) == expected);
}

TEST_CASE("settlement recipe profile ordering", "[unit][overmap][city]") {
    const auto load = [](const std::string& choices) {
        std::istringstream input(
            R"({"families":{"houses":{"weight":1,"urban_weight":1}},
            "catalog":{"house":{"family":"houses"}},"profiles":[
            {"id":"a","mix":[{"role":"residential","weight":100}]},
            {"id":"b","mix":[{"role":"residential","weight":100}]},
            {"id":"c","mix":[{"role":"residential","weight":100}]}],
            "recipes":[{"id":"test","districts":[{"share":100,"minimum_area":1,"profiles":)"
            + choices + "}]}]}");
        JsonIn json(input);
        citygen::settings config;
        config.load(json.get_object());
        return config.recipes.front().districts.front();
    };

    SECTION("weights determine the first trial and leave viable fallbacks") {
        const bool favor_a = GENERATE(true, false);
        const auto district = load(
            favor_a ? R"({"a":1000000,"b":1,"c":1})" : R"({"a":1,"b":1000000,"c":1})");
        const std::string preferred = favor_a ? "a" : "b";
        const std::string other = favor_a ? "b" : "a";
        const auto rng = scoped_rng(1);
        const auto order = district.ordered_profiles({});
        REQUIRE(order.size() == 3);
        CHECK(order.front() == preferred);
        CHECK(std::ranges::is_permutation(order, std::vector<std::string>{"a", "b", "c"}));
        CHECK(std::ranges::is_permutation(
            district.ordered_profiles({preferred}), std::vector<std::string>{other, "c"}));
        CHECK(district.ordered_profiles({preferred, other}) == std::vector<std::string>{"c"});
    }

    SECTION("unweighted lists still shuffle before excluding selected profiles") {
        const auto district = load(R"(["a","b","c"])");
        const auto order = [&] {
            const auto rng = scoped_rng(17);
            return district.ordered_profiles({});
        }();
        auto expected = order;
        std::erase(expected, "b");
        const auto rng = scoped_rng(17);
        CHECK(district.ordered_profiles({"b"}) == expected);
        CHECK(std::ranges::is_permutation(order, std::vector<std::string>{"a", "b", "c"}));
    }

    SECTION("rejects invalid weighted declarations") {
        const auto choices =
            GENERATE(R"({"a":0})", R"({"missing":1})", R"({"a":2147483647,"b":1})");
        CHECK_THROWS_AS(load(choices), JsonError);
    }
}

TEST_CASE(
    "settlement family weights are independent of eligible variant count",
    "[unit][overmap][city]") {
    const auto load = [](const std::string& catalog) {
        std::istringstream input(
            R"({"families":{"a":{"weight":2,"urban_weight":3},"b":{"weight":1,"urban_weight":1}},
                "catalog":)"
            + catalog + R"(,"profiles":[{"id":"test","mix":[{"role":"residential","weight":100}]}],
                "recipes":[{"id":"test","districts":[{"share":100,"minimum_area":1,"profiles":["test"]}]}]})");
        JsonIn json(input);
        citygen::settings config;
        config.load(json.get_object());
        return config;
    };
    SECTION("adding variants does not change any family ticket in a candidate pool") {
        const auto config = load(
            R"({"a1":{"family":"a"},"a2":{"family":"a","urban_only":true},"b":{"family":"b"}})");
        const auto& a1 = config.catalog[0];
        const auto& a2 = config.catalog[1];
        const auto& b = config.catalog[2];
        CHECK(config.weight(a2, 10) == 0);
        CHECK(config.weight(a2, 11) > 0);
        for (const int size : {10, 11}) {
            citygen::building_pool original;
            original.add(a1, config.weight(a1, size));
            original.add(b, config.weight(b, size));
            auto expanded = original;
            expanded.add(a2, config.weight(a2, size));

            const auto rng = scoped_rng(17);
            std::set<std::string> selected;
            for (unsigned int roll = 0; roll < 24; ++roll) {
                const auto* before = original.pick(roll);
                const auto* after = expanded.pick(roll);
                REQUIRE(before);
                REQUIRE(after);
                CHECK(after->family == before->family);
                selected.insert(after->id);
            }
            CHECK(selected.contains(a1.id));
            CHECK(selected.contains(b.id));
            CHECK(selected.contains(a2.id) == (size == 11));
        }
    }
    SECTION("each entry must name a defined family") {
        const auto catalog = GENERATE(R"({"site":{}})", R"({"site":{"family":"missing"}})");
        CHECK_THROWS_AS(load(catalog), JsonError);
    }
}

TEST_CASE("overmap saves preserve surface neighborhood spans", "[data][overmap][city]") {
    const auto restore_version = restore_on_out_of_scope(savegame_loading_version);
    const auto& profiles = get_mapgen_settings().city_spec.neighborhoods.profiles;
    REQUIRE_FALSE(profiles.empty());
    const auto& profile = profiles.begin()->first;
    const point_om_omt center{23, 28};
    const point_om_omt member{24, 27};
    const point_om_omt gap{25, 28};
    const auto om = std::make_unique<overmap>(point_abs_om{}, dimension_id{});
    std::stringstream input;
    input << R"({"neighborhoods":[{"profile":")" << profile
          << R"(","center":[23,28],"spans":[[27,22,24],[28,22,24]]},)"
          << R"({"profile":")" << profile << R"(","center":[23,28],"spans":[[28,24,26]]},)"
          << R"({"profile":")" << profile << R"(","center":[23,28],"spans":[[-1,22,24]]}]})";
    om->unserialize(input, "neighborhood spans fixture");

    std::stringstream saved;
    om->serialize(saved);
    const auto restored = std::make_unique<overmap>(point_abs_om{}, dimension_id{});
    restored->unserialize(saved, "neighborhood spans round trip");
    const auto* district = restored->neighborhood_at(member);
    REQUIRE(district != nullptr);
    CHECK(district->center == center);
    CHECK(district->profile == profile);
    CHECK(restored->neighborhood_at(gap) == nullptr);

    std::istringstream malformed(R"({"neighborhoods":{}})");
    restored->unserialize(malformed, "overmap with malformed neighborhoods");
    CHECK(restored->neighborhood_at(member) == nullptr);
    CHECK(restored->ter({member, 0}) == om->ter({member, 0}));

    std::istringstream legacy("{}");
    restored->unserialize(legacy, "overmap without neighborhoods");
    CHECK(restored->neighborhood_at(member) == nullptr);
}

TEST_CASE("road hierarchy follows physical overmap links", "[data][overmap][roads]") {
    const auto restore_version = restore_on_out_of_scope(savegame_loading_version);
    const auto om = std::make_unique<overmap>(point_abs_om{}, dimension_id{});
    const tripoint_om_omt center{23, 28, 0};
    const auto west = center + tripoint_west;
    const auto east = center + tripoint_east;
    const auto south = center + tripoint_south;
    std::istringstream metadata(
        R"({"road_network":{"version":1,"edges":[)"
        R"([[22,28,0],[23,28,0],3],[[23,28,0],[23,29,0],2],[[23,28,0],[24,28,0],3],)"
        R"(["bad",[23,28,0],3]],"island_towns":[]}})");
    om->ter_set(center, oter_id("road_nesw"));
    om->ter_set(west, oter_id("road_ew"));
    om->ter_set(east, oter_id("road_ns"));
    om->ter_set(south, oter_id("road_ns"));
    om->unserialize(metadata, "directional road metadata");
    CHECK(om->road_class_at(center, west) == road_network::road_class::arterial);
    CHECK(om->road_class_at(center, south) == road_network::road_class::collector);
    CHECK_FALSE(om->road_class_at(center, east));

    const auto approach = west + tripoint_west;
    const auto head = approach + tripoint_west;
    const auto ramp = head + tripoint_above;
    const auto deck = ramp + tripoint_west;
    om->ter_set(approach, oter_id("road_ew"));
    om->ter_set(head, oter_id("bridgehead_ground_east"));
    om->ter_set(ramp, oter_id("bridgehead_ramp_east"));
    om->ter_set(deck, oter_id("bridge_road_east"));
    CHECK(road_network::reachable(*om, center).contains(deck));
    CHECK_FALSE(road_network::linked(*om, deck, deck + tripoint_below));
    CHECK(om->road_class_at(approach, head) == road_network::road_class::local);

    std::stringstream saved;
    om->serialize(saved);
    const auto restored = std::make_unique<overmap>(point_abs_om{}, dimension_id{});
    restored->unserialize(saved, "directional road round trip");
    CHECK(restored->road_class_at(west, center) == road_network::road_class::arterial);
    CHECK(restored->road_class_at(south, center) == road_network::road_class::collector);
    CHECK_FALSE(restored->road_class_at(center, east));
    std::istringstream bad_version(R"({"road_network":{"version":"1","edges":[]}})");
    restored->unserialize(bad_version, "malformed road metadata");
    CHECK(restored->road_class_at(center, west) == road_network::road_class::unclassified);
    std::istringstream legacy("{}");
    restored->unserialize(legacy, "legacy roads");
    CHECK(restored->road_class_at(center, west) == road_network::road_class::unclassified);
}

/// Exercises the grid operation from validation through consumption and removal.
TEST_CASE("electric_grid_connection_cost_and_rejection", "[integration][overmap][electric_grid]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& who = get_avatar();
    auto& buffer = get_overmapbuffer(who.get_dimension());
    const auto a = tripoint_abs_omt(80, 80, 0);
    const auto b = a + tripoint_rel_omt(1, 0, 0);
    const auto c = a + tripoint_rel_omt(0, 1, 0);
    const auto d = c + tripoint_rel_omt(1, 0, 0);

    const auto isolated = electric_grid::evaluate_connection(buffer, who, a, b);
    CHECK(isolated.valid);
    CHECK(isolated.cost_multiplier == 2);
    CHECK_FALSE(electric_grid::establish_connection(buffer, who, a, b).success());

    const auto cable = itype_id("cable");
    const auto battery = itype_id("battery");
    who.add_item_with_id(cable, 10);
    CHECK_FALSE(electric_grid::establish_connection(buffer, who, a, b).success());
    CHECK(who.charges_of(cable) == 10);

    auto& soldering_iron = who.add_item_with_id(itype_id("soldering_iron"), 0);
    soldering_iron.ammo_set(battery, 12);
    REQUIRE(soldering_iron.ammo_remaining() == 12);

    CHECK_FALSE(electric_grid::establish_connection(buffer, who, a, d).success());
    CHECK(who.charges_of(cable) == 10);
    CHECK(soldering_iron.ammo_remaining() == 12);
    REQUIRE(electric_grid::establish_connection(buffer, who, a, b).success());
    CHECK(who.charges_of(cable) == 6);
    CHECK(soldering_iron.ammo_remaining() == 6);
    CHECK_FALSE(electric_grid::establish_connection(buffer, who, a, b).success());
    REQUIRE(buffer.add_grid_connection(a, c));
    REQUIRE(buffer.add_grid_connection(c, d));

    const auto loop = electric_grid::evaluate_connection(buffer, who, b, d);
    CHECK(loop.same_grid);
    CHECK(loop.cost_multiplier == 0);
    REQUIRE(electric_grid::establish_connection(buffer, who, b, d).success());
    CHECK(who.charges_of(cable) == 6);
    CHECK(soldering_iron.ammo_remaining() == 6);
    CHECK(buffer.remove_grid_connection(b, d));
    CHECK(buffer.remove_grid_connection(c, d));
    CHECK(buffer.remove_grid_connection(a, c));
    CHECK(buffer.remove_grid_connection(a, b));

    REQUIRE(buffer.add_grid_connection(a, c));
    REQUIRE(buffer.add_grid_connection(b, d));
    soldering_iron.ammo_set(battery, 12);
    who.add_item_with_id(cable, 2);
    const auto merge = electric_grid::evaluate_connection(buffer, who, a, b);
    CHECK_FALSE(merge.same_grid);
    CHECK(merge.cost_multiplier == 4);
    REQUIRE(electric_grid::establish_connection(buffer, who, a, b).success());
    CHECK(who.charges_of(cable) == 0);
    CHECK(soldering_iron.ammo_remaining() == 0);
    CHECK(buffer.remove_grid_connection(a, b));
    CHECK(buffer.remove_grid_connection(b, d));
    CHECK(buffer.remove_grid_connection(a, c));
}

TEST_CASE("set_and_get_overmap_scents", "[integration][overmap]") {
    clear_all_state();
    std::unique_ptr<overmap> test_overmap = std::make_unique<overmap>(point_abs_om());

    // By default there are no scents set.
    for (const tripoint_abs_omt& pos :
         std::array<tripoint_abs_omt, 4>{{{0, 0, 0}, {179, 179, 9}, {90, 90, -9}, {75, 85, 0}}}) {
        REQUIRE(test_overmap->scent_at(pos).creation_time == calendar::before_time_starts);
    }

    const time_point tp = calendar::turn_zero + time_duration::from_turns(50);
    scent_trace test_scent(tp, 90);
    test_overmap->set_scent({75, 85, 0}, test_scent);
    REQUIRE(test_overmap->scent_at({75, 85, 0}).creation_time == tp);
    REQUIRE(test_overmap->scent_at({75, 85, 0}).initial_strength == 90);
}

TEST_CASE("fluid grids preserve multiple liquid types", "[integration][overmap][fluid_grid]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    clear_map();
    auto& here = get_map();
    const auto center_abs =
        map_local_to_abs(here, tripoint_bub_ms{g_half_mapsize_x, g_half_mapsize_y, 0});
    const auto tank_abs_omt = project_to<coords::omt>(center_abs);
    // Earlier tests can shift the bubble origin. Keep every fixture inside one absolute grid tile.
    const auto tank_abs_ms = project_to<coords::ms>(tank_abs_omt) + tripoint_rel_ms{SEEX, SEEY, 0};
    const auto tank_pos = abs_to_map_local(here, tank_abs_ms);
    const auto water_tank_pos = tank_pos + point_south;
    const auto autofill_tank_pos = tank_pos + point_east;
    const auto sink_pos = tank_pos + point_west;
    const auto water_tank_abs_ms = map_local_to_abs(here, water_tank_pos);
    const auto autofill_tank_abs_ms = map_local_to_abs(here, autofill_tank_pos);
    const auto sink_abs_ms = map_local_to_abs(here, sink_pos);
    REQUIRE(project_to<coords::omt>(water_tank_abs_ms) == tank_abs_omt);
    REQUIRE(project_to<coords::omt>(autofill_tank_abs_ms) == tank_abs_omt);
    REQUIRE(project_to<coords::omt>(sink_abs_ms) == tank_abs_omt);
    const auto grid_node_abs_omt = tank_abs_omt + tripoint_rel_omt{1, 0, 0};
    const auto gasoline = itype_id("gasoline");
    const auto water = itype_id("water");
    const auto diesel = itype_id("diesel");
    const auto& tank_liquids = furn_id("f_standing_tank_plumbed").obj().fluid_grid;
    REQUIRE(tank_liquids.has_value());
    CHECK(tank_liquids->universal_liquids);
    CHECK(tank_liquids->allows_liquid(gasoline));
    CHECK(tank_liquids->autofill);
    const auto& sink_liquids = furn_id("f_sink").obj().fluid_grid;
    REQUIRE(sink_liquids.has_value());
    CHECK(sink_liquids->allows_liquid(water));
    CHECK_FALSE(sink_liquids->allows_liquid(gasoline));
    CHECK_FALSE(sink_liquids->universal_liquids);
    const auto& shower_liquids = furn_id("f_shower").obj().fluid_grid;
    REQUIRE(shower_liquids.has_value());
    CHECK_FALSE(shower_liquids->allows_liquid(gasoline));
    fluid_grid::load(here);
    here.furn_set(tank_pos, furn_id("f_standing_tank_plumbed"));
    here.furn_set(water_tank_pos, furn_id("f_standing_tank_plumbed"));
    here.furn_set(autofill_tank_pos, furn_id("f_standing_tank_plumbed"));
    here.furn_set(sink_pos, furn_id("f_sink"));
    fluid_grid::on_structure_changed(tank_abs_ms);
    fluid_grid::on_structure_changed(water_tank_abs_ms);
    fluid_grid::on_structure_changed(autofill_tank_abs_ms);
    REQUIRE(fluid_grid::add_grid_connection(tank_abs_omt, grid_node_abs_omt));

    REQUIRE(fluid_grid::storage_stats_at(grid_node_abs_omt).capacity > 0_ml);
    REQUIRE(fluid_grid::assign_tank_liquid(tank_abs_ms, gasoline));
    REQUIRE(fluid_grid::assign_tank_liquid(water_tank_abs_ms, water));
    CHECK(fluid_grid::add_liquid_charges(grid_node_abs_omt, diesel, 10) == 10);
    CHECK(fluid_grid::assign_tank_liquid(autofill_tank_abs_ms, diesel));
    CHECK_FALSE(fluid_grid::assign_tank_liquid(autofill_tank_abs_ms, gasoline));
    const auto gasoline_added = fluid_grid::add_liquid_charges(grid_node_abs_omt, gasoline, 500);
    const auto water_added = fluid_grid::add_liquid_charges(grid_node_abs_omt, water, 10);

    CHECK(gasoline_added == 500);
    CHECK(water_added == 10);
    CHECK_FALSE(fluid_grid::assign_tank_liquid(tank_abs_ms, water));
    CHECK(fluid_grid::liquid_charges_at(tank_abs_omt, gasoline) == 500);
    CHECK(fluid_grid::liquid_charges_at(tank_abs_omt, water) == 10);
    CHECK(fluid_grid::liquid_charges_at(tank_abs_omt, diesel) == 10);
    CHECK_FALSE(fluid_grid::set_tank_assigned_liquid(tank_abs_ms, water));
    CHECK_FALSE(fluid_grid::unassign_tank_liquid(tank_abs_ms));
    const auto spare_pos = tank_pos + point_north;
    const auto spare_abs = map_local_to_abs(here, spare_pos);
    REQUIRE(project_to<coords::omt>(spare_abs) == tank_abs_omt);
    here.furn_set(spare_pos, furn_id("f_standing_tank_plumbed"));
    fluid_grid::on_structure_changed(spare_abs);
    REQUIRE(fluid_grid::assign_tank_liquid(spare_abs, gasoline));
    CHECK(fluid_grid::unassign_tank_liquid(tank_abs_ms));
    CHECK(here.furn_vars(tank_pos)->get("fluid_grid_assigned_liquid", "").empty());
    CHECK(fluid_grid::set_tank_assigned_liquid(tank_abs_ms, water));
    CHECK(here.furn_vars(tank_pos)->get("fluid_grid_assigned_liquid", "") == "water");
    CHECK_FALSE(fluid_grid::set_tank_assigned_liquid(tank_abs_ms, water));
    CHECK_FALSE(fluid_grid::set_tank_assigned_liquid(tank_abs_ms, gasoline));
    CHECK(fluid_grid::liquid_charges_at(tank_abs_omt, gasoline) == 500);
    CHECK(fluid_grid::liquid_charges_at(tank_abs_omt, water) == 10);
    CHECK(fluid_grid::set_fixture_assigned_liquid(sink_abs_ms, water));
    CHECK(here.furn_vars(sink_pos)->get("fluid_grid_assigned_liquid", "") == "water");
    CHECK_FALSE(fluid_grid::set_fixture_assigned_liquid(sink_abs_ms, water));
    CHECK_FALSE(fluid_grid::set_fixture_assigned_liquid(sink_abs_ms, gasoline));
    CHECK(fluid_grid::unassign_fixture_liquid(sink_abs_ms));
    CHECK(here.furn_vars(sink_pos)->get("fluid_grid_assigned_liquid", "").empty());
    CHECK_FALSE(fluid_grid::unassign_fixture_liquid(sink_abs_ms));
    CHECK(fluid_grid::set_fixture_assigned_liquid(sink_abs_ms, water));

    auto& owning_overmap =
        *get_overmapbuffer(here.get_bound_dimension()).get_om_global(tank_abs_omt).om;
    const auto owning_omc =
        get_overmapbuffer(here.get_bound_dimension()).get_om_global(tank_abs_omt);
    fluid_grid::storage_for(owning_overmap)[owning_omc.local].capacity = 0_ml;
    auto saved_data = std::ostringstream{};
    owning_overmap.serialize(saved_data);
    fluid_grid::clear();
    auto loaded_data = std::istringstream{saved_data.str()};
    owning_overmap.unserialize(loaded_data, "multifluid grid save test");
    fluid_grid::load(here);

    CHECK(fluid_grid::storage_stats_at(grid_node_abs_omt).capacity > 0_ml);
    CHECK(fluid_grid::liquid_charges_at(grid_node_abs_omt, gasoline) == 500);
    CHECK(fluid_grid::liquid_charges_at(grid_node_abs_omt, water) == 10);
    CHECK(fluid_grid::liquid_charges_at(grid_node_abs_omt, diesel) == 10);
}

TEST_CASE(
    "fluid grid pumps respect liquid capacity while purifying",
    "[integration][overmap][fluid_grid]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    clear_map();
    auto& here = get_map();
    const auto tank_pos = tripoint_bub_ms{g_half_mapsize_x, g_half_mapsize_y, 0};
    const auto clean_pos = tank_pos + point_east;
    const auto pump_pos = tank_pos + point_south;
    const auto purifier_pos = clean_pos + point_south;
    const auto tank_abs = map_local_to_abs(here, tank_pos);
    const auto clean_abs = map_local_to_abs(here, clean_pos);
    const auto grid = project_to<coords::omt>(tank_abs);
    const auto water = itype_id("water");
    const auto clean_water = itype_id("water_clean");
    fluid_grid::load(here);
    here.furn_set(tank_pos, furn_id("test_fluid_tank"));
    here.furn_set(clean_pos, furn_id("test_fluid_tank"));
    here.furn_set(pump_pos, furn_id("test_fluid_pump"));
    here.furn_set(purifier_pos, furn_id("test_fluid_purifier"));
    for (const auto& pos : {tank_pos, clean_pos, pump_pos, purifier_pos}) {
        fluid_grid::on_structure_changed(map_local_to_abs(here, pos));
    }
    REQUIRE(fluid_grid::assign_tank_liquid(tank_abs, water));
    REQUIRE(fluid_grid::assign_tank_liquid(clean_abs, clean_water));
    REQUIRE(fluid_grid::storage_stats_at(grid).capacity == 20_liter);

    SECTION("Full water tank blocks pumping but allows purification") {
        REQUIRE(fluid_grid::add_liquid_charges(grid, water, 40) == 40);
        fluid_grid::process_transformers_at(grid, calendar::turn + 10_minutes);
        const auto stats = fluid_grid::storage_stats_at(grid);
        CHECK(stats.stored_for(water) == 9_liter);
        CHECK(stats.stored_for(clean_water) == 1_liter);
    }
    SECTION("Partially full tanks never overflow during combined processing") {
        REQUIRE(fluid_grid::add_liquid_charges(grid, water, 36) == 36);
        REQUIRE(fluid_grid::add_liquid_charges(grid, clean_water, 39) == 39);
        fluid_grid::process_transformers_at(grid, calendar::turn + 10_minutes);
        const auto stats = fluid_grid::storage_stats_at(grid);
        CHECK(stats.stored_for(water) <= 10_liter);
        CHECK(stats.stored_for(clean_water) <= 10_liter);
        CHECK(stats.stored_for(water) + stats.stored_for(clean_water) <= 20_liter);
    }
    SECTION("Full tanks do not bank production for later") {
        REQUIRE(fluid_grid::add_liquid_charges(grid, water, 40) == 40);
        REQUIRE(fluid_grid::add_liquid_charges(grid, clean_water, 40) == 40);
        fluid_grid::process_transformers_at(grid, calendar::turn + 1_hours);
        REQUIRE(fluid_grid::drain_liquid_charges(grid, water, 40) == 40);
        fluid_grid::process_transformers_at(grid, calendar::turn + 70_minutes);
        CHECK(fluid_grid::storage_stats_at(grid).stored_for(water) == 5_liter);
    }
}

TEST_CASE(
    "fluid tank removal respects assigned liquid storage", "[integration][overmap][fluid_grid]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    clear_map();
    auto& here = get_map();
    const auto tank_pos = tripoint_bub_ms{g_half_mapsize_x, g_half_mapsize_y, 0};
    const auto spare_pos = tank_pos + point_east;
    const auto tank_abs = map_local_to_abs(here, tank_pos);
    const auto spare_abs = map_local_to_abs(here, spare_pos);
    const auto grid = project_to<coords::omt>(tank_abs);
    const auto water = itype_id("water");
    const auto clean = itype_id("water_clean");
    fluid_grid::load(here);
    here.furn_set(tank_pos, furn_id("test_fluid_tank"));
    here.furn_set(spare_pos, furn_id("test_fluid_tank"));
    fluid_grid::on_structure_changed(tank_abs);
    fluid_grid::on_structure_changed(spare_abs);
    REQUIRE(fluid_grid::assign_tank_liquid(tank_abs, water));
    REQUIRE(fluid_grid::add_liquid_charges(grid, water, 40) == 40);

    SECTION("Space assigned to another liquid cannot replace the tank") {
        REQUIRE(fluid_grid::assign_tank_liquid(spare_abs, clean));
        CHECK_FALSE(fluid_grid::unassign_tank_liquid(tank_abs));
        CHECK(here.furn_vars(tank_pos)->get("fluid_grid_assigned_liquid", "") == "water");
        CHECK(fluid_grid::liquid_charges_at(grid, water) == 40);
    }
    SECTION("Autofill storage takes over before unassigning") {
        CHECK(fluid_grid::unassign_tank_liquid(tank_abs));
        CHECK(here.furn_vars(tank_pos)->get("fluid_grid_assigned_liquid", "").empty());
        CHECK(here.furn_vars(spare_pos)->get("fluid_grid_assigned_liquid", "") == "water");
        CHECK(fluid_grid::liquid_charges_at(grid, water) == 40);
    }
    SECTION("Smashing spills only the destroyed tank's liquid") {
        REQUIRE(fluid_grid::assign_tank_liquid(spare_abs, clean));
        REQUIRE(fluid_grid::add_liquid_charges(grid, clean, 4) == 4);
        here.destroy_furn(tank_pos, true);
        CHECK(fluid_grid::liquid_charges_at(grid, water) == 0);
        CHECK(fluid_grid::liquid_charges_at(grid, clean) == 4);
        for (const auto* it : here.i_at(tank_pos)) {
            CHECK(it->typeId() != water);
            CHECK(it->typeId() != clean);
        }
        CHECK(here.get_field_intensity(tank_pos, field_type_id("fd_water")) > 0);
    }
}

TEST_CASE(
    "destroyed standing tank releases at most its 300 liter capacity",
    "[integration][overmap][fluid_grid]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    clear_map();
    auto& here = get_map();
    const auto tank_pos = tripoint_bub_ms{g_half_mapsize_x, g_half_mapsize_y, 0};
    const auto spare_pos = tank_pos + point_east;
    const auto tank_abs = map_local_to_abs(here, tank_pos);
    const auto grid = project_to<coords::omt>(tank_abs);
    const auto water = itype_id("water");
    fluid_grid::load(here);
    for (const auto& pos : {tank_pos, spare_pos}) {
        here.furn_set(pos, furn_id("test_fluid_tank_300l"));
        const auto abs = map_local_to_abs(here, pos);
        fluid_grid::on_structure_changed(abs);
        REQUIRE(fluid_grid::assign_tank_liquid(abs, water));
    }
    REQUIRE(fluid_grid::add_liquid_charges(grid, water, 2400) == 2400);
    fluid_grid::on_tank_removed(tank_abs);
    auto spilled = 0_ml;
    for (const auto* it : here.i_at(tank_pos)) {
        if (it->typeId() == water) { spilled += it->volume(); }
    }
    CHECK(spilled == 300_liter);
    CHECK(fluid_grid::storage_stats_at(grid).stored_for(water) == 300_liter);
}

TEST_CASE("default_overmap_generation_always_succeeds", "[integration][overmap][slow]") {
    clear_all_state();
    auto overmaps_to_construct = 3;
    for (const point_abs_om& candidate_addr : closest_points_first(point_abs_om(), 10)) {
        // Skip populated overmaps.
        if (ACTIVE_OVERMAP_BUFFER.has(candidate_addr)) { continue; }
        auto test_specials =
            overmap_specials::get_default_batch(candidate_addr, get_option<int>("CITY_SIZE"));
        ACTIVE_OVERMAP_BUFFER.create_custom_overmap(candidate_addr, test_specials);
        for (const auto& special_placement : test_specials) {
            auto special = special_placement.special_details;
            if (special->has_flag("UNIQUE") || special->has_flag("GLOBALLY_UNIQUE")) { continue; }
            INFO(
                "In attempt #" << overmaps_to_construct << " failed to place " << special->id.str());
            int min_occur = special->get_constraints().occurrences.min;
            CHECK(min_occur <= special_placement.instances_placed);
        }
        if (--overmaps_to_construct <= 0) { break; }
    }
}
TEST_CASE("is_ot_match", "[integration][overmap][terrain]") {
    clear_all_state();
    SECTION("exact match") {
        // Matches the complete string
        CHECK(is_ot_match("forest", oter_id("forest"), ot_match_type::exact));
        CHECK(is_ot_match("central_lab", oter_id("central_lab"), ot_match_type::exact));

        // Does not exactly match if rotation differs
        CHECK_FALSE(is_ot_match("sub_station", oter_id("sub_station_north"), ot_match_type::exact));
        CHECK_FALSE(is_ot_match("sub_station", oter_id("sub_station_south"), ot_match_type::exact));
    }

    SECTION("type match") {
        // Matches regardless of rotation
        CHECK(is_ot_match("sub_station", oter_id("sub_station_north"), ot_match_type::type));
        CHECK(is_ot_match("sub_station", oter_id("sub_station_south"), ot_match_type::type));
        CHECK(is_ot_match("sub_station", oter_id("sub_station_east"), ot_match_type::type));
        CHECK(is_ot_match("sub_station", oter_id("sub_station_west"), ot_match_type::type));

        // Does not match if base type does not match
        CHECK_FALSE(is_ot_match("lab", oter_id("central_lab"), ot_match_type::type));
        CHECK_FALSE(
            is_ot_match("sub_station", oter_id("sewer_sub_station_north"), ot_match_type::type));
    }

    SECTION("prefix match") {
        // Matches the complete string
        CHECK(is_ot_match("forest", oter_id("forest"), ot_match_type::prefix));
        CHECK(is_ot_match("central_lab", oter_id("central_lab"), ot_match_type::prefix));

        // Prefix matches when an underscore separator exists
        CHECK(is_ot_match("central", oter_id("central_lab"), ot_match_type::prefix));
        CHECK(is_ot_match("central", oter_id("central_lab_stairs"), ot_match_type::prefix));

        // Prefix itself may contain underscores
        CHECK(is_ot_match("central_lab", oter_id("central_lab_stairs"), ot_match_type::prefix));
        CHECK(is_ot_match(
            "central_lab_train", oter_id("central_lab_train_depot"), ot_match_type::prefix));

        // Prefix does not match without an underscore separator
        CHECK_FALSE(is_ot_match("fore", oter_id("forest"), ot_match_type::prefix));
        CHECK_FALSE(is_ot_match("fore", oter_id("forest_thick"), ot_match_type::prefix));

        // Prefix does not match the middle or end
        CHECK_FALSE(is_ot_match("lab", oter_id("central_lab"), ot_match_type::prefix));
        CHECK_FALSE(is_ot_match("lab", oter_id("central_lab_stairs"), ot_match_type::prefix));
    }

    SECTION("contains match") {
        // Matches the complete string
        CHECK(is_ot_match("forest", oter_id("forest"), ot_match_type::contains));
        CHECK(is_ot_match("central_lab", oter_id("central_lab"), ot_match_type::contains));

        // Matches the beginning/middle/end of an underscore-delimited id
        CHECK(is_ot_match("central", oter_id("central_lab_stairs"), ot_match_type::contains));
        CHECK(is_ot_match("lab", oter_id("central_lab_stairs"), ot_match_type::contains));
        CHECK(is_ot_match("stairs", oter_id("central_lab_stairs"), ot_match_type::contains));

        // Matches the beginning/middle/end without undercores as well
        CHECK(is_ot_match("cent", oter_id("central_lab_stairs"), ot_match_type::contains));
        CHECK(is_ot_match("ral_lab", oter_id("central_lab_stairs"), ot_match_type::contains));
        CHECK(is_ot_match("_lab_", oter_id("central_lab_stairs"), ot_match_type::contains));
        CHECK(is_ot_match("airs", oter_id("central_lab_stairs"), ot_match_type::contains));

        // Does not match if substring is not contained
        CHECK_FALSE(is_ot_match("forest", oter_id("central_lab"), ot_match_type::contains));
        CHECK_FALSE(is_ot_match("forestry", oter_id("forest"), ot_match_type::contains));
    }
}

TEST_CASE("mutable_overmap_placement", "[integration][overmap][slow]") {
    const overmap_special& special = *overmap_special_id(GENERATE("test_anthill", "test_crater"));
    const city cit;

    constexpr auto num_overmaps = 10;
    constexpr auto num_trials_per_overmap = 25;

    for (auto j = 0; j < num_overmaps; ++j) {
        // overmap objects are really large, so we don't want them on the
        // stack.  Use unique_ptr and put it on the heap
        std::unique_ptr<overmap> om = std::make_unique<overmap>(point_abs_om(point_zero));
        om_direction::type dir = om_direction::type::north;

        int successes = 0;

        for (auto i = 0; i < num_trials_per_overmap; ++i) {
            tripoint_om_omt try_pos(rng(0, OMAPX - 1), rng(0, OMAPY - 1), 0);

            // This test can get very spammy, so abort once an error is
            // observed
            if (debug_has_error_been_observed()) { return; }

            if (om->can_place_special(special, try_pos, dir, false)) {
                std::vector<tripoint_om_omt> placed_points =
                    om->place_special(special, try_pos, dir, cit, false, false);
                CHECK(!placed_points.empty());
                ++successes;
            }
        }

        CHECK(successes > num_trials_per_overmap / 2);
    }
}

TEST_CASE("mutable_placement_rule_connections", "[integration][overmap][mutable_connections]") {
    const auto special_id = overmap_special_id(
        GENERATE("test_mutable_disconnected_connection", "test_mutable_directed_connection"));
    const auto rotation =
        GENERATE(om_direction::type::north, om_direction::type::east, om_direction::type::south,
                 om_direction::type::west);
    REQUIRE(special_id.is_valid());
    const auto directed = special_id.str() == "test_mutable_directed_connection";
    auto om = std::make_unique<overmap>(point_abs_om());
    const auto origin = tripoint_om_omt(90, 90, 0);
    const auto endpoint = origin + om_direction::rotate(tripoint_rel_omt(3, 0, 0), rotation);
    const auto road = origin + om_direction::rotate(tripoint_rel_omt(7, 0, 0), rotation);
    for (auto x = 80; x <= 100; ++x) {
        for (auto y = 80; y <= 100; ++y) {
            om->ter_set(tripoint_om_omt(x, y, 0), oter_id("field"));
        }
    }
    auto existing_road = false;
    auto opposite = false;
    SECTION("connect to an existing road") {
        existing_road = true;
        om->ter_set(road, oter_id("road_nesw"));
    }
    SECTION("route around the placed pieces to a road on the opposite side") {
        existing_road = true;
        opposite = true;
        const auto behind = origin + om_direction::rotate(tripoint_rel_omt(-3, 0, 0), rotation);
        om->ter_set(behind, oter_id("road_nesw"));
    }
    SECTION("without an existing road only directed connections make a stub") {}

    const auto placed = om->place_special(*special_id, origin, rotation, city{}, false, true);
    REQUIRE(placed.size() == 3);
    CHECK(om->ter(origin) == oter_id("field"));
    CHECK(
        is_ot_match("road", om->ter(endpoint), ot_match_type::type) == (existing_road || directed));
    if (opposite) {
        for (const auto& tile : placed) {
            CHECK_FALSE(is_ot_match("road", om->ter(tile), ot_match_type::type));
        }
    } else if (existing_road) {
        for (auto offset = 3; offset <= 7; ++offset) {
            const auto pos =
                origin + om_direction::rotate(tripoint_rel_omt(offset, 0, 0), rotation);
            CHECK(is_ot_match("road", om->ter(pos), ot_match_type::type));
        }
    }
}

namespace {

const auto road_start = tripoint_abs_omt(50, 50, 0);
const auto road_end = tripoint_abs_omt(56, 50, 0);
const auto extra_pos = tripoint_abs_omt(53, 50, 0);

/// Places an east-west road between two rows of field, seen by the player.
auto lay_test_road() -> void {
    auto& omb = ACTIVE_OVERMAP_BUFFER;
    for (const auto x : std::views::iota(50, 57)) {
        for (const auto y : std::views::iota(49, 52)) {
            const auto p = tripoint_abs_omt(x, y, 0);
            omb.ter_set(p, oter_id(y == 50 ? "road_ew" : "field"));
            omb.set_seen(p);
        }
    }
    omb.add_extra(extra_pos, string_id<map_extra>("mx_test_path_cost"));
}

auto crosses_extra(const std::vector<tripoint_abs_omt>& path) -> bool {
    return std::ranges::find(path, extra_pos) != path.end();
}

} // namespace

TEST_CASE("travel_path_prices_map_extras", "[integration][overmap][travel_path]") {
    clear_all_state();
    lay_test_road();
    auto& omb = ACTIVE_OVERMAP_BUFFER;
    const auto vehicle = overmap_path_params::for_land_vehicle(1.0f, false, false);

    SECTION("a vehicle drives around a costly extra") {
        const auto path = omb.get_travel_path(road_start, road_end, vehicle);
        REQUIRE(!path.empty());
        CHECK(!crosses_extra(path));
    }
    SECTION("a walker never enters an impassable extra") {
        const auto path =
            omb.get_travel_path(road_start, road_end, overmap_path_params::for_player());
        REQUIRE(!path.empty());
        CHECK(!crosses_extra(path));
    }
    SECTION("the destination is exempt from its extra's cost") {
        CHECK(
            !omb.get_travel_path(road_start, extra_pos, overmap_path_params::for_player()).empty());
    }
    SECTION("without the extra, a vehicle stays on the road") {
        omb.delete_extra(extra_pos);
        CHECK(crosses_extra(omb.get_travel_path(road_start, road_end, vehicle)));
    }
}

#if defined(TILES)

// Regression tests for issue #9688: the main view and the (possibly shared) overmap
// tile context each track their own zoom, and switching views must re-assert the
// taking-over view's zoom on the context. The old overmap_ui.cpp save/restore shim
// forced the overmap to the default scale on open and relied on game::set_zoom's
// equality guard on close, desyncing the rendered scale from the stored zoom in
// both directions.

#    include "cached_options.h"
#    include "cata_tiles.h"
#    include "game.h"
#    include "options_helpers.h"
#    include "sdltiles.h"
#    include "tile_helpers.h"

#    include <cmath>
#    include <map>

namespace {

/// Tile widths at each canonical zoom scale, used to read back which zoom a context
/// is actually rendering at. Distinctness is what makes that read-back unambiguous.
auto zoom_scale_widths() -> std::map<float, int> {
    std::map<float, int> widths;
    for (const float scale : {4.f, 8.f, 16.f, 32.f, 64.f}) {
        tilecontext->set_draw_scale(scale);
        widths[scale] = tilecontext->get_tile_width();
    }
    REQUIRE(widths.at(4.f) > 0);
    REQUIRE(widths.at(4.f) < widths.at(8.f));
    REQUIRE(widths.at(8.f) < widths.at(16.f));
    REQUIRE(widths.at(16.f) < widths.at(32.f));
    REQUIRE(widths.at(32.f) < widths.at(64.f));
    return widths;
}

} // namespace

TEST_CASE("zoom_bookkeeping_matches_rendered_scale", "[overmap][zoom][tiles][wasm]") {
    clear_all_state();
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    if (!fixture.valid()) {
        WARN("skipped: this environment cannot set up a headless tile context");
        return;
    }
    const auto widths = zoom_scale_widths();
    // Start every section from a known state: both views at the default scale.
    g->reset_overmap_zoom();
    g->set_zoom(DEFAULT_TILESET_ZOOM);
    g->reapply_zoom();
    REQUIRE(tilecontext->get_tile_width() == widths.at(16.f));

    SECTION("main view steps through the zoom ladder and wraps at both ends") {
        for (const float expected : {32.f, 64.f, 4.f, 8.f}) { // wraps 64 -> 4
            g->zoom_in();
            CHECK(g->get_zoom() == expected);
            CHECK(tilecontext->get_tile_width() == widths.at(expected));
        }
        for (const float expected : {4.f, 64.f}) { // wraps 4 -> 64
            g->zoom_out();
            CHECK(g->get_zoom() == expected);
            CHECK(tilecontext->get_tile_width() == widths.at(expected));
        }
    }

    SECTION("zoom stepping recovers from an off-grid zoom value") {
        g->set_zoom(20.f); // between the 16 and 32 steps
        REQUIRE(g->get_zoom() == 20.f);
        g->zoom_in(); // rounds to the nearest step index, then steps
        CHECK(g->get_zoom() == 32.f);
        g->set_zoom(20.f);
        g->zoom_out();
        CHECK(g->get_zoom() == 8.f);
    }

    SECTION("half steps with ZOOM_STEP_COUNT 2") {
        const override_option zoom_steps("ZOOM_STEP_COUNT", "2");
        g->zoom_in();
        CHECK(g->get_zoom() == Approx(std::pow(2., 4.5)));
        g->zoom_in();
        CHECK(g->get_zoom() == Approx(32.f));
    }

    SECTION("overmap zoom does not leak into the main view on a shared context") {
        // "Open" the overmap and zoom it fully out; the main view's bookkeeping
        // must not move.
        g->reapply_overmap_zoom();
        REQUIRE(overmap_tilecontext->get_tile_width() == widths.at(16.f));
        g->zoom_out_overmap();
        g->zoom_out_overmap();
        REQUIRE(overmap_tilecontext->get_tile_width() == widths.at(4.f));
        CHECK(g->get_zoom() == 16.f);

        // "Close" it: the main view must re-assert its own scale even though
        // tileset_zoom never changed - set_zoom's equality guard would skip this,
        // which was the main-view half of issue #9688.
        g->reapply_zoom();
        CHECK(tilecontext->get_tile_width() == widths.at(16.f));

        // "Reopen": the overmap comes back at its own remembered zoom, not the
        // default the legacy shim forced - the overmap half of issue #9688...
        g->reapply_overmap_zoom();
        CHECK(overmap_tilecontext->get_tile_width() == widths.at(4.f));
        // ...and the zoom keys step from the displayed level.
        g->zoom_in_overmap();
        CHECK(overmap_tilecontext->get_tile_width() == widths.at(8.f));

        g->reapply_zoom();
        CHECK(tilecontext->get_tile_width() == widths.at(16.f));
    }
}

TEST_CASE("separate_overmap_tile_context_keeps_independent_scale", "[overmap][zoom][tiles][wasm]") {
    clear_all_state();
    tile_context_fixture fixture(/*alias_overmap_context=*/false);
    if (!fixture.valid()) {
        WARN("skipped: this environment cannot set up a headless tile context");
        return;
    }
    REQUIRE(tilecontext != overmap_tilecontext);
    const auto widths = zoom_scale_widths();
    g->reset_overmap_zoom();
    g->set_zoom(DEFAULT_TILESET_ZOOM);
    g->reapply_zoom();

    // Main-view zooming leaves the overmap context alone...
    g->zoom_in();
    CHECK(tilecontext->get_tile_width() == widths.at(32.f));
    CHECK(overmap_tilecontext->get_tile_width() == widths.at(16.f));
    // ...and overmap zooming leaves the main context alone.
    g->zoom_out_overmap();
    CHECK(overmap_tilecontext->get_tile_width() == widths.at(8.f));
    CHECK(tilecontext->get_tile_width() == widths.at(32.f));
}

#endif // TILES

TEST_CASE("overmap_that_failed_to_load_is_not_saved", "[integration][overmap]") {
    clear_all_state();
    const auto pos = point_abs_om(40, 40);
    const auto dim = dimension_id("overmap_failed_load_" + get_pid_string());
    auto& w = *get_active_world();
    REQUIRE(w.write_overmap(dim.str(), pos, [](std::ostream& out) { out << "not an overmap"; }));

    const auto om = std::make_unique<overmap>(pos, dim);
    const auto inputs = overmap_generation::
        inputs{g->get_seed(), get_option<int>("CITY_SIZE"), get_option<int>("CITY_SPACING")};
    const auto message = capture_debugmsg_during([&]() { om->populate(dim, inputs); });
    REQUIRE(message.contains("failed to load"));
    om->save(dim);

    auto saved = std::string();
    w.read_overmap(dim.str(), pos, [&](std::istream& in) { std::getline(in, saved); });
    CHECK(saved == "not an overmap");
}
