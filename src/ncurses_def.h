#pragma once
#if !(defined(TILES) || defined(_WIN32))

#    include "color_loader.h"
#    include "hsv_color.h"

namespace ncurses {

auto color_to_RGB(const nc_color& color) -> RGBColor;

} // namespace ncurses

#endif
