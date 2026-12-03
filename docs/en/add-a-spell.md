# Add or change a spell

Start from the same **caller** as well as a similar effect. Spells are used by
[monster attacks](../../data/json/monster_special_attacks/spells.json),
[mutations](../../data/json/mutations/mutation_spells.json), and
[traps](../../data/json/spells_trap.json), not just learned casting. The
[debug template](../../data/json/debug_spells.json) is a field example, not
a balance baseline.

## Choose the effect and targeting

The [spell loader](../../src/magic/magic.cpp) maps the `effect` token to its
implementation. Read that [effect's code](../../src/magic/magic_spell_effect.cpp)
before changing `effect_str`, damage, area, or duration. These fields do not have a
single meaning across effects: a summon uses damage for quantity, while an attack
can use it for damage or healing. An area can be a blast radius, cone angle, or line
width. Verify which creatures and tiles are affected, not just which target the
caster can select.

- A `projectile_attack` can stop at an obstruction before reaching the selected tile.
  Use the actual path and impact when testing it.
- `extra_effects` uses the same [spell entry format](attach-an-enchantment.md#hit_you_effect)
  as triggered enchantments. `hit_self` redirects that child spell to the caster.
  Normally the parent effect runs first. With `WONDER` the parent instead chooses
  child spells at random and can choose the same child more than once.

## Set levels and connect the caller

For level-dependent fields such as range, set the initial value, increment, and cap
together. `min_aoe` and `max_aoe` are used; check the shape before interpreting either
as a radius. A fixed value can set the initial value and cap to the same number.
For units, rounding, and flags that randomize the result, check the accessor for the
specific field or its [level-scaling tests](../../tests/magic_spell_test.cpp).

- For a monster, follow the [Mi-go slaver](../../data/json/monsters/mi-go.json):
  a `special_attacks` entry with `type: "spell"` takes `spell_data` with the spell `id`
  and optional `min_level`, plus the attack's own `cooldown`. It does not use a player's
  progression or a top-level `spell_id`.
- Learned and granted spells have different attachment fields. Follow an existing
  [profession](../../data/json/professions.json),
  [mutation](../../data/json/mutations/mutations.json), or
  [installed implant](../../data/json/bionics.json) rather than copying the
  monster attack form.

## Verify the change

Run the [data-load check](../../tests/README.md#choose-validation-by-change), then
exercise the actual caller, a valid target, and a nearby case that should not be affected.
The [line attack test](../../tests/magic_spell_effect_test.cpp) shows how to check
the exact tiles reached. Use the level-scaling tests above for changes to progression.
