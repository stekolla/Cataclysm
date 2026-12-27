#pragma once

#include "coordinates.h"

#include <functional>
#include <string_view>

class overmap;

namespace road_network {

auto rural_frontage_patch(unsigned int area_seed, point_om_omt p) -> unsigned int;

struct regional_road_metrics {
    int candidates = 0;
    int routing_attempts = 0;
    int expansions = 0;
    int routes_built = 0;
    int routes_unresolved = 0;
    int crossings_committed = 0;
    int tiles_built = 0;
    int lots_served = 0;
    int travel_saved = 0;
    double milliseconds = 0;
};

inline thread_local std::function<void(const overmap&, std::string_view, regional_road_metrics)>
    observe_regional_roads;

} // namespace road_network
