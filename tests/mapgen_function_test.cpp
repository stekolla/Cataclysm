#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "dimension_info.h"
#include "game/active_world.h"
#include "item.h"
#include "item_group.h"
#include "json.h"
#include "json_source_location.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "mapgen/mapgen.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "mapgen/mapgen_trace.h"
#include "mapgen/mapgendata.h"
#include "options_helpers.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "trap.h"
#include "type_id.h"
#include "utils/scoped_rng.h"
#include "world.h"

#include <array>
#include <sstream>
#include <string_view>
#include <tuple>
#include <vector>

// Live generation needs the active world seed, overmap neighbors and Lua hooks.
TEST_CASE(
    "initial_mapgen_is_independent_of_exploration_order", "[integration][mapgen][item_spawn]") {
    const auto dim = dimension_id("test_initial_mapgen");
    const auto cleanup = on_out_of_scope([&] { unload_overmapbuffer_dimension(dim); });
    auto& seed = get_active_world()->info->world_seed;
    const auto restore = restore_on_out_of_scope(seed);
    seed = 71432;
    const override_option rate("ITEM_SPAWNRATE", "0.5");
    auto& terrain = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {99, 99, 1};
    terrain.set_pocket_info(pocket);
    auto batch = overmap_special_batch(point_abs_om{});
    terrain.create_custom_overmap(point_abs_om{}, batch);
    const std::array sites{tripoint_abs_omt{20, 20, 0}, tripoint_abs_omt{21, 20, 0}};
    for (const auto& site : sites) { terrain.ter_set(site, oter_id("open_air")); }

    const auto generator = std::make_shared<mapgen_function_builtin>([](mapgendata& dat) {
        dat.m.draw_fill_background(t_floor);
        dat.m.furn_set({rng(0, 23), rng(0, 23)}, f_plant_seed);
        for (int i = 0; i < 4; ++i) {
            dat.m.place_items(item_group_id("test_spawn_collection"), 100, {0, 0}, {23, 23}, true,
                              calendar::start_of_cataclysm);
        }
    });
    struct initial_tile {
        std::vector<point_omt_ms> furniture;
        std::vector<std::tuple<point_omt_ms, itype_id, int, int>> loot;
        auto operator==(const initial_tile&) const -> bool = default;
    };
    const auto generate = [&](bool reversed) {
        mapbuffer buffer;
        buffer.set_dimension_id(dim);
        mapgen_constructor constructor(buffer);
        std::array<initial_tile, 2> result;
        const auto ambient = scoped_rng(reversed ? 100 : 200);
        for (const int index : reversed ? std::array{1, 0} : std::array{0, 1}) {
            rng_bits();
            const auto before = rng_get_engine();
            REQUIRE(
                constructor
                    .generate(sites[index], calendar::turn,
                              {.worker_safe = reversed,
                               .use_selected_mapgen = true,
                               .selected_mapgen = generator})
                    .is_generated());
            CHECK((rng_get_engine() == before));
            for (const auto& p : constructor.points_on_zlevel()) {
                if (constructor.furn(p) != f_null) { result[index].furniture.push_back(p); }
                for (const auto* it : constructor.i_at(p)) {
                    result[index].loot.emplace_back(p, it->typeId(), it->charges, it->damage());
                }
            }
            REQUIRE_FALSE(result[index].furniture.empty());
            REQUIRE_FALSE(result[index].loot.empty());
        }
        return result;
    };
    const auto forward = generate(false);
    CHECK(forward == generate(true));
    CHECK(forward[0].loot != forward[1].loot);
    seed = 71433;
    CHECK(forward[0].loot != generate(false)[0].loot);
}

TEST_CASE("mapgen_grid_tiles_keep_local_placements_and_aliases", "[data][mapgen]") {
    const auto restore = restore_on_out_of_scope(rng_get_engine());
    mapbuffer buffer;
    mapgen_constructor scratch(buffer);
    auto data = mapgendata(scratch, mapgendata::dummy_settings);
    // Generate in reverse order after the temporary layout has been released.
    for (const auto* id : {"test_grid_alias", "test_grid_left", "test_grid_right"}) {
        CAPTURE(id);
        scratch.reset_scratch_omt({}, t_dirt, f_null, tr_null);
        REQUIRE(run_mapgen_func(id, data));
        const bool left = std::string_view(id) == "test_grid_left";
        CHECK(scratch.ter({23, 0}) == (left ? t_dirt : t_floor));
        CHECK(scratch.ter({0, 0}) == (left ? t_floor : t_grass));
        CHECK(scratch.furn({0, 1}) == (left ? f_null : furn_id("f_chair")));
    }
}

