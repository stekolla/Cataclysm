# Change the bundled tileset

The browser build bundles Undead People. For project-owned sprites that should remain separate
from upstream art, use [built-in overlays](add-game-sprites.md).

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
