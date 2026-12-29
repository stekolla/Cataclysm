import type { Bounds, Cell, Floor as MapFloor, Layer, MapDocument, Point } from "./api";
import { entityKinds, type Floor, type GeneratedMap, inBounds, key, OMT_SIZE } from "./generated";
import type { Change, MapView } from "./generated-comparison";
import { Renderer, renderPNG } from "./renderer";

const reviewPixels = 1280;

export const overlayOptions = {
    monsters: "Monsters & spawns (M / S)",
    items: "Items (I)",
    vehicles: "Vehicles (V)",
    doors: "Doors (L / C / O)",
    walkability: "Walkability (green / red)",
    segments: "Segment boundaries (blue)",
    vertical: "Vertical connections (↕)",
    roads: "Road segments (amber)",
    npcs: "NPCs (N)",
    fields: "Fields (F)",
    traps: "Traps (T)",
} as const;
export type Overlay = keyof typeof overlayOptions;

export const changeStyle: Record<Change, { color: string; symbol: string }> = {
    terrain: { color: "#ff9c92", symbol: "T" },
    furniture: { color: "#ffe68e", symbol: "F" },
    door: { color: "#a8dbff", symbol: "D" },
    entities: { color: "#ded1ff", symbol: "E" },
    structure: { color: "#f6a8e3", symbol: "P" },
    added: { color: "#a9efd1", symbol: "+" },
    removed: { color: "#ffbd87", symbol: "−" },
    coverage: { color: "#cad3da", symbol: "?" },
};

const entities = {
    monsters: ["monsters", "M", "#ff9c92"],
    deferred_spawns: ["monsters", "S", "#ffc4a7"],
    items: ["items", "I", "#ffe68e"],
    vehicles: ["vehicles", "V", "#a8dbff"],
    npcs: ["npcs", "N", "#ded1ff"],
    fields: ["fields", "F", "#a9efd1"],
    traps: ["traps", "T", "#f6a8e3"],
} as const;

function badge(
    ctx: CanvasRenderingContext2D,
    x: number,
    y: number,
    w: number,
    h: number,
    label: string,
    color: string,
) {
    ctx.fillStyle = color;
    ctx.fillRect(x, y, w, h);
    ctx.fillStyle = "#11181d";
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.font = `bold ${h * .95}px system-ui`;
    ctx.fillText(label, x + w / 2, y + h / 2, w);
}

