local hub, harness, _, scenario = ...
local mission, location, terminal = hub.force_projection_terminal(scenario)
harness.confirm_terminal_signal(terminal.x, terminal.y, terminal.z)
mission = harness.mission_state(mission.id)
assert(mission.objective_complete, "Force Projection is not ready to report")
return { mission = mission, location = location }
