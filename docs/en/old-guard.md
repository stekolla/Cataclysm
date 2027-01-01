# Old Guard

The Old Guard claims federal continuity. Local officers, liaisons, and expeditions provide evidence of surviving organization, not proof of centralized control or authority everywhere.

The [regional design](#regional-design) gives the detachment a National Guard armory
and makes it the main faction route to late-game power armor. The evidence below sets
the limits on what we can assume when writing that story.

## Established foundation

The evidence below describes **existing game content**, including statements made by NPCs. A character's report about distant events establishes what that character says or believes, not necessarily an independently verified world fact.

| Existing evidence                                                                                                                                                                                                       | Source and interpretation                                                                                                                                                                                                                                                                                                             |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| The Old Guard is identified as the remains of the federal government; soldiers patrol under its banner, while its total strength is unknown.                                                                            | [`old_guard` faction definition](../../data/json/npcs/factions.json). This does not define a nationwide command structure or exact force size.                                                                                                                                                                                        |
| A regional federal liaison says the government was not entirely destroyed and that he coordinates civilian and militia support for military operations.                                                                 | [Old Guard representative](../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json). This is a local representative describing his assignment and institutional understanding.                                                                                                                         |
| The liaison describes severely degraded communications between regional commands and identifies the **2nd Fleet** as a major surviving center of operations, with military and civilian vessels off the Atlantic coast. | Same dialogue. Preserve the reported existence and significance of the fleet in the setting, but do not treat every statement about its composition, reach, or policies as verified knowledge available to every character.                                                                                                           |
| The liaison reports that he was conscripted and describes instances of the Old Guard compelling civilians to surrender needed resources.                                                                                | Same dialogue. This establishes an existing account of coercive authority, not a universal practice adopted by all commands.                                                                                                                                                                                                          |
| A doctor at the Refugee Center says he was drafted by the Old Guard to screen arrivals for possible infection.                                                                                                          | [Old Guard doctor](../../data/json/npcs/refugee_center/surface_staff/NPC_old_guard_doctor.json). His professional interests in unusual mutations are his own; they are not automatically national Old Guard policy.                                                                                                                   |
| A military expedition at the Necropolis is attempting to secure a damaged underground facility and restore systems for potential regional use.                                                                          | [Necropolis captain](../../data/json/npcs/necropolis/NPC_Old_Guard_Captain.json) and [communications specialist](../../data/json/npcs/necropolis/NPC_Old_Guard_Commo.json). The captain describes entering with approximately two dozen personnel and hopes of establishing a base; those are his account and operational intentions. |
| The Old Guard cooperates with the Free Merchants on regional security and receives personnel and supplies in return.                                                                                                    | [Old Guard liaison](../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json). Specific reciprocal obligations remain context-dependent.                                                                                                                                                                |
| The Old Guard supported the establishment of a defensible site at Tacoma.                                                                                                                                               | [Calvin Rusk](../../data/json/npcs/tacoma_ranch/NPC_ranch_foreman.json) says the Old Guard sent him and Samir to make the site defensible. This does not establish permanent military rule.                                                                                                                                           |
| The Old Guard is hostile to Hell's Raiders in faction relations and existing missions.                                                                                                                                  | [`factions.json`](../../data/json/npcs/factions.json) and [liaison missions](../../data/json/npcs/refugee_center/surface_visitors/NPC_old_guard_representative.json).                                                                                                                                                                 |

**Limits of the evidence:** The sources do not establish the current nationwide hierarchy, the actual reach or condition of the 2nd Fleet, uniform recruitment or requisition policies, the full set of surviving federal institutions, or uninterrupted control over any territory. Nor do they make every former government scientist or secured laboratory part of the Old Guard.

## Authoring boundaries

Write from what an individual command can know, supply, and enforce. Working with civilian settlements does not make them subordinate.

## Regional design

The following is **design direction for Cataclysm: Fault Lines**. The armory, staffing,
personal names, assignments and stock described here are proposed. The existing contacts
are at the Refugee Center and the Necropolis. Use [Hub 01](hub-01.md) as the benchmark
for a player finding the right person, earning access through fieldwork and coming back
to use a capability they helped restore.

### What is the regional situation?

A small federal detachment has consolidated at a surviving National Guard armory. The
building gives the command a defensible address. Its former occupants left to cover
evacuation routes, taking most of the deployable equipment with them. Some returned.
Others are still on the duty board because nobody knows what happened to them.

Plan for roughly two dozen people at the armory across all shifts, including attached
civilian specialists. Count the liaison and doctor at the Center separately. The captain's
account of two dozen entering the Necropolis describes a different force at an earlier
moment. Leave its current strength and the total regional headcount open.

A sentry can admit a visitor to the front desk. Beyond it, a drill hall serves as a
briefing and receiving area. A radio room, aid station, issue counter and vehicle bay
support daily work. Keep weapons storage and command records under guard. Show the
limits of the post in use. A truck sits under repair while the other carries supplies.
A mechanic can inspect recovered equipment but lacks the tools to return a powered suit
to service. The radio watch can hear calls the commander cannot spare anyone to answer.

The armory can support a detachment. It has neither the beds nor the protected space to
take in the people crowding the Center. That gives the Necropolis captain a reason to
pursue a permanent base even while the armory is working.

### What needs doing first?

Find the people who went out on the last evacuation runs and establish which routes can
still carry relief. A transport detail missed its check-in. Its last manifest lists a
shelter as evacuated, but families at the Center are still waiting for passengers. A
survivor who can travel independently can settle a question that radio traffic cannot.

Give that first investigation a concrete payoff. The detail split up to take injured
passengers to an aid post. A corrected list lets the liaison give families an answer and
the doctor identify where to send supplies. The player learns where the detachment is
based and earns an introduction. Let someone who found the post first report what they
know. A report that accounts for the missing people is worth hearing even if the truck
could not be recovered.

The next priorities are to restore contact with isolated personnel, replenish field
supplies and learn whether the Necropolis expedition can still carry out its assignment.
Keep the reported 2nd Fleet in conversation as a source of hope and uncertainty. The
regional story should stand on what the player can verify nearby.

### How do other factions fit?

- **[Free Merchants](free-merchants.md).** The liaison relies on Owen's drivers for
  sightings and supplies. Merchants want warnings about dangerous roads and help when a
  crew goes missing. An accusation against a Center guard belongs in the existing
  informant story. Give the player a reason to consider who should hear the evidence
  before acting on the liaison's suspicions.
- **[Tacoma Commune](tacoma-commune.md).** Calvin can explain the original defensive
  work. Joan can say how much food the ranch can spare. Let the quartermaster ask for
  provisions and offer tools or protective equipment in exchange. A request that cuts
  into seed stock gives Joan good reason to refuse. The ranch decides what leaves.
- **[Hub 01](hub-01.md).** Treat cooperation as a new possibility. The detachment can
  identify a military load and its last destination. A Hub specialist might interpret
  an unfamiliar component. Let a relationship with either side provide useful context
  without making Hub admission a prerequisite for military equipment.
- **Hell's Raiders.** Keep the threat to travelers and the existing conflict. Give a
  missing driver's account, the liaison's suspicions and evidence found in the field
  different weight. Some disappearances have other causes.

### Who does the player get to know?

These are working names and character briefs. Keep the existing contacts and their
responsibilities when developing them. Give each person knowledge they could have
acquired through their own work.

| Contact                                                   | What brings the player to them                                         | What matters to them                                                                                                                         |
| --------------------------------------------------------- | ---------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| Daniel Keene, federal liaison at the Center               | Civilian requests, field reports and the Marshal appointment           | A conscript who used to coordinate emergency shelter beds. He remembers promising families a ride and hates admitting he lost track of them. |
| Dr. Leon Price, drafted physician at the Center           | Arrival screening, implant work and infection research                 | He recognizes names on Keene's lists as former patients. He wants to know what happened to them before sending another sample to a lab.      |
| Major Evelyn Brooks, armory commander                     | Explains the post's priorities and requests a Necropolis assessment    | She committed scarce transport to the evacuation. She wants an honest assessment of what a second base would cost.                           |
| First Sergeant Luis Vega, operations                      | Missing personnel, route investigations and security work              | He trained the missing drivers and suspects the instructions they received were impossible to follow.                                        |
| Sergeant Nina Bell, quartermaster                         | Buys useful salvage and sells field supplies and cleared equipment     | She remembers who signed out each suit. She needs enough spares to support whatever she releases.                                            |
| Jo Park, civilian mechanic                                | Identifies recovered assemblies and explains power armor fit and power | A former depot technician who wants the workshop equipped to test a whole suit before Bell sells it.                                         |
| Corporal Ellis Grant, radio watch                         | Explains partial calls, last known positions and new leads             | He keeps a separate log of unanswered civilian calls. He and Vega disagree about which one warrants a trip.                                  |
| Captain Warren Hale, Necropolis expedition                | Gives the status report and explains the case for staying              | He believes the shelter capacity justifies the risk. Brooks needs evidence about what still works.                                           |
| Sergeant First Class Iris Webb, expedition communications | Missing communications team, frequencies and repeater work             | She wants Grant to confirm who can actually be heard before she sends someone to another station.                                            |

Let the sentry, duty medic and other soldiers show how the post runs. A person can have a
story without offering a mission. Keep Price at the Center and give Grant responsibility
for interpreting reports at home while Webb works on the damaged network in the field.

### What does the player gain?

**Early game.** The liaison offers a civilian way in through the missing transport detail.
The sentry can explain the post and direct walk-ins to the same work. Keep the doctor's
existing services and research accessible independently. A player who declines violent
work should still be able to earn the detachment's trust.

**Middle game.** After the introduction, let the player choose between Vega's operations,
Bell and Park's recovery work, and Grant's investigations. Point to all three at the front
desk. Keep the existing bandit, informant and Raider assignments in the security line.
Make the oath and responsibilities explicit before accepting the appointment. Preserve
Marshal recognition and the captain's military introduction. Give civilian contractors
a way to deliver a requested report and pursue equipment recovery without taking the oath.

Bell starts with field clothing, boots, load-bearing gear, first aid, rations and common
maintenance supplies. Recovering a missing shipment opens limited recurring sales of
service rifles, magazines, compatible ammunition, helmets and ballistic protection.
Explain what Bell buys and what she expects to receive next. Start with ordinary trade
and Merch where accepted. Check actual quotes before setting quantities and pay.

**Late game.** Give the player two substantial reasons to leave the armory. The
[Necropolis expedition](../../data/json/npcs/necropolis/NPC_Old_Guard_Captain.json)
can tell Brooks whether the facility could shelter anyone. The equipment recovery work
below can put a survivor in powered armor. Let either lead come first. If the player recovers the armor
first, let it make the descent easier. If they reach the vault first, Webb can help
identify the transport's last reported position.

## Power armor through the quartermaster

Make the Old Guard the dependable way to earn access to and **buy a complete working
suit**. An ordinary armory would have little reason to stock these systems. A specialist
unit staged there during the evacuation and took its equipment forward. Park knows where
it was serviced. Bell has the issue records. Together they can trace the unit's last shipment.
They need someone who can bring it back.

1. **Identify the load.** Once the player has helped restore supply, Bell shows them the
   unit's issue record and explains what the program will eventually sell. Park can
   identify a component the player already owns. Offer compatible storage and a portable
   power supply early enough to benefit someone who found a frame independently.
2. **Restore the workshop.** Recover the test equipment from the unit's maintenance
   site. Let the player inspect the restored bench in the vehicle bay and ask Park about
   clothing conflicts, attachments and power. Use a visible change and conversation for
   this milestone. The bench needs no new repair mechanic.
3. **Recover the reserve stock.** The records point to a stranded equipment transport.
   Plan the [expedition](late-game-progression-and-expeditions.md) around finding the
   detached load and getting it out. Make the service approach, cargo and return route
   matter. Tell the player what must come back and what Bell will release in exchange.
   Keep the first complete set available for purchase after the report.
4. **Keep a suit in the field.** Sell components separately so a player can fill a gap.
   Restock power supplies, compatible carrying gear and limited replacements. A later
   recovery can open light or heavy configurations with different tradeoffs. Give an
   established owner a reason to visit even if they never buy another exoskeleton.

Use the [existing armor definitions](../../data/json/items/armor/power_armor.json) and
[power supplies](../../data/json/items/tool/electronics.json) as the starting point.
Price the standard exoskeleton (`power_armor_exo_2`), plating (`power_armor_plating_2`)
and helmet (`power_armor_helmet_basic`) together with a UPS, charged compatible batteries
and a way to carry them. A hauling frame or military exo-suit serves a different purpose.
Preserve independent finds and the [Power Armor Soldier start](../../data/json/professions.json).

Before balancing the offer, follow [one path through the costs](design-a-faction-or-settlement.md#budget-one-useful-path-at-a-time)
and check [prices and restocking](balance-merchant-prices.md). Budget guaranteed pay and
accepted salvage against the actual first working loadout. Avoid requiring repeated
assignments to pay for it. In play, buy the set without Hub supplies or bionics, equip
it, power it, carry a weapon and spare power, and complete a trip away from the armory.
Check what happens when power runs out. Return after restock with a partial suit and
verify the missing piece can be bought without repeating the story.
