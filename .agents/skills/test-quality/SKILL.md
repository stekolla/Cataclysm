---
name: test-quality
description: Write or review Cataclysm tests that avoid flakes, use deterministic fixtures, and clean up global state.
---

# Test Quality

Use when adding or changing automated tests. Follow [build-validation](../build-validation/SKILL.md)
to decide when and how to compile and run them.

## Gates

- Check existing coverage before adding a test. Test each distinct technical contract, not
  every instance of it or incidental implementation details. Delete obsolete tests instead of
  keeping them alongside replacement coverage.
- Use the minimum fixture, simulation duration, and input set that exercise the contract.
  Justify exhaustive generators or nested permutations with coverage that smaller cases miss.
- Test reusable behavior, not authored content or balance. For content-only changes, use
  existing structural checks and interactive gameplay instead of dedicated integration or
  browser regressions. Use a production fixture only for a concrete technical regression
  when a smaller fixture is impractical. See the [testing policy](../../../tests/README.md#guidelines).
- Give each Catch2 case exactly one primary tag. Prefer `[unit]` without game data, a world, or a
  map, then `[data]` for loaded definitions without a world or map. Use `[integration]` only for
  a concrete dependency on initialized game systems, and `[wasm]` for browser-specific execution
  requirements. `[slow]` and `[.]` are modifiers, not classifications.
- For new integration tests, add a short review comment in the source explaining why a cheaper
  execution environment is insufficient. Calling `clear_all_state()` alone does not justify
  integration classification.
- Use deterministic fixtures from `tests/data/TEST_DATA` for data with random, balance, or evolving behavior.
- Avoid assertions that rely on probability, wall-clock time, locale, file order, or current global options unless the test pins them.
- Reproduce reported flakes with the failing `--rng-seed` before accepting the fix.
- When a CI test job fails, inspect its exact invocation. Reproduce it on the final revision with the same filters, ordering, seed, user directory, backend, and shard if applicable. A narrower tag filter or a different suite does not replace that check.
- Keep Lua/C++ integration tests on real bound objects when the binding behavior is under test.
- Load the production Lua module in a [headless test](../../../tests/README.md#lua-behavior)
  instead of copying its logic or requiring manual game setup. Reserve browser tests for
  behavior that depends on the browser.
- Expected `DebugLog(DL::Error, ...)` still makes the test process fail even when assertions pass. Use
  `capture_debug_errors_during` for the injected failure only and assert its exact messages; never clear
  the global observed-error flag or disable the test runner's error check.

## Cleanup

- Use local state instead of a full game reset when local state is sufficient.
- Restore global state with `restore_on_out_of_scope` for calendar, options, globals, and singleton state.
- Use `clear_map()` and explicit player placement when map contents matter.
- Do not leave creatures, items, hooks, worlds, temp files, or option changes that can affect later tests.
- Prefer new `TEST_DATA` fixtures over mutating base-game data in the test body.
