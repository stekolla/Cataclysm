#pragma once

#include "color.h"
#include "type_id.h"

#include <string>
#include <utility>

class vehicle;
struct vehicle_part;

// Resolve state and custom shape for this exact layer of a mount.
auto vehicle_part_sprite(const vehicle_part& part, char& mod) -> vpart_id;
class text_grid;
struct point;

// Shared five-cell vehicle fuel and battery gauge. Capacity can be zero for a damaged store.
void draw_vehicle_gauge(
    const text_grid& win, point pos, nc_color color, int remaining, int capacity);

// Return the formatted description and its row count for the stacked parts display.
auto vehicle_part_description(
    const vehicle& veh, int index, int width, int available_rows, bool contents = false)
    -> std::pair<std::string, int>;
