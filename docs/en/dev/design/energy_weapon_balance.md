# Energy weapon balance

The A7 is the general-purpose precision laser. The V29 trades reach and damage for portability.
The handheld laser cannon trades precision and power for higher damage against armor. Plasma
weapons sacrifice reach and consume solid hydrogen: the XM-P fires a short burst with local
blast damage, and the PPA-5 trades three canisters per shot for much higher direct damage and a
larger blast. The XM34 retains its EMP on impact; an electrolaser conversion instead stuns targets
that take electrical damage and does not produce an EMP.

## Resistance and direct-hit comparison

The table gives **HP lost per normalized hit / hits to defeat**, before → after. It applies the
weapon's loaded damage and penetration to innate armor, then applies the damage multiplier.
It excludes accuracy, crits, grazing, wound effects, explosions, fields, and EMP. A dash means
the direct hit cannot damage the target. For the FMJ balance baseline, use the existing
`.223 Remington` load (its description says JHP, but its stats are tuned as FMJ).

| Target (HP)          | M4A1 FMJ    | M4A1 M855A1 | M107A1 M33  | V29           | A7            | Laser cannon | XM-P        | PPA-5 | XM34 |
| -------------------- | ----------- | ----------- | ----------- | ------------- | ------------- | ------------ | ----------- | ----- | ---- |
| Zombie (80)          | 40/2        | 35/3        | 95/1        | 16/5          | 25/4          | 30/3 → 45/2  | 50/2        | 165/1 | 45/2 |
| Survivor (120)       | 40/3        | 35/4        | 95/2        | 16/8          | 25/5          | 30/4 → 45/3  | 50/3        | 165/1 | 45/3 |
| Veteran (120)        | 28/5 → 34/4 | 35/4        | 95/2        | 16/8 → 13/10  | 25/5 → 22/6   | 30/4 → 45/3  | 50/3        | 165/1 | 45/3 |
| Soldier (100)        | 26/4 → 28/4 | 35/3        | 95/2        | 16/7 → 12/9   | 25/4 → 21/5   | 30/4 → 45/3  | 50/2        | 165/1 | 45/3 |
| Black-ops (120)      | 16/8 → 20/6 | 25/5 → 29/5 | 95/2        | 16/8 → 9/14   | 25/5 → 18/7   | 30/4 → 45/3  | 50/3 → 49/3 | 165/1 | 45/3 |
| Kevlar (100)         | 5/20 → 16/7 | 14/8 → 25/4 | 86/2 → 95/2 | 16/7 → 10/10  | 25/4 → 19/6   | 30/4 → 45/3  | 50/2        | 165/1 | 45/3 |
| Kevlar brute (150)   | — → 6/25    | — → 15/10   | 69/3 → 87/2 | 16/10 → 6/25  | 25/6 → 15/10  | 30/5 → 43/4  | 50/3 → 46/4 | 165/1 | 45/4 |
| Kevlar hulk (300)    | —           | — → 1/300   | 49/7 → 73/5 | 16/19 → 1/300 | 25/12 → 10/30 | 30/10 → 38/8 | 50/6 → 41/8 | 165/2 | 45/7 |
| Armored zombie (120) | —           | —           | 35/4 → 67/2 | 8/15 → —      | 17/8 → 5/24   | 23/6 → 33/4  | 48/3 → 36/4 | 165/1 | 45/3 |
| Shocker (85)         | 40/3        | 35/3        | 95/1        | 16/6          | 25/4          | 30/3 → 45/2  | 50/2        | 165/1 | —    |
| Medium turret (40)   | 28/2        | 35/2        | 95/1        | 5/8           | 14/3          | 20/2 → 42/1  | 45/1        | 165/1 | 45/1 |
| Secubot (80)         | 28/3        | 35/3        | 95/1        | 5/16          | 14/6          | 20/4 → 42/2  | 45/2        | 165/1 | 45/2 |
| Scorched (40)        | 40/1        | 35/2        | 95/1        | 5/8           | 14/3          | 20/2 → 42/1  | 45/1        | 165/1 | 45/1 |

Melee protection is unchanged, including stab resistance derived from cut. The armored zombie
already had 12 heat armor before the rebalance; it now has 24, compared with 19 for the much
higher-HP Kevlar hulk. Scorched zombies and turrets already had heat resistance. Electrical
zombies keep their immunity, and most electronic enemies remain vulnerable to electricity and
EMP. The UAFV gains some protection against both heat and electrical damage without gaining
EMP immunity. Armored mi-go gain modest heat protection; skeletal and nether creatures keep
their existing special defenses.

## Range, accuracy, and logistics

