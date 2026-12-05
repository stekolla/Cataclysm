#include "cata_utility.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "filesystem.h"
#include "game/savegame_format.h"
#include "options.h"
#include "path_info.h"
#include "rng.h"
#include "world.h"
#include "worldfactory.h"

#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

/// Check the exact options gameplay receives and which advanced edits survive a preset change.
TEST_CASE("new_game_difficulty_applies_presets_and_keeps_unrelated_edits", "[data][world]") {
    auto info = WORLDINFO{};
    info.reset_advanced_settings();
    const auto& opts = info.WORLD_OPTIONS;
    const auto check =
        [&](const char* id, float population, int health, float loot, float damage,
            float evolution) {
            CAPTURE(id);
            CHECK(info.difficulty_id() == id);
            CHECK(opts.at("SPAWN_DENSITY").value_as<float>() == population);
            CHECK(opts.at("MONSTER_RESILIENCE").value_as<int>() == health);
            CHECK(opts.at("ITEM_SPAWNRATE").value_as<float>() == loot);
            CHECK(opts.at("VEHICLE_DAMAGE").value_as<float>() == damage);
            CHECK(opts.at("MONSTER_UPGRADE_FACTOR").value_as<float>() == evolution);
        };

    check("survivor", 1.f, 100, 1.f, 1.f, 2.f);
    CHECK(opts.at("VEHICLE_SPAWNRATE").value_as<float>() == 1.f);
    info.WORLD_OPTIONS.at("CITY_SIZE").setValue(12);
    info.WORLD_OPTIONS.at("VEHICLE_SPAWNRATE").setValue(1.5f);
    CHECK(info.difficulty_id() == "survivor");
    info.cycle_difficulty(-1);
    check("explorer", .50f, 75, 1.25f, .50f, 4.f);
    info.cycle_difficulty(-1);
    check("extinction", 1.50f, 150, .50f, 2.50f, 1.f);
    info.cycle_difficulty(-1);
    check("cataclysm", 1.25f, 125, .75f, 1.50f, 1.50f);
    CHECK(opts.at("CITY_SIZE").value_as<int>() == 12);
    CHECK(opts.at("VEHICLE_SPAWNRATE").value_as<float>() == 1.5f);

    auto& population = info.WORLD_OPTIONS.at("SPAWN_DENSITY");
    population.setNext();
    CHECK(info.difficulty_id() == "custom");
    population.setPrev();
    CHECK(info.difficulty_id() == "cataclysm");
    info.WORLD_OPTIONS.at("ITEM_SPAWNRATE").setValue(1.f);
    info.reset_advanced_settings();
    check("cataclysm", 1.25f, 125, .75f, 1.50f, 1.50f);
    CHECK(opts.at("CITY_SIZE").value_as<int>() == 8);
    CHECK(opts.at("VEHICLE_SPAWNRATE").value_as<float>() == 1.f);
}

/// Identical names and seeds don't share map data. Rediscovery preserves the original
/// seed and exact difficulty values, and deleting one save leaves the other intact.
TEST_CASE("identical_new_games_have_independent_saved_worlds", "[data][world][save]") {
    const auto original_savedir = PATH_INFO::savedir();
    const auto root = original_savedir + "independent_games/";
    REQUIRE_FALSE(dir_exist(root));
    REQUIRE(assure_dir_exist(root));
    const auto cleanup = on_out_of_scope([&] {
        PATH_INFO::set_savedir(original_savedir);
        CHECK(remove_tree(root));
    });
    PATH_INFO::set_savedir(root);
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());

    auto factory = worldfactory{};
    const auto mods = std::vector<mod_id>{mod_id("test_data")};
    const auto save = save_t::from_save_id("Alex Morgan");
    const auto seed = std::string("Silent Orchard");
    const auto omt = tripoint_abs_omt{1, 2, 0};
    const auto create = [&](const char* value) {
        auto* info = factory.make_new_world(mods);
        REQUIRE(info != nullptr);
        info->initialize_seed(seed);
        info->cycle_difficulty(1);
        info->WORLD_OPTIONS.at("VEHICLE_DAMAGE").setValue(1.55f);
        REQUIRE(info->save());
        auto storage = world{info};
        REQUIRE(storage.write_to_file(save.base_path() + SAVE_EXTENSION, [](std::ostream& out) {
            out << "{}";
        }));
        REQUIRE(storage.write_to_file(SAVE_MASTER, [](std::ostream& out) { out << "{}"; }));
        REQUIRE(storage.write_map_omt("", omt, [&](std::ostream& out) {
            JsonOut(out).write(value);
        }));
        return info->world_name;
    };
    const auto first = create("first world");
    const auto second = create("second world");
    CHECK(first != second);

    // An incomplete SQLite world and an old loose-file save must not appear in Continue.
    auto* incomplete = factory.make_new_world(mods);
    REQUIRE(incomplete != nullptr);
    REQUIRE(write_to_file(
        incomplete->folder_path() + "/" + save.base_path() + SAVE_EXTENSION,
        [](std::ostream& out) { out << "{}"; }));
    REQUIRE(assure_dir_exist(root + "legacy"));
    REQUIRE(write_to_file(root + "legacy/" + PATH_INFO::worldoptions(), [](std::ostream& out) {
        out << "[]";
    }));
    REQUIRE(
        write_to_file(root + "legacy/" + save.base_path() + SAVE_EXTENSION, [](std::ostream& out) {
            out << "{}";
        }));
    REQUIRE(write_to_file(root + "legacy/" + SAVE_MASTER, [](std::ostream& out) { out << "{}"; }));

    factory.init();
    REQUIRE(factory.all_worldnames().size() == 2);
    const auto verify = [&](const std::string& id, const char* value) {
        auto* info = factory.get_world(id);
        REQUIRE(info != nullptr);
        CHECK(info->save_exists(save));
        CHECK(info->seed_label() == seed);
        CHECK(info->difficulty_id() == "custom");
        CHECK(info->WORLD_OPTIONS.at("SPAWN_DENSITY").value_as<float>() == 1.25f);
        CHECK(info->WORLD_OPTIONS.at("VEHICLE_DAMAGE").value_as<float>() == 1.55f);
        const auto storage = world{info};
        REQUIRE(storage.read_map_omt("", omt, [&](JsonIn& input) {
            CHECK(input.get_string() == value);
        }));
    };
    verify(first, "first world");
    verify(second, "second world");
    REQUIRE(factory.delete_save(*factory.get_world(first), save));
    CHECK_FALSE(dir_exist(root + first));
    factory.init();
    CHECK(factory.all_worldnames() == std::vector<std::string>{second});
    verify(second, "second world");
}

