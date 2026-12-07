---
name: map-design
description: >-
  Design and review authored locations. Use when creating, substantially modifying, or reviewing
  buildings, interiors, outdoor installations, and other authored locations.
---

# Map design

Use the [building layout guide](../../../docs/en/add-a-building-layout.md) for composition
and check its [reusable template directory](../../../docs/en/add-a-building-layout.md#reusable-template-directory)
for shipped building services, industrial workspaces, and infrastructure. Follow the
[game-data skill](../game-data/SKILL.md) for JSON inspection, editing, and validation.

## Authoring workflow

1. **Plan the architecture.** Establish what the site did before the Cataclysm. Sketch functional
   areas, public and service circulation, exterior approaches, and vertical connections before
   drawing rooms. Overmap tiles are spatial units, not rooms: divide one tile into several
   spaces or carry a hall across a seam when the function calls for it.
2. **Find existing assets.** Inspect comparable locations and their nested mapgen, palettes,
   furniture, and terrain. Check each candidate's footprint, entrances, overrides, and generated
   contents before using it. Prefer adapting an existing arrangement to reinventing it.
3. **Compose ordinary spaces.** Group furniture around activities, with work surfaces, storage,
   amenities, and infrastructure where people would use them. Leave room to approach equipment
   and move between areas. Avoid sparse rectangles, arbitrary furniture, banks of generic
   machinery, and repeated rooms that all look and play the same.
4. **Author the signature spaces.** Draw the spaces, damaged areas, and interrupted activities
   that distinguish this site. Reuse routine rooms where they fit; keep site-specific
   architecture and scenes inline when that gives better control.
5. **Plan the visit.** Walk the intended route from each approach. Place encounters where they
   fit the site, tie loot to actual surfaces and storage, and give worthwhile side routes a
   reason to exist. Check that hazards, locked doors, furniture, and vehicles leave the
   intended routes usable.
6. **Render, inspect, and iterate.** Use the [visual map editor](../../../utilities/map-editor/README.md)
   to review the authored layout and [game-inspect](../../../docs/en/game-inspect.md#generate-inspect-and-export)
   to export fresh generated maps. Render every occupied floor, including used roofs and
   basements, and inspect the composition at game-tile scale in the generated viewer.
   Check relevant rotations and variants, fix deficiencies, and render again. Registration,
   data loading, and connectivity checks are necessary but do not establish layout quality.
   Verify gameplay-dependent interactions in the browser.
