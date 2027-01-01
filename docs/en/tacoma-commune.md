# Tacoma Commune

Tacoma is an emerging agricultural community. The [Free Merchants](free-merchants.md)
need food and materials. Tacoma needs to keep enough seed for another planting and enough
hands to defend the ranch. Use this [settlement](design-a-faction-or-settlement.md) to
follow how a local improvement affects residents, trade and obligations to outsiders.

## Arrival and authority

Players can find the ranch independently. At the Refugee Center, [Owen Mercer](../../data/json/npcs/refugee_center/surface_staff/NPC_Owen_Mercer.json)
offers _Retrieve Prospectus_ after _Missing Caravan_. Accepting marks the foreman's
section of the ranch (`ranch_camp_67`). Ask Calvin for the prospectus and finish the
exchange with “Thanks.” Ask again if the copy is lost before delivery. Return the document to Owen for 50 Merch. Local development
doesn't require this introduction.

Owen describes a survivor returning to an existing ranch with labor arranged through the
Center. His account leaves ownership open. [Calvin Rusk](../../data/json/npcs/tacoma_ranch/NPC_ranch_foreman.json)
credits the Old Guard with sending him and Samir to make the site defensible. That
establishes neither a permanent garrison nor political control. Tacoma has its
[own faction](../../data/json/npcs/factions.json). Calvin coordinates infrastructure
and Joan Calder directs agriculture. Neither role settles who governs the community.

Use the [starting placements](../../data/json/mapgen/ranch_camp.json) to find the crews.
The tile numbers below identify sections independent of rotation. All are on the surface.

| Section                  | Who is there before improvements                 | First conversation to try                                                                          |
| ------------------------ | ------------------------------------------------ | -------------------------------------------------------------------------------------------------- |
| Garage and entrance (67) | Calvin, Nell Harding, Samir Holt and Eddie Marsh | Ask Nell for directions, Calvin about development projects or Eddie about his building experience. |
| Farm crew (57)           | Joan, Ruth Keene, Dale Voss and Marta Salcedo    | Trade with Joan, ask Ruth about her grandfather or ask Marta about meals.                          |
| Scavengers (49)          | Rhea Vance                                       | Ask what it would take to equip the teams. Finish that exchange to put radios on Calvin's list.    |

## Development projects

Ask Calvin about development projects. Six offers are available independently. The last
two in the table have individual prerequisites. Multiple jobs can be active together.
Bring the supplies back to Calvin. His [mission definitions](../../data/json/npcs/tacoma_ranch/NPC_ranch_foreman.json)
and the [facility updates](../../data/json/npcs/tacoma_ranch/mission_mapgen_tacoma_commune.json)
determine which residents and services appear. Payments below count explicit Merch awards.

