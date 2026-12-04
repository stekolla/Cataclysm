local M = {}

local ui = require("lib.ui")

---@return MonsterFactionIntId
local get_robofac_authorized_monster_faction = function() return MonsterFactionId.new("robofac_authorized"):int_id() end
local legacy_light_turret = "mon_turret_light"
local hub01_turret = "mon_robofac_turret_light"
local hub01_turret_id = MonsterTypeId.new(hub01_turret)
local hub01_clearance = "npctalk_var_hub01_security_clearance"
local legacy_clearance = "npctalk_var_dialogue_intercom_completed_robofac_intercom_3"
local hub01_special = "hub_01"
local nearby_hub01_scan_radius_omt = 4

---@class RobofacElevatorTryUseParams
---@field player Avatar?
---@field pos TripointBubMs

---@class RobofacMonsterParams
---@field monster Monster?

---@class NearbyOmtCreatureQuery
---@field center TripointAbsOmt
---@field radius integer
---@field ignore_z boolean?

---@param ch Character?
---@return boolean
local has_hub01_clearance = function(ch)
  return ch ~= nil and (ch:get_value(hub01_clearance) == "yes" or ch:get_value(legacy_clearance) == "yes")
end

---@param ch Character?
M.migrate_hub01_clearance = function(ch)
  if ch ~= nil and ch:get_value(legacy_clearance) == "yes" then ch:set_value(hub01_clearance, "yes") end
end

---@param omt_pos TripointAbsOmt
---@return boolean
local is_in_hub01 = function(omt_pos)
  local special = overmapbuffer.special_at(omt_pos)
  if special ~= nil then return special == hub01_special end
  -- Older worlds may not record the special that placed these tiles.
  return overmapbuffer.check_ot("robofachq", OtMatchType.PREFIX, omt_pos)
end

---@param params RobofacElevatorTryUseParams
---@return boolean?
M.on_elevator_try_use = function(params)
  local player = params.player
  if not player then return true end

  if not is_in_hub01(gapi.bub_to_abs(params.pos):to_omt()) then return true end
  if has_hub01_clearance(player) then return true end

  ui.popup(locale.gettext('The control panels\' screen flashes before displaying "UNAUTHORIZED" in bold red letters.'))
  return false
end

---@param params RobofacMonsterParams
---@return boolean?
M.authorize_hub01_turret = function(params)
  local monster = params.monster
  if not monster then return true end
  local monster_type = monster:get_type():str()
  if monster_type ~= hub01_turret and monster_type ~= legacy_light_turret then return true end

  local player = gapi.get_avatar()
  ---@cast player Character?
  if not has_hub01_clearance(player) then return true end
  if not is_in_hub01(monster:abs_pos():to_omt()) then return true end

  if monster_type == legacy_light_turret then
    local pos = monster:get_pos_ms()
    monster:erase()
    monster = gapi.place_monster_at(hub01_turret_id, pos)
    if not monster then return true end
  end
  monster.faction = get_robofac_authorized_monster_faction()
  return true
end

---@param player Character
M.authorize_active_hub01_turrets = function(player)
  if not has_hub01_clearance(player) then return end
  local center = player:abs_pos():to_omt()
  local monsters =
    gapi.get_monsters_near_omt({ center = center, radius = nearby_hub01_scan_radius_omt, ignore_z = true })
  for _, monster in ipairs(monsters) do
    M.authorize_hub01_turret({ monster = monster })
  end
end

return M
