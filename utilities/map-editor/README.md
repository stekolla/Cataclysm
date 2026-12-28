# Cataclysm: Fault Lines visual map editor

The map editor is a local contributor tool. It reads the checkout's
[core JSON](../../data/json) and [tilesets](../../gfx) directly. It does not build or run the
game or edit saves.

- **New locations and substantial redesigns:** Use [explicit construction](#explicit-construction)
  to author, revise, and export a plan. No model or server is required for the CLI.
- **Localized edits:** [Open and edit the source map](#edit-and-review).
- **Refurnishing an existing shell:** Edit furniture in place or use the optional
  [AI design conversation](#generate-or-redevelop-a-location) for supported locations.
- **Inspecting what the game generated:** Open a capture in the
  [generated map viewer](#inspect-a-generated-map).

## Start and browse

Install Python 3.11+ and Node.js 22.12+ (with npm). From the repository root:

```sh
./map-editor
```

The launcher installs dependencies in this utility's `.venv` and `frontend/node_modules`,
builds the frontend, and serves it at <http://127.0.0.1:8765>. Stop it with `Ctrl+C`.
Use `./map-editor serve --port 8766` if the default port is busy. Use **Open** to browse
and edit source maps on the canvas. The canvas tools work without AI.
Run it only on a trusted workstation: the loopback server lets local clients edit this
checkout.

The editor and CLI renders default to UndeadPeople, matching the Wasm tiles build. Use
**More → View** to switch tilesets, show a ghost floor, or toggle visible layers.

Search maps by source filename, overmap terrain, nested mapgen ID, or update ID. For example:

| Location       | Map search or CLI ID         | Location browser |
| -------------- | ---------------------------- | ---------------- |
| Hub 01         | `robofachq_surface_entrance` | `hub_01`         |
| Refugee Center | `evac_center_11`             | `evac_center`    |
| Tacoma Commune | `ranch_camp_16`              | `ranch_camp`     |

The location browser shows resolvable floors and source boundaries. Ambiguous segments are
reported rather than guessed; place such segments manually by source key and cell offset.
Use **More → Updates** to compare a base map with supported operations from a selected
`update_mapgen`; for example, `tacoma_open_bar`. On a multi-tile map, inspect a cell in the
overmap tile you want to preview. This is an overlay, not a quest simulation or a change to
either source.

## Inspect a generated map

Open **More → Repository → Generated map viewer** and choose an inspector export JSON.
The **Authored map editor** previews source definitions; this viewer shows the exported result
of a particular engine generation. The viewer reads the file in your browser. It does not upload
it, change source or save files, call the assistant, or expose any editing tools. Use the return
link to open the authoring workspace separately.

Select a floor, drag to pan, and scroll or use the zoom buttons to zoom. **Fit** frames the full
export footprint. Click a square or focus the canvas and use the arrow keys to inspect its
absolute coordinates, terrain, furniture, passability, and entities. Floor changes preserve the
coordinate so you can compare the same square on two levels. Blank space means the square was
not exported, not that it is passable.

Terrain and furniture use the same orthographic game tileset as authored previews. Optional
overlays start off: monsters and deferred spawns, items, vehicles, NPCs, fields and traps have
letter markers; doors show their exported state; walkability uses the exported `passable` flag.
Segment boundaries, vertical connections, and roads can be enabled separately. Road arrows point
toward adjacent road OMTs, not necessarily traversable entrances. Use the inspector for entity IDs,
spawn counts, and vertical connection labels. The viewer does not simulate pathfinding or spawn
entities.

### Inspector export contract

The viewer accepts version `1` maps, including those embedded in an inspector `find` result.
They contain a `generation` object, inclusive `bounds.min`/`bounds.max`, and `floors` records
`{z, tiles}`. Coordinates are integer `[x,y,z]` tuples. Tiles contain
`position`, `terrain`, `furniture` (`f_null` for none), `passable`, and optional
`door` (`locked`, `closed`, `open`) and `vertical` (array). Floors can be sparse; missing cells
are not filled in.

- `segments` records `{position, terrain}` use absolute **OMT** coordinates (24×24 map squares).
- `items`, `monsters`, `deferred_spawns`, `npcs`, `vehicles`, `fields`, and `traps` use absolute
  **map-square** coordinates and `id`. Deferred spawns also require a positive `count`. Only
  records inside the view bounds are drawn; a vehicle is represented at its exported origin.
- Optional `roads` records `{position, terrain}` locate adjacent road OMT centers in absolute
  **map squares**. Road-like OMT IDs in `segments` can also be highlighted without this section.
- `coverage.unavailable_segments` and `coverage.generated_segments` use absolute **OMT**
  coordinates. A requested but unavailable segment is drawn with a dashed border; it is
  not assumed to be empty. Optional entity coverage labels distinguish observations such as
  active `monsters` and stored `deferred_spawns`.
- Optional sections may be absent. Extra fields, including structural summaries, are not
  required. The **Generation** panel shows seed, rotation, origin, and other basic metadata when
  present. The viewer rejects unsupported versions, malformed records, and exports over 32 MiB,
  250,000 records, or 256 floors.

### Compare generated maps

After opening **Map A**, open a second export as **Map B**. Switch between either source and
**Difference** without resetting the floor, pan, zoom, or inspected square. **Absolute** alignment
uses world coordinates. **Facility origin** aligns equivalent positions to Map A's coordinate
system when both exports include an origin, without rotating or mirroring either map.
The inspector still shows each side's original coordinates and values.

The Difference view draws Map B over Map A and labels changes to terrain, furniture, door states,
passability, vertical connections, and comparable entity locations. `+` and `−` mark squares
present only in one footprint, while `?` indicates missing inspection coverage within a footprint.
Live monsters and deferred spawns remain distinct; a category that only one capture observed
is not counted as a location change. Select any square to read both records. For counts and
metadata comparisons, use [`game-inspect compare`](../../docs/en/game-inspect.md#compare-existing-map-captures).

### Inspect mapgen provenance

Open a native map export, then select its `.trace.json` companion with **Trace**. The
viewer attaches it only to open maps with matching generation metadata. Inspect a tile
to see its recorded assignments, source definitions, overwrites, and transformations
alongside its current state. A trace can be incomplete or filtered to one square. Without
a trace, a reproducible native export shows an `explain` command where possible. Merely
selecting a square never runs generation. See [Explain a generated square](../../docs/en/game-inspect.md#explain-a-generated-square).

### Generated screenshots

**Download floor PNG** captures the whole selected floor with the current overlays, regardless
of viewport zoom. For unattended capture, start `./map-editor` and install Playwright Chromium
as described [below](#cli-and-screenshots). From the repository root, given `showroom.json`:

```sh
mkdir -p showroom-floors
node utilities/map-editor/frontend/render-generated.mjs \
  --input showroom.json --output showroom-floors --all-floors
node utilities/map-editor/frontend/render-generated.mjs \
  --input showroom.json --output showroom-access.png --floor 0 \
  --overlays segments,roads,vertical,doors,walkability
node utilities/map-editor/frontend/render-generated.mjs \
  --input showroom.json --compare gameplay.json --output showroom-difference.png \
  --alignment relative
```

Use the clean per-floor set to review layout and furnishing. Use the overlay view to compare
access routes, then add `--crop=-24,0,-1,23` (replace with inclusive absolute map-square
coordinates within your export) to capture a room or boundary at full sprite detail. Use
`--floor=-1` to select a basement floor. Supported
overlay names are `monsters`, `items`, `vehicles`, `npcs`, `fields`, `traps`, `doors`,
`walkability`, `segments`, `vertical`, and `roads`. `--tileset ID` selects an alternate atlas;
`--port PORT` selects a different loopback server port. Images larger than 4096 pixels on an
axis are scaled to fit; crop if you need source-scale pixels. The command writes only new PNGs
and does not overwrite existing files.
With `--compare`, the default view is `difference`; use `--view a` or `--view b` for either source
on the same extent and floors. Relative crops and floor numbers use Map A coordinates.

## Edit and review

- Open **More → Help** for shortcuts. Hold **Space** or **Option** (**Alt**) and drag to pan
  without switching tools. Press **F** to frame the selection or fit the map.
- Use the toolbar to change floors without altering the map zoom or carrying over the selection.
- Open the tile swatch to pick a layer and a tile. Use Brush, Eraser, or a shape under **More**. The
  terrain eraser uses the visible replacement ID; the furniture eraser removes the row's
  furniture mapping. The eyedropper picks from the active layer.
- Use Select to make a rectangle for copy, paste, or replace. A stroke, paste, replace, or
  fill is one undo step, even when it affects several source definitions.
- Select a cell to see its tiles. Open the cell inspector for source symbols, warnings, and placements. Fixed coordinate
  placements can be edited separately. Mission-linked or ranged placements, inline
  groups, and symbol-bound placements are preserved but are not flattened into editable
  point objects.
- Use **More → Validate** before saving a source map and review the Git diff. Save writes only to the source
  definitions that own the edit. It reuses suitable symbols and adds needed local mappings instead of
  changing shared palettes. A no-op save leaves the file byte-identical.
- If a source changed externally, save is blocked. Reload to discard local edits and reopen the
  source; refresh the index first if definitions changed identity or moved. Multi-file saves
  validate every file before replacing any of them. Each file is replaced atomically, but
  the filesystem does not provide one atomic commit across several files.
- New creates a source definition immediately after confirmation. Single overmap and update
  maps are 24×24; nested maps can be rectangular. A new overmap mapgen must still be linked to
  an appropriate overmap terrain by the contributor.

## Configure AI on the server

Set `OPENAI_API_KEY` in the server environment before starting the editor, optionally setting
`MAP_EDITOR_OPENAI_MODEL` (default: `gpt-6-luna`). Do not put credentials in source files.

## Generate or redevelop a location

This is the optional AI workflow, separate from [explicit construction](#explicit-construction).
It uses the design conversation and a planner, not an editable construction plan. Use it
for supported shell-preserving redevelopment; use explicit construction to redesign an
existing building's structure.

Describe what to build or change in the design conversation. For example: “Furnish the military
technology development center warehouse. Keep its walls and loading access intact.” The
editor finds the relevant location, floor, edit scope, and references from the brief.
For a new site it chooses a content ID. Existing architecture is preserved unless the
brief requests a structural change, which the planner currently reports as a trade-off rather
than attempting. Selecting an area in an open location uses that exact floor and rectangle.
An area selected in a source map works when the map resolves to one placement in a supported
fixed location; if it has multiple placements, open the intended location to select the area.
With no selection, the editor infers the scope from the brief and can ask for clarification.
The source stays visible while the designer works.
Unsupported existing mapgen effects and source placements remain protected.

After [configuring AI on the server](#configure-ai-on-the-server), submitting a brief or a
revision sends it and relevant game-data summaries to OpenAI. Do not include sensitive information.
Use the same message box to ask about the current design or request a change. The composer shows
the current floor or selection when it provides context; revisions on a draft stay within that
selection. Questions do not edit the draft or require revalidation. A map link opens the corresponding
read-only checkpoint, highlighting its scope or the cells changed since the preceding map.
**Mapped spaces** locates the spaces the designer identified on the open map. Clicking one frames
it and attaches its bounds to the next message. Questions about a checkpoint use its recorded
floor, not the working draft. Use **Back to current map** to make changes.

The activity strip names the design step and keeps **Stop** available while you look at the map
or read earlier messages. **Work details** shows the current operation and completed checks.
An incomplete design keeps the last available map, and review evidence is folded into the
conversation instead of shown as instructions to the editor user. A rejected revision is not
applied. Losing contact with the server does not stop the run: the strip marks the status as
unavailable until the editor reconnects.

For an existing building, the editor keeps the source shell. With no explicit selection, it
surveys the resolved floor rather than a guessed rectangle; an explicit selection remains the
edit boundary. **Floor survey** links to measured areas and shows doorway cells, open
connections, existing furniture, and one-group fits. At **Review room assignments**, the canvas
shows room boundaries and protected approaches, and the panel explains each assignment.
If the designer reports two plausible areas for a room, locate both and choose one before fitting.
To correct a location, select the intended area,
choose the room, and click **Pin here**. This keeps the room's function, moves its assignment,
and preserves unrelated rooms and direct edits. Revisions can also assign a previously unused
room or a bounded part of shared open space. The overlay shows reserved thresholds and
approaches; it does not label a door public or staff.

Choose **Fit furnishings** when the room plan is right. The fitter prefers native
[nested mapgen templates](../../docs/en/add-a-building-layout.md#find-and-place-reusable-templates),
and checks the rotated footprint and required approaches across the authored variants.
It distinguishes no catalog result, reference-only layouts, and contracted layouts that
do not fit. Where a compact alternative is available, **Try compact furnishings** must
be approved for the listed rooms. This never overrides required capacity or approach
roles, or treats an incomplete search or unverified candidate as a definitive failure. Before assignment, each
surveyed plate lists activities for which the fitter found a one-station placement. Those
placements are alternatives, not a promise that multiple stations will fit together. The room-plan checkpoint
reports a trial fit before approval: locate the authored template's dashed footprint on the
canvas, see its position and rotation in the panel, or read why a fallback was proposed. The
editor recomputes the fit against the working map when you approve it. If some rooms cannot be furnished, the editor keeps
the successful rooms, identifies what did not fit, and blocks saving until those rooms are
resolved. For a new build, approval retries the same room program without asking the designer
to invent a new one. The model reviews the furnished draft against the brief before native validation.

For new sites, the planner tries existing fixed sites with authored approaches before
generating a shell. Reuse copies the shell's declared terrain floors, including a supported
roof, but not its furniture, loot, or encounters. Weighted terrain placeholders stay
unresolved and are not used as evidence for room fit or required routes. Room outlines retain simple
right-angled recesses rather than filling their bounding rectangles. Unsupported source
geometry is reported, not guessed. When generating,
the planner sizes rooms against reusable nests, lays out public and staff circulation,
and reserves an aligned stair core between contiguous occupied floors. Freight openings
are ground-floor only. Existing renovations still do not move walls.

The AI searches the [authored layout catalog](../../docs/en/add-a-building-layout.md#catalog-a-layout)
by kind and activity instead of searching every nested recipe. Results include recipe sources,
authored footprints, and whether a placement contract exists. Reference-only layouts can
inform a design but cannot be placed automatically. The manual browser still exposes raw recipes.

The fit step separately checks [placement contracts](../../docs/en/add-a-building-layout.md#declare-a-reuse-contract)
against the host. It distinguishes reference-only layouts, incompatible hosts, unverified
effects, no fit, and search limits. Ports with access roles must reach
a corresponding [site anchor](../../docs/en/place-a-location-on-the-overmap.md#name-important-places-inside-a-site).
Generated-map inspection checks fitted ports and aligned stairs using the actual tiles;
a fit in the editor is not proof of a live route.

A new semantic draft has at most eight model calls, 30,000 reported tokens, and five minutes
of active execution. Approving a room plan starts a separate fitting allowance; resuming after
a stop uses the remaining allowance. An explicit follow-up message starts
a bounded turn; a read-only reply does not replace a paused run's budget. Validation evidence
is available under the result in the conversation.

Conversations and map checkpoints live in the checkout's ignored `out/location-drafts`
directory. Close the browser without writing to the game and reopen the conversation through
**Designs**. Earlier drafts retain their available map, but do not have a reconstructed
activity history. Edit terrain and furniture directly on the current draft. You can undo staged
strokes before they are checkpointed. The editor keeps direct edits in the local draft before
sending a message, validating, changing floors, or inspecting an older checkpoint. Later
revisions preserve those cells unless you choose **More → Unlock direct edits**. Room plan
checkpoints are local drafts, not validated game data. An ordinary local furnishing patch is
applied only after review and native validation; a rejected patch leaves the previous layout
intact. A manual edit requires revalidation.

Validation uses a temporary data snapshot, [static location checks](../../docs/en/data-query.md#trace-and-validate-locations),
and the [native inspector](../../docs/en/game-inspect.md#run-the-inspector). Docker and an
up-to-date Linux inspector are required; the editor never starts a build. New sites must
generate at representative seeds and rotations and be found by bounded natural-placement
sampling. Passing these checks does not establish design quality. Inspect the floors before
choosing **Save to game**. New sites are written as fixed specials with native terrain and
mapgen definitions; redevelopment requires confirmation before writing back to its original
source. A changed checkout invalidates the validation. The game does not need the draft or the
model to load accepted content.

## CLI and screenshots

Most commands need only Python and do not start a server. An ID must resolve uniquely; if
several definitions use the same ID, provide the `key` printed by `list`, such as
`data/json/mapgen/robofachq_static.json#1`.

```sh
./map-editor list --search 'hub 01'
./map-editor inspect --id robofachq_surface_entrance
./map-editor search-tiles --query laboratory --layer furniture
./map-editor validate --id robofachq_surface_entrance
```

Install Playwright Chromium once with
`(cd utilities/map-editor/frontend && npx playwright install chromium)` after starting the
editor. Alternatively, set `CHROME_BIN` to a compatible installed Chromium executable.
The `render` command uses the browser renderer in a temporary local session:

```sh
./map-editor render --id robofachq_surface_entrance --output /tmp/hub-before.png
./map-editor apply --id robofachq_surface_entrance --operations /tmp/edits.json
./map-editor apply --id robofachq_surface_entrance --operations /tmp/edits.json --write
./map-editor render --id robofachq_surface_entrance --output /tmp/hub-after.png
```

Operations are zero-based source coordinates. An omitted layer is unchanged. For changes
prepared from an earlier `inspect`, include its `revision` to guard against intervening
source edits. Remove `--write` to validate without writing:

```json
{
  "revision": "<revision from inspect>",
  "changes": [{ "x": 12, "y": 8, "furniture": "f_desk" }]
}
```

## Explicit construction

Start with the [building layout guide](../../docs/en/add-a-building-layout.md#plan-the-footprint-and-routes)
to decide what the location must support and how it should meet its surroundings. This
reference covers authoring the draft, [larger footprints](#plan-a-multi-tile-or-multi-story-location),
[staged compounds](#stage-a-multi-building-draft), [scoped revisions](#guard-a-scoped-revision),
[furnishing](#furnish-an-approved-architectural-draft),
and [population](#populate-a-furnished-draft). Use the
[overmap integration guide](../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
to register the resulting native definitions.

### Construct and revise an architectural draft

Use `architecture` to lay out a location directly, without running a model, the room planner,
or the furnishing planner. [Resolve the function and difficulty and find assets](../../docs/en/data-query.md#discover-location-design-content)
before fitting the defining activities. Set `location_function` and `difficulty` on the plan,
and list activity IDs in the `activities` field of each space that performs them. Use
`supports` on a supply space to stock an activity performed elsewhere, without adding that
activity's physical requirements or encounters to the supply space.
From the repository root, create `out/` if needed. For a single
24×24 ground floor, save a plan such as `out/site.plan.json`:

```json
{
  "title": "Workshop entrance sketch",
  "location_function": "equipment_workshop",
  "difficulty": "low",
  "base": "t_grass",
  "areas": [
    { "rect": [3, 0, 9, 5], "terrain": "t_sidewalk" },
    { "rect": [3, 6, 9, 10], "terrain": "t_floor" }
  ],
  "boundaries": [{ "from": [2, 5], "to": [9, 5], "terrain": "t_brick_wall" }],
  "openings": [
    {
      "id": "entry",
      "from": [5, 5],
      "to": [5, 5],
      "axis": "ns",
      "connects": ["frontage", "workshop"],
      "terrain": "t_door_metal_c"
    }
  ],
  "fixtures": [{ "at": [8, 8], "terrain": "t_little_column" }],
  "spaces": [
    { "name": "frontage", "rect": [3, 0, 9, 5], "approach": [5, 4] },
    { "name": "workshop", "rect": [3, 6, 9, 10], "approach": [5, 7], "activities": [ "repair" ] }
  ],
  "access": [{ "id": "entry_walk", "mode": "pedestrian", "span": [4, 6], "space": "frontage", "opening": "entry" }],
  "routes": [{ "connects": ["frontage", "workshop"] }]
}
```

Coordinates are zero-based `[x, y]`, increasing to the right and down. Both rectangles
`[left, top, right, bottom]` and simple rectilinear `polygon` outlines exclude the right and
bottom edges. Line spans are inclusive. Terrain is applied in the order **base → areas →
boundaries → openings → fixtures**. Areas and boundaries can overlay earlier material in
their own layer, for example to add glazing over a wall. Fixtures can replace a boundary's
material with another barrier, but they cannot overwrite an opening or another fixture.

Space masks neither apply terrain nor enclose the space. Masks cannot overlap, but can include
obstacles such as columns or internal partitions. Each opening must replace a boundary across
its full span and have a clear approach on each in-bounds side, connected to the named space's
approach point. `ns` crosses a horizontal boundary and `ew` crosses a vertical one. The order
of `connects` does not matter. Use `null` for the unnamed exterior side; add `"at_map_edge": true`
when that side is off the map. Separate spaces may also share an open border without an opening.

Access spans are inclusive along the specified map `edge` (default `north`): use x for north
or south and y for east or west. When `opening` is supplied, pedestrian access must connect
the edge to that opening within the named approach space. Vehicular access requires a clear,
aligned strip of the declared width, including the passage and its first tile beyond.

Omit `opening` (or set it to `null`) when access leads directly into an open space:

```json
{
  "id": "parking_access",
  "edge": "north",
  "span": [1, 21],
  "mode": "shared",
  "space": "parking"
}
```

For pedestrian access, every tile in the edge span must reach the approach point within the
named space. For `vehicular` or `shared` access, the approach point must align with the span
and the full-width strip must be clear within the space from the map edge through the row
or column containing the approach point. No boundary or opening is needed.

Spans on the same edge may not overlap; use `shared` for both modes.
For distinct public, staff, or service approaches, give each opening and frontage
declaration its own ID and connect each to the appropriate spaces and routes.
Compilation writes declared spans to the existing
[overmap terrain access contract](../../docs/en/place-a-location-on-the-overmap.md#declare-designed-access-openings);
it does not request an overmap road. Use a separate route to require a connection such as
`parking` to `dining` through `front_walk`. A route checks only its endpoint spaces and any
optional intermediate spaces named in `through`. Other spaces need not be reachable. These
are geometric checks: a locked door can connect spaces geometrically, but that does not make
it unlockable or traversable. Vehicular access does not check maneuvering.

```sh
./map-editor architecture --draft --id architecture_workshop --plan out/site.plan.json > out/site.draft.json
./map-editor architecture --draft --id architecture_workshop --plan out/site.draft.json \
  --mapgen-output out/site.mapgen.json --validate-native --generated-map out/site.generated.json
```

`--draft` allows missing activities, physical requirements, stock, and primary rewards and
reports them in the summary. Remove it for final validation. Each assigned activity must
meet its ordinary and alternative physical requirements within that space. Working access
counts adjacent clear squares reachable from its approach. Generic terrain and furniture
can count through a matching role; specialized assets must match the activity. Variants
only count for roles they retain, and internal furniture never counts.

Use declared walls and controlled openings around animal, detention, and specimen
enclosures; specialized barriers count on the adjoining boundary, not just inside the
space. Provide one connected swimming area with a reachable approach. For camping, use
a complete lean-to or a tent arrangement with reachable floor and enclosing components;
an isolated groundsheet or tent component does not make a shelter.
Use the existing named routes and explicit working approaches for routes that need to be
documented and checked independently. Exported draft definitions are for review only.

The output contains the editable `plan` and the compiled terrain and furniture preview.
To revise a draft, edit `plan` and pass the draft back to `--plan`; the preview is recomputed.
Write the new result to a different file so shell redirection does not truncate the input.
`--plan` accepts only a construction plan or a previous architecture draft. It does not
import native mapgen, a source-map selection, or a generated map capture.

Use an unused `--id`, even for a reconstruction that will keep existing IDs in production.
`--mapgen-output` writes native terrain, mapgen, and a fixed special outside game data.
Neither the export nor validation registers or overwrites a location in the checkout.
Paths passed to `--mapgen-output` and `--generated-map` must not already exist.
Construction does not expose general native operations such as nested mapgen, vehicles,
fields, traps, or mission updates. Add those during
[native integration](../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
and preserve them when merging later exports.

With Docker and a [current native inspector](../../docs/en/game-inspect.md#run-the-inspector),
`--validate-native` checks registration and forced generation in temporary game data and
compares the terrain, furniture, and declared stairs against the draft at representative
seeds and rotations. It suppresses ambient map extras on the draft terrain in those samples
only. It does not sample natural placement. `--generated-map` requires native validation
and writes one sample to open in the [generated map viewer](#inspect-a-generated-map).

### Plan a multi-tile or multi-story location

Start with the building's functions, approximate dimensions, public and service approaches,
and which spaces belong on each level. Sketch the occupied overmap tiles before drawing walls.
Revise those choices as you test circulation and fit furnishings; the editor does not size or
pack rooms automatically.

Use `floors` instead of top-level `base` and geometry. Each floor has its own `z`, `base`,
and `tiles` list. A tile `[tx, ty]` owns the 24×24 squares starting at `[24*tx, 24*ty]` in the
same location-wide coordinate system on every level. Geometry can cross internal tile seams
but cannot cover unowned squares. Declare an occupied tile with `t_open_air` or paint roof
terrain explicitly when it is part of the design. Omitted tiles are not generated by this
location. Roofs without a navigable space need no stairs or routes.

```json
{
  "title": "Wide shop with an offset cellar",
  "location_function": "grocery",
  "difficulty": "low",
  "floors": [
    {
      "z": 0,
      "base": "t_floor",
      "tiles": [[0, 0], [1, 0]],
      "spaces": [{ "name": "shop", "rect": [0, 0, 48, 24], "approach": [21, 3], "activities": [ "retail", "food_retail" ] }]
    },
    {
      "z": -1,
      "base": "t_rock_floor",
      "tiles": [[1, 0]],
      "spaces": [{ "name": "cellar", "rect": [24, 0, 48, 24], "approach": [30, 17] }]
    }
  ],
  "stairs": [{
    "lower": [30, 18, -1],
    "upper": [30, 18, 0],
    "up": "t_stairs_up",
    "down": "t_stairs_down",
    "connects": ["cellar", "shop"]
  }],
  "routes": [{ "connects": ["shop", "cellar"] }],
  "access": [{
    "id": "shop_walk",
    "omt": [0, 0],
    "edge": "north",
    "span": [21, 27],
    "mode": "pedestrian",
    "space": "shop"
  }]
}
```

Stairs paint both endpoints. They need the same `[x, y]` on adjacent levels, appropriate
up/down terrain, and a reachable landing in each enclosing space. Do not duplicate the
endpoints as `fixtures`. The optional `connects` names the lower and upper spaces in that
order. Clear neighboring landing cells are reserved, along with the endpoints. Routes can
cross seams and stairs, but still only through their listed spaces. Space names are unique
throughout the location. A named route can use `[x, y, z]` for its origin; `[x, y]` means ground.

For frontage, `omt` is the ground overmap tile where the inclusive span starts. The first
offset must be on that tile; the end can extend onto neighboring tiles along the same edge.
The example emits `[21, 23]` on the west tile and `[0, 3]` on the east tile. Every part must
be on an exterior edge, not the seam between two owned ground tiles.

With explicit floors, the draft preview includes a `floors` list. Each entry has a square
`origin`, its occupied `tiles`, and terrain and furniture grids. A `null` terrain cell is a
hole, not an open-air tile. The compiler emits one fixed overmap special for the whole
location, a floor-wide recipe for each rectangular level, and individual recipes for
occupied tiles on irregular levels. No padding terrain is registered for holes. Inspect the
native capture in the generated map viewer, or browse the source floors after integration.

### Stage a multi-building draft

Keep one editable construction draft for the whole site. In the brief, record each
building's horizontal allocation on every occupied level and identify shared areas that
must not change during building passes. Lay out shared surfaces and frontage first.
Add the shells and name the entrance spaces on both sides of each opening before
partitioning the interiors. Keep those names, approaches, and compound routes stable
as you add rooms, stairs, furnishings, and population building by building.

For each building pass, use the [scope guard](#guard-a-scoped-revision) against the last
accepted draft. Compare the plan and per-floor preview before promoting a revision:
deleting a route or moving an exact item can leave the terrain and furniture grids
unchanged. Use an unrestricted pass for intentional site-wide changes.

### Guard a scoped revision

First run `architecture` on the plan, review the output, and keep the accepted
`architecture-draft` JSON as the baseline. Edit a separate candidate plan or copy of the
draft. Save a scope definition, for example `out/repair.scope.json` for a two-floor building:

```json
{
  "name": "Repair building",
  "regions": [
    { "z": 0, "rect": [3, 10, 20, 22] },
    { "z": 1, "polygon": [[3, 10], [20, 10], [20, 22], [3, 22]] }
  ],
  "protected": [[3, 10, 0]]
}
```

The editable area is the union of the regions, minus any `protected` cells. Use the
same location-wide coordinates and exclusive right and bottom edges as architectural
footprints. Regions must be on occupied tiles, and each protected `[x, y, z]` cell must
be inside a region. Scopes are not named spaces: they can cover multiple rooms, their
walls and thresholds, and unfinished space on several levels.

```sh
./map-editor architecture --draft --id architecture_yard --plan out/yard.edited.plan.json \
  --baseline out/yard.accepted.draft.json --scope out/repair.scope.json \
  > out/yard.checked.draft.json
```

Supply `--baseline` and `--scope` together. The guard compares both plans, including
the previous and proposed footprints of changed declarations, terrain, furniture, and
placements. Changing the chance of an encounter outside the scope is still a change.
Property-edge access and its openings are preserved. Changing an internal opening,
stair, or route requires its connected spaces and relevant thresholds or landings to
be in scope. Unchanged connections still have to work in the revised layout.

Violations identify the scope and the offending declaration and position where applicable.
A rejected revision does not emit a draft, write native outputs, or start native validation.
After review, promote the successful output to the next baseline. Scope metadata does not
appear in the draft or mapgen. Omit both options for intentional changes to occupied tiles,
the location title, property access, or other shared contracts.

### Furnish an approved architectural draft

Edit the draft's `plan`, or add these fields to the original plan. Keep the terrain and space
definitions unchanged. For example, add a workbench to the workshop in the preceding plan:

```json
{
  "routes": [{ "name": "customer", "origin": [5, 0], "spaces": ["frontage", "workshop"] }],
  "reserves": [[5, 6]],
  "arrangements": [
    {
      "name": "workbench and stool",
      "space": "workshop",
      "anchors": [[7, 7]],
      "rotation": 0,
      "parts": [
        { "asset": "f_workbench", "rect": [0, 0, 0, 1] },
        { "asset": "f_stool", "at": [0, -1] }
      ],
      "approaches": [{ "at": [-1, 0], "purpose": "Use the workbench", "route": "customer" }]
    }
  ]
}
```

An arrangement belongs to one named space and can be used without registering a template.
Each part specifies a single relative `at` or an **inclusive** relative `rect` for a line or block.
Rotation is clockwise (`0`, `90`, `180`, or `270`) and applies to the parts and their approaches,
not the absolute anchors. Each anchor repeats the whole arrangement. To move one instance,
change just its anchor and rerun `architecture` with the edited draft; the complete layout
is revalidated and the command emits updated furniture grids. Arrangements use the level of
their named space. Runs can cross tile seams without being split in the editable plan.

Furniture must have a valid host tile inside its space. It cannot overlap furniture, reserved
cells, architectural terrain fixtures, or openings. Route origins and working approaches are
absolute and anchor-relative respectively. A named route must reach the approach of every
listed space without leaving those spaces except to cross their declared openings. Working
approaches must be clear, cardinally adjacent to furniture in that instance, and reachable
via their named route. Even furniture the game allows characters to step on does not count
as clear floor.

Ordinary furniture compiles to the mapgen palette. For a toilet with water, use `f_toilet`
and `"native": { "kind": "toilet" }` on its part; optionally specify `amount` in charges.
For a stocked reinforced vending machine, use `f_vending_reinforced` and
`"native": { "kind": "vending", "reinforced": true, "item_group": "vending_medicine" }`.
The compiler emits one native operation per fixture tile instead of also painting static
furniture there. For unreinforced vending, the preview shows `f_vending_c`; the engine can
generate a damaged `f_vending_o` instead. Native validation checks the generated terrain,
furniture, clear ground, and toilet water. It does not simulate character interactions.

### Populate a furnished draft

Edit `plan.population` without changing the architecture or furnishings. For example, after
adding the workbench to the workshop, use:

```json
{
  "population": {
    "stock": [
      {
        "furnishing": "workbench and stool",
        "asset": "f_workbench",
        "item_group": "tools_common",
        "primary_reward": true,
        "each": false,
        "chance": 60,
        "repeat": 2
      }
    ],
    "items": [{ "item": "hammer", "at": [7, 7] }]
  }
}
```

- **Stock:** `each: true` (default) rolls on each matching furniture cell. `each: false`
  rolls once per arrangement instance per `repeat`, drawing a square from that instance's
  matching furniture. If the matching cells are not rectangular, provide an inclusive
  `target: [left, top, right, bottom]` relative to the anchor. It rotates and repeats with
  the arrangement, and every selected cell must belong to the requested asset. Stock
  requires an item surface (`PLACE_ITEM` or `FLAT_SURF`) and cannot claim a cell twice.
  The group must share a storage role with suitable furniture and, unless it is generic
  incidental stock or fixture contents, match a performed or supported space activity. Normal stock
  is eligible by default. Set `allow_restricted: true` on deliberately selected restricted
  stock (including native vending fixtures); the group must explicitly authorize the location
  function. Component, non-location, and internal groups are not independent stock.
  Mark the intended reward using `primary_reward: true` on stock or an exact item. Its
  activity and declared tier must match the space and difficulty. Group rewards can match a
  supported activity. Untiered groups cannot fill this requirement; other loot need not match
  the primary tier.
- **Terrain stock:** Add an entry under `population.terrain_stock` with a `space`, `item_group`,
  and absolute `at: [x, y]` or inclusive `rect: [left, top, right, bottom]` on that space's level.
  All cells must belong to the space, be free of furniture, and have compatible terrain
  that accepts items. `each: false` (default) rolls on the region once per `repeat`; `each: true`
  uses a separate roll for every cell. Chance, repeat, primary reward, and restricted selection
  use the same rules as furniture stock. Classified submerged tiles can hold underwater stock;
  the space still needs an approach supported by the construction tool.
- **Exact items:** `at` is an absolute square, not an arrangement-relative offset. Use `[x, y, z]`
  off the ground floor. Use it for
  a deliberate object on suitable terrain or furniture. It does not claim that square for
  stocking. An item that should move with a furnishing can instead use a stocking rule.
- **Encounters:** Supply one `monster` or `group`, a named `space`, and either an absolute
  `at` or an **inclusive** `rect`. Every candidate must be clear and passable inside the
  space. Doorways, declared reserves, space approaches, named route origins, and reserved
  exterior access are excluded. Add a reserve to keep a particular working position free of
  spawn candidates. Encounter regions cannot overlap. A group can declare an inclusive
  `population: [min, max]` (default `[1, 1]`). These are location-specific additions:
  ordinary background comes from overmap terrain and neighborhood, not the draft.
  Group encounters require a location function and difficulty. The group must support
  `encounter` use, the function's context and difficulty, and an activity of the
  target space unless the group is general-purpose. Restricted groups require an explicit
  association with that function. Functional occupants are not hostile encounters.

Each occupied OMT with qualifying roles for the function's `population_activities` or a
valid primary reward has one additional population allowance. Supporting activities alone
do not qualify an OMT. Authored encounters reserve their maximum from that allowance;
the function's default group can use the remainder on eligible native tiles across that OMT.
Explicit encounter exclusion zones apply to authored placements, not to automatic population.
The allowance is in pre-density spawn
requests. No extra roll is added for a second room in the same OMT. Refer to the preset
with `design difficulties` instead of copying its values into a plan.

Space-scoped stock must be in each room performing an activity. Location-scoped stock can
be shared across rooms and floors: put the group in a performing space or list the supplied
activity under `supports` in a storeroom. One item-group roll can supply one category and
can serve multiple activities legitimately sharing that category. Exact items do not count
toward mandatory stock. The design summary identifies the stock source or missing category.

Per-tile stock can cross seams. An encounter region or a random furniture or terrain stock
rectangle must stay inside one overmap tile. Use a smaller encounter or terrain region, or an
explicit stock `target` on the intended side of the seam. The editor will not split a random
roll into multiple rolls. Stock and encounter coordinates use the level of their named space.

Stock compiles to `place_items`: each repetition reruns the native chance with the game's item
spawn rate. The chosen group and category settings can yield zero or multiple items, and native
item placement can overflow from a full tile. Exact
`place_item` does not scale a 100% chance by the global item spawn rate. Localized `place_monster`
is used for a single explicitly selected monster. Group encounters compile to
[`place_monsters`](../../docs/en/control-monster-spawns.md#add-a-location-specific-population):
roll the percentage once, roll the number of individuals, then scale that count once by
the appropriate global density setting. Nested groups do not multiply the count.
These are initial spawn requests, not limits on where creatures may move in play.

Rerun `architecture` to resolve these operations against the current draft. The preview
retains the editable rules; it does not simulate random contents. Use a generated capture
to inspect actual items and deferred creature spawns.

### Read the construction summary

`architecture` emits a read-only `summary` beside the editable `plan`. It is recomputed
on each run, ignored when reopening a draft or baseline, and not written to native mapgen.
`location` covers all owned squares across all floors, `spaces` groups results by named
space with its elevation, and `unassigned` covers squares and placements outside those spaces.
`design` reports physical and stock coverage, missing requirements, primary and incidental
reward classifications, and the authored and automatic shares of each eligible OMT's
additional population.

- `squares` uses construction's clear-floor rules, not visual coverage or in-game
  maneuverability. Usable floor before furnishing is the sum of furnished and remaining
  clear squares. `reserved` counts unique reserved cells, including implicit reservations
  like openings and stair landings. `encounter_excluded_clear` counts clear cells in the
  union of reservations and protected access points, so the two counts are not additive.
  Working approaches show their route, purpose, position, and whether encounters exclude
  that position; an approach does not automatically reserve a cell.
- `population.exact_items` gives positions and authored percentages; `guaranteed` means
  a 100% exact-item declaration. `stock` and `terrain_stock` give the group, mode, number of
  resolved targets, and expected successful group rolls at the default rate:
  `targets × repeat × chance / 100`. Targets are matching cells for per-cell stock or
  matching arrangement instances or terrain regions for region stock. This is not an expected item
  quantity. Native fixture stock, such as vending, lists the group with a `null` roll
  expectation because its stocking behavior is delegated to mapgen.
- `background_population` indicates that ordinary population is determined at
  generation time, separately from authored encounters.
- `population.encounters` lists location-specific additions with candidate bounds,
  percentage, and any group range. For groups, the expected spawn request count at default
  density is `chance / 100 × (min + max) / 2`. Requests are not guaranteed placements:
  the summary does not expand nested groups, evaluate tile suitability or predict live
  creatures.

Legacy native recipes and generated captures lack this authoring information and are not
construction inputs. Use [native sampling with `--trace-groups`](../../docs/en/game-inspect.md#sample-across-seeds-and-rotations)
for observed population distributions, not to invent legacy room or arrangement totals.

## Preview limits and tests

The preview shows source orientation and uses representative alternatives for random
sprites, weighted symbols, and shared terrain and furniture placeholders. It marks nested generation and complex
placements rather than simulating them. Restricted cells show a reason in the inspector.
The connectivity check is a static approximation, not proof that a player can traverse
the location. Use [in-game validation](../../docs/en/add-a-building-layout.md#verify-the-result)
for actual placement, rotations, generated terrain and furniture, quest behavior, and final traversal checks.

After installing dependencies, run:

```sh
utilities/map-editor/.venv/bin/python -m pip install -e 'utilities/map-editor[test]'
utilities/map-editor/.venv/bin/python -m pytest utilities/map-editor/tests
npm --prefix utilities/map-editor/frontend run build
npm --prefix utilities/map-editor/frontend test
npm --prefix utilities/map-editor/frontend run test:browser
```

The Python tests use temporary files for writes and mock the model provider. The frontend
tests do not need the game runtime.
