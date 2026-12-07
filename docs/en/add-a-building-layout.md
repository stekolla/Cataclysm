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

## Reusable asset reference

Paths are relative to [`data/json/mapgen/`](../../data/json/mapgen/). Dimensions are the declared
nested footprints in map squares, not guaranteed clear interior space.

| Category                           | Existing source                                                                                             | Representative IDs and uses                                                                                                                         |
| ---------------------------------- | ----------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| Offices and staff facilities       | [`nested/office_nested.json`](../../data/json/mapgen/nested/office_nested.json)                             | `14x14_office_cubicle_sw` (14×14) for a cubicle area; `6x6_room_breakroom_l` (6×6) for staff amenities.                                             |
| Residential interiors              | [`nested/house_nested.json`](../../data/json/mapgen/nested/house_nested.json)                               | `bedroom_4x4_adult_1_N` (4×4) for a compact bedroom; select the variant to suit the door approach.                                                  |
| Workshops and recreation           | [`nested/basement_nested.json`](../../data/json/mapgen/nested/basement_nested.json)                         | `room_6x6_woodworker` (6×6) for a small woodworking area; `recroom_12x12` (12×12) for a larger recreation room.                                     |
| Industrial workrooms               | [`nested/industrial_nested.json`](../../data/json/mapgen/nested/industrial_nested.json)                     | `industrial_center_workroom_1` (8×8) for furnace and bench work; `industrial_center_workroom_2` (8×8) for 3D printing with materials staged nearby. |
| Commercial interiors               | [`nested/retail_nested.json`](../../data/json/mapgen/nested/retail_nested.json)                             | `city_block_9x9_electronics_shop_front` (9×9) for retail display and sales; `city_block_3x3_backroom_crates_electronics` (3×3) for back stock.      |
| Rooftop infrastructure             | [`nested/roof_nested.json`](../../data/json/mapgen/nested/roof_nested.json)                                 | `roof_2x2_infrastructure` (2×2) for a compact rooftop installation; `roof_6x6_utility` (6×6) for a larger utility area.                             |
| Research and administrative spaces | [`lab/lab_surface/lab_surface_nested.json`](../../data/json/mapgen/lab/lab_surface/lab_surface_nested.json) | `lab_surface_meeting_5x5` (5×5) for meetings; `lab_surface_workspace_Wdoor_11x11` (11×11) for a research workroom with west access.                 |
| Specialized laboratory rooms       | [`lab/lab_modular/lab_nests_modular/`](../../data/json/mapgen/lab/lab_modular/lab_nests_modular/)           | `lab_medical_9x9_S_autodoc` (9×9) for specialized treatment; `lab_mutagen_8x8_vault_east` (8×8) for secured lab storage.                            |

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

### Template gaps

The catalog has useful pieces but limited general-purpose coverage for industrial workshops
(repair, welding, machining), material handling (receiving, staging, parts storage),
electrical and mechanical infrastructure (switchgear, pump and ventilation rooms), ordinary
clinical medicine (exam and treatment rooms, clean and soiled utility), and specialized
manufacturing (assembly, calibration, testing). Shipped inline layouts are useful starting
points even when no suitable nest exists. Extract a reusable template incrementally during
real location work when the arrangement has an evident reuse case. Keep bespoke inline
layouts when the site footprint, workflow, or scene is what makes the space work.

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
