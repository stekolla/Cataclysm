# How the browser renders map tiles

Use this guide when drawing or reviewing Dusk artwork for **Cataclysm: Fault Lines**. For
source files, palette guidance and packing, see
[Change the bundled tileset](change-the-bundled-tileset.md).

## Start with the unlit art

The browser [computes sight and light on the CPU](../../src/compute/compute_backend.h).
The [tiles build](../../CMakeLists.txt) enables the dynamic atlas by default. SDL draws the
selected sprites, filtered and tinted as needed. A full-color sprite must work on its own at
midday. Changing the hour does not apply a continuous sunset gradient to the map.

Use value, outline and negative space to distinguish a door opening, a broken part, a loose
item and a threat. Restrict permanent shading to the material, recesses and tight contact
shadows. A painted pool of light would survive a power failure. A long painted shadow would
rotate with its sprite and could point against the sun. A bright pixel emits no light by itself.

## What reaches the player

[Map cache construction](../../src/map/map.cpp) and the [light map](../../src/map/lightmap.cpp)
answer three different questions before sprite selection.

1. **What blocks light and sight?** `map::build_map_cache` prepares outside, floor and
   transparency information, including vehicles. Terrain, furniture, fields and weather
   affect transmission. Player-specific sight adjustments can change the view through a gap.
   Transparent pixels in a PNG have no effect on these calculations.
2. **How much light reaches a cell?** [Natural light](../../src/game.cpp) includes
   [time, season and moonlight](../../src/calendar.cpp), weather, lightning and special
   events. `build_sunlight_cache` descends through z-levels, accounting for floors and
   vehicle cover. Daylight can spread through openings. Local sources include terrain,
   furniture, fields, creatures, carried and dropped items and vehicle lights. Point lights,
   directed beams and arcs propagate through the map. Source strength and ambient light
   are tracked separately.
3. **How much detail can the observer see?** `build_seen_cache` uses shadowcasting for
   sight. Mirrors and cameras can extend it. `apparent_light_helper` combines the better
   of ordinary sight and camera visibility with attenuation and local light. On an opaque
   surface it samples visible, transparent neighbors on the observer's side or seen by a
   camera. A lit room behind an opaque wall does not automatically light the near face.
   `apparent_light_at` also considers perception, range scaling, detail range, impairment,
   the observer's vision threshold and clairvoyance. The same cell can look different
   from another position.

## Which shadows belong in the art?

| Source           | Effect                                                                                                                                                                                                                                                                                                                                  |
| ---------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Shadowcasting    | Rays determine where sight or local light reaches. A door can block a beam when angled sunlight is off.                                                                                                                                                                                                                                 |
| Angled sunlight  | The [performance option](../../data/json/options/performance.json) `FOV_3D_OCCLUSION` defaults off. When enabled during daylight, sky tests consider floors and opaque cells. Shadows fall west in the morning and east in the afternoon. Length is limited at low sun angles. Scattered and artificial light can still reach the cell. |
| Low-light filter | The renderer calls this effect `shadow`. It reduces the value of a visible sprite and removes hue.                                                                                                                                                                                                                                      |
| Contact shadow   | A short, translucent patch can anchor actors at their feet. The renderer draws the patch with the associated layers. It projects no per-sprite silhouette onto neighboring cells.                                                                                                                                                       |

If a sprite needs a contact shadow, align a reusable patch to its feet. Leave it off clothing
and weapon overlays so equipping several items cannot stack several shadows.

## Visibility, memory and darkness

[map::get_visibility](../../src/map/map.cpp) converts the cached level to a visibility
state. [cata_tiles::draw and apply_vision_effects](../../src/cata_tiles.cpp) decide which
layers to queue. These are the ordinary local-map cases before special senses and overrides.

| Cached level    | What the observer gets                                            | What the tileset supplies                                                           |
| --------------- | ----------------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| `LIT`, `BRIGHT` | Clear detail. Both normally use the same full-color path.         | Normal art, including any masks.                                                    |
| `LOW`           | Clear detail with reduced values and no hue before colored light. | The same art, converted by the renderer.                                            |
| `BRIGHT_ONLY`   | A light is perceptible without revealing the live contents.       | `lighting_lowlight_light`, or `lighting_boomered_light` with bile obscuring vision. |
| `DARK`          | No ordinary detail.                                               | `lighting_lowlight_dark`, or `lighting_boomered_dark` with bile obscuring vision.   |
| `BLANK`         | Hidden.                                                           | `lighting_hidden`.                                                                  |
| `MEMORIZED`     | A separate redraw of remembered information when enabled.         | Normal art under the selected memory filter.                                        |

The five `lighting_*` entries are **drawn assets**. They are distinct from pixel filters.
The default `lighting_hidden` is opaque. The dark and light `lighting_lowlight_*` variants
use alpha 204 and 191 respectively on a 0–255 scale. Treat these as reference values.
Check their opacity and edges against unseen space, memory and vertical openings. Empty
unknown space, a known room in memory and an illuminated cell beyond detail range should
remain distinguishable.

