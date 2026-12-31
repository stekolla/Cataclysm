# Robotics manufacturing plant layout

This roadside special is a 72×48 ground floor with a matching roof on all six tiles.
Directions below use the canonical north rotation; the driveway, rooms, and roof rotate together.
The six overmap terrain IDs use the prefix `robotics_manufacturing_plant_`.

| Tile | Area                                  | Points of interest                                                 |
| ---- | ------------------------------------- | ------------------------------------------------------------------ |
| NW   | Machining and receiving               | Cutting benches, raw stock, glazed security test cell              |
| NC   | Powered assembly                      | Drive components, fitting stations, wheeled chassis                |
| NE   | Electronics and assembly              | Diagnostic benches, locked core store, safe, roof ladder           |
| SW   | Loading and dispatch                  | Freight apron, receiving doors, reject staging                     |
| SC   | Quality control                       | Mobility course, charging bays, teardown room, engineering offices |
| SE   | Chassis assembly and staff facilities | Fitting benches, lockers, washroom, staff entrance                 |

The road meets the southwest freight apron. Incoming parts travel north to machining
and east through powered assembly. The chassis line turns back toward the mobility
course and the loading end of the plant. A central cart aisle bypasses the enclosed
tests. Employees enter from the southeast. A service lane on the east runs north
to electronics. The ladder near the final powered assembly station reaches the shared
roof at `(54, 4)` measured from the northwest corner.

The test cell houses a security android. The adjacent course uses a grocery bot to
test turns around the supports and docking at the charging bays. Neither requires
a mission. See [robotics populations and loot](robotics.md#robotics-manufacturing-plant)
for the reward and encounter rules and [ground and roof mapgen](../../data/json/mapgen/robotics_manufacturing_plant.json)
for exact placements.
