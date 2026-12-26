# How settlements and roads generate

The overmap generator plans one road network per settlement. For ordinary settlements,
neighborhoods shape local streets before property placement; they are not separate road
networks. To change the bundled policy, see [map generation tuning](tune-regional-generation.md).
To add a catalog building, see [overmap placement](place-a-location-on-the-overmap.md).

## Generation order and unique-site previews

1. The [overmap generator](../../src/overmap/overmap.cpp) establishes natural terrain
   and shared border crossing candidates, then selects ordinary settlement centers and
   sizes. It resolves and reserves globally unique sites before development. Required
   sites have priority and can retry using their fallback terrain; optional sites keep
   their authored occurrence rolls. City constraints use the selected settlement centers.
2. The [road builder](../../src/overmap/road_network.cpp) routes the primary arterial
   crossings and settlement approaches around reserved footprints, then tries to
   connect surface site approaches to the backbone before allocating districts.
3. The ordinary settlement pass estimates one occurrence allowance per migrated special
   or interchangeable group, assigns provisional districts around the existing roads,
   and reserves suitable properties before subdivision. It adds collectors and locals
   across each settlement as a whole, then seeds sewer access at suitable junctions.
4. The [property planner](../../src/overmap/city_development.cpp) reconciles the plan
   against actual frontage before placing properties. Water-access island towns
   develop separately. Remaining site connections, including underground access,
   can use the infrastructure built by these passes. The generator then connects
   secondary crossings as collectors without changing trunk or settlement selection.
   Regional road passes evaluate intersettlement shortcuts, rural access, and other
   connections before ordinary special placement. Reservations protect unique-site
   footprints through terrain cleanup. The generator reports unresolved road access.

Settlement placements spend migrated allowances first. Independently eligible variants share
what remains; they do not roll another allowance. Independent distance checks use local
settlements and any neighboring settlements already previewed by world generation. A
minimum-distance-only constraint does not require a settlement to exist.

