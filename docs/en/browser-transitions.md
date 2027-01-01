# Measure browser gameplay transitions

Run the [transition benchmark](../../scripts/benchmark-transitions.py) from the repository
root against the existing development player. Check the available artifacts with
[`./dev-status`](../../build-scripts/README.md#check-development-artifact-freshness) first.
The benchmark uses its own disposable Chromium profile and stops that session when it exits.
It requires that the benchmark profile be stopped before it starts.

```sh
python3 scripts/benchmark-transitions.py --count 3 --label serial > out/transitions-serial.jsonl
```

Use `--seed-a` and `--seed-b` to select the two worlds. Defaults are 12345 and 12346.
You can use `--fixture-a NAME` and `--fixture-b NAME` to replay prepared
[development snapshots](browser-snapshots.md) with their corresponding seed arguments.
Fixture restoration gets its own timing. Select quiet fixtures at an idle gameplay boundary.
Keep other builds and browser sessions idle during measurements.

## Lifecycle and evidence

1. Create A, place a unique marker in its character state, and use **Save and Quit**. Reload
   Chromium's game page and load A through **Continue**. Verify the persisted marker, identity,
   position, turn, dimension, inventory and map tile. Open the overmap, close it and compare
   the two state captures. Return to the title and repeat for B.
2. In the same Wasm instance, use **Continue** to visit A, B and A, with **Save and Quit** between
   visits. Compare each visit with the corresponding cold load. The full comparison uses
   identity, position, turn, dimension, location, player, inventory, loaded NPCs, missions,
   the starting tile, economy and weather. Open the overmap on the first visit after each
   load and confirm its open/close cycle preserves the observed state.
3. Optionally add `--autosave` to exercise the last A visit before its final manual save. This
   waits out the real configured autosave interval, normally five minutes. It places the
   in-game clock one turn before the next scheduled autosave, then sends a normal wait input.
   An immediate reload and normal **Continue** must recover the newly persisted marker and
   turn. Keep the browser idle during the real-time wait.

The script emits one JSON object per phase. State comparisons report exact mismatches and
include a cross-run observation with the generated world directory removed. Use the same
seeds or fixture names across configurations. Failed transitions or state mismatches
produce a nonzero exit status. See the
[browser state guide](browser-state.md#collect-evidence-before-recovery) for ways to
investigate a repeated failure interactively.

## Timing boundaries

| Phase                | What the result measures                                                                         |
| -------------------- | ------------------------------------------------------------------------------------------------ |
| Reset and reload     | Harness wall time through the title state acknowledgement                                        |
| Fresh world creation | Harness wall time and the engine's world-creation profile through its next browser frame         |
| Save and Quit        | Confirmation key timing and harness wall time through the title state acknowledgement            |
| Continue             | Menu and selection key timings and harness wall time through the gameplay state acknowledgement  |
| First overmap        | Browser key-to-frame and settle timings for opening and closing, with the modal boundary checked |
| Autosave             | Triggering turn through its gameplay acknowledgement, followed by a separate persistence check   |

Harness wall time includes command transport and state polling. The next browser animation frame
can occur before an operation completes. Use the title or gameplay acknowledgement for the
completion boundary. The SDL present timing, when available, observes the first present after
the key. The overmap verification checks the default map key's modal and return to gameplay.
Its timing covers the combined work for that input.

Save and Quit combines serialization, IndexedDB flush and gameplay teardown. Continue combines
loading, initialization and presenting gameplay. Their timings do not isolate those internal
phases. The [staged lifecycle runner](../../scripts/benchmark-lifecycle.mjs) records internal
save and load phases in a separate workload using the development save and restore commands.
The creation profile reports Wasm heap capacity for fresh worlds. The persisted marker
verifies visibility through a reload in the same Chromium profile. The transition benchmark
observes the loaded game state described above.

## Observed serial replay

One development Chromium replay used seeds 12345 and 12346. Times are in milliseconds.
Cold Continue includes the title menus through gameplay acknowledgement after a page reload.
Warm Continue uses the same Wasm instance through the A→B→A sequence.

| Phase                                | A, seed 12345 | B, seed 12346 |
| ------------------------------------ | ------------: | ------------: |
| World creation to next browser frame |         9,074 |         5,357 |
| Initial Save and Quit to title       |           893 |           742 |
| Page reload to title                 |         2,910 |         2,815 |
| Cold Continue to gameplay            |         5,039 |         4,300 |
| Warm Continue to gameplay            | 4,198 / 3,725 |         3,544 |
| Cold first overmap SDL present       |            41 |            59 |
| Warm first overmap SDL present       |       56 / 10 |            10 |

Both manual saves survived reload. Every Continue opened the expected world and each overmap
open and close preserved the captured state. The three warm loads differed from their respective
cold loads only in wind. Cold loads reported zero wind. Warm visits reported speeds of 19, 11
and 52 at 270 degrees. The weather refresh assigns wind from the previous precise weather sample
before computing fresh conditions. See [the weather update](../../src/weather/weather.cpp).

The autosave wait input reached the ready gameplay state in 1,923 ms, with the first SDL
present at 99 ms. An immediate page reload and Continue recovered the new marker at turn
1324850, the scheduled autosave turn. The three wind mismatches produced the replay's
nonzero exit status.

## Weather regression check

A full world setup now resets the weather manager before loading the next world's content.
That clears the precise sample, overrides, and temperature cache. Unloading base weather
also resets the generator's remembered wind direction. An in-session quickload keeps the
existing definitions and does not take the full setup path. See [world setup](../../src/game.cpp)
and [wind generation](../../src/weather/weather_gen.cpp).

The follow-up run used the original seeds, 12345 and 12346, without the optional five-minute
autosave wait. The three warm visits matched their cold controls across all captured fields.
This includes the zero wind reported on the first cold frame. Both persisted marker checks
and all five first-overmap comparisons passed. This checks the initial state after loading.
It does not require later random weather samples to match across different play histories.
