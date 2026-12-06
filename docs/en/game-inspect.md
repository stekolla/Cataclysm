# Inspect generated locations

`./game-inspect` is a development tool for Cataclysm: Fault Lines. It uses the real map and
overmap generators without starting the browser or loading a player save. It does not advance
turns or activate gameplay. Use browser testing to check behavior such as encounters, lock
interactions, and traversal by a particular character.

## Choose the cheapest check

| Question                                                             | Check                                                                                                      |
| -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Is the location registered? What does it reference?                  | [Static location trace and validation](data-query.md#trace-and-validate-locations)                         |
| Does the authored layout look right before generation?               | [Visual map editor](../../utilities/map-editor/README.md#start-and-browse)                                 |
| What did the engine put on each floor?                               | `game-inspect generate` and targeted `--include`                                                           |
| Does the location vary by seed or rotation? Does it occur naturally? | `game-inspect sample`, `find`, or `region`                                                                 |
| What does this generated layout look like with the tileset?          | [Read-only generated viewer](../../utilities/map-editor/README.md#inspect-a-generated-map)                 |
| Can the player traverse the layout or perform an interaction?        | [Browser scenario setup and normal gameplay controls](../../build-scripts/README.md#direct-gameplay-setup) |

Use focused automated tests for reusable mechanisms, not for an individual location's
population or balance. Sampling provides evidence for design decisions, not pass/fail thresholds.

## Run the inspector

Use the [Linux development Docker environment](../../build-scripts/README.md#targeted-development-validation).
The wrapper builds the `cata_inspect` target from the `linux-tests` preset and runs it in Docker.
Pass `--no-build` to reuse the executable in the same `CATA_DOCKER_STORAGE` backend (`volume`
by default; `bind` uses the host's `out/docker-build`). Wait for another local Docker build to
finish before building. Each worker uses a fresh private user directory under `out/`, removed
after the run.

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

### Interpret structural analysis

Walkable regions connect engine-passable tiles in four directions on one floor. Potential
regions treat closed and locked doors as traversable for comparison. They are not a claim
that a character can open a lock or cross a barrier. The disconnected list describes all
walkable components other than the largest component on each floor. Other useful details
include adjacent regions at doors, passable, potential, or blocked edges between exported
map segments, recorded vertical features, and engine-reported roads.

Boundary openings are potential entrances where an exported tile borders missing map data,
not verified outdoor paths. Vertical features do not join the per-floor components; their
presence does not guarantee a usable destination. No movement, hacking, bashing, climbing,
or access-control simulation is performed.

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
distributions are available only when the engine export includes group provenance; the
inspector does not infer a loot or spawn group from the generated item or monster ID.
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
./game-inspect region --no-build --seed 12345 --overmaps 4 \
  --location robotics_manufacturing_plant --category special --full
```

`find` searches a fresh world using normal placement, without changing placement weights.
It reports the generated overmaps, matching coordinates and rotations, and available
regional metadata. `--inspect` adds the first matching map if there is one. A miss is a
valid result (`found: false`), and it does not prove a rare location cannot spawn.
Searches start at ground-level tiles. For fixed specials the tool matches their full footprint;
when that is not possible, it groups adjacent tiles with the same recorded special ID and omits
rotation. Such groups are estimates and cannot distinguish touching instances of the same special.

`region` reports per-overmap regional metadata, city counts, and terrain and special
distributions, plus aggregate counts. By default it reports the ten most common IDs in
each category; use `--full` to retain all counts. `--location` limits counts to tiles of that
special or terrain. Special counts measure occupied ground-level overmap tiles, not
instances; use `find` to count instances. `--category` limits reporting to `terrain` or
`special`. Both operations accept from 1 to 16 overmaps per invocation.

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

If the browser generates different terrain at any checked coordinate, replay reports the
first mismatch and leaves the player at the new world's spawn. It neither forces placement
nor searches for an alternative. A match verifies the exported overmap footprint and
orientation where encoded in the terrain IDs, not local tiles, loot, or encounters.
Forced exports and reports without an embedded full map cannot be replayed.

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
