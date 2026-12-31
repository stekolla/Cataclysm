#pragma once

#include <utility>
#if defined(TILES) || defined(_WIN32)

#    include "ui/grid_storage.h"

#    include <array>
#    include <string>
#    include <vector>

namespace catacurses {
class window;

enum base_color : short;
} // namespace catacurses

/**
 * Contains our own curses implementation.
 * Don't use it in the game itself, use only function of @ref catacurses.
 * Functions declared here are *not* defined in ncurses builds.
 */
namespace cata_cursesport {
using base_color = catacurses::base_color;

// a pair of colors[] indexes, foreground and background
struct pairs {
    base_color FG;
    base_color BG;
};

using cursecell = text_cell;
using curseline = text_row;
using WINDOW = grid_storage;

extern std::array<pairs, 100> colorpairs;
void curses_drawwindow(const catacurses::window& win);

} // namespace cata_cursesport

// TODO: move into cata_cursesport
// Used only in SDL mode for clearing windows using rendering
void clear_window_area(const catacurses::window& win);
int projected_window_width();
int projected_window_height();
bool handle_resize(int w, int h);
void resize_term(int cell_w, int cell_h);
int get_scaling_factor();

#endif
