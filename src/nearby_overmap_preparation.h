#pragma once

#include "coordinates.h"

namespace nearby_overmap_preparation {

// Run at most one bounded planning step per call when near an overmap boundary.
// The callback returns true when it needs no further calls for the area.
void update(const tripoint_abs_omt& player, bool (*prepare)(point_abs_om));

void reset();

} // namespace nearby_overmap_preparation
