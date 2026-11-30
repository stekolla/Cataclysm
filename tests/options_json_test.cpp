#include "catch/catch.hpp"
#include "json.h"
#include "options.h"
#include "title_screen.h"

#include <algorithm>
#include <sstream>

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

    auto& auto_pulp_butcher = get_options().get_option("AUTO_PULP_BUTCHER");
    CHECK(auto_pulp_butcher.getType() == "string_select");
    CHECK(auto_pulp_butcher.getItems().size() == 4);

    auto& autosave_turns = get_options().get_option("AUTOSAVE_TURNS");
    CHECK(autosave_turns.hasPrerequisite());
    CHECK(autosave_turns.getPrerequisite() == "AUTOSAVE");

    auto& skill_rust = get_options().get_option("SKILL_RUST");
    CHECK(skill_rust.getType() == "string_select");
    CHECK(skill_rust.getItems().size() == 5);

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

    auto& world_end = get_options().get_option("WORLD_END");
    CHECK(world_end.getType() == "string_select");
    CHECK(world_end.getPage() == "world_default");
}

TEST_CASE("jsonized_options_keep_existing_saved_values", "[options][json][data]") {
    auto& default_character_name = get_options().get_option("DEF_CHAR_NAME");
    auto& sound_enabled = get_options().get_option("SOUND_ENABLED");

    const auto original_default_character_name = default_character_name.getValue(true);
    const auto original_sound_enabled = sound_enabled.getValue(true);

    auto saved_options = std::stringstream();
    saved_options << R"([
      {"name":"DEF_CHAR_NAME","value":"Maribel Hearn"},
      {"name":"SOUND_ENABLED","value":"false"}
    ])";
    JsonIn saved_options_input(saved_options);
    get_options().deserialize(saved_options_input);

    CHECK(default_character_name.getValue(true) == "Maribel Hearn");
    CHECK(sound_enabled.getValue(true) == "false");

    default_character_name.setValue(original_default_character_name);
    sound_enabled.setValue(original_sound_enabled);
}
