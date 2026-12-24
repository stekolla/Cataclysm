# Place a location on the overmap

Choose [overmap terrain](../../data/json/overmap/overmap_terrain) that identifies the site's
pieces. Use a [special](../../data/json/overmap/overmap_special/specials.json) to place a
specific collection of tiles or a [city building](../../data/json/overmap/multitile_city_buildings.json)
for a city selection pool. Define the rooms and roofs in [local mapgen](add-a-building-layout.md),
not in the placement rule.

For city buildings, add the building ID and a weight to the appropriate `city` pools in
[shared map generation settings](../../data/json/regional_map_settings.json). A `city_building`
definition alone does not put a building in a city's selection pool.

## Classify terrain by function

Set `land_use` on an overmap terrain definition or on a shared `copy-from` parent. Use the
site's function, not its density, wealth, or architectural style. Override the inherited value
for exceptions, such as a building that combines apartments with shops.

| `land_use`       | Overmap overlay                 | Use for                                                            |
| ---------------- | ------------------------------- | ------------------------------------------------------------------ |
| `none` (default) | Normal terrain symbol and color | Undeveloped or natural terrain                                     |
| `residential`    | Yellow `R`                      | Homes and apartment buildings                                      |
| `commercial`     | Light blue `C`                  | Shops, offices, hotels, and services                               |
| `mixed_use`      | Pink `M`                        | Buildings or blocks with distinct uses, such as housing over shops |
| `industrial`     | Brown `I`                       | Manufacturing, warehousing, mining, and utilities                  |
| `institutional`  | Light cyan `S`                  | Schools, hospitals, civic buildings, and military facilities       |
| `recreational`   | Light green `P`                 | Parks, sports facilities, and entertainment venues                 |
| `agricultural`   | Green `A`                       | Farms, orchards, and other cultivated land                         |
| `transportation` | Light gray `T`                  | Roads, rail, airports, and parking                                 |

Press **A** (Toggle Land Use) on the text overmap to see the overlay. This view is available
when **Use tiles to display overmap** is off. The classification does not affect placement or
gameplay. Use explicit overmap terrain flags for gameplay: `WOODED` for
wooded-terrain checks and `SOUND_ABSORPTION_FOREST`, `SOUND_ABSORPTION_OPEN`, or
`SOUND_ABSORPTION_LIGHT_VEGETATION` for outdoor sound attenuation. Terrain without an
attenuation flag uses the default sound behavior.

## Match an overmap terrain

Check whether the caller needs an exact ID, a type, or a prefix. For `OtMatchType.PREFIX` or
`is_ot_match`, use the base token without the trailing underscore, for example `robofachq`.
The matcher handles the separator. When changing a mission or start location, check the
rotated terrain variants the caller can actually find.

## Name important places inside a site

For a fixed, non-`BLOB` special without nested specials, use `site_anchors` to name
positions that quests and inspection tools need to find. An anchor belongs to the
site definition, not to a particular save:

```json
"site_anchors": [
  { "id": "receiving", "omt": [0, 0, 0] },
  { "id": "operations_terminal", "omt": [1, 1, 0], "square": [14, 5] },
  { "id": "visitor_door", "omt": [0, 0, 0], "square": [12, 8], "role": "public_access" },
  { "id": "lobby", "omt": [0, 0, 0], "square": [12, 12], "role": "intake" }
]
```

`omt` is a north-facing offset from the special's placement origin and must name a
tile declared in `overmaps`. The optional `square` is a zero-based map-square
position within that tile. The engine rotates both when resolving a placed site.
An anchor with `square` can also declare a lowercase `role`. Use an activity ID
such as `intake` to identify the measured room that serves it, or `public_access`
and `staff_access` to mark access points. The editor does not infer a role from the anchor ID
or use a role to bypass clearance or circulation checks.
Name only anchors that remain valid across the supported layout variants. An
anchor declares an intended position, not that it is currently accessible or that
a fixture still exists there. See the [mission consumer](mission-json.md#register-targets-and-credit-interactions)
and [inspector export](game-inspect.md#generate-inspect-and-export).

## Verify placement and connections

Check location filters, occurrences, rotation, and connections separately. An eligible
special does not imply a road connection or a usable entrance. Inspect a fresh generated
overmap and enter the site; a previously explored save will not prove new placement.
Use [overmap tests](../../tests/overmap_test.cpp) for matching or placement behavior.
