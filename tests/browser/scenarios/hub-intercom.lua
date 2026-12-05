local hub, harness = ...
local intercom = hub.surface()
local mission = harness.mission_state(hub.field_test)
assert(mission.status == "not_assigned", "The introductory mission must be unaccepted")
return { intercom = intercom, mission = mission, location = harness.state().location }
