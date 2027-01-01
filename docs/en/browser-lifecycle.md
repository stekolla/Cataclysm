# Browser startup and world lifecycle investigation

Use the local Chromium player to distinguish three costs. How long does the player wait?
How long does the browser go without responding? How much memory remains after the work ends?
The [preparation benchmark](browser-preparation.md) compares isolated approaches. The integrated
runner below measures the real loader, game and renderer. The
[transition runner](browser-transitions.md) covers normal menu navigation and autosaves.

## Run a comparison

Use the development browser preset with the gameplay bridge. Follow the repository's
[rebuild estimate](../../build-scripts/README.md#estimate-a-rebuild) and wait for any other build.
The stage command requires a fresh destination. It applies release headers, content fingerprints
and Brotli packaging to the development player. The executable and PNG optimization settings are
still those of the development preset. Timings on loopback do not predict CDN performance.

```sh
docker ps
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-tiles --target cataclysm-tiles
stage=out/lifecycle-$(date +%s)
bash build-scripts/run-docker.sh node build-scripts/stage-web-release.mjs out/build/wasm-tiles/web "$stage"
for tier in quick faults storage verify miss sheets retention explored full; do
    bash build-scripts/run-docker.sh node scripts/benchmark-lifecycle.mjs "$stage" "$tier" 12345 >"out/lifecycle-$tier.jsonl" || break
done
python3 scripts/summarize-lifecycle.py <out/lifecycle-full.jsonl
```

Run timings without other benchmarks or builds. Record the commit, local changes, toolchain,
hardware and seed. Each row carries the browser version and payload identities. The runner
uses an ephemeral loopback server and a fresh headless Chromium profile per configuration.
Only responses from this server include the experimental loader. Production builds have no
browser timing bridge or worker sheet input. Only compare matching builds within a tier.

- **quick** runs the original Emscripten chunk collector, a direct browser array buffer read,
  and a dedicated worker per package with transferable buffers. All three install the same
  bytes using the original filesystem code. **full** adds fetch priority hints for earlier
  data and lower priority graphics, then repeats in reverse order. **extended** runs six rounds.
- **faults** forces cancellation, a worker exception, a stale identifier and a corrupted
  graphics response on both launches. This checks fallback to the original package loader.
  The digest check runs in this fault lane. Its cost is excluded from delivery comparisons.
- **storage** injects a failed filesystem flush after a turn, acknowledges the error, then
  reloads. Require the previous committed world files and character turn to survive.
- **verify** compares worker pixels to SDL before upload on both creation and restore.
  It also compares hashes of all files in the saved world directory before and after reload.
  **canvas** is a negative control that substitutes canvas readback. A pixel mismatch falls
  back to SDL and makes the verification command fail. Run this control separately.
- **miss** returns a stale identifier for one of two batches. Both times, SDL decoded the 28
  rejected sheets and the 27 remaining worker sheets matched the renderer's input.
- **explored** uses the same eight destinations as the existing gameplay stress fixture.
  The initial manual save includes the newly explored maps. The next save and reload
  compare world file hashes, character identity, position and turn.
- **sheets** compares the direct loader with two image workers in both orders. Run verify
  first. The loader assigns alternating PNG files to the workers as graphics arrive.
  Each decodes using ImageDecoder, copies the native pixel layout and converts channel order
  for SDL. The game consumes ready pixels or loads the original PNG synchronously on a miss.
  The page releases remaining buffers when gameplay starts. Worker preparation can overlap
  boot and initialization. It also raises peak memory and can compete with startup for CPU.

## Interpret the traces

The cold clock begins at page navigation, excluding browser launch. Title readiness requires a
successful game command. Creation starts immediately and ends at gameplay acknowledgement plus
two animation frames. A normal wait input must advance the turn. The runner records its first SDL
presentation separately from a following save. A second navigation uses the same browser cache
and IndexedDB. The runner gives the restored world an isolated snapshot name in the virtual
filesystem and uses the game's snapshot loader. Restore checks player position, identity and
turn. Additional comparisons hash observed gameplay fields with sorted object keys. This
does not prove equivalence of every world field, callback or random draw.

Per-stage wall times include harness polling, frame settling and any sampling between boundaries.
Use engine spans to narrow the cause. Spans nest. In particular, content registration includes
JSON parsing and object construction. Finalization includes mapgen weights, which in turn
include tileset loading. Worker times can overlap. Never add nested or concurrent durations.

Frame gaps measure animation callbacks. Blocking time sums the portion above 50 ms of each
observed long task. Loading status gaps track DOM updates while the page displays its status.
The original loader reports download progress more often than the direct and worker variants.
None of these alone proves that an input took effect. Inspect turn and SDL results separately.
Renderer RSS samples are process snapshots in KiB. High-water marks include prior allocations.
A warm navigation can replace a renderer. Neither measure proves that a cache is bounded.

## Delivery results

Chromium 156.0.8078.4, local development build based on `06f0fcf0`, seed 12345. Two observations
per path, in milliseconds, in execution order within each path. These are screening results.
The second launch includes restoration of browser storage.

| Delivery |  Cold title | Cold blocking | Warm title | Create from title | Restore from title |
| -------- | ----------: | ------------: | ---------: | ----------------: | -----------------: |
| Original | 1547 / 1291 |     865 / 682 |  713 / 710 |       6182 / 5935 |        2934 / 2620 |
| Direct   | 1484 / 1408 |     770 / 801 |  746 / 681 |       6302 / 6070 |        2749 / 2400 |
| Worker   | 1819 / 1579 |    1084 / 907 |  745 / 872 |       6432 / 6666 |        2747 / 2832 |
| Priority | 1487 / 1362 |     811 / 744 |  696 / 729 |       6402 / 5901 |        2500 / 2464 |

All eight observed gameplay hashes agreed. The 45.5 MB data package transferred as 6.2 MB
of Brotli data, and graphics went from 6.0 MB to 4.0 MB. The uncompressed Wasm file was
94.8 MB. Changing who collected the data and graphics bytes did little for the largest waits.
The worker path increased both cold startup and blocking in both pairs.

Across those eight runs, median new-world setup was 2154 ms. Content file reads took 46 ms,
parsing and registration 716 ms, finalization 1144 ms and checks 119 ms. Mapgen weights
accounted for 915 ms within finalization, including 428 ms in tileset loading. SDL image
decode took 145 ms and texture upload 121 ms. Restore spent 1876 ms of its 2161 ms engine
load in setup. A manual save after creation took 166 ms, including 156 ms in the transaction
and 10 ms in the browser storage flush. One separate explored run
took 328 ms to save, including 205 ms for maps and only 15 ms for storage. Engine load took
2440 ms. All 14 world files matched across the page reload. Eight destinations provide a
stress comparison but do not capture a long-running campaign.

## Integrated image preparation

Two workers processed all 55 PNG sheets. The first implementation used a canvas and matched
SDL byte for byte on just 12. Requesting RGBA conversion from the frame decoder gave the same
mismatch count. The final prototype copies native frame bytes and explicitly handles channel
order and opaque alpha. It matched SDL on **55 of 55** both at creation and after reload.
The distinction matters because the [standalone tests](browser-preparation.md) use the browser
decoder as their own reference. The earlier mismatches do not establish visible differences.

The two pairs below ran in opposite order. Times are milliseconds from navigation, and memory
is the largest renderer's resident size in MiB at the cold menu. The direct loader is the
control so both variants use the same package reader. These runs use the development player
with the additional experimental SDL hook.

| Path              |   Cold menu | Cold to playable | Warm to restored game | Main-thread decode or copy during creation | Cold menu MiB |
| ----------------- | ----------: | ---------------: | --------------------: | -----------------------------------------: | ------------: |
| Direct            | 1312 / 1360 |      7379 / 7776 |           3379 / 3461 |                                  156 / 173 |     547 / 544 |
| Two sheet workers | 1385 / 1621 |      7135 / 8073 |           3194 / 3531 |                                    17 / 62 |     660 / 661 |

The workers saved 139 and 111 ms of main-thread image work. The largest long task during
creation still took 1820 and 1855 ms versus 1785 and 1413 ms in the controls. Time to play
improved by 244 ms in one pair and regressed by 297 ms in the other. All four restored
gameplay hashes agreed. This sample supports a narrower experiment. It does not establish
a consistent improvement or a tail latency estimate.

## Retention and recovery

Run **retention** to compare the direct and sheet paths across four Save and Quit cycles in
one page. Between visits the runner restores the same world using the snapshot bridge. It
requests a JavaScript garbage collection at each idle menu, then records the largest renderer
RSS and Chrome heap statistics. This experiment uses fixed settling waits. Keep its elapsed
times separate from ordinary runs.

| Largest renderer RSS, MiB | First exit | Second | Third | Fourth |
| ------------------------- | ---------: | -----: | ----: | -----: |
| Direct                    |       1843 |   1852 |  1854 |   1855 |
| Two sheet workers         |       1862 |   1870 |  1870 |   1872 |

The final difference was 17 MiB. Both paths showed about 105 MiB of reported backing storage
at each idle menu. Four samples are insufficient to rule out slow growth. On reentry, the
renderer reused the tilesets. Content loading still took 1288–1350 ms in the direct control
and 1381–1681 ms after the sheet experiment. There were no active image jobs on reentry.

The [world switching test](browser-transitions.md) found a correctness problem in the existing
player. In A → B → A, all three warm loads differed from cold controls in wind speed and direction.
The saved character markers, inventory, position, map tile and turn matched. The scheduled
autosave marker survived a page reload. In the staged experiment the injected quota failure
reported an error and the world files from the previous successful save survived byte for byte.
This covers a failed flush. It does not simulate power loss during every storage transaction.

The package tests recovered from all four injected faults on each launch. These tests
exercise the development bridge and synthetic errors. They do not prove SDL recovery on
every device or the safety of an asynchronous save design.

## Baselines for subsequent comparisons

These local reference ranges describe two original runs. Use new paired controls for each
comparison. The targets apply to the related workload and require repeated observations.

| Context     | Observed wait                                                                           | Target for further investigation                                                                 |
| ----------- | --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| Startup     | 786–885 ms longest gap between status mutations                                         | Shorten visible gaps while keeping the menu at least as prompt and reporting download progress.  |
| Loading     | 1785–1806 ms longest task on creation, 828–967 ms on restore                            | Shorten the worst task and preserve or improve elapsed time to gameplay.                         |
| Active play | 53–57 ms from wait input to first SDL presentation, 148–153 ms longest manual save task | Keep regular input responsive and reduce save interruptions. Verify the resulting turn and save. |

The title test immediately requests a game. The current harness bypasses interactive character
creation. Measure a real menu dwell and input sequence before claiming that speculative work
during character creation improves that interaction.

## Adoption roadmap

1. **Adopt the diagnostic runners for development.** Retain the exact comparisons, including the
   failing wind check. First isolate the previous weather sample during setup and rerun both cold
   and warm controls before considering any change that reuses live state.
2. **Investigate immutable content preparation next.** Start with the most expensive repeated
   registration and mapgen paths. The [definition audit](browser-definition-reuse.md) explains
   why Lua closures, runtime artifacts and bound references need per-world construction. Compare
   a build-time structural index with worker preparation of the same offsets. Keep both behind
   a fallback to ordinary parsing until all ordered callbacks and derived state agree.
   The isolated 1.4 MiB declaration index took 7 ms to load prebuilt and 4 ms on a cache hit.
   It cannot replace construction of actual definitions. Measure the reachable fraction of the
   716 ms registration span before investing in a new format.
3. **Investigate smaller batches of worker image decoding.** Prioritize sheets by first use and
   release consumed buffers promptly. Benchmark a cap below the observed 113–117 MiB extra cold
   RSS. Retain the original SDL fallback. Check first overmap use, all pixel comparisons, frame
   gaps and total time on immediate starts as well as after menu dwell. Avoid persisting raw
   pixels by default. The archive is about 27 times larger than its compressed PNG inputs.
4. **Defer progressive package splitting and parallel saving.** Fetch priorities alone gave
   mixed results. Deferring PNGs past the current filesystem barrier requires changing the
   synchronous first-use contract. Test that separately if constrained transfer is a priority.
   Investigate large-world save transactions before designing worker snapshots. A 10 ms storage
   flush gives little scope for a speedup on fresh saves. Preserve one save commit owner.
5. **Reject the whole-package worker and canvas decode variants as tested.** The first slowed
   cold launches and reduced download progress feedback. The second failed exact pixel checks.
   Reusing live finalized registries is also unsafe under the current lifetime rules.

For each candidate, compare against both the current browser path and the simplest alternative
without workers. Require repeatable improvement beyond paired variation. During menus, protect
input-to-frame time and progress feedback. During loading, reduce the longest stalls without
increasing the full wait. During gameplay, check action completion as well as the first frame.
Require bounded caches and no unexplained growth over longer repetitions. Resolve correctness
failures and repeat on established worlds before any production rollout. The current observations
do not justify enabling a worker by default.
