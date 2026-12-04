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
