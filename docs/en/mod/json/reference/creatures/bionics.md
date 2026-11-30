# Bionics

> [!Warning]
> Many bionics have effects defined solely in the code and are not listed here

When adding a new bionic, if it's not included with another one, you must also add the corresponding CBM
item as described [here](#paired-item-definition). Even for a faulty bionic.

## Classifying and placing modules

The base game classifies pre-Cataclysm CBM items in `bionics_commercial`, `bionics_advanced`,
and `bionics_experimental`. These are loot groups, not rules that restrict installation.
Hub 01's hybrid implants are listed separately in `bionics_post_cataclysm`. They are research
rewards and clinic stock, not historical loot or starting equipment.
Place alternate physical modules in the same group as the implant they install. For example,
the Atomic Battery is advanced, but its Micro Reactor conversion kit is experimental.
Automatically included components, faulty implants, and debug modules do not go in the
public loot groups.

The retired Directional EMP, Internal Furnace, Infrared Vision, Weather Reader, Offensive
Defense System, Scent Vision, Internal Chronometer, and Linguistic Coprocessor were removed.
Existing saves and mods that still reference their IDs are not migrated.

| Classification | Original market                          | Where to place it                                                     | Typical difficulty |
| -------------- | ---------------------------------------- | --------------------------------------------------------------------- | ------------------ |
| Commercial     | Elective, medical or occupational use    | Clinics, hospitals, industrial sites and private bank vaults          | 1–6                |
| Advanced       | Restricted military or institutional use | Military stores, labs, specialist industry and some clinical supplies | 5–10               |
| Experimental   | Classified prototype programs            | Secure lab vaults, selected research rooms and exceptional salvage    | 8–13               |

Set difficulty by the work needed to integrate the implant, not its rarity. For example, a
Power Storage Mk. II is a restricted product, but its interface is still easy to fit. Each
point adds 20 minutes to the operation and increases anesthetic demand. Removal adds two
points for the success calculation, not for duration or anesthetic.

Use the physical item's `price` for the pre-Cataclysm product and `price_postapoc` for
present-day barter. Scarcity and utility need not track each other: an uncommon prototype
can have less resale value than a broadly useful device. Keep both descriptions consistent
with what the implant does in play.

## Surgery

NPC services use the actual surgeon's Intelligence, First Aid, Electronics, and Mechanics.
The Old Guard doctor offers general implant surgery; Tacoma's Ellis Rane specializes in it.
Fees scale with difficulty and specialist training. NPC surgeons supply their own
anesthetic. Players confirm the procedure before paying or handing over the CBM.

An AutoDoc uses the best available operator at the station, weighting First Aid, Computers,
and Electronics. Matching installation data sets a minimum competence; it cannot make an
expert worse. The initiating character supplies the data and anesthetic, even when operating
on a companion. The removal menu also lists malfunctioning implants, including those
without a recoverable module.

`PROF_MED` improves odds and reduces complications. `PROF_AUTODOC` represents specialist
training for both manual and assisted surgery and provides more protection. Even specialists
can cause malfunctions. A failed installation still fits the intended implant; a failed
removal leaves it installed. Nearby furniture can provide a `surgery_skill_multiplier`,
so a future specialist clinic can improve odds without a character-specific exception.

The following calibration uses difficulties 3, 8, and 12. It is not keyed to the loot groups.
The previous general-surgeon row used the flat service override; the other previous rows
use their actual skills with the old formula. The equipped specialist is an infrastructure
example, not an available Hub 01 service.

| Operator                                  | Previous success | Current success |
| ----------------------------------------- | ---------------- | --------------- |
| General surgeon                           | 98 / 93 / 89%    | 96 / 73 / 48%   |
| AutoDoc learner                           | 16 / 4 / 2%      | 81 / 32 / 14%   |
| Experienced AutoDoc operator              | 87 / 61 / 46%    | 98 / 84 / 65%   |
| Cybernetics specialist                    | 90 / 68 / 54%    | 99 / 93 / 82%   |
| Specialist with a 1.3 facility multiplier | 93 / 76 / 63%    | 99 / 97 / 91%   |

### Fields

| Identifier                 | Description                                                                                                                                                          |
| -------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| id                         | (_mandatory_) Unique string id                                                                                                                                       |
| name                       | (_mandatory_) In game name of the bionic                                                                                                                             |
| description                | (_mandatory_) In game description of the bionic                                                                                                                      |
| flags                      | (_optional_) Array of json flags. See [the list](../json_flags.md#bionics)                                                                                           |
| capacity                   | (_optional_) Bionic power gained from this bionic                                                                                                                    |
| act_cost                   | (_optional_) Power cost to activate bionic.                                                                                                                          |
| deact_cost                 | (_optional_) Power cost to deactivate bionic.                                                                                                                        |
| trigger_cost               | (_optional_) Power cost on triggering bionic effect.                                                                                                                 |
| kcal_trigger_cost          | (_optional_) Calorie cost on triggering bionic effect                                                                                                                |
| react_cost                 | (_optional_) How much power to consume every `time` ticks                                                                                                            |
| time                       | (_optional_) How long between consuming `react_cost` power                                                                                                           |
| stat_bonus                 | (_optional_) Array of arrays, interior array is `["STAT", integer bonus]`                                                                                            |
| fuel_options               | (_optional_) Itype Ids accepted for fueling this bionic                                                                                                              |
| fuel_capacity              | (_optional_) Charges of fuel stored by the bionic                                                                                                                    |
| fuel_efficiency            | (_optional_) Multiplier on the power generated by consuming fuel                                                                                                     |
| fuel_multiplier            | (_optional_) Multiplies the amount of fuel loaded into the bionic per charge                                                                                         |
| passive_fuel_efficiency    | (_optional_) `fuel_efficiency` but the bionic is inactive, also used for `PERPETUAL` fuels                                                                           |
| coverage_power_gen_penalty | (_optional_) multiplies `fuel_efficiency` by coverage from items of `occupied_bodyparts` and this value ( 50% bodypart coverage + )                                  |
| exothermic_power_gen       | (_optional_) If fuel not converted to power is converted to heat                                                                                                     |
| remote_fuel_draw           | (_optional_) Power draw from a connected exterior cable ( I.E. Cable Charger System )                                                                                |
| power_gen_emission         | (_optional_) [field id](../map/field_type.md) to produce while making power                                                                                          |
| weight_capacity_modifier   | (_optional_) Multiplier on weight capacity                                                                                                                           |
| weight_capacity_bonus      | (_optional_) Addition on weight capacity                                                                                                                             |
| upgraded_bionic            | (_optional_) Bionic id which can be upgraded by installing this bionic                                                                                               |
| required_bionics           | (_optional_) Array of bionic ids that are required to install it                                                                                                     |
| included_bionics           | (_optional_) Array of bionic ids given upon installing it                                                                                                            |
| included                   | (_optional_) boolean, is this bionic included by another bionic                                                                                                      |
| available_upgrades         | (_optional_) Array of bionic ids this can upgrade to                                                                                                                 |
| env_protec                 | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is environmental protection on bodypart                                       |
| bash_protec                | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is bash protection on bodypart                                                |
| cut_protec                 | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is cut protection on bodypart                                                 |
| bullet_protec              | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is ballistic protection on bodypart                                           |
| occupied_bodyparts         | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is bionic slots occupied on bodypart                                          |
| encumbrance                | (_optional_) Array of arrays, interior array is `["bodypart", integer]`, where integer is encumbrance on bodypart                                                    |
| canceled_mutations         | (_optional_) Array of trait ids which are canceled on install and prevented afterwards                                                                               |
| learned_spells             | (_optional_) Array of arrays, interior array is `["spell", integer]`, where integer is the level you learn the spell                                                 |
| enchantments               | (_optional_) Array of enchantment ids to give with the bionic                                                                                                        |
| bio_enchantments           | (_optional_) Array of inline enchantments to give with the bionic                                                                                                    |
| fake_item                  | (_optional_) Item that the bionic gives. With `BIONIC_TOOLS` it gives it as a tool, with `BIONIC_TOGGLED` it will be wielded, and with `BIONIC_GUN` it will be fired |
| can_uninstall              | (_optional_) If the bionic can be uninstalled                                                                                                                        |
| no_uninstall_reason        | (_optional_) Required with `can_uninstall`, message displayed with inability to uninstall                                                                            |
| starting_bionic            | (_optional_) If true can start with the bionic                                                                                                                       |
| points                     | (_optional_) Number of points it takes on character creation                                                                                                         |

```jsonc
{
  "id": "bio_chaos",
  "name": "Complete Chaos",
  "description": "This does a lot of things that makes little sense",
  "flags": ["BIONIC_TOGGLED", "BIONIC_NPC_USABLE", "COMBAT_NPC_USE"],
  "capacity": "100 kJ",
  "act_cost": "5 J",
  "deact_cost": "5 J",
  "trigger_cost": "5 J",
  "react_cost": "5 J",
  "kcal_trigger_cost": 5,
  "time": 1,
  "stat_bonus": [["STR", 2]],
  "fuel_options": ["gasoline"],
  "fuel_capacity": 500,
  "fuel_efficiency": 0.25,
  "fuel_multiplier": 2,
  "coverage_power_gen_penalty": 0.5,
  "passive_fuel_efficiency": 0.125,
  "exothermic_power_gen": true,
  "remote_fuel_draw": "1 kJ",
  "powergen_emission": "fd_fire",
  "weight_capacity_modifier": 2.0,
  "weight_capacity_bonus": "20 kg",
  "upgraded_bionic": "bio_chaos_v1",
  "required_bionics": ["bio_chaos_base"],
  "included_bionics": ["bio_chaos_stuff", "bio_chaos_morestuff"],
  "included": false,
  "available_upgrades": ["bio_chaos_v50"],
  "env_protec": [["eyes", 7]],
  "bash_protec": [["eyes", 3]],
  "cut_protec": [["eyes", 3]],
  "bullet_protec": [["eyes", 3]],
  "occupied_bodyparts": [["torso", 1]],
  "encumbrance": [["mouth", 10]],
  "canceled_mutations": ["ASTHMA"],
  "learned_spells": [["mint_breath", 2]],
  "enchantments": ["ENCH_UNCANNY_DODGE"],
  "bio_enchantments": [
    { "condition": "ALWAYS", "values": [{ "value": "SPEED", "multiply": 0.1 }] },
  ],
  "can_uninstall": false,
  "no_uninstall_reason": "The telescopic lenses are part of the patient's eyes now, remove them and the patient would become blind",
  "starting_bionic": true,
  "points": 1,
}
```

### Paired Item Definition

```jsonc
{
  "id": "bio_adrenaline", // Must match the bionic id exactly
  "copy-from": "bionic_general", // There are a few variants of this but this is the basic thing
  "type": "BIONIC_ITEM", // Required type
  // The rest is general item fields
  "name": { "str": "Adrenaline Pump CBM" },
  "looks_like": "bio_int_enhancer",
  "description": "Originally prescribed for emergency endocrine support, this implant stimulates the adrenal glands on demand using bionic power.",
  "price": "5200 USD",
  "price_postapoc": "220 USD",
  "weight": "250 g",
  "difficulty": 5
},
```
