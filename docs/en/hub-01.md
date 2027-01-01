# Hub 01

Hub 01 is a worked example of [faction and settlement design](design-a-faction-or-settlement.md).
A surviving research institution needs field contractors because it retains scientific
expertise and equipment but has lost much of its supply and production network. Every
department has a different reason to send the player outside. Successful work earns
access, restores practical capabilities and gives players reasons to come back.

The Ancillia are associated traders, scouts and contractors with limited access to what
the Hub knows. The Free Merchants supply the Hub and remain a separate faction. Use the
[faction data](../../data/json/npcs/factions.json) and
[Hub dialogue](../../data/json/npcs/robofac) to check what each group knows.

## Arrival and admission

Players can find the surface intercom on their own or follow the Free Merchants' introduction
from the Refugee Center. Return Field Data leads to Steal a Dead Man's Mind, then Light Retrieval.
Keep the interrupted field test, the convoy and the collapsed tower distinct. The intercom can
offer protective gear while the player prepares for the tower.

Reporting Light Retrieval authorizes public access and activates the elevator. Rachel Bennett
handles general trade at reception on administration level −2. The intercom directs visitors
inside. Rachel takes over the surface inventory, restock schedule and outstanding trade balance.
Her orientation points out the three public floors and lets the player choose a department.
Cohen explains the Hub's priorities if the player visits her office. Sokolov, Ward and Keller
receive new contractors independently.

## Xenoscience

