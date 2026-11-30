# Hub 01

**Profile type:** Surviving scientific and technological research institution\
**Fidelity:** Established game content and agreed narrative direction; future institutional development remains open\
**Faction IDs:** `robofac`, `robofac_auxiliaries`\
**Primary location:** Hub 01 headquarters\
**Related groups:** Hub 01 Ancillia, Free Merchants, independent contractors and suppliers

> **Design intent:** Hub 01 begins as a surviving research institution concerned primarily with preserving its personnel, knowledge, infrastructure, and technological capabilities. Its eventual role in the post-Cataclysm world remains unresolved. From a gameplay perspective, Hub 01 provides a high-risk, high-reward pathway to advanced technology, particularly CBMs, drones, and laser weapons. Both purposes should inform future content.

## Identity

Hub 01 represents the survival of advanced scientific and technological capabilities following the Cataclysm. Unlike newly formed survivor communities, it retains personnel, infrastructure, equipment, professional relationships, and organizational practices from before the collapse.

**Its institutional starting position is preservation.** Hub 01 seeks to protect its surviving personnel, retain scientific knowledge, maintain its facilities, and preserve its ability to conduct research and technological development. Individual researchers may remain committed to their previous work, but the institution as a whole does not need a singular pre-Cataclysm research objective to justify its continued existence.

Its defining tension is **technological sophistication versus practical dependence**. Hub 01 possesses knowledge and capabilities far beyond those of most survivors, yet the wider industrial, economic, and institutional systems that supported those capabilities have largely ceased to function. It increasingly depends on people outside the institution to obtain resources, recover technology, and undertake dangerous operations.

Hub 01 should feel like a functioning scientific institution adapting to extraordinary circumstances, not a secretive organization whose motives are necessarily sinister or a collection of scientists waiting for the player to retrieve equipment.

## Established foundation

| Established content                                                                                                                | Source and qualification                                                                                                                 |
| ---------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| Hub 01 consists of the surviving staff of a pre-Cataclysm research laboratory.                                                     | [`robofac` faction definition](../../../../../data/json/npcs/factions.json). Its complete original mandate is not established.           |
| Hub 01 personnel rarely leave their laboratory and rely on robotics and advanced technology to survive.                            | Same faction definition. Existing field research demonstrates that this isolation is not absolute.                                       |
| The Ancillia are a loose association of traders, mercenaries, scouts, and other skilled survivors working on Hub 01's behalf.      | [`robofac_auxiliaries` faction definition](../../../../../data/json/npcs/factions.json). Members have their own reasons for cooperating. |
| Hub 01 initially restricts access to its facilities and requires the player to demonstrate their usefulness before allowing trade. | [Intercom dialogue and missions](../../../../../data/json/npcs/robofac/NPC_ROBOFAC_INTERCOM.json).                                       |
| Existing research involves robotics, artificial intelligence, cybernetic memory storage, and photonics.                            | Intercom missions. These establish particular research activities, not the institution's complete capabilities.                          |
| Hub 01 has lost scientific personnel and important research assets.                                                                | The missions concerning Dr. Prado's field test and the deceased head of AI research.                                                     |
| Hub 01 has historical connections to XEDRA and federal research operations.                                                        | The intercom's account of government evacuation efforts. This does not establish current Old Guard authority over Hub 01.                |
| The institution has dedicated security personnel and leadership.                                                                   | [Ulysses Rourke](../../../../../data/json/npcs/robofac/NPC_Ulysses_Rourke.json) and other security NPC definitions.                      |
| Hub 01 uses its own currency and compensates external contractors.                                                                 | `RobofacCoin` and existing mission rewards.                                                                                              |
| Free Merchant caravaneers supply Hub 01 with food from surrounding communities.                                                    | [Hub 01 caravaneer dialogue](../../../../../data/json/npcs/robofac/ROBOFAC_SURFACE_FREEMERCHANT.json).                                   |
| External contractors possess limited knowledge of Hub 01's internal activities and have their own perspectives on the institution. | [Hub mercenary dialogue](../../../../../data/json/npcs/robofac/NPC_ROBOFAC_MERC_1.json).                                                 |

### Interior population and visitor services

The three principal underground floors contain 49 permanently placed people: 13 on administration
(−2), 12 on habitation (−3), and 24 on research (−4). They include eight generic guards at
security posts and 38 named staff. See the [roster](hub_01_population.md) and
[floor assignments](hub_01_placement.md).

