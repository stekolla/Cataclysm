#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "effect.h"
#include "flag.h"
#include "item.h"
#include "itype.h"
#include "map/map.h"
#include "morale_types.h"
#include "options_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <cmath>
#include <utility>

/// Advance one day in a batch and in ordinary turns to verify bounded, elapsed-time decay.
TEST_CASE("general_health_is_bounded_and_decays_with_elapsed_time", "[data][health]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto survivor = avatar{};
    survivor.set_healthy(-30.0f);
    CHECK(survivor.get_healthy() == 0.0f);
    survivor.mod_healthy(130.0f);
    CHECK(survivor.get_healthy() == 100.0f);
    survivor.mod_healthy(-30.0f);
    CHECK(survivor.get_healthy() == 100.0f);
    SECTION("batched") {
        calendar::turn += 1_days;
        survivor.update_health(1_days);
    }
    SECTION("ordinary advancement") {
        for (auto elapsed = 0_turns; elapsed < 1_days; elapsed += 1_hours) {
            calendar::turn += 1_hours;
            survivor.update_health(1_hours);
        }
    }
    CHECK(survivor.get_healthy() == Approx(90.0f).margin(0.001f));
    calendar::turn += 10_days;
    survivor.update_health(10_days);
    CHECK(survivor.get_healthy() == 0.0f);
}

/// Use actual healing calculations for an untreated resting and a bandaged body part.
TEST_CASE("general_health_scales_positive_resting_and_medical_recovery", "[data][health]") {
    const auto rate = override_option("PLAYER_HEALING_RATE", "0.001");
    auto survivor = avatar{};
    const auto arm = bodypart_id("arm_l");
    survivor.add_effect(efftype_id("bandaged"), 1_hours, arm.id());
    const auto natural = survivor.healing_rate(1.0f);
    const auto medical = survivor.healing_rate_medicine(1.0f, arm);
    REQUIRE(natural > 0.0f);
    REQUIRE(medical > 0.0f);

    const auto health = 100.0f;
    survivor.set_healthy(health);
    CHECK(survivor.healing_rate(1.0f) == Approx(natural * (1.0f + health / 200.0f)));
    CHECK(survivor.healing_rate_medicine(1.0f, arm) == Approx(medical * (1.0f + health / 200.0f)));
    CHECK(survivor.disease_susceptibility_multiplier() == Approx(1.0 - health / 400.0));
    CHECK(survivor.disease_recovery_multiplier() == Approx(1.0 + health / 400.0));
}

/// Process an actual wound with panacea so the guaranteed cure cannot regress.
TEST_CASE("general_health_preserves_guaranteed_wound_cures", "[data][health]") {
    auto survivor = avatar{};
    survivor.setID(character_id(1)); // Do not log these injuries in the session avatar's memorial.
    const auto arm = bodypart_str_id("arm_l");
    const auto injury = GENERATE(efftype_id("bite"), efftype_id("infected"));
    survivor.set_healthy(100.0f);
    survivor.add_effect(injury, 6_hours, arm);
    survivor.add_effect(efftype_id("panacea"), 1_hours);
    survivor.hardcoded_effects(survivor.get_effect(injury, arm));
    CHECK(survivor.get_effect_dur(injury, arm) == 0_turns);
}

/// The two oral supplements share a cooldown and do not reset or stack it.
TEST_CASE("generic_supplements_share_one_daily_health_gain", "[data][health]") {
    avatar survivor;
    auto vitamins = item::spawn("vitamins");
    auto gummies = item::spawn("gummy_vitamins");
    const auto doses = vitamins->charges;
    survivor.consume_med(*vitamins);
    REQUIRE(vitamins->charges == doses - 1);
    const auto health_after_first_dose = survivor.get_healthy();
    CHECK(health_after_first_dose > 0.0f);
    const auto cooldown = efftype_id("health_supplement_cooldown");
    CHECK(survivor.get_effect_dur(cooldown) == 1_days);
    const auto gummy_doses = gummies->charges;
    survivor.consume_med(*gummies);
    REQUIRE(gummies->charges == gummy_doses - 1);
    CHECK(survivor.get_healthy() == health_after_first_dose);
    CHECK(survivor.get_effect_dur(cooldown) == 1_days);
}

