# Location designer coverage

The [site inventory](../../utilities/map-editor/location-coverage.csv) covers fixed location
designs in Cataclysm: Fault Lines. **All 205 city families and 85 of 120 additional sites**
have a function for the representative brief. Filter on `scope` to separate city families,
other uses within a family and additional sites. Lists within a cell use `|`.

Evaluate a location by its siting, layout, routes, fixtures, activities and required
supplies. Use `physical_brief` when present and `brief` otherwise. Read `location_difficulties`
for the default workflow. When `function` is blank, check `world_template` for a native
layout and `limits_or_blocker` for outstanding physical needs.

The separate `deferred_gameplay` column records encounters, NPCs, faction behavior,
missions and other interactions outside the location review. For example, a nether
incursion needs a physical breach. Invaders and a functioning portal are separate work.
The original `difficulties` and `population_group` columns describe the optional encounter
settings for fixed plans.

The counts measure what the designer can require in a construction plan. Registering
and [checking natural placement](game-inspect.md#check-natural-placement-and-regions)
are separate steps. Native world generation for network joins and variable layouts
is evaluated separately from these fixed plans.

## Coverage by domain

Each arrow compares `675e513` with this expansion. The denominator is the number of
families or additional sites reviewed. The baseline credits only briefs with a matching
operation in one of the original six functions. A home with an office still counts as
a home. It cannot stand in for a bank with upstairs apartments.

| Domain                           |  City families | Additional sites | Other city uses | Distinct functions | Functions needing explicit choices |
| -------------------------------- | -------------: | ---------------: | --------------: | -----------------: | ---------------------------------: |
| Housing and lodging              |   19 → 41 / 41 |       1 → 8 / 11 |               0 |             1 → 26 |                                  2 |
| Commerce and hospitality         |    3 → 54 / 54 |        0 → 0 / 0 |               0 |             2 → 50 |                                  2 |
| Industry and logistics           |    0 → 15 / 15 |        1 → 8 / 8 |               2 |             1 → 23 |                                  0 |
| Agriculture and forestry         |      0 → 3 / 3 |      1 → 12 / 14 |               0 |             1 → 14 |                                  0 |
| Health and research              |    1 → 10 / 10 |       0 → 7 / 10 |               1 |             1 → 17 |                                  1 |
| Civic and recreation             |    0 → 44 / 44 |        0 → 4 / 4 |               0 |             0 → 38 |                                  0 |
| Emergency services and defense   |      0 → 6 / 6 |      0 → 17 / 19 |               0 |             0 → 21 |                                  6 |
| Transport and utilities          |    0 → 19 / 19 |       0 → 9 / 15 |               0 |             0 → 26 |                                  2 |
| Outdoor, abandoned and hazardous |    0 → 13 / 13 |      0 → 20 / 39 |               0 |             0 → 33 |                                  1 |
| Total                            | 23 → 205 / 205 |     3 → 85 / 120 |               3 |            6 → 245 |                                 14 |

The 480 entries in [the city catalog](../../data/json/regional_map_settings.json) group
into 205 families. There are 164 distinct functions among their main briefs. Three families
also need a second use. Automated sorting differs from ordinary warehousing, circuit board
assembly differs from robotics production, and materials labs differ from biomedical labs.
Their extra rows count toward the 167 distinct city functions without adding families.

The additional inventory has 120 site types and 83 distinct fixed functions. Five also
occur in the city inventory (`dwelling`, `mobile_home_park`, `assembly_plant`, `museum`
and `scrapyard`). The occupied lab, lumbermill and scrap yard reuse functions from
other domains. Their physical briefs each ranked first in local discovery. The fence,
gate or palisade must still be specified in the plan. Counting each
function once across both sets gives **245 distinct functions**. Of these, 224 have distinct
sets of required activities. Ten landscapes and eleven habitats use physical site requirements.
Repeated floor plans, sizes and conditions do not add functions.

### Landscapes and habitats

The [landscape functions](../../data/json/location_landscapes.json) cover vacant lots,
natural features and unstaffed structures. The designer checks actual terrain and furniture,
including connected areas and floor levels. A vacant house lot needs open ground throughout.
A commercial lot also needs an exposed pad. Both exclude fixtures and vehicles. An ore vein
needs mineral deposits below the outcrop, even when the underground rock is sealed.
These designs leave ambient populations to the game and add no authored loot.

Some landscapes also constrain placement. A billboard needs an existing road, an island
needs deep water around its perimeter and a dock needs a walkable span from the bank across
the boundary between shore and lake parcels. The inventory records what remains to author,
such as the text of a billboard advertisement.

The [habitat functions](../../data/json/location_habitats.json) require reachable
landmarks. A triffid sprout needs an underground root chamber. A wasp tower needs brood
cells above the radio tower base and a connected approach. These checks still run when
no creatures are requested. Enabling encounters adds the site's existing rules for
inhabitants, including clear spawn positions away from stairs and entrances.

### How to audit the inventory

- Compare the family column of the `city` rows to the distinct `city.catalog` family values.
  The source IDs on `city` and `city use` rows include catalog entries and related outlying variants.
- Cross-check the 419 city building declarations, 254 overmap specials including ten mutable
  definitions, overmap terrain and mapgen. The source column accounts for each special once
  except `world`, which defines the world boundary. Look through mutable pieces for distinct uses
  such as the apiary and greenhouse. Treat access roads, roofs, rotations, joins and repeated
  rooms as parts of their parent sites. Exclude tests, obsolete markers, generic biome tiles and
  individual network segments. Distinct terrain-only uses include the electric garage and the
  chemical laboratory in a basement.
- Check [the effective declarations](data-query.md#discover-location-design-content) for the
  function, including inherited physical needs and any extra stock. Check site requirements
  and approaches for landscapes and habitats. All required activities need
  physical evidence. A related optional activity alone earns no credit. For explicit
  choices, check function authorization, activity, target role and native item flags before
  adding stock. Restricted stock requires a deliberate choice even at moderate difficulty.
- Recheck the brief in the [location designer](../../utilities/map-editor/README.md#develop-a-new-location)
  after changing a purpose. The rank column records where the intended function appeared in
  the local eight-result shortlist. Search order can change as the catalog changes.

## Difficulty and stock

All 224 activity-based functions resolve at moderate difficulty with a reward available
from a required activity. Of these, 210 have normal physical and mandatory stock choices. Twelve need
explicitly authorized stock, including evidence, vault contents, aircraft parts and military
stores. The reactor and stone circle require explicit physical assets. The inventory names
the choices for each function.

| Difficulty  | Activity-based | Landscapes | Habitats | All functions | Tier for required rewards |
| ----------- | -------------: | ---------: | -------: | ------------: | ------------------------- |
| Low         |      177 / 224 |    10 / 10 |  11 / 11 |     198 / 245 | Common                    |
| Moderate    |      224 / 224 |    10 / 10 |  11 / 11 |     245 / 245 | Useful                    |
| High        |       73 / 224 |    10 / 10 |  11 / 11 |      94 / 245 | Specialist                |
| Exceptional |       12 / 224 |    10 / 10 |  11 / 11 |      33 / 245 | Progression               |

Resolving all four difficulties for location design yielded **570 supported combinations out of 980**.
The activity-based functions retained all 486 previously supported combinations,
including all 22 for the original six functions. Their other 410 combinations lack an
eligible reward at that tier. In 21 supported combinations the plan must perform a
suitable optional activity to make the reward possible. For example, high difficulty
at a grocery requires food storage. See `reward_conditions` for the alternatives.

With site encounters enabled, **548 of 980** combinations resolve. The 11 habitats then
require high or exceptional difficulty because lower settings forbid guaranteed hostiles.
The 10 landscapes resolve at every difficulty in both modes.
For these 21 site functions, `reward_conditions` records `none` when the designer
forbids authored loot and `optional` when it allows incidental items. Neither policy
requires a primary reward.

The functions use 197 of 200 activities, up from 28 of 155. They reuse 152 original
activities. Transit needs ticket equipment or a passenger vehicle. Aviation needs a
complete aircraft. Fishing needs a continuous body of water, and foraging needs
harvestable plants. An equipped hunting blind has its own physical requirements.
The habitat functions specify each lair's terrain directly.

## Verification

### Activity-based designs

- The intended function appeared in the shortlist for every supported inventory row
  in the original 224-function review. An independent reviewer also wrote 29 briefs
  without seeing IDs. Of the 26 supported at that time, 22 ranked first and the other
  four ranked within the first four results. The other prompts described an active
  impact crater, an unspecified room and an impossible floating palace. The later
  crater function covers a physical depression with rubble and ash. An impact event
  would require separate behavior.
- Offline trials used scripted design decisions through the editor with real local
  discovery. They exercised spatial options, detailing, registration, furnishing,
  stocking, population, draft reload, compilation and static validation. They checked
  compact examples of the functions below. They did not evaluate an external model's
  creative decisions or complete every feature of the briefs.
- The two-door warehouse went through [native generation](game-inspect.md) at seeds
  11 and 29 and all four rotations of seed 11. The generated-map viewer showed
  the clear route between the crates, shelves and packing bench. The room details
  and furniture arrangements were reviewed separately in the visual editor across
  all orientations, including doorway clearance, screens and working faces.
- Separate location-only trials used the physical briefs for the chemistry laboratory,
  sawmill and scrap yard. Compact examples passed furnishing, stocking, draft reload,
  compilation and static validation at moderate difficulty. All three included their
  primary reward and emitted no monster placements. These trials covered the working
  spaces. They did not verify the original facilities' complete perimeters or grounds.

| Domain         | Functions exercised at moderate difficulty   |
| -------------- | -------------------------------------------- |
| Housing        | `dwelling`                                   |
| Commerce       | `grocery`, `bank`                            |
| Industry       | `warehouse`                                  |
| Rural          | `chicken_coop`                               |
| Health         | `outpatient_clinic`, `diagnostic_laboratory` |
| Civic          | `school`                                     |
| Defense        | `fire_station`, `police_station`             |
| Infrastructure | `power_plant`, `railway_station`             |
| Outdoors       | `derelict_house`, `campground`               |

The bank and police trials explicitly selected vault contents and evidence. A low
grocery and a high clinic brought the total to **16 compiled trials across 14 functions**.
The remaining activity-based functions were checked at the contract and discovery levels.

### Landscape and habitat designs

The intended function ranked first in the local eight-result shortlist for all 21
newly supported sites. This check used the recorded inventory briefs, separate from
the earlier blind review. [Explicit construction](../../utilities/map-editor/README.md#explicit-construction)
trials checked one plan per function at moderate difficulty for landscapes and high
difficulty for habitats. All 21 passed stocking, final construction, compilation and
static registration checks. The trials used authored plans. They establish that the
editor can validate and export those designs. They do not measure automatic model
selection, natural placement or later creature behavior. A separate location-only pass
stocked and compiled all 21 plans at moderate difficulty without additional monster placements.
The moderate wasp tower passed five native samples across two seeds and four orientations.
The viewer showed a clear approach to the ground ladder and its matching landing on the
brood floor.

The vacant residential plot and wasp tower were recognizable in an independent review
of unlabeled generated maps. Review also exposed a missing route to an upper nest.
Habitat access checks now start at ground access or exposed ground edges. Encounter
placement also excludes stair landings. The vacant plot, wasp tower, shore dock and roadside billboard each passed
five native samples across two seeds and four orientations. Separate searches found
the tower, dock and billboard at seed 11 and confirmed the billboard's road frontage.
The placement checks use temporary copies of game data.

### Native world layouts

The [world plan catalog](../../utilities/map-editor/README.md#world-plans) covers
20 of the 35 additional briefs outside fixed construction. They include two health
sites, one defense site, five transport and utility sites and twelve outdoor sites.
Each of their inventory briefs returned the intended layout first in the local world
catalog. This ranking uses names and purposes. These layouts have no fixed function
or difficulty credit. Native spawns remain in the underlying layouts. Replaying 19
captures of the terrain and variable layouts without spawn observations passed the
physical checks. Replacing the passage terrain with ordinary floor in each colony and
pit sample failed the route check.

- **Networks.** A rail crossing with extended road approaches passed the through-route
  checks in four orientations and placed naturally at seed 12345. This draft supplies
  rail approaches. The wider world may provide only a stub. Subway stations and a dam
  passed internal connection checks in four orientations. A bridge passed at 0°, 90°
  and 270° on that seed. Vehicles blocked the three-square approach at 180°.
  Seed 11457 passed the bridge checks in all four orientations.
- **Terrain layouts.** Eleven native variants passed their physical
  checks on one forced sample each. Examples include an aircraft carrier with 194
  segments and a wyrm mine with a petrified eye on the pedestal. The full descent
  through a naturally placed mine remains unchecked. The browser
  and native inspector placed the mine at different coordinates on the same seed.
  A natural search found the existing submerged cargo ship at seed 12345. The kraken lair has no
  submerged chamber, the alien ship has no flight controls, and a river wreck may
  lack a shoreline. The inventory records the remaining checks for each site.
- **Variable layouts.** Native captures demonstrated a continuous 119-piece stream,
  a slime pit with offset slopes, and branching galleries reachable from a lab and
  both ant colony entrances. A size-one anthill had 35 connected underground pieces,
  four branches and eight paired slope squares in all four orientations at seed 12345.
  In a fresh browser world on this seed, a character descended through a naturally
  placed anthill into a four-way gallery and returned to the same surface square.
  A separate search found the new size-one colony draft at seed 12345 as well.
  A forced land site under a lake can fail the passage check.

## Remaining physical gaps

The editor covers **105 of 120 additional sites** through 85 fixed designs and 20 world
templates. To find the other 15, filter the [inventory](../../utilities/map-editor/location-coverage.csv)
for `scope` equal to `additional` and both `function` and `world_template` blank. Use
`physical_brief` to start each design. Thirteen have native overmap specials to study.
The rift and hellmouth are terrain generators that read neighboring tiles.

The stages below are proposed work. The totals are targets if every site in that stage
passes review. They count additional sites once each, independently of the 205 city families.

| Stage | Work                          | Sites | Cumulative target |
| ----- | ----------------------------- | ----: | ----------------: |
| 1     | Extend a cabin and two mines  |     3 |         108 / 120 |
| 2     | Connect multilevel facilities |     6 |         114 / 120 |
| 3     | Join underground terrain      |     2 |         116 / 120 |
| 4     | Assemble large compounds      |     4 |         120 / 120 |

Keep the scope physical. Include the spaces, fixtures, access restrictions, supplies
and rewards that make the location recognizable. Leave encounters, NPCs, faction behavior,
missions and scripted interactions in `deferred_gameplay`. Existing native behavior can
remain in a sample. Its activation or the presence of particular occupants does not
determine whether the design passes.

### Stage 1. Extend a cabin and two mines

Start with **Strange Cabin** to prove the editor can require a destination below an
ordinary building. Then reuse the [mine layouts](../../data/json/overmap/overmap_special/mine.json)
for both mine variants. Share the loading area, shaft, rail spur and underground
connections. Make the final gallery a separate design choice.

| Site          | What to build and verify                                                                                                                                                         |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Strange Cabin | Fit a concealed descent into a boarded cabin. Trace the route to a barred cellar with paired braziers and a ritual table. Leave the mission item out of the design requirements. |
| Amigara mine  | Connect the loading area and lower galleries to a recognizable fault face at level −4. Verify that the fault can be approached from the shaft.                                   |
| Spiral mine   | Reach a spiral chamber at level −4 from the same mine infrastructure. Check both clockwise and counterclockwise layouts for a continuous route.                                  |

Extend the [world layout checks](../../utilities/map-editor/server/world_design.py)
to trace a route between named features. The existing stair check can confirm one
return connection even when the destination is cut off. As a negative check, disconnect
the final gallery in a temporary sample while leaving the earlier stairs intact.
The design should fail and identify the missing connection.

### Stage 2. Connect multilevel facilities

The [fixed designer](../../utilities/map-editor/server/design.py) allows five floors
and a 5 × 5 grid of overmap tiles per floor. Use [world plans](../../utilities/map-editor/README.md#world-plans)
to assemble larger stacks from independently editable sections. Carry each section's
origin, occupied levels and connection points into the assembled preview. Reuse the
destination checks from stage 1 for the entire stack.

Distinguish a walkable route, a route through a locked door, an elevator link, a
one-way drop and a deliberately sealed boundary. Check both ends of offset stairs.
Record the physical landings of a disabled elevator separately from walkable access.

| Site                                  | What to build and verify                                                                                                                                                                           |
| ------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Missile Silo                          | Keep the central shaft open across floors. Trace catwalks and secure stairs to the control room at −5 without crossing the void.                                                                   |
| Lighthouse Island                     | Preserve the island shore, basement, keeper's radio and stair tower through the roof at +6. Give the glazed lantern room a recognizable lens or beacon fixture. The native room has old machinery. |
| Hazardous Waste Sarcophagus           | Preserve the sealed perimeter, controlled gates and lower waste chamber. Match the surface elevator to its landing at −2 across the skipped level. Check for unintended openings.                  |
| Physics microlab (`physics_microlab`) | Connect the subway entrance at −2, checkpoint and elevator landings to the deep research floors. Verify the nether-glass isolation chamber at −10 and the approach outside the glass.              |
| Strangle Temple                       | Link the pedestal entrance, switch rooms, flood chambers and sanctuary at −5. Check offset landings and movable-wall boundaries. Leave puzzle execution for a later pass.                          |
| Hub 01 (`hub_01`)                     | Coordinate the surface intercom and tower with secure access, housing, laboratories and machine floors spanning +6 to −7. Inspect each section and the links between them.                         |

### Stage 3. Join underground terrain

Use the existing [rift and hellmouth generators](../../src/mapgen/mapgen_functions.cpp)
in a small world plan that includes their neighbors. A single isolated terrain sample
cannot demonstrate a join. Start with a straight run, then exercise a bend, a junction
and an edge against ordinary rock. Rotate the arrangement of neighbors while preserving
the native terrain's orientation rules.

| Site      | What to build and verify                                                                                                                                     |
| --------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Rift      | Follow the lava across shared edges. Check rocky margins and transitions to adjoining passages. A disconnected lava patch should fail.                       |
| Hellmouth | Join the surrounding lava channels to a rift while retaining the central rock platform, altar geometry and downward slope. Verify the descent remains clear. |

### Stage 4. Assemble large compounds

Start with **Ranch Camp**. Use a site plan to reserve property boundaries, roads,
districts and shared entrances. Assign each building a footprint and connection points,
then use the existing designer for rooms, furnishings and stock. Revise a building
independently and recheck the shared paths and neighboring boundaries after assembly.
Reuse the vertical checks from stage 2 and the edge checks from stage 3.

| Site                              | Native footprint in overmap tiles | What to build and verify                                                                                                                                           |
| --------------------------------- | --------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Ranch Camp (`ranch_camp`)         | 9 × 9                             | Connect a gated palisade, shared housing, fields, barns and silo. Check both the route from the gate and access to the upper silo levels.                          |
| Evacuation center (`evac_center`) | 15 × 15                           | Connect sleeping quarters, aid station, trading counter and stores inside the fence. Trace public access and supply deliveries separately.                         |
| Isherwood Farms                   | 30 × 30                           | Link several holdings by road. Include farmhouses, crops, dairy, stables and silos. Verify access between farms as well as inside each holding.                    |
| Necropolis                        | 9 × 9 on four levels              | Join residential and industrial districts to roads, utility tunnels, sewers and subway access. Inspect each network at the district boundaries and between floors. |

Isherwood alone spans 518,400 ground squares at 24 × 24 squares per overmap tile.
Keep the overall plan at overmap scale and load detailed sections for editing and
inspection. Check a revision that moves a building entrance and confirm the affected
road or path is revalidated before accepting it.

### How to close a gap

1. Trace the native ID from `source_ids` with `python3 scripts/data_query.py location trace ID`.
   Record the distinguishing features, access conditions and placement constraints.
   Reuse existing activities, native generators and editor checks where they fit.
2. Give an independent author the physical brief. Confirm local discovery selects an
   appropriate function or world plan. Exercise a meaningful layout change, reload
   the draft and compile it. A copy of an existing special alone earns no design credit.
3. Inspect the [generated floors and connections](game-inspect.md#generate-inspect-and-export)
   in isolated data. Check relevant seeds, orientations, approaches and return routes.
   Verify natural placement separately when placement matters. Preserve unique site
   identities and keep evaluation drafts out of the production catalog.
4. Request a [blind recognition review](add-a-building-layout.md#review-blind-recognition)
   from someone who has not seen the brief or labels. Revise unclear spaces. Record
   what was actually verified, including any inaccessible or unobserved sections.
5. Update the inventory's function or world template, difficulty support where applicable,
   shortlist rank and physical limitations. Recount the supported sites and update this
   page. Keep deferred gameplay tracked separately.
