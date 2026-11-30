#pragma once

#include "coordinates.h"

class Creature;

/// Find a creature in the active game, using the game's normal lookup and rider rules.
/// Supported types are Creature, Character, player, avatar, monster, and npc.
template <typename T = Creature>
auto critter_at(const tripoint_bub_ms& p, bool allow_hallucination = false) -> T*;

template <typename T = Creature>
auto critter_at(const tripoint_abs_ms& p, bool allow_hallucination = false) -> T*;
