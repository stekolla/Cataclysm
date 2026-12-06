# Robotics

Choose robots that fit the location's former purpose. In civilian areas, place benign service
machines more often than haywire ones. Use security where access was restricted, not as a
substitute for ordinary service machines. None of the groups below changes existing locations.

| Role            | Suitable locations and encounters                                                                                                            |
| --------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| Consumer        | Grocers, malls, homes, and showrooms; grocery bots assist shoppers.                                                                          |
| Commercial      | Restricted office floors, service centers, and depot compounds; skitterbots and security androids guard property without military firepower. |
| Industrial      | Warehouses, freight yards, manufacturing plants, and public works; haulers move cargo and Ford Sanitron cleaners handle waste.               |
| Medical         | Hospitals and clinics; nurse bots are service machines, with defective units as occasional hazards.                                          |
| Law enforcement | Police facilities and secured civic sites; patrol, surveillance, and riot control platforms respond to intruders.                            |
| Military        | Bases and military facilities; armed platforms should not be routine civilian encounters.                                                    |
| Experimental    | Research sites such as Hub 01; use prototypes and bodyguards only where their presence fits the facility's work.                             |

Functional robots retain their original purpose. Utility robots generally leave survivors
alone, while unauthorized survivors are targets for security robots. Haywire robots are
separate monster definitions: they attack survivors and zombies but do not seek out other
robots. Grocery bots grab, haulers ram, and cleaners are slow and use ordinary melee. The
commercial security android is functional and alternates melee with a short-range shock.
Robots and zombies still fight; avoid armor that makes ordinary zombies unable to hurt them.

## Spawn groups

Use these [monster groups](control-monster-spawns.md) only after deciding that a location
should spawn a robot. The percentages select which robot appears, not whether a robot spawns.
The first listed robot is the fallback; it takes all remaining rolls.

| Group                             | Conditional distribution                        |
| --------------------------------- | ----------------------------------------------- |
| `GROUP_ROBOT_GROCERY`             | 65% normal grocery bot, 20% busted, 15% haywire |
| `GROUP_ROBOT_HAULER`              | 80% normal hauler, 20% haywire                  |
| `GROUP_ROBOT_CLEANER`             | 80% normal cleaner, 20% haywire                 |
| `GROUP_ROBOT_COMMERCIAL_SECURITY` | 60% skitterbot, 40% security android            |

## Control and salvage

The Hub robotics controller can temporarily interrupt all four new models. Haywire robots
cannot be recruited through IFF override, paid service, or ID cards. Future facility
authorization should apply to functional security robots, not haywire units. This does not
introduce facility authorization. All four leave disassemblable wrecks, not deployable robots.

Use the [robotics combat sandbox](../../build-scripts/README.md#direct-gameplay-setup) to compare
models before placing them in a location. Check player escape opportunities, friendly NPC
targeting, and zombie combat without changing global faction or balance rules.
