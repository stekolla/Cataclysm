import "./style.css";
import "./generated.css";
import { type Bounds, get, type Point, type TilesetEntry } from "./api";
import { click, create, el, enabled, errMessage, input, onChange, option, select, show, text } from "./dom";
import { type Floor, type GeneratedMap, inBounds, key, MAX_EXPORT_BYTES, omtKey, parseGenerated } from "./generated";
import { drawGenerated, type Overlay, overlayOptions, renderGeneratedPNG, type Screenshot } from "./generated-render";
import { pickTileset, type RawTileset, Renderer, TileDefinitions } from "./renderer";

const definitions = new TileDefinitions();
let renderer = new Renderer(undefined, definitions);
let generated: GeneratedMap | undefined;
let z = 0;
let selected: Point | undefined;
let assetsPending = true;
let assetRequest = 0;
let fileRequest = 0;
const overlays = new Set<Overlay>();
const canvas = el<HTMLCanvasElement>("canvas");
const ctx = canvas.getContext("2d")!;
const floor = () => generated?.floors.get(z);
const camera = { x: 0, y: 0, zoom: 1, fitting: true };
let queued = false;

function draw() {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => {
        queued = false;
        const map = generated;
        const current = floor();
        if (!map || !current) return;
        const { clientWidth, clientHeight } = canvas;
        if (!clientWidth || !clientHeight) return;
        const dpr = Math.min(2, devicePixelRatio || 1);
        const width = Math.round(clientWidth * dpr);
        const height = Math.round(clientHeight * dpr);
        if (canvas.width !== width) canvas.width = width;
        if (canvas.height !== height) canvas.height = height;
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, clientWidth, clientHeight);
        ctx.imageSmoothingEnabled = false;
        ctx.translate(camera.x, camera.y);
        ctx.scale(camera.zoom, camera.zoom);
        const [x0, y0, x1, y1] = map.bounds;
        const at = (x: number, y: number) => ({
            x: x0 + Math.floor((x - camera.x) / (camera.zoom * renderer.width)),
            y: y0 + Math.floor((y - camera.y) / (camera.zoom * renderer.height)),
        });
        const from = at(0, 0);
        const to = at(clientWidth, clientHeight);
        const visible: Bounds = [Math.max(x0, from.x), Math.max(y0, from.y), Math.min(x1, to.x), Math.min(y1, to.y)];
        if (visible[0] > visible[2] || visible[1] > visible[3]) return;
        ctx.save();
        ctx.beginPath();
        ctx.rect(0, 0, (x1 - x0 + 1) * renderer.width, (y1 - y0 + 1) * renderer.height);
        ctx.clip();
        drawGenerated(ctx, current, renderer, { x: x0, y: y0 }, visible, overlays, 1.3 / camera.zoom);
        ctx.restore();
        if (selected && inBounds(selected, visible)) {
            ctx.strokeStyle = "#fff1a8";
            ctx.lineWidth = 2 / camera.zoom;
            ctx.strokeRect(
                (selected.x - x0) * renderer.width,
                (selected.y - y0) * renderer.height,
                renderer.width,
                renderer.height,
            );
        }
    });
}

function fit() {
    if (!generated || !canvas.clientWidth || !canvas.clientHeight) return;
    const [x, y, x1, y1] = generated.bounds;
    const width = (x1 - x + 1) * renderer.width;
    const height = (y1 - y + 1) * renderer.height;
    camera.zoom = Math.min(
        6,
        Math.max(1, canvas.clientWidth - 24) / width,
        Math.max(1, canvas.clientHeight - 24) / height,
    );
    camera.x = (canvas.clientWidth - width * camera.zoom) / 2;
    camera.y = (canvas.clientHeight - height * camera.zoom) / 2;
    camera.fitting = true;
    draw();
}

function offset(event: MouseEvent) {
    const rect = canvas.getBoundingClientRect();
    return { x: event.clientX - rect.left, y: event.clientY - rect.top };
}

