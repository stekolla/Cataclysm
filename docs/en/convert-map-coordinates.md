# Convert map coordinates

Typed coordinates encode both **origin** and **scale**. A map-square point relative to the reality
bubble (`tripoint_bub_ms`) is not an absolute map-square point (`tripoint_abs_ms`), an absolute
submap (`tripoint_abs_sm`), or an overmap terrain tile (`tripoint_abs_omt`). Use
[typed types](../../src/coordinates.h) to keep incompatible positions out of the same arithmetic.

## Change origin or scale

- Use `abs_to_bub` and `bub_to_abs` for the player's reality bubble. For a different map
  instance, use [`abs_to_map_local` and `map_local_to_abs`](../../src/map/map.h), which use
  that map's loaded-grid origin. A bubble position is not a stable identity across bubble
  shifts. Its z coordinate is already absolute.
- To change scale, use `project_to` rather than dividing coordinates by a tile count.
  Use `project_remain` when you need both the larger tile and offset within it, and
  `project_combine` to recombine them. Preserve the z level.
- Use a relative offset, not a second absolute coordinate, when adding a displacement. Keep
  raw points for APIs that explicitly use raw points; do not erase coordinate metadata merely
  to avoid a conversion.

## Lua

Use the typed factories or constructors in the Lua `coords` API. The same origin and scale
rules apply, but invalid combinations fail at runtime. Use `project_remain`'s two returns
together; do not reconstruct an offset by truncating coordinates yourself.

Verify a round trip on both sides of zero and at a tile boundary. For bubble-relative code,
also exercise a map origin that is not zero.
