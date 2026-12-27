# How settlements and roads generate

The overmap generator plans one road network per settlement. For ordinary settlements,
neighborhoods shape local streets before property placement; they are not separate road
networks. To change the bundled policy, see [map generation tuning](tune-regional-generation.md).
To add a catalog building, see [overmap placement](place-a-location-on-the-overmap.md).

## Generation order and unique-site previews

1. The [overmap generator](../../src/overmap/overmap.cpp) establishes natural terrain
   and selects ordinary settlement centers and sizes without consulting roads. Detached previews
   provide the same centers and natural surface to the [regional road planner](../../src/overmap/regional_roads.cpp).
   The previews do not generate forest trails, buildings, specials, or roads.
2. The planner chooses destination routes and reserves both sides of each crossing before
   globally unique site placement. Required sites have priority over paving outside the
   reservations and can retry on authorized fallback terrain. Optional sites use a world-level
   availability roll separate from the seeded geographic search.
   The [overmap generator](../../src/overmap/overmap.cpp) builds the local route segments and
   connects surface site approaches to the backbone before district allocation.
3. The ordinary settlement pass reserves properties in provisional districts, subdivides
   the settlement as one street network, and seeds sewer access at suitable junctions.
4. The [property planner](../../src/overmap/city_development.cpp) reconciles reservations
   with actual frontage before placing properties. Water-access island towns develop
   separately. Remaining site connections can use the new infrastructure.
5. Ordinary specials configured for this absolute overmap get first choice of their
   sites. Agricultural development uses the existing roads and private tracks, then
   rural specials look for usable public frontage. The rural road pass can extend the
   network for properties that could not fit along it. Reservations protect unique-site
   footprints through terrain cleanup.

Each migrated special or interchangeable group gets one occurrence allowance. Settlement
placements spend it first; independent variants use what remains. Independent distance checks
use the planned shapes of local and neighboring settlements. The minimum applies to the closest
footprint even if that settlement is the wrong size; a maximum and any required city size must
be satisfied by a qualifying settlement. A minimum-distance-only constraint does not require
a settlement to exist.

Independent properties check clearance between occupied surface tiles, not between their
bounding rectangles or connection points. The minimum is two empty OMTs for compatible
properties, six for unrelated properties, and ten when an unrelated property has at least
sixteen developed surface OMTs. Agricultural parcels and access tracks prevent conflicting
occupation without extending the developed footprint. Unique-site reservations also carry
their surface clearance into adjacent overmaps, including across corners. Shared edge and
corner panels arbitrate rotated property opportunities before local placement. Both sides
use seeded priority, planned settlements and roads, natural terrain, and unique reservations;
neither side depends on the other overmap's completed interior. Ordinary sites prefer
built access and rank a bounded sample before previewing their geometry. A rural road offer
reserves the same property footprint that will be placed if the road is accepted.

