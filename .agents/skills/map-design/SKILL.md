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

1. **Write the brief.** Establish the site's original purpose, footprint by elevation,
   neighborhood context, and required activities, capacities, and approaches. Requirements
   guide the design; they do not prescribe a fixed layout or an existing shell.
   State the intended visit, a relevant survivor baseline, the primary reward, expected
   obstacles, and significant exceptions. If using a difficulty target, choose one:
   **Low** for useful scavenging with little preparation and credible retreat;
   **Moderate** for meaningful decisions about routes, equipment, encounters, or commitment;
   **High** for substantial preparation, specialized capabilities, or sustained exposure
   to danger. These are [authoring targets](../../../docs/en/add-a-building-layout.md#set-a-gameplay-target),
   not runtime ratings. Judge gameplay costs separately from realism and location availability.
2. **Construct the architecture.** Set surfaces, boundaries, openings, and named spaces.
   Declare frontage and trace public, service, and vertical routes. Overmap tiles are spatial
   units, not rooms. Keep one draft for [a staged compound](../../../utilities/map-editor/README.md#stage-a-multi-building-draft).
   Review composition, frontage, circulation, access, and retreat before furnishing.
3. **Furnish for the activity.** Group work surfaces, equipment, storage, and amenities
   around clear working approaches. Reuse terrain, furniture, and suitable arrangements,
   not whole layouts by default. Check [reusable nests](../../../docs/en/add-a-building-layout.md#find-and-place-reusable-templates)
   for fit and side effects before using them in native mapgen.
   Review activities, capacity, working approaches, and purposeful open space.
4. **Populate with intent.** Tie items to real surfaces and storage. Place encounters where
   sightlines, doors, and alternate approaches support the visit; use distinctive scenes
   and damage rather than repeating clutter.
   Review reward access, encounter difficulty, and environmental storytelling. Use the
   [construction summary](../../../utilities/map-editor/README.md#read-the-construction-summary)
   for authored expectations, not as a substitute for generated observations.
5. **Review the visit and revise.** Compare the overall experience with the brief and related
   locations. Accept the draft, revise affected stages, or reconsider the brief.
   Keep the last accepted draft as the baseline for
   [scoped revisions](../../../utilities/map-editor/README.md#guard-a-scoped-revision).
   Use an unrestricted pass for intentional footprint or shared access changes. Rerender
   affected areas during iteration and review every occupied floor, including used roofs and
   basements, at game-tile scale before integration. Seek independent review for major sites,
   progression-sensitive content, or disputed decisions. Document a
   [family comparison](../../../docs/en/add-a-building-layout.md#compare-related-locations)
   when changes could materially affect availability, reward balance, or progression.
6. **Integrate native definitions.** Follow [overmap integration](../../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
   to register the mapgen and choose production placement metadata. Preserve applicable IDs
   and location contracts when replacing a shipped layout.
7. **Validate the registered location.** Check data loading, fresh generation, relevant
   rotations and variants, and natural placement where applicable. Use the
   [location verification checklist](../../../docs/en/add-a-building-layout.md#verify-the-result)
   and verify gameplay-dependent behavior in the browser. A geometric route does not
   prove a door works in play or that a vehicle can maneuver.
