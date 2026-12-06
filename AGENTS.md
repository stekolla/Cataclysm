# Cataclysm: Fault Lines agent instructions

- Use **Cataclysm: Fault Lines** as the project name and `cataclysm` for project-owned technical
  names. Keep genuine upstream and attribution references. Do not add or document third-party
  mod support; JSON and Lua are for the game and its bundled content.
- Search for an existing solution first. Fix the cause without removing requested behavior or
  visible content unless asked.
- Follow the [UI development skill](.agents/skills/ui-development/SKILL.md) when implementing
  or changing interfaces. Reuse [supported UI components](docs/en/ui-components.md).
- Follow the [architecture skill](.agents/skills/architecture/SKILL.md) for new gameplay
  mechanics or specialized interactions, engine capabilities, persistent state, subsystem
  interfaces, Lua bindings, or substantial structural changes. See [architecture guidance](docs/en/architecture.md).
- Use the repository CMake presets through the documented Docker wrappers from the root, not
  `just`. Build the game for browsers and use Linux builds only for tests. Preserve browser
  storage and test fixture paths; do not introduce native player save paths.
- **Never overlap local Linux and Wasm Docker builds.** Check `docker ps` before either and wait
  for any active build, including one started in an earlier turn.
- Format touched files with the CI-pinned tools before building or testing. Do not keep
  unrelated formatter changes. For Markdown, also check affected links.
- Start with a targeted native test. For broader gameplay validation, use
  `./test integration --jobs auto` and reproduce failures with `--jobs 1`.
  See the [test runner guide](tests/README.md#run-native-tests-in-parallel).
- Give every Catch2 case exactly one primary tag: `[unit]`, `[data]`, `[integration]`, or `[wasm]`.
  Prefer `[unit]`, then `[data]` when loaded definitions suffice. Use `[integration]` only for
  a concrete dependency on initialized game systems; explain in a short comment why a cheaper
  environment is insufficient. Calling `clear_all_state()` alone does not justify integration.
  Test reusable behavior, not individual authored content. For content-only changes, use existing
  validation and interactive gameplay checks instead of dedicated integration or browser tests. Run a game data-load check
  for dialogue and mission JSON; syntax is not enough. See the [testing policy](tests/README.md#guidelines).
- Keep foundational headers stable. Prefer direct includes, implementation-local constants,
  and existing subsystem interfaces where they fit. Avoid indirect calls or extra allocations
  solely to reduce header dependencies. See [PIMPL for private subsystem state](docs/en/cpp-conventions.md#pimpl-for-private-subsystem-state).
- Follow the [build-validation skill](.agents/skills/build-validation/SKILL.md) when compiling or
  validating changes. Choose checks by change and risk; default to targeted C++ object
  compilation for intermediate checks and to resolve compile errors.
- Estimate rebuild scope before a complete game or test build. Get user approval for more than
  50 pending C++ compilation actions unless already authorized. If the count is inconclusive,
  investigate without compiling; get approval or defer if it remains unknown.
- Never clean build directories or compiler caches as a troubleshooting shortcut. Report the
  validation performed and explicitly identify deferred checks.

## Before editing

Follow the applicable guidance, not just this index. For anything not listed, use the
[task index](docs/en/index.md).

- [C++ conventions](docs/en/cpp-conventions.md) · [build, browser saves, and formatting](build-scripts/README.md) · [focused tests](tests/README.md)
- [UI development](.agents/skills/ui-development/SKILL.md) for interface changes · [browser testing](.agents/skills/browser-testing/SKILL.md) for interactive checks
- [NPC setup](docs/en/define-an-npc.md) · [dialogue checks](docs/en/add-npc-dialogue.md) · [mission state and rewards](docs/en/implement-a-quest.md)
- [Bundled Lua](docs/en/write-bundled-lua.md) · [documentation changes](docs/en/index.md#maintain-a-page) · [issue, commit, and PR workflow](.agents/skills/pr/SKILL.md#workflow)

If work reveals missing or incorrect guidance, update its owning page or skill and fix the
current change before reporting it.

### Game data

Use the [game-data skill](.agents/skills/game-data/SKILL.md) when inspecting, auditing, or modifying
game JSON definitions. Use `python3 scripts/data_query.py` for structured inspection, filtering,
counting, reference discovery, and inheritance tracing. Prefer targeted queries over reading entire
large files. Avoid parsing JSON with regular expressions or writing temporary readers for operations
the utility supports.

Use the [visual map editor](utilities/map-editor/README.md) to inspect, edit, or render mapgen
layouts without building the game. Verify engine-dependent behavior in the game.