Cohen assigns expeditions and receives findings. The specialists help players understand
what they saw and how to prepare. See [Cohen's dialogue and missions](../../data/json/npcs/robofac/NPC_Dr_Miriam_Cohen.json).

| Investigation           | Fieldwork                                                                                                            |
| ----------------------- | -------------------------------------------------------------------------------------------------------------------- |
| Living Contamination    | Recover ordinary blob specimens.                                                                                     |
| Collective Intelligence | Recover a brain blob specimen from a slime pit.                                                                      |
| Living Capacitors       | Meet the surface contractor, restore the link at a radio tower and deliver an indigo flower.                         |
| The Living Circuit      | Recover a conductive root junction at the point where a microlab colony has grown into electrical equipment.         |
| Anatomy of the Other    | Recover a specimen from an ordinary mi-go.                                                                           |
| Living Machines         | Recover a biomechanical device from a scout tower.                                                                   |
| Beyond Our Engineering  | Recover a control system from the large ground-floor chamber of a mi-go encampment.                                  |
| The Limits of Life      | Retrieve containment records from a concealed laboratory inside an office tower.                                     |
| Indefinite Regeneration | Recover viable shoggoth tissue from a breach on level −6 of the mutagen laboratory.                                  |
| Bury the Light          | Enter the physics microlab via its marked subway station on −2. Recover PROCEDURE 025-EPSILON from isolation on −10. |

Living Capacitors combines the former radio tower job and the first leech investigation.
The contractor follows only after the player agrees to leave, and the player can discuss
combat orders with them. Clear the signal tree, confirm the restored link at the transmitter
and recover the flower. There is a specimen beside the transmitter if the blossom is destroyed.
Escort the contractor to the Hub entrance to end the partnership and earn their favor, then
deliver the flower to Cohen. If the contractor dies, finish the work alone. The research branch
stays open, and the player's personal relationship with the contractor ends.

Each of four branches culminates in Collective Intelligence, The Living Circuit, Beyond Our
Engineering or Indefinite Regeneration. Any three completed branch reports open Bury the
Light. Its recovery supplies the scientific result for Ward's and Keller's gravitic projects.
Keep the Central Lab and the airborne mi-go ship available for a future design review.

## Robotics

Sokolov leads robotics on the east end of level −4. Fletcher trades in Hub coins. Use
[Sokolov's missions](../../data/json/npcs/robofac/NPC_Dr_Nadia_Sokolov.json),
[Fletcher's dialogue](../../data/json/npcs/robofac/NPC_Owen_Fletcher.json) and the
[robotics trials](../../data/json/npcs/robofac/robotics_trials.json) together.

| Assignment              | Expedition and result                                                                                                                                                                                                 |
| ----------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Command and Control     | Recover a control module from a robotics service center. Fletcher sells the controller during and after the assignment. Reporting opens sales of a recon drone kit with its receiver, and Fletcher's Spare Parts job. |
| Spare Parts             | Bring Fletcher three sensor modules. Salvage from ordinary exploration qualifies.                                                                                                                                     |
| Eyes in the Dark        | Recover a survey recorder from a small office. The recon drone is optional.                                                                                                                                           |
| A Better Bodyguard      | Rescue Alex Mercer from public works. Fletcher sells the bodyguard android during and after the assignment.                                                                                                           |
| Force Projection        | Authorize security at the marked automated logistics depot. Report to Sokolov for six coins to unlock purchases of the laser TALON and its power cells.                                                               |
| Self-Sustaining Systems | After Indefinite Regeneration and either outcome of A Better Bodyguard, recover a prototype core at the sewage plant to unlock Fletcher's self-repair android.                                                        |

Force Projection requires Command and Control. Either outcome of A Better Bodyguard leaves
it available. Authorization affects the marked depot and persists through reload. Verify this
at the [depot and another facility](robotics.md#automated-logistics-depot). Beyond Our
Engineering and The Living Circuit directly unlock assault and discharge androids, respectively.
Each unlocked design has one unit per standard restock. Fletcher stocks 120 TALON cells at a
time once they are unlocked.

## Cybernetics

Ward leads the clinic west of the research elevator. Successive conventional assignments
restore surgery and commercial, advanced and experimental inventory at Rebecca Stein's
supply room. Ward charges separately for surgery, including when players bring an implant
from elsewhere. The calibration assignment also earns a one-time clinic credit so the player
can use quest earnings to buy and install a useful first module, such as an Infolink.

| Assignment               | Destination and objective                                                                          |
| ------------------------ | -------------------------------------------------------------------------------------------------- |
| A Steady Hand            | Calibration case by the hospital's central surgical rooms.                                         |
| Beyond Commercial Grade  | Integration specifications in the Military Technology Development Center's basement clinical wing. |
| Experimental Medicine    | Trial records archive at the Biomedical Research Institute.                                        |
| Biological Compatibility | Adaptive polymer production unit in the Advanced Materials Laboratory impact cell.                 |
| Faster Than Thought      | High-bandwidth neural interface at the Augmentation Clinic's installation suite.                   |
| The Self-Repairing Body  | Tissue cultivation stabilizer on the Biotechnology Research Campus production floor.               |
| Power Within             | Energy conversion assembly beside the elevator hall of an underground electrical research lab.     |
| Beyond Physical Limits   | Containment assembly at the XEDRA anomaly containment facility.                                    |

Hybrid offers also require the appropriate conventional tier and xenoscience findings.
Collective Intelligence supports Biological Compatibility, Beyond Our Engineering supports
Faster Than Thought, Indefinite Regeneration supports The Self-Repairing Body, The Living
Circuit supports Power Within, and Bury the Light supports Beyond Physical Limits. Each
successful report awards the finished module as an item and opens paid replacements. Players
choose whether and when they have it installed. See
[Ward's dialogue](../../data/json/npcs/robofac/NPC_Dr_Helena_Ward.json) and
[cybernetics missions](../../data/json/npcs/robofac/cybernetics_missions.json).

## Directed energy

Keller leads the directed-energy workshop on the south side of level −4. Conventional
assignments pay coins and unlock purchases at Isabel Torres's bench. Hybrid assignments issue
a prototype and a compatible battery on acceptance. Keller provides a portable UPS if the
player lacks one. The player can keep the prototype and use any tactic to finish the job.
Isabel adds replacement stock only after a successful report.

| Assignment               | Destination and objective                                                                                                                                                  |
| ------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A Reliable Beam          | Recover a photonics assembly at the precision electronics plant's optical test station. It unlocks standard lasers, lenses and portable power.                             |
| Managing the Heat        | Recover the thermal regulator near the stairs of a military bunker basement.                                                                                               |
| Contained Fury           | Recover plasma containment equipment in the brick XEDRA lab basement.                                                                                                      |
| Controlled Discharge     | Recover a pulse generator near the controls at the Applied Physics Research Campus.                                                                                        |
| Path of Least Resistance | Disable marked haywire machines at the robot recycling facility. The Arc Rifle can chain between nearby hostiles along clear paths.                                        |
| Unstable Containment     | Clear marked undead from a junkyard vehicle recovery lane. The Concussive Pulse Rifle can reach a group with one blast.                                                    |
| Force Without Mass       | Recover an equipment case from a warehouse loading yard where a brute and hulk threaten the approach. Use the Gravitic Rifle to gain room, fight another way or slip past. |

A Reliable Beam opens the other conventional projects. Arc research needs Controlled
Discharge and The Living Circuit. Concussive Pulse needs Contained Fury and Beyond Our
Engineering. Gravitic research needs Managing the Heat and Bury the Light. Characters with
the old bunker version of Force Without Mass can finish that job and receive the same
stock unlock. See [Keller's dialogue](../../data/json/npcs/robofac/NPC_Dr_Adrian_Keller.json)
and the [directed-energy missions](../../data/json/npcs/robofac/energy_missions.json).

## Changes on return visits

Outfit existing workspaces as the player restores capabilities. Compare Ward's surgical
calibration equipment, Rao's work with the flower, Okafor's tissue station, Keller's optical
bench and the TALON inspection station before and after their corresponding reports.

Two shared milestones make collaboration visible. Restoring radio contact and reporting
depot authorization make the relay console available. Ask Maya Chen to check the link or
inspect the relay console to find the authorized depot. Completing Command and Control and
A Steady Hand lets the player ask Aisha Rahman to dispatch a carrier from the clinic supply
hatch to the receiving slot. It waits for a clear aisle, stocks the receiving bench and
returns to its dock. The packs remain clinic property.

The Hub offers 65% of base value for electronics and chemistry tools and 55% for
electronic scrap before trade adjustments. Rachel uses the same pricing as the intercom.
General procurement and specialist services remain useful after the authored assignments end.
Balance early earnings against useful equipment, access to power
or surgery, and the cost of replacing and operating the equipment later. Leave conventional
technology obtainable through independent exploration and other sources.

## Change the staff or layout

Use the [staff classes and outfits](../../data/json/npcs/robofac/NC_HUB_STAFF.json) and
[headquarters mapgen](../../data/json/mapgen/robofachq_static.json) to check placements.
Keep public research and services distinct from restricted infrastructure. Choose an
existing staff member whose responsibilities explain a service or skill. Supporting staff
can show how the Hub works without each running a shop or giving a quest.

## Gameplay acceptance

Use the [location inspection workflow](game-inspect.md) and
[browser snapshots](browser-snapshots.md) to repeat a check. Record what the player did, the
result and any fixture shortcuts. Include a natural run from first contact through admission.

1. Find the Hub directly and through the Refugee Center. Buy an item at the intercom, then
   report Light Retrieval. Verify the old trade entry closes, Rachel inherits the remaining
   stock and restock time, and players can meet any program lead without first meeting Cohen.
2. Inspect each destination's approach, objective and return route in generated maps. Check
   representative rotations and normal placement, including smaller cities. Confirm that an
   earlier visit or an existing save cannot block a required recovery. Compare mission sites
   between programs so major assignments do not send the player through a cleared facility again.
3. Play the radio tower expedition with the contractor, with a contractor who dies, and with
   the contractor unavailable. Check the transmitter and flower hand-in, loss of personal
   rewards on the solo path and access to The Living Circuit. Test two completed xenoscience
   branches and all four qualifying combinations of three for Bury the Light.
4. Verify both outcomes of the robotics rescue and depot authorization before and after
   reporting. Reload and check a second depot. Verify the console and clinic carrier with one
   prerequisite, with both orders of completion and after reload. Try blocking the carrier's
   route and check that it resumes without spawning a duplicate.
5. Buy a working first loadout for each applied program after admission and its initial
   milestone. Include power or surgery in the price. Try paid surgery on a found implant.
   Complete each hybrid trial without its prototype, check Isabel's display before reporting
   and after reporting, and check the stock after restock. Retrieve the Gravitic Rifle trial's
   case with the creatures still alive.
6. Return after the last assignment. Compare Rachel's offer with another merchant for the same
   salvage, then spend the proceeds at a specialist bench. Check that any outstanding missions
   from an older save still have a route to completion and cannot award the same reward twice.
