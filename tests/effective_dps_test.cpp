#include "avatar.h"
#include "catch/catch.hpp"
#include "item.h"
#include "monster.h"
#include "type_id.h"

TEST_CASE("effective damage per second accounts for armor and dodge", "[data][effective][dps]") {
    avatar attacker;
    const auto weapon = item::spawn("test_normal_sword");
    const auto unarmored = monster(mtype_id("debug_mon"));
    const auto baseline = weapon->effective_dps(attacker, unarmored);
    REQUIRE(baseline > 0);

    const auto defense = GENERATE("debug_mon_armored", "debug_mon_agile");
    const auto defended = monster(mtype_id(defense));
    CHECK(weapon->effective_dps(attacker, defended) < baseline);
}
