#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "character_effects.h"
#include "coordinates.h"
#include "effect.h"
#include "enums.h"
#include "json.h"
#include "map/map.h"
#include "morale_types.h"
#include "npc.h"
#include "state_helpers.h"

#include <cmath>
#include <sstream>

static const efftype_id effect_sleep("sleep");

static void update_body_for(Character& dude, time_duration time) {
    constexpr time_point start = time_point::from_turn(0);
    const time_point end = start + time;
    if (end < start) {
        // Just to fix warnings
        return;
    }
    for (time_point now = start; now < end; now += 5_minutes) { dude.update_body(5_minutes); }
}

TEST_CASE("must_sleep_8_hours", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    standard_npc dude("sleeper", tripoint_bub_ms::north_west());
    dude.set_fatigue(0);
    WHEN("The character is active for 16 hours") {
        update_body_for(dude, 16_hours);
        int fatigue_before_sleep = dude.get_fatigue();
        CAPTURE(fatigue_before_sleep);
        AND_WHEN("The character sleeps for 7 hours and 30 minutes") {
            dude.add_effect(effect_sleep, 24_hours);
            update_body_for(dude, 7_hours + 30_minutes);
            THEN("The character is not fully rested") { CHECK(dude.get_fatigue() > 0); }
        }
        AND_WHEN("The character sleeps for 8 hours") {
            dude.add_effect(effect_sleep, 24_hours);
            update_body_for(dude, 8_hours);
            THEN("The character is fully rested") { CHECK(dude.get_fatigue() == 0); }
        }
    }
}

TEST_CASE("actual_fatigue_forces_sleep_despite_temporary_alertness", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_fatigue(999);
    survivor
        .add_effect(efftype_id("temporary_alertness"), 1_hours, bodypart_str_id::NULL_ID(), 672);
    REQUIRE(survivor.get_effective_fatigue() < survivor.get_fatigue());
    survivor.update_needs(1);
    CHECK(survivor.get_fatigue() == 1000);
    CHECK(survivor.has_effect(effect_sleep));
}

TEST_CASE("ordinary_npc_fatigue_stops_at_tired", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto companion = standard_npc("companion", tripoint_bub_ms::north_west());
    companion.set_fatigue(191);
    companion.update_needs(50);
    CHECK(companion.get_fatigue() == 192);
    CHECK_FALSE(companion.has_effect(effect_sleep));
}

TEST_CASE("sleep_comfort_and_melatonin_improve_actual_fatigue_recovery", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    auto recovered = 20;
    SECTION("floor") {}
    SECTION("comfortable bed") {
        get_map().furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
        recovered = 24;
    }
    SECTION("comfortable bed with melatonin") {
        get_map().furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
        survivor.add_effect(efftype_id("melatonin"), 1_hours);
        recovered = 28;
    }
    survivor.set_fatigue(100);
    survivor.fall_asleep();
    survivor.update_needs(10);
    CHECK(survivor.get_fatigue() == 100 - recovered);
}

TEST_CASE(
    "fatigue_focus_caps_use_perception_except_at_extreme_actual_fatigue",
    "[integration][fatigue]") {
    auto survivor = avatar{};
    const auto alertness = efftype_id("temporary_alertness");
    const auto sedation = efftype_id("temporary_sedation");
    survivor.set_fatigue(192);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 100);
    survivor.set_fatigue(384);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 80);
    survivor.add_effect(alertness, 1_hours, bodypart_str_id::NULL_ID(), 36);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 100);
    survivor.set_fatigue(788);
    CHECK(survivor.get_effective_fatigue() == 770);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 40);
    survivor.add_effect(sedation, 1_hours, bodypart_str_id::NULL_ID(), 300);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 40);
    survivor.set_fatigue(1000);
    CHECK(survivor.get_effective_fatigue() == 1300);
    CHECK(character_effects::calc_focus_equilibrium(survivor) == 20);
}