function zoom(factor: number, anchor = { x: canvas.clientWidth / 2, y: canvas.clientHeight / 2 }) {
    const next = Math.min(16, Math.max(1e-12, camera.zoom * factor));
    camera.x = anchor.x + (camera.x - anchor.x) * next / camera.zoom;
    camera.y = anchor.y + (camera.y - anchor.y) * next / camera.zoom;
    camera.zoom = next;
    camera.fitting = false;
    draw();
}

function positionText(p: readonly number[]) {
    return `(${p.join(", ")})`;
}

function detail(list: HTMLDListElement, term: string, value: string) {
    list.append(create("dt", term), create("dd", value));
}

function inspect() {
    const current = floor();
    if (!selected || !current) {
        text("inspection", "No cell selected.");
        draw();
        return;
    }
    const k = key(selected.x, selected.y);
    const tile = current.tiles.get(k);
    const overmapKey = omtKey(selected.x, selected.y);
    const segment = current.segments.get(overmapKey);
    const road = current.roads.get(overmapKey);
    const stack = current.entities.get(k) ?? [];
    const list = create("dl");
    detail(list, "Absolute map square", positionText([selected.x, selected.y, z]));
    if (segment) detail(list, "OMT segment", `${segment.terrain} ${positionText(segment.position)}`);
    if (road) detail(list, "Road", `${road.terrain} at ${positionText(road.position)}`);
    if (tile) {
        detail(list, "Terrain", tile.terrain);
        detail(list, "Furniture", tile.furniture === "f_null" ? "None" : tile.furniture);
        detail(list, "Passable", tile.passable ? "Yes" : "No");
        if (tile.door) detail(list, "Door", tile.door);
        if (tile.vertical.count) {
            const { count, labels } = tile.vertical;
            detail(list, "Vertical connections", labels.length === count ? labels.join(", ") : String(count));
        }
    } else {
        detail(list, "Tile", "Not present in this export");
    }
    for (const entity of stack.slice(0, 100)) {
        const value = entity.count === undefined ? entity.id : `${entity.id} × ${entity.count}`;
        detail(list, entity.kind.replace("_", " "), value);
    }
    if (stack.length > 100) detail(list, "Additional entity records", String(stack.length - 100));
    el("inspection").replaceChildren(list);
    draw();
}

function showGeneration(map: GeneratedMap) {
    const list = create("dl");
    const [x0, y0, x1, y1] = map.bounds;
    detail(list, "Absolute map square bounds (inclusive)", `${positionText([x0, y0])} to ${positionText([x1, y1])}`);
    const scalar = (value: unknown) =>
        value === null || typeof value === "string" || typeof value === "number" || typeof value === "boolean";
    for (const [name, value] of Object.entries(map.generation).slice(0, 50)) {
        if (scalar(value)) {
            detail(list, name.slice(0, 120), String(value).slice(0, 1000));
        } else if (name === "origin" && Array.isArray(value) && value.length === 3 && value.every(Number.isInteger)) {
            detail(list, "Origin (absolute OMT)", positionText(value));
        } else if (name === "settings" && value && typeof value === "object" && !Array.isArray(value)) {
            for (const [setting, entry] of Object.entries(value).slice(0, 12)) {
                if (scalar(entry)) detail(list, `Setting: ${setting.slice(0, 100)}`, String(entry).slice(0, 1000));
            }
        }
    }
    el("generation").replaceChildren(list);
}

const floorDefinitions = new WeakMap<Floor, Promise<void>>();
function prepareFloor(current: Floor) {
    const previous = floorDefinitions.get(current);
    if (previous) return previous;
    const cells = [];
    const ids = new Set<string>();
    for (const tile of current.tiles.values()) {
        if (ids.has(tile.terrain) && ids.has(tile.furniture)) continue;
        cells.push(tile);
        ids.add(tile.terrain);
        ids.add(tile.furniture);
        if (ids.size >= 512) break;
    }
    const pending = definitions.loadCells(cells);
    floorDefinitions.set(current, pending);
    return pending;
}

