---@meta

---@class Character

---@class Avatar : Character

---@class MapgenConstructor
---@field get_map_size fun(self: MapgenConstructor): integer

---@class PlayerActivity
---@field name string

---@class LuaActivityFinishParams
---@field user Character
---@field activity PlayerActivity
---@field data table?

-- Runtime tables and callback registries are initialized in src/catalua.cpp.
---@class CataclysmGame
---@field current_mod string
---@field current_mod_path string
---@field mod_runtime table<string, table>
---@field mod_storage table<string, table>
---@field add_hook fun(name: string, callback: function|table)
---@field iuse_functions table<string, function>
---@field itrap_functions table<string, table>
---@field examine_functions table<string, function>
---@field activity_functions table<string, function>
---@field mission_effect_functions table<string, fun(params: { user: Character })>
---@field dialogue_effect_functions table<string, function>
---@field bionic_functions table<string, table>
---@field mutation_functions table<string, table>
---@field mapgen_functions table<string, function>
---@field enchanter_can_use_on table<string, function>
game = {}

-- Partial signatures from src/catalua_bindings_game.cpp.
---@class CataclysmGameApi
---@field rng fun(lo: integer, hi: integer): integer
---@field get_avatar fun(): Avatar
gapi = {}
