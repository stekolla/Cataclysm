#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "item.h"
#include "json.h"
#include "npc.h"
#include "options_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <sstream>

namespace {
const auto bloated = efftype_id("bloated");
const auto tapeworm = efftype_id("tapeworm");
const auto toxin = vitamin_id("mutant_toxin");
const auto nutrition_meal = itype_id("test_nutrition_meal");

auto eat_meal(Character& eater) -> void {
    auto meal = item::spawn(nutrition_meal, calendar::turn, 2);
    REQUIRE(eater.eat(*meal, true));
    CHECK(meal->charges == 1);
}
} // namespace

/// Check the same day's metabolic cost and thirst with successive five-minute updates or one batch.
TEST_CASE("calorie_reserve_uses_elapsed_metabolic_time", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto hunger_rate = override_option("PLAYER_HUNGER_RATE", "1.0");
    const auto thirst_rate = override_option("PLAYER_THIRST_RATE", "1.0");
    auto& survivor = get_avatar();
    REQUIRE(survivor.max_stored_kcal() == 17500);
    survivor.set_stored_kcal(17500);
    survivor.set_thirst(0);

    SECTION("batched") {
        calendar::turn += 1_days;
        survivor.update_body(1_days);
    }
    SECTION("successive") {
        for (auto elapsed = 0_turns; elapsed < 1_days; elapsed += 5_minutes) {
            calendar::turn += 5_minutes;
            survivor.update_body(5_minutes);
        }
    }
    CHECK(17500 - survivor.get_stored_kcal() == Approx(2500).margin(20));
    CHECK(survivor.get_thirst() == 288);
}

/// Eating credits one portion at once; a later body update cannot credit that portion again.
TEST_CASE("calorie_reserve_credits_one_effective_portion", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_mutation(trait_id("DEBUG_LS"));
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    auto expected = 600;
    SECTION("ordinary food") {}
    SECTION("tapeworm halves food energy") {
        survivor.add_effect(tapeworm, 1_days);
        expected = 300;
    }
    SECTION("digestive CBM raises food energy") {
        survivor.add_bionic(bionic_id("bio_digestion"));
        expected = 900;
    }
    eat_meal(survivor);
    CHECK(survivor.get_stored_kcal() == 1000 + expected);
    CHECK(survivor.get_thirst() == 190);
    calendar::turn += 5_minutes;
    survivor.update_body(5_minutes);
    CHECK(survivor.get_stored_kcal() == 1000 + expected);
}

/// Overflow stays out of the reserve; ordinary characters bloat, while EATHEALTH heals from it.
TEST_CASE(
    "calorie_reserve_caps_overflow_and_preserves_eathealth", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    auto uses_eathealth = false;
    SECTION("ordinary overfeeding") {}
    SECTION("EATHEALTH converts only the excess to healing") {
        survivor.set_mutation(trait_id("EATHEALTH"));
        uses_eathealth = true;
    }
    const auto torso = bodypart_id("torso");
    survivor.set_part_hp_cur(torso, survivor.get_part_hp_max(torso) - 25);
    const auto before_hp = survivor.get_part_hp_cur(torso);
    survivor.set_stored_kcal(survivor.max_stored_kcal() - 100);
    survivor.set_thirst(200);
    eat_meal(survivor);
    CHECK(survivor.get_stored_kcal() == survivor.max_stored_kcal());
    CHECK(survivor.has_effect(bloated) == !uses_eathealth);
    CHECK(survivor.get_part_hp_cur(torso) == before_hp + (uses_eathealth ? 10 : 0));
}

/// Vomiting erases the eligibility of a recent meal but does not drain calories from old meals.
TEST_CASE("calorie_reserve_vomiting_uses_recent_meal_once", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    eat_meal(survivor);

    SECTION("at the one-hour boundary") {
        calendar::turn += 1_hours;
        survivor.vomit();
        CHECK(survivor.get_stored_kcal() == 1100);
        CHECK(survivor.has_effect(efftype_id("nausea")));
        survivor.vomit();
        CHECK(survivor.get_stored_kcal() == 1100);
    }
    SECTION("older food is not eligible even if overhydration still triggers vomiting") {
        calendar::turn += 1_hours + 1_turns;
        survivor.set_thirst(-10);
        survivor.vomit();
        CHECK(survivor.get_stored_kcal() == 1600);
        CHECK(survivor.get_thirst() == 0);
    }
    SECTION("loss cannot exceed the remaining energy") {
        survivor.set_stored_kcal(150);
        survivor.vomit();
        CHECK(survivor.get_stored_kcal() == 0);
    }
}

