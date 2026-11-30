# Hub 01 — Floor-by-floor placement guidance

Companion to [the population roster](hub_01_population.md). This records static placement for the
three populated floors and the security posts on each.

## Map reference and conventions

Primary source: [static Hub mapgen](../../../../../data/json/mapgen/robofachq_static.json).
The three main underground floor maps are each 96 × 48 tiles, assembled from four columns and two rows of 24 × 24 overmap tiles. Coordinates below are zero-based `(x, y)` in the full **unrotated floor**: x increases east, y increases south. For local coordinates, column = floor(x/24), row = floor(y/24), local x = x mod 24, local y = y mod 24. Row a is the north half and row b is the south half.

On the populated floors, `Q` marks Rourke and `G` marks a generic guard post.
On the surface, `G` is a card reader. Staff and the clinic couch are statically placed;
Light Retrieval controls visitor access, not placement.

## Surface

The intercom is at the entrance. The Free Merchant camp and Ancillia mercenary arrive through
the introductory missions. Keep the visitor approach usable before clearance.

## -2 — Executive and administration (`robofachq_exe_*`)

| Character         | Room                                | Full-floor coordinate              | Placement note                                                       |
| ----------------- | ----------------------------------- | ---------------------------------- | -------------------------------------------------------------------- |
| Director Cohen    | Eastern private office              | (81,20)                            | Behind the desk, a3 (9,20)                                           |
| Dr. Lena Voss     | Western office                      | (16,29)                            |                                                                      |
| Ulysses Rourke    | Security office                     | (54,11)                            | `Q` marker                                                           |
| Rachel Bennett    | Reception desk beside elevator      | (51,20)                            | Adjacent to the desk                                                 |
| Martin Hale       | Private administrative office       | (34,30)                            | Near office console, keep door clear                                 |
| Leila Haddad      | Shared administrative workspace     | (57,31)                            | Procurement; directs visitors to intercom trade                      |
| Daniel Cho        | Shared administrative workspace     | (67,33)                            | Near desks and records                                               |
| Erin Walsh        | Security work area                  | (42,11)                            |                                                                      |
| Curtis Bell       | Armory                              | (34,11)                            | Near racks; ensure interaction accessible without bypassing security |
| Generic guards ×4 | Security approaches and circulation | (24,12), (31,12), (49,16), (65,24) | `G` markers                                                          |

Reception is the first stop for cleared visitors. Rachel recognizes them from the intercom and
offers directions to Cohen's office and the other public floors.

## -3 — Habitation (`robofachq_hab_*`)

| Character                 | Room                    | Full-floor coordinate | Placement note                                       |
| ------------------------- | ----------------------- | --------------------- | ---------------------------------------------------- |
| Dr. Elias Mercer          | Dining hall             | (15,22)               |                                                      |
| Dr. Anton Weiss           | Library                 | (61,28)               |                                                      |
| Rosa Alvarez              | Kitchen                 | (17,5)                | Near food preparation                                |
| Jamie Foster              | Kitchen                 | (26,7)                | Separate from Rosa and passage                       |
| Eleanor Shaw              | Library                 | (67,29)               | Near bookcases and reading area                      |
| Miriam Patel              | Residential common area | (45,37)               | Central residential lounge; keep bedrooms accessible |
| Victor Lin                | Library                 | (60,30)               | Off duty; distinct from Weiss and Shaw               |
| Tomas Novak               | Dining hall             | (19,14)               | Off duty                                             |
| Samir Desai               | Dining/communal space   | (22,24)               | Off duty                                             |
| Natalie Brooks            | Gym                     | (69,13)               | Off duty; keep exercise equipment accessible         |
| Generic off-duty employee | Dining hall             | (14,27)               | Generated name and flavor                            |
| Generic guard             | Elevator reception      | (51,20)               | `G` marker                                           |

Keep bedrooms accessible without making the facility a player lodging service. Lower-level
staff posted here off duty are not duplicated at their workplaces.

