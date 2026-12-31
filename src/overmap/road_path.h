#pragma once

#include "coordinates.h"
#include "int_id.h"
#include "type_id.h"

#include <functional>
#include <vector>

namespace road_network {
// Read-only traversal. The caller supplies terrain from the plan or live world.
auto find_road_path(
    tripoint_abs_omt source, tripoint_abs_omt destination,
    const std::function<oter_id(tripoint_abs_omt)>& terrain) -> std::vector<tripoint_abs_omt>;
} // namespace road_network
