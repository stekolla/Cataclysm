#pragma once

#include "om_direction.h"

#include <optional>
#include <string>
#include <vector>

struct oter_t;

namespace property_access {

enum class mode { pedestrian, vehicular, shared };

struct opening {
    om_direction::type side;
    int first;
    int last;
    mode use;
    bool required = false;
    std::string alternative{};

    auto rotated(om_direction::type rotation) const -> opening;
    auto operator==(const opening&) const -> bool = default;
};

// nullopt means the terrain has not declared its intended exterior access.
auto openings_for(const oter_t& terrain) -> std::optional<std::vector<opening>>;

} // namespace property_access
