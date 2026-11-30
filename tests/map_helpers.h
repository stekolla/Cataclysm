#pragma once
#ifndef CATA_TESTS_MAP_HELPERS_H
#    define CATA_TESTS_MAP_HELPERS_H

#    include "coordinates.h"
#    include "type_id.h"

#    include <string>

class monster;
class time_point;

void wipe_map_terrain();
/// Clear monsters without removing NPCs.
void clear_creatures();
void clear_npcs();
void clear_fields(int zlevel);
void clear_items(int zlevel);
void clear_map();
/// Apply option changes through the active game's production hook.
auto apply_game_option_changes() -> void;
void clear_overmap();
void put_player_underground();
auto move_player_out_of_the_way() -> void;
auto move_player_vertically(int z_change, bool force) -> void;
auto spawn_test_monster(const std::string& monster_type, const tripoint_bub_ms& start) -> monster&;
void clear_vehicles();
void build_test_map(const ter_id& terrain);
void build_water_test_map(const ter_id& surface, const ter_id& mid, const ter_id& bottom);
void set_time(const time_point& time);

#endif // CATA_TESTS_MAP_HELPERS_H
