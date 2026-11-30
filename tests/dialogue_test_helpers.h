#pragma once

#include "character_id.h"
#include "coordinates.h"

class npc;
struct dialogue;

namespace dialogue_test_helpers {

auto create_test_talker(const tripoint_bub_ms& talker_pos) -> npc&;
auto prep_test(dialogue& d) -> npc&;
auto allocate_character_id() -> character_id;
void assign_avatar_id();
void dismiss_player_allies();

} // namespace dialogue_test_helpers
