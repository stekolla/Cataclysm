#pragma once

#include "coordinates.h"

class npc;
struct dialogue;

namespace dialogue_test_helpers {

auto create_test_talker(const tripoint_bub_ms& talker_pos) -> npc&;
auto prep_test(dialogue& d) -> npc&;
void assign_avatar_id();
void dismiss_player_allies();

} // namespace dialogue_test_helpers
