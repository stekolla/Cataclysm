local hub, harness = ...
hub.public_access()
harness.go_to("robofachq_res_b3")
local sokolov = "hub_researcher_sokolov"
hub.beside(sokolov)
local prerequisite = "MISSION_HUB_ROBOTICS_CONTROL"
hub.complete(prerequisite, sokolov, "hub_robotics_control_module")
assert(
  gapi.get_avatar():get_value("npctalk_var_dialogue_hub_robotics_control") == "complete",
  "The control-system prerequisite did not unlock robotics progression"
)
local owen = hub.beside(hub.workshop)
local coins = harness.give("RobofacCoin", 5, false)
return {
  owen = owen,
  coins = coins,
  location = harness.state().location,
  prerequisite = harness.mission_state(prerequisite),
}
