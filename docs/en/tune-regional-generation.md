# Tune the map generation baseline

The `default` definition in [map generation settings](../../data/json/regional_map_settings.json)
is the shared baseline for overmap and local map generation. There is no regional profile
selection. See [the settings loader](../../src/regional_settings.cpp) for required fields.

Keep world-scale forest, lake, and city selection separate from how those tiles are drawn.
Check weights and valid alternatives rather than treating a weighted field as a percentage.
Standard and isolated cities use the same city size roll, subject to isolated-city size
limits. Both select ordinary buildings from the same weighted pools.
`terrain_and_furniture` resolves existing placeholders such as `t_region_groundcover` to
weighted terrain or furniture across the generated world. For a distinct site, use
[overmap placement](place-a-location-on-the-overmap.md). For climate changes, see
[weather and world conditions](change-weather-and-world-conditions.md).

Load the data and compare newly generated overmaps with the same seed and options. Check
more than one seed for a distribution change, and inspect transitions to affected local terrain.
