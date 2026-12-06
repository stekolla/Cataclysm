#include "../../src/map/map.h"
#include "../catch/catch.hpp"
#include "../map_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "cata_utility.h"
#include "dialogue.h"
#include "game/creature_iteration.h"
#include "item.h"
#include "itype.h"
#include "iuse_actor.h"
#include "mattack_actors.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "npc.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

/// Checks the production field-work menu without generating sites: control unlocks the three
/// conventional trials, and each hybrid needs a concluded bodyguard assignment and its research.
TEST_CASE("sokolov_robotics_trial_gates", "[data][dialogue][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto sokolov = npc();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &sokolov;
    const auto offer = [&](const std::string& trial) {
        conversation.gen_responses(talk_topic("TALK_HUB_SOKOLOV_RESEARCH"));
        return std::ranges::any_of(conversation.responses, [&](const auto& response) {
            return response.success.next_topic.id == "TALK_HUB_SOKOLOV_" + trial + "_OFFER";
        });
    };

    CHECK(offer("CONTROL"));
    CHECK_FALSE(offer("BODYGUARD"));
    CHECK_FALSE(offer("RECON"));
    CHECK_FALSE(offer("TALON"));
    player.set_value("npctalk_var_dialogue_hub_robotics_control", "complete");
    CHECK_FALSE(offer("CONTROL"));
    CHECK(offer("BODYGUARD"));
    CHECK(offer("RECON"));
    CHECK(offer("TALON"));

    const auto* recon = mission_type::get(mission_type_id("MISSION_HUB_ROBOTICS_RECON"));
    REQUIRE(recon != nullptr);
    auto active_recon = recon->create(character_id());
    player.on_mission_assignment(active_recon);
    CHECK_FALSE(offer("RECON"));
    CHECK(offer("TALON"));

    struct hybrid_gate {
        std::string trial;
        std::string research;
    };
    const auto hybrids = std::array{
        hybrid_gate{.trial = "ASSAULT", .research = "beyond_our_engineering"},
        hybrid_gate{.trial = "REGEN", .research = "indefinite_regeneration"},
        hybrid_gate{.trial = "ELECTRIC", .research = "living_circuit"}};
    for (const auto& hybrid : hybrids) {
        const auto key = "npctalk_var_dialogue_hub_xenoscience_" + hybrid.research;
        player.set_value(key, "complete");
        CHECK_FALSE(offer(hybrid.trial));
        for (const auto* outcome : {"complete", "failed"}) {
            CAPTURE(outcome);
            player.set_value("npctalk_var_dialogue_hub_robotics_bodyguard", outcome);
            CHECK_FALSE(offer("BODYGUARD"));
            for (const auto& candidate : hybrids) {
                CHECK(offer(candidate.trial) == (candidate.trial == hybrid.trial));
            }
        }

        player.remove_value(key);
        player.remove_value("npctalk_var_dialogue_hub_robotics_bodyguard");
    }
}

/// Checks that packing up a damaged pet returns a deployable device without repairing it.
TEST_CASE("hub_bodyguard_recovery_does_not_repair_damage", "[data][hub_01]") {
    auto active = monster(mtype_id("mon_hub_bodyguard"));
    active.friendly = -1;
    active.add_effect(efftype_id("pet"), 1_turns);
    active.set_hp(active.get_hp_max() / 2);

    const auto packed = active.to_item();
    REQUIRE(packed);
    auto redeployed = monster(mtype_id("mon_hub_bodyguard"));
    redeployed.init_from_item(*packed);
    CHECK(packed->has_flag(flag_id("SPAWN_FRIENDLY")));
    CHECK(redeployed.get_hp() <= active.get_hp());
    CHECK(redeployed.get_hp() >= active.get_hp() - 1);
}

/// Deploys and fires a real TALON, then recovers it and checks it can only reload the
/// batteries the player picks up again.
TEST_CASE("hub_laser_talon_preserves_batteries", "[hub_01][robotics]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& player = get_avatar();
    auto& here = get_map();
    const auto origin = tripoint_bub_ms(60, 60, 0);
    player.setpos(map_local_to_abs(here, origin));
    const auto battery = itype_id("hub_talon_cell");
    const auto talon = itype_id("hub_talon");
    auto packed = item::spawn(talon);
    player.i_add(item::spawn(battery, calendar::turn, 2));
    const auto* use = packed->type->get_use("place_monster");
    REQUIRE(use != nullptr);
    const auto* actor = dynamic_cast<const place_monster_iuse*>(use->get_actor_ptr());
    REQUIRE(actor != nullptr);
    auto deploy = *actor;
    deploy.place_randomly = true;
    const auto active_talon = [&]() -> monster* {
        for (auto& candidate : creature_iteration::all_monsters()) {
            if (candidate.type->id == mtype_id("mon_hub_talon")) { return &candidate; }
        }
        return nullptr;
    };

    REQUIRE(deploy.use(player, *packed, false, origin) == 1);
    auto* active = active_talon();
    REQUIRE(active != nullptr);
    REQUIRE(active->friendly == -1);
    REQUIRE(active->has_effect(efftype_id("pet")));
    REQUIRE(active->ammo_count_for_slot(battery) == 2);
    CHECK(player.charges_of(battery) == 0);

    const auto attack = active->type->special_attacks.find("gun");
    REQUIRE(attack != active->type->special_attacks.end());
    const auto* laser = dynamic_cast<const gun_actor*>(attack->second.get());
    REQUIRE(laser != nullptr);
    laser->shoot(*active, active->bub_pos() + tripoint_rel_ms(4, 0, 0), gun_mode_id("DEFAULT"));
    REQUIRE(active->ammo_count_for_slot(battery) == 1);

    const auto recovery = active->bub_pos();
    monexamine::deactivate_pet(*active);
    REQUIRE(active_talon() == nullptr);
    const auto pick_up = [&](const itype_id& id) -> detached_ptr<item> {
        for (auto& dropped : here.i_at(recovery)) {
            if (dropped->typeId() == id) { return here.i_rem(recovery, dropped); }
        }
        return {};
    };
    auto recovered = pick_up(talon);
    REQUIRE(recovered);
    auto remaining = pick_up(battery);
    REQUIRE(remaining);
    CHECK(remaining->charges == 1);
    player.i_add(std::move(remaining));
    REQUIRE(deploy.use(player, *recovered, false, origin) == 1);
    const auto* redeployed = active_talon();
    REQUIRE(redeployed != nullptr);
    CHECK(redeployed->friendly == -1);
    CHECK(redeployed->ammo_count_for_slot(battery) == 1);
}

/// Checks that a deployed recon drone's scan grants target visibility only with a receiver.
TEST_CASE("hub_recon_receiver_reveals_marked_hostiles", "[hub_01][robotics]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& player = get_avatar();
    player.setpos(map_local_to_abs(get_map(), tripoint_bub_ms(60, 60, 0)));
    auto& drone = spawn_test_monster("mon_hub_recon", tripoint_bub_ms(62, 60, 0));
    auto& threat = spawn_test_monster("mon_zombie", tripoint_bub_ms(63, 60, 0));
    drone.friendly = -1;
    threat.anger = 100;
    REQUIRE(drone.sees(threat));

    player.i_add(item::spawn(itype_id("hub_recon_receiver")));
    CHECK(player.sees_with_specials(threat).is_null());
    drone.set_special("PHOTOGRAPH", 0);
    REQUIRE(drone.use_special_attack("PHOTOGRAPH"));
    CHECK(player.sees_with_specials(threat) == enchantment_vision_id("DRONE_CAM"));
}
