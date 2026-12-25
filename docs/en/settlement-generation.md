# How settlements and roads generate

The overmap generator plans one road network per settlement. For ordinary settlements,
neighborhoods shape local streets before property placement; they are not separate road
networks. To change the bundled policy, see [map generation tuning](tune-regional-generation.md).
To add a catalog building, see [overmap placement](place-a-location-on-the-overmap.md).

## Generation order and unique-site previews

1. The [overmap generator](../../src/overmap/overmap.cpp#L3398) establishes natural terrain
   and shared border crossing candidates, then selects ordinary settlement centers and
   sizes. It reserves required unique sites before building the intercity backbone.
2. The [road builder](../../src/overmap/road_network.cpp#L326) lays out intercity roads
   and attempts deferred required-site road approaches against the backbone before
   district allocation. It reports a failed approach rather than counting a stub or
   relying on later neighborhood streets to resolve it.
3. The [ordinary settlement pass](../../src/overmap/overmap.cpp#L4392) assigns provisional
   districts around the existing roads. It adds collectors and locals across each
   settlement as a whole, then seeds sewer access at suitable junctions. Ordinary
   property placement begins after these street layouts are built.
4. The [property planner](../../src/overmap/city_development.cpp#L821) reconciles the plan
   against actual frontage before placing properties. Water-access island towns
   develop separately. Optional unique sites follow. The rural pass then adds local
   frontage and places ordinary specials. The generator prunes stale neighborhood and
   road metadata and reports unresolved road access.

Unique-site planning uses two cutoffs in this same pipeline. `settlement_sites` stops after
ordinary settlement selection, before reservations and roads. `before_optional_sites` includes
required sites and ordinary and island development, but not optional uniques or later specials.
The optional planner uses the current overmap's state at that cutoff without modifying it
and generates detached previews for other overmaps. A multi-overmap generation request can
share optional placement decisions when the jobs have the same generation inputs and ordered
conflict set. Each overmap applies only its own placements or fragments, in plan order.
Loaded or explored neighbors never supply preview terrain, and the shared plans are not saved.
Pre-cutoff terrain and occupancy must not depend on the global unique ledger: detached previews
do not consult or update it.
These are generation cutoffs, not the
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

After optional globally unique sites are placed, an overmap may add one dry
[rural collector corridor](../../src/overmap/road_network.cpp#L164). The seed varies which
form is tried first: a cross-country link between arterial stretches, a farm lane into open
fields, a crossroads extending to both sides of an arterial, or a longer dead end with usable
frontage near its tip. A corridor needs several separate building sites away from existing roads.
A connecting road need not shorten a trip, but short loops and frontage already served by another
road are not the goal. The survey uses bounded straight runs, avoids settlement footprints,
occupied sites, incidental junctions, and new water or border crossings, and adds no work to
detached unique-site previews.

Ordinary specials with a [rural placement preference](place-a-location-on-the-overmap.md#prefer-rural-frontage)
try the actual rotated entrances against physically connected frontage. Farms, orchards,
and rural houses share stretches; roadside businesses favor arterial junctions; industrial
sites stay separate from both. A stable spatial preference concentrates these attempts on
selected stretches instead of filling every road. A successful frontage placement allows
closer spacing only for compatible frontage placements. Other sites keep ordinary spacing
and placement rules. All placement remains subject to authored terrain, access, and city
requirements and the ordinary occurrence budget.

## Blocks, reserved pads, and frontage

Ordinary settlements share one development footprint across district allocation, local street
planning, and property placement. Outside small villages, the footprint is a union of two or
three overlapping rectangles. A seed derived from the saved settlement coordinates varies the
proportions, orientation, and placement of broad extensions. The core shrinks to account for
the area added by the extensions. This defines where development is allowed, not where streets
or neighborhoods must go. Where footprints overlap, the closest eligible town owns the tile,
with a stable tie-break. Terrain, existing routes, and protected sites still constrain what
can develop; intercity roads are not clipped to the footprint. Island towns keep their
separate generation rules.

The [shared street planner](../../src/overmap/city_development.cpp#L431) prefers straight links
and aligned junctions. It penalizes short legs and offset returns but still allows bent links
around terrain and protected sites. Links can cross neighborhood boundaries. It builds short
access stubs last where they add frontage, without extending existing dead ends. Each profile's
block preferences describe buildable land between roads, not a road count or a separate street
generator.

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
frontage-first allocation instead.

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
