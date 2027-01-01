# Browser concurrency results and adoption roadmap

**Keep the current single-threaded player as the default.** On this checkout, enabling the
existing pool increased time to gameplay and time to reload. Dedicated workers are worth
testing first for predictable, independent work ahead of travel. Neither approach has cleared
the bar for changing production behavior.

## What players would notice

Measurements used the [local comparison harness](browser-concurrency.md), Chromium
156.0.8078.4 with six logical processors, the development build based on `5ea8c0f3` and
seed 12345. Cross-origin isolation was enabled for all benchmark players. These results
apply to this setup. They do not estimate performance on other devices.

We ran one broad pass over 23 scenarios. Five cases also ran in the original player and
the pthread build with 0, 1, 2 and 4 workers, then in reverse order. The table reports both
observations in seconds. Each creation started fresh. Load times come from the engine
command loading the same fixture, excluding harness file transfer.

| Player      | Time to playable frame | Setup within creation | Load saved game |
| ----------- | ---------------------: | --------------------: | --------------: |
| Original    |            5.85 / 5.84 |           2.05 / 2.07 |     2.37 / 2.29 |
| Pthreads, 0 |            6.23 / 6.14 |           2.17 / 2.11 |     2.48 / 2.68 |
| Pthreads, 1 |            6.27 / 6.61 |           2.29 / 2.52 |     2.76 / 2.68 |
| Pthreads, 2 |            6.58 / 6.65 |           2.53 / 2.41 |     2.79 / 2.77 |
| Pthreads, 4 |            7.42 / 7.22 |           3.34 / 2.96 |     3.25 / 3.23 |

The four-worker build spent about a second longer in setup in both passes. The Wasm heap
at the playable frame increased from about 627 to 649–650 MiB. Zero workers still changes
the memory model, SDL and SQLite build. Those differences confound attribution to a single
library. Two samples per configuration support a follow-up decision, not a p95 claim.

Walking six steps, waiting six turns near 70 monsters and waiting three turns in a
multilevel lighting fixture showed no consistent large win. The four-worker lighting
median from keydown to first SDL presentation was 29 ms on one pass and 42 ms on the
other. The original measured 42 ms both times. Original save commands took 162–206 ms
and four-worker saves took 154–158 ms. Retest with larger saves before drawing a
conclusion about saving.

### Baseline observations to follow up

These are individual observations. They use different timing boundaries.

- The harness reached the title in 4.73 seconds including process startup. Dense world
  creation reached the playable frame in 7.21 seconds.
- The first step of a walk across the initial region boundary reached SDL presentation
  in 113 ms. The median for the 12 keys was 46 ms. This tests walking, not vehicle travel.
- The local road lookup reached the next frame in 5 ms. The distant lookup took 544 ms.
  First Refugee Center assignment through the next frame took 8.5 ms nearby and 16.2 ms
  across the boundary after setup. The latter setup itself took 884 ms. A generic road
  search and a reserved quest reveal exercise different paths.
- The explored save took 368 ms to save and 2.80 seconds to load. Inventory and crafting
  menus opened and closed without changing inventory or advancing turns. The stockpile
  cases gave no clear evidence that parallel filtering should be a priority.
- The five-minute and six-hour waits advanced 300 and 21,600 turns. The harness took 1.78
  and 4.11 seconds respectively, including polling. Measure engine time directly before
  using these as throughput targets. Setting only different alarms produced identical
  sleep lengths. With distinct starting fatigue and alarm settings, the two repeat
  scenarios advanced 838 and 36,001 turns in 1.69 and 5.87 harness seconds.

## Correctness findings

The development browser bridge needed an unshared copy before decoding a threaded Wasm
reply. A clock-seeded startup also made weather observations diverge between serial
replays. The benchmark now pins the startup seed as well as the main random stream before
scripted turns. Production startup remains unchanged.

For seed 12345, the complete saved regional plan and next random draw matched across
six fresh worlds, including two original runs and all four pool sizes. The capture
checked 14 unique reservations, their spacing, the central Refugee Center and start limits.

The same saved game was restored twice in the original build and once with each of the four
pool sizes. Three wait inputs, the next random draw and observed state after another save
and reload agreed. A task confirmed real C++ worker dispatch at each nonzero count. The
paired gameplay scenarios also matched their observed state hashes. These checks cover a
subset of state. They do not prove complete save equivalence or exercise every AI branch.

