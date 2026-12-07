#pragma once

#include <string>

class JsonObject;
class mission;
class npc;
class player;
struct dialogue;

namespace cata {

enum class lua_effect_kind { mission, dialogue };

auto load_lua_effect_id(const JsonObject& effect, lua_effect_kind kind) -> std::string;
auto run_lua_mission_effect(
    const std::string& id, mission& job, player& user, npc* giver, bool require_success) -> bool;
void run_lua_dialogue_effect(const std::string& id, const dialogue& context);
void check_lua_effect_can_progress_mission();

} // namespace cata
