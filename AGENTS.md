# Cataclysm - Agent Guidelines

- Use **Cataclysm: Fault Lines** as the project name and `cataclysm` as the base for
  project-owned technical names. Keep Bright Nights references for lineage, attribution,
  and genuine upstream links or remotes.
- Search for an existing solution before writing new code. Fix the cause of bugs without
  removing requested behavior or visible content unless asked.
- Follow the [build guide](docs/en/dev/guides/building.md). Use the repository's CMake presets
  through the documented Docker wrappers from the repository root. Do not use `just` or a
  `justfile`. Build the game for browsers and use Linux builds only for tests. Preserve browser
  storage and test fixture paths. Do not document or add native player save paths.
- Format touched files before building or testing. Do not retain unrelated formatter changes.
- Write isolated `[unit]` tests by default. Use integration tests only for behavior that
  requires real systems to interact. Use `[data]` when a test needs loaded definitions without
  a world or map. CI runs only the unit suite.
- Use the formatter versions from the CI workflow, not newer local substitutes. After bulk
  formatting, run the formatting checks and compile the game and tests before pushing.
- For dialogue and mission JSON, run a test that loads game data. JSON syntax checks do not
  catch definitions accidentally nested inside a response array.
- Before adding mission responses to an NPC, check `TALK_COMMON_MISSION.json` for
  shared responses already attached to the same topic.
- `has_assigned_mission` and `has_available_mission` mean exactly one. For menus that
  support one or more missions, negate the corresponding `has_no_*_mission` condition.
- `u_has_mission` reads the active avatar. Dialogue tests for this condition must put
  mission state on `get_avatar()` and restore it afterward; a local dialogue actor is not enough.
- In read-only C++ mission queries, use `get_type().id`; `mission_id()` is not const.
- To check loot membership through nested item groups, use `item_group::every_possible_item_from`.
- For scripted item rewards, verify actual delivered quantities. Bare `u_buy_item` adds
  `count - 1` to an item's default charges; a container reward uses the specified quantity.
- For an unbound mission (`assign_mission`), keep NPC-specific item exchanges in the
  resolving dialogue. Mission end effects otherwise address a placeholder NPC.
- Put `npc_class` variants after their base class in the same file. Forward `copy-from`
  references can leave the variant undefined at NPC template validation.
- In `npc_class.skills`, write fixed base levels as `"level": { "constant": 7 }`.
  A bare number is accepted for `bonus`, not for `level`.
- `dynamic_line` does not accept a top-level `or` like a response condition does.
  Use supported conditional line forms and verify them by loading the data.
- A supplemental `talk_topic` definition needs at least one response on the topic already,
  even if the supplement adds only `speaker_effect`.
- Keep all tagged targets of a `MGOAL_KILL_MONSTERS` encounter in the same 12-by-12 submap.
  The kill goal counts targets as their submap loads, not when mission mapgen places them.
- Start with a named case in the smallest relevant suite. Reuse a compatible build with
  `--no-build`, including for data checks after JSON-only edits. Use a focused Wasm case for
  browser input or rendering. Reserve full suites for broader regression risk and manual
  playthroughs for behavior that spans screens or systems where automation leaves a gap.
  Markdown changes need formatting and link checks.
- **Never overlap local Linux and Wasm Docker builds.** They share the Docker VM's memory.
  Check `docker ps` before starting either build and wait for any active build to exit,
  including background builds started in an earlier turn. Rebuild only when inputs change
  or a failure requires it. Reuse the browser game built by the Wasm test suite for manual
  checks. If the user objects to waiting, ask before starting another long build and report
  what remains unverified.
- When a mistake reveals a missing or incorrect rule, update the relevant guide or skill and
  fix the current branch before summarizing.

## Read the guidance for your task

Before editing, open the relevant guide. Use the [developer task index](docs/en/dev/index.md)
for tasks not listed below. Read the instructions at the destination, not just the index.
Use the guide's workflow and verification steps for the affected behavior.

| Work                                                     | Start here                                                                                                                                                                                                                      |
| -------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| C++                                                      | [Code style](docs/en/dev/guides/code_style.md)                                                                                                                                                                                  |
| Documentation                                            | [Writing and updating documentation](docs/en/dev/guides/docs.md)                                                                                                                                                                |
| Formatting, linting, or tooling                          | [Formatting and linting](docs/en/dev/guides/formatting.md)                                                                                                                                                                      |
| Tests, including browser UI and missions                 | [Testing guide](docs/en/dev/guides/testing.md) and [test-quality skill](.agents/skills/test-quality/SKILL.md)                                                                                                                   |
| Browser saves                                            | [Browser save behavior](docs/en/game/game_files_and_save_corruption.md)                                                                                                                                                         |
| Lua and C++ bindings                                     | [Lua authoring conventions](docs/en/mod/lua/guides/authoring_conventions.md)                                                                                                                                                    |
| New or substantially revised NPCs, dialogue, or missions | [Dialogue and quest design](docs/en/mod/json/guides/dialogue_and_quest_design.md), then the [NPC](docs/en/mod/json/reference/creatures/npcs.md) and [mission](docs/en/mod/json/reference/creatures/missions_json.md) references |
| New or substantially revised factions or settlements     | [Faction and settlement design](docs/en/mod/json/guides/faction_and_settlement_design.md)                                                                                                                                       |
| Item data                                                | [Items cookbook](docs/en/dev/guides/items.md)                                                                                                                                                                                   |
| Generated files or overmap terrain matching              | [Development practices](docs/en/dev/guides/best_practices.md)                                                                                                                                                                   |
| End-to-end task workflow                                 | [Development workflow](docs/en/dev/guides/workflow.md#quickstart)                                                                                                                                                               |

For documentation work, follow the linked guide's **Before editing** and **Before handing it
back** steps. This applies to new pages and substantive rewrites as well as documentation
changed alongside code.

## Contribution workflow

1. For an issue link, fetch it with `gh`, then run `git gtr new <type>/<issue-id>/<slug>`
   (`feat`, `fix`, `refactor`, `chore`, `build`, `ci`).
2. Commit atomically with [Conventional Commits](docs/en/dev/guides/pr_title_guidelines.md);
   omit the body and footer unless critical.
3. Follow the [PR skill](.agents/skills/pr/SKILL.md) and use the repository's PR template if available.
   Prefer ASD-STE100 Simplified Technical English. Track `gh pr checks` until done; fix
   branch-owned failures, and rerun or report transient failures with the failing job.
