local _, harness, variant, scenario = ...

local locations = {
  grocery = "s_grocery",
  megastore = "megastore_1_2_0",
  mall = "mall_a_20",
  ["mall-upper"] = "mall_b_59",
  hospital = "hospital_2",
  police = "police",
  bank = "bank",
  industrial = "industrial_center_light_industry",
  ["public-works"] = "public_works_SE",
  depot = "automated_logistics_depot_SW",
  ["depot-north"] = "automated_logistics_depot_SW_north",
  ["depot-east"] = "automated_logistics_depot_SW_east",
  ["depot-south"] = "automated_logistics_depot_SW_south",
  ["depot-west"] = "automated_logistics_depot_SW_west",
  robotics_service = "s_robotics_service",
  robotics_showroom = "s_robotics_showroom",
  robotics_manufacturing_plant = "robotics_manufacturing_plant_SW",
  warehouse = "warehouse",
  sewage = "sewage_treatment_1_0_0",
}
local robots = {
  mon_grocerybot = true,
  mon_grocerybot_busted = true,
  mon_grocerybot_haywire = true,
  mon_skitterbot = true,
  mon_security_android = true,
  mon_secubot = true,
  mon_nursebot = true,
  mon_nursebot_defective = true,
  mon_eyebot = true,
  mon_copbot = true,
  mon_riotbot = true,
  mon_haulerbot = true,
  mon_haulerbot_haywire = true,
  mon_hazmatbot = true,
  mon_hazmatbot_haywire = true,
}

local function omt_key(omt) return ("%d,%d,%d"):format(omt.x, omt.y, omt.z) end

local plant = "robotics_manufacturing_plant"
local depot = "automated_logistics_depot"
local facilities = {
  s_robotics_service = {
    points = {
      entrance = { 6, 2 },
      workshop = { 14, 12 },
      diagnostics = { 8, 15 },
      receiving = { 17, 7 },
      ["test-lane"] = { 12, 19 },
      parts = { 4, 15 },
      roof = { 12, 12, 1 },
    },
  },
  s_robotics_showroom = {
    points = {
      entrance = { 15, 2 },
      ["sales-floor"] = { 14, 10 },
      workshop = { 10, 19 },
      ["security-office"] = { 10, 19 }, -- Keep the original inspection point name for saved commands.
      ["storage-room"] = { 17, 18 },
      roof = { 12, 8, 1 },
    },
  },
  [depot .. "_SW"] = {
    points = { entrance = { 11, 22 }, terminal = { 38, 6 } },
    prefix = depot .. "_",
    sections = { NW = { 0, -24 }, NE = { 24, -24 }, SW = { 0, 0 }, SE = { 24, 0 } },
  },
  [plant .. "_SW"] = {
    points = { entrance = { 11, 22 }, road = { 11, 24 } },
    prefix = plant .. "_",
    sections = {
      NW = { 0, -24 },
      NC = { 24, -24 },
      NE = { 48, -24 },
      SW = { 0, 0 },
      SC = { 24, 0 },
      SE = { 48, 0 },
    },
  },
}

local function inspect_facility(location, here)
  local terrain, rotation = location.terrain_id:match("^(.*)_(%a+)$")
  local facility = facilities[terrain]
  if not facility then
    scenario.inspect(location, {})
    return nil
  end

  local function square(x, y, z) return scenario.square(location, x, y, z) end
  local tiles = {}
  local tile_keys = {}
  for section, offset in pairs(facility.sections or { ground = { 0, 0 } }) do
    local x, y = offset[1], offset[2]
    local base = facility.prefix and (facility.prefix .. section) or terrain
    local omt = coords.project_to_omt(square(x, y))
    local id = overmapbuffer.ter(omt):str_id():str()
    assert(id == base .. "_" .. rotation, "Facility section mismatch: " .. id)
    tile_keys[omt_key(omt)] = true
    tiles[section] = { x = omt.x, y = omt.y, z = omt.z }
    if terrain ~= depot .. "_SW" then
      local roof = coords.project_to_omt(square(x, y, 1))
      local roof_id = overmapbuffer.ter(roof):str_id():str()
      assert(roof_id == base .. "_roof_" .. rotation, "Facility roof mismatch: " .. roof_id)
    end
  end

  local result = { rotation = rotation, tile_keys = tile_keys, tiles = tiles }
  if terrain == depot .. "_SW" then
    local terminal = square(38, 5)
    assert(here:get_ter_at(here:abs_to_bub(terminal)):str_id():str() == "t_console", "Depot terminal missing")
    result.terminal = { x = terminal.x, y = terminal.y, z = terminal.z }
  elseif terrain == plant .. "_SW" then
    local road = coords.project_to_omt(square(11, 24))
    local road_id = overmapbuffer.ter(road):str_id():str()
    assert(road_id:match("^road"), "Manufacturing plant road connection missing: " .. road_id)
  end
  scenario.inspect(location, facility.points, "entrance")
  return result
end

local location, site = scenario.locate(variant or "grocery", locations)
local here = gapi.get_map()
local facility = inspect_facility(location, here)
local state = harness.state()
local nearby = setmetatable({}, getmetatable(state.monsters))
local zombies = setmetatable({}, getmetatable(state.monsters))
local other = setmetatable({}, getmetatable(state.monsters))
for _, monster in ipairs(state.monsters) do
  local is_robot = robots[monster.id]
  if is_robot or facility then
    local pos = monster.position
    local absolute = TripointAbsMs.new(pos.x, pos.y, pos.z)
    local omt = coords.project_to_omt(absolute)
    if not facility or facility.tile_keys[omt_key(omt)] then
      monster.terrain_id = overmapbuffer.ter(omt):str_id():str()
      monster.passable = here:passable(here:abs_to_bub(absolute))
      local population = is_robot and nearby or (monster.id:match("^mon_zombie") and zombies or other)
      population[#population + 1] = monster
    end
  end
end

local report = { site = site, location = location, player = state.player.position, robots = nearby }
if facility then
  report.rotation = facility.rotation
  report.terminal = facility.terminal
  report.tiles = facility.tiles
  report.zombies = zombies
  report.other_monsters = other
end
return report
