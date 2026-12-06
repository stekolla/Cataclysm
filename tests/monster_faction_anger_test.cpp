#include "avatar.h"
#include "bodypart.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "map_helpers.h"
#include "monfaction.h"
#include "monster.h"
#include "npc.h"
#include "point.h"
#include "state_helpers.h"
#include "type_id.h"

TEST_CASE("monster attitude follows local faction relations", "[data][monster][faction][npc]") {
    auto turret = monster(mtype_id("mon_robofac_turret_light"));
    auto guard = npc();
    guard.set_fac(faction_id("robofac"));
    CHECK(turret.attitude(&guard) == MATT_FRIEND);

    const auto [faction, other, expected] = GENERATE(table<const char*, const char*, Attitude>({
        {"robofac", "robofac", Attitude::A_FRIENDLY},
        {"mech_bot", "player", Attitude::A_NEUTRAL},
        {"insect", "zombie", Attitude::A_HOSTILE},
    }));
    turret.faction = mfaction_id(faction);
    turret.friendly = 0;
    turret.anger = 0;
    turret.morale = 0;
    CHECK(turret.generic_npc_attitude_to(mfaction_id(other)) == expected);
}

TEST_CASE("damage records anger for the attacker faction only", "[data][monster][faction][anger]") {
    auto defender = monster(mtype_id("mon_tankbot"));
    auto attacker = monster(mtype_id("mon_zombie"));
    avatar bystander;
    defender.friendly = 0;
    defender.anger = 0;
    const auto before = defender.attitude(&bystander);
    REQUIRE(defender.get_faction_anger(attacker.faction) == 0);

    defender.apply_damage(&attacker, bodypart_id("torso"), 30);
    CHECK(defender.get_faction_anger(attacker.faction) > 0);
    CHECK(defender.attitude_to(attacker) == Attitude::A_HOSTILE);
    CHECK(defender.get_faction_anger(mfaction_id("player")) == 0);
    CHECK(defender.attitude(&bystander) == before);
    CHECK(defender.anger == 0);
}

TEST_CASE(
    "visible allies remember the faction that attacked a friend",
    "[integration][monster][faction][anger]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& defender = spawn_test_monster("mon_tankbot", tripoint_bub_ms(5, 5, 0));
    auto& witness = spawn_test_monster("mon_tankbot", tripoint_bub_ms(6, 5, 0));
    auto& attacker = spawn_test_monster("mon_zombie", tripoint_bub_ms(7, 5, 0));
    defender.friendly = 0;
    witness.friendly = 0;
    witness.anger = 0;
    REQUIRE(witness.sees(defender));

    defender.on_hit(&attacker, bodypart_id("torso"), nullptr, false);

    CHECK(witness.get_faction_anger(attacker.faction) > 0);
    CHECK(witness.get_faction_anger(mfaction_id("player")) == 0);
    CHECK(witness.anger == 0);
}

TEST_CASE("attacking an NPC alerts allied monsters", "[integration][monster][faction][npc]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& turret = spawn_test_monster("mon_robofac_turret_light", tripoint_bub_ms(5, 5, 0));
    turret.faction = mfaction_id("robofac_authorized");
    turret.friendly = 0;
    auto guard = npc();
    guard.set_fake(true);
    guard.set_fac(faction_id("robofac_auxiliaries"));
    guard.set_attitude(NPCATT_NULL);
    guard.setpos(tripoint_bub_ms(6, 5, 0));

    auto& attacker = get_avatar();
    REQUIRE(turret.attitude(&attacker) != MATT_ATTACK);
    guard.on_attacked(attacker);
    CHECK(turret.get_faction_anger(mfaction_id("player")) > 0);
    CHECK(turret.attitude(&attacker) == MATT_ATTACK);
}
