import type {
    Bounds,
    Cell,
    CellChange,
    Layer,
    MapDocument,
    Placement,
    PlacementChange,
    Point,
    Save,
    Segment,
} from "./api";

export const pointKey = ({ x, y }: Point) => `${x},${y}`;
export const bounds = (
    a: Point,
    b: Point,
): Bounds => [Math.min(a.x, b.x), Math.min(a.y, b.y), Math.max(a.x, b.x), Math.max(a.y, b.y)];
export const contains = ([x1, y1, x2, y2]: Bounds, { x, y }: Point) => x >= x1 && x <= x2 && y >= y1 && y <= y2;

export function* rectangle([x1, y1, x2, y2]: Bounds, outline = false): Generator<Point> {
    for (let y = y1; y <= y2; y++) {
        for (let x = x1; x <= x2; x++) {
            if (!outline || x === x1 || x === x2 || y === y1 || y === y2) yield { x, y };
        }
    }
}

export function* line(a: Point, b: Point): Generator<Point> {
    let { x, y } = a;
    const dx = Math.abs(b.x - x);
    const dy = -Math.abs(b.y - y);
    const sx = x < b.x ? 1 : -1;
    const sy = y < b.y ? 1 : -1;
    let error = dx + dy;
    while (true) {
        yield { x, y };
        if (x === b.x && y === b.y) break;
        const twice = 2 * error;
        if (twice >= dy) {
            error += dy;
            x += sx;
        }
        if (twice <= dx) {
            error += dx;
            y += sy;
        }
    }
}

export const neighbors = [[0, 1], [1, 0], [-1, 0], [0, -1]] as const;
export function flood(start: Point, read: (p: Point) => Cell | undefined, layer: Layer): Point[] {
    const first = read(start);
    if (!first || first.locked) return [];
    const queue = [start];
    const seen = new Set<string>([pointKey(start)]);
    for (let i = 0; i < queue.length; ++i) {
        for (const [dx, dy] of neighbors) {
            const point = { x: queue[i].x + dx, y: queue[i].y + dy };
            const key = pointKey(point);
            if (seen.has(key)) continue;
            seen.add(key);
            const cell = read(point);
            if (cell && !cell.locked && cell[layer] === first[layer]) queue.push(point);
        }
    }
    return queue;
}

type ChangeSet = Map<string, Map<string, CellChange>>;
type PlacementSet = Map<string, Map<string, PlacementChange>>;
type State = { cells: ChangeSet; placements: PlacementSet };
type Transaction = { label: string; before: State; after: State };
type OwnedCell = Point & { doc: MapDocument; segment: Segment };
export type EditingPlacement = Placement & { editKey?: string };
export const placementKey = (p: EditingPlacement) => p.editKey ?? `${p.kind}:${p.index}`;

function coordinateStart(value: unknown): number | undefined {
    if (typeof value === "number" && Number.isInteger(value)) return value;
    if (Array.isArray(value) && value.length === 2 && value.every(Number.isInteger)) return Math.min(...value);
}

export function placementMarker(placement: Placement, local: Point): boolean {
    if (["faction_owner", "faction_owner_character"].includes(placement.kind)) return false;
    const anchor = (near: unknown, far: unknown) => {
        const start = coordinateStart(near);
        if (start === undefined) return;
        return Math.max(0, Math.min(start, coordinateStart(far) ?? start));
    };
    const data = placement.data;
    const x = anchor(data?.x, data?.x2);
    const y = anchor(data?.y, data?.y2);
    return x === undefined || y === undefined ? placement.index === undefined : local.x === x && local.y === y;
}

export class Editor {
    documents = new Map<string, MapDocument>();
    segments: Segment[] = [];
    private changes: State = { cells: new Map(), placements: new Map() };
    private past: Transaction[] = [];
    private future: Transaction[] = [];
    private nextPlacement = 0;
    private ownership = new Map<string, OwnedCell>();
    extent: Bounds | null = null;

    setSegments(segments: Segment[], documents: MapDocument[]) {
        this.documents = new Map(documents.map(doc => [doc.key, doc]));
        this.segments = segments;
        this.ownership.clear();
        this.extent = null;
        for (const segment of segments) {
            const doc = this.documents.get(segment.key);
            if (!doc || !doc.width || !doc.height) continue;
            const far = { x: segment.x + doc.width - 1, y: segment.y + doc.height - 1 };
            const old: Bounds | null = this.extent;
            this.extent = old
                ? [
                    Math.min(old[0], segment.x),
                    Math.min(old[1], segment.y),
                    Math.max(old[2], far.x),
                    Math.max(old[3], far.y),
                ]
                : bounds(segment, far);
            for (let y = 0; y < doc.height; ++y) {
                for (let x = 0; x < doc.width; ++x) {
                    const key = pointKey({ x: x + segment.x, y: y + segment.y });
                    if (!this.ownership.has(key)) this.ownership.set(key, { x, y, doc, segment });
                }
            }
        }
    }

    owner(p: Point) {
        return this.ownership.get(pointKey(p));
    }

    points() {
        return Array.from(
            this.ownership.values(),
            cell => ({ x: cell.x + cell.segment.x, y: cell.y + cell.segment.y }),
        );
    }

