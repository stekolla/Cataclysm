#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "effect.h"
#include "options.h"
#include "options_helpers.h"
#include "type_id.h"

#include <algorithm>

TEST_CASE("rest quality scales baseline healing", "[data][heal][baseline]") {
    const auto rate = override_option("PLAYER_HEALING_RATE", "0.001");
    const auto baseline = get_option<float>("PLAYER_HEALING_RATE");
    avatar dummy;

    CHECK(dummy.healing_rate(0.0f) == 0.0f);
    CHECK(dummy.healing_rate(0.5f) == Approx(baseline / 2));
    CHECK(dummy.healing_rate(1.0f) == Approx(baseline));
}

TEST_CASE("traits modify awake and resting healing", "[data][heal][mutation]") {
    const auto rate = override_option("PLAYER_HEALING_RATE", "0.001");
    const auto baseline = get_option<float>("PLAYER_HEALING_RATE");
    avatar dummy;
    const auto regenerating = GENERATE(true, false);
    dummy.toggle_trait(trait_id(regenerating ? "REGEN" : "ROT1"));

    const auto awake = dummy.mutation_value("healing_awake");
    const auto resting = dummy.mutation_value("healing_resting");
    const auto hp_scale = 1.0f + std::min(0.0f, dummy.mutation_value("hp_modifier"));
    REQUIRE((regenerating ? awake > 0.0f : awake < 0.0f));
    CHECK(dummy.healing_rate(0.0f) == Approx(baseline * awake * hp_scale));
    CHECK(dummy.healing_rate(1.0f)
          == Approx(baseline * (1.0f + resting + std::max(0.0f, awake)) * hp_scale));
}

TEST_CASE(
    "medical healing uses body-part treatment and combines effects",
    "[data][heal][bandage][disinfect]") {
    avatar dummy;
    const auto part = GENERATE(bodypart_id("arm_l"), bodypart_id("head"), bodypart_id("torso"));
    const auto bandaged = efftype_id("bandaged");
    const auto disinfected = efftype_id("disinfected");
    const auto expected_rate = [&](const efftype_id& id) {
        const effect& treatment = dummy.get_effect(id, part.id());
        float rate = static_cast<float>(treatment.get_amount("HEAL_RATE")) / to_turns<int>(1_days);
        if (part == bodypart_id("head")) { rate *= treatment.get_amount("HEAL_HEAD") / 100.0f; }
        if (part == bodypart_id("torso")) { rate *= treatment.get_amount("HEAL_TORSO") / 100.0f; }
        REQUIRE(rate > 0.0f);
        return rate;
    };

    CHECK(dummy.healing_rate_medicine(0.0f, part) == 0.0f);
    dummy.add_effect(bandaged, 1_hours, part.id());
    const auto bandage_rate = expected_rate(bandaged);
    CHECK(dummy.healing_rate_medicine(0.0f, part) == Approx(bandage_rate));
    dummy.remove_effect(bandaged, part.id());

    dummy.add_effect(disinfected, 1_hours, part.id());
    const auto disinfectant_rate = expected_rate(disinfected);
    CHECK(dummy.healing_rate_medicine(0.0f, part) == Approx(disinfectant_rate));
    dummy.add_effect(bandaged, 1_hours, part.id());
    CHECK(
        dummy.healing_rate_medicine(1.0f, part) == Approx(4 * (bandage_rate + disinfectant_rate)));
    CHECK(dummy.healing_rate_medicine(1.0f, bodypart_id("arm_r")) == 0.0f);
}