export function drawGenerated(
    ctx: CanvasRenderingContext2D,
    floor: Floor,
    renderer: Renderer,
    origin: Point,
    visible: Bounds,
    overlays: ReadonlySet<Overlay>,
    line: number,
    changes?: ReadonlyMap<string, Change[]>,
) {
    const w = renderer.width;
    const h = renderer.height;
    const read = ({ x, y }: Point) => floor.tiles.get(key(x, y));
    const xy = (x: number, y: number) => [(x - origin.x) * w, (y - origin.y) * h] as const;
    const drawMargin = 4;
    for (const tile of floor.tiles.values()) {
        const [x, y] = tile.position;
        if (
            x < visible[0] - drawMargin || x > visible[2] + drawMargin
            || y < visible[1] - drawMargin || y > visible[3] + drawMargin
        ) continue;
        renderer.draw(ctx, { x, y }, read, ...xy(x, y));
    }
    for (const [sx, sy] of floor.unavailable.values()) {
        const tx = sx * OMT_SIZE;
        const ty = sy * OMT_SIZE;
        if (tx > visible[2] || ty > visible[3] || tx + OMT_SIZE <= visible[0] || ty + OMT_SIZE <= visible[1]) {
            continue;
        }
        const [x, y] = xy(tx, ty);
        ctx.fillStyle = "#a4afc936";
        ctx.fillRect(x, y, OMT_SIZE * w, OMT_SIZE * h);
        ctx.lineWidth = line;
        ctx.strokeStyle = changeStyle.coverage.color;
        ctx.setLineDash([line * 4, line * 3]);
        ctx.strokeRect(x, y, OMT_SIZE * w, OMT_SIZE * h);
        ctx.setLineDash([]);
        if (inBounds({ x: tx, y: ty }, visible)) {
            badge(ctx, x, y, w, h, changeStyle.coverage.symbol, changeStyle.coverage.color);
        }
    }
    if (overlays.has("walkability") || overlays.has("doors") || overlays.has("vertical")) {
        for (const tile of floor.tiles.values()) {
            const [tx, ty] = tile.position;
            if (!inBounds({ x: tx, y: ty }, visible)) continue;
            const [x, y] = xy(tx, ty);
            if (overlays.has("walkability")) {
                ctx.fillStyle = tile.passable ? "#5bea9c53" : "#ff6f6665";
                ctx.fillRect(x, y, w, h);
            }
            if (overlays.has("doors") && tile.door) {
                const color = tile.door === "locked" ? "#ff9c92" : tile.door === "closed" ? "#ffe68e" : "#a9efd1";
                badge(ctx, x, y, w / 3, h / 4, tile.door[0].toUpperCase(), color);
            }
            if (overlays.has("vertical") && tile.vertical.count) badge(ctx, x + w / 3, y, w / 3, h / 4, "↕", "#d8bbff");
        }
    }
    if (overlays.has("segments") || overlays.has("roads")) {
        ctx.lineWidth = line;
        for (const segment of floor.segments.values()) {
            const [sx, sy] = segment.position;
            const tx = sx * OMT_SIZE;
            const ty = sy * OMT_SIZE;
            if (tx > visible[2] || ty > visible[3] || tx + OMT_SIZE <= visible[0] || ty + OMT_SIZE <= visible[1]) {
                continue;
            }
            const [x, y] = xy(tx, ty);
            const width = OMT_SIZE * w;
            const height = OMT_SIZE * h;
            if (overlays.has("segments")) {
                ctx.strokeStyle = "#82d7ffb0";
                ctx.strokeRect(x, y, width, height);
            }
            if (overlays.has("roads")) {
                for (const road of floor.roads.values()) {
                    const sx = Math.floor(road.position[0] / OMT_SIZE);
                    const sy = Math.floor(road.position[1] / OMT_SIZE);
                    const tx = sx * OMT_SIZE;
                    const ty = sy * OMT_SIZE;
                    const [x, y] = xy(tx, ty);
                    const width = OMT_SIZE * w;
                    const height = OMT_SIZE * h;
                    ctx.fillStyle = "#ffbc4d36";
                    ctx.fillRect(x, y, width, height);
                    for (const [dx, dy, arrow] of [[1, 0, "←"], [-1, 0, "→"], [0, 1, "↑"], [0, -1, "↓"]] as const) {
                        if (!floor.segments.has(key(sx + dx, sy + dy))) continue;
                        const ax = tx + (dx === 1 ? OMT_SIZE : dx === -1 ? -1 : OMT_SIZE / 2);
                        const ay = ty + (dy === 1 ? OMT_SIZE : dy === -1 ? -1 : OMT_SIZE / 2);
                        if (!inBounds({ x: ax, y: ay }, visible)) continue;
                        badge(ctx, ...xy(ax, ay), w, h, arrow, "#ffbc4d");
                    }
                }
            }
            if (overlays.has("roads") && /^(road|highway|bridge|bridgehead)(_|$)/.test(segment.terrain)) {
                ctx.fillStyle = "#ffbc4d36";
                ctx.strokeStyle = "#ffbc4d";
                ctx.fillRect(x, y, width, height);
                ctx.setLineDash([line * 4, line * 3]);
                ctx.strokeRect(x, y, width, height);
                ctx.setLineDash([]);
            }
        }
    }
    const entityOverlayActive = entityKinds.some(kind => overlays.has(entities[kind][0]));
    if (entityOverlayActive) {
        for (const stack of floor.entities.values()) {
            const [tx, ty] = stack[0].position;
            if (!inBounds({ x: tx, y: ty }, visible)) continue;
            const [x, y] = xy(tx, ty);
            const present = new Set(stack.map(entity => entity.kind));
            entityKinds.forEach((kind, i) => {
                const [overlay, label, color] = entities[kind];
                if (overlays.has(overlay) && present.has(kind)) {
                    badge(ctx, x + (i % 3) * w / 3, y + (1 + Math.floor(i / 3)) * h / 4, w / 3, h / 4, label, color);
                }
            });
        }
    }
    if (changes) {
        ctx.lineWidth = line;
        for (const [id, active] of changes) {
            const tile = floor.tiles.get(id);
            if (!tile) continue;
            const [tx, ty] = tile.position;
            if (!inBounds({ x: tx, y: ty }, visible)) continue;
            const [x, y] = xy(tx, ty);
            const first = active[0];
            const color = changeStyle[first].color;
            const area = first === "added" || first === "removed";
            const readable = Math.min(w, h) >= line * 11;
            if (area || !readable) {
                ctx.fillStyle = color + (area ? "4d" : "85");
                ctx.fillRect(x, y, w, h);
            } else {
                ctx.strokeStyle = color;
                ctx.strokeRect(x + line / 2, y + line / 2, w - line, h - line);
            }
            if (!readable) continue;
            active.forEach((change, i) => {
                const { color, symbol } = changeStyle[change];
                badge(ctx, x + (i % 3) * w / 3, y + Math.floor(i / 3) * h / 3, w / 3, h / 3, symbol, color);
            });
        }
    }
}

