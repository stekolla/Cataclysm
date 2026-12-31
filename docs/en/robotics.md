# Robotics

Choose robots that fit the location's former purpose. In civilian areas, place benign service
machines more often than haywire ones. Use security where access was restricted, not as a
substitute for ordinary service machines.

| Role            | Suitable locations and encounters                                                                                                            |
| --------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| Consumer        | Grocers, malls, homes, and showrooms; grocery bots assist shoppers.                                                                          |
| Commercial      | Restricted office floors, service centers, and depot compounds; skitterbots and security androids guard property without military firepower. |
| Industrial      | Warehouses, freight yards, manufacturing plants, and public works; haulers move cargo and Ford Sanitron cleaners handle waste.               |
| Medical         | Hospitals and clinics; nurse bots are service machines, with defective units as occasional hazards.                                          |
| Law enforcement | Police facilities and secured civic sites; patrol, surveillance, and riot control platforms respond to intruders.                            |
| Military        | Bases and military facilities; armed platforms should not be routine civilian encounters.                                                    |
| Experimental    | Research sites such as Hub 01; use prototypes and bodyguards only where their presence fits the facility's work.                             |

Functional robots retain their original purpose. Utility robots generally leave survivors
alone, while unauthorized survivors are targets for security robots. Haywire robots are
separate monster definitions: they attack survivors and zombies but do not seek out other
robots. Grocery bots grab, haulers ram, and cleaners are slow and use ordinary melee. The
commercial security android is functional and alternates melee with a short-range shock.
Robots and zombies still fight; avoid armor that makes ordinary zombies unable to hurt them.

## Spawn groups

Use these [monster groups](control-monster-spawns.md) only after deciding that a location
should spawn a robot. The percentages select which robot appears, not whether a robot spawns.
For fixed-frequency groups, the first listed robot is the fallback and takes all remaining
rolls. Industrial utility instead uses two weighted subgroups with no unused rolls.

| Group                             | Conditional distribution                        |
| --------------------------------- | ----------------------------------------------- |
| `GROUP_ROBOT_GROCERY`             | 65% normal grocery bot, 20% busted, 15% haywire |
| `GROUP_ROBOT_HAULER`              | 80% normal hauler, 20% haywire                  |
| `GROUP_ROBOT_CLEANER`             | 80% normal cleaner, 20% haywire                 |
| `GROUP_ROBOT_COMMERCIAL_SECURITY` | 60% skitterbot, 40% security android            |
| `GROUP_ROBOT_MEDICAL`             | 80% nursebot, 20% defective nursebot            |
| `GROUP_ROBOT_LAW_ENFORCEMENT`     | 40% eyebot, 35% copbot, 25% riotbot             |
| `GROUP_ROBOT_INDUSTRIAL_UTILITY`  | 60% hauler group, 40% cleaner group             |

## Location populations

