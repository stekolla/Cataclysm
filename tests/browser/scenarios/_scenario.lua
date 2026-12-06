local harness, options = ...
local scenario = {}
local turns = { north = 0, east = 1, south = 2, west = 3 }
local omt_width = 24
local located, configured, inspection, inspection_context

local function terrain_rotation(id)
  local base, suffix = id:match("^(.*)_(%a+)$")
  if turns[suffix] then return base, suffix end
  return id, "north"
end

function scenario.locate(default, aliases)
  local site = options.location or default
  assert(site, "Supply a location with --location")
  local terrain = (aliases or {})[site] or site
  if options.rotation then terrain = terrain_rotation(terrain) .. "_" .. options.rotation end
  local location = harness.go_to(terrain)
  located = true
  return location, site
end

-- Authored offsets use north-facing map squares, even for multi-tile facilities.
function scenario.square(location, x, y, z)
  local pos = location.position
  local origin = coords.project_to_ms(TripointAbsOmt.new(pos.x, pos.y, pos.z))
  local _, rotation = terrain_rotation(location.terrain_id)
  for _ = 1, turns[rotation] do
    x, y = omt_width - 1 - y, x
  end
  return TripointAbsMs.new(origin.x + x, origin.y + y, origin.z + (z or 0))
end

local function plain(point) return { x = point.x, y = point.y, z = point.z } end

local function place(point, label)
  assert(point.z >= -10 and point.z <= 10, "Inspection floor out of bounds: " .. label)
  local here = gapi.get_map()
  local player = gapi.get_avatar()
  local target = here:abs_to_bub(point)
  local size = here:get_map_size()
  if target.x < 0 or target.y < 0 or target.x >= size or target.y >= size then
    gapi.place_player_overmap_at(coords.project_to_omt(point))
    target = here:abs_to_bub(point)
  end
  if player:bub_pos() ~= target then
    assert(
      here:passable(target) and not here:has_flag_at("NO_FLOOR", target) and not gapi.get_creature_at(target),
      "Inspection point is obstructed or has no floor: " .. label
    )
    gapi.place_player_local_at(target)
    assert(player:abs_pos() == point, "Could not reach inspection point: " .. label)
  end
end

local function integer(n) return math.type(n) == "integer" end

local function register_points(dimension, positions)
  local points = {}
  for name, point in pairs(positions) do
    points[name] = TripointAbsMs.new(point.x, point.y, point.z)
  end
  return function(name)
    if not name then return positions end
    local point = assert(points[name], "Unknown inspection point: " .. name)
    assert(gapi.get_current_dimension_id() == dimension, "Inspection point is in another dimension: " .. name)
    place(point, name)
    return { point = name, position = positions[name] }
  end
end

function scenario.inspect(location, definitions, default_point)
  assert(not configured, "A scenario may configure inspection points only once")
  local dimension = gapi.get_current_dimension_id()
  local points, positions = {}, {}
  for name, offset in pairs(definitions) do
    assert(
      type(name) == "string"
        and name:match("^[A-Za-z0-9][A-Za-z0-9_-]*$")
        and not name:match("[_-][_-]")
        and not name:match("[_-]$"),
      "Invalid inspection point name: " .. tostring(name)
    )
    assert(
      integer(offset[1]) and integer(offset[2]) and integer(offset[3] or 0),
      "Expected x, y and optional z for " .. name
    )
    local point = scenario.square(location, offset[1], offset[2], offset[3])
    assert(point.z >= -10 and point.z <= 10, "Inspection floor out of bounds: " .. name)
    points[name] = point
    positions[name] = plain(point)
  end

  local start = options.start or default_point
  if start or options.floor then
    local point = start and assert(points[start], "Unknown inspection point: " .. start) or gapi.get_avatar():abs_pos()
    if options.floor then point = TripointAbsMs.new(point.x, point.y, options.floor) end
    place(point, start or "starting floor")
  end
  configured = true

  if next(points) then
    inspection = register_points(dimension, positions)
    inspection_context = { dimension = dimension, site = location, points = positions }
  end
end

return scenario,
  function(state)
    assert(
      located or not (options.location or options.rotation),
      "This scenario does not support --location or --rotation"
    )
    assert(configured or not (options.floor or options.start), "This scenario does not support --floor or --start")
    -- This lives only in the current game's Lua state, never in the save or mapgen.
    _G.__cataclysm_browser_inspection = inspection
    return { state = state, inspection_points = inspection and inspection(), inspection_context = inspection_context }
  end,
  function(context)
    assert(context.dimension == gapi.get_current_dimension_id(), "Inspection points are in another dimension")
    _G.__cataclysm_browser_inspection = register_points(context.dimension, context.points)
  end
