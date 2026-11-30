# Hub 01 — Population and institutional design

_Cataclysm: Fault Lines — population pass, November 2026_

Status: implemented interior roster. This supplements [the faction profile](hub_01.md); it does not replace the established research progression.

## Intent

Turn the existing headquarters into an inhabited research institution. The player should be able to understand how the Hub functions even without taking another assignment. Scientists work with colleagues, engineers and technicians; administrators keep the institution running; medical and domestic staff support a residential workforce. The scientific leads remain important without personally performing every gameplay service.

Preserve the Hub's institutional priority of protecting its personnel, knowledge, infrastructure and research capability. Its long-term ideology, relationship with the Old Guard and the mainframe's wider agenda remain open. Avoid making every character a quest giver, merchant or source of scientific exposition. Professional identity, ordinary relationships and personal experiences are as important as the technological rewards.

The population uses the existing architecture, including 76 beds on the habitation floor. Eight generic guards remain on the three principal floors. The represented population is not a canonical total; additional staff and operations are implied behind restricted doors and on inaccessible levels.

## Boundaries

- Populate levels -2, -3 and -4 only. Do not add surface NPCs, subway NPCs or mainframe/utility-level NPCs.
- The surface intercom, Free Merchant caravan, Ancillia and defenses are unchanged. No new automated defenses were added to the visitor approach.
- The receptionist on -2 is the narrative identity of the intercom operator. Keep the mechanical intercom NPC and introductory missions intact.
- Scientific leads keep their quests; Fletcher, Torres and Stein take over departmental sales. Ward keeps specialist surgical services.
- General trade stays with the intercom. The remaining stock and restock timer belong to that NPC. Giving Haddad her own shop would introduce a second stock roll at clearance rather than transfer that inventory.
- No existing-save migration, dynamic schedules, new reputation systems, new questlines, economic rebalancing, fabrication mechanics or major map redesign.
- Use static placement and existing NPC/dialogue mechanisms. Current research staff should be present from generation; the existing access gate determines when the player can reach them.

## Organization

| Function                      | Principal personnel                      | Responsibility                                                                                           |
| ----------------------------- | ---------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| Institutional leadership      | Director Cohen                           | Research priorities, scientific coordination, institutional continuity                                   |
| Operations and administration | Martin Hale                              | Procurement, staff support, facility operations; coordinates rather than commanding research or security |
| Xenoscience                   | Cohen and five specialists               | Foundational investigations and scientific interpretation                                                |
| Applied research              | Sokolov, Keller, Ward                    | Robotics, energy systems and cybernetics                                                                 |
| General medicine              | Aisha Rahman, Claire Dawson              | Routine care for personnel; Ward retains specialist surgery                                              |
| Computing and facilities      | Victor Lin, Tomas Novak, Samir Desai     | Critical infrastructure; other workers implied rather than physically represented                        |
| Security                      | Ulysses Rourke, Erin Walsh               | Defense, access and containment coordination                                                             |
| Residential support           | Rosa Alvarez, Miriam Patel, Eleanor Shaw | Food, residential operations and references                                                              |

The Ancillia remain independent external contractors. The AI is an operational and analytical partner; do not invent a new hierarchy or settle its broader authority beyond existing lore.

## Interior population

| Level | Existing named | New named | Generic security | Generic civilian | Total |
| ----- | -------------: | --------: | ---------------: | ---------------: | ----: |
| -2    |              3 |         6 |                4 |                0 |    13 |
| -3    |              2 |         8 |                1 |                1 |    12 |
| -4    |              5 |        14 |                3 |                2 |    24 |
| Total |             10 |        28 |                8 |                3 |    49 |

Counts exclude the existing surface NPCs, automated defenses and off-map implied workforce. The ten existing named interior staff comprise nine scientific personnel and Rourke. The 28 new named characters have individual biographies in `data/json/npcs/robofac/`. Reuse the ten existing biographies, not duplicate replacements.

## Master roster

Repeated surnames do not imply family relationships.

### Administration and security — -2

