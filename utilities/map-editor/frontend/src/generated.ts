import type { Bounds, Cell, Point } from "./api";

export type Position = [number, number, number];
type Door = "locked" | "closed" | "open";
export const entityKinds = ["monsters", "deferred_spawns", "items", "vehicles", "npcs", "fields", "traps"] as const;
export type EntityKind = typeof entityKinds[number];
export type Entity = { position: Position; kind: EntityKind; id: string; count?: number };
export type GeneratedCell = Omit<Cell, "terrain" | "furniture"> & {
    terrain: string;
    furniture: string;
    position: Position;
    installed?: string[];
    passable: boolean;
    door?: Door;
    vertical: { count: number; labels: string[] };
};
export type Segment = { position: Position; terrain: string };
export type Floor = {
    tiles: Map<string, GeneratedCell>;
    segments: Map<string, Segment>;
    roads: Map<string, Segment>;
    entities: Map<string, Entity[]>;
    unavailable: Map<string, Position>;
    footprint: Set<string>;
};
export type GeneratedMap = {
    bounds: Bounds;
    generation: Record<string, unknown>;
    artifact?: Record<string, unknown>;
    origin?: Position;
    floors: Map<number, Floor>;
    capturedEntities: Map<EntityKind, string>;
};

export function emptyFloor(): Floor {
    return {
        tiles: new Map(),
        segments: new Map(),
        roads: new Map(),
        entities: new Map(),
        unavailable: new Map(),
        footprint: new Set(),
    };
}

export const MAX_EXPORT_BYTES = 32 * 1024 * 1024;
export const OMT_SIZE = 24;
export const key = (x: number, y: number) => `${x},${y}`;
export const omtKey = (x: number, y: number) => key(Math.floor(x / OMT_SIZE), Math.floor(y / OMT_SIZE));
export const inBounds = ({ x, y }: Point, [x0, y0, x1, y1]: Bounds) => x >= x0 && x <= x1 && y >= y0 && y <= y1;

function invalid(path: string, expected: string): never {
    throw new Error(`${path}: ${expected}.`);
}

function object(value: unknown, path: string): Record<string, unknown> {
    if (!value || typeof value !== "object" || Array.isArray(value)) invalid(path, "expected an object");
    return value as Record<string, unknown>;
}

function list(value: unknown, path: string): unknown[] {
    if (!Array.isArray(value)) invalid(path, "expected an array");
    return value;
}

function coordinate(value: unknown, path: string): number {
    if (typeof value !== "number" || !Number.isInteger(value) || value < -2147483648 || value > 2147483647) {
        invalid(path, "expected a signed 32-bit integer");
    }
    return value;
}

function position(value: unknown, path: string): Position {
    const values = list(value, path);
    if (values.length !== 3) invalid(path, "expected [x, y, z]");
    return [coordinate(values[0], path), coordinate(values[1], path), coordinate(values[2], path)];
}

function id(value: unknown, path: string): string {
    if (typeof value !== "string" || !value.trim() || value.length > 256 || /[\u0000-\u001f\u007f]/.test(value)) {
        invalid(path, "expected a nonempty ID of at most 256 characters without control characters");
    }
    return value;
}

