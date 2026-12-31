#include "cached_options.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "json.h"
#include "options.h"
#include "title_screen.h"

#include <algorithm>
#include <sstream>
#include <tuple>

TEST_CASE("json_option_definitions_are_loaded", "[options][json][data]") {
    REQUIRE(get_options().has_option("LOADING_SCREEN_IMAGES"));
    CHECK(get_options().get_option("LOADING_SCREEN_IMAGES").getValue() == "true");

    REQUIRE(get_options().has_option(title_screen::option_id));
    const auto title_screen_choices = get_options().get_option(title_screen::option_id).getItems();
    CHECK(std::ranges::any_of(title_screen_choices, [](const auto& choice) {
        return choice.first == title_screen::default_option_id;
    }));
    CHECK(std::ranges::any_of(title_screen_choices, [](const auto& choice) {
        return choice.first == title_screen::random_option_id;
    }));

    const auto& reload_on_death = get_options().get_option("RELOAD_ON_CHARACTER_DEATH");
    CHECK(reload_on_death.getType() == "bool");
    CHECK(reload_on_death.getValue(true) == "true");

    auto& default_character_name = get_options().get_option("DEF_CHAR_NAME");
    CHECK(default_character_name.getType() == "string_input");
    CHECK(default_character_name.getMaxLength() == 30);

    auto& default_character_gender = get_options().get_option("DEF_CHAR_GENDER");
    CHECK(default_character_gender.getType() == "string_select");
    CHECK(default_character_gender.getItems().size() == 2);

    auto& merge_threshold = get_options().get_option("MERGE_COMESTIBLES_THRESHOLD");
    CHECK(merge_threshold.getType() == "float");
    CHECK(merge_threshold.hasPrerequisite());
    CHECK(merge_threshold.getPrerequisite() == "MERGE_COMESTIBLES");

    const auto& auto_butchering = get_options().get_option("AUTO_PULP_BUTCHER");
    CHECK(auto_butchering.getType() == "string_select");
    const auto butchering_choices = auto_butchering.getItems();
    REQUIRE(butchering_choices.size() == 2);
    CHECK(butchering_choices[0].first == "off");
    CHECK(butchering_choices[1].first == "butcher");

    auto& autosave_turns = get_options().get_option("AUTOSAVE_TURNS");
    CHECK(autosave_turns.hasPrerequisite());
    CHECK(autosave_turns.getPrerequisite() == "AUTOSAVE");

    auto& multithreading_enabled = get_options().get_option("MULTITHREADING_ENABLED");
    CHECK(multithreading_enabled.getType() == "bool");

    auto& thread_pool_workers = get_options().get_option("THREAD_POOL_WORKERS");
    CHECK(thread_pool_workers.hasPrerequisite());
    CHECK(thread_pool_workers.getPrerequisite() == "MULTITHREADING_ENABLED");

    auto& enable_nested_categories = get_options().get_option("ENABLE_NESTED_CATEGORIES");
    CHECK(enable_nested_categories.getType() == "bool");

    auto& fov_3d_z_range = get_options().get_option("SKEW_VISION_CACHE_SIZE");
    CHECK(fov_3d_z_range.getType() == "int");
#if defined(__ANDROID__)
    CHECK_THAT(fov_3d_z_range.getDefaultText(false), Catch::StartsWith("Default: 65536 "));
#else
    CHECK_THAT(fov_3d_z_range.getDefaultText(false), Catch::StartsWith("Default: 262144 "));
#endif
}

