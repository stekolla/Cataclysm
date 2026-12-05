local hub, harness = ...
hub.surface()
local mission = hub.assign(hub.field_test, hub.intercom)
local location = harness.mission_goto(hub.field_test)
assert(
  location.position.x == mission.target.x
    and location.position.y == mission.target.y
    and location.position.z == mission.target.z,
  "Not at the generated field test site"
)
local prototype
for _, monster in ipairs(harness.state().monsters) do
  if monster.id == "mon_robofac_prototype" then
    prototype = monster
    break
  end
end
assert(prototype, "The field test prototype was not loaded")
return { mission = mission, location = location, prototype = prototype }
