# Content initialization and world ownership

A full world load rebuilds definitions. Quickload keeps them within the current session.
This distinction protects saved artifacts, Lua callbacks and references to registry entries.
The [browser lifecycle benchmark](browser-lifecycle.md) measures the cost of each phase.

## Where reuse stops today

New games and loads from the title screen both activate the world and run `game::setup()`.
The content loader resolves the ordered pack selection, unloads its registries, loads saved
artifacts, and registers and finalizes the definitions with the new Lua state. Returning to
the title runs `discard_game_session()`, which drains map workers and clears the dimension
buffers and live entities before unloading the definitions they reference. Quickload uses
`setup(false)` after checking the saved pack order and character file. That path keeps the definitions and Lua
VM of the active world and still reads the character save. Its scope is an in-session reload.
See [new-game setup](../../src/main_menu.cpp), [save loading](../../src/game/save_load.cpp),
[session teardown](../../src/game.cpp), and [content initialization](../../src/init.cpp).

Returning to the title and restoring a validated quickload both call `game::clear_session_maps()`.
It drains pending loads, releases active regions and fire requests, detaches power grid
listeners and destroys their trackers, then clears any remaining requests such as portal
preloads. Only then does it clear the map buffers and create an empty primary grid tracker.
Travel between dimensions keeps the same session, including power links and preload requests.

| State                                  | Consequence for reuse                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| -------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Lua callbacks and closures             | Preload registers functions and hooks before JSON loading. Item, monster, bionic, and other definitions resolve references to callback actors owned by the current VM. The bundled preload closures capture the per-pack runtime and storage tables. Save restoration deserializes into the current storage tables and runs load hooks. Reusing a VM between worlds would carry Lua globals, closures, and hook state across sessions. Replacing it requires rebuilding the callback links. See [Lua lifecycle](../../src/catalua.cpp), [bundled preload](../../data/json/preload.lua), and [item finalization](../../src/item_factory.cpp). |
| Saved artifacts and runtime item types | `artifacts.gsav` populates the item factory's runtime registry before authored definitions finalize. Gameplay can register additional artifacts. The artifact writer enumerates that registry. Carrying it across worlds could retain an old type under the same ID or write an old world's artifact into the next save. See [artifact persistence](../../src/artifact.cpp) and [item registry](../../src/item_factory.cpp).                                                                                                                                                                                                                 |
| Registries and world options           | Finalization wires IDs and references into current registries, mutates derived data, and resets the zone manager. Mapgen setup resolves terrain, furniture, traps, item groups, and nested definitions. The loader also caches balance values after the new world's options are active. A matching pack order alone leaves registry identity, world options, and session state unaccounted for. See [finalization](../../src/init.cpp), [mapgen setup](../../src/mapgen/mapgen.cpp), [world activation](../../src/worldfactory.cpp), and [balance options](../../src/options.cpp).                                                           |

The [item factory](../../src/item_factory.cpp) counts only authored and explicitly registered
runtime types as valid. When [loading a saved item](../../src/savegame_json.cpp), it applies
ID migrations first. An unknown ID gets a placeholder that preserves the ID for the next
save. Placeholders live until content unload and stay out of definition checks, artifact ID
allocation and [artifact saving](../../src/artifact.cpp).

## Registration and failure boundaries

1. Resolve the selection before unloading content. Load world artifacts before registering
   authored items. Set up the Lua VM and run preload scripts before dispatching JSON.
2. Register ordinary files in pack order, then interactions. Each handler goes through the
   same duplicate check. A single JSON object and an array entry use the same dispatch and
   completion checks.
3. Cache balance options and finalize. Factories retry deferred definitions in source order.
   A pass reads a stable list while the factory appends unresolved definitions to the next
   pass. An unchanged count triggers the circular dependency diagnostic. Streams held for
   deferred loading and mapgen are released on exit from finalization.
4. Resolve remaining Lua callbacks, run finalization scripts, check consistency and run main
   scripts. Clear the active pack marker and refresh mapgen hook availability.
5. If loading the resolved selection throws, the loader unloads partial definitions before
   propagating the error. It releases Lua-backed definitions before the VM. The caller owns
   session cleanup. Failed new games remove the incomplete world. Failed title loads leave
   the saved world available for recovery.

### Quickload failure handling

[Quickload](../../src/game/save_load.cpp) checks the saved pack order and reads the
character file as a single JSON object before clearing any map buffers. Checking the
header leaves the active save version alone. A missing file or a parse error leaves the
current session playable. Valid JSON can still contain invalid game data.

Once buffers start clearing, quickload must finish setup and restore the character.
If either step fails, the game blocks saving and requests `QUIT_NOSAVED`. The
[turn loop](../../src/game.cpp) discards the session and returns to the title. A successful
quickload keeps the current Lua VM and definitions. Continue starts a fresh session.

## Single-threaded comparison

