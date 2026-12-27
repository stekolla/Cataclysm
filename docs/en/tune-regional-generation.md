# Tune the map generation baseline

The `default` definition in [map generation settings](../../data/json/regional_map_settings.json)
is the shared baseline for overmap and local map generation. There is no regional profile
selection. See [the settings loader](../../src/regional_settings.cpp) for required fields.

Keep world-scale forest, lake, and city selection separate from how those tiles are drawn.
Check weights and valid alternatives rather than treating a weighted field as a percentage.
`terrain_and_furniture` resolves existing placeholders such as `t_region_groundcover` to
weighted terrain or furniture across the generated world. For a distinct site, use
[overmap placement](place-a-location-on-the-overmap.md). For climate changes, see
[weather and world conditions](change-weather-and-world-conditions.md).

Load the data and compare newly generated overmaps with the same seed and options. Check
more than one seed for a distribution change, and inspect transitions to affected local terrain.

## Settlement catalog, profiles, and recipes

Ordinary settlements and [water-access island towns](#water-access-island-towns) share the
following bundled settings:

- `city.catalog` defines variant eligibility and family membership. `city.families` sets
  relative candidate frequency, not the mix of functions in a district. Preferred infill,
  general infill, and anchor pools each count an eligible family's weight once, then draw
  uniformly among its eligible variants. `urban_weight` replaces `weight` at actual
  settlement sizes above ten. See
  [overmap placement](place-a-location-on-the-overmap.md#add-a-building-to-the-settlement-catalog)
  for catalog metadata and fit requirements.
- `city.profiles` control the attempted property mix and street preferences. `block_depth`
  is the preferred depth between streets; `block_length` describes the preferred span
  along a block. Both ranges count buildable overmap tiles between roads, not road
  steps between junctions. Deeper or longer blocks generally leave more land for
  development; there is no separate street density target. Residential income profiles
  describe development patterns, not residents, loot, decay, or density by themselves.
  A role's `preferred_chance` is the chance to try its preferred pool first, not a target
  share of placed buildings. If none of those candidates fit, placement tries the full
  eligible role pool. Check coverage by role, footprint, and both weight modes; compare
  single-tile infill separately from larger characteristic lots.
  Town center and high-density residential profiles exclude the subway-integrated
  `transit_mixed` form from both anchors and infill.
- `city.recipes` control which districts a settlement attempts and their provisional land
  budgets. Ordinary settlements budget from developable land before laying local streets,
  then reconcile with actual frontage. Island towns and the ordinary fallback budget from
  built frontage. Shares are not guarantees of final assigned area or building counts.
  A district's `profiles` can be a list for uniform ordering or an object mapping profile
  IDs to positive integer weights. These weights order attempts, not land budgets. Both
  allocators try alternatives without replacement and skip profiles already used in the
  settlement.

Road class affects frontage preference but does not replace fit and eligibility checks.
See [how settlements and roads generate](settlement-generation.md) for the pipeline and
[settlement layout inspection](game-inspect.md#diagnose-settlement-layout) to compare a change.

## Water-access island towns

The `isolated_city` setting is for intentionally road-disconnected island towns, not for
ordinary towns that fail to connect to the intercity network. The
[island-town generator](../../src/overmap/overmap.cpp#L4378) creates and shapes an island in a
lake after ordinary development. It uses the shared city size roll with island-specific limits
and overrides. It keeps its own street layout and reuses the frontage and property planner
for streetside development. The default policy requires a shore marina when its size
conditions apply and may add an airport on larger islands.

Keep these island towns out of intercity road repair. Their lack of a mainland road is
intentional; a stranded ordinary town is a different case.
