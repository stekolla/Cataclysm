# Cataclysm: Fault Lines vehicle editor implementation plan

Proposed redesign against `ca46cc40`. The interactive pickup is a design example. Its numbers,
shortcuts, available mounts and instant results have no authority over gameplay.

**Release goal.** A player opening an unfamiliar vehicle can see known obstacles to driving and
leave without taking an action. A builder can go directly to the examined mount, preview work,
complete it through the existing activity system and continue there. Both paths must work with
the current graphical preview and with graphical vehicle display disabled.

## Implementation sequence

Each step ends with a working browser build when integration testing is due. Keep the existing
editor reachable during development. Switch the default entry point only after the parity checks
below pass. Avoid a permanent second editor or a new player option.

### 1. Record the baseline and separate selection from drawing

- Capture the current editor in both display modes. Record the actions, selected targets,
  enabled states, messages, costs and resulting activities for the cases below. Include
  non-default keybindings. Use the same browser snapshots to compare the replacement.
- Keep [veh_interact](src/vehicle/veh_interact.cpp) responsible for the vehicle, action
  dispatch, eligibility, requirements and activity construction. Extract small presentation
  helpers beside it as needed. Preserve the entry points in [veh_interact.h](src/vehicle/veh_interact.h).
- Separate the vehicle-local mount, selected installed part, prospective part/shape and
  highlighted diagnostic. Today the symbol renderer can assign `cpart` while drawing.
  Resolve selection and obstruction before either renderer runs. Drawing must never retarget
  an action. Preserve the examined mount when Overview highlights another location.
- Keep current indices only while the part collection is valid. Re-resolve after changes,
  including removal, frame shifts and multiple similar parts. If a target disappeared,
  refresh selection and require a fresh choice before acting. Never retain part pointers
  across activities.
- **Gate** — Switching graphical display or redrawing a stack selects the same part and
  produces the same action target. External part selection still works.

### 2. Build the common frame and roadside Overview

- Use [menu_style](src/ui/menu_style.h), shared pane layout and one
  [tab_navigation](src/ui/tab_navigation.h) for Overview, Parts, Systems and Statistics.
  Use the canonical tab drawing, Dusk colors, text grid, focus treatment and wrapped
  [action hints](src/ui/action_hints.h). Reserve enough footer rows across focus states.
- Show name and ownership above the content. Reserve two compact rows below it for condition,
  used/total cargo, fuel and battery. Reuse [vehicle display](src/vehicle/vehicle_display.cpp)
  gauge data and formatting. Accommodate absent, empty and multiple stores, scrolling,
  additional fuels and narrow widths. Keep rates, time to full/empty and exact values
  available in the report. Avoid showing an absent store as an empty one.
- Start ordinary examinations on Overview. Show the vehicle beside known mobility problems,
  repair priorities and equipment. Rank known blockers ahead of reduced capability and
  routine damage. Reuse existing engine, controls, energy, steering, wheel, flotation and
  lift checks as applicable. Distinguish unknown, untested and unavailable. Never attempt
  to start a vehicle, expose hidden faults or infer operability from durability alone.
  A missing battery matters only for configurations that need one.
- Highlight an issue without moving the working cursor. Confirm opens its exact part,
  system or empty mount. Direct actions remain available from Overview and other views.
  Install starts at the player's mount, with no automatic cargo-box choice.
- **Gate** — Compare a usable damaged vehicle with a healthy-looking immobilized one. Opening,
  browsing and closing consume no resources and change no world state.

### 3. Move Parts and installation into the frame

- Preserve spatial cursor movement, empty and obstructed positions, zoom and the ability to
  reach every mount on large or angled vehicles. Keep a compact installed list, vehicle
  pane and scrolling inspector. Select any layer independently of the visible sprite.
- Reuse [detail_list](src/ui/detail_list.h) where its layout fits. Its hosted mode reserves
  a right panel. It does not provide arbitrary center insertion. Follow
  [Crafting](src/crafting_gui.cpp) for shared pane geometry and a specialized preview.
  If needed, extract shared list drawing and navigation for a supplied pane. Avoid a
  second event loop or duplicating the list widget. Use plain text rows until icons fit.
- Keep short lists flat. Use grouped headings or [catalogue::tree](src/ui/catalogue_tree.h)
  for a large installation catalogue. Preserve search across collapsed groups, clear,
  paging, first/last, selection by ID and unavailable reasons. Use existing pickers for
  shapes and confirmations. Escape dismisses the innermost pending operation first.
- **Gate** — Inspect a stack, hit a removal dependency, remove the prerequisite, install on
  an empty square and cancel a shape choice without changing the vehicle.

### 4. Connect Systems and Statistics

- Move the existing equipment overview into Systems. Group equivalent entries vertically.
  Preserve eligible-only selection, direct hotkeys, cursor tracking and independent scrolling.
  Inspect jumps back to the exact mount and part. Retain the specialized picker used by
  [Character](src/character.cpp) and siphoning, including zero matches, one automatic match,
  multiple choices and cancel.
- Reuse [sectioned_summary](src/ui/sectioned_summary.h) for read-only statistics where it
  fits. Its sections are text. Use contextual actions or an existing selectable list for
  damage links. Render applicable ground, water and air sections together when appropriate.
  Use configured units and preserve conditional fields.
- **Gate** — Selecting one of two similar tanks highlights and refills the correct one.
  The compact gauges, system rows and report agree after the operation.

### 5. Add previews and restore work context

