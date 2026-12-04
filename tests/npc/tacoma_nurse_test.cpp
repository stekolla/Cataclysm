#include "../../src/overmap/overmapbuffer.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../merchant_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "faction.h"
#include "game/creature_iteration.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "type_id.h"

#include <utility>
#include <vector>

/// Recruit the physician on a loaded clinic tile without a separate ward or workshop delivery.
/// Check the full clinic stock, exact payment, and one physician spawn.
TEST_CASE("tacoma_nurse_projects", "[npc][mission][tacoma]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto& nurse = spawn_npc(player.bub_pos() + point(2, 0), "ranch_nurse_1");
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto clinic = player.abs_omt_pos();
    const auto roof = clinic + tripoint_rel_omt(0, 0, 1);
    const auto previous_clinic = overmap.ter(clinic);
    const auto previous_roof = overmap.ter(roof);
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (auto z = 0; z <= 1; ++z) {
        for (auto y = -1; y <= 1; ++y) {
            for (auto x = -1; x <= 1; ++x) {
                const auto tile = clinic + tripoint_rel_omt(x, y, z);
                visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(clinic, previous_clinic);
        overmap.ter_set(roof, previous_roof);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });
    overmap.ter_set(clinic, oter_id("ranch_camp_50_north"));
    overmap.ter_set(roof, oter_id("ranch_camp_50_z1_north"));

    const auto complete = [&](const char* mission_id, const char* item_id, const int quantity) {
        REQUIRE(nurse.chatbin.missions.size() == 1);
        auto* job = nurse.chatbin.missions.front();
        REQUIRE(job->get_type().id == mission_type_id(mission_id));
        nurse.chatbin.mission_selected = job;
        talk_function::assign_mission(nurse);
        CHECK_FALSE(job->is_complete(nurse.getID()));
        for (auto i = 0; i < quantity; ++i) { player.i_add(item::spawn(item_id)); }
        player.invalidate_crafting_inventory();
        REQUIRE(job->is_complete(nurse.getID()));
        job->wrap_up();
        job->wrap_up();
        CHECK_FALSE(player.has_amount(itype_id(item_id), 1));
        talk_function::clear_mission(nurse);
    };

    const auto bandages = itype_id("bandages");
    const auto merch = itype_id("FMCNote");
    nurse.shop_restock();
    CHECK(commercial_count(nurse, bandages) >= 14);
    CHECK(commercial_count(nurse, itype_id("1st_aid")) >= 1);

    complete("MISSION_TACOMA_RECRUIT_PHYSICIAN", "anesthetic_kit", 1);
    CHECK(player.charges_of(merch) == 24);
    CHECK(nurse.chatbin.missions.empty());
    load_npcs_for_test();
    auto doctors = 0;
    for (auto& resident : creature_iteration::all_npcs()) {
        if (resident.chatbin.first_topic == "TALK_RANCH_DOCTOR") { ++doctors; }
    }
    CHECK(doctors == 1);
}
