# Design and review local Dusk tiles

Use this guide for regular map art in **Cataclysm: Fault Lines**. See the
[implementation record](#stage-2-implementation) and [remaining work](#remaining-work).
Start with the [Dusk style guide](change-the-bundled-tileset.md#dusk-style-guide)
and its [size, container and facing examples](change-the-bundled-tileset.md#local-items-and-furniture).

## Decide what the player needs to recognize

1. Make the next action clear. Prioritize a blocked path, an open entrance, a hazard,
   harvest availability and the direction of a level change. Check the actual game state.
   A broken log wall still blocks movement. Leave the break visibly obstructed.
2. Establish the object family, purpose and usable side through silhouette and proportion.
   Enlarge the working end of a tool before enlarging the whole tool.
3. Show material and condition through construction. A damaged object should still look
   like the intact object. Keep its viewpoint, light, outline and fastening points.
4. Allow players to learn less important varieties. A berry can differ in cluster shape
   and hue. Let inspection reveal the contents of otherwise identical containers.
   Preserve intentional concealment even when a different drawing would be easy to make.

## Reuse material and spatial cues

Use the [shared parts](../../scripts/dusk_local/materials.py) on transparent 32 × 32
foregrounds. Start with `image, pen = foreground()`. Draw the footprint first, then the
body, material details and hardware. Supply inclusive pixel coordinates. The material
roles are the lit edge, top, front face and seam. Use `panel` with a lower split for
more visible top surface. See the [proposal batch](../../scripts/dusk_local/salvage_review.py)
for examples that compose these same parts into intact, open and fragmented objects.

- **Timber and masonry.** Use upright sawn boards for wood, horizontal rounded courses
  for logs and moderate front shading for logs and stone. Expose end grain only at a
  corner or termination. Keep splinters aligned with intact courses. Use irregular
  shoulders for stone, regular joints for brick and broad, lightly speckled concrete.
- **Openings and boundaries.** Keep the original glass reflections. Carry barrier height
  through mesh, bars and gates. Preserve the frame and show where an open panel went.
  Keep low and high barriers distinct. Build sandbag barriers from the same rounded
  sacks with different course counts.
- **Canvas.** Drape fabric between supports. Roll up the entrance with visible straps.
  Turn the fabric at an angled seam with one staked tie inside the corner tile. Use
  `canvas_corner` with the directions of the two connected runs. Check all four turns.
- **Ground and plants.** Let underlying terrain show through. Use modest background
  variation, quiet interiors and connected, stepped transitions at shores and depth
  changes. Distinguish plants by leaf silhouette, branch structure and cluster position.
  Retain the tree and remove its fruit after harvesting.
- **Continuous terrain.** Use irregular edges between distinct materials. Feather
  closely related vegetation where it meets. Keep the center and texture of each cell legible.
  Draw a shared perimeter around excavations and a second bank at changes in depth.
  Keep discrete objects separate and preserve the identity of hazards and covers.
  Check a solitary tile, narrow trench, bend, wide basin and nested drop at game scale.
- **Elevation.** Keep full-width stair treads in both directions and retain arrows.
  Use framed hatches on decks, exposed ladders at edges and natural openings in earth
  when placement supports that distinction. Treat grouped slopes as weathered banks.
  Add broken contours to larger patches. Inspect a single cell, both four-cell runs
  and a square. Confirm renderer support before relying on grouped markers or overhangs.

## Run a batch review

Use the [Dusk prerequisites](change-the-bundled-tileset.md#rebuild-the-local-map).
Run from the repository root. The first command refreshes the existing coverage report.
The second compares Exercise 19 with installed art and groups local registrations.
The third selects another approved batch. Exercises 19 through 23 have built-in sheets.

```sh
python3 -B scripts/dusk_local/coverage.py
python3 -B scripts/dusk_local/review.py --coverage out/dusk-review/coverage.csv
python3 -B scripts/dusk_local/review.py --exercise 23 --out out/controls-review
```

Open `out/dusk-local-review/index.html` offline. Built-in sheets compare the installed
foreground with the same drawing function used by the generator, so the two sides
should match after installation. Use `--atlas` with an older pack for a before view.
Keep unapproved experiments in a separate proposal directory. The page embeds the artwork and has
no install action. The CSV groups direct and explicitly reused IDs by category and
drawing configuration, including variants and states. Different atlas indices stay
separate. Inspect the member list before applying a shared change. A shared registration
may hide a material difference or protect a secret.

For a custom sheet, pass up to 26 direct atlas IDs. Order the blind samples first.
Supply one complete 32 × 32 PNG composite per ID with `--proposals DIRECTORY`, named
after the ID. Omit that option for a current-art inventory. For example, use this
layout to compare a run, separated objects and a nearby character.

```sh
python3 -B scripts/dusk_local/review.py f_crate_c f_crate_o f_chest \
    --ground t_floor --layout 'AABBC/..@../A.B.C' --out out/storage-review
```

Letters correspond to IDs in order. A dot leaves bare ground, `@` places the character
and `~` draws shallow water. Use `--atlas` for a packed candidate directory and
`--variant` for a zero-based frame selection. The preview samples base layers.
It does not simulate neighbor selection, visibility, weighted probabilities or gameplay.
Use explicit assembled previews for connected variants and check them in game.

For repeat reviews, pass `--baseline` with the previous output's `fingerprints.json`.
The Exceptions view lists added, removed and changed sample pairs. Fingerprints cover
the selected current and proposed pixels, excluding scene placement and other variants.
The page flags empty, edge-touching, opaque and identical proposals for visual review.
Intentional reuse or connected edges can be correct. No flag constitutes approval.

## Limit manual review to consequential choices

- **Routine work.** Inspect the full comparison internally, then show one assembled
  example of each established family and list affected IDs.
- **Representative review.** Choose six to eight blind examples across related families.
  Include a routine example, easily confused neighbors and consequential states.
  Record first guesses before revealing labels. Check native size, grayscale, loose
  items, alternate backgrounds and repeated runs. Include both sides of a transition.
- **Exploration.** Show alternatives only for ambiguous actions, missed identities or
  new conventions. Expand the sample if the same rule fails in several places.

Ask for one decision on the batch before installing changes. After approval, update the
[editable source and atlas](change-the-bundled-tileset.md#find-the-editable-source)
together, follow [Dusk validation](dusk-validation.md), then check the packed result
at gameplay scale. Reopen any discrepancy between the approved preview and the game.

## Stage 2 implementation

Stage 1 covered object size, tools, containers, materials, furniture and appliance facing
in Exercises 1–6. Stage 2 applies those decisions to the environment. Compared with
the previous pack, 496 existing local IDs changed in art or registration, including
shared backgrounds and aliases. Four margin overlays were added. The overmap reuses
14 changed note icons. Both packs retain all prior IDs. Frame renumbering accounts for
many more lines of configuration changes.

| Exercise | Decisions carried into the game                                                                                                                                                        |
| -------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 7        | Quiet grass, dead grass, mud, carpet and concrete. Vary natural base colors slightly and break up the grass edge on dirt.                                                              |
| 8        | Distinguish grass heights and fern shapes. Use an asymmetric shrub with visible branches and a low spread of leaves.                                                                   |
| 9        | Keep the recognizable canopy when picked. Use a distinct juniper silhouette and grouped nuts.                                                                                          |
| 10       | Vary berries by cluster placement and hue, flowers by petal shape and stems. Preserve picked plants.                                                                                   |
| 11       | Model mounds with raised shoulders and pits with recessed edges. Use stronger angular planes for boulders. Retain boards and visible hazards.                                          |
| 12       | Vary ripples, use stepped shorelines and soften shallow to deep boundaries. Keep the center dark enough to read depth.                                                                 |
| 13       | Mount the traffic signal on a tall pole. Give the bench a visible seat and back. Weight reflectors one in five on straight horizontal guardrails.                                      |
| 14       | Increase fence heights, distinguish timber and mesh gates and move open panels clear of the path. Closed and locked chain gates share art.                                             |
| 15       | Keep frames around open doors and windows. Show displaced panels, broken edges, boards and bars separately.                                                                            |
| 16       | Keep full-width treads, including descending stairs. Pair arrows with ladder rails or hatch depth. Connect slope contours across neighboring cells.                                    |
| 17       | Preserve glass. Separate upright plank walls from horizontal logs, use moderate face shadows and show log ends at turns and terminations. Keep damage obstructive.                     |
| 18       | Use draped fabric, staked corners and rolled entrances on both tent sizes. Connect sandbags by height. Retain distinct lean-tos, fire rings, camp seating and groundsheets.            |
| 19       | Keep container hardware when open. Separate loose rubble, ash, wreckage and floating salvage through fragments and contact shadows.                                                    |
| 20       | Distinguish forge and kiln materials, loaded kilns and working smokers. Keep the earlier open brazier design.                                                                          |
| 21       | Use one rounded rim for single and elongated tubs and a built-in surround for rectangular groups. Anchor fittings at one end. Separate pumps, water treatment and storage by hardware. |
| 22       | Identify panel types, battery capacity, chargers and lights by footprint and hardware. Preserve on, off and unspecified power states where defined.                                    |
| 23       | Keep reader faces and damage visible. Use a wound drum and red handwheel without a hook for the mechanical winch. Distinguish levers, pulleys, payment terminals and fuel pumps.       |
| 24       | Check the combined designs in a home, workshop, checkpoint, service station, lakeside camp and hillside. This was a composition review, with no new tile family.                       |

### Source and verification

The [local generator](../../scripts/dusk_local/generate.py) builds the named source before
packing. Edit [landscapes](../../scripts/dusk_local/nature/) and
[tree canopies](../../scripts/dusk_local/everyday/wilds/generate.mjs) for natural surfaces.
[Structures](../../scripts/dusk_local/structures/), [camps](../../scripts/dusk_local/camps/)
and [fixtures](../../scripts/dusk_local/fixtures.py) register the other batches.
Use the [shared orientation order](../../scripts/dusk_local/connections.py) when
drawing cardinal connections. The bits for south, east, west and north are 1, 2, 4 and 8.
The six canvas wall and flap definitions share the furniture WALL group so open and
closed flaps join neighboring fabric. Terrain walls are evaluated separately.

### Share artwork across runtime states

The [local packer](../../scripts/dusk_local/composition.py) matches related views from
[structures and furniture](../../scripts/dusk_local/built_variants.py) and
[vegetation, vehicle parts and equipment](../../scripts/dusk_local/visual_variants.py).
Group frames only when they share a form. Match each connection, facing and equipment
layer separately. Keep an independent frame when the detail layer would replace more
pixels than the base supplies. The generator writes `composition.csv` beside the
candidate `packed/` directory. It lists the rendering path and base of each registered
foreground. Inspect the independent variants when adding a new family.

A sheet's `sprite_layers` lists triples of base index, destination index and local
palette number. Indices use the ordinary global sprite numbering. A base can come
from that sheet or an earlier sheet's exports. Bases must be independent. An empty
palette preserves the base colors. Other palettes pair source and replacement RGB
values for opaque pixels. Transparent detail pixels inherit the painted base, opaque
magenta cuts a hole and other detail pixels replace the base including alpha. The
packer keeps a standalone sprite if this representation cannot preserve the pixels.

The [SDL compositor](../../src/sdl/sprite_layers.h) assembles each stable variant
once while loading the tileset, before atlas deduplication, effects and lighting.
The atlas caches the result in the normal sprite slot. Changing state selects a
different cached frame. Keep visible contents, vehicle tint and other live overlays
on their existing draw paths. Keep world position out of shared recipes.

Use the [offline resolver](../../scripts/sprite_layers.py) before reading packed
pixels for previews or exports. The generator checks every reconstructed sheet
against the original RGBA data. Run the [Dusk checks](dusk-validation.md) and
compare identical browser fixtures at two zooms. Measure startup and warm input
latency separately. The lifecycle trace records loader work under `tileset.compose`.

### Natural surfaces and remembered edges

The [ground material definitions](../../scripts/dusk_local/ground_materials.py)
assign 18 materials to terrain, including the ground under plants, mounds and
deposits. Add new IDs to the matching material. Check the harvested, moving
and underground variants. An explicit underground ID takes precedence over
the surface ID. The underground downward slope uses stone instead of dirt.

Choose a family for its edge rules and surface defaults. Override individual
neighbors in `edges` for the fallback masks. Use `soft` between live grass, dead grass and moss,
`fleck` for soil grains on vegetation beside dirt and `cut` for crisp contacts.
Keep the live and dead grass colors close. Let straw identify dry patches.
Give a new material the next contiguous drawing order starting at zero and
run the [local generator](change-the-bundled-tileset.md#rebuild-the-local-map).

The [contour sampler](../../src/sdl/ground_surface.h) uses absolute map coordinates.
At each corner it combines the contributions from cells of the same material.
On 32-pixel tiles, the B1 treatment uses a corner radius (`reach`) of 11 for
grass, ordinary soil and water. The edge meanders by up to about five pixels
along a straight run. Use 6 for mud away from water. Keep the looser bank
at the waterline, including contacts with mud. Pits and slopes take precedence
and limit the radius to 3. Check single-cell islands, narrow channels and
diagonal contacts with the grid hidden.

Use five hex colors in `tones` for shadow, shade, base, lit surface and light.
An optional sixth color gives occasional accents. The [renderer](../../src/cata_tiles.cpp)
chooses discrete tones for patches of ground and places small clusters in open
areas. In `CLUSTERS`, digits select tones starting at zero, dots leave the surface
visible and slashes separate rows. Keep clusters within 16 × 8 pixels. Give grass
short blades, straw bent stalks, dirt small stones, mud wet reflections, sand broken
ridges and harder surfaces angular marks. Preserve existing silhouettes and leave
quiet areas around them. Full tree canopies use a bottom-center ground patch.

Keep natural water colors close across depths. Mark the deeper material with
`deep` for a narrow submerged edge. Use broken glints along a bank and align
ripples horizontally. Match the [animated and fallback frames](../../scripts/dusk_local/nature/water.mjs)
to the same palette. Keep the surface color identical between still and moving
water of the same depth. The renderer keeps the animated marks and draws the
connected fallback shoreline only when dynamic composition is unavailable.

Set `reach` to zero for the [shared mask path](../../scripts/dusk_local/transitions.py),
used by golf turf and pools. Masks also handle unsupported sprite layouts and
builds without the dynamic atlas. White mask pixels take the adjacent material
color before lighting. Literal colors preserve details. Drawing order controls
overlapping masks. Families in `ISOLATED_FAMILIES` only join within their group,
so pool depths meet without a natural shoreline on the constructed rim.

The browser keeps composed ground in up to four 1024×1024 RGBA pages (16 MiB
of texture pixels). The least recently used location yields its slot when full.
Changing the known neighbors, sprite or lighting effect invalidates that result.
The permanent atlas never stores a sprite per map position.

Check a swamp, coast, river bend and clearing at two zoom levels. Walk away
and back. Inspect three-way contacts and narrow banks across the edge of sight.
Remembered contours use saved terrain IDs with normal memory lighting. Unknown
cells supply no material. Change a hidden bank and verify it updates only after
it becomes visible again. Terrain preview overrides keep their normal art.

[Open pit art](../../scripts/dusk_local/excavations.py) uses the same four direction
bits for connected sides. Shallow pits join shallow and deep pits. Deep pits join
only deep pits, so the deeper side owns the drop. Where both sides connect, a
visible diagonal outside that depth adds an inside corner. Corner bits run southeast,
northeast, northwest and southwest. Use varied floors in large interiors. Leave
spiked, glass, covered and corpse-filled variants independent. Preserve terrain IDs,
passability, trap behavior and concealment.

Rebuild local art first, then regenerate the overmap notes and their index together.
Run the [atlas checks](dusk-validation.md) and refresh both browser packages.
For this pass, the 74 fixture and control foregrounds matched their packed frames.
In the browser, check a tent with an open flap, long and rectangular tubs, a grassy
dirt patch, a two-depth pond, a slope run and roadside fixtures. Repeat with sight
obstructed. Inspect rotated runs and equipment states at native scale. A successful
coverage check establishes registration, not player recognition.

## Audit Stage 1 and 2 coverage

After rebuilding the pack, run both commands from the repository root with the
[Dusk prerequisites](change-the-bundled-tileset.md#rebuild-the-local-map).

```sh
python3 -B scripts/dusk_local/coverage.py
python3 -B scripts/dusk_local/completeness.py
```

Open `out/dusk-review/local/index.html` for the review queue and links to four-view
sheets. Use `inventory.csv` to trace a game ID to its artwork and find other IDs
with matching pixels. Use `manual.csv` for flagged cases. To compare another build,
pass its matching `--atlas` and `--coverage` paths and a separate `--out` directory
to the [audit](../../scripts/dusk_local/completeness.py).

The inventory covers item, furniture and terrain registrations. The audit compares
foreground, background and connected states. It checks every weighted choice of a
directional fixture for four nonempty, distinct views. Inherited art counts. Update
`FACING` when adding a fixture with a working face, `DISTINCT` for families whose
visible differences matter and `QUESTIONS` for decisions needing player judgment.
These checks cannot tell whether a drawing reads correctly or faces the right aisle.
Preserve shared packaging and concealed states.

### Compose appliance states and wall finishes

The Phase 3–4 registration audit covered 503 furniture IDs and 757 terrain IDs.
Furniture has 103 four-view, 17 connected and 377 static registrations, including
reused art. The six exempt IDs cover invisible or regional placeholders. The
terrain inventory includes 99 connected registrations. Use the manual review
queue to find cases where those registrations leave a visible decision open.

- **Appliances.** The glass refrigerator and freezer share cabinet geometry.
  The front and the side or rear views have their own placements for glass,
  hardware and power indicators. Keep each real power state and the approved
  south, west, north and east order. Compose the parts during generation and
  keep static art for fixtures with a single useful appearance. Leave loot in
  the existing item draw and retain its visibility rules. See the
  [appliance component guide](../../scripts/dusk_local/appliance-components.md).
- **Connected walls.** Keep the connection mask independent of the finish.
  [Wall finishes](../../scripts/dusk_local/finishes.py) apply exact colors to
  shared material roles, then add existing concrete, metal or rust details.
  The renderer still chooses the wall's shape from the game connection group.
  Check a run with mixed paints and a window, a turn and the end of the run.
  Keep connected art for walls, fences, benches and other runs whose outline
  follows their neighbors.
- **Damage.** The [timber drawings](../../scripts/dusk_local/structures/drawing.mjs)
  reuse the existing wood and log connection shapes for chipped and broken
  walls. Each shape puts its construction over the dirt underlay. The
  foreground clips the existing damage marks to that silhouette. A weighted
  choice moves the marks a few pixels without moving the join. The original
  horizontal log damage remains one of the choices. Wattle keeps its existing
  damage art.

Reuse an existing weighted variant only within the same connection shape and
visible state. A horizontal mirror can vary symmetric surface detail while
keeping the same edges. Compare the join pixels and leave directional controls,
labels, hinges and lighting in their authored positions. For a long run, start
with a sparse variant such as the existing guardrail reflector.

### Place visible items on furniture

Define a shared profile in [item surfaces](../../scripts/dusk_local/item_surfaces.py)
for furniture with the same usable space. Profiles cover counters,
tables, desks, benches, beds, sofas, stools, patient couches, chairs, shelves,
glazed cases, glass appliances and open safes. For each south, west, north and east view, give the center coordinates,
full sprite size, item capacity and bottom clipping line in 32-pixel coordinates.
An empty view retains the standard item overlay. Set the maximum volume in mL
to preserve a recognizable overlay for large objects.

The renderer uses the facing chosen for the furniture. It checks field and
container visibility before selecting the top visible items. Items share a
surface without adding height to each other. The front lip clips the sprites.
Only one item fits at 24 pixels, up to two at 32 and up to three at 48 or more.
Smaller views retain the ordinary overlay. Additional visible items keep the stack
cue. These positions are illustrative and create no inventory slots. Remembered
furniture never supplies an item placement.

Check the same setup at two zoom levels. Include an empty surface, a single
item, an overflowing stack and a large tool on a seat. Test open and sealed
storage, a rear view with no usable area, and a shelf behind an occluder.

### Check the room as well as the sprite

- Keep wall connections intact when changing a finish. Check corners, ends and
  straight runs beside a window. Compare white paint with ordinary plaster and
  concrete in direct light. Check open frames as well as closed doors.
- Keep the south drawing and its variants when adding west, north and east views.
  Explicit directional art takes priority over furniture connection groups.
  Connected art such as sofas and tubs still uses neighboring segments.
- Test an isolated fixture, a narrow kitchen, a freestanding island and a chair at
  a work surface. Check both ends of each run. The renderer prefers a visible open
  approach with a wall behind it. A window provides weaker backing and a doorway
  can provide access. Chairs prefer work surfaces. Ties resolve south, west, north,
  then east. Facing is inferred for display and can change with visibility.
- Review blocked corners in context. When neither aisle reaches the front, changing
  the drawing cannot create access. Check the placement before changing the rule.

### Apply the same checks across families

- Compare loose objects with a hand tool on the same floor. Keep jewelry smaller
  than a pistol and distinguish an empty case from a live round by its open rim.
  Preserve the highlight on the edge of a dark object. Check opaque pixels as well
  as the overall bounds since a contact shadow can survive a failed drawing.
- Use [the shared variant selector](../../scripts/dusk_local/visual_variants.py)
  for a common setting with a different gem, a uniform container with a different
  label, or a plant with and without produce. Verify exact reconstruction during
  packing. Keep the footprint and support structure of a plant after harvest.
- Place [stations](../../scripts/dusk_local/station_views.py) against each wall
  and compare controls, feed openings and service panels. Give freestanding
  terminals the room floor underneath. Connected benches keep their joins.
- Inspect [court markings and ground details](../../scripts/dusk_local/site_details.py)
  in runs. Keep wax distinct from waxed hardwood. Check firing slits on end pieces,
  corners and painted walls. Carry the same material through turns and preserve
  the open path through a [steel gate](../../scripts/dusk_local/construction_materials.py).
- Author a side-facing creature looking east. The map renderer mirrors that
  drawing for west. Use silhouette cues for related species, bodies and drone
  payloads. Keep medical emblems white on green.
- Inspect a vehicle in working, open and damaged states. Keep the frame around a
  [shattered pane](../../scripts/dusk_local/vehicle_art.mjs). Distinguish a buried
  hazard only when the game displays it. Join smoke, fog and spills across their
  shared edges and animate interior wisps without moving the boundary.
- Regenerate overmap item notes after local item changes. Compare multi-cell sites
  in four orientations, at reduced zoom and above ground. Use the
  [overmap review process](change-the-bundled-tileset.md#rebuild-the-overmap)
  to check the assembled footprints and record reviewed changes.

## Remaining work

- **Context.** The review queue includes intentional reuse. Recheck furniture
  access in tight rooms, hidden contents, connected bedding and specialty racks
  in generated locations. Tubs assume rectangular footprints. Mixed sandbag
  heights terminate separately.
- **Elevation.** Slopes keep a marker on each cell so partial visibility
  preserves direction. Separate outdoor, natural and deck ladder drawings
  still need reliable placement context.
- **Landscape.** Check seasonal plants, tree canopies, banks and night lighting
  in more generated locations. Check moving fog against mixed visibility and
  adjacent clouds of different types.
- **Recognition.** Inventory and pixel checks cover the atlas mechanically.
  Use blind recognition for unfamiliar silhouettes or ambiguous states. Keep
  proven artwork when a family already reads clearly at gameplay zoom.
