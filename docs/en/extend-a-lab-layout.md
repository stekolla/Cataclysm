# Extend a lab layout

Lab layouts select nested rooms from a comparatively small set of overmap terrain IDs. Use
[lab floorplans](../../data/json/mapgen/lab/lab_floorplans.json) for the area and
[lab rooms](../../data/json/mapgen/lab/lab_rooms.json) for nested room examples.

Match the footprint and eligible connections of the floorplan. Leave the middle two border
spaces clear where the corresponding door can open; do not block those with either a nested
room or additional furniture. For a dead end or wall room, start from a shipped case with
the same open sides. Follow the [lab-specific mapgen](../../data/json/lua/mapgen/lab.lua)
for adjustments that are not visible in the JSON alone.

After loading the data, generate a fresh lab and check doors, paths between areas, and any
applicable rotation. Use [local mapgen](add-a-building-layout.md) for ordinary layout rules
and [XEDRA](xedra.md) for what a particular research site can credibly contain.