export function parseGenerated(source: string): GeneratedMap {
    if (source.length > MAX_EXPORT_BYTES) invalid("Export", "file exceeds 32 MiB");
    let data: unknown;
    try {
        data = JSON.parse(source);
    } catch {
        invalid("Export", "invalid JSON");
    }
    const document = object(data, "Export");
    if (document.format_version !== 1) invalid("format_version", "only version 1 is supported");
    const root = document.map === undefined ? document : object(document.map, "map");
    if (root.format_version !== 1) invalid("map.format_version", "only version 1 is supported");
    const generation = object(root.generation, "generation");
    const origin = generation.origin === undefined ? undefined : position(generation.origin, "generation.origin");
    const boundsData = object(root.bounds, "bounds");
    const min = position(boundsData.min, "bounds.min");
    const max = position(boundsData.max, "bounds.max");
    if (min.some((v, i) => v > max[i])) invalid("bounds", "min must not exceed max");
    const bounds: Bounds = [min[0], min[1], max[0], max[1]];
    const floors = new Map<number, Floor>();
    let remaining = 250_000;
    const entries = (value: unknown, path: string) => {
        const array = list(value, path);
        remaining -= array.length;
        if (remaining < 0) invalid("Export", "more than 250,000 floor, tile, segment, or entity records");
        return array;
    };
    const getFloor = (z: number, path: string): Floor => {
        if (z < min[2] || z > max[2]) invalid(path, "floor is outside bounds");
        let floor = floors.get(z);
        if (!floor) {
            if (floors.size >= 256) invalid("Export", "more than 256 floors");
            floor = emptyFloor();
            floors.set(z, floor);
        }
        return floor;
    };
    const cellPosition = (value: unknown, path: string) => {
        const p = position(value, path);
        if (!inBounds({ x: p[0], y: p[1] }, bounds)) invalid(path, "position is outside map-square bounds");
        return p;
    };
    entries(root.floors, "floors").forEach((raw, i) => {
        const path = `floors[${i}]`;
        const def = object(raw, path);
        const z = coordinate(def.z, `${path}.z`);
        if (floors.has(z)) invalid(`${path}.z`, "duplicate floor");
        const floor = getFloor(z, path);
        entries(def.tiles, `${path}.tiles`).forEach((raw, j) => {
            const at = `${path}.tiles[${j}]`;
            const tile = object(raw, at);
            const p = cellPosition(tile.position, `${at}.position`);
            if (p[2] !== z) invalid(`${at}.position`, "z does not match the containing floor");
            const k = key(p[0], p[1]);
            if (floor.tiles.has(k)) invalid(`${at}.position`, "duplicate tile");
            if (typeof tile.passable !== "boolean") invalid(`${at}.passable`, "expected a boolean");
            const door = tile.door;
            if (door !== undefined && door !== "locked" && door !== "closed" && door !== "open") {
                invalid(`${at}.door`, "expected locked, closed, or open");
            }
            const vertical = tile.vertical === undefined ? [] : list(tile.vertical, `${at}.vertical`);
            if (!vertical.every(label => typeof label === "string")) invalid(`${at}.vertical`, "expected strings");
            floor.footprint.add(omtKey(p[0], p[1]));
            const v = tile.visual === undefined ? undefined : object(tile.visual, at + ".visual");
            floor.tiles.set(k, {
                ...(v
                    ? {
                        visual: {
                            sprite: v.sprite ? id(v.sprite, at + ".visual.sprite") : undefined,
                            item: v.item ? id(v.item, at + ".visual.item") : undefined,
                            fallback: v.fallback ? id(v.fallback, at + ".visual.fallback") : undefined,
                            multiple: v.multiple === true,
                            access: v.access === "exposed" || v.access === "adjacent" ? v.access : "sealed",
                            part: v.part ? id(v.part, at + ".visual.part") : undefined,
                            state: v.state === "broken" || v.state === "open" ? v.state : "intact",
                            direction: typeof v.direction === "number" ? v.direction : 0,
                        },
                    }
                    : {}),
                position: p,
                terrain: id(tile.terrain, `${at}.terrain`),
                furniture: id(tile.furniture, `${at}.furniture`),
                passable: tile.passable,
                door,
                vertical: { count: vertical.length, labels: (vertical as string[]).sort() },
                symbol: "",
                warnings: [],
                placements: [],
            });
        });
    });
    entries(root.segments === undefined ? [] : root.segments, "segments").forEach((raw, i) => {
        const path = `segments[${i}]`;
        const segment = object(raw, path);
        const p = position(segment.position, `${path}.position`);
        const floor = getFloor(p[2], path);
        const k = key(p[0], p[1]);
        if (floor.segments.has(k)) invalid(`${path}.position`, "duplicate segment");
        floor.segments.set(k, { position: p, terrain: id(segment.terrain, `${path}.terrain`) });
        floor.footprint.add(k);
    });
    if (root.roads !== undefined) {
        entries(root.roads, "roads").forEach((raw, i) => {
            const path = `roads[${i}]`;
            const road = object(raw, path);
            const p = position(road.position, `${path}.position`);
            const floor = getFloor(p[2], path);
            floor.roads.set(omtKey(p[0], p[1]), { position: p, terrain: id(road.terrain, `${path}.terrain`) });
        });
    }
    const coverage = root.coverage === undefined ? {} : object(root.coverage, "coverage");
    const capturedEntities = new Map<EntityKind, string>();
    for (const kind of entityKinds) {
        if (root[kind] === undefined) continue;
        const captured = entries(root[kind], kind);
        const status = coverage[kind];
        if (typeof status === "string") {
            if (status !== "unavailable") capturedEntities.set(kind, status);
        } else if (kind === "monsters") {
            if (generation.runtime !== "native" && (generation.runtime !== undefined || captured.length > 0)) {
                capturedEntities.set(kind, "active");
            }
        } else {
            capturedEntities.set(kind, kind === "deferred_spawns" ? "stored" : "captured");
        }
        captured.forEach((raw, i) => {
            const path = `${kind}[${i}]`;
            const entity = object(raw, path);
            const p = position(entity.position, `${path}.position`);
            const floor = getFloor(p[2], path);
            const k = key(p[0], p[1]);
            let count: number | undefined;
            if (kind === "deferred_spawns" || entity.count !== undefined) {
                count = coordinate(entity.count, `${path}.count`);
                if (count <= 0) invalid(`${path}.count`, "expected a positive count");
            }
            const item = { position: p, kind, id: id(entity.id, `${path}.id`), count };
            if (kind === "vehicles" && entity.installed !== undefined) {
                entries(entity.installed, path + ".installed").forEach((raw, j) => {
                    const at = path + ".installed[" + j + "]";
                    const part = object(raw, at);
                    const [dx, dy, dz] = position(part.offset, at + ".offset");
                    const tile = floors.get(p[2] + dz)?.tiles.get(key(p[0] + dx, p[1] + dy));
                    if (!tile) return;
                    const cargo = part.cargo === undefined
                        ? []
                        : list(part.cargo, at + ".cargo").map(i => id(i, at + ".cargo"));
                    const state = part.broken === true ? "broken" : coordinate(part.hp, at + ".hp") + " HP";
                    (tile.installed ??= []).push([item.id, id(part.id, at + ".id"), state, ...cargo].join(" · "));
                });
            }
            const stack = floor.entities.get(k);
            if (stack) stack.push(item);
            else floor.entities.set(k, [item]);
        });
    }
    for (const status of ["unavailable_segments", "generated_segments"] as const) {
        if (coverage[status] === undefined) continue;
        entries(coverage[status], `coverage.${status}`).forEach((raw, i) => {
            const path = `coverage.${status}[${i}]`;
            const p = position(raw, path);
            const floor = getFloor(p[2], path);
            const k = key(p[0], p[1]);
            floor.footprint.add(k);
            if (status === "unavailable_segments") {
                floor.unavailable.set(k, p);
            }
        });
    }
    if (!floors.size) invalid("floors", "no floors to display");
    for (const floor of floors.values()) {
        floor.tiles = new Map(
            [...floor.tiles].sort(([, a], [, b]) => a.position[1] - b.position[1] || a.position[0] - b.position[0]),
        );
    }
    const artifact = root.artifact_identity === undefined
        ? undefined
        : object(root.artifact_identity, "artifact_identity");
    return {
        bounds,
        generation,
        artifact,
        origin,
        capturedEntities,
        floors: new Map([...floors].sort(([a], [b]) => b - a)),
    };
}
