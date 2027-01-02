# Dusk appliance components

The glass refrigerator and glass freezer share cabinet geometry. The generator uses the authored views
as pixel references. The [packer](composition.py) extracts shared bases, palette changes
and detail layers. The game composes those variants into 32 × 32 frames during atlas loading.

- The [front view generator](finish/interiors/generate.mjs) draws a shared housing and layers
  the chamber and shelves, glass reflections, handle, and indicator. Power changes the
  chamber, glass and hardware colors. The freezer adds a frost detail and uses a distinct
  indicator when powered.
- The [directional view generator](appliance_views.py) draws the side profile and condenser
  back as separate views. The two cabinets share those bodies, and a power indicator overlays
  the housing. The west profile mirrors the east profile and its indicator.

[Facing registration](facings.py) packs the front, west, north, and east in that order.
For a new state, keep the view's footprint and hardware placement consistent. Author a new
component where the state changes a visible part. For an appliance with a different shape,
draw its own housing and reuse components that still fit.

Run the [local atlas generator](generate.py) from the checkout root to make a candidate
without installing it. Check all four faces and available states against the reference
artwork. For a source refactor, compare the full RGBA pixels, including transparent areas.
