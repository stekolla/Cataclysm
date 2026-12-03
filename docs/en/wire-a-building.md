# Wire a building

Electric grids are electric connections within a building, similar to how all parts of a vehicle
share battery power.

## Grid equipment

Currently, only the following furniture interacts with an electric grid:

- Mounted solar panel (like the one on top of the Evac Center) produces energy
- Mounted battery stores energy - when examining it, you receive information about power in a given
  battery and in the whole grid.
- Battery charger works like vehicle battery charger/recharging station. Place rechargeable
  batteries or items containing them into the recharger and power will be drained from mounted
  batteries to recharge those.
- You can use voltmeter to
  - tell electric grid connections
  - check amount of energy stored
  - extend electric grid connections
- Ovens work like hotplates, but with charges equal to charges of the grid
- Jumper cable connector connects a vehicle to an electric grid. To use, connect the jumper cable to
  the vehicle and then to the connector. Once connected, the vehicle and the grid will share power
  for most purposes, but will usually charge/discharge their own batteries before sending them
  through the connector
- Fridges
- Floor lamp
- Electric Kiln
- Food Dehydrator
- Food Processor
- Vaccuum Sealer
- Arc Welder
- Electric Forge
- Electrolysis Kit

## Grid size

For the purposes of an electric grid, a building is made out of overmap tiles (the tiles you see on
the map opened with 'M' key, on the local map they are 24x24 tiles). Most city buildings have
individual electric grids. For example, a house with a roof and a basement, with a solar panel on
the roof, oven on the floor and a battery in the basement, will allow using the oven with the energy
from the battery charged by the panel. Use a voltmeter to connect adjacent overmap tiles or join
two grids directly. Jumper cables are for connecting a grid and a vehicle.

## Power crafting furniture

For furniture that supplies a powered crafting tool, define a pseudo-item with the
`USES_GRID_POWER` flag. Set the furniture's `crafting_pseudo_item` to that item ID. For example:

```json
{
  "id": "fake_oven",
  "copy-from": "fake_item",
  "type": "TOOL",
  "name": { "str": "oven" },
  "sub": "hotplate",
  "max_charges": 1000,
  "flags": ["USES_GRID_POWER"]
}
```

And the oven furniture uses it as:

```json
"crafting_pseudo_item": "fake_oven"
```

## Add a grid to a location

Give an [overmap special](place-a-location-on-the-overmap.md) the `ELECTRIC_GRID` flag to connect its
adjacent overmap tiles, including adjacent floors. City buildings receive this flag automatically.
Place the equipment in the mapgen for the intended floors. The
[evac shelter definition](../../data/json/overmap/overmap_special/specials.json) is a
worked example. Test the location in a fresh world and use a voltmeter to verify that the
generator, battery, and powered equipment are on the same grid.