Rachel Bennett speaks through the surface intercom and greets cleared visitors at reception on −2.
Hub staff and guards start neutral and keep their faction membership. Light Retrieval opens access
and lets turrets recognize the visitor; it does not spawn the staff or change their faction standing.
Rachel directs visitors to research leads
and departmental merchants. General trade remains at the intercom, including after clearance.
Leila Haddad handles procurement inside the Hub but does not run a separate public inventory.
The elevator shows floor names; access to the restricted lower levels is unchanged.

### Xenoscience investigations

Light Retrieval opens access to the Hub interior. Director Cohen works in the easternmost office on level −2 and
commissions five independent [xenoscience investigations](../../../../../data/json/npcs/robofac/NPC_Dr_Miriam_Cohen.json).
Voss is in a western office on −2. Mercer and Weiss are in the dining room and library on −3,
respectively. Okafor is in the southwestern office and Rao is in the eastern workshop on −4.
Their advice is optional; players accept
assignments from Cohen and report back to her. Bury the Light is part of the anomalous physics
investigation rather than an automatic intercom assignment. The advanced mi-go recovery takes
place in a defended encampment because the existing airborne ship has no established access route.
These investigations supply prerequisites for applied research. They do not unlock fabrication.

### Robotics workshop

Dr. Nadia Sokolov leads the robotics trials in the eastern workshop on −4. Owen Fletcher issues
controllers, robots and TALON power cells at the workshop. He uses the existing active-trial and
completion gates for purchases; Sokolov still assigns trials and issues their original rewards.

### Cybernetics clinic

Dr. Helena Ward works in the western clinic on the research level (−4).
The [cybernetics assignments](../../../../../data/json/npcs/robofac/cybernetics_missions.json)
begin with A Steady Hand, which opens paid installation and removal and unlocks commercial stock.
Beyond Commercial Grade adds advanced stock; Experimental Medicine adds experimental stock.
Rebecca Stein sells the unlocked CBMs in the clinic supply room. Ward can operate on suitable
implants from any source. Aisha Rahman and Claire Dawson do not provide additional player services.

The hybrid projects each require one conventional milestone and one xenoscience result. No hybrid
requires another hybrid, surgery, or a field trial. Each turn-in gives one physical CBM and
adds one replacement per ordinary restock. Stein carries one of each module from the
unlocked canonical tier pools per restock. Finishing the conventional program does not unlock
hybrid stock.

| Hybrid CBM                 | Required milestones                    | Difficulty / list price | Slots                               | Initial operating parameters                                                                        |
| -------------------------- | -------------------------------------- | ----------------------- | ----------------------------------- | --------------------------------------------------------------------------------------------------- |
| Adaptive Subdermal Matrix  | Advanced / Collective Intelligence     | 7 / $600                | Torso 6, head 1, each arm and leg 2 | 12 kJ to start and per second; 24 bash, 30 cut, 24 stab, 38 ballistic reduction                     |
| Neural Overdrive           | Experimental / Beyond Our Engineering  | 9 / $900                | Head 5                              | 18 kJ to start and per second; +75% speed, additive with Synaptic Accelerator                       |
| Regenerative Tissue Matrix | Experimental / Indefinite Regeneration | 8 / $800                | Torso 6                             | Up to 4 HP per eligible part per second for 8 kJ and 12 kcal per part                               |
| Bioelectric Accumulator    | Advanced / The Living Circuit          | 7 / $650                | Torso 6                             | Passive shock immunity; 600 kJ of storage; 2 kJ per damage point from direct hostile monster shocks |
| Gravitic Repulsor          | Experimental / Bury the Light          | 9 / $900                | Each arm 4                          | 65 kJ per discharge; 8-tile targeting range; up to 5 tiles of push for a human-sized target         |

Overdrive changes the ordinary move budget; Time Dilation still grants its separate burst of moves.
Armor and Overdrive together draw 30 kJ per second after activation. Treating three injured body
parts adds 24 kJ and 36 kcal per second while all three still need treatment. These are starting
values, not a balance target for every build. The accumulator cannot attribute electrical fields
to their creators and does not harvest them. It uses standard electrical immunity, not EMP immunity.

### Energy weapons workshop

Dr. Adrian Keller works in the south laboratory on the research level (−4),
just west of the robotics workshop. Isabel Torres handles equipment sales and replacements on the
east side of the energy workshop. The four conventional [assignments](../../../../../data/json/npcs/robofac/energy_missions.json)
pay in Hub coins and unlock stock at normal restocks. They do not give out weapons. Managing the
Heat, Contained Fury, and Controlled Discharge open independently after A Reliable Beam.

