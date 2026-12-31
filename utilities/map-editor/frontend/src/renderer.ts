import { type Cell, get, type Layer, type Point, type Tile } from "./api";
import { neighbors } from "./editor";

type SpriteList = number | number[] | { weight: number; sprite: number | number[] }[];
type RawTile = {
    id: string | string[];
    fg?: SpriteList;
    bg?: SpriteList;
    rotates?: boolean;
    multitile?: boolean;
    additional_tiles?: RawTile[];
    height_3d?: number;
};
type RawAtlas = {
    file: string;
    tiles: RawTile[];
    overlay_start?: boolean;
    sprite_width?: number;
    sprite_height?: number;
    sprite_offset_x?: number;
    sprite_offset_y?: number;
    pixelscale?: number;
    transparency?: { R: number; G: number; B: number };
};
type Atlas = { url: string; width: number; height: number };
export type RawTileset = {
    config: {
        tile_info: { width: number; height: number; pixelscale?: number; iso?: boolean }[];
        "tiles-new"?: RawAtlas[];
        tiles?: RawTile[];
    };
    atlases: Record<string, Atlas>;
};
type Sheet = Atlas & {
    file: string;
    widthPerSprite: number;
    heightPerSprite: number;
    columns: number;
    start: number;
    end: number;
    transparency?: RawAtlas["transparency"];
};
type Variant = { weight: number; sprites: number[] };
type Graphic = {
    fg: Variant[];
    bg: Variant[];
    offsetX: number;
    offsetY: number;
    scale: number;
    height3d: number;
    rotates: boolean;
    subtiles: Map<string, Graphic>;
};
export type SpriteDraw = {
    file: string;
    sx: number;
    sy: number;
    sw: number;
    sh: number;
    x: number;
    y: number;
    width: number;
    height: number;
    radians: number;
    layer: Layer | "item" | "vehicle";
    id: string;
};
export type Display = { terrain: boolean; furniture: boolean };
const both = { terrain: true, furniture: true };

function variants(raw: SpriteList | undefined, offset: number): Variant[] {
    const list = (sprite: number | number[]) =>
        (Array.isArray(sprite) ? sprite : [sprite]).filter(i => Number.isInteger(i) && i >= 0).map(i => i + offset);
    if (typeof raw === "number") return [{ weight: 1, sprites: list(raw) }];
    if (!raw?.length) return [];
    if (typeof raw[0] === "number") return [{ weight: 1, sprites: list(raw as number[]) }];
    return (raw as { weight: number; sprite: number | number[] }[]).filter(v => v.weight > 0).map(v => ({
        weight: v.weight,
        sprites: list(v.sprite),
    }));
}

export function normalizeTileset(raw: RawTileset) {
    const info = raw.config.tile_info[0];
    if (!info || info.iso || !(info.width > 0 && info.height > 0)) {
        throw new Error("This editor requires an orthographic tileset.");
    }
    const sheets: Sheet[] = [];
    const graphics = new Map<string, Graphic>();
    let start = 0;
    let spriteOffset = 0;
    const parts = raw.config["tiles-new"]
        ?? Object.keys(raw.atlases).slice(0, 1).map(
            file => ({ file, tiles: raw.config.tiles ?? [] } satisfies RawAtlas)
        );
    for (const part of parts as RawAtlas[]) {
        // Built-in overlays number sprites from zero at the start of each group.
        if (part.overlay_start) spriteOffset = start;
        const atlas = raw.atlases[part.file];
        if (!atlas) continue;
        const widthPerSprite = part.sprite_width ?? info.width;
        const heightPerSprite = part.sprite_height ?? info.height;
        if (!(widthPerSprite > 0 && heightPerSprite > 0)) continue;
        const columns = Math.floor(atlas.width / widthPerSprite);
        const end = start + columns * Math.floor(atlas.height / heightPerSprite);
        sheets.push({
            ...atlas,
            file: part.file,
            widthPerSprite,
            heightPerSprite,
            columns,
            start,
            end,
            transparency: part.transparency,
        });
        start = end;
        const graphic = (tile: RawTile, subtile = false, height3d = tile.height_3d ?? 0): Graphic => ({
            fg: variants(tile.fg, spriteOffset),
            bg: variants(tile.bg, spriteOffset),
            offsetX: part.sprite_offset_x ?? 0,
            offsetY: part.sprite_offset_y ?? 0,
            scale: part.pixelscale ?? 1,
            height3d,
            rotates: subtile || (tile.rotates ?? tile.multitile ?? false),
            subtiles: new Map(
                (tile.multitile ? tile.additional_tiles ?? [] : []).map(
                    child => [String(child.id), graphic(child, true, height3d)]
                ),
            ),
        });
        for (const tile of part.tiles ?? []) {
            const definition = graphic(tile);
            for (const id of [tile.id].flat()) graphics.set(id, definition);
        }
    }
    return { width: info.width, height: info.height, scale: info.pixelscale ?? 1, sheets, graphics };
}