All unique sites use the same `settlement_sites` preview stage, which stops before roads
or city development. The planner uses detached terrain and does not consult loaded
overmaps or the live unique-site ledger. Single and batched requests share compact plans
for the same world seed, dimension, generation configuration, and ordered conflict set.
Custom generation batches are isolated. Plans are discarded when the world or game data
changes and are not saved. Each new overmap applies only its own placements or fragments.
This is a generation cutoff, not one of the
[inspector's street-layout observations](game-inspect.md#diagnose-settlement-layout).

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

Both sides independently preserve the same primary crossing. Additional crossings
depend on how much settlement-suitable land is accessible on **both** sides, not just
whether there is a dry tile at the boundary. The planner uses deterministic terrain
samples and 24-OMT inland approaches. Crossings are at least 25 OMTs apart, and a
boundary without a viable approach has no crossing. Unique-site previews reserve the
approaches without constructing roads. The generator doesn't generate or edit a
neighbor to match a crossing. Use new worlds to evaluate this planner; it doesn't
retrofit boundaries of saved overmaps.

An ordinary settlement without exterior access is a generation defect. The generator may retain
it and report the failure rather than relocate it or overwrite protected land. This is not the
same as an intentionally disconnected [water-access island town](tune-regional-generation.md#water-access-island-towns).

## Local streetscapes

Local road mapgen retains the 16-tile carriageway and four roadside tiles on each side.
On straight streets it reads the neighborhood of the adjoining land separately for each
side. Profiles weight plain sidewalks, grass verges, and paved shoulders; arterial frontage
leans toward pavement. The outer two tiles remain clear sidewalk on treated sides. Site
frontage can differ across a street without changing its roadway or adjacent mapgen.

Each block face gets one world-seeded choice based on its prevailing frontage, between
junctions, corners, or dead ends. A sustained change of neighborhood can split a face;
isolated properties do not. Similar sides usually share a treatment. Long through roads and
runs that continue across an overmap boundary keep their ordinary shoulders. Sidewalks join
neighborhood transitions and remain full-width at urban corners and junctions. Roadside fixtures
are sparse and restricted to open field frontage without a placed special, away from the
ends of the tile. They are placed only after checking for existing vehicles. Rural roads
normally keep their legacy shoulders; frontage at tagged roadside businesses and rural
houses can gain a short sidewalk. Where a property declares an
[opening](place-a-location-on-the-overmap.md#declare-designed-access-openings), the adjoining road
extends the approach through its four roadside tiles to the existing pavement, keeping the
sidewalk continuous and the opening clear of furnishings. It does not cut new paths into
intersections or across deep corners. Undeclared frontage retains its existing behavior.
Mapgen reads only overmap data and does not need to generate adjoining local maps.

## Rural roads and properties

After settlement development and unique-site connections, the
[regional road planner](../../src/overmap/road_network.cpp) first looks for shortcuts between
nearby settlements using settlement size and physical travel distance. It then samples
disjoint 3×3 rural lots at four-tile intervals, using the expected normalized placement
counts of road-accessible homesteads and industrial sites. Arterial-dependent roadside
specials don't add collector demand. A lot less than seven OMTs from the existing
network is already served. Other lots can justify destination access or through roads;
each lot earns frontage benefit only once. The sample guides roads, not where ordinary
specials must place or how many can place.

The final pass considers dead ends, through roads, and disconnected components. It
allows for possible exterior travel between shared exits before crediting a shortcut.
Travel demand and rural benefit use nearby settlement influence within 56 OMTs, with an
expected-density correction near the edges instead of reading adjacent overmaps.
Optional construction avoids settlement footprints, protected sites, and new bridges
or dams. A route must earn more benefit than the number of tiles it paves; seeded
acceptance becomes more likely as that ratio grows. There is no road-count quota.

Ordinary specials with a [rural placement preference](place-a-location-on-the-overmap.md#prefer-rural-frontage)
try the actual rotated entrances against physically connected frontage. Farms, orchards,
and rural houses share stretches; roadside businesses favor arterial junctions; industrial
sites stay separate from both. A stable spatial preference concentrates these attempts on
selected stretches instead of filling every road. A successful frontage placement allows
closer spacing only for compatible frontage placements. Other sites keep ordinary spacing
and placement rules. All placement remains subject to authored terrain, access, and city
requirements and the ordinary occurrence budget.

## Blocks, reserved pads, and frontage

In a regional settlement recipe, a district's `profiles` can be a list of profile IDs for
uniform ordering, or an object such as `{ "lower_income": 25, "middle_income": 70,
"upper_income": 5 }` for weighted ordering. Weights are positive integers; they influence which
eligible profile is tried first, not its land budget. Both the provisional and frontage-first
allocators try alternatives without replacement and skip profiles already selected for that
settlement. A candidate must still meet the existing frontage, footprint, and area requirements.

Settlement properties use the family's `urban_weight` when the actual settlement size exceeds 10
and its `weight` otherwise. Preferred infill, general infill, and early large-property anchors
each count the family once if at least one variant meets that pool's role, form, preference, size,
and other candidate filters. After drawing a family, the generator selects one of the pool's
variants uniformly and attempts placement with the existing footprint and access checks.
Family weights control candidate frequency, not occupied area or guaranteed placement counts.
Catalog role overrides affect settlement property selection without changing terrain land use.
The `transit_mixed` form marks subway-integrated properties. Town centers and high-density
residential districts exclude it from both early anchors and ordinary infill, leaving it
available to dense commercial and urban mixed-use cores.

Ordinary settlements share one development footprint across district allocation, local street
planning, and property placement. Outside small villages, the footprint is a union of two or
three overlapping rectangles. A seed derived from the saved settlement coordinates varies the
proportions, orientation, and placement of broad extensions. The core shrinks to account for
the area added by the extensions. This defines where development is allowed, not where streets
or neighborhoods must go. Where footprints overlap, the closest eligible town owns the tile,
with a stable tie-break. Terrain, existing routes, and protected sites still constrain what
can develop; intercity roads are not clipped to the footprint. Island towns keep their
separate generation rules.

Fringe parcels can extend one property deep from the nominal footprint, never from an
earlier fringe parcel. Existing connected frontage takes priority. A new access road is
limited to the district profile's maximum block depth. The parcel and any new road are
charged to the same district budget: moving part of that budget outside the footprint
releases the same amount of uncommitted peripheral or rear land inside it. A failed
reservation releases the land without spending an occurrence. Successful parcels keep
their settlement ownership and use the same special placement logic as independent sites.

The [shared street planner](../../src/overmap/city_development.cpp#L430) prefers straight links
and aligned junctions. It penalizes short legs and offset returns but still allows bent links
around terrain and protected sites. Only frontage in provisional districts justifies new local
blocks, loops, and access stubs. A shortcut between streets serving different districts or
connecting to the existing backbone can cross unallocated land if it saves enough road distance.
Only the original roads can provide infill frontage on unallocated land. A property facing
planned frontage can still use rear land under the existing large-property rules.
The planner builds short access stubs last, without extending existing dead ends. Each
profile's block preferences describe buildable land between roads, not a road count or a separate
street generator.

Block dimensions and junction spacing serve different purposes. The ordinary block planner
checks for at least four physical road steps between a newly introduced junction and other
junctions before committing the road change. Planned streets reject incidental connections
to neighboring roads that would add unplanned links. These checks do not govern backbone
junctions, island layouts, or later authored connections.

A provisional district may protect a road-facing pad if an eligible rotated large-site footprint
can use it. The pad keeps streets out and gets the first early placement attempt; it does not
guarantee a site. Infill reconciles provisional districts with real frontage and legal fits,
releases unusable claims, and tries eligible properties without rebuilding the street network.
Island towns and ordinary settlements with no surviving provisional district use a
frontage-first allocation instead. An ordinary town with no provisional claims skips street
subdivision and uses its existing roads, including the short access laid before district
planning when a backbone route was unavailable.

## Local road corners

[Road mapgen](../../src/mapgen/mapgen_functions.cpp#L462) uses square corners within settlement
bounds, using the same footprint as the ordinary street planner. Both exits carry 16 squares of
pavement and four squares of sidewalk on either side.
Adjoining roads meet those curbs without flaring into the sidewalk. Rural curves remain diagonal.
This affects newly generated local maps, not terrain already saved at map-square scale.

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