| Assignment           | Objective and site                                                | Coins | Procurement unlocked                                          |
| -------------------- | ----------------------------------------------------------------- | ----- | ------------------------------------------------------------- |
| A Reliable Beam      | Photonics tooling on the floor of a warehouse                     | 2     | V29, A7, handheld laser cannon, scatterer, focusing lens      |
| Managing the Heat    | Thermal regulation assembly near the military bunker stairs       | 4     | Two Hub laser rifles, cooling assembly, emitter, capacitor    |
| Contained Fury       | Containment equipment in the brick XEDRA complex basement offices | 4     | XM-P, PPA-5, 25 hydrogen charges per restock, two plasma mods |
| Controlled Discharge | Pulse generator in a lab substation equipment room at level −2    | 4     | XM34, electrolaser conversion, XM34 pulse modulator           |

| Trial                    | Prerequisites                             | Site                                            | Prototype list price |
| ------------------------ | ----------------------------------------- | ----------------------------------------------- | -------------------- |
| Path of Least Resistance | Controlled Discharge + The Living Circuit | Warehouse, four clustered zombies               | $850                 |
| Unstable Containment     | Contained Fury + Beyond Our Engineering   | Junkyard, five zombies in the rear yard         | $1,050               |
| Force Without Mass       | Managing the Heat + Bury the Light        | Bunker surface compound, one brute and one hulk | $950                 |

Each trial grants one rifle when accepted. A charged disposable heavy battery supplies the trial, with
a UPS for players who have neither a carried UPS nor a UPS implant. Any means of killing the marked
targets counts. Players keep the prototype, and they can buy a replacement from normal stock during
and after the assignment. Losing the prototype does not prevent completion or grant a free replacement.

| Rifle                | Range | Direct damage / penetration | UPS per shot | Modes         | List price |
| -------------------- | ----- | --------------------------- | ------------ | ------------- | ---------- |
| Hub precision laser  | 55    | 45 heat / 12                | 80           | Semi          | $550       |
| Hub rapid-fire laser | 28    | 20 heat / 1                 | 28           | Semi, 9 shots | $500       |
| Hub Arc Rifle        | 24    | 35 electric / 5             | 85           | Semi          | $850       |
| Hub Concussive Pulse | 32    | 28 bash                     | 220          | Semi          | $1,050     |
| Hub Gravitic Rifle   | 34    | 22 bash                     | 155          | Semi          | $950       |

The cooling assembly ($100) increases the rapid-fire burst from 9 to 12 with 15% more power per shot.
The containment assembly ($120) adds eight tiles of plasma range at 60% more power. The fuel
regulator ($140) changes the PPA-5 from three hydrogen charges to two, with 50% more power draw.
The pulse modulator ($125) strengthens the XM34's electrical stun and increases draw by 40%.
It leaves EMP intact, and no stun occurs without electrical damage.

The Arc Rifle follows a damaging hit on a hostile with at most two jumps. Each jump can travel four
tiles and retains 60% of the previous shot's damage. Secondary jumps skip friends, neutral creatures,
electrically immune targets, and paths blocked by terrain or another creature. The Concussive Pulse
Rifle uses the conventional 70-damage, five-tile explosion preset without fragmentation. The M433
has the same base blast damage, a smaller one-tile blast radius, and fragments out to seven tiles.
The Gravitic Rifle uses the CBM's size and collision logic with three extra tiles of displacement on
same-level hits; it does not push stationary or immobile targets. These are starting values for
playtesting, not final balance targets.

Run `./test focus energy_weapon_balance_benchmark` with a current Linux test build to reproduce
the initial comparison. The precision laser landed 78% of sampled shots at 50 tiles at skill 5
and 99% at skill 10; the A7 cannot fire that far. In the seeded firing test at 15 tiles, the
rapid-fire laser took 280 moves and 504 UPS to kill an unarmored hulk at skill 5, against the A7's
363 moves and 640 UPS. At skill 10 both took 167 moves, with the A7 using slightly less power.
The A7 was more economical against a lone ordinary zombie or kevlar zombie. These tests hold the
target in place; they do not measure encounters with moving hordes.

## Origins and membership

Hub 01 differs from the Free Merchants and Tacoma in that its organizational identity predates the Cataclysm. Its surviving personnel already had professional responsibilities, working relationships, specialized facilities, and established procedures.