- Build previews from the existing candidate and requirement checks. Display affected
  values only, with current and proposed values, work time, tools, skill, materials,
  salvage and any blocker. Start with verifiable mass, cargo, charge capacity and part
  condition changes. Include contents and removal effects. Distinguish charge from capacity.
- Use existing side-effect-free calculations for derived changes. Omit uncertain projections
  until an authoritative calculation exists. Never temporarily install a part on the live
  vehicle, consume tools, modify caches through gameplay actions or guess speed from weight.
  Keep persistent gauges on actual values until work completes.
- Revalidate on confirmation. Preserve [game::exam_vehicle](src/game.cpp),
  `serialize_activity`, `ACT_VEHICLE`, [completion and resume](src/activity_handlers.cpp)
  and `complete_vehicle`. Preserve legacy payload handling, interrupted jobs, NPC work,
  multi-activity continuation and final dismantling. Keep immediate actions immediate.
- On activity-driven return restore the work view and mount. Retain filter, selected
  catalogue ID and zoom within the same editing session where valid. Use transient UI
  state scoped to that return path. Clear on unrelated examination or lost target.
  Fall back to the existing activity cursor after reload. No save schema change.
- **Gate** — Cancel leaves the vehicle, inventory and time unchanged. Confirm creates exactly
  one operation. Compare each projected value to the completed result under unchanged conditions.

### 6. Integrate revised sprites independently

- During steps 1–5 use the existing [vehicle preview](src/vehicle/vehicle_preview.cpp)
  and symbol fallback behind the current graphical display option. Limit the editor's
  request to vehicle, mount, selected part, candidate, view, highlights, bounds and zoom.
  Keep eligibility, cursor movement and stack inspection usable with no art.
- Leave sprite lookup, variations, rotation, composition, tint and scale in the rendering
  owner. Do not introduce atlas coordinates, tile ID conventions, asset changes, a second
  sprite cache or a speculative renderer API. Use [grid_overlay](src/ui/grid_overlay.h)
  for clipping. Verify map zoom and clipping are restored after redraw, resize and exit.
- When the revised renderer is available, adapt the preview alone. Add exterior, interior,
  structure, damage and placement views using supported capabilities. Keep the default
  clean, with only the selected mount highlighted. Use text cues alongside color.
  Support missing art, open and broken parts, directional parts and custom shapes.
- **Gate** — Repeat the same selection and activity cases with each available renderer.
  The editor can ship independently of new art. Track unsupported visual modes explicitly.

## Feature parity checklist

Check each row against the baseline before retiring the old presentation.

| Area                                | Required behavior                                                                                                                                                                                                       |
| ----------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Install                             | Cargo, Light, Utility, Hull, Internal and Other groups, matching and clear, placement checks, shape, folding warning and directional light aiming.                                                                      |
| Repair and mend                     | Damaged-part selection, finding a repairable part elsewhere, damage-scaled cost, broken-part replacement and separate fault mending.                                                                                    |
| Remove                              | Attachment order, structural constraints, inside/outside access, jack or lift and strength alternatives, returned item or fragments.                                                                                    |
| Refill, siphon and unload           | Compatible sources and targets, tank contents, hose, liquid transfer activity, battery restrictions, solid fuels and partial cell handling.                                                                             |
| Crew, rename, label, shape and Back | Assign and clear allies, vehicle name, mount label, cosmetic shape, cancellations and exit. Keep ownership and theft handling on the original paths.                                                                    |
| All work                            | Existing movement, light, morale, reach, overlapping vehicles, tools, skills and inventory checks, failure explanations and debug exceptions.                                                                           |
| Parts                               | Armor and structure indicators, inside/outside, labels, fuel, charge, cargo, rack relationships, solar and wind output, descriptions and all part-specific specs from `display_details`.                                |
| Systems                             | Engines and fuel use, tanks and spoilage, leaks, battery charge and net draw, generators, reactors, turret ammunition, seats and crew.                                                                                  |
| Statistics                          | Safe/top speed and acceleration by medium, mass, cargo, condition, worst damage versus repairable damage, wheel balance, steering, flotation, drag, off-road, lift active/idle, liftoff, buoyancy, draft and clearance. |
| Navigation                          | Remapped commands and help, directional input, list and description scrolling, fuel and overview scrolling, zoom, obstruction feedback, object IDs and debug center of mass and pivot.                                  |

## Validation and rollout

1. Follow [UI component guidance](docs/en/ui-components.md). Exercise any shared extensions
   in the [component gallery](src/ui/component_gallery.cpp) and a production consumer.
   Update the gallery and component docs only for shared behavior changes.
2. Check [existing interaction coverage](tests/vehicle_interact_test.cpp) first. Add focused
   tests only for uncovered contracts such as selection after index changes, non-mutating
   projections or activity target preservation. Avoid tests tied to authored vehicles.
3. Follow [build validation](.agents/skills/build-validation/SKILL.md). Format touched files
   first, compile targeted objects, check Docker before builds and serialize Linux and Wasm
   builds. Estimate full rebuild scope and obtain approval above 50 C++ actions or if unknown.
4. Use the [browser harness](.agents/skills/browser-testing/SKILL.md) at minimum, normal and
   wide sizes. Capture each view and a blocked preview. Exercise compact keyboard navigation
   first, then extended keys, remapping, resize, cancellation and save/reload during work.
   Include a bicycle, damaged car, long multi-system vehicle, boat and aircraft. Check
   performance while panning and browsing a large catalogue.
5. Switch the normal entry point after parity is verified. Remove superseded drawing paths
   only then. Record deferred checks and any renderer-dependent gaps separately.
