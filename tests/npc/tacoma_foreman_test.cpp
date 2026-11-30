#include "../../src/map/map.h"
#include "../../src/overmap/overmapbuffer.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "faction.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "type_id.h"

#include <algorithm>
#include <utility>
#include <vector>

/// Take Tacoma's optional lead and check that only the occupied mill completes it.
TEST_CASE("tacoma_lumbermill_discovery", "[npc][mission][dialogue]") {
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto foreman = npc();
    foreman.load_npc_template(string_id<npc_template>("ranch_foreman"));
    const auto cleanup = on_out_of_scope([&] {
        foreman.get_faction()->remove_member(foreman.getID());
        clear_all_state();
    });

    auto d = dialogue();
    d.alpha = &player;
    d.beta = &foreman;
    const auto find_reply = [&](const char* topic) {
        return std::ranges::find_if(d.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == topic;
        });
    };
    const auto foreman_topic = talk_topic("TALK_RANCH_FOREMAN");
    const auto lead_topic = talk_topic("TALK_RANCH_FOREMAN_LUMBERMILL");
    d.gen_responses(foreman_topic);
    CHECK(find_reply("TALK_RANCH_FOREMAN_LUMBERMILL") == d.responses.end());

    auto* planks =
        mission::reserve_new(mission_type_id("MISSION_RANCH_FOREMAN_1"), foreman.getID());
    planks->assign(player);
    d.gen_responses(foreman_topic);
    REQUIRE(find_reply("TALK_RANCH_FOREMAN_LUMBERMILL") != d.responses.end());
    d.gen_responses(lead_topic);
    REQUIRE(find_reply("TALK_NONE") != d.responses.end());
    CHECK(player.get_active_missions().size() == 1);

    const auto pos = player.abs_omt_pos();
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto old_terrain = overmap.ter(pos);
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (auto y = -1; y <= 1; ++y) {
        for (auto x = -1; x <= 1; ++x) {
            const auto tile = pos + point_rel_omt(x, y);
            visibility.emplace_back(tile, overmap.seen(tile));
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(pos, old_terrain);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });
    const auto occupied = oter_id("lumbermill_0_0_ocu_north");
    overmap.ter_set(pos, occupied);
    const auto accept = find_reply("TALK_RANCH_FOREMAN");
    REQUIRE(accept != d.responses.end());
    CHECK(accept->success.apply(d).id == "TALK_RANCH_FOREMAN");

    const auto jobs = player.get_active_missions();
    const auto lead_id = mission_type_id("MISSION_TACOMA_FIND_LUMBERMILL");
    const auto lead = std::ranges::find_if(jobs, [&](const auto* job) {
        return job->get_type().id == lead_id;
    });
    REQUIRE(lead != jobs.end());
    CHECK((*lead)->get_target() == pos);
    CHECK(overmap.seen(pos));

    overmap.ter_set(pos, oter_id("lumbermill_0_0_north"));
    (*lead)->process();
    CHECK((*lead)->in_progress());
    overmap.ter_set(pos, occupied);
    (*lead)->process();
    CHECK_FALSE((*lead)->in_progress());
    CHECK(planks->in_progress());
    d.gen_responses(lead_topic);
    CHECK(find_reply("TALK_RANCH_FOREMAN") == d.responses.end());
}
/// Check the seed delivery against real inventories so loose nails, other seeds, and mixed
/// crops cannot satisfy the foreman's request for 40 units of one staple crop.
TEST_CASE("tacoma_field_seed_delivery", "[npc][mission]") {
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    const auto giver = dialogue_test_helpers::allocate_character_id();
    auto* job = mission::reserve_new(mission_type_id("MISSION_RANCH_FOREMAN_3"), giver);
    job->assign(player);

    const auto give = [&](const char* id, const int quantity) {
        player.i_add(item::spawn(id, calendar::turn, quantity));
        player.invalidate_crafting_inventory();
    };
    give("nail", 2500);
    give("seed_tomato", 40);
    give("seed_corn", 1);
    give("seed_wheat", 39);
    CHECK_FALSE(job->is_complete(giver));
    give("seed_wheat", 1);
    CHECK(job->is_complete(giver));
    CHECK(job->get_follow_up().is_null());
}

/// Check the opening delivery against real inventories: a different kind of kit does not
/// count toward the two matching kits, and no unrelated project is queued afterward.
TEST_CASE("tacoma_clinic_opening_delivery", "[npc][mission][tacoma]") {
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    const auto giver = dialogue_test_helpers::allocate_character_id();
    auto* job = mission::reserve_new(mission_type_id("MISSION_TACOMA_OPEN_CLINIC"), giver);
    job->assign(player);

    player.i_add(item::spawn("1st_aid_ifak"));
    player.i_add(item::spawn("1st_aid"));
    player.invalidate_crafting_inventory();
    CHECK_FALSE(job->is_complete(giver));
    player.i_add(item::spawn("1st_aid_ifak"));
    player.invalidate_crafting_inventory();
    CHECK(job->is_complete(giver));
    CHECK(job->get_follow_up().is_null());
}
