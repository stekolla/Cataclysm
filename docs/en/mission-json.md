# Mission JSON reference

Use `type: "mission_definition"` and a unique `id`. Every definition has a translated
`name`, integer `difficulty`, and `value`. `description` describes the whole
mission; `reward_description` can describe a reward that isn't inferred from the
mission's `end` effects. See [quest state and rewards](implement-a-quest.md) for dialogue and
testing guidance.

## Single-goal retrieval

This is a complete definition for a mission assigned by an authored effect:

```json
{
  "type": "mission_definition",
  "id": "MISSION_EXAMPLE_NAILS",
  "name": "Bring ten nails",
  "description": "Recover ten nails for the repair.",
  "difficulty": 0,
  "value": 0,
  "goal": "MGOAL_FIND_ITEM",
  "item": "nail",
  "count": 10
}
```

For an NPC offer, use the existing `origins` and mission `dialogue` fields; see the
[bundled mission definitions](../../data/json/npcs). Single-goal missions retain their
existing item consumption, hooks, and reporting semantics.

### Completion response

In a mission's `dialogue` object, `completion_response` is an optional translated player line
for successful turn-in through `TALK_MISSION_INQUIRE`. It replaces the default completion
wording without changing the conditions or effects. Omit it to keep the goal-specific response.
The separate `success` field is the NPC's reply after turn-in. See
[Return Field Data](../../data/json/npcs/robofac/NPC_ROBOFAC_INTERCOM.json) for an example.

For a single-goal `MGOAL_COMPUTER_TOGGLE` using an existing shared terminal, set
`computer_action` to `complete_disable_external_power` or `repeater_mod`. Use a
named terminal and a staged objective when only one particular terminal should count.

## Stages and branching

Use `stages` instead of `goal`. The first stage is the entry point. Every stage
requires an `id`, translated `description`, and `objectives` tree. Use a unique `id`
for every leaf. A group has exactly one of `all_of` and `any_of`, may contain other
groups, and may give itself an `id`. A leaf may supply a translated `description`
when the default journal text is not specific enough.

Stages may include `destination` (a named `location`), `start`, `end`, `transitions`,
and `failure_next`. A named destination controls the active map marker, not the
condition for arrival. A stage without a destination clears the active marker.
Objectives and groups can have `end` effects. Effects inside an alternative run
only once it wins.

Each entry in `transitions` requires `next_stage`. Entries can combine
`completed_objective`, `mission_var` (`key` and `value`), and a dialogue `condition`.
Conditions see the assigned avatar, mission context, and giver when available.
Stage `end` effects run before the first matching transition is selected. Put an
unconditional entry last. Without a match, progression is sequential. Destinations
must be later stages or `@complete`. `failure_next` accepts a later stage only;
without it an impossible stage fails the mission. `report_to_giver` defaults to
`true`; set it to `false` when no separate report is needed. If the mission has
a giver, automatic reporting waits until the game can resolve that NPC so it can
apply reputation and offer any follow-up.

The [staged acquisition fixture](../../tests/data/TEST_DATA/mission_stages.json)
is a loadable example of nested `all_of`/`any_of` groups, competing branches,
conditional transitions, variable writes, and objective and stage effects.

## Objective fields

