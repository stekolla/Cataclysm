#include "activity_handlers.h"
#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "game/creature_lookup.h"
#include "item.h"
#include "map_helpers.h"
#include "memory_fast.h"
#include "monster.h"
#include "mtype.h"
#include "player_activity.h"
#include "point.h"
#include "skill.h"
#include "state_helpers.h"
#include "type_id.h"

#include <cmath>
#include <string>

static const activity_id ACT_TRAIN_PET("ACT_TRAIN_PET");

static const efftype_id effect_ai_waiting("ai_waiting");
static const efftype_id effect_pet("pet");
static const efftype_id effect_well_fed("well_fed");

static const mtype_id mon_dog("mon_dog");

static const skill_id skill_survival("survival");

// A position well away from the player's test location so
// the monster's line-of-sight checks do not interfere with tests.
static const tripoint_bub_ms mon_pos(10, 10, 0);

// -----------------------------------------------------------------------
// make_pet / is_pet
// -----------------------------------------------------------------------

TEST_CASE(
    "is_pet returns true only when both friendly==-1 and effect_pet present",
    "[integration][pet]["
    "monster]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);

    CHECK_FALSE(mon.is_pet());
    mon.friendly = -1;
    REQUIRE_FALSE(mon.has_effect(effect_pet));
    CHECK_FALSE(mon.is_pet());
    mon.friendly = 0;
    mon.make_pet();
    CHECK(mon.friendly == -1);
    REQUIRE(mon.has_effect(effect_pet));
    CHECK(mon.is_pet());
    mon.friendly = 1;
    CHECK_FALSE(mon.is_pet());
}

// -----------------------------------------------------------------------
// effect_well_fed
// -----------------------------------------------------------------------

TEST_CASE("effect_well_fed duration is refreshed on re-add", "[integration][pet][monster]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();

    mon.add_effect(effect_well_fed, 1_hours);
    const time_duration first = mon.get_effect_dur(effect_well_fed);

    mon.add_effect(effect_well_fed, 24_hours);
    const time_duration second = mon.get_effect_dur(effect_well_fed);

    CHECK(second > first);
}

// -----------------------------------------------------------------------
// Training stat scaling
// -----------------------------------------------------------------------

TEST_CASE(
    "pet training stat scaling with training_level", "[integration][pet][monster][training]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();
    REQUIRE(mon.type->pet_training.has_value());

    const int base_hp = mon.type->hp;
    const float base_melee = mon.type->melee_skill;
    const float base_dodge = mon.type->sk_dodge;
    const float hp_mult = mon.type->pet_training->hp;
    const float melee_mult = mon.type->pet_training->melee;
    const float dodge_mult = mon.type->pet_training->dodge;

    SECTION("level 0: stats equal base") {
        mon.training_level = 0;
        CHECK(mon.get_hp_max() == base_hp);
        CHECK(mon.get_melee() == Approx(base_melee));
        CHECK(mon.get_dodge_base() == Approx(base_dodge));
    }

    SECTION("level 2: stats scaled by multiplier^2") {
        mon.training_level = 2;
        CHECK(mon.get_hp_max() == static_cast<int>(base_hp * std::pow(hp_mult, 2)));
        CHECK(mon.get_melee() == Approx(base_melee * std::pow(melee_mult, 2)));
        CHECK(mon.get_dodge_base() == Approx(base_dodge * std::pow(dodge_mult, 2)));
    }
}

// -----------------------------------------------------------------------
// train_pet_finish
// -----------------------------------------------------------------------

TEST_CASE(
    "train_pet_finish with null monster reference does not crash",
    "[integration][pet][monster][training]["
    "activity]") {
    clear_all_state();
    avatar& p = get_avatar();

    player_activity act(ACT_TRAIN_PET);
    // Push an expired (default-constructed, never-assigned) weak_ptr so
    // lock() will return nullptr, exercising the null-guard we added.
    act.monsters.push_back(weak_ptr_fast<monster>{});
    act.str_values.push_back("test_pet");

    // Must not crash and must set the activity to null.
    activity_handlers::train_pet_finish(&act, &p);
    CHECK(act.is_null());
}

TEST_CASE(
    "train_pet_finish increments training_level on success",
    "[integration][pet][monster][training]["
    "activity]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();
    mon.add_effect(effect_well_fed, 24_hours);
    mon.add_effect(effect_ai_waiting, 60_minutes);
    mon.training_level = 0;

    avatar& p = get_avatar();
    move_player_out_of_the_way();
    // Skill 25 guarantees success: 4*25=100 >= rng(0,100) always.
    p.set_skill_level(skill_survival, 25);

    player_activity act(ACT_TRAIN_PET);
    act.monsters.push_back(shared_critter_from(mon));
    act.str_values.push_back(mon.get_name());

    activity_handlers::train_pet_finish(&act, &p);
    CHECK(mon.training_level == 1);
    CHECK_FALSE(mon.has_effect(effect_well_fed));
    CHECK_FALSE(mon.has_effect(effect_ai_waiting));
}

