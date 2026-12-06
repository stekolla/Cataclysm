# Add a building layout

Use the [Evac Shelter layout](../../data/json/mapgen/shelter.json) and its
[overmap special](../../data/json/overmap/overmap_special/specials.json) together as an example.
[Overmap placement](place-a-location-on-the-overmap.md) chooses where a location goes; local
mapgen draws what the player visits. Start with local layouts for each floor, using the
correct overmap terrain ID for each.

Use the [visual map editor](../../utilities/map-editor/README.md) to inspect existing layouts,
make static terrain and furniture edits, and capture before-and-after renders without running
the game.

## Draw, rotate, and nest a layout

Use `rows` and a compatible palette for repeating room or terrain symbols. Check dimensions
against the mapgen footprint, including any multi-tile or multi-floor layout. Keep the roof,
stairs, openings, and floor below aligned. Use a neighboring shipped example before reusing a
palette or a nested piece: a layout that loads can still have disconnected entrances.

The shelter ground floor and roof are separate `om_terrain` entries. Use the same intended
rotation for both. In a multi-tile definition, follow a shipped layout with the same footprint
and check tile order against the matching overmap definition.

## Place items, monsters, and vehicles

Use an item or [loot group](make-a-loot-group.md) for furnishing and a
[monster group](control-monster-spawns.md) for reusable encounter mixes. For `vehicles`,
choose the [stock vehicle](define-a-stock-vehicle.md) or weighted vehicle group explicitly.
`loot` can draw a single item from a distribution group. A `monster` placement is not the
same as placing all monsters from a group. Match the placement operation to the result you
want instead of treating similarly named JSON members as aliases.
Check placement on generated tiles; coordinates, rotation, and the chance to select a group
are separate. When placing a mission encounter, read the
[quest placement constraints](implement-a-quest.md#mission-targets).

## Verify the result

Run the [data-load check](../../tests/README.md#choose-validation-by-change) and generate a
fresh location. Inspect entrances in relevant rotations and the corresponding floor above
and below. Use [lab layout rules](extend-a-lab-layout.md) for nested lab rooms.