| Goal                                                  | Stage-specific fields                                                                                           |
| ----------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `MGOAL_FIND_ITEM`                                     | `item`, optional positive `count` (default 1). Records possession without consuming items.                      |
| `MGOAL_FIND_ANY_ITEM`                                 | Any item tagged for the current mission instance.                                                               |
| `MGOAL_FIND_ITEM_GROUP`                               | `item_group`, optional `count` and `required_container`. Does not consume items.                                |
| `MGOAL_GO_TO` / `MGOAL_GO_TO_TYPE`                    | Named `location` as `target`, or overmap terrain type as `destination`, respectively.                           |
| `MGOAL_FIND_NPC` / `MGOAL_TALK_TO_NPC`                | An NPC `target`; opens a conversation with that NPC.                                                            |
| `MGOAL_RECRUIT_NPC` / `MGOAL_RECRUIT_NPC_CLASS`       | An NPC `target` or `recruit_class`, respectively.                                                               |
| `MGOAL_FIND_MONSTER` / `MGOAL_KILL_MONSTER`           | A named creature `target`.                                                                                      |
| `MGOAL_KILL_MONSTERS`                                 | A nonempty array of distinct named creatures as `targets`.                                                      |
| `MGOAL_ASSASSINATE`                                   | A named NPC `target`.                                                                                           |
| `MGOAL_KILL_MONSTER_TYPE` / `MGOAL_KILL_MONSTER_SPEC` | `monster_type` or `monster_species` and positive `count`; counts from stage activation.                         |
| `MGOAL_KILL_NEMESIS`                                  | A nemesis death while this objective is active.                                                                 |
| `MGOAL_INTERACT`                                      | `target` and `action` matching an authored interaction.                                                         |
| `MGOAL_COMPUTER_TOGGLE`                               | A terminal `target` with a `mission_signal` option.                                                             |
| `MGOAL_DELIVER`                                       | `item`, `count` (default 1), `recipient` (NPC) or `deposit` (fixture), optional `mission_item` (default false). |
| `MGOAL_ESCORT`                                        | NPC or creature `target`, a named location `destination`, and `accompany` (default true).                       |
| `MGOAL_CONDITION` / `MGOAL_NULL`                      | A dialogue `condition` or no additional fields, respectively.                                                   |

A delivery can be a direct `any_of` child, but not inside a grouped alternative:
an irreversible transfer cannot be undone if that branch loses.

## Register targets and credit interactions

Declare names in the mission's `targets` object, then register an actual entity or
position on the mission instance. These bindings are independent of another instance
of the same definition.

| Kind       | Registration                                                                                                                                                                                |
| ---------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `location` | `register_as` on `assign_mission_target`.                                                                                                                                                   |
| `npc`      | `mission_target` on `place_npcs`, `register_mission_giver` in a mission effect, or `bind_mission_npc` on `assign_mission_target`.                                                           |
| `creature` | `mission_target` on a single guaranteed `place_monster` entry. Escort creatures must be friendly and arrive as live creatures.                                                              |
| `terminal` | `mission_target` on a mapgen computer, or `bind_mission_terminal` for an existing console. Use `download_software` with a top-level mission `item`, or a confirmed `mission_signal` option. |
| `fixture`  | `mission_target` on an exact `place_furniture` entry in a mission mapgen update. Use action `inspect`, or use the fixture as a `deposit`.                                                   |
| `item`     | `mission_target` on a single inactive `place_item` entry. Use its activation method ID as the action.                                                                                       |