export const connections = [
    ["unconnected", 0],
    ["end_piece", 0],
    ["end_piece", 1],
    ["corner", 0],
    ["end_piece", 3],
    ["corner", 3],
    ["edge", 1],
    ["t_connection", 0],
    ["end_piece", 2],
    ["edge", 0],
    ["corner", 1],
    ["t_connection", 1],
    ["corner", 2],
    ["t_connection", 3],
    ["t_connection", 2],
    ["center", 0],
] as const;

function random(p: Point) {
    let value = Math.imul(p.x ^ 0x85ebca6b, 0x9e3779b1) ^ Math.imul(p.y ^ 0xc2b2ae35, 0x27d4eb2d);
    value = Math.imul(value ^ (value >>> 16), 0x7feb352d);
    return ((value ^ (value >>> 15)) >>> 0) / 4294967296;
}

function choose(values: Variant[], r: number) {
    let choice = r * values.reduce((total, v) => total + v.weight, 0);
    for (const value of values) {
        choice -= value.weight;
        if (choice < 0) return value.sprites;
    }
    return [];
}

export class TileDefinitions {
    readonly byId = new Map<string, Tile>();
    private pending = new Map<string, Promise<void>>();
    remember(tiles: Tile[]) {
        for (const tile of tiles) this.byId.set(tile.id, tile);
    }
    load(id: string, layer: Layer): Promise<void> {
        if (this.byId.has(id)) return Promise.resolve();
        const existing = this.pending.get(id);
        if (existing) return existing;
        const request = get<Tile[]>("tiles", { q: id, layer, limit: 12 }).then(async tiles => {
            this.remember(tiles);
            const parent = this.byId.get(id)?.parent;
            if (parent && parent !== id && !this.pending.has(parent)) await this.load(parent, layer);
        }).catch(() => {});
        this.pending.set(id, request);
        return request;
    }
    async loadCells(cells: Cell[]) {
        const ids = new Map<string, Layer>();
        for (const cell of cells) {
            for (const layer of ["terrain", "furniture"] as const) {
                if (cell[layer]) ids.set(cell[layer], layer);
            }
        }
        const entries = [...ids];
        let next = 0;
        await Promise.all(Array.from({ length: Math.min(8, entries.length) }, async () => {
            while (next < entries.length) {
                const [id, layer] = entries[next++];
                await this.load(id, layer);
            }
        }));
    }
}

export type CellReader = (p: Point) => Cell | undefined;

async function loadSheet(sheet: Sheet): Promise<CanvasImageSource> {
    const img = new Image();
    img.src = sheet.url;
    await img.decode();
    if (!sheet.transparency) return img;
    const { R, G, B } = sheet.transparency;
    const canvas = document.createElement("canvas");
    canvas.width = img.naturalWidth;
    canvas.height = img.naturalHeight;
    const ctx = canvas.getContext("2d", { willReadFrequently: true })!;
    ctx.drawImage(img, 0, 0);
    const pixels = ctx.getImageData(0, 0, canvas.width, canvas.height);
    for (let i = 0; i < pixels.data.length; i += 4) {
        if (pixels.data[i] === R && pixels.data[i + 1] === G && pixels.data[i + 2] === B) pixels.data[i + 3] = 0;
    }
    ctx.putImageData(pixels, 0, 0);
    return canvas;
}

