# Designing Factions and Characters

_Cataclysm: Fault Lines - narrative design guide_

## Purpose and scope

Use this guide before creating or substantially revising a human faction, settlement population, recurring NPC, or story involving several members of a community. It describes **how to make narrative decisions**. It does not replace the quest design guide or the JSON authoring references.

The aim is a world populated by people who had lives before the Cataclysm, made different choices during it, and now face pressures they did not choose. Factions are organizations and social arrangements made from those people, not collections of identical quest givers. Their goals, institutions, and circumstances should make new character and story ideas more _likely_, without prescribing every individual's personality.

The design sequence is:

**World and history -> faction -> location/community -> people and relationships -> situations -> player experience -> implementation.**

Do not reverse this process by inventing a mission objective and then assigning a convenient backstory to whichever NPC happens to offer it. A straightforward exploration or recovery quest may need little narrative elaboration, but it should still make sense for the person and place.

Read alongside:

- [Factions, Settlements, and Regional Recovery](factions_and_settlements.md) - regional gameplay roles, specialization, cooperation, and progression.
- [Designing Quests and NPC Stories](quests_and_npc_stories.md) - player experience, scenes, narrative techniques, choice, and rewards.
- [Faction and Settlement Design](../../mod/json/guides/faction_and_settlement_design.md) - applying regional design to locations and services.
- [Authoring NPC Dialogue and Quests](../../mod/json/guides/dialogue_and_quest_design.md) - implementation, states, and validation.

## 1. Distinguish organizations, places, and people

A **faction** is an affiliation or organization with shared interests. It may have leadership, membership rules, and several sites; or it may be a loose label applied to independent survivors.

A **settlement or location** has a geography, population, material circumstances, and gameplay role. Different factions may operate in the same place. A location is not necessarily a faction headquarters.

A **character** has a history, relationships, preferences, limitations, and motives of their own. They need not endorse everything their faction does. A person may belong to a faction because of employment, refuge, family, coercion, or temporary convenience.

Separate these levels when making decisions:

| Level          | Question                                                       | Example                                                                                  |
| -------------- | -------------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| Regional world | What systems have collapsed, and what needs remain?            | Food, safe travel, communication, trade, and legitimacy.                                 |
| Faction        | What do members collectively try to achieve?                   | The Old Guard tries to maintain organized security and institutional continuity.         |
| Location       | Why is this site here, and what can it actually support?       | An isolated military post lacks its former supply chain.                                 |
| NPC            | How does this person interpret and respond to those pressures? | An NCO worries about lives; a civilian mechanic worries about keeping one truck running. |
| Story          | What situation results, and what can the player do?            | A repair plan conflicts with an order to conserve scarce parts.                          |

Avoid two opposite errors: making all characters mouthpieces for faction policy, or making a faction's members so interchangeable that affiliation changes nothing.

## 2. Establish what is true before inventing more

Consult the relevant faction profile, existing NPC dialogue, missions, maps, and lore. Record the difference between an in-world fact, someone's belief, and a proposed direction.

Use the following status vocabulary in profiles and design proposals:

| Status               | Meaning                                                                                                               | Contributor rule                                                                               |
| -------------------- | --------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------- |
| **Established**      | Already supported by shipped game content or an explicit settled design decision. Specify which kind when it matters. | Preserve it. If sources conflict, document the conflict; do not silently choose a replacement. |
| **Design direction** | Adopted guidance for future writing, not necessarily a fact that has happened in the game.                            | Use to guide new content. Do not make every character describe it as completed history.        |
| **Proposal**         | An illustrative or unapproved possibility.                                                                            | Do not implement or canonize without review.                                                   |
| **Open**             | An unresolved question or gap in available evidence.                                                                  | Keep the uncertainty visible; do not improvise a definitive answer.                            |

Shipped dialogue may establish only that _a speaker claims_ something. For instance, a military officer's assurance that central command will restore order is a statement of the officer's belief unless the world itself corroborates it.

When documents disagree, use this procedure:

1. Record the specific claims and their sources.
2. Identify whether the conflict is between an implemented fact, design intent, dated lore, or a character's limited perspective.
3. Preserve the player-facing existing state until a change is agreed.
4. Escalate any consequential retcon or new faction-wide historical claim for design approval.

Do not resolve uncertainty by filling every blank in the lore. Unknowns can be useful, especially for fragmented organizations.

## 3. Build a faction's social model

A faction profile should describe the following. For a single trader or loose affiliation, keep it short rather than inventing an unnecessary government.

### Origin and membership

How did the group form? Was it an institution before the Cataclysm, a family, an ad hoc alliance, a collection of evacuees, or a network of independent specialists? Why did people join? Who can leave? Distinguish founding members from later recruits and people under the group's protection but not in the group.

### Circumstances and capabilities

What people, territory, tools, equipment, food, information, and connections does it actually have? What has it lost? Which activities can members perform competently, and which require improvisation? Don't use a military label as proof of unlimited ammunition or a farming label as proof of agricultural expertise.

### Goals and priorities

