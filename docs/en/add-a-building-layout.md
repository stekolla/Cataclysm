# Add a building layout

Follow the [map-design skill](../../.agents/skills/map-design/SKILL.md) when authoring or
reviewing a location. This guide applies to buildings and outdoor installations alike.
[Overmap placement](place-a-location-on-the-overmap.md) chooses where a site goes; local mapgen
draws what the player visits. Use the [game-data skill](../../.agents/skills/game-data/SKILL.md)
for JSON inspection and validation.

## Plan the footprint and routes

Start with the site's original purpose. Sketch how visitors, staff, supplies, and vehicles
entered and moved through it. Mark main and service entrances, loading access, work and
storage areas, staff amenities, stairs, and roof access. Then fit that plan to the overmap.
A 24×24 overmap tile is a spatial unit, not a room: one tile can hold several small rooms
and a corridor, while one loading hall can span multiple tiles.

Size rooms around their equipment and clear floor space rather than around a grid of equal
rectangles. A 4×4 footprint can serve a compact bedroom or office; an 8×8 footprint can
hold several work stations and their aisles. These are starting points, not room-size rules:
count the walls, door approaches, and occupied squares before deciding how much usable space
remains. Widen busy corridors at junctions or where a cart or vehicle would pass; don't
require travelers to cross every workroom to reach the next one. Preserve intentional open
space for things like loading, patient movement, or assembly rather than filling every square.

Use `rows` and compatible palettes for recurring terrain and furniture. Check the full
footprint and tile order against a comparable shipped layout and its overmap definition.
The [Evac Shelter layout](../../data/json/mapgen/shelter.json) and its
[overmap special](../../data/json/overmap/overmap_special/specials.json) illustrate separate
ground-floor and roof `om_terrain` entries. Align stairs, ladders, landings, and openings on
both levels, and verify after rotation that exterior doors and drives still meet their approaches.

## Furnish for use, then show what happened

- **Arrange furniture around an activity.** A desk needs a chair, approach, and nearby filing
  or supplies. A treatment bay needs bedside access and a place for supplies; a waiting area
  needs seats with a clear path to reception. Include ordinary details where they belong:
  toilets, sinks, lockers, break areas, utility closets, and waste storage. Avoid isolated
  furniture in empty rectangles and repeating the same arrangement regardless of room purpose.
- **Lay out production in working order.** Follow deliveries through receiving, raw stock,
  processing, assembly, inspection, and finished or rejected goods as appropriate. Give each
  station the fixtures it needs: feedstock beside machines, tools within reach of benches,
  aisles between racks, and clearance to service equipment. Plan electrical distribution,
  ventilation, drainage, and maintenance access where relevant. Use a few recognizable
  machines with a clear relationship to the work instead of filling halls with generic machinery.
- **Tell the story locally.** Keep enough of the original arrangement recognizable to read
  what went wrong. For example, leave parts on an inspection bench, stage a half-unloaded
  delivery by a loading door, or concentrate broken glass and overturned chairs along one
  failed evacuation route. Damage should reveal a scene or change a route, not apply the
  same clutter to every room.

## Place loot and encounters with intent

Put everyday finds where people used or stored them: tools on work benches, consumables
in supply cabinets, paperwork at desks, and stock on racks or in crates. A valuable find can
reward a side route into a locked stockroom or an inspection of a distinctive workstation.
Don't scatter rewards uniformly or require an encounter in every room. Place threats where
they make sense, such as a security robot in a controlled test bay, and let sightlines,
doors, and alternate approaches shape how the player meets them.

### Place items, monsters, and vehicles

