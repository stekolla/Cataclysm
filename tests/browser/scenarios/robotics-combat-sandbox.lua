local _, harness, variant = ...
variant = variant or "grocery"

local robots = {
  security = "mon_security_android",
  grocery = "mon_grocerybot_haywire",
  hauler = "mon_haulerbot_haywire",
  cleaner = "mon_hazmatbot_haywire",
}
local functional = {
  grocery = "mon_grocerybot",
  hauler = "mon_haulerbot",
  cleaner = "mon_hazmatbot",
}
local subject, comparison = variant:match("^(%a+)%-([%a]+)$")
subject = subject or variant
local comparisons = { zombie = true, functional = true, haywire = true, npc = true }
assert(
  subject == "functional" and not comparison
    or robots[subject] and (not comparison or comparisons[comparison] or subject == "hauler" and comparison == "wall"),
  "Choose security, grocery, hauler, cleaner, or functional. Add -zombie, -functional, -haywire, or -npc to a robot name, or use hauler-wall."
)

harness.go_to("field")
local here = gapi.get_map()
local origin = gapi.get_avatar():bub_pos()
local pavement = TerId.new("t_pavement"):int_id()
local no_furniture = FurnId.new("f_null"):int_id()
local function offset(x, y) return TripointBubMs.new(origin.x + x, origin.y + y, origin.z) end

for y = -8, 8 do
  for x = -8, 8 do
    local tile = offset(x, y)
    here:set_ter_at(tile, pavement)
    here:set_furn_at(tile, no_furniture)
  end
end

for _, item in ipairs({ "bat", "jacket_leather", "gloves_leather", "glock_19", "glockmag" }) do
  here:create_item_at(offset(0, 1), ItypeId.new(item), -1)
end
here:create_item_at(offset(0, 1), ItypeId.new("9mm"), 30)
harness.give("crowbar", 1, false)
harness.give("hub_robotics_controller", 1, false)
harness.give("battery", 100, true)

local function spawn(id, x, y)
  assert(gapi.place_monster_at(MonsterTypeId.new(id), offset(x, y)), "Could not place " .. id)
end

if subject == "functional" then
  spawn(functional.grocery, -3, -4)
  spawn(functional.hauler, 0, -4)
  spawn(functional.cleaner, 3, -4)
elseif comparison == "wall" then
  local wall = TerId.new("t_brick_wall"):int_id()
  for y = -2, 2 do
    here:set_ter_at(offset(1, y), wall)
  end
  spawn(robots.hauler, -1, 0)
elseif comparison == "npc" then
  local ally = assert(here:place_npc(offset(-1, -5), "guard"), "Could not place the test ally")
  ally:set_faction_id(FactionId.new("your_followers"))
  ally:set_attitude(NpcAttitude.NPCATT_FOLLOW)
  assert(ally:is_player_ally(), "Test NPC did not become a player ally")
  spawn(robots[subject], -2, -5)
elseif comparison then
  local other = ({
    zombie = "mon_zombie",
    functional = functional[subject] or functional.grocery,
    haywire = subject == "grocery" and robots.cleaner or robots.grocery,
  })[comparison]
  spawn(robots[subject], -2, -5)
  spawn(other, -1, -5)
else
  spawn(robots[subject], 0, -5)
end

return { variant = variant, gear = "Spare equipment is one tile south.", state = harness.state() }