| Weapon                | Loaded range, before → after | Base dispersion, before → after | UPS/shot, before → after | Max burst: UPS / canisters after |
| --------------------- | ---------------------------: | ------------------------------: | -----------------------: | -------------------------------: |
| V29                   |                      30 → 25 |                             180 |                       20 |                        1: 20 / 0 |
| A7                    |                           30 |                        10 → 120 |                       40 |                       4: 160 / 0 |
| Handheld laser cannon |                           30 |                        90 → 175 |                  60 → 80 |                       3: 240 / 0 |
| XM-P                  |                           20 |                        60 → 170 |                       10 |                        3: 30 / 3 |
| PPA-5                 |                      30 → 14 |                        90 → 200 |                       15 |                        1: 15 / 3 |
| XM34                  |                           35 |                        10 → 125 |                       60 |                       3: 180 / 0 |

In the seeded browser benchmark, every in-range weapon scored 100% at 6 and 15 tiles
with either skill level. At 28 tiles, skill 5 exposed the differences below. At skill 10,
every in-range weapon scored 100% at 28 tiles. These are first-shot hit rates including
grazes, not rates for clean hits or complete bursts.

| Weapon                | Skill 5 hit rate at 28 tiles, before → after |
| --------------------- | -------------------------------------------: |
| M4A1 FMJ              |                                          82% |
| M4A1 M855A1           |                                          85% |
| M107A1 M33            |                                         100% |
| V29                   |                           86% → out of range |
| A7                    |                                    99% → 92% |
| Handheld laser cannon |                                    95% → 86% |
| XM-P                  |                                 Out of range |
| PPA-5                 |                           95% → out of range |
| XM34                  |                                    99% → 92% |

If every shot in a full burst lands as a normalized hit on a Kevlar brute, the A7 drops
from 100 to 60 direct damage per action, while the handheld cannon rises from 90 to 129.
The XM-P goes from 150 to 138 before blast and field damage. The M4A1 with M855A1 goes
from no direct damage to 60 per full burst.

An unmodified 1,000-charge UPS battery supplies 25 A7 shots, 12 cannon shots, or 16 XM34 shots.
On the Kevlar hulk, the heavy laser takes eight normalized hits instead of the A7's thirty:
640 UPS versus 1,200 before misses. The high-capacity replaceable battery holds 1,500 charges.
The advanced UPS holds 5,000, yields two UPS charges per stored charge, and self-recharges.
Bionic UPS integration and vehicle or grid recharge stations change uptime but do not change
the listed per-shot costs. Solar generation can make that recharge sustainable without
removing the need for batteries or a stationary power source.

For the A7, scatterer plus capacitor trades range and dispersion for 51 base heat damage at
60 UPS per shot. Focusing lens plus effective emitter gives 21 base heat damage, 42 tiles of
range, and about 28 UPS per shot. Electrolaser plus effective emitter gives 17.5 base
electrical damage, 20 tiles of range, and about 40 UPS per shot. Those attachment slots
are mutually exclusive within each slot; plasma, EMP, and magnetic guns do not gain access to
laser attachments.

The XM-P has a nominal 20-damage blast in a two-tile radius and plasma fields on the path and
at impact. The PPA-5 has a nominal 50-damage blast in a three-tile radius, fire, plasma,
and EMP. Actual blast damage falls with distance; fire, plasma fields, and EMP are separate
effects. The cannon's `(15 + 40) × 3 = 165` direct damage is shown separately from its
base-damage breakdown and does not include any secondary effects.

Weapon drops in research and military loot can include several loaded shots; lab finales
already have separate canisters. Hydrogen storage has somewhat larger solid-ammunition stacks.
An advanced chemistry recipe produces twelve canisters, enough for four cannon shots or four
XM-P bursts, from the existing hydrogen chain. It needs lab-grade chemistry, canister shells,
and an external power supply, so plasma is still less convenient to sustain than a laser.

Run the repeatable in-engine comparison with:

```sh
bash build-scripts/run-docker.sh bash -ec '
  bash build-scripts/build-preset.sh linux-tests
  out/build/linux-tests/tests/cata_test --rng-seed 1 \
    --user-dir="$(mktemp -d)" energy_weapon_balance_benchmark
'
```

It reports loaded weapon values and normalized direct hits against the targets above, plus
2,000 seeded accuracy rolls for a medium-size target at 6, 15, and 28 tiles, after 300 aim moves,
at gun and weapon skill 5 and 10. This is a controlled comparison, not a live firefight:
accuracy rolls do not simulate follow-up recoil, moving targets, or line-of-fire hazards.
