# The Old Guard

**Profile type:** Remnant federal/military institution; scope and unity uncertain  
**Fidelity:** Sparse established content, substantial design direction  
**Faction ID:** `old_guard`  
**Related locations:** Old Guard contacts and outposts; known presence at the Refugee Center  
**Reviewed against:** `main` at `205a076` (2026-11-28)

> **Design status:** This document establishes a working narrative direction, **not** a fully implemented history or command structure. Its central premise follows the intended direction for the faction: military and federal institutional remnants retaining order while adapting to losses and increasingly relying on people without formal military backgrounds. Specific ranks, bases, campaigns, and recruitment policies remain open unless existing content supports them.

## Identity

The Old Guard is what remains of federal authority after the Cataclysm. It retains people trained to operate within military or government institutions, along with some of their procedures, equipment, records, and sense of obligation. It wants to preserve organized security and continuity in a world where the infrastructure that once made those things possible has largely failed.

Its defining contradiction is **inherited institutional responsibility versus radically diminished practical capacity**. Command, discipline, and planning still have value. Yet the Old Guard may lack functioning supply chains, reliable communications, sufficient trained personnel, and the ability to enforce decisions far beyond a protected site.

The Old Guard should feel meaningfully more military and institutional than Tacoma or the Free Merchants. It should also feel like a group of human survivors forced to improvise. Its professional culture is an asset, a constraint, and a subject of disagreement.

## Established foundation - what the game actually supports

| Established content | Evidence and limit of the claim |
| --- | --- |
| The Old Guard is described as the remains of the federal government. | [`old_guard` faction definition](../../../../../data/json/npcs/factions.json). This does **not** establish who commands it nationwide or how much territory it controls. |
| Patrols of soldiers have been observed operating under its banner; the extent of its strength is unknown. | Same faction description. Do not invent a comprehensive order of battle from this. |
| The Old Guard has at least some capacity to assign duties to a civilian medical professional. | The `science_rep` doctor at the Refugee Center says the Old Guard drafted him to screen arrivals for infection risk. This is the doctor's account of his own experience, not proof of a uniform recruitment policy. |
| This doctor is interested in reports about unusual undead and mutations and pursues medical/scientific information. | [Old Guard doctor dialogue and missions](../../../../../data/json/npcs/refugee_center/surface_staff/NPC_old_guard_doctor.json). His interests need not represent the entire faction's strategy. |
| The Old Guard was involved in supporting Tacoma's defensible site. | [Tacoma character bible](../tacoma_characters.md). The kind and duration of this involvement are not fully specified. |
| Old Guard and Free Merchant faction relations are defined and are not simply identical memberships. | [`factions.json`](../../../../../data/json/npcs/factions.json). JSON relations define game behavior, not a complete diplomatic history. |

**Important uncertainty:** Existing content does not conclusively establish a single intact federal command, standardized rank structure across all remnants, the legal authority of particular officers, or complete control of any region. It also does not automatically establish that every isolated government or scientific group (including Hub 01) answers to the Old Guard.

## Origins and membership

### Pre-Cataclysm foundation - design direction

The Old Guard's identity should originate in surviving personnel and institutions connected to the federal government and military. Some members had legitimate operational roles before the collapse. They may retain training, uniforms, habits, records, and the expectation that orders come through a chain of command.

Unlike a newly formed militia, this organization begins with a preexisting conception of authority and professional duty. Unlike a functioning pre-Cataclysm military, it can no longer take personnel replacement, fuel, ammunition, medical support, or communications for granted.

### Who is there now - design direction

A plausible Old Guard population includes several overlapping cohorts:

| Background | Likely contribution | Plausible motive or friction |
| --- | --- | --- |
| Career officer or government commander | Planning, priorities, coordination, command decisions | Preserving authority and standards without reliable information or resources. |
| Veteran enlisted soldier or NCO | Fieldcraft, unit discipline, training, practical leadership | Protecting subordinates while executing orders that may not fit present conditions. |
| Military logistical or maintenance specialist | Vehicle repair, stores, medical logistics, communications | Knows how much of the old system depended on supplies that no longer arrive. |
| Career civil servant or administrator | Records, allocation, continuity, procedural knowledge | Tries to make legitimate, auditable decisions when normal institutions have collapsed. |
| Civilian doctor, engineer, or technician attached to the organization | Expertise unavailable inside the remaining force | May resent military authority or appreciate its protection, while still wanting professional discretion. |
| Recent civilian recruit | Labor, local knowledge, transport, security, specialized civilian skills | Learning unfamiliar rules; may prioritize hometown and family over abstract institutional goals. |
| Local auxiliary or occasional contractor | Guides, intelligence, scavenging, supply, temporary work | Cooperates for practical reasons without treating themselves as a soldier. |

These are **character sources, not required NPC roster slots**. An isolated post may contain only a few of them. A person in civilian clothes may be more committed to the institution than someone in uniform. A veteran may favor improvisation; a new recruit may prefer strict rules because they offer predictability.

### Recruitment, consent, and belonging

**Established:** At least one doctor describes being drafted into an Old Guard assignment.

**Design direction:** Personnel losses and missing specialist skills pressure the group to recruit, attach, or compel civilians into roles formerly filled by trained personnel. Different local commanders might handle this differently. The range of voluntary enlistment, practical contracts, emergency conscription, and informal cooperation is narratively useful but **not yet a single canonical recruitment policy**.

This creates two distinct questions for characters: *What duty do I accept?* and *Who has the right to assign it?* Do not resolve either by declaring that every recruit loves the Old Guard or every veteran despises civilians.

## Goals and immediate circumstances

### Immediate priorities - design direction

1. Keep remaining personnel alive and functioning.
2. Secure defensible sites, equipment, routes, supplies, and communications.
3. Maintain training, basic discipline, and some reliable process for making decisions.
4. Gather intelligence on threats that ordinary civilian settlements cannot easily assess.
5. Preserve useful records and technical knowledge, especially where they affect security and public health.

These priorities can compete. Sending experienced troops to secure a distant installation may expose a local community; keeping troops home may mean losing the only chance to recover critical equipment.

### Longer-term aims - design direction

The organization should want some form of functioning authority and coordination to survive the emergency, potentially including renewed government services and territorial security. Its members may disagree about how restoration works, whether old command remains legitimate, and whether an emergency structure should become permanent.

Do **not** preordain a successful restoration of the federal government, declare a single recognized leader, or assume the player must become an Old Guard operative. Those are major future design decisions.

### Material reality

A former military background supplies training and access to some specialized equipment. It does not magically replenish stores, repair vehicles, power radios, or feed troops. Even a disciplined operation depends on civilian agriculture, salvage, medical care, transport, and outside information.

As a result, the Old Guard can be **competent but constrained**. Its people may work hard to keep vehicles, uniforms, communications, and procedures serviceable because these are some of the few remaining advantages they can protect.

## Authority, culture, and institutional tensions

### Why orders are followed

**Design direction:** Rank and formal procedures still matter, but legitimacy may increasingly depend on a leader's competence, fair treatment, local relationships, and ability to protect people. A small isolated detachment may behave differently from a better-supplied command post.

Officers may preserve customs that genuinely prevent dangerous mistakes. They may also demand paperwork or control mechanisms that no longer fit the situation. Both should emerge from character and circumstances, not a one-note joke about bureaucracy.

### Core tensions

