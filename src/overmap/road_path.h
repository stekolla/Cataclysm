#pragma once

#include "coordinates.h"
#include "int_id.h"
#include "type_id.h"

#include <functional>
#include <vector>

class overmap;

namespace road_network {
// Point-to-point validation during construction, including elevated crossings.
auto has_route(const overmap& area, tripoint_om_omt start, tripoint_om_omt end) -> bool;

// All surface roads in components touching a built, reserved crossing.
auto roads_from_exits(const overmap& area) -> std::vector<point_om_omt>;

// Visit reciprocal surface, ramp and deck links. A vertical transition
// does not consume a horizontal tile of travel.
void visit_neighbors(
    tripoint_abs_omt p, const std::function<oter_id(tripoint_abs_omt)>& terrain,
    const std::function<void(tripoint_abs_omt)>& visit);

// Read-only traversal. The caller supplies terrain from the plan or live world.
auto find_road_path(
    tripoint_abs_omt source, tripoint_abs_omt destination,
    const std::function<oter_id(tripoint_abs_omt)>& terrain) -> std::vector<tripoint_abs_omt>;
} // namespace road_network