The [shared world timeline](../world_timeline.md) places the normal narrative starting point roughly five to six weeks after the collapse. Hub 01's advanced infrastructure and institutional organization should therefore primarily reflect capabilities inherited from before the Cataclysm, rather than extraordinary technological development accomplished in the intervening weeks.

**Design direction:** The institution's survival has required its personnel to reconsider their priorities. Research programs that previously depended on government funding, specialized suppliers, external facilities, and additional personnel may no longer be viable in their original form. Equipment maintenance, resource acquisition, and security have become immediate institutional concerns.

The institution's membership should reflect the variety of people necessary to operate a research facility.

| Background                              | Likely contribution                                                                 | Narrative implications                                                                                     |
| --------------------------------------- | ----------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Research scientists                     | Specialized scientific knowledge, experimentation, analysis                         | May remain committed to previous research or see the collapse as requiring entirely different priorities.  |
| Engineers and technical specialists     | Robotics, cybernetics, electronics, equipment development and maintenance           | Must reconcile sophisticated technical requirements with limited materials and manufacturing capabilities. |
| Laboratory technicians                  | Equipment operation, experimental procedures, practical technical knowledge         | Their experience may be indispensable even when they lack the status of senior researchers.                |
| Infrastructure and support personnel    | Power, ventilation, communications, maintenance, food, and other essential services | Understand the practical dependencies that make continued scientific work possible.                        |
| Administrators and logistical personnel | Resource allocation, procurement, coordination, institutional continuity            | Must balance competing research and operational needs.                                                     |
| Security personnel                      | Facility protection, access control, risk management                                | Responsible for protecting people and technologies that may be difficult or impossible to replace.         |
| Ancillia and external specialists       | Recovery operations, scouting, trade, transport, and other external work            | Cooperate for compensation, technological access, personal relationships, or their own ambitions.          |

These are character sources, not required roster slots. Hub 01 should contain people with different levels of education, professional status, practical competence, and commitment to the institution.

The Ancillia are particularly important to this distinction. Working for Hub 01 does not necessarily make someone a member of its internal organization or imply agreement with its priorities.

## Goals and material circumstances

### Immediate priorities

- Protect surviving personnel and maintain a secure operating environment.
- Preserve scientific knowledge, research data, and specialized equipment.
- Maintain essential infrastructure and technical capabilities.
- Secure dependable supplies of food, materials, and replacement components.
- Recover important personnel, research, and equipment where possible.
- Establish reliable means of conducting operations outside the facility.

### Longer-term direction

Hub 01 wants to retain the ability to undertake meaningful scientific and technological work. What that work should ultimately accomplish remains open.

Some personnel may wish to continue their original research programs. Others may prioritize understanding the Cataclysm, developing technologies suited to present conditions, restoring lost capabilities, or applying their expertise to the needs of other survivors.

These perspectives can coexist without the institution having settled on a unified long-term purpose.

The central narrative question is **what role scientific knowledge and advanced technology should play in the civilization that emerges after the Cataclysm.** Hub 01's eventual answer should develop through future stories rather than being established in advance.

### Capabilities and limits

Hub 01 should possess scientific and technological capabilities substantially beyond those of most surviving communities. Its particular strengths should include cybernetics, robotics, advanced energy technologies, and experimental research.

However, possessing sophisticated equipment or understanding a technology does not necessarily imply the ability to manufacture it reliably. Specialized components, equipment, expertise, and manufacturing infrastructure may have been lost.

Hub 01's personnel should understand these limitations. Recovering a particular piece of equipment, restoring a manufacturing capability, or obtaining access to an external specialist can represent a significant accomplishment.

The institution should be technologically advanced but materially constrained. Its dependence on outsiders is an important part of its identity, not an inconsistency to eliminate through future development.

## Organization and everyday culture

**Design direction:** Hub 01 retains a more established professional and institutional culture than newly formed survivor communities. Expertise, professional responsibility, access to resources, and existing organizational relationships should influence how decisions are made.

Different responsibilities confer different forms of authority. A researcher may have considerable control over an experiment without determining security policy or institutional resource allocation. A technician may understand a piece of equipment better than the person responsible for the research it supports.

The institution's precise leadership structure remains open.

Hub 01's everyday culture should reflect people who worked within a scientific institution before the collapse:

- Professional pride, curiosity, ambition, and disagreements over methodology.
- Familiarity with documentation, experimental procedures, and safety protocols.
- Frustration with equipment failures, missing resources, and interrupted research.
- Differences in status and recognition between researchers, technicians, and support personnel.
- Established working relationships, friendships, rivalries, and personal histories.
- Uneven willingness to adapt previous institutional practices to present circumstances.