The `settlement_sites` preview uses detached natural terrain, not loaded overmaps or the live
unique-site ledger. Compatible single and batched unique-site requests share plans; custom
batches are isolated. Plans are not saved, and each new overmap applies only its own placements
or fragments. This is a generation cutoff, not an
[inspector street-layout observation](game-inspect.md#diagnose-settlement-layout).

`REQUIRED_UNIQUE` marks an enabled globally unique destination that must have a reservation.
It does not authorize replacing incompatible terrain; only `unique_fallback_terrain` does
that, and only after the normal search fails. The required quest cluster uses the starting
3×3 region. A failed search allows one alternative set of uncommitted reservations before
expanding to 5×5. The Refugee Center tries the starting overmap first. Quest-linked sites
estimate access using the planned backbone, and required road destinations are checked
against the constructed network. The shortlist prefers sites outside the reserved road
approaches at overmap seams. Seam candidates remain eligible if the interior shortlist
does not yield a valid placement.

`ON_DEMAND_UNIQUE` keeps a site out of the regional plan. A mission may place one of these
sites within its authored range and outside the frozen border strips, but cannot relocate
an existing unique. Mission terrain
lookup checks the registered or reserved property itself, including elevation and visibility.
The save ledger contains committed site IDs and coordinates per dimension, not candidate
reservations.
This placement system is for new worlds; existing worlds are not migrated.

## Regional destinations and crossings

At the default `CITY_SIZE` of 8, ordinary settlements have a 25% chance of size 1–2,
45% of 3–5, 23% of 6–9, 6% of 10–13, and 1% of 14–18. Each range is sampled uniformly
and its endpoints scale with `CITY_SIZE`. Density divides the target coverage
(`1 / 2^CITY_SPACING`) by the expected expanded development footprint, including the
area budget for extensions. The defaults give about 9.7 towns per overmap and 6.25%
nominal coverage before placement constraints.

Ordinary footprints must fit inside their overmap and leave six OMTs between their
actual shapes, or ten when either settlement is size 10 or larger. Near edges, seeded
priority resolves conflicts with neighboring proposals using lightweight river and lake
previews rather than loading or generating neighboring overmaps. A settlement is a
regional hub when no higher-ranked settlement is within the catchment sized by the frequency
of settlements at the upper end of the small-town band or larger;
size determines rank, with a world-seeded tie-breaker. Island towns do not enter either graph.

Relative neighborhood edges form the initial backbone: highways link hubs, and secondary
roads link settlements. A destination without a feasible incident backbone edge can select
the nearest feasible destination within twice its usual search radius. Gabriel graph
candidates become shortcuts only when the immutable backbone offers no trip within 1.5
times the direct route's estimated travel length. The measurement uses linked coarse-grid steps
across both classes, not terrain construction costs. Search distances are estimates, not
quotas or connectivity guarantees.

Canonical endpoint pairs produce the same corridors regardless of overmap generation order.
Each shortcut queries the backbone once, over the geographic window in which a trip could
fit its travel budget. Walking that graph does not plan the surrounding overmaps.
Routing uses a world-aligned coarse grid to choose corridors before refining those selected
near the requested overmap against detached natural terrain. Coarse searches reuse cached
surface-base river traces and sample lakes and forest cover on demand. Lake tests stop as soon as the
connected water qualifies, without sweeping an overmap. Town discovery and actual generation
use the same site selector. Optional lake outlets are added after selection and omitted if
their trace would flood a town center. Exact routing sees the final natural terrain, including
outlets and swamps.
Each overmap builds only the
part it owns. Crossings come from the refined route geometry, including
routes with neither destination in the overmap. Only aligned, dry approaches can share a
crossing. Local repairs can reuse aligned bridge spans and route around protected sites but
may not move the crossing or change its reserved approach. Worlds configured without
settlements still generate through-roads.

Before paving a route, local construction can merge a sustained one-tile parallel run into
an already-built road. It uses physical road links, requires fewer new links and a short
detour, and preserves the route endpoints and reserved approaches. If sharing does not fit,
construction still tries the planned route.

## Road classes and physical connectivity

- **Arterials** carry intercity routes. Routing favors aligned through routes and avoids
  unnecessary turns without overriding terrain or site protection.
- **Collectors** make useful secondary connections. In settlements they need useful frontage
  or a meaningful shortcut. Outside settlements they open usable rural frontage.
- **Local roads** give properties access and complete smaller blocks. Road class describes
  function, not physical width, surface, or vehicle behavior.

Road terrain is authoritative. Follow [physical links](../../src/overmap/road_network.cpp),
including real bridge ramp and deck transitions, not adjacent road glyphs. An outward road
segment proves access to the edge of one overmap; a crossing is only verified when the
neighboring overmap links back. A planned crossing is not a built crossing.

The generator does not generate or edit a neighbor to match a crossing. A connected pair of
settlements wholly within an overmap is valid and can support rural and agricultural frontage.
The generator reports unbuilt route segments and settlements without regional road access rather
than relocating them or overwriting protected land. A water-access island town is intentionally
separate from the mainland network. Use new worlds to evaluate changes: saved boundaries are not
retrofitted.

## Local streetscapes

[Road mapgen](../../src/mapgen/mapgen_functions.cpp#L462) retains a 16-tile carriageway and four
roadside tiles on each side. Straight streets choose a world-seeded roadside treatment per
block face, based on the adjoining neighborhood. A sustained neighborhood change can split
a face; isolated properties do not. Long through roads and runs across overmap boundaries
keep their ordinary shoulders. Corners are square within settlement footprints and diagonal
in rural areas.

A declared [property opening](place-a-location-on-the-overmap.md#declare-designed-access-openings)
extends through the roadside tiles to the pavement without blocking the sidewalk or putting
fixtures in the approach. It does not cut a new path into an intersection or across a deep
corner. Mapgen reads overmap data without generating adjoining local maps or redrawing saved
map squares.

## Rural roads and properties

After farms and existing frontage are placed, remaining homestead and industrial
occurrence budgets can offer specific rotated footprints to the
[rural road planner](../../src/overmap/road_network.cpp). The planner weighs newly served
properties against paving cost, favoring roads that serve more than one property. It
validates the fit and physical connections on the proposed route before committing the
road and its associated properties. Optional routes avoid settlement footprints,
protected sites, and new bridges or dams. Sites that cannot justify a road can go unbuilt.
Arterial-dependent roadside specials do not request secondary roads.

Ordinary specials with a [rural placement preference](place-a-location-on-the-overmap.md#prefer-rural-frontage)
check rotated entrances against physical frontage. Rural houses favor connected secondary
roads, roadside businesses favor arterial junctions, and industrial sites favor good
collector access with more clearance.
Only compatible frontage placements can use closer spacing. Authored terrain, access, and city
requirements and the ordinary occurrence budget still apply.

### Agricultural districts

The [agricultural pass](../../src/overmap/overmap.cpp) places selected crop, livestock,
orchard, procedural farm, and storage specials instead of rolling independent occurrences.
They still contribute to ordinary density normalization. Abandoned farms,
rural houses, standalone barns, sugar houses, tree farms, and globally unique sites retain
their existing placement.

The pass reserves each rotated footprint, field parcels, and access together on open land
or compatible forest edges, outside settlements and protected sites. Absolute-coordinate
patches cluster properties on shared frontage; a connected road component is not itself
a district. Within the selected frontage, farms prefer contiguous fields, and storage
first tries branches off private tracks. Even isolated farms need public road access.
Private dirt tracks are not public road links. Parcel geometry stays within one overmap;
districts have no saved state.

Crop, livestock, and orchard farms can gain up to two field parcels. Procedural farms and
storage do not gain parcels; storage counts as a secondary destination. Special density
scales selection by the normalized land occurrence rate relative to the default. When
recalibrating, count committed farmsteads and storage separately, not field tiles, and
compare across matched seeds rather than targeting counts for each overmap.

## Blocks, reserved pads, and frontage

Ordinary settlements share one development footprint across district allocation, street planning,
and property placement. It bounds eligible local development, not intercity roads, and does not
prescribe where streets must go. Where footprints overlap, the closest eligible town owns the tile,
with a stable tie-break.

Fringe parcels can extend one property deep, never from an earlier fringe parcel. Existing
connected frontage takes priority. A new access road cannot exceed the profile's maximum block
depth. The parcel and access spend the same district land budget as interior properties; a failed
reservation releases the land without spending an occurrence.

The [shared street planner](../../src/overmap/city_development.cpp#L430) adds local blocks and
access stubs for provisional districts. Shortcuts to other districts or the backbone can cross
unallocated land, but only original roads provide infill frontage there. Junction spacing and
checks for unintended links govern new planned streets, not backbone junctions, island layouts,
or later authored connections.

A reserved pad keeps streets out and gives an eligible large property the first attempt, not a
guaranteed placement. Infill checks actual frontage and releases unusable claims without
rebuilding streets. Island towns and ordinary settlements with no surviving provisional districts
allocate from built frontage instead. See [map generation tuning](tune-regional-generation.md#settlement-catalog-profiles-and-recipes)
for profile selection and candidate weights.

## Saved roads and neighborhood context

Overmap saves store sparse [road class annotations](../../src/savegame.cpp#L1191) on physical
edges, so different directions through a junction can carry different classes. Ordinary
unannotated links in classified overmaps are local; legacy roads without classification
metadata remain unclassified. Loading does not redraw existing settlements.

Neighborhood records store the stable profile ID, overmap-local settlement center, and final
assigned surface row spans, not the provisional plan or pads. A record describes surface
context, not underground infrastructure or every tile within a city radius. The
[overmap buffer lookups](../../src/overmap/overmapbuffer.cpp#L430) use existing overmaps
without generating new ones. Missing neighborhood metadata or unassigned land returns no
neighborhood rather than guessing from the nearest settlement.
