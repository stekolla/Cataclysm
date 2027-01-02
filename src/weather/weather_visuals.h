#pragma once

#include "coordinates.h"
#include "point.h"

struct SDL_Renderer;

namespace weather_visuals {
// Orthographic map only. Destination, extent and tile dimensions are in renderer pixels.
struct viewport {
    tripoint_bub_ms origin;
    point dest;
    point size;
    point tile;
    bool animate;
};

void draw(SDL_Renderer* renderer, const viewport& view);
} // namespace weather_visuals
