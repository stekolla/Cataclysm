#pragma once

#include "point.h"

#include <cmath>
#include <optional>

// Drawing uses logical pixels. SDL pointer events arrive in window pixels.
struct map_viewport {
    point origin;
    point size;
    point tile;
    point center_tile;
    int scale;
    bool isometric;

    auto offset_at(point pixel) const -> std::optional<point> {
        if (scale <= 0 || tile.x <= 0 || tile.y <= 0) { return std::nullopt; }
        const point local = pixel - origin * scale;
        const point extent = size * scale;
        if (local.x < 0 || local.y < 0 || local.x >= extent.x || local.y >= extent.y) {
            return std::nullopt;
        }
        const point step = tile * scale;
        if (!isometric) { return point(local.x / step.x, local.y / step.y) - center_tile; }
        // Isometric footprints are half as tall as they are wide, regardless of sprite height.
        const double col = (local.x - extent.x / 2.0) / (step.x / 2.0);
        const double row = (local.y - extent.y / 2.0) / (step.x / 4.0);
        return point(static_cast<int>(std::round((col - row) / 2)),
                     static_cast<int>(std::round((col + row) / 2)));
    }
};
