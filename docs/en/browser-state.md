# Verify gameplay with browser state

Use the [development browser harness](../../build-scripts/README.md#interactive-browser-testing)
to observe a gameplay change, save normally, and verify the change after loading. State commands
inspect the live game without moving the player, modifying dialogue, or generating maps. They
work at the gameplay input boundary and during dialogue, not inside every modal.

```sh
./browser game state
./browser game state --include player,inventory,missions --output out/browser/before.json
./browser game state --include npc,economy --npc robofac_intercom
./browser game state --include map --at 120,48,-2 --at 121,48,-2
```

Without selectors the result identifies the player, position, overmap location, turn, and any open
dialogue. A capture also records the schema version, requested scope, and known loaded and
available artifact identities. Scenario and snapshot identities are recorded when known to the
current session. A null identity means the harness could not establish it.

| Category    | What it observes                                                                      |
| ----------- | ------------------------------------------------------------------------------------- |
| `player`    | Position, current attributes, skill levels, body-part health, and active effects      |
| `inventory` | Item counts and charge totals by ID, including contents and worn or wielded equipment |
| `npc`       | Loaded NPC identities, positions, attitudes, first topics, and opinions               |
| `missions`  | Player mission instances, nearby offers, statuses, stages, goals, and targets         |
| `map`       | Terrain and furniture IDs and door state at selected absolute map-square positions    |
| `economy`   | Player cash, loaded merchant currencies, credit, and currently stocked items          |
| `world`     | Turn, dimension, weather, local temperature, wind, and whether the player is outside  |

`--npc` filters loaded NPCs and merchants by template; it does not find or move to them.
Use `--var KEY` with `player` or `npc` to observe specific dialogue variable keys; an absent
value is not proof that the game set it to an empty string. `--at` can be repeated for up to 32
tiles on the loaded active map. An unloaded position is marked unavailable, not reported as
empty terrain. `--output` accepts checkout-relative paths and does not overwrite a capture.

## Compare and assert

```sh
./browser state compare out/browser/before.json out/browser/after.json \
  --ignore turn,world.turn
./browser assert mission MISSION_ROBOFAC_INTERCOM_1 --status active
./browser assert inventory RobofacCoin --count-at-least 1 --file out/browser/after.json
./browser assert terrain --at 120,48,-2 --id t_door_metal_c
```

Comparisons and `--file` assertions run without a browser session and require Node.js on the
host. Comparison matches records by stable IDs and absolute coordinates, not array order.
It reports differences in comparable observations and warns about scope or identity differences.
It ignores presentation-only dialogue and can ignore additional fields by dotted paths.
Use assertions, not the comparison exit status, to require a particular result.

Assertions exit nonzero on mismatch or unavailable data and print both expected and actual
values. Inventory assertions count item instances, not charges. Mission assertions require a
single observed instance of that type; they do not infer an unassigned mission when no offer
was observed.

## Recipe A: Hub public access and restoration

This scenario bypasses the earlier Hub assignments, not the interaction that opens the doors.
It starts the existing **Light Retrieval** objective but does not grant its objective item.
Run this recipe in a disposable browser profile. Pick a new `run` name for repeated attempts.

```sh
run=hub-access-$(date +%Y%m%d-%H%M%S)
out=out/browser/$run
mkdir -p "$out"
./browser scenario hub-access-turn-in --seed 12345 --city-size 8 --city-spacing 4 > "$out/scenario.json"
jq -e '.state.mission.status == "active" and .state.mission.target.z == -1' "$out/scenario.json"
door=$(jq -r '.state.doors[0] | [.x,.y,.z] | join(",")' "$out/scenario.json")
mission=MISSION_ROBOFAC_INTERCOM_3
clearance=npctalk_var_hub01_security_clearance
./browser game state --include player,map,missions --at "$door" --var "$clearance" \
  --output "$out/before.json"
./browser assert terrain --at "$door" --id t_door_metal_locked --file "$out/before.json"
./browser snapshot create "$run"
```

1. Go to the mission target. `./browser game mission goto "$mission"` can bypass transit.
   Confirm the target is in the collapsed office tower basement and the tower's surface
   is at ground level. Recover the photonic circuitry template using the normal pickup UI.
   Return to the surface intercom with `./browser game npc robofac_intercom`.
2. Open `./browser game talk robofac_intercom` and select the actual report and turn-in
   responses with `./browser press`. `./browser game state` lists the current responses;
   inspect a screenshot if the hotkeys are unclear. Close dialogue normally.
3. Verify that the quest is completed, the door changed to closed-but-unlocked, and
   `player.variables` contains the clearance value in the new capture:

   ```sh
   ./browser assert mission "$mission" --status completed
   ./browser assert terrain --at "$door" --id t_door_metal_c
   ./browser game state --include player,map,missions --at "$door" --var "$clearance" \
     --output "$out/after.json"
   ./browser state compare "$out/before.json" "$out/after.json" --ignore turn
   ```

4. Use ordinary **Save and Quit** (`./browser press S` with default bindings), accepting
   any confirmation. At the title, run `./browser reload` and load the same world and survivor
   through the title menu. Do not use a scenario command to load a save.

   ```sh
   ./browser assert mission "$mission" --status completed
   ./browser assert terrain --at "$door" --id t_door_metal_c
   ./browser game state --include player,map --at "$door" --var "$clearance"
   ```

5. After collecting evidence, restore the prepared checkpoint using the development snapshot:

   ```sh
   ./browser snapshot restore "$run" --discard
   ./browser assert mission "$mission" --status active
   ./browser assert terrain --at "$door" --id t_door_metal_locked
   ./browser game state --include player,map --at "$door" --var "$clearance"
   ```

   Check that the initial clearance value is absent and the player is back at the prepared
   position. Restoration discards the current unsaved state; don't use it to investigate a
   failure until the relevant evidence is collected.

## Recipe B: Return Field Data, from acceptance to save/load

Start next to the intercom with the introductory quest still unaccepted:

```sh
run=hub-field-data-$(date +%Y%m%d-%H%M%S)
out=out/browser/$run
mkdir -p "$out"
mission=MISSION_ROBOFAC_INTERCOM_1
./browser scenario hub-intercom > "$out/scenario.json"
./browser game talk robofac_intercom
./browser game state
```

1. Use the displayed dialogue responses to ask about the job and accept **Return Field Data**.
   Close dialogue normally. Capture and verify acceptance:

   ```sh
   ./browser assert mission "$mission" --status active
   ./browser game state --include missions,inventory,npc --npc robofac_intercom \
     --output "$out/accepted.json"
   ```

2. Travel to the field-test site (`game mission goto` can bypass travel). Use the normal game
   controls and the tools at the scene to recover the prototype's I/O recorder. Verify
   `./browser assert inventory robofac_test_data --count-at-least 1`.
3. Return to the intercom and select the actual turn-in response. Verify completion and
   the reward; compare the NPC, inventory and mission observations:

   ```sh
   ./browser assert mission "$mission" --status completed
   ./browser assert inventory RobofacCoin --count-at-least 1
   ./browser game state --include missions,inventory,npc --npc robofac_intercom \
     --output "$out/completed.json"
   ./browser state compare "$out/accepted.json" "$out/completed.json" --ignore turn
   ```

4. Use ordinary **Save and Quit**, `./browser reload`, and load the same survivor as in
   Recipe A. Repeat the mission and inventory assertions. The recipes are opt-in
   playtesting examples, not automated content or balance tests.

## Collect evidence before recovery

If an assertion fails, retain its expected/actual error and leave the session running. Collect
what is still available; a blocked modal can prevent a capture even when screenshots work.

```sh
./browser screenshot "$run-failed.png"
./browser game state --include missions,inventory --output "$out/failed.json"
./browser logs --errors --tail 50 > "$out/errors.txt"
./browser logs --tail 50 > "$out/browser.log"
./browser status --json > "$out/browser-status.json"
./dev-status --json > "$out/artifacts.json"
```

For an access failure, also capture the selected tiles and clearance key. Keep the scenario
report and, if created, `./browser snapshot info "$run"` with the captures. Inspect the failed
state before saving, reloading, restoring, or resetting.