export function screenshotExtent(bounds: Bounds, crop?: Bounds): Bounds {
    if (crop === undefined) return bounds;
    if (!Array.isArray(crop) || crop.length !== 4 || !crop.every(Number.isSafeInteger)) {
        throw new Error("Crop must be four integers: min-x,min-y,max-x,max-y.");
    }
    if (
        crop[0] > crop[2] || crop[1] > crop[3] || !inBounds({ x: crop[0], y: crop[1] }, bounds)
        || !inBounds({ x: crop[2], y: crop[3] }, bounds)
    ) throw new Error("Crop must be ordered and within the inclusive map-square bounds.");
    return crop;
}

export type Screenshot = { floor?: number; crop?: Bounds; overlays?: string[]; view?: MapView; review?: boolean };

function occupiedExtent(floor: Floor): Bounds {
    if (!floor.tiles.size) throw new Error("The requested floor has no generated cells.");
    const bounds: Bounds = [Infinity, Infinity, -Infinity, -Infinity];
    for (const { position: [x, y] } of floor.tiles.values()) {
        bounds[0] = Math.min(bounds[0], x);
        bounds[1] = Math.min(bounds[1], y);
        bounds[2] = Math.max(bounds[2], x);
        bounds[3] = Math.max(bounds[3], y);
    }
    return bounds;
}

type ContactSheet = { layer: Layer; ids: string[] };

async function renderContactSheet({ layer, ids }: ContactSheet, renderer: Renderer): Promise<string> {
    if (!ids.length) throw new Error("The contact sheet needs at least one tile.");
    const cells: Cell[] = ids.map(id => ({
        terrain: null,
        furniture: null,
        symbol: "?",
        placements: [],
        warnings: [],
        [layer]: id,
    }));
    await renderer.definitions.loadCells(cells);
    const columns = Math.min(ids.length, 5);
    const width = Math.min(240, Math.max(168, ...ids.map(id => 16 + 8 * id.length)));
    const height = 64;
    const canvas = document.createElement("canvas");
    canvas.width = columns * width;
    canvas.height = Math.ceil(ids.length / columns) * height;
    const ctx = canvas.getContext("2d")!;
    ctx.imageSmoothingEnabled = false;
    ctx.fillStyle = "#10171b";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.font = "13px monospace";
    ctx.textAlign = "center";
    const scale = Math.min(32 / renderer.width, 32 / renderer.height);
    cells.forEach((cell, i) => {
        const x = (i % columns) * width;
        const y = Math.floor(i / columns) * height;
        ctx.fillStyle = "#28343b";
        ctx.fillRect(x + 1, y + 1, width - 2, height - 2);
        ctx.save();
        ctx.beginPath();
        ctx.rect(x + 1, y + 1, width - 2, 42);
        ctx.clip();
        ctx.translate(x + width / 2 - 2 * renderer.width * scale - 6, y + 40 - renderer.height * scale);
        ctx.scale(scale, scale);
        // Give each sample its own neighborhood so other swatches never affect its connection mask.
        for (const run of [1, 3]) {
            const read = (p: Point) => p.y === 0 && p.x >= 0 && p.x < run ? cell : undefined;
            for (let j = 0; j < run; j++) renderer.draw(ctx, { x: j, y: 0 }, read, j * renderer.width, 0);
            ctx.translate(renderer.width + 12 / scale, 0);
        }
        ctx.restore();
        ctx.fillStyle = "#f4f7f9";
        ctx.fillText(ids[i], x + width / 2, y + 56, width - 10);
    });
    return canvas.toDataURL("image/png");
}

