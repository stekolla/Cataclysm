# Implement a quest

Use [quest design](design-a-quest.md) to decide why the quest matters. Then model the states
the player can reach: offer, accept, investigate, report, succeed, fail, and revisit where
applicable. Use [NPC dialogue](add-npc-dialogue.md) for the conversation and the mission
definition for goal and state. See the [mission JSON reference](mission-json.md) for
fields and complete data examples. Search existing
[mission definitions](../../data/json/npcs) before creating a new mechanism.

## Offer and report

- Before adding mission responses, check `TALK_COMMON_MISSION.json` for shared responses on
  the same topic.
- To give the player a quest-specific line when reporting success, set
  [`dialogue.completion_response`](mission-json.md#completion-response) instead of adding
  another turn-in option. The standard “No, not yet.” response remains available.
- `has_assigned_mission` and `has_available_mission` mean exactly one. For one or more,
  negate the corresponding `has_no_*_mission` condition.
- `u_has_mission` reads `get_avatar()`. Put mission state on the active avatar in tests and
  restore it afterward; a local dialogue actor is not enough.
- In read-only C++ mission queries, use `get_type().id`; `mission_id()` is not const.

## Mission targets

Choose a goal that matches what the player must do, not merely the available text.
For `MGOAL_KILL_MONSTERS`, keep all tagged targets in the same 12-by-12 submap. The goal
counts targets when their submap loads, not when mission mapgen places them. For location
targets, use the correct [overmap match](place-a-location-on-the-overmap.md#match-an-overmap-terrain).
Specify `z` when a mission can start on a different layer than its destination.
For `assign_mission_target`, this is the floor to search. If the mission can place an
`om_special`, the engine places it relative to ground level and searches again on the
requested floor. Check that the special defines the requested terrain at that height,
including for sites entirely underground. For a
globally unique destination, a zero search range looks up the site's owner without a
distance limit; it does not make on-demand placement unbounded.

For stages that share a location or NPC, declare it in the mission's `targets` object, for
example `"targets": { "workshop": "location", "engineer": "npc" }`. Register the location
once by adding `"register_as": "workshop"` to an `assign_mission_target` effect. Register
an NPC with `"mission_target": "engineer"` in a mission mapgen `place_npcs` entry, or use
`"register_mission_giver": "engineer"` in the mission's start effects.

Use `"destination": "workshop"` on a stage to show the named location on the map in its
own dimension. For arrival, use `"goal": "MGOAL_GO_TO", "target": "workshop"`; a marker
alone does not require the player to go there.

When another location is part of the same rotated building, register it through
[`related_locations`](mission-json.md#register-targets-and-credit-interactions)
on the same assignment. To update a stage's named destination with mapgen, use
`update_mapgen` in that stage's `start` without an `om_terrain` override.

For a dialogue interaction, use an objective with `"goal": "MGOAL_INTERACT"`,
`"target": "engineer"`, and `"action": "inspect"`. Add
`{ "mission_interaction": { "target": "engineer", "action": "inspect" } }` to the response
that succeeds, not to the topic's entry or failure response. The notification matches the
actual NPC and only advances objectives currently active on the player's missions.

For a terminal download, declare a target of kind `terminal` and bind it with
`"mission_target"` on the mission mapgen computer. Use `MGOAL_INTERACT` with that target
and `"action": "download_software"`. Give the mission a top-level `item` for the
downloaded software and use the computer's existing `download_software` option. Only a
successful download to a USB drive counts; a terminal linked only by the legacy `target`
flag does not count.

A named furniture fixture can also credit `inspect` when examined. Use an existing
terminal menu option with action `mission_signal` when the interaction only needs to
confirm an operation and run authored objective effects.

## Deliver items

Use `MGOAL_DELIVER` with an `item`, a positive `count` (default 1), and a `recipient`
that names an NPC target. The recipient need not be the quest giver. Gate the NPC's
handover response with `{ "mission_delivery_available": "objective_id" }` and use
`{ "mission_deliver": "objective_id" }` as its effect. The player explicitly transfers
the items or charges from their own inventory. Use `"mission_item": true` to accept
only items tagged with this mission instance.

For a deposit, use `deposit` instead of `recipient` and name a `fixture` target. Bind an
open, usable container with `mission_target` on a `place_furniture` entry in a mission
mapgen update. The player examines that particular receptacle and confirms the transfer.
Items already on the ground or in the receptacle do not count.

Use `all_of` for multiple deliveries. A delivery can be a direct `any_of` alternative,
but cannot be inside a grouped alternative: a losing branch cannot undo a transfer.
See the [mission fixtures](../../tests/data/TEST_DATA/mission_stages.json) for examples.

## Escort a subject

Use `MGOAL_ESCORT` with a `target` of kind `npc` or `creature` and a `destination` of
kind `location`. Register a creature with `"mission_target"` on a mission mapgen
`place_monster` entry that spawns exactly one guaranteed creature and set `"friendly": true`
for escort subjects. The same
creature must arrive alive on the destination overmap tile in its dimension. The player
must accompany it unless the objective sets `"accompany": false`. Unloaded subjects do
not count as dead or present.

The death of a required escort subject fails the mission unless the stage sets
`"failure_next"` to a later stage. An `any_of` group stays active while another
alternative remains viable. A successful transition can use `"next_stage": "@complete"`
to skip recovery stages and proceed to normal mission reporting.

Use `follow_only` in the subject's dialogue for temporary following without recruiting
them. To end it at extraction, use `"end": { "effect_npc": "engineer", "effect": "stop_following" }`
on the escort stage, substituting the subject's named target. For a subject who should
wait at the arrival point, follow `stop_following` with `assign_guard` so they hold the
new position rather than returning to their old post.

## Rewards and completion

When standard effects are insufficient, add `"lua": "effect_id"` to a mission phase object
alongside its ordinary fields, for example:

```json
"end": {
  "effect": { "u_buy_item": "RobofacCoin", "count": 4 },
  "lua": "hub01_authorize_security"
}
```

The callback runs after the phase's standard effects. The same form works in mission start,
end, and failure, and in stage or objective phases that support an effect object. Follow
the [named effect lifecycle](write-bundled-lua.md#named-mission-and-dialogue-effects).

For staged acquisition, use `stages` instead of a top-level `goal`. Give each stage an ID,
a translated description, and an `objectives` tree. Use `all_of` when every child is
required, or `any_of` when one child is enough. Groups can nest. Each leaf has a unique ID
and a `goal`. `MGOAL_FIND_ITEM` takes an `item` and an optional positive `count`. Staged
acquisition records possession without taking the item; single-goal retrieval still consumes
the items at turn-in.

Stages advance in order unless the first matching `transitions` entry names a later
`next_stage`. A rule can check `completed_objective`, `mission_var: { "key": "...", "value": "..." }`,
and/or a dialogue `condition`. Put an unconditional fallback last; without one, an unmatched stage advances in
order. Every stage must be reachable through a success or failure route. A rule can check
objectives in the current or earlier stages, and only the winning branch of an `any_of`
group counts. The final stage unlocks reporting to the giver, or finishes the mission
automatically if it has no giver. Set `"report_to_giver": false` if the final objective
itself represents reporting.

Stages accept `start` and `end` effects in the same format as mission-level effects, and
objectives accept `end`. Objective effects inside `any_of` wait until that branch wins;
stage `end` effects run before transition rules are evaluated. Use
`{ "set_mission_var": "route", "value": "shortcut" }` to write a variable on the current
mission instance. Dialogue can query the selected mission with `mission_active`, `mission_stage_active`,
`mission_objective_active`, `mission_objective_complete`, and
`{ "mission_var": "route", "value": "shortcut" }`. Use `{ "mission_fail": true }` to
trigger the active stage's failure route (or fail outright if there is none). See the
[staged acquisition fixture](../../tests/data/TEST_DATA/mission_stages.json) for a complete definition.

For an unbound mission (`assign_mission`), keep NPC-specific exchanges in the resolving
dialogue: mission end effects otherwise address a placeholder NPC. Verify actual quantities;
bare `u_buy_item` adds `count - 1` to an item's default charges, while a container reward
uses the specified quantity. Verify an attempted early turn-in does not consume items or pay.

## Verify the mechanics

Run a [game data-load check](../../tests/README.md#choose-validation-by-change), then play
through the affected states. Check inventory, NPC dialogue, and lasting world changes when
returning after completion. Add a focused automated test only for a changed reusable mechanic
or a distinct technical regression, not for the authored quest.