function chooseFloor(next: number) {
    z = next;
    const current = floor();
    if (!current) return;
    const tile = current.tiles.values().next().value;
    if (!selected && tile) selected = { x: tile.position[0], y: tile.position[1] };
    inspect();
    void prepareFloor(current).then(draw);
}

function syncControls() {
    enabled("download", !!generated && !assetsPending);
}

async function openFile(file: File) {
    const request = ++fileRequest;
    text("notice", "Reading export…");
    try {
        if (file.size > MAX_EXPORT_BYTES) throw new Error("Export exceeds 32 MiB.");
        const source = await file.text();
        if (request !== fileRequest) return;
        const next = parseGenerated(source);
        generated = next;
        selected = undefined;
        const levels = [...next.floors.keys()];
        const first = next.floors.has(0) ? 0 : levels[0];
        select("floor").replaceChildren(...levels.map(level => option(`z ${level}`, String(level))));
        select("floor").value = String(first);
        select("floor").disabled = false;
        el<HTMLFieldSetElement>("overlays").disabled = false;
        for (const control of ["fit", "zoom-in", "zoom-out"]) enabled(control, true);
        show("canvas", true);
        show("empty", false);
        showGeneration(next);
        chooseFloor(first);
        fit();
        syncControls();
        text("notice", `Opened ${file.name} · ${levels.length} ${levels.length === 1 ? "floor" : "floors"}`);
    } catch (error) {
        if (request === fileRequest) text("notice", errMessage(error));
    }
}

async function changeTileset(id: string) {
    const request = ++assetRequest;
    assetsPending = true;
    syncControls();
    text("asset-warning", id ? "Loading tileset…" : "");
    try {
        const next = new Renderer(id ? await get<RawTileset>("tileset", { id }) : undefined, definitions);
        const warning = await next.load();
        if (request !== assetRequest) return;
        renderer = next;
        text("asset-warning", warning || (id ? "" : "No tileset selected; showing tile markers."));
        fit();
    } catch (error) {
        if (request === assetRequest) text("asset-warning", `Tileset could not be loaded: ${errMessage(error)}`);
    } finally {
        if (request === assetRequest) {
            assetsPending = false;
            syncControls();
        }
    }
}

async function loadTilesets() {
    try {
        const sets = await get<TilesetEntry[]>("tilesets");
        const node = select("tileset");
        node.append(...sets.map(set => option(set.name, set.id)));
        node.value = pickTileset(sets) ?? "";
        await changeTileset(node.value);
    } catch (error) {
        assetsPending = false;
        syncControls();
        text("asset-warning", `Tilesets unavailable; showing tile markers. ${errMessage(error)}`);
    }
}

async function screenshot(options: Screenshot = { overlays: [...overlays] }) {
    const map = generated;
    const renderedFloor = options.floor ?? z;
    const current = map?.floors.get(renderedFloor);
    if (!map || assetsPending) throw new Error("Load an export and wait for its tileset before capturing.");
    if (!current) throw new Error("The requested floor is not in the export.");
    const activeRenderer = renderer;
    await prepareFloor(current);
    return renderGeneratedPNG(map, renderedFloor, activeRenderer, options);
}

declare global {
    interface Window {
        renderGeneratedPNG: typeof screenshot;
    }
}
window.renderGeneratedPNG = screenshot;

for (const [name, label] of Object.entries(overlayOptions)) {
    const node = create("label");
    const check = create("input");
    check.type = "checkbox";
    check.value = name;
    check.addEventListener("change", () => {
        const overlay = name as Overlay;
        if (check.checked) overlays.add(overlay);
        else overlays.delete(overlay);
        draw();
    });
    node.append(check, label);
    el("overlays").append(node);
}

