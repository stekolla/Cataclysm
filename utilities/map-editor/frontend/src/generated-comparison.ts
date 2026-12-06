import type { Bounds } from "./api";
import {
    emptyFloor,
    type Entity,
    type Floor,
    type GeneratedMap,
    key,
    OMT_SIZE,
    omtKey,
    type Position,
} from "./generated";

export type MapView = "a" | "b" | "difference";
export type Alignment = "absolute" | "relative";
export const changeLabels = {
    terrain: "Terrain",
    furniture: "Furniture",
    door: "Door state",
    entities: "Entity locations",
    structure: "Passability / vertical",
    added: "B only",
    removed: "A only",
    coverage: "Not captured",
} as const;
export type Change = keyof typeof changeLabels;
export type DifferenceFloor = { floor: Floor; changes: Map<string, Change[]> };

function shiftedFloor(floor: Floor, [dx, dy, dz]: Position): Floor {
    const next = emptyFloor();
    const shift = ([x, y, z]: Position): Position => [x + dx, y + dy, z + dz];
    const shiftSegment = ([x, y, z]: Position): Position => [x + dx / OMT_SIZE, y + dy / OMT_SIZE, z + dz];
    for (const tile of floor.tiles.values()) {
        const position = shift(tile.position);
        next.tiles.set(key(position[0], position[1]), { ...tile, position });
    }
    for (const entry of floor.entities.values()) {
        const [x, y] = shift(entry[0].position);
        next.entities.set(key(x, y), entry.map(entity => ({ ...entity, position: shift(entity.position) })));
    }
    for (const segment of floor.segments.values()) {
        const position = shiftSegment(segment.position);
        next.segments.set(key(position[0], position[1]), { ...segment, position });
    }
    for (const road of floor.roads.values()) {
        const position = shift(road.position);
        next.roads.set(omtKey(position[0], position[1]), { ...road, position });
    }
    for (const p of floor.unavailable.values()) {
        const position = shiftSegment(p);
        next.unavailable.set(key(position[0], position[1]), position);
    }
    for (const id of floor.footprint) {
        const [x, y] = id.split(",").map(Number);
        next.footprint.add(key(x + dx / OMT_SIZE, y + dy / OMT_SIZE));
    }
    return next;
}

export function compareGenerated(a: GeneratedMap, b: GeneratedMap, alignment: Alignment) {
    if (alignment === "relative" && (!a.origin || !b.origin)) throw new Error("Both exports need a facility origin.");
    const compatible = alignment === "relative" || a.generation.dimension === undefined
        || b.generation.dimension === undefined || a.generation.dimension === b.generation.dimension;
    const offset: Position = alignment === "relative" && a.origin && b.origin
        ? [(a.origin[0] - b.origin[0]) * OMT_SIZE, (a.origin[1] - b.origin[1]) * OMT_SIZE, a.origin[2] - b.origin[2]]
        : [0, 0, 0];
    const [dx, dy, dz] = offset;
    const bBounds: Bounds = [b.bounds[0] + dx, b.bounds[1] + dy, b.bounds[2] + dx, b.bounds[3] + dy];
    const bounds: Bounds = [
        Math.min(a.bounds[0], bBounds[0]),
        Math.min(a.bounds[1], bBounds[1]),
        Math.max(a.bounds[2], bBounds[2]),
        Math.max(a.bounds[3], bBounds[3]),
    ];
    const floors = new Map(
        [...new Set([...a.floors.keys(), ...[...b.floors.keys()].map(z => z + dz)])].sort((x, y) => y - x).map(z =>
            [z, {
                a: a.floors.get(z),
                b: (() => {
                    const floor = b.floors.get(z - dz);
                    return floor && offset.some(Boolean) ? shiftedFloor(floor, offset) : floor;
                })(),
            }] as const
        ),
    );
    const footprintMatches = compatible && a.bounds.every((n, i) => n === bBounds[i])
        && [...floors.values()].every(({ a, b }) =>
            (a?.footprint.size ?? 0) === (b?.footprint.size ?? 0)
            && [...(a?.footprint ?? [])].every(id => b?.footprint.has(id))
        );
    const commonEntities = new Set([...a.capturedEntities].flatMap(([kind, before]) => {
        const after = b.capturedEntities.get(kind);
        return after && (before === after || before === "captured" || after === "captured") ? [kind] : [];
    }));
    const empty = emptyFloor();
    const differences = new Map<number, DifferenceFloor>();
    function difference(z: number): DifferenceFloor {
        if (!compatible) throw new Error("Absolute comparison requires the same dimension.");
        const previous = differences.get(z);
        if (previous) return previous;
        const left = floors.get(z)?.a ?? empty;
        const right = floors.get(z)?.b ?? empty;
        const floor = {
            tiles: new Map([...left.tiles, ...right.tiles]),
            entities: new Map([...left.entities, ...right.entities]),
            segments: new Map([...left.segments, ...right.segments]),
            roads: new Map([...left.roads, ...right.roads]),
            unavailable: new Map([...left.unavailable, ...right.unavailable]),
            footprint: new Set([...left.footprint, ...right.footprint]),
        };
        const changes = new Map<string, Change[]>();
        const entitySignature = (entries: Entity[]) => {
            const counts = new Map<string, number>();
            for (const entity of entries) {
                if (!commonEntities.has(entity.kind)) continue;
                const id = JSON.stringify([entity.kind, entity.id]);
                counts.set(id, (counts.get(id) ?? 0) + (entity.count ?? 1));
            }
            return JSON.stringify([...counts].sort());
        };
        for (const [id, tile] of floor.tiles) {
            const x = left.tiles.get(id);
            const y = right.tiles.get(id);
            const changed: Change[] = [];
            if (!x || !y) {
                const other = x ? right : left;
                changed.push(
                    other.footprint.has(omtKey(tile.position[0], tile.position[1]))
                        ? "coverage"
                        : x
                        ? "removed"
                        : "added",
                );
            } else {
                if (x.terrain !== y.terrain) changed.push("terrain");
                if (x.furniture !== y.furniture) changed.push("furniture");
                if (x.door !== y.door) changed.push("door");
                if (
                    x.passable !== y.passable || JSON.stringify(x.vertical.labels) !== JSON.stringify(y.vertical.labels)
                ) changed.push("structure");
                if (entitySignature(left.entities.get(id) ?? []) !== entitySignature(right.entities.get(id) ?? [])) {
                    changed.push("entities");
                }
            }
            if (changed.length) changes.set(id, changed);
        }
        const value = { floor, changes };
        differences.set(z, value);
        return value;
    }
    return { bounds, floors, offset, bBounds, compatible, footprintMatches, commonEntities, difference };
}
