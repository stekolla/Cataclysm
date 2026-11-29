# Authoring NPC dialogue and quests

Use this guide to turn a quest outline into mission data, dialogue, and world changes. Start
with [Designing Quests and NPC Stories](../../../dev/design/quests_and_npc_stories.md) if you
are still deciding what should make the player curious, what they should learn, or why this
character would ask for help. A working mission proves that its mechanics run, not that the
story is clear or worth playing.

Use the [mission JSON reference](../reference/creatures/missions_json.md) and
[NPC dialogue reference](../reference/creatures/npcs.md) for exact syntax and supported behavior.

## Plan the quest's states

For each scene, record how the player reaches it, what action or condition moves the quest
forward, and what the player can see afterward. Sketch the offer, active objective, completion,
and any refusal or failure paths before writing dialogue branches. Note which services and
other quests should remain available in each state.

Check whether a player can arrive with the work partly done, lose a required item, or find a
contact unavailable. Decide which cases should still allow completion. If a failure should
close off later work, encode that deliberately rather than relying on an unreachable topic.

Boris needs five volunteers to clean up the Refugee Center's back bay. The offer and advice
point to guards, merchants, and refugees. Players can find different people to meet the same
goal; the author does not need a separate mission for each recruitment route.

## Choose existing mechanisms

Map each player action and visible consequence to the simplest supported behavior that
preserves it. An incidental conversation can use talk topics without a mission.

| Requirement                                                 | Mechanism to check                                              |
| ----------------------------------------------------------- | --------------------------------------------------------------- |
| Record information or decisions                             | Player and NPC dialogue variables                               |
| Complete after a condition established across conversations | `MGOAL_CONDITION` with dialogue conditions and persistent state |
| Show different dialogue by quest state                      | Dialogue conditions and talk topics                             |
| Offer persuasion, intimidation, or deception                | Dialogue trials                                                 |
| Reveal skill-dependent information                          | Skill conditions and dialogue                                   |
| Recover evidence                                            | Mission-specific items                                          |
| Send the player to an authored location                     | `assign_mission_target`                                         |
| Place an encounter                                          | Mission mapgen                                                  |
| Track a combat objective                                    | Existing monster and NPC mission goals                          |
| Change a location                                           | `update_mapgen`                                                 |
| Change a merchant's stock                                   | NPC class changes                                               |
| Change relationships                                        | NPC opinion and faction effects                                 |
| Deliver a reward                                            | Mission completion effects                                      |