## -4 — Research (`robofachq_res_*`)

The western clinic and southwestern rooms support medical work. The south-central workshop
supports energy research, the southeastern workshop supports robotics, and the northern rooms
house xenoscience and shared laboratory work.

| Character                     | Room                           | Full-floor coordinate     | Placement note                                        |
| ----------------------------- | ------------------------------ | ------------------------- | ----------------------------------------------------- |
| Dr. Helena Ward               | Western clinic                 | (16,29)                   | Beside the autodoc couch                              |
| Dr. Gabriel Okafor            | Southwestern office            | (25,34)                   |                                                       |
| Dr. Adrian Keller             | Southern laboratory            | (62,39)                   |                                                       |
| Dr. Priya Rao                 | Eastern workshop               | (82,37)                   |                                                       |
| Dr. Nadia Sokolov             | Robotics workshop              | (80,38)                   |                                                       |
| Dr. Isaac Bennett             | Robotics assembly              | (85,36)                   | Near southeastern machinery                           |
| Maya Chen                     | Robotics controls              | (88,39)                   | Near control workstations; do not block machinery     |
| Owen Fletcher                 | Robotics equipment issue       | (78,36)                   | Merchant near entrance to workshop; keep passage open |
| Dr. Sophie Laurent            | Energy research                | (59,39)                   | Near Keller; space around workbenches                 |
| Marcus Reed                   | Energy systems bench           | (64,38)                   | Near power equipment                                  |
| Isabel Torres                 | Energy equipment issue         | (68,39)                   | Merchant, reachable from common corridor              |
| Dr. Aisha Rahman              | Southwestern consultation room | (17,39)                   | General medical context                               |
| Claire Dawson                 | Clinic support                 | (24,38)                   | Near Rahman; keep access to doors                     |
| Dr. Julian Park               | Implant testing area           | (22,30)                   | Near Ward; not on autodoc couch                       |
| Rebecca Stein                 | Clinic supply area             | (26,43)                   | Merchant; accessible from clinic corridor             |
| Nina Kovacs                   | Western shared laboratory      | (14,11)                   | Near specimen workbench                               |
| Dr. Leah Morgan               | Northern analysis stations     | (57,13)                   | Near research workstations                            |
| Patrick Ellis                 | Northern containment area      | (54,8)                    | Outside test cells, not blocking doors                |
| Frank Ortega                  | Shared equipment room          | (53,38)                   | Near engineering benches                              |
| Generic researcher            | Northern analysis stations     | (58,12)                   | Generated name, on the visitor route                  |
| Generic laboratory technician | Northern laboratory            | (52,8)                    | Generated name                                        |
| Generic guards ×3             | Access and workshop security   | (54,16), (29,20), (73,39) | `G` markers                                           |

Ward's autodoc couch remains at (15,30). The three departmental merchants are near their
respective research leads.

## Restricted levels and subway

Do not add any population to the mainframe level, utilities level or subway access. Preserve the layout, doors, access and existing equipment. Imply additional staff through dialogue; Lin, Novak and Desai are physically present only on the habitation level. Do not invent a lower-level tour or an extra clearance tier.

## Service and navigation checks

The elevator lists Surface, Administration, Habitation, Research, Mainframe and Utilities
where those stops are connected. Fixed ceiling lights cover interior rooms, corridors and
closed elevator cabins without replacing doors, controls, or stairs.

After Light Retrieval, reception should be immediately recognizable, all research and trade staff reachable through normal public routes, and the clinic operable. Use dialogue to direct the player to the correct individual. Do not make the player search restricted offices for a merchant. Confirm NPCs, guards, doors and furniture do not block elevators, stairs or narrow passageways. The facility should be navigable with the existing hotkey-only dialogue and movement interface.

Manual verification still pending: walk a fresh Hub after completing the introduction, check
merchant checkout and normal restocking, and confirm paid installation and removal with Ward.
