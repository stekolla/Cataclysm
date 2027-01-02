#pragma once

#include "coordinates.h"

class avatar;
class text_grid;

namespace overmap_ui {
void draw_overmap_chunk(
    const text_grid& w_minimap, const avatar& you, const tripoint_abs_omt& global_omt, point start,
    int width, int height);
} // namespace overmap_ui
