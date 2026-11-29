#include "../catch/catch.hpp"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "faction.h"
#include "game.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "type_id.h"

/// Check the manager's three linked jobs and the exact turn-in thresholds for their materials.
TEST_CASE("lumbermill_mission_progression", "[npc][mission][dialogue]") {
    clear_all_state();
    g->faction_manager_ptr->create_if_needed();
    auto& player = get_avatar();
    auto manager = npc();
    manager.load_npc_template(string_id<npc_template>("NPC_lumbermill_merchant"));
    const auto cleanup = on_out_of_scope([&] {
        manager.get_faction()->remove_member(manager.getID());
        clear_all_state();
    });
    REQUIRE(manager.chatbin.missions.size() == 1);
    const auto* quarters = manager.chatbin.missions.front();
    REQUIRE(quarters->get_type().id == mission_type_id("MISSION_LUMBERMILL_SLEEPING_QUARTERS"));
    const auto repair_id = quarters->get_follow_up();
    REQUIRE(repair_id == mission_type_id("MISSION_GET_DRIVEBELTS"));
    const auto* repair = mission::reserve_new(repair_id, manager.getID());
    const auto walls_id = repair->get_follow_up();
    REQUIRE(walls_id == mission_type_id("MISSION_LUMBERMILL_FORTIFY"));
    const auto* walls = mission::reserve_new(walls_id, manager.getID());
    CHECK(walls->get_follow_up().is_null());

    const auto check_delivery = [&](const auto& job, const char* material, int count) {
        CAPTURE(material);
        REQUIRE_FALSE(job.is_complete(manager.getID()));
        for (auto i = 0; i < count - 1; ++i) { player.i_add(item::spawn(material), false); }
        player.invalidate_crafting_inventory();
        CHECK_FALSE(job.is_complete(manager.getID()));
        player.i_add(item::spawn(material), false);
        player.invalidate_crafting_inventory();
        CHECK(job.is_complete(manager.getID()));
    };
    check_delivery(*quarters, "mattress", 6);
    check_delivery(*repair, "drivebelt_makeshift", 3);
    player.i_add(item::spawn("nail", calendar::turn, 4999), false);
    player.invalidate_crafting_inventory();
    CHECK_FALSE(walls->is_complete(manager.getID()));
    player.i_add(item::spawn("nail", calendar::turn, 1), false);
    player.invalidate_crafting_inventory();
    CHECK(walls->is_complete(manager.getID()));
}
