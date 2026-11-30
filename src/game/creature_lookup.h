#pragma once

#include "coordinates.h"
#include "memory_fast.h"

class Creature;
class character_id;
class npc;

/// Find an NPC by ID across all dimensions, or return nullptr.
auto find_npc(const character_id& id) -> npc*;

/// Find a creature in the active game, using the game's normal lookup and rider rules.
/// Supported types are Creature, Character, player, avatar, monster, and npc.
template <typename T = Creature>
auto critter_at(const tripoint_bub_ms& p, bool allow_hallucination = false) -> T*;

template <typename T = Creature>
auto critter_at(const tripoint_abs_ms& p, bool allow_hallucination = false) -> T*;

/// Find the avatar or an NPC by character ID, or return nullptr.
/// Supported result types are Creature, Character, player, and npc.
template <typename T = Creature> auto critter_by_id(const character_id& id) -> T*;

/// Recover the shared reference for this exact creature, or return an empty pointer.
/// Supported types are the same as for coordinate lookup.
template <typename T> auto shared_critter_from(const T& critter) -> shared_ptr_fast<T>;
