#pragma once

#include "coordinates.h"

#include <functional>
#include <string>
#include <vector>

class overmap;
struct city;
enum class oter_land_use;

namespace citygen {
struct neighborhood;
struct settlement_plan;
enum class layout_stage { districts, streets, complete };
using layout_observer = std::function<
    void(const overmap&, layout_stage, const std::vector<settlement_plan>&,
         const std::vector<neighborhood>&)>;
extern thread_local layout_observer observe_layout;

struct property_placement {
    std::string id;
    oter_land_use role;
    std::string profile;
    tripoint_om_omt origin;
    int rotation;
};
using placement_observer = std::function<void(const overmap&, const city&, property_placement)>;
extern thread_local placement_observer observe_placement;
} // namespace citygen
