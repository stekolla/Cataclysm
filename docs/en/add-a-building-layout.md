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

### Find and place reusable templates

Start with the source definitions for [building services](../../data/json/mapgen/nested/building_services.json),
[industrial workspaces](../../data/json/mapgen/nested/industrial_workspaces.json), and
[industrial infrastructure](../../data/json/mapgen/nested/industrial_infrastructure.json).
Use [the data query tool](data-query.md#search-and-validate-reusable-nests) to discover
annotated nests by activity or inspect a particular ID and its selectable variants:

```sh
python3 scripts/data_query.py nested --kind room --activity break_room
python3 scripts/data_query.py nested --id service_reception_4x6 --format json
```

Use `place_nested` to choose the orientation at placement. Coordinates are zero-based
from the nest's anchor, with x east and y south before rotation. This rotates a 4×6
reception clockwise to fit a 6×4 footprint:

```json
"place_nested": [ { "chunks": [ "service_reception_4x6" ], "x": 6, "y": 12, "rotation": 1 } ]
```

Use fixed quarter-turns (`0`–`3`) where other features must line up. For vertical
connections, align the actual up and down tiles in world coordinates, accounting for
the nest and parent rotations, and verify both floors. Equipment resembling pipes,
controls, or wiring does not imply a working connection.

### Catalog a layout

Add `reuse` next to `nested_mapgen_id`, not inside `object`. Declare it once per family,
even when multiple weighted entries share that ID. The game still chooses and runs
variants exactly as before.

```json
"reuse": { "kind": "room", "activities": [ "break_room" ] }
```

Use `room` for the layout of a whole functional space, `furnishings` for an arrangement
within a space, `equipment` for equipment assemblies, and `connector` for a connection.
Use activity IDs that describe what every selectable variant supports. Incidental loot or
encounters do not change a room's purpose, but do matter when borrowing it. Review the
parent call sites, palettes, and variants before adding a layout; a footprint or a name
alone is not enough. Leave spawn pools, private helpers, and ambiguous families out of the
catalog.

### Declare a reuse contract

With only `kind` and `activities`, a catalog entry is a reference, not an automatic placement
candidate. To opt in to automatic placement, add all of `host`, `ports`, and `access` to that
same `reuse` block. A furnishings placement contract must preserve terrain; a room placement
can depend on the host providing walls or floors.

- `host` lists hard requirements.
  `clear`, `walkable_floor`, and `solid_floor` refer to the footprint. Automatic
  placement checks `interior` conservatively using covered source geometry;
  it does not assume an uncovered or unresolved floor is inside. Requirements it
  cannot establish (`roof_deck`, `power`, `water`, and `drainage`) block automatic fit.
  Optional `preferred_host` conditions rank otherwise usable placements; they never
  substitute for a requirement.
- `ports`: each specifies a unique `id`, a `direction`, and local `cells`. Horizontal
  ports span contiguous cells on the named edge. `clearance` reserves that entire width
  outward for the specified number of squares (default two). Use `mode: "vehicle"` for
  vehicle approaches; the default is `walk`. A vertical `up` or `down` port instead names
  `stairs` or `ladder` as its `mode` and requires a matching endpoint one floor away.
  Only connectors may declare vertical ports.
  A horizontal port can require `role: "public_access"` or `role: "staff_access"`. Its outside
  approach must reach a matching [site anchor](place-a-location-on-the-overmap.md#name-important-places-inside-a-site)
  without cutting through the nest. Roles declare the intended endpoints, not
  access control or guaranteed separation of the external routes.
- `access`: alternative sets of ports. Every port in a set must connect; only one set
  needs to fit the host. Use `[["public"], ["service"]]` for either entrance and
  `[["north", "south"]]` for a through-route. Include every vertical endpoint in every
  set.
- `capacity` (optional): usable counts by unit, such as `{ "desks": 2 }`. Declare only
  what every variant provides; these author-supplied counts are not derived from tiles.
  `rotations` (optional) restricts local quarter-turns; the default allows all four.

Run `python3 scripts/data_query.py nested --check`. It validates catalog declarations and verifies authored openings and
routes across selectable variants and allowed rotations, deriving dimensions and effects
from the recipes. Unresolved operations and weighted placeholder writes are reported as
unverified, not assumed safe.
Use [generated-map inspection](game-inspect.md#inspect-a-reuse-contract-in-a-captured-map)
to check the result in a particular host. Keep whole-building layout and circulation
in the parent mapgen.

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

When multiple recipes use one overmap terrain ID, compare their intended external approaches in
every supported rotation. Check nests that can move or change an opening. Use the
[terrain access contract](place-a-location-on-the-overmap.md#declare-designed-access-openings)
to record the reviewed boundary openings; do not combine incompatible entrances into one list.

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
