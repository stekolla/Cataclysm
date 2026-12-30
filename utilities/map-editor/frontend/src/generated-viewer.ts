import "./style.css";
import "./generated.css";
import { type Bounds, get, type Point, type TilesetEntry } from "./api";
import { click, create, el, enabled, errMessage, input, onChange, option, select, show, text } from "./dom";
import {
    emptyFloor,
    entityKinds,
    type Floor,
    type GeneratedMap,
    inBounds,
    key,
    MAX_EXPORT_BYTES,
    OMT_SIZE,
    omtKey,
    parseGenerated,
} from "./generated";
import { type Alignment, type Change, changeLabels, compareGenerated, type MapView } from "./generated-comparison";
import { matchesTrace, parseTrace, provenanceDetails } from "./generated-provenance";
import {
    changeStyle,
    drawGenerated,
    type Overlay,
    overlayOptions,
    renderConstructionPNG,
    renderGeneratedPNG,
    type Screenshot,
} from "./generated-render";
import { pickTileset, type RawTileset, Renderer, TileDefinitions } from "./renderer";
import { worldPlans } from "./world-plans";

const definitions = new TileDefinitions();
let renderer = new Renderer(undefined, definitions);
let generated: GeneratedMap | undefined;
let mapB: GeneratedMap | undefined;
let comparison: ReturnType<typeof compareGenerated> | undefined;
let view: MapView = "a";
let z = 0;
let selected: Point | undefined;
let assetsPending = true;
let assetRequest = 0;
const fileRequest = { a: 0, b: 0 };
let traceRequest = 0;
const traces = new WeakMap<GeneratedMap, ReturnType<typeof parseTrace>>();
const overlays = new Set<Overlay>();
const canvas = el<HTMLCanvasElement>("canvas");
const ctx = canvas.getContext("2d")!;
const blank = emptyFloor();
const bounds = () => comparison?.bounds ?? generated?.bounds;
function displayed(level = z, mode = view) {
    if (!comparison) return mode === "a" ? { floor: generated?.floors.get(level) } : undefined;
    const pair = comparison.floors.get(level);
    if (!pair) return undefined;
    if (mode === "difference") return comparison.difference(level);
    return { floor: pair[mode] ?? blank, changes: undefined };
}
const camera = { x: 0, y: 0, zoom: 1, fitting: true };
let queued = false;

