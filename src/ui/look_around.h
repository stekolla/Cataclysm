#pragma once

#include "coordinates.h"

#include <optional>

class game;
struct visibility_variables;

namespace catacurses {
class window;
} // namespace catacurses
using text_grid = catacurses::window;

enum peek_act : int {
    PA_BLIND_THROW
    // obvious future additional value is PA_BLIND_FIRE
};

enum look_around_mode : int {
    LA_MODE_DEFAULT, // -+ FOV Range
    LA_MODE_2D,      // Same layer as origin
    LA_MODE_3D       // 3D, Ignore FOV Setting
};

struct look_around_result {
    std::optional<tripoint_bub_ms> position;
    std::optional<peek_act> peek_action;
};

namespace look_around {

/// Look at nearby terrain.
auto show(game& session, look_around_mode mode = LA_MODE_DEFAULT) -> std::optional<tripoint_bub_ms>;

/// Look at nearby terrain, peek, or select zone points.
/// The cursor starts at start_point, and center controls the viewport.
/// For a zone move, start_point and end_point define the existing zone.
auto show(
    game& session, bool show_window, tripoint_bub_ms& center, const tripoint_bub_ms& start_point,
    bool has_first_point, bool select_zone, bool peeking, bool is_moving_zone = false,
    const tripoint_bub_ms& end_point = tripoint_bub_ms::zero(),
    look_around_mode mode = LA_MODE_DEFAULT) -> look_around_result;

/// Print the active game's tile information for the mouse view.
auto print_tile_info(
    const tripoint_bub_ms& p, const catacurses::window& window, int& line, int last_line,
    const visibility_variables& cache) -> void;

} // namespace look_around
