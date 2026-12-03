# Damage, projectiles, and explosions

These are inline formats, not standalone JSON definitions. Before reusing one, check which
member the containing definition reads. For example, an ammo effect reads `explosion`, and
an explosion reads `fragment`, whose `impact` is a damage instance.

## Damage instance

Supply one damage unit, an array of units, or an object with a `values` array. Use more than
one unit when an attack deals different damage types:

```json
{
  "values": [
    { "damage_type": "bash", "amount": 10 },
    { "damage_type": "cut", "amount": 4, "armor_penetration": 2 }
  ]
}
```

### Damage unit

Set `damage_type` and `amount`. `armor_penetration` is a flat reduction in applicable
armor; `armor_multiplier` scales the armor that remains. Their defaults are `0` and `1`.
Use the [damage loader](../../src/game/damage.cpp) for optional modifiers and to
check how inherited units are matched.

### Damage types

Use the string tokens in the [damage type mapping](../../src/game/damage.cpp).
An in-game damage label is not necessarily the JSON token.

## Projectiles

Set `impact` to a [damage instance](#damage-instance) and `range` to an integer. Omitted
`speed` defaults to `1000`. The [projectile loader](../../src/projectile.cpp)
also reads `aimedcritbonus`, `aimedcritmaxbonus`, and `proj_effects`.

## Explosions

Use `damage` and `radius` for the blast and an optional `fragment` object for the
[projectile](#projectiles). Set `fire` separately to spawn fire fields. Include an
integer `damage` or a `fragment` object so the [loader](../../src/explosion.cpp)
selects the current format instead of looking for legacy `power`.

`fragment_effect` entries are ignored unless they specify a nonempty `effect`, positive
`odds` (one chance in that many hits), and positive `max_turns`. Set `min_turns` to the lower
bound of the effect duration. For working nested examples, start with an
[ammo effect](../../data/json/ammo_effects.json) that has an `explosion`.

## Ammo effects

Start from a [shipped ammo effect](../../data/json/ammo_effects.json) and trace its ID
to the ammo or weapon that supplies it. The [`ammo_effect` loader](../../src/item/ammo_effect.cpp)
supports fields, [explosions](#explosions), flashbangs, and EMP. Some IDs are also
read directly by the engine. A new ID does not acquire special behavior by resembling
an existing name; search for the exact ID before renaming or reusing one.

- Use `trail` for a field along the flight path and `aoe` for fields around the impact.
  Their `chance` values are percentages **per eligible tile**, not one roll for the
  whole effect. `aoe.radius` and `radius_z`, not `size`, control where the field can land.
- `check_sees` checks line of sight **from the impact tile** to a candidate field tile,
  not from the shooter. `check_passable` filters each candidate tile. Neither condition
  gates the separate explosion, flashbang, or EMP. See the [impact code](../../src/projectile.cpp).
- `aoe.size` contributes to the [turret safety margin](../../src/vehicle/turret.cpp).
  Check it separately when changing a hazardous field's footprint.

Use the [data-load check](../../tests/README.md#choose-validation-by-change) and verify
the affected projectile in game or in a focused combat test. Check a clear shot and an
impact near obstructed tiles if the effect depends on terrain.
