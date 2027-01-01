# Inspect generated locations

`./game-inspect` is a development tool for Cataclysm: Fault Lines. It uses the real map and
overmap generators without starting the browser or loading a player save. It does not advance
turns or activate gameplay. Use the [headless gameplay runner](headless-playtest.md)
for turn-by-turn checks and [playcheck](../../utilities/map-editor/README.md#check-gameplay-before-applying-a-location)
for prepared sites. Verify gameplay in the browser before shipping.

For a single JSON definition, the [editor engine preview](../../utilities/map-editor/README.md#preview-with-the-engine)
runs the inspector's scratch generator without constructing a game or world. It resolves nested
mapgens and supports inspecting individual registered terrain and furniture definitions.

## Choose the cheapest check

| Question                                                             | Check                                                                                                      |
| -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Is the location registered? What does it reference?                  | [Static location trace and validation](data-query.md#trace-and-validate-locations)                         |
| Does the authored layout look right before generation?               | [Visual map editor](../../utilities/map-editor/README.md#start-and-browse)                                 |
| What did the engine put on each floor?                               | `game-inspect generate` and targeted `--include`                                                           |
| Does the location vary by seed or rotation? Does it occur naturally? | `game-inspect sample`, `find`, or `region`                                                                 |
| What does this generated layout look like with the tileset?          | [Read-only generated viewer](../../utilities/map-editor/README.md#inspect-a-generated-map)                 |
| Why do native and browser captures differ?                           | [Compare the captures](#compare-existing-map-captures), then [trace a square](#explain-a-generated-square) |
| Does the route work in the turn loop?                                | [Headless gameplay scenarios](headless-playtest.md)                                                        |
| Do the controls and prompts work in the browser?                     | [Browser scenario setup and normal gameplay controls](../../build-scripts/README.md#direct-gameplay-setup) |
| What changed or survived a reload?                                   | [Capture and assert state](browser-state.md); [restore a snapshot](browser-snapshots.md) for another run   |

Use focused automated tests for reusable mechanisms, not for an individual location's
population or balance. Sampling provides evidence for design decisions, not pass/fail thresholds.

## Run the inspector

Use the [Linux development Docker environment](../../build-scripts/README.md#targeted-development-validation).
The wrapper builds the `cata_inspect` target from the `linux-tests` preset and runs it in Docker.
Pass `--no-build` to reuse the executable in the same `CATA_DOCKER_STORAGE` backend (`volume`
by default; `bind` uses the host's `out/docker-build`). Wait for another local Docker build to
finish before building. Each worker uses a fresh private user directory under `out/`, removed
after the run.

Use [development artifact status](../../build-scripts/README.md#check-development-artifact-freshness)
to see whether the inspector needs rebuilding. `--no-build` allows intentional reuse and warns
when the executable is stale or unverified. Native reports include `artifact_identity`, with the
inspector's build status and a separate fingerprint of the live checkout data read by the worker.
The native inspector does not read the packaged browser assets.

Commands return JSON. Use `--output FILE` to keep the result and `--help` to see available
options. Paths for `--output` and `inspect` are relative to your current host directory.

## Generate, inspect, and export

```sh
./game-inspect generate robotics_manufacturing_plant --seed 12345 --rotation 90
./game-inspect generate robotics_manufacturing_plant --no-build --include monsters,loot,doors
./game-inspect export robotics_manufacturing_plant --no-build --seed 12345 --rotation 90 \
  --structure --output showroom.json
./game-inspect inspect showroom.json --include structure,vehicles,vertical
```

Replace `robotics_manufacturing_plant` with the overmap special or terrain ID you want to inspect.
Use the special ID for multi-tile or multi-floor locations; a standalone terrain ID generates
only that overmap tile.
Rotations are `0`, `90`, `180`, and `270` degrees. `generate` and `export` **force placement**.
They do not establish that a location can appear in a normally generated world. Use `find` to
check natural placement.

Use the [augmentation clinic](../../data/json/overmap/multitile_city_buildings.json) and
[research facilities](../../data/json/overmap/overmap_special/research_facilities.json) to
compare approaches to quest destinations. Check each named anchor against the fixture in the
generated map, then try the route in the browser.

- At `afs_augmentation_clinic_1`, enter from the north, find the calibration station
  beyond consultation and follow the staff route to the installation suite.
- At `biomedical_research_institute`, follow the south walk to enrollment. Try the science
  card reader, then compare the recorder in the compatibility gallery with the cold archive
  on the delivery side.
- At `advanced_materials_laboratory`, approach the shielded impact cell from the observation
  station and the machining bay. Check the gate controls on both sides of the west freight entrance.
- At `precision_electronics_plant`, follow the employee route to assembly, use the industrial
  card reader to enter quality control and find the optical test station through the light lock.
  Check the maintenance ladder to the roof.
- `military_technology_development_center` occupies a 5×5 campus. From the south gate,
  drive straight to receiving or turn east at the marked crossing and follow the service
  road to the maintenance bays. Trace the pedestrian route to reception and the clinical
  stairs. Compare the warehouse lift with its basement landing, then use the adjacent
  service stairs. Approach the vault terminal separately from each wing. In the browser,
  check that cargo returns on the lift and that the terminal unlocks only the vault door.
- At `applied_physics_research_campus`, follow the glazed walkway from reception toward
  the pulse hall. Take one stair to the recording station above the hall and return by
  the other. Check the instrument bench in the restricted measurement lab separately.

The default report summarizes floors, segments, doors, walkability, and generated records.
`--include` adds positions and other captured fields only for the requested categories. `loot`
is an alias for generated `items`, including available storage information. `monsters` also
shows the separate `deferred_spawns` list. This tool does **not** instantiate monsters:
deferred records describe pending spawns, not live monsters or a list of every possible member
of a declared spawn group. NPC and vehicle records report only what the engine generated.
Counts in the summary are record counts, not totals of units or charges within records.

Use `export --output FILE` or `generate --full --output FILE` for all generated map data.
`inspect` reads a version 1 export or a `find` result with an embedded full map; it does not
need Docker. Version 1 exports contain generation metadata, coordinates, bounds, segments,
floor tiles, and captured entities. Add `--structure` for optional structural metadata.
When the engine uniquely resolves a fixed site's origin and rotation, `site_anchors`
lists its authored IDs and resolved world coordinates (`overmap_tile`, and `position`
for a specific map square). An authored access or activity `role` is included when
present. `captured` says whether that anchor's segment is present
in the export; it does not promise the fixture or route is still usable. A guessed
site footprint does not produce resolved anchors.

### Interpret structural analysis

Walkable regions connect engine-passable tiles in four directions on one floor. Potential
regions treat closed and locked doors as traversable for comparison. They are not a claim
that a character can open a lock or cross a barrier. The disconnected list describes all
walkable components other than the largest component on each floor. Other useful details
include adjacent regions at doors, passable, potential, or blocked edges between exported
map segments, recorded vertical features, and engine-reported roads.

Boundary openings are potential entrances where an exported tile borders missing map data,
not verified outdoor paths. For square anchors, `structure.site_anchors` records observed
terrain, furniture, door state, and the same-floor walkable region, or no observation if
the square was not captured. Blocked anchors report their adjacent walkable regions rather
than joining those regions through a barrier. `vertical_anchor_ends` checks whether an up or
down anchor has an aligned reciprocal feature, reports a missing capture separately, and
names the other anchor if it has one. `captured_anchor_networks` groups passable anchors by
connected region across captured overmap-tile seams, joining floors only where both ends of
an aligned reciprocal anchor feature are passable. This is a conservative structural
summary, not a movement or access-control simulation. It does not rule out offset
destinations or routes outside the capture.

## Inspect a reuse contract in a captured map

Use a known placement's absolute map-square anchor and total clockwise rotation:

```sh
./game-inspect inspect out/site.json --reuse service_reception_4x6 \
    --reuse-at 108,72,0 --reuse-rotation 90
```

The report projects the [authored ports](add-a-building-layout.md#declare-a-reuse-contract)
into the capture. It shows which access alternatives are clear, blocked, misaligned, or
not captured. This checks visible openings, clearance, and matching vertical features
against the current checkout's contract. It does not prove which nest produced the
tiles, that a route is playable, or that a vehicle can maneuver there.
For role-bearing ports it also checks whether the captured route reaches an observed
anchor of that role without stepping through the nest. Missing role capture and a
route not established from the capture are reported separately.

## Compare existing map captures

```sh
./game-inspect compare out/before.json out/after.json
./game-inspect compare out/native.json out/browser.json \
  --alignment relative --mode structure --full --output out/diff.json
```

`compare` is offline: use full version 1 map exports or `find` results with an embedded map.
Absolute world coordinates are the default and are best for matching replay or gameplay captures.
Relative alignment requires `generation.origin` in both inputs and subtracts each facility's
origin, including its floor. Coordinates in the report follow the chosen alignment: squares use
map-square units; footprint segments use overmap-tile (OMT) units. Neither mode rotates or mirrors
either map.

- `structure` (default) compares terrain, furniture, passability, doors, vertical features, road
  records, and walkable, blocked, or door-dependent crossings between adjacent segments.
- `population` compares items, NPCs, live monsters, stored deferred spawns, vehicles, fields,
  and traps where both captures recorded that category and the underlying square. Counts describe
  that common coverage, not the total population of either world.
- `exact` combines both and compares mutually captured fields, including shared generation and
  artifact metadata. `map_equal_on_compared_fields` separates local map and footprint equality
  from metadata equality. This is not an equality test for the whole simulation or for unsupported
  fields. Origin differences are still reported but do not count against relative equality.

Check `footprint` separately from local changes. An unavailable segment belongs to the requested
footprint; a square missing there is not a removed tile. Check `coverage` and `not_comparable` before
treating a zero count or equal comparison as evidence. In particular, an older native export's empty
`monsters` array does not establish that a live capture should have no monsters. The summary gives
counts and up to eight examples per difference type; `--full` includes every difference. See the
[generated-map viewer](../../utilities/map-editor/README.md#compare-generated-maps) for visual review.

## Explain a generated square

```sh
./game-inspect explain robotics_manufacturing_plant --no-build \
  --seed 12345 --rotation 90 --at=-6,12,0
./game-inspect export robotics_manufacturing_plant --no-build \
  --seed 12345 --rotation 90 --trace terrain,furniture,loot,encounters \
  --trace-at=-6,12,0 --output out/plant.json
```

`--at` and `--trace-at` are `(x,y,z)` map-square offsets from the facility's overmap
origin **after rotation**; they are not offsets from the minimum export bounds, and may
be negative. The map and trace record absolute map squares. `explain` returns the final
square with the recorded operations as JSON; `--include` selects from `terrain`,
`furniture`, `loot`, and `encounters` (default: `terrain,furniture`). `export --trace`
writes a separate companion, `out/plant.trace.json` in this example, without changing the
map export. Omit `--trace-at` to collect events across the facility.

Trace records are observations of synchronous native generation, not a complete write log.
They can include actual assignments, palette IDs and symbols, nested definitions, source
paths and byte offsets, and transformations. Loot events record placements and charges
at the time of insertion; encounter events are stored spawn records, not active monsters.
Group IDs identify actual group calls when observed, not guesses from output IDs.
Subgroup selection, vehicle loot, writes bypassing constructor setters (including uniform
maps and some postprocessing), and deferred work are not fully attributed. The final
export is authoritative if it differs from the last trace operation. At most 20,000
events are retained; `dropped` counts events discarded at the cap. Tracing one square
limits collection to its segment before filtering to the final rotated square.

Open the map export and its companion in the [map viewer](../../utilities/map-editor/README.md#inspect-mapgen-provenance)
to follow recorded operations without regenerating the map.

## Sample across seeds and rotations

```sh
./game-inspect sample robotics_manufacturing_plant --no-build --seed 12345 --seeds 20 --rotations all
./game-inspect sample robotics_manufacturing_plant --no-build --seed-list 123,456,789 --rotations 0,90 \
  --output distribution.json
./game-inspect sample robotics_manufacturing_plant --no-build --seed-list 123,456,789 \
  --rotations all --findings-only
```

`--seeds N` generates `N` consecutive seeds starting with `--seed` (default `1`).
Alternatively, pass an explicit `--seed-list`. A run is limited to 32 seeds and four
rotations, at most 128 engine invocations. Each combination gets its own engine process and
isolated generation state.

The report starts with `findings`: up to ten blocked segment boundaries and ten isolated
regions (largest first), each with a `reproduce` command. `finding_count` counts all findings
before applying these limits. A blocked boundary has no crossing even if doors are treated
as traversable. Isolated regions are outside the largest potentially connected region on
their floor. These are review leads: a wall or roof can be intentionally separated, and a
vertical route may connect areas that appear separate on one floor. `--findings-only` keeps
the shortlist and omits the larger rotation breakdown.

The full report groups distributions by rotation. It reports min, max, mean, number present,
and presence as a fraction of samples. Absent IDs contribute zero counts. Item quantities
and charges are separate; deferred spawn counts are not mixed with actual monsters. Group
distributions are available with `--trace-groups`. These describe the recorded generation
placements, not necessarily the final surviving population. Attribution remains partial;
check `trace_dropped` for a sample that reached the trace cap. The inspector does not
infer a loot or spawn group from the generated item or monster ID.
Min/max seed values and per-sample disconnected regions let you reproduce an interesting
result with `generate --seed SEED --rotation DEGREES`.

Keep the report, including its generation metadata. The seed, rotation, revision, location,
generation mode, settings, and coordinates record the relevant context where available.
Reproduce using the same revision, data, and settings. Seeded runs are not promised to be
identical across revisions, toolchains, or generator changes.

## Check natural placement and regions

```sh
./game-inspect find robotics_manufacturing_plant --no-build --seed 12345 --max-overmaps 4
./game-inspect find robotics_manufacturing_plant --no-build --seed 12345 --max-overmaps 4 \
  --inspect --full --output found.json
./game-inspect region --no-build --seed 12345 --overmaps 4
./game-inspect region --no-build --seed 12345 --overmaps 4 --city-size 8 --city-spacing 3
./game-inspect region --no-build --seed 12345 --street-layout --output out/street-layout.json
./game-inspect region --no-build --seed 12345 --overmaps 4 --placements --output out/placements.json
./game-inspect region --no-build --seed 12345 --overmaps 4 \
  --location robotics_manufacturing_plant --category special --full
```

`find` searches a fresh world using normal placement, without changing placement weights.
It reports the generated overmaps and matching coordinates and rotations.
`--inspect` adds the first matching map if there is one. A miss is a
valid result (`found: false`), and it does not prove a rare location cannot spawn.
Searches start at ground level unless a fixed special has no surface member. In that case
`find` scans the level of its first declared member. Regional statistics stay on the surface.
For fixed specials the tool matches their full footprint. When the full footprint cannot
be matched, the tool groups adjacent tiles with the same recorded special ID and omits
rotation. Such groups are estimates and cannot distinguish touching instances of the same special.

`region` reports per-overmap city counts and terrain and special
distributions, plus aggregate counts. By default it reports the ten most common IDs in
each category; use `--full` to retain all counts. `--location` limits counts to tiles of that
special or terrain. Special counts measure occupied ground-level overmap tiles, not
instances; use `find` to count instances. `--category` limits reporting to `terrain` or
`special`. Both operations accept from 1 to 16 overmaps per invocation.
For `region`, `--city-size` (4–12) and `--city-spacing` (2–5) override the fresh world's
settings before generating any terrain. Omit either option to keep its default.
Use `--center=24,24` to sample around a different overmap coordinate instead of `0,0`.

Road diagnostics count physically linked tiles, primary edges by class, arterial bends,
bridge deck tiles, and sewer entrances. Each exit reports whether it has an outward
segment and, when the neighboring overmap was sampled, whether the link is reciprocal.
`reaches_local_border` follows the town center's road component to an outward segment;
`reaches_sampled_crossing` requires a reciprocal link inside the sampled region. An
unsampled neighbor is not evidence of a broken crossing. Water-access island towns are
identified separately and are not expected to reach the mainland network.

`--street-layout` adds three observations of the same generation: provisional districts
over the backbone, streets before ordinary property placement, and the completed overmap.
Each `rows` grid uses `A`, `C`, and `r` for the strongest road class at a tile, `~` for water,
`B` for a special, and `.` for other terrain. Use `road_links`, not adjacent glyphs, to
measure connectivity: each `[x, y, mask]` stores two bits per direction (north, east,
south, west, from least to most significant). Values are 0 for no link, 1 for local, 2 for
collector, and 3 for arterial. Pre-infill snapshots include provisional district spans
and reserved `pads` as `[x, y]` positions. Provisional land is not final frontage or a
promise that a property will be placed there. The observation does not save or regenerate
the world.

The same capture adds final `land_cover` rows (`f` for woods, `~` for water, `.` for open
field, space otherwise) and sparse `agricultural_tiles` records
`[x, y, terrain_type, clockwise_rotation, special_id]`. The special ID is empty on
procedural parcels and private tracks. These records include other agricultural terrain,
so filter by terrain type to measure cultivated acreage. Unlike public roads, private
tracks do not appear in `road_links`.

Each generated neighborhood reports its profile ID, overmap-local settlement center, and
final surface assignment spans `[y, first_x, last_x]` with inclusive endpoints. `target_area`
is the budget before placement; the sum of span widths is the final assigned area. `attempts`
counts property opportunities by function and `placements` counts successfully committed
property instances, not tiles. These diagnostics describe generation, not subsequent changes
to the world.

`--placements` adds a `placements` array to each overmap. Each entry is one committed
settlement catalog property, not one tile. It reports the catalog `id`, `role`, neighborhood
`profile`, `settlement_center` `[x, y]`, and actual `settlement_size`. The `origin` `[x, y, z]`
and center are overmap-local; `rotation` is clockwise in degrees from north. Ordinary and
water-access settlements are included; independently placed rural and unique sites are not.

Use the array to count building families, repeated facilities in one settlement, and large
anchors by actual generated size. Compare captures with matching seeds and world settings.
`--placements` works without `--street-layout`; `--location` and `--category` still filter
only the summary counts. For example, list the catalog placements for size 1–2:

```sh
jq -r '.overmaps[].placements[] | select(.settlement_size <= 2) | .id' out/placements.json \
  | sort | uniq -c
```

### Diagnose settlement layout

Use the three snapshots from one `region --street-layout` run to locate the first stage
where a problem appears. See [how settlements and roads generate](settlement-generation.md)
for what each pass is responsible for.

1. **Backbone and provisional districts.** Check that ordinary towns reach the main routes.
   Look for a district cut off by water, short of buildable land, or poorly placed for
   its intended development. A bad starting allocation is not an infill problem.
2. **Streets before infill.** Follow `road_links` to check loops, long dead ends,
   cross-district trips, and spacing between newly introduced junctions. Check whether
   subdivision preserved reserved `pads` and left plausible building depth and frontage.
   Dry land next to a road measures geometric frontage, not legal building fits.
3. **Completed overmap.** Compare final spans and placements with the earlier plan.
   A viable-looking block with few placements can indicate footprint, access, or
   catalog constraints. Compare placement instances and occupied tiles separately and
   inspect individual towns, not just aggregate coverage. Walk representative roads or
   approaches in a fresh browser world to confirm the gameplay-scale result.

The report also includes `rural_sites` with the rotated surface road access points
and their physical component IDs, and `global_unique_surface` with occupied ground tiles.
Compare with the same report before a rural change to distinguish actual reuse of frontage
from new private approaches or shifted unique sites.

For before-and-after comparisons, keep the seed, coordinates, world options, and
execution environment matched. Include inland and constrained terrain, plus a small
settlement or island control where relevant. A matching seed is not proof that the
browser and native tools generated the same map.

Each overmap's `road_generation` reports work by pass. The optional passes report
corridor candidates, routing attempts, search expansions, built routes and tiles,
properties committed with their new public access (`lots_served`), and estimated travel
steps saved. `milliseconds` measures
work on that overmap's generation thread; passes on different overmaps can overlap.
`destination_planning` reports planned routes intersecting the overmap and committed crossing
tiles. `destination_construction` reports the local segments attempted, built, and unresolved.
A planning breakdown reports time waiting for the planner lock; settlement queries, base
river traces, terrain previews and preview reloads; coarse, exact, and detour searches;
and fallback and shortcut selection. Timings are inclusive: for example, exact searches
can generate terrain previews, and shortcut selection can run exact and detour searches.
`destination_planning.routes_unresolved` counts candidates rejected during refinement,
not missing constructed roads.
A route can have more than one segment within an overmap.
Use `road_exits` to check physical and reciprocal crossings, and the final
`street_layout` `physical_road_links` to compare paths on identical seeds. Each record stores
`[x, y, z, links]`, with north, east, south, west, up, and down in the low six bits.

When timing total generation, turn off `--street-layout` and `--placements`. The `generation_ms` field measures
overmap generation separately from data loading and report export.
`--generation-order forward` and `--generation-order reverse` disable parallel generation
and report `generation_ms` per overmap. To measure exploration, generate several neighboring
overmaps in a fresh invocation and repeat the invocation. `--warm-repeat` instead regenerates
the same overmaps with retained planning caches. The sequential orders also let you compare
physical crossings. Include a dense city
setting and sample both inside and outside the unique-site search region. A preview
can generate natural terrain and select settlement centers in other overmaps, but it
does not build roads or develop settlements. Requests within a run can reuse resolved
placement plans; a new inspector invocation starts with an empty cache.

### Audit roads across overmaps

```sh
./game-inspect region --seed 12345 --overmaps 9 --street-layout --placements --output out/road-region.json
python3 scripts/audit-road-network.py out/road-region.json > out/road-audit.json
```

The audit follows reciprocal constructed links, including bridge ramps and decks. It reports
mainland towns by their access to the largest sampled town component, records islands separately,
and marks components that could connect outside the sample as unresolved. Inspect broken
exits, long dead ends, and rural access points alongside the road and property counts. Expand
the capture to resolve open boundaries. Use the captured road stages to diagnose construction
and settlement approaches. Use browser benchmarks for end-to-end timing.

The audit compares nearby mainland town pairs within the planner's search radius. Set
`--radius` to override the radius. Add a trip with `--trip=0,0:12,34`, using absolute
overmap tile coordinates and optional levels. Use the site's road access tile when a
destination lies off the road. Distance counts horizontal tile steps, including those on a bridge.

The shortest feasible search uses the inspector's road construction grid and existing links.
The grid records construction subtypes, protected sites and bridge clearance. Prospective
bridges cross straight water spans with usable land approaches in the same overmap. The search
is exact within this terrain model and sampled area. An actual new route still needs the
generator's reservation and construction checks. Older reports lack the construction grid
and use a land-cover estimate. Both modes flag trips whose built road distance exceeds the
comparison by more than 50% and more than four tiles. Inspect uncertain or excessive trips
with matching seeds, settings and capture areas.

### Measure road reveals in the browser

With a current browser build, run `python3 scripts/benchmark-quest-reveal.py` in the
disposable harness. It resets the session for each sample. It times first assignment
of the Refugee Center mission from an ordinary start and from an explored road outside
the initial 5×5 region. It checks destination visibility and the reported route result.
Use the audit above to inspect physical links. A cross-boundary trip into the region
does not measure a cold destination beyond it.

The report separates setup, assignment and the next frame. By default the harness draws
the meeting with the quest giver before assignment. Use `--immediate` to include any
pending redraw after moving to the giver in the first frame after assignment.

Entering an area beyond the
initial region can prepare an intervening area when a single gap separates it from known
terrain. Include the cost of that work when reviewing exploration latency.

### Replay a natural result in the browser

```sh
./game-inspect find LOCATION_ID --seed 12345 --inspect --full --output out/replay.json
./browser start
./browser scenario replay out/replay.json
```

Replay starts a fresh scenario world with the recorded seed and, when present, city size and
spacing, discarding unsaved browser progress. It checks the exact overmap terrain IDs for
every exported segment of the first inspected match, including other floors, before moving
the player. It uses the recorded origin when it is part of the footprint; otherwise it
visits the first exported ground segment. The JSON result includes the origin, landing
segment, verified segment count,
and player state.

If the browser generates different terrain at any checked coordinate, replay reports
expected and actual IDs and the mismatch counts, exits nonzero, and leaves the player at
the new world's spawn. It neither forces placement
nor searches for an alternative. A match verifies the exported overmap footprint and
orientation where encoded in the terrain IDs, not local tiles, loot, or encounters.
Forced exports and reports without an embedded full map cannot be replayed.
Use `--export out/replayed.json` to capture the verified footprint after a successful replay.

## Worked example: robotics manufacturing plant

Use the [plant layout](robotics-manufacturing-plant.md) to compare the six ground segments,
the roof, and the southwest road connection.

```sh
mkdir -p out/plant-floors
python3 scripts/data_query.py location validate robotics_manufacturing_plant
./game-inspect generate robotics_manufacturing_plant --seed 12345 --rotation 90 \
  --include loot,monsters,vehicles,vertical,roads
./game-inspect sample robotics_manufacturing_plant --no-build \
  --seed-list 12345,12346 --rotations all --output out/plant-sample.json
./game-inspect export robotics_manufacturing_plant --no-build --seed 12345 --rotation 90 \
  --structure --output out/plant.json
./game-inspect find robotics_manufacturing_plant --no-build --seed 12345 \
  --max-overmaps 1 --inspect --full --output out/plant-natural.json
```

Seed `12345` produced a forced east-facing plant with six ground and six roof segments.
Repeating that export with the same inputs produced identical JSON in the Linux inspector.
Natural search found a west-facing plant in overmap `[0,0]`. Forced and natural records
describe different sites; do not use the forced coordinates for browser navigation.

For a layout discrepancy, capture an east-facing browser instance and align both exports
to the facility origin:

```sh
./dev-status
./browser start
./browser scenario robotics-location --seed 12345 --location robotics_manufacturing_plant \
  --rotation east
./browser game export --site --output out/plant-browser.json
./game-inspect compare out/plant.json out/plant-browser.json --alignment relative
```

Check the footprint and coverage first. For an unexpected square on the native side, pass its
facility-relative map-square coordinates to [the explain command](#explain-a-generated-square).
That trace explains the native capture, not what generated the browser instance.

Start the [local map editor](../../utilities/map-editor/README.md#start-and-browse), then render
both exported floors:

```sh
node utilities/map-editor/frontend/render-generated.mjs \
  --input out/plant.json --output out/plant-floors --all-floors
```

The browser search starts near the player and may select a different site even with the same
seed and rotation. In this check it selected the west-facing southwest segment at `[231,-131,0]`;
the nine-overmap native search did not find that site. This does not establish native/Wasm
parity: the browser's search origin and prior world generation differ. Use scenario setup to
reach the plant, then use actual movement and interactions to verify access rather than
teleporting to the destination.

```sh
./browser start
./browser scenario robotics-location --seed 12345 --location robotics_manufacturing_plant \
  --rotation west --start road
./browser scenario points
./browser game state
./browser press '!'
./browser sequence ArrowLeft ArrowLeft
./browser game state
./browser screenshot plant-entrance.png
./browser stop
```

`!` toggles safe mode if nearby monsters prevent movement. In the checked session,
two normal steps west reached the named entrance from the road.

### Capture the map currently being played

From the browser gameplay screen:

```sh
./browser game export --output out/current-tile.json
./browser game export --site --output out/current-site.json
./browser game export --radius 1 --output out/current-area.json
./browser game export --footprint out/plant-natural.json --output out/browser-plant.json
./game-inspect inspect out/current-site.json
```

The default captures the player's overmap tile. `--site` uses the recorded special footprint
when it can be identified and otherwise captures the current tile. `--radius` selects a square
on the player's floor, from zero to three overmap tiles in each direction. `--footprint` uses
the absolute coordinates from a `find --inspect --full` report without teleporting or requiring
the terrain IDs to match.

Live export reads resident or previously saved submaps. It does not generate missing map
segments, advance turns, or activate spawns. Check `coverage.unavailable_segments` before
drawing conclusions from an absent tile. Live monsters and stored deferred spawn records are
different observations; neither is a substitute for the other. Build and data identity can be
unknown if the loaded artifacts do not have a verified identity.