TEST_CASE(
    "train_pet_finish does not exceed max_level",
    "[integration][pet][monster][training][activity]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();
    REQUIRE(mon.type->pet_training.has_value());

    const int max_level = mon.type->pet_training->max_level;
    mon.training_level = max_level;
    mon.add_effect(effect_well_fed, 24_hours);

    avatar& p = get_avatar();
    move_player_out_of_the_way();
    p.set_skill_level(skill_survival, 25);

    player_activity act(ACT_TRAIN_PET);
    act.monsters.push_back(shared_critter_from(mon));
    act.str_values.push_back(mon.get_name());

    activity_handlers::train_pet_finish(&act, &p);
    CHECK(mon.training_level == max_level);
}

TEST_CASE(
    "train_pet_finish with insufficient skill does not increment training_level",
    "[integration][pet]["
    "monster]["
    "training]["
    "activity"
    "]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();
    mon.add_effect(effect_well_fed, 24_hours);
    mon.training_level = 0;

    avatar& p = get_avatar();
    move_player_out_of_the_way();
    REQUIRE(mon.type->pet_training.has_value());
    // Set skill below the minimum required for this pet.
    p.set_skill_level(skill_survival, mon.type->pet_training->min_skill - 1);

    player_activity act(ACT_TRAIN_PET);
    act.monsters.push_back(shared_critter_from(mon));
    act.str_values.push_back(mon.get_name());

    activity_handlers::train_pet_finish(&act, &p);
    // Should return early without touching training_level or well_fed.
    CHECK(mon.training_level == 0);
    CHECK(mon.has_effect(effect_well_fed));
}

TEST_CASE(
    "training_level is preserved after re-feeding (make_pet called again)",
    "[integration][pet][monster]["
    "training]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    mon.make_pet();
    mon.training_level = 2;

    // Simulate re-feeding: make_pet is called again.
    mon.make_pet();

    CHECK(mon.training_level == 2);
    CHECK(mon.is_pet());
}

// -----------------------------------------------------------------------
// Extended description: taming requirements
// -----------------------------------------------------------------------

static const mtype_id mon_bear_cub("mon_bear_cub");
static const mtype_id mon_zombie("mon_zombie");

TEST_CASE(
    "extended description shows taming food and pet armor for a tamable monster",
    "[integration][pet][monster]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);

    const std::string desc = mon.extended_description();
    INFO(desc);
    CHECK(desc.find("<color_yellow>Taming</color> it requires:") != std::string::npos);
    CHECK(desc.find("Food: dog food") != std::string::npos);
    // The training minimum belongs to the training section, not the taming one,
    // and the two blocks are separated by a blank line.
    CHECK(desc.find("<color_yellow>Training</color> it requires:") != std::string::npos);
    CHECK(desc.find("Survival: 3") > desc.find("<color_yellow>Training</color> it requires:"));
    CHECK(desc.find("\n\n<color_yellow>Training</color> it requires:") != std::string::npos);
    CHECK(desc.find("Survival: 3\n\n") != std::string::npos);
    CHECK(desc.find("It can wear pet armor such as ") != std::string::npos);
    CHECK(desc.find("It cannot be tamed.") == std::string::npos);
}

TEST_CASE(
    "extended description shows required traits for a monster with tamer_traits",
    "[integration][pet][monster]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_bear_cub.str(), mon_pos);

    const std::string desc = mon.extended_description();
    INFO(desc);
    CHECK(desc.find("<color_yellow>Taming</color> it requires:") != std::string::npos);
    CHECK(desc.find("Food: dog food") != std::string::npos);
    CHECK(desc.find("Traits: ") != std::string::npos);
    CHECK(desc.find("Animal Empathy") != std::string::npos);
    CHECK(desc.find("Bear") != std::string::npos);
    CHECK(desc.find("Survival: 6") != std::string::npos);
}

TEST_CASE(
    "extended description says the monster cannot be tamed when it has no pet food",
    "[integration][pet][monster]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_zombie.str(), mon_pos);

    const std::string desc = mon.extended_description();
    INFO(desc);
    CHECK(desc.find("It cannot be tamed.") != std::string::npos);
    CHECK(desc.find("It can be tamed with") == std::string::npos);
}

