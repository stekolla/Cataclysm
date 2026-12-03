# Design a quest or NPC story

Decide what the player should do, learn, or change before choosing mission goals. A brief
conversation may be the right size for a personal story. Use a quest when the player has
something worth doing that a conversation alone cannot deliver. This page is for designing
that experience; use the [authoring workflow](implement-a-quest.md)
to implement and test the mission state.

## Find a reason for the story to happen here

Read the established dialogue, nearby missions, map, and
[faction and settlement roles](design-a-faction-or-settlement.md). Write down what each person
wants, what they know, and what they would do if the player never appeared. Give the
requester a reason to ask a stranger and the player a reason to help beyond the payout.
Do not invent a backstory that conflicts with shipped content to justify a new objective.

A clinic asking for five generic tools could belong anywhere. A mechanic tracing a
repeated fault to salvaged parts can expose a local supply problem and give the player
a decision about whether to repair the equipment or warn the people relying on it.
If the same objective and dialogue could be moved to another settlement unchanged,
look for a more specific situation before adding more stages.

## Outline playable scenes

For each scene, note the place, what the player can do, what they can learn, and what
changes afterward. Do not add a stage just to send the player back to the quest giver.
Give every required trip or hand-in a purpose beyond checking progress.

- **Investigation:** Start with what happened. Work backward from surviving evidence,
  different accounts, and what each person knows or conceals. A clue should support
  an inference, not just increment a counter. If a specialist can recognize a clue,
  decide what another character could learn by exploration or conversation instead.
- **Choices:** Give the player enough information to make a decision. A small change
  to a relationship, service, or later conversation can be sufficient if the player
  can see what changed. Do not duplicate every downstream scene for a choice whose
  meaningful consequences are local.
- **Dialogue:** Give NPCs different motives and ways of speaking. A request can explain
  a destination or constraint without sounding like a journal entry. Account for
  return visits: someone affected by the outcome should not keep talking as if it
  hasn't happened.
- **Rewards:** Consider travel, risk, consumables, carrying capacity, and time, not
  just the turn-in. Offer something useful when the quest is likely to be completed.
  A reward that the player had to acquire to finish the quest is usually too late.

## Keep the path open

Require another quest only when its result makes this scene possible. Let the player decline
without losing unrelated services. Decide whether an already visited site, recovered item,
or defeated threat should count. Where a request can fail, decide what the NPC can learn
about it and which follow-up opportunities still make sense.

For a long storyline, outline which steps are required, which are optional, and where the
player receives a payoff before the end. Compare the outline with neighboring quests: a
standalone retrieval can work, but several consecutive trips with the same action and no
new information will feel repetitive.

## Hand off to implementation

For a substantial story, record the premise, involved people and locations, scene sequence,
supported outcomes, and the dependencies that another contributor needs to preserve.
For each scene, write the observable result before selecting a technical mechanism:
what becomes knowable, what changes, and what a player can do next. Use the existing
mechanisms in the [authoring workflow](implement-a-quest.md) when
they produce that result. If not, identify the missing capability and the scene it enables
before adding a new system or substituting a generic objective.

## Play through the experience

After functional validation, try a normal playthrough and the most likely out-of-order
or refusal path. If possible, have someone try it without the design brief. Ask what made
them continue, what they thought the NPC wanted, how they knew where to go, and what they
believed had changed. If they reached the turn-in but could not answer those questions,
fix what they can see, hear, or infer before adding more exposition or objectives.
