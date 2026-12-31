#pragma once

#include "coordinates.h"
#include "type_id.h"

#include <optional>
#include <string>
#include <vector>

class JsonIn;
class JsonOut;
class overmap;

namespace mission_plan {
inline constexpr int ordinary_search_range = 360;

void reset();
void prepare();
auto fallback_areas() -> std::vector<point_abs_om>;
auto reserve_missing(overmap& area, unsigned int world_seed) -> bool;
auto covered() -> bool;
auto missing() -> std::vector<std::string>;
auto quest_target(const mission_type_id& quest, tripoint_abs_omt origin)
    -> std::optional<tripoint_abs_omt>;
void serialize(JsonOut& out);
void deserialize(JsonIn& in);
} // namespace mission_plan
