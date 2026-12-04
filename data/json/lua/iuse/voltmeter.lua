local ui = require("lib.ui")

-- Format in MW/kW with three-point precision
---@param watts integer
local function display_watt(watts)
  watts = watts or 0
  if math.abs(watts) >= 1000000 then
    return string.format("%.3f MW", watts / 1000000.0)
  elseif math.abs(watts) >= 1000 then
    return string.format("%.3f kW", watts / 1000.0)
  else
    return string.format("%d W", watts)
  end
  return ""
end

local voltmeter = {}

---@type fun(params: ItemUseParams): integer
voltmeter.menu = function(params)
  local who = params.user
  local item = params.item
  local pos = params.pos
  local info_msg = voltmeter.get_grid_charge_info(who, item, pos)
  info_msg = info_msg .. "\n" .. voltmeter.get_grid_connections_info(who, item, pos)
  info_msg = info_msg .. "\n\n" .. locale.gettext("Do you want to modify grid connections?")

  local modify = ui.query_yn(info_msg)
  if modify then return voltmeter.modify_grid_connections(who, item, pos) end

  return 0
end

---@type fun(who: Character, item: Item, pos: TripointBubMs): string
voltmeter.get_grid_charge_info = function(_who, _item, pos)
  local pos_abs = gapi.bub_to_abs(pos)
  local grid = gapi.get_distribution_grid_tracker():grid_at(pos_abs)
  local amt = grid:get_resource()
  if not amt then return "" end
  local stat = grid:get_power_stat()

  local msg = string.format(locale.gettext("This electric grid stores %d kJ of electric power."), amt)

  if stat.gen_w > 0 or stat.use_w > 0 then
    msg = msg .. string.format(locale.gettext("\nGeneration: %s"), display_watt(stat.gen_w))
    msg = msg .. string.format(locale.gettext("\nConsumption: %s"), display_watt(stat.use_w))
    msg = msg .. string.format(locale.gettext("\nNet: %s"), display_watt(stat:net_w()))
  end

  return msg
end

---@type fun(who: Character, item: Item, pos: TripointBubMs): string
voltmeter.get_grid_connections_info = function(_who, _item, pos)
  local pos_abs_ms = gapi.bub_to_abs(pos)
  local pos_abs_omt = pos_abs_ms:to_omt()
  local connections = gapi.get_overmap_buffer():electric_grid_connectivity_at(pos_abs_omt)

  local six_dirs = gapi.six_cardinal_directions()
  local connection_names = {}

  for _, delta in ipairs(six_dirs) do
    for _, conn in ipairs(connections) do
      if conn.x == delta.x and conn.y == delta.y and conn.z == delta.z then
        local dir = gapi.direction_from(delta)
        table.insert(connection_names, gapi.direction_name(dir))
        break
      end
    end
  end

  local msg
  if #connection_names == 0 then
    msg = locale.gettext("This electric grid has no connections.")
  else
    msg = string.format(locale.gettext("This electric grid has connections: %s."), table.concat(connection_names, ", "))
  end

  return msg
end

---@type fun(who: Character, item: Item, pos: TripointBubMs): integer
voltmeter.modify_grid_connections = function(who, item, pos)
  local pos_abs_ms = gapi.bub_to_abs(pos)
  local pos_abs_omt = pos_abs_ms:to_omt()
  local buffer = gapi.get_overmap_buffer()
  local connections = buffer:electric_grid_connectivity_at(pos_abs_omt)

  local six_dirs = gapi.six_cardinal_directions()
  local connection_present = {}
  local menu = UiList.new()
  menu:title(locale.gettext("Modify Grid Connections"))

  for i, delta in ipairs(six_dirs) do
    -- Check if connection exists in this direction
    local found = false
    for _, conn in ipairs(connections) do
      if conn.x == delta.x and conn.y == delta.y and conn.z == delta.z then
        found = true
        break
      end
    end
    connection_present[i] = found

    local dir = gapi.direction_from(delta)
    local name = gapi.direction_name(dir)
    local format_str = found and locale.gettext("Remove connection in direction: %s")
      or locale.gettext("Add connection in direction: %s")

    local new_z = pos.z + delta.z
    local enabled = new_z >= -10 and new_z <= 10

    menu:add(i - 1, string.format(format_str, name))
    local entry = menu.entries[i]
    if entry and not enabled then entry.enable = false end
  end

  local choice = menu:query()
  if choice < 0 then return 0 end

  local idx = choice + 1
  local delta = six_dirs[idx]
  if not delta then return 0 end
  local destination_pos_abs_omt = pos_abs_omt + delta

  if connection_present[idx] then
    if buffer:remove_grid_connection(pos_abs_omt, destination_pos_abs_omt) then
      gapi.add_msg(MsgType.good, locale.gettext("Grid connection removed."))
    else
      gapi.add_msg(MsgType.warning, locale.gettext("Failed to remove grid connection."))
    end
    return 0
  end

  local preview = buffer:evaluate_grid_connection(who, pos_abs_omt, destination_pos_abs_omt)
  if preview.error ~= "" then
    ui.popup(
      preview.valid and table.concat({ preview.summary, preview.error, preview.requirements }, "\n") or preview.error
    )
    return 0
  end

  local cost = preview.same_grid and locale.gettext("This action will not consume any resources.")
    or preview.requirements
  if not ui.query_yn(table.concat({ preview.summary, cost, locale.gettext("Are you sure?") }, "\n")) then return 0 end

  local success, failure = buffer:establish_grid_connection(who, pos_abs_omt, destination_pos_abs_omt)
  if success then
    gapi.add_msg(MsgType.good, locale.gettext("Grid connection established."))
    return item:get_type():obj():charges_to_use()
  end
  gapi.add_msg(MsgType.warning, failure)
  return 0
end

return voltmeter