export class Renderer {
    private normalized?: ReturnType<typeof normalizeTileset>;
    private images = new Map<string, CanvasImageSource>();
    readonly definitions: TileDefinitions;
    constructor(raw?: RawTileset, definitions = new TileDefinitions()) {
        this.normalized = raw && normalizeTileset(raw);
        this.definitions = definitions;
    }
    get width() {
        return this.normalized?.width ?? 16;
    }
    get height() {
        return this.normalized?.height ?? 16;
    }
    get scale() {
        return this.normalized?.scale ?? 1;
    }
    async load() {
        const results = await Promise.allSettled((this.normalized?.sheets ?? []).map(async sheet => {
            this.images.set(sheet.file, await loadSheet(sheet));
        }));
        const failed = results.filter(r => r.status === "rejected").length;
        return failed ? `${failed} sprite atlas image(s) could not be loaded; missing sprites use markers.` : "";
    }
    private connected(id: string, other: string) {
        const source = this.definitions.byId.get(id);
        if (!source?.connects_to?.length) return id === other;
        const groups = this.definitions.byId.get(other)?.connect_groups;
        return groups ? groups.some(group => source.connects_to.includes(group)) : id === other;
    }
    private graphic(id: string) {
        const seen = new Set<string>();
        let next: string | undefined = id;
        while (next && !seen.has(next)) {
            seen.add(next);
            const graphic = this.normalized?.graphics.get(next);
            if (graphic) return graphic;
            next = this.definitions.byId.get(next)?.parent;
        }
    }
    private spriteCommands(
        graphic: Graphic,
        layer: SpriteDraw["layer"],
        id: string,
        rotation: number,
        isSubtile: boolean,
        r: number,
        raised: number,
    ): SpriteDraw[] {
        const commands: SpriteDraw[] = [];
        for (const mode of ["bg", "fg"] as const) {
            const ids = choose(graphic[mode], r);
            const sprite = ids[rotation % ids.length];
            const sheet = this.normalized?.sheets.find(sheet => sprite >= sheet.start && sprite < sheet.end);
            if (!sheet) continue;
            const index = sprite - sheet.start;
            const sw = sheet.widthPerSprite;
            const sh = sheet.heightPerSprite;
            commands.push({
                file: sheet.file,
                sx: (index % sheet.columns) * sw,
                sy: Math.floor(index / sheet.columns) * sh,
                sw,
                sh,
                x: graphic.offsetX,
                y: graphic.offsetY - (mode === "fg" ? raised : 0),
                width: sw * graphic.scale,
                height: sh * graphic.scale * this.height / this.width,
                radians: ids.length === 1 && (mode === "fg" || (graphic.rotates && !isSubtile))
                    ? -rotation * Math.PI / 2
                    : 0,
                layer,
                id,
            });
        }
        return commands;
    }
    private drawSprite(ctx: CanvasRenderingContext2D, sprite: SpriteDraw, x: number, y: number): boolean {
        const img = this.images.get(sprite.file);
        if (!img) return false;
        const { sx, sy, sw, sh, width, height, radians } = sprite;
        ctx.save();
        ctx.translate(x + sprite.x + width / 2, y + sprite.y + height / 2);
        ctx.rotate(radians);
        ctx.drawImage(img, sx, sy, sw, sh, -width / 2, -height / 2, width, height);
        ctx.restore();
        return true;
    }
    drawOvermap(ctx: CanvasRenderingContext2D, id: string, raw: string, x: number, y: number): boolean {
        let graphic = this.normalized?.graphics.get(id);
        if (!graphic) return false;
        const suffix = raw.slice(id.length + 1);
        let rotation = graphic.rotates ? Math.max(0, ["north", "west", "south", "east"].indexOf(suffix)) : 0;
        let isSubtile = false;
        if (graphic.subtiles.size) {
            // The native suffix names a dead end's closed direction.
            const deadEnds: Record<string, string> = { end_south: "n", end_west: "e", end_north: "s", end_east: "w" };
            const sides = deadEnds[suffix] ?? (suffix === "isolated" ? "" : suffix);
            if (/^[sewn]*$/.test(sides)) {
                const mask = ["s", "e", "w", "n"].reduce(
                    (mask, side, i) => mask | (sides.includes(side) ? 1 << i : 0),
                    0,
                );
                const [name, angle] = connections[mask];
                const subtile = graphic.subtiles.get(name);
                if (subtile) {
                    graphic = subtile;
                    rotation = angle;
                    isSubtile = true;
                }
            }
        }
        const commands = this.spriteCommands(graphic, "terrain", id, rotation, isSubtile, 0, 0);
        let drawn = false;
        for (const sprite of commands) {
            if (this.drawSprite(ctx, sprite, x, y)) drawn = true;
        }
        return drawn;
    }
    sprites(p: Point, read: CellReader, visibility: Display = both): SpriteDraw[] {
        const cell = read(p);
        if (!cell) return [];
        const commands: SpriteDraw[] = [];
        const r = random(p);
        let raised = 0;
        const append = (
            graphic: Graphic,
            layer: SpriteDraw["layer"],
            id: string,
            rotation: number,
            isSubtile = false,
        ) => {
            commands.push(...this.spriteCommands(graphic, layer, id, rotation, isSubtile, r, raised));
            raised += graphic.height3d;
        };
        for (const layer of ["terrain", "furniture"] as const) {
            const id = cell[layer];
            if (!visibility[layer] || !id || id === "t_null" || id === "f_null") continue;
            let graphic = this.graphic(id);
            if (!graphic) continue;
            let rotation = 0;
            let isSubtile = false;
            if (graphic.subtiles.size) {
                let bits = 0;
                neighbors.forEach(([dx, dy], i) => {
                    const other = read({ x: p.x + dx, y: p.y + dy })?.[layer];
                    if (other && this.connected(id, other)) bits |= 1 << i;
                });
                const [name, angle] = connections[bits];
                const subtile = graphic.subtiles.get(name);
                if (subtile) {
                    graphic = subtile;
                    rotation = angle;
                    isSubtile = true;
                }
            }
            append(graphic, layer, id, rotation, isSubtile);
        }
        const v = cell.visual;
        if (visibility.furniture && v?.item && v.access === "exposed") {
            const graphic = (v.sprite ? this.graphic(v.sprite) : undefined) ?? this.graphic(v.item)
                ?? (v.fallback ? this.graphic(v.fallback) : undefined);
            if (graphic) append(graphic, "item", v.item, 0);
        }
        if (visibility.furniture && v?.part) {
            const graphic = this.graphic(v.part);
            const state = v.state && v.state !== "intact" ? graphic?.subtiles.get(v.state) : undefined;
            if (graphic) {
                // Vehicle headings run clockwise from east. Tile frames run counterclockwise from north.
                const turns = Math.round((v.direction ?? 0) / 90);
                append(state ?? graphic, "vehicle", v.part, (3 - turns % 4 + 4) % 4, !!state);
            }
        }
        return commands;
    }
    draw(ctx: CanvasRenderingContext2D, p: Point, read: CellReader, x: number, y: number, visibility: Display = both) {
        const cell = read(p);
        if (!cell) return;
        const shown = new Set<SpriteDraw["layer"]>();
        const commands = this.sprites(p, read, visibility);
        for (const layer of ["terrain", "furniture", "item", "vehicle"] as const) {
            const base = layer === "terrain" || layer === "furniture";
            if (base && (!visibility[layer] || !cell[layer] || cell[layer] === "t_null" || cell[layer] === "f_null")) {
                continue;
            }
            for (const sprite of commands) {
                if (sprite.layer !== layer) continue;
                if (this.drawSprite(ctx, sprite, x, y)) shown.add(layer);
            }
            if (base && !shown.has(layer)) this.placeholder(ctx, x, y, layer, cell[layer]!, cell.symbol);
        }
        const v = cell.visual;
        if (visibility.furniture && v) {
            ctx.save();
            if (v.item && v.access === "exposed" && (!shown.has("item") || v.multiple)) {
                ctx.fillStyle = "#f6d483";
                ctx.fillRect(x + this.width * .72, y + this.height * .72, this.width * .2, this.height * .2);
            }
            if (v.part && !shown.has("vehicle")) {
                ctx.fillStyle = v.state === "broken" ? "#a35f49" : "#778696";
                ctx.fillRect(x + this.width * .1, y + this.height * .1, this.width * .8, this.height * .8);
            }
            ctx.restore();
        }
    }
    swatch(canvas: HTMLCanvasElement, tile: Tile) {
        const ctx = canvas.getContext("2d")!;
        const scale = Math.min(canvas.width / this.width, canvas.height / this.height);
        ctx.imageSmoothingEnabled = false;
        ctx.scale(scale, scale);
        const cell = {
            terrain: null,
            furniture: null,
            symbol: "?",
            placements: [],
            warnings: [],
            [tile.layer]: tile.id,
        };
        this.draw(ctx, { x: 0, y: 0 }, p => !p.x && !p.y ? cell : undefined, 0, 0);
    }
    private placeholder(ctx: CanvasRenderingContext2D, x: number, y: number, layer: Layer, id: string, symbol = "") {
        if (layer === "terrain") {
            ctx.fillStyle = "#2a253b";
            ctx.fillRect(x, y, this.width, this.height);
        }
        ctx.fillStyle = layer === "terrain" ? "#c9bce3" : "#ffd47d";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.font = `bold ${Math.max(7, this.height * .64)}px monospace`;
        ctx.fillText(
            layer === "terrain" && symbol.trim() ? symbol : id.split("_")[1]?.[0]?.toUpperCase() ?? "?",
            x + this.width / 2,
            y + this.height / 2,
        );
    }
}