// -----------------------------------------------------------------------
// Configurable taming / training skills
// -----------------------------------------------------------------------

static const skill_id skill_melee("melee");
static const skill_id skill_speech("speech");

TEST_CASE("configurable pet tame and training skills", "[integration][pet][monster][skill]") {
    clear_all_state();
    monster& mon = spawn_test_monster(mon_dog.str(), mon_pos);
    avatar& p = get_avatar();
    move_player_out_of_the_way();
    REQUIRE(mon.type->pet_training.has_value());

    // Local copy of the type so the shared monster data is not mutated.
    // static so the pointer outlives the creature tracker cleanup; re-copied
    // from the fresh monster type in each section that uses it.
    static mtype custom_type = *mon.type;

    SECTION("defaults are survival with no tame skill requirement") {
        CHECK(mon.type->petfood.tame_skill == skill_survival);
        CHECK(mon.type->petfood.tame_min_skill == 0);
        CHECK(mon.type->pet_training->skill == skill_survival);
        // No minimum level means any character meets the taming skill requirement.
        p.set_skill_level(skill_survival, 0);
        CHECK(mon.type->petfood.tame_skill_requirement_met(p));
    }

    SECTION("tame requirement gates on the configured skill and level") {
        custom_type = *mon.type;
        custom_type.petfood.tame_skill = skill_speech;
        custom_type.petfood.tame_min_skill = 2;
        p.set_skill_level(skill_speech, 0);
        p.set_skill_level(skill_survival, 10);
        CHECK_FALSE(custom_type.petfood.tame_skill_requirement_met(p));
        p.set_skill_level(skill_speech, 2);
        CHECK(custom_type.petfood.tame_skill_requirement_met(p));
    }

    SECTION("extended description reflects custom tame and training skills") {
        custom_type = *mon.type;
        custom_type.petfood.tame_skill = skill_speech;
        custom_type.petfood.tame_min_skill = 2;
        custom_type.pet_training->skill = skill_melee;
        mon.type = &custom_type;

        const std::string desc = mon.extended_description();
        INFO(desc);
        // Tame skill requirement sits in the taming section, training skill in its own.
        CHECK(desc.find("Speaking: 2") != std::string::npos);
        CHECK(desc.find("Speaking: 2") < desc.find("<color_yellow>Training</color> it requires:"));
        CHECK(desc.find("Melee: 3") > desc.find("<color_yellow>Training</color> it requires:"));
        CHECK(desc.find("Survival:") == std::string::npos);
    }

    SECTION("extended description separates the blocks and omits tame skill by default") {
        const std::string desc = mon.extended_description();
        INFO(desc);
        // Dog has no tame_min_skill, so only the training requirement is listed,
        // under its own heading and separated by blank lines.
        CHECK(desc.find("Survival: 3") > desc.find("<color_yellow>Training</color> it requires:"));
        CHECK(desc.find("\n\n<color_yellow>Training</color> it requires:") != std::string::npos);
        CHECK(desc.find("Survival: 3\n\n") != std::string::npos);
        CHECK(desc.find("Skill:") == std::string::npos);
    }

    SECTION("train_pet_finish gates on the training skill, not survival") {
        mon.make_pet();
        mon.add_effect(effect_well_fed, 24_hours);
        mon.training_level = 0;
        custom_type = *mon.type;
        custom_type.pet_training->skill = skill_melee;
        mon.type = &custom_type;

        // High survival but melee below the minimum: training must fail.
        p.set_skill_level(skill_survival, 25);
        p.set_skill_level(skill_melee, mon.type->pet_training->min_skill - 1);

        player_activity act(ACT_TRAIN_PET);
        act.monsters.push_back(shared_critter_from(mon));
        act.str_values.push_back(mon.get_name());

        activity_handlers::train_pet_finish(&act, &p);
        CHECK(mon.training_level == 0);
        CHECK(mon.has_effect(effect_well_fed));
    }

    SECTION("train_pet_finish succeeds with the training skill even at zero survival") {
        mon.make_pet();
        mon.add_effect(effect_well_fed, 24_hours);
        mon.training_level = 0;
        custom_type = *mon.type;
        custom_type.pet_training->skill = skill_melee;
        mon.type = &custom_type;

        // Survival 0, but melee 25 guarantees success: 10*25=250 >= rng(0,100).
        p.set_skill_level(skill_survival, 0);
        p.set_skill_level(skill_melee, 25);

        player_activity act(ACT_TRAIN_PET);
        act.monsters.push_back(shared_critter_from(mon));
        act.str_values.push_back(mon.get_name());

        activity_handlers::train_pet_finish(&act, &p);
        CHECK(mon.training_level == 1);
    }
}
