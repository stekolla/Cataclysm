---
name: map-design
description: >-
  Design and review authored locations. Use when creating, substantially modifying, or reviewing
  buildings, interiors, outdoor installations, and other authored locations.
---

# Map design

Use [explicit construction](../../../utilities/map-editor/README.md#explicit-construction)
for new locations and substantial architectural redesigns. It takes a plan you author,
not an AI room program or a native mapgen import. For local source edits or refurnishing
an existing shell, use the [existing-location workflows](../../../docs/en/add-a-building-layout.md#choose-an-editing-workflow).
Follow the [game-data skill](../game-data/SKILL.md) for JSON inspection, editing, and validation.

## Authoring workflow

1. **Investigate the location.** Establish its role in the existing game world. Read the
   relevant lore, actual asset definitions, and mechanics for equipment, items, and
   encounters; names and appearances do not establish behavior. Compare the gameplay
   offered by related locations, not their layouts. Identify what makes this visit
   distinctive, the activities that convey it, and the intended difficulty and reward access.
   Carry the findings into the [design brief](../../../docs/en/add-a-building-layout.md#investigate-the-location).
2. **Write the brief.** Establish the site's original purpose, provisional footprint by elevation,
   neighborhood context, and required activities, capacities, and approaches. Requirements
   guide the design; they do not prescribe a fixed layout or an existing shell.
   State the intended visit, a relevant survivor baseline, the primary reward, expected
   obstacles, and significant exceptions. If using a difficulty target, choose one:
   **Low** for useful scavenging with little preparation and credible retreat;
   **Moderate** for meaningful decisions about routes, equipment, encounters, or commitment;
   **High** for substantial preparation, specialized capabilities, or sustained exposure
   to danger. These are [authoring targets](../../../docs/en/add-a-building-layout.md#set-a-gameplay-target),
   not runtime ratings. Judge gameplay costs separately from realism and location availability.
3. **Fit defining activities and construct the architecture.** Before fixing the shell,
   trial-fit the arrangements that drive its size or circulation. Use furniture, working
   approaches, and reservations to test capacity and paths, and revise architecture and
   furnishings together when the fit warrants it. Ordinary rooms can wait until the shell
   is ready; the same functional requirements need not produce the same layout.
   Set surfaces, boundaries, openings, and named spaces.
   Declare frontage and trace public, service, and vertical routes. Overmap tiles are spatial
   units, not rooms. Keep one draft for [a staged compound](../../../utilities/map-editor/README.md#stage-a-multi-building-draft).
   Review composition, frontage, circulation, access, and retreat before furnishing.
4. **Furnish for the activity.** Group work surfaces, equipment, storage, and amenities
   around clear working approaches. Reuse terrain, furniture, and suitable arrangements,
   not whole layouts by default. Check [reusable nests](../../../docs/en/add-a-building-layout.md#find-and-place-reusable-templates)
   for fit and side effects before using them in native mapgen.
   Review activities, capacity, working approaches, and purposeful open space.
5. **Populate with intent.** Tie items to real surfaces and storage. Place encounters where
   sightlines, doors, and alternate approaches support the visit; use distinctive scenes
   and damage rather than repeating clutter.
   Review reward access, encounter difficulty, and environmental storytelling. Use the
   [construction summary](../../../utilities/map-editor/README.md#read-the-construction-summary)
   for authored expectations, not as a substitute for generated observations.
6. **Review the visit and revise.** Compare the overall experience with the brief and related
   locations. Accept the draft, revise affected stages, or reconsider the brief.
   Keep the last accepted draft as the baseline for
   [scoped revisions](../../../utilities/map-editor/README.md#guard-a-scoped-revision).
   Use an unrestricted pass for intentional footprint or shared access changes. Rerender
   affected areas during iteration and review every occupied floor, including used roofs and
   basements, at game-tile scale before integration. For substantial new sites, get a
   [blind recognition review](../../../docs/en/add-a-building-layout.md#review-blind-recognition)
   from someone who has not seen the brief. Give them generated maps and normally visible
   game content, not the overmap name or authored space labels. Ask what the site is for,
   what happens there, what is worth exploring and why, and what looks purposeless,
   unfinished, or confusing. Compare with the brief and revise meaningful discrepancies
   using the scope guard where appropriate. This does not replace structural or gameplay
   validation. Seek independent review also for progression-sensitive content or disputed
   decisions. Document a
   [family comparison](../../../docs/en/add-a-building-layout.md#compare-related-locations)
   when changes could materially affect availability, reward balance, or progression.
7. **Integrate native definitions.** Follow [overmap integration](../../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
   to register the mapgen and choose production placement metadata. Preserve applicable IDs
   and location contracts when replacing a shipped layout. Keep an evaluation-only draft
   unregistered; it can still be [generated in temporary game data](../../../utilities/map-editor/README.md#construct-and-revise-an-architectural-draft).
8. **Validate the registered location.** Check data loading, fresh generation, relevant
   rotations and variants, and natural placement where applicable. Use the
   [location verification checklist](../../../docs/en/add-a-building-layout.md#verify-the-result)
   and verify gameplay-dependent behavior in the browser. A geometric route does not
   prove a door works in play or that a vehicle can maneuver.
