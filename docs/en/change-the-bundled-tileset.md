# Change the bundled tileset

The browser always uses Dusk graphics for the local map and overmap. The maps load separate
atlases because they can use the same ID for different things. A local `rock` is an item.
Overmap `rock` represents underground terrain. The renderer can still use glyphs for
custom notes and combat text. Missing world artwork can show a magenta and black checkerboard.

## Check loading and recovery

The game checks dimensions at startup and loads both Dusk sheets with the active world.
If loading fails, check the asset named in the error, restore the packaged files and retry.
Clearing the browser profile cannot repair packaged artwork.

A forced reload prepares both views before switching. Check local and overmap zoom,
annotations and the return to gameplay after a reload.

## Rebuild the local map

Edit the [named sources](../../scripts/dusk_local/) and use the
[local generator](../../scripts/dusk_local/generate.py) from the checkout root. Install
Node.js 22.2 or newer, Python with the dependencies in
[`scripts/requirements.txt`](../../scripts/requirements.txt), and the
[project formatters](../../build-scripts/README.md#format-and-lint).

```sh
python3 -B scripts/dusk_local/generate.py --install
```

The generator rebuilds the batches in order. Each run prints the directory it created
under `out/`. Open the named images and layers under `source/` and inspect the output
under `packed/`. Omit `--install` to inspect a proposed change before copying it into
[`gfx/cataclysm_dusk`](../../gfx/cataclysm_dusk/). Install the local atlas before regenerating
the overmap so its item notes use the latest art.

### Find the editable source

The [local generator](../../scripts/dusk_local/generate.py) recovers the original drawing
order. The foundations batch creates the base sprites, connections, vehicle masks and glyphs.
The everyday and kit batches add street, building and equipment art. The field, rare and
finish batches use [shared layer assembly](../../scripts/dusk_local/layers.py) to reuse
identical pixels. The finish batch's `prior.csv` is a fixed drawing input from the original
art pass. Use the current coverage report to find gaps.

For new families use [sewing components](../../scripts/dusk_local/components.py) or
[flags](../../scripts/dusk_local/pride.py) as a small example. Add the drawing module to the
local generator. Return named foreground and background references and save their PNGs
in the assigned directory. Keep the named source and the installed atlas together in review.

## Dusk style guide

For regular map artwork, use the [local tile design and review guide](review-local-tiles.md)
for reusable materials, connected structures, state changes and batch previews.

- **Shape and scale.** Draw on the 32 × 32 grid. Give each important object one clear
  identifying feature. Follow the [player and NPC conventions](#player-and-npc-paper-dolls).
  Keep their feet aligned across poses and layers. Keep furniture and equipment silhouettes
  legible at gameplay zoom and in grayscale.
- **Value and color.** Use deep blue for outlines, cool muted surfaces, and small warm
  highlights. Sample the [ground sheet](../../gfx/cataclysm_dusk/ground.png) and the
  [overmap palette](../../scripts/dusk_overmap/pixels.js). Keep value contrast between
  terrain and items. Use hue alongside shape and markings to distinguish road classes.
- **Lighting and visibility.** Draw material shading and short contact shadows. The game
  controls light sources, cast shadows, visibility, and map memory. Keep shelf and table
  surfaces clear because the game draws visible items. Check closed storage on approach.
  Avoid showing contents or hidden areas through permanent artwork. See the
  [tile rendering guide](tile-rendering.md).
- **Placement and states.** Draw vehicles one part at a time. Check aligned seams, windows,
  damage, paint and orientation on an assembled vehicle. Keep states such as an open door
  visibly distinct. Share drawings across IDs where the appearance conveys the same state.
- **Overmap cues.** Use readable roofs, openings and site edges. Keep dirt roads warm and
  rutted, small roads cool and unmarked, regular roads dashed, and major roads marked with
  double yellow lines. Check intersections and reduced zoom. Follow the
  [overmap iconography guide](#overmap-iconography) for sites and elevation.

### Player and NPC paper dolls

Players and NPCs share the same local-map artwork. The gold brackets identify the player.
Keep them at the feet of the occupied square, even when the body turns or lies down.
Character appearance comes from current traits and equipment. Equipping a coat, removing a
helmet or changing a hairstyle should be visible on the next redraw.

- **Scale and identity.** Work at 32 × 32 with hard pixel edges. Keep the face readable
  through a few contrasting clusters at the brow, eyes and jaw. Preserve visible skin tone,
  eye color, hair silhouette, hair color and facial hair. A closed helmet can hide the face.
  Check that brims clear the eyes and that hands match the face.
- **Equipment.** Show the most informative exposed garment. Share a silhouette across
  similar items. Use length, bulk, color and one or two details to distinguish purposes.
  A pack shows straps from the front and its volume from the side or rear. Use split tails
  for long coats so the legs can move independently. Keep concealed layers out of view.
- **Direction and movement.** Use eight directions with three-quarter diagonals. Keep
  the standing posture balanced and the stride upright. Lower the hips when crouching and
  brace the elbows when prone. Keep the grip on the character's right when facing south.
  Offset north and south aim so the weapon clears the head. Carry equipment within the
  occupied square. Only an extended weapon may reach into the next square.
- **Review.** Check at 32 and 64 screen pixels on dark grass and pale floors. Compare
  repeated outfits on different people, neighboring armed characters and the same person
  across all directions. Check that the player marker stays legible in a crowd. Recognition
  of a category such as a long gun or protective vest is sufficient.

Edit the [paper doll generator](../../scripts/dusk_local/paper_doll.cjs) and run the
[local rebuild](#rebuild-the-local-map). For a quick inspection, run
`node scripts/dusk_local/paper_doll.cjs out/paper`. Its manifest maps layer names to
deduplicated sheet frames. A name such as `paper_clothes_rain_ne_crouch` identifies
the layer, variant, direction and pose. The generator installs the manifest in the local
tileset's `paper_doll` section.

The [runtime compositor](../../src/tiles/paper_doll.cpp) reads those sheets as source
pixels. Preserve these conventions when adding artwork.

- Skin, hair and beard templates reserve opaque `#ff0001`, `#ff0002` and `#ff0003`
  for the three palette entries. Eyes use the first slot. Keep outlines and fixed
  details outside the reserved colors. Add new colors to the palette and map the
  corresponding trait in the appearance resolver. All styles share those colors.
- Each weapon frame records its sheet, frame number and local pivot. The renderer
  subtracts the pivot from the pose's grip to place the artwork on integer pixels.
  Keep the angle and foreshortening in the drawing. Extended weapons use a 64 × 64
  canvas with 16 pixels of padding around the original tile.
- Keep translucent contact shadows on the base. Later layers replace covered pixels
  with opaque colors. The tileset caches up to 128 finished appearances, discarding
  the least recently used first. Characters can share a texture when their resolved
  layers, pose, facing, extension, player marker and light filter match. Position and
  colored lighting apply at draw time. Reloading the tileset replaces the cache.

The [appearance resolver](../../src/tiles/character_appearance.cpp) selects representative
layers, including a single dominant head covering. Add a category when the existing choices
would convey the wrong impression. Unmapped held items can still use their existing wielded
overlay. The [motion code](../../src/tiles/character_motion.cpp) tracks facing, aiming and
brief action poses for the session. It reads stance from the character. Turning off animations
keeps facing, stance and deliberate aiming. No new character save fields are required.
The [map renderer](../../src/cata_tiles.cpp) draws attackers after neighboring tiles on
their level so that extended weapons remain visible.

### Local items and furniture

- **Identity.** Start with the physical object. Give scissors open loops, a chisel a
  flared edge and striking cap, and a jug a cutout handle. Use material cues such as
  narrow diagonal reflections for glass, wider horizontal highlights for sheet metal,
  and a stitched edge for processed leather. Preserve the outline at reduced zoom.
- **Relative size.** Compare the longest dimension of loose items on the same 32 px
  grid. Aim for 8–12 px for tiny objects, 13–18 for small, 19–24 for medium, 25–28 for
  large and 29–32 for oversized. Treat these as guides. Enlarge a critical feature
  before enlarging the whole object. Compare a screwdriver, hand saw and shovel together.
- **Containers.** Share art when the visible package is the same. A bottle need not
  identify the drink or fill level. Distinguish visible features such as a metal lid,
  an open rim, a spray nozzle or a molded grip. Leave exact contents to inspection.
  Use a white cross on green for medical markings.
- **Perspective.** Keep one elevated viewpoint. Show more top surface on a range or
  desk, more front on tall storage and a balance on seating. Keep light and shadows
  consistent as furniture turns. Use construction details on profiles and backs,
  such as side vents, rear coils, hoses and braces. Allow similar backs to look alike.
- **Facing.** For asymmetric furniture, author south, west, north and east in that order.
  Use the [directional drawings](../../scripts/dusk_local/foundations/dusk-state-study/furniture.mjs)
  as examples. Register variants in [facings](../../scripts/dusk_local/facings.py).
  Keep controls on the usable face. Check inferred orientation in a furnished room
  using the [coverage audit](review-local-tiles.md#audit-stage-1-and-2-coverage).
- **Finishes.** Use [material and state mappings](../../scripts/dusk_local/finishes.py)
  to preserve connection shapes while distinguishing painted walls and openings.
- **Review.** First show unlabeled samples at gameplay size and record first guesses,
  including facing. Then compare similar objects in context, in grayscale and at
  reduced zoom. Check that loose items remain distinct from their support surface.
  Review proposed changes before installing them and recheck the packed art in game.

## Extend the Dusk overmap

Use the [overmap atlas](../../gfx/cataclysm_dusk_overmap/atlas.png) and its
[tile definitions](../../gfx/cataclysm_dusk_overmap/tile_config.json). Overmap terrain and
local items can share IDs, so keep the atlases separate. Assign deliberate art or reuse for each new
visible overmap terrain.

- Draw at 32 × 32 per overmap terrain cell (OMT). Keep silhouettes readable when the
  game dims explored terrain. Leave room for notes, routes, characters and the cursor.
- Use base terrain IDs. The [renderer](../../src/sdltiles.cpp) selects orientation and
  connections. For linear terrain supply the six shapes shown by `road`. Keep joins
  centered and check crossings, dead ends and road class changes.
- For a fixed site, read the placement coordinates, facing and level for every cell.
  The hospital's north-facing ground floor runs from `hospital_3` to `hospital_1` across
  its first row. Slice the footprint at cell boundaries and let the game rotate each
  piece. Keep each piece legible with its neighbors hidden. Use interchangeable modules
  where a layout can change or the same ID appears in multiple positions.

### Blend overmap terrain

Use the shared meadow color at the edges of grassy lots. Keep local shadows close to
buildings and trees. For connected landscapes, pair the terrain groups in
[the renderer](../../src/sdltiles.cpp) with the
[landscape generator](../../scripts/dusk_overmap/landscape.js). The renderer selects
surface sprites from visible neighbors. The four side bits run clockwise from north.
A diagonal affects a bay or clearing only when both adjacent sides connect. Forests
also share a choice of tree crowns across each edge. Draw paths on the separate
`om_trail` layer so hiding trails leaves the same trees in place.

Keep the base terrain sprite for isolated previews. In the browser, check partial reveal,
pan across the edge, and compare at two zoom levels. Check that special sites tint only
nearby fields and leave roads, buildings and unknown terrain intact.

### Overmap iconography

At a glance, players should be able to tell what kind of place this is, what they can
find there and which way it faces. Check the actual layout for entrances, scale and
distinctive features. Simplify it around the most recognizable public feature. A rare
facility can have a distinctive silhouette that players learn over time.

**Choose the architecture first.** Reuse the [destination designs](../../scripts/dusk_overmap/destinations.js)
for retail, resale, workshops, medical buildings, offices, civic buildings and entertainment
venues. Shape and frontage communicate the type and scale of service. A pictogram identifies
the goods or activity. Compare these pairs before introducing a new symbol.

| Shared symbol | What the building should distinguish                                                         |
| ------------- | -------------------------------------------------------------------------------------------- |
| Open book     | Bookstore with a shopfront and library with a civic entrance                                 |
| Shirt         | Clothing store and secondhand shop with the resale frontage shared by pawn and antique shops |
| Musical note  | Music shop and performance venue with a marquee                                              |
| Hammer        | Neighborhood hardware shop and large home improvement store                                  |

**Show the front.** Mark the main entrance with the shared gold threshold. Connect it to
the public edge with a path, sidewalk, driveway or gate appropriate to the site. Rotate
the approach and building together. Draw the pictogram upright after rotation. Check all
four facings, including entrances away from the nearest road.

**Keep signs legible.** On a single cell, give the silhouette enough room to read against
a dark backing. Use two or three flat, clearly separated colors per pictogram. Choose a
bright primary color and spend the accents on recognition or contrast. Keep shading and
gradients out of the symbol. A brown bottle or an orange basketball can read faster than
a cream silhouette. On [large sites](../../scripts/dusk_overmap/large_sites.js), use roof
shapes, wings, yards and entrances to carry the identity. Add a small integrated sign
only where it helps. Avoid repeating a pictogram across cells.

**Reuse familiar details.**

- Reuse tree shapes, paths, fences and water edges across [public spaces](../../scripts/dusk_overmap/public_spaces.js)
  and [rural terrain](../../scripts/dusk_overmap/rural.js). Vary spacing, density and species
  to fit the landscape. Keep trees clear of doors, signs and neighboring structures.
- Use a white cross for healthcare, with green behind it at hospitals. Never use a red
  cross. Use orange accents for emergency facilities and a gold star for military sites.
- Use the shared industrial perimeter and gate for activity yards. Reserve hazard markings
  for hazardous facilities. In [mine artwork](../../scripts/dusk_overmap/facilities.js),
  keep the surface headframe upright and reserve the underground pickaxe for key locations
  such as shaft access and level changes. Leave ordinary passages easy to trace.

**Separate height from perspective.** Keep the overhead view. Show a little of the side of
tall structures and exaggerate it only when the tower or supports make the site recognizable.
For [elevation overlays](../../scripts/dusk_overmap/elevation.js), preserve the ground-level
design and outline the structure at occupied levels. Exclude paths, trees and parking from
the structure mask. The renderer dims what lies below and shows white chevrons when more
known levels remain above. Check a mixed-height block at street level, partway up, at the
roof and above it. Avoid upper-floor grids that replace the recognizable silhouette.

**Test recognition before revealing labels.** Mix the proposed art with similar destinations
in a neighborhood. Ask someone to identify the purpose and front at 32 pixels per cell,
then repeat at 16. Use 64 to diagnose lost details. If two places with the same symbol
merge, strengthen the architecture first. If the building type reads but the goods are
unclear, simplify or enlarge the symbol. Repeat the comparison after revisions.

### Rebuild the overmap

Run the [generator](../../scripts/dusk_overmap/generate.py) from the checkout root with
Node.js 22.2 or newer and Python 3.10 or newer with Pillow. Keep the generated local Dusk atlas in
place. It supplies the ASCII fallback sheet and art for dropped-item notes.

```sh
python3 -B scripts/dusk_overmap/generate.py
```

Each run prints its own output directory under `out/`. Check `coverage.csv` for terrain
lookups, `reuse.json` for shared designs, `placements.json` for site coordinates and
variants, and `note_exceptions.json` for missing sources. Compare
`district.png` and the fixed floors and modular chunks in `proofs/` with the intended
designs. Use `navigation.png` to compare marker contrast across backgrounds,
`connections.png` for all 16 network masks and `weather.png` for weather states.
These sheets use the first visual variant. Areas
outside the footprint stay blank. Procedural joins, large expanding sites, nested
placements and seasonal or built-in overrides need separate review in the game.

The [drawing sources](../../scripts/dusk_overmap/) run in the order listed in
`generate.py`. Use `claim` for unassigned IDs and `replaceArt` for deliberate overrides.
For a fixed location, use [illustrate](../../scripts/dusk_overmap/sites.js) to draw
one composition across the occupied floor closest to ground level. Coordinates start
at the top left of its bounding box in pixels. The generator cuts 32 × 32 pieces and
undoes the placement rotation for each one. Use `include` to limit the design to
publicly identifiable terrain. Repeated IDs retain their existing art unless listed
in `modules`, which uses the first occurrence as the shared design. Check
`illustrations.json` for newly painted IDs, earlier sites that supply shared pieces,
and retained cells. Inspect the full assembled previews in `proofs/` for each variant.

The [footprint generator](../../scripts/dusk_overmap/footprints.js) simplifies terrain
rows from the first available layout into roof shapes. Inspect entrances and borders,
especially where rooms vary. Add distinct landmark illustrations or modular pieces if
the outline obscures the function or exposes something hidden. Keep route markers and
notes separate. Ordinary terrain is opaque to avoid revealing an unseen lower level.

Run `python3 -B scripts/dusk_overmap/generate.py --install` to rebuild and copy the
verified sheets and configuration to `gfx/cataclysm_dusk_overmap`. The tool checks
packed pixels and mappings. Review the trailer park lane, the hive, the prison, the military
base perimeter and the gaps around the nuclear plant in a loaded world. Check marker contrast,
rotated sites, partial reveal, and weather after
[refreshing the assets](../../build-scripts/README.md#refresh-browser-assets).

Review every new or changed multi-OMT footprint before merging, even when it only reorders
IDs with existing art. Check connected parts and other sites that share the changed pieces.
Use the [Dusk validation guide](dusk-validation.md) to generate and record the review.

### Known limits and future locations

A repeating terrain ID such as `hive` cannot select a unique center. Use seamless modules and
record cases where a different center would help. Favorite-item notes use the reserved
`dusk_item_<item_id>` artwork prefix. The local sprite can supply the marker without
occupying a terrain key. A rock note can show the item while underground rock keeps its
terrain sprite. A user-entered note can use a custom glyph or a sprite ID.

Keep the existing single mobile home, three-cell trailer park and modular park
distinct. A compact park with multiple trailers in a single cell would require
separate location design, placement and artwork in a future batch.

## Review a batch

1. Start with representative scenes. Check daylight, dim light and remembered terrain in
   a furnished house, a street and a shop. Check loose items, visibility through openings,
   threats and worn or wielded equipment. Compare the
   [generated map](game-inspect.md) with the rendered scene.
2. Extend one family at a time. Give contributors distinct IDs, the same reference scene,
   and shared base sprites. Include connectivity, animation, seasonal changes and tint masks
   in the scope when they affect the visible state.
3. Regenerate the shared atlases once the source changes are assembled. Compare the mappings
   and named artwork. Count unique drawings separately from the IDs and states they cover.
4. Run the [coverage and footprint checks](dusk-validation.md). Review the generated proofs.
   Refresh browser assets and compare the result at gameplay scale.

## Inspect packed art

Use `scripts/tileset.py` to inspect named tiles or work with an isolated fixture. Install
Pillow in a virtual environment using [`scripts/requirements.txt`](../../scripts/requirements.txt).
Make a scratch copy before unpacking. The tool writes beside its input.

```sh
# Compose individual sprite files and tile entries into tile_config.json and tilesheet PNGs.
python3 scripts/tileset.py --pack path/to/unpacked-tileset

# Write the composed output to another directory.
python3 scripts/tileset.py --pack path/to/unpacked-tileset /tmp/composed-tileset

# Decompose a copy of the local Dusk atlas for inspection.
mkdir -p out
work=$(mktemp -d out/dusk-inspect.XXXXXX)
cp -R gfx/cataclysm_dusk "$work/source"
python3 scripts/tileset.py --unpack "$work/source"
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
shape. Check that the selected modifier changes the intended layer while other overlays remain aligned. The UV mapping should describe the same pose as the base sprite
that it modifies.

An offset texture starts neutral and its red and green channels shift the sampled
coordinates. A normalized texture describes absolute UVs. Compare the mapping with the rendered pose to verify its effect.

| Pose       | UV map                                 | Result                                         |
| ---------- | -------------------------------------- | ---------------------------------------------- |
| Standing   | ![Identity UV](assets/uv_identity.png) | ![Standing](assets/uv_identity_result.png)     |
| Crouching  | ![Crouching UV](assets/uv_crouch.png)  | ![Crouching](assets/uv_crouch_result.png)      |
| Lying down | ![Lying UV](assets/uv_lying_down.png)  | ![Lying down](assets/uv_lying_down_result.png) |

Recompose and inspect standing, crouching, and lying-down sprites in the browser. Check both
the base sprite and the result with the intended overlay enabled.
