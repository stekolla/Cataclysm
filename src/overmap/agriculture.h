#pragma once

#include "coordinates.h"
#include "cuboid_rectangle.h"

#include <optional>
#include <span>

namespace agriculture {

using parcel = half_open_rectangle<point_om_omt>;

// Available tiles are already screened for terrain suitability and reservations.
auto choose_parcel(
    std::span<const point_om_omt> available, std::span<const point_om_omt> frontage, int budget,
    bool north_south_rows, unsigned int seed) -> std::optional<parcel>;

} // namespace agriculture
