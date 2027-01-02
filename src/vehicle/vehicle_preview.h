#pragma once

#include "coordinates.h"

#include <string>
#include <vector>

class vehicle;
class vpart_info;

enum class vehicle_view { inspect, exterior, interior, structure, damage };

struct vehicle_preview_cell {
    tripoint_mnt_veh mount;
    int index;
    const vpart_info* candidate = nullptr;
};

// The editor supplies a live selection. Drawing never edits the vehicle.
struct vehicle_preview {
    const vehicle& veh;
    tripoint_mnt_veh center;
    int selected = -1;
    const vpart_info* candidate = nullptr;
    vehicle_view view = vehicle_view::inspect;
    bool obstructed = false;

    auto cells() const -> std::vector<vehicle_preview_cell>;
    auto title() const -> std::string;
};