function draw() {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => {
        queued = false;
        const extent = bounds();
        const display = displayed();
        if (!extent || !display?.floor) return;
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
        const [x0, y0, x1, y1] = extent;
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
        drawGenerated(
            ctx,
            display.floor,
            renderer,
            { x: x0, y: y0 },
            visible,
            overlays,
            1.3 / camera.zoom,
            display.changes,
        );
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
    const extent = bounds();
    if (!extent || !canvas.clientWidth || !canvas.clientHeight) return;
    const [x, y, x1, y1] = extent;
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
    if (!selected || !generated) {
        text("inspection", "No cell selected.");
        draw();
        return;
    }
    const inspector = el("inspection");
    inspector.replaceChildren();
    const { x, y } = selected;
    if (comparison?.compatible && mapB) {
        const changes = comparison.difference(z).changes.get(key(x, y));
        if (changes) inspector.append(create("p", changes.map(change => changeLabels[change]).join(" · ")));
        inspector.append(create("h3", "Map A"), inspectSide(generated, x, y, z), create("h3", "Map B"));
        const [dx, dy, dz] = comparison.offset;
        inspector.append(inspectSide(mapB, x - dx, y - dy, z - dz));
    } else {
        inspector.append(inspectSide(view === "b" && mapB ? mapB : generated, x, y, z));
    }
    draw();
}

function inspectSide(map: GeneratedMap, x: number, y: number, level: number) {
    const current = map.floors.get(level);
    const k = key(x, y);
    const tile = current?.tiles.get(k);
    const overmapKey = omtKey(x, y);
    const segment = current?.segments.get(overmapKey);
    const road = current?.roads.get(overmapKey);
    const stack = current?.entities.get(k) ?? [];
    const list = create("dl");
    detail(list, "Absolute map square", positionText([x, y, level]));
    if (segment) detail(list, "OMT segment", `${segment.terrain} ${positionText(segment.position)}`);
    if (road) detail(list, "Road", `${road.terrain} at ${positionText(road.position)}`);
    if (tile) {
        detail(list, "Terrain", tile.terrain);
        detail(list, "Furniture", tile.furniture === "f_null" ? "None" : tile.furniture);
        if (tile.visual?.access) detail(list, "Item visibility", tile.visual.access);
        if (tile.visual?.part) detail(list, "Vehicle sprite", [tile.visual.part, tile.visual.state].join(" · "));
        for (const part of tile.installed ?? []) detail(list, "Installed", part);
        detail(list, "Passable", tile.passable ? "Yes" : "No");
        if (tile.door || comparison) detail(list, "Door", tile.door ?? "None");
        if (tile.vertical.count) {
            const { count, labels } = tile.vertical;
            detail(
                list,
                "Vertical connections",
                count <= 12 ? labels.map(label => label.slice(0, 80)).join(", ") : String(count),
            );
        }
    } else {
        detail(
            list,
            "Tile",
            current?.unavailable.has(overmapKey) || (comparison && current?.footprint.has(overmapKey))
                ? "Not captured in this export"
                : "Not present in this export",
        );
    }
    for (const entity of stack.slice(0, 100)) {
        const value = entity.count === undefined ? entity.id : `${entity.id} × ${entity.count}`;
        const label = entity.kind === "monsters" ? "Live monster" : entity.kind.replace("_", " ");
        detail(list, label, value);
    }
    if (stack.length > 100) detail(list, "Additional entity records", String(stack.length - 100));
    const content = document.createDocumentFragment();
    content.append(list);
    const history = tile && provenanceDetails(map, tile.position, traces.get(map));
    if (history) content.append(history);
    return content;
}

function generationDetails(map: GeneratedMap) {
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
    return list;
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
    const pair = comparison?.floors.get(z);
    const current = displayed()?.floor;
    const tile = current?.tiles.values().next().value
        ?? pair?.a?.tiles.values().next().value ?? pair?.b?.tiles.values().next().value;
    if (!selected && tile) selected = { x: tile.position[0], y: tile.position[1] };
    const missing = current?.unavailable.values().next().value;
    if (!selected && missing) selected = { x: missing[0] * OMT_SIZE, y: missing[1] * OMT_SIZE };
    updateComparisonStatus();
    inspect();
    if (current) void prepareFloor(current).then(draw);
}

function syncControls() {
    enabled("download", !!generated && !assetsPending);
}

function updateComparisonStatus() {
    show("difference-legend", view === "difference");
    if (!comparison || !mapB || !generated) return;
    const messages = [];
    if (!comparison.compatible) {
        messages.push("Different dimensions; absolute coordinates cannot be compared.");
    } else {
        messages.push(comparison.footprintMatches ? "Footprints match." : "Footprints differ.");
        const pair = comparison.floors.get(z);
        if (!pair?.a?.tiles.size || !pair?.b?.tiles.size) {
            messages.push("One or both maps have no captured tiles here.");
        }
        if (view === "difference") {
            const { changes, floor } = comparison.difference(z);
            let unknown = 0;
            let onlyA = 0;
            let onlyB = 0;
            for (const [first] of changes.values()) {
                if (first === "coverage") unknown++;
                if (first === "removed") onlyA++;
                if (first === "added") onlyB++;
            }
            const count = changes.size - unknown - onlyA - onlyB;
            messages.push(`${count} changed ${count === 1 ? "square" : "squares"} in shared coverage on this floor.`);
            if (onlyA || onlyB) messages.push(`Footprint-only squares: ${onlyA} in A, ${onlyB} in B.`);
            if (unknown || floor.unavailable.size) {
                messages.push("Some map squares could not be compared (?).");
            }
        }
        const differingEntities = (map: GeneratedMap) =>
            entityKinds.filter(kind => map.capturedEntities.has(kind) && !comparison?.commonEntities.has(kind)).map(
                kind => kind === "monsters" ? "live monsters" : kind.replace("_", " ")
            );
        const observedA = differingEntities(generated);
        const observedB = differingEntities(mapB);
        const onlyA = observedA.filter(kind => !observedB.includes(kind));
        const onlyB = observedB.filter(kind => !observedA.includes(kind));
        const unmatched = observedA.filter(kind => observedB.includes(kind));
        if (onlyA.length) messages.push(`Only Map A captures ${onlyA.join(", ")}.`);
        if (onlyB.length) messages.push(`Only Map B captures ${onlyB.join(", ")}.`);
        if (unmatched.length) messages.push(`Different observations for ${unmatched.join(", ")}.`);
    }
    el("comparison-status").replaceChildren(...messages.map(message => create("p", message)));
}

function refresh(resetFloor: boolean) {
    if (!generated) return;
    const originAvailable = !!generated.origin && !!mapB?.origin;
    const alignment = select("alignment");
    alignment.options[1].disabled = !originAvailable;
    if (!originAvailable) alignment.value = "absolute";
    comparison = mapB ? compareGenerated(generated, mapB, alignment.value as Alignment) : undefined;
    const extent = bounds();
    if (selected && extent && !inBounds(selected, extent)) selected = undefined;
    const modes = select("view");
    modes.options[2].disabled = !comparison?.compatible;
    if (!comparison || (view === "difference" && !comparison.compatible)) view = "a";
    modes.value = view;
    for (const control of ["view-field", "alignment-field", "clear-comparison", "comparison-panel"]) {
        show(control, !!comparison);
    }
    const levels = [...(comparison?.floors ?? generated.floors).keys()];
    const first = !resetFloor && levels.includes(z) ? z : levels.includes(0) ? 0 : levels[0];
    select("floor").replaceChildren(...levels.map(level => option(`z ${level}`, String(level))));
    select("floor").value = String(first);
    select("floor").disabled = false;
    el<HTMLFieldSetElement>("overlays").disabled = false;
    for (const control of ["compare-file", "trace-file", "fit", "zoom-in", "zoom-out"]) enabled(control, true);
    show("canvas", true);
    show("empty", false);
    const generation = el("generation");
    generation.replaceChildren();
    if (mapB) generation.append(create("h3", "Map A"));
    generation.append(generationDetails(generated));
    if (mapB) generation.append(create("h3", "Map B"), generationDetails(mapB));
    chooseFloor(first);
    fit();
    syncControls();
}

async function openFile(file: File | Promise<File>, side: "a" | "b", worldPreview = false) {
    const request = ++fileRequest[side];
    text("notice", "Reading export…");
    try {
        file = await file;
        if (file.size > MAX_EXPORT_BYTES) throw new Error("Export exceeds 32 MiB.");
        const source = await file.text();
        if (request !== fileRequest[side]) return;
        const next = parseGenerated(source);
        if (side === "a") {
            generated = next;
            selected = undefined;
        } else {
            mapB = next;
            view = "difference";
        }
        if (worldPreview) {
            view = "a";
            z = [...next.floors].sort(([, a], [, b]) => b.tiles.size - a.tiles.size)[0][0];
        }
        refresh(side === "a" && !worldPreview);
        const count = next.floors.size;
        text(
            "notice",
            `Opened ${file.name} as Map ${side.toUpperCase()} · ${count} ${count === 1 ? "floor" : "floors"}`,
        );
    } catch (error) {
        if (request === fileRequest[side]) text("notice", errMessage(error));
    }
}

worldPlans(file => openFile(file, "a", true));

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
    const extent = bounds();
    const renderedFloor = options.floor ?? z;
    if (!extent || assetsPending) throw new Error("Load an export and wait for its tileset before capturing.");
    const display = displayed(renderedFloor, options.view ?? view);
    if (!display?.floor) throw new Error("The requested floor or comparison view is not available.");
    const activeRenderer = renderer;
    await prepareFloor(display.floor);
    const map = { bounds: extent, floors: new Map([[renderedFloor, display.floor]]) };
    return renderGeneratedPNG(map, renderedFloor, activeRenderer, options, display.changes);
}

