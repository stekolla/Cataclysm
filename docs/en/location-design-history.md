# Autonomous location design history and experiment results

This is the decision record for the Cataclysm: Fault Lines location designer through
`994e066f` and the subsequent spatial editing, blind judgment and architectural drawing experiments. Start here
before proposing another experiment. For current behavior and commands, see the
[map editor guide](../../utilities/map-editor/README.md#generate-or-redevelop-a-location).

## Decisions to carry forward

The goal is a complete, believable location that rewards play and stands up to comparison
with good authored game content. The agent must do this autonomously at reasonable cost.
A valid plan, a detailed explanation, a more varied outline or a larger fixture count can
each coexist with a poor design.

| Proposal                                                      | Decision and evidence                                                                                                                                                                                                         | What would change the decision                                                                                                                   |
| ------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| Generate more independent candidates and rank them            | Set aside. Independent full-scale studies already used different strategies and precedents. Repeated from-scratch drawings still converged on conventional solutions. The later six-drawings-per-brief proposal was declined. | Identify a different source of spatial structure and demonstrate that it yields materially different viable layouts before paying for selection. |
| Specify more rooms, capacities and relationships up front     | Keep functional requirements. Defer commitments that predetermine the drawing. The [whole-site comparison](#whole-site-drawings-before-the-program) favored starting from the brief overall.                                  | Show a specific requirement that cannot be preserved through annotation or validation.                                                           |
| Add a spatial workbench, more edit tools or more review turns | Retired as a general quality strategy. The [workbench](#independent-studies-and-the-reverted-workbench) cost more and the [interactive edits](#interactive-spatial-editing) produced no clear wins.                           | Identify a concrete decision that the model already makes well but cannot execute, and show that the proposed operation preserves it.            |
| Add another descriptive handoff before furnishing             | No default extra pass. Sketches, prose, abstract footprints and unrestricted object concepts have all been tried. Translation can lose the useful relationships.                                                              | Trace a particular loss from intent to installed cells and show that the new representation prevents it.                                         |
| Show more references                                          | Keep discovery and native previews. Distinguish looking at a plan, transferring furniture and inheriting architecture. All have different evidence.                                                                           | State exactly what geometry survives into the editable plan. See [precedent use](#what-precedent-based-design-has-already-meant).                |
| Grade designs by density, circulation or visible detail       | Use these observations to diagnose a specific problem. A working bay needs space, a living room needs relationships, and a shelf can obstruct a perceived path despite diagonal movement.                                     | Evaluate the actual use and visual result in context. A universal target would miss these differences.                                           |
| Raise limits to improve completion                            | Preserve checkpoints, bounded recovery and usage accounting. Some successful runs consumed multiple allowances.                                                                                                               | Establish which productive work was interrupted and where the extra calls went. Report fresh and resumed results separately.                     |

These are decisions about the observed failure modes. They do not require permanently
removing tools that serve editing, validation or old drafts.

## Design commitments from the project

- The model owns creative and gameplay decisions. Deterministic code handles geometry,
  placement mechanics, compilation and checks. Keep
  [Plan and Construction](../../utilities/map-editor/server/construction.py) authoritative.
  Activities, requirements and assets remain discoverable from existing game definitions.
  Avoid another parallel catalog that needs synchronization.
- **Believability at game scale.** Learn what a real home, business or workshop contains
  and how it operates. Compress it for play. A credible supporting use might occupy one
  wall, a recess or a shared work area. Turning every use into a room inflates the site.
- **The player sees a place before inspecting its inventory.** Ordinary locations can
  recur hundreds of times. Structure, grouped fixtures, equipment and the grounds should
  communicate the purpose with loose items hidden. Stock and population still matter for
  gameplay. A bespoke incident belongs where the brief asks for one.
- **Judge the surrounding site too.** A neighboring lake belongs off the owned footprint
  unless the design deliberately includes water. Streets, setback variants, rotations,
  pedestrian and vehicle approaches must make sense together. Current default street
  frontage is north, with explicit exceptions. A parking lot on the east needs a credible
  approach from the actual road. An east-facing lot alone says nothing about road access.
  Dense and suburban variants can share an OMT family with different frontage setbacks.
- **Conventions are evidence.** A one-cell bed may be legal while reading poorly as an
  ordinary bed. Common single and double footprints are two cells and two by two.
  Wall-backed fixtures, chairs facing their surfaces, usable working sides, cardinal
  gaps, coherent flooring, connected walls and operable doors affect what a player reads.
  Closets, cleaning, drainage and service equipment were examples of supporting uses,
  never an exhaustive checklist for every building.

## How to read the evidence

The chronology follows commits and surviving run records. The decisions above also
incorporate the project owner's feedback. Qualitative observations below are review
judgments unless a blind result is identified. The numbers describe these runs only.
Prompts, tools, budgets, seeds and sometimes the briefs changed. Historical completion
means the draft reached its then-current ready state. It does not establish architectural
merit, natural placement, vehicle maneuverability or successful playtesting.

The main five briefs were a lakeside home adapted for visiting grandchildren, a rural
equipment repair shed without guaranteed road access, downtown and suburban hardware
stores, and a two-OMT propagation nursery with sheltered growing, outdoor hardening,
maintenance and loading. The paired stores tested whether setting changed the design.
The nursery repeatedly exposed scale, cost and interrupted-work problems.

The later three briefs were an older duplex with comparable households, different
renovation histories and a shared yard, a narrow downtown grocery sharing street access
between shoppers and deliveries, and a two-OMT family practice expanded from a converted
house with off-street parking. Earlier house, grocery and clinic runs used different briefs.

## From construction to autonomous development

### Foundations and recovery

- `98f668a7` established shell-first design and validation. `06ace528` through
  `867098ba` added explicit architectural construction, furnishings, access, population,
  multi-OMT and multi-level work, and scoped revisions. Existing-shell redevelopment
  predates the current autonomous workflow.
- `d3e8cd53` through `607d33f6` established data-driven design, catalog classification
  and activity contracts. `3093cc87` added autonomous design and `d8d92f68` native
  visual review. `6b869d71` revised orchestration and review. Recovery, progressive
  discovery, bounded context, batched work and targeted corrections addressed practical
  execution problems.
- The early nursery draft ended at 53 calls and 380,808 reported tokens. Several
  directories point to that same draft. A fresh nursery completed in 28 calls, 171,117
  tokens and 239 seconds. Later experiments could still stall. One nursery stopped in
  storytelling at 392,646 tokens because the next call needed a 16,124-token reservation.
  Others stopped with unresolved design findings. Those are different failure modes.

At the recorded revision, construction development defaults to 72 calls, 400,000 tokens
and 900 seconds per allowance. Resume starts a fresh allowance while retaining accepted
work. See [job state and limits](../../utilities/map-editor/server/generation.py).
Count total work across resumes and include rejected proposals. A shorter stage list
alone has proved a poor predictor of cost.

### Site, assets and construction conventions

`2ad4c74a` introduced competing concepts, real-world use and history, spatial review and
play-oriented comparisons. The house, grocery and clinic studies still produced sparse
boxes and rationalized large open areas. `3bec84b0` made overmap context, frontage,
neighbor assumptions and placement profiles explicit. This followed a lakefront design
that painted the neighboring lake on the site. Later clinic parking prompted renewed
concern about vehicle access. Verify the connection across tile seams and the placement
assumptions before claiming that concern is resolved.

`b1f9d6d0` brought authored arrangements into autonomous design. Reviews of nested mapgens
and existing OMTs supplied reusable multi-cell objects and work groups. The nursery gained
recognizable wash, potting and growing stations. The repair shed could group equipment
around work. A small move of a carton could also satisfy a proposed improvement while
leaving an oversized receiving lane. Better local assemblies did not reliably determine
how much building or yard those activities warranted.

`053d1db5` followed the broader review of structure, materials, parking, openings and
supporting activities. The historical static census covered 3,214 grids of at least
24 by 24 out of 3,217 definitions, including 545 larger grids. These were definitions,
not unique buildings or fully generated samples. In 27 saved workshop plans, 25 had a
wide opening and 16 used bare terrain or a frame for at least one. An open gap could
pass a route check without representing a closable garage. The review traced gates,
posts, controls and working sides into game mechanics. For current implementation see
[structures](../../utilities/map-editor/server/structures.py),
[building details](../../utilities/map-editor/server/building_details.py) and
[parking](../../utilities/map-editor/server/parking.py).

### Independent studies and the reverted workbench

`208ed84c` separated full-scale architectural development and review from detailed
furnishing. `da5ce779` went further. Two independent calls received different strategies
and relevant precedents, shared uses and equipment, and no view of one another's drawing.
They could assign multiple uses to a space. The reviewer could inspect actual layouts
before expensive detailing. The [pattern catalog](../../utilities/map-editor/server/architectural_patterns.json)
and [precedent reader](../../utilities/map-editor/server/precedents.py) supplied authored
relationships, tradeoffs, floor areas and empty rectangles. The results still tended
toward conservative organizations with generous halls, bays or paved areas.

A subsequent **reverted** workbench tried to remove detailed decisions through equipment
fit trials, attached blocks, shared walls, insets, cuts and relative placement. The
first batch had four failed drafts. The completed second batch used **222 calls and
2,323,088 tokens**, against **158 and 1,736,315** for the five completed precedent
comparators. These totals exclude failed drafts on both sides. The earlier nursery
comparator was itself a replacement after a budget stop. The workbench nursery used
62 calls and 800,403 tokens across allowances.

The repair shed gained a side pocket but lost a convincing shutter and apron. The home
gained a useful entrance but a commercial-looking parking stall dominated the approach.
The nursery linked benches and doors while much of its land went to paving. The owner
rejected the tradeoff and requested the revert. There is no production workbench commit
to restore. This trial already tested the idea that automating smaller spatial decisions
would free the model to make better large ones.

### Whole-site drawings before the program

The off-workflow `whole-site-probe` produced four ground-floor drawings per brief, two
from the brief and two with a prior functional program. The recorded blind first choices
were the program version for the house and the brief-only version for the other four.
The brief-only sets used 21,546 tokens across ten drawings, the program sets 59,504.
The nursery favored a stronger relationship between glasshouse, beds and loading.
The preferred downtown store still had suburban side gaps. Drawings could contain
placement errors and lacked the rest of development.

`08a2293a` moved the whole-site sketch ahead of the program. The owner explicitly
retained structured mechanisms. The five complete composition-first drafts consumed
206 calls and 2,130,880 tokens. Some went through expensive subsequent rework. This
supported giving the drawing an earlier role while leaving open how to preserve it
through construction.

### Revision after the first valid result

`d4b98303` distinguished blockers, one bounded significant improvement and limitations.
It protected the validated original and capture, restricted the edit region and retained
the original on a tie or regression. This matters for both cost and avoiding damage
to successful work.

Across five drafts the first valid checkpoints totaled 110 calls and 1,113,628 tokens.
Finals totaled 130 calls and 1,261,667 tokens, including comparisons and unsuccessful
edits. Four originals survived unchanged. The nursery moved a planter and added a
spilled start, a small difference at site scale. The shed and nursery resumed following
a checkpoint serialization error. Preserving valid work was useful. The observed
marginal visual gain gives little reason to expand routine revision.

## Furnishing, representation and precedent experiments

### Fixed shells and room editing

`69bc0503` added authored room examples and spacing evidence. Reviews had found
isolated furniture, weak palettes, diagonal pinches and fixtures unsupported by walls.
The editor could describe more of those conditions. The same concern remained about
what belonged in the room and how much of an initial idea survived placement.

Two distinct studies reused five saved architectural shells within each study.
The first compared keeping or replacing trial furniture, starting empty, and designing
the whole setting on paper before installing it into the empty shell. The later workspace
prototype tested direct edits, moving groups and rendered feedback. These are furnishing
costs aggregated over five sites. Upper-floor views of the same run count once.

| Study and arm                                  | Calls | Reported tokens |
| ---------------------------------------------- | ----: | --------------: |
| Furnishing trials A, trial furniture available |    23 |         248,892 |
| B, start empty                                 |    17 |         181,968 |
| C, sketch then install                         |    26 |         261,357 |
| Workspace A, original pass                     |    24 |         277,545 |
| B, direct edits                                |    30 |         351,178 |
| C, direct edits and group moves                |    28 |         336,629 |
| D, edit previews available                     |    36 |         430,707 |
| E, empty shell with grid feedback              |    25 |         295,623 |

The empty start saved calls in the first study. More elaborate handoffs and edit
opportunities carried real cost. These studies supplied no consistent quality case
for making another pass mandatory. The workspace prototype survives locally as a
patch. It was separate from the earlier architectural workbench. A further round on
settings and design intentions (`site-setting1-*`) raised a maintenance concern about
keeping standalone descriptive data aligned with the existing definitions. Prefer
relationships discoverable from the game's content and actual generated examples.

### Six experiments and the 40-OMT review

The `six` study used a couple's bedroom, children's room, hardware sales floor, repair
bay, propagation room and family room. It recorded 156 independent calls and 207,358
reported tokens, including judging. It used static previews before native nested
resolution. The six parts shared baselines.

1. **Direct.** Repeat each room with identical instructions, real furniture choices and
   a fixed envelope. Observe what the model supplies without planning or critique.
2. **Format.** Compare rectangle lists, character grids, rendered or schematic inputs,
   relative groups and a combination of schematic input and grouped output.
3. **References.** Supply one or three whole authored sites as pictures or grids.
   This tests inference from examples, with no geometry automatically transferred.
4. **Blind comparison.** Reverse image order and repeat each judgment, including
   authored rooms with deliberately displaced fixtures as controls.
5. **Adaptation.** On five authored sites, preserve the furnished starting state and
   request edits, or clear editable furniture and start fresh. Both arms inherit the
   same terrain, walls and infrastructure.
6. **Translation.** Invent ordinary objects freely, then translate that idea into
   available assets. For example, benches stood in for machinery. Only the hardware
   case retained the exact ordered list of piece rectangles. Different rectangles
   alone cannot tell us whether a useful relationship survived.

The anonymous judge saw images without the brief. The following counts come from
matching the randomized key to both responses for each pair. A win requires the
same design in both orders. Each row covers only the named comparison.

| First design           | Second design                     | First wins | Second wins | Split |
| ---------------------- | --------------------------------- | ---------: | ----------: | ----: |
| Authored crop          | Displaced fixtures                |          6 |           0 |     0 |
| Direct                 | Schematic plus groups             |          2 |           2 |     2 |
| Direct                 | One reference picture             |          1 |           4 |     1 |
| Direct                 | Free concept translated to assets |          5 |           0 |     1 |
| Original authored site | Fresh furnishing                  |          2 |           2 |     1 |
| Adapt furnished site   | Fresh furnishing                  |          3 |           1 |     1 |

Adaptation won for the cabin and both hardware stores. Fresh furnishing won for the
greenhouse. The garage split. This is direct evidence for retaining useful arrangements
when the architecture fits. It says little about finding a suitable building autonomously
or converting its structure. The controls also show that recognition of local defects
had already been demonstrated before the later whole-site judgment study.

The accompanying 40-site review found productive repetition at several scales. The
library contrasted individual positions, long stacks and shared tables. The bakery
counter shaped the space on both sides. In the warehouse, piles left a handling area
between stock and doors. Static previews sometimes hid the very equipment being judged.
Treat apparently empty nested sections as unresolved until generated.

### Engine-backed examples and visual audit

`86c97e88` added content-only engine previews of OMTs and nested mapgens without
initializing a game. `01549c61` added item visibility and vehicle condition support.
The [engine adapter](../../utilities/map-editor/server/engine_preview.py) and
[generated room library](../../utilities/map-editor/server/generated_rooms.py)
addressed missing information in static examples. A sampled result still represents
one realization. Before attributing a difference to design, check seed, placement
probability, visibility and renderer coverage.

Two five-shell passes (`native-rooms` and `native-rooms-open`) ran from furnishing
through review. Five and four drafts respectively reached ready. The latter nursery
failed review over its interrupted pickup. **None of 44 saved furnishing submissions
across these passes contained a nonempty `borrow` request.** Seeing a relevant room
and reusing its cells are separate events. This count cannot detect visual imitation.

The subsequent `visual-four` experiment held architecture fixed across five sites.
The runs went through native capture and stopped before subjective review. The audit
compared editor markers, furniture alone, and an estimate of exposed item sprites.
The estimate omitted vehicles and did not simulate full visibility.

| Design handoff                                 | Calls | Reported tokens | Observed result                                                                                  |
| ---------------------------------------------- | ----: | --------------: | ------------------------------------------------------------------------------------------------ |
| A, compose room directly                       |    54 |         557,272 | Baseline with generated examples available                                                       |
| B, describe complete settings first            |    64 |         552,042 | Strong service and stock areas in the downtown shop                                              |
| C, explicitly adapt an authored furniture crop |    69 |         610,213 | Clearer seating group in the house and distinct counter in the store                             |
| D, draw abstract footprints first              |    69 |         607,613 | Larger nursery benches, but an open rear strip even with all 18 intended shop positions retained |

In C, 18 of 19 saved furnishing submissions requested borrowing. In A, B and D none
did. This measures requests, including retries. It does not establish successful
installation or quality. All four repair bays relied on benches to suggest machinery.
Half the footprint-first bay's 30 furnished cells were crates. Only one nursery rolled
the optional pickup despite the same 30% chance. A better rendering can reveal a
vehicle that exists. It cannot make an absent machine recognizable.

The subsequent `engine-five` end-to-end comparison reached ready on four briefs.
The nursery again failed review over the interrupted pickup. The house, suburban
shop and nursery resumed after stream interruptions, and the nursery needed another
allowance. The project owner explicitly rejected relying on small items to make
ordinary repeatable locations meaningful. This changed the emphasis of the next briefs.

## Direct drawing and the current workflow

### Cost moved between stages

Two end-to-end batches followed on the duplex, grocery and clinic. All six reached
ready. The second batch aimed to reduce duplicate design work. Grouping reported
usage by active stage in the saved event streams shows what happened.

| Three-brief batch | Calls | Architecture construction | Furnishing | All reported tokens |
| ----------------- | ----: | ------------------------: | ---------: | ------------------: |
| `repeat-three`    |    73 |                   305,181 |    218,356 |             813,260 |
| `developed-three` |    91 |                   402,187 |    279,237 |             988,631 |

The grocery alone went from 17 calls and 170,763 tokens to 32 and 342,536. Both
architecture and furnishing grew. The owner requested a correction without another
rerun. These numbers describe the earlier staged workflow. They cannot establish the
end-to-end cost of the later direct-drawing integration.

### Direct drawing in isolation

The `direct-three` probe used the same briefs and native examples. A whole furnished
ground floor took one call for the duplex, two for the grocery including discovery,
and one for the clinic. The respective totals were 6,422, 7,532 and 6,659 tokens.
This demonstrated inexpensive expression of a complete first drawing. It skipped
annotation, construction validation, population and review. It did not demonstrate
a comparable reduction in end-to-end cost or a breakthrough in quality.

`994e066f` integrated the drawing. The first decision paints the property. The next
labels and corrects it. The [drawing converter](../../utilities/map-editor/server/direct_drawing.py)
derives editable plan records. Once accepted, the plan owns subsequent edits.
Stocking follows unless physical requirements remain unmet. Unfinished spaces can
still enter furnishing. Older drafts can resume through the earlier functional program
and architectural studies. Finding those stages in the source does not mean every
new draft goes through them.

### Interactive spatial editing

The `interactive-three` experiment revisited the original three drawing grids outside
production. It allowed branching from earlier versions, moving whole rectangles,
partitions or rotated groups, cutting or adding space and repainting. The model saw
rendered feedback and could keep the original. Each site had a five-call cap including
selection. The stated success criterion was a meaningful improvement in architecture
and room composition on at least two sites.

| Drawing | Rendered alternatives | Tokens | Shuffled visual assessment                                                |
| ------- | --------------------: | -----: | ------------------------------------------------------------------------- |
| Duplex  |                     4 | 31,089 | Original preferred. Breaking symmetry weakened domestic organization.     |
| Grocery |                     6 | 31,997 | Mixed. Better checkout and displays, ten fewer rack tiles, similar shell. |
| Clinic  |                     7 | 44,414 | Original preferred. The distinction between house and addition weakened.  |

The total was 15 calls and 107,500 tokens for **zero clear improvements**. The
model selected the last rendered candidate each time. Of 352 parsed edit operations,
315 were paint, 26 cuts, eight furniture group moves, two region moves and one addition.
No partition shift was used. One malformed grocery response produced no candidate.
The selected drawings passed the limited access and overlap checks. The visual picks
were recorded before opening the key by a reviewer familiar with the prior drawings.
These were drawing-level tests. They do not isolate recency bias or prove spatial
transformations are useless in other workflows.

## Blind architectural judgment

The later `judgment` study asked whether the model could recognize spatial weaknesses
independently of producing or revising them. Twenty existing OMTs were generated with
the engine, including nested placements. Each received a deliberately altered variant.
Both sides used the same terrain and furniture renderer with loose items hidden.
The variants preserved furniture inventories and the number of connected walkable
components. Those checks cannot guarantee functional equivalence. An early bank edit
crowded doors and was corrected and judged again.

The model saw anonymous images without the brief and had to choose. Each pair was
shown in both orders in separate calls. The final 24 pairs used 48 judgments and
76,549 reported tokens, excluding the superseded bank judgments.

| Change                    | Existing wins both orders | Variant wins both | Split | Source IDs                                        |
| ------------------------- | ------------------------: | ----------------: | ----: | ------------------------------------------------- |
| Pull fixtures from walls  |                         4 |                 0 |     0 | house_07, house_duplex6, fire_station, craft_shop |
| Separate related fixtures |                         3 |                 0 |     0 | house_18, house_duplex3, s_garage                 |
| Enlarge rooms             |                         2 |                 0 |     0 | house_11, house_16                                |
| Regularize the outline    |                         2 |                 0 |     1 | house_09, house_13, s_hardware                    |
| Redistribute furniture    |                         3 |                 1 |     0 | bakery, s_grocery_1, office_doctor, warehouse     |
| Relocate activity groups  |                         4 |                 0 |     0 | bank, s_bookstore, s_library, office_doctor_1     |

The model consistently preferred the source in 18 of 20. It recognized displaced
chairs, detached tools and excess room depth. It preferred dispersed crate islands
in the warehouse, where the center might also serve loading. It reversed its choice
on the shallow window bays of `house_13`. The alterations sometimes changed several
qualities at once. In particular, squaring a footprint could also introduce empty
floor. This study cannot measure a pure preference for architectural articulation.

In the four additional comparisons the model consistently chose the generated site.
The direct grocery faced `s_grocery`, the developed grocery faced `s_grocery_1`, the
direct duplex faced `house_duplex3`, and the developed duplex faced `house_duplex6`.
The last comparison is especially instructive. The judge praised a clear dividing
wall and readable households in the generated duplex. The earlier visual review
valued the authored plan's varied domestic arrangements. The grocer's support rooms
were a more persuasive reason to prefer the generated site.

**Interpretation.** Recognizing a localized defect in a matched pair, choosing between
different complete designs, originating an excellent composition and improving one's
own work are four distinct tasks. The two blind studies support the first. The four
whole-site pairs only cover two uses. A preference for order and explicit separation
is plausible and matches earlier concerns about circulation. Agreement with the
project owner's taste remains unmeasured. No completed owner ballot was available
for this reconstruction. Existing content is a source of examples, not a universal
answer key.

## What precedent-based design has already meant

The project owner raised precedent use throughout the effort. It would be inaccurate
to describe either using precedents or adapting a furnished site as a new idea.

| Mechanism                                      | What carries forward                                                | Evidence and boundary                                                                                                             |
| ---------------------------------------------- | ------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| Architectural patterns and independent studies | Relationships, scale, tradeoffs and reference views                 | Implemented in `da5ce779`. The model still conceived the new geometry.                                                            |
| Nested arrangements and furniture examples     | Reusable groups, spacing and footprints                             | Useful for beds, service counters and stations. They do not determine room size or adjacency.                                     |
| Existing-shell redevelopment                   | A selected building with preserved architecture                     | Supported by the [editor](../../utilities/map-editor/README.md#generate-or-redevelop-a-location). The user can supply the target. |
| Furnished-site adaptation                      | The original layout and all untouched fixtures                      | The five-site adaptation comparison already tested this with locked structure.                                                    |
| Native references and borrowing                | Resolved images and grids, optionally an editable crop of furniture | The visual study tested explicit transfer. Walls, vehicles and sampled stock stay with the reference.                             |
| Direct drawing                                 | The model's initial drawing survives into plan conversion           | Existing examples can inform the drawing. The new plan starts from the model's strokes.                                           |

The narrower unresolved question is whether an autonomous new-site designer can
select an appropriate existing structure, carry its actual walls, openings and
furnished relationships into an editable construction plan, and make consequential
structural changes while preserving what works. For the family practice this would
mean retaining a recognizable house through conversion and attaching a viable new
wing. Asking for a house and a wing in two separate drawings still leaves the model
to invent both. No completed experiment located here established the former capability.
This is an open question, without a decision to build another system.

Other gaps remain. The isolated direct probes do not give a full fresh-run comparison
for the integrated path. Placement concerns require evidence about actual approaches,
rotations and neighbors. The extent to which intent is lost during drawing, conversion,
repair or selection varies by example. A final screenshot alone cannot locate that loss.

## Drawing the architecture before furnishing

The early house examples used hand-authored layouts. The first integrated
house tool exposed only style, reflection and setback. Its repeated ranch
plan was a consequence of the tool design. Those examples provide no
evidence of autonomous floor planning.

The [drawing workspace](../../utilities/map-editor/README.md#generate-or-redevelop-a-location)
lets the designer specify the actual geometry, inspect rendered floors and
revise individual elements. Three independent jobs used the same brief for
a two-bedroom 1970s suburban ranch on one north-facing lot. All three
stopped intentionally after architectural approval, before furnishing. There
were no resumes or discarded runs. The designer revised one plan once and
accepted the other two on first inspection.

Visual comparison found different circulation and bathroom locations but
little variation in the overall plan. Each house occupied a rectangle 20
cells wide with a red-carpeted living room at front left and both bedrooms
on the right. All 2,304 terrain cells across three ground floors and one
roof matched local scratch generation at seed 11. That check establishes
faithful execution. The runs leave architectural variety unresolved. Local
drawings and captures are under `out/location-agent-evaluation/architect-drawing/`.

## Choosing an architectural premise before drawing

Would an architect's motivation change the plan, or just its description?
Three independent jobs repeated the same ranch brief and site constraints.
Before seeing reference maps, each designer proposed five motivations and
the spatial problems they posed. The editor selected one uniformly at random
per job. The designer saw only that choice when drawing and reviewing.
All three jobs resumed after a local recording error before the first model
call. No proposals or plans were discarded. Each stopped before furnishing.

Visual review found three different ways to enter and move through the house.

- **Winter sunlight.** The entry hall leads straight to the south windows.
  Living and dining share the rear wall. The first drawing was accepted.
- **Hosting potlucks.** The designer revised the plan twice. It widened
  the dining area from four to six cells, moved the patio door to its edge
  and widened the turn from the lounge. Guests can bypass the kitchen.
- **Limited mobility.** Both bedrooms and the bathroom open directly onto
  the shared space through double doors. The first drawing was accepted.

The interior differences went beyond finishes. All three footprints were
still similar rectangles, and all three sets of proposals included daylight,
quiet sleeping space, entertaining and construction cost. The second house
alone included a roof drawing. All 2,304 terrain cells matched local scratch
generation at seed 11. This comparison does not establish how often the
choices will diverge or how the routes will work after furnishing. The
proposals, revisions and captures are under
`out/location-agent-evaluation/ranch-premises/`.

## Letting the architect choose the building form

The earlier ranch comparison improved interior circulation but left the
exterior question open. Three independent jobs revisited the original house
requests without the former house tools. Each had one north-facing 24×24
lot and two bedrooms per household. The row house request explicitly included
both attached neighbors. The designer wrote the history, siting and grammar
together before drawing. Each job kept its random premise. Automatic reference
maps were removed. All three stopped before furnishing, with no resumes or
discarded jobs.

Visual review found a strong distinction between attached and detached
housing. The brick row has three private stairs, front parlors and upper
bedrooms. The ranch separates piano pupils from the family hall at a recessed
entrance. The farmhouse puts the kitchen and living room on the same yard and
adds a side work entrance. The two detached houses still occupy very similar
18×13 and 17×13 main rectangles. Both briefs explicitly chose compact
rectangles. This comparison does not isolate the effect of the grammar or
establish that either era is recognizable from the plan alone.

The agent corrected a ranch opening and a farmhouse parcel reference before
rendering. It accepted the first rendered ranch and revised the other two
once each. Across four occupied floors and two roofs, all 3,456 terrain
cells matched local scratch generation at seed 11 after resolving 57 fence
aliases. Briefs, revisions and captures are in
`out/location-agent-evaluation/agent-briefs/`.

## Choosing a premise before the footprint

The same three requests and lots tested whether the two detached houses
would still converge. The editor selected one of five premises at random
before the agent wrote its architectural brief. The prompts discouraged
inventing construction or cost limits. A single drawing operation could
now enclose and fill an orthogonal polygon as easily as a rectangle.

All three agents used polygons. Visual review found that the two detached
houses had traded similar rectangles for similar Ls. Both independent
draws picked a harvest premise. Both briefs put bedrooms in the east and
a work wing in the southwest. The ranch extends four cells for canning
and jar storage. The farmhouse extends seven for washing and drying seed.
The row steps back two cells behind the middle home to shelter a night
nurse’s garden. The similarity was already present in the briefs, before
the drawing tool ran. The comparison cannot isolate the three changes.

The agent accepted the first ranch drawing and revised the farmhouse and
row once each after visual review. All three stopped before furnishing
without resumes or discarded attempts. All 4,032 terrain cells across
four occupied floors and three roofs matched scratch generation at seed 11.
The briefs, revisions and comparison with the previous ground floors are in
`out/location-agent-evaluation/premise-first-homes/`.

## Defining the style before the premise

The two harvest briefs raised a question about which decision comes first.
Can a premise produce variation within a style while preserving the
differences between styles? In `6f4bd271` the designer recorded the principles and
open choices of the style before proposing premises. Review asked what
would change if only the style changed, then if only the premise changed.

That version was superseded before evaluation. A plan that transfers
unchanged between styles would still suggest weak architectural identity.

## Wall thickness at game scale

The saved hospital row drawing and generated tiles showed three cells
of depth at each party wall. The designer had added one full tile of
lining to each side of the masonry, using 48 tiles per occupied floor
for linings alone. Architectural review accepted them. The run stopped
before furnishing, so the later review never assessed these walls.

The drawing stage now treats material layers as implicit and checks
continuous thick walls before acceptance. Whether the designer corrects
such errors and reserves exceptions for structures that need the depth
remains untested.

## Deriving the drawing from an architectural decision

The designer proposed five ways to organize a property within the
style. Each named a spatial anchor and the parts that depended on it.
The editor originally selected one at random. The designer must use those relationships
in actual drawing operations. References to edges and centers, attachments
and unpainted guides let the editor recalculate dependent geometry on edits.

Review asks what would need redesign if the defining decision disappeared.
The editor can check the links between elements. The decision stage was
first exercised together with the sketch and independent review below.

## Developing one sketch through independent review

Two full editor jobs repeated the 1970s suburban ranch and 1990s rural
farmhouse requests on single north-facing lots. Each designer could
reconsider the selected idea while editing the sketch and inspected it
before writing the final brief. A separate call saw only the unfurnished
floor images and their coordinate bounds. The designer received that
reading before deciding whether to revise. Both kept the original idea.

- The ranch designer extended one bedroom wing to shelter the terrace
  and adjusted its paving twice. The reviewer recognized circulation
  around the central service core and the private hall.
- The farmhouse designer revised the porch and work yard, then corrected
  a landing that had overwritten part of the kitchen. The reviewer
  recognized the north–south partition and separate routes on each side.

Neither independent reading established the requested period. Both
houses still put public rooms on the west and bedrooms on the east.
These runs demonstrate continuity from sketch to building. They leave
style recognition and spontaneous changes of direction open.

Replaying the detail edits reproduced both accepted plans. All 124 ranch
and 98 farmhouse ground-floor wall, door and window positions matched
the corresponding feature types in the engine captures. Both jobs
completed furnishing, stocking, five engine samples and final visual
review without resumes. The ranch used 29 calls and the farmhouse 33.
Both needed retries to register open passages. The tool guidance was
clarified afterward. Local sketches, readings, exports and the comparison
are under `out/location-agent-evaluation/sketch-through-review/`.

## Comparing styles and sketching three interpretations

The editor replaced random selection with two comparisons. The designer
first chooses two other architectural traditions and explains how each
would handle the same program and site. It uses that contrast to identify
the distinguishing features and open choices of the requested style.
It then proposes five organizing decisions within that style and selects
three to draw. Each sketch call gets one decision. All three use the
same ground parcels, scale and neutral materials.

The comparison sees all floors labeled by option without the proposals
or their titles. It identifies a strength and a tradeoff for each sketch
and can request one redraw for overlap. The selected drawing becomes
the editable plan. Only that plan goes through detailing, independent
review and furnishing. The independent reviewer still receives only
unlabeled floor images and their bounds.

The three north-facing, single-parcel requests produced the following
choices without any designer-supplied floor plans.

- **1970s suburban ranch.** The agent selected a dining room between two
  wings overlooking a recessed terrace. The alternatives used a straight
  rear wall or a circulation loop around a service core. All three placed
  living space to the west and bedrooms to the east.
- **1990s rural farmhouse.** The agent selected the compact two-story
  house with the stair beside dining. It judged the single-story garden
  wings too close to a ranch and the split levels inconvenient for trips
  between kitchen and dining.
- **1950s urban row house.** The agent selected three attached homes
  with sheltered rear doors and separate yard recesses. The alternatives
  used staggered party walls or split levels.

The selected geometry and the first working drawing matched on every
floor. Replaying the accepted edits reproduced all three furnished
drawings. In engine captures, all ground-floor wall, window and door
positions matched the detailed plans by type (108 ranch, 90 farmhouse,
162 row house). Each job passed five engine samples and final review.
The row-house review treated the rear courts as private yards. Onward
travel through the rear fences was unverified.

The ranch took 39 calls and the row house 40. The farmhouse reached the
token limit after 38 calls and finished with nine more on resume. The
architect had repeatedly revised the same two thresholds. On resume the
architect received its recent responses to critiques. The independent
reviewer stayed blind. The row house also cycled through seven edits
before acceptance in the original process. These runs do not establish
how much the added history helps.

During refinement, the editor rejected attempts to test actual stairs in
the selected farmhouse and row house. It now permits paired stairs after
selection. The ranch also exposed an error in registering already-open
door leaves. Replaying the original annotation with the corrected editor
connected dining to the terrace through both leaves without changing
any terrain.

The blind readings recognized the attached row and the farmhouse's two
stories. They did not reliably identify ranch or farmhouse style, or date
any of the three. These alternatives show variation within a shortlist.
One winner per brief cannot establish how often repeated runs choose the
same design. Local records and the gallery are under
`out/location-agent-evaluation/contrast-homes/`.

## Deciding what belongs on the property before sketching

The previous ranch comparison made a short hall to a quiet wing a
principle of the style. All three shortlisted ideas put the bedrooms
on the east before the drawing calls began. None of the fifteen proposals
across the three briefs considered a garage, carport or driveway.

The agent now determines the property program first. It distinguishes
requirements from its own additions, considering users, everyday activities,
arrivals and service across the grounds. The grammar describes the
architectural qualities that different solutions could achieve. The agent
questions assumptions shared by its proposals before shortlisting. Each
sketch call sees the program, the grammar and one decision. The examples
used for contrast stay out of the drawing calls.

The same three requests and single north-facing parcels were used again.
The agent chose a single-car carport for the ranch, pickup parking and
unloading for the farmhouse, and bicycle storage with no on-site car
parking for the row. The requests did not mention any of these features.

- The ranch alternatives placed the bedrooms across a garden court,
  off one side of a service core, or at opposite ends of the house.
  The comparison selected the last for its carport and unloading route
  but misread both bedrooms as being on the east. The designer kept the
  split. The generated beds occupied opposite ends, and the roof covered
  the open carport.
- The farmhouse again used a compact two-story block. A deep porch
  links the pedestrian approach to the pickup apron. The service entry
  leads into a mudroom with laundry. A yard store stands separately.
- The row-house comparison requested one redraw before choosing three
  narrow bays beside a shared garden. All three back doors reach the
  same path to the garden, cycle store and front gate.

The ranch used 43 calls and the farmhouse 47. Each resumed twice after
rejected submissions and a token limit. The editor clarified the rules
for downspouts and how to request more storage when mandatory stock
competes for one cell. The row house finished in 34 calls without
resuming. Each job passed five engine samples. All 385 ground-floor
wall, door and window positions matched the accepted plans by type.
The reviews left outbuilding lock operation and the farmhouse road
connection unverified. The blind readings recognized the row most
clearly and still could not reliably identify the periods.

The new ranch options varied more in how they arranged private space.
These three runs changed both programming and grammar, so they cannot
isolate the effect of either change. The gallery and exports are under
`out/location-agent-evaluation/property-homes/`.

## Sketching two storefronts directly from the property program

The default designer spent about two thirds of its model time reaching sketch selection
on two earlier robotics drafts. Could it preserve working relationships and variety with
less preparation? Both new runs for each brief allowed economical or adapted buildings,
withheld each sketch's defense until detailing and emphasized furnishing whole activities.
The shorter path skipped style contrast, grammar, five organizing ideas and the three
spatial programs. Both paths retained three independent sketches, comparison, detailing,
independent review, furnishing, registration, stocking and final review.

| Single north-facing parcel | Default calls / elapsed | Direct calls / elapsed | Roofed tiles, default / direct | Largest clear rectangle, default / direct |
| -------------------------- | ----------------------- | ---------------------- | ------------------------------ | ----------------------------------------- |
| Robotics service center    | 30 / 8m 14s             | 23 / 4m 29s            | 401 / 324                      | 8×6 / 4×16                                |
| Robotics showroom          | 26 / 7m 30s             | 26 / 5m 21s            | 426 / 330                      | 5×9 / 8×3                                 |

In visual review the smaller showroom brought the breakfast setting together and kept
deliveries separate. The comparison discarded one redundant sketch and selected its
replacement. Both showrooms made the household furniture easier to recognize than the
robot's task. The larger service center separated testing from repairs and staged more
machines around the transfer room. Its center still looked oversized. The direct design
used less building area but left a larger uninterrupted aisle through the shop.

All four location-only drafts finished without resuming and passed five native samples
each. The default runs corrected three rejected submissions for service and zero for
the showroom. The direct runs corrected one and two respectively. These were single
independent runs with identical requests, including new property programs each time.
Keep the shorter path experimental pending evidence across more site types. Local
comparisons and measurements are in `out/robotics-full/` and `out/robotics-direct/`.

## Repeating one architectural decision per storefront

Would keeping style contrast and grammar while drawing a single idea preserve
variety across independent runs? The designer questioned the obvious way to operate
the business and organize its space. Independent review checked whether the defining
decision was visible. Each of three fresh runs per unchanged robotics request made
one property program, one style study and grammar, one decision, one spatial program
and one sketch. All continued directly to detailing, review, furnishing, registration,
stock and native validation without comparison, discarded runs or resumes.

| Location       | Calls in run order | Elapsed seconds | Rejected submissions | Roofed tiles  |
| -------------- | ------------------ | --------------- | -------------------- | ------------- |
| Service center | 25, 24, 26         | 299, 298, 283   | 2, 1, 3              | 366, 325, 304 |
| Showroom       | 22, 31, 24         | 248, 320, 268   | 1, 4, 1              | 342, 400, 376 |

The visual comparisons showed more variation in partitions and work areas than
in the business itself. Each service center chose a clerk or owner and two technicians,
reception at the northwest and a straight cart aisle. Two placed testing at the rear.
The third brought it up to the counter but left much of the workshop open. All
showrooms chose two staff and a kitchen demonstration with a robotic arm. Moving
stock beside the entrance in the third changed the delivery route and counter layout.

Each draft passed five isolated engine samples. Service center 1 retained a stool
blocking a cardinal approach to the soldering iron. Diagonal interaction remains
unverified. Five runs cited guides or zones as visible evidence during architectural
review. All recovered. The instructions clarified those exclusions after the runs.
The six runs averaged 286 seconds. They show recurring choices despite explicit
instructions to question convention. The earlier workflows have only one finished
sample per brief, so relative diversity remains open. See `out/robotics-single/`.

After reviewing the six layouts side by side, the project owner chose the single
sketch with style contrast, grammar and independent review as the default for new
locations. The first run of each storefront replaced the original. Integration
moved the stool clear of diagnostics and aligned the Hub mission with the new
bench. The service center illustrates why a successful generation check still
needs a review of how the player reaches important fixtures.

## Evidence trail and future updates

The durable references are the short Git revisions above and the findings recorded
here. Use `git show <revision> -- utilities/map-editor` to inspect historical behavior.
The two engine commits also touch code outside the editor. The following local evidence
was available during reconstruction. The paths are **ignored checkout artifacts**,
not dependencies for reading this page. The galleries, temporary drivers, raw responses
and captures are not shipped with the repository. A fresh checkout will not contain them.

Under `out/location-agent-evaluation/` the most useful records were the following.

| Question                                     | Evidence consulted                                                                                                                                                                            |
| -------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Did a run finish, resume or stop at a limit? | `draft-id.txt` or `id` in a run folder points to `out/location-drafts/<id>.json`. Inspect status, issues, budget origin, totals and stage usage. Deduplicate IDs.                             |
| What conventions were observed?              | `furniture-evaluation.md`, `building-review.md`, `architecture-review.md` and the census CSVs alongside them                                                                                  |
| What changed in architectural development?   | `site-arch1-*`, `site-study1-*`, `site-pattern1-*`, replacement `site-pattern2-nursery`, `workbench-comparison.html`, `whole-site-probe/key.json`, `composition-first.html`                   |
| Did revision or furnishing pay off?          | `revision-comparison.html`, `room-comparison.html`, `setting-comparison.html`, `furnishing-trials/index.html`, `workspace-study.html`, `workspace-followup.html`, `workspace-prototype.patch` |
| Which reference conditions were tested?      | `six/index.html`, `six/key.json`, both `judge<index>-<order>.json` responses, `native-rooms`, `native-rooms-open`, `visual-four/compare.html` and individual furnishing submissions           |
| Where did work accumulate?                   | `engine-five`, `repeat-three` and `developed-three` contain per-brief `events.jsonl` and draft IDs. Assign usage events to their active stage.                                                |
| What did the isolated trials show?           | `direct-three` histories and grids, `interactive-three/visual-picks.txt`, version key, edits and checks, `judgment/results.json` and randomized gallery                                       |

For the next consequential decision, extend this record where the evidence changes.
Identify the prior result being challenged, the changed assumption, the comparison
and what would count as failure. Record which stages ran, any resumes and discarded
attempts, and whether the outcome came from the owner, a blinded model, a visual
review or a mechanical check. Preserve negative results and the reason for a revert
even when the experiment never reached a commit. Keep operational instructions in
the editor guide and avoid committing private prompts, credentials or raw traces.
