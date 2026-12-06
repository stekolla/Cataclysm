---
name: test-quality
description: Write or review Cataclysm tests that avoid flakes, use deterministic fixtures, and clean up global state.
---

# Test Quality

Use when deciding whether to add, modify, or remove automated tests. Follow
[build-validation](../build-validation/SKILL.md) to decide when and how to compile and run them.

## Decide whether coverage is necessary

- Check existing coverage first. If it adequately covers the changed behavior, do not add a test.
- When a distinct technical contract is missing, extend existing coverage where practical.
  Create a new test only if it provides meaningful coverage otherwise absent.
- Remove obsolete or redundant coverage when replacing it.

## Test reusable behavior

Keep procedural sampling and scenario-based gameplay verification opt-in. Reuse
[browser snapshots](../../../docs/en/browser-snapshots.md) for repeated interactive checks
instead of regenerating the world or adding permanent tests for authored content.

- Test mechanisms and behavioral contracts, not each instance of them. In every automated
  classification, do not add dedicated tests for individual NPCs, quests, dialogue trees,
  merchants, locations, items, or other authored content. Do not enforce gameplay balance
  decisions in tests.
- For content changes, use existing structural validation and interactive gameplay checks.
- Use a production fixture only when it demonstrates a distinct technical contract and a
  smaller fixture is impractical.

## Minimize execution requirements

- Classify each Catch2 case by what it needs initialized, not how many components it exercises.
  Give it exactly one primary tag. Prefer `[unit]` without game data, a world, or a map, then
  `[data]` for loaded definitions without a world or map. Use `[integration]` only for a
  concrete dependency on initialized world or game-session state and `[wasm]` for
  browser-specific execution requirements. `[slow]` and `[.]` are modifiers, not classifications.
- Interactions between locally constructed objects do not inherently need integration testing.
  For each new integration test, add a short source comment naming the dependency that requires
  initialized world or game-session state and why a cheaper environment cannot provide it.
- Prefer local objects, deterministic fixtures, and directly establishing prerequisite state.
  Do not use `clear_all_state()` as boilerplate; calling it does not justify integration.

## Minimize test complexity

- Use the smallest fixture, simulation duration, and input set that establish the contract.
  Cover meaningful boundaries and distinct failure modes rather than exhaustive permutations.
- Avoid statistical sampling when deterministic verification is sufficient. Do not simulate
  unrelated gameplay to establish prerequisites.
- Assert observable behavior, not incidental wording, production tuning values, or
  implementation details.
- Use `[slow]` only for legitimate expensive coverage that cannot reasonably be simplified.

## Determinism and test harnesses

- Use deterministic fixtures from `tests/data/TEST_DATA` for data with random, balance, or evolving behavior.
- Avoid assertions that rely on probability, wall-clock time, locale, file order, or current global options unless the test pins them.
- Reproduce reported flakes with the failing `--rng-seed` before accepting the fix.
- Keep Lua/C++ integration tests on real bound objects when the binding behavior is under test.
- Load the production Lua module in a [headless test](../../../tests/README.md#lua-behavior)
  instead of copying its logic or requiring manual game setup. Reserve browser tests for
  behavior that depends on the browser.
- Expected `DebugLog(DL::Error, ...)` still makes the test process fail even when assertions pass. Use
  `capture_debug_errors_during` for the injected failure only and assert its exact messages; never clear
  the global observed-error flag or disable the test runner's error check.

## Cleanup

- Restore global state with `restore_on_out_of_scope` for calendar, options, globals, and singleton state.
- Use `clear_map()` and explicit player placement when map contents matter.
- Do not leave creatures, items, hooks, worlds, temp files, or option changes that can affect later tests.
- Prefer new `TEST_DATA` fixtures over mutating base-game data in the test body.
