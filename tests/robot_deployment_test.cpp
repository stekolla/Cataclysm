#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "game/creature_iteration.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "map/map.h"
#include "map_helpers.h"
#include "mattack_actors.h"
#include "monexamine.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "state_helpers.h"
#include "type_id.h"

TEST_CASE("robot overrides require an eligible hostile robot in range", "[data][robotics]") {
    npc operator_npc;
    operator_npc.setpos(tripoint_bub_ms::zero());
    auto type = mtype_id("mon_security_android").obj();
    const auto far_away = tripoint_bub_ms(20, 0, 0);
    const auto nearby = tripoint_bub_ms(1, 0, 0);
    auto pos = nearby;
    auto friendly = false;
    auto eligible = false;
    SECTION("eligible robot") { eligible = true; }
    SECTION("allied robot") { friendly = true; }
    SECTION("distant robot") { pos = far_away; }
    SECTION("haywire robot") { type.default_faction = mfaction_str_id("haywire_bot"); }
    monster target(mtype_id("mon_security_android"), pos);
    target.type = &type;
    target.friendly = friendly ? -1 : 0;
    CHECK(iuse::robotcontrol_can_target(&operator_npc, target) == eligible);
}

/// Checks that packing up a damaged pet returns a deployable device without repairing it.
TEST_CASE("recovering_a_deployable_robot_preserves_damage", "[data][robotics]") {
    const auto robot = mtype_id("mon_hub_talon");
    auto active = monster(robot);
    active.friendly = -1;
    active.add_effect(efftype_id("pet"), 1_turns);
    active.set_hp(active.get_hp_max() / 2);

    const auto packed = active.to_item();
    REQUIRE(packed);
    auto redeployed = monster(robot);
    redeployed.init_from_item(*packed);
    CHECK(packed->has_flag(flag_id("SPAWN_FRIENDLY")));
    CHECK(redeployed.get_hp() <= active.get_hp());
    CHECK(redeployed.get_hp() >= active.get_hp() - 1);
}

/// Deploys and fires a real TALON, then recovers it and checks it can only reload the
/// batteries the player picks up again.
TEST_CASE("recovering_and_redeploying_a_robot_does_not_duplicate_ammo", "[integration][robotics]") {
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

/// Scanning a target enables special vision for a player carrying a receiver.
TEST_CASE("recon_scan_grants_special_vision", "[integration][robotics]") {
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