export async function renderConstructionPNG(
    source: (MapFloor & { docs: MapDocument[] }) | { contactSheet: ContactSheet },
    renderer: Renderer,
    crop?: Bounds,
): Promise<string> {
    if ("contactSheet" in source) return renderContactSheet(source.contactSheet, renderer);
    const { segments, docs } = source;
    if (!segments.length) throw new Error("The requested floor has no constructed cells.");
    const docsByKey = new Map(docs.map(doc => [doc.key, doc]));
    const byOrigin = new Map(segments.map(segment => [key(segment.x, segment.y), docsByKey.get(segment.key)]));
    const xs = segments.map(segment => segment.x);
    const ys = segments.map(segment => segment.y);
    const [left, top, right, bottom] = screenshotExtent([
        Math.min(...xs),
        Math.min(...ys),
        Math.max(...xs) + OMT_SIZE - 1,
        Math.max(...ys) + OMT_SIZE - 1,
    ], crop);
    await renderer.definitions.loadCells(docs.flatMap(doc => doc.cells.flat()));
    return renderPNG(renderer, right - left + 1, bottom - top + 1, ({ x, y }) => {
        const ax = x + left;
        const ay = y + top;
        const sx = Math.floor(ax / OMT_SIZE) * OMT_SIZE;
        const sy = Math.floor(ay / OMT_SIZE) * OMT_SIZE;
        return byOrigin.get(key(sx, sy))?.cells[ay - sy]?.[ax - sx];
    }, reviewPixels);
}

export function renderGeneratedPNG(
    map: Pick<GeneratedMap, "bounds" | "floors">,
    z: number,
    renderer: Renderer,
    { floor: requested = z, crop, overlays = [], review = false }: Screenshot,
    changes?: ReadonlyMap<string, Change[]>,
): string {
    const floor = map.floors.get(requested);
    if (!floor) throw new Error("The requested floor is not in the export.");
    const active = new Set<Overlay>();
    for (const name of overlays) {
        if (!Object.hasOwn(overlayOptions, name)) throw new Error(`Unknown overlay: ${name}`);
        active.add(name as Overlay);
    }
    const extent = screenshotExtent(review ? occupiedExtent(floor) : map.bounds, crop);
    const [x, y, x1, y1] = extent;
    const w = (x1 - x + 1) * renderer.width;
    const h = (y1 - y + 1) * renderer.height;
    const limit = review ? reviewPixels : 4096;
    const scale = Math.min(Math.max(1, Math.ceil(renderer.scale)), limit / w, limit / h);
    const canvas = document.createElement("canvas");
    canvas.width = Math.max(1, Math.floor(w * scale));
    canvas.height = Math.max(1, Math.floor(h * scale));
    const ctx = canvas.getContext("2d")!;
    ctx.fillStyle = "#11181d";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.imageSmoothingEnabled = false;
    ctx.scale(scale, scale);
    drawGenerated(ctx, floor, renderer, { x, y }, extent, active, 1 / scale, changes);
    return canvas.toDataURL("image/png");
}
