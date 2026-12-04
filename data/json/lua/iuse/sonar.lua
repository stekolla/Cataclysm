local sonar = {}

sonar.register = function(mod)
  ---@type fun(params: ItemUseParams): integer
  mod.sonar_scan = function(params)
    local who = params.user
    local pos = params.pos
    local item = params.item
    if pos == nil and who then pos = who:get_pos_ms() end
    if pos == nil then return 0 end
    local abs_ms = gapi.bub_to_abs(pos)
    local center_omt = abs_ms:to_omt()
    if center_omt == nil then return 0 end
    local radius = 10
    local depth_steps = 5
    local any_revealed = false
    local start_omt = center_omt
    local is_detectable = overmapbuffer.is_sonar_detectable
    if center_omt.z >= 0 and is_detectable(overmapbuffer.ter(center_omt)) then
      start_omt = TripointAbsOmt.new(center_omt.x, center_omt.y, center_omt.z - 1)
    end
    for depth_index = 0, depth_steps - 1 do
      local scan_omt = TripointAbsOmt.new(start_omt.x, start_omt.y, start_omt.z - depth_index)
      if not is_detectable(overmapbuffer.ter(scan_omt)) then break end
      if overmapbuffer.reveal(scan_omt, radius, is_detectable) then any_revealed = true end
    end

    if any_revealed then
      gapi.add_msg(locale.gettext("The sonar pulse maps nearby underwater terrain."))
    else
      gapi.add_msg(locale.gettext("The sonar pulse finds nothing new."))
    end

    return item:get_type():obj():charges_to_use()
  end
end

return sonar
