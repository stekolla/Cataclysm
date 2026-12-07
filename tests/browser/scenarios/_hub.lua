local harness = ...
local hub = {
  intercom = "robofac_intercom",
  field_test = "MISSION_ROBOFAC_INTERCOM_1",
  recorder = "robofac_test_data",
  workshop = "hub_owen_fletcher",
}

function hub.beside(template)
  local actor = harness.npc(template)
  assert(actor.template_id == template and actor.distance <= 1, "Expected to be beside " .. template)
  return actor
end

function hub.surface()
  harness.go_to("robofachq_surface_entrance")
  return hub.beside(hub.intercom)
end

function hub.assign(id, giver)
  local mission = harness.mission_assign(id, giver)
  assert(mission.status == "active" and mission.target, "Mission did not establish a target: " .. id)
  return mission
end

function hub.complete(id, giver, item)
  hub.assign(id, giver)
  harness.give(item, 1, false)
  local mission = harness.mission_complete(id)
  assert(mission.status == "completed", "Mission did not complete: " .. id)
end

function hub.public_access()
  hub.surface()
  hub.complete(hub.field_test, hub.intercom, hub.recorder)
  hub.complete("MISSION_ROBOFAC_INTERCOM_2", hub.intercom, "mind_scan_robofac")
  hub.complete("MISSION_ROBOFAC_INTERCOM_3", hub.intercom, "template_photonics")
  assert(
    gapi.get_avatar():get_value("npctalk_var_hub01_security_clearance") == "yes",
    "The Hub did not authorize public access"
  )
  harness.go_to("robofachq_exe_a1")
  local actor = hub.beside("hub_rachel_bennett")
  assert(actor.position.z == -2, "Administration reception is not on level -2")
  return actor
end

function hub.bodyguard_rescue()
  hub.public_access()
  harness.go_to("robofachq_res_b3")
  local sokolov = "hub_researcher_sokolov"
  hub.beside(sokolov)
  hub.complete("MISSION_HUB_ROBOTICS_CONTROL", sokolov, "hub_robotics_control_module")
  local id = "MISSION_HUB_ROBOTICS_BODYGUARD"
  local mission = hub.assign(id, sokolov)
  assert(mission.stage == "locate_technician", "The rescue did not start at the locate stage")
  harness.mission_goto(id)
  return mission
end

function hub.force_projection()
  hub.public_access()
  harness.go_to("robofachq_res_b3")
  local sokolov = "hub_researcher_sokolov"
  local actor = hub.beside(sokolov)
  hub.complete("MISSION_HUB_ROBOTICS_CONTROL", sokolov, "hub_robotics_control_module")
  local id = "MISSION_HUB_ROBOTICS_BODYGUARD"
  local rescue = hub.assign(id, sokolov)
  for _, job in ipairs(gapi.get_avatar():get_active_missions()) do
    if job:get_id() == rescue.instance_id then
      -- Exercise the real failure outcome without having to play through the rescue.
      job:fail()
      break
    end
  end
  assert(harness.mission_state(id).status == "failed", "The Bodyguard trial has not concluded")
  return actor
end

function hub.force_projection_terminal(scenario)
  hub.force_projection()
  local id = "MISSION_HUB_ROBOTICS_TALON"
  local mission = hub.assign(id, "hub_researcher_sokolov")
  local location = harness.mission_goto(id)
  local terminal = scenario.square(location, 14, 5)
  local here = gapi.get_map()
  assert(here:has_flag_at("CONSOLE", here:abs_to_bub(terminal)), "The operations console is missing")
  scenario.inspect(location, { operations = { 14, 6 } }, "operations")
  gapi.get_avatar():set_skill_level(SkillId.new("computer"), 10)
  return mission, location, terminal
end

return hub