Some personnel may be dismissive of outsiders, while others recognize how essential their contributions have become. Some may find comfort in continuing familiar work, while others question whether that work remains relevant.

Do not give every scientist the same detached or arrogant personality. Hub 01's personnel are survivors with personal lives, losses, obligations, and interests beyond their professional responsibilities.

## Internal tensions

| Pressure                                           | Credible competing perspectives                                                                                                | Narrative implications                                                           |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------- |
| Preservation versus advancement                    | Existing knowledge and equipment are irreplaceable; continued experimentation is necessary for scientific progress.            | Decisions about which research and capabilities justify scarce resources.        |
| Isolation versus engagement                        | Restricted access protects the institution; cooperation provides resources, knowledge, and opportunities.                      | Differing attitudes toward contractors, recruitment, and external relationships. |
| Research versus immediate survival                 | Scientific work may provide substantial future benefits; infrastructure and operational needs cannot be deferred indefinitely. | Competing priorities between research and support personnel.                     |
| Technological control versus exchange              | Advanced technology can be dangerous or difficult to replace; sharing or trading it can benefit the institution and others.    | Questions about who should have access to particular capabilities.               |
| Scientific ambition versus ethical responsibility  | Research may offer valuable discoveries while imposing risks on participants or others.                                        | Disagreements over experimentation, acceptable risk, and practical applications. |
| Institutional expertise versus external experience | Researchers possess specialized knowledge; contractors possess experience with conditions outside the facility.                | Misunderstanding, cooperation, and growing mutual respect.                       |

These are **narrative tensions, not predefined ideological parties**. A researcher may favor greater external cooperation in one situation and oppose it in another. Security personnel may recognize opportunities that scientists overlook.

Not every disagreement needs to become an ethical dilemma or a significant institutional conflict. Ordinary professional disagreements, practical collaboration, and personal stories should remain equally valid.

## Relationships with other groups

### Hub 01 Ancillia

**Established:** The Ancillia consist of independent specialists working on Hub 01's behalf.

They provide capabilities that the institution cannot easily maintain internally, particularly dangerous external operations, scouting, procurement, and trade.

Their relationship with Hub 01 should reflect mutual dependence without assuming uniform loyalty. Some may consider themselves part of a developing community around the institution; others may simply appreciate the compensation or access to technology.

Ancillia characters offer an important perspective on Hub 01 from outside its institutional culture. They may understand the practical consequences of decisions made by people who rarely leave the facility.

### Free Merchants

**Established:** Free Merchant caravaneers supply Hub 01 with food obtained from surrounding communities.

This relationship demonstrates that technological sophistication does not eliminate the need for ordinary economic activity. Hub 01 represents a valuable customer, while the Free Merchants provide access to resources and distribution networks that the institution cannot readily replace.

Future cooperation could extend to the acquisition of specialized materials and distribution of technological products. Neither organization should automatically control or absorb the other.

### Old Guard

Hub 01's historical connections to government research provide potential grounds for cooperation and disagreement with surviving federal and military institutions.

The Old Guard may have an interest in recovering sensitive research, obtaining advanced technologies, or asserting authority over former government assets. Hub 01 may have its own interests in institutional autonomy and security.

**Open:** The actual relationship between Hub 01 and the Old Guard. Do not assume that historical government connections establish present-day command authority, formal allegiance, or inevitable conflict.

### Other communities and specialists

Hub 01's capabilities may complement those of other settlements and specialized groups.

Agricultural communities such as Tacoma could benefit from practical technological applications. Manufacturing specialists could help address limitations in Hub 01's production capabilities. Organizations concerned with preserving knowledge could have overlapping interests in recovering scientific records.

Such relationships should develop from specific practical needs and recognizable characters rather than an assumption that every faction must participate in an interconnected questline.

## Narrative and gameplay direction

### Advanced technological progression

**Approved design direction:** Hub 01 is the primary faction-based pathway to advanced technology, particularly:

- Cybernetic enhancements (CBMs).
- Drones and robotic systems.
- Laser weapons and other advanced energy technologies.
- Specialized protective equipment and experimental devices.

Engaging with Hub 01 should represent a **high-risk, high-reward progression path**. The Brotherhood of Steel from the Fallout games serves as a useful reference for this gameplay relationship: dangerous assignments and increasing trust provide access to powerful technologies that are otherwise difficult to acquire.

