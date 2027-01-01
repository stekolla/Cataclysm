local function mark(key)
  return function(params)
    assert(params.mission:mission_id():str() == "MISSION_TEST_LUA_EFFECTS")
    params.user:set_value(key, "yes")
  end
end

game.mission_effect_functions.test_mission_start = mark("test_lua_mission_start")
game.mission_effect_functions.test_stage_start = mark("test_lua_stage_start")
game.mission_effect_functions.test_stage_end = mark("test_lua_stage_end")
game.mission_effect_functions.test_objective_end = mark("test_lua_objective_end")
game.mission_effect_functions.test_mission_end = mark("test_lua_mission_end")
game.mission_effect_functions.test_required_signal =
  function(params) return params.user:get_value("test_signal_permitted") == "yes" end
game.dialogue_effect_functions.test_dialogue_effect = function(params)
  assert(params.npc ~= nil)
  assert(params.mission == nil)
  assert(params.user:get_value("npctalk_var_test_before_lua") == "yes")
  params.user:set_value("test_lua_dialogue", "yes")
end
