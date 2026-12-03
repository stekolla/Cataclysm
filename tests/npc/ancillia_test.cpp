#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "cata_utility.h"
#include "faction.h"
#include "mission.h"
#include "monster.h"
#include "npc.h"
#include "npctalk.h"
#include "overmap/overmapbuffer.h"

#include <utility>

TEST_CASE("ancillia_follows_until_the_hub_return_is_reported", "[integration][mission]") {
    auto& player = get_avatar();
    auto previous_player = avatar();
    std::swap(player, previous_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, previous_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));

    auto& overmap = get_overmapbuffer(player.get_dimension());
    const auto hub = player.abs_omt_pos();
    const auto tower = hub + tripoint_rel_omt(3, 0, 0);
    const auto old_hub = overmap.ter(hub);
    const auto old_tower = overmap.ter(tower);
    const auto restore_terrain = on_out_of_scope([&] {
        overmap.ter_set(hub, old_hub);
        overmap.ter_set(tower, old_tower);
    });
    overmap.ter_set(hub, oter_str_id("robofachq_surface_entrance_north").id());
    overmap.ter_set(tower, oter_str_id("radio_tower_1_north").id());

    get_faction_manager().create_if_needed();
    const auto auxiliaries = faction_id("robofac_auxiliaries");
    auto* faction = get_faction_manager().get(auxiliaries);
    REQUIRE(faction);
    const auto restore_faction = restore_on_out_of_scope(*faction);
    auto ancillia = make_shared_fast<npc>();
    ancillia->setID(dialogue_test_helpers::allocate_character_id(), true);
    ancillia->set_fac(auxiliaries);
    ancillia->set_faction_ver(2);
    const auto origin = project_remain<coords::sm>(player.abs_pos());
    ancillia->spawn_at_precise(origin.quotient, origin.remainder_tripoint);
    overmap.insert_npc(ancillia);
    const auto remove_npc = on_out_of_scope([&] { overmap.remove_npc(ancillia->getID()); });

    auto* radio =
        mission::reserve_new(mission_type_id("MISSION_ROBOFAC_MERC_1_RADIO"), ancillia->getID());
    ancillia->add_new_mission(radio);
    ancillia->chatbin.mission_selected = radio;
    talk_function::assign_mission(*ancillia);
    CHECK(ancillia->get_attitude() == NPCATT_FOLLOW);
    CHECK_FALSE(ancillia->is_player_ally());
    CHECK_FALSE(radio->is_complete(ancillia->getID()));
    CHECK(ancillia->chatbin.missions.empty());

    auto interference = monster(mtype_id("mon_leech_radio"));
    interference.mission_id = radio->get_id();
    mission::on_creature_death(interference);
    talk_function::report_mission_success(*ancillia, *radio);
    CHECK_FALSE(radio->in_progress());
    talk_function::release_mission(*ancillia, *radio);
    REQUIRE(ancillia->chatbin.missions_assigned.size() == 1);
    auto* return_job = ancillia->chatbin.missions_assigned.front();
    REQUIRE(return_job->mission_id() == mission_type_id("MISSION_ROBOFAC_MERC_1_RETURN_TO_HUB"));
    CHECK(return_job->in_progress());
    CHECK(ancillia->get_attitude() == NPCATT_FOLLOW);

    REQUIRE(return_job->is_complete(ancillia->getID()));
    talk_function::report_mission_success(*ancillia, *return_job);
    CHECK_FALSE(return_job->in_progress());
    CHECK(ancillia->get_attitude() == NPCATT_NULL);
    CHECK_FALSE(ancillia->is_player_ally());
}
