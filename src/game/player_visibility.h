#pragma once

#include "coordinates.h"

/// Check direct sunlight on the live player map under the current weather.
auto is_in_player_map_sunlight(const tripoint_bub_ms& pos) -> bool;

/// Return the game's ambient light level at the given z-level.
auto player_map_light_level(int z) -> unsigned char;

/// Refresh the active player's visibility cache if it is stale.
auto refresh_player_visibility_cache_if_needed() -> void;
