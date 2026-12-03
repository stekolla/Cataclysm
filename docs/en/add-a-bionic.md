# Add or change a bionic

An installed implant and the item that installs it are separate definitions. Start from an
existing [implant](../../data/json/bionics.json) and its
[CBM item](../../data/json/items/bionics.json), or the
[Hub 01 modules](../../data/json/items/bionics_hub.json). Check both definitions
when changing an implant's behavior, availability, or installation.

## Installed implant

Use `type: "bionic"` for the implant. Define its power use, occupied body-part slots, and
effects here. The physical item's `weight` and `volume` do not reserve bionic slots; use
`occupied_bodyparts` with pairs such as `["torso", 1]`.

- `required_bionics` lists implants that must already be installed. `included_bionics` lists
  implants installed along with this one. Set `included` on a component that is not installed
  separately; it does not need its own CBM item.
- Power costs take units such as `"10 kJ"`. `act_cost` and `deact_cost` apply when toggling;
  `react_cost` is the recurring draw at the interval specified by `time`. Fuel options are item
  IDs, and `remote_fuel_draw` is a power cost, not a boolean.
- Use [enchantments](attach-an-enchantment.md) for effects that already have a data-driven mechanism.
  Some implant effects are implemented in C++ or Lua. Trace a comparable implant before
  inventing a field. See the [loader and consistency checks](../../src/bionics.cpp)
  for supported fields.
- For an implant that uses a fake weapon item, set `fake_item`. `BIONIC_GUN` fires that
  item and `BIONIC_WEAPON` wields it. Do not set both flags; the consistency check warns
  about the combination.

## Paired item definition

Use `type: "BIONIC_ITEM"` for the installable module. A standalone implant needs an item
with the **same ID**, even if the implant is faulty. Alternate modules can have their own item
IDs and set `bionic_id` to the installed implant's ID; that does not replace the same-ID item.
The [CBM item loader](../../src/item_factory.cpp) defaults `bionic_id` to the item ID.

Start from an existing CBM base such as `bionic_general`. Set `difficulty` for surgery,
`is_upgrade` for a conversion module, and `installation_data` to the matching data item's ID
when the module has one. Use the usual item fields for prices, physical properties, and
description.

## Loot and surgery

- Classify obtainable modules in the [bionic loot groups](../../data/json/itemgroups/bionics.json):
  commercial, advanced, experimental, or post-Cataclysm. Keep included components, faulty
  implants, and debug modules out of public loot. Experimental modules use restricted loot;
  Hub 01 hybrids use the post-Cataclysm group and their own research and clinic stock.
- Decide surgery difficulty separately from scarcity. It represents the work needed to
  integrate the implant, not the loot tier or the price. Alternate physical modules can have
  a different difficulty from the standard CBM.
- A clinic service uses the NPC surgeon's skills and charges a fee. An AutoDoc selects
  an operator at the station; matching `installation_data` sets a minimum competence, not an
  automatic success. When supplies are needed, they come from the character who starts the AutoDoc.

## Verify the change

For module definitions and loot, use the data-load test and the
[bionic loot case](../../tests/bionics_test.cpp):

```sh
./test data game_data_loads_and_finalizes --no-build
./test data bionic_surgery_loot_classifies_core_modules --no-build
```

For surgery, power consumption, save/load, or removal, choose a case that covers the affected
behavior in the same [test file](../../tests/bionics_test.cpp). Follow the
[testing workflow](../../tests/README.md#choose-validation-by-change) if the binary needs
rebuilding or the change needs a playable world.
