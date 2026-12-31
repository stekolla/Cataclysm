#pragma once

#include "point.h"

#include <array>
#include <memory>

struct grid_storage;
class text_grid;
namespace game_ui {
enum base_color : short;
struct color_pair {
    base_color FG;
    base_color BG;
};
extern std::array<color_pair, 100> color_pairs;
#if defined(TILES)
void present_grid(const std::shared_ptr<grid_storage>& grid);
#endif
} // namespace game_ui

#if defined(TILES)
void clear_window_area(const text_grid& grid);
int projected_window_width();
int projected_window_height();
bool handle_resize(int w, int h);
void resize_term(int cell_w, int cell_h);
int get_scaling_factor();
#endif
