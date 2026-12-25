#pragma once

#include "coordinates.h"

#include <functional>
#include <optional>
#include <span>
#include <utility>

class overmap;

namespace road_network {

auto rural_frontage_patch(unsigned int area_seed, point_om_omt p) -> unsigned int;

auto plan_rural_road(
    const overmap& om, std::span<const point_om_omt> sorted_arterial_contacts,
    const std::function<bool(tripoint_om_omt)>& protected_tile, unsigned int seed)
    -> std::optional<std::pair<point_om_omt, point_om_omt>>;

} // namespace road_network
