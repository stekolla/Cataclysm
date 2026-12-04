# Build performance measurements

The control checkout uses `bfe0bd4`, which adds reporting to the original build configuration.
Measurements use an Apple M4 Pro with six CPUs and 9.7 GiB of RAM visible in Docker. The
toolchain is Emscripten 6.0.8, Ninja 1.11.1, ccache 4.9.1, and Clang 22.1.8 for native tests.
The shared ccache had an 8 GB limit and was nearly full. Times are wall clock unless otherwise
labeled.

## Incremental Wasm control

| Isolated change                | Build time | C++ actions | Links | Asset packages |
| ------------------------------ | ---------: | ----------: | ----: | -------------: |
| None                           |     0.268s |           0 |     0 |              0 |
| Edit an existing JSON file     |     0.853s |           0 |     0 |              1 |
| Add a JSON file                |     2.050s |           0 |     0 |              1 |
| Remove a JSON file             |     2.074s |           0 |     0 |              1 |
| Change `main.cpp` content      |     8.569s |           1 |     1 |              0 |
| Change `character.cpp` content |    29.211s |           1 |     1 |              0 |

The C++ changes added a unique compiler diagnostic. Restoring the corresponding files
recorded one ccache hit each and took 4.064s and 4.382s, including linking.

## Build configuration and shared objects

Changing the Wasm compile limit from six to four and back reconfigured both Ninja pools
without compiling or linking. The version header kept its mtime. The six-job automatic limit
on this host follows the resource budget in the wrapper.

The first Wasm test build after the player compiled 229 test objects, built the fixture package,
and linked the test page. It reused every engine object. The next player build performed zero
compiles and links. A separate Docker container observed the active build's lock.

The new distribution directory built in 99.766s, including dependency fetch and configuration.
The build recorded 392 cache hits and 371 misses across the C and C++ compiler calls. Linking
took 4.918s. Both development and distribution built a 92,191,139-byte Wasm file and passed
the browser resize, tileset, and saved-profile checks. Browser startup and game initialization
were sampled once per profile.

## Optimization samples

Each sample measures one compiler action with ccache bypassed.

| Toolchain and source    | Current | `-O2 -g0` | `-O1 -g0` | `-O0 -g0` |
| ----------------------- | ------: | --------: | --------: | --------: |
| Wasm `main.cpp`         |  3.049s |    2.936s |    2.936s |    2.717s |
| Wasm `character.cpp`    |  9.430s |    9.714s |    8.924s |    6.154s |
| Linux `character.cpp`   | 19.520s |   13.277s |   12.977s |    7.157s |
| Linux `string_test.cpp` |  1.410s |    1.313s |    1.195s |    1.092s |

For Wasm `character.cpp`, the `-O0` object grew from 1.9 MB to 7.5 MB. Linux `-O2 -g0`
reduced that object's size from 21 MB to 2.7 MB. The Wasm presets retain their existing
optimization levels. The Linux preset uses `-O2 -g0`. A representative test is pending
the next rebuild needed for development.

The Wasm control completed the wait benchmark through 3,600 simulated turns per scene.
It measured 0.0731 ms per turn in the field, 0.0836 ms in town, 0.0438 ms at a fireplace, and
0.0419 ms during a hay fire.

A Clang trace for `catalua_bindings_map.cpp` recorded 11.36s in the frontend and 2.72s in
the backend. Function template instantiation occupied 7.09s and optimization took 0.07s.
The binding already compiles at `-O0 -g0`.

## Wasm precompiled header experiment

Compared `wasm-tiles` with a separate preset inheriting from it with `CATA_USE_PCH=ON`.
Both used Emscripten 6.0.8, `-O3`, and the six-job compile limit. Each sample ran once,
serially, using `scripts/profile-build-action.py` with ccache bypassed. GNU `time -v` measured
PCH generation through its individual Ninja target; GNU `time` also recorded peak RSS for
each compiler action.

| Translation unit     | Without PCH |    With PCH | Improvement | Peak RSS without / with PCH |
| -------------------- | ----------: | ----------: | ----------: | --------------------------: |
| `activity_speed.cpp` |      2.203s |      1.697s |       23.0% |   364.1 / 343.6 MiB (-5.6%) |
| `character.cpp`      |      9.957s |      9.545s |        4.1% |   973.1 / 967.3 MiB (-0.6%) |
| `item.cpp`           |     11.713s |     10.845s |        7.4% | 1045.3 / 1033.8 MiB (-1.1%) |
| `map/map.cpp`        |      8.640s |      8.322s |        3.7% |   896.5 / 890.8 MiB (-0.6%) |
| `map/lightmap.cpp`   |      3.568s |      3.376s |        5.4% |   535.5 / 516.8 MiB (-3.5%) |
| `monmove.cpp`        |      4.151s |      3.916s |        5.7% |   587.0 / 577.0 MiB (-1.7%) |
| **Total time**       | **40.232s** | **37.701s** |    **6.3%** |                             |

Generating the 15.1 MiB PCH took 1.08s and peaked at 142.5 MiB RSS. Including that action,
the six-object sample improved by 3.6%. All PCH-enabled sample commands used Clang's
`-include-pch`. Temporarily moving the compiled header caused Clang to reject the
`activity_speed.cpp` action rather than fall back to textual inclusion.

With the existing ccache 4.9.1 settings, Ninja rebuilt `activity_speed.cpp` and
`map/lightmap.cpp` twice in one container and again after a container restart. All six
compiler calls were uncacheable (`Could not use precompiled header`), with zero hits and
zero cache writes. The PCH itself was not rebuilt on restart. The
[ccache manual](https://ccache.dev/manual/4.9.1.html#_precompiled_headers) requires relaxing
`pch_defines` and `time_macros` checks to cache PCH builds. SDL's
`-fno-pch-timestamp` addresses changing PCH contents, not those checks, so it was not added.
Cache settings and compiler validity checks were left unchanged.

The generated Ninja graph still shares the engine objects between the Wasm game and test
targets. The compile database confirmed all 61 Lua binding translation units kept `-O0 -g0`
and no PCH. Distribution and native Linux configurations produced no game PCH actions
even with the option explicitly enabled.

**Recommendation: keep PCH off.** The uncached sample fell below the 10% cutoff, peak
memory savings were small, and cache reuse did not work under the current settings.
No broader rebuild, source-edit or forced PCH regeneration test, or project-header
experiment was run.
