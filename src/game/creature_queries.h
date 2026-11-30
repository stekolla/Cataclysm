#pragma once

#include "memory_fast.h"

#include <functional>
#include <vector>

class Creature;
class npc;

/// Query living creatures or NPCs in the active game.
auto get_creatures_if(const std::function<bool(const Creature&)>& pred) -> std::vector<Creature*>;
auto get_npcs_if(const std::function<bool(const npc&)>& pred) -> std::vector<npc*>;
auto get_npc_allies() -> std::vector<npc*>;

/// Query lockable weak NPC references, including dead NPCs still in the active list.
auto get_npcs_pointers_if(const std::function<bool(const npc&)>& pred)
    -> std::vector<weak_ptr_fast<npc>>;
