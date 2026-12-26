# Place a location on the overmap

Choose [overmap terrain](../../data/json/overmap/overmap_terrain) that identifies the site's
pieces. Use a [special](../../data/json/overmap/overmap_special/specials.json) to place a
specific collection of tiles or a [city building](../../data/json/overmap/multitile_city_buildings.json)
for settlement development. Use the [building layout guide](add-a-building-layout.md) to
design the rooms, roofs, and frontage; the placement rule does not draw them.

## Integrate an exported construction draft

1. Export the accepted plan with
   [`./map-editor architecture --mapgen-output`](../../utilities/map-editor/README.md#construct-and-revise-an-architectural-draft).
   The export bundles native `mapgen`, `overmap_terrain`, and one fixed `overmap_special`
   under the unused draft ID and its derived terrain IDs. The optional validation runs
   forced generation in temporary game data. Neither action registers the location.
2. Merge the recipes into [local mapgen](../../data/json/mapgen) and the terrain and
   placement entries into their owning overmap files. Match each `om_terrain` recipe to
   the corresponding terrain and placement cell, checking tile order, elevation, and
   orientation. For a reconstruction, [map the export onto the original IDs](#replace-an-existing-layout).
   Add native-only placements or updates here and retain them when merging a later export.
3. Choose production placement. Review the exported special's default occurrence,
   location, distance, and flags instead of treating them as design decisions. For a
   standalone special, set the footprint, placement filters, occurrence rules, and any
   infrastructure connections. For a settlement property, add the intended building or
   terrain to the [settlement catalog](#add-a-building-to-the-settlement-catalog) with
   the appropriate weight, role, and any justified form and neighborhood preferences.
   Set the terrain's [land use](#classify-terrain-by-function).
4. Audit [designed access](#declare-designed-access-openings) against each
   [weighted layout](#choose-weighted-layouts), and add or retain any
   [site anchors](#name-important-places-inside-a-site). The export can emit frontage
   spans, but it does not add road connections, site anchors, settlement catalog entries,
   or weighted alternatives from the plan.
5. [Verify the registered result](add-a-building-layout.md#verify-the-result). Format
   the touched native JSON with the [repository formatter](../../build-scripts/README.md#json-formatting),
   check references and data loading, generate fresh maps from the production IDs, and
   test natural placement where applicable. Draft checks do not cover production metadata,
   added native operations, or gameplay.

### Replace an existing layout

Before exporting, trace the original location and look up its IDs with
[`data_query.py location` and `refs`](data-query.md#trace-and-validate-locations).
Search code and Lua as well; a literal JSON reference search does not cover prefix matches
or callers elsewhere. Use the export as a source of new geometry, not as a replacement
for the placement definition.

- For corresponding cells, retain applicable terrain IDs and the special or city-building
  ID. Retarget the exported `om_terrain` entries and map each tile by coordinate and
  elevation before replacing the old recipes. Check other users of shared terrain IDs
  before replacing their mapgen. If a footprint change needs new IDs, audit the affected
  references rather than renaming everything to the draft IDs.
- Preserve existing occurrence rules, placement filters, rotations, connections, catalog
  family, role, form, and preferences unless the design calls for changing them. Keep
  existing access declarations where the geometry still satisfies them; update and verify
  any that move. Retain existing weighted variants where they still fit the new contract.
- Preserve [mission targets](implement-a-quest.md#mission-targets), including terrain matches
  and native interactions or mapgen updates that use the old layout. Keep site anchor IDs
  and roles; if a feature moves, update its anchor coordinates and verify the result in
  every applicable rotation and variant. Check offsets in consumers that do not use anchors.

## Add a building to the settlement catalog

For settlement buildings, add the building or terrain ID with an explicit `family` to `city.catalog` in
[shared map generation settings](../../data/json/regional_map_settings.json). A `city_building`
definition alone does not make a building eligible. Established catalog variants use the normal
weighted pools without occurrence limits.

Reuse an existing family for buildings of comparable function, gameplay utility, and scale.
Variants share the family's selection weight; adding one does not give the family more weight
in a pool it already qualifies for. A genuinely new family needs explicit nonnegative `weight`
and `urban_weight` values under `city.families`. Check its frequency separately from its footprint.

An entry such as `{ "family": "grocery_stores", "preferences": [ "town_storefronts" ] }`
can use these additional fields:

- `urban_only` limits this variant to settlements above size 10 without restricting other
  members of its family.
- `role` overrides the function inferred from consistent surface `land_use`. Set it
  explicitly when the site's surface is unclassified or serves several distinct functions.
- `form` describes the development pattern and lets profiles exclude incompatible forms.
- `preferences` identify verified traits that existing profiles look for. They do not
  override the role, form, or placement checks.

For an existing naturally placed special that should also be eligible in settlements:

- Set `placement` to `interior`, `fringe`, or `interior_or_fringe`. The special's authored
  `city_sizes` still applies. Its `city_distance` only applies to independent placement.
- Set `independent` to `regional`, `roadside`, `homestead`, `industrial`, or `wilderness`
  if the special may still place outside settlements. Omit it for settlement-only specials.
  Migrated `roadside`, `homestead`, and `industrial` specials require connected rural frontage.
- Use `occurrence_from` to share an allowance with an interchangeable special in the same
  family. Point all variants at one existing definition that supplies the occurrence roll.
  Omit it to use the entry's own definition.
- Set `anchor_only` for facilities that should compete for reserved parcels using remaining
  allowances rather than appear in weighted infill. A family used only for these anchors has
  zero ordinary and urban weights. Use `retain_infill` only to preserve an already-uncapped
  weighted city variant while migrating its independent placement.

Use a hard form only when the physical development pattern warrants exclusion from other
neighborhoods:

| Form              | Use for                                                        |
| ----------------- | -------------------------------------------------------------- |
| `compact_housing` | Duplexes and comparable compact residential development.       |
| `apartments`      | Apartment buildings and complexes.                             |
| `street_front`    | Continuous or attached development that assumes a dense block. |
| `parking_front`   | Properties dominated by parking or a vehicle forecourt.        |
| `transit_mixed`   | Mixed-use blocks with integrated subway access.                |

Soft preferences can overlap. Review the surface recipe, its entrances, and all selectable
frontage variants before tagging an entry. Leave a preference off if only some variants
satisfy it. Ordinary storefronts, houses with driveways, and shops with modest parking usually
do not need a hard form.

| Preference          | Use for                                                                                                               |
| ------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `urban_storefronts` | Pedestrian-oriented commercial frontage that fits dense blocks. Rear service access is compatible.                    |
| `town_storefronts`  | Pedestrian-oriented businesses, including freestanding shops with modest setbacks or limited side access.             |
| `auto_retail`       | Businesses with parking-oriented frontage or substantial vehicle-oriented operations, even without a large forecourt. |
| `dense_housing`     | Apartments and suitable compact housing, including pedestrian-oriented duplexes.                                      |
| `walk_up_homes`     | Homes with straightforward pedestrian approaches and no dominant driveway or parking area.                            |
| `mixed_blocks`      | Compact blocks whose attached uses form a continuous urban frontage.                                                  |

The placement definition still owns the footprint, rotations, access, and infrastructure.
Check the actual rotated footprint, not just its area or bounding box: a district can
span a street, but a property cannot occupy that street. Check clearance on all authored
levels and honor connections marked `existing`. An adjacent road does not prove the
property's local mapgen has a usable entrance. See
[map generation tuning](tune-regional-generation.md#settlement-catalog-profiles-and-recipes)
for weights and [location traces](data-query.md#trace-and-validate-locations) to verify
registration, inherited settings, and placement metadata.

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
when **Use tiles to display overmap** is off. The classification supplies the default catalog
selection role; it does not make a site eligible or change terrain mechanics. Use explicit overmap
terrain flags for gameplay: `WOODED` for
wooded-terrain checks and `SOUND_ABSORPTION_FOREST`, `SOUND_ABSORPTION_OPEN`, or
`SOUND_ABSORPTION_LIGHT_VEGETATION` for outdoor sound attenuation. Terrain without an
attenuation flag uses the default sound behavior.

## Match an overmap terrain

Check whether the caller needs an exact ID, a type, or a prefix. For `OtMatchType.PREFIX` or
`is_ot_match`, use the base token without the trailing underscore, for example `robofachq`.
The matcher handles the separator. When changing a mission or start location, check the
rotated terrain variants the caller can actually find.

## Declare designed access openings

On a concrete overmap terrain, `access_openings` describes how the property was designed to meet
its surroundings. Declare entrances, not every traversable lawn edge or the path left clear after
damage. A seam between tiles of the same property is not an exterior opening. For streetscape
purposes, rail-only and aircraft-only crossings are not vehicular openings.

```json
"access_openings": [
  { "side": "north", "range": [5, 10], "mode": "shared" },
  { "side": "east", "range": [14, 15], "mode": "pedestrian" }
]
```

Use `north`, `east`, `south`, or `west`, and `pedestrian`, `vehicular`, or `shared`. Ranges are
inclusive, from 0 through 23, measured west to east on the north and south sides and north to south
on the east and west sides. Use the north-facing generated layout, including any fixed mapgen
rotation. The overmap terrain's placement rotation turns the openings with the layout. Do not
overlap ranges on the same side; use `shared` where a driveway also serves as a walk.

Omit the field if the layout has not been audited; use `[]` if it has no designed exterior
opening. Review each [weighted layout](#choose-weighted-layouts), including nests and random
rotations that can change access.
If fixed and mutable placements use the same geometry but expose different edges, give the roles
distinct terrain IDs. A cell in a multi-tile `om_terrain` grid can list those IDs together so they
reuse the same authored tile.
If a driveway must face a street, use the terrain's placement rotation instead of selecting its
side from neighboring terrain during local mapgen. The `s_lot_frontage` parking lot uses this
pattern; older `s_lot` tiles keep their original layout behavior and have no access declaration.

Adjoining road mapgen uses declared openings to keep the roadside clear and connect designed
approaches. Declarations do not require or build a road or choose a site orientation. Use
special `connections` for overmap infrastructure and `site_anchors` for named positions inside
the site.

## Choose weighted layouts

Use weighted native mapgen recipes with the same terrain ID when the layouts share the
same exterior access contract. Recipes with different intended openings must use different
terrain IDs. For weighted terrain alternatives at the same fixed cell or mutable piece,
`overmap_variants` takes `[terrain ID, weight]` pairs. Keep `overmap` as the base used for
placement checks and recognition of older sites. Mutable variants share the piece's joins
and rule limits. Match the base terrain's land use on all alternatives. Check access,
anchors, and neighborhood preferences for every selectable layout. Do not use independent
cell choices for layouts that must align across tiles or floors.

## Prefer rural frontage

On a repeatable fixed special with a surface `local_road` connection, use one of these
flags to prefer eligible rural frontage during normal generation:

- `RURAL_HOMESTEAD` groups compatible farms, orchards, and rural houses.
- `RURAL_ROADSIDE` favors exterior arterial frontage, especially near a junction.
- `RURAL_INDUSTRIAL` favors rural frontage without clustering with homes or roadside shops.

Set this on the special, not its terrain. It does not replace a connection declaration,
change `existing`, or give a new site access anywhere it can fit. Do not use it for
globally unique, mutable, or intentionally isolated sites. See
[rural roads and properties](settlement-generation.md#rural-roads-and-properties).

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
