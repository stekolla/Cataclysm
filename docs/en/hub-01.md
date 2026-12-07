# Hub 01

Hub 01 is the surviving staff of a pre-Cataclysm research laboratory. Its priorities are
protecting its personnel, infrastructure, and research capacity. The Ancillia are associated
traders, scouts, contractors, and other specialists, not staff with unrestricted knowledge
or access. Check [faction data](../../data/json/npcs/factions.json) and
[shipped Hub dialogue](../../data/json/npcs/robofac) before changing either group.

## Access and services

Visitors initially deal with the intercom and prove useful before gaining access or trade.
Keep restricted laboratory knowledge local. The Free Merchants' supply relationship does
not make them part of Hub 01. Change access and service unlocks deliberately; a new staff
member should not duplicate an established quest or service just to justify their presence.

- [Xenoscience](../../data/json/npcs/robofac/NPC_Dr_Miriam_Cohen.json): Cohen assigns and receives the investigations. They are not automatic intercom assignments.
- Robotics: Command and Control sends the player to a robotics service center for a control
  module. Fletcher sells the controller during and after the assignment. Reporting unlocks his
  recon drone kit (including its receiver) and his Spare Parts assignment for three sensor modules.
  He sells the bodyguard during and after A Better Bodyguard. The drone is optional for Eyes in the Dark, which
  recovers a survey recorder from a small office. Self-Sustaining Systems recovers a prototype
  core from a sewage treatment plant; reporting unlocks Fletcher's self-repair android.
  After Command and Control and either outcome of A Better Bodyguard, Sokolov offers Force
  Projection. Authorize the [automated logistics depot](robotics.md#automated-logistics-depot)
  and report to her for six Hub coins. After reporting, Fletcher sells the laser TALON and its
  power cells; accepting the assignment does not issue or unlock either item. Beyond Our Engineering
  and The Living Circuit directly unlock the assault and discharge androids, respectively, without
  separate robotics trials. Fletcher trades in Hub coins. Each unlocked design has one unit per
  standard restock, and he stocks 120 power cells at a time once they are unlocked.
- [Cybernetics](../../data/json/npcs/robofac/cybernetics_missions.json): paid surgery and later stock tiers unlock through assignments. Completing the conventional program does not unlock hybrid stock.
- [Energy weapons](../../data/json/npcs/robofac/energy_missions.json): conventional assignments pay and unlock stock rather than directly granting weapons. Check prototype replacement and reporting through shipped dialogue.

## Change the staff or layout

Use the [staff classes and outfits](../../data/json/npcs/robofac/NC_HUB_STAFF.json) and
[static headquarters mapgen](../../data/json/mapgen/robofachq_static.json). Read the current
placements instead of maintaining a second roster. Preserve the distinctions between
administration and security, habitation and support, and restricted research. Keep security
posts and staff in places consistent with their duties.

Check named NPCs in the generated HQ and verify affected services through dialogue and
progression, including state before access is earned.
