#pragma once

#include "mapgendata.h"

#include <array>
#include <map>
#include <optional>
#include <string>

struct json_source_location;

// Generate a registered definition on an isolated scratch OMT. The caller owns
// the scratch map and may inspect items, vehicles and traces before discarding it.
namespace mapgen_preview {
struct request {
    std::string id;
    bool nested = false;
    const json_source_location* source = nullptr;
    point_rel_ms grid_origin = point_rel_ms::zero();
    unsigned seed = 1;
    int turns = 0;
    tripoint_abs_omt position = tripoint_abs_omt::zero();
    // Local to the authored orientation. N E S W NE SE SW NW above below.
    std::array<std::string, 10> neighbors{};
    std::map<std::string, std::string> parameters;
    std::string terrain;
    std::string background = "t_floor";
};
// Returns the size of the occupied canvas. Rotation applies to the complete OMT.
auto generate(mapgen_constructor& scratch, const request& input) -> point_rel_ms;
} // namespace mapgen_preview