Use an item or [loot group](make-a-loot-group.md) for furnishing and a
[monster group](control-monster-spawns.md) for reusable encounter mixes. For `vehicles`,
choose the [stock vehicle](define-a-stock-vehicle.md) or weighted vehicle group explicitly.
`loot` can draw a single item from a distribution group. A `monster` placement is not the
same as placing all monsters from a group. Match the placement operation to the result you
want, then check generated positions and chances separately. For mission encounters, see the
[quest placement constraints](implement-a-quest.md#mission-targets).

## Combine nested rooms with inline layouts

Use nested mapgen for repeating room types and fixtures that have a genuine fit. Keep
the building shell, circulation, unusual rooms, and signature scenes inline when they
need site-specific geometry or control. The [industrial center](../../data/json/mapgen/industrial_center.json)
uses 8×8 workroom nests within a custom site plan; the nests furnish the work areas without
defining how the site connects to its roads, warehouse, or other buildings.

Before placing a nest, check all of the following:

1. **Footprint and anchor.** Read `mapgensize` and `rows` rather than trusting the ID. Check
   space from the placement anchor through the full footprint, including walls, doors,
   furniture, and any coordinate-based placements. Check each variant sharing the ID.
2. **Orientation.** Locate actual entrances, open edges, and directional fixtures. Check
   the chosen variant and the parent layout's rotation together; matching dimensions do
   not guarantee that a doorway lands on a corridor.
3. **Overrides and dependencies.** Resolve palettes and follow nested placements to their
   children. Check which squares keep the host layout and which paint over it. Confirm that
   a nest does not replace floor finishes, walls, doors, or utilities the host needs.
4. **Population and hazards.** Read loot, monster, vehicle, trap, and field placements in
   both the nest and its dependencies. Check chances, repeats, and alternative chunks so
   a borrowed room doesn't introduce out-of-place rewards, threats, or blocked routes.
5. **Generated result.** Inspect the nest in its host, not just in isolation. Sample relevant
   variants and confirm walkable approaches, storage contents, and the intended encounter
   and hazard placements. For modular lab connections, see [lab layout rules](extend-a-lab-layout.md).

## Reusable template directory

Dimensions are width × height in map squares, including any walls and doors. Coordinates
are zero-based relative to the placement anchor, with x east and y south before rotation.
The parent supplies a clear footprint (no existing furniture), approaches, and usable terrain
where a nest does not paint it. In the new library, `.` does not paint terrain in furnishings
and equipment layouts; in complete rooms its meaning is the explicitly mapped floor.

Place with `place_nested` and select the orientation at the placement, not by duplicating the
nest. For example, this turns a 4×6 reception clockwise so its footprint is 6×4:

```json
"place_nested": [ { "chunks": [ "service_reception_4x6" ], "x": 6, "y": 12, "rotation": 1 } ]
```

Use fixed quarter-turns (`0`–`3`) wherever other map features must line up. A shared ID and
top-level `weight` let the engine choose an alternative without changing the host footprint
or its designated approaches. The new templates do not place monsters, vehicles, traps,
fields, or mission rewards. Loot chances are per marked fixture or coordinate and are not a
substitute for site-specific rewards.

### Common building services

New IDs below use the `service_` prefix and are defined in
[`building_services.json`](../../data/json/mapgen/nested/building_services.json). A dash in
the loot column means no extra placements beyond the fixtures.

| ID after `service_`                                                        | Kind                       | Access and terrain                                                                                                                                              | Loot and effects                                                               |
| -------------------------------------------------------------------------- | -------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ |
| `bathroom_3x3`, `bathroom_3x4`                                             | Furnishings                | Provide privacy walls and a south approach. 3×3 varies the sink and storage layout (weights 3:2).                                                               | Standard toilet water.                                                         |
| `communal_bathroom_4x6`, `communal_bathroom_6x8`                           | Stall bank; complete room  | 4×6 builds stalls along the west with a clear aisle at x=3; parent supplies floor and outer privacy. 6×8 paints tile and walls, with a south door at (4,7).     | Standard toilet water.                                                         |
| `locker_room_4x4`, `locker_room_4x8`, `locker_room_8x8`                    | Furnishings                | Approach from the south, using the central changing aisle. Provide the surrounding room.                                                                        | —                                                                              |
| `shower_room_4x4`, `shower_room_6x8`                                       | Stall bank; complete room  | 4×4 adds dividers and drains; provide the shell and enter on the south at x=1–2. 6×8 has private and shared showers, changing space, and a south door at (2,7). | Standard shower fixtures; grates are not a connected plumbing system.          |
| `storage_closet_2x3`, `storage_closet_3x3`, `storage_closet_4x4`           | Furnishings; complete room | Compact layouts enter from the south on parent flooring. 4×4 paints walls and floor, with a south door at (2,3).                                                | —                                                                              |
| `janitorial_closet_2x3`, `janitorial_closet_3x4`                           | Furnishings                | South approach; 3×4 adds a grate. Provide the shell.                                                                                                            | Cleaning supplies on utility shelves.                                          |
| `general_storage_4x6`, `general_storage_6x6`, `general_storage_8x8`        | Furnishings; complete room | Smaller layouts use host floor and a south approach. 8×8 paints walls and floor; double doors at x=3–4 on both north and south.                                 | —                                                                              |
| `staff_break_room_4x6`                                                     | Furnishings                | Kitchenette and table; enter from the south at x=2. For larger footprints use the office break room or lab café below.                                          | Snacks in the refrigerator and cupboard.                                       |
| `reception_4x6`, `reception_6x8`                                           | Furnishings                | Main approach from the south at x=2–3 (4×6) or x=2–4 (6×8). 6×8 alternates straight and wraparound desks with the same public route (weights 3:2).              | Office supplies; waiting-room reading at 6×8.                                  |
| `stairwell_up_3x4`, `stairwell_down_3x4`, `stairwell_4x6`, `stairwell_6x6` | Architecture               | Walls, doors, floor, and fixed stairs; see alignment below.                                                                                                     | Vertical terrain; parent supplies matching destinations.                       |
| `elevator_lobby_4x6`, `elevator_lobby_6x8`                                 | Architecture               | Enclosed car and lobby, with a south approach; see alignment below.                                                                                             | Controls are off. No connection is made to a working elevator or power source. |
| `corridor_2x4`, `corridor_3x6`, `corridor_4x8`                             | Architecture details       | Furnish only the west edge; maintain a one-, two-, or three-square through lane, respectively.                                                                  | 4×8 uses an empty, open vending machine.                                       |

**Vertical connections:** use the same world anchor on every corresponding floor; account
for whole-map rotation as well as the nest's rotation. For a stairwell ending at a roof,
basement, or top floor, do not leave an unmatched up or down tile.

| Footprint    | Source-orientation doors                   | Source-orientation vertical tiles and placement                                                                      |
| ------------ | ------------------------------------------ | -------------------------------------------------------------------------------------------------------------------- |
| Stair 3×4    | South (1,3)                                | Both IDs put their stair at (1,1). Use `up` on the lower floor and `down` on the upper floor with the same rotation. |
| Stair 4×6    | North (1,0), south (2,5)                   | Up (2,1); down (1,4). Alternate fixed placements 180° apart on successive floors to align opposite stairs.           |
| Stair 6×6    | North x=2–3 at y=0, south x=2–3 at y=5     | Up (3,1) and (4,1); down (1,4) and (2,4). Alternate fixed placements 180° apart.                                     |
| Elevator 4×6 | Lobby (2,5); car doors x=1–2 at y=2        | Car x=1–2 at y=1; control (1,3). Match car footprint and rotation on all floors.                                     |
| Elevator 6×8 | Lobby x=2–3 at y=7; car doors x=2–3 at y=3 | Car x=1–4 at y=1–2; control (1,4). Match car footprint and rotation on all floors.                                   |

### Industrial workspaces

All IDs use the `workspace_` prefix and are in
[`industrial_workspaces.json`](../../data/json/mapgen/nested/industrial_workspaces.json).
These are open equipment compositions, not rooms. Provide a level indoor floor and a clear
approach at the center of the south edge, then rotate the footprint to suit the host.
Nothing supplies power, programmed controls, a moving line, or a vehicle.

| ID after `workspace_`                                        | Layout and terrain                                                                                                                                                                                                                                                                                                  | Loot and effects                                                   |
| ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| `machine_shop_6x6`, `machine_shop_8x8`, `machine_shop_10x10` | Lathe, press, and drill stations with stock and finishing benches, adapted from the [garage](../../data/json/mapgen/garage.json) and [light industry](../../data/json/mapgen/s_lightindustry.json). Terrain is preserved.                                                                                           | Modest metal stock and, in larger shops, a bench loot roll.        |
| `welding_5x5`, `welding_8x8`                                 | Cutter, welder, and fabrication benches on host floor. The 5×5 layouts alternate a portable rig and a grid welder (weights 3:2); 8×8 has both work cells.                                                                                                                                                           | Metal stock on a rack or in crates.                                |
| `mechanical_assembly_6x6`, `mechanical_assembly_8x10`        | Staged components, tool benches and partially assembled machinery terrain.                                                                                                                                                                                                                                          | Modest assembly tools or stock in staging crates.                  |
| `automated_production_8x10`, `automated_production_12x12`    | Conveyor-mounted machines, arms, and an operator approach. 12×12 varies between a folded line with a grated service gap and two straight lines (weights 3:2), based on [Central Lab](../../data/json/mapgen/lab/lab_central/nested_lab_central_core.json) and the [steel mill](../../data/json/mapgen/steel_mill/). | Conveyors slow foot travel; salvageable equipment, no placed loot. |
| `electronics_repair_4x4`, `electronics_repair_5x6`           | Incoming crates, soldering station and shelves; 5×6 adds a diagnostic console and machinery terrain.                                                                                                                                                                                                                | Electronics tools at a bench.                                      |
| `precision_fabrication_6x6`, `precision_fabrication_8x8`     | Ordinary 3D printer, inspection and soldering stations, and staged feedstock, adapted from the [industrial nest](../../data/json/mapgen/nested/industrial_nested.json) and [microlab](../../data/json/mapgen/microlab/microlab_special_tiles.json). 8×8 adds an electronics terrain tile.                           | Limited printing supplies, no advanced printer.                    |
| `equipment_testing_6x6`, `equipment_testing_8x10`            | Preparation bench, monitoring equipment, and test pads marked by grates and machinery terrain.                                                                                                                                                                                                                      | Salvageable fixtures, no placed loot.                              |
| `vehicle_servicing_8x10`, `vehicle_servicing_10x12`          | Grated service strip or twin gratings and perimeter service tools. Keep a four-square vehicle approach at x=2–5 (8×10) or x=3–6 (10×12) on the south edge.                                                                                                                                                          | Mechanic tools in one crate; no vehicle.                           |

### Industrial infrastructure

All IDs use the `infrastructure_` prefix and are in
[`industrial_infrastructure.json`](../../data/json/mapgen/nested/industrial_infrastructure.json).
They are open equipment assemblies. Supply a level utility floor and a south approach through
the center (or rotated equivalent). The pipes and electrical gear depict connections, but
do not place live grid wiring, active process fluids, or operational automation. The host
must supply any site-specific power, ventilation paths, or connections elsewhere.

| ID after `infrastructure_`                                                                    | Layout, terrain, and source                                                                                                                                                                                                                                                                                     | Loot and effects                                                        |
| --------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| `generator_6x6`, `generator_10x10`, `generator_12x12`                                         | Broken generator banks, conduit, switchgear and grates. 12×12 separates two turbine lines with service aisles, adapted from the [power plant](../../data/json/mapgen/power_plant.json).                                                                                                                         | Turbines and generators are salvageable; no placed fuel.                |
| `pump_assembly_4x6`, `pump_assembly_8x8`, `pump_assembly_10x12`                               | Common header, paired pumps and servicing grates, adapted from the [pump station](../../data/json/mapgen/pump_station.json). 8×8 varies between back and side headers (weights 3:2); don't use the header as a fixed seam connection.                                                                           | No placed liquids; destroying pump or pipe terrain can expose sewage.   |
| `electrical_distribution_4x4`, `electrical_distribution_6x8`, `electrical_distribution_10x10` | Terrain banks for arresters, disconnects, breakers, transformers and switchgear, from the [small](../../data/json/mapgen/power_station_small.json) and [large substations](../../data/json/mapgen/power_station_large.json). Provide a substation yard or service area; do not put the gear on a through route. | Salvageable equipment, no placed loot or live circuit.                  |
| `battery_bank_4x4`, `battery_bank_6x8`                                                        | Battery, capacitor, conduit and charger groups; 6×8 paints small switchgear terrain and includes one huge battery.                                                                                                                                                                                              | Salvageable batteries; reserve larger banks for substantial facilities. |
| `cooling_6x6`, `cooling_8x10`                                                                 | Pump, tank and pipe circuits with grates and conditioning equipment, adapted from [nuclear plant utilities](../../data/json/mapgen/nuclear_plant/) and rooftop utilities.                                                                                                                                       | No placed coolant; pump and pipe destruction can expose sewage.         |
| `ventilation_4x6`, `ventilation_6x8`                                                          | Banked filter and conditioning units with vent fixtures and service grates, based on [rooftop utilities](../../data/json/mapgen/nested/roof_nested.json) and [sewage treatment](../../data/json/mapgen/sewage_treatment.json). Suitable for a solid roof deck, not open air.                                    | No active air effects are placed.                                       |
| `fluid_processing_6x8`, `fluid_processing_10x10`                                              | Tank-to-pump-to-mixer layouts with maintenance aisles, adapted from [sewage treatment](../../data/json/mapgen/sewage_treatment.json).                                                                                                                                                                           | No placed chemicals; pump and pipe destruction can expose sewage.       |
| `material_transfer_6x8`, `material_transfer_8x12`                                             | Conveyors connect staging to recycler and shredder stations, based on [mine loading](../../data/json/mapgen/mine/mine_entrance.json), the [lumbermill](../../data/json/mapgen/lumbermill.json), and the [recycling center](../../data/json/mapgen/recycle_center.json).                                         | Slow belts and interactive recycling fixtures; no placed feedstock.     |
| `industrial_storage_6x8`, `industrial_storage_10x12`                                          | Warehouse shelves and staged crate loads from the [industrial center](../../data/json/mapgen/industrial_center.json); larger layout paints yellow concrete staging lines around a freight approach.                                                                                                             | Empty storage; no forklift or freight loot.                             |
| `control_station_3x4`, `control_station_5x6`                                                  | Operator positions, conduit and desks; 5×6 adds machinery terrain and a preparation bench.                                                                                                                                                                                                                      | Occasional paperwork at 5×6; no programmed terminal.                    |

### Existing nests to reuse

These templates keep their original geometry, palettes, and placements. Check the exact variant
before borrowing them; the new library's host and approach conventions don't apply to these.

| Source                                                                                      | Useful IDs and footprint                                                                                                                                                                                | Composition and side effects                                                                                                                                                                                |
| ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [`office_nested.json`](../../data/json/mapgen/nested/office_nested.json)                    | `5x5_cabinet_toilet_l`, `5x5_cabinet_storage0_l`, `5x5_cabinet_cleaning0_l` (5×5, with separate `_r` counterparts); `6x6_room_breakroom_l` and `6x6_room_breakroom_r` (6×6); `8x8_eating_al` (8×8).     | Partial bath, storage, utility, and food-service rooms; close the open shell edges to suit the source layout. Office-palette loot includes cleaning supplies and kitchen goods.                             |
| [`office_nested.json`](../../data/json/mapgen/nested/office_nested.json)                    | `5x5_corridor_benches_ne`, `5x5_corridor_register_ne` (5×5); `6x6_room_meeting_l` (6×6); `14x14_office_cubicle_sw` (14×14).                                                                             | Furnished lobby corners, a partially enclosed meeting room, and cubicles. Reserve the open circulation edges; check coordinated child nests and palette loot.                                               |
| [`house_nested.json`](../../data/json/mapgen/nested/house_nested.json)                      | `bedroom_4x4_adult_1_N` (4×4, with `_E`, `_S`, `_W` counterparts); `kitchen_5x5_N_1` (5×5, weighted variants).                                                                                          | Furnishings for the host shell. Match the side-specific approach; domestic palette supplies bedroom and kitchen loot.                                                                                       |
| [`basement_nested.json`](../../data/json/mapgen/nested/basement_nested.json)                | `utility_3x3_N` (3×3), `room_6x6_woodworker` (6×6), `recroom_12x12` (12×12).                                                                                                                            | Appliances with an open approach, a south-door enclosed woodshop, and a furnished recreation room. Check workshop and recreation loot before reuse.                                                         |
| [`lab_surface_nested.json`](../../data/json/mapgen/lab/lab_surface/lab_surface_nested.json) | `lab_surface_cafe_8x8` (8×8), `lab_surface_meeting_5x5` (5×5), `lab_surface_workspace_Wdoor_11x11` (11×11); all have weighted variants.                                                                 | Café furnishings, meeting layouts, and partitioned research workrooms. Check the palette and entrance of the chosen recipe. Café food and lab tools, reagents, or samples can be abundant.                  |
| [Modular lab nests](../../data/json/mapgen/lab/lab_modular/lab_nests_modular/)              | `lab_maintenance_3x3_NS_open` (3×3), `lab_cargo_5x5` (5×5), `lab_medical_6x6_open` (6×6) have alternatives; `lab_medical_9x9_S_autodoc` (9×9), `lab_mutagen_8x8_vault_east` (8×8) are specialist rooms. | Match lab openings and floor using the [lab layout rules](extend-a-lab-layout.md). Watch for tools, medical supplies, locked access and encounters; the south-entry autodoc room spawns a nursebot variant. |
| [`retail_nested.json`](../../data/json/mapgen/nested/retail_nested.json)                    | `city_block_9x9_electronics_shop_front` (9×9), `city_block_3x3_backroom_crates_electronics` (3×3).                                                                                                      | Retail frontage and back stock. Match the available frontage and use retail electronics loot only where appropriate.                                                                                        |
| [`industrial_nested.json`](../../data/json/mapgen/nested/industrial_nested.json)            | `industrial_center_workroom_1`, `industrial_center_workroom_2` (8×8 each).                                                                                                                              | Open south approach on host floor. The first has furnace, tools and metal; the second has a broken console, printing supplies, and a chance of an advanced printer.                                         |
| [Central Lab nests](../../data/json/mapgen/lab/lab_central/nested_lab_central_core.json)    | `central_lab_melchior_mini_room_20x7` (20×7, weighted variants).                                                                                                                                        | Wide open equipment bank. Not a guaranteed fabrication line: variants include conveyors with random machines, electronics, and consoles. Check special equipment and loot.                                  |
| [`roof_nested.json`](../../data/json/mapgen/nested/roof_nested.json)                        | `roof_2x2_infrastructure`, `roof_2x2_infrastructure_2` (2×2 each), `roof_6x6_utility` (6×6).                                                                                                            | Small vent furniture or switchgear, and a larger pipe-and-tank bank; provide a solid host roof and don't put the pipe bank across the maintenance route.                                                    |

### Shipped arrangements worth adapting

- The [hospital](../../data/json/mapgen/hospital.json) pairs ward and lab areas with distinct
  supplies and a separate roof. Read its [palette](../../data/json/mapgen_palettes/hospital.json)
  alongside the rows to see how furnishings distinguish clinical functions.
- The [augmentation clinic](../../data/json/mapgen/aftershock/augmentation_clinic.json)
  contrasts seating and filing furniture with beds, lockers, and autodoc equipment. Borrow
  the distinction between waiting, staff support, and procedure areas, not the clinic's
  specialized equipment for an ordinary exam room.
- The [garage](../../data/json/mapgen/garage.json) shows how a press or lathe can anchor a
  service bay with benches, shelves, and supplies instead of acting as filler.
- The [industrial center](../../data/json/mapgen/industrial_center.json) separates warehouse,
  loading, light industry, pumping, and substation functions. Its furnace workroom places
  power-tool loot at benches and metal supplies on counters; its printer room stages
  feedstock in crates.
- The [small](../../data/json/mapgen/power_station_small.json) and
  [large power stations](../../data/json/mapgen/power_station_large.json) show how to use
  fenced equipment areas, gated approaches, and furnished staff space at different scales.
- The [robotics manufacturing plant](robotics-manufacturing-plant.md) routes freight from the
  driveway to receiving and connects fabrication, assembly, and quality control. Study its
  forklift apron, racks, diagnostic benches, reject storage, and glassed-in test bay as
  equipment placed for a purpose. Staff and service doors give different approaches to the site.

## Verify the result

1. Check registration and references with `python3 scripts/data_query.py location validate ID`
   and run the applicable
   [data-load check](../../tests/README.md#choose-validation-by-change).
2. Use the [visual map editor](../../utilities/map-editor/README.md) to render every occupied
   floor, including used roofs and basements. At game-tile scale, check that each room's use
   is legible, that clearances work, and that open space, repeated features, and focal points
   feel intentional.
3. [Export fresh generated maps](game-inspect.md#generate-inspect-and-export) and review every
   occupied floor in the [generated map viewer](../../utilities/map-editor/README.md#inspect-a-generated-map).
   Check representative seeds and rotations when the layout varies. Follow exterior routes,
   seams, and vertical connections; use overlays and inspection records to check loot,
   hazards, and encounters. Structural checks can identify disconnected regions but can't
   tell whether the site looks convincing or plays well.
4. Fix weak composition and rerender before declaring completion. Use
   [browser playtesting](../../.agents/skills/browser-testing/SKILL.md) to verify behavior
   the preview and inspector cannot simulate, such as locked access or active encounters.