The [pool audit](browser-thread-audit.md) identifies a specific obstacle to exact replay.
Monster aggression rolls can draw from a worker-local generator seeded by time and thread
identity. Keep that path out of production until the same draws occur in the same order as
the serial game. Matching one encounter cannot clear this risk.

## What the isolated workloads tell us

The extended comparison ran 25 jobs per batch with 20 batches per workload in each of
three fresh browser sessions per configuration. The 57 warm batches exclude each first
call. All 1,920 output digests matched the original computation, including reversed
submission order. The harness surfaced an injected worker failure and rejected a stale
reply after a simulated world change.

The table gives warm median batch times in milliseconds. The C++ pool and dedicated
workers reached four simultaneous jobs on terrain. These measurements include buffer
copies, dispatch, transfer, waiting and result assembly in the test page.

| Configuration | Terrain | Scent | Visibility proxy | Compression |
| ------------- | ------: | ----: | ---------------: | ----------: |
| Original      |  799.95 | 0.615 |             3.56 |       16.67 |
| Pthreads, 0   |  772.39 | 0.775 |             3.67 |       17.98 |
| Pthreads, 1   |  790.39 | 0.775 |             3.62 |       18.54 |
| Dedicated, 1  |  807.53 | 2.490 |             5.51 |       21.21 |
| Pthreads, 2   |  416.24 | 0.490 |             2.24 |        9.59 |
| Dedicated, 2  |  414.83 | 1.460 |             3.06 |       10.90 |
| Pthreads, 4   |  224.50 | 0.385 |             1.46 |        5.68 |
| Dedicated, 4  |  224.13 | 0.795 |             1.77 |        6.01 |

Both four-worker paths completed terrain about 3.6 times as fast as serial. Their effect
on browser responsiveness differed. The C++ pool waited for completion and delayed a
browser timer by a median 225 ms. Dedicated workers delayed it by 0.12 ms. The timer
measures when JavaScript can run again. It does not measure when a player sees a result.

The standalone pool module used a 16 MiB Wasm heap. The four dedicated workers and their
host used about 81 MiB combined. Peak measured renderer memory reached 190 MiB for the
four-thread pool and 398 MiB for four dedicated workers. These process high-water marks
include JavaScript and temporary buffers. They do not establish retained memory or a leak.
Measure buffer reuse and sustained memory before choosing a worker count.

The captured scent and transparency grids took 1.22 ms together to extract from a live
game. That cost is separate from replaying the buffers. A full integration would also
need to validate and apply the result to game objects. Terrain here samples every tile
in 25 areas. The game selectively computes terrain, and its regional planning pass
does much more than noise sampling. The visibility proxy is not the game's shadowcaster.

## Adoption order

1. **Profile startup and restore before enabling game-wide pthreads.** Measure mapgen
   parsing, file reads, image decoding, waits and content registration separately. Compare
   the original build with zero workers, then enable one audited path at a time. Require
   a repeatable improvement in time to play or input latency, with identical state.
2. **Try a two-worker exploration prototype.** Start with an independent terrain preview
   near an overmap boundary. Measure a real trip with and without prefetch, including
   cancellations, memory pressure, result application and the delay on a cache miss.
   Two workers roughly halved terrain time while leaving the page responsive. Check a
   cache-only alternative before accepting extra runtime and packaging costs.
3. **Investigate distant lookups separately.** Check the scope of the 544 ms search and
   whether an index or an existing regional reservation can answer it. Protect the prior
   100 ms p95 quest goal with a multi-seed run before changing route preparation.
4. **Keep current simulation and display behavior.** The small scent batch saves about
   0.23 ms with four pool workers. Dedicated workers made it slower. Actual multilevel
   gameplay showed little consistent benefit. Address monster RNG order and validate
   production lighting and visibility before reconsidering these paths.
5. **Defer parallel saves.** Compression saved about 11 ms per batch, but loading became
   slower and the save observations overlap normal variation. Profile serialization and
   storage separately on established worlds. Retain one owner for save commits.

Keep the experimental presets and fixtures available. Broader deployment, other browsers,
exhaustive determinism testing and changes to production scheduling require separate work.
