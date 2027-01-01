# Add NPC dialogue

Start from the NPC's `chat` ID and follow the shipped topic, not a copied field list.
[NPC setup](define-an-npc.md) owns how `chat` is selected; this page owns what happens when
the topic opens. For mission state, use [the quest implementation guide](implement-a-quest.md).

## Choose the line and responses

`dynamic_line` selects the NPC's line, not player response visibility. It does not accept a
top-level `or` like a response condition; follow a shipped conditional line of the same form.
Responses can use conditions, and their effects run after selection. A `speaker_effect` runs
when the topic is entered; a supplemental `talk_topic` needs at least one existing response
even if the supplement adds only `speaker_effect`. Check whether entering again would
repeat a side effect.

For standard mission turn-in, use `TALK_MISSION_INQUIRE`. It offers the appropriate
completion response when the objective is satisfied. For any non-failed mission,
“No, not yet.” returns to the preceding conversation without reporting completion,
handing over items, or applying effects. Failed missions still use their own response.
Use Escape to leave the conversation rather than adding a separate goodbye for deferral.

## Move existing residents

Use [Calvin's caravan](../../data/json/npcs/tacoma_ranch/NPC_ranch_foreman.json)
for a group that already lives in a planned surface settlement. The
[`relocate_npcs` dialogue effect](../../src/npctalk.cpp) searches existing overmaps
within 32 submaps of the `from_special` origin on the same level. Each `residents`
entry needs a unique NPC template (`npc`), first topic (`chat`) and distinct
north-facing tile (`x`, `y`). An optional translated `name` replaces the display
name. The destination `om_terrain` must be within three overmap tiles of the
speaker. Its rotation also applies to the arrival tiles.

Keep those tiles clear in the room's `mapgen_update`. The effect checks the entire
group and arrival spaces before applying the update, then moves the original NPCs
into the speaker's faction. Use `on_success` with one `u_add_var` to record the move.
Condition the next line on that value and leave the response available for retry
if the move fails. Only use room updates that cannot partially apply and then fail.

A single string `mapgen_update` dialogue effect also accepts that `on_success`
object. For [persistent furnishings](../../data/json/npcs/tacoma_ranch/tacoma_return_visits.json),
check for the unset variable on topic entry. A failed update can then retry when
the player returns. An unconditional speaker sentinel would consume that opportunity.

## Named Lua effects

Use a named callback only for an action the standard dialogue effects cannot express. For
example, use `"effect": { "lua": "activate_prototype" }`, or place `{ "lua": "activate_prototype" }`
among the entries of an effect array. The engine executes it at that point in the array; the
topic and conditions remain in JSON. Register the name in `game.dialogue_effect_functions`
during preload as described in [named mission and dialogue effects](write-bundled-lua.md#named-mission-and-dialogue-effects).

## Validating dialogues

Keeping track of talk topics and making sure that all the topics referenced in responses are
defined, and all defined topics are referenced in a response or an NPC's chat, is very tricky. There
is a python script in `scripts/dialogue_validator.py` that will map all topics to responses and vice
versa. Run it from the repository root with a directory path; the script scans it recursively:

```sh
python3 scripts/dialogue_validator.py data/json/npcs
```

Inspect the printed diagnostics even if the script exits successfully. If the base data already
reports diagnostics, compare with the unchanged baseline to check for regressions.

Run a [game data-load check](../../tests/README.md#choose-validation-by-change) after formatting.
JSON syntax alone will not catch a topic definition placed inside a response array. Check
the branch before and after the triggering condition in the actual conversation. Verify
the side effect and subsequent state, not just that the choice appears.
