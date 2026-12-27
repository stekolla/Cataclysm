# How settlements and roads generate

The overmap generator plans one road network per settlement. For ordinary settlements,
neighborhoods shape local streets before property placement; they are not separate road
networks. To change the bundled policy, see [map generation tuning](tune-regional-generation.md).
To add a catalog building, see [overmap placement](place-a-location-on-the-overmap.md).

## Generation order and unique-site previews

1. The [overmap generator](../../src/overmap/overmap.cpp) establishes natural terrain
   and border crossing candidates, then selects ordinary settlement centers and sizes.
   It reserves globally unique sites before development. Required sites have priority
   and can retry on fallback terrain; optional sites keep their authored occurrence rolls.
2. The [road builder](../../src/overmap/road_network.cpp) routes primary crossings and
   settlement approaches around reservations, then tries to connect surface site approaches
   to the backbone before district allocation.
3. The ordinary settlement pass reserves properties in provisional districts, subdivides
   the settlement as one street network, and seeds sewer access at suitable junctions.
4. The [property planner](../../src/overmap/city_development.cpp) reconciles reservations
   with actual frontage before placing properties. Water-access island towns develop
   separately. Remaining site connections can use the new infrastructure. Regional road
   passes add secondary crossings and evaluate shortcuts and rural access.
5. Ordinary specials configured for this absolute overmap get first choice of their
   sites. Agricultural development then uses the completed roads before the remaining
   ordinary specials place. Reservations protect unique-site footprints through terrain cleanup.

Each migrated special or interchangeable group gets one occurrence allowance. Settlement
placements spend it first; independent variants use what remains. Independent distance checks
use local and already previewed neighboring settlements. A minimum-distance-only constraint
does not require a settlement to exist.

The `settlement_sites` preview stops before roads or city development and uses detached terrain,
not loaded overmaps or the live unique-site ledger. Compatible single and batched requests share
plans; custom batches are isolated. Plans are not saved, and each new overmap applies only its
own placements or fragments. This is a generation cutoff, not an
[inspector street-layout observation](game-inspect.md#diagnose-settlement-layout).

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

Both sides independently preserve the same primary crossing. Additional crossings require
usable inland approaches and settlement-suitable land on both sides, not just a dry border
tile. The generator does not generate or edit a neighbor to match a crossing. Use new worlds
to evaluate changes: saved boundaries are not retrofitted.

An ordinary settlement without exterior access is a generation defect. The generator may retain
it and report the failure rather than relocate it or overwrite protected land. This is not the
same as an intentionally disconnected [water-access island town](tune-regional-generation.md#water-access-island-towns).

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

After settlement development and unique-site connections, the
[regional road planner](../../src/overmap/road_network.cpp) weighs shorter physical routes
and new rural frontage against paving cost. Road-accessible homesteads and industrial
sites contribute expected demand; arterial-dependent roadside specials do not. The frontage
sample guides road construction, not special placement. Optional routes avoid settlement
footprints, protected sites, and new bridges or dams. There is no road-count quota.

Ordinary specials with a [rural placement preference](place-a-location-on-the-overmap.md#prefer-rural-frontage)
check rotated entrances against physical frontage. Rural houses favor connected roads,
roadside businesses favor arterial junctions, and industrial sites stay separate from both.
Only compatible frontage placements can use closer spacing. Authored terrain, access, and city
requirements and the ordinary occurrence budget still apply.

### Agricultural districts

The [agricultural pass](../../src/overmap/overmap.cpp) places selected crop, livestock,
orchard, procedural farm, and storage specials instead of rolling independent occurrences.
They still contribute to ordinary density normalization and road demand. Abandoned farms,
rural houses, standalone barns, sugar houses, tree farms, and globally unique sites retain
their existing placement.

The pass reserves each rotated footprint, field parcels, and access together on open land
or compatible forest edges, outside settlements and protected sites. Absolute-coordinate
patches cluster properties on shared frontage; a connected road component is not itself
a district. Even isolated farms need public road access. Private dirt tracks, including
branches to storage, are not public road links. Parcel geometry stays within one overmap;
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