[Map memory](../../src/map_memory.cpp) stores an ID, subtile and rotation for terrain and
a separate tile record for an overlay. It does not store a screenshot or an inventory.
Terrain marked `NO_MEMORY` or `Z_TRANSPARENT` has special clearing rules. Furniture,
detectable traps, displayed fields and stationary parts can occupy the overlay slot.
A later write can replace it. Loose items, their stack marker and ordinary creatures
do not persist in this way. Special vision can draw `infrared_creature` or another
indicator without revealing the scene.

An older save may remember only a symbol. With map memory enabled, a gray marker
shows that the location is known until the player sees it again. Its shape and color
are independent of the symbol and the hidden terrain. A saved terrain or overlay ID
takes precedence over a legacy symbol. Travel and autodrive recognize all three
forms of memory, even when the player hides the memory layer.

Vehicles have an exception for graphical memories. When an invisible position is queued and a live vehicle is
present, `draw_vpart` can draw its current selected part through the memory filter. It
can also fall back to a saved part when no vehicle is present. Moving vehicles clear
remembered overlays on visible draws. Check a parked vehicle, a moving one and its old
position separately. Preserve stable lookup keys so existing saves can redraw memory.

## From a cell to a stack of sprites

The [local map renderer](../../src/cata_tiles.cpp) searches downward through openings,
then draws from lower levels upward in screen rows. For each row it draws terrain and
zone coloring, then furniture, graffiti and traps. The next passes draw fields and items,
vehicle parts, then creatures. Zone marks follow. Sound markers, combat
animations, weather, targeting and cursor art have their own passes. Weather can also
apply a translucent color over the viewport.

- **Ground and structures.** Neighbor connections determine a subtile and rotation.
  In `get_rotation_and_subtile`, south, east, west and north contribute bits 1, 2, 4
  and 8. The 16 combinations use `unconnected`, `end_piece`, `edge`, `corner`,
  `t_connection` and `center`. Test boundaries with unseen neighbors and partial
  memory. Stage multi-cell furniture through the rules that actually select its pieces.
  Weighted variants alone cannot coordinate the halves of a bed.
- **Fields and loot.** `draw_field_or_item` checks the field's `display_field` and
  `display_items` separately. Ordinary loot requires a visible cell and
  [item access](../../src/map/item_visibility.h). Open surfaces show the uppermost
  item. Containers require adjacency, including diagonals and the same cell. Sealed
  containers suppress the contents. Multiple entries add `highlight_item` after a
  successful item draw. Charges are not the stack count. Mannequins have a separate
  clothing path. Keep collectible objects off permanent furniture art.
- **Vehicles.** The [displayed part](../../src/vehicle/vehicle.cpp) depends on the
  mount's installed parts, their draw priority and the viewer. The [display ID](../../src/vehicle/vehicle_display.cpp)
  can use a proxy. A view from above can select the roof and sample exterior lighting.
  The renderer requests `vp_<id>`, chooses `open` before `broken`, and reduces the
  displayed direction to a four-way sprite orientation. An angled vehicle can occupy a
  different footprint. Nonempty cargo uses `highlight_item` even for one item.
  Keep this cue neutral. Test [vehicle interaction](../../src/vehicle/veh_interact.cpp) too.
- **Characters.** Test `player_male`, `player_female`, `npc_male` and `npc_female`
  with both facings. Worn and wielded items, mutations, effects and bionics use ordered
  overlays. Lookup tries a sex-specific key then a generic key and can follow item
  resemblance. Missing overlays can simply disappear. Check rider art, attitude and
  `_sees_player` indicators separately. Keep gear removable from the base silhouette.

## Lookup, color and depth

1. **Resolve a key.** `find_tile_looks_like` tries the seasonal or ordinary key and
   category-specific resemblance chains with a bounded search. A missing specific
   corpse can use the generic corpse. `tile_type_search` also handles category-specific
   defaults such as the ordinary bullet. Unresolved world sprites use one opaque
   magenta-and-black checkerboard generated at the tileset's cell size. The loader
   appends it after checking authored sprite indices. A missing transparent variant
   uses the normal sprite first. Optional overlays that check for a key directly can
   still be absent. Player note symbols and scrolling combat text remain annotations.
2. **Choose the state.** The loader expands `additional_tiles` for a multi-tile key.
   Integer arrays select orientations. Weighted entries select variations and can
   contain orientation arrays. Idle animation uses weights as frame durations. The
   seed depends on the category, for example a map position or vehicle mount. Variation
   must preserve the meaning of the cell.
3. **Compose the layers.** Background precedes foreground. Sheet dimensions, anchor
   offsets, pixel scale and accumulated `height_3d` affect placement. The foreground
   can raise later draws. A single foreground can be rotated or flipped. Multiple
   images select the appropriate orientation. [Nearest-neighbor sampling](../../src/sdl/dynamic_atlas.cpp)
   makes thin marks vulnerable at reduced zoom. Test tall art one row in front of an
   actor. Near-camera retraction and `_transparent` lookup are display options, distinct
   from simulated sight. The loader currently resets the tileset's `zlevel_height`
   and retraction distance defaults. Verify actual placement in the browser.
