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

local location = harness.go_to(locations[site] or site)
local state = harness.state()
local here = gapi.get_map()
local nearby = setmetatable({}, getmetatable(state.monsters))
for _, monster in ipairs(state.monsters) do
  if robots[monster.id] then
    local pos = monster.position
    local absolute = TripointAbsMs.new(pos.x, pos.y, pos.z)
    monster.terrain_id = overmapbuffer.ter(coords.project_to_omt(absolute)):str_id():str()
    monster.passable = here:passable(here:abs_to_bub(absolute))
    nearby[#nearby + 1] = monster
  end
end

return { site = site, location = location, player = state.player.position, robots = nearby }