TEST_CASE("mapgen_samples_top_level_loot_once_per_target", "[data][mapgen][item_spawn]") {
    const auto [rate, count] = GENERATE(
        table<std::string, size_t>({{"0.5", 2}, {"1.0", 4}, {"1.25", 5}, {"2.0", 8}}));
    const override_option loot("ITEM_SPAWNRATE", rate);
    const auto group = item_group_id("test_spawn_collection");
    CHECK(item_group::items_from(group).size() == 4);
    CHECK(item_group::item_from(group));
    auto buffer = mapbuffer{};
    auto scratch = mapgen_constructor(buffer);
    scratch.reset_scratch_omt({}, ter_id("t_floor"), f_null, tr_null);
    auto data = mapgendata(scratch, mapgendata::dummy_settings);
    REQUIRE(run_mapgen_update_func("test_spawn_rates", data));
    for (const int row : {0, 1}) {
        CHECK(scratch.i_at({0, row}).size() == count);
        CHECK(scratch.i_at({1, row}).size() == count);
        CHECK(scratch.i_at({2, row}).size() == 2);
        CHECK(scratch.i_at({3, row}).empty());
    }
    for (const auto p :
         {point_omt_ms(4, 0), point_omt_ms(4, 1), point_omt_ms(5, 1), point_omt_ms(6, 1)}) {
        CAPTURE(p);
        REQUIRE(scratch.i_at(p).size() == count);
        for (const auto* it : scratch.i_at(p)) {
            REQUIRE(it->is_container());
            CHECK(it->get_contained().typeId() == itype_id("test_item_group_water"));
        }
    }
    CHECK(scratch.i_at({7, 0}).size() == count);
    for (const auto x : {5, 6}) {
        REQUIRE(scratch.furn({x, 0}) == f_plant_seed);
        REQUIRE(scratch.i_at({x, 0}).size() == 1);
        CHECK((*scratch.i_at({x, 0}).begin())->is_seed());
    }
    for (const int x : {10, 11, 12}) {
        CAPTURE(x);
        const auto contents = scratch.i_at({x, 1});
        REQUIRE(contents.size() == 1);
        CHECK((*contents.begin())->charges == static_cast<int>(count));
    }
    CHECK(scratch.furn({8, 0}) == f_null);
    CHECK(scratch.i_at({8, 0}).empty());
}

TEST_CASE("mapgen_rejects_conditional_guarantees", "[data][mapgen][item_spawn]") {
    const auto definition = GENERATE(
        R"({"place_item":[{"x":1,"y":1,"item":"rock","guaranteed":true,"chance":99}]})",
        R"({"place_item":[{"x":1,"y":1,"item":"rock","guaranteed":true,"repeat":[0,1]}]})",
        R"({"place_item":[{"x":1,"y":1,"item":"rock","guaranteed":true,"amount":0}]})",
        R"({"place_item":[{"x":1,"y":1,"item":"rock","guaranteed":true,"amount":[1,2]}]})",
        R"({"place_item":[{"x":1,"y":1,"item":"rock","mission_target":"device","active":true}]})",
        R"({"place_items":[{"x":1,"y":1,"item":"test_spawn_collection","guaranteed":true}]})",
        R"({"place_loot":[{"x":1,"y":1,"group":"test_spawn_collection","guaranteed":true}]})");
    auto stream = std::istringstream(definition);
    auto input = JsonIn(stream);
    auto update = update_mapgen_function_json(json_source_location{});
    CHECK_THROWS_AS(update.setup_update(input.get_object()), JsonError);
}

TEST_CASE("mapgen_draws_repeat_range_once_including_zero", "[data][mapgen][item_spawn]") {
    const override_option loot("ITEM_SPAWNRATE", "1.0");
    auto buffer = mapbuffer{};
    auto scratch = mapgen_constructor(buffer);
    scratch.reset_scratch_omt({}, ter_id("t_floor"), f_null, tr_null);
    auto data = mapgendata(scratch, mapgendata::dummy_settings);
    auto stream = std::istringstream(
        R"({"place_item":[{"x":1,"y":1,"item":"test_1kg_cube","repeat":[0,3]}]})");
    auto input = JsonIn(stream);
    auto update = update_mapgen_function_json(json_source_location{});
    REQUIRE(update.setup_update(input.get_object()));
    const auto seed = GENERATE(1u, 2u, 3u, 4u);
    const auto expected = [seed] {
        const auto draws = scoped_rng(seed);
        return rng(0, 3);
    }();
    const auto draws = scoped_rng(seed);
    REQUIRE(update.update_map(data, point_rel_ms(1, 1)));
    CHECK(scratch.i_at({2, 2}).size() == static_cast<size_t>(expected));
}