| Character                                                                        | Status   | Role / gameplay responsibility                                                                                                     |
| -------------------------------------------------------------------------------- | -------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| [Dr. Miriam Cohen](../../../../../data/json/npcs/robofac/NPC_Dr_Miriam_Cohen.md) | Existing | Director; xenoscience missions                                                                                                     |
| [Dr. Lena Voss](../../../../../data/json/npcs/robofac/NPC_Dr_Lena_Voss.md)       | Existing | Mi-go research advice                                                                                                              |
| [Ulysses Rourke](../../../../../data/json/npcs/robofac/NPC_Ulysses_Rourke.md)    | Existing | Head of security                                                                                                                   |
| [Rachel Bennett](../../../../../data/json/npcs/robofac/NPC_Rachel_Bennett.md)    | New      | Receptionist and communications coordinator; Visitor orientation; narrative identity of the intercom operator. No trade or quests. |
| [Martin Hale](../../../../../data/json/npcs/robofac/NPC_Martin_Hale.md)          | New      | Operations manager; Institutional operations context; no initial quests or services.                                               |
| [Leila Haddad](../../../../../data/json/npcs/robofac/NPC_Leila_Haddad.md)        | New      | Procurement officer; explains supply arrangements and directs visitors to general trade at the surface intercom.                   |
| [Daniel Cho](../../../../../data/json/npcs/robofac/NPC_Daniel_Cho.md)            | New      | Administrative coordinator; No service or quest; institutional records and personal context.                                       |
| [Erin Walsh](../../../../../data/json/npcs/robofac/NPC_Erin_Walsh.md)            | New      | Security lieutenant; Security procedures and context; no new missions.                                                             |
| [Curtis Bell](../../../../../data/json/npcs/robofac/NPC_Curtis_Bell.md)          | New      | Armorer; Security equipment context; no public armory merchant.                                                                    |
| Generic security officer × 4                                                     | Generic  | Retained security posts                                                                                                            |

### Habitation and support — -3

| Character                                                                        | Status   | Role / gameplay responsibility                                                                                                          |
| -------------------------------------------------------------------------------- | -------- | --------------------------------------------------------------------------------------------------------------------------------------- |
| [Dr. Elias Mercer](../../../../../data/json/npcs/robofac/NPC_Dr_Elias_Mercer.md) | Existing | Blob research advice                                                                                                                    |
| [Dr. Anton Weiss](../../../../../data/json/npcs/robofac/NPC_Dr_Anton_Weiss.md)   | Existing | Anomalous physics advice                                                                                                                |
| [Rosa Alvarez](../../../../../data/json/npcs/robofac/NPC_Rosa_Alvarez.md)        | New      | Head cook; Everyday life and food context; no new food merchant.                                                                        |
| [Jamie Foster](../../../../../data/json/npcs/robofac/NPC_Jamie_Foster.md)        | New      | Kitchen assistant; Community flavor; no services.                                                                                       |
| [Eleanor Shaw](../../../../../data/json/npcs/robofac/NPC_Eleanor_Shaw.md)        | New      | Librarian and scientific information specialist; Library orientation and reference context; no new book merchant or training mechanics. |
| [Miriam Patel](../../../../../data/json/npcs/robofac/NPC_Miriam_Patel.md)        | New      | Residential services coordinator; Residential life and personnel welfare context; no accommodation service.                             |
| [Victor Lin](../../../../../data/json/npcs/robofac/NPC_Victor_Lin.md)            | New      | Mainframe systems engineer; Computing and AI context; no access to restricted levels.                                                   |
| [Tomas Novak](../../../../../data/json/npcs/robofac/NPC_Tomas_Novak.md)          | New      | Facilities engineer; Infrastructure context; no utility quests or service.                                                              |
| [Samir Desai](../../../../../data/json/npcs/robofac/NPC_Samir_Desai.md)          | New      | Maintenance technician; Maintenance and everyday life; no new repair service.                                                           |
| [Natalie Brooks](../../../../../data/json/npcs/robofac/NPC_Natalie_Brooks.md)    | New      | Security officer, off duty; Personal perspective on security and life in the Hub; no quest.                                             |
| Generic off-duty employee × 1                                                    | Generic  | Communal area                                                                                                                           |
| Generic security officer × 1                                                     | Generic  | Elevator post                                                                                                                           |

### Robotics — -4

| Character                                                                          | Status   | Role / gameplay responsibility                                                                                    |
| ---------------------------------------------------------------------------------- | -------- | ----------------------------------------------------------------------------------------------------------------- |
| [Dr. Nadia Sokolov](../../../../../data/json/npcs/robofac/NPC_Dr_Nadia_Sokolov.md) | Existing | Robotics quests                                                                                                   |
| [Dr. Isaac Bennett](../../../../../data/json/npcs/robofac/NPC_Dr_Isaac_Bennett.md) | New      | Robotics engineer; Mechanical robotics context; no sales or additional quests.                                    |
| [Maya Chen](../../../../../data/json/npcs/robofac/NPC_Maya_Chen.md)                | New      | Controls engineer; Robot autonomy and controller explanations; no new control mechanics.                          |
| [Owen Fletcher](../../../../../data/json/npcs/robofac/NPC_Owen_Fletcher.md)        | New      | Robotics workshop technician; Takes over existing robot, controller and TALON power cell purchasing from Sokolov. |

### Energy weapons — -4

