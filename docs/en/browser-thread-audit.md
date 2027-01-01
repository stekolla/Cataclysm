# Browser C++ thread pool audit

The browser game normally builds without pthreads, so the [C++ pool](../../src/thread_pool.cpp)
has zero workers. The experimental `wasm-pthreads` preset lets the local browser harness request
zero, one, two or four workers. The zero-worker case measures the shared-memory build, including
threaded SDL and SQLite configuration, before dispatching parallel game work.
[The browser harness](../../scripts/browser-harness.mjs) reports the selected preset and whether
Chromium provides isolated shared memory.

## What the pool guarantees

The [pool contract](../../src/thread_pool.h) keeps Lua, SDL rendering and most operations on
`safe_reference` with the game thread. `parallel_for` and `parallel_for_chunked` wait for every
job and execute serially if called from a pool worker. Direct submissions return futures and need
their own check before a worker waits on more work from the same pool.

Several call sites use blocking waits from the game thread. For the browser experiment, check
whether workers can complete without a browser operation that needs the waiting thread. The
existing [Wasm configuration](../../build-scripts/Emscripten.cmake) uses JSPI for browser waits.
The [browser storage bridge](../../src/platform/browser_storage.cpp) waits for the IndexedDB
flush. A successful standalone pthread task does not exercise those boundaries.

## Paths to measure

| Workload                | Existing boundary                                                                                                                                                                                                                    | Browser and correctness checks                                                                                                                                                                                                        |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Content initialization  | [Mapgen setup](../../src/mapgen/mapgen.cpp) groups JSON definitions by source file. The owner also parses files, then joins all jobs and runs the rest of setup in order.                                                            | Measure file access and parsing together. Check matching registered definitions and errors, including a failed parse.                                                                                                                 |
| Image loading           | [Tileset image loading](../../src/cata_tiles.cpp) and [loading screens](../../src/loading_ui.cpp) can decode surfaces on workers. The game thread consumes the surfaces.                                                             | Separate decode, file access and texture upload. Check SDL compatibility and peak memory when decoded images queue up.                                                                                                                |
| Monster decisions       | [The turn loop](../../src/game.cpp) computes plans in batches and applies them in game order.                                                                                                                                        | [Planning](../../src/monmove.cpp) can draw from worker-local random state. Those rolls can change decisions and shift the serial random sequence. Preserve the same rolls and their order before recommending this path for gameplay. |
| Lighting and visibility | [Lightmap](../../src/map/lightmap.cpp), [shadowcasting](../../src/math/shadowcasting.cpp) and [map caches](../../src/map/map.cpp) divide work by map sections or levels. Their callers wait for the results.                         | Compare gameplay visibility, including what creatures see and what can be targeted. Allow tolerances only in results used exclusively for display.                                                                                    |
| Scent                   | [Scent diffusion](../../src/scent_map.cpp) partitions columns and joins each pass before starting the next.                                                                                                                          | Compare full scent grids and turn latency. Small batches may cost less to run in place.                                                                                                                                               |
| Local exploration       | [Submap loading](../../src/map/submap_load_manager.cpp) preloads saved data and prepares eligible lazy map jobs. [Mapgen](../../src/mapgen/mapgen.cpp) defers Lua hooks to the owner and can decline to run a job on a worker.       | Check the cost of waiting at the travel boundary. Compare maps and hook order after reloading or changing worlds. The [game session teardown](../../src/game.cpp) drains lazy loads before dropping their state.                      |
| Overmap work            | [Batch generation and location search](../../src/overmap/overmapbuffer.cpp) use the pool in applicable paths. The primary world follows the [regional planner](../../src/overmap/regional_plan.cpp) after its plan is ready.         | Measure authoritative planning separately. Activating the pool does not automatically parallelize unique site reservations, start selection or quest planning. Compare planned sites and physical crossings across schedules.         |
| Saves                   | [Map saves](../../src/map/mapbuffer.cpp) can process distinct tiles in parallel. [Submap](../../src/map/mapbuffer_registry.cpp) and [overmap](../../src/overmap/overmapbuffer_registry.cpp) registries can save multiple dimensions. | Time serialization separately from storage flush. Test under real IndexedDB persistence with a multi-dimension save, then reload and compare state.                                                                                   |

Independent workers are useful for comparing jobs that can consume a snapshot, such as terrain
sampling or image decode. A live-state comparison must time extracting inputs, transferring data,
running the job and applying the results. The same fixture and output checks apply to both
approaches. Record when a comparison uses a sampled workload in place of a production call site.

## Before adopting a path

- Check startup, input through the next frame, map transitions, saving and reloading locally.
  Detect timeouts and retain logs. Keep the ordinary browser build available as the control.
- Run identical inputs across worker counts and completion orders. Compare gameplay and persistent
  state exactly and check failure, cancellation and stale results.
- Measure the player-visible wait and peak memory. Attribute overhead to startup, scheduling,
  synchronization, transfer or storage when the evidence supports it.