If mission completion already records the state you need, check it instead of adding a second
flag. A new service at one settlement does not need a simulated settlement economy, and an NPC
remembering a favor does not need a generic reputation system. If no existing mechanism
preserves the intended experience, [revisit the design or justify the missing capability](../../../dev/design/quests_and_npc_stories.md#13-let-the-experience-drive-the-implementation).

## Implement the offer and conversation

Keep trading, available work, and progress reports close to the main conversation. Use authored
topic transitions for follow-up questions that open new branches, decisions, negotiations, quest
interactions, and gradual disclosure. Use shared responses where appropriate. Keep actual
accept-or-decline choices and use conditions to preserve when players discover information.

Quest acceptance should communicate the objective, necessary instructions, and relevant advice
as part of the acceptance exchange. Do not require players to select additional generic questions
to obtain information necessary to complete a quest.

Equipment provision should be an intentional part of individual quest design, not a generic
post-acceptance negotiation.

Use an inline `reply` for an optional question that leaves the conversation in the same context.
The player can read the answer and choose again immediately. Previously discussed replies remain
selectable while their authored conditions are met.

```json
{
  "type": "talk_topic",
  "id": "EXAMPLE_INFORMATION_MENU",
  "allow_back": true,
  "dynamic_line": "What would you like to know?",
  "responses": [
    { "text": "How are supplies holding up?", "reply": "We're managing." }
  ]
}
```

A `reply` accepts the same string, random array, or conditional object as `dynamic_line`.
Keep availability conditions, switches, defaults, and conditional player text on the response.
Use top-level effects and opinions as needed, chiefly to record knowledge. On selection, the game
applies the response effects once, evaluates the reply if dialogue continues, then regenerates the
options with current state. Keep transactions and consequential choices in explicit branches.
A response with `reply` cannot also contain `topic`, `success`, `failure`, or `trial`.
Repeat responses currently require authored transitions.

Set `allow_back` on informational submenus where returning to the parent is safe. Backspace resumes
an eligible parent after an ordinary player-driven transition. The conversation root, automatic
startup contexts, and consequential branches should use their authored flow. Back leaves committed
choices in place. Escape leaves any response screen, and natural farewells can still use
`TALK_DONE`.

Backspace and Escape are optional navigation shortcuts and escape mechanisms, not substitutes for authored conversation flow. A normal conversation must be navigable using its presented responses alone. Optional informational questions should use inline replies and remain in context. Every subject menu must provide a natural response to return to its parent or change the subject. One such response per menu is appropriate; do not require an acknowledgment or return after each individual informational answer. Preserve explicit accept/decline choices for decisions. A resolved or declined offer should return to a useful conversation context, not leave an empty response list or force an unrelated farewell. An intentional dismissal, hostile outcome, departure or activity handoff may end dialogue.

Significant first encounters should establish the NPC's identity or explain why they are
addressing the player. Skip mandatory small talk on return visits, and keep available
services and active quests accessible even on the first visit.

For example, a nested information menu can have these responses:

```json
[
  { "text": "When do you open?", "reply": "At dawn." },
  { "text": "I'd like to ask about something else.", "topic": "TALK_NONE" }
]
```

In a nested offer, both choices can return to the same parent:

```json
[
  { "text": "I'll take the job.", "effect": { "add_mission": "MISSION_EXAMPLE" }, "topic": "TALK_NONE" },
  { "text": "Not right now.", "topic": "TALK_NONE" }
]
```

`TALK_NONE` pops the dialogue stack. Built-in topics use category-aware popping, so verify
where each choice leads. Naming an ancestor topic pushes a new frame rather than popping
back to it.

A normal topic entry displays the opening line and runs the entry speaker effects. These can run
again on deliberate re-entry under the existing sentinel rules. Inline replies, Back, paging,
and redraws skip the opening line and entry effects.

Gate each line on the event that makes it true. At the Refugee Center, Milton's clearing
mission and the opening of Boris's workshop are separate milestones. Accepting a job is not
the same as completing it. Check what residents say between milestones, and keep unaffected
topics and services accessible.

Read both sides of the exchange in order. Check that the player's response makes sense after
the line they actually see and that return visits don't replay introductions unnecessarily.

## Keep the objective clear in the journal

Dialogue conveys why the work matters and what the NPC is promising. The journal lets players
resume after a break. Give them the objective, a place to start, any required quantities or
conditions, whom to report to, and the promised outcome. Avoid giving away discoveries the
player is meant to make on site.

For example, Dana can say:

> My family kept that starter alive for generations. I left it at the bakery when I ran.
> Bring it back, and in a couple of weeks I'll have better bread to sell you.

The journal can give directions without repeating the family history:

> Find one jar of Dana's family sourdough starter in the right-hand fridge at the marked
> bakery. Return it to Dana at the Refugee Center.
>
> Reward: Dana sells improved sourdough after two weeks.

## Implement rewards and lasting changes

Grant the promised reward on completion rather than hiding it behind a second dialogue
option. Say before acceptance whether a service costs money or only becomes available later.
If stock changes at the next restock, explain the delay. Don't describe a facility as
operational if the player can't use what it was built to provide. For cash or faction currency,
use the [merchant economy guide](postapoc_price_guide.md) to check what the payment buys.

Keep ordinary trade separate from mission rewards. At the Occupied Lumbermill, the manager
sells lumber from the start. The jobs improve the crew's quarters, machinery, and perimeter.
Tacoma's foreman can mark the mill as an optional lead; the player can still bring planks from
any source.

The Scrap Yard's salvage trade is also open from the start. Its trader's retrieval jobs place
their items only at the selected warehouse and military helipad. The repaired rifle is a
one-time quest reward, not part of the trader's stock.

## Verify the mechanics in game

Use the [testing guide](../../../dev/guides/testing.md) and the
[dialogue validator](../reference/creatures/npcs.md#validating-dialogues). The validator checks
topic links, not whether the player can complete the quest or understand it. Use existing
repository patterns for data validation and relevant gameplay tests.

Play through the offer, objective, turn-in, and return visits. Verify that:

- The offer appears when intended, with no unnecessary prerequisites.
- The journal and markers point to the right objective, and supported alternative routes work.
- Refusal, failure, and out-of-order actions leave the intended dialogue and services available.
- The turn-in recognizes the right state and delivers the reward and world changes as promised.
- Subsequent visits show the correct dialogue and make any new service usable at the expected time.

A separate [player-experience review](../../../dev/design/quests_and_npc_stories.md#step-8-play-through-the-experience)
asks whether players understood the situation, found it worth pursuing, and noticed what changed.
