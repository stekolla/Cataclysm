# Define a stock vehicle

## Vehicle prototypes

Start from a comparable [vehicle prototype](../../data/json/vehicles). A prototype
controls newly spawned vehicles; changing it does not rebuild vehicles already in a save.

- Prototypes do not support `copy-from` ([parts](make-a-vehicle-part.md) do). To append to an
  existing prototype, use the same `id` and omit `name`. Including `name` replaces
  it; a new prototype needs a name.
- Parts at the same coordinate are installed in order. Put frames and mount points
  before dependent parts; normal stacking and mounting rules still apply. Use `part`
  for one part or `parts` for an ordered array of IDs and objects. An object can
  specify starting ammo or fuel.
- `blueprint` is only a preview without a `palette`. With a palette, each character
  expands to a list of parts and `blueprint_origin` defines the zero point. Palette
  parts are installed before explicit `parts`, and the blueprint only covers `z: 0`.
  See the working blueprint in [trucks](../../data/json/vehicles/trucks.json)
  and the [prototype loader](../../src/vehicle/veh_type.cpp).
- Cargo `items` entries require `chance` from 1 to 100. An `items` array contributes
  all listed IDs when its entry succeeds; `item_groups` uses each group's
  [collection or distribution rules](make-a-loot-group.md).
  Check that the vehicle has cargo space at the specified coordinate.
- `color_palette` refers to a [vehicle color palette](../../data/json/vehicle_palette.json).
  It is separate from the blueprint's part palette.

## Choose where it spawns

For a specific location, use [mapgen vehicle placement](add-a-building-layout.md#place-items-monsters-and-vehicles).
A `vehicle_group` selects a prototype by relative weight. A `vehicle_blacklist` removes
prototypes from group selection, not from explicit debug spawning.

For road generation, follow [road vehicle data](../../data/json/road_vehicles.json):
`vehicle_spawn` chooses a weighted `spawn_types` entry. Use either `vehicle_json` or
a built-in `vehicle_function` for the entry. `vehicle_json` takes a prototype or group,
plus either inline coordinates and facing or a `vehicle_placement` ID. The first `%t`
in a placement ID is replaced with the terrain name supplied by the caller. See the
[spawn loader](../../src/vehicle/vehicle_group.cpp).

Run the [data-load check](../../tests/README.md#choose-validation-by-change) and spawn
a fresh vehicle to verify mounts, cargo, and orientation. For a placement change, also
generate the affected map: a prototype that spawns in the debug menu can still be
misplaced or unreachable through its intended spawn group.
