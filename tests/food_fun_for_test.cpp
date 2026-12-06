#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "flag.h"
#include "item.h"
#include "itype.h"
#include "morale_types.h"
#include "player_helpers.h"
#include "type_id.h"
#include "units.h"

TEST_CASE("food enjoyment accounts for spoilage and diet", "[data][fun_for][rotten]") {
    avatar eater;
    auto food = item::spawn("almond_milk");
    food->set_relative_rot(1.5);
    REQUIRE(food->rotten());
    CHECK(eater.fun_for(*food).first < 0);
    eater.toggle_trait(trait_id("SAPROPHAGE"));
    CHECK(eater.fun_for(*food).first > 0);
}

TEST_CASE("matching an animal diet changes the enjoyment of its food", "[data][fun_for][food]") {
    avatar eater;
    auto food = item::spawn("catfood");
    CHECK(eater.fun_for(*food).first < 0);
    eater.toggle_trait(trait_id("THRESH_FELINE"));
    CHECK(eater.fun_for(*food).first > 0);
    food->set_relative_rot(1.5);
    CHECK(eater.fun_for(*food).first < 0);
}

TEST_CASE("gourmand changes both positive and negative enjoyment", "[data][fun_for][gourmand]") {
    avatar eater;
    auto food = item::spawn("toastem");
    const auto fun = GENERATE(-10, 10);
    food->set_var("comestible_fun", static_cast<double>(fun));
    REQUIRE(eater.fun_for(*food).first == fun);
    eater.toggle_trait(trait_id("GOURMAND"));
    CHECK(eater.fun_for(*food).first > fun);
}

TEST_CASE(
    "repeated meals accumulate the configured monotony penalty", "[data][fun_for][monotony]") {
    avatar eater;
    eater.set_stored_kcal(100);
    eater.set_thirst(200);
    auto food = item::spawn("test_nutrition_meal", calendar::turn, 3);
    food->set_flag(flag_NO_INGEST); // Dining morale is unrelated to consumption history.
    food->set_var("comestible_fun", 20.0);
    const auto base = food->get_comestible_fun();
    const auto penalty = food->get_comestible()->monotony_penalty;
    REQUIRE(penalty > 0);
    REQUIRE(base > 2 * penalty);
    CHECK(eater.fun_for(*food).first == base);
    REQUIRE(eater.eat(*food, true));
    CHECK(eater.fun_for(*food).first == base - penalty);
    REQUIRE(eater.eat(*food, true));
    CHECK(eater.fun_for(*food).first == base - 2 * penalty);
}

TEST_CASE("powered taste blocking prevents bad food morale", "[data][fun_for][bionic]") {
    avatar eater;
    auto food = item::spawn("garlic");
    food->set_flag(flag_NO_INGEST);
    const auto bad_fun = food->get_comestible_fun();
    REQUIRE(bad_fun < 0);
    const auto taste_blocker = bionic_id("bio_taste_blocker");
    eater.set_max_power_level(1000_kJ);
    give_and_activate_bionic(eater, taste_blocker);
    REQUIRE(eater.has_active_bionic(taste_blocker));

    const auto powered = GENERATE(false, true);
    eater.set_power_level(powered ? units::from_kilojoule(1 - bad_fun) : 0_kJ);
    REQUIRE(eater.eat(*food, true));
    CHECK(eater.get_morale(MORALE_FOOD_BAD) == (powered ? 0 : bad_fun));
}
