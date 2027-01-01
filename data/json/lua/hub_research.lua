local M = {}
local storage = game.mod_storage[game.current_mod]
local ui = require("lib.ui")
local security = require("lua/facility_security")

-- Coordinates on the non-rotating research floor of robofachq_static.
-- Only convert an existing table. Never recreate a removed workstation.
local stations = {
  { x = 18, y = 30, name = "surgery", job = "MISSION_HUB_CYBERNETICS_SURGERY" },
  { x = 25, y = 38, name = "culture", job = "MISSION_HUB_INDEFINITE_REGENERATION" },
  { x = 62, y = 38, name = "optics", job = "MISSION_HUB_ENERGY_BEAM" },
  { x = 82, y = 38, name = "sample", job = "MISSION_HUB_LIVING_CAPACITORS_TOWER" },
  { x = 83, y = 38, name = "talon", job = "MISSION_HUB_ROBOTICS_TALON" },
  { x = 86, y = 39, name = "relay", job = "MISSION_HUB_ROBOTICS_TALON" },
}

---@param player Avatar
local function research_origin(player)
  local pos = player:abs_pos()
  if pos.z ~= -4 then return end
  local omt = pos:to_omt()
  local row, col = overmapbuffer.ter(omt):str_id():str():match("^robofachq_res_([ab])([0-3])")
  if not col then return end
  local corner = gapi.abs_to_bub(omt:to_ms())
  return TripointBubMs.new(corner.x - tonumber(col) * 24, corner.y - (row == "b" and 24 or 0), corner.z)
end

function M.refresh()
  local player = gapi.get_avatar()
  local origin = research_origin(player)
  if not origin then return end
  local done = {}
  for _, job in ipairs(player:get_completed_missions()) do
    done[job:mission_id():str()] = true
  end
  if done.MISSION_HUB_LIVING_CAPACITORS then done.MISSION_HUB_LIVING_CAPACITORS_TOWER = true end
  local connected = player:get_value("npctalk_var_dialogue_hub_xenoscience_tower_contact") == "restored" or done.MISSION_ROBOFAC_MERC_1_RETURN_TO_HUB
  local here = gapi.get_map()
  local p = player:get_pos_ms()
  storage.hub_stations = storage.hub_stations or {}
  for _, station in ipairs(stations) do
    if not storage.hub_stations[station.name] and done[station.job] and (station.name ~= "relay" or connected) then
      local at = TripointBubMs.new(origin.x + station.x, origin.y + station.y, origin.z)
      if math.abs(at.x - p.x) <= 24 and here:get_furn_at(at) == FurnId.new("f_table"):int_id() then
        here:set_furn_at(at, FurnId.new("f_hub_" .. station.name):int_id())
        storage.hub_stations[station.name] = true
      end
    end
  end
end

function M.depot_status()
  for _, job in ipairs(gapi.get_avatar():get_completed_missions()) do
    if job:mission_id():str() == "MISSION_HUB_ROBOTICS_TALON" then
      local pos, dimension = job:get_location("operations")
      if pos and security.is_authorized(pos, dimension) then
        ui.popup(string.format(locale.gettext("Hub 01 relay\nAutomated logistics depot (%d, %d, %d)\nAccess credentials accepted.\nNo live feed from individual units."), pos.x, pos.y, pos.z))
        return
      end
    end
  end
  ui.popup(locale.gettext("The relay has no confirmed depot authorization."))
end

-- The clinic's supply aisle runs from the stockroom hatch to the receiving bench.
-- Keep a single robot, even after a save or if the carrier is destroyed.
function M.dispatch()
  local origin = research_origin(gapi.get_avatar())
  if not origin then return end
  local at = TripointBubMs.new(origin.x + 26, origin.y + 40, origin.z)
  local bot = gapi.get_monster_at(at)
  if not storage.hub_carrier_dispatched then
    bot = gapi.place_monster_at(MonsterTypeId.new("mon_hub_clinic_carrier"), at)
    if bot then storage.hub_carrier_dispatched = true end
  end
  if not bot or bot:get_type():str() ~= "mon_hub_clinic_carrier" then
    gapi.add_msg(MsgType.info, locale.gettext("The carrier is unable to leave the supply dock."))
    return
  end
  bot:set_value("hub_dock_x", tostring(bot:abs_pos().x))
  bot.unique_name = locale.gettext("carrying sterile packs")
  bot:set_value("hub_delivery", "loaded")
end

---@param bot Monster
function M.delivery(bot)
  local leg = bot:get_value("hub_delivery")
  if leg == "" or not bot:can_act() then return true end
  local dock = tonumber(bot:get_value("hub_dock_x"))
  if not dock then return true end
  local target = leg == "loaded" and dock - 11 or dock
  local dx = target - bot:abs_pos().x
  if dx == 0 then
    if leg == "loaded" then
      bot:set_value("hub_delivery", "return")
      bot.unique_name = ""
      local p = bot:get_pos_ms()
      local bench = TripointBubMs.new(p.x - 1, p.y, p.z)
      local here = gapi.get_map()
      if here:get_furn_at(bench) == FurnId.new("f_table"):int_id() then
        here:set_furn_at(bench, FurnId.new("f_hub_receiving"):int_id())
      end
      if here:get_furn_at(bench) == FurnId.new("f_hub_receiving"):int_id() and gapi.get_avatar():sees(p) then
        gapi.add_msg(MsgType.info, locale.gettext("The carrier slides a sealed pack into the clinic's receiving slot."))
      end
    else
      bot:set_value("hub_delivery", "")
    end
    return true
  end
  local p = bot:get_pos_ms()
  local next_pos = TripointBubMs.new(p.x + (dx > 0 and 1 or -1), p.y, p.z)
  if not gapi.get_creature_at(next_pos) and gapi.get_map():passable(next_pos) then
    bot:move_to(next_pos, false, false, 1.0)
  end
  return true
end

return M
