---
name: map-design
description: >-
  Design and review authored locations. Use when creating, substantially modifying, or reviewing
  buildings, interiors, outdoor installations, and other authored locations.
---

# Map design

For new locations, use the [independent location designer in the map editor](../../../utilities/map-editor/README.md#develop-a-new-location).
Select the location function and difficulty, then add any distinguishing design or site constraints.
The designer resolves the contract and develops, checks, and revises a construction plan without
intermediate approvals. Inspect the resulting floors, request revisions, and export the validated
bundle. Use the [overmap integration guide](../../../docs/en/place-a-location-on-the-overmap.md#integrate-an-exported-construction-draft)
when the location is ready for production registration.

Use the [existing-location workflows](../../../docs/en/add-a-building-layout.md#choose-an-editing-workflow)
for direct source edits and shell-preserving redevelopment. Use
[explicit construction](../../../utilities/map-editor/README.md#explicit-construction) to author
a plan by hand or reproduce a construction problem. Follow the [game-data skill](../game-data/SKILL.md)
for JSON inspection, editing, and validation.

## Manual authoring and diagnosis

1. **Resolve the location function and difficulty.** Start with `python3 scripts/data_query.py
   design functions` and `design resolve FUNCTION --difficulty DIFFICULTY`. If no function
   fits, compose one from existing activities or add a reusable activity in JSON; do not
   infer a footprint from the function. See [design discovery](../../../docs/en/data-query.md#discover-location-design-content).
2. **Discover activity requirements and assets.** Use `design activities`, `design assets`,
   `design stock`, `design monsters`, and `nested --activity` to find the requirements,
   verified matches, and reusable arrangements. Resolve physical alternatives and stock scopes
   before laying out work and supply spaces. Establish the site's role in the world. Read the
   relevant lore, actual asset definitions, and mechanics for equipment, items, and
   encounters; names and appearances do not establish behavior. Compare the gameplay
   offered by related locations, not their layouts. Identify what makes this visit
   distinctive, the activities that convey it, and the intended difficulty and reward access.
   Carry the findings into the [design brief](../../../docs/en/add-a-building-layout.md#investigate-the-location).
3. **Fit defining activities and establish the footprint.** Before fixing the shell,
   trial-fit the arrangements that drive its size or circulation. Use furniture, working
   approaches, and reservations to test capacity and paths, and revise architecture and
   furnishings together when the fit warrants it. Ordinary rooms can wait until the shell
   is ready; the same functional requirements need not produce the same layout.
4. **Construct the architecture and access.**
   Set surfaces, boundaries, openings, and named spaces.
   Declare frontage and trace public, service, and vertical routes. Overmap tiles are spatial
   units, not rooms. Keep one draft for [a staged compound](../../../utilities/map-editor/README.md#stage-a-multi-building-draft).
   Review composition, frontage, circulation, access, and retreat before furnishing.
5. **Furnish and populate.** Group work surfaces, equipment, storage, and amenities
   around clear working approaches. Reuse terrain, furniture, and suitable arrangements,
   not whole layouts by default. Check [reusable nests](../../../docs/en/add-a-building-layout.md#find-and-place-reusable-templates)
   for fit and side effects before using them in native mapgen.
   Review activities, capacity, working approaches, and purposeful open space.
   Tie stock to compatible terrain or furniture. Use `supports` for shared location-scoped
   supplies; stock space-scoped requirements in each performing room. Mark primary rewards explicitly.
   Place encounters where
   sightlines, doors, and alternate approaches support the visit; use distinctive scenes
   and damage rather than repeating clutter.
   Review reward access, encounter difficulty, and environmental storytelling. Use the
   [construction summary](../../../utilities/map-editor/README.md#read-the-construction-summary)
   for authored expectations, not as a substitute for generated observations.
6. **Validate, review, and revise.** Use `architecture --draft` during staging and remove
   `--draft` to enforce the complete contract before integration. Compare the overall experience with the brief and related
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
   and run [playcheck](../../../utilities/map-editor/README.md#check-gameplay-before-applying-a-location)
   for prepared sites. Verify gameplay-dependent behavior in the browser with `--final`. A geometric route does not
   prove a door works in play or that a vehicle can maneuver.
