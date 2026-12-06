# Robotics manufacturing plant layout

This roadside special is a 72×48 ground floor with a matching roof on all six tiles.
Directions below use the canonical north rotation; the driveway, rooms, and roof rotate together.
The six overmap terrain IDs use the prefix `robotics_manufacturing_plant_`.

| Tile | Area                           | Points of interest                                      |
| ---- | ------------------------------ | ------------------------------------------------------- |
| NW   | Receiving and raw materials    | Paved freight apron, forklift, loading doors, racks     |
| NC   | Component fabrication          | Lathes, drill presses, hydraulic presses, parts benches |
| NE   | Electronics assembly           | Diagnostic benches and locked module and core stock     |
| SW   | Chassis assembly               | Parallel work stations, staged chassis, roof ladder     |
| SC   | Quality control                | Mobility course, glassed-in security test, reject store |
| SE   | Engineering and administration | Workstations, technical stock, break room, lockers      |

The road meets the southwest driveway. The pavement follows the western wall to receiving;
loading doors also lead directly into chassis assembly. An employee sidewalk enters the southeast
tile from the south, and a service door enters electronics assembly from the east. Production halls
connect internally. The quality-control rooms have doors off the circulation paths, so their
occupants do not block access between halls. The ladder in chassis assembly reaches the shared roof.

Electronics assembly is a useful target for future module retrieval; quality control has space for
future test-platform encounters. Neither area requires a quest, terminal authorization, or a new
mechanic. See [robotics populations and loot](robotics.md#robotics-manufacturing-plant) for the
facility-wide budgets and [ground and roof mapgen](../../data/json/mapgen/robotics_manufacturing_plant.json)
for exact placements.
