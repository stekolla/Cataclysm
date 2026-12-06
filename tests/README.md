# Test Cataclysm

The test cases in `tests/` use the [Catch2 framework](https://github.com/catchorg/Catch2).
Start with a named regression or a narrow tag that covers the behavior you changed.

## Run focused checks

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
./test wasm 'dialogue_window_handles_keyboard_input' --no-build
```

Unit cases skip game initialization. Data cases use the production definition loader and test
fixtures without creating a playable world or loading a map. Integration cases use the game
harness. The runner rejects filters that match no eligible cases.

`./test focus` and `./test focus --wasm` remain available for existing-build reruns. Prefer a
named suite so the runner can select the appropriate initialization. When invoking the Linux
binary directly, use a fresh `--user-dir` for each concurrent run.

## Choose validation by change

| Change                                | Start with                                                                                                                                    |
| ------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| Markdown                              | Formatting and affected links                                                                                                                 |
| Authored dialogue, missions, or items | Existing syntax and structural checks, `./test data game_data_loads_and_finalizes --no-build`, and an interactive check when behavior matters |
| Dialogue or mission engine logic      | A focused test of the affected mechanism, using loaded definitions or a world only if needed                                                  |
| C++ logic                             | Targeted object compilation and a named test when behavior changes                                                                            |
| Bundled Lua                           | [Static checks](../docs/en/write-bundled-lua.md#validate-without-the-browser) and a named headless test                                       |
| Browser input or rendering            | A named Wasm test using the affected window or renderer                                                                                       |
| Browser assets                        | Refresh the asset packages and inspect the affected result                                                                                    |

Run the affected full suite when a change touches shared behavior outside the focused checks
or the scope of a regression is unclear. Use a manual playthrough when behavior spans screens
or systems and automated checks leave a gap. [Serve the existing Wasm build](../build-scripts/README.md#testing-and-reusing-a-browser-build).

```sh
./test unit          # Isolated Linux unit suite (also: ./test)
./test data          # Linux data suite
./test integration   # Linux gameplay integration suite
./test linux         # All three Linux suites
./test browser-smoke # Standalone player game startup, sizing, and browser saves
./test wasm          # Wasm Catch2 suite
./test all           # Linux and Wasm suites, then the player smoke checks
```

CI builds the Linux test executable once, reuses it in separate unit, data, and
integration steps, and uploads their profiles. The browser job uses the `wasm-ci`
preset to build the release game and Wasm test executable together, then runs Wasm
Catch2 tests and browser smoke checks in separate steps against those local outputs.
Every Catch2 case must have exactly one primary classification:

| Tag             | Execution requirements                                                            |
| --------------- | --------------------------------------------------------------------------------- |
| `[unit]`        | No loaded game data, active world, or map initialization.                         |
| `[data]`        | Loaded game definitions, but no active world or map.                              |
| `[integration]` | An active world, map, or interacting game systems.                                |
| `[wasm]`        | Browser-specific execution requirements, such as browser, video, or GPU behavior. |

Subsystem tags and execution modifiers such as `[slow]` and `[.]` do not replace the primary
tag. The runner checks every registered case before filtering, including hidden and slow cases.

## Run native tests in parallel

Use `--jobs N` with `unit`, `data`, or `integration` to build once and run batches of cases
in separate processes. The default is one worker. `--jobs auto` checks available CPUs and
memory, budgets 5 GiB per integration worker or 1 GiB per unit or data worker, and caps the count at four. Use an explicit count to override
that policy. With `--no-build`, both full and filtered runs reuse the existing executable.

```sh
./test integration --jobs auto
./test integration '[vehicle]' --jobs 4 --no-build
./test integration 'failing_case_name' --jobs 1 --seed 1 --no-build
./test integration --jobs 4 --order rand --seed 1337 --no-build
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

Automated tests validate software behavior and reusable gameplay mechanisms, not individual
authored content or balance decisions.

- **Content-only changes:** Do not add dedicated C++ integration tests or automated browser
  regressions for individual NPCs, quests, factions, merchants, encounters, or locations. Run
  existing data loading and structural checks. Use manual or agent-driven gameplay to verify
  authored behavior, such as dialogue branches, progression, or a reward.
- **Engine changes:** Add focused coverage for changed mechanics and avoid duplicating existing
  tests. Prefer isolated `[unit]` cases and minimal, purpose-built fixtures, then `[data]` when
  the contract needs loaded definitions. Use `[integration]` only when the case has a concrete
  dependency on initialized game systems. Calling `clear_all_state()` does not by itself justify
  that classification.
- **Bug fixes:** Test the underlying technical failure, not every content instance it affects.
  Use a production fixture only when it covers a concrete regression and a smaller fixture is
  impractical. Assert the reusable behavior, not incidental wording, quantities, or tuning.

Check existing coverage before adding a test. Cover each distinct technical contract, not every
instance of it, and delete obsolete tests rather than keeping them alongside their replacements.
Use the smallest fixture, shortest simulation, and fewest inputs that exercise the contract.
Exhaustive generators and nested permutations need a concrete justification. Use local state
instead of a full game reset whenever local state is sufficient.

Give each new test a short `///` comment explaining what it checks, why it matters, and how it
exercises the behavior. For new integration tests, also explain in that comment why a cheaper test
environment is insufficient. Reviewers check that justification; the runner does not.

### Browser and UI changes

Use the [interactive browser harness](../build-scripts/README.md#interactive-browser-testing)
and [browser-testing skill](../.agents/skills/browser-testing/SKILL.md) to check real keyboard
navigation, rendered screens, and gameplay flows against the existing player. This complements,
but does not replace, browser smoke tests and automated Catch2 regression tests for reusable UI
behavior. Harness scenarios prepare starting states for interactive checks (for example, a
quest turn-in or a visit to an authored location). They are not automated regression cases.

- Exercise the production refresh path in UI regression tests. Do not prepare layout or paging
  manually.
- For canvas changes, verify the running game's CSS size, backing pixel size, and terminal size
  on resize and high-DPI displays. SDL may overwrite canvas styles during startup.
- For world setup and save changes, test through the browser with the keyboard. Cancel once in
  setup and once in character creation; neither should add an entry to **Continue**. Start two
  games with the same seed and name, reload the page, and verify that deleting one leaves the
  other playable. Check death reload on both Survivor and Extinction.

Survivor is the baseline for new worlds. Keep difficulty balance in the preset table
in [`world.cpp`](../src/world.cpp). Test the stored option values as well as the displayed
preset: loading a save must not reapply the current preset table. The original seed text is
for sharing, not for identifying the save directory.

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
./test integration 'lua_cooking_enjoy_bonus_applies_to_unheated_comestibles' --no-build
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

When generating objects with json definitions, use REQUIRE statements to assert the properties of
the objects that the test needs. This protects the test from shifting json definitions by making it
apparent what about the object changed to cause the test to break.

`clear_all_state()` disables normal map generation. When a test needs production mapgen, save the
previous `disable_mapgen` value and turn mapgen back on after clearing state.

Scratch mapgen can register NPCs in the overmap buffer, including on adjacent overmap tiles.
When a fixture can place NPCs, scope cleanup to the affected area and remove newly registered
NPCs and their faction memberships when the test exits.

For an overmap-only assertion, use `Character::setpos` on the fixture avatar to set the
absolute coordinates. The player override also updates the reality bubble and can load or
generate local maps during a long move or z-level change.

For authoring deterministic tests, use the [test-quality skill](../.agents/skills/test-quality/SKILL.md).
Keep scenarios and assertions about a specific feature with its task guidance.

## Browser gameplay scenarios

Use the [browser gameplay commands](../build-scripts/README.md#direct-gameplay-setup) to
establish prerequisites in the actual game, then test the behavior through its normal
interface. Keep reusable scripts in [browser/scenarios/](browser/scenarios/). Each named
script starts in a fresh world, uses stable content IDs, checks the state it establishes,
and returns a JSON-compatible summary. Share Hub setup through `_hub.lua` and do not commit
generated saves. Use existing focused tests when they cover the behavior.
