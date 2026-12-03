# Implement a quest

Use [quest design](design-a-quest.md) to decide why the quest matters. Then model the states
the player can reach: offer, accept, investigate, report, succeed, fail, and revisit where
applicable. Use [NPC dialogue](add-npc-dialogue.md) for the conversation and the mission
definition for goal and state. Search existing [mission definitions](../../data/json/npcs)
before creating a new mechanism.

## Offer and report

- Before adding mission responses, check `TALK_COMMON_MISSION.json` for shared responses on
  the same topic.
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

## Rewards and completion

For an unbound mission (`assign_mission`), keep NPC-specific exchanges in the resolving
dialogue: mission end effects otherwise address a placeholder NPC. Verify actual quantities;
bare `u_buy_item` adds `count - 1` to an item's default charges, while a container reward
uses the specified quantity. Verify an attempted early turn-in does not consume items or pay.

## Verify the mechanics

Run a [game data-load check](../../tests/README.md#choose-validation-by-change), then a named
case for the affected states. Check what happens when returning after completion, including
inventory, NPC dialogue, and any lasting world changes. Play through the changed scenes if
the automatic check does not establish that the objective is understandable.
