local hub, harness = ...
hub.surface()
hub.assign(hub.field_test, hub.intercom)
local recorder = harness.give(hub.recorder, 1, false)
local mission = harness.mission_state(hub.field_test)
assert(mission.status == "awaiting_turn_in", "The recorder did not satisfy the field test objective")
return { intercom = hub.beside(hub.intercom), mission = mission, recorder = recorder }
