# Define interactive terrain and furniture

Follow a comparable [terrain or furniture definition](../../data/json/furniture_and_terrain).
Decide what a tile does before the interaction and what remains afterward. An examine action,
construction result, and bash result are separate paths. For example, compare the
[plumbing fixtures](../../data/json/furniture_and_terrain/furniture-plumbing.json) and
[door terrain](../../data/json/furniture_and_terrain/terrain-doors.json).

## Bashing and transitions

For bash resistance, adjacent `BLOCKSDOOR` furniture selects `_blocked` bounds. A roof-supporting
tile below then overrides any specified `_supported` bounds. `destroy_only` excludes ordinary
bashing. For terrain, `bash_below` requires a bash that is allowed to affect the floor.
See [the bash implementation](../../src/map/map.cpp).

A [construction](../../data/json/construction) pairs requirements and an eligible starting tile
with a result. A `ter_furn_transform` matches the target terrain or furniture and supplies a
replacement or a failure path. Do not assume the presence of a transform makes the original
tile constructible. Check success, an ineligible starting tile, and any resulting drops.

## Plant furniture

`plant_data` defines stages for `PLANT` and `PLANTABLE` furniture. `transform` names the
next furniture when the plant grows or the furniture is planted. `base` is the furniture
left if the plant is eaten. Both `growth_multiplier` and `harvest_multiplier` default to
`1.0`. Growth multiplies the time needed, not the speed: a value above `1.0` takes longer.
Harvest multiplies the amount produced. Check the
[plant furniture](../../data/json/furniture_and_terrain/furniture-flora.json) and the planted
item together. For example, the [hops seed](../../data/json/items/comestibles/seed.json)
sets the base growth time and names the fruit and byproducts in `seed_data`.