This is a gameplay reference, not a model for Hub 01's ideology, organizational structure, or social culture.

Hub 01's missions should frequently take the player to laboratories, research facilities, military research installations, and other locations containing significant hazards and valuable technologies. Increasingly challenging assignments should provide correspondingly valuable rewards and opportunities.

Advanced equipment acquired through Hub 01 should meaningfully expand the player's capabilities beyond the faction's own questlines. The player should receive worthwhile technological benefits throughout their progression rather than only after completing an extensive series of missions.

Hub 01 should provide a structured pathway to high-level technology without becoming the exclusive means of obtaining it. Independent exploration should remain a viable alternative.

### Player experience and stories

**First visit:** The player encounters an advanced but inaccessible institution. Its personnel are cautious about outsiders, yet willing to exchange valuable resources for assistance with problems they cannot easily address themselves. Existing intercom interactions and the prototype recovery assignment provide a foundation for this relationship.

Appropriate story material includes:

- Dangerous recovery and exploration assignments involving valuable scientific assets.
- Restoration of lost research and technological capabilities.
- Field testing and practical applications of experimental equipment.
- Personal stories involving professional ambitions, previous colleagues, loss, and adaptation.
- Relationships between internal personnel and external contractors.
- Disagreements about scientific priorities, technological access, and institutional responsibilities.

Simple recovery missions remain appropriate when the location, challenge, and reward provide a worthwhile gameplay experience. Not every assignment needs a complex narrative or moral decision.

### Player agency

The player's relationship with Hub 01 initially develops through mutually beneficial exchange. The institution gains external operational capabilities, while the player gains access to technology, expertise, and resources.

The player does not need to share Hub 01's scientific ambitions or develop loyalty to the institution. Obtaining powerful equipment is a legitimate motivation for continued involvement.

Over time, the player may become a trusted collaborator and meaningfully influence Hub 01's capabilities, research priorities, external relationships, and institutional development.

If future storylines address consequential questions about Hub 01's long-term purpose, the player should be able to influence their outcomes through actions and decisions. This does not require the player to become the institution's director or possess unilateral authority over its personnel.

The precise direction of Hub 01's development remains available for future story design.

## Characterization and design boundaries

- **Preserve its institutional identity.** Hub 01 is a surviving research institution, not a newly formed technological cult or military order.
- **Preserve its gameplay specialization.** CBMs, drones, laser weapons, and other advanced technologies should remain central to the player's reasons for engaging with Hub 01.
- **Maintain high risk and high reward.** Significant technological benefits should reflect meaningful accomplishments.
- **Do not make advanced technology exclusive to Hub 01.** Independent exploration and other appropriate acquisition methods should remain viable.
- **Do not equate scientific expertise with universal competence.** Characters have specialized knowledge and practical limitations.
- **Do not portray the institution as uniformly arrogant, benevolent, unethical, or rational.** Its personnel have different personalities, motivations, and experiences.
- **Preserve the distinction between the institution and the Ancillia.** Cooperation does not necessarily imply membership or ideological allegiance.
- **Respect material constraints.** Knowledge does not automatically provide manufacturing capabilities, replacement components, or unlimited supplies.
- **Do not give Hub 01 comprehensive knowledge of the Cataclysm.** Scientific evidence, institutional records, hypotheses, and individual beliefs should remain distinguishable.
- **Do not make every story an ethical dilemma or every character a quest giver.** Professional life, personal relationships, and ordinary concerns matter.
- **Avoid unnecessary bespoke systems.** Existing mission, trade, equipment, and progression mechanisms should support the faction's gameplay role where possible.
- **Do not predetermine its eventual institutional purpose, ideology, or relationship with other factions.**

## Open questions

These are future design opportunities, not prerequisites for developing additional Hub 01 content.

1. What research capabilities has Hub 01 retained, and which could be restored or developed through player involvement?
2. How does the institution's internal leadership and decision-making operate?
3. How might its relationship with the Ancillia evolve as external operations become increasingly important?
4. What does Hub 01 understand about the Cataclysm, and which questions remain unresolved among its researchers?
5. What relationships exist with other surviving research institutions and former government organizations?
6. How might Hub 01's priorities change as institutional survival becomes more secure?
7. Which consequential developments should the player be able to influence, and what effects might those developments have on the wider region?

Resolve these questions when specific narrative or gameplay development warrants doing so.
See [future Hub 01 design](hub_01_planned_design.md) for open technology and balance decisions.
