# Evaluate combat balance

Compare an item's intended role with alternatives already available at the same progression
point. Do not copy nominal damage alone: accuracy, attack time, armor, reach, and resource
cost can change which option is better. Use current data and tests rather than fixed snapshots.

## Melee

Use the [effective damage tests](../../tests/effective_dps_test.cpp) when changing the
calculation. To compare weapons using the current data, run a named scenario from the
[melee balance cases](../../tests/melee_balance_test.cpp):

```sh
./test integration 'Strong character using melee weapons against a kevlar zombie' --no-build
```

Compare more than one target or skill level when changing weapon data. Estimated damage per
second does not replace checking benefits such as reach and techniques or costs such as
stamina and encumbrance.

### Martial arts

Start from a comparable [shipped style](../../data/json/martialarts.json). If a
technique never appears, check both whether the style accepts the weapon and whether the
[technique's requirements](../../src/melee.cpp) pass. A weapon accepted by a style
can still fail the technique's weapon category, skill, or active-buff requirements.

`surprise_buffs` affect damage only for the current strike. They do not apply a lasting
buff or satisfy another technique's `req_buffs`. See `style_ninjutsu` for an example and
the [martial arts data tests](../../tests/martial_art_test.cpp) for checking style
compatibility. Verify a changed trigger with both an eligible and an ineligible attack;
loading the definitions does not show that the technique can be selected.

## Ranged and energy weapons

Run the [energy weapon comparison](../../tests/ranged_balance_test.cpp) against the current
data:

```sh
./test integration energy_weapon_balance_benchmark --no-build
```

The benchmark compares loaded weapons, normalized direct hits against several armor profiles,
and seeded accuracy rolls at fixed distances and skill levels. A direct-hit result is not total
damage from an explosion, field, or EMP. The accuracy sample is not a simulation of a moving
target or follow-up recoil. Check range, power per shot, ammunition logistics, and secondary
effects before tuning damage. Keep the practical tradeoffs between laser precision, plasma
damage and fuel cost, and electrical effects visible.

Use `--no-build` only with a compatible test binary. See the [testing guide](../../tests/README.md) for
building and running a focused case.
