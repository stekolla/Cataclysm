# Place a location on the overmap

Choose [overmap terrain](../../data/json/overmap/overmap_terrain) that identifies the site's
pieces. Use a [special](../../data/json/overmap/overmap_special/specials.json) to place a
specific collection of tiles or a [city building](../../data/json/overmap/multitile_city_buildings.json)
for settlement development. Use the [building layout guide](add-a-building-layout.md) to
design the rooms, roofs, and frontage; the placement rule does not draw them.

For an [expedition destination](late-game-progression-and-expeditions.md#make-the-destination-worth-knowing),
identify which parts of the journey depend on geography. Check the route from the source
of the lead to the staging area, the final approach and the trip back with the intended
load. Compare natural placements for missing connections or an ordinary shortcut that
makes the premise implausible. Allow routes the player can discover or create through
their own preparation.

## Integrate an exported construction draft

Use the production commands for a fixed location once its construction draft is ready. They
convert an architecture export or ready designer ZIP into a reviewable patch, validate the same
bytes in isolated game data, and apply the validated artifact to the checkout.

```sh
./map-editor production prepare --draft out/site.zip --config out/production-config.json \
  --output out/prepared.json --patch out/site.patch
./map-editor production validate --prepared out/prepared.json --output out/validated.json --find-natural
./map-editor production apply --prepared out/validated.json --evidence out/evidence.json
```

Review the patch before applying it. Supply `--evidence` on apply when the report lists required
gameplay checks. [Run playcheck](../../utilities/map-editor/README.md#check-gameplay-before-applying-a-location)
to generate both validated and evidence files for each site. The report binds evidence to the prepared diff and the game data snapshot.
Reprepare when the draft or a source file in the patch changes. If another game data file
changes after validation, rerun validation and the applicable gameplay checks. The patch
preserves other definitions in shared files and writes production sources only during apply.
`--find-natural` runs a separate bounded placement search.

Select the configuration `mode` and production special `id`.

| Mode       | Changes                                                                                          |
| ---------- | ------------------------------------------------------------------------------------------------ |
| `new`      | Creates a fixed special under an unused production ID.                                           |
| `refresh`  | Updates furnishings, stock, and population with the existing terrain and exterior access.        |
| `renovate` | Allows interior architecture changes within the existing footprint, floors, and exterior access. |
| `rebuild`  | Allows footprint and floor changes while retaining the special ID and eligible terrain IDs.      |

The optional `placement` object overrides named special settings such as `connections` or
`occurrences`. Review any changed road connections explicitly in that object. An optional
`catalog` object updates the special's existing settlement catalog entry or creates one using an
existing family. In rebuild mode, `terrain_ids` maps draft terrain IDs to production terrain IDs
when a stable ID needs to move to a different coordinate. Removed terrain definitions with
external references block preparation.

Weighted alternatives on retained cells keep their native registrations. Review cases with
duplicate base recipes, mapgen shared by another site, supplemental coordinate-sensitive
operations, mutable specials, or city-building-only definitions through manual integration.
Audit old saves separately when a replacement changes generated floors or footprint.

### Bind production quest objectives

Use `objectives` in the production configuration to declare stable quest destinations. Positions
are zero-based map squares relative to the north-facing placement origin, with a z-level.
Use `anchors` to relocate existing non-objective anchors while keeping their IDs and roles.

```json
{
  "mode": "rebuild",
  "id": "field_archive",
  "objectives": [
    { "id": "records_cabinet", "kind": "retrieval", "at": [27, 8, 0], "fixture": "f_locker", "item": "archive_records" }
  ]
}
```

Supported kinds are `retrieval`, `inspection`, `records_access`, and `activation`. Declare the
expected terrain or furniture fixture for each objective and the expected item for retrieval.
Native generation checks anchor resolution and the initial fixture and item at sampled seeds
and supported rotations. In play, check access to the fixture and the objective behavior after
looting. Author mission logic separately using the [mission guide](implement-a-quest.md#mission-targets).

### Integrate native definitions manually

1. Export the accepted plan with
   [`./map-editor architecture --mapgen-output`](../../utilities/map-editor/README.md#construct-and-revise-an-architectural-draft).
   The export bundles `mapgen`, `overmap_terrain`, and a fixed `overmap_special` under draft
   IDs. Neither the export nor its optional forced-generation check registers the location.
2. Merge into the owning [mapgen](../../data/json/mapgen) and overmap files. Match each
   `om_terrain` recipe to its placement cell, including elevation and orientation.
   For a reconstruction, [reuse the original IDs](#replace-an-existing-layout). Preserve
   native-only mapgen additions when merging a later export.
3. Set [land use](#classify-terrain-by-function) and choose [standalone placement](#place-a-standalone-special)
   or [settlement catalog placement](#add-a-building-to-the-settlement-catalog).
   Review the draft's placement defaults rather than treating them as design decisions.
4. Audit [designed access](#declare-designed-access-openings). A frontage span alone does
   not request a road. Check the exported member locations and required connections for
   sites with placement requirements. Add site anchors, catalog entries and weighted
   alternatives as needed and [verify the registered result](#verify-placement-and-connections).

For networks, terrain-dependent variants and mutable sites, the editor can export a
[world plan](../../utilities/map-editor/README.md#world-plans) as an isolated special
using existing native map generators. Verify the world placement separately from the
connections inside the footprint. Avoid registering a second copy of a unique site.

### Check manual edits after export

The editor reviews the draft before integration. For areas changed during the merge,
check the result again in the game.

- Record which edits are in the draft and which exist only in game data. Preserve
  the latter when merging a new export.
- [Generate a fresh view](game-inspect.md#generate-inspect-and-export) of the changed
  area. Trace a clear path from the entrance to each affected appliance or workstation
  without stepping over chairs. Check that stock still lands on its intended furniture.
- Check each changed vehicle opening across its full width. Preserve the walls at
  both ends. Paired winches belong on opposite faces of the same end post. Keep the
  approaches clear and verify a route on foot with the gate closed. A deliberately
  one-sided control can serve a secured area.
- [Check changed interactions in the browser](game-inspect.md#replay-a-natural-result-in-the-browser).
  Operate each affected control and confirm that the entire intended opening moves
  while neighboring doors stay put.

### Replace an existing layout

Before exporting, trace the original with [`data_query.py location` and `refs`](data-query.md#trace-and-validate-locations).
Search C++ and Lua too; literal JSON references do not cover prefix matches or callers elsewhere.
Use the export as new geometry, not a replacement for the placement definition.

- Keep the special or city-building ID and applicable terrain IDs. Retarget `om_terrain` by cell
  and elevation. Check other users of shared terrain before replacing mapgen, and audit references
  if the new footprint needs new IDs.
- Preserve placement rules and catalog metadata unless the design changes them. Keep access
  declarations and weighted alternatives where the new geometry still satisfies them.
- Preserve [mission targets](implement-a-quest.md#mission-targets), including terrain matches and
  layout-dependent interactions or mapgen updates. Keep anchor IDs and roles, update moved
  coordinates, and check consumers with fixed offsets in every applicable rotation and variant.

## Place a standalone special

Use the [Rural Gas Station](../../data/json/overmap/overmap_special/specials.json#L322) as a
fixed-special example. Map the footprint in `overmaps`, set the eligible terrain and city
constraints, and choose `occurrences`. Use `connections` for infrastructure: the example's
`existing: true` road connection requires a road rather than requesting a new one.

## Add a building to the settlement catalog

For settlement buildings, add the building or terrain ID with an explicit `family` to `city.catalog` in
[shared map generation settings](../../data/json/regional_map_settings.json). A `city_building`
definition alone does not make a building eligible. Established catalog variants use the normal
weighted pools without occurrence limits.

Reuse a family for comparable function, gameplay utility, and scale. A new family needs
nonnegative `weight` and `urban_weight` values under `city.families`. See
[map generation tuning](tune-regional-generation.md#settlement-catalog-profiles-and-recipes)
for how the pools use those weights.

Catalog entries can also set:

- `urban_only` limits the variant, not its family, to settlements above size 10.
- `role` overrides the function inferred from consistent surface `land_use`. Set it
  explicitly when the site's surface is unclassified or serves several distinct functions.
- `form` describes the development pattern and lets profiles exclude incompatible forms.
- `preferences` describe verified traits without overriding role, form, or placement checks.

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

Soft preferences can overlap. Use them only if the surface layout and entrances satisfy them
in every selectable variant. Ordinary storefronts, houses with driveways, and shops with modest
parking usually do not need a hard form.

| Preference          | Use for                                                                                                               |
| ------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `urban_storefronts` | Pedestrian-oriented commercial frontage that fits dense blocks. Rear service access is compatible.                    |
| `town_storefronts`  | Pedestrian-oriented businesses, including freestanding shops with modest setbacks or limited side access.             |
| `auto_retail`       | Businesses with parking-oriented frontage or substantial vehicle-oriented operations, even without a large forecourt. |
| `dense_housing`     | Apartments and suitable compact housing, including pedestrian-oriented duplexes.                                      |
| `walk_up_homes`     | Homes with straightforward pedestrian approaches and no dominant driveway or parking area.                            |
| `mixed_blocks`      | Compact blocks whose attached uses form a continuous urban frontage.                                                  |

The placement definition still owns the footprint, rotations, access, and infrastructure.
A district can span a street, but a property cannot occupy it. Verify the actual rotated
footprint and clearance on all authored levels, not just the area or bounding box.

## Classify terrain by function

Set `land_use` on an overmap terrain definition or on a shared `copy-from` parent. Use the
site's function, not its density, wealth, or architectural style. Override the inherited value
for exceptions, such as a building that combines apartments with shops.

| `land_use`       | Use for                                            |
| ---------------- | -------------------------------------------------- |
| `none` (default) | Undeveloped or natural terrain                     |
| `residential`    | Homes and apartment buildings                      |
| `commercial`     | Shops, offices, hotels, and services               |
| `mixed_use`      | Distinct uses, such as housing over shops          |
| `industrial`     | Manufacturing, warehousing, mining, and utilities  |
| `institutional`  | Schools, hospitals, civic and military facilities  |
| `recreational`   | Parks, sports facilities, and entertainment venues |
| `agricultural`   | Farms, orchards, and other cultivated land         |
| `transportation` | Roads, rail, airports, and parking                 |

Check the classification with **Toggle Land Use** on the text overmap. It supplies the
default catalog role; it does not make a site eligible or change terrain mechanics.

For [automatic background populations](control-monster-spawns.md#automatic-omt-populations),
ordinary buildings also use `land_use` as the fallback outside a neighborhood. Set
`population_context` on a shared terrain family when the land-use label does not describe
habitation: for example, an agricultural field or orchard uses `farmland`, a residential roof
uses `roof`, and underground transit uses `subway`. Use `protected` for an established NPC
area and `specialized` for an environment driven by its own encounters. Reuse an existing
context from the regional configuration; do not set a background count per location.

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

Omit the field for an unaudited layout; use `[]` if there are no designed exterior openings.
Review each [weighted layout](#choose-weighted-layouts), including nests and random rotations.
If fixed and mutable placements expose different edges, use distinct terrain IDs. A cell in a
multi-tile `om_terrain` grid can list both IDs to reuse the same geometry. For a driveway that
must face the street, use placement rotation rather than choosing a side during local mapgen,
as `s_lot_frontage` does.

Adjoining road mapgen uses declared openings to keep the roadside clear and connect designed
approaches. By default, openings are optional. On a city property, use `"required": true`
for a vehicle opening that needs access, or `"alternative": "entrance"` on each of several
vehicle openings that can serve the same purpose. The site must have access at every
required opening and at least one opening per named group. Group names are local to the
property. Only `vehicular` and `shared` openings may use these fields.

The city planner checks for a linked street and a paved landing that fits the full range.
A turn can serve an opening if it has space for the whole approach. Check each rotation and
any terrain variants that can change access. Use special `connections` for overmap
infrastructure outside city placement and `site_anchors` for named positions inside the site.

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

- `RURAL_HOMESTEAD` groups compatible rural properties.
- `RURAL_ROADSIDE` favors exterior arterial frontage, especially near a junction.
- `RURAL_INDUSTRIAL` favors rural frontage without clustering with homes or roadside shops.

Specials named in the [agricultural catalog](../../src/overmap/overmap.cpp#L7384) use the
[agricultural pass](settlement-generation.md#agricultural-tracts) instead of the independent
roll. Neither agricultural `land_use` nor a rural frontage flag adds a special to that catalog.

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

1. Format the [native JSON](../../build-scripts/README.md#json-formatting) and
   [verify the registered definitions and generated layout](add-a-building-layout.md#verify-the-result).
2. [Check natural placement](game-inspect.md#check-natural-placement-and-regions) in a fresh
   overmap. Check eligibility, occurrences, rotations, and connections separately; forced draft
   generation and previously explored saves do not prove natural placement.
3. Enter the generated site and check the intended routes and any affected gameplay. An adjacent
   road does not prove the local mapgen has a usable entrance.
