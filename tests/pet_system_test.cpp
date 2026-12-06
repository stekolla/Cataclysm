#include "activity_handlers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "map_helpers.h"
#include "memory_fast.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "player_activity.h"
#include "skill.h"
#include "state_helpers.h"
#include "type_id.h"
#include "utils/scoped_rng.h"

#include <cmath>
#include <string>

static const mtype_id mon_dog("mon_dog");
static const efftype_id effect_pet("pet");
static const efftype_id effect_well_fed("well_fed");
static const efftype_id effect_ai_waiting("ai_waiting");
static const activity_id ACT_TRAIN_PET("ACT_TRAIN_PET");

TEST_CASE("pet status requires permanent friendliness and the pet effect", "[data][pet][monster]") {
    auto mon = monster(mon_dog);
    mon.friendly = -1;
    CHECK_FALSE(mon.is_pet());
    mon.add_effect(effect_pet, 1_turns);
    CHECK(mon.is_pet());
    mon.friendly = 1;
    CHECK_FALSE(mon.is_pet());
}

TEST_CASE(
    "making a tracked monster a pet again preserves training", "[integration][pet][monster]") {
    // make_pet updates the faction index of a registered monster.
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& mon = spawn_test_monster(mon_dog.str(), tripoint_bub_ms(10, 10, 0));
    CHECK_FALSE(mon.is_pet());
    mon.make_pet();
    REQUIRE(mon.is_pet());
    mon.training_level = 2;
    mon.make_pet();
    CHECK(mon.is_pet());
    CHECK(mon.training_level == 2);
}

TEST_CASE("pet training applies configured stat modifiers", "[data][pet][monster][training]") {
    auto mon = monster(mon_dog);
    REQUIRE(mon.type->pet_training);
    const auto& modifiers = *mon.type->pet_training;
    const auto hp = mon.get_hp_max();
    const auto melee = mon.get_melee();
    const auto dodge = mon.get_dodge_base();

    mon.training_level = 2;
    CHECK(mon.get_hp_max() == static_cast<int>(hp * std::pow(modifiers.hp, 2)));
    CHECK(mon.get_melee() == Approx(melee * std::pow(modifiers.melee, 2)));
    CHECK(mon.get_dodge_base() == Approx(dodge * std::pow(modifiers.dodge, 2)));
}

TEST_CASE(
    "pet training finishes safely and respects eligibility and progression",
    "[data][pet][monster][training][activity]") {
    auto type = mon_dog.obj();
    REQUIRE(type.pet_training);
    auto& training = *type.pet_training;
    training.skill = skill_id("melee");
    training.min_skill = 1;
    training.max_level = 2;

    auto mon = make_shared_fast<monster>(mon_dog);
    mon->type = &type;
    mon->friendly = -1;
    mon->add_effect(effect_pet, 1_turns);
    mon->add_effect(effect_well_fed, 24_hours);
    mon->add_effect(effect_ai_waiting, 1_hours);
    mon->bonded_character_id = character_id(2);

    avatar trainer;
    trainer.setID(character_id(1));
    player_activity act(ACT_TRAIN_PET);
    act.monsters.push_back(mon);
    act.str_values.push_back(mon->get_name());
    auto expected_level = 0;
    auto eligible = true;
    const auto training_roll = scoped_rng(1);

    SECTION("expired target") { mon.reset(); }
    SECTION("high survival does not substitute for the configured skill") {
        trainer.set_skill_level(skill_id("survival"), 10);
        eligible = false;
    }
    SECTION("an eligible attempt can fail and still spend the session") {
        trainer.set_skill_level(training.skill, training.min_skill);
    }
    SECTION("success advances training") {
        trainer.set_skill_level(training.skill, 10);
        expected_level = 1;
    }
    SECTION("success at the cap does not advance training") {
        trainer.set_skill_level(training.skill, 10);
        mon->training_level = training.max_level;
        expected_level = training.max_level;
    }

    activity_handlers::train_pet_finish(&act, &trainer);
    CHECK(act.is_null());
    if (mon) {
        CHECK(mon->training_level == expected_level);
        CHECK(mon->has_effect(effect_well_fed) == !eligible);
        CHECK(mon->has_effect(effect_ai_waiting) == !eligible);
    }
}

TEST_CASE(
    "pet taming requirements use the configured skill and appear in the description",
    "[data][pet][monster][skill]") {
    auto type = mon_dog.obj();
    auto& requirements = type.petfood;
    requirements.food = {"TEST_TREAT"};
    const auto required_trait = trait_id("ANIMALEMPATH");
    requirements.tamer_traits = {{required_trait}};
    requirements.tame_skill = skill_id("speech");
    requirements.tame_min_skill = 2;

    avatar tamer;
    tamer.set_skill_level(skill_id("survival"), 10);
    CHECK_FALSE(requirements.tame_skill_requirement_met(tamer));
    tamer.set_skill_level(requirements.tame_skill, requirements.tame_min_skill);
    CHECK(requirements.tame_skill_requirement_met(tamer));

    auto mon = monster(mon_dog);
    mon.type = &type;
    mon.monster_flags.insert(MF_IMMOBILE); // The speed comparison needs the session avatar's body.
    const auto description = mon.extended_description();
    CHECK(description.find("test treat") != std::string::npos);
    CHECK(description.find(required_trait->name()) != std::string::npos);
    CHECK(description.find(requirements.tame_skill->name() + ": 2") != std::string::npos);
}
