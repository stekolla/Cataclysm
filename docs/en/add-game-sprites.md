# Add game sprites

When an entity needs a sprite that the bundled Undead People tileset does not provide and
`looks_like` is not a suitable fallback, add the sprite under
[`data/json/external_tileset`](../../data/json/external_tileset). Keep these additions
separate from the upstream tileset so an upstream update does not overwrite project-specific art.

The overlay JSON type is `mod_tileset`, an internal format also used by the base game.
[`armor.json`](../../data/json/external_tileset/armor.json) uses this structure:

```json
[
  {
    "type": "mod_tileset",
    "compatibility": ["UNDEAD_PEOPLE_BASE", "UNDEAD_PEOPLE"],
    "tiles-new": [
      {
        "file": "external_tileset/armor.png",
        "tiles": [
          {
            "id": "overlay_wielded_power_armor_helmet_basic",
            "fg": 16,
            "bg": 0,
            "rotates": true
          }
        ]
      }
    ]
  }
]
```

## `compatibility`

List the internal tileset IDs for which the overlay applies. An overlay is loaded only if its
list contains the selected base tileset ID.

## `tiles-new`

Use the same spritesheet format as [`tile_config`](change-the-bundled-tileset.md#tile_config). For base-game
overlays the sprite path is relative to the data root, as in `external_tileset/armor.png`.
Verify new sprites in the [browser build](../../build-scripts/README.md).

## `state-modifiers`

Overlay sheets can define UV-based sprite modifications for character states. A group with the
same `id` as a group in the base tileset replaces the base definition.

```json
{
  "type": "mod_tileset",
  "compatibility": ["UNDEAD_PEOPLE_BASE", "UNDEAD_PEOPLE"],
  "tiles-new": [
    {
      "file": "external_tileset/uv-tiles.png",
      "tiles": [],
      "state-modifiers": [
        {
          "id": "movement_mode",
          "override": false,
          "use_offset": false,
          "tiles": [
            { "id": "walk", "fg": null },
            { "id": "crouch", "fg": 1 },
            { "id": "run", "fg": 2 }
          ]
        }
      ]
    }
  ]
}
```

The `state-modifiers` array goes inside a `tiles-new` entry alongside `tiles`. Each modifier group requires:

| Field        | Type   | Description                                                 |
| ------------ | ------ | ----------------------------------------------------------- |
| `id`         | string | Group identifier (`movement_mode`, `downed`, `lying_down`). |
| `override`   | bool   | Skip lower-priority groups when this state is active.       |
| `use_offset` | bool   | `true` for offset mode, `false` for normalized UV mode.     |
| `tiles`      | array  | State-to-sprite mappings.                                   |

See [pose variants](change-the-bundled-tileset.md#pose-variants) for the difference between
offset and normalized UV maps and for images of the rendered result.

## Mutation sprites

Change [base overlay ordering](../../data/json/mutations/mutation_ordering.json)
when a mutation or bionic sprite should layer differently across tilesets. Within
`overlay_ordering`, `id` can be a string or a list of IDs that share an order. Lower values
draw first; unlisted IDs use `9999`. The selected tileset can override a base ID's order.
Check the result in the [browser build](../../build-scripts/README.md) with the overlapping
sprites equipped or active.

The inherited ear and tail overlays illustrate when an overlay can replace a base sprite:

| Before                                                                    | After                                                                           |
| ------------------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| ![Base mutation sprites](assets/alternative_external_mutation_before.png) | ![Replacement mutation sprites](assets/alternative_external_mutation_after.png) |