| Character                                                                            | Status   | Role / gameplay responsibility                                                               |
| ------------------------------------------------------------------------------------ | -------- | -------------------------------------------------------------------------------------------- |
| [Dr. Adrian Keller](../../../../../data/json/npcs/robofac/NPC_Dr_Adrian_Keller.md)   | Existing | Energy research quests                                                                       |
| [Dr. Sophie Laurent](../../../../../data/json/npcs/robofac/NPC_Dr_Sophie_Laurent.md) | New      | Photonics researcher; Optical and laser research context; no sales or independent quests.    |
| [Marcus Reed](../../../../../data/json/npcs/robofac/NPC_Marcus_Reed.md)              | New      | Electrical engineer; Power and experimental energy context; no additional services.          |
| [Isabel Torres](../../../../../data/json/npcs/robofac/NPC_Isabel_Torres.md)          | New      | Fabrication technician; Takes over Keller's existing weapon, modification and related stock. |

### Medical and cybernetics — -4

| Character                                                                        | Status   | Role / gameplay responsibility                                                                        |
| -------------------------------------------------------------------------------- | -------- | ----------------------------------------------------------------------------------------------------- |
| [Dr. Helena Ward](../../../../../data/json/npcs/robofac/NPC_Dr_Helena_Ward.md)   | Existing | Cybernetics quests and surgery                                                                        |
| [Dr. Aisha Rahman](../../../../../data/json/npcs/robofac/NPC_Dr_Aisha_Rahman.md) | New      | General physician; ordinary medical context, no player treatment menu.                                |
| [Claire Dawson](../../../../../data/json/npcs/robofac/NPC_Claire_Dawson.md)      | New      | Clinical nurse; Clinical context; no independent surgery or new service.                              |
| [Dr. Julian Park](../../../../../data/json/npcs/robofac/NPC_Dr_Julian_Park.md)   | New      | Biomedical engineer; Implant engineering and integration context; no surgery or sales.                |
| [Rebecca Stein](../../../../../data/json/npcs/robofac/NPC_Rebecca_Stein.md)      | New      | Medical supply technician; Takes over Ward's existing CBM inventory and associated trade; no surgery. |

### Xenoscience support — -4

| Character                                                                            | Status   | Role / gameplay responsibility                                                                               |
| ------------------------------------------------------------------------------------ | -------- | ------------------------------------------------------------------------------------------------------------ |
| [Dr. Gabriel Okafor](../../../../../data/json/npcs/robofac/NPC_Dr_Gabriel_Okafor.md) | Existing | Shoggoth research advice                                                                                     |
| [Dr. Priya Rao](../../../../../data/json/npcs/robofac/NPC_Dr_Priya_Rao.md)           | Existing | Power leech research advice                                                                                  |
| [Nina Kovacs](../../../../../data/json/npcs/robofac/NPC_Nina_Kovacs.md)              | New      | Laboratory technician; Specimen and laboratory context; no quest.                                            |
| [Dr. Leah Morgan](../../../../../data/json/npcs/robofac/NPC_Dr_Leah_Morgan.md)       | New      | Research associate; Research process and interpretation context; no separate investigations.                 |
| [Patrick Ellis](../../../../../data/json/npcs/robofac/NPC_Patrick_Ellis.md)          | New      | Biological containment specialist; Laboratory safety and handling context; no new restrictions or mechanics. |

### Shared research and security — -4

| Character                                                                 | Status  | Role / gameplay responsibility                                                       |
| ------------------------------------------------------------------------- | ------- | ------------------------------------------------------------------------------------ |
| [Frank Ortega](../../../../../data/json/npcs/robofac/NPC_Frank_Ortega.md) | New     | Research equipment technician; Equipment maintenance context; no new repair service. |
| Generic researcher × 1                                                    | Generic | Research workspace                                                                   |
| Generic laboratory technician × 1                                         | Generic | Shared laboratory                                                                    |
| Generic security officer × 3                                              | Generic | Access and containment posts                                                         |

## Character design and relationships

Existing principal biographies remain authoritative. New supporting biographies are the characterization source for implementation; each contains a professional background, personality, relationships, dialogue topics and sample voice. Minor characters may use only a few lines, whereas Martin Hale and service personnel merit more substantial dialogue. Relationships are context, not mandatory quests or new faction conflict.

Cross-department connections include operations and research (Hale/Cohen); procurement and workshops (Haddad/Fletcher/Torres); ordinary care and specialist surgery (Rahman/Ward); facilities and computing (Novak/Lin); containment and security (Ellis/Walsh); records and references (Cho/Shaw); food and welfare (Alvarez/Patel); and shared equipment maintenance (Ortega/Desai). These should include cooperation and friendship as well as professional disagreements.

## Supporting documents

- [Generic NPC templates](hub_01_npc_templates.md): shared occupational definitions and dialogue pools.
- [Placement guidance](hub_01_placement.md): coordinates, room assignments, guard replacements and access.
