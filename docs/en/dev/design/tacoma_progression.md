# Tacoma: development progression

The [character foundation](tacoma_characters.md) places nine residents on the unbuilt
ranch map. Players can find Tacoma independently or get directions through Owen
Mercer's prospectus mission. Joan Calder sells basic agricultural supplies on arrival.

## Calvin's projects

Talk to Calvin Rusk to pick individual projects. The work can overlap, and most
projects have no prerequisites. The optional Occupied Lumbermill lead is still
available while the barn project is active.

| Project                        | Prerequisite                     | Delivery                             | Merch | Result                                                                                    |
| ------------------------------ | -------------------------------- | ------------------------------------ | ----: | ----------------------------------------------------------------------------------------- |
| Make the Barn Livable          | None                             | 40 planks                            |    24 | Closes off drafts and fits out the barn with beds. Tacoma supplies the bedding.           |
| Prepare the Fields             | None                             | 40 seeds of one accepted staple crop |    10 | Prepares both field blocks and unlocks Joan's field improvement project.                  |
| Secure Clean Water             | None                             | 12 steel pipes                       |    12 | Finishes the well and its hand pump (58) and adds fireplaces (66).                        |
| Complete the Sawmill           | None                             | One electric motor                   |    10 | Finishes the mill and roof (58), brings in Otis, and adds vehicles and palisade sections. |
| Open the Clinic                | None                             | Two matching first-aid kits          |    24 | Opens the dispensary and inpatient ward, with roofs (50).                                 |
| Equip the Vehicle Workshop     | None                             | One arc welder                       |    12 | Opens the workshop (60), builds the tool shed (59) and outhouse (68), and adds vehicles.  |
| Establish Scavenger Operations | Discuss team equipment with Rhea | Two two-way radios                   |     8 | Builds the depot and roof (49), enables Rhea's trade, and adds an ambulance and a barber. |
| Open the Bar                   | Make the Barn Livable            | One brewing still                    |     2 | Opens the bar and brewery, with roofs (51), and brings in Lou and the patron.             |

Joan's **Improve the Fields** project pays 5 Merch for 30 units of liquid fertilizer.
**Build the Greenhouse** follows it, paying 16 Merch for 30 glass sheets. The finished
greenhouse (52) has a glass roof. These projects do not depend on other buildings, and
Joan's new stock arrives on her normal restock.

## Services

- The clinic opens with full medical stock. Nina offers paid treatment at the existing
  80/200 Merch rates. Her **Recruit a Physician** mission pays 24 Merch for an anesthesia
  kit. Dr. Rane then offers the existing implant installation and removal services.
- Benji trades tools and vehicle parts after the workshop opens; he does not offer a
  vehicle repair service. Leon's lumber service is unchanged.
- Rhea occupies the same spot before and after the depot opens. She offers the expanded
  stock once the depot opens. Lou also offers the full selection from opening day.
- The separate blanket, hotplate, yeast, and flashlight deliveries are retired. The
  combined projects retain the beds, ward, brewery, and expanded merchant stock.

The workshop owns the finished shed, outhouse, and all parked vehicles on tile 61.
The sawmill does not place temporary versions of the workshop buildings over them.

## Personal stories

These stories are independent of construction and of one another:

- **The Bitter Harvest:** Ask Marta about her health. Ruth, Joan, and Calvin have
  optional leads. The receiving ledger in the grain store lets Calvin withdraw the
  bad shipment; the player chooses how he warns the residents and receives 6 Merch.
- **The Carpenter's Secret:** Ask Eddie about his experience and visit the marked
  west fence tile. The loose brace is visible there, but the objective tracks
  arriving at the tile, not examining a particular square. Help Eddie with
  fabrication or two planks for 3 Merch, or send him to Samir for 2 Merch.
- **The Last Seeds:** Ask Ruth about her grandfather. The damaged shed points to a
  second cache. The seed tin is required and the planting book is optional. Ruth
  shares ten Keene bean seeds.

## Regional stories

- **The Third Man:** Ask Rhea about the risks of a run after the depot opens.
  Barton has a separate entrance to the shipping office; killing its occupants is
  not an objective. The lifting docket can stand on its own or support Lyle's
  account. The two resolutions affect Rhea's trust and award the Barton goggles.
- **A Fair Share:** After the fields are ready, ask Dale about the workers' shares.
  Compare the field, camp, and Refugee Center tallies in any order. Calvin posts
  whichever compromise the player proposes. It does not change construction costs
  or add a standing wage system.
- **The First Surplus:** After the fields are ready, ask Joan about the yield.
  Calvin marks the closed Alder scale lane; Inez offers two ways to open it.
  Once Owen confirms, the lane is cleared and he carries small lots of staple
  seeds, flour, and beans from his next normal restock. His hardware inventory
  remains. Tacoma offers larger seed lots, more varieties, and farm supplies.

## Community stories

**One More Night:** Once the bar opens, ask Lou about the crews and stay a little
longer. His stories reflect whether the bad grain was withdrawn, how the crew
settled its share, whether the west fence was repaired, and whether the well
opened. Eddie and the patron at the bar have follow-up conversations. The scene
does not move any residents, gate bar services, or award items.

**A New Home:** Calvin can still agree to take Dana and Pablo, and the couple can
make plans to move. They remain at the Refugee Center. Pablo's acceptance
acknowledges the loss of their pregnancy and does not claim that they have arrived.

To complete this story safely, dialogue would need an identity-preserving
relocation effect. Mapgen places new NPCs; it cannot move the two existing
characters with their missions, inventory, and relationships. NPC positioning
can update overmap ownership, but dialogue has no way to resolve the two
originals by persistent character ID and safely coordinate an active or unloaded
move for both. The smallest reusable effect should validate both destinations
before moving either character, update the active map and overmap indexes, and
record arrival only on success. A save/reload test should verify that both
originals retain their state and that neither is duplicated. The same effect
could move other recruits from the Refugee Center to established settlements.

## Save compatibility

Validate on a fresh game. Already-generated Tacoma tiles and partially completed or
retired missions are not migrated. Earlier completions do not retroactively grant
the flags used for the project menu and its dependencies. The grain store and loose
brace do not appear on ranch tiles generated before the personal stories were added.
Dropped evidence can be picked up again; permanently destroyed evidence is not replaced.