declare global {
    interface Window {
        renderGeneratedPNG: typeof screenshot;
        renderReviewPNG: typeof screenshot;
        renderConstructionPNG: (floor: Parameters<typeof renderConstructionPNG>[0], crop?: Bounds) => Promise<string>;
    }
}
window.renderGeneratedPNG = screenshot;
window.renderReviewPNG = options => screenshot({ ...options, review: true });
window.renderConstructionPNG = async (floor, crop) => {
    await tilesetsReady;
    const warning = el("asset-warning").textContent;
    if (warning) throw new Error(warning);
    return renderConstructionPNG(floor, renderer, crop);
};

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

for (const [side, id] of [["a", "export-file"], ["b", "compare-file"]] as const) {
    const field = input(id);
    field.addEventListener("change", () => {
        const file = field.files?.[0];
        if (file) void openFile(file, side);
    });
}
input("trace-file").addEventListener("change", async () => {
    const field = input("trace-file");
    const file = field.files?.[0];
    if (!file) return;
    const request = ++traceRequest;
    try {
        if (file.size > MAX_EXPORT_BYTES) throw new Error("Trace exceeds 32 MiB.");
        const source = await file.text();
        if (request !== traceRequest) return;
        const trace = parseTrace(source);
        const maps = [generated, mapB].filter(map => map && matchesTrace(map, trace));
        if (!maps.length) throw new Error("Trace generation metadata does not match either open map.");
        for (const map of maps) if (map) traces.set(map, trace);
        text("notice", `Opened ${file.name}`);
        inspect();
    } catch (error) {
        if (request === traceRequest) text("notice", errMessage(error));
    } finally {
        if (request === traceRequest) field.value = "";
    }
});
for (const change of Object.keys(changeLabels) as Change[]) {
    const entry = create("li");
    const marker = create("b", changeStyle[change].symbol);
    marker.style.background = changeStyle[change].color;
    entry.append(marker, changeLabels[change]);
    el("difference-legend").append(entry);
}
click("clear-comparison", () => {
    fileRequest.b++;
    mapB = undefined;
    input("compare-file").value = "";
    text("notice", "Map B removed.");
    refresh(false);
    input("compare-file").focus();
});
onChange("alignment", () => refresh(false));
onChange("view", () => {
    view = select("view").value as MapView;
    chooseFloor(z);
});
onChange("floor", () => chooseFloor(Number(select("floor").value)));
onChange("tileset", () => void changeTileset(select("tileset").value));
click("fit", fit);
click("zoom-in", () => zoom(1.25));
click("zoom-out", () => zoom(.8));
click("download", () => {
    const level = z;
    const label = comparison ? `${view}-` : "";
    void screenshot().then(png => {
        const link = create("a");
        link.href = png;
        link.download = `generated-${label}z${level}.png`;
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
    const extent = bounds();
    if (!extent || !drag || event.pointerId !== drag.id || drag.moved) return;
    const { x, y } = offset(event);
    const point = {
        x: extent[0] + Math.floor((x - camera.x) / (camera.zoom * renderer.width)),
        y: extent[1] + Math.floor((y - camera.y) / (camera.zoom * renderer.height)),
    };
    selected = inBounds(point, extent) ? point : undefined;
    inspect();
});
canvas.addEventListener("lostpointercapture", () => {
    drag = undefined;
    canvas.classList.remove("panning");
});

canvas.addEventListener("keydown", event => {
    const extent = bounds();
    if (!extent || event.altKey || event.ctrlKey || event.metaKey) return;
    if (event.key === "+" || event.key === "=" || event.key === "-") {
        event.preventDefault();
        zoom(event.key === "-" ? .8 : 1.25);
        return;
    }
    const [x0, y0, x1, y1] = extent;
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

const tilesetsReady = loadTilesets();
const draft = new URLSearchParams(location.search).get("draft");
const revision = new URLSearchParams(location.search).get("revision");
if (draft && /^[0-9a-f]{32}$/.test(draft) && revision && /^\d+$/.test(revision)) {
    void openFile(
        fetch(`/api/generation/${draft}/native?revision=${revision}`).then(async response => {
            if (!response.ok) {
                const error = await response.json();
                throw new Error(error.detail);
            }
            return new File([await response.blob()], "Native validation capture");
        }),
        "a",
    );
}
