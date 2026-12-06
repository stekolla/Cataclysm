#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "character.h"
#include "item.h"
#include "type_id.h"

#include <string_view>

TEST_CASE("non-comestibles are not edible", "[data][can_eat][edible_rating]") {
    avatar eater;
    const auto result = eater.can_eat(*item::spawn("rag"));
    CHECK_FALSE(result.success());
    CHECK(result.value() == edible_rating::inedible);
}

TEST_CASE("underwater consumption requires an enabling trait", "[data][can_eat][edible_rating]") {
    avatar eater;
    const auto food = item::spawn("sushi_fishroll");
    eater.set_underwater(true);
    CHECK_FALSE(eater.can_eat(*food).success());
    eater.toggle_trait(trait_id("WATERSLEEP"));
    CHECK(eater.can_eat(*food).success());
}

TEST_CASE(
    "restricted food is edible with a matching animal diet", "[data][can_eat][edible_rating]") {
    avatar eater;
    const auto food = item::spawn("birdfood");
    CHECK_FALSE(eater.can_eat(*food).success());
    eater.toggle_trait(trait_id("THRESH_BIRD"));
    CHECK(eater.can_eat(*food).success());
}

TEST_CASE("dietary mutations reject prohibited foods", "[data][can_eat][edible_rating]") {
    avatar eater;
    const auto [diet, food] = GENERATE(table<const char*, const char*>({
        {"HERBIVORE", "meat_cooked"},
        {"CARNIVORE", "veggy"},
        {"M_DEPENDENT", "pine_nuts"},
    }));
    CAPTURE(diet, food);
    const auto meal = item::spawn(food);
    REQUIRE(eater.can_eat(*meal).success());
    eater.toggle_trait(trait_id(diet));
    CHECK(eater.can_eat(*meal).value() == edible_rating::inedible_mutation);
    if (std::string_view(diet) == "M_DEPENDENT") {
        CHECK(eater.can_eat(*item::spawn("marloss_berry")).success());
    }
}

TEST_CASE(
    "a proboscis permits drinks and medicine but not chewing", "[data][can_eat][edible_rating]") {
    avatar eater;
    eater.toggle_trait(trait_id("PROBOSCIS"));
    CHECK(eater.can_eat(*item::spawn("jihelucake")).value() == edible_rating::inedible_mutation);
    CHECK(eater.can_eat(*item::spawn("soup_veggy")).value() == edible_rating::inedible_mutation);
    CHECK(eater.can_eat(*item::spawn("broth")).success());
    CHECK(eater.can_eat(*item::spawn("aspirin")).success());
}

TEST_CASE(
    "allergy and nausea deter eating without making food inedible",
    "[data][will_eat][edible_rating]") {
    avatar eater;
    eater.set_stored_kcal(100);
    const auto food = item::spawn("apple");
    auto rating = edible_rating::edible;
    SECTION("allergy") {
        eater.toggle_trait(trait_id("ANTIFRUIT"));
        rating = edible_rating::allergy;
    }
    SECTION("nausea") {
        eater.add_effect(efftype_id("nausea"), 10_minutes);
        rating = edible_rating::nausea;
    }
    CHECK(eater.can_eat(*food).success());
    CHECK(eater.will_eat(*food, false).value() == rating);
}

TEST_CASE("spoilage warnings account for diet", "[data][will_eat][edible_rating][rotten]") {
    avatar eater;
    eater.set_stored_kcal(100);
    auto food = item::spawn("jihelucake");
    food->set_relative_rot(1.01);
    REQUIRE(food->rotten());
    CHECK(eater.can_eat(*food).success());
    CHECK(eater.will_eat(*food, false).value() == edible_rating::rotten);

    SECTION("spoiled food is acceptable to saprovores") {
        eater.toggle_trait(trait_id("SAPROVORE"));
        CHECK(eater.will_eat(*food, false).success());
    }
    SECTION("slightly spoiled food is not rotten enough for saprophages") {
        eater.toggle_trait(trait_id("SAPROPHAGE"));
        CHECK(eater.will_eat(*food, false).value() == edible_rating::allergy_weak);
    }
}

TEST_CASE("cannibalism warning depends on the eater", "[data][will_eat][edible_rating][cannibal]") {
    avatar eater;
    eater.set_stored_kcal(100);
    const auto food = item::spawn("human_flesh");
    REQUIRE(eater.can_eat(*food).success());
    CHECK(eater.will_eat(*food, false).value() == edible_rating::cannibalism);
    eater.toggle_trait(trait_id("CANNIBAL"));
    CHECK(eater.will_eat(*food, false).success());
}