Both single-goal and staged missions can declare named `targets`. An
`assign_mission_target` effect can also register `related_locations`. For a fixed
site, use `register_as` and `site_anchor` to register the overmap tile of a
[named position](place-a-location-on-the-overmap.md#name-important-places-inside-a-site).
Existing entries can instead use `register_as`, `om_terrain`, and a north-facing
`[x, y, z]` `offset` relative to the selected terrain. The computed tile must match
the requested terrain type and orientation. Related locations do not search for a
second site.

For a simple reveal, `reveal_om_ter` accepts a terrain type. Use
`{ "any_of": ["first_type", "second_type"] }` to search several types together, for example when
layouts share a mission target. A bare array instead chooses one type at random before searching.

Bind an existing console as part of `assign_mission_target`, without rebuilding the computer:

```json
"bind_mission_terminal": {
  "target": "terminal",
  "site_anchor": "operations_terminal",
  "name": "Install authorization"
}
```

`site_anchor` must identify a map square, not only an overmap tile. For a console
without a site anchor, use `position`, a north-facing local map-square coordinate
in the selected overmap tile. Target selection skips sites without a working console at
the resolved position. The binding uses the
tile's rotation and dimension and preserves the console's security, options, and failures.
The added `mission_signal` option is shown only while its named objective is active.
The mission never builds a replacement console.

Use `"bind_mission_npc": { "target": "guide", "template": "existing_guide" }` on
`assign_mission_target` to register an existing live NPC. It requires exactly one NPC
of that template on the selected overmap tile and floor. The binding preserves the
NPC's identity and never spawns a replacement. Resolve it before the NPC leaves the
tile. A later stage can use the saved reference even when the NPC is away from the site.

An NPC offer resolves `start.assign_mission_target` before acceptance when the goal is
`MGOAL_GO_TO`, the start includes a map update, or the target registers a location,
related locations, a console, or an existing NPC. If no usable site is found, the offer stays available
and start effects do not run. Assignments without a giver have no offer to retry and
fail instead. Other markers are optional. For example, a player can still visit any
matching terrain for `MGOAL_GO_TO_TYPE` even if the giver cannot suggest a location.

To reveal a registered location later, use
`"reveal_mission_location": { "target": "workshop", "radius": 1 }` in the later phase.
The radius defaults to one. In the planned primary world, the effect also attempts to
reveal the road route from the player. A missing registration leaves the map unchanged.

Use `location` inside `update_mapgen` to update a registered mission location in its
own dimension. It is an alternative to `om_terrain`, not a fallback search. Without either
field, the update uses the current mission destination. These options work for both inline
updates and named `mapgen_update_id` definitions.

Set `"require_success": true` on each `update_mapgen` entry that the mission depends
on. Once assigned, a missing update destination or rejected start update fails the mission before
stage zero. At stage start, stage completion or objective completion it takes the
stage failure path. The phase stops at the first required failure. Phases with required
updates apply dialogue effects and the Lua callback only after the updates succeed.
Vehicle collision checks default to enabled for required updates. Use
`cancel_on_collision` to override that preflight. Earlier changes remain in the world
after a failure, so avoid replaying a partially applied update.

Use [guaranteed exact placements](add-a-building-layout.md#place-items-monsters-and-vehicles)
for indispensable retrieval items. A type-based objective still accepts an item of the
requested type. Use `mission_target` when the objective needs a specific instance. It
implies a guarantee and requires one inactive item. A nearby valid tile can receive
overflow. A duplicate binding, invalid item, blacklist entry or lack of space fails the
update. The guarantee applies at creation only. Losing an item does not regenerate it.

For a site that already contains a copy, use `"unless_item_present": "record_id"` on
the individual mission map update that places a replacement. The entire update is
skipped when the avatar carries that item or when it is on the target overmap tile,
including inside containers there. This check runs when the phase runs and does not
search remote stashes, NPC inventories, or vehicle cargo. Use a separate update
for any changes that must happen even if a copy exists.

To let a contact recheck missing evidence, use a dialogue response with a guarded
`mapgen_update` object. See [Ruth's search](../../data/json/npcs/tacoma_ranch/tacoma_last_seeds.json).

```json
{
  "effect": {
    "mapgen_update": {
      "mission": "MISSION_TACOMA_LAST_SEEDS",
      "unless_item_present": "tacoma_keene_seeds",
      "mapgen_update_id": "tacoma_restore_keene_seeds"
    }
  }
}
```

Use the same item-only update as the mission start. This targets the first active
assignment of that type in its destination dimension. If an older assignment lacks
a marker, it tries the definition's target preparation first. The check preserves
the journal entry and skips placement when the item is carried or still at the site.
Limit the offer to the search phase, before any change of destination. Do not use it
to replay other mission effects or replace evidence bound to a specific instance.

Mission phase `effect` entries normally use the quest giver as the dialogue NPC.
Set `effect_npc` to a previously registered named NPC target to run those effects
on that NPC instead. This does not change the mission giver or the Lua callback's
arguments.

Item activation credits a successful transformation or an action that reports a
positive use result. Methods that do neither are not suitable. For an NPC, credit a
completed action using
`{ "mission_interaction": { "target": "engineer", "action": "inspect" } }`
on the successful dialogue response. For NPC delivery, use `mission_delivery_available`
as a response condition and `mission_deliver` as the effect; both take the objective ID.

Use `set_mission_var` and `mission_var` to write and test mission-instance values.
See the [mission fixtures](../../tests/data/TEST_DATA/mission_stages.json) for separate
named interaction, deposit, terminal delivery, and escort definitions. Register
targets during initialization or at the stage where they enter the story. Do not
reveal a future destination or subject in an earlier stage's description.

For a scene that places a convoy or other large wreck, set `require_no_vehicles` to
`true` inside `assign_mission_target`. The search loads candidate tiles on assignment
and skips occupied sites, including a preplanned road with an existing vehicle.
Keep normal collision checking on the required map update. This option cannot be
combined with `om_terrain_replace` because inspecting vehicles would generate the
original terrain before replacement.

An active assignment with `report_to_giver: false` skips the automatic progress
question at the start of a conversation. Put any required delivery on the recipient's
normal dialogue menu so the player can hand over evidence immediately.
