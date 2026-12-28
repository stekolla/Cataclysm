# Control monster spawns

Use a [monster group](../../data/json/monstergroups) when several locations should
draw from the same encounter pool. Use [local mapgen](add-a-building-layout.md#place-items-monsters-and-vehicles)
to place a location-specific group. Editing a monster definition does not make the
monster appear.

## Automatic OMT populations

When an overmap tile (OMT) is generated, the game uses
[regional population profiles](../../data/json/regional_map_settings.json) to choose its
background creatures. An ordinary building uses its [neighborhood and land use](place-a-location-on-the-overmap.md#classify-terrain-by-function);
special environments use the inherited `population_context`. Roads and parking keep
their own population range but borrow nearby neighborhood composition. Do not add
generic background rolls to individual maps.

On the surface, the infected population maximum increases by one per ten developed
neighbors (rounded to the nearest integer) within three OMTs in each direction, excluding
the current OMT. This can bring infected into otherwise empty countryside near buildings.
Wildlife, underground terrain, roofs, and protected areas do not receive that bonus.
Previously generated submaps keep their existing spawns.

## Add a location-specific population

For new constructed locations, use the [location design contract](data-query.md#discover-location-design-content).
The compiler points the optional OMT population at the shared difficulty by ID, reserving
capacity for authored encounters. Tuning the preset changes the native roll without
regenerating or editing each location's mapgen. Background populations still run separately.

Use `place_monsters` for a bounded encounter within a native mapgen recipe:

```json
{ "monster": "GROUP_SCHOOL", "x": [3, 10], "y": [4, 9], "chance": 60, "population": [1, 4] }
```

`chance` is an occurrence percentage (default 100), not one-in-N. On success the
engine rolls the inclusive `population` range, scales it once by `SPAWN_DENSITY` or
`SPAWN_ANIMAL_DENSITY` depending on the group's `is_animal`, and rounds fractional
counts probabilistically. It draws one individual per request, even through nested
groups. An empty group result or unsuitable terrain can reduce the number placed.
Palette `monsters` uses the same fields and rolls per matching character; prefer a
single regional placement when you want one roll for an area.

Terrain `spawns` uses `group`, `population`, and `chance` with the same rules, across
the entire tile. Use it only for an addition inherent to the terrain family. Keep
named, friendly, mission, and scripted creatures in their explicit placement paths.

## Choose entries and a fallback

In a `monstergroup`, an entry can select a `monster` or a nested `monster_group`, not
both. Follow a group with the same probability model:

- In groups that use `freq`, each eligible entry takes its share of a roll from `1`
  through `freq_total` (default `1000`). Unused rolls go to the `default` monster if
  defined. See [the triffid groups](../../data/json/monstergroups/triffid.json).
- In a group using only `weight` entries, the default total is replaced with their
  sum. Do not mix `freq` and `weight` without checking how the
  [loader](../../src/mongroup.cpp) computes the total. Filtered entries do
  not shrink the roll at spawn time; the fallback can become more common.
- `pack_size` controls the number spawned together. For a direct monster entry,
  the amount deducted from a limited group is `cost_multiplier * pack_size`, at
  least one. A nested group is sampled once per member of the pack.
  These pack and cost rules do not apply to OMT creature-count populations.

Use `starts` and `ends` for time since the Cataclysm. Prefer duration strings;
bare integers are hours. Several season conditions match any listed season;
several time-of-day conditions match any listed time. When both kinds are present,
both must match. These conditions restrict entries, not the fallback.

## Filter monsters across groups

`MONSTER_BLACKLIST` excludes monsters by ID in `monsters` or by monster category in
`categories`. Categories belong to the monster, not the group. Follow the
[built-in blacklist](../../data/json/default_blacklist.json).

`MONSTER_WHITELIST` uses the same fields. A whitelist match overrides the blacklist.
With `"mode": "EXCLUSIVE"` and a nonempty whitelist, only matching monsters remain.

Run the [data-load check](../../tests/README.md#choose-validation-by-change). Verify
the intended map or spawn path, and check a time when the entry is eligible and one
when it is not. A single spawn cannot establish a weight or fallback rate.

See [robotics location populations](robotics.md#location-populations) for bounded,
facility-wide placements that do not scale with zombie density.

## Evolution on return visits

A surviving hostile monster keeps its scheduled evolution date when unloaded.
The game records its unload timestamp before storing it so that cooldowns and
temporary effects advance by the time spent away. Reloading advances eligible
evolution using the current calendar date. A location's evolution head start
applies to newly generated zombies, while returning zombies use their existing
schedule. When checking evolution persistence, exercise the overmap unload and
reload path as well as save serialization.
