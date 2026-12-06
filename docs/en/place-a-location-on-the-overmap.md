# Place a location on the overmap

Choose [overmap terrain](../../data/json/overmap/overmap_terrain) that identifies the site's
pieces. Use a [special](../../data/json/overmap/overmap_special/specials.json) to place a
specific collection of tiles or a [city building](../../data/json/overmap/multitile_city_buildings.json)
for a city selection pool. Define the rooms and roofs in [local mapgen](add-a-building-layout.md),
not in the placement rule.

For city buildings, add the building ID and a weight to the appropriate `city` pools in
[regional map settings](../../data/json/regional_map_settings.json). A `city_building`
definition alone does not put a building in a city's selection pool.

## Match an overmap terrain

Check whether the caller needs an exact ID, a type, or a prefix. For `OtMatchType.PREFIX` or
`is_ot_match`, use the base token without the trailing underscore, for example `robofachq`.
The matcher handles the separator. When changing a mission or start location, check the
rotated terrain variants the caller can actually find.

## Verify placement and connections

Check location filters, occurrences, rotation, and connections separately. An eligible
special does not imply a road connection or a usable entrance. Inspect a fresh generated
overmap and enter the site; a previously explored save will not prove new placement.
Use [overmap tests](../../tests/overmap_test.cpp) for matching or placement behavior.
