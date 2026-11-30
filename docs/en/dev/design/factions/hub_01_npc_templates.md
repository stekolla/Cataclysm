# Hub 01 — Shared NPC templates

Companion to [the population roster](hub_01_population.md). The Hub uses ordinary NPC classes,
item groups and talk topics. [Staff classes and outfits](../../../../../data/json/npcs/robofac/NC_HUB_STAFF.json)
are shared by named and generic staff. These NPCs have static posts, not schedules.

## General rules

- Inspect existing `npc`, `npc_class`, `item_group` and dialogue conventions before defining new IDs. Prefer reuse and composition over duplicate classes. Proposed labels below are design names, not mandated identifiers.
- Every Hub 01 person, named or generic, has a role title. Set `name_suffix` so it appears after their name. The surface intercom represents a device, not a person, and keeps its device label.
- Generic NPCs have generated individual names, varied appearance and appropriate clothing. Leave `name_unique` unset rather than giving several people the same fixed name.
- Named characters get stable unique IDs, names, biographies and individual dialogue. Apply occupation-specific skills and items with overrides as needed. Avoid arbitrary stat inflation or expensive combat loot on noncombatants.
- Assign internal staff and guards to `robofac`; reserve `robofac_auxiliaries` for Ancillia. The Hub starts neutral and its people use normal faction reactions. Light Retrieval grants elevator access and turret recognition; it does not change staff reputation or faction membership.
- Station NPCs at their workplaces or designated off-duty locations. No daily schedules, simulated working animations, follow mechanics or new interactions are required. Preserve NPC approachability and walkable exits.
- No generic NPC is a merchant or quest giver. Only named characters with explicitly assigned existing services should provide gameplay services.
- Dialogue should be concise and occupationally specific, with an explicit goodbye option. Prefer several alternative greetings and a few optional topics over repeating long speeches. Avoid telling the player to use backspace or forcing them through a flavor branch.
- Most personnel should not be armed. Security is the primary protective force; security staff should retain appropriate equipment without giving every character valuable gear. Off-duty security clothing may differ from duty uniforms, but verify its faction/defense behavior separately.

## Occupational profiles

| Profile               | Example class or reuse strategy                                                    | Clothing and equipment                                                 | Skills and disposition                                                                 |
| --------------------- | ---------------------------------------------------------------------------------- | ---------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| Security              | Existing `NC_ROBOFAC_SECURITY`                                                     | Existing duty equipment; use a suitable off-duty override for Brooks   | Preserve existing combat competence; watchful, professional                            |
| Scientist             | Reuse existing scientist classes and `NC_ROBOFAC_SCIENTIST_worn` where appropriate | Lab coat, jumpsuit or professional clothing; small personal items      | Scientific/intellectual specialties, modest combat skills                              |
| Laboratory technician | New shared profile if no suitable class exists                                     | Lab coat or jumpsuit, gloves and eye protection as appropriate         | Relevant laboratory and technical competence, no combat specialization                 |
| Engineer              | Existing suitable engineer/mechanic profile or Hub-specific shared profile         | Work clothing, tool belt, safety glasses, small tools                  | Electronics/mechanics/computers according to role; avoid uniformly elite skills        |
| Administration        | Reuse a noncombat civilian profile                                                 | Ordinary professional clothing, papers or personal items               | Appropriate general competence, no special combat equipment                            |
| Support               | Reuse civilian/work profiles                                                       | Practical work clothing; apron or coveralls for particular named roles | Cooking or maintenance skills only where relevant                                      |
| Medical               | Reuse clinic/medical profiles                                                      | Scrubs, coat or practical medical clothing; small ordinary supplies    | First aid appropriate to role; distinguish surgeon, physician, nurse, stock technician |
| Off-duty employee     | Reuse suitable civilian profile with varied clothing                               | Casual clothing, small personal items                                  | Plausible general competence; no new profession-specific service                       |

The static population includes eight generic guards, one generic off-duty employee, one generic
scientist and one generic laboratory technician. The civilian generic spawns use generated names.
Office staff wear ordinary professional clothing, engineers wear work clothes and protective
equipment, and laboratory and clinic staff use lab coats with role-specific gear. Office staff
and research leads carry writing supplies, workshop engineers carry basic hand tools, and
clinical staff carry a bandage. The two curated vendors keep their sale stock separate from
personal equipment. Brooks, Lin, Novak and Desai wear casual clothes off duty; Walsh uses the
existing duty loadout. Civilian staff do not start with a wielded weapon.

## Generic dialogue pools

Use these as content guidance. Implement short greeting alternatives, with an optional question about the NPC's work or the Hub and a direct exit. Do not create quest offers, undocumented claims, access changes or unapproved transactions.

| Profile               | Example greeting / flavor                                                                                                                                                                                       | Optional response topics                                           |
| --------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| Security              | “I'm on watch. Keep the passage clear.” / “If you need clearance for something, talk to Walsh.”                                                                                                                 | Who handles access; where to find reception; no classified details |
| Scientist             | “I've spent three days trying to reproduce a result from a paper written by someone who is almost certainly dead.” / “If you're looking for a department head, reception can point you in the right direction.” | Work continuing after the collapse; uncertainty; cooperation       |
| Laboratory technician | “If you're carrying a sample, talk to the researcher who asked for it.” / “I'm waiting for an instrument to finish a run.”                                                                                      | Sample preparation, calibration, shared laboratory work            |
| Engineer              | “Most of our work is keeping old equipment usable.” / “If a part can't be replaced, we need to make it last.”                                                                                                   | Maintenance and technical work; no promise of repairs              |
| Administration        | “If you're here about supplies, try Haddad.” / “We still keep records. Some habits are worth preserving.”                                                                                                       | General office functions and navigation                            |
| Support               | “The work doesn't stop because the lights are still on.” / “I used to complain about the cafeteria. Funny how things change.”                                                                                   | Everyday life and shared spaces                                    |
| Medical               | “If you need specialist implant surgery, speak to Ward.” / “The clinic serves the staff as well as visitors.”                                                                                                   | Division of clinical responsibilities; no generic treatment        |
| Off-duty              | “I'm off shift. I intend to stay that way for another half hour.” / “It's strange living where you work.”                                                                                                       | Food, books, exercise, living with coworkers                       |

Avoid assigning all possible lines to every NPC. Named staff should have their own topics and tone, derived from their biographies.

## Validation

- All IDs resolve, item groups are valid, generic names are generated, and civilian appearance does not resemble a combat unit.
- Named NPCs appear once each and retain individual dialogue; generic profiles appear only at intended counts.
- Every dialogue has a visible exit; flavor branches are escapable without backspace.
- Generic NPCs do not issue missions, duplicate merchant inventory, confer special access or reveal unestablished lore.
- In a fresh world, staff and guards start neutral regardless of clearance and react to attacks through normal faction rules. Verify elevator access and turret recognition separately.
