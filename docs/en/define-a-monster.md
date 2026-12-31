# Define a monster

Start from a comparable [`MONSTER`](../../data/json/monsters). Changing an ID does not change
which locations select it; use [monster groups](control-monster-spawns.md) for that.

## Attacks, effects, and attitudes

Choose a real attack definition or a configured actor in
[monster special attacks](../../data/json/monster_special_attacks). An attack actor can have
its own cooldown, targeting, and applied effects. Check the caller rather than assuming a
basic melee behavior applies to an actor. A spell attack uses [`spell_data`](add-a-spell.md).

For basic melee `attack_effs`, trace the [damage handler](../../src/monster.cpp) and verify
the effect on a successful damaging hit. Entries roll independently. Effect duration,
chance, and the part targeted are separate choices; see [status effects](apply-a-status-effect.md).

Use [monster factions](../../data/json/monster_factions.json) to establish attitudes.
Check the pair in the direction the acting monster uses, and test actual behavior. NPC faction
relations are [defined separately](define-an-npc.md#faction-membership-and-relations).

Verify the attack can be selected and that it fails where it should, including cooldown,
distance, immunity, or obstruction if those are relevant.

## Zombie encounter escalation

Attraction zombies recruit allies to a detected enemy's last known position. The shrieker,
screecher, and banshee have 12-, 20-, and 30-tile activation ranges and recruit within 20, 30,
and 40 tiles respectively. Their shriek volumes are 120, 130, and 140, and each shriek
recharges in 20 seconds. Screechers call 2–4 zombies every 60 seconds, up to 12 in a
lifetime. Banshees call 4–6 every 45 seconds, up to 24.
Sonic reinforcements arrive 12–24 tiles from the caller along traversable terrain. A visible
arrival needs at least 18 tiles of separation from the player. Darkness and concealment still
affect detection. Spent reinforcement budgets persist through evolution, unloading,
and resurrection.

| Creature          | Evolution family | Ability                                                                                                                                              |
| ----------------- | ---------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| Cadaver assembler | Medical          | Every 5 seconds, heals up to eight injured allies within 8 tiles for 5 HP each, most injured by percentage first.                                    |
| Skeletal guardian | Skeletal brute   | Every 5 seconds, wards allies within 6 tiles for 8 seconds. The ward reduces remaining bash, cut, stab, and bullet damage by 25% after armor.        |
| Frenzied brute    | Zombie brute     | Every 15 seconds, gives allies within 10 tiles 12 seconds of 50% faster offensive special attack recovery.                                           |
| Conduit zombie    | Electrical       | Every 10 seconds, empowers allies within 8 tiles for 12 seconds. Their ordinary melee attacks deal 6 additional electrical damage before resistance. |
| Brood zombie      | Fat zombie       | Releases two flesh-raptors within 1–3 tiles every 20 seconds, up to eight in a lifetime.                                                             |
| Fragmenting brute | Zombie brute     | On death, releases up to two gasbag crawlers and one gasbag impaler within 2 tiles. Necromancers cannot raise its corpse.                            |
| Supply sergeant   | Soldier          | Calls 2–3 temporary spectral soldiers within 2–5 tiles every 30 seconds, up to 12 in a lifetime.                                                     |

Support pulses affect other allied zombies on the same level with a clear path between
them. Buffs refresh their duration.

Corpses decay without getting up on their own. A corpse that naturally becomes a zombie
corpse can become a target for necromancy. Zombie necromancers and skeletal liches can raise
eligible corpses within 15 tiles. They build charge per caster and can spend it on any target
within reach. Health, corpse damage, and burns affect the base cost, which doubles for each
prior resurrection of that zombie. Casters skip bodies that cost more than 6,000 points.
Destroying a corpse, pulping it, or butchering it prevents resurrection.

The `REVIVES` flag makes a zombie type eligible for necromancy. `NO_NECRO` excludes a type
even if it has `REVIVES`. Zombie necromancers and skeletal liches have `NO_NECRO`, so they
stay dead once killed. Skeletal liches are a skeletal brute evolution outcome.

Hulks and skeletal juggernauts can slam the ground when they detect an enemy within 4 tiles.
The slam costs 200 moves and recharges in 30 seconds. Traversable ground within 3 tiles
becomes unstable for 15 seconds, increasing movement cost into affected tiles by 50%.
The two creatures that use the slam ignore the field's movement cost.
