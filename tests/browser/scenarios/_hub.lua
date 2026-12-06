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

return hub