Counts apply to the whole facility, not each overmap tile. Each active population rolls
independently of other populations and the local zombie group. Wrecks are independent of
active robots and follow the [ordinary loot rules](make-a-loot-group.md#account-for-world-loot-availability),
including wrecks placed in repair scenes. The table assumes 1× loot availability.

| Facility                     | Active robots (chance; count if selected)                                                   | Wreckage (chance; count)              |
| ---------------------------- | ------------------------------------------------------------------------------------------- | ------------------------------------- |
| Grocery store                | Grocery (30%; 1–2)                                                                          | Grocery (10%; 1)                      |
| Megastore                    | Grocery (60%; 2–4)                                                                          | Grocery (20%; 1–2)                    |
| Shopping mall                | Grocery (75%; 3 or 6), commercial security (60%; 1–3)                                       | Grocery or security (30%; 1–3)        |
| Hospital                     | Medical (80%; 2–4)                                                                          | Nursebot (20%; 1–2)                   |
| Police station               | Law enforcement (75%; 1–3)                                                                  | Police or riot-control bot (15%; 1)   |
| Bank                         | Security android (50%; 1–2)                                                                 | —                                     |
| Industrial center            | Hauler (80%; 2–4), cleaner (50%; 1–2)                                                       | Hauler or cleaner (30%; 1–3)          |
| Public works                 | Industrial utility (40%; 1–2)                                                               | Hauler or cleaner (15%; 1)            |
| Warehouse                    | Hauler (25%; 1–2)                                                                           | Hauler (10%; 1)                       |
| Automated logistics depot    | [Utility and security](#automated-logistics-depot)                                          | Hauler or cleaner (80%; 1–3)          |
| Robotics service center      | Industrial utility (30%; at most 1)                                                         | Skitterbot, hauler, grocery (100%)    |
| Robotics showroom            | Grocery (100%; 1–2), extra grocery (50%; 1), skitterbot (50%; 1), security android (10%; 1) | Skitterbot (30%; 1)                   |
| Robot recycling facility     | Cleaner (75%; 1)                                                                            | Two grocery bots and a hauler (100%)  |
| Robotics manufacturing plant | [Production and test platforms](#robotics-manufacturing-plant)                              | Civilian assembly rejects (100%; 3–6) |
| Sewage treatment             | Cleaner (60%; 1–3)                                                                          | Cleaner (15%; 1)                      |
| Office tower                 | Commercial security (30%; 1–2)                                                              | —                                     |
| Hotel                        | Cleaner or commercial security (25%; 1–2)                                                   | —                                     |
| Electronics store            | Skitterbot (20%; 1)                                                                         | —                                     |
| Home improvement superstore  | Hauler (40%; 1–3)                                                                           | —                                     |
| Post office                  | Hauler (20%; 1)                                                                             | —                                     |
| Power plant                  | Cleaner or commercial security (40%; 1–2)                                                   | —                                     |
| Large apartment complex      | Skitterbot or grocery (15%; 1–2)                                                            | —                                     |
| Selected modern houses       | Skitterbot (2%; 1)                                                                          | —                                     |

Use a weighted nested placement with a `null` alternative for one roll per population.
Inside the selected chunk, guaranteed `place_monster` entries with `one_or_none` cap each
draw at one, regardless of the monster density setting. Do not put the probability on each
repeated monster draw. In the mall, two independent 50% grocery deployments of three each
cover the ground-floor food court and an upper concourse. This preserves the 75% chance of
at least one deployment without putting all six robots on one tile.

Keep active placements on open work areas or corridors with room to pass. Put occasional
wrecks near equipment or shelving, not in every active encounter. The new public works
robots start in the southern workshop, away from the rescue and extraction tiles. Abandoned
warehouses, military sites, experimental sites, and existing bank terminal responses keep
their existing encounters.

### Automated logistics depot

This roadside 2×2 depot belonged to a regional freight contractor that also handled
emergency supplies. Compared with a warehouse, it has a dedicated robotics workshop and
commercial security. Compared with an industrial center or public works yard, it concentrates
electronics and mechanical salvage in a smaller footprint. It has no military robot pool or
military stockpile.

In the canonical north rotation, receiving is northwest, distribution northeast, the workshop
southwest, and administration southeast. The road arrives at the south edge of the southwest
tile; its driveway leads to the open-air yard. A workshop ladder reaches the shared roof.
The yard and distribution hall each start with a hauler, and a separate 50% roll adds a
second hauler to the yard. A security android always starts near the vault. The service
corridor has a 75% chance of 1–2 additional commercial security robots, and the workshop
has a separate 75% chance of 1–2 cleaners. Wrecks are clustered at workshop service bays.
Four workforce zombies are fixed and four more each roll at 50% at default monster density.

The **Logistics Operations Control** terminal is at `(38, 29)` from the northwest corner of the
48×48 layout (southeast tile, local `(14, 5)`). Keep it on that tile with the vault door at
`(38, 25)`: the standard unlock action is limited to the user's overmap tile and an eight-square
radius. Inventory access does not change robot behavior and does not require a Hub assignment.

**Force Projection** uses this existing terminal to install Hub security credentials. Only the
selected depot's ground-level footprint is authorized, including all four rotated quadrants in
its dimension. Surviving commercial security androids and skitterbots in that footprint stop
targeting the player and continue to oppose zombies. They do not follow the player, take orders,
or become player-owned. Haywire robots, ordinary utility robots, and player-owned machines
are unchanged.

The world remembers the authorized footprint for guards that spawn or load later. Authorized
guards retain their credentials if they leave the depot or the game is saved and reloaded.
Authorization does not restore destroyed guards, unlock inventory, or change another depot.

### Robotics service center

An uncommon one-tile civilian repair shop (`s_robotics_service`). A glass entry opens
onto the intake counter. Separate metal doors on the same street feed a straight
cart aisle past receiving to the marked test floor. Electronics diagnostics and
mechanical repair face each other across the aisle. The matching roof has no
interior access.

The regular salvage is electrician's tools, mechanical tools, modules, and replacement
assemblies. A skitterbot sits opened up at the diagnostic bench, a hauler waits beside the
mechanical bench, and a grocery bot is staged by receiving. Staff zombies and an occasional
hauler or cleaner can interrupt a visit. The shop does not stock intact robots or military
equipment.

### Robotics showroom

An uncommon one-tile urban Uncanny retailer (`s_robotics_showroom`). A robotic arm
serves a breakfast table in a furnished window display. Electronics and manuals line
the sales floor opposite the display. A shared sales and service counter separates
the showroom from the staff workshop and locked stockroom.
Two to four ordinary zombies share the store with live demonstration and security units.
The locked retail stockroom rolls independently for an inactive grocery bot (65%) and skitterbot
(35%). Consumer electronics and manuals round out the inventory, with little specialized salvage.

### Robot recycling facility

This two-tile industrial service site (`robot_recycling_facility`) strips discarded
civilian robots instead of repairing or selling them. In the north rotation, a west
dispatch door and a separate east freight entrance face the street. The west racks
offer a tiny motor and sensor array without tools; a short wall screens the racks
from the receiving bay. The processing line links heavier wrecks and teardown
benches to sorted material bins and a metal compactor. Wrecks use ordinary item
disassembly. The compactor accepts sorted metals, not intact robots, and the
conveyor does not move items. A worker zombie can spawn in receiving (65%).

### Robotics manufacturing plant

A road-connected 3×2 commercial plant (`robotics_manufacturing_plant`). The [plant layout
reference](robotics-manufacturing-plant.md) identifies the six areas and entrances. The plant has
three to four haulers, one security android, and independent chances for cleaners (80%; 1–2),
grocery bots (75%; 1–3), additional commercial security (75%; 1–2), and a haywire industrial
reject (40%; 1). Workers and office staff yield roughly eight to fourteen industrial zombies.
The plant concentrates raw material, electronic modules (8–12), basic AI cores (1–3), and
mechanical assemblies (6–10). Advanced cores are uncommon, locked stock (at most one); finished
civilian robots are occasional (0–2). The freight depot remains a better general freight stop.

### Shared civilian loot

The [robotics groups](../../data/json/itemgroups/robotics.json) separate routine electronics
(`robotics_electronic_components`), mechanical assemblies (`robotics_mechanical_assemblies`),
repair stock (`robotics_service_parts`), and packaged robots (`robotics_finished_consumer`).
Use individual item rolls when availability must be independent, as in the showroom. These
locations do not stock military assemblies, gun modules, or Hub equipment.

Standard modules, basic AI cores, and android assemblies already feed robot construction recipes.
Their practical uses are narrow outside robotics: `omni_wheel` is mostly for wheeled bots,
`quad_rotors` for flying bots, and `spidery_legs_small` for small walking bots. Treat excess stock
as salvage or future crafting-review input rather than adding recipes just to consume it.
The inactive grocery bot and skitterbot retain their existing adjacent-square deployment and
electronics/computer reprogramming checks: an intact item does not guarantee a friendly unit.

## Control and salvage

The Hub robotics controller can temporarily interrupt all four new models. Haywire robots
cannot be recruited through IFF override, paid service, or ID cards. Future facility
authorization should apply to functional security robots, not haywire units. This does not
introduce facility authorization. All four leave disassemblable wrecks, not deployable robots.

Use the [robotics location scenario](../../build-scripts/README.md#direct-gameplay-setup) to
inspect natural spawns. Use the separate combat sandbox to compare individual models.
Check player escape opportunities, friendly NPC targeting, and zombie combat without changing
global faction or balance rules.
