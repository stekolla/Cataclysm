#include "dialogue_test_helpers.h"

#include "../src/map/map.h"
#include "avatar.h"
#include "catch/catch.hpp"
#include "dialogue.h"
#include "faction.h"
#include "game.h"
#include "game/creature_lookup.h"
#include "game_constants.h"
#include "map_helpers.h"
#include "npc.h"
#include "npctalk.h"
#include "point.h"
#include "type_id.h"

namespace dialogue_test_helpers {

auto create_test_talker(const tripoint_bub_ms& talker_pos) -> npc& {
    const string_id<npc_template> test_talker("test_talker");
    const auto model_id = get_map().place_npc(talker_pos, test_talker, true);
    g->load_npcs();

    auto* model_npc = ::find_npc(model_id);
    REQUIRE(model_npc != nullptr);

    for (const trait_id& tr : model_npc->get_mutations()) { model_npc->unset_mutation(tr); }
    model_npc->set_stored_kcal(model_npc->max_stored_kcal());
    model_npc->set_thirst(0);
    model_npc->set_fatigue(0);
    model_npc->remove_effect(efftype_id("sleep"));
    // An ugly hack to prevent NPC falling asleep during testing due to massive fatigue
    model_npc->set_mutation(trait_id("WEB_WEAVER"));

    return *model_npc;
}

auto prep_test(dialogue& d) -> npc& {
    clear_vehicles();
    auto& player_character = get_avatar();
    REQUIRE_FALSE(player_character.in_vehicle);

    const auto test_origin =
        tripoint_bub_ms(g_half_mapsize_x, g_half_mapsize_y, player_character.abs_pos().z());
    player_character.setpos(test_origin);

    ::get_faction_manager().create_if_needed();

    auto& talker_npc = create_test_talker(player_character.bub_pos() + point(5, 0));

    d.alpha = &player_character;
    d.beta = &talker_npc;

    return talker_npc;
}

auto allocate_character_id() -> character_id { return g->assign_npc_id(); }

void assign_avatar_id() { get_avatar().setID(allocate_character_id(), true); }

void dismiss_player_allies() {
    for (auto* ally : g->allies()) { talk_function::leave(*ally); }
}

} // namespace dialogue_test_helpers
