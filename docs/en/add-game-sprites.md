# Add game sprites

Dusk is the built-in artwork for **Cataclysm: Fault Lines**. Start with the game ID and
identify the states where players see it. Reuse an existing sprite when it communicates the
same information. Give a state its own art when its silhouette, orientation, or interaction
needs to be distinguishable.

1. Find the family in the editable [local Dusk sources](../../scripts/dusk_local/) or
   [overmap sources](../../scripts/dusk_overmap/). Include all visible layers and states in
   the change. An item may show different artwork on the ground, worn, wielded, or in an
   automatic overmap note. For [local items and furniture](change-the-bundled-tileset.md#local-items-and-furniture),
   compare size, materials and facing. For overmap destinations, follow the
   [overmap iconography guide](change-the-bundled-tileset.md#overmap-iconography).
2. Draw the sprite or map the new ID explicitly to shared art. For example, add an ID to
   the existing drawing's source entry when a new insulated pad looks the same as another
   pad on the ground. Record the reason for any exemption. See the
   [Dusk validation guide](dusk-validation.md) for the merge checks.
3. Rebuild the local atlas, then rebuild the overmap when the change affects its markers or
   terrain. Keep source and generated changes together. Follow the
   [generation commands and style guide](change-the-bundled-tileset.md).
4. Check the sprite in context at game scale. Include an assembled before and after
   preview when a multi-cell overmap location changes.

## State modifiers

A local Dusk sheet can define UV maps that change character poses without authoring a copy
of every piece of worn equipment. Put a `state-modifiers` array alongside `tiles` inside a
`tiles-new` sheet entry. This example uses the unmodified sprite while walking and indices
1 and 2 for crouching and running.

```json
{
  "file": "poses.png",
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
```

Set `override` to skip lower-priority groups when the state is active. Set `use_offset`
when the channels encode offsets from a neutral texture. Otherwise they describe
absolute UV coordinates. Check the [pose variants](change-the-bundled-tileset.md#pose-variants)
against the rendered layers.

## Mutation sprites

Use ordered character overlays for mutations and bionics. Change the
[base overlay ordering](../../data/json/mutations/mutation_ordering.json) when a
mutation or bionic should draw above or below another. Within `overlay_ordering`,
`id` can be a string or a list of IDs that share an order. Lower values draw first.
Unlisted IDs use `9999`. Check the result in the [browser build](../../build-scripts/README.md)
with the overlapping sprites equipped or active.
