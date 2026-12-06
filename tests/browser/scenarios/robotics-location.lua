local _, harness, site = ...
site = site or "grocery"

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

local function inspect_depot(location, here)
  local rotation = location.terrain_id:match("^automated_logistics_depot_SW_(%a+)$")
  if not rotation then return nil end

  local pos = location.position
  local origin = coords.project_to_ms(TripointAbsOmt.new(pos.x, pos.y, pos.z))
  local turns = assert(({ north = 0, east = 1, south = 2, west = 3 })[rotation])
  local function square(x, y)
    for _ = 1, turns do
      x, y = 23 - y, x
    end
    return TripointAbsMs.new(origin.x + x, origin.y + y, origin.z)
  end
  local quadrants = {}
  for quadrant, offset in pairs({ NW = { 0, -24 }, NE = { 24, -24 }, SW = { 0, 0 }, SE = { 24, 0 } }) do
    local omt = coords.project_to_omt(square(offset[1], offset[2]))
    local id = overmapbuffer.ter(omt):str_id():str()
    assert(id == "automated_logistics_depot_" .. quadrant .. "_" .. rotation, "Depot quadrant mismatch: " .. id)
    quadrants[omt_key(omt)] = true
  end

  local entrance = here:abs_to_bub(square(11, 22))
  assert(here:passable(entrance) and not gapi.get_creature_at(entrance), "Depot entrance is obstructed")
  gapi.get_avatar():set_pos_ms(entrance)

  local terminal = square(38, 5)
  assert(here:get_ter_at(here:abs_to_bub(terminal)):str_id():str() == "t_console", "Depot terminal missing")
  return { rotation = rotation, terminal = { x = terminal.x, y = terminal.y, z = terminal.z }, quadrants = quadrants }
end

local location = harness.go_to(locations[site] or site)
local here = gapi.get_map()
local depot = inspect_depot(location, here)
local state = harness.state()
local nearby = setmetatable({}, getmetatable(state.monsters))
local zombies = setmetatable({}, getmetatable(state.monsters))
local other = setmetatable({}, getmetatable(state.monsters))
for _, monster in ipairs(state.monsters) do
  local is_robot = robots[monster.id]
  if is_robot or depot then
    local pos = monster.position
    local absolute = TripointAbsMs.new(pos.x, pos.y, pos.z)
    local omt = coords.project_to_omt(absolute)
    if not depot or depot.quadrants[omt_key(omt)] then
      monster.terrain_id = overmapbuffer.ter(omt):str_id():str()
      monster.passable = here:passable(here:abs_to_bub(absolute))
      local population = is_robot and nearby or (monster.id:match("^mon_zombie") and zombies or other)
      population[#population + 1] = monster
    end
  end
end

local report = { site = site, location = location, player = state.player.position, robots = nearby }
if depot then
  report.rotation = depot.rotation
  report.terminal = depot.terminal
  report.zombies = zombies
  report.other_monsters = other
end
return report
