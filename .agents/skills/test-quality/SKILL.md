---
name: test-quality
description: Write or review Cataclysm tests that avoid flakes, use deterministic fixtures, and clean up global state.
---

# Test Quality

Use when adding or changing automated tests. See the [testing guide](../../../docs/en/dev/guides/testing.md)
to select a runner.

## Gates

- Test one behavior contract, not incidental implementation details.
- Default to isolated `[unit]` tests that run without game data, a world, or a map. Add an
  `[data]` test when the contract needs loaded definitions without a world or map. Use integration
  when the contract requires interacting gameplay systems and `[wasm]` for browser, video, or GPU.
- Use deterministic fixtures from `tests/data/TEST_DATA` for data with random, balance, or evolving behavior.
- Avoid assertions that rely on probability, wall-clock time, locale, file order, or current global options unless the test pins them.
- Reproduce reported flakes with the failing `--rng-seed` before accepting the fix.
- When a CI test job fails, inspect its exact invocation. Reproduce it on the final revision with the same filters, ordering, seed, user directory, backend, and shard if applicable. A narrower tag filter or a different suite does not replace that check.
- Start with a named test and reuse the build with `--no-build` when its compiled inputs are current.
  Use the data suite for content-only logic and the Wasm suite for browser behavior. Broaden
  validation when a change affects shared paths or test isolation beyond the focused case.
- Keep Lua/C++ integration tests on real bound objects when the binding behavior is under test.
- Expected `DebugLog(DL::Error, ...)` still makes the test process fail even when assertions pass. Use
  `capture_debug_errors_during` for the injected failure only and assert its exact messages; never clear
  the global observed-error flag or disable the test runner's error check.

## Cleanup

- Restore global state with `restore_on_out_of_scope` for calendar, options, globals, and singleton state.
- Use `clear_map()` and explicit player placement when map contents matter.
- Do not leave creatures, items, hooks, worlds, temp files, or option changes that can affect later tests.
- Prefer new `TEST_DATA` fixtures over mutating base-game data in the test body.
