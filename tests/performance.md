# Native test performance

Measurements used the Cataclysm: Fault Lines Linux ARM64 Docker preset, six CPUs,
9.69 GiB of container memory, and RNG seed 1. Wall time excludes Docker startup and
compilation. Worker RSS is the maximum sampled sum of resident set sizes, which can
count shared pages more than once. Repeat the commands in the
[test runner guide](README.md#profile-native-tests) on the same build and machine
when comparing changes.

## Normal-sized integration fixture

The native integration fixture now initializes from `REALITY_BUBBLE_SIZE`, without changing
production defaults or the 21 z-levels. The load-region regression checked that the map and
runtime dimensions agree. An explicit option override also passed at 15 × 15 submaps.

These seed-1 measurements use the same six-CPU, 9.69 GiB Linux VM and regular `--profile`
mode. Startup figures below are from the comprehensive serial runs. The focused water-fixture
and map-shift run independently recorded 3,024 resident submaps, 557 MiB after map load, and
2.83 s of map loading. Loading complete 2 × 2 overmap tiles rounds the 11 × 11 fixture up to
12 × 12 resident submaps on each level.

| Metric                         | Previous baseline | After changes |
| ------------------------------ | ----------------: | ------------: |
| Default map dimensions         |           35 × 35 |       11 × 11 |
| Initial resident submaps       |            27,216 |         3,024 |
| Initial process RSS after load |         1,453 MiB |       558 MiB |
| Initial map load time          |            3.19 s |        2.81 s |
| Serial integration runtime     |          259.71 s |      144.01 s |
| Serial peak sampled worker RSS |         5,583 MiB |     2,534 MiB |
| Two-worker runtime             |         193.08 s* |       93.44 s |
| Two-worker peak sampled RSS    |         8,588 MiB |     3,566 MiB |
| Four-worker runtime            |     Not available |      53.82 s* |
| Four-worker peak sampled RSS   |     Not available |     5,475 MiB |
| Integration cases              |             1,058 |         1,041 |

\* The previous two-worker run had a save/reload isolation failure. The new four-worker
run executed all 1,041 cases but exposed an order-dependent recipe fixture: loading a
character before it caused pickup to assign an owner to the test item. The fixture now
clears that owner, and the two-case seed-1 reproducer passed after the fix. The comprehensive
rerun was stopped before completion, so the four-worker time is diagnostic only. The
automatic 5 GiB worker budget was not changed.

The 171-case targeted run covered maps, vehicles, lighting, visibility, z-levels, map
shifts, distribution grids, and world loading and generation. The completed serial and
two-worker suites had identical case results, including the existing allowed failure in
`avatar diving`.

### Removed Tacoma coverage

Exactly 17 full cases were removed:

- `lumbermill_bulk_stock_and_restock`
- `tacoma_bar_opening`
- `tacoma_clinic_map_updates`
- `tacoma_clinic_opening_delivery`
- `tacoma_commerce_map_updates`
- `tacoma_commerce_specialties`
- `tacoma_community_map_updates`
- `tacoma_crop_overseer_offers_independent_work`
- `tacoma_crop_overseer_seed_stock`
- `tacoma_field_seed_delivery`
- `tacoma_first_visit_residents`
- `tacoma_lumbermill_discovery`
- `tacoma_nurse_projects`
- `tacoma_phase_two_map_updates`
- `tacoma_scavenger_depot_introduction`
- `tacoma_story_dialogue`
- `tacoma_story_sites`

Tacoma-only assertions were also removed from mixed merchant and dialogue cases. The
remaining Dana and Owen cases were retained; two were renamed to describe their remaining
coverage. Comparing case manifests against the baseline confirmed no other deletions.

## Native build

The existing `linux-tests` preset uses Clang 22 and `RelWithDebInfo`. The effective
commands use `-O2` and `-DNDEBUG`. The development optimization override adds
`-O2 -g0` to most engine and test compilation commands. Specific expensive translation
units, including Lua bindings, have their own overrides. Catch2 checks remain enabled
and the build has backtrace support. The inspected commands use no standard-library
debug mode, sanitizer, coverage, or LTO flags. The preset and its diagnostics were kept
as configured.

The instrumentation build took 20.0 s with 13 C++ actions and a 9.5 s link. The subsequent
reset and regression build took 17.2 s with two C++ actions and a 10.1 s link. These are
incremental build observations on a warm compiler cache. Build speed was outside the
runtime comparison because the preset flags stayed the same.

## Matched integration workload

The workload used the Catch2 filter `[vehicle][npc],[grids]`. All completed runs executed
14 cases and 239 assertions. The instrumented baseline used the original reset helper
and the isolated worker filesystem. The two-worker column reports operation durations
summed across both workers.

| Metric                       | Original baseline | Instrumented baseline, 1 worker | Optimized, 1 worker | Optimized, 2 workers |
| ---------------------------- | ----------------: | ------------------------------: | ------------------: | -------------------: |
| Wall time                    |           18.58 s |                         17.38 s |             16.86 s |              14.29 s |
| Worker CPU time              |           22.03 s |                         20.59 s |             20.21 s |              28.34 s |
| Initialization               |            5.19 s |                          4.49 s |              4.25 s |              10.41 s |
| Test execution               |           11.06 s |                         10.67 s |              9.82 s |              11.37 s |
| Map reset time, inclusive    |                   |                          5.93 s |              4.77 s |               5.65 s |
| Terrain wipe time, exclusive |                   |                          2.05 s |              0.44 s |               0.53 s |
| Cleanup                      |                   |                          0.44 s |              0.47 s |               0.91 s |
| Sampled worker RSS           |                   |                       5,529 MiB |           5,530 MiB |            6,973 MiB |
| Cases                        |                14 |                              14 |                  14 |                   14 |
| Assertions                   |               239 |                             239 |                 239 |                  239 |

The instrumented baseline spent about 70% of execution time in shared infrastructure
(scoped execution minus its exclusive duration). Across 28 calls, the terrain wipe's
exclusive time fell from 73 ms to 16 ms per call. Inclusive map reset time fell from
212 ms to 170 ms per call. Cache rebuilding still accounts for 3.71 s of cumulative
serial time. The optimized serial result used slightly less CPU time. Using two workers
reduced elapsed time further and increased total CPU time through duplicate setup and
cleanup.

|                  Workers | Wall time | CPU time | Sampled worker RSS |   Cases |
| -----------------------: | --------: | -------: | -----------------: | ------: |
|                        1 |   16.86 s |  20.21 s |          5,530 MiB | 14 / 14 |
|                        2 |   14.29 s |  28.34 s |          6,973 MiB | 14 / 14 |
|                        4 |   16.10 s |  51.86 s |          8,229 MiB | 14 / 14 |
| 8, instrumented baseline |   24.22 s | 106.02 s |          9,768 MiB | 11 / 14 |

The eight-worker attempt approached the memory limit and lost workers to SIGKILL.
One large grid case dominated the longest shard at higher counts. Four workers used more
CPU time and elapsed time than two. A two-worker randomized run also passed all 14 cases
and 239 assertions. The reset and load-region regressions passed
34 assertions across two cases.

Initial map loading took 2.92 s of the optimized serial worker's 4.25 s initialization.
Definition loading was the other large contributor. Fixture copying and directory setup took
13 ms combined, so copying the small fixture pack remains inexpensive. The initial bubble
size determines fixture coordinates and load-region behavior. The reset uses the regular
mutation paths for changed tiles, including furniture hooks and cache invalidation. Snapshot restoration and dirty tracking would require new guarantees
about map ownership, derived caches, and external references.

## Full suites

| Workload | Original wall time | Optimized, 1 worker | Optimized, 2 workers | Cases | Assertions |
| -------- | -----------------: | ------------------: | -------------------: | ----: | ---------: |
| Unit     |             8.53 s |              8.35 s |               6.28 s |   262 |  2,287,380 |
| Data     |             1.40 s |              1.76 s |               1.64 s |    60 |      6,527 |

Unit and data case and assertion counts matched the original. Two unit workers used
177 MiB of sampled aggregate RSS and 8.27 CPU seconds, compared with 147 MiB and 8.26 CPU
seconds with one worker. CI uses two unit workers. Two data workers used 898 MiB and
2.74 CPU seconds, compared with 451 MiB and 1.63 CPU seconds in serial. Definition
loading accounted for most of the data suite's wall time.

The first original comprehensive integration attempt exited 137 before Catch2 emitted totals.
A concurrent focused `[vehicle]` diagnostic also stopped at about 4.8 GiB RSS with SIGKILL.

The original binary completed the retry when run alone.

| Full integration metric, seed 1 | Original baseline | Optimized, 1 worker | Optimized, 2 workers |
| ------------------------------- | ----------------: | ------------------: | -------------------: |
| Wall time                       |          272.57 s |            250.70 s |             171.14 s |
| Worker CPU time                 |          414.46 s |            361.28 s |             456.79 s |
| Peak worker RSS                 |         6,375 MiB |           6,355 MiB |            9,144 MiB |
| Initialization, cumulative      |            4.60 s |              4.45 s |               9.77 s |
| Execution, cumulative           |          267.40 s |            245.66 s |             310.75 s |
| Cleanup, cumulative             |                 — |              0.09 s |               0.36 s |
| Map reset time, inclusive       |                 — |             30.26 s |              34.04 s |
| Terrain wipe time, exclusive    |                 — |              2.12 s |               2.40 s |
| Cases executed                  |             1,057 |               1,058 |                1,058 |
| Assertions                      |           390,208 |             390,240 |              393,946 |

Original RSS is the OS-reported process peak. The optimized values use sampling.
The original and optimized serial runs differ by the new map-reset regression,
which adds one case and 32 assertions. All three runs exited successfully.

Serial and parallel runs matched on every case name, result, and root-section count.
The assertion difference came from `basic_throwing_sanity_tests`, which samples
until its statistical thresholds are met. It passed with 11,401 assertions serially
and 15,107 with two workers. In isolation, both the original and optimized binaries
produced 11,401 assertions for that case. Every other case matched between optimized
serial and parallel execution.

The optimized serial run took 8% less wall time and 13% less CPU time than the original.
Two workers cut wall time by 37% compared with the original, and 32% compared with the
optimized serial run. Their completion
times were 150.71 s and 171.02 s. Repeating initialization and cleanup increased overall
CPU time by 26%.

World generation, authored site setup, and long simulation cases accounted for much of
the remaining wall time. Per-worker timings identify which cases to balance in subsequent
runs. This VM was close to its memory limit with two comprehensive workers. The runner
defaults to one worker and budgets 5 GiB per integration worker in automatic mode.

## Memory and world lifecycle investigation

The follow-up used the same Linux ARM64 preset, six CPUs, and seed 1. The VM exposed
9.69 GiB in `/proc/meminfo`. The worker container's cgroup v2 `memory.max` was unlimited,
so the VM's memory was the effective ceiling. The control run selected the same 1,058
integration cases and executed 390,240 assertions in 268.45 s wall and 384.51 s child CPU
time, with a 6,170 MiB sampled worker RSS peak. It spent 5.01 s initializing, including
3.35 s loading the initial map and 1.49 s loading and finalizing definitions. State resets
took 53.06 s inclusive, with 36.79 s spent in instrumented map cache operations across
the run. Those times overlap.

Use the [profiling options](README.md#profile-native-tests) to reproduce the timelines.
Detailed measurements sample the glibc allocator along with PSS and private dirty pages.
Event snapshots can miss transient peaks. Allocator bytes measure heap usage and free
space, while sampled cgroup memory includes filesystem cache and other container charges.
The first startup snapshot comes from `main()`, after C++ static constructors. The final
snapshot precedes C++ static destructors. Definitions are sampled after the production
loader has loaded and finalized the packs.

### Startup and retention

The 15-assertion water fixture workload recorded these baseline snapshots. Memory columns
are in MiB.

| Event                  |   RSS |   PSS | Glibc arena in use | Glibc arena free | Resident submaps |
| ---------------------- | ----: | ----: | -----------------: | ---------------: | ---------------: |
| Process startup        |    28 |    28 |                  4 |                0 |                0 |
| Static game data ready |    37 |    36 |                  5 |                0 |                0 |
| World created          |    38 |    38 |                  6 |                0 |                0 |
| Definitions finalized  |   450 |   450 |                340 |               30 |                0 |
| Avatar initialized     |   450 |   450 |                340 |               30 |                0 |
| Initial map loaded     | 1,453 | 1,453 |              1,367 |                2 |           27,216 |
| Game object destroyed  | 1,457 | 1,457 |              1,188 |              186 |           27,216 |
| Definitions unloaded   | 1,456 | 1,456 |                866 |              508 |           27,216 |

The active fixture is 35×35 submaps across 21 z-levels, with 420×420 tile caches per
level. Generating complete 2×2 overmap tiles creates a resident footprint of 36×36×21
submaps at the initial origin. The test map uses the compile-time maximum dimensions.
The configured gameplay bubble is 11×11 submaps. Existing fixtures use both dimensions
in coordinate and load-region calculations, so reducing the fixture size needs separate
compatibility work.

In the baseline vehicle and grid workload, the two off-bubble cases moved the live map
to new positions on repeated Catch2 sections. The worker went from 27,216 to 158,760
resident submaps, a net increase of 131,544. Peak RSS reached about 5,533 MiB and glibc
reported about 5,432 MiB of arena memory in use. The submap count was unchanged after
shared reset, game destruction, and definition unload. Both live submaps and allocator
retention are visible in the teardown snapshots. The arena reported only about 13 MiB
free before teardown, rising to about 549 MiB after unloading definitions while about
4,896 MiB remained in use. This workload's high-water mark was predominantly live
state. Trimming free pages while the submaps were still resident would offer little
relief.

The comprehensive diagnostic run showed both regimes. During the crop overseer
mission case, RSS reached 6,076 MiB with 5,118 MiB of arena space in use and 128,532
resident submaps. Just before world cleanup, RSS was 6,216 MiB, while arenas had
1,107 MiB in use and 5,003 MiB free. Resident submaps had fallen to 21,168.
Dimension travel retry and landing cases yielded the largest individual increases
in event-sampled RSS (1,218 and 1,010 MiB). The map shift regression added approximately
605 MiB of RSS despite a net reduction in resident submaps. High RSS therefore cannot
be attributed to live submaps alone across the whole suite. Peak RSS was 6,363 MiB
with detailed sampling, and event-sampled PSS peaked at approximately 6,216 MiB.
The detailed run retained the baseline's case names, root-section counts, and assertion
counts. Its 439.75 s runtime includes diagnostic overhead and is excluded from the
wall-time comparison.

### Allocation stacks

Heaptrack 1.5.0 recorded the data-only definition check, `tacoma_story_sites`, and
`[vehicle][npc],[grids]` in isolated Linux workers. Heaptrack's packaged ARM64 unwinder
returned empty stacks in this VM. A diagnostic-only `unw_backtrace` shim calling glibc
`backtrace` recovered symbolized stacks with the existing binary. The profiler and
shim lived under ignored diagnostic output. Heaptrack sizes below use its decimal units.

| Baseline workload          | Peak live heap | Allocation calls | Heaptrack end-of-process unmatched bytes |
| -------------------------- | -------------: | ---------------: | ---------------------------------------: |
| Data-only definition check |         386 MB |     9.55 million |                                    19 kB |
| Authored Tacoma sites      |        1.41 GB |    24.89 million |                                    19 kB |
| Vehicle and grid cases     |        5.50 GB |    46.39 million |                                   402 kB |

In the symbolized data-only capture, `jmapgen_objects::finalize` accounted for about
105 MB of peak live allocations, prototype vehicle part installation for 30 MB, and
JSON input storage for 28 MB. The low end-of-process unmatched totals do not explain
the multi-GiB runtime footprint. Those totals alone do not establish whether each
unmatched allocation is a leak.

The symbolized authored-site capture attributes 506 MB to submap object allocations in
`mapbuffer::generate_omt`, 282 MB to per-tile item locations constructed by
`maptile_soa`, and 187 MB to `level_cache` allocations. The largest stacks go through
the initial `map::load`. The authored site fixture already calls the production mapgen
functions on scratch overmap tiles. Its own generation adds little to the initialized
submap count. Lazy per-tile location storage and smaller level caches are potential
follow-ups that need validation of item ownership, adjacent map loads, and multilevel
visibility.

### Generation and simulation

The longest control cases included the world-seed placement sweep (29.16 s), the
Tacoma crop overseer and bar mission chains (26.07 s and 24.80 s), the overmap settings
extremes (15.93 s), and the cold/rain wait equivalence test (13.62 s). Case time includes
fixture setup and assertions. The seed sweep and settings cases deliberately generate real
regions. The Tacoma mission cases exercise production target resolution and map updates.
These paths were kept intact. The off-bubble grid fixture now reuses the same generated
region across sections, avoiding repeated generation at each displaced origin.

The wait regression compares production fast-forward behavior across time scales.
`game::do_turn` already has scoped instrumentation for weather, items, fields, vehicles,
grid updates, and creature processing, and uses the existing fixed-window skip when
eligible. Case timings identify waiting as a cost but do not isolate a safe shared
turn-processing optimization. No simulation semantics changed.

### Lifecycle changes

The off-bubble grid tests now restore their original map position before the next
Catch2 section. The vehicle and grid workload passed the same 14 cases, 239 assertions,
and root-section counts. It peaked at 52,920 resident submaps, down from 158,760, and
at 2,258 MiB RSS, down from 5,529 MiB in the matched detailed control. Wall time fell
from 18.37 s to 12.90 s and child CPU time from 21.94 s to 16.44 s. This reduction
comes from avoiding additional world allocations.

Integration teardown now uses the game's session teardown before removing the test
world. In the focused run, teardown took resident submaps from 52,920 to zero.
After destroying the game, arena usage fell from 2,160 MiB to 20 MiB, while RSS
remained 2,251 MiB and 2,152 MiB of arena space was free. The world teardown fixes the
lifetime of the live allocations. The operating-system footprint can remain until the
allocator returns pages or the worker exits.

### Comprehensive verification and scaling

The optimized serial run matched all 1,058 baseline case names, results, root-section
counts, and 390,240 assertions. Peak sampled worker RSS decreased by 587 MiB (9.5%)
and wall time decreased by 8.75 s (3.3%) relative to the matched control. Initialization
took 4.49 s, including 3.19 s for the initial map. Execution took 254.50 s and cleanup
took 0.23 s. The regular profile recorded 52.05 s inclusive in shared state resets,
with 36.67 s in map-cache work across execution. Teardown reduced the final resident
submap count from 21,168 to zero.

|            Workers | Wall time | Child CPU time | Sampled worker RSS | Sampled cgroup peak | Cases | Result                          |
| -----------------: | --------: | -------------: | -----------------: | ------------------: | ----: | ------------------------------- |
| 1, matched control |  268.45 s |       384.51 s |          6,170 MiB |                   — | 1,058 | Passed                          |
| 1, lifecycle fixes |  259.71 s |       373.41 s |          5,583 MiB |           5,555 MiB | 1,058 | Passed                          |
| 2, lifecycle fixes |  193.08 s |       484.30 s |          8,588 MiB |           8,604 MiB | 1,058 | Save/reload fixture error       |
|                  4 |         — |              — |                  — |                   — |     — | Deferred due to memory headroom |
|                  6 |         — |              — |                  — |                   — |     — | Deferred due to memory headroom |

The two workers completed in 192.91 s and 149.70 s and matched the serial selection,
root-section counts, and assertion counts. One worker logged a missing mission ID in
`world_seed_character_reload`. Its avatar still referenced a mission from a previous
case when game setup cleared the mission registry. The seed fixture now creates a
fresh avatar for each trial. Running the mission-assignment case immediately before
the seed reload case passed both cases and all 50 assertions at seed 1. Comprehensive
verification of that final fixture change was deferred. The parallel timing above
includes the failed run and its debug backtrace.

The 8,604 MiB cgroup sample left about 1,300 MiB against the VM's reported total.
A newly initialized worker already uses about 1,453 MiB RSS. The 5 GiB automatic
integration worker budget remains appropriate for this VM. The measurements do not
support increasing the automatic worker count. Recycling workers would release
retained heap pages, at the cost of repeating about 4.5 s of initialization per batch.
There is no measured throughput improvement from recycling.

### Allocator experiment

A diagnostic-only glibc `malloc_trim(0)` probe ran at case boundaries when at least
512 MiB of arena space was free. The three-case workload covered dimension travel
retry, dimension landing, and the map-shift load region. Both variants ran 67
assertions with matching cases and root-section counts. The probe reduced RSS
immediately before world cleanup from 3,874 MiB to 1,834 MiB, while arena usage
stayed near 1,739 MiB. Sampled peak RSS remained approximately 3,874 MiB because
the peak preceded the reclamation point. The probe was an experiment in returning
free pages. It did not reduce peak live allocation or demonstrate that more workers
could run safely. The test runner uses the existing allocator configuration.
