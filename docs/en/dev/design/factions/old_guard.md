# The Old Guard

**Profile type:** Surviving federal and military institution, with dispersed commands\
**Fidelity:** Established in-game material plus agreed narrative direction; institutional details remain incomplete\
**Faction ID:** `old_guard`\
**Related locations:** Refugee Center contacts, Necropolis expedition, other regional Old Guard operations\
**Narrative timeframe:** The player enters the aftermath several weeks after the catastrophic collapse; this is lore guidance, not an engine-calendar requirement.

> **Design intent:** The Old Guard regards itself as the legitimate continuation of the United States federal government. Its personnel, commands, and practices are not homogeneous. Player-facing stories concern the Old Guard **in the local region**, not control of the institution nationally. Preserve uncertainty about distant leadership, its real capabilities, and its eventual fate.

## Identity

The Old Guard comprises surviving personnel, assets, and relationships inherited from federal and military institutions. It did not form from scratch after the Cataclysm. Its members inherited ranks, obligations, procedures, training, equipment, and a conviction that government authority does not simply cease to exist because its ability to function has been devastated.

**Its institutional starting position is continuity:** the Old Guard considers itself the legitimate surviving federal government, or part of that government's continuing structure. This is the organization's claim to authority, not a guarantee that every detachment agrees about its meaning or that civilians recognize it in practice.

The defining tension is **inherited authority and responsibility versus greatly diminished capacity**. The Old Guard may have capable soldiers and functioning equipment while lacking dependable communications, replacement personnel, fuel, supplies, transport, and the civilian institutions on which military operations once depended. It must adapt to survive, yet its members disagree about which adaptations preserve their duty and which undermine it.

Its institutional scale distinguishes it from the Free Merchants and Tacoma. The player can become important to a regional command and its neighboring communities without determining the fate of the Old Guard as a whole.

## Established foundation

The evidence below describes **existing game content**, including statements made by NPCs. A character's report about distant events establishes what that character says or believes, not necessarily an independently verified world fact.

| Existing evidence                                                                                                                                                                                                       | Source and interpretation                                                                                                                                                                                                                                                                                                                               |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| The Old Guard is identified as the remains of the federal government; soldiers patrol under its banner, while its total strength is unknown.                                                                            | [`old_guard` faction definition](../../../../../data/json/npcs/factions.json). This does not define a nationwide command structure or exact force size.                                                                                                                                                                                                 |
| A regional federal liaison says the government was not entirely destroyed and that he coordinates civilian and militia support for military operations.                                                                 | [Old Guard representative](../../../../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json). This is a local representative describing his assignment and institutional understanding.                                                                                                                                  |
| The liaison describes severely degraded communications between regional commands and identifies the **2nd Fleet** as a major surviving center of operations, with military and civilian vessels off the Atlantic coast. | Same dialogue. Preserve the reported existence and significance of the fleet in the setting, but do not treat every statement about its composition, reach, or policies as verified knowledge available to every character.                                                                                                                             |
| The liaison reports that he was conscripted and describes instances of the Old Guard compelling civilians to surrender needed resources.                                                                                | Same dialogue. This establishes an existing account of coercive authority, not a universal practice adopted by all commands.                                                                                                                                                                                                                            |
| A doctor at the Refugee Center says he was drafted by the Old Guard to screen arrivals for possible infection.                                                                                                          | [Old Guard doctor](../../../../../data/json/npcs/refugee_center/surface_staff/NPC_old_guard_doctor.json). His professional interests in unusual mutations are his own; they are not automatically national Old Guard policy.                                                                                                                            |
| A military expedition at the Necropolis is attempting to secure a damaged underground facility and restore systems for potential regional use.                                                                          | [Necropolis captain](../../../../../data/json/npcs/necropolis/NPC_Old_Guard_Captain.json) and [communications specialist](../../../../../data/json/npcs/necropolis/NPC_Old_Guard_Commo.json). The captain describes entering with approximately two dozen personnel and hopes of establishing a base; those are his account and operational intentions. |
| The Old Guard cooperates with the Free Merchants on regional security and receives personnel and supplies in return.                                                                                                    | [Old Guard liaison](../../../../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json). Specific reciprocal obligations remain context-dependent.                                                                                                                                                                         |
| The Old Guard supported the establishment of a defensible site at Tacoma.                                                                                                                                               | [Tacoma character bible](../tacoma_characters.md). This does not imply that Tacoma is under permanent military rule.                                                                                                                                                                                                                                    |
| The Old Guard is hostile to Hell's Raiders in faction relations and existing missions.                                                                                                                                  | [`factions.json`](../../../../../data/json/npcs/factions.json) and [liaison missions](../../../../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json).                                                                                                                                                                 |