export async function loadDusk(definitions = new TileDefinitions(), view: "local" | "overmap" = "local") {
    const renderer = new Renderer(await get<RawTileset>("tileset", { view }), definitions);
    return [renderer, await renderer.load()] as const;
}

export async function renderMapPNG(key: string): Promise<string> {
    const [{ cells, width, height }, [renderer, warning]] = await Promise.all([
        get<import("./api").MapDocument>("map", { key }),
        loadDusk(),
    ]);
    if (warning) throw new Error(warning);
    await renderer.definitions.loadCells(cells.flat());
    return renderPNG(renderer, width, height, ({ x, y }) => cells[y]?.[x]);
}

export function renderPNG(
    renderer: Renderer,
    width: number,
    height: number,
    read: CellReader,
    maxPixels = Infinity,
): string {
    const canvas = document.createElement("canvas");
    const scale = Math.min(
        Math.max(1, Math.ceil(renderer.scale)),
        maxPixels / (width * renderer.width),
        maxPixels / (height * renderer.height),
    );
    canvas.width = Math.max(1, Math.floor(width * renderer.width * scale));
    canvas.height = Math.max(1, Math.floor(height * renderer.height * scale));
    const ctx = canvas.getContext("2d")!;
    ctx.imageSmoothingEnabled = false;
    ctx.scale(scale, scale);
    ctx.fillStyle = "#11181d";
    ctx.fillRect(0, 0, canvas.width / scale, canvas.height / scale);
    for (let y = 0; y < height; y++) {
        for (let x = 0; x < width; x++) renderer.draw(ctx, { x, y }, read, x * renderer.width, y * renderer.height);
    }
    return canvas.toDataURL("image/png");
}