TEST_CASE("jsonized_options_keep_existing_saved_values", "[options][json][data]") {
    auto& default_character_name = get_options().get_option("DEF_CHAR_NAME");
    auto& sound_enabled = get_options().get_option("SOUND_ENABLED");

    const auto original_default_character_name = default_character_name.getValue(true);
    const auto original_sound_enabled = sound_enabled.getValue(true);

    auto saved_options = std::stringstream();
    saved_options << R"([
      {"name":"DEF_CHAR_NAME","value":"Maribel Hearn"},
      {"name":"SOUND_ENABLED","value":"false"},
      {"name":"SPAWN_RATE_weapons","value":"0.0"},
      {"name":"USE_TILES","value":"false"},
      {"name":"USE_TILES_OVERMAP","value":"false"},
      {"name":"SKILL_RUST","value":"vanilla"}
    ])";
    JsonIn saved_options_input(saved_options);
    get_options().deserialize(saved_options_input);

    CHECK(default_character_name.getValue(true) == "Maribel Hearn");
    CHECK(sound_enabled.getValue(true) == "false");
    CHECK_FALSE(get_options().has_option("USE_TILES"));
    CHECK_FALSE(get_options().has_option("USE_TILES_OVERMAP"));
    CHECK_FALSE(get_options().has_option("SKILL_RUST"));
    CHECK_FALSE(get_options().has_option("SPAWN_RATE_weapons"));

    default_character_name.setValue(original_default_character_name);
    sound_enabled.setValue(original_sound_enabled);
}

TEST_CASE("normal_world_options_use_supported_ranges", "[options][data]") {
    auto& options = get_options();
    const auto defaults = options.get_world_defaults();
    CHECK_FALSE(options.has_option("SPECIALS_SPACING"));
    CHECK_FALSE(defaults.contains("SPECIALS_SPACING"));
    CHECK(options.get_option("MONSTER_SPEED").getPage() == "debug");

    const auto [name, min, max, too_low, too_high] = GENERATE(
        table<std::string, std::string, std::string, std::string, std::string>({
            {"CITY_SIZE", "4", "12", "3", "13"},
            {"CITY_SPACING", "2", "5", "1", "6"},
            {"SPAWN_DELAY", "0", "90", "-1", "91"},
            {"SPECIALS_DENSITY", "0.5", "2.0", "0.4", "2.1"},
            {"ITEM_SPAWNRATE", "0.5", "2.0", "0.4", "2.1"},
            {"VEHICLE_SPAWNRATE", "0.5", "2.0", "0.4", "2.1"},
            {"SPAWN_DENSITY", "0.5", "3.0", "0.4", "3.1"},
            {"SPAWN_ANIMAL_DENSITY", "0.5", "3.0", "0.4", "3.1"},
        }));
    CAPTURE(name);
    auto option = defaults.at(name);
    option.setValue(min);
    CHECK(std::stod(option.getValue(true)) == std::stod(min));
    option.setValue(max);
    CHECK(std::stod(option.getValue(true)) == std::stod(max));

    option.setValue(too_low);
    CHECK(std::stod(option.getValue(true)) >= std::stod(min));
    option.setValue(too_high);
    CHECK(std::stod(option.getValue(true)) <= std::stod(max));
}

TEST_CASE("content balance overrides last only for one load", "[options][data]") {
    auto options = get_options();
    const auto restore_cache = restore_on_out_of_scope(fungal_opt);
    const auto load = [&](const std::string& definition) {
        std::istringstream stream(definition);
        JsonIn input(stream);
        options.load_external_option(input.get_object());
    };
    const auto base = R"({"name":"TEST_BALANCE","stype":"int","info":"test","value":1})";
    const auto preference = options.get_option("SOUND_ENABLED").getValue();
    load(base);
    load(R"({"name":"TEST_BALANCE","stype":"int","value":2})");
    load(R"({"name":"TEST_EXPANSION","stype":"bool","info":"test","value":true})");
    CHECK(options.get_option("TEST_BALANCE").value_as<int>() == 2);
    CHECK(options.has_option("TEST_EXPANSION"));
    CHECK_THROWS_AS(
        load(R"({"name":"SOUND_ENABLED","stype":"bool","info":"test","value":true})"), JsonError);
    options.clear_balance_options();
    load(base);
    CHECK(options.get_option("TEST_BALANCE").value_as<int>() == 1);
    CHECK_FALSE(options.has_option("TEST_EXPANSION"));
    CHECK(options.get_option("SOUND_ENABLED").getValue() == preference);
}
