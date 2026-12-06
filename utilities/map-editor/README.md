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
`MAP_EDITOR_OPENAI_MODEL` (default: `gpt-4.1-mini`). Do not put credentials in source files.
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
