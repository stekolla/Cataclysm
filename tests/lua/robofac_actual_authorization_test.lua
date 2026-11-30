package.path = package.path .. ";data/json/?.lua"
package.loaded["lua.robofac"] = nil
local robofac = require("lua.robofac")

---@type Avatar
local avatar = gapi.get_avatar()
---@type Monster
local turret = test_data.turret
local clearance = "npctalk_var_dialogue_intercom_completed_robofac_intercom_3"
local authorized_faction = MonsterFactionId.new("robofac_authorized"):int_id()

robofac.authorize_active_hub01_turrets({ turret })
test_data.turret_authorized_before_clearance = turret.faction == authorized_faction

avatar:set_value(clearance, "yes")
robofac.authorize_active_hub01_turrets({ turret })

test_data.turret_authorized = turret.faction == authorized_faction