4. **Apply material color.** [Tint lookup](../../src/cata_tiles_color.cpp) can use flags,
   definitions, tile or item variables, field color, vehicle paint and character tint
   pairs. Match tint masks to each layer's variation weights and orientation counts.
   In the default tint blend, red controls the blend amount, green affects saturation
   and blue affects value. Other modes differ. Protect outlines, glass and highlights.
5. **Select a visual effect.** In `draw_sprite_at` the priority is memory, ordinary
   goggles, enhanced goggles, static lower-level coloring, underwater, low light, normal.
   Goggles and water require an eligible draw. Ordinary monster, character and clothing
   draws bypass those switches but can still receive low-light grayscale. The item
   highlight requests `LIT` independently. The dynamic atlas applies material tint,
   then the selected effect, then any enabled UV remap. The atlas caches the result.
6. **Apply colored light and depth.** Colored lighting is enabled by default in the
   [browser options](../../src/options.cpp). The CPU keeps the highest packed
   intensity and color value at a cell. Overlapping colors compete for this slot.
   Eligible normal and grayscale sprites receive a second additive draw of the same
   texture modulated by the source color. Dark pixels gain little from this pass
   and bright pixels can clip. Memory, independent previews,
   overmap terrain and weather are excluded. Open air and covered vehicle parts have
   special checks. With the default dynamic z effect, a cyan silhouette is overlaid
   with increasing opacity for lower levels. The first level below uses alpha 48,
   then each level adds 24 up to 192 on the local map. Static mode uses a fixed treatment.

The [pixel filters](../../src/sdl_utils.cpp) use an [integer RGB average](../../src/sdl_utils.h).
Low light keeps roughly five eighths of that average. Darkened memory keeps about one
third of each channel. Default sepia memory maps the average through a power curve
between two brown tones. Black is preserved. Underwater effects reduce red most.
The dynamic atlas uses configured normal and enhanced goggle colors with different
brightness for low and brighter light. Applying one filter to a finished scene misses
the per-layer exceptions, opacity, lighting and visibility decisions.

## Other views to check

The browser draws the local map and full overmap through their tile contexts.
[Targeting and animation](../../src/animation.cpp) queue highlights, cursors, paths and
effects in map coordinates. [Input](../../src/input.cpp) uses the local context’s projection for
directional movement. Pointer selection uses the projection of the selected map.
The headless test backend skips world drawing.

The [viewport](../../src/ui/map_viewport.h) uses logical pixels for drawing and scales
the bounds for pointer events. The [hybrid HUD](../../src/ui/hybrid_hud.h) reserves one
row above the local view and two below. A left sidebar also shifts the origin by its
width in text cells. Zoom changes the tile size. The right and bottom edges are outside the view.
[SDL map drawing](../../src/sdltiles.cpp) uses the local camera for terrain and a separate
cursor for the overmap.

After changing the layout, check the same tile by mouse and keyboard with the sidebar on
each side. Pan the overmap, resize it, close it and check the local zoom. Cover the minimap
with a dialog and verify that closing the dialog restores it.

The [overmap UI](../../src/overmap/overmap_ui.cpp) supplies the current view to the
renderer. Marked paths use light blue highlights, debug NPC routes use red and a
selected zone uses yellow. Land-use codes, scent strength and grid numbers are text
overlays on the terrain sprites. Grid numbers stay stable while panning. Active grids
have yellow highlights and inactive grids have blue highlights.

The [overmap renderer](../../src/sdltiles.cpp) loads a separate Dusk atlas with its own
terrain type IDs, connections, roads, weather, notes, path and mission markers. Favorite-item
notes use a dedicated sprite key so artwork for terrain with the same ID stays intact. Explored terrain can
use the low-light filter. Transparent overmap tiles can expose levels below them.

The [sidebar](../../src/panels.cpp) gives spare rows to the message log when the minimap
is hidden or space is tight. The minimap clips a terrain-only view of the same overmap
atlas to the sidebar and restores the full map zoom after drawing. **Graphics → Minimap
zoom** selects 32 or 16 pixels per overmap tile. **Show minimap** sets the saved preference.
The **Toggle Minimap** action changes visibility during play. The overmap player sprite
stays centered as the terrain scrolls.

The minimap and **Threats** share sightings on the player's level. Filled diamonds mark
hostiles, hollow diamonds mark neutral creatures, and circles mark friends. A cluster
shows its count and prioritizes the hostile marker. The sidebar groups hostile monsters
by type and lists hostile NPCs individually. Each row shows the nearest member's sprite,
range in map squares, and bearing. Unused rows go to the message log.

A character preview bypasses local
light sources. A [map editor preview](../../utilities/map-editor/frontend/src/renderer.ts)
can check a footprint or seam, but cannot establish the player's sight or lighting.

For coverage and illustration review, see [Dusk validation](dusk-validation.md).
