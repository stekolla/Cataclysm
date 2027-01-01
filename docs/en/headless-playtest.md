# Run a headless location playtest

`./game-playtest` is an opt-in Linux development tool for checking movement and
interactions on a generated map. It starts the real game turn loop with a temporary
character and world, reads scripted keyboard input, and reports observed state.
Use [the browser harness](../../build-scripts/README.md#direct-gameplay-setup) for
visual and interface checks.

## Build and run

Use the [Linux development Docker environment](../../build-scripts/README.md#targeted-development-validation).
Check that no Linux or Wasm Docker build is running and
[estimate the build](../../build-scripts/README.md#estimate-a-rebuild) before compiling.

```sh
bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh linux-tests --target cata_playtest
./game-playtest out/my-scenario.json --output out/my-report.json
```

Start with a natural [inspector result](game-inspect.md#check-natural-placement-and-regions)
from `./game-inspect find LOCATION --seed SEED --inspect --no-build`. Copy the seed,
site origin, and selected map's `segments` into the recipe. The engine verifies each
expected overmap terrain before placing the character. If it reports a mismatch,
inspect a natural site matching this world and compare the seed and world settings.

For a prepared, isolated content staging directory, pass `--draft-root ROOT`.
The directory must be under the checkout's `out/` and contain `data/json/`.
The executable still comes from the checkout's Linux build.

## Write a scenario

A version 1 recipe uses absolute map-square coordinates for the starting position
and checkpoint tiles. In `site`, the origin and segment positions use absolute
overmap coordinates. Both conventions match inspector exports. The following
recipe illustrates the fields and should be adapted to an actual generated site.

```json
{
  "format_version": 1,
  "seed": 12345,
  "settings": { "CITY_SIZE": 8, "CITY_SPACING": 4 },
  "start": [100, 100, 0],
  "turn_limit": 100,
  "supplies": { "id_science": 1 },
  "steps": [
    { "checkpoint": "start", "position": [100, 100, 0] },
    { "key": "UP" },
    {
      "checkpoint": "walked north",
      "position": [100, 99, 0],
      "tiles": [
        { "position": [101, 99, 0], "door": "locked", "furniture": "f_null" }
      ],
      "inventory": { "id_science": 1 }
    }
  ]
}
```

- A key accepts the [game key name](../../data/raw/keybindings/keybindings.json).
  Common names include `UP`, `RETURN`, `ESC`, and printable characters. Keys
  use the `DEFAULTMODE` context unless a different `context` is present.
  For a card-reader confirmation, use `{"key":"Y","context":"YESNO"}`.
  Some actions prompt for a direction first and use `DEFAULTMODE` keybindings there,
  too. The runner waits for the main gameplay input boundary before recording
  checkpoints.
- Native scripts can declare `"optional": true` on a key for a specific prompt
  context. Use it for conditional interruptions, such as the prompt to cancel
  a timed activity. The key is skipped unless that context appears next. The
  report counts skipped optional keys.
- A checkpoint can check player `position`, an array of `tiles`, or `inventory`
  item counts. A checked tile always reports terrain, furniture, and door state.
  Supply expected `terrain`, `furniture`, or `door` where the check requires them.
  Checkpoints report the total number of living monsters active in the loaded
  world and whether the player is controlling a vehicle. Use `min_monsters` or
  a boolean `driving` to check those observations.
  The final step must be a checkpoint.
- The optional `site` object contains `location`, `origin`, and `segments` in the
  [inspector replay format](game-inspect.md#replay-a-natural-result-in-the-browser).
  A recipe can also use `settings` to set `CITY_SIZE` and `CITY_SPACING` as the
  browser scenarios do.
- The temporary character starts with the ordinary new survivor gear and any
  additional `supplies`. The runner switches off safe mode. Set `protect` to
  `true` to grant concealment and damage protection during a route check.
  The report records whether protection was enabled.

The report includes the steps consumed, position, elapsed turns, checkpoints, recent
game messages, and the first observed failure. Unexpected input, a failed
expectation, and elapsed limits end the run with a nonzero exit status. The default
turn limit is 400. `--time-limit` bounds the Linux process, including startup, to
120 seconds by default.

Use one recipe to cover a short route and its actual interactions. Starting
positions and supplies establish prerequisites. Later movement, access changes, and
activities come from game actions. Full menus and browser UI remain better suited to
the browser harness. Use playtest recipes for investigations and authoring
verification, alongside reusable mechanism tests.
