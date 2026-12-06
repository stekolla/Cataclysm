#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "item.h"
#include "map_helpers.h"
#include "monster.h"
#include "mtype.h"
#include "point.h"
#include "state_helpers.h"
#include "type_id.h"

TEST_CASE(
    "character base hit and dodge use dexterity and dodge skill", "[data][melee][hit][dodge]") {
    avatar defender;
    defender.dex_max = 5;
    defender.set_skill_level(skill_id("dodge"), 3);
    CHECK(defender.get_hit_base() == 1.25f);
    CHECK(defender.get_dodge_base() == defender.get_hit_base() + 3);
}

TEST_CASE("monster base hit and dodge use its definition", "[data][monster][melee][hit][dodge]") {
    const auto monster_type = mtype_id("mon_zombie_smoker");
    monster defender(monster_type);
    CHECK(defender.get_hit_base() == monster_type->melee_skill);
    CHECK(defender.get_dodge_base() == monster_type->sk_dodge);
}

TEST_CASE("monster dodge accounts for disabling effects", "[data][monster][melee][dodge][effect]") {
    monster defender(mtype_id("mon_zombie_smoker"));
    const auto base = defender.get_dodge_base();
    REQUIRE(base > 0.0f);
    const auto [effect, fraction] = GENERATE(table<const char*, float>({
        {"downed", 0.0f},
        {"beartrap", 0.5f},
        {"bouldering", 0.25f},
    }));
    defender.add_effect(efftype_id(effect), 1_hours, bodypart_str_id::NULL_ID(), 1, true, true);
    CHECK(defender.get_dodge() == base * fraction);
}

TEST_CASE(
    "character dodge accounts for stamina and other active modifiers",
    "[data][player][melee][dodge]") {
    avatar defender;
    defender.set_skill_level(skill_id("dodge"), 4);
    defender.set_stamina(defender.get_stamina_max());
    defender.dodges_left = 1;
    const auto base = defender.get_dodge_base();
    REQUIRE(defender.get_dodge() == base);
    SECTION("using the first dodge penalizes the next one") {
        defender.on_dodge(nullptr, 0);
        CHECK(defender.get_dodge() < base);
    }
    SECTION("low stamina impairs dodge and depletion prevents it") {
        defender.set_stamina(defender.get_stamina_max() / 4);
        CHECK(defender.get_dodge() == Approx(base / 2).margin(0.01));
        defender.set_stamina(0);
        CHECK(defender.get_dodge() == 0.0f);
    }
    SECTION("disabling effects") {
        const auto [effect, fraction] = GENERATE(table<const char*, float>({
            {"sleep", 0.0f},
            {"beartrap", 0.5f},
            {"bouldering", 0.25f},
        }));
        defender.add_effect(efftype_id(effect), 1_hours, bodypart_str_id::NULL_ID(), 1, true, true);
        CHECK(defender.get_dodge() == base * fraction);
    }
    SECTION("skates hinder dodge less with training") {
        defender.wear_item(item::spawn("rollerskates"), false);
        const auto untrained = defender.get_dodge();
        CHECK(untrained < base);
        defender.toggle_trait(trait_id("PROF_SKATER"));
        CHECK(defender.get_dodge() > untrained);
        CHECK(defender.get_dodge() < base);
    }
}

TEST_CASE(
    "nearby grabbing monsters stack a dodge penalty", "[integration][player][melee][dodge][grab]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& defender = get_avatar();
    defender.dodges_left = 1;
    const auto base = defender.get_dodge();
    REQUIRE(base > 0.0f);

    defender.add_effect(efftype_id("grabbed"), 1_minutes);
    auto& first = spawn_test_monster("debug_mon", defender.bub_pos() + tripoint_north);
    auto& second = spawn_test_monster("debug_mon", defender.bub_pos() + tripoint_east);
    first.add_effect(efftype_id("grabbing"), 1_minutes);
    const auto once = defender.get_dodge();
    CHECK(once < base);
    second.add_effect(efftype_id("grabbing"), 1_minutes);
    CHECK(defender.get_dodge() < once);
}
