# Cataclysm: Fault Lines visual map editor

The map editor is a local contributor tool. It reads the checkout's
[core JSON](../../data/json) and [Dusk artwork](../../gfx) directly. It does not build or run the
game or edit saves.

- **New locations and substantial redesigns:** Use [explicit construction](#explicit-construction)
  to author, revise, and export a plan. The CLI needs no server or generative AI provider.
- **Localized edits:** [Open and edit the source map](#edit-and-review).
- **Refurnishing an existing shell:** Edit furniture in place or use the optional
  [AI design conversation](#generate-or-redevelop-a-location) for supported locations.
- **Inspecting what the game generated:** Open a capture in the
  [generated map viewer](#inspect-a-generated-map).
- **Networks, terrain-dependent sites and branching locations** use
  [world plans](#world-plans) in that viewer or the offline CLI.

## Start and browse

Install Python 3.11+ and Node.js 22.12+ (with npm). From the repository root, run
`setup-search` once to download and verify the required local search model. Then start the editor.

```sh
./map-editor setup-search
./map-editor
```

The launcher installs dependencies in this utility's `.venv` and `frontend/node_modules`,
builds the frontend, and serves it at <http://127.0.0.1:8765>. Stop it with `Ctrl+C`.
Use `./map-editor serve --port 8766` if the default port is busy. Use **Open** to browse
and edit source maps on the canvas. The canvas tools need no AI provider credentials.
Run it only on a trusted workstation: the loopback server lets local clients edit this
checkout.

The editor and CLI renders use Dusk, matching the browser local map. Use
**More → View** to show a ghost floor or toggle visible layers.

Search maps by source filename, overmap terrain, nested mapgen ID, or update ID. For example:

| Location       | Map search or CLI ID         | Location browser |
| -------------- | ---------------------------- | ---------------- |
| Hub 01         | `robofachq_surface_entrance` | `hub_01`         |
| Refugee Center | `evac_center_11`             | `evac_center`    |
| Tacoma Commune | `ranch_camp_16`              | `ranch_camp`     |

The location browser shows resolvable floors and source boundaries. Ambiguous segments are
reported rather than guessed; place such segments manually by source key and cell offset.
Open **Overmap artwork** in the map browser to see a location assembled from Dusk's
overmap sprites. Choose a location and floor or procedural chunk. The preview uses the same
placement index as overmap artwork generation and shows the authored orientation. Review
procedural joins and placement variants in game.
Use **More → Updates** to compare a base map with supported operations from a selected
`update_mapgen`; for example, `tacoma_open_bar`. On a multi-tile map, inspect a cell in the
overmap tile you want to preview. This is an overlay, not a quest simulation or a change to
either source.

## Search tiles and designer assets

The editor and CLI require local BAAI/bge-small-en-v1.5 weights. Run
`./map-editor setup-search` again if the model is missing or its pinned revision changes.
Only setup downloads weights. Text searches combine LanceDB full-text and CPU vector results
offline. When a multiword query appears as a phrase in a matching asset's design
description, the editor reuses the query vector and requires all keywords for the
full-text part of hybrid ranking. Semantic matches remain eligible, followed by
partial keyword matches. Other queries keep the usual any-word search.
If inference fails, the search reports an error. Blank browsing and structured
filters skip inference.

For a physical fixture, the designer searches furniture and vehicle prototypes with
known footprints together. Use `kind: "fixture"` in `find_classified_assets` or `find_asset`,
or `layer: "fixture"` in `browse_tiles`. This is the default. Choose `furniture` or `vehicle`
explicitly to restrict a search. Use the returned native kind for inspection and copy
`next_after` unchanged to continue a classified search.

For example, searching for a hospital bed can return both a wheeled bed and ordinary
furniture. Place the wheeled prototype as [equipment](#native-arrangements-and-equipment)
using its pivot and footprint. The designer lists compatible prototypes in
`equipment_options`, separately from furniture and stock targets. Only roles
declared on the whole vehicle can satisfy room requirements.
Use `find_asset` with `kind: "vehicle"` to look up registered prototypes even when
the editor lacks a usable footprint. The manual tile picker remains limited to
terrain and furniture.

The first text search builds the index and can take tens of seconds. The index lives under
`$XDG_CACHE_HOME/cataclysm/map-editor` (default `~/.cache/cataclysm/map-editor`). Refreshing
the repository reuses matching catalog text, schema and model revisions. JSON definitions
remain authoritative for placement and stock compatibility.

## Preview with the engine

Open a saved JSON OMT or nested mapgen and choose **More → Engine preview**. The editor
asks the native inspector to generate that exact definition, including nested placements.
Change the seed or rotation and regenerate. Hover over a tile or use the arrow keys to
inspect terrain, furniture, item visibility, installed vehicle parts, damage, cargo
and generation sources. Switch **View** without rerolling the map. The default
view shows the uppermost exposed item and the exterior vehicle part. The near
view also shows the contents of adjacent-only containers. Sealed contents are
available in tile details. The structure view hides both item and vehicle sprites.
A gold marker indicates a stack or a missing item sprite. A block indicates a
missing vehicle sprite. The editor uses the engine's part and item selections
with the editor tileset renderer. Lighting, sight, mannequin overlays and exact
sprite fallback can differ from play. The palette's **Inspect registered tile** button reads
the engine's loaded terrain or furniture definition.

Build the inspector in the [Linux test environment](../../build-scripts/README.md)
before first use and after engine changes. Run the following from the repository root
with the Linux tests preset configured.

```sh
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh linux-tests --target cata_inspect
./map-editor list --search cabin_lake
./map-editor preview --id cabin_lake --seed 12345 --rotation 90 --trace
./map-editor preview --id service_reception_4x6 --seed 12345
```

Use a listing key for an ambiguous ID. The browser reuses a worker until content changes
or the editor closes. It loads bundled definitions and generates in temporary submaps
without creating a game, player or world. For an unpublished construction plan, add
`--preview-seed 12345` to [the architecture command](#explicit-construction). The worker parses
each compiled mapgen in memory for that request. It never registers the draft
as a new OMT. Draft slices use field context and run independently. They share
the registered content definitions with the editor's references.
Add `--generated-map out/preview.json` to save a world-free capture for the
generated viewer. If you also specify `--validate-native`, the saved capture
comes from full world-backed validation.

The preview uses local random rolls at turn zero. Standalone nested definitions start
on `t_floor`. Combined maps use their own internal neighbors and generate each OMT
separately with the requested seed. Other neighbors default to field. Supply external
neighbors before rotation with e.g. `--neighbors '{"north":"field","south":"lake_surface"}'`.
Use `--parameters` with a JSON object of string values to set special parameters.
Named helpers without a matching terrain use field context and report a warning.

Check warnings for omitted world effects such as NPC creation and tank contents.
World-dependent generators and unregistered variants can return errors. A seed here
does not replay the random sequence of a world. Use the [generated map viewer](#inspect-a-generated-map)
for actual overmap placement, world effects and cross-tile interactions.

## World plans

Use **World plans** in the generated map viewer for a site assembled from existing native
map generators. Choose a layout, edit its parameters, and select **Preview as Map A**.
Each preview uses one forced seed and rotation with the local Docker inspector. The
viewer offers downloads of the plan, draft special, and capture after the checks pass.
It opens the most densely mapped floor. Use the floor selector for entrances and other
levels or Map B for a second capture. Nothing is registered in the checkout or a save.

For a repeatable CLI workflow, search by name or purpose and save the chosen row's
`plan` object. The catalog lists legal options separately. These examples use a small
colony and one extra approach tile on each end of a road.

```sh
./map-editor world --search "ant colony"
./map-editor world --search "railroad crossing"
printf '%s\n' '{"kind":"world-plan","template":"Anthill","shared":{"size":1}}' > out/colony.plan.json
printf '%s\n' '{"kind":"world-plan","template":"railroad_level_crossing","extend":{"local_road":1}}' > out/crossing.plan.json
./map-editor architecture --id trial_colony --plan out/colony.plan.json \
  --validate-native --world-seed 12345 --generated-map out/colony.capture.json \
  --mapgen-output out/colony.special.json > out/colony.draft.json
```

The CLI accepts either the plan or the resulting `world-draft`. Use a fresh ID and
output paths outside game data. Without validation it compiles a draft only. For native
checks, [build the inspector](../../docs/en/game-inspect.md) first. The CLI samples all
allowed rotations of the first seed (default 12345) and an unrotated sample of each
additional `--world-seed`. Forced placement can put a land entrance under water.
Inspect the failure and try an appropriate seed. Add `--find-natural` to require a
separate placement match in up to four overmaps per seed. A miss is inconclusive
about other worlds.

- **Networks** expose straight approaches through `extend` (1–6 extra tiles at each
  applicable endpoint). List connection IDs in `require_existing` to require an existing
  network at placement. The generated check follows roads, water, tracks, ramps and
  station access through the owned footprint. It cannot establish where an external
  connection ends. A new connector may terminate in a stub.
- **Terrain layouts** preserve the source footprint, elevation, filters, native occupants
  and flags. Use `min_city_distance` to narrow the native placement range. Checks use
  the actual generated terrain, furniture, transitions and applicable items.
  The viewer records native spawns as observations. An empty roll can still pass the
  physical checks. The [inventory](location-coverage.csv) lists separate gameplay considerations. These are native
  variants for evaluation. Registering a second ID for a unique site could create a
  duplicate in a world.
- **Mutable layouts** let you fix a shared value within its original bounds and set
  positive integer `weights` by the phase and piece keys shown in the catalog. The game
  resolves joins, orientation, chunks and closure. Checks trace a continuous stream
  or a route from the surface to branching underground galleries or the deepest slime
  pools. A route into an adjoining basement alone cannot satisfy a colony check.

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
  records inside the view bounds are drawn. The vehicle overlay marks its origin.
  New captures can include per-cell `visual` data and `vehicles[].installed` part records
  with offsets relative to the vehicle pivot, HP, damage, broken state and cargo IDs.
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
`walkability`, `segments`, `vertical`, and `roads`.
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

Set `OPENAI_API_KEY` in the server environment before starting the editor. Optionally set
`MAP_EDITOR_OPENAI_MODEL` to override the default model (`gpt-6.3-astra`). Keep credentials in the environment.

## Generate or redevelop a location

Before changing the autonomous designer, read the
[location design experiment history](../../docs/en/location-design-history.md).
It records the approaches already tried, the evidence for retaining or retiring them,
and the difference between viewing a precedent and adapting its geometry.

### Develop a new location

In **Location designer**, choose **Develop a new location**, then select a function and difficulty
from the game catalog. For example, choose **equipment workshop** and **moderate**. The brief is
optional when you select a function. You can also describe the location and let the designer
infer a matching function. Expand **Site constraints and references** to specify a maximum
ground footprint, frontage, environmental notes, reference location IDs, or a content ID.

New designs default to **Location only**. Finish the layout, approaches, furnishings,
equipment, stock and required rewards without designing encounters, NPCs, faction
behavior or missions. Difficulty still sets the reward tier. Regional spawns and native
content remain in effect. To use the function's existing encounter rules, check
**Include site encounters** before selecting **Generate**. The draft keeps that choice
for revisions and reviews. Older drafts retain their original encounter behavior.

Before laying out rooms, check the catalog coverage for the selected difficulty. It identifies
required and optional activities that support a signature reward and shows which defining
activities have specialized encounter groups. During stocking, the designer can query
`encounter_options` by room, group ID or activity. The results show remaining allowance per
overmap tile and explain exclusions. The same eligibility rules apply when revising a draft.

For inference, the editor ranks IDs and purposes against the brief using local discovery.
It shows up to eight candidates and can search the full catalog again by ID, purpose or
context. Exact IDs take priority. If the local index is unavailable, the editor matches
words in IDs and purposes. The designer can leave the choice open with an explanation
when the brief is ambiguous or unsupported. Later planning uses the selected function.
See [location coverage](../../docs/en/location-design-coverage.md) for examples and limits.

After [configuring AI on the server](#configure-ai-on-the-server), selecting **Generate** sends
the request and relevant game-data summaries to OpenAI. The designer can also send rendered
images of game tiles, reference locations and the generated draft for visual review. Revisions use the
same provider. Keep sensitive information out of the brief.

The designer first decides what belongs on the whole property. By default it
contrasts the requested style with two other traditions, defines the style's
spatial principles and questions the conventional layout. It chooses one
architectural decision, develops one spatial program and draws one sketch.
The sketch and its rationale go straight to detailing. An independent reviewer
reads the detailed floors and any reserved fixtures before the designer accepts the architecture.
Each decision gets its own context and tools. Sketching uses a small neutral palette.
Detailing and architectural revisions get an unranked palette of building materials
from terrain roles, construction properties and the property's setting. Both palettes
include normal tiles with matching or general placement contexts.
Aliases stay out of the palettes. Whole-property furnishing includes all matching
fixtures, including details with no validation role. When working by area, the editor
narrows fixtures to roles required or supported by the active spaces' activities.
Short fixture lists favor the current setting, then general fixtures, then suitable
alternatives from other settings. Reward checks consider compatible stock surfaces in
any setting. Each text palette groups IDs by function and shows short descriptions
and mechanical hints. Inspect an ID for its full design description. The designer can
request a visual comparison of specific terrain or furniture IDs with `compare_tiles`.
The editor sends no automatic palette images.

The designer can search beyond the palette by name, material or use. Exact IDs come
first, followed by exact display names, hybrid relevance, design preferences and stable IDs.
Name matching ignores case and surrounding whitespace. The draft keeps
discovered IDs across decisions and resumes even when detailed search results expire.
Independent architectural reviewers receive neither palettes nor search history.
The editor starts a separate Pydantic AI conversation for each design decision. The designer
uses the same `medium` reasoning effort across stages, tool calls and retries.

To compare alternatives instead, start the editor with one of these commands.

- `CATACLYSM_SINGLE_SKETCH=0 ./map-editor serve` keeps the style work and
  proposes five organizing decisions. The designer shortlists three, makes a
  spatial program for each and draws each one independently. The sketches share
  the same instructions, tools, brief, property program, grammar and scale guidance.
- `CATACLYSM_DIRECT_SKETCHES=1 ./map-editor serve` goes directly from the
  property program to three independent sketches on the same ground parcels,
  skipping the style contrast, grammar, shortlist and per-sketch spatial programs.
  The comparison can request one redraw, which also goes straight to sketching.

The editor chooses the workflow when it accepts the property program. Saved
explorations retain their path on resume. All three workflows use the same
detailing, independent architectural review, furnishing and native checks.

Each decision's developer instructions separate the objective, design judgment,
constraints, available capabilities and submission checks. The editor selects
guidance for the current task, tools and permitted evidence. Parameter descriptions
live with the typed drawing operations. The brief, game data, images and current
design arrive separately. On supported models the editor marks reusable prefixes
for prompt caching.

Within one decision, Pydantic AI keeps the model's responses, tool calls and
matching results in order, including encrypted reasoning on supported models.
If the editor rejects a submission during construction, it returns the validation
error to the original tool call and continues that conversation. The designer can
correct siting or individual detail edits with `patch_detail`. The editor checks
the complete revised proposal before accepting it.

The editor can shorten older results and retire superseded previews while preserving
the call sequence. Tool results report the remaining lookup rounds and any saved
furnishing trials. Requests use `store: false`. A new decision or a resumed draft
starts a fresh conversation. Checkpoints retain permitted evidence and named trials
without saving encrypted reasoning.

Detailing and architectural revisions allow up to two rounds of lookups.
Whole-property furnishing and active room composition allow up to five.
Each round can batch up to twelve calls. Parallel tool calling stays enabled even
after the final lookup round. The editor restricts the allowed calls to submission
tools at that point and accepts only one submission at a time. All model requests
count toward the same run budget.
Furnishing sees the accepted floors and coordinate grids. Stocking sees the available
surfaces and can use `stock_options` to check compatible groups and rewards by room.
When enabled, site encounters also appear here. Authorized restricted supplies appear separately under
`restricted_groups_by_activity` even when they cannot be the primary reward.
Choose these explicitly with `allow_restricted`. Automatic stocking leaves them out.

New designs start with reference plans and furnished examples **off**. Under
**Site constraints and references**, select **Allow reference plans** to let the
designer look up existing building plans. You can supply up to three location IDs.
Plans show terrain alone unless you also select **Allow furnished examples**.
That option alone allows furniture groupings and observed footprints. Sources
that combine plans and furnishings require both options.

API clients can enable either option with `reference_policy` on `POST /api/generation`,
for example `"reference_policy": {"plans": true, "furnished_examples": false}`.
Supplying location IDs in `references` with no explicit `plans` setting enables
plans without changing the furnished example setting.
Exclusions such as “no references” or “no furnished examples” in the brief, site
notes or revisions still override these settings. Reusable components and scale
guidance are available independently by default.
Use `"components": false` or “no standard components” to disable reusable arrangements
and enclosures. Use `"scale_guidance": false` or “no scale guidance” to omit sizing advice.
The restrictions follow the draft through retries and resumes, including saved lookups.
The designer can still inspect game assets, its own plans and previews.

Ordinary locations can appear many times in one world. Judge whether their purpose, scale
and character remain clear with loose items hidden. Convey them through the setting,
construction, grouped furniture and equipment. Use item groups for varied supplies
and searchable rewards. Specific events belong in briefs that call for them.

For new drafts, describe the setting in the
brief or environmental notes. For example, specify a downtown storefront, a suburban
store with customer parking or a lakeside lot with no guaranteed road. The designer can
look up neighborhood profiles, forms, catalog variants and fixed specials. It records
owned ground OMTs, their placement eligibility, intended setback and orientation, and
required, preferred or compatible neighbors. Unspecified edges make no assumptions.

Author the main street approach on the north edge. Placement rotates the property
and its access openings together. A requested frontage takes precedence. For a fixed
placement that needs another orientation, give `primary_frontage` and explain the
`orientation_exception`. An isolated site can omit street access. Compare variants of
the same catalog family by preference, access spans and first wall depth. The depth
measures the first structural row in one authored preview. A profile preference
does not move a building or impose a uniform setback.

Construction checks the footprint, profile exclusions and planned pedestrian, vehicle
or shared approaches on the specified tile faces. Review sees a north-up diagram of
intended neighbors, strips of the actual property edge, distances to the first boundary
and on-site swimmable terrain. The approach report distinguishes walkability from
continuous surfacing. It follows clear tiles with the game's `ROAD` flag, including
sidewalks and many floors, within the named approach space. An unpaved entrance can
be intentional. These neighbors are assumptions. A declared entrance does
not create a road, and the temporary evaluation special does not guarantee the requested
surroundings. Verify those relationships during
[overmap integration](../../docs/en/place-a-location-on-the-overmap.md).

The **Property program** entry records the users and everyday use of the
site. Expand it to see the explicit requirements, how people and supplies
arrive, and any additional uses, spaces or structures the designer chose.
The designer considers what needs to be built into the architecture
separately from what can be furnished later. Both lists are optional.
The editor supplies the site scale, activity requirements and stock needs
before sketching. Optional activities only carry those needs if selected.
Specify exclusions or limits in the request.

One cell represents roughly a metre square. The designer budgets **interior
area** in tiles, including fixtures and excluding walls. Occupancy, furniture,
working space and circulation determine how much space is useful. A room can
share a clear aisle between several uses. A single stair tile on each level
needs space to land. Where activity data supplies typical areas for the setting,
the designer gets those ranges as guidance. A 16-tile bedroom could be irregular.
Its shape and usable widths still need to suit the bed and other furnishings.
There is no area score or minimum room size.

During property and spatial programming, `site_scale.optional_components` shows
setting-specific and universal details alongside furniture arrangements for permitted
activities. Before each sketch the editor searches locally across settings for each
proposed area, using its name, intent and relationships. It groups up to three
arrangements and two details per area in `optional_components.by_area`. It reserves
one place across both kinds for a direct activity match when available. Shortlists
can be shorter when only a few results fit. If hybrid search
is unavailable, the sketch gets the broader planning examples. The editor derives
the dimensions, contents, capacity and approaches from the same layouts used for
placement. The designer checks a routine enclosure's purpose, footprint and entrance
against available details before drawing walls. It can reuse a matching detail
or draw its own when a different spatial relationship works better. Furniture arrangements
provide sizing guidance until detailing. Sketching requires no library lookups.

For example, `compact_half_bath` has a 4×4 exterior and a 2×2 interior. The toilet
and sink leave two open tiles by the door. The `dining_banquette` seats four
in a 2×3 furniture group. Its 2×4 stamp includes an open row at the south end.
An approach marked `S x1` needs a clear tile just outside that edge at local
x = 1, counting from zero at the northwest corner. The designer can rotate or
mirror the whole component, including its approach.

In the default workflow the designer contrasts two other architectural traditions on the same
program and site. The grammar describes spatial qualities that make the
requested style recognizable. It leaves room arrangements, circulation
and building form open to interpretation within the request. The architect
sees the program and grammar without the contrasting examples. The defining
decision describes how the organization affects the building. Its spatial
program names indoor and outdoor areas, their uses, capacity, equipment and
important relationships. It covers the required activities while leaving the
architect free to combine, split or change areas. Each drawing call sketches
masses, approaches, circulation and spatial divisions at game scale in the
[drawing workspace](server/drawing_workspace.py) using neutral terrain.
The editor checks that each sketched detail fits before accepting the sketch.
The working drawing expands provisional passages into editable doors and
includes the detail's fixture reservations. The architect can explain a spatial
tradeoff or a planned connection between levels in `case_for`.

In either three-sketch workflow the editor checks for identical geometry under
translation, reflection and rotation. Only the comparison sees all drawings.
It checks rendered proposals and measured spatial relationships against the
shared brief, property program and any available grammar and spatial programs.
It can request one redraw for overlap. Only the replacement gets a new spatial
program in the shortlist workflow. The comparison never sees `case_for`.

Detailing receives the working sketch, its rendered floors, the architect's
rationale, any comparison reading and selection reason, space requirements
and the full building material palette. The designer edits the existing
elements, supplies siting for the same ground parcels and briefly assesses
the developed plan. The editor builds the architectural brief from that
submission, the program, the current decision and the resulting geometry.

During detailing or a subsequent architectural revision, the designer can
use `reconsider` to replace the decision alongside the edits that realize it.
The editor checks the geometry and siting before updating the brief.
The timeline preserves the original choice and any changes of direction.
Acceptance keeps the exact inspected drawing.

Street access and exterior ground stay at `z=0`. Each owned overmap tile
provides 24×24 cells. Sketching and detailing can connect landings with
paired stairs at the same coordinates on successive whole levels. The editor
offers no whole-plan replacement after selection. An optional `floors` list declares
the desired levels, tiles and bases. Existing elements stay with their
elevation. New levels start empty and receive edits in the same submission.

Each floor has owned OMTs, a base terrain and an ordered list of named
elements. Coordinates continue across OMT seams. Both ends of a rectangle
are inclusive. Later surfaces can replace earlier surfaces. If a stroke
would erase a wall or seal an opening, the editor reports the conflicting
element IDs and cell. Adjust the elements or use `opening` for a deliberate
cut. Adjoining shells can still share a wall.

- `shell` draws a perimeter and its floor in one operation. Use an inclusive
  `rect` at least 3×3 cells or give successive wall tile
  coordinates in `vertices`, turning horizontally or vertically at each
  corner. The last edge closes automatically. The editor places the wall
  on the perimeter and fills the enclosed floor, leaving recesses untouched.
  The default materials are `t_wall` and `t_floor`. Existing `block` and
  `polygon` elements work the same way.
- `wall` draws a single straight line using `span: [x,y,right,bottom]`.
- `surface` paints an `asset` over points, lines or rectangles in `cells`.
  The earlier `paint` operation remains available.
- `opening` cuts a passage, door or window into existing wall tiles.
  Use `cells` for absolute placement. To move with a wall, give its
  ID in `of`. Include the `side` when targeting a shell. This also works
  with the earlier `on_wall` operation. A linked opening defaults to one
  centered `t_floor` tile. Set `width` to extend the opening
  and `offset` to count from the west or north end, starting at zero.
  Every cell in the span needs backing.
- `zone` marks an intended use with an `id` at one point in `at`. It paints
  nothing. Several zones can share a region and any region can stay unnamed.
- `finish` takes a floor `asset` and one interior floor cell in `at`.
  It traces the enclosure as drawn so far. Doors, walls and windows
  stop the fill. Use `paint` for open zones. Both `finish` and `on_wall`
  are floor operations outside groups.
- Declare `stairs` once on the lower floor. The editor places the up stair at
  `[x,y]` on that floor and the down stair at the same coordinates on
  `z+1`. Provide clear floor at both ends. A second flight needs its own
  cells. Sketches use the default pair. Detailing can choose the two
  materials with `up` and `down` on the same operation.
- A group defines local elements. `transform` places, mirrors or repeats
  them. Shapes can use offsets from a corner of an earlier element.
- `guide` defines a point, line or region with an inclusive `rect`. It
  provides an anchor without painting any tiles.

Each coordinate in an element's `vertices`, `rect`, `span`, `cells` or `at` can
be a number or a reference to an earlier element's bounds. For example,
`{"of":"a","edge":"east","offset":1}` is one tile east of `a`. Use
`west`, `center_x` and `east` for x, or `north`, `center_y` and `south`
for y. Centers round down. Omit `offset` for exact alignment. Specify
`z` to reference a floor listed earlier. Group references stay local.
Referencing two different elements lets a span resize as either moves.

To position a whole shape drawn in local integer coordinates, use
`relative_to` and `corner`, or `attach`. For example,
`"attach":{"to":"a","side":"east","align":"center","gap":-1}` places the
shape against the east side of `a` with a shared boundary. A zero gap
puts the bounds on consecutive tiles. Positive gaps leave that many
clear tiles. Alignment can be `start`, `center` or `end`. An optional
`offset` shifts the shape along the side, positive east or south.

All geometric links are optional. Absolute coordinates work throughout.
The editor resolves any references actually used in the drawing on each
revision. The architect judges how the result expresses the decision.

An edit can use `adjust` on an existing element in place of a replacement.
`{"id":"partition","adjust":{"move":[-1,0]}}` moves a partition one tile
west along with any openings that reference it. `adjust.offset` slides an
opening along its wall. `adjust.edges` changes the bounds of a rectangular
shell, wall or guide in west, north, east and south order. Positive values
expand outward and negative values shrink. `wall` and `floor` change shell
materials. `{"id":"partition","restore":true}` restores that one element
from the preceding revision on the same floor.

The [spatial observations](server/spatial_observations.py) come from the
combined terrain and furniture. Sketch comparison gets a short survey for
each option. A zone records intent separately from the measured region
containing it. Explicit rough passages count as provisional thresholds.
In the detailed plan a bare floor gap joins the continuous space, just
as it does when tracing an enclosed room for registration.

Detailing, architectural review, furnishing and registration see region
positions, areas, shared walls, direct connections, exterior exposure,
usable space and approaches. Routes use cardinal steps through clear
cells, ordinary operable doors and paired stairs. Native flags and the
corresponding open and closed tiles distinguish glazed doors from windows.
Locked and unverified openings are reported separately. Edge distances end at the owned land.
Continuous surfacing uses the terrain's `ROAD` flag. The editor makes no
claim about a future street connection or vehicle maneuverability.

During detailing, revision, furnishing and registration, `inspect_drawing`
accepts `[x,y,z]`, region IDs and drawing element IDs in `at`, `to` and
`avoid`. Qualify a repeated ID with its floor, such as `-1:hall`.
Use a transform's ID to address its placed copies. A shell containing
several rooms reports the intersecting regions. A zone targets one cell.

Use `at` for detail, `radius` for a local grid, `to` to trace a route and
`avoid` to block targets temporarily. Supply `width` to check whether a
square of that side can move along a route on one level. Omitting the start
of a route uses all ground edges. The editor reports unavoidable intermediate regions
and crossings along the route. During drawing and furnishing a `preview`
can also measure tentative edits or furniture additions without saving.
The next revision and the furnished drawing include a summary of changes.
Final review uses connections between the actual registered spaces.

After sketching the architect can also place furniture arrangements, search
the full catalog with `find_arrangements` for precise rows and fixtures, or
render an individual result with `view_component`. Use `kind` to request
furniture stamps or architectural details. Filter by activity, minimum
capacity or `fits` with a maximum width and height in either orientation.
The catalog comes from
[verified nested layouts](../../docs/en/add-a-building-layout.md#declare-a-reuse-contract).
No component is mandatory.

- A detail such as
  `{"op":"detail","id":"wc","layout":"compact_half_bath","at":[8,4],"entrance":"west"}`
  uses the northwest **outer** corner after rotation. Its 4×4 footprint contains
  2×2 usable tiles. Align existing walls on the same cells to keep their materials.
  During detailing, optional `wall`, `floor` and `door` select finishes. Use `mirror` before rotation
  and `repeat` to place a row with shared walls. A stairwell requires the next level.
- In the working drawing a detail expands into ordinary named blocks, doors, linked
  fixture reservations and any stair pair. Move the block to move its contents,
  or edit the individual elements. Use `op: fixture` for a single reservation
  and `op: arrangement` to reserve a stamp with a movable guide.
- To test fit without committing, add `fit` to `inspect_drawing`, optionally
  alongside provisional edits in `preview`. For example,
  `{"fit":{"floors":[{"z":0,"arrangements":[{"layout":"dining_banquette","at":[6,8]}]}]}}`
  measures the occupied space, clear floor, door faces and landings. The architect
  can also use original furniture paint in a fit check.

Ordinary walls occupy one tile of depth. Adjoining buildings share the
same wall cells. Insulation, linings and finishes are implicit. The editor
checks each floor after combining the strokes. A solid wall run covering
at least 2×3 or 3×2 tiles blocks acceptance. The designer receives the
floor and inclusive bounds for correction. Isolated 2×2 posts and natural
bedrock are exempt.

Where a structure needs physical depth to function, the designer can
declare a `wall_exceptions` entry with the exact `z`, inclusive `rect` and
a `reason`. Each entry must match a current span. A revision can replace
the list, and the designer must inspect the revision before acceptance.
The timeline records the locations and reasons for accepted exceptions.

The editor saves each revision, renders all floors and reports framing,
landing and access issues. An independent reviewer sees the first detailed
plan alongside the request, program, grammar, decision, brief, stair pairs
and structural observations. The reviewer checks the intent against the
actual building, with no prior conversation or lookup tools. A critique
is optional and should identify a concrete consequence.

The architect can accept the plan or refine it further. Each edit returns
to the architect for inspection with prior findings and responses. One
optional `review_request` can ask for an independent opinion on a new
question raised by a visible change. A short assessment is enough for
acceptance. If the architect supplies additional style or decision
evidence, the editor checks the cited elements and records the evidence.

The furnishing decision adds to the accepted drawing using the same brief.
An addition such as
`{"asset":"f_table","cells":[[4,6,5,6],[9,8]]}` paints three cells.
Each floor can combine `paint` with `arrangements`. Place a stamp at the
northwest corner of its transformed footprint. Mirror before a clockwise
`turn` in degrees and repeat with `repeat` and a `stride` of `[dx,dy]`.
Reserved fixtures appear automatically. Use `omit` with absolute coordinates
to remove individual reserved or stamped cells before applying replacement
paint. The draft keeps the architecture alongside the combined result.
Subsequent changes to the library leave the accepted drawing intact.

The furnishing agent can save up to four alternatives during a decision.
It can name a preview with `save_as` in `inspect_drawing`, then use `trial`
to inspect routes or replace individual floors in a new alternative.
`view_furnishing` renders the proposed tiles on one floor or in a crop.
For active room edits, `check_area` can save a proposal and `preview_area`
can show a generated sample of it. A paused decision keeps its alternatives.
The agent can submit the checked additions by name with `select_furnishing`.
The editor validates the selection again before changing the draft.

Registration names spaces and declares property access explicitly. For a whole
room marked `registerable` in the furnished survey or a page of `inspect_drawing`,
use `{"region":"R3","name":"Hallway"}`. Reuse a clear architectural zone name
when available. Access, routes and repairs refer to that name. Assign any
applicable `activities` and `supports` from the design. A room can serve several
activities. Furniture does not determine purpose and intent markers do not
divide a room.

The editor traces the room, selects a clear approach and assigns its fixtures.
A manual label can instead supply an interior `approach` to trace from. Walls,
doors and windows stop the trace. Furniture and flooring changes do not.
Use rectangles or polygons with explicit approaches for exteriors, unsupported
outlines and deliberate subdivisions. Rectangles exclude the right and bottom
edges. Never register both a whole room and its subdivisions. IDs refer to the
original furnished cells. If a paint correction changes the footprint, patch the
affected record with a manual label or explicit geometry.

The designer also specifies mechanical details such as controlled openings,
parking rows, drainage, equipment and verified nested layouts. The editor
carries forward drawn stairs and derives surfaces, boundaries, ordinary doors
and editable furniture arrangements from the drawing. It then validates the
resulting [construction plan](#explicit-construction).
An occupied one-cell reach-in can be named at the fixture or left for the
editor to label. The approach is its single operable interior door. The
opposite room must have a clear, connected approach. Ordinary doorways
still require clear floor on both sides.
An annotation can correct a mechanical conflict by replacing or deleting a
numbered stroke or appending a new one. A rejected annotation can be patched
without redrawing the property. Indices refer to the original records before
deletions. When a fault has a known position, the editor can send just the
nearby records on that floor. A failed stock placement can be corrected
from the affected room's declarations. The editor applies patches to the
complete submission and restores wider context on repeated failures.
For obstructed doors the editor identifies blocking furniture,
the source stroke and any previous correction. It can suggest individual
cell moves that restore local access. The designer chooses the repair,
which goes through the usual construction checks. Once accepted, the plan
owns all subsequent edits.

The designer assigns required and relevant optional activities to the actual
spaces. The `supports` field identifies stock for activities performed elsewhere.
Stocking follows immediately unless Construction identifies unmet physical
requirements. Only those spaces enter furnishing. Earlier drafts with a saved
functional program or architectural studies continue through their original stages.

For an unfinished area the editor crops the preview to the active rooms
and their immediate perimeter. Within the area use `retain` for successful spaces, `shifts` to
reposition groups and `remove` to clear named arrangements. Construction
checks the result on a copy.
The designer can draw a whole room, add groups, paint ground and place specific
items or compatible item groups alongside their fixtures. `check_area` tests a
proposal against construction before submission. `preview_area` renders a
space or a complete area proposal on a copy using seed 11 or 29. Each accepted area becomes a
checkpoint. Later population edits can preserve its stock.

With both reference options enabled, the designer can request `room_example`
for an unfinished area. The native preview
worker samples up to 80 related OMT segments
and seed combinations per location function, including nested placements.
It caches distinct furnished rooms and partial views in memory until content
changes or the entry expires. Fixture overlap, repeated runs, intended use,
dimensions and openings help choose an example for a defining use. The search
distinguishes outdoor surfaces from indoor flooring. A different use in the
same batch can receive a second visual reference. When available the designer
sees a rendered crop, furniture grid, source, nested provenance and sampled
contents. A failed preview leaves the ordinary drawing and discovery tools
available.

The selected furniture grid and source request travel with the current decision.
A `borrow` entry takes a zero-based crop [left, top, right exclusive, bottom
exclusive] from the grid, optional letter substitutions (`.` removes a fixture),
a mirror or clockwise turn and a local destination. Construction saves ordinary
editable arrangements. Walls, vehicles and sampled contents stay with the
reference. The designer supplies any desired stock explicitly.

With both reference options and components enabled, the designer can use
`discover_settings` to explore up to four short concepts,
activities or asset IDs together. The editor indexes the current game assets and
nested layouts on demand. It returns the leading station drawing separately
from name and role matches, an example room or crop where available, observed
footprints and compatible stock observed on the fixtures in related maps.
Check placement restrictions before using a match. `compare_tiles` with
`show_runs` also previews connected pairs of furniture. `compare_props` renders up
to three native samples together. It accepts exact items, item groups on optional
furniture, verified nested layouts and vehicles with a specified condition.
A hidden item or empty roll can leave a surface looking bare.

During furnishing, `fixture_options` finds game assets by activity, including stock
surfaces and plants. When components are enabled, the designer can request small diagrams
of relevant [nested layouts](../../docs/en/add-a-building-layout.md#catalog-a-layout)
with `station_options`. The shortlist uses the brief, setting and installed furniture.
With furnished examples enabled, companion groups can serve a shared space
without changing its activity contract.
They must match the setting and use fixtures seen together in a single related
map preview. Co-occurrence provides evidence for the choice of objects only.
The area workspace includes a one-cell margin of actual walls, glazing, openings
and adjoining spaces. Row and column two start local drawing coordinates at (0, 0).
Passable furniture still occupies visual space. The editor distinguishes protected
floor and working approaches from available floor.

The `station_options` tool gives up to two independent placements as local x, y,
clockwise degrees and the side with the most open contacts. The editor checks all
four turns and ranks positions by nearby openings, corner contacts, observed wall
backing and exposed sides. A transparent gap may share a reserved path. Combining
options still requires a construction check. The designer chooses the position and
working side and can move existing groups with `shifts`.
`find_arrangements` searches by activity, description, tags, capacity name or furniture
ID. A station can borrow a result marked `stamp`, for example
`{"name":"owners","layout":"double_bed_tables","at":[0,0]}`, or adapt its rows and
legend. Dots leave the underlying space untouched. Turn, mirror and repeat work on
either form. The editor saves the expanded drawing so subsequent library changes
cannot move accepted furniture. A furnishing correction can also add a station
as an overlay while preserving existing stock. Construction checks fit and access.
The stocking pass handles additional supplies and any enabled site encounters.

With furnished examples enabled, the designer can look up furniture footprints
and small groups in related authored maps. The editor counts edge-connected runs
of the same furniture ID in static map
previews, combining rotations. For example, a 1×2 ordinary bed represents a single
and a 2×2 bed represents a double. The designer can use the example rows and legend
directly, or adapt them to the occupants and the setting. Repeated parallel runs on
a common surface also supply examples of spacing. Counts describe the sampled
maps. Adjacent objects may merge into one run, and random placements can differ.
Construction still checks required working access, entrances and routes.

`study_rooms` retrieves whole enclosed rooms and labeled crops from larger areas
by map keywords and fixture IDs. The designer can also request fixture groups
and companions by their game-defined roles.
These examples show relationships across open floor as well as touching groups.
The editor estimates wall affinity from connected groups in related previews.
It uses a small set of common wall fixtures from the broader survey when fewer
than ten examples are available.

The optional `check_area` tool projects an area submission through Construction
without changing the draft. The designer can inspect the resulting room and any
missing requirements. Spacing observations identify fixtures away from their
usual backing and diagonal contacts between separate groups across two clear
cells. They also appear before editing and during scene development. They are
advisory. A deliberate island or a tight seating cluster may make sense.

After stocking, the editor validates the assembled property and sends the generated
sample to review. A user request or review finding can open a targeted edit to move
fixture groups with their stock, revise grounds or equipment, or add specific details.
Saved drafts retain the stage identifier `storytelling` for these edits. They share
the same correction limit as other changes.

For up to three primary stock positions and four property accesses, the
editor traces a shortest clear cardinal walk into pickup range. It tries again with
the first crossed opening blocked to reveal detours and shared thresholds. These paths
prefer unlocked routes. If a walk requires unlocking doors, the editor reports its
length separately. Neither route traces nor room approach distances simulate combat
or visibility.

The reviewer evaluates the generated floors directly against the brief, setting
and difficulty. The first capture supplies the floor images. The `review_samples` report
combines all native validation captures, with concentrations, counts and sample frequency for
each room. It separates signature rewards, specialist equipment, supplies and clutter. A reward
target includes its matching item sightings and any modeled approach. Review comparisons use
the original and revised summaries.

The report lists the samples available for each kind of evidence. Authored encounter settings
describe intent. Stored spawns describe the generated requests and carry group attribution where
the capture supplies it. Content-only validation does not simulate regional populations or live
encounters. Missing coverage stays distinct from samples with zero observations.

During the ordinary site review, the editor flags operational fixtures with no
clear working position reachable beside them. It checks individual appliances
separately. One usable position is enough for a continuous workbench or a machine
with a known footprint. This check covers access on foot. It cannot establish
which side a machine faces or whether a blockage is intentional.

The reviewer gets each warning in text. When time and tokens permit, the same
request includes up to two room details alongside the full floors. Rooms with
the most blocked fixtures take priority. A room detail can mark stock, deferred spawns and
vehicles in the first capture. One remaining slot can show a reward target or a busy
operational room without warnings. Missing details do not stop review.
After changing game data directly, [check the affected areas again](../../docs/en/place-a-location-on-the-overmap.md#check-manual-edits-after-export).

Warnings alone never block export or start a repair. The reviewer can accept
the result without findings. The draft retains the last four
detailed reviews and a revision history for diagnosis.

- A blocking finding identifies an unmet explicit requirement. The designer must
  address it and validate the result. The editor limits repeated corrections and
  reports unresolved blockers for resumption.
- A significant finding identifies a material improvement to a valid location.
  The editor keeps the validated plan and native capture while the designer tries
  one focused change in a specified region. The designer sees a local map and
  indexed records, and Construction checks the resulting change against both the
  region and any user scope. Missing or invalid regions become limitations.
  A rejected submission, failed native
  validation or exhausted run budget ends the experiment. The reviewer compares
  the validated candidate with the original and keeps the original on a tie or
  regression. Furnishing trials show shuffled A and B views with matching
  sampled contents and omit the proposed rationale. The editor restores the matching capture without rerolling it.
- A limitation records a tradeoff or minor weakness without reopening the design.

Accepted previews appear in the existing map viewer as work progresses. Use the floor selector,
**Mapped spaces**, the room overlay, and the cell inspector to review activities, access,
furniture, and placement markers. Choose a space or select an area before requesting a local
change. With no selection, use **Map focus** to make the request about the whole site or the
open floor. A change to the automatic population allocation may require selecting the full
affected overmap tile, even when the encounter itself fits inside a smaller selection.
Use **Back to current map** to revise after looking at an older checkpoint. Construction changes
go through the conversation. To edit the plan by hand, export it and use the
[manual construction commands](#construct-and-revise-an-architectural-draft).

**Stop** keeps accepted work. **Resume** continues at the incomplete stage with its recent
discovery results and validation feedback. If a run reaches a limit, resume from the checkpoint
with a fresh allowance. Repeated failures at the same check can also stop a run. The activity panel identifies
the stage and usage. Drafts store model time, lookups, and recent validation failures by stage
alongside conversations and map checkpoints in the checkout's ignored `out/location-drafts`
directory. Find saved drafts under **Designs**.

| Ground overmap tiles | Model calls | Budget tokens |       Time |
| -------------------- | ----------: | ------------: | ---------: |
| 1–3                  |          72 |       400,000 | 15 minutes |
| 4 or more            |          72 |       700,000 | 20 minutes |

New construction uses **Maximum ground overmap tiles** for its initial estimate.
With no maximum it starts at the smaller allowance. The first accepted sketch sets
the final tier using its ground parcels. Upper
floors and basements do not count. Usage carries forward when the tier changes.
Explicit limits supplied at start or resume take precedence.

The construction budget counts each ordinary input and output token once. It weights
reported cache reads at 0.05 and writes at 1.25, following Astra's default
[prompt cache rates](https://developers.openai.com/api/docs/guides/prompt-caching).
Before a request the editor reserves the full estimated input and allowed output.
It replaces that reservation with weighted usage when the provider reports it.
Unreported requests keep their reservation.

The draft's `stage_usage` reports raw input and output tokens, `cached_input_tokens`
and `cache_write_tokens` when available, and `peak_input_tokens` for the largest single
request in each stage. Both cache counts are part of input. The
`estimated_input_by_component` breakdown apportions reported input across
instructions, context fields, tool schemas, lookup results, replayed responses,
images and request overhead. It uses encoded text sizes, image dimensions and
the reported output size of prior responses. These shares are
estimates and count repeated context each time the editor sends it.

After native validation, **Inspect native map** opens the captured generation in the
[generated-map viewer](#inspect-a-generated-map). **Export validated bundle** downloads the
construction plan, native development definitions, capture, and validation evidence.
Autonomous construction checks static registration against the installed JSON
and temporary draft files. The [Linux game inspector](../../docs/en/game-inspect.md#run-the-inspector)
then generates scratch maps at seeds 11 and 29 and checks the other three
cardinal rotations at seed 11. The retained seed 11 capture identifies its
runtime as `content-only`. Review separates exposed items from inventory,
and installed parts from visible vehicle damage. These checks never initialize
a game. Forced overmap placement, world effects, NPCs and play remain separate
production checks. The explicit CLI option `--validate-native` still runs the
full world-backed inspector. The editor uses the
existing inspector and never starts a build. Visual review requires a built editor frontend,
working tileset, and [Playwright Chromium](#cli-and-screenshots). If rendering fails, the
draft reports the problem and keeps the accepted plan. **Resume** retries visual review after
the dependency is fixed. You can export the editable plan while validation or review is incomplete.
A change to game data or compiler output requires revalidation before
exporting the native bundle. Use [production integration](../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
to register a production location, including family membership and placement rules.

### Run independent design briefs in a batch

`./map-editor design-batch --manifest out/briefs.json --output out/design-batch` runs
the usual designer stages and writes a ready evaluation ZIP per completed job. Each job
uses the same start options as the editor, including `provider_consent` for model calls.

```json
[
  {
    "id": "records_annex",
    "start": {
      "brief": "Develop a small municipal archive with public records intake and staff shelving.",
      "difficulty": "low",
      "provider_consent": true
    }
  }
]
```

Use `draft_id` in place of `start` to track a previously saved construction draft.
Rerun the same command and output directory to resume interrupted jobs. Successful
exports are reused. Paused drafts that need author decisions remain available in the
editor. Use `--retry-failed` to retry failed sessions. A changed brief needs a new job ID
or output directory. Avoid running the same draft in the editor and batch at the same time.
The queue runs one draft at a time. Its `summary.json` reports draft IDs, stages, blockers,
model calls and tokens, rejections, and elapsed time. Production validation remains
a separate step for ready exports.

### Check gameplay before applying a location

Review the designer's blocking findings and recommendations in the timeline. A failed
preview preflight pauses generation. Restore the inspector and resume the saved draft.
The preview worker retries a lost connection once. Correct content errors in the draft.
The review export includes `validation.json` and `review-samples.json`.

For construction access spans, the default is local to the selected overmap tile.
The starting offset must be 0–23. With `"span_space": "property"`, measure along
the edge from the property origin. On the north edge of tile `[1,1]`, the property
span `[34,36]` means the local span `[10,12]`.

[Prepare a production patch](../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
and build the inspector and [native gameplay runner](../../docs/en/headless-playtest.md).
Use current builds. Playcheck reuses them and never starts a build.
Write a JSON batch with prepared paths relative to the batch file. For example, a
site with a single inspection objective might use this batch.

```json
[
  {
    "prepared": "prepared.json",
    "cases": [
      {
        "features": ["quest"],
        "route": {
          "seed": 12345,
          "start": [680, 511, 0],
          "via": [{ "anchor": "implant_recorder" }]
        }
      }
    ]
  }
]
```

```sh
./map-editor playcheck --batch out/jobs.json --output out/checks
./map-editor playcheck --batch out/jobs.json --output out/checks --final
```

Every site gets isolated production validation. Set `find_naturally` on the job for
an additional bounded placement search. Leave `cases` empty for a site without
gameplay dependencies. Check the prepared `required_checks` and add any omitted
dependencies through the production config's `brief_features`. Validation also scans
generated terrain for interactions added by palettes or nested mapgens.
Check the validated `required_checks` for additions. Custom interactions and
variants missing from the samples may require explicit declarations.

- Use `route` for a walk from an absolute map square through ordered stops and back.
  The planner uses the first natural match, ordinary doors and aligned stairs.
  Stops can specify `{"at":[x,y,z]}`, a reader with `"unlock":[doorX,doorY,z]`,
  or an anchor to approach and inspect. The route cannot adapt to a blocked square.
- For other checks put a version 1 playtest recipe in `scenario` instead of `route`.
  Include the actual site origin and rotated segments. Use `lock` or `gate` for a
  door transition, `stairs` for a change of level, `quest` for objective fixtures
  and retrieval, `encounters` for active monsters and `vehicle` for movement while
  driving. Active counts include nearby monsters regardless of spawn source.
- `ui`, `terminal` and custom `interaction` cases run in the browser. Select
  `"backend":"browser"` to send another case directly there. Use `--final` to replay
  native cases in the browser before applying. Every required feature needs a passing
  browser observation for application.
  Browser checks use a private candidate package, capture screenshots and can reuse
  an identical starting snapshot. Review the screenshots for presentation and prompt
  text. The browser checks effects and cannot assert native input contexts.

Read `summary.json` for blocked sites and timings. Each site has a `validated.json`
and, after generation succeeds, `evidence.json` with scenarios and observations.
Rerun the same command after correcting a failure to reuse passing cases. Use
`--retry` after a runtime change or to repeat all checks. A failed or incomplete
run blocks application. Review the patch and use the site's two files with
`production apply --prepared ... --evidence ...` explicitly. Reprepare any remaining
patches that touch files changed by a previous application.

### Evaluate repeatable locations

Use fresh drafts at moderate difficulty with the usual north-facing road frontage.
Read each ground floor at normal play scale before inspecting containers. Then check
whether the stock, risks and rewards suit the location. Consider how it would feel to
encounter the same layout in another town.

- **Side-by-side duplex** (`dwelling`, one residential OMT). Design a modest older
  duplex on a suburban street. Both households have comparable living space
  and share a back yard. One half has been updated more recently than the other.
- **Neighborhood grocery** (`grocery`, one downtown OMT). Design a busy independent
  grocer on a narrow shopping street between other buildings. It supplies everyday
  staples and fresh food. Deliveries and walk-in customers use the same street.
- **Small-town clinic** (`outpatient_clinic`, two adjacent OMTs along a suburban road).
  Design a family practice that expanded from a converted house into a purpose-built
  addition. Several clinicians see patients at once. The original building remains
  in daily use. Include off-street parking.

### Redevelop an existing location

Choose **Redevelop an existing location** or select an area of an open source map. Describe the
desired changes, for example “Furnish the warehouse and keep its walls and loading access.”
A selection sets the exact floor and rectangle. With no selection, the editor resolves and
surveys the named floor. If a source map has multiple placements, open the intended location
before selecting an area. Existing architecture and unsupported source placements stay
protected.

Use **Floor survey** to inspect the measured areas. At **Review room assignments**, check the
proposed rooms and use **Pin here** or choose among fit options when needed. Select
**Fit furnishings** to check the authored templates against the host. The editor asks before
using any offered compact furnishing alternative. A failed fit preserves successful rooms.
Use the conversation to ask about the map or request a revision and use the direct tools for
manual terrain or furniture edits. Manual edits are protected until you choose
**More → Unlock direct edits**.

After isolated validation passes, **Save to game** asks for confirmation before writing back to
the source definitions. Earlier saved generation drafts remain available through **Designs**.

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

For manual authoring and diagnosis, start with the [building layout guide](../../docs/en/add-a-building-layout.md#plan-the-footprint-and-routes)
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

Set `"include_encounters": false` in a fixed plan or use `--location-only` to validate
and compile it without additional encounters. This keeps the final physical and stock
checks. Unmarked plans and older drafts retain the original encounter rules. An
explicit flag overrides the plan and the resulting draft records the choice. Make a
copy before changing scope. A location-only plan with manually authored encounters is
rejected so that they cannot be silently lost. A scoped revision must keep the same mode.

```sh
./map-editor architecture --id site_workshop --plan out/finished.plan.json --location-only > out/site.draft.json
./map-editor architecture --id site_workshop --plan out/site.draft.json --with-encounters
```

The second command checks the site's encounter requirements as well. For habitats
this may require a higher difficulty. World plans always preserve native spawns.

From the repository root, create `out/` if needed. For a single
24×24 ground floor, save a plan such as `out/site.plan.json`:

```json
{
  "title": "Workshop entrance sketch",
  "location_function": "equipment_workshop",
  "include_encounters": false,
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

Wall runs join through cardinal neighbors. Construction checks the finished terrain
across OMT seams, including `WALL` and `CONNECT_TO_WALL` tiles such as windows and doors.
Separate diagonal contacts or complete the corner. Frame both ends of a door run.
Explicit passages can interrupt a wall. For floor choices, the designer receives
counts of terrain cells beneath the planned furniture in related authored maps.
These count cells in static previews, including large fixtures. An analogous map
type is labeled separately when the closer match lacks that fixture.

The designer can use `browse_structures` to search by family and optional text or flag.
It shows native transitions, roof, cover, damage and dismantling data where defined.
Counts and adjacent terrain come from related static previews and the designer's
selected references. A framed run records the two end materials and the repeated
terrain between them. Check the mechanism separately. Repeated hinged doors operate
independently.

An optional floor-level `assemblies` list is shorthand for consecutive boundaries and
openings. This example puts a six-tile shutter and paired glass doors on the same run.

```json
{
  "from": [2, 6],
  "along": "east",
  "wall": "t_wall",
  "sections": [
    { "terrain": "t_wall", "length": 2 },
    {
      "terrain": "t_door_metal_locked",
      "length": 6,
      "opening": "bay",
      "gate": { "control": "t_gates_mech_control", "jamb": "low", "sides": ["north", "south"] }
    },
    { "terrain": "t_wall", "length": 3 },
    { "terrain": "t_wall_glass", "length": 2 },
    { "terrain": "t_door_glass_c", "length": 2, "opening": "shop" },
    { "terrain": "t_wall_glass", "length": 3 },
    { "terrain": "t_wall", "length": 2 }
  ]
}
```

Run east or south. Each section advances by its length (default one). An opening ID
cuts through the specified backing wall. The saved Plan contains expanded boundaries
and openings, so revisions use ordinary geometry. A standalone opening accepts the
same `gate` field. Match its starting terrain to the control's native `door` or `floor`.
Frame both ends with allowed posts. The low jamb is west or north, the high jamb
east or south. Each named face needs a free cell beside that post for a handle.
Pair interior and exterior winches at the same end. Clear furniture from both
handle positions and their approaches. Keep the post and adjoining walls intact.
Construction checks the entire native straight run from every handle, including
other walls that could cause a handle to operate unintended tiles.

For a new or changed bare opening three or more cells wide, the agent declares
`passage` as `interior`, `uncovered`, `open_bay` or `damaged`. Existing plans can still
load. Review also surfaces possible undeclared clear spans, unverified handles and
the metal doors within reach of ordinary card readers. A reader can affect a connected
run past the initial three-cell radius. Check the resulting behavior in play.

Space masks neither apply terrain nor enclose the space. Masks cannot overlap, but can include
obstacles such as columns or internal partitions. Each opening must replace a boundary across
its full span and have a clear approach on each in-bounds side, connected to the named space's
approach point. `ns` crosses a horizontal boundary and `ew` crosses a vertical one. Omit
`connects` to derive both sides and detect an opening at the map edge from the adjacent tiles.
Every tile in the opening must have the same two distinct sides. You can also declare the sides
in either order. In an explicit declaration, use `null` for the unnamed exterior side and
`"at_map_edge": true` if it is off the map. Spaces may share an open border without an opening.

Access spans are inclusive along the specified map `edge` (default `north`): use x for north
or south and y for east or west. When `opening` is supplied, pedestrian access must connect
the edge to that opening within the named approach space. Vehicular access requires a clear,
aligned strip of the declared width, including the passage and its first tile beyond.
Construction checks a gate in its open state. A closed controlled gate needs an
arrival-side handle for direct vehicle access. A manually operated fence gate needs
a reversible transition to traversable terrain. For a secured yard with an interior
winch, end the approach on the apron and plan a separate way inside.

For an enclosed vehicle bay, register a single controlled opening across the entire
roller door as in the example above. Reserve the jambs and handle positions in the drawing.
Provide a separate personnel route while the shutter is down. The designer checks for
banks of pedestrian doors at vehicle work areas and for pedestrian doors on vehicle access.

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

For a roof on an explicit upper floor, a top-level `gutters` entry such as
`{"from":[4,16],"to":[16,16],"drop":[6,16],"outward":"south","z":1}` replaces
an exposed straight run of roof terrain with gutters and a drop. Construction
runs the downspout one cell outward at x=6, y=17 against the wall on each level
below, through ground level. Keep that column clear of doors, windows and
other fixtures. It does not create a roof. A ground-only plan can use an
individual `t_gutter_downspout` fixture beside an exterior wall.

Reserve plain pavement in the drawing. For marked stalls, specify `parking` at the
top level of the plan, including for multilevel sites. Construction checks for hand-painted
stall patterns that bypass parking clearance and vehicle checks.
This example uses a north-side `drive` access in vehicular or
shared mode with span `[3, 7]` and an approach at `[5, 2]`.

```json
{
  "parking": [
    {
      "at": [0, 5],
      "entry": "north",
      "access": "drive",
      "bays": 2,
      "vehicles": [{ "bay": 0, "prototype": "car", "chance": 35 }]
    }
  ]
}
```

`at` is the northwest corner of the striped rectangle on z=0. Default `width` and
`depth` are four clear cells by six per stall. Four is the minimum clear width.
Adjacent stalls share one stripe, so seven standard stalls take 36 cells across.
The example paints stripes at x=0, 5 and 10 from y=5 through 10 and a five-cell
`aisle` on the `entry` side at y=0 through 4. Number bays from zero west to east
or north to south. Vehicles face into the bay unless `backed_in` is true. Each
vehicle must fit on one OMT. Search vehicles by name or ID to check prototype dimensions.
Rows can share an aisle. Keep the full approach at least three cells wide and
wide enough for each requested vehicle. Construction checks clearance along a
connected drive and verifies generated vehicle footprints. It does not simulate
turning. For informal unmarked parking, use ordinary terrain and access.

Spans on the same edge may not overlap; use `shared` for both modes.
For distinct public, staff, or service approaches, give each opening and frontage
declaration its own ID and connect each to the appropriate spaces and routes.
Compilation writes declared spans to the existing
[overmap terrain access contract](../../docs/en/place-a-location-on-the-overmap.md#declare-designed-access-openings);
an access span alone does not request an overmap road. A function with
`placement_requirements` checks the siting parcels and required neighbors, then exports
the corresponding terrain filters and existing network connections. A lake site must
start on `lake_surface` at (0, 0). For a dock, draw one walkable span across the shore
and lake parcels, touching bank, shallows and deep water. An island needs open water
around the full exposed perimeter. Use a separate route to require a connection such as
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
Construction supports marked parking and [native arrangements and equipment](#native-arrangements-and-equipment).
Add unsupported nested effects, fields, traps or mission updates during
[native integration](../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
and preserve them when merging later exports.

With Docker and a [current native inspector](../../docs/en/game-inspect.md#run-the-inspector),
`--validate-native` checks registration and forced generation in temporary game data and
compares the terrain, furniture, and declared stairs against the draft at representative
seeds and rotations. It suppresses ambient map extras on the draft terrain in those samples
only. It does not sample natural placement. `--generated-map` saves one sample for
the [generated map viewer](#inspect-a-generated-map) with either `--preview-seed`
or `--validate-native`.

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
cross seams and stairs through their listed spaces. Space names are unique throughout the location.
A named route defaults to the approach of its first space. To start elsewhere, give a clear
`origin` within a listed space. Use `[x, y, z]` or `[x, y]` for ground level.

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

Ordinary furniture compiles to the mapgen palette. Place signs sparingly where a
visitor needs a direction, procedure or warning. Let furnishings identify ordinary rooms.
For a readable `f_sign`, include the actual message on its paint stroke or part, e.g.
`"native": { "kind": "sign", "signage": "Shut off the pump before opening the valve." }`.
The compiler exports `place_signs`. The designer reviews the messages and locations together.

For a toilet with water, use `f_toilet` and `"native": { "kind": "toilet" }` on its part.
Optionally specify `amount` in charges.
For a stocked reinforced vending machine, use `f_vending_reinforced` and
`"native": { "kind": "vending", "reinforced": true, "item_group": "vending_medicine" }`.
For furniture flagged `PLANT`, specify a seed on the part, such as
`"native": { "kind": "plant", "seed": "seed_cabbage" }`. The compiler uses the game's
`sealed_item` mapping so each growing plant contains its seed.
The compiler emits one native operation per fixture tile instead of also painting static
furniture there. For unreinforced vending, the preview shows `f_vending_c`; the engine can
generate a damaged `f_vending_o` instead. Native validation checks the generated terrain,
furniture, clear ground, planted seeds, and toilet water. It does not simulate character interactions.

### Native arrangements and equipment

The optional `plan.nested` and `plan.equipment` lists use named spaces and
absolute floor coordinates. The corresponding area design tools take local
coordinates from the space's northwest corner. Scene edits use absolute coordinates.

- A nested placement such as
  `{"space":"shop","layout":"service_reception_4x6","at":[2,5],"turn":1}`
  uses the northwest corner of its rotated rectangle. `turn` counts clockwise
  quarter turns. `find_arrangements` reports supported turns and hosting requirements.
  Construction verifies the footprint and access, then emits `place_nested` once.
  The engine rolls any included stock. Only verified furnishing contracts with
  fixed geometry and no effects beyond loot qualify. Geometry-only stamps and
  editable drawings remain available for adaptations.
- An equipment placement such as
  `{"space":"shop","prototype":"car_chassis","at":[16,17],"rotation":90,"status":1,"fuel":0,"locked":false}`
  uses the vehicle's actual pivot. Rotation is clockwise in degrees from east.
  Construction reserves its entire footprint, including for optional spawns.
  Both placement types must fit in one OMT. Use parking rows for marked stalls.
- When furnishing a drawing, put `{"prototype":"hospital_bed","at":[6,8],"rotation":90}`
  in the floor's `equipment` list. The pivot is absolute. The preview marks
  both occupied cells. Register one named space covering the entire footprint.
  Registration installs the bed automatically. To revise it, use `equipment_corrections`
  with the floor `z`, the original zero-based `index` and a replacement `value` or
  `null` to remove it. Room-local submissions keep their local pivots.
- For ordinary fixture requirements, each guaranteed pristine installation counts
  once at its pivot. Drawings default to pristine equipment. In registration
  and room-local submissions, specify `"status": 0` for required equipment.
  Working access counts distinct reachable cells along the
  footprint's cardinal edges. Parking and optional spawns give no credit.
- Both stall vehicles and equipment accept `chance` (1–100), `fuel` (percentage
  or −1 for the engine default), optional `locked` and `status`. Status −1 uses
  ordinary generation, 0 requests pristine condition and 1 rolls damage.
  A damage roll does not guarantee a particular missing part or visible change.
  Select an existing chassis prototype for an incomplete vehicle.
- Use registered furniture IDs for condition changes. Discovery reports
  `state_targets` from existing transitions. The scene tool `replace_fixture`
  changes all matching ordinary, unstocked parts in a named arrangement.
  It does not simulate bashing or create debris.

### Populate a furnished draft

On a registered construction draft, open **Auto-stock…**. Choose a space and **Auto-stock room**
or preview the whole site with **Auto-stock location**. Review each proposed group and the
reward option. Select another group or **Clear and leave empty** to override a cell. Select
**Auto-stock** to release that override. **Apply stock** updates the draft and invalidates
previous native validation. **Cancel** leaves the draft unchanged. Edit shared regions and
primary rewards in the plan.

The CLI runs the same operation. Supply a space name after `--auto-stock` to limit the changes.

```sh
./map-editor architecture --draft --id architecture_workshop --plan out/site.draft.json \
    --auto-stock > out/site.stocked.json
```

Read `stock_report` for conflicts and a possible reward. Select the primary reward explicitly.
Try a wider scope when eligible targets are outside the room. Check the
[activity and group definitions](../../docs/en/data-query.md) for missing choices.
An exhausted search alone does not prove a physical shortage.

The designer runs this step before its first population decision. `plan.stocking.automatic`
records which single-cell declarations can be recomputed. Unmarked declarations are authored.
`plan.stocking.empty` lists excluded absolute `[x,y,z]` cells. Keep the full stocking state when resuming.
`plan.stocking.rooms` limits subsequent edits to rooms chosen for auto-stocking. A location-wide
action sets it to `"all"` and includes newly added rooms.
The compiler emits only native placements. Empty furniture stays empty unless another explicit
mapgen operation supplies contents.

Edit `plan.population` directly to choose a reward or add special contents. For example, after
adding the workbench to the workshop, use the following declarations.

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
  the arrangement, and every selected cell must belong to the requested asset. To stock a single
  realized cell, use `at: [x, y]` in floor coordinates and omit `target`. Stock requires an item
  surface (`PLACE_ITEM` or `FLAT_SURF`) and cannot claim a cell twice.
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
  stocking. For stock that should move with a furnishing, use an anchor-relative stocking rule.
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

For a landscape or habitat, read the function's `site_requirements` before drawing.
Paint the required terrain or furniture on the
specified floors. A connected patch must satisfy its minimum as a single component.
Vacant sites allow only undeveloped ground. Keep a path from ground access or an
exposed edge to habitat landmarks, including connected stairs for other floors.
Follow `reward_policy` when deciding whether to place a primary reward.

With site encounters enabled, an ambient `population_profile` adds no authored
encounters. Habitat profiles reserve required inhabitants once per site and place
eligible group rolls near reachable features within each qualifying OMT's allowance.
Keep access, stairs and landing squares clear. Leave manual encounters empty.

For activity-based sites with encounters enabled, each occupied OMT with qualifying
roles for the function's `population_activities` or a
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

Stock compiles to `place_items`. Each repetition rolls the authored chance. The game
[scales the resulting loot](../../docs/en/make-a-loot-group.md#account-for-world-loot-availability)
once per placement and target. Items can overflow from a full tile. Exact items scale
even at 100% chance. Use `"guaranteed": true` on an exact item only for an indispensable
object. Native `place_item` requires 100% chance, one attempt and a fixed positive amount
for a guarantee. Keep enclosing choices unconditional. Mandatory stock and primary
rewards follow ordinary loot rules.

Localized `place_monster`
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
- `population.exact_items` gives positions and authored percentages. `guaranteed` records
  explicit protection from loot scaling. `stock` and `terrain_stock` give the group, mode, number of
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

The static authoring preview shows source orientation and uses representative alternatives for random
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

The Python tests use temporary files for writes and mock both local embeddings and the model provider. The frontend
tests do not need the game runtime.