| Project                        | Supplies and prerequisites                                                                                           | Merch | What to look for after reporting                                                             |
| ------------------------------ | -------------------------------------------------------------------------------------------------------------------- | ----: | -------------------------------------------------------------------------------------------- |
| Make the Barn Livable          | 40 planks                                                                                                            |    24 | Doors and beds in the barn. Calvin can now open the bar.                                     |
| Prepare the Fields             | 40 seeds of one crop from wheat, corn, barley, beans, potatoes or carrots                                            |    10 | Prepared rows, Leon Sato at section 66, Joan's projects and two regional conversations.      |
| Secure Clean Water             | 12 steel pipes                                                                                                       |    12 | Hand pump at the well and fireplaces in the barn. Lou can tell a different water story.      |
| Complete the Sawmill           | One electric motor                                                                                                   |    10 | Finished mill and Otis Byrne. Leon handles log orders separately.                            |
| Open the Clinic                | Two matching compact, individual or full first-aid kits                                                              |    24 | Nina Flores offers supplies, treatment and physician recruitment.                            |
| Equip the Vehicle Workshop     | One arc welder                                                                                                       |    12 | Benji Ortiz trades tools and parts at the finished workshop.                                 |
| Establish Scavenger Operations | Two two-way radios after [Rhea's equipment conversation](../../data/json/npcs/tacoma_ranch/NPC_ranch_scavenger.json) |     8 | Rhea offers trade and a lead on Barton. Kit Avery appears at section 66.                     |
| Open the Bar                   | One brewing still after the barn                                                                                     |     2 | Lou Finch trades drinks and discusses the crews. Calvin's account of the settlement changes. |

_Find the Occupied Lumbermill_ is an optional lead from Calvin when sourcing planks.
Visiting the marked mill is separate from supplying the barn and completing Tacoma's
own sawmill. Planks from other sources work.

Two specialists offer three further assignments. Report to the person who offered the job.

- After preparing the fields, ask [Joan](../../data/json/npcs/tacoma_ranch/NPC_ranch_crop_overseer.json)
  for _Improve the Fields_. Deliver 30 units of liquid fertilizer for 5 Merch, extra rows
  and expanded agricultural stock. Then _Build the Greenhouse_ takes 30 glass sheets for
  16 Merch, a greenhouse and a wider range of crops.
- After opening the clinic, ask [Nina](../../data/json/npcs/tacoma_ranch/NPC_ranch_nurse.json)
  for _Recruit a Physician_. Hand over an anesthesia kit for 24 Merch.
  [Ellis Rane](../../data/json/npcs/tacoma_ranch/NPC_ranch_doctor.json) offers implant
  installation and removal. Nina keeps the medical shop.

## Resident stories

### Around the ranch

- [The Carpenter's Secret](../../data/json/npcs/tacoma_ranch/tacoma_carpenters_secret.json).
  Ask Eddie how much building he has done. _Inspect Eddie's West Fence_ records a
  visit to the marked section (64). Return to Eddie to resolve the repair. Samir's
  advice changes the briefing. Fabrication 2 or two planks earns 3 Merch. Asking
  Eddie to work with Samir earns 2 Merch. All three repair the brace.
- [The Bitter Harvest](../../data/json/npcs/tacoma_ranch/tacoma_bitter_harvest.json).
  Ask Marta how she likes it here and why she hasn't been eating. First aid 2 and
  conversations with Joan, Ruth and Calvin provide optional leads. Take the receiving
  ledger from the grain store east of the garage (62) to Calvin. Warn everyone or
  reach cooks and diners first. Both withdraw the grain and pay 6 Merch. Check back
  with Marta and Calvin.
- [A Fair Share](../../data/json/npcs/tacoma_ranch/tacoma_fair_share.json).
  After preparing the fields, ask Dale about workers' shares and the shortfall.
  The journal tracks each account. Ask Dale for a reminder. Older investigations
  pick up the journal entry when the player next speaks to Dale or Calvin. Get Joan's,
  Calvin's and Owen's figures in any order. Reconcile the seventeen sacks with Calvin.
  Split the last two between workers and reserve or let the crew control both as a
  reserve. The posted terms at the garage and Dale's account reflect the choice.
  Both earn Calvin's trust without a cash payment.

### Trips outside Tacoma

| Story and offer                                                                                                                                                 | Surface destination and evidence                                                                                                       | Resolution                                                                                                                                                     |
| --------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [The Last Seeds](../../data/json/npcs/tacoma_ranch/tacoma_last_seeds.json) — ask Ruth about her grandfather, even before preparing the fields                   | Keene Smallholding. Recover the seed tin and optionally the planting book.                                                             | Return the tin to Ruth for ten Keene bean seeds. Returning the book changes her account of the planting.                                                       |
| [The First Surplus](../../data/json/npcs/tacoma_ranch/tacoma_first_surplus.json) — after preparing the fields, ask Joan about surplus and Calvin about the road | Alder Weigh Station. Agree with Inez Shaw on a clearing crew and traffic watch or lumber for a footpath and a spotter from the Center. | Confirm the trial with Owen. Once the lane clears, speak to him again to enable shipment stock. No cargo hand-in or cash payment. Ask Joan what she will send. |
| [The Third Man](../../data/json/npcs/tacoma_ranch/tacoma_third_man.json) — after the depot, ask Rhea what makes a run worthwhile and whether someone is out now | Barton Hoist Works. Find the office docket. Optionally question Lyle Dennett in the fenced loading area.                               | Rhea can bar Lyle on the docket alone (+1 trust). Hearing his statement also permits testimony and depot duty (+2 trust). Both award Barton goggles.           |

### Missing evidence and interrupted deliveries

On acceptance the ledger, tin and docket are checked against the player's inventory
and the destination. If the required item goes missing, ask Calvin, Ruth or Rhea
respectively to check the lead again. This [guarded update](mission-json.md) keeps
the active mission and restores missing evidence at the site. Stashing it elsewhere
can leave a spare copy. The planting book and Lyle's testimony remain optional.

Both Alder arrangements require a valid destination and a successful lane update.
After Owen agrees, allow a game turn for mission processing. If Inez or Owen is
unavailable, Calvin can call off the trial. This closes the attempt as failed.
Resolve an obstruction or contact problem before asking him to mark the road again.
Retrying does not replace a dead contact.

### Return visits

Ask [Lou](../../data/json/npcs/tacoma_ranch/NPC_ranch_bartender.json) about the crews and
stay for another story. Compare Marta's warning, Dale's agreement, Eddie's repair and
the well before and after helping. Follow the “No shop talk” sign back to Eddie.
Preserve these conversations when changing the order of projects.

Calvin can discuss work for [Dana](../../data/json/npcs/refugee_center/surface_refugees/NPC_Dana_Nunez.json)
and [Pablo Nunez](../../data/json/npcs/refugee_center/surface_refugees/NPC_Pablo_Nunez.json).
Their conversations advance the discussion of moving. They do not relocate the family.

## Trade and services

Use the [merchant pricing guide](balance-merchant-prices.md) when comparing quotes.
Tacoma uses Merch. The local shops generally sell at 140% of base value and buy at 40%,
with selected specialist purchases at 60% before trade adjustments. Check actual totals
for stacks. Service options that check notes in inventory require cash even with shop credit.

| Contact                                                                | What brings the player back                                                                                                                                                |
| ---------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Joan                                                                   | Staple seed, tools, flour and dry beans. Expanded rows increase supplies and the greenhouse adds varieties. A single starting shipment needn't contain 40 of any one seed. |
| Owen after the trial                                                   | Hardware plus eight wheat seeds, eight bean seeds, four units of dry beans and four of flour. The imported goods use 210% pricing. Joan retains the broader selection.     |
| [Benji](../../data/json/npcs/tacoma_ranch/NPC_ranch_scrapper.json)     | Tools, supplies and vehicle parts. A replacement welder is possible, not guaranteed.                                                                                       |
| Rhea                                                                   | Packs, clothing, lighting and repair supplies. Opening the depot enables trade with the existing resident.                                                                 |
| Nina and Ellis                                                         | Medical supplies and paid treatment from Nina (20 Merch alone, 40 with nearby companions). Ellis quotes implant procedures separately.                                     |
| [Leon](../../data/json/npcs/tacoma_ranch/NPC_ranch_woodcutter1.json)   | Ten logs for 10 Merch or a hundred for 80, delivered immediately to the entrance garage. Wait one day or seven days respectively before ordering again.                    |
| Lou and [Kit](../../data/json/npcs/tacoma_ranch/NPC_ranch_barber.json) | Alcohol at the bar. Kit charges 3 Merch for a shave or 6 for a haircut.                                                                                                    |

First trade generates inventory. Upgrading Joan or Owen changes the class used for future
stock. Existing stock, credit and restock timing carry over. Compare the next shipment
after the default three-day interval, adjusted by `RESTOCK_DELAY_MULT`. See
[dialogue effects](../../src/npctalk.cpp) and [shop restocking](../../src/npc.cpp).

Calvin pays 102 Merch across all eight projects. Joan pays 21 and Nina pays 24, for
147 before input costs, trade, stories and Owen's separate introduction. Opening the clinic
pays for one personal treatment with 4 Merch left. Recruitment brings total clinic
earnings to 48, enough for a group visit. Preparing the fields pays for a ten-log order.
These comparisons assume the supplies were already on hand.

## Gameplay acceptance

### Service checks

- Compare Leon's quote with available responses at 9, 10, 79 and 80 Merch. Obstruct
  the entrance garage and try a large order. Check that partial orders leave no logs,
  take no notes and impose no cooldown. Clear it and verify delivery on a rotated site.
- Ask Nina for treatment again before 30 minutes (individual) or an hour (group).
  Neither paid response should appear while busy. Check that supplies remain for sale.
- Ask Rhea about the next haul before and after the deadline. Trade directly from
  the reply. At Joan's, compare a fractional-cent seed label with the total for a stack.

### Phase 2 browser checks

Used isolated Survivor worlds, direct travel, supplied items and notes, and normal
dialogue choices. These checks cover transactions and progression, not gathering time.

- Seed 12345. The field payment bought ten logs. With the garage obstructed, a
  hundred-log order left those ten logs and all 80 notes intact. Opening the floor
  allowed immediate delivery of the full hundred. Cleared Leon's busy effect between
  order sizes. Both ranch samples faced north.
- One treatment left 4 of the clinic's 24 Merch. With more notes supplied, Nina
  still hid both paid choices while busy. Advanced the clock beyond restock and
  opened trade from Rhea's reply. Checked seed prices at 1280×720 and 800×480.
- Collected the three tallies and chose the crew reserve. The journal advanced to
  terms, then completed. The spotter agreement cleared south-facing Alder and
  enabled Owen's imports. Restored a snapshot with three active investigations,
  removed the ledger, tin and docket, and asked each contact twice for another lead.
  Each destination held one replacement. All three original missions stayed active.
- Seed 4567. Suspended the trial, retried and completed the crew arrangement at
  east-facing Alder. Removed the ledger before accepting Marta's job and verified
  its return. Assigned the prospectus job directly and got a replacement after
  losing the first copy. Nina charged 40 Merch for the group option.

### Original baseline before the service changes

In an isolated [browser harness](../../build-scripts/README.md#interactive-browser-testing)
session with checkout data, Survivor seed 12345, city size 8 and spacing 4, the ranch
generated facing north. Used `game goto ranch_camp_67`, NPC and mission travel shortcuts,
supplied hand-ins and extra Merch. Selected dialogue responses in the game. This run
checks progression with supplies on hand. It does not measure natural travel or gathering costs.

- Started without Owen's introduction. Completed fields, depot, clinic, physician,
  barn, well, mill, workshop, bar, field expansion and greenhouse in that order.
  All eleven missions completed. After accounting for 4,800 supplied Merch, one
  ten-log purchase and two treatments, the 3,987 balance matched 147 in awards.
  Found ten logs in the garage and located Leon, Kit, Nina, Ellis, Otis, Benji and Lou.
- After the fields alone, chose the crew arrangement with Inez. Owen confirmed it on
  first meeting. His first trade showed both seeds, flour and beans alongside hardware.
  Returned to south-facing Alder and checked the closed gate and rubble positions.
  Both were clear pavement. Later assigned _Retrieve Prospectus_ directly to skip
  Owen's earlier jobs. Calvin supplied the document and Owen paid 50 Merch.
- Opened Joan's shop before her upgrades. It kept the same stock immediately after
  greenhouse completion. Advanced the clock 73 hours with the harness. Her next trade
  included tomatoes, cucumbers and their seeds. Checked Rhea's shop and restock reply.
- Visited Eddie's marker and chose Samir's help. Confirmed the ledger, tin, book,
  docket and Lyle at the generated destinations. Used supplied copies for the
  hand-ins, bypassing physical retrieval. Chose public disclosure, returned the book
  and heard Lyle's statement before choosing depot duty. Checked mission completion,
  ten bean seeds, goggles and 8 Merch across the fence and grain stories.
- Collected Joan's, Calvin's and Owen's tallies, split the last two sacks with Calvin
  and heard Lou describe Dale taking his share home.

### Checks to repeat or extend

Use [browser snapshots](browser-snapshots.md) before branching. Record seed, orientation,
fixture shortcuts and observed results. Use [generated-map inspection](game-inspect.md)
for placement and rotation questions.

1. Follow Owen's normal chain from _Missing Caravan_ and separately arrive unintroduced.
   Check the marker, prospectus replacement if lost, barn lumbermill lead and turn-in.
   Find the next contact using only the journal and spoken directions.
2. Accept several projects together. Try mixed seeds and kits, cancel a conversation
   after payment, save and reload, then resume. Confirm one payment and one crew per
   project. Reverse barn and well, mill and fields, and clinic and depot. Inspect the
   pump, beds, roof, machinery and staff after both orders.
3. Visit the story sites before acceptance and retrieve the actual evidence. Try the
   other fence repairs, targeted warnings, crew-controlled reserve, tin alone, docket
   without Lyle and the lumber agreement. Compare notices, the lane and Lou's accounts.
   Check unavailable contacts and old saves partway through a job.
4. Trade with Joan and Owen before upgrades. Spend credit, check the next shipment
   and compare the same basket. Verify both log quantities and cooldowns, Nina's
   individual and party treatment, Ellis's quote and Kit's prices. Return after the
   last job and check which services remain available.
