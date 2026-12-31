#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "debug.h"
#include "filesystem.h"
#include "fstream_utils.h"
#include "game.h"
#include "game/active_world.h"
#include "game/save_load.h"
#include "game/savegame_format.h"
#include "game_constants.h"
#include "init_content.h"
#include "json.h"
#include "map/map.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "mod_manager.h"
#include "path_info.h"
#include "rng.h"
#include "state_helpers.h"
#include "world.h"
#include "worldfactory.h"

#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

TEST_CASE("saved content selection is strictly validated without rewriting it", "[data][save]") {
    WORLDINFO info;
    info.world_name = "selection_" + get_pid_string();
    const auto folder = info.folder_path();
    REQUIRE_FALSE(dir_exist(folder));
    REQUIRE(assure_dir_exist(folder));
    const auto cleanup = on_out_of_scope([&] { CHECK(remove_tree(folder)); });
    const auto path = folder + "/mods.json";
    const auto& catalog = init::content_catalog();
    CHECK_THROWS_WITH(catalog.load_mods_list(info), Catch::Contains("mods.json"));
    CHECK_FALSE(file_exist(path));

    const auto write_selection = [&](const std::string& bytes) {
        REQUIRE(write_to_file(path, [&](std::ostream& out) { out << bytes; }));
    };
    for (const std::string bytes :
         {R"(["test_data",42])", R"(["test_data"] [])", R"(["test_data","missing_test_pack"])",
          R"({"id":"test_data"})"}) {
        CAPTURE(bytes);
        write_selection(bytes);
        CHECK_THROWS(catalog.load_mods_list(info));
        CHECK(read_entire_file(path) == bytes);
    }

    const std::string saved = R"(["test_data","test_data"])";
    write_selection(saved);
    info.active_mod_order = catalog.load_mods_list(info);
    const std::vector<mod_id> expected =
        {mod_management::get_default_core_content_pack(), mod_id("test_data")};
    CHECK(info.active_mod_order == expected);
    CHECK(read_entire_file(path) == saved);
    REQUIRE(catalog.save_mods_list(info));
    std::istringstream stream(read_entire_file(path));
    JsonIn input(stream);
    std::vector<mod_id> persisted;
    REQUIRE(input.read(persisted, true));
    CHECK(persisted == expected);
}

TEST_CASE("failed save load blocks saving over the broken save", "[integration][save][load]") {
    clear_all_state();
    g->clear_failed_load_save_block();
    const auto cleanup = on_out_of_scope([]() {
        clear_all_state();
        g->clear_failed_load_save_block();
    });

    const auto fixture_path = fs::path("tests/data/save/broken_load_save/#QnJva2VuU2F2ZQ==.sav");
    const auto world_path = fs::path(get_active_world()->info->folder_path());
    const auto save_path = world_path / "#QnJva2VuU2F2ZQ==.sav";
    REQUIRE(copy_file(fixture_path.string(), save_path.string()));

    const auto before_load = read_entire_file(save_path.string());
    auto loaded = true;
    const auto debug_message = capture_debugmsg_during([&]() {
        loaded = g->load(save_t::from_save_id("BrokenSave"));
    });

    CHECK_FALSE(loaded);
    CHECK(debug_message.find("Bad save json") != std::string::npos);
    CHECK_FALSE(g->save(false));
    CHECK(read_entire_file(save_path.string()) == before_load);
}