**Limits of the evidence:** The sources do not establish the current nationwide hierarchy, the actual reach or condition of the 2nd Fleet, uniform recruitment or requisition policies, the full set of surviving federal institutions, or uninterrupted control over any territory. Nor do they make every former government scientist or secured laboratory part of the Old Guard.

## Origins, history, and membership

### Continuity through the collapse

**Design direction:** Some commands, facilities, and personnel survive in recognizable organizational form. Others are cut off, depleted, dispersed, or reunited with unfamiliar survivors. At the narrative start, only several weeks have passed since the catastrophic collapse, but the Old Guard's knowledge, practices, facilities, and internal relationships can predate it by years or decades.

This allows a regional detachment to be professional and organized without requiring it to have built a new military from nothing in a few weeks. It also allows different commands to have experienced radically different losses and adaptations.

Do not equate surviving the catastrophe with maintaining a functioning nationwide government. The institution's **claim** of continuity may extend much farther than its operational capacity.

### People within and around the organization

A plausible Old Guard population includes several overlapping groups. These are sources for characters, **not** mandatory roster categories or fixed political camps.

| Background                        | Experience they bring                                                          | Possible concerns and motivations                                                                     |
| --------------------------------- | ------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------- |
| Career officers                   | Command, planning, coordination, institutional expectations                    | Carrying out a duty without reliable orders; protecting a command's legitimacy and people             |
| Enlisted soldiers and NCOs        | Field operations, training, unit discipline, practical leadership              | Squad loyalty, exhaustion, mission risk, distrust of unrealistic plans                                |
| Military support personnel        | Logistics, communications, maintenance, medicine, administration               | Keeping systems functioning after their supply chains and specialist teams disappear                  |
| Civilian federal employees        | Emergency management, records, technical work, public administration           | Maintaining public service and lawful process without normal civilian institutions                    |
| Attached civilian specialists     | Medicine, engineering, agriculture, transport, communications, local knowledge | Professional autonomy, safety, fairness, and the terms of their assignment                            |
| Recent volunteers and recruits    | Civilian expertise, labor, local ties, additional manpower                     | Finding security or purpose; learning military routines; divided loyalty to family and community      |
| Conscripted personnel             | Skills or labor a command considers necessary                                  | Unequal power, resentment, reluctant commitment, or growing identification with their colleagues      |
| Contractors and local auxiliaries | Reconnaissance, trading, recovery, guides, specialist services                 | Cooperation for compensation, protection, relationships, or shared objectives without full membership |

**Recruitment and coercion:** Existing dialogue establishes instances of conscription and compulsory requisition. Future content should neither erase those practices nor assume they are uniform across the institution. Distinguish formal enlistment, voluntary cooperation, employment, emergency attachment, and involuntary service whenever the difference matters to a character.

A professional soldier need not be doctrinaire. A civilian recruit may become a strong believer in federal continuity. A drafted specialist may remain loyal to colleagues while questioning the authority of the command. Characters should be defined by their experiences, obligations, relationships, and judgments rather than by a faction-wide personality.

## Purpose, goals, and constraints

### Institutional purpose

**Agreed design direction:** The Old Guard seeks to preserve legitimate federal authority, organized security, and the capacity to restore functioning government and public services. Different personnel disagree about how that responsibility should be interpreted and what can realistically be achieved.

The faction's broader purpose does not require the profile to specify a national restoration plan, a single supreme leader, or an inevitable political outcome.

### Regional priorities

Regional commands may need to:

- Protect surviving personnel and civilians while securing defensible positions and routes.
- Recover and maintain scarce equipment, fuel, ammunition, medicine, communications, and transport.
- Establish reliable intelligence on local threats and the condition of nearby installations.
- Coordinate with civilian communities for supplies, information, skills, shelter, and assistance.
- Train and integrate people who lack formal military experience.
- Reconnect with other commands where feasible, while planning for continued isolation.

These priorities compete for manpower, resources, time, and public confidence. Competence does not eliminate scarcity. Even a well-led military operation may depend on a civilian mechanic, a farmer, or a salvager.

### Institutional diversity

**No single Old Guard location should stand in for the entire faction.** Commands may differ in resources, leadership, communication, personnel, local conditions, and interpretation of orders. Some retain a recognizably formal structure. Others rely heavily on local improvisation. Cooperation or abuse by one command is not automatically evidence of identical practice elsewhere.

The 2nd Fleet and other distant centers of power belong to the broader setting. They can be discussed through partial reports, orders, rumors, and indirect consequences, but their activities are not extensions of the player's regional progression track.

## Authority, governance, and culture

### Formal authority and practical legitimacy

The Old Guard begins with the institutional assumption that federal authority remains valid. Ranks and orders matter. So do regulations, legal responsibilities, and established procedures. However, the ability to exercise authority depends increasingly on local competence, resources, cooperation, and the confidence of those affected.

This distinction creates multiple credible positions:

- **Institutional continuity:** Established authority and procedure prevent fragmentation and must be preserved.
- **Practical adaptation:** Unworkable procedures and missing chains of support must be changed if the institution is to survive.
- **Civilian legitimacy:** Protection and responsible treatment of civilians are essential to the institution's claim to govern.
- **Emergency necessity:** Exceptional threats and shortages can justify extraordinary measures, including measures that others regard as coercive or unacceptable.

These positions are **pressures and perspectives**, not predetermined political parties. One person may hold several simultaneously or change their judgment as circumstances change. Adaptation can be an expression of institutional loyalty, not necessarily rebellion.

### Internal tensions

| Tension                                     | Why it arises                                                                                            | What it can reveal about characters                                         |
| ------------------------------------------- | -------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| Authority versus consent                    | Commands claim jurisdiction over people and resources they may not be able to protect.                   | Different beliefs about duty, legitimacy, coercion, and mutual obligation   |
| Discipline versus improvisation             | Standard procedures prevent mistakes; unavailable equipment or staff makes them difficult to follow.     | Whether someone recognizes the purpose of rules or only their form          |
| National orders versus local judgment       | Communications are unreliable, and distant assumptions may be wrong.                                     | Responsibility when no superior can be reached                              |
| Professionals versus newcomers              | Military experience and civilian expertise do not map neatly onto authority or competence.               | Mentorship, resentment, trust, shared responsibility, prejudice, or respect |
| Force protection versus civilian needs      | Trained personnel are difficult to replace, while nearby communities face immediate danger.              | What risks leaders ask others to bear and for whose benefit                 |
| Restoration versus immediate survival       | Reconnecting facilities and institutions consumes resources needed for food, medicine, and security now. | Differences in planning horizons rather than simple selfishness             |
| Local identity versus institutional loyalty | Units develop relationships with the communities and personnel who sustain them.                         | Conflicting obligations that need not become disloyalty or mutiny           |

Avoid automatic moral symmetry: coercion or mistreatment can be wrong even when its perpetrator cites genuine shortages. Equally, do not assume every demand for discipline is abusive or every improvised approach is wise.

### Everyday culture

Professional habits should be recognizable where relevant: watch schedules, radio protocol, briefings, accountability for equipment, maintenance logs, rank, and risk assessment. Show their practical value as well as the problems caused by damaged communications and supply chains.

Military affiliation does not erase personal identity. Soldiers, civilian employees, volunteers, and conscripts retain hobbies, humor, grief, friendships, family obligations, fears, and different ways of speaking. An NCO may care more about a missing soldier than a mission report. An administrator may take public service more seriously than any uniformed officer. A mechanic may be proud of keeping a vehicle running and exhausted by the effort.

Do not use one clipped, jargon-heavy voice for all members or make technical expertise universal to anyone in uniform.

## Relations with other groups

### Free Merchants and the Refugee Center

**Established:** The regional Old Guard and Free Merchants cooperate in security and the exchange of personnel and supplies. They remain distinct organizations with different sources of authority.

**Design direction:** Cooperation can be both necessary and contested. The Old Guard may see protection of supply routes as a public duty or operational necessity. Free Merchant personnel may expect negotiation and reciprocal benefit. Neither group should be written as an automatic subordinate of the other, and a local arrangement does not establish nationwide policy.

### Tacoma and other civilian communities

**Established:** Old Guard support contributed to Tacoma's defensible site. **Open:** The exact continuing military obligations, if any, are not defined.

Civilian communities can welcome competent protection and reject intrusive demands. Individual Old Guard members may form genuine local ties while holding differing views about the authority of their command. Do not turn regional assistance into military ownership of every settlement.

### Local defense groups and militias

**Design opportunity:** A locally organized militia may emphasize accountability to its own community, whereas the Old Guard claims continuity with federal authority. Their interests can overlap in security and diverge over command, recruitment, equipment, and jurisdiction. Cooperation, rivalry, or mixed relations should arise from future established content, not be presumed here.

### Scientific and other surviving institutions

A surviving laboratory, federal installation, or scientific employee is not automatically under Old Guard command. Establish affiliations through actual dialogue, records, missions, or approved narrative decisions. A character's assumptions about another group's origins can be mistaken.

### Distant Old Guard commands

The 2nd Fleet and other reported centers of power provide context for a larger surviving institution. Their existence does not make them directly accessible, subordinate to the regional command, or responsive to player choices. Orders or intelligence from elsewhere can introduce opportunities and constraints without requiring the player to reshape national leadership.

## Player experience and regional agency

### The scale of the player's influence

**Agreed design constraint:** The player may become influential within the **regional Old Guard presence**. The player does not control the Old Guard nationally, dictate policy for distant commands, replace its central leadership, or determine the fate of the federal government.

Within the region, the player's actions should matter. Depending on future stories, they may influence:

- The effectiveness of local operations, facilities, communications, and supply arrangements.
- Relationships between a regional command and surrounding civilian communities.
- How local leaders balance institutional procedure with adaptation to present conditions.
- The opportunities, treatment, and responsibilities of volunteers, civilians, and new recruits.
- Which local priorities, approaches, or people acquire influence.

These are **possible forms of agency**, not a commitment to particular quest branches, leaders, or endings. A regional command may improve substantially while other Old Guard units remain unchanged or behave differently.

### Player's first impression

Old Guard contacts and installations should convey professional training, recognizable organizational practices, and access to specialized equipment or information. Their limitations should also be evident: exhausted people, shortages, incomplete orders, damaged infrastructure, and difficult decisions.

The player may encounter a liaison, an isolated detachment, a military expedition, a conscripted civilian, or a functioning outpost. These should feel connected by institutional origins without behaving as a uniform set of NPCs.

### Suitable story material

- Recovering intelligence, supplies, or equipment where military expertise gives context to the risks.
- Restoring communications or securing an installation that could improve regional capacity.
- Negotiating cooperation with civilian settlements while confronting questions of obligation and authority.
- Exploring friction and camaraderie among veterans, support staff, recruits, and attached civilians.
- Deciding how a local operation responds when standing orders no longer fit its circumstances.
- Personal stories about loss, fatigue, pride, family, competence, and ordinary life beyond duty.

Not every story must be an institutional crisis. Some can be direct military assignments with worthwhile exploration, a useful reward, and a credible reason for the request. Others can be small character stories with no larger political consequence.

### Character design example — proposal, not established content

An isolated communications post has an experienced officer, a veteran NCO, and a recently attached civilian radio technician. The officer wants reliable contact with neighboring commands; the NCO worries that a recovery mission would cost the unit its last trained personnel; the technician proposes an improvised local solution but resents being dismissed for lacking military credentials.

These characters have defensible perspectives shaped by experience and obligation. Resolving their disagreement might improve communications and relationships without changing the Old Guard elsewhere. This is an example of **how to derive local stories**, not an approved new post, roster, or quest.

## Characterization and design boundaries

- **Do not homogenize the institution.** Commands and personnel vary in resources, practices, priorities, values, and willingness to cooperate.
- **Do not imply that player actions change national policy.** Regional successes and leadership decisions remain regional unless a separate future story deliberately establishes broader effects.
- **Do not treat the 2nd Fleet as the player's faction headquarters.** Distant centers of power should retain independent existence and agency.
- **Do not erase the organization's claim to federal authority.** That claim is foundational even when particular characters contest or reinterpret it.
- **Do not equate the claim with effective control.** Legitimate authority, asserted authority, and practical control are different things.
- **Do not write every veteran as rigid or every civilian recruit as inept.** Expertise, judgment, and character vary independently of rank and origin.
- **Do not sanitize or universalize coercion.** Existing content acknowledges conscription and requisition; their legitimacy and prevalence are not settled for all commands.
- **Do not make every military or scientific site an Old Guard possession.** Affiliations require evidence.
- **Do not require enlistment for every interaction.** Contractors, civilians, traders, and independent survivors can have meaningful regional relationships with the Old Guard.
- **Do not predetermine national restoration, regional secession, leadership replacement, or faction collapse.** Those are future story choices, not premises of this guide.

## Open questions

These are intentionally unresolved. Future work should answer only what a specific faction, location, or story design actually needs.

1. What is the practical command relationship between regional detachments and distant Old Guard centers of power?
2. How consistent are regional policies on recruitment, conscription, requisition, and civilian jurisdiction?
3. How do different Old Guard units interpret their obligations toward neighboring independent communities?
4. What regional personalities and working relationships should become central to future stories?
5. What operational capabilities and relationships could change visibly through player involvement?
6. Which reports about the 2nd Fleet or other distant operations are reliable, incomplete, or intentionally misleading?

**Do not answer these through offhand dialogue or an implementation agent's assumptions.** Establish consequential details when a relevant story is designed and approved.

## Related sources

- [`old_guard` faction definition](../../../../../data/json/npcs/factions.json)
- [Regional Old Guard liaison and missions](../../../../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json)
- [Old Guard doctor at the Refugee Center](../../../../../data/json/npcs/refugee_center/surface_staff/NPC_old_guard_doctor.json)
- [Necropolis captain and expedition](../../../../../data/json/npcs/necropolis/NPC_Old_Guard_Captain.json)
- [Necropolis communications specialist](../../../../../data/json/npcs/necropolis/NPC_Old_Guard_Commo.json)
- [Tacoma character bible](../tacoma_characters.md)
- [Faction and character design guide](../faction_and_character_design.md)
- [Regional faction and settlement roles](../factions_and_settlements.md)
- [World lore, including provisional material](../../../game/lore/factions.md)
