# Potential future changes

These are ideas for discussion, not planned work.

## Per-world seeds for world generation

Give each world its own seed instead of using the game-wide random number generator for world
generation. Let players enter a seed when creating a world or leave it blank to generate one
automatically. Save the seed with the world and use it when generating new areas after a reload.

The first implementation guarantees identical initial overmap terrain at the same coordinates
across browser and Linux builds given the same seed, dimension, generator version, mods and load
order, and world settings. Exploration order, save and reload, and unrelated gameplay random draws
must leave that result unchanged. Local map generation and terrain changes during play are
outside this guarantee.

### Overmap generation

Plan roads, rivers, and unique locations from the world seed before placing terrain. Each overmap
can compute the part of the plan it needs on demand, even when its neighbors have yet to generate.
Use a separate random stream derived from the world seed, dimension, and overmap coordinates for
local terrain choices.

- **Roads.** Use the dimension and the coordinates of both adjacent overmaps to identify their
  shared border. A regional road plan decides which cities should connect and assigns crossings to
  that border. Both overmaps use the same crossings and route roads to their local destinations.
- **Rivers.** Use a regional drainage plan to determine where rivers start, join, and end. The
  plan specifies the position, width, and flow direction of each shared crossing so both overmaps
  can continue the same river.

Plan drainage and base terrain first, then reserve sites for required specials. Plan cities
and regional roads around those reservations. Evaluate optional specials against the resulting
layout. Specials can add local access roads to the planned network while preserving shared
crossings.

#### Globally unique locations

Keep `GLOBALLY_UNIQUE` scoped per dimension. Use the same reservation planner for scenario and
mission placement requests. Reserve a site in advance for any later scripted placement that
affects the initial overmap terrain guarantee.

Derive an ordered list of candidate sites and rotations from the world seed, dimension, and
special ID. When a special defines `absolute_spawn_loc`, search only that overmap for its
placement tile and rotation. For other specials, start at a fixed generation anchor, such as
the dimension's origin. Search the anchor overmap first, then its eight neighbors, then
successive square rings. Within a ring, rank overmaps by a stable hash of the world seed,
dimension, special ID, and overmap coordinates. Break hash ties by coordinates. The anchor and
search limit are independent of the player's starting position and route.

For specials without a fixed overmap, make one seeded placement roll per eligible overmap using
the existing `occurrences` chance. Evaluate those rolls in the fixed search order. Use the first
overmap that passes its roll and has a valid site. If a roll passes but no site fits, continue
the search. A fixed-overmap special gets one placement attempt in its assigned overmap.

This preserves how placement chances accumulate across eligible overmaps in the planning order.
Discovery still depends on the player's route through the world because the site is chosen
before exploration.

Use a shared default search radius measured in rings. Allow individual specials to override it
when they need uncommon terrain, such as a lake large enough for an aircraft carrier. To tune
the default, sample world seeds and record placement rates, the ring where each special lands,
and discovery rates along representative routes. Compare those results with the current
generator after the same number of overmaps have generated. Use the results to distinguish a
radius that rarely finds suitable terrain from a search order that puts sites far from common
routes. Measure first-overmap planning time with an empty cache and count terrain previews before
choosing the default and overrides. Include seeds with heavily overlapping search areas.

Check each candidate against the planned terrain, city requirements, and existing reservations.
Resolve required specials before optional ones. Within each group, resolve fixed-overmap
specials first and break ties by special ID. Reserve the full rotated footprint, configured
spacing, and any required access corridor. Assign the placement to one overmap and make its
reservation available to any neighbor it overlaps.

A special is required when a scenario, mission, or progression path depends on it. Give each
required special an explicit, bounded deterministic fallback that can reserve or prepare
suitable terrain. If no legal fallback fits, report the failure before saving the affected
overmap. If the search ends without a placement for an optional special, omit it.

#### On-demand terrain previews

Evaluate the seeded placement roll before inspecting an overmap's terrain. For an overmap that
passes, start with cheap checks against the city, road, and river plans. When a candidate needs
tile-level checks, build a temporary terrain preview from the same plans and local seed that
full generation will use. Check the entire footprint, including any tiles in neighboring
overmaps. Cache previews for reuse across specials and stop searching once a site is accepted.
An unsuccessful search can reach the configured radius. Full overmaps and local maps can
still generate as players reach them.

#### Finding reservations for an overmap

Index each special's possible footprint by dimension. Start with the bounds of its fixed
overmap or search radius, then expand them to cover the full reservation across all allowed
rotations. Include any areas reachable by a required fallback. Query the index for specials
that could overlap the requested overmap. For each match, evaluate the seeded rolls for the
placement overmaps close enough to reach it. If all those rolls fail, skip the special for
this request as long as no fixed placement attempt or required fallback could still reach it.

