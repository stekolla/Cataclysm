# Merchant migration

Commercial stock is now generated from a `merchant` definition and stored per NPC as item
instances. The saved state retains depleted quantities, rolled merchandise, currency, initialized
mission stock, and the next restock time. The original trade window, dialogue actions, and NPC
credit are shared with the existing NPC interaction code. See the
[merchant definition and pricing guide](balance-merchant-prices.md) for the schema and an example.

## Migrated inventory

The group names below identify the sources already used by the corresponding shops. The migration
keeps the custom price profiles on Owen, the lumbermill, the chemist, the scrap trader, the Hub
technicians, and the Tacoma specialists.

| NPC or class                             | Base stock group                | Pricing                         | Unlocks or variants                                                                                                         | Currency        |
| ---------------------------------------- | ------------------------------- | ------------------------------- | --------------------------------------------------------------------------------------------------------------------------- | --------------- |
| Owen Mercer                              | `NC_EVAC_SHOPKEEP_misc`         | Hardware prices                 | `owen_hardware_with_tacoma_stock` after the Tacoma class change and next restock                                            | Merch           |
| Lumbermill manager                       | `lumbermill_shop_stock`         | Lumbermill prices               |                                                                                                                             | Faction default |
| Scrap trader                             | `scrap_trader_stock`            | Salvage prices                  |                                                                                                                             | Faction default |
| Cabin chemist                            | `cabin_chemist_sell`            | Chemistry prices                |                                                                                                                             | Faction default |
| Tacoma workshop scrapper                 | `tacoma_workshop_sell`          | Workshop prices                 |                                                                                                                             | Merch           |
| Tacoma scavenger                         | `tacoma_scavenger_sell`         | Scavenger prices                | `tacoma_scavenger_sell_expanded`                                                                                            | Merch           |
| Tacoma crop overseer                     | `tacoma_crop_overseer_sell`     | Farm prices                     | `tacoma_crop_overseer_sell_expanded`, `tacoma_crop_overseer_sell_greenhouse`                                                | Merch           |
| Tacoma bartender                         | `tacoma_bartender_sell`         | Bar prices                      | `tacoma_bartender_sell_expanded`                                                                                            | Merch           |
| Tacoma clinic nurse                      | `tacoma_clinic_nurse_sell`      | Clinic prices                   | `tacoma_clinic_nurse_sell_expanded`                                                                                         | Merch           |
| Rebecca Stein                            |                                 | 100% retail                     | Commercial, advanced and experimental CBMs plus adaptive, overdrive, regenerative, accumulator and repulsor project modules | Hub coin        |
| Isabel Torres                            |                                 | 100% retail with item overrides | Beam, heat, plasma, discharge, arc, pulse and gravity. Arc, pulse and gravity are also eligible while active                | Hub coin        |
| Hub intercom                             | `NC_ROBOFAC_INTERCOM_trade`     | Standard                        |                                                                                                                             | Hub coin        |
| Hub surface merchant                     | `NC_ROBOFAC_FREE_MERCHANT_misc` | Standard                        |                                                                                                                             | Merch           |
| TCL head scientist                       | `NC_ROBOFAC_INTERCOM_trade`     | Standard                        |                                                                                                                             | Faction default |
| Hunter and Tacoma hunter-class residents | `NC_HUNTER_misc`                | Standard                        | Includes randomly generated hunters                                                                                         | Faction default |
| Exterminator                             | `NC_EXTERMINATOR_misc`          | Standard                        |                                                                                                                             | Faction default |
| `NC_BARTENDER`                           | `NC_BARTENDER_misc`             | Standard                        | Class default                                                                                                               | Faction default |
| `NC_JUNK_SHOPKEEP`                       | `NC_JUNK_SHOPKEEP_misc`         | Standard                        | Class default                                                                                                               | Faction default |
| Survivor cop                             | `NC_CITY_COP_misc`              | Standard                        |                                                                                                                             | Faction default |
| Brigitte LaCroix                         | `NC_BONE_SEER_misc`             | Standard                        |                                                                                                                             | Faction default |
| Homeless broker                          | `homeless_broker_sell`          | Standard                        |                                                                                                                             | Faction default |
| Arsonist                                 | `NC_ARSONIST_STOCK`             | Standard                        |                                                                                                                             | Faction default |
| Claire Isherwood                         | `NC_ISHERWOOD_CLAIRE_misc`      | Standard                        |                                                                                                                             | Faction default |
| Eddie Isherwood                          | `NC_ISHERWOOD_EDDIE_misc`       | Standard                        |                                                                                                                             | Faction default |
| Jack Isherwood                           | `NC_ISHERWOOD_JACK_misc`        | Standard                        |                                                                                                                             | Faction default |

## Behavior changes

- The legacy wealth and carry-volume merchandise limits are gone. Legacy distributions use twelve
  rolls per restock. Legacy collections generate one batch using their authored quantities and
  nested probabilities. Legacy shops use the standard 140% retail and 40% purchase percentages.
- The lumbermill's existing fixed collection is regular stock. Existing curated rolls keep their
  probabilities. The Hub's three weighted CBM groups have dedicated guaranteed merchant collections
  with one of each previous offering. The original weighted groups remain available for loot.
- Hub mission stock is available on the next trade interaction. Existing Tacoma class changes
  select an expanded catalog when regular stock next refreshes.
- Hub coins and Merch are the two faction currencies currently configured. Migrated shops have
  explicit refusals matching their prior commercial currencies. Merch found as an ordinary item
  outside a Merch-using faction can still be traded as a commodity where the purchase policy allows.
  Till replenishment retains the old faction-wealth formula until an explicit count is authored.
- `NPC_MISSION_SHOPKEEP` still controls existing stationary AI and dialogue behavior. NPCs with that
  mission and no defined stock use ordinary barter or their existing service interactions.
  The hunter, arsonist, chemist, and TCL head scientist were already eligible for random class
  selection. Their class defaults carry the same merchant references for generated NPCs.
- Saves from the previous system stored merchandise and personal possessions together. They
  initialize a separate shop on the first trade and retain their existing personal inventory.
  The old save format does not identify which carried items came from shop stock.
