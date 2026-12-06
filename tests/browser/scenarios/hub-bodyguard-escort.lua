local hub, harness = ...
local mission = hub.bodyguard_rescue()
return {
  mission = mission,
  technician = hub.beside("hub_alex_mercer"),
  location = harness.state().location,
}