| Tension | Legitimate concerns on different sides | Story consequence |
| --- | --- | --- |
| Discipline versus improvisation | Standard procedures reduce error and preserve safety; unconventional repairs and decisions may be the only viable option. | A commander, maintainer, and attached civilian reach different assessments of risk. |
| Chain of command versus local judgment | Coordination needs clear responsibility; distant orders may depend on outdated information. | Units must decide what to do when communications fail. |
| Institutional authority versus public consent | Order can protect vulnerable people; claims of authority require credibility and may become coercive. | Civilians cooperate, negotiate, protest, or avoid contact for intelligible reasons. |
| Force protection versus civilian protection | Trained troops are irreplaceable; outside communities need help now. | Leaders must choose which risks to assume and who bears them. |
| Experienced personnel versus new recruits | Veterans know how to work as a unit; recruits may possess indispensable local or technical knowledge. | Training, mentoring, resentment, and mutual respect become possible. |
| Long-range recovery versus today's supplies | Archives, infrastructure, and communication matter for the future; food, medicine, and fuel matter today. | Different departments fight for scarce resources without necessarily acting maliciously. |

Don't force each tension into a moral dilemma. Many situations should resolve through ordinary competence, shared work, or humor. Some actual abuses of authority may be culpable rather than an evenly balanced disagreement.

### Organizational habits and language

Members may use military terminology, ranks, checklists, radio procedure, watch rotations, incident reports, and briefings where their experience makes those natural. However:

- Avoid giving every member the same clipped military voice.
- Let officers speak differently from mechanics, drafted medics, and local recruits.
- Keep technical speech specific to expertise; soldiers are not experts in every subject.
- Do not use jargon when it makes basic dialogue less comprehensible to the player.
- Show off-duty identity: jokes, fatigue, homesickness, civilian interests, bonds, and private doubts.

A character can be loyal to their squad while questioning the institution. Another can believe deeply in the institution without being competent in combat. Both belong in the population.

## External relationships

### Civilian settlements

**Design direction:** Settlements may welcome security assistance while resisting interference in local governance or resource allocation. The Old Guard may prefer predictable partners and safe routes, yet have insufficient manpower to protect everyone.

**Tacoma:** It has benefited from Old Guard support for a defensible site. Do not extend that into current military rule over Tacoma without an explicit new decision.

### Free Merchants

**Established:** The two factions have separate definitions and non-hostile but not fully shared relationships. The Free Merchants are a valuable commercial organization, not simply a military supply branch.

**Design direction:** They may exchange supplies, information, protection, or access while disagreeing over price, obligations, freedom of movement, and military priorities. Neither should automatically dominate the other.

### Grey Moose Militia and other local defense groups

**Proposal / future area:** A volunteer defense organization could contrast local consent and community loyalty with inherited federal authority. That may produce cooperation as easily as rivalry. Do not assume an active Old Guard-Militia war or a formal treaty; neither is established here.

### Scientists and other government remnants

The doctor's research interests and other government-looking locations should not cause every technical project to be assigned to the Old Guard. Determine organizational membership from actual NPC and quest evidence. An apparent military connection, old insignia, or rumor is not sufficient to establish command authority.

## Designing Old Guard NPCs

Build a person before writing a rank or a mission. Ask what they did before the collapse, how their training transfers, what they value, what they are trying to protect, and which colleagues they rely on.

### Illustrative three-person pattern - not an established location

Suppose a small post must restore communications.

**The officer** was trained to coordinate several units. She wants a dependable radio network and insists on confirming equipment compatibility before risking personnel on a recovery mission. She may be correct about safety and wrong about which tools remain available.

**The veteran NCO** knows his troops are exhausted and wants to avoid losing anyone over a piece of hardware. He understands the need for communication but distrusts plans that assume a functioning convoy or rescue force.

**The civilian technician** previously maintained commercial telecommunications equipment. She knows how to jury-rig an antenna from available materials but resents being treated as an untrained recruit simply because she has never worn a uniform.

Their disagreement can produce a real decision about equipment, risk, and work. It need not produce a treason plot, bureaucratic villain, or automatic shootout. One outcome might simply be a working radio and mutual respect.

This example is a **design pattern**, not permission to add these three NPCs or this quest anywhere without a separate content specification.

### Non-quest life

Old Guard members should still have personal stories and ordinary concerns: a mechanic proud of keeping an ancient vehicle running, a recruit studying field manuals, a medic who prefers talking to patients, a career soldier missing family routines, or an administrator trying to find paper for reports. Such details make the organization inhabited rather than an endless sequence of military jobs.