/// Hitting zero uses the existing starvation path; NPCs retain the default needs exemption.
TEST_CASE("calorie_reserve_starves_players_but_not_npcs", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto torso = bodypart_id("torso");
    SECTION("survivor at zero after metabolism") {
        auto& survivor = get_avatar();
        survivor.set_stored_kcal(1);
        calendar::turn += 5_minutes;
        survivor.update_body(5_minutes);
        CHECK(survivor.get_stored_kcal() == 0);
        CHECK(survivor.get_part_hp_cur(torso) == 0);
    }
    SECTION("NPC with insufficient food and water") {
        auto companion = npc{};
        companion.set_stored_kcal(1);
        companion.set_thirst(300);
        companion.set_fatigue(static_cast<int>(fatigue_levels::tired));
        calendar::turn += 1_days;
        companion.update_body(1_days);
        CHECK(companion.get_stored_kcal() == companion.max_stored_kcal());
        CHECK(companion.get_thirst() == static_cast<int>(thirst_levels::hydrated));
        CHECK(companion.get_fatigue() <= fatigue_levels::tired);
    }
}

/// Verify that the remaining nutrient infrastructure still supplies toxin and dietary data.
TEST_CASE("nutrition_retains_toxins_and_dietary_classification", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto survivor = avatar{};
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    auto food = item::spawn("test_nutrition_toxin");
    REQUIRE(food->has_vitamin(vitamin_id("meat_allergen")));
    SECTION("herbivores still cannot eat meat") {
        survivor.set_mutation(trait_id("HERBIVORE"));
        CHECK_FALSE(survivor.eat(*food, true));
        CHECK(survivor.get_stored_kcal() == 1000);
    }
    SECTION("ordinary diners still absorb mutagenic toxins") {
        REQUIRE(survivor.eat(*food, true));
        calendar::turn += 1_hours;
        survivor.update_body(1_hours);
        CHECK(survivor.vitamin_get(toxin) > 250);
        CHECK(survivor.has_effect(efftype_id("toxin_buildup")));
    }
}

/// Load the real definitions to catch retired requirements reappearing.
TEST_CASE("dietary_vitamin_requirements_are_not_loaded", "[data][calorie_reserve]") {
    for (const auto* id : {"vitA", "vitB", "vitC", "calcium", "iron"}) {
        CAPTURE(id);
        CHECK_FALSE(vitamin_id(id).is_valid());
    }
    for (const auto* id :
         {"hypovitA", "hypovitB", "scurvy", "hypocalcemia", "anemia", "hypervitaminosis"}) {
        CAPTURE(id);
        CHECK_FALSE(efftype_id(id).is_valid());
    }
    REQUIRE(itype_id("vitamins").is_valid());
    REQUIRE(itype_id("gummy_vitamins").is_valid());
}

/// Load old calories and compatible counters, then confirm saving cannot apply the old energy
/// twice.
TEST_CASE("calorie_reserve_migrates_pending_meals_once", "[integration][calorie_reserve]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    calendar::turn = time_point::from_turn(10000);
    auto survivor = avatar{};
    survivor.set_stored_kcal(survivor.max_stored_kcal() - 200);
    REQUIRE(survivor.vitamin_mod(toxin, 19, false) == 19);
    auto save = std::ostringstream{};
    auto writer = JsonOut(save);
    survivor.serialize(writer);
    auto saved = save.str();
    auto saved_stream = std::istringstream(saved);
    auto saved_reader = JsonIn(saved_stream);
    auto saved_avatar = saved_reader.get_object();
    saved_avatar.allow_omitted_members();
    auto saved_stomach = saved_avatar.get_object("stomach");
    saved_stomach.allow_omitted_members();
    auto stomach_json = saved_stomach.str();
    const auto closing_brace = stomach_json.rfind('}');
    REQUIRE(closing_brace != std::string::npos);
    stomach_json.resize(closing_brace + 1);
    const auto stomach = saved.find("\"stomach\":");
    REQUIRE(stomach != std::string::npos);
    const auto first = saved.find(stomach_json, stomach);
    REQUIRE(first != std::string::npos);
    saved.replace(first, stomach_json.size(),
                  R"({"vitamins":{"mutant_toxin":500,"vitC":28},"calories":500,"last_ate":10000})");
    auto legacy_stream = std::istringstream(saved);
    auto legacy = JsonIn(legacy_stream);
    survivor.deserialize(legacy);
    CHECK(survivor.get_stored_kcal() == survivor.max_stored_kcal());
    CHECK(survivor.stomach.has_recent_caloric_meal());
    CHECK(survivor.vitamin_get(toxin) == 19);
    CHECK(survivor.vitamin_get(vitamin_id("vitC")) == 0);

    survivor.mod_stored_kcal(-800);
    auto new_save = std::ostringstream{};
    auto new_writer = JsonOut(new_save);
    survivor.serialize(new_writer);
    auto new_stream = std::istringstream(new_save.str());
    auto reader = JsonIn(new_stream);
    survivor.deserialize(reader);
    CHECK(survivor.get_stored_kcal() == survivor.max_stored_kcal() - 800);
    CHECK(survivor.stomach.has_recent_caloric_meal());
    calendar::turn += 1_hours;
    survivor.update_body(1_hours);
    CHECK(survivor.vitamin_get(toxin) > 250);
}