Use the [staged development build](browser-lifecycle.md#run-a-comparison) and its staging
directory. Run each revision separately, with the same language for the step labels.

```sh
bash build-scripts/run-docker.sh node scripts/benchmark-lifecycle.mjs "$stage" content 12345 >out/content-review.jsonl
python3 scripts/summarize-lifecycle.py <out/content-review.jsonl
```

Local Chromium 156.0.8078.4, seed 12345. The baseline used the development build based
on `4183ef63` with the weather reset and phase timings. Both revisions used direct reads.
Each ran twice in a fresh browser profile and reopened the save three more times per page.
The observed restore state matched across revisions. The runner also compares each warm
visit with its counterpart in the other round.

| Median elapsed time in ms                  | Before | After |
| ------------------------------------------ | -----: | ----: |
| Setup during creation (2 worlds per build) |   2355 |  2046 |
| Load after page reload (2 saves per build) |   2320 |  2230 |
| Load in the same page (6 visits per build) |   1558 |  1492 |
| Setup within warm load                     |   1349 |  1282 |
| Registration within setup                  |    533 |   515 |
| Finalization within setup                  |    574 |   578 |
| Mapgen within finalization                 |    432 |   434 |
| Validation within setup                    |    113 |    61 |
| Item checks within validation              |     62 |    13 |

These samples describe local runs. They cannot establish a startup speedup or tail latency.
Cold mapgen includes a tileset callback. Warm visits reuse the renderer. Timings overlap
their parents. The clearest change was in item validation, which fell from 58–68 ms to
12–35 ms across warm visits. The [item factory](../../src/item_factory.cpp) collects types
represented by actual ammunition once per pass. Runtime items remain excluded, and null,
unknown and unrepresented types retain their existing handling.

A retired development experiment kept 2,053 bundled streams and skip offsets between loads.
Median warm load went from 1,558 to 1,525 ms at about 60 MiB extra resident memory.
The loader now retains streams only during the current load. The path catalog still keeps
ordered file names for the lifetime of the immutable package.

## Lifecycle checks

- The [world transition replay](browser-transitions.md) compared seeds 12345 and 12346
  before and after cleanup. All ten portable state captures matched across builds. These
  cover two saved markers, three warm loads and five overmap visits.
- The [integration test](../../tests/catalua_test.cpp) named
  `content_reload_isolates_world_definitions_and_lua` switches between two disposable
  worlds. Power links, remote grid trackers and portal preloads disappear when switching
  worlds. A saved artifact and Lua storage value return in the first world. A callback
  installed at runtime disappears on each full setup. The
  [failed title load test](../../tests/savegame_test.cpp) checks the save and previous
  world selection after an error.
- The [quickload check](browser-lifecycle.md#run-a-comparison) restores a saved turn and
  character marker while retaining a Lua global and skipping content registration.
  A separate one-off check replaced
  one in-memory JSON file with a scalar. Loading reported the path and parser error and
  returned to the title. Restoring the bytes and reopening the save in the same page
  produced the same captured state as a fresh page. This exercised title recovery only.

## Multi-tile mapgen ownership

The [mapgen loader](../../src/mapgen/mapgen.cpp) registers one function per terrain grid
cell. Aliases for a cell share its function. During finalization, the loader groups pending
functions by source file and JSON object offset. It reads the object once, resolves its palette,
decodes and checks the rows, then prepares each tile from that temporary layout.

Each tile retains the pieces it uses, its own parameters and local coordinates. Explicit
placements and set operations still run through the per-tile parser. The layout goes away
after the last tile is prepared. Shared nested pieces resolve their references once per
branch on first use. They disappear with the content registries on unload.

The [grid regression test](../../tests/mapgen_function_test.cpp) exercises aliases, a
multibyte symbol at a tile boundary and an explicit placement on the adjacent tile.
The same preparation code handles single-tile definitions and editor drafts.

To audit the input shapes, project the declarations with the repository utility.

```sh
python3 scripts/data_query.py find --path data/json --type mapgen --where 'object.rows exists' --where 'om_terrain exists' --fields om_terrain,weight,disabled,method,object.rows --limit 0 --format jsonl
```

Among 3,119 JSON declarations with rows and overmap terrain, excluding disabled or nonpositive
weights, 549 multi-tile layouts account for 3,828 of 6,398 cell functions. Count one function
per grid cell, including cells with aliases. The row strings contain 3,945,777 UTF-8 bytes.
Multiplying each layout by its cell count gives 73,044,102 bytes of potential repeated row
decoding. This estimates work from source shapes, not actual bytes fetched from storage.
For example, the 128-cell layout previously decoded roughly 72 KiB of rows for each cell.
It now decodes those rows once during setup.

### Local comparison of shared layout preparation

The content benchmark above ran against `45f53826` and the shared-layout build in both
orders on Chromium 156.0.8078.4 with seed 12345. Each build had four fresh profiles and
twelve warm visits. The table reports medians in milliseconds.

| Measurement               | Before | Shared layout |
| ------------------------- | -----: | ------------: |
| New world to playable     |   6065 |          6118 |
| Setup during creation     |   2109 |          2037 |
| Restore after page reload |   2559 |          2560 |
| Reopen in the same page   |   1893 |          1700 |
| Setup during reopen       |   1295 |          1113 |
| Mapgen during reopen      |    439 |           261 |

The warm mapgen ranges were 422–571 ms before and 257–298 ms after. Creation times
overlapped. These runs cannot establish a change in end-to-end creation time or tail
latency. Captured restore state matched across builds. Median resident memory of the
largest renderer after the fourth return to the title was 1865 MiB before and 1860 MiB
after.

At seed 12345 the [inspector](game-inspect.md) returned matching previews for 4,013
grid cells and aliases after excluding generation time. The other 21 requests were
`null` cells and produced the same diagnostic in both builds.
