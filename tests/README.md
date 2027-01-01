# Test Cataclysm

The test cases in `tests/` use the [Catch2 framework](https://github.com/catchorg/Catch2).

## Test text grids

The Linux test target uses the same [text grid](../src/ui/text_grid.h) as the browser.
It runs without SDL or a terminal. [Headless input](../src/ui/headless.cpp) returns a
timeout by default. Inspect cells directly for layout and style checks. Use Wasm for
interactive screens that consume SDL events and for tile rendering.
Use the [headless playtest runner](../docs/en/headless-playtest.md) for opt-in location
scenarios that drive gameplay with scripted keys.

Run `./test unit '[text_grid]'` for text placement, clipping and shared storage.
Run `./test data '[text_grid]'` for palette checks after color initialization.
Run `./test wasm '[text_grid]'` for partial frame updates, nested clipping, map edges,
vehicle previews and loading images.
See [the grid tests](text_grid_test.cpp) for examples.

## Run focused checks

Follow [build-validation](../.agents/skills/build-validation/SKILL.md#verify-behavior) for
local execution limits. Start with the smallest selection that verifies the change; leave
broader regression testing to CI by default.

Pass a quoted Catch2 test name, tag, or wildcard to a suite. Use `--list` to find eligible
case names. Listing uses the existing binary and skips game initialization.

**Compilation scope:** `./test unit "[relevant_tag]"` still builds the Linux test executable,
which can trigger substantial C++ compilation. For browser behavior, `./test wasm` can reuse
the engine objects already compiled by the player when both use the same
[Docker storage backend](../build-scripts/README.md#docker-build-storage), but may
still need to compile test sources, link the test runner, or update its assets. Use the
[build-validation skill](../.agents/skills/build-validation/SKILL.md) to estimate the build
before invoking it and follow the [rebuild approval policy](../AGENTS.md).

**Executable reuse:** Use `./test unit "[relevant_tag]" --no-build` only when the existing
test executable already includes the relevant implementation and test code and can access
the required current data. The Linux runner reads the current checkout's JSON and uses a fresh
test directory for each focused run. Wasm reuse also requires current
[asset packages](../build-scripts/README.md#refresh-browser-assets); `--no-build` skips updating
them. A pass against stale compiled code does not validate the current change.

**Execution and coverage:** A filter limits which tests run, not what compiles. Pick cases
that exercise the changed behavior; a successful compile or test listing does not verify it.

```sh
./test unit 'dialogue_escape_does_not_select_an_option'
./test integration --list
./test integration 'mission_fixture_delivery_requires_explicit_deposit' --no-build
./test data 'game_data_loads_and_finalizes' --no-build
./test wasm 'dialogue_window_handles_keyboard_input'
```

Unit cases skip game initialization. Data cases use the production definition loader and test
fixtures without creating a playable world or loading a map. Integration cases use the game
harness. The runner rejects filters that match no eligible cases.

`./test focus` and `./test focus --wasm` remain available for existing-build reruns. Prefer a
named suite so the runner can select the appropriate initialization. When invoking the Linux
binary directly, use a fresh `--user-dir` for each concurrent run.

## Choose validation by change

Use the [build-validation checklist](../.agents/skills/build-validation/SKILL.md#select-checks)
to choose checks by change type. For dialogue and mission JSON, syntax checks are not enough:
run the existing game data-load check with `./test data 'game_data_loads_and_finalizes' --no-build`
when the executable is current, or omit `--no-build` when it needs rebuilding.

## Choose a test suite

Every Catch2 case must have exactly one primary classification:

| Tag             | Execution requirements                                                            |
| --------------- | --------------------------------------------------------------------------------- |
| `[unit]`        | No loaded game data, active world, or map initialization.                         |
| `[data]`        | Loaded game definitions, but no active world or map.                              |
| `[integration]` | A concrete dependency on initialized world or game-session state.                 |
| `[wasm]`        | Browser-specific execution requirements, such as browser, video, or GPU behavior. |

Subsystem tags and execution modifiers such as `[slow]` and `[.]` do not replace the primary
tag. The runner checks every registered case before filtering, including hidden and slow cases.

## Run native tests in parallel

Use `--jobs N` with `unit`, `data`, or `integration` to build once and run batches of cases
in separate processes. The default is one worker. `--jobs auto` checks available CPUs and
memory, budgets 5 GiB per integration worker or 1 GiB per unit or data worker, and caps the count at four. Use an explicit count to override
that policy. With `--no-build`, both full and filtered runs reuse the existing executable.

```sh
./test integration '[vehicle]' --jobs auto --no-build
```

The worker count applies to one invocation. Each worker uses a private working directory,
temporary directory, home, test user directory, config, and save. Workers read game assets
and test fixtures from the checkout. Successful runs update the local timing estimates used to
balance future shards. Delete `out/test-runs/durations.json` to start with fresh estimates.

Every run leaves a `summary.json` under the printed `out/test-runs/run-*/` directory.
It includes the filter, seed, worker exit status, case counts, assertion counts, and
per-case results. Failed runs also keep the worker directories and `console.log` files.
The runner marks missing, repeated, and unexpected cases as failures. Use
`--timeout SECONDS` to put a limit on each worker when needed. The default has no timeout.

Routine native suites exclude slow and hidden cases. To explicitly run one of those
cases in the existing native build, use `./test focus 'exact_case_name'` or
`./test focus '[slow]'`. The legacy focus entry point runs in the checkout, which also
supports hidden cases that intentionally export files there.

## Profile native tests

```sh
./test integration '[vehicle]' --jobs 1 --no-build --profile
./test integration '[vehicle]' --jobs 1 --no-build --profile-memory
```

Profiling records scoped initialization, execution, cleanup, and reset metrics. Inclusive
duration includes instrumented children. Exclusive duration and its percentage subtract
those children. Compare wall-clock time across worker counts and sum worker CPU time to
distinguish elapsed-time savings from reduced work. The report also includes sampled
aggregate worker RSS and sampled cgroup memory where available. Case records include the Catch2
tags and root-section count.

Each profiled worker has a `memory_timeline` in `summary.json`. Startup, initialization, case,
and cleanup events record process RSS, peak RSS, virtual size, and resident submap count.
Use `--profile-memory` for diagnostic runs that also need PSS, private dirty memory, glibc
allocator statistics, and snapshots around shared state resets. Reading Linux
`smaps_rollup` adds overhead and can perturb timings. Use the regular profiling mode for
wall-clock comparisons. Memory fields are omitted when the platform or allocator does
not provide them. Container memory includes resources such as filesystem cache that are
outside worker RSS.

Use a fixed seed, the same selection and binary, and an otherwise idle machine when
comparing runs. See the [native test benchmark](performance.md) and the
[build health check](../build-scripts/README.md#measure-build-performance).

## Guidelines

Use the [test-quality skill](../.agents/skills/test-quality/SKILL.md) to decide whether
coverage is missing and how to structure it. Engine changes do not automatically need new tests:
check existing coverage first. Do not add dedicated automated coverage for individual authored
content or balance decisions in any classification. Use existing validation and interactive
gameplay to check authored behavior such as dialogue branches, progression, or rewards.

For each new integration test, add a short source comment explaining which dependency requires
initialized world or game-session state and why a cheaper test environment cannot provide it.
Reviewers check that justification; the runner does not.

### Browser and UI changes

Use the [interactive browser harness](../build-scripts/README.md#interactive-browser-testing)
and [browser-testing skill](../.agents/skills/browser-testing/SKILL.md) to check real keyboard
navigation, rendered screens, and gameplay flows against the existing player. Use automated
checks for reusable UI behavior when needed. Harness scenarios prepare starting states for
interactive checks (for example, a quest turn-in or a visit to an authored location).
They are not automated regression cases.

- Exercise the production refresh path in UI regression tests. Do not prepare layout or paging
  manually.
- For canvas changes, verify the running game's CSS size, backing pixel size, and terminal size
  on resize and high-DPI displays. SDL may overwrite canvas styles during startup.
- For world setup and save changes, test through the browser with the keyboard. Cancel once in
  setup and once in character creation; neither should add an entry to **Continue**. Start two
  games with the same seed and name, reload the page, and verify that deleting one leaves the
  other playable. Check death reload on both Survivor and Extinction.

Survivor is the baseline for new worlds. Keep difficulty balance in the preset table
in [`world.cpp`](../src/world.cpp). Check that stored options and the displayed preset survive
a save round trip without pinning production values: loading a save must not reapply the
current preset table. The original seed text is for sharing, not for identifying the save directory.

### Mission and dialogue changes

- Give the avatar a valid ID in tests that assign missions, and restore the original ID afterward.
- Count stackable currency by charges when checking payments.
- Exercise conditional dialogue through response generation. A string condition missing from the
  condition dispatcher can silently evaluate to false.

### Lua behavior

Use the [existing Lua tests](catalua_test.cpp) as examples. Create a state with
`make_lua_state()` to run an isolated script against the real Lua runtime and registered
bindings. Use the data or integration suite when a script needs definitions or live game
state. Prefer loading the production module to reproducing its logic in a test.
When a test needs the live Lua state, restore the callback entries and globals it changes
on exit. Do not reinitialize the live tables: that removes registrations needed by later tests.

```sh
./test unit 'lua_require_relative' --no-build
./test data 'game_data_loads_and_finalizes' --no-build
./test unit 'lua_cooking_enjoy_bonus_applies_to_unheated_comestibles' --no-build
```

Replace the example with the case that exercises your change. For Lua-only edits, the
Linux runner reads the current scripts. For new or changed C++ tests or bindings, rebuild
the Linux test executable after [estimating compilation](../build-scripts/README.md#estimate-a-rebuild).

### Test isolation

The integration runner loads an 11 × 11 submap bubble by default (`REALITY_BUBBLE_SIZE`
4), matching gameplay. It applies any `--option_overrides` passed to the native
test executable before sizing the map. Derive fixture bounds from the map itself,
for example with `points_on_zlevel(z)`, instead of using the compile-time maximum.

When creating tests, ensure that all objects used (directly or indirectly) are fully reset before
testing. Several tests have been rendered flaky by properties of randomly generated objects or
interactions between tests via global objects (often the player object). As a general guideline,
test cases should be standalone (one test should not rely on the output of another).

When generating objects from JSON definitions, use `REQUIRE` to assert only the prerequisites
the test actually needs. For example, require enough charges for a payment rather than pinning
the fixture's exact production charge count.

`clear_all_state()` disables normal map generation. When a test needs production mapgen, save the
previous `disable_mapgen` value and turn mapgen back on after clearing state.

Scratch mapgen can register NPCs in the overmap buffer, including on adjacent overmap tiles.
When a fixture can place NPCs, scope cleanup to the affected area and remove newly registered
NPCs and their faction memberships when the test exits.

For an overmap-only assertion, use `Character::setpos` on the fixture avatar to set the
absolute coordinates. The player override also updates the reality bubble and can load or
generate local maps during a long move or z-level change.

Keep scenarios and assertions about a specific feature with its task guidance.

## Browser gameplay scenarios

Use the [browser gameplay commands](../build-scripts/README.md#direct-gameplay-setup) to
establish prerequisites in the actual game, then test the behavior through its normal
interface. Keep reusable scripts in [browser/scenarios/](browser/scenarios/). Each named
script starts in a fresh world, uses stable content IDs, checks the state it establishes,
and returns a JSON-compatible summary. Share Hub setup through `_hub.lua` and do not commit
generated saves. Use existing focused tests when they cover the behavior.
