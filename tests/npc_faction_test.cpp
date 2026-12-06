#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "faction.h"
#include "npc.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

/// An attack on one NPC also makes other members of its faction hostile.
TEST_CASE("attacking_an_npc_changes_attitude_of_its_faction", "[integration][npc][faction]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& player_character = get_avatar();
    const auto faction_type = faction_id("robofac");
    auto& target = spawn_npc(tripoint_bub_ms{48, 50, 0}, "test_talker");
    auto& peer = spawn_npc(tripoint_bub_ms{49, 50, 0}, "test_talker");
    target.set_fac(faction_type);
    peer.set_fac(faction_type);
    auto* group = target.get_faction();
    REQUIRE(group != nullptr);
    REQUIRE(peer.get_faction() == group);
    const auto restore_likes = restore_on_out_of_scope(group->likes_u);
    const auto restore_respect = restore_on_out_of_scope(group->respects_u);
    group->likes_u = 0;
    group->respects_u = 0;
    REQUIRE_FALSE(target.guaranteed_hostile());
    REQUIRE_FALSE(peer.guaranteed_hostile());

    target.on_attacked(player_character);
    CHECK(peer.guaranteed_hostile());
}