    read(p: Point): (Cell & { placements: EditingPlacement[] }) | undefined {
        const owner = this.owner(p);
        if (!owner) return;
        const cell = owner.doc.cells[owner.y]?.[owner.x];
        if (!cell) return;
        const pending = this.changes.placements.get(owner.doc.key);
        const placements = pending
            ? cell.placements.filter(placement => {
                return placement.index === undefined || !pending.has(placementKey(placement));
            })
            : cell.placements;
        const staged = pending
            && Array.from(pending.entries()).flatMap((
                [editKey, change],
            ) => (change.data && change.data.x === owner.x && change.data.y === owner.y
                ? [{ ...change, data: change.data, editKey }]
                : [])
            );
        const change = this.changes.cells.get(owner.doc.key)?.get(pointKey(owner));
        return { ...cell, ...change, placements: staged?.length ? [...placements, ...staged] : placements };
    }

    apply(changes: Iterable<CellChange>, label: string): string[] {
        const cells = new Map(this.changes.cells);
        const blocked = new Set<string>();
        const touched = new Map<string, Map<string, CellChange>>();
        let modified = false;
        for (const change of changes) {
            const owner = this.owner(change);
            const cell = owner?.doc.cells[owner.y]?.[owner.x];
            if (!owner || !cell) continue;
            if (cell.locked) {
                blocked.add(cell.locked);
                continue;
            }
            const { key } = owner.doc;
            let segment = touched.get(key);
            if (!segment) {
                segment = new Map(cells.get(key));
                touched.set(key, segment);
            }
            const coord = pointKey(owner);
            const prior = segment.get(coord);
            const next: CellChange = { x: owner.x, y: owner.y };
            const terrain = change.terrain === undefined ? prior?.terrain : change.terrain;
            const furniture = change.furniture === undefined ? prior?.furniture : change.furniture;
            if (terrain !== undefined && terrain !== cell.terrain) next.terrain = terrain;
            if (furniture !== undefined && furniture !== cell.furniture) next.furniture = furniture;
            if (next.terrain === prior?.terrain && next.furniture === prior?.furniture) continue;
            modified = true;
            if (next.terrain === undefined && next.furniture === undefined) segment.delete(coord);
            else segment.set(coord, next);
        }
        for (const [key, changes] of touched) {
            if (changes.size) cells.set(key, changes);
            else cells.delete(key);
        }
        if (modified) this.commit({ ...this.changes, cells }, label);
        return [...blocked];
    }

    placement(p: Point, placement: EditingPlacement | undefined, kind: string, data?: Record<string, unknown>, at = p) {
        const source = this.owner(p);
        const target = this.owner(at);
        if (!source || !target || (!data && !placement)) throw new Error("Select a valid placement and destination.");
        if (placement && placement.index === undefined && !placement.editKey) {
            throw new Error("This placement is derived from mapgen and cannot be edited directly.");
        }
        const locked = this.read(p)?.locked ?? this.read(at)?.locked;
        if (locked) throw new Error(locked);
        const placements = new Map(this.changes.placements);
        const stage = (key: string, id: string, change?: PlacementChange) => {
            const entries = new Map(placements.get(key));
            if (change) entries.set(id, change);
            else entries.delete(id);
            if (entries.size) placements.set(key, entries);
            else placements.delete(key);
        };
        const replacement = data && { ...data, x: target.x, y: target.y };
        const sameSource = source.doc.key === target.doc.key;
        if (placement) {
            const { index } = placement;
            const change = { kind: placement.kind, index };
            if (!replacement || !sameSource) {
                stage(source.doc.key, placementKey(placement), index === undefined ? undefined : change);
            } else stage(source.doc.key, placementKey(placement), { ...change, data: replacement });
        }
        if (replacement && (!placement || !sameSource)) {
            stage(target.doc.key, `new:${this.nextPlacement++}`, { kind, data: replacement });
        }
        this.commit(
            { ...this.changes, placements },
            data ? (placement ? "Edit placement" : "Add placement") : "Delete placement",
        );
    }

    private commit(after: State, label: string) {
        this.past.push({ label, before: this.changes, after });
        this.changes = after;
        this.future = [];
    }
    get undoLabel() {
        return this.past.at(-1)?.label;
    }
    get redoLabel() {
        return this.future.at(-1)?.label;
    }
    undo() {
        const entry = this.past.pop();
        if (!entry) return;
        this.changes = entry.before;
        this.future.push(entry);
    }
    redo() {
        const entry = this.future.pop();
        if (!entry) return;
        this.changes = entry.after;
        this.past.push(entry);
    }
    get dirty() {
        return this.changes.cells.size > 0 || this.changes.placements.size > 0;
    }
    payload(key: string): Save {
        const placement_changes = [...(this.changes.placements.get(key)?.values() ?? [])];
        return {
            key,
            revision: this.documents.get(key)!.revision,
            changes: [...(this.changes.cells.get(key)?.values() ?? [])],
            ...(placement_changes.length ? { placement_changes } : {}),
        };
    }
    payloads() {
        return [...new Set([...this.changes.cells.keys(), ...this.changes.placements.keys()])].map(key =>
            this.payload(key)
        );
    }
    saved(documents: MapDocument[]) {
        this.changes = { cells: new Map(), placements: new Map() };
        this.past = [];
        this.future = [];
        const next = new Map(this.documents);
        for (const doc of documents) next.set(doc.key, doc);
        this.setSegments(this.segments, [...next.values()]);
    }
}
