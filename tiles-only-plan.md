# Cataclysm: Fault Lines — tiles-only world rendering

Historical implementation plan against `b5634bb7`. The follow-up migration replaced
catacurses with the [shared text grid](docs/en/ui-components.md#draw-a-component-on-the-text-grid).
[Dusk](docs/en/change-the-bundled-tileset.md) now supplies both maps. The remaining
sections describe the original plan, including the retired pack choices.

The browser already builds with
`TILES` enabled. The remaining work is to guarantee graphical world rendering when
settings, assets or individual sprite lookups fail, then remove the redundant paths.

## Scope and decisions

- Both the local map and full overmap use graphical tiles, including when art is missing.
  A glyph baked into an ASCII sheet still counts as glyph fallback. Text that conveys
  information to the player, such as a note label or damage number, remains text.
- Keep Undead People as the default for both maps. Keep Dusk selectable for the local map.
  Only offer sets that support the requested view. For the current preview, use Undead
  People for the overmap. Do not silently mix its individual sprites into Dusk.
- Preserve character-cell menus, HUD, ASCII artwork, the vehicle interaction diagram,
  pixel minimap, text overlays and keyboard controls. Keep the Linux test backend and
  catacurses for now. Removing them is a separate project.
- Preserve world IDs, JSON symbols, mapgen keys, colors, map memory and browser storage.
  Map generation, line of sight, lighting, loot and balance stay unchanged. An incomplete
  tileset can ship with intentional graphical substitutes. Invisible hazards cannot.
- Distinguish three failures. Missing individual art needs a graphical substitute.
  An unusable tileset needs a working tileset. If no usable set remains, show a recovery
  message before entering the world and keep the save intact.

## Baseline before implementation

[Options](src/options.cpp) default both map modes to tiles, but users can turn either
off. [SDL startup and rendering](src/sdltiles.cpp) and options refresh can also disable
tiles after failures. The browser can therefore reach text rendering even with the
graphical build. [World loading](src/tileset_loading.h), [debug reload](src/game.cpp)
and settings refresh have distinct paths. Local and overmap contexts can alias.

[Sprite resolution](src/cata_tiles.cpp) searches seasonal and ordinary keys and bounded
`looks_like` chains. It can then derive a glyph from game data, try colored and generic
ASCII sprites, and finally search `unknown_<category>_<subcategory>`,
`unknown_<category>` and `unknown`. Some layers bypass this search. Loading currently
warns about missing `unknown` and lookup can return no drawable result.

Static diagnostics on the checkout covered 6,500 item and monster IDs in `data/json`.

| Sources scanned                             | Direct | Variant only | Only via resemblance | Unmatched |
| ------------------------------------------- | -----: | -----------: | -------------------: | --------: |
| Undead People base                          |  5,441 |            1 |                  853 |       205 |
| Undead People and default tool search paths |  5,721 |            2 |                  731 |        46 |
| Dusk base                                   |  4,186 |            0 |                  789 |     1,525 |

Reproduce from the repository root.

```sh
python3 scripts/tileset_missing_items.py --looks-like --tileset gfx/MSX++UnDeadPeopleEdition --limit 2
python3 scripts/tileset_missing_items.py --looks-like --limit 2
python3 scripts/tileset_missing_items.py --looks-like --tileset gfx/cataclysm_dusk --limit 2
```

The middle scan includes `data/json/external_tileset` and `data/mods`. It can count art
that is inactive or incompatible at runtime. None of the scans establishes whether a
ground item draws, measures every layer or counts occurrences in play. Use the results
to prioritize investigation. Do not make a zero unmatched count the release criterion.

## Delivery sequence

The first change combines the category safety fix in step 1 with the shared marker in step 3.
Dusk artwork is being handled separately and does not gate the renderer work.
Keep the existing display choices
through steps 1–4. Remove them together once both views pass their checks.

### 1. Make missing art observable and safe

Start in [the category enum](src/cata_tiles.h) and [tile_type_search](src/cata_tiles.cpp).

- Fix the category table first. The enum has 15 values but the 14 names stop at
  `C_OVERMAP_WEATHER`. A missing `C_OVERMAP_NOTE` can index past the table. Add the
  note mapping and a compile-time count check. Exercise a missing note with no glyph.
- Extend the existing **Reload tileset and show missing tiles** report. Distinguish
  direct or seasonal, resemblance, special default, shared
  fallback and unresolved. Record the actual resolved key as well as the requested key.
- Add opt-in development counters at draw time for paths the registry report misses.
  Include active set, view, layer, category, requested key, result and count. Aggregate
  repeated misses and reset on reload. Keep normal rendering free of per-frame logs.
  Separate intentional hidden layers and optional probes from genuine failed draws.
- Capture identical browser snapshots before changes. Include shelter, street, grocery,
  vehicle, combat, an overmap with notes and a remembered area. Record visible misses,
  initial load time, redraw time and atlas size for the default pair and Dusk local.
  Use [generated-map inspection](docs/en/game-inspect.md) to identify visible entities.

**Gate.** A reviewer can explain which visible things show the marker or disappear,
including overlays that never reach the main resolver. The missing-note case is safe.

### 2. Guarantee a working graphical context

Use [the existing tileset loading functions](src/cata_tiles.cpp) for selection and
validation. Keep SDL resources with the renderer and option persistence with options.

- Resolve saved IDs against packaged assets and supported views before precheck.
  Prefer existing descriptor metadata if sufficient. Otherwise add a small explicit
  view capability to the bundled descriptors and filter the two selectors separately.
  Stale IDs and Dusk assigned to the overmap should recover to the bundled default.
- Use one recovery policy for startup precheck, ahead-of-time decoding, full world
  load with active content, settings changes and forced reload. Precheck validates
  metadata only. Full loading must validate dimensions, sheets and required drawable
  fallbacks after overlays are applied. Reject a missing or unusable final marker.
- Reuse the loader's existing load-then-swap behavior. Stage changes to context aliases,
  overlay ordering, projection, zoom and selected IDs until the requested pair works.
  Reuse unchanged contexts and share one for matching selections. Avoid two copies of
  the default atlas when only the overmap changes.
- On a failed switch or reload, retain the last working pair and restore displayed
  settings and zoom. On cold start, retry the affected view once with the bundled
  default. Avoid retrying the same broken default. If recovery fails, identify the
  failing set and asset and offer retry or return to the available startup UI.
  Never clear browser storage, enter a partially initialized map or disable tiles.
- Keep null-context guards for early startup, teardown and tests. Rendering readiness
  and a player's choice of display mode are different concerns.

**Gate.** Exercise shared, split and reunited contexts, stale IDs, a bad preview sheet,
a failed reload and a broken default using isolated fixtures. Confirm both views still
work after recovery and an existing save reopens.

### 3. Replace glyph fallback with graphical resolution

Keep the normal successful path intact. Change the failure path in
[the tile renderer](src/cata_tiles.cpp) without editing the bundled sets.

1. Try the requested state and seasonal or base key, then the existing bounded
   category-specific resemblance chain. Preserve generic corpses, vehicle-part
   prefixes, default bullets and other special graphical defaults.
2. Use one generated magenta-and-black checkerboard for every unresolved world
   sprite. Use the resolved key for connected
   subtiles. Retain rotation, placement, tint, visibility and memory treatment.
3. Make optional lookups return a real miss before using a placeholder. A missing
   transparent variant should try the normal sprite. A missing custom note should try
   its ordinary marker. A generic marker must not count as a successful optional match.
4. Remove symbol extraction, temporary item creation solely for glyphs and ASCII
   recursion from world lookup. Audit direct tile checks and actor overlay lookup
   separately. Do not paint an opaque unknown tile over every missing clothing layer.

The marker makes gaps easy to identify without a dependency on new artwork.
Review known hazards, creatures, visibility masks, vehicle states and navigational
cues in particular. Use existing shared sprites where the game already defines a
meaningful equivalent. Keep art production separate from the renderer transition.

**Gate.** Neither view derives a world sprite from a symbol. Compare the same snapshots
and the development report. No newly invisible actor, known hazard, meaningful object,
route or objective is acceptable. Inspect placeholder legibility at normal zoom.

### 4. Preserve information unique to the old paths

- Compare [draw_ascii](src/overmap/overmap_ui.cpp) against [draw_om](src/sdltiles.cpp)
  action by action. The current tiles redraw payload passes center and blink. Trace
  land-use codes, scent debugging, distribution grids, NPC routes and marked paths,
  which have explicit logic in the text renderer. Supply missing inputs through the
  existing overmap redraw data. Render thematic layers as graphical highlights and
  retain meaningful text labels and legends.
- Verify notes with custom sprites, arbitrary user symbols and colors, label-only
  notes, cities, explored shading, hidden forest trails, weather, mission arrows,
  cross-level travel, search, terrain placement and special previews. Preserve note
  text and chosen symbols as annotations over a graphical marker where needed.
- Review [local drawing](src/map/map.cpp), [animations](src/animation.cpp), targeting,
  look-around, zone and map editors, debug overlays, footsteps, bullets, explosions
  and weather. Port any unique feedback before deleting either renderer.
- Scrolling combat text uses the ASCII atlas when `ANIMATION_SCT_USE_FONT` is false.
  Keep this intentional text working. Prefer the existing Unicode overlay for a set
  without a sheet. If retiring bitmap text later, verify spacing, direction, fading,
  non-ASCII strings and zoom before removing that preference or atlas loader.
- Keep the map font used by tiled overlay strings. Preserve box drawing, item ASCII
  art and the optional vehicle diagram. These are UI features.

**Gate.** Every retained action still has visible feedback on the graphical path.
Review before and after captures of any changed representation.

### 5. Switch profiles and protect remembered maps

- Remove `USE_TILES` and `USE_TILES_OVERMAP` from [options](src/options.cpp),
  cached options, prerequisites, change detection, character creation and debug
  output. Keep `TILES` and `OVERMAP_TILES` as selectors. Preserve independent lighting,
  preview, loading image, vehicle and state modifier preferences.
- Accept both retired keys in old profiles, including false values, without warnings
  or resetting unrelated preferences. Omit them on the next ordinary settings save.
  Verify a second launch. Avoid overwriting a valid local selection because the
  overmap selection was invalid.
- Preserve the positional symbol field in [save serialization](src/savegame_json.cpp).
  Keep the existing migration for terrain IDs in the old overlay slot. Draw known
  terrain and overlay IDs with the active set. For symbol-only cells, use a neutral
  remembered marker until seen again. Never infer a unique ID from a glyph or query
  the live hidden map to reconstruct memory. Keep unseen cells distinct.
- Audit [map memory](src/map_memory.cpp), known terrain and furniture connections,
  and autodrive. The latter currently accepts symbol memory. Check terrain-only,
  overlay-only, mixed, symbol-only and cleared cells. Keep gameplay knowledge and
  collision decisions stable. Handle unrelated memory fixes separately.

**Gate.** Clean and legacy profiles open both maps graphically. A save round trip
preserves exploration, knowledge boundaries, autodrive behavior, notes and preferences.

### 6. Delete redundant rendering and simplify SDL

- Remove browser text-world branches in map, creature, game, animation and overmap
  drawing. Preserve shared visibility, memory updates, input, timing and test behavior.
  Remove the cached mode flags and classify each `is_draw_tiles_mode()` caller.
  Keep real readiness checks and the Linux test boundary. Do not replace all calls
  with a constant or remove every compile-time `TILES` guard.
- Derive map window dimensions, coordinate transforms, hit testing and zoom from the
  appropriate local or overmap tile context. Retain isometric direction transforms.
  Check both aliased and separate contexts when switching between views.
- Remove the oversized character framebuffer and proportional invalidation once
  neither world view calls the character-window renderer. Retain ordinary UI caching
  and invalidate UI regions covered by map draws. Check modal close, resize, fullscreen,
  minimap and repeated view changes for stale pixels.
- Remove unused overmap font settings and resources only after tracing label and
  sizing consumers. Retire ASCII sheet loading and packaging only if all intentional
  text consumers have migrated. Check sprite offsets, packing tools, browser asset
  mounts and test fixtures before removing any sheet. Avoid unrelated art churn.
- Update the [rendering guide](docs/en/tile-rendering.md), [bundled art workflow](docs/en/change-the-bundled-tileset.md),
  [sprite guidance](docs/en/add-game-sprites.md) and browser smoke expectations.

**Gate.** Search for retired switches, fallback helpers and world draw entry points.
Only intentional migration, test or text uses remain. Confirm frame time, load time
and resource use against step 1. Leave catacurses removal for the next project.

## Verification and release

Use focused deterministic tests for engine behavior and browser review for art.

| Check      | Evidence                                                                                                                                                                                                             |
| ---------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Resolution | Synthetic keys cover exact and seasonal hits, bounded cycles, special defaults, optional misses, note lookup and a drawable shared marker.                                                                           |
| Lifecycle  | Extend [tile context coverage](tests/cata_tiles_iso_test.cpp) where appropriate. Verify rollback, zoom, projection and shared versus separate contexts.                                                              |
| Profiles   | Extend [browser smoke checks](scripts/run-wasm-tests.py) with legacy false flags and stale selection. Confirm expected defaults and retained unrelated preferences.                                                  |
| Memory     | Round-trip deterministic legacy and current records. Check visibility after moving out of sight, changing tilesets and reloading.                                                                                    |
| Browser    | Use [saved snapshots](docs/en/browser-snapshots.md) at minimum and normal sizes, plus wide for placement. Check daylight, darkness, memory, upper and lower floors, combat, vehicles, overmap and pointer selection. |

Follow [targeted validation](build-scripts/README.md) for each change. Format touched
files with pinned tools, verify links, check artifact freshness and compile affected
objects first. Check Docker before builds and never overlap Linux and Wasm. Estimate
pending C++ compilation before full builds and obtain approval above 50 actions.
Use Linux only for focused headless checks and Wasm for renderer and browser behavior.
Leave broad regression runs to CI. No dedicated tests for individual authored sprites.

If a release check fails, hold the switch or revert the affected change. Keep the old
save layout and stable asset IDs throughout so rollback requires no storage reset.