TEST_CASE("OMT_population_scales_individuals_without_packs", "[data][mapgen]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    calendar::turn = calendar::start_of_cataclysm + 1_hours;
    const override_option infected_density("SPAWN_DENSITY", "2.0");
    const override_option animal_density("SPAWN_ANIMAL_DENSITY", "0.5");
    mapbuffer buffer;
    mapgen_constructor scratch(buffer);
    const tripoint_abs_omt origin{};
    scratch.reset_scratch_omt(origin, ter_id("t_dirt"), f_null, tr_null);
    mapgen_trace::capture trace{
        .categories = static_cast<unsigned>(mapgen_trace::category::encounters),
        .relative = std::nullopt,
        .position = std::nullopt,
        .segments = {}};
    const mapgen_trace::segment_scope segment(&trace, origin);
    const auto& events = trace.segments.front().events;
    const point_omt_ms square{5, 5};
    const mongroup_id infected("GROUP_TEST_OMT_POPULATION");
    const mongroup_id wildlife("GROUP_TEST_OMT_WILDLIFE");

    scratch.place_population(infected, 2, 2, 0, square, square);
    CHECK(events.empty());
    scratch.place_population(infected, 2, 2, 100, square, square);
    REQUIRE(events.size() == 4);
    scratch.place_population(wildlife, 2, 2, 100, square, square);
    REQUIRE(events.size() == 5);
    for (const auto& event : events) {
        CHECK(event.count == 1);
        CHECK(event.value == "debug_mon");
        CHECK(event.position == square);
    }
}

TEST_CASE("connects_to", "[mapgen][connects][data]") {
    // connects_to returns true if a given oter connects to a given cardinal
    // compass direction, identified by an integer, clockwise from 0:North

    int north = 0;
    int east = 1;
    int south = 2;
    int west = 3;

    // oter suffixes must be one of the following (order matters):
    // ne, ns, es, nes, wn, ew, new, sw, nsw, esw, nesw

    SECTION("two-way connections") {
        // North/South
        CHECK(connects_to(oter_id("sewer_ns"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_ns"), east));
        CHECK(connects_to(oter_id("sewer_ns"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_ns"), west));

        // East/West
        CHECK_FALSE(connects_to(oter_id("sewer_ew"), north));
        CHECK(connects_to(oter_id("sewer_ew"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_ew"), south));
        CHECK(connects_to(oter_id("sewer_ew"), west));

        // North/East
        CHECK(connects_to(oter_id("sewer_ne"), north));
        CHECK(connects_to(oter_id("sewer_ne"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_ne"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_ne"), west));

        // East/South
        CHECK_FALSE(connects_to(oter_id("sewer_es"), north));
        CHECK(connects_to(oter_id("sewer_es"), east));
        CHECK(connects_to(oter_id("sewer_es"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_es"), west));

        // South/West
        CHECK_FALSE(connects_to(oter_id("sewer_sw"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_sw"), east));
        CHECK(connects_to(oter_id("sewer_sw"), south));
        CHECK(connects_to(oter_id("sewer_sw"), west));

        // West/North
        CHECK(connects_to(oter_id("sewer_wn"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_wn"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_wn"), south));
        CHECK(connects_to(oter_id("sewer_wn"), west));
    }

    SECTION("three-way connections") {
        // North/East/South
        CHECK(connects_to(oter_id("sewer_nes"), north));
        CHECK(connects_to(oter_id("sewer_nes"), east));
        CHECK(connects_to(oter_id("sewer_nes"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_nes"), west));

        // East/South/West
        CHECK_FALSE(connects_to(oter_id("sewer_esw"), north));
        CHECK(connects_to(oter_id("sewer_esw"), east));
        CHECK(connects_to(oter_id("sewer_esw"), south));
        CHECK(connects_to(oter_id("sewer_esw"), west));

        // South/West/North
        CHECK(connects_to(oter_id("sewer_nsw"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_nsw"), east));
        CHECK(connects_to(oter_id("sewer_nsw"), south));
        CHECK(connects_to(oter_id("sewer_nsw"), west));

        // West/North/East
        CHECK(connects_to(oter_id("sewer_new"), north));
        CHECK(connects_to(oter_id("sewer_new"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_new"), south));
        CHECK(connects_to(oter_id("sewer_new"), west));
    }

    SECTION("four-way connections") {
        // North/East/South/West
        CHECK(connects_to(oter_id("sewer_nesw"), north));
        CHECK(connects_to(oter_id("sewer_nesw"), east));
        CHECK(connects_to(oter_id("sewer_nesw"), south));
        CHECK(connects_to(oter_id("sewer_nesw"), west));
    }
}