Resolve each remaining special in its full fixed search order. An earlier valid site can
place it outside the requested overmap. When evaluating a candidate footprint, use the same
index to find higher-priority specials that could claim any part of it. Resolve their
placements first, following further dependencies toward higher priority. If a reservation
conflicts with the candidate, continue the search. Cache the results so later requests can
reuse them. Broadly overlapping search areas can still require resolving many specials.

Before saving an overmap, finish resolving every reservation that could overlap it and apply
the intersecting footprints.

#### Progression under advanced world settings

Every supported combination of world settings and scenario should provide a valid start and
keep the scenario's required objectives and supported mission chains completable. World settings
can change which sites are used and how common optional encounters are. The guarantee covers
dependencies on world generation, including actors, items, and access to objectives. It leaves
the consequences of events during play to the existing game rules.

- **City Size and City Spacing.** Normal world creation offers City Size 4–12 and
  City Spacing 2–5. Regions that honored the former City Size 1 or 2 could not produce
  cities large enough for Last Flight's airport, which needs size 8. The Hazardous Waste
  Sarcophagus needs size 6. Mission placement still applies both requirements. Within the
  narrower ranges, starts and missions can still run out of eligible sites in a bounded
  search.
- **Overmap specials.** Spacing is fixed at six tiles and density is configurable from
  0.5× to 2×. Density scales ordinary placement attempts, subject to authored minimum
  attempts. Each attempt still needs a valid site. A fixed overmap limits the search area,
  and no bundled special currently declares the planner's required fallback.
- **Region settings.** Regions can change terrain eligibility and filter out special
  definitions.
- **Local spawn and difficulty settings.** Static NPC placement is enabled for all worlds.
  Starting NPCs set to Never still removes the shelter companion and their opening mission.
  The global item and vehicle rates range from 0.5× to 2×, monster and animal density from
  0.5× to 3×, and spawn delay from 0 to 90 days. Per-category loot and experimental action
  rates are debug settings. Even within normal ranges, each required objective needs an
  explicit check of the actors, items, or encounters it depends on.

Declare progression dependencies with the scenario and mission definitions, including scripted
targets. Each dependency should specify acceptable starts or destinations, the allowed search
range relative to the relevant origin, and any required access, actors, items, or encounters.
Resolve those declarations through the same seeded planner for globally unique and ordinary
specials, without changing their existing uniqueness rules. Use actual step origins, such as
the quest giver or the preceding site, when a mission depends on a nearby destination.

Try normal placements first. If settings or seeded rolls leave no eligible site, use an
authored alternative that satisfies the objective, or reserve a dedicated fallback with the
terrain and connections it needs. For example, a rural airstrip could satisfy Last Flight
if it supplies both the mission's destination and a usable source of fuel. Required
reservations take priority over optional density and spacing rules. Keep required footprints
and access routes conflict-free, including across overmap borders. Resolve shared dependencies
in a stable order and plan the required sites before road routing and before any affected
overmap is saved. Later mission assignment should use the reserved target.

Mark quest actors and other required mapgen content explicitly. Apply spawn settings to
optional content and preserve declared dependencies through purpose-built placement or a
supported alternate objective. If a setting or region explicitly excludes both the
dependency and its alternatives, reject that scenario and settings combination during
world setup and explain which dependency cannot be supplied. Before offering a mission,
verify that its required target and prerequisites can be supplied, including those of
mandatory follow-ups. An unresolved dependency must surface before the player commits to
the scenario or accepts the mission.

Use Last Flight, the Sarcophagus follow-up, and a quest that needs a static NPC as the first
progression fixtures. Cover the combined ends of the supported ranges and a region that
filters a required special. Exercise zero spawn rates for relevant item categories separately
as a debug case. Verify that each supported case starts or assigns the mission successfully
and can meet its objective through the normal game entry points,
including reaching the destination and finding the required content. Check that unsupported
cases fail before commitment with a specific reason. Compare required reservations across
exploration orders, save and reload, and Linux and Chromium builds.

#### First prototype

Use a grid with shared road and river crossings, a required fixed-overmap special that needs its
fallback, and a competing optional special. Verify that the required reservation is in place
before road routing and that the optional special evaluates the finished road plan.

Run the same fixture in browser and Linux builds. Generate the grid in opposite orders and
repeat with a save and reload partway through generation. Compare reservations and terrain at every
coordinate. Check that road and river crossings agree at shared borders, each placed unique
appears once at the same site and rotation, and a fixed-overmap special stays within its assigned
overmap. Include a case with no valid candidate to verify optional omission and required fallback.
Generate a later-ring overmap first to check that overlapping reservations are resolved before
its terrain is saved. Include a higher-priority special whose search area reaches a candidate
site but lies outside the requested overmap. Record the time and preview count for the first
request with an empty cache.
