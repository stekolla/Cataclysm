#pragma once

#include "units.h"

#include <optional>
#include <vector>

class vehicle;
class vpart_info;
class item;

namespace vehicle_work {
// Shared by the simulation and the editor. Includes cargo and passengers.
auto part_mass(const vehicle& veh, int index) -> units::mass;
auto base_mass(const vpart_info& info, const item& base) -> units::mass;

enum class attachment { curtain, belt, battery };
auto dependent_part(const vehicle& veh, int index, attachment type) -> int;

// Changes to fitted equipment, before salvage is dropped or stowed.
// Missing values depend on the actual component chosen at completion.
struct changes {
    std::optional<units::mass> mass;
    units::volume cargo = 0_ml;
    int capacity = 0;
    std::optional<int> charge;
    std::optional<int> condition;
    std::vector<int> removed;
};

auto installation(const vpart_info& info, const item* base) -> changes;
auto removal(const vehicle& veh, int index) -> changes;
} // namespace vehicle_work
