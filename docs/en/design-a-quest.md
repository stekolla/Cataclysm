# Design a quest or NPC story

Decide what the player should do, learn, or change before choosing mission goals. A brief
conversation may be the right size for a personal story. Use a quest when the player has
something worth doing that a conversation alone cannot deliver. This page is for designing
that experience; use the [authoring workflow](implement-a-quest.md)
to implement and test the mission state.

## Quest design philosophy

The goal is to create interesting player experiences, not elaborate quest definitions.
Quest systems should enable better gameplay without dictating its structure.

### Narrative complexity

Keep the premise, objective, and resolution straightforward by default. Linear progression
is often preferable. Reserve branching narratives, alternative endings, and lasting
consequences for decisions that meaningfully affect characters, factions, or the world.
Before adding an alternative outcome, account for the downstream writing and implementation
it requires. Support for branching is not itself a reason to use it.

### Gameplay complexity

Define what the player needs to accomplish, not how they must accomplish it. Let combat,
stealth, exploration, equipment, and character skills offer different ways to reach the same
outcome without tracking each approach as a separate objective or branch. Require a specific
mechanic only when it serves a clear gameplay or narrative purpose. A well-designed encounter
can make a simple objective interesting.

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

## Tell the story through the environment

Prefer showing what happened over having an NPC explain it. Use the environment to
communicate events, history, and consequences through:

- Building layouts and their condition.
- Corpses, equipment, and discarded belongings.
- Damage, contamination, and other physical evidence.
- Creature placement and behavior.
- Documents, terminals, and surviving records.
- Visible changes resulting from player actions.

Keep optional discoveries out of tracked progression. A player who explores thoroughly can
learn more and draw their own conclusions; another should be able to complete the objective
without investigating every detail.

## Keep the path open

Require another quest only when its result makes this scene possible. Let the player decline
without losing unrelated services. Decide whether an already visited site, recovered item,
or defeated threat should count. Where a request can fail, decide what the NPC can learn
about it and which follow-up opportunities still make sense.

## Vary the pace across the questline

Short retrieval assignments, deliveries, conversations, and straightforward encounters
belong alongside larger adventures. Judge variety across the questline rather than trying
to make every quest mechanically distinct or narratively significant. Several consecutive
trips with the same action and no new information will feel repetitive, but added
complexity is not the answer by itself.

For a long storyline, outline which steps are required, which are optional, and where the
player receives a payoff before the end.

For an [expedition](late-game-progression-and-expeditions.md#plan-the-expedition-and-the-return),
write down one fact the player can learn before departure that changes their plan, and
one discovery worth bringing home. Give a skill or a trusted contact a chance to change
what the player understands or can attempt. If the player already knows the answer,
let them use it. Send them back to the same site only when the discovery changes the work,
such as returning with lifting gear to recover a machine they previously inspected.

## Fit rewards into faction progression

Account for travel, risk, consumables, carrying capacity, and time, not just the turn-in.
Offer something useful when the quest is likely to be completed. A reward that the player
had to acquire to finish the quest is usually too late.

Consider the broader game economy. Research, development, and faction advancement can
unlock merchandise, services, information, or access. Do not automatically award every
piece of equipment involved in a quest; use merchants for ongoing access where appropriate.
Give equipment directly when it serves the narrative, enables gameplay, or marks a
meaningful milestone.

## Hand off to implementation

For a substantial story, record the premise, involved people and locations, scene sequence,
supported outcomes, and the dependencies that another contributor needs to preserve.
For each scene, write the observable result before selecting a technical mechanism:
what becomes knowable, what changes, and what a player can do next.

Use the simplest implementation that delivers that experience. A single objective can be
enough. Add stages when the player's objective changes meaningfully, not to track
intermediate actions. Use composable objectives only when the completion requirements call
for them.

Prefer existing game systems and declarative content in the
[authoring workflow](implement-a-quest.md). Use Lua only when specialized behavior is justified
and existing mechanisms are insufficient. Before adding a capability, identify the scene it
enables; do not add functionality just to exercise what the quest system can do.

## Review the design

Before finalizing a quest, consider:

- What makes the experience interesting to the player?
- Can existing game systems provide the intended gameplay variety?
- Can the environment communicate more of the story?
- Does each required objective or stage serve a meaningful purpose?
- Do alternative outcomes justify their downstream consequences?
- Would a simpler implementation deliver substantially the same experience?

Remove complexity that does not materially improve the player experience.

## Play through the experience

After functional validation, try a normal playthrough and the most likely out-of-order
or refusal path. If possible, have someone try it without the design brief. Ask what made
them continue, what they thought the NPC wanted, how they knew where to go, and what they
believed had changed. If they reached the turn-in but could not answer those questions,
fix what they can see, hear, or infer before adding more exposition or objectives.
