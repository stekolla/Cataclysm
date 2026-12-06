local hub, harness, _, scenario = ...
local location = scenario.locate("robofachq_surface_entrance")
hub.beside(hub.intercom)
hub.complete(hub.field_test, hub.intercom, hub.recorder)
hub.complete("MISSION_ROBOFAC_INTERCOM_2", hub.intercom, "mind_scan_robofac")
local mission = hub.assign("MISSION_ROBOFAC_INTERCOM_3", hub.intercom)
local function door(x)
  local pos = scenario.square(location, x, 15)
  return { x = pos.x, y = pos.y, z = pos.z }
end
return { intercom = hub.beside(hub.intercom), mission = mission, doors = { door(16), door(17) } }
