# Make a vehicle part

Start with a shipped part that does the same job. A `vehicle_part` defines the
installed component; `item` points to the inventory item used to install it and
returned on removal. Follow the [wheel definitions](../../data/json/vehicleparts/wheel.json)
for an example that ties together the item, mount location, and installation,
removal, and repair requirements. To change where a part appears on a stock
vehicle, edit the [prototype](define-a-stock-vehicle.md#vehicle-prototypes).

## Flags and behavior

The [part loader](../../src/vehicle/veh_type.cpp) reads some settings only
when the part has the matching flag. For example:

- The kitchen unit in [crafting parts](../../data/json/vehicleparts/crafting.json)
  uses `CRAFTER` to provide `integrated_tools`. It also uses `FAUCET` for separate
  water access; listing a tool does not confer that function.
- The water purifier in the same file uses `CONVERTER` to draw input from the
  vehicle's tanks and store the output in its tanks. It does not process nearby
  liquid or inventory items.
- The [rotating lights](../../data/json/vehicleparts/lights.json) show how
  to configure a rotating beam and change only its starting phase in a derived part.

`damage_reduction` is a flat reduction, not a percentage. A specific damage
type overrides `physical` or `non_physical`, which override `all`. `breaks_into`
controls debris when the part is destroyed, not what normal removal returns;
it takes an [item group](make-a-loot-group.md).

## Directional shapes

`shapes` generates concrete part IDs by appending `_<direction>` to the base ID
or abstract ID. Follow [metal wings](../../data/json/vehicleparts/wings.json):
an abstract `wing_metal` generates `wing_metal_left`, among other parts. A
derived definition must specify its own shapes; `copy-from` alone does not
generate derived IDs. When `looks_like` is set, the loader appends the same
suffix unless the shape overrides it. Use the generated IDs in the prototype.

## Verify the change

Run the [data-load check](../../tests/README.md#choose-validation-by-change).
Install the part in its intended slot, exercise the feature it adds, and check
repair and removal requirements. For a directional part, load the prototype
and check the intended orientations. For an integrated tool, check a recipe
that needs the tool rather than just confirming the part can be installed.
