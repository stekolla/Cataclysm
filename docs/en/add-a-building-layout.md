# Add a building layout

Follow the [map-design skill](../../.agents/skills/map-design/SKILL.md) when authoring or
reviewing a location. This guide applies to buildings and outdoor installations alike.
Start new locations and substantial architectural redesigns with
[explicit construction](../../utilities/map-editor/README.md#explicit-construction).
This guide explains how to design the site; the editor reference owns the plan syntax and
examples. [Overmap placement](place-a-location-on-the-overmap.md) determines where the native
layout goes. Use the [game-data skill](../../.agents/skills/game-data/SKILL.md) for JSON
inspection and validation.

## Choose an editing workflow

| Change                                         | Approach                                                                                                                                                                                                                                                                                                           |
| ---------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Local terrain or furniture edit                | [Edit the existing source map](../../utilities/map-editor/README.md#edit-and-review). Validate and review the source diff.                                                                                                                                                                                         |
| Refurnish without changing architecture        | Keep the existing shell, entrances, and circulation. Edit furniture in place or use the optional [AI shell-preserving workflow](../../utilities/map-editor/README.md#generate-or-redevelop-a-location).                                                                                                            |
| New location                                   | Develop it with the [independent location designer](../../utilities/map-editor/README.md#develop-a-new-location). Select its function and difficulty, inspect the result, request revisions, and export for [production integration](place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft). |
| Manual authoring or substantial reconstruction | Author an [explicit construction plan](../../utilities/map-editor/README.md#construct-and-revise-an-architectural-draft) and review the native export before integration.                                                                                                                                          |

There is no direct import from native mapgen or a generated map into a construction plan.
For reconstruction, inspect the original recipes and fresh generated maps, then explicitly
describe the geometry you want to keep or replace. Use a fresh draft ID even when the
finished layout will keep the original production IDs.

## Investigate the location

Before writing the brief, establish why this location belongs in the existing game world.
Read relevant lore and use the [data query tool](data-query.md) to check what the available
equipment, furniture, items, and encounters actually do, including inherited definitions
and the mechanics that govern interaction, salvage, and access. A promising asset name
or sprite does not establish what a survivor can do with it.

Compare related locations for the same survivor: what they offer, what it costs to reach
the reward, and what this visit would add. Use those locations as gameplay comparisons,
not layout templates. Carry the findings into the brief: the site's world role, defining
activities and distinctive features, main reason to visit, intended difficulty, and
which rewards are accessible immediately or require more effort.

For a [major expedition destination](late-game-progression-and-expeditions.md#make-the-destination-worth-knowing),
include who knows about the site, what happened to earlier visitors and what a survivor
could learn without a briefing. Trace the way out carrying the intended load or helping
a passenger. A ladder might serve a scout perfectly while a recovery crew needs access
to the loading yard. If a later visit depends on that yard, consider what the first
visitor could already have opened, taken or destroyed.

## Set a gameplay target

Describe the primary reason to visit and a relevant survivor baseline, including equipment
or capabilities the design may assume. Record the primary reward, anticipated obstacles,
and significant exceptions such as an optional locked cache or an unusually dangerous roll.
Choose a [shared difficulty preset](data-query.md#discover-location-design-content) for
that primary visit. `design difficulties` returns the authoritative encounter allowances
and expected primary reward tiers.

Judge the actual route to the reward: exposure and ways to avoid it, tools and time needed,
whether the player can get out, and what the reward enables. Realistic occupancy helps make
a location recognizable; it does not set gameplay difficulty. Assess location availability
separately from difficulty once found. The preset checks the authored plan, but does not
predict the difficulty of every generated visit.

## Plan the footprint and routes

Write a brief before drawing rooms. Record the site's original purpose, expected occupancy
or capacity, the activities it must support, and a provisional footprint on each elevation. Decide
whether it belongs on a dense street, a lot with vehicle frontage, or an isolated site.
Check how it should meet sidewalks, adjacent properties, and roads, including setbacks,
loading space, and main and service entrances. Use the
[settlement forms and preferences](place-a-location-on-the-overmap.md#add-a-building-to-the-settlement-catalog)
to understand the intended neighborhood, not as a room plan. Requirements tell you what
the site must support, not which existing building to copy.

### Account for supporting uses

Think through a shift, an overnight stay or a season of use. Where do belongings go?
Who receives deliveries, cleans up, maintains equipment and removes waste? Consider
the building itself, including utilities, roof access and weather protection.
Use comparable authored locations to find overlooked details. Look at what the
fixtures contain and which ones work together. A bench beside lockers can stand
for a changing area. A shop may need a staffed receiving bay, while a small store
might receive everything through its front door.

Record the chosen representations in the [functional program](../../utilities/map-editor/README.md#develop-a-new-location).
Reserve space for built-ins and shared services before fixing walls. Choose optional
activities according to the work the location supports. A decorative object alone
does not require a new activity or room.

### Fit defining activities before fixing the shell

Find the activities that change how much room the site needs or how people and goods
move through it. For a warehouse, sketch the required rack capacity, handling positions,
and freight path from the loading opening before deciding where to put the walls.
Trial-fit these with [arrangements, working approaches, and reserves](../../utilities/map-editor/README.md#furnish-an-approved-architectural-draft).
Count usable positions and check uninterrupted approaches, including at turns and
thresholds. Change the shell or the furnishings when either makes the activity awkward.
An ordinary office or toilet can usually be detailed later, and two sites supporting
the same work do not need the same layout.

### Draw and check the routes

Draw surfaces, boundaries, openings, and named spaces. Trace paths for visitors, staff,
supplies, and vehicles between entrances, work areas, amenities, storage, stairs, and any
usable roof. Declare each intended frontage and the routes that must survive later passes.
A 24×24 overmap tile is a spatial unit, not a room: a corridor or loading hall can span
tiles. For detached buildings, [stage construction in one draft](../../utilities/map-editor/README.md#stage-a-multi-building-draft)
and agree on shared approaches before partitioning each interior. Use a
[scoped revision](../../utilities/map-editor/README.md#guard-a-scoped-revision) for a building pass
and an unrestricted revision when intentionally changing the footprint or shared approaches.

Size rooms around their equipment and clear floor space rather than around a grid of equal
rectangles. A 4×4 footprint can serve a compact bedroom or office; an 8×8 footprint can
hold several work stations and their aisles. These are starting points, not room-size rules:
count the walls, door approaches, and occupied squares before deciding how much usable space
remains. Widen busy corridors at junctions or where a cart or vehicle would pass; don't
require travelers to cross every workroom to reach the next one. Preserve intentional open
space for things like loading, patient movement, or assembly rather than filling every square.

Use the [multi-tile and multi-story reference](../../utilities/map-editor/README.md#plan-a-multi-tile-or-multi-story-location)
to declare the occupied tiles and align stairs and landings. Check that each rotated
footprint fits its intended property and that exterior doors and drives still meet
their approaches. Vehicle frontage checks establish geometric clearance, not maneuverability.

Check how each opening actually works. For a shutter or yard gate, inspect the
[gate definitions](../../data/json/gates.json) for the control, compatible posts
and open and closed terrain. Place the control beside a compatible post. Try both
directions of operation and inspect neighboring floors and doors after each one.
Keep independent hinged leaves for entrances that open individually. A bare floor
is permanent unless a mechanism changes it. Check whether nearby card readers can
also change the gate or an adjoining secure room. Inspect exposed roof edges,
landings, railings, drainage and service fixtures together with the floor below.

## Furnish for use, then show what happened

Use [arrangements and working approaches](../../utilities/map-editor/README.md#furnish-an-approved-architectural-draft)
to detail the rest of the site and recheck the arrangements that informed the shell.
Borrow terrain, furniture, and arrangements that fit, not a whole shell by default.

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

Let the fixtures and work surfaces show what each room is for. Reserve signs for a
decision at a junction, a specific hazard or a procedure someone needs on the spot.
Check the whole site for repeated warnings. Supply the actual message on a native `sign`
furnishing so the editor exports `place_signs`. An ordinary sign fixture alone has no text.

### Place items, monsters, and vehicles

Use [draft population](../../utilities/map-editor/README.md#populate-a-furnished-draft)
for furnishing stock, exact items, and localized encounters. Use an item or
[loot group](make-a-loot-group.md) for furnishing and a
[monster group](control-monster-spawns.md) for reusable encounter mixes. For `vehicles`,
choose the [stock vehicle](define-a-stock-vehicle.md) or weighted vehicle group explicitly.
The game provides ordinary background populations automatically. Author only
location-specific additions, not a second set of generic background creatures.
For marked parking, use the [construction plan](../../utilities/map-editor/README.md#explicit-construction)
to lay out stalls, their aisle and optional parked prototypes. Leave at least four clear
asphalt tiles between stripes. Adjacent stalls share one stripe. Use one continuous metal
roller door with a mechanical winch for a closed garage bay. Check each control from
its intended side and provide a way in on foot while the shutter is down.
The editor exports parked vehicles as native mapgen placements. Add weighted groups
and other vehicle placements during native integration.
Use `item` (palette) or `place_item` (coordinates) for exact items. The game scales
ordinary loot even at 100% chance. A placement draws its `repeat` once, including zero.
Each attempt selects a target within the authored bounds. Extra loot uses those same
targets. Group placements and `place_loot` follow the same
[loot availability rules](make-a-loot-group.md#account-for-world-loot-availability).

Set `"guaranteed": true` on an exact item only when progression depends on it. Use
100% chance, one repetition and a fixed positive `amount`. For example,
`{ "x": 5, "y": 8, "item": "id_science", "guaranteed": true }` places one card
at every rate. Keep the path through enclosing chunks, alternatives and fixtures
unconditional. Move a required item out of a group and remove its old draw. Leave
ordinary supplies and optional rewards scalable.

For sealed furniture, set the appearance chance on the fixture. A `PLANT` fixture
needs one seed, supplied directly or by a seed group with 100% chance. The seed stays
with its plant at every loot rate. Other sealed contents scale normally.

A `monster` placement and a monster group can yield different populations. Check
generated positions and chances separately. For mission encounters, see the
[quest placement constraints](implement-a-quest.md#mission-targets).

## Render and revise before integration

Use these checkpoints in the existing workflow, without requiring a separate approval:

| Checkpoint   | Review focus                                                                                       |
| ------------ | -------------------------------------------------------------------------------------------------- |
| Architecture | Composition, frontage, circulation, access, and retreat.                                           |
| Furnishing   | Functional activities, capacity, working approaches, and purposeful open space.                    |
| Population   | Intended rewards, encounter difficulty, and environmental storytelling.                            |
| Final review | The visit against the brief and comparable sites; blind recognition for substantial new locations. |

Compare the plan, per-floor preview, and [construction summary](../../utilities/map-editor/README.md#read-the-construction-summary)
with the previous accepted draft, including routes and placements that don't change the visible tiles.
Accept the draft, revise affected stages, or reconsider the brief if the visit, reward, or assumed
survivor no longer makes sense. Keep the last accepted draft for [scoped revisions](../../utilities/map-editor/README.md#guard-a-scoped-revision).
Use an unrestricted revision when intentionally changing shared access or the footprint.
Also seek independent review for progression-sensitive content or disputed decisions.

During iteration, rerender changed areas and affected routes rather than generating and
rendering every floor for each small edit. Before integration, inspect every occupied floor
at game-tile scale in the [generated map viewer](../../utilities/map-editor/README.md#inspect-a-generated-map).
Start with one representative capture. Use [native sampling](game-inspect.md#sample-across-seeds-and-rotations)
when the review depends on a distribution, variant, or rotation. Check gameplay-dependent
claims, such as whether the player can unlock a door or move a vehicle, in the browser.

### Review blind recognition

For a substantial new location, have an independent reviewer who has not seen the brief
inspect generated maps and normally visible game content, such as tile descriptions or
items a survivor can examine. Withhold the location's overmap name, the brief, and authored
space annotations. Use clean renders or captures without reviewer-facing filenames,
metadata, or overlays that give away the answer.

Ask the reviewer to identify, with visible evidence:

- The apparent purpose of the location.
- The activities and distinctive features represented.
- The places worth exploring and why.
- Any spaces that seem purposeless, unfinished, or confusing.

Record the observations before revealing the brief. Compare them with the intended visit
and revise meaningful discrepancies using the construction workflow and its scope guard.
If a change addresses a recognition miss, inspect the newly generated scene rather than
crediting the planned edit alone. Recognition complements structural and gameplay checks;
it does not establish access, encounter behavior, or reward availability.

### Compare related locations

Document the comparison in the review when an addition or revision could materially affect
availability, reward balance, or progression. Compare at least one comparable variant or
alternative source of the same reward for the same survivor baseline: what the player can
reliably get, the route and commitment it takes, and any rare or gated rewards. Separately
compare [settlement or regional placement rules](place-a-location-on-the-overmap.md#add-a-building-to-the-settlement-catalog)
and shared occurrence allowances. If actual availability matters to the decision, use
[natural-placement evidence](game-inspect.md#check-natural-placement-and-regions); a forced
capture or catalog weight alone cannot show how often the player will find the location.

## Integrate native definitions

[Integrate the export](place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
once the layout is ready. Review the terrain, placement, and any mission contracts with
the same care as the local mapgen.
Use [native draft validation](../../utilities/map-editor/README.md#construct-and-revise-an-architectural-draft)
to generate and review a work in progress without registering it. Its temporary fixed special
does not register the location in the checkout or prove that it will place under production rules.

## Combine nested rooms with inline layouts

Reuse the ideas and assets from nests in a plan where they fit. `place_nested` is a native
mapgen operation, not a construction plan field. When adding a nest during native
integration, validate the result again. Use nested mapgen for repeating room types and
fixtures that have a genuine fit. Keep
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

For discovery, add a short `purpose` describing the grouping and its orientation
and a list of distinct search IDs in `tags`. See the
[sleeping arrangements](../../data/json/mapgen/nested/arrangements_sleep.json).
These fields alone grant no placement permission. The editor can borrow the furniture
as a station when a verified `furnishings` or `room` contract supports all four rotations and
resolves to a single fixed drawing with no terrain or other effects. It copies the
geometry into the plan. Use native nested placement to retain variant selection,
terrain or spawns.

### Declare a reuse contract

With only `kind` and `activities`, a catalog entry is a reference, not an automatic placement
candidate. To opt in to automatic placement, add all of `host`, `ports`, and `access` to that
same `reuse` block. A furnishings placement contract must preserve terrain; a room placement
can depend on the host providing walls or floors.

For a small, standard enclosure, see the
[architectural details](../../data/json/mapgen/nested/architectural_details.json).
Set `kind` to `room` and `detail` to `enclosed`, `reach_in` or `stairwell`.
Use one fixed layout, four rotations, a one-cell wall perimeter, ordinary
floor, and one set of required walk ports starting with a north entrance.
Keep the interior face of each door clear. A reach-in has one door and one
occupied interior cell. A stairwell has one ascending tile and a landing.
Sketches show the enclosure, door openings and any stair paired with the
floor above. The working drawing includes editable doors and fixture
reservations. Leave loot, spawns and randomized effects out.

The location designer reads these contracts before sketching. Tag details with
their placement contexts, or `universal` if they fit any setting. Furniture
arrangements match the property's activities and use either a matching context
tag or the setting's furniture palette. Describe the relationship between fixtures
in `purpose`. The editor derives dimensions and clear edges from the actual drawing
and reads capacity and approaches from the contract. Keep the space inside the
drawing distinct from the extra clearance outside each port.

For rooms whose layout should vary, an activity can supply optional area
guidance in `//design`. For example,
`{"typical_area":{"residential":{"double bedroom":[16,25]}}}` gives a
range of interior tile counts for that setting. See the
[activity definitions](../../data/json/location_design.json). Use the
fixture and approach requirements to check actual fit.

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

Run these checks against the registered native definitions, not just a temporary draft export.
When multiple recipes use one overmap terrain ID, compare their intended external approaches in
every supported rotation. Check nests that can move or change an opening. Use the
[terrain access contract](place-a-location-on-the-overmap.md#declare-designed-access-openings)
to record the reviewed boundary openings; do not combine incompatible entrances into one list.

1. From the repository root, check registration and references with
   `python3 scripts/data_query.py location validate ID` and run the applicable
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
4. Where normal placement matters, [sample fresh overmaps](game-inspect.md#check-natural-placement-and-regions)
   and verify the actual neighborhood, orientation, and street connections. A forced
   generation pass does not check catalog eligibility or occurrence rules.
5. Fix weak composition and rerender before declaring completion. Use
   [browser playtesting](../../.agents/skills/browser-testing/SKILL.md) to verify behavior
   the preview and inspector cannot simulate, such as locked access, mission interactions,
   active encounters, or vehicle maneuvering.
