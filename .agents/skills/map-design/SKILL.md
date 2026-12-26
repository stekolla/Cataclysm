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
2. **Construct the architecture.** Set surfaces, boundaries, openings, and named spaces.
   Declare frontage and trace public, service, and vertical routes. Overmap tiles are spatial
   units, not rooms. Keep one draft for [a staged compound](../../../utilities/map-editor/README.md#stage-a-multi-building-draft).
3. **Furnish for the activity.** Group work surfaces, equipment, storage, and amenities
   around clear working approaches. Reuse terrain, furniture, and suitable arrangements,
   not whole layouts by default. Check [reusable nests](../../../docs/en/add-a-building-layout.md#find-and-place-reusable-templates)
   for fit and side effects before using them in native mapgen.
4. **Populate with intent.** Tie items to real surfaces and storage. Place encounters where
   sightlines, doors, and alternate approaches support the visit; use distinctive scenes
   and damage rather than repeating clutter.
5. **Render and refine.** Review every occupied floor, including used roofs and basements,
   at game-tile scale in the [generated map viewer](../../../utilities/map-editor/README.md#inspect-a-generated-map).
   Keep the last accepted draft as the baseline for
   [scoped revisions](../../../utilities/map-editor/README.md#guard-a-scoped-revision).
   Use an unrestricted pass for intentional footprint or shared access changes.
   Compare revisions, fix weak composition and circulation, and render again.
6. **Integrate native definitions.** Follow [overmap integration](../../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
   to register the mapgen and choose production placement metadata. Preserve applicable IDs
   and location contracts when replacing a shipped layout.
7. **Validate the registered location.** Check data loading, fresh generation, relevant
   rotations and variants, and natural placement where applicable. Use the
   [location verification checklist](../../../docs/en/add-a-building-layout.md#verify-the-result)
   and verify gameplay-dependent behavior in the browser. A geometric route does not
   prove a door works in play or that a vehicle can maneuver.
