# Add or change an enchantment

Use an enchantment to share a character or equipment effect across sources without
reimplementing it. Start from an existing [enchantment](../../data/json/enchantments.json)
and trace where it is attached. For example, `ENCH_UNCANNY_DODGE` is a named enchantment
used by the [installed bionic](../../data/json/bionics.json). Items, mutations, effects,
and bionics do not all use the same attachment field or accept the same conditions.

## Activation and effects

In `conditions`, use IDs from the [condition definitions](../../data/json/enchantment_conditions.json).
All listed conditions must pass; an empty list adds no condition. For new definitions, use
this array rather than the older `has` and `condition` keys. Choose conditions the source can
satisfy: for example, `WORN` applies to an item, not an installed bionic. The
[condition checks](../../src/enchantments/enchantment.cpp) also reject conditions
incompatible with particular values.

- Use `ench_effects` with `{ "effect": "<effect ID>", "intensity": 1 }` to apply a status effect
  while the enchantment is active. Use `mutations` to grant traits. Do not have a granted
  mutation supply an enchantment that grants the same trait again, even indirectly.
- Use `immune_effects` or `immune_fields` for immunity. Effect immunity prevents applying
  a new effect; it does not clear a preexisting effect.
- `fake_items` adds items to the crafting inventory rather than placing them in the world.
  `emitter` references a field emitter.
- For behavior switches, reuse [enchantment flags](../../data/json/enchantment_flags.json).
  Unlike ordinary item flags, these use `enchantment_flag`, and may grant parent flags
  or cancel conflicting flags.

### `hit_you_effect`

`hit_you_effect` runs when the affected character lands a melee hit; `hit_me_effect` runs
when the character is hit. Both take spell entries. Give each entry a spell `id`.
`hit_self` targets the caster instead of the other participant, and `once_in` is the chance
denominator (default `1`). Optional `message` and `npc_message` describe a successful
trigger. See the [spell entry loader](../../src/magic/magic.cpp) for spell-level fields.

For periodic triggers, use `intermittent_activation.effects`: each entry has a duration
`frequency` and a `spell_effects` object or array of spell entries. It is a random trigger
interval, not a promise to fire at an exact elapsed time.

## Change a value

Look up the ID in the [value definitions](../../data/json/enchantment_values.json),
then trace the caller to see what the base value represents. Use `add` for a flat change
and `multiply` for a fractional change: `0.1` adds ten percent of the base, not one tenth
of the final value. A value must allow the modifier with `can_add`, `can_mult`, or
`can_max`; callers can also apply their own bounds or rounding. Check how modifiers
combine from multiple sources rather than testing only one.

When a value has suffixes, their order follows the definition; it is not interchangeable.
For example, `CLIMATE_CONTROL_COOLING_ARM_L` selects a branch for cooling and a particular
body part. Code evaluating a specific case should ask for the most specific value so the
[suffix and parent logic](../../src/enchantments/enchantment_value.cpp) can apply broader
modifiers where appropriate.

### Scale from a character value

Use the ID from the [character value definitions](../../data/json/character_value.json)
in a conditional amount such as `"add": { "val": "strength", "per": 2 }`. The ID is
`strength`, not the backing C++ selector `STR`. `min_value` and `max_value` bound
the result, not the character's state. Check units in the
[reader](../../src/character_value.cpp): for example, bionic power is read in
kilojoules. Do not rely on `var_value` for new definitions: the current reader
overwrites that result with the hardcoded selector's value, including zero for `NONE`.

## Define special vision

`special_vision` takes IDs from the [vision definitions](../../data/json/enchantment_vision.json),
not from `enchantment_flag`. The vision's filters determine which creatures match; test
one match and one near miss when changing them. Set `show_normal` to use the normal sprite.
Otherwise provide `vision_desc`, either a single fallback description and tile or an array
with one entry for each monster size. See the [vision loader](../../src/enchantments/enchantment_vision.cpp)
for the supported filters.

## Verify the change

Run the [data-load check](../../tests/README.md#choose-validation-by-change) for definition
changes. Use a named case under [enchantment tests](../../tests/enchantment_test.cpp)
to check when the effect starts and stops and whether it combines as intended. A loaded
definition alone does not establish that the source activates it or that a caller uses it.