Separate immediate necessities, medium-term ambitions, and ideals. Ask what the group would sacrifice to protect each priority. Goals can be inconsistent: a group may want to welcome survivors and also fear the cost of another mouth to feed.

### Organization and legitimacy

Who gives orders? Why do others accept them? Is authority based on rank, skill, ownership, kinship, consent, scarcity, or force? Which decisions are made formally, and which are made by whoever is available? Distinguish the organization's _claimed_ authority from the territory and loyalty it actually controls.

### Culture and internal tension

What behaviors earn respect? What do people complain about? What do veterans teach newcomers? What rules are followed only out of habit? Identify at least two credible, potentially conflicting viewpoints. Do not invent a civil war just to demonstrate disagreement.

### Relations to the outside world

Which other groups are suppliers, clients, allies, rivals, or strangers? What is each side exchanging? Does cooperation compromise independence? These relationships should follow geography and need; do not make every faction part of one required regional quest chain.

### Trajectory

What is the faction trying to become, and what would success or failure plausibly look like? Treat intended progression as **design direction** until implemented. A faction's future is not predetermined just because its leaders have a plan.

## 4. Design populations, not occupational stereotypes

Before naming NPCs, sketch a plausible _mix_ of people at the site. Consider:

- Founders and people who joined later.
- Skilled professionals, apprentices, and untrained workers.
- People committed to the mission and people there mainly for protection or food.
- Leaders, workers, dependents, guests, and temporary associates.
- People whose pre-Cataclysm skills transfer well and people whose skills do not.
- Personal relationships that existed before membership, and new ones formed under pressure.

This is a plausibility exercise, **not a quota**. A one-person yard needs one convincing specialist, not a miniature civic government. A large settlement needs a varied community, not necessarily one named representative of every profession.

**Competence follows experience, not current assignment.** A former office administrator building fences may be resourceful but inexperienced. A former roofer may know construction very well. An enlisted veteran may have professional field skills and still lack medical or electrical expertise. New recruits may bring civilian expertise the veterans urgently need.

Give competence consequences: who asks whom for help, which errors occur, whose advice is trusted, and which tasks take longer. Avoid making every untrained character foolish or every expert infallible.

## 5. Design an individual before assigning work

Use this small model for recurring characters:

| Dimension     | Design decision                                                                         |
| ------------- | --------------------------------------------------------------------------------------- |
| Before        | Previous work, relationships, habits, and sources of identity.                          |
| Now           | Current role and why they ended up doing it.                                            |
| Capabilities  | Specific strengths, relevant gaps, and what they are learning.                          |
| Motivation    | What they want this week and what future they hope is possible.                         |
| Beliefs       | What they think happened and what they think should happen next.                        |
| Pressure      | What limits them: scarcity, fear, obligation, pride, or another person.                 |
| Relationships | At least one useful tie, disagreement, obligation, or shared history where appropriate. |
| Voice         | How education, personality, mood, and circumstances shape speech.                       |
| Off-duty life | A habit, interest, joke, routine, or preference unrelated to the next mission.          |

Do not put the entire profile into dialogue. Reveal it through reactions, choices, routine conversation, remembered details, and the work the person actually does. A character can be private or evasive without lacking a defined internal identity.

For a background NPC, two or three clear details may be enough. For a recurring story character, develop the dimensions in full. Never manufacture a quest merely to justify a named NPC's presence.

### Named characters and generic NPCs

NPCs with significant dialogue, authored personal histories, recurring narrative roles, or authored quests must be named characters.

- Use `NPC_Firstname_Lastname.json` for named character definitions.
- Maintain a corresponding `NPC_Firstname_Lastname.md` character profile alongside the JSON definition.
- Keep occupational roles and titles separate from character identity.
- Consult the character profile before adding or modifying dialogue, quests, relationships, or backstory.
- Update the profile when new content establishes lasting characterization or continuity decisions.

Generic NPC definitions should be reserved for interchangeable background characters, such as unnamed guards, workers, soldiers, and incidental survivors.

Generic NPCs may provide routine services, directions, ambient dialogue, and ordinary functional interactions. They should not serve as substitutes for developed characters in authored stories or questlines.

When expanding a generic NPC into a significant narrative character, establish their individual identity and character profile before developing their content.

Named characters do not necessarily need quests. Their identity, relationships, and presence can independently contribute to the world.

### Relationships come before quest structure

Describe what people owe each other, disagree about, admire, conceal, or misunderstand. Let those relationships create consequences without requiring a formal reputation system. Characters can care about the same objective for different reasons.

### Write individual voices, not faction accents

Faction culture may influence vocabulary or assumptions, but it should not force identical speech. An officer, quartermaster, drafted physician, and civilian recruit should not deliver the same formal monologue. Let rank, prior life, personality, and immediate situation explain differences. Avoid a universal "military voice," a universal "farmer voice," or exaggerated dialect.

## 6. Derive stories from pressure, not from a mission quota

A useful starting model is:

**Faction or personal need + limited capability + another person's priorities + an opportunity for player action.**

Examples:

- **Tacoma:** A worker assigned unfamiliar construction tasks makes a repairable mistake. The story can be light and personal; it need not threaten the whole settlement.
- **Old Guard:** A commander needs communications restored, but an enlisted technician and a civilian repairer disagree on what equipment can be spared. The story arises from real logistics and authority pressures.
- **Scrap Yard:** A solitary salvage expert needs records and a replacement controller to repair an unusual rifle. The result is a straightforward expedition, not an obligation to construct a grand conspiracy.

Use the [quest guide](quests_and_npc_stories.md) to determine whether each situation deserves a conversation, personal favor, local adventure, or major story. Not every tension must become a conflict; not every conflict requires a villain; not every job needs a twist or choice.

A simple mission can be good because it offers an interesting destination, useful challenge, and proportionate reward. A personal conversation can be good because it makes a person memorable. Scope is a design decision, not an agent's invitation to add content.

## 7. Preserve perspective and uncertainty

Information belongs to someone. Before writing dialogue, decide:

- What actually happened?
- Who knows it firsthand, by report, or only by rumor?
- What does each person believe, fear, or want the player to believe?
- What can the player discover independently?
- How will a speaker's views change after the player's actions?

Do not make an NPC omniscient because the author has read the design bible. People may misunderstand their own faction or have outdated information. If an NPC states a falsehood, make it an intentional perspective, not an accidental continuity error.

## 8. Review faction-level coherence and player value

For a location or story, verify three distinct things:

1. **Social credibility:** The characters and relationships follow from the group's history and circumstances.
2. **Gameplay identity:** There is a reason to visit, act, explore, trade, or return. Use the [regional design](factions_and_settlements.md) for comparative advantages and lasting services.
3. **State coherence:** What the player sees on the map, hears in dialogue, reads in the journal, and receives as a reward agrees with the current world state.

The player need not care about every resident. They should be able to distinguish communities and remember at least some people as individuals. Their actions should matter at a scale appropriate to the story.

## 9. A reproducible design workflow

Use this sequence before handing a substantial content task to a coding agent:

1. **Audit existing content.** Read faction and location profiles, NPC dialogue, missions, mapgen, services, and relevant lore. Separate established facts from plans.
2. **Write the local premise.** Why does this place or group exist, what does it provide, and what limits it?
3. **Sketch the population.** Identify a plausible mix of histories, skills, duties, motives, and affiliations.
4. **Define named characters.** Fix their individual backgrounds, competence, relationships, voice, and non-quest lives.
5. **Find story opportunities.** Derive situations from their circumstances and identify what the player might find interesting.
6. **Choose the appropriate scale.** Decide what remains incidental dialogue and what merits a formal quest. Review the overall mix of experiences.
7. **Design the player experience.** Write scenes, discoveries, dialogue, objectives, outcomes, rewards, and post-completion reactions. Decide which environmental details matter and which do not.
8. **Produce the implementation specification.** Identify exact content, relevant IDs/files and states, non-goals, and acceptance checks. The agent may choose JSON structure and routine implementation details, but should not have to invent substantive narrative design.
9. **Validate both behavior and experience.** Load actual game data, test dialogues and missions, and review what a player learns and notices without reading the design document.
10. **Update the bible.** Record new established facts, decisions, relationships, and implementation limitations after changes are accepted.

### Handoff rule

A creative design handoff is **not** simply a request to "make this character more interesting" or "write some faction-appropriate quests." For an implementation-ready assignment, the designer should have already selected the character's history, motives, core dialogue, story beats, destinations, outcome, and limits of scope to the degree needed by the task.

Leave the coding agent discretion over routine data organization, supported mechanisms, formatting, and testing. If a requested experience cannot be implemented faithfully using existing systems, it should report the conflict rather than invent a different story or silently remove a consequence.

## 10. Review checklist

Before approving new faction or NPC content, ask:

- Does the group's history explain its population, resources, rules, and present priorities?
- Could these people plausibly have ended up here, with these skills and relationships?
- Do at least some members see the same circumstances differently for understandable reasons?
- Are recurring NPCs recognizable outside of the missions they offer?
- Does competence reflect experience, including what characters are _not_ good at?
- Does the character's voice belong to them rather than a faction stereotype?
- Can the player understand why someone needs help and what their involvement changes?
- Is the scale proportional, without obligatory twists, moral dilemmas, or extra quest stages?
- Does the location have a useful gameplay role without duplicating neighboring specialists?
- Have the proposed events been distinguished from things already true in the world?
- Could a coding agent implement the intended experience without making major creative decisions?

## Worked examples and future profiles

- [Tacoma Commune](factions/tacoma_commune.md): civilians reassigned to farming, construction, and communal services; different levels of practical skill, pride, and independence.
- [Old Guard](factions/old_guard.md): institutional continuity, military experience, scarce resources, and integration of civilian personnel; **some material is direction rather than implemented canon**.
- [Tacoma character bible](tacoma_characters.md): concrete recurring characters and state continuity.

For a single specialist such as Frank Dwyer at the Scrap Yard, apply the individual-character model without inventing faction-wide bureaucracy. The correct amount of narrative structure is the amount required by that place and experience.