/// Guaranteed exposure stays guaranteed at both health endpoints.
TEST_CASE("foodborne_disease_keeps_guaranteed_exposure_but_recovers_faster", "[data][health]") {
    avatar survivor;
    survivor.setID(character_id(1));
    const auto health = GENERATE(0.0f, 100.0f);
    survivor.set_healthy(health);
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    auto food = item::spawn("test_health_contaminated_meal");
    food->set_flag(flag_NO_INGEST);
    REQUIRE(survivor.eat(*food, true));
    CHECK(survivor.get_effect_dur(efftype_id("foodpoison"))
          == (health == 0.0f ? 60_minutes : 48_minutes));
}

/// Reuse one bonused soup as an ingredient in another and eat the final result.
TEST_CASE("meal_bonus_applies_to_the_final_item_only", "[integration][health]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    auto meat_soup = item::spawn("soup_meat", calendar::turn, 1);
    auto vegetable_soup = item::spawn("soup_veggy", calendar::turn, 1);
    const auto ingredient_kcal = vegetable_soup->get_comestible()->default_nutrition.kcal;
    REQUIRE(ingredient_kcal != survivor.compute_effective_nutrients(*vegetable_soup).kcal);
    const auto& meal = *meat_soup->get_comestible();
    const auto expected_kcal = std::lround(ingredient_kcal * meal.meal_calorie_multiplier);
    meat_soup->recipe_charges = 1;
    meat_soup->add_component(std::move(vegetable_soup));
    REQUIRE(survivor.compute_effective_nutrients(*meat_soup).kcal == expected_kcal);
    const auto health = survivor.get_healthy();
    REQUIRE(survivor.eat(*meat_soup, true));
    CHECK(survivor.get_stored_kcal() == 1000 + expected_kcal);
    CHECK(survivor.get_healthy() == health + meal.healthy);
}

/// Eating beside dining furniture gives a bonus; eating elsewhere is neutral.
TEST_CASE("eating_away_from_a_table_does_not_penalize_morale", "[integration][health]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_stored_kcal(1000);
    survivor.set_thirst(200);
    auto bonus = 0;
    SECTION("without a dining area") {}
    SECTION("beside a table and chair") {
        auto& here = get_map();
        here.furn_set(survivor.bub_pos() + tripoint_east, furn_str_id("f_table"));
        here.furn_set(survivor.bub_pos(), furn_str_id("f_chair"));
        bonus = 1;
    }
    auto food = item::spawn("test_nutrition_meal");
    REQUIRE(survivor.eat(*food, true));
    CHECK(survivor.get_morale(MORALE_ATE_WITH_TABLE) == bonus);
    CHECK(survivor.get_morale(MORALE_ATE_WITHOUT_TABLE) == 0);
}

/// Supply real bionic power to check the Leukocyte Breeder's floor and return to passive decay.
TEST_CASE("leukocyte_breeder_maintains_health_only_while_powered", "[data][health]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    avatar survivor;
    const auto breeder = bionic_id("bio_leukocyte");
    survivor.add_bionic(breeder);
    survivor.set_max_power_level(1_kJ);
    survivor.set_power_level(1_kJ);
    REQUIRE(survivor.activate_bionic(survivor.get_bionic_state(breeder)));
    calendar::turn += 30_minutes;
    survivor.update_health(30_minutes);
    const auto powered_health = survivor.get_healthy();
    CHECK(powered_health > 0.0f);
    survivor.set_power_level(0_J);
    calendar::turn += 30_minutes;
    survivor.update_health(30_minutes);
    CHECK(survivor.get_healthy() < powered_health);
}
