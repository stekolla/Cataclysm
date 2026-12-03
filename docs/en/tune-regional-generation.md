# Tune regional generation

Follow [region settings](../../data/json/regional_map_settings.json) and
[the regional loader](../../src/regional_settings.cpp). A change to the default region can
affect every ordinary overmap, not only the location that motivated the edit. For a regional
variation, confirm what a region overlay supplies or replaces before copying the whole default.

Keep world-scale forest, lake, and city selection separate from how those tiles are drawn.
Check weights and valid alternatives rather than treating a weighted field as a percentage.
A distinct site uses [overmap placement](place-a-location-on-the-overmap.md); a change to
regional temperature or weather belongs in [weather and world conditions](change-weather-and-world-conditions.md).

Load the data and compare newly generated overmaps with the same intended region. Check
more than one seed for a distribution change, and inspect transitions to affected local terrain.
