#pragma once

#include "coordinates.h"

#include <functional>
#include <span>
#include <string_view>
#include <vector>

class overmap;

namespace road_network {

auto rural_frontage_patch(unsigned int area_seed, point_om_omt p) -> unsigned int;

struct rural_road_site {
    point_om_omt origin;
    point_om_omt entrance;
    std::vector<point_om_omt> surface;
};

struct rural_road_plan {
    std::span<const rural_road_site> sites;
    std::function<bool(int)> pending;
    std::function<bool(int, std::span<const int>, std::span<const point_om_omt>)> fits;
    std::function<void(int)> commit;
};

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
    int settlements_relocated = 0;
    int settlements_omitted = 0;
    double milliseconds = 0;
};

inline thread_local std::function<void(const overmap&, std::string_view, regional_road_metrics)>
    observe_regional_roads;

} // namespace road_network