const exportFile = input("export-file");
exportFile.addEventListener("change", () => {
    const file = exportFile.files?.[0];
    if (file) void openFile(file);
});
onChange("floor", () => chooseFloor(Number(select("floor").value)));
onChange("tileset", () => void changeTileset(select("tileset").value));
click("fit", fit);
click("zoom-in", () => zoom(1.25));
click("zoom-out", () => zoom(.8));
click("download", () => {
    const level = z;
    void screenshot().then(png => {
        const link = create("a");
        link.href = png;
        link.download = `generated-z${level}.png`;
        link.click();
    }).catch(error => text("notice", errMessage(error)));
});

new ResizeObserver(() => camera.fitting ? fit() : draw()).observe(canvas);
canvas.addEventListener("wheel", event => {
    event.preventDefault();
    zoom(event.deltaY < 0 ? 1.25 : .8, offset(event));
}, { passive: false });

let drag: { id: number; x: number; y: number; startX: number; startY: number; moved: boolean } | undefined;
canvas.addEventListener("pointerdown", event => {
    if (!event.isPrimary || event.button !== 0) return;
    canvas.setPointerCapture(event.pointerId);
    canvas.focus();
    drag = {
        id: event.pointerId,
        x: event.clientX,
        y: event.clientY,
        startX: event.clientX,
        startY: event.clientY,
        moved: false,
    };
});
canvas.addEventListener("pointermove", event => {
    if (!drag || event.pointerId !== drag.id) return;
    if (!drag.moved && Math.hypot(event.clientX - drag.startX, event.clientY - drag.startY) < 4) return;
    camera.x += event.clientX - drag.x;
    camera.y += event.clientY - drag.y;
    camera.fitting = false;
    drag = { ...drag, x: event.clientX, y: event.clientY, moved: true };
    canvas.classList.add("panning");
    draw();
});
canvas.addEventListener("pointerup", event => {
    if (!generated || !drag || event.pointerId !== drag.id || drag.moved) return;
    const { x, y } = offset(event);
    const point = {
        x: generated.bounds[0] + Math.floor((x - camera.x) / (camera.zoom * renderer.width)),
        y: generated.bounds[1] + Math.floor((y - camera.y) / (camera.zoom * renderer.height)),
    };
    selected = inBounds(point, generated.bounds) ? point : undefined;
    inspect();
});
canvas.addEventListener("lostpointercapture", () => {
    drag = undefined;
    canvas.classList.remove("panning");
});

canvas.addEventListener("keydown", event => {
    if (!generated || event.altKey || event.ctrlKey || event.metaKey) return;
    if (event.key === "+" || event.key === "=" || event.key === "-") {
        event.preventDefault();
        zoom(event.key === "-" ? .8 : 1.25);
        return;
    }
    const [x0, y0, x1, y1] = generated.bounds;
    const dx = Number(event.key === "ArrowRight") - Number(event.key === "ArrowLeft");
    const dy = Number(event.key === "ArrowDown") - Number(event.key === "ArrowUp");
    if (!dx && !dy) return;
    event.preventDefault();
    const next = selected ? { x: selected.x + dx, y: selected.y + dy } : { x: x0, y: y0 };
    selected = { x: Math.max(x0, Math.min(x1, next.x)), y: Math.max(y0, Math.min(y1, next.y)) };
    const w = renderer.width * camera.zoom;
    const h = renderer.height * camera.zoom;
    const left = camera.x + (selected.x - x0) * w;
    const top = camera.y + (selected.y - y0) * h;
    const nudge = (at: number, size: number, room: number) => at < 0 ? -at : Math.min(0, room - size - at);
    const nx = nudge(left, w, canvas.clientWidth);
    const ny = nudge(top, h, canvas.clientHeight);
    if (nx || ny) {
        camera.x += nx;
        camera.y += ny;
        camera.fitting = false;
    }
    inspect();
});

void loadTilesets();
