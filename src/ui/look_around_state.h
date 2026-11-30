#pragma once

#include "game.h"

#include <string>

auto get_fire_fuel_description(const tripoint_bub_ms& examp) -> std::string;

class game::look_around_state {
public:
    bool active = false;

    auto show(
        game& session, bool show_window, tripoint_bub_ms& center,
        const tripoint_bub_ms& start_point, bool has_first_point, bool select_zone, bool peeking,
        bool is_moving_zone, const tripoint_bub_ms& end_point) -> look_around_result;

    auto print_tile_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_info, int& first_line,
        int last_line, const visibility_variables& cache) -> void;

private:
    auto draw_cursor_at(game& session, const tripoint_bub_ms& lp, const visibility_variables& cache)
        -> void;
    auto print_all_tile_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look,
        const std::string& area_name, int column, int& line, int last_line,
        const visibility_variables& cache) -> void;
    auto print_fields_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look, int column,
        int& line) -> void;
    auto print_terrain_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look,
        const std::string& area_name, int column, int& line) -> void;
    auto print_trap_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look, int column,
        int& line) -> void;
    auto print_creature_info(
        game& session, const Creature* creature, const catacurses::window& w_look, int column,
        int& line, int last_line) -> void;
    static auto print_vehicle_info(
        const vehicle* veh, int veh_part, const catacurses::window& w_look, int column, int& line,
        int last_line) -> void;
    static auto print_visibility_info(
        const catacurses::window& w_look, int column, int& line, visibility_type visibility)
        -> void;
    auto print_items_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look, int column,
        int& line, int last_line) -> void;
    auto print_graffiti_info(
        game& session, const tripoint_bub_ms& lp, const catacurses::window& w_look, int column,
        int& line, int last_line) -> void;
};
