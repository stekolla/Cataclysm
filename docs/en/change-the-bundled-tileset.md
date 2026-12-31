# Change the bundled tileset

The browser build defaults to Undead People and also includes an opt-in
[Dusk preview](../../gfx/cataclysm_dusk/tileset.txt). For project-owned sprites that should
remain separate from upstream art, use [built-in overlays](add-game-sprites.md).

## Preview Dusk in game

Start [the browser game](../../build-scripts/README.md#build-and-run). In a world, press
`Esc`, open **Options** → **Graphics** and set **Choose tileset** to **Dusk (preview)**.
The preview is available only for the local map. Close the menu and save the changes.
To compare the same scene, switch **Choose tileset** back to **UNDEAD_PEOPLE (NEW VERSION)**.

The preview covers parts of a starting shelter, a neighborhood, a house and a grocery.
It has its own [tile definitions](../../gfx/cataclysm_dusk/tile_config.json). Missing
art can resolve through `looks_like` or show the shared magenta-and-black checkerboard. Some
layers, including equipment, can disappear. Check the actual gear and inventory when
reviewing a scene. The renderer does not fill the gaps with sprites from the other set.

## Check loading and recovery

Both world views require graphical tiles. Older profiles can still contain `USE_TILES`
and `USE_TILES_OVERMAP`. The game ignores those settings and drops them on the next
options save. Text labels, combat text and the vehicle interaction diagram keep their
own presentation.

The game checks dimensions at startup and loads the sheets with the active world.
An unavailable selection falls back to Undead People for the affected view. If the
default also fails, check the tileset and asset named in the error, restore the
missing files and retry. Clearing the browser profile cannot repair packaged art.

An interactive change or forced reload prepares both views before switching. If either
fails, both keep their previous tilesets. Matching selections share one context.
For testing, switch from the default to the preview and back, checking overmap zoom,
map zoom, annotations and the return to gameplay each time.

## Extend Dusk in batches

1. **Start with the gaps players see.** Revisit the shelter, houses, grocery and streets.
   Compare the [generated map](game-inspect.md) from
   `./browser game export --output out/current-tile.json` with the screen. Record direct
   matches, shared art, checkerboards and missing layers separately. Prioritize common household
   objects, loot, threats and worn or wielded equipment. Check the same place after
   picking up an item and when walking up to a closed cabinet.
2. **Expand by family.** Assign one contributor each to connected terrain and furniture,
   loose items, actors and equipment, or vehicle parts. Give each a distinct set of IDs,
   a shared reference scene and the same base sprites. One owner should maintain joint
   positions, actor poses and the palette. Treat seasons, rotations, damage, open states
   and paint masks as part of the family. Follow with less common locations, traps,
   fields, creatures, effects, built-in overlays and the separate overmap.
3. **Review the art together.** Work on a 32 × 32 grid. Sample the existing
   [ground](../../gfx/cataclysm_dusk/ground.png) and [actors](../../gfx/cataclysm_dusk/actors.png).
   Keep cool surfaces quiet, outlines dark and highlights short. Use the
   [Dusk palette](dusk-ascii-art.md) and check silhouettes in grayscale at normal zoom.
   Preserve the foot position on taller sheets. Leave shelf and table surfaces empty.
   The game supplies visible contents. Draw vehicles one part at a time and check the
   assembled seams, glass and paint in multiple orientations.
4. **Integrate one batch at a time.** Exchange named sprites and entries. Have one
   contributor pack them together so unrelated batches cannot assign the same index.
   Count distinct images, keys, masks and covered states separately. Keep a list of
   shared stand-ins that still need distinct art.

Use the [Python tileset tool](#python-tileset-tool) on a fresh copy. Unpacking writes
beside the input and gives individual sprites names based on their first use.

```sh
mkdir -p out
work=$(mktemp -d out/dusk.XXXXXX)
cp -R gfx/cataclysm_dusk "$work/source"
python3 scripts/tileset.py --unpack "$work/source"
# Edit the named PNGs and entries under the source directory's pngs_* folders.
mkdir "$work/packed"
python3 scripts/tileset.py --pack "$work/source" "$work/packed"
cp "$work/source/tileset.txt" "$work/source/fallback.png" "$work/packed/"
build-scripts/fmt.sh json "$work/packed/tile_config.json"
python3 scripts/data_query.py validate --path "$work/packed"
```

Check the packed sheets, offsets and config together before copying them into
`gfx/cataclysm_dusk`. Keep the ASCII sheet (`fallback.png`) distinct from category
markers (`fallbacks.png`). The renderer generates its missing sprite independently of both.
[Refresh the browser assets](../../build-scripts/README.md#refresh-browser-assets)
and reload the player. Restore the [same snapshot](browser-snapshots.md) and compare
daylight, dim light and memory after each batch. A snapshot restores the world and
character. Select the tileset in the current browser profile.

## Replace the bundled art

For a Dusk replacement, the first milestone is a complete art set for the existing
[rendering rules](tile-rendering.md). Keep the current default until Dusk can stand
alone in both map views. Defer changes to lighting, visibility, item display and vehicle
rendering until after the switch.

1. **Inventory the reference.** Start with the [browser asset mounts](../../build-data/web/assets.json),
   the [base config](../../gfx/MSX++UnDeadPeopleEdition/tile_config.json) and the
   [default content order](../../data/mods/default.json). Include compatible built-in
   overlays. Later definitions can replace earlier IDs. Separate names, shared images,
   subtiles, masks and actual game lookups. A counted key can be unused. A single image
   can serve several keys. Record an intentional equivalent for each reachable state.
2. **Establish the foundations.** Give the replacement its own internal name and
   descriptor. Pack the normal art, an ASCII sheet for bitmap combat text,
   visibility tiles, markers and actor bases. A new name does not inherit overlays
   whose [compatibility list](add-game-sprites.md#compatibility) only names the old
   tileset. Provide equivalent art and tint definitions for those layers. Keep the
   reference available for comparison during development.
3. **Finish existing uses.** Cover terrain, furniture, traps, fields, items, corpses,
   creatures, equipment overlays, vehicles, overmap, weather and effects. Preserve
   connections, rotations, seasonal differences, animations, transparency and tint
   behavior where used. Check multi-cell assemblies, shared anchors and readable
   silhouettes at gameplay zoom. The packed config and files must agree. The
   [composer](../../scripts/gfx_tools/compose.py) emits an ASCII entry even when the
   sheet is absent. Its name-to-index conversion covers `fg` and `bg` on base tiles,
   additional tiles and their masks. Its generated top-level config contains
   `tile_info` and `tiles-new`. Account for tint tables and tint pairs in the final
   configuration or compatible built-in overlays.
4. **Compare coverage.** Run `python3 scripts/tileset_missing_items.py --looks-like`
   for the current art. Repeat with `--tileset` for the candidate and each applicable
   overlay source. This is a static item and monster diagnostic. A variant match does
   not prove that a ground item draws correctly. In a loaded world, use **Reload
   tileset and show missing tiles** to compare the [runtime categories](../../src/cata_tiles.cpp).
   Review generated keys and overlays separately. Resolve every new missing draw,
   unintended checkerboard and lost state before switching.
5. **Exercise the browser.** Compare the same [saved situations](browser-snapshots.md)
   with each tileset. Check full daylight, windows and indoor light, darkness, colored
   sources, a blocked beam, enabled and disabled angled shadows, both memory modes,
   special vision, underwater and looking between floors. Include pickup and adjacency,
   equipped and unarmed actors, vehicles seen inside and from above, and the overmap.
   Check zoom, asset size, load time and redraw performance. Repeat with only the new
   base art available. Shared game data and intentional Dusk fallbacks should suffice.
6. **Switch only after parity.** Update the asset mounts and visual roots, both map
   [choices](../../src/options.cpp), the [recovery default](../../src/tileset_loading.h),
   [browser smoke checks](../../scripts/run-wasm-tests.py),
   [tileset tests](../../tests/cata_tiles_iso_test.cpp), the default inputs to the
   [coverage tool](../../scripts/tileset_missing_items.py) and the
   [editor preference](../../utilities/map-editor/frontend/src/renderer.ts).
   Verify clean startup and a profile that still names the previous tileset. Reload an
   existing save, including its map memory, without resetting browser storage. Keep
   test-only fixtures available and update the [browser build guide](../../build-scripts/README.md).

## Compositing Tilesets

The [Undead People source tileset](https://github.com/Theawesomeboophis/UndeadPeopleUnpacked)
stores individual sprites and `tile_entry` JSON files. The Python tileset tool packs these into
tilesheets and writes the sprite indices to `tile_config.json`. Edit the source sprites rather
than hand-editing generated indices.

### Python tileset tool

Use `scripts/tileset.py` to pack and unpack tilesets. Install Pillow in a virtual environment
with `python3 -m pip install -r scripts/requirements.txt`.

```sh
# Compose individual sprite files and tile entries into tile_config.json and tilesheet PNGs.
python3 scripts/tileset.py --pack path/to/unpacked-tileset

# Write the composed output to another directory.
python3 scripts/tileset.py --pack path/to/unpacked-tileset /tmp/composed-tileset

# Decompose a legacy tileset into individual sprite files and tile entries.
python3 scripts/tileset.py --unpack gfx/ChestHole16Tileset
```

Useful options:

- `--format-json`: pretty-print the generated `tile_config.json`.
- `--only-json`: regenerate `tile_config.json` without writing tilesheet PNGs.
- `--use-all`: include otherwise unused PNG files with ids based on their filenames.
- `--palette` and `--palette-copies`: generate 8-bit palette output.

## `tile_config`

Composition preserves the original sprite files and `tile_entry` definitions. It writes one
or more sheets and maps their sprite indices to IDs in `tile_config.json`. When moving or
inserting sprites, regenerate both the sheet and its index. An apparently valid index can
still select the wrong image if it came from a different version of the sheet.

## Pose variants

Use the [overlay state-modifier example](add-game-sprites.md#state-modifiers) for the JSON
shape. Check that the selected modifier changes the intended layer and not a different
overlay on the same actor. The UV mapping should describe the same pose as the base sprite
that it modifies.

An offset texture starts neutral and its red and green channels shift the sampled
coordinates. A normalized texture describes absolute UVs. Compare the mapping with the
rendered result rather than treating an offset texture as a recolor.

| Pose       | UV map                                 | Result                                         |
| ---------- | -------------------------------------- | ---------------------------------------------- |
| Standing   | ![Identity UV](assets/uv_identity.png) | ![Standing](assets/uv_identity_result.png)     |
| Crouching  | ![Crouching UV](assets/uv_crouch.png)  | ![Crouching](assets/uv_crouch_result.png)      |
| Lying down | ![Lying UV](assets/uv_lying_down.png)  | ![Lying down](assets/uv_lying_down_result.png) |

Recompose and inspect standing, crouching, and lying-down sprites in the browser. Check both
the base sprite and the result with the intended overlay enabled.
