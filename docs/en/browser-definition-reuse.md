# Reusing definitions across browser sessions

The lifecycle benchmark measured roughly 716 ms of JSON registration and 1,144 ms of
finalization. The finalization span includes the tileset callback that runs during mapgen
weight calculation. Those numbers cover more than file reading or JSON parsing, and the
tileset work should be counted separately when estimating a definition cache's benefit.
See the [browser lifecycle benchmark](browser-lifecycle.md) and
[tileset loader](../../src/sdltiles.cpp).

## Where reuse stops today

New games and loads from the title screen both activate the world and run `game::setup()`.
The content loader resolves the ordered pack selection, unloads its registries, loads saved
artifacts, and registers and finalizes the definitions with the new Lua state. Returning to
the title runs `discard_game_session()`, which drains map workers and clears the dimension
buffers and live entities before unloading the definitions they reference. Quickload uses
`setup(false)` after checking the saved pack order. That path keeps the definitions and Lua
VM of the active world and still reads the character save. Its scope is an in-session reload.
See [new-game setup](../../src/main_menu.cpp), [save loading](../../src/game/save_load.cpp),
[session teardown](../../src/game.cpp), and [content initialization](../../src/init.cpp).

| State                                  | Consequence for reuse                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| -------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Lua callbacks and closures             | Preload registers functions and hooks before JSON loading. Item, monster, bionic, and other definitions resolve references to callback actors owned by the current VM. The bundled preload closures capture the per-pack runtime and storage tables. Save restoration deserializes into the current storage tables and runs load hooks. Reusing a VM between worlds would carry Lua globals, closures, and hook state across sessions. Replacing it requires rebuilding the callback links. See [Lua lifecycle](../../src/catalua.cpp), [bundled preload](../../data/json/preload.lua), and [item finalization](../../src/item_factory.cpp). |
| Saved artifacts and runtime item types | `artifacts.gsav` populates the item factory's runtime registry before authored definitions finalize. Gameplay can add more artifacts, and even missing-item lookups can add runtime entries. The artifact writer enumerates that registry. Carrying it across worlds could retain an old type under the same ID or write an old world's artifact into the next save. See [artifact persistence](../../src/artifact.cpp) and [item registry](../../src/item_factory.cpp).                                                                                                                                                                     |
| Registries and world options           | Finalization wires IDs and references into current registries, mutates derived data, and resets the zone manager. Mapgen setup resolves terrain, furniture, traps, item groups, and nested definitions. The loader also caches balance values after the new world's options are active. A matching pack order alone leaves registry identity, world options, and session state unaccounted for. See [finalization](../../src/init.cpp), [mapgen setup](../../src/mapgen/mapgen.cpp), [world activation](../../src/worldfactory.cpp), and [balance options](../../src/options.cpp).                                                           |

## Immutable cache prototype

Prototype a cache of immutable JSON structural indexes for packaged definitions. Extend
the existing reuse of structure during loading and finalization across sessions: retain
file bytes and read-only object/member offsets, and open fresh streams and parser state on
each use. Use the data package fingerprint and index format version as the key. If the
product also contains a combined traversal, include the ordered resolved pack selection
and its interaction files. Preserve canonical file and object order. See
[stream reuse and file traversal](../../src/init.cpp) and [memory streams](../../src/utils/memory_stream.h).

Run the normal registration and finalization path against those inputs. A cache hit still
creates fresh Lua tables, runs scripts, restores artifacts, and resolves registry references
against the current session. Use the source path on a cache miss, version mismatch, or invalid
index. This prototype can measure how much of the observed time comes from repeated structural
scans. Skipping registration or mapgen binding would require a separate authored-only format
with symbolic IDs and explicit reconstruction of session-local references.

Compare cache hits and misses for two worlds with matching packs and different options, saved
artifacts, and Lua storage. Include a different pack selection and a return to title after a
failed load. Check definition and callback parity, artifact isolation, and retained memory
alongside registration and finalization time.
