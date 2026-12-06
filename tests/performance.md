# Native test performance

Measurements used the Cataclysm: Fault Lines Linux ARM64 Docker preset, six CPUs,
9.69 GiB of container memory, and RNG seed 1. Wall time excludes Docker startup and
compilation. Worker RSS is the maximum sampled sum of resident set sizes, which can
count shared pages more than once. Repeat the commands in the
[test runner guide](README.md#profile-native-tests) on the same build and machine
when comparing changes.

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
