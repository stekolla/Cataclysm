#pragma once
#ifndef CATA_TESTS_PLAYER_HELPERS_H
#    define CATA_TESTS_PLAYER_HELPERS_H

#    include "character_id.h"
#    include "coordinates.h"
#    include "type_id.h"

#    include <string>
#    include <vector>

class npc;
class player;

auto get_remaining_charges(const std::string& tool_id) -> int;
auto player_has_item_of_type(const std::string&) -> bool;
void clear_character(player&, bool debug_storage = true);
void clear_avatar();
void place_player_for_test(const tripoint_bub_ms& destination);
auto reset_light_level_for_test() -> void;
void process_activity(player& dummy);

auto load_npcs_for_test() -> void;
auto reload_npcs_for_test() -> void;
auto load_npc_for_test(character_id id) -> npc*;
auto spawn_npc(const tripoint_bub_ms&, const std::string& npc_class) -> npc&;
void give_and_activate_bionic(player& p, const bionic_id& bioid);

void arm_character(
    player& shooter, const std::string& gun_type, const std::vector<std::string>& mods = {},
    const std::string& ammo_type = "");

#endif // CATA_TESTS_PLAYER_HELPERS_H