### Knowledge boundaries

Most personnel know their assignment, local conditions, and limited reports from elsewhere. They do not necessarily know the full history of the Cataclysm, the whereabouts of central government leadership, the real strength of the Old Guard, or the outcome of events at other sites. A character may confidently claim these things, but the writing must treat that as *their claim* unless independently established.

## Gameplay and faction-story direction

### Player's first encounter

**Design direction:** Players should notice professional organization, recognizable procedures, and a different relationship to dangerous equipment and information than at civilian settlements. They should also see signs that this organization is operating under severe strain.

An Old Guard site may be a useful source of military operations, training, technical intelligence, secure access, or equipment. A large garrison can support complex stories. An isolated contact might have only one meaningful lead and a short personal conversation.

### Suitable experiences

- Recover supplies or intelligence from dangerous places where military expertise helps interpret what is found.
- Help a post solve a practical maintenance or communications problem.
- Encounter different expectations between veterans, support staff, and new civilian personnel.
- Observe how security decisions affect neighboring civilian communities.
- Learn about pre-Cataclysm institutions through records and imperfect recollections.
- Earn specialized access or equipment commensurate with risk and the player's contribution.

These are **design possibilities**, not mandatory quests. A simple military retrieval mission is acceptable if it delivers a worthwhile location, challenge, and reward. Don't add political intrigue to every job.

### Longer-term development

**Design direction:** Cooperation could make some detachments more capable or better connected, while tension over authority and scarce resources remains believable. Changes should be visible through secured sites, functioning services, new information, equipment, relationships, or operational opportunities - not through a mandatory faction-allegiance system invented for one storyline.

## Characterization and design constraints

- **Do not portray every Old Guard NPC as a rigid career soldier.** Civilian professionals and recruits can belong or be attached to its operations.
- **Do not portray every veteran as a bully or obstructionist.** Training, discipline, and risk management frequently matter.
- **Do not portray every new recruit as inept.** Civilian expertise can exceed military expertise in relevant tasks.
- **Do not confuse claimed legitimacy with actual control.** Avoid inventing nationwide command, large standing armies, or unbroken supply chains.
- **Do not make the Old Guard the automatic antagonist of every independent settlement.** Security cooperation and political disagreement can coexist.
- **Do not make the Old Guard the source of every military, laboratory, or government-related discovery.** Establish organizational ties through evidence.
- **Do not require the player to enlist to interact with every site.** The game remains an open-world sandbox.
- **Do not force every story into a chain-of-command crisis.** Personal life, ordinary repairs, camaraderie, and exploration matter too.

## Open questions requiring later design decisions

1. Which federal and military organizations actually survived, and how coherent are their present command relationships?
2. Which Old Guard sites are operational, isolated, abandoned, or in contact with one another?
3. What is the range of recruitment practices, including voluntary service, employment, and conscription? Does it vary by commander and location?
4. What authority does the Old Guard claim over civilians, and what authority can it actually exercise?
5. What do ordinary Old Guard members know or believe about the surviving federal government?
6. What formal ties, if any, exist with Hub 01, specific scientific groups, and local defense organizations?
7. How should its larger story develop without turning every location into a political allegiance choice or implying a canonical ending?

Future implementation plans should answer only the questions necessary for their scope, and record the answers explicitly rather than relying on the coding agent's assumptions.

## Related sources

- [`old_guard` faction definition](../../../../../data/json/npcs/factions.json)
- [Old Guard doctor at the Refugee Center](../../../../../data/json/npcs/refugee_center/surface_staff/NPC_old_guard_doctor.json)
- [Tacoma character bible](../tacoma_characters.md)
- [Faction and character design](../faction_and_character_design.md)
- [Regional faction and settlement roles](../factions_and_settlements.md)
- [Game lore, including provisional material](../../../game/lore/factions.md)