/// A valid JSON save can fail after session state has already been loaded.
TEST_CASE(
    "failed title load discards the session without changing saves or selection",
    "[integration][save][load]") {
    clear_all_state();
    auto* const original_world = get_active_world()->info;
    const auto start = project_to<coords::omt>(get_avatar().abs_pos());
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto original_calendar = calendar::config;
    const auto restore_calendar = on_out_of_scope([&] {
        calendar::set_calendar_config(original_calendar);
    });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    const auto restore_version = restore_on_out_of_scope(savegame_loading_version);

    auto attempted_world = WORLDINFO();
    attempted_world.world_name = "failed_title_load_" + get_pid_string();
    attempted_world.active_mod_order = original_world->active_mod_order;
    const auto folder = attempted_world.folder_path();
    REQUIRE_FALSE(dir_exist(folder));
    const auto remove_world = on_out_of_scope([&] {
        if (dir_exist(folder)) { CHECK(remove_tree(folder)); }
    });
    REQUIRE(attempted_world.save());

    const auto save = save_t::from_save_id("InvalidDimensions");
    const auto save_path = folder + "/" + save.base_path() + SAVE_EXTENSION;
    REQUIRE(write_to_file(save_path, [](std::ostream& out) {
        out << "# version " << savegame_version << '\n'
            << R"({"turn":127,"loaded_dimensions":[42]})";
    }));
    const auto saved_bytes = read_entire_file(save_path);
    REQUIRE_FALSE(saved_bytes.empty());

    const auto restore_last_world = restore_on_out_of_scope(world_generator->last_world_name);
    const auto restore_last_character = restore_on_out_of_scope(
        world_generator->last_character_name);
    const auto lastworld_path = PATH_INFO::lastworld();
    const auto original_selection =
        file_exist(lastworld_path) ? std::optional{read_entire_file(lastworld_path)} : std::nullopt;
    const auto restore_selection = on_out_of_scope([&] {
        if (original_selection) {
            CHECK(write_to_file(lastworld_path, [&](std::ostream& out) {
                out << *original_selection;
            }));
        } else if (file_exist(lastworld_path)) {
            CHECK(remove_file(lastworld_path));
        }
    });
    world_generator->last_world_name = original_world->world_name;
    world_generator->last_character_name = "Previous character";
    world_generator->save_last_world_info();
    const auto lastworld_bytes = read_entire_file(lastworld_path);
    REQUIRE_FALSE(lastworld_bytes.empty());

    const auto restore_session = on_out_of_scope([&] {
        if (get_active_world()) { g->discard_game_session(); }
        world_generator->set_active_world(original_world);
        g->setup();
        g->place_player_overmap(start);
        clear_all_state();
    });
    g->discard_game_session();
    world_generator->set_active_world(nullptr);

    auto loaded = true;
    const auto debug_message = capture_debugmsg_during([&] {
        loaded = save_load::load_from_title(attempted_world, save);
    });
    CHECK_FALSE(loaded);
    CHECK(debug_message.find("tried to start object, but found '4'") != std::string::npos);
    CHECK(get_active_world() == nullptr);
    CHECK(get_avatar().get_save_id() != save.decoded_name());
    CHECK(read_entire_file(save_path) == saved_bytes);
    CHECK(world_generator->last_world_name == original_world->world_name);
    CHECK(world_generator->last_character_name == "Previous character");
    CHECK(read_entire_file(lastworld_path) == lastworld_bytes);
}

/// Loading a save used to load the map twice. The save sets the reality bubble size before it
/// reads the player position. Changing the size reloads the map around the player, who still
/// stands at the top-left corner of the old map. Then the load reads the position and loads the
/// map around the player again.
///
/// The test unloads a submap that only the first, wasted reload would bring in: one bubble
/// radius up and left of the map corner. After the load, that submap must still be unloaded.
TEST_CASE(
    "loading a save loads the map only around the saved player position",
    "[integration][save][load]") {
    clear_all_state();
    // Move the player back so later tests do not find omt (100,100) in the reality bubble.
    const auto start_omt = project_to<coords::omt>(get_avatar().abs_pos());
    const auto cleanup = on_out_of_scope([start_omt]() {
        g->place_player_overmap(start_omt);
        clear_all_state();
    });

    const auto player_omt = tripoint_abs_omt(100, 100, 0);
    g->place_player_overmap(player_omt);
    REQUIRE(g->save(false));
    const auto corner = get_map().get_abs_sub();
    const auto wasted_sm =
        tripoint_abs_sm(corner.x() - g_half_mapsize, corner.y() - g_half_mapsize, 0);
    MAPBUFFER.unload_omt(project_to<coords::omt>(wasted_sm), false);
    REQUIRE(MAPBUFFER.lookup_submap_in_memory(wasted_sm) == nullptr);

    REQUIRE(g->load(save_t::from_save_id(get_avatar().get_save_id())));

    CHECK(project_to<coords::omt>(get_avatar().abs_pos()) == player_omt);
    CHECK(MAPBUFFER.lookup_submap_in_memory(wasted_sm) == nullptr);
}

TEST_CASE("manual combat mode is serialized in save data", "[integration][save]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([]() { clear_all_state(); });

    g->manual_combat_mode = true;

    std::ostringstream save_data;
    g->serialize(save_data);

    CHECK(save_data.str().find(R"("manual_combat_mode": true)") != std::string::npos);
}
