local slimepit = {}
local t_slime = TerId.new("t_slime"):int_id()
local t_slope_down = TerId.new("t_slope_down"):int_id()
local t_slope_up = TerId.new("t_slope_up"):int_id()

---@param data MapgenData
---@param map MapgenConstructor
slimepit.draw = function(data, map)
  local edge = map:get_map_size() - 1
  local ter = data:id()
  local z = data:zlevel()
  ---@cast z integer
  if z == 0 then
    data:fill_groundcover()
  else
    map:draw_fill_background("t_rock_floor")
  end
  for dir = 0, 3 do
    if not map.is_ot_match("slimepit", data:get_nesw(dir), OtMatchType.PREFIX) then
      data:set_dir(dir, (edge + 1) // 2)
    end
  end
  for i = 0, edge do
    for j = 0, edge do
      if gapi.rng(0, 4) == 1 then map:set_ter_at(PointOmtMs.new(i, j), t_slime) end
    end
  end
  if map.is_ot_match("slimepit_down", ter, OtMatchType.TYPE) then
    map:set_ter_at(PointOmtMs.new(gapi.rng(3, edge - 3), gapi.rng(3, edge - 3)), t_slope_down)
  elseif map.is_ot_match("slimepit_down", data:above(), OtMatchType.TYPE) then
    local r = gapi.rng(1, 4)
    local x = r <= 2 and 0 or edge - 2
    local y = r % 2 == 1 and 0 or edge - 2
    map:set_ter_at(PointOmtMs.new(gapi.rng(x, x + 2), gapi.rng(y, y + 2)), t_slope_up)
  end
  local start = PointOmtMs.new(0, 0)
  local finish = PointOmtMs.new(edge, edge)
  map:place_spawns("GROUP_BLOB", 1, start, finish, 0.15, false)
  map:place_items("sewer", 40, start, finish, true)
end

return slimepit
