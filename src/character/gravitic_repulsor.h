#pragma once

#include "coordinates.h"

class Creature;

namespace gravitic_repulsor {

/// Displace the selected target away from the origin using ordinary creature collisions.
auto repel_from(Creature& target, const tripoint_bub_ms& origin, int extra_distance = 0) -> void;

} // namespace gravitic_repulsor