/// Preset labels are stored metadata, not instructions to reapply today's balance values.
TEST_CASE("saved_difficulty_label_does_not_replace_saved_balance", "[data][world][save]") {
    auto info = WORLDINFO{};
    auto input = std::istringstream(
        R"([{"name":"DIFFICULTY","value":"cataclysm"},{"name":"SPAWN_DENSITY","value":"1.30"}])");
    auto json = JsonIn(input);
    info.load_options(json);
    CHECK(info.difficulty_id() == "cataclysm");
    CHECK(info.WORLD_OPTIONS.at("SPAWN_DENSITY").value_as<float>() == 1.30f);
}

/// Load a saved zero and verify the world option cycles among supported sizes.
TEST_CASE("world_city_size_zero_migrates_to_minimum", "[data][world][save]") {
    auto info = WORLDINFO{};
    auto saved_options = std::istringstream(R"([{"name":"CITY_SIZE","value":"0"}])");
    auto json = JsonIn(saved_options);
    info.load_options(json);

    auto& size = info.WORLD_OPTIONS.at("CITY_SIZE");
    CHECK(size.getValue() == "4");
    size.setPrev();
    CHECK(size.getValue() == "12");
    size.setNext();
    CHECK(size.getValue() == "4");
}

TEST_CASE("world_numeric_editing_preserves_option_semantics", "[data][world]") {
    auto draft = WORLDINFO{};
    draft.reset_advanced_settings();
    auto& health = draft.WORLD_OPTIONS.at("MONSTER_RESILIENCE");
    const auto& global_health = get_options().get_option("MONSTER_RESILIENCE");
    const auto original_global = global_health.getValue();
    CHECK(health.numeric_edit_value() == "100");
    CHECK(health.getValueName() == "100%");
    CHECK_FALSE(health.submit_numeric_edit("100%"));
    CHECK_FALSE(health.submit_numeric_edit("99999999999999999"));
    CHECK(health.getValueName() == "100%");
    REQUIRE(health.submit_numeric_edit("1000"));
    health.setNext();
    CHECK(health.getValueName() == "1%");
    health.setPrev();
    CHECK(health.getValueName() == "1000%");
    CHECK(global_health.getValue() == original_global);

    auto& density = draft.WORLD_OPTIONS.at("SPAWN_DENSITY");
    const auto decimal = std::use_facet<std::numpunct<char>>(std::locale()).decimal_point();
    const auto input = std::string("2") + decimal + "984";
    REQUIRE(density.submit_numeric_edit(input));
    CHECK(density.value_as<float>() == 2.98f);
    CHECK_FALSE(density.submit_numeric_edit(input + "x"));
    CHECK(density.value_as<float>() == 2.98f);
    density.setNext();
    CHECK(density.value_as<float>() == .5f);
    density.setNext();
    CHECK(density.value_as<float>() == .55f);
    draft.reset_advanced_settings();
    CHECK(health.getValueName() == "100%");
    CHECK(density.value_as<float>() == 1.0f);
}

TEST_CASE("world_prerequisites_resolve_against_the_draft", "[data][world]") {
    auto draft = WORLDINFO{};
    const auto& global_locks = get_options().get_option("VEHICLE_LOCKS");
    const auto original_global = global_locks.getValue();
    auto& option = draft.WORLD_OPTIONS.at("VEHICLE_DAMAGE");
    option.setPrerequisite("VEHICLE_LOCKS", "true");
    auto& locks = draft.WORLD_OPTIONS.at("VEHICLE_LOCKS");
    locks.setValue(std::string("false"));
    CHECK_FALSE(option.check_prerequisite(draft.WORLD_OPTIONS));
    locks.setValue(std::string("true"));
    CHECK(option.check_prerequisite(draft.WORLD_OPTIONS));
    CHECK(global_locks.getValue() == original_global);
    draft.WORLD_OPTIONS.erase("VEHICLE_LOCKS");
    CHECK_FALSE(option.check_prerequisite(draft.WORLD_OPTIONS));
    CHECK_FALSE(draft.WORLD_OPTIONS.contains("VEHICLE_LOCKS"));
}
