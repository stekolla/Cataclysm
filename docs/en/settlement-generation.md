# How settlements and roads generate

This guide explains which generation pass owns each decision and what changes must preserve.
For task-specific instructions, see [overmap placement](place-a-location-on-the-overmap.md),
[regional generation tuning](tune-regional-generation.md), and
[settlement layout inspection](game-inspect.md#diagnose-settlement-layout).

## Generation order and unique-site previews

1. The [overmap generator](../../src/overmap/overmap.cpp) establishes natural terrain and
   selects ordinary settlement sites without consulting roads.
2. The [regional road planner](../../src/overmap/regional_roads.cpp) samples seeded river,
   lake and forest costs at the tiles it searches. Both search resolutions share this
   cache. Local construction checks the resulting routes against actual terrain. The generator
   reserves globally unique sites before building the backbone, then builds local route
   segments and connects site approaches.
3. The [settlement planner](../../src/overmap/city_development.cpp) budgets provisional
   districts and reserves pads, then lays out one street network per settlement. Districts
   shape this network; they do not own separate networks. Property placement reconciles
   reservations with the streets and frontage actually built.
4. Independent specials use the remaining occurrence allowance after settlement placement.
   Agricultural and rural passes look for usable frontage before extending access.

Settlement parcels use the occupied ground-floor tile count. Properties covering 4–5
tiles require settlement size 4, those covering 6–15 require size 6, and those covering
16 or more require size 10. Reserved facilities and ordinary infill follow the same
limits. A stricter catalog or special restriction still applies.

The `settlement_sites` preview uses detached natural terrain, not loaded overmaps or the
live unique-site ledger. It shows reservations, not a finished settlement. Each overmap
applies only the placements or fragments it owns.

## Regional plan, starts and quest reveals

Before character creation, the [regional planner](../../src/overmap/regional_plan.cpp)
reserves the primary world's central 5×5 overmaps (−2 through +2 on each axis).
The save records the seed, city settings, settlement centers and sizes for all 25
areas, unique reservations, eligible starts and quest targets. The planner computes
terrain for the central area and its four direct neighbors, all areas within the
start radius, areas with unique sites and any additional areas needed for quests.
Other areas initially have empty terrain runs. A shared terrain palette and per-special tile indices keep the
expanded records compact.

[Area jobs](../../src/overmap/planning_job.h) separate natural terrain, the road network,
settlements and remaining properties. Near an edge the game prepares neighboring jobs
between turns. A saved overmap takes precedence over a prepared job. The character save
tracks discoveries on planned terrain until the live map takes over.

The [mission planner](../../src/mission_plan.cpp) searches from a named settlement
(`plan_from_special`) or an eligible game start. Ordinary assignments default to 360
overmap tiles unless they specify a range. A named settlement supplies the search
origin even when the player travels elsewhere. The route starts at the player.
If a planned target cannot be placed, generation retries site placement with the same
world seed. Assignments outside the reservation index still use runtime search.
Terminal quests also check for a working console when accepted.

All 14 bundled globally unique sites require placement. The Refugee Center belongs in
overmap (0, 0). The search tries natural terrain first. An explicit `unique_fallback_terrain`
allows the planner to prepare terrain and relax city limits on the final pass.
`ON_DEMAND_UNIQUE` sites stay outside this process and cannot relocate an existing site.

- The Refugee Center, Tacoma, Hub 01, Necropolis, Central Lab and Bandit Camp use a
  180-tile straight-line minimum between origins. The Refugee Center and Tacoma are
  exempt as a pair and prefer a 30–80 tile road trip. The Hub 01 delivery must stay
  within 240 tiles of its giver at the Refugee Center.
- Any pair involving another unique site uses a 60-tile straight-line minimum.
- Ordinary starts must be within 120 tiles of the Refugee Center in a straight line.
  Prefer road trips of 60–120 tiles. Score travel over reciprocal road links, including
  elevated bridges. A ramp changes levels without adding horizontal distance.
  Starts at globally unique sites are exempt.
  [Start selection](../../src/start_location.cpp) checks scenario coverage before the
  player chooses a scenario. Manual and random choices use the same eligible locations.

Independent non-farm sites with at least 16 surface tiles must leave 24 overmap tiles
clear of globally unique reservations. Measure from the nearest occupied surface tiles,
including across overmap borders. This buffer also applies when adding a large missing
scenario start or mission destination.

## Road classes and physical connectivity

**Arterials** carry intercity traffic, **collectors** provide secondary connections and
rural frontage, and **local roads** serve properties and small blocks. Classification
belongs to each connection, not to the whole intersection.

The relative neighborhood graph supplies one backbone, with an exceptional link to the
nearest feasible neighbor when a settlement has no usable backbone route. The routes
serving regional hubs become arterials instead of forming a second network. Collectors
can reuse the frozen arterial corridors. Optional Gabriel shortcuts can reuse any
backbone link. Consider a shortcut when the existing trip exceeds the candidate by both
more than 50% and more than four tiles, even when only a short link needs paving.
Coarse paths bound searches and help score sites. The [offline road audit](game-inspect.md#audit-roads-across-overmaps)
compares finished trips with the shortest feasible route in the captured terrain.

Follow [physical road links](../../src/overmap/road_network.cpp), including bridge ramps and
decks, not adjacent sprites or routes drawn in a plan. An outward link reaches the edge
of an overmap; a crossing is built only when the opposite side links back.

Use the same inputs on both sides of a crossing so generation order cannot move it. Local
repairs can route around protected land but cannot move a reserved crossing or its
approach. Each overmap builds only its own segment; never generate or rewrite a neighbor
to make a seam match. Report unresolved routes instead of overwriting protected sites.

During construction, a route can merge a sustained one-tile parallel run into an
existing road. The merge preserves endpoints and reserved approaches, adds fewer
new links, and can add up to two tiles of travel. Adjacent through-roads join only
where either side already specifies a cross-link.

Before developing mainland streets, follow physical roads from built exits. For an
unconnected town, try local repairs, then move the town to a nearby connected road
where its footprint fits. Retry within a wider area of the same overmap before omitting
a proposal. Shared approaches and protected sites stay fixed. The inspector reports
repairs, relocations and omissions under `settlement_access`. The local check cannot
prove where a road leads beyond the border. Use the regional audit to trace it.

[Water-access island towns](tune-regional-generation.md#water-access-island-towns) are
intentionally separate from the mainland network, not failed road connections.
Their placement uses a separate seed for each overmap so mainland road and property
generation cannot shift the island placement draws. Terrain and reservations still
determine which candidate sites can be used.

## Local streetscapes

Urban roads use the class of each connection for their cross-section. The overmap uses
the same class designations and sprites in and out of settlements, independent of width.

| Road       | Class     | Cross-section (tiles) | Centerline    | Typical roadside                          |
| ---------- | --------- | --------------------: | ------------- | ----------------------------------------- |
| Major Road | Arterial  |            3 / 18 / 3 | Solid yellow  | Paved sidewalks, frequent lights          |
| Road       | Collector |            4 / 16 / 4 | Dashed yellow | Neighborhood-dependent, moderate lights   |
| Small Road | Local     |            4 / 16 / 4 | None          | Residential verges with trees, few lights |

Major Roads do not add lanes or lane dividers in town. On straight streets, the adjoining
neighborhood and surrounding properties refine treatments per block face. Residential
Small Roads normally have a two-tile sidewalk outside a two-tile planted verge; commercial
and industrial frontage can keep a paved treatment. A sustained neighborhood change can
split a face; an isolated property does not. Verges give way to paving at intersections
and declared approaches remain clear. Urban corners remain square. Dirt roads keep their
existing generation; the bundled overmap art shows two light-brown tracks separated by grass.

## Rural roads and properties

[Ground road mapgen](../../src/mapgen/mapgen_functions.cpp) and the graphical overmap use
the same effective road profiles. These are the default rural paved cross-sections:

| Road       | Class     | Pavement width | Markings                                               | Roadside                              |
| ---------- | --------- | -------------: | ------------------------------------------------------ | ------------------------------------- |
| Small Road | Local     |       12 tiles | None                                                   | Natural ground; no generated fixtures |
| Road       | Collector |       16 tiles | Dashed yellow centerline                               | Existing roadside rules               |
| Major Road | Arterial  |       24 tiles | Solid yellow centerline and dashed white lane dividers | No generated roadside treatments      |

Match the actual geometry of settlement roads, bridges, dams, and authored road connections.
Put the taper on the ordinary rural road. On a shared edge, agree on width and paint alignment
without relying on either ground tile having been generated.

Ground mapgen draws reciprocal alternating bends on rural Small Roads and collectors as
45-degree strips; overmap connections stay cardinal. Both tiles derive their opening from
the same connection, including the bevel where a diagonal strip meets a cardinal approach.
Arterials, settlement streets, authored frontage, bridges, and overmap crossings retain
their cardinal approaches without canceling diagonal pavement farther along the road.

At a mixed junction, keep the main route readable through the intersection, whether it goes
straight or turns. Preserve the smaller branch's opening and keep its markings from
interrupting the main route at ground level. A smaller rural arm meets the Major Road at
its curb without pinching the Major Road's pavement. Fixed approaches such as bridges
still match their prescribed openings. The overmap uses the highest road class's
style but shows every connected arm. Roadside treatments follow the road alongside the
property, not a side branch, and optional treatments must not narrow the carriageway.

An authored sidewalk, path, or gate is part of the property, not a roadside treatment.
A property's access link is not a road junction unless the road continues into the
property. For a [declared opening](place-a-location-on-the-overmap.md#declare-designed-access-openings),
fill only the gap to the actual pavement edge; if the entrance already meets pavement,
leave it alone.

Prefer usable frontage to adding a road. Check the rotated property's occupied surface
tiles and its physical access, not its bounding box or proximity to a road glyph. The
[rural planner](../../src/overmap/road_network.cpp) commits new access only with a property
that fits. A [frontage preference](place-a-location-on-the-overmap.md#prefer-rural-frontage)
does not override terrain, access, or occurrence limits.

### Agricultural tracts

The agricultural pass selects frontage on connected public roads and evaluates how much
continuous field terrain is reachable inland. Each tract gets its own cultivation budget
from that land and the special-density setting. It fits adjoining rectangular parcels
with common row orientation and leaves open countryside between tracts.

The pass plans fields, authored farm footprints, and access together. Existing cultivated
tiles in a farm footprint spend the same budget as new parcels. Farmstead and storage
occurrence are separate from acreage; a tract can have large fields without a building.
Larger sites can use `Farm Mutable`, but most expansion uses the same parcel allocator
as ordinary farms. Buildings can share a private track along a field boundary without
adding public road links. Tracts are generation scratch state, not saved districts.

When comparing generation, count properties and cultivated tiles separately. Use
[regional map inspection](game-inspect.md#diagnose-settlement-layout) to check fields
against road links, water, forest, and protected sites.

## Blocks, reserved pads, and frontage

Ordinary settlements share one development footprint for district allocation, street
planning, and property placement. It bounds local development, not intercity routes.
A reserved pad keeps streets out and gives an eligible property the first attempt; it
doesn't guarantee a fit. Infill uses built frontage and releases claims it cannot use
without rebuilding streets or spending an occurrence. Island towns and ordinary settlements
without viable provisional districts allocate from built frontage instead.

## Saved roads and neighborhood context

Overmap saves annotate physical edges with road classes. An unannotated link in a classified
overmap is local; an old road without classification metadata is unclassified. Neighborhood
records describe final assigned surface areas, not provisional plans or all land near a town.
Look up context in existing overmaps without generating new ones or guessing missing values.

Evaluate generation changes in new worlds. Saved ground tiles and overmap boundaries are not
redrawn to match new rules.
