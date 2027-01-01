local M = {}
local storage = game.mod_storage[game.current_mod]
local depot = "automated_logistics_depot"
local depot_locations = { operations = "SE", receiving = "NW", distribution = "NE", workshop = "SW" }
local eligible_types = { mon_security_android = true, mon_skitterbot = true }

---@param pos TripointAbsOmt
local function tile_key(pos) return ("%d,%d,%d"):format(pos.x, pos.y, pos.z) end

---@param monster Monster
local function eligible(monster)
  return eligible_types[monster:get_type():str()] and monster.friendly == 0 and monster.faction:str_id():str() == "defense_bot"
end

---@param monster Monster
local function authorize(monster)
  monster:set_faction(MonsterFactionId.new("commercial_security_authorized"):int_id())
  monster:clear_move_target()
end

---@param params RobofacMonsterParams
function M.on_monster_available(params)
  local monster = params.monster
  if not monster or not eligible(monster) or not storage.facility_security then return end
  local facilities = storage.facility_security[monster:get_dimension_id()]
  if not facilities then return end
  local tile = tile_key(monster:abs_pos():to_omt())
  for _, facility in pairs(facilities) do
    if facility.authorized and facility.tiles[tile] then
      authorize(monster)
      return
    end
  end
end

local function apply_to_loaded(facility, dimension)
  local center = facility.operations
  local monsters = gapi.get_monsters_near_omt({ center = TripointAbsOmt.new(center.x, center.y, center.z), radius = 1 })
  for _, monster in ipairs(monsters) do
    if eligible(monster) and monster:get_dimension_id() == dimension and facility.tiles[tile_key(monster:abs_pos():to_omt())] then
      authorize(monster)
    end
  end
end

---@param pos TripointAbsOmt
---@param dimension string
function M.is_authorized(pos, dimension)
  local sites = storage.facility_security and storage.facility_security[dimension]
  local site = sites and sites[tile_key(pos)]
  return site and site.authorized
end

function M.on_game_load()
  local dimension = gapi.get_current_dimension_id()
  local facilities = storage.facility_security and storage.facility_security[dimension]
  for _, facility in pairs(facilities or {}) do
    if facility.authorized then apply_to_loaded(facility, dimension) end
  end
end

function M.authorize_depot(params)
  local mission = params.mission
  local operations, dimension = mission:get_location("operations")
  if not operations or dimension ~= gapi.get_current_dimension_id() then return false end
  local rotation = overmapbuffer.ter(operations):str_id():str():match("^" .. depot .. "_SE_(%a+)$")
  if not rotation then return false end
  local tiles = {}
  for name, quadrant in pairs(depot_locations) do
    local pos, tile_dimension = mission:get_location(name)
    if not pos or pos.z ~= 0 or tile_dimension ~= dimension then return false end
    if overmapbuffer.ter(pos):str_id():str() ~= depot .. "_" .. quadrant .. "_" .. rotation then return false end
    tiles[tile_key(pos)] = true
  end
  storage.facility_security = storage.facility_security or {}
  local facilities = storage.facility_security[dimension] or {}
  storage.facility_security[dimension] = facilities
  local key = tile_key(operations)
  local was_authorized = facilities[key] and facilities[key].authorized
  local facility = {
    authorized = true,
    operations = { x = operations.x, y = operations.y, z = operations.z },
    tiles = tiles,
  }
  facilities[key] = facility
  apply_to_loaded(facility, dimension)
  if not was_authorized then
    gapi.add_msg(MsgType.good, locale.gettext("Security authorization accepted."))
    gapi.add_msg(MsgType.info, locale.gettext("Compatible security units have received the updated access credentials."))
  end
  return true
end

return M
