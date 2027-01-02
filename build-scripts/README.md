# Build, run, and format Cataclysm

Cataclysm is built for desktop browsers with Emscripten and WebAssembly. Native game
builds are not supported. The repository's Docker environment provides the pinned Emscripten SDK,
Linux test toolchain, Python, and headless Chromium.

## Requirements

- Docker Desktop or Docker Engine, running
- A desktop browser with WebAssembly JavaScript Promise Integration (JSPI)

Run commands from the repository root. Docker uses the host architecture automatically: Apple
Silicon uses `linux/arm64`, and x86-64 systems use `linux/amd64`. Do not force a platform or use
emulation.

The launcher builds the Docker image automatically if it is missing.

## Build and Run

If you have an existing bind-mounted build, [migrate it](#migrate-an-existing-build) before
using the default named-volume storage, or set `CATA_DOCKER_STORAGE=bind` to keep using it.
From the repository root, build and serve the game:

```sh
./play
```

Open <http://127.0.0.1:8000/> when the build finishes. Choose **Play fullscreen** or **Play in
this tab**. Press **Alt+Enter** or **Control+Command+F** on Mac to toggle fullscreen while playing.
If the browser declines fullscreen, the game fills the tab. The direct player URL
<http://127.0.0.1:8000/cataclysm-tiles.html> skips the homepage. Leave the command running
while you play and press Ctrl+C to stop it. Later builds reuse the first build's outputs.

The build output is at `out/build/wasm-tiles/web` inside Docker. With
[bind-mounted storage](#docker-build-storage), it is also at `out/docker-build/wasm-tiles/web`
on the host, separate from host builds in `out/build`.

The browser build uses CPU compute and [Dusk](../docs/en/change-the-bundled-tileset.md)
graphics for both the local map and the overmap. The game fills the browser viewport and
resizes with it. If the viewport is smaller than the game's minimum UI size, scroll to reach
the rest of the game.
It runs in English with sound disabled.
Use **Save and Quit** (`S`) before reloading. Saves stay in that browser profile for the same site
address and port. Use one Cataclysm tab per site to keep saves consistent.

## Development and distribution profiles

`./play` and `./test wasm` share the `wasm-tiles` development directory and engine objects.
`./play --release` uses the separate `wasm-release` directory and serves the distribution
build from `out/build/wasm-release/web` inside Docker. Both profiles use the same browser features and
save location when served from the same address and port.

Fast development builds rely on incremental compilation and engine object reuse. Keep the
Wasm optimization defaults below. If normal development exposes a compile bottleneck,
evaluate lower optimization for the shared development profile and check browser performance
before adopting it.

### Optimization defaults

| Build                               | C++ compilation | Wasm linking |
| ----------------------------------- | --------------- | ------------ |
| Wasm development and distribution   | `-O3`           | `-O1`        |
| Linux test runner                   | `-O2 -g0`       |              |
| Lua binding files on Wasm and Linux | `-O0 -g0`       |              |

The existing `linux-tests` preset applies `-O2 -g0` to the Linux test runner. Run one
representative test on the next Linux rebuild needed for development. See the
[optimization samples](build-performance.md#optimization-samples) for the measurements.

### Additional optimization comparisons

To compare other optimization levels, define separate configure and build presets in `CMakeUserPresets.json`. Give each
configure preset a unique name, inherit from `wasm-tiles` or `linux-tests`, and set the cache
variables in the table.

| Setting                  | Candidate values            |
| ------------------------ | --------------------------- |
| `CATA_DEV_CXX_OPT`       | `2`, `1`, or `0` with `-g0` |
| `CATA_DEV_WASM_LINK_OPT` | `1` or `0` for Wasm linking |

Use the unchanged presets for the control. Keep a separate directory for each candidate and
use identical Docker resources and cache conditions throughout a comparison. Configure and
build each candidate through the Docker wrapper with
`bash build-scripts/build-preset.sh <preset>`. Set the build preset's targets to
`["cataclysm-tiles", "cata_test-tiles"]` for a Wasm runtime comparison or `["cata_test"]` for
native tests.

Use the player smoke test for binary size and startup timing. Use the existing wait benchmark
for simulation timing through multiple turns in field and town scenes. Substitute the candidate
preset's web directory in both commands to compare variants.

```sh
bash build-scripts/run-docker.sh python3 scripts/run-wasm-tests.py \
    out/build/wasm-tiles/web/cata_test-tiles.html --smoke-only
bash build-scripts/run-docker.sh python3 scripts/run-wasm-tests.py \
    out/build/wasm-tiles/web/cata_test-tiles.html --profile-wait
```

For a native integration measurement, invoke `tests/cata_test` from the candidate build with
`--rng-seed 1 --user-dir="$(mktemp -d)" 'activity skip wait timing'` in Docker.

### Experimental Wasm precompiled header

Leave `CATA_USE_PCH` off for normal development; see the
[Wasm PCH experiment](build-performance.md#wasm-precompiled-header-experiment) for the trade-off.
To reproduce the experiment, inherit from `wasm-tiles` in a separate configure preset and set
`CATA_USE_PCH` to `ON`. Set it back to `OFF` to disable PCH without source changes. Toggling it
changes compiler commands, so use a separate build directory or wait for an already necessary
rebuild.

The standard-library PCH applies only to C++ engine objects shared by the Wasm development
game and tests. Lua binding translation units, third-party libraries, distribution builds,
and native Linux tests are excluded from this option. It does not change optimization or job
limits.

## Build concurrency and compiler cache

`./play` and `./test` share the same controls. Set `CATA_BUILD_JOBS` to limit C/C++ compilation
and `CATA_LINK_JOBS` to set the independent linker limit. The example below uses four compiler
jobs and one linker job.

```sh
CATA_BUILD_JOBS=4 CATA_LINK_JOBS=1 ./test unit
```

By default the wrapper uses the container's CPU affinity and cgroup quota and budgets 1.5 GiB of
memory per compiler job. Linking defaults to one job. Changing the limits regenerates Ninja's
pools without changing compiler arguments.

The Docker wrapper uses ccache with compiler-content hashing and a 32 GB limit. Use
`ccache --show-stats` via the wrapper for storage usage and lifetime cleanup counts, or the
preset build summary for the current build's hits and misses.

## Docker build storage

Source files stay bind mounted at `/workspace` in both modes. All container-side build and
cache paths are unchanged. Select a backend for `./play`, `./test`, or any command run through
`bash build-scripts/run-docker.sh`:

| `CATA_DOCKER_STORAGE` | Build artifacts (`/workspace/out/build`) | Compiler cache root (`/tmp/cata-cache`) | Emscripten cache                       |
| --------------------- | ---------------------------------------- | --------------------------------------- | -------------------------------------- |
| `volume` (default)    | `cataclysm-build-<checkout-id>`          | `cataclysm-ccache`                      | `cataclysm-emscripten-6.0.8`           |
| `bind`                | Host `out/docker-build`                  | Host `out/docker-cache`                 | `emscripten` under the host cache root |

The checkout ID is the Git hash of the physical checkout path (no trailing newline), so
separate checkouts and worktrees do not share build outputs. Moving a checkout changes its ID.
Named volumes persist after containers exit. The compiler cache is shared across checkouts on
the same Docker engine that use the same build UID/GID; the SDK cache is shared only for the
pinned version. Both `/tmp/cata-cache/emscripten` and `/emsdk/upstream/emscripten/cache` refer to
that same SDK cache. A custom build image must use Emscripten 6.0.8 in volume mode.

CI selects `bind` explicitly so GitHub Actions can cache the host directories. To keep using a
custom host cache root locally, set both `CATA_DOCKER_STORAGE=bind` and `CATA_DOCKER_CACHE_DIR`.
An absolute cache path is used as-is; a relative path is resolved from the checkout root.
Volume mode rejects `CATA_DOCKER_CACHE_DIR` except when explicitly migrating from that host cache root.

See the [storage comparison](build-performance.md#docker-storage-comparison) for measured
performance and compatibility.

### Migrate an existing build

1. Stop build wrappers and running Docker containers. Do not start another container against the
   source or destination storage until migration finishes, including builds in other checkouts that
   share either cache.
2. Check the original size with `du -sh out/docker-build out/docker-cache` (substitute your custom
   cache root if set). Migration temporarily duplicates this data and needs space on the **Docker
   VM's disk**, not just on the host. Run `docker system df -v` to inspect Docker usage.
3. From the repository root, run:

   ```sh
   bash build-scripts/run-docker.sh --migrate-storage
   ```

   The helper estimates the copy and checks free space before writing. It copies in Docker,
   preserves modification times, permissions, symlinks, and directory structure, and leaves
   original directories untouched. A populated build volume is never overwritten. Populated
   shared cache volumes are reused as-is; host cache entries are not merged into them. If a
   copy fails midway, the wrapper refuses volumes marked incomplete. Inspect them before
   explicitly removing any partial volume you no longer need and retrying.
4. Unset `CATA_DOCKER_STORAGE` (or set it to `volume`) and use the
   [Ninja dry-run checks](#estimate-a-rebuild) before starting a build. To switch back, set
   `CATA_DOCKER_STORAGE=bind`. Each backend keeps its own build state; subsequent builds are not
   copied back. Do not run builds on both backends in parallel.

### Access and inspect volume contents

Volume-mode files are not visible through host `out/docker-build`. Use the Docker wrapper to
inspect files, export a compilation database, or
[serve an existing browser build](#testing-and-reusing-a-browser-build). For example:

```sh
bash build-scripts/run-docker.sh \
    cat out/build/wasm-tiles/compile_commands.json > out/wasm-compile-commands.json
```

The exported database still uses container paths such as `/workspace`; use it inside Docker
or translate those paths for host-only tooling. To inspect or retire volumes:

```sh
docker volume ls --filter name=cataclysm-
docker system df -v
bash build-scripts/run-docker.sh df -h /workspace/out/build
docker volume inspect <volume-name>
docker volume rm <obsolete-volume-name>
```

Only remove a volume after confirming no containers or checkouts need its outputs or cache.
Removing a shared cache affects all checkouts that use it.

## Targeted development validation

Use the [build-validation skill](../.agents/skills/build-validation/SKILL.md) to choose checks
and apply the [rebuild approval policy](../AGENTS.md). Run these commands from the repository root.

### Compile individual C++ objects

Use the actual object target from the configured build. This applies the configured compiler,
flags, and compiler cache and produces reusable Ninja outputs without linking the game.

```sh
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-tiles \
    --target src/CMakeFiles/cataclysm-tiles-common.dir/character.cpp.o

bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-tiles \
    --target src/CMakeFiles/cataclysm-tiles-common.dir/character.cpp.o \
             src/CMakeFiles/cataclysm-tiles-common.dir/monster.cpp.o
```

Find valid targets with `ninja -t targets all`. Match the full path: different sources may share
a basename. The configured `out/build/wasm-tiles/compile_commands.json` inside Docker
(`out/docker-build/wasm-tiles/compile_commands.json` on the host in bind mode) maps source paths to compiler
commands; find the object path in the `-o` argument and confirm it in Ninja's listing.

```sh
bash build-scripts/run-docker.sh ninja -C out/build/wasm-tiles -t targets all \
    | grep -F '/character.cpp.o:'
```

### Estimate a rebuild

Dry-run the relevant target in an existing configured Docker build. Use `ninja -n` directly for
inspection: the preset build wrapper can configure before forwarding Ninja arguments.

```sh
# Wasm game
bash build-scripts/run-docker.sh ninja -C out/build/wasm-tiles -n cataclysm-tiles
# Wasm tests (shared development build directory)
bash build-scripts/run-docker.sh ninja -C out/build/wasm-tiles -n cata_test-tiles
# Linux tests
bash build-scripts/run-docker.sh ninja -C out/build/linux-tests -n cata_test
```

Count `Building CXX object` lines, including any test and dependency C++ objects. Exclude C
compilation, CMake configuration, linking, and asset packaging; Ninja's progress total includes
those actions too. If the graph is missing or Ninja stops at `Re-running CMake`, the count is
unknown, not zero. The glob check can cause this even without a real change because a dry run
cannot observe the result of the check. Use `-d explain` to diagnose the stop and inspect the
configured graph and [dependency records](#inspect-header-dependencies) without compiling.
Those records describe possible fan-out, not the exact pending action count.

### Inspect header dependencies

```sh
bash build-scripts/run-docker.sh python3 scripts/analyze-build-dependencies.py \
    out/build/wasm-tiles --header src/item.h --json
```

Use the `dependents` object paths to choose a few consumers that exercise the changed interface
across relevant subsystems. Include the header's implementation where applicable. Incomplete
Ninja records can undercount fan-out; an absent path does not prove that the file is unaffected.

For content-only changes, see [browser executable reuse](#testing-and-reusing-a-browser-build)
and [asset refresh](#refresh-browser-assets) below. See the [testing guide](../tests/README.md#run-focused-checks)
for test executable reuse.

## Testing and Reusing a Browser Build

See the [testing guide](../tests/README.md) to choose a suite. The player and the Wasm test runner
share engine objects and the common asset package in `wasm-tiles`. `./play` builds
`cataclysm-tiles`, `./test wasm` builds `cata_test-tiles`, and `./test browser-smoke` builds and
checks the player. The preset wrapper serializes requests for the same build directory.

If you already built the player, serve that output without rebuilding. From the repository
root, with port 8000 free:

```sh
CATA_DOCKER_PUBLISH=1 bash build-scripts/run-docker.sh \
    python3 -m http.server 8000 --bind 0.0.0.0 --directory out/build/wasm-tiles/web
```

Open the same URL as for `./play`. Reuse the player only when it already contains the relevant
compiled changes. If only packaged assets changed, refresh those packages without relinking.

## Interactive Browser Testing

Use `./browser` to drive the real browser game without building. It runs the Docker image's
Chromium and Playwright in one private container per checkout. It serves the existing player
from `out/build/wasm-tiles/web` using the same named-volume or bind storage configuration as the
build. Use the same `CATA_DOCKER_STORAGE` (and, for bind storage, any cache configuration) as
when preparing the build. Changing storage settings requires stopping the old session first.

```sh
./browser start
./browser status
./browser screenshot title.png
# Inspect title.png. If New Game is selected, open it with Enter.
./browser press Enter
./browser screenshot world-setup.png
# Inspect world-setup.png. If Continue is selected, move up to Advanced settings.
./browser press Up
./browser resize 800 480
./browser screenshot world-setup-small.png --viewport
./browser logs --errors --tail 20
./browser stop
```

`start` waits for the runtime and SDL sizing and reuses an existing session without resetting
the page. Inspect a screenshot to confirm which screen is visible. `status --json` includes
the requested and observed viewport, canvas, terminal sizing, focus, and the
[available and loaded artifact identities](#check-development-artifact-freshness).
Missing artifacts require an explicit build; the harness never builds or refreshes them.

Use `press` with Playwright key names such as `ArrowUp`, `Enter`, `Escape`, `PageUp`, and
`Shift+Tab`; `Up`, `Down`, `Left`, `Right`, and `Esc` also work. Use `type "Silent Orchard"`
when a text field is open and `sequence Up Up Enter --delay 100` for short sequences with an
optional extra delay in milliseconds. The harness does not silently refocus the canvas between
inputs; use `./browser focus` explicitly if needed. `resize WIDTH HEIGHT --scale 2` also sets
the device pixel ratio without recreating the page. The game's minimum canvas size still applies.

Screenshots are lossless PNGs in `out/browser/screenshots/` on the host, even in volume mode.
Omit the filename for a unique one, use `--viewport` for the visible viewport instead of the
whole canvas, and use `--overwrite` only when you intend to replace an existing screenshot.
Use `./browser help` for the full command list.

The profile is temporary and isolated from normal player browser storage. `reload` keeps it
but does not save unsaved progress. `stop` discards it; `reset` replaces it with an empty one.
For a failed session, check `./browser logs` before resetting. For packaged content-only edits,
[refresh the assets](#refresh-browser-assets) explicitly and run `./browser reload` on an
existing session to load the new package.

### Direct gameplay setup

Gameplay commands require a development Wasm player and an explicitly enabled `./browser`
session. They run on the game thread at the title screen or while the game is waiting for
gameplay input, not inside unrelated menus, activities, or modal widgets. `game state` can
also inspect the current dialogue topic and rendered responses. Close other modal screens
normally before issuing more setup commands.

See [verify gameplay with browser state](../docs/en/browser-state.md) for targeted captures,
comparison, assertions, and worked save/load and restoration recipes.

Scenarios prepare starting states for manual or agent-driven gameplay checks. The automated
suites do not run them. Use them to play or inspect authored content without adding a dedicated
regression test; see the [testing policy](../tests/README.md#guidelines).

```sh
./browser start
./browser scenario --list
./browser scenario hub-field-test-turn-in
./browser game state
./browser game talk robofac_intercom
./browser screenshot
# Select the actual turn-in response using press or sequence, then inspect the result.
./browser game state
```

| Scenario                          | Starting state                                                                     |
| --------------------------------- | ---------------------------------------------------------------------------------- |
| `hub-intercom`                    | Beside the intercom with the introductory quest unaccepted                         |
| `hub-access-turn-in`              | With the Hub clearance quest active and its objective still at the target          |
| `hub-field-test`                  | At the generated field test site with the encounter untouched                      |
| `hub-field-test-turn-in`          | Beside the intercom with the recorder and the mission awaiting turn-in             |
| `hub-public-access`               | Authorized for public access, near Administration reception on −2                  |
| `hub-robotics-workshop`           | Beside Owen Fletcher with coins after the control-system prerequisite              |
| `hub-bodyguard-rescue`            | At the assigned public works facility with the rescue scene untouched              |
| `hub-bodyguard-escort`            | Beside Alex Mercer before the escort dialogue                                      |
| `hub-force-projection`            | Beside Sokolov with Command and Control completed and A Better Bodyguard concluded |
| `hub-force-projection-terminal`   | Beside the selected depot's existing operations console, before authorization      |
| `hub-force-projection-authorized` | At the depot after completing the production terminal effect, ready to report      |
| `robotics-combat-sandbox`         | On a paved arena with survivor gear and a selected robot encounter                 |
| `robotics-location`               | At an ordinarily generated building, reporting nearby robot IDs and positions      |

Run `./browser scenario robotics-combat-sandbox [VARIANT]` with `security`, `grocery` (the
default), `hauler`, or `cleaner`. Use `functional` to compare all three normal utility robots,
or add `-zombie`, `-functional`, `-haywire`, or `-npc` to a robot name to place a second creature beside
it. `hauler-wall` begins with the survivor between the hauler and a brick wall for collision
checks. Spare gear is one tile south of the survivor. Use the normal game interface to equip
gear and operate the controller.

Run `./browser scenario robotics-location [LOCATION]` to inspect natural populations without
injecting monsters. Use `grocery` (default), `megastore`, `mall`, `mall-upper`, `hospital`,
`police`, `bank`, `industrial`, `public-works`, `depot`, `warehouse`, `sewage`, `robotics_service`,
`robotics_showroom`, `robotics_manufacturing_plant`, or an overmap terrain ID. The report covers the
loaded area, not necessarily the whole facility; each robot includes
its own overmap terrain ID and whether its square is passable. `depot` starts outside the
southwest vehicle gate and reports the selected depot's rotation, terminal position, and
monsters across all four ground tiles. Use `depot-north`, `depot-east`, `depot-south`, or
`depot-west` to inspect a specific naturally generated rotation. The three robotics facilities start
at their customer or vehicle entrance and report the facility tiles, rotation, and populations.
Use `--rotation` to select a natural rotation, or pass the southwest terrain ID with a suffix,
e.g. `robotics_manufacturing_plant_SW_east`. Use additional seeds and `game goto` for other
samples; an empty report is normal for optional populations.

Each scenario reloads the player **without saving unsaved progress** and starts a new, isolated
Survivor world with seed `12345` unless overridden by `--seed UINT32`. Benchmark and pthread
sessions replace the tab between scenarios to release the previous world's Wasm memory.
The temporary profile and viewport persist. Scenarios keep previous saves. Use `game new [--seed N]`
from the title screen to create the same kind of world without a scenario. The player is
named `Browser Harness Survivor`; all saves remain in the temporary harness profile.

#### Location setup and inspection points

```sh
./browser scenario robotics-location --seed 12345 --location robotics_showroom --rotation east --start sales-floor
./browser scenario points
./browser scenario goto workshop
./browser game state
./browser screenshot
```

`--location` accepts the same alias or ID as the positional location and takes precedence over
it. `--rotation` accepts `north`, `east`, `south`, `west` or clockwise degrees `0`, `90`, `180`,
`270`. These options find the requested **naturally generated** terrain and orientation within
the normal overmap search range; they do not force placement or re-rotate an existing map.
Use `--city-size N` (4–12) and `--city-spacing N` (2–5) to apply those settings before the fresh
world generates. Omitted settings use the world defaults. The scenario result reports the
effective values in `settings`.
The report records the actual terrain ID and overmap coordinates. Change the seed if the world
does not contain a match. Reusing a seed and setup against the same player and assets is useful
for replay, but is not proof of identical generation across native and Wasm: a forced inspector
fixture is not the same as a naturally generated world, and even natural searches can use
different origins, world settings, and generation histories. Compare actual coordinates, terrain,
and the map features under test before treating outputs as equivalent.

Use `./browser scenario replay REPORT.json` to check and visit the exact coordinates in a
[full natural inspector report](../docs/en/game-inspect.md#replay-a-natural-result-in-the-browser).
Unlike a location scenario, replay does not search for another site if terrain differs.

For scenarios defining inspection points, `--start NAME` selects the initial point and
`scenario goto NAME` can revisit it without rerunning setup. `--floor Z` overrides the **initial**
z-level, not the saved point coordinates; for example, combine `--start sales-floor --floor 1`
to begin directly above the showroom sales floor. `--start roof` can also select a point defined
on that floor. Points report absolute map-square coordinates and are available only in the active
scenario game, not in mapgen or saves. The harness rejects obstructed or unsupported landing
tiles rather than changing the map to make them usable.

Teleportation and Lua establish prerequisites, not gameplay results. Start at `entrance` and
walk normally to check navigation; stand beside a door and interact with it normally to check
access. Use `press`, `type`, `sequence`, and normal gameplay for the behavior under test, then
verify it with screenshots or `game state`.

#### Development snapshots

Save a prepared character and world with `./browser snapshot create NAME`. Use
`./browser snapshot restore NAME --discard` to load a fresh copy without saving the active
game. Snapshots survive harness shutdown and do not replace other worlds. See
[development snapshots](../docs/en/browser-snapshots.md) for verification and management commands.

#### Maintained and temporary scenarios

The maintained [`tests/browser/scenarios/`](../tests/browser/scenarios/) scripts are listed by
`scenario --list`. For investigations, save the same kind of Lua file in ignored `out/browser/`
or outside the checkout and rerun it with `./browser scenario --file PATH [VARIANT] [OPTIONS]`.
`PATH` is read on the host, so it need not be accessible inside the Docker container.

The Lua chunk receives `hub, harness, variant, scenario` and may return a JSON-compatible report.
The first three arguments are unchanged from the maintained scripts. To support location
overrides, use `scenario.locate(default_terrain, optional_aliases)`. To make points reusable,
use `scenario.inspect(location, points, optional_default_point)` once. Point names use letters
and digits with optional single hyphens or underscores as separators. Point values are
`{ x, y, optional_z }` offsets in north-facing map squares relative to the location's overmap
tile origin; the helper applies the actual terrain rotation, including offsets across tile
boundaries. For example, save this as `out/browser/showroom.lua`:

```lua
local _, harness, _, scenario = ...
local location = scenario.locate("s_robotics_showroom")
harness.give("flashlight", 1, false)
scenario.inspect(location, { entrance = { 15, 2 }, roof = { 12, 8, 1 } }, "entrance")
return harness.state()
```

Rerun with `./browser scenario --file out/browser/showroom.lua --seed 12345 --start roof`.
Older scripts that do not use the new helpers still run; they accept `--seed` but cannot use
the location or position overrides they do not implement.

#### Reusable playtest recipes

Use the existing Lua APIs to set up equipment, skills, time, and weather. For example, save
this night inspection setup as `out/browser/night-inspection.lua`:

```lua
local _, harness, _, scenario = ...
local location = scenario.locate("s_robotics_showroom")
scenario.inspect(location, { ["sales-floor"] = { 12, 8 } }, "sales-floor")

local now = gapi.current_turn()
local hours_until_22 = (22 - now:hour_of_day()) % 24
harness.set_turn(now + TimeDuration.from_hours(hours_until_22))

local player = gapi.get_avatar()
local mechanics = SkillId.new("mechanics")
player:set_skill_level(mechanics, 3)
local flashlight = harness.give("flashlight", 1, false)
local crowbar = harness.give("crowbar", 1, false)

local center = coords.project_to_omt(player:abs_pos())
gapi.set_omt_weather_override(center, 1, "lightning")
return {
  position = harness.state().player.position,
  hour = gapi.current_turn():hour_of_day(),
  weather = tostring(gapi.get_omt_weather_override(center)),
  mechanics = player:get_skill_level(mechanics),
  flashlight = flashlight,
  crowbar = crowbar,
}
```

```sh
./browser scenario --file out/browser/night-inspection.lua --seed 12345 --city-size 12 --city-spacing 3
```

The time and weather changes apply **after** generation. Set time before giving equipment if
item age matters. Apply weather after placing the player so the override covers the test
area. `harness.give` adds items to inventory; equip or activate them with normal controls
when that action is part of the test. Other advanced world settings and arbitrary character
creation settings are not exposed by the scenario command.

Use `game goto TERRAIN` to find and load nearby overmap terrain (within 360 overmap tiles).
`game npc TEMPLATE` moves beside a real NPC on an already generated map within 120 overmap
tiles. Load the NPC's area first if it has not been generated. `game talk TEMPLATE` opens the
normal dialogue interface; choose responses using the keyboard. Use `game give ITEM --count N`
for copies or `game give ITEM --charges N` for a charge-counted stack.

`game mission assign ID --giver TEMPLATE` starts the mission through the normal lifecycle.
For a dialogue-only offer, use its actual authored quest giver. `game mission goto ID` uses
the assigned mission's target in the current dimension. `game mission state ID` also reports
valid missions that have not been assigned. `game mission complete ID` reports a satisfied
mission to its giver, runs completion effects, and releases the mission. It refuses unmet
objectives. During direct mission setup, successful item transfers are recorded in the game
message log instead of waiting for popup dismissal. These commands establish prerequisites;
to test acceptance or turn-in, select the actual dialogue response instead.

Use `lua 'return ...'` or `lua --file PATH` for other setup using the production Lua APIs
(for example, `gapi.place_monster_at`, avatar skills and equipment, overmap weather overrides,
and map terrain or furniture). The `harness` table also supplies the setup functions used by
the [scenario scripts](../tests/browser/scenarios/), `state()`, and `set_turn(time_point)`.
Lua snippets have their own globals and return JSON-compatible values; errors are reported
as command failures. Avoid blocking UI calls in scripts: use `game talk` for dialogue.

## Measure world creation in the browser

After building the development player, run the [world benchmark](../scripts/benchmark-world-creation.py)
from the repository root. Each sample resets the checkout's isolated browser session,
discarding unsaved gameplay there. Keep other builds and browser commands idle during the run.

```sh
python3 scripts/benchmark-world-creation.py --first-seed 1 --count 100 > out/world-times.jsonl
```

The timer starts at the new-game command and ends on the next browser frame after the
gameplay response. It includes creating the starting save. It excludes starting Chromium
and reaching the title screen. Each JSON line includes the seed, timings and Wasm heap
capacity. Subphases overlap their parent phases. For example, planning includes the
mission pass. Special placement includes agriculture, frontage, rural offers, access roads
and fallback placement. The `special_links` timer measures connections inside placement
passes and overlaps those totals. Each retry records the rejected attempt, affected area count,
elapsed milliseconds and failure reason. Discarded time is already included in planning.

The summary on standard error counts completed worlds under six seconds and reports
the median and nearest-rank 95th percentile for completed worlds. The command exits
unsuccessfully for a failed start or fewer than 95% within the limit. For diagnosis,
use `--log FILE` with saved console logs separated by a line containing `seed N` before
each run.

## Benchmark overmap noise in Web Workers

The development benchmark samples the game's forest, floodplain, and lake noise for one
5×5 overmap region. It links a standalone Wasm module and passes independent overmaps to
dedicated workers. The zero-worker run uses the same module on the browser's main thread.
Each result is compared byte for byte with the zero-worker run.

From the repository root, build the benchmark in the browser preset and run it in the
Docker image's Chromium. Keep this build separate from any Linux or Wasm build already
running.

```sh
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-tiles \
    --target overmap-planning-benchmark
bash build-scripts/run-docker.sh node scripts/run-overmap-planning-benchmark.mjs 12345 5
bash build-scripts/run-docker.sh node scripts/run-overmap-planning-benchmark.mjs 12345 1 --fail-worker
```

The output separates Wasm and worker startup from sampling time. It includes task transfer
time, a main-thread timer delay, Wasm heap capacities and individual timings for each
repeat. Dispatch alternates between reverse and forward area order. The failure run
verifies that a browser unable to load a worker can finish on the main thread.

For manual runs, serve the preset's `web/overmap-planning` directory and open its index page.
The benchmark isolates noise sampling. It excludes settlement, road, quest, and site
placement work and has no effect on world creation or browser saves.

## Compare browser concurrency options

Follow the [browser concurrency investigation](../docs/en/browser-concurrency.md) to build
the optional `wasm-pthreads` player, run the C++ pool and dedicated worker comparison,
or replay gameplay benchmarks in a disposable profile. The standard player remains single-threaded.

## Refresh Browser Assets

`./play` refreshes changed assets before serving. The external data package includes the entire
`data/` tree (including fonts and title art); the graphics package includes the bundled `gfx/`
mounts. Refresh either package without relinking a current Wasm executable:

```sh
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh \
    wasm-tiles --target cataclysm-data cataclysm-graphics
```

Serve `index.html`, `dusk.js`, `cataclysm-tiles.html`, `cataclysm-tiles.js`, `cataclysm-tiles.wasm`,
`cataclysm-data.js`, `cataclysm-data.data`, `cataclysm-graphics.js`, and `cataclysm-graphics.data`
together from the preset's `web` directory. Local serving uses stable names and no HTTP
compression. `wasm-release` and `wasm-ci` run the Docker image's pinned Oxipng on temporary copies
of the PNGs before packaging. The source images, virtual paths, development packages, and test
fixtures are unchanged.
Use HTTPS outside localhost so the browser can open the save directory. The Wasm test build also has
a separate `cataclysm-test-assets` package for test fixtures and tilesets. Refresh it with the same
wrapper and `--target cataclysm-test-assets` when those inputs change.

## Stage a static web release

The browser CI job stages and smoke-tests the player with the configured HTTP headers. Neither a
PR nor a merge into `main` publishes a release or deploys to Vercel. Staging produces `config.json`
and `static/` under `.vercel/output` for Vercel's
[Build Output API](https://vercel.com/docs/build-output-api).

To stage an existing local release build into a new directory and run the same browser checks:

```sh
bash build-scripts/run-docker.sh node build-scripts/stage-web-release.mjs \
    out/build/wasm-release/web out/web-release
bash build-scripts/run-docker.sh python3 scripts/run-wasm-tests.py \
    out/build/wasm-release/web/cataclysm-tiles.html --staged-release out/web-release
```

Wasm, data, and graphics have independent content fingerprints and immutable one-year caching.
HTML and the unchanged loader scripts use `no-cache`; the HTML supplies the package URLs before
the loaders run. Staging uses Brotli for data, and for graphics only when it saves at least 5%.
The browser decodes these files via `Content-Encoding: br`. Wasm defaults to CDN compression;
check the headers and encoded size on a preview before relying on it. If the CDN sends raw
Wasm, rerun staging in a new directory with `--precompress-wasm` and verify Brotli and
`application/wasm` on the preview. The local smoke test does not verify Vercel's CDN behavior.

### Publish a production release

1. Protect `main` with PR reviews and required CI checks. Create a GitHub Actions environment named
   `production`, allow only the `main` branch, and configure required reviewers if another maintainer
   should approve deployments.
2. In that environment, set the secret `VERCEL_TOKEN` and variables `VERCEL_ORG_ID` and
   `VERCEL_PROJECT_ID` for the existing Vercel project. Use a project-scoped token. Disconnect
   Vercel's Git integration if it was previously publishing automatically; the repository's
   `vercel.json` also disables automatic Git deployments.
3. In GitHub Actions, run **Release web build** from `main` with an unused tag such as `v0.1.0`.
   The workflow checks out the selected commit, builds and tests it, and archives the Vercel
   output with precompressed Wasm. There is no scheduled release.
4. After the `production` gate passes, the workflow tags that commit, creates a draft GitHub
   Release with the tested archive, deploys that same archive to Vercel, and publishes the draft
   only after Vercel succeeds. Check the live payload headers after the first deployment; local
   smoke tests do not verify Vercel's edge responses.

If publishing stops after the tag or draft is created, inspect the Vercel deployment and the
draft before retrying. If Vercel already serves the tested build, publish the matching draft.
Otherwise resolve the failure and remove only the unpublished draft and its tag before reusing
the version. The workflow never overwrites an existing tag.

## Check development artifact freshness

Run `./dev-status` before reusing a build, or `./dev-status --json` for the component records and
suggested actions. This check does not configure, build, refresh, or start the player. It uses the
same `CATA_DOCKER_STORAGE` selection as `./play`. In volume mode it inspects the existing volume
with a read-only container; in bind mode it reads `out/docker-build` directly. Use `--build-root`
to inspect another build tree, `--disk-only` to skip the active session, and `--preset wasm-release`
or `--preset wasm-ci` to inspect a different Wasm preset.

`CURRENT` means the recorded build inputs and output bytes match. `STALE` means relevant inputs
or the configured build options changed. `MISSING` means a required output is absent or empty.
`UNKNOWN` means the outputs could not be verified, for example when reusing legacy artifacts with
no manifest. Running a no-op build does not retroactively verify an older output. If Ninja reports
no work but you need a receipt, touch an input of the affected target and run the wrapper again:
`tests/tools/game_inspect.cpp` for the inspector, `build-data/web/shell.html` for the player link,
or a packaged data file for the asset refresh.

Successful preset builds record the Git revision, configuration, toolchain, completion time, and
fingerprints for outputs actually regenerated by Ninja. Source fingerprints include consumed
local edits and new files, not just committed files. Make builds from a stable checkout and use
the documented wrapper to record the receipts. The receipts advise reuse; Ninja still decides what
to build. Game data and visual assets are checked separately but share one package, so either can
require the same [asset refresh](#refresh-browser-assets).

`./browser status` distinguishes artifacts on disk from the bytes served during the current page's
initialization. Rebuilding or refreshing assets does not change an open page. Save as needed before
running `./browser reload` to load the new player and assets. A changed harness requires a session
restart; it is not reloaded with the page. Intentional stale or unverified reuse is allowed, but
the identity travels with exported maps and development snapshots so results can be interpreted.

For a content-only edit, validate its JSON and run `./dev-status`. If only game data or visual
assets are stale, refresh the package above rather than relinking. Save if needed, run
`./browser reload`, and verify the loaded identity with `./browser status` before inspecting
the change. Use [map captures](../docs/en/game-inspect.md) for generated layout and
[state captures](../docs/en/browser-state.md) for interaction results.

## Troubleshooting

If a host CMake command reports a missing Emscripten toolchain or Ninja, use `./play` or the test
wrapper instead. The presets run inside the Docker environment, which supplies those tools. If
the wrapper cannot connect to Docker, start Docker and check that `docker info` succeeds.

When modifying the Wasm toolchain, match the `setjmp`/`longjmp` implementation of C dependencies
to the game's C++ exception mode. With native Wasm exceptions, use FreeType's
`freetype-legacysjlj` port archive and JSPI for browser waits. Asyncify's Wasm rewriting cannot
reliably combine those waits with native Wasm exceptions.

## Format and lint

Run the relevant target from the repository root before building or testing. Use tools pinned
in [CI](../.github/workflows/ci.yml), not newer substitutes. Keep the formatter's scope to
the changed files. After bulk source/data formatting, run formatting checks and use the
[build-validation workflow](../.agents/skills/build-validation/SKILL.md) to select any
additional checks.

## C++ Formatting

Project C++ files use [clang-format](https://clang.llvm.org/docs/ClangFormat.html). Vendored code and formatter fixtures are left unchanged.

```sh
# From the repository root, use the same pins as CI.
source build-scripts/formatter-versions.sh
pipx install "clang-format==$CLANG_FORMAT_VERSION"
npm install --global "dprint@$DPRINT_VERSION"
```

Use `build-scripts/fmt.sh` rather than invoking the tools directly. It shares the version
pins with CI and the pre-commit hook, and rejects mismatched tools before invoking them.

### Using the helper

```sh
build-scripts/fmt.sh cpp
# or, for all staged file types
build-scripts/fmt.sh
```

If you already have a CMake build tree with `bash` available, `cmake --build <build-dir> --target format` calls the same C++ helper. C++ style is configured in `.clang-format` at the repository root.

## JSON Formatting

JSON files are formatted with `json_formatter`, a custom tool built from the project source.
It uses two-space indentation and wraps long arrays and objects.

### Using the script

```sh
build-scripts/fmt.sh json
```

The script builds `json_formatter` in `out/build/json-format` and formats JSON files. It does not
require a configured game build or a CMake preset. Override the helper build directory with
`CATA_JSON_FORMAT_BUILD_DIR` if needed.

> [!NOTE]
> The `data/names/` directory is excluded from formatting because name files have special formatting
> requirements.

### JSON Syntax Validation

Before formatting, you can validate JSON syntax:

```sh
build-scripts/lint-json.sh
```

This checks JSON syntax in tracked, non-hidden files. Use `build-scripts/lint-all.sh` to also validate
NPC dialogue.

## Markdown and Lua Formatting

Install the standalone [dprint CLI](https://dprint.dev/) at the version used by CI.

```sh
npm install --global dprint@0.47.5
build-scripts/fmt.sh docs
build-scripts/fmt.sh lua
```

Check affected Markdown links and anchors after formatting. Run the [dialogue validator](../docs/en/add-npc-dialogue.md#validating-dialogues) for dialogue edits; a syntax check is not a game data-load check.

### Lua static checks

Install `emmylua_check` from the [pinned EmmyLua release](https://github.com/EmmyLuaLs/emmylua-analyzer-rust/releases/tag/0.25.1)
for your platform and put it on `PATH`. From the repository root, run:

```sh
bash build-scripts/lint-lua.sh
```

CI and the pre-commit hook run the same check for Lua and analyzer changes. The hook checks
the Lua workspace, not just the staged files, and fails if the pinned checker is missing or
has the wrong version. The check uses the editor's [EmmyLua configuration](../.emmyrc.json)
and needs neither Docker nor a game build.
See [headless Lua validation](../docs/en/write-bundled-lua.md#validate-without-the-browser)
for checking behavior.

### Troubleshoot the formatter

If the helper reports a version mismatch, install the version from `formatter-versions.sh` and re-run the wrapper. If the JSON helper cannot start, run `build-scripts/format-json.sh` and inspect its helper build errors.

## Generated files

When generated or downloaded files stop being tracked, check the ignore rules with `git status --ignored` or rerun the generator, then verify each CI and release consumer still receives the files it needs.

## Measure build performance

See the [recorded control and profiling measurements](build-performance.md) for examples.

The preset wrapper reports configuration and build wall time, completed C++ actions, cumulative
C++ action time, slow objects, executable links, asset packages, and invocation-local ccache hits
and misses. Cumulative action time can exceed wall time because jobs overlap. A failed build
reports partial results. The cache counts include C and C++ compiler calls, while the Ninja
compilation count includes completed C++ objects only.

See [header dependency inspection](#inspect-header-dependencies) for an individual header.
Query the history ranking from an existing build without recompiling:

```sh
bash build-scripts/run-docker.sh python3 scripts/analyze-build-dependencies.py \
    out/build/wasm-tiles --history
```

The history ranking multiplies dependent objects by commits touching each header over the
last 30 days by default. Weighted exposure
uses the last recorded Ninja duration for each object, which can include cache hits. Headers in
the same commit may invalidate overlapping objects. Use the dependent paths to investigate
dependencies spanning subsystems.

Use a clean, disposable checkout for the incremental build health check. The check edits and
restores source and asset files. Run it with the same Docker resources, cache conditions, and
preset when comparing revisions.

```sh
bash build-scripts/run-docker.sh python3 build-scripts/check-build-health.py \
    --disposable-checkout --benchmark
```

The check expects a current Wasm build. Pass `--prepare` to build it first.
Omit `--benchmark` for the no-op and asset-only checks. Add `--shared-wasm` to verify that
test-only source changes leave the engine current and that a game source change compiles once
across both targets. Pass `--source src/character.cpp` to measure an individual C++ edit, or
`--warm-clean` for only the warm-cache rebuild alongside the asset checks. The full benchmark cleans generated
outputs for its final warm-cache build. Use `--timestamp-only` to measure timestamp invalidation
separately. The default C++ benchmark changes compiler input with a unique diagnostic.

For an isolated compiler action, reuse the arguments from a configured development preset's
`compile_commands.json`. The following command records the current optimization and produces a
Clang trace that can be opened in a trace viewer.

```sh
bash build-scripts/run-docker.sh python3 scripts/profile-build-action.py \
    out/build/wasm-tiles src/catalua_bindings_map.cpp --trace-dir out/build/wasm-tiles/traces
```

Use `--compare-optimization` without tracing to compare elapsed compiler time and object size.
These samples bypass ccache and write scratch objects outside the Ninja build.
