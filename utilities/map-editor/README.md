# Cataclysm: Fault Lines visual map editor

The map editor is a local contributor tool. It reads the checkout's
[core JSON](../../data/json) and [tilesets](../../gfx) directly. It does not build or run the
game, edit saves, generate an overmap, or register new locations.

## Start and browse

Install Python 3.11+ and Node.js 22.12+ (with npm). From the repository root:

```sh
./map-editor
```

The launcher installs dependencies in this utility's `.venv` and `frontend/node_modules`,
builds the frontend, and serves it at <http://127.0.0.1:8765>. Stop it with `Ctrl+C`.
Use `./map-editor serve --port 8766` if the default port is busy. No API key is needed.
Run it only on a trusted workstation: the loopback server lets local clients edit this
checkout.

The editor and CLI renders default to UndeadPeople, matching the Wasm tiles build. Use
**View** to switch tilesets, collapse side panels, or toggle visible layers.

Search maps by source filename, overmap terrain, nested mapgen ID, or update ID. For example:

| Location       | Map search or CLI ID         | Location browser |
| -------------- | ---------------------------- | ---------------- |
| Hub 01         | `robofachq_surface_entrance` | `hub_01`         |
| Refugee Center | `evac_center_11`             | `evac_center`    |
| Tacoma Commune | `ranch_camp_16`              | `ranch_camp`     |

The location browser shows resolvable floors and source boundaries. Ambiguous segments are
reported rather than guessed; place such segments manually by source key and cell offset.
Use **Updates** to compare a base map with supported operations from a selected
`update_mapgen`; for example, `tacoma_open_bar`. On a multi-tile map, inspect a cell in the
overmap tile you want to preview. This is an overlay, not a quest simulation or a change to
either source.

## Inspect a generated map

Open **Generated map viewer** from the editor header and choose an inspector export JSON.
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

- Open **Help** for keyboard and mouse shortcuts.
- Hold **Option** (**Alt**) and drag the map to pan without switching tools.
- Pick a layer and a tile, then use Pencil, Rectangle, Outline, Line, Fill, or Erase. The
  terrain eraser uses the visible replacement ID; the furniture eraser removes the row's
  furniture mapping. The eyedropper picks from the active layer.
- Use Select to make a rectangle for copy, paste, or replace. A stroke, paste, replace, or
  fill is one undo step, even when it affects several source definitions.
- Use Inspect to see source symbols, IDs, warnings, and placements. Fixed coordinate
  placements can be edited separately. Mission-linked or ranged placements, inline
  groups, and symbol-bound placements are preserved but are not flattened into editable
  point objects.
- Use **File → Validate** before saving and review the Git diff. Save writes only to the source
  definitions that own the edit. It reuses suitable symbols and adds needed local mappings instead of
  changing shared palettes. A no-op save leaves the file byte-identical.
- If a source changed externally, save is blocked. Reload to discard local edits and reopen the
  source; refresh the index first if definitions changed identity or moved. Multi-file saves
  validate every file before replacing any of them. Each file is replaced atomically, but
  the filesystem does not provide one atomic commit across several files.
- New creates a source definition immediately after confirmation. Single overmap and update
  maps are 24×24; nested maps can be rectangular. A new overmap mapgen must still be linked to
  an appropriate overmap terrain by the contributor.

## Optional assistant

Set `OPENAI_API_KEY` in the server environment before starting the editor, optionally setting
`MAP_EDITOR_OPENAI_MODEL` (default: `gpt-6-luna`). Do not put credentials in source files.
The sidebar sends requests only when you submit a message. **Prompts and map context the
assistant requests are sent to OpenAI.** Attach a rendered image only when useful; do not
submit sensitive context. Summarize any relevant design guidance in your prompt; the
assistant does not automatically send repository documentation. Conversation history is
kept in the browser session.

Choose read-only, selected-region, or whole-map scope. Review the proposed cells on the
canvas and toggle between original and proposed versions. Refine with another message,
reject the proposal, or accept it as one undoable edit. Stop cancels the current request.
Accept does not write to disk; Save is still required. If the provider is unavailable,
manual editing continues to work.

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

## Preview limits and tests

The preview shows source orientation and uses representative alternatives for random
sprites, weighted symbols, and regional IDs. It marks nested generation and complex
placements rather than simulating them. Restricted cells show a reason in the inspector.
The connectivity check is a static approximation, not proof that a player can traverse
the location. Use [in-game validation](../../docs/en/add-a-building-layout.md#verify-the-result)
for actual placement, rotations, region and quest behavior, and final traversal checks.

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