TEST_CASE("fatigue_slows_actions_only_at_effective_exhaustion", "[integration][fatigue]") {
    auto survivor = avatar{};
    const auto speed = [&] {
        survivor.reset_bonuses();
        survivor.reset_stats();
        return survivor.get_speed();
    };
    const auto normal = speed();
    survivor.set_fatigue(575);
    CHECK(speed() == normal);
    survivor.set_fatigue(576);
    CHECK(speed() == std::lround(normal * 0.9));
    survivor.add_effect(efftype_id("temporary_alertness"), 1_hours, bodypart_str_id::NULL_ID(), 36);
    CHECK(speed() == normal);
}

TEST_CASE("rested_survivors_wake_naturally_but_forced_sleep_continues", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    survivor.set_fatigue(1);
    auto forced = false;
    SECTION("ordinary sleep") { survivor.fall_asleep(); }
    SECTION("forced sleep") {
        forced = true;
        survivor.fall_asleep(1_hours);
    }
    survivor.update_needs(6);
    REQUIRE(survivor.get_fatigue() == 0);
    survivor.hardcoded_effects(survivor.get_effect(effect_sleep));
    CHECK(survivor.has_effect(effect_sleep) == forced);
    CHECK_FALSE(survivor.has_effect(efftype_id("well_rested")));
}

TEST_CASE("restorative_sleep_needs_sufficient_comfortable_recovery", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    auto fatigue = 96;
    auto qualifies = false;
    auto expires = false;
    auto& here = get_map();
    SECTION("adequate sleep on the floor") {}
    SECTION("a short nap in a bed") {
        here.furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
        fatigue = 48;
    }
    SECTION("restorative sleep in a bed") {
        here.furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
        qualifies = true;
    }
    SECTION("restorative sleep with a reduced sleep requirement") {
        here.furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
        survivor.toggle_trait(trait_id("WAKEFUL"));
        fatigue = 82;
        qualifies = true;
        expires = true;
    }
    survivor.set_fatigue(fatigue);
    survivor.fall_asleep();
    survivor.update_needs(48);
    REQUIRE(survivor.get_fatigue() == 0);
    survivor.process_effects();
    CHECK_FALSE(survivor.has_effect(effect_sleep));

    const auto rested = efftype_id("well_rested");
    const auto morale = morale_type("morale_well_rested");
    CHECK(survivor.has_effect(rested) == qualifies);
    CHECK(survivor.get_morale(morale) == (qualifies ? 10 : 0));
    if (qualifies) {
        CHECK(survivor.get_effect_dur(rested) >= 12_hours - 1_turns);
        CHECK(survivor.get_effect_dur(rested) <= 12_hours);
    }
    if (expires) {
        survivor.get_effect(rested).set_duration(0_turns);
        survivor.process_effects();
    } else {
        survivor.set_fatigue(384);
    }
    CHECK_FALSE(survivor.has_effect(rested));
    CHECK(survivor.get_morale(morale) == 0);
}

TEST_CASE("restorative_sleep_keeps_credited_recovery_across_save_load", "[integration][fatigue]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& survivor = get_avatar();
    get_map().furn_set(survivor.bub_pos(), furn_str_id("f_bed"));
    survivor.set_fatigue(120);
    survivor.fall_asleep();
    survivor.update_needs(30);
    REQUIRE(survivor.get_fatigue() == 48);
    CHECK_FALSE(survivor.has_effect(efftype_id("well_rested")));
    auto serialized = std::stringstream{};
    auto writer = JsonOut(serialized);
    survivor.serialize(writer);

    auto loaded = avatar{};
    auto reader = JsonIn(serialized);
    loaded.deserialize(reader);
    loaded.setpos(survivor.bub_pos());
    REQUIRE(loaded.has_effect(effect_sleep));
    CHECK_FALSE(loaded.has_effect(efftype_id("well_rested")));
    loaded.update_needs(10);
    loaded.wake_up();
    CHECK(loaded.get_fatigue() == 24);
    CHECK(loaded.has_effect(efftype_id("well_rested")));
}
