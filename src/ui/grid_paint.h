#pragma once

#include "color.h"

namespace game_ui {
// Grid-only pairs follow the named palette pairs (1–71 in init_colors). Keep both
// palette indices valid for headless consumers and store the treatment separately.
enum class grid_paint : unsigned char { normal = 0, frame = 72, title, heading, section, marker };

inline auto paint_color(grid_paint paint) -> nc_color {
    return nc_color::from_color_pair_index(static_cast<int>(paint));
}
} // namespace game_ui
