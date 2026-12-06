---
name: build-validation
description: Select and perform efficient validation for Cataclysm changes.
  Use when modifying C++, headers, game data, Lua, tests, or build
  configuration, resolving compilation failures, or determining whether
  a complete game or test build is necessary.
---

# Build Validation

Follow the [repository policies](../../../AGENTS.md). Use the
[targeted validation commands](../../../build-scripts/README.md#targeted-development-validation)
from the repository root.

## Select checks

Check `./dev-status` before rebuilding. Reuse current outputs, or refresh only the browser
assets when the engine is current. Check `./browser status` after reload: what the page loaded
can differ from what is now on disk. See [artifact freshness](../../../build-scripts/README.md#check-development-artifact-freshness).

Start with the minimum meaningful validation. Broaden it when the risk or impact warrants it.

| Change                | Default validation                                                                                                              |
| --------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| Documentation         | Formatting and affected links                                                                                                   |
| JSON definitions      | JSON validation and applicable data-load checks                                                                                 |
| Dialogue and missions | Applicable validators and a game data-load check                                                                                |
| Lua scripts           | Lua formatting, static checks, and [focused headless tests](../../../docs/en/write-bundled-lua.md#validate-without-the-browser) |
| C++ implementation    | Targeted object compilation                                                                                                     |
| C++ header            | Targeted compilation of affected and representative downstream consumers                                                        |
| Gameplay behavior     | Targeted compilation and focused behavioral tests                                                                               |
| Test implementation   | Compile and run affected added or changed tests; for deletions alone, check compilation or discovery only if needed             |
| Build configuration   | Configuration and targeted build checks                                                                                         |

## Compile targeted objects

- Compile changed translation units and affected callers when interfaces change.
- For a header, identify its implementation files and use the existing dependency records to
  choose a small set of relevant downstream consumers. Compile those objects together, not
  every dependent translation unit. Representative compilation does not prove complete
  integration correctness.
- Use actual object targets from the configured Ninja build. On failure, identify the failing
  translation unit and root error, fix related errors together, and retry the affected objects
  before resuming broader validation. Do not retry the full build to find the next error.
  Preserve successful objects and compiler cache entries.

## Estimate complete builds

Dry-run the intended game or test target before starting a complete build. Count pending C++
compilation actions, not all Ninja actions.

| Pending C++ actions | Handling                                                               |
| ------------------- | ---------------------------------------------------------------------- |
| 0–10                | Proceed if the build is relevant.                                      |
| 11–50               | Proceed when integration validation is justified.                      |
| More than 50        | Get user approval or defer the complete build.                         |
| Unknown             | Investigate without compiling; get approval or defer if still unknown. |

If CMake regeneration obscures the action list, do not assume the build is inexpensive.
Explicit authorization to perform a large build satisfies the approval requirement.

## Verify behavior

Run the smallest relevant set of tests that verifies the change. Group related tests into one
invocation per required execution environment and reuse valid build artifacts. Do not rerun
successful tests unless subsequent changes could invalidate their results. Do not execute tests
solely because other tests were deleted.

Leave comprehensive regression testing to existing CI unless a specific failure, unresolved
correctness concern, or material risk warrants broader local verification, or the user requests
it. Do not routinely vary RNG seeds, worker counts, platforms, or execution environments. Stop
once the necessary checks pass.

When reproducing a CI failure, inspect the failing invocation and match the settings relevant to
the failure on the final revision, such as the filter, order, seed, user directory setup, backend,
or shard. Keep the failure-triggering context; do not substitute a narrower filter if that loses
it. Do not run other configurations without a specific reason.

For Lua-only changes, prefer the existing Linux test executable with `--no-build` when it
includes the relevant tests and bindings. It reads current scripts from the checkout; a
browser build and asset refresh are not required for headless cases.

Use the [testing guide](../../../tests/README.md#run-focused-checks) to choose the environment
and a focused test. A filter limits execution, not compilation. Use `--no-build` only when the
executable includes the relevant implementation and test code and can read the required current
data. Never count passes against stale code as verification of the change. Do not build both
Linux and Wasm by default.

For interactive UI or gameplay validation, [reuse the existing player with `./browser`](../browser-testing/SKILL.md)
when it already contains the relevant compiled changes. For packaged content-only changes, use
the [asset refresh target](../../../build-scripts/README.md#refresh-browser-assets) and then
`./browser reload`. Check both artifact timestamps; neither establishes the source revision.

## Report validation

Separate implementation, compilation, linking, and behavioral verification. A linked executable
is not required when the checks performed are appropriate and remaining integration checks are
explicitly deferred. Omit irrelevant categories.

```text
Validation:
- Formatting: passed
- Compilation: character.cpp, monster.cpp passed (representative objects only)
- Behavioral tests: not run
- Integration build: deferred (528 pending C++ objects)
```
