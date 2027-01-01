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
---@field monster_ai_functions table<string, function>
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

---@class UiSettingsRow
---@field id string
---@field type "boolean"|"enum"|"number"|"decimal"|"text"|"read_only"|"category"|"action"
---@field label string
---@field description? string
---@field value? boolean|number|string
---@field values? string[]
---@field min? number
---@field max? number
---@field step? number
---@field max_length? integer
---@field expanded? boolean
---@field parent? string
---@field enabled? boolean
---@field enabled_if? string
---@field shortcut? integer

---@class UiSettingsPage
---@field id string
---@field label string
---@field rows UiSettingsRow[]

---@class UiSettingsConfig
---@field title string
---@field rows? UiSettingsRow[]
---@field pages? UiSettingsPage[]

---@class UiSettingsResult
---@field outcome "accepted"|"canceled"|"action"
---@field values? table<string, boolean|number|string>
---@field action? string

---@class UiDetailEntry
---@field id string
---@field label string
---@field detail_title? string
---@field details? string
---@field enabled? boolean
---@field actions? string[]

---@class UiDetailTab
---@field id string
---@field label string
---@field entries UiDetailEntry[]
---@field empty_text? string

---@class UiDetailAction
---@field id string
---@field label string
---@field shortcut? integer

---@class UiDetailConfig
---@field title string
---@field summary? string
---@field entries? UiDetailEntry[]
---@field empty_text? string
---@field tabs? UiDetailTab[]
---@field actions? UiDetailAction[]

---@class UiDetailResult
---@field outcome "action"|"canceled"
---@field action? string
---@field entry? string
---@field tab? string

standard_ui = {}

---@param config UiSettingsConfig
---@return UiSettingsResult
function standard_ui.settings(config) end

---@param config UiDetailConfig
---@return UiDetailResult
function standard_ui.detail_list(config) end
