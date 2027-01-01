# Browser performance and concurrency in Cataclysm: Fault Lines

See the [measured results and adoption roadmap](browser-concurrency-results.md) and the
[follow-up on startup, content preparation and world transitions](browser-lifecycle.md).

These experiments target the repository's local Chromium harness. The normal player uses
the single-threaded build. See the [pool audit](browser-thread-audit.md) for constraints
on Lua, SDL, random numbers, ownership and blocking waits.

## Reproduce the experiments

Run from the checkout root. Follow [build validation](../../build-scripts/README.md#targeted-development-validation).
Check `docker ps` before each build and wait for any other build to finish. Run timings with
no builds or other benchmarks competing for resources. Keep the generated data in `out/`.
The scripts use disposable sessions, clear those sessions and leave the ordinary harness alone.

```sh
mkdir -p out
docker ps
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-tiles --target cataclysm-tiles concurrency-benchmark
docker ps
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-pthreads --target cataclysm-tiles
```

The experimental preset uses a separate build directory. The harness serves both benchmark
players with same-origin opener isolation and a resource policy that permits same-origin
assets. The game still uses JSPI, SDL, IndexedDB and its normal browser save lock.
Check the experimental player's configuration and errors with the following commands.

```sh
export CATA_BROWSER_PTHREADS=2
./browser start
./browser status --json
./browser logs --errors
./browser stop
unset CATA_BROWSER_PTHREADS
```

Only the benchmark sessions pass a fixed startup seed to the standard game command line.
A world seed alone leaves weather initialization during restore dependent on the startup
random stream. Repeat the original build first to detect unstable fixtures.

The harness accepts 0, 1, 2 or 4. Zero selects the threaded build with its C++ pool disabled.
Unset the variable and set `CATA_BROWSER_BENCHMARK=1` for the original player under the
same headers. A requested count alone cannot prove dispatch. The replay below submits a
task that reports whether it ran on a pool thread.

## Measure gameplay

```sh
python3 scripts/benchmark-gameplay.py --list
CATA_BROWSER_BENCHMARK=1 python3 scripts/benchmark-gameplay.py --tier quick >out/quick.jsonl
CATA_BROWSER_BENCHMARK=1 python3 scripts/benchmark-gameplay.py --tier full >out/serial.jsonl
CATA_BROWSER_PTHREADS=2 python3 scripts/benchmark-gameplay.py --tier full --label pool2 >out/pool2.jsonl
CATA_BROWSER_BENCHMARK=1 python3 scripts/benchmark-gameplay.py --tier extended --scenario world >out/world.jsonl
python3 scripts/check-browser-pool.py >out/replay.jsonl
python3 scripts/check-browser-pool.py --worlds >out/worlds.jsonl
```

For paired runs, generate a single disposable snapshot and pass `--fixture NAME` with its
matching `--seed` to each runner. The scripts leave named input snapshots in place. World
creation and first quest reveals always use fresh worlds. For example, the following pair
compares the original build and the two-worker build with one shared starting save.

```sh
export CATA_BROWSER_BENCHMARK=1
fixture="pool-example-$(date +%s)"
./browser reset
./browser game new --seed 12345
./browser snapshot create "$fixture"
./browser stop
python3 scripts/benchmark-gameplay.py --fixture "$fixture" --scenario combat-horde --label serial
CATA_BROWSER_PTHREADS=2 python3 scripts/benchmark-gameplay.py --fixture "$fixture" --scenario combat-horde --label pool2
./browser snapshot delete "$fixture"
unset CATA_BROWSER_BENCHMARK
```

Use quick runs for feedback. For a full comparison repeat the same scenarios with 0, 1, 2
and 4 workers, then reverse the build order. Keep ordinary and stress cases separate.
Repeat promising or unstable cases with the extended tier. Record the source revision,
local changes, image, browser, seed and hardware. Do not infer a percentile from a handful
of observations. Count failed and timed-out samples separately.

Use the [gameplay runner](../../scripts/benchmark-gameplay.py) for individual scenario definitions.
Harness times include browser automation and Docker overhead. Engine times come from the
player's command log. Keydown to a browser animation callback measures event loop availability.
Use `./browser press 5 --timing` or `./browser sequence Right Right --timing` to record
the first SDL presentation following keydown. A null value means no presentation was
observed within the sample. The three-frame settling time is a harness wait. Neither proves that gameplay advanced.
Check turn, position or other observable state and inspect anomalies before drawing conclusions.

The [replay](../../scripts/check-browser-pool.py) restores the same save twice on the original build
and once per selected pool size. It resets the main random engine before input, samples its next
draw without consuming it, and compares hashes of observed gameplay fields before input, after
input and after another save and load. Temporary world directory names are excluded.
Use `--worlds` to compare complete regional plans in fresh saves. The script checks
the placement constraints and hashes the plan with sorted object keys and ordered arrays.
A difference between serial runs invalidates the control. Matching observations cannot establish
complete equivalence of all save fields or random draws. Require exact gameplay and persistent
state before adoption. Only documented cosmetic differences can have tolerances.

## Compare identical computations

```sh
python3 scripts/capture-concurrency-fixture.py
bash build-scripts/run-docker.sh node scripts/run-concurrency-benchmark.mjs quick
bash build-scripts/run-docker.sh node scripts/run-concurrency-benchmark.mjs full 12345 --snapshot >out/full.jsonl
python3 scripts/summarize-concurrency.py out/full.jsonl >out/summary.jsonl
```

The [capture script](../../scripts/capture-concurrency-fixture.py) samples a disposable game
and saves packed terrain transparency, scent and blocker grids, and up to 256 KiB of character
save data in `out/concurrency-fixture.json`. Keep that local file private. Omitting `--snapshot`
uses synthetic data. The game records grid extraction time separately. Each captured grid
is replayed across independent jobs to measure batching. This does not simulate consecutive turns.

The [runner](../../scripts/run-concurrency-benchmark.mjs) opens fresh Chromium processes.
It compares serial, shared memory with zero workers, and one, two and four active C++ or
dedicated workers. Quick uses four jobs twice. Full uses 25 jobs six times in each of two
rounds. Extended uses 25 jobs 20 times in each of three rounds. Configuration order reverses
between rounds. Submission order alternates between repeats. The first batch is reported
separately. Each output must match the serial digest. The runner injects a worker error and checks that it discards a late reply after
a simulated world change. The watchdog closes a stuck browser.

The [four computations](../../src/platform/concurrency_workloads.cpp) cover different boundaries.

- Terrain samples the actual three noise layers across a 5×5 region in the full run.
- Scent uses a packed diffusion stencil with a halo. It excludes diagonal vehicle corrections.
- Visibility casts rays on a 128×128 mask. This is a proxy for rendering preparation.
- Compression uses zlib at the save compression setting on fixed 256 KiB blocks.
  Short save samples repeat to fill a block. SQLite and IndexedDB writes are excluded.

The [comparison](../../build-data/web/concurrency/compare.mjs) times copying from prepared state,
dispatch, waiting and merging into an output buffer. Live extraction, gameplay mutation,
the correctness digest and the next timer callback are outside this wall time.
Shared pool execution includes blocking joins. Dedicated worker compute, copy and message
times are sums across overlapping jobs. Never add them to the wall time. Timer delay is a
responsiveness proxy. Report Wasm heap capacity separately from the largest renderer process
high-water mark reported by Linux. Neither measures total browser memory.
