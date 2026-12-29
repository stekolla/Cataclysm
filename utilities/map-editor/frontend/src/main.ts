import "./style.css";
import {
    type Bounds,
    type CellChange,
    type Floor,
    get,
    type Layer,
    type Location,
    type MapDocument,
    type MapEntry,
    type Point,
    post,
    type Preview,
    type Segment,
    type Tile,
    type TilesetEntry,
} from "./api";
import {
    area,
    click,
    create,
    debounce,
    el,
    enabled,
    errMessage,
    input,
    onChange,
    onInput,
    onSubmit,
    option,
    result,
    select,
    show,
    text,
    value,
} from "./dom";
import { bounds, type EditingPlacement, Editor, flood, line, placementKey, pointKey, rectangle } from "./editor";
import { inspectAsset, setupEnginePreview } from "./engine-preview";
import { GenerationPanel, type LocationDraft, type MapCheckpoint, type RoomPlan, spaceLabel } from "./generation";
import { pickTileset, type RawTileset, Renderer, renderMapPNG, TileDefinitions } from "./renderer";
import { type View, Viewport } from "./viewport";

declare global {
    interface Window {
        renderMapPNG: typeof renderMapPNG;
    }
}
window.renderMapPNG = renderMapPNG;

const editor = new Editor();
let definitions = new TileDefinitions();
let renderer = new Renderer(undefined, definitions);
const visible: View = { terrain: true, furniture: true, placements: true, grid: true, annotations: false };
let selection: Bounds | null = null;
let keyboardAnchor: Point | undefined;
let hover: Point | undefined;
let focused: Point | undefined;
let selectedSegment = 0;
let activeLocation: Location | undefined;
let currentFloor: number | undefined;
let ghost: Editor | undefined;
let gesture: { tool: string; start: Point; end: Point; points: Map<string, Point> } | undefined;
let panAt: Point | undefined;
let spacePan = false;
let clipboard: CellChange[] = [];
let busy = false;
let baseWarnings: string[] = [];
let locationWarnings: string[] = [];
let actionWarnings: string[] = [];
let tilesetWarning = "";
let fileMaps: MapEntry[] = [];
let maps: MapEntry[] = [];
let locations: Location[] = [];
let tiles: Tile[] = [];
let updateMaps: MapEntry[] = [];
let brush: Partial<Record<Layer, string>> = {};
const favorite = new Set<string>(readFavorites());
const recent: string[] = [];
let updatePreview: Preview | undefined;
let aiEnabled: boolean | undefined;
let generation: GenerationPanel;
let checkpointHighlight: { cells: Point[]; area?: Bounds } | undefined;
let roomPlan: RoomPlan | undefined;
let roomPlanOverride: boolean | undefined;
const roomPlanVisible = () =>
    roomPlan && !showingSourcePreview()
        ? roomPlanOverride ?? (!!generation?.historical || generation?.current?.stage === "fit_existing")
        : undefined;
const toolButtons = [...document.querySelectorAll<HTMLButtonElement>("[data-tool]")];
const toolKeys = { h: "pan", v: "select", b: "pencil", e: "erase", i: "eyedropper" };
let activeTool = "select";
const canvas = el<HTMLCanvasElement>("canvas");
const viewport = new Viewport(
    canvas,
    () => ({
        editor,
        renderer,
        visible,
        hover,
        focused,
        selection: gesture?.tool === "select" ? bounds(gesture.start, gesture.end) : selection,
        segment: selectedSegment,
        ghost,
        overlays: toCanvas(updatePreview?.changes ?? []),
        highlight: !!updatePreview,
        gesture: gesture?.tool === "select" ? [] : [...(gesture?.points.values() ?? [])],
        checkpoint: checkpointHighlight,
        roomPlan: roomPlanVisible() ? roomPlan : undefined,
    }),
);

function readFavorites(): string[] {
    try {
        const saved: unknown = JSON.parse(localStorage.getItem("cataclysm-map-editor-favorites") ?? "[]");
        return Array.isArray(saved) ? saved.filter(item => typeof item === "string") : [];
    } catch {
        return [];
    }
}

const layer = () => value("layer") as Layer;
const terrainProtected = () => generation?.current?.scope?.preserve_architecture === true;
const navigationTool = (tool: string) => tool === "select" || tool === "pan";
const tool = () => frozen() && !navigationTool(activeTool) ? "select" : activeTool;
const single = () => editor.segments.length === 1;
const activeDoc = () => editor.documents.get(editor.segments[selectedSegment]?.key);
setupEnginePreview(activeDoc, () => renderer);
const showingSourcePreview = () => !!generation?.current && activeLocation?.id !== generation.current.id;
const frozen = () => {
    const draft = generation?.current;
    return busy || !!generation?.pending || !!updatePreview || !!generation?.historical
        || showingSourcePreview() || draft?.construction || draft?.status === "running" || draft?.status === "saved";
};
const draftMapStatus = () =>
    generation?.historical
        ? "Map checkpoint"
        : generation?.current?.status === "saved"
        ? "Saved to game"
        : showingSourcePreview()
        ? "Source map"
        : "Location draft";
const notice = (message: string) => {
    text("notice", message);
};
function unexpected(error: unknown) {
    const msg = errMessage(error);
    notice(msg.startsWith("409:") ? `${msg} Use Reload to discard local changes and load the latest source.` : msg);
}
function run(work: () => Promise<unknown>) {
    void work().catch(unexpected);
}
async function serial(work: () => Promise<void>) {
    if (busy) return;
    busy = true;
    refreshControls();
    try {
        await work();
    } finally {
        busy = false;
        refreshControls();
    }
}
function canLeave() {
    return !busy && (!editor.dirty || window.confirm("Discard unsaved edits?"));
}

function renderStatus() {
    const extent = editor.extent;
    const point = hover ?? focused;
    const fields = [
        point ? `X: ${point.x}  Y: ${point.y}` : "",
        extent ? `${extent[2] - extent[0] + 1} × ${extent[3] - extent[1] + 1} cells` : "",
        extent ? `Zoom ${Math.round(viewport.zoom / renderer.scale * 100)}%` : "",
        editor.dirty ? "Modified" : extent ? (generation?.current ? draftMapStatus() : "Saved") : "",
        selection ? `Selection ${selection[2] - selection[0] + 1} × ${selection[3] - selection[1] + 1}` : "",
        updatePreview ? "Update preview only" : "",
    ];
    text("status", fields.filter(Boolean).join("  ·  "));
}

function renderWarnings() {
    const warnings = [
        ...new Set([
            ...baseWarnings,
            ...locationWarnings,
            ...[...editor.documents.values()].flatMap(doc => doc.warnings),
            ...actionWarnings,
            ...(updatePreview?.warnings ?? []),
            ...(tilesetWarning ? [tilesetWarning] : []),
        ]),
    ];
    text(
        "warning-title",
        warnings.length ? `${warnings.length} warning${warnings.length === 1 ? "" : "s"}` : "No warnings",
    );
    el("warnings").replaceChildren(...warnings.map(warning => create("li", warning)));
}

function refreshControls() {
    const loaded = !!editor.extent;
    const blocked = frozen();
    for (const id of ["save", "undo", "redo", "paste", "replace", "placement-save", "validate", "overlay"]) {
        enabled(id, loaded && !blocked);
    }
    const design = generation?.current;
    show("save", !design);
    show("reload", !design);
    show("validate", !design);
    show("update-menu", !design);
    show("engine-preview", !design);
    enabled("engine-preview", loaded && !busy && !editor.dirty && activeDoc()?.kind !== "update");
    enabled("save", loaded && editor.dirty && !blocked);
    enabled("undo", !!editor.undoLabel && !blocked);
    enabled("redo", !!editor.redoLabel && !blocked);
    el("undo").title = editor.undoLabel ? `Undo: ${editor.undoLabel}` : "Undo (Ctrl/⌘ Z)";
    el("redo").title = editor.redoLabel ? `Redo: ${editor.redoLabel}` : "Redo (Ctrl/⌘ Shift Z)";
    enabled("paste", !!focused && !!clipboard.length && !blocked);
    enabled("copy", !!selection && loaded);
    enabled("reload", loaded && !busy && !generation?.pending && !design);
    enabled("new", !busy && !generation?.pending);
    enabled("refresh", !busy && !generation?.pending);
    enabled("overlay", loaded && single() && !blocked && !design && !!value("update"));
    show("clear-overlay", !!updatePreview);
    const sourcePreview = loaded && showingSourcePreview();
    show("map-preview-bar", !!generation?.historical || !!updatePreview || (sourcePreview && !generation?.pending));
    text(
        "map-preview-label",
        sourcePreview
            ? "Source map · read-only preview"
            : generation?.historical
            ? "Read-only checkpoint"
            : "Read-only update preview",
    );
    show("empty", !loaded);
    const currentTool = tool();
    show("erase-label", currentTool === "erase" && layer() === "terrain");
    const brushId = brush[layer()];
    const erases = layer() === "terrain" ? value("erase-terrain") || "no terrain selected" : "clear furniture";
    const tile = definitions.byId.get(brushId ?? "");
    show("brush-swatch", !!tile && currentTool !== "erase");
    if (tile && currentTool !== "erase") renderer.swatch(el<HTMLCanvasElement>("brush-swatch"), tile);
    const brushLabel = currentTool === "erase" ? erases : tile?.name || brushId || "Tiles";
    text("brush", brushLabel);
    el("palette-toggle").title = `${brushLabel} · Open tile palette`;
    for (const button of toolButtons) {
        const choice = button.dataset.tool!;
        button.disabled = !loaded || (blocked && !navigationTool(choice));
        button.setAttribute("aria-pressed", String(choice === currentTool));
    }
    enabled("shape-tool", loaded && !blocked);
    select("shape-tool").value = toolButtons.some(button => button.dataset.tool === activeTool) ? "" : activeTool;
    enabled("palette-toggle", loaded && !blocked);
    enabled("inspect-toggle", loaded);
    for (const id of ["fit", "zoom-in", "zoom-out"]) enabled(id, loaded);
    canvas.dataset.tool = currentTool;
    const floors = activeLocation?.floors ?? [];
    const step = currentFloor === undefined ? -1 : floors.indexOf(currentFloor);
    const navigating = !busy && !generation?.pending && !sourcePreview;
    enabled("floor", navigating && floors.length > 1);
    enabled("floor-down", navigating && step > 0);
    enabled("floor-up", navigating && step >= 0 && step < floors.length - 1);
    const doc = activeDoc();
    const cell = focused && editor.read(focused);
    const space = generation?.selectedSpace();
    show("map-space-label", !!space);
    text("map-space-label", space ? spaceLabel(space) : "");
    text("cell-summary", cell ? [cell.terrain, cell.furniture].filter(Boolean).join(" · ") : "");
    text(
        "map-title",
        doc && design && !sourcePreview
            ? `${design.title} · floor ${currentFloor} · ${draftMapStatus()}`
            : doc
            ? [
                activeLocation ? `${activeLocation.id} · floor ${currentFloor}` : "",
                `${doc.id} · ${doc.kind} · ${doc.file} #${doc.index}`,
            ].filter(Boolean).join("  /  ")
            : "",
    );
    const index = fileMaps.findIndex(entry => entry.key === doc?.key);
    enabled("previous", index > 0 && !busy);
    enabled("next", index >= 0 && index + 1 < fileMaps.length && !busy);
    enabled("favorite", !!brushId);
    el("favorite").setAttribute("aria-pressed", String(!!brushId && favorite.has(brushId)));
    text("favorite", brushId && favorite.has(brushId) ? "Unfavorite" : "Favorite");
    renderStatus();
    refreshPlacementControls();
    generation?.render();
    show("assemble", !generation?.current);
    viewport.request();
}

function renderMaps() {
    el("maps").replaceChildren(
        ...(maps.length
            ? maps.map(entry =>
                result(
                    entry.ids?.join(", ") || entry.id,
                    `${entry.kind} · ${entry.file} #${entry.index}`,
                    activeDoc()?.key === entry.key,
                    () => run(() => openMap(entry.key)),
                )
            )
            : [create("p", "No matching maps.")]),
    );
    const assemble = select("assemble-key");
    const previous = assemble.value;
    assemble.replaceChildren(option("Select a map", ""), ...maps.map(entry => option(entry.id, entry.key)));
    if (maps.some(entry => entry.key === previous)) assemble.value = previous;
}

let mapSearch = 0;
async function searchMaps() {
    const search = ++mapSearch;
    const [list, updates] = await Promise.all([
        get<MapEntry[]>("maps", { q: value("map-query"), limit: 120 }),
        updateMaps.length ? Promise.resolve(updateMaps) : get<MapEntry[]>("maps", { q: "update", limit: 350 }),
    ]);
    if (search !== mapSearch) return;
    maps = list;
    updateMaps = updates.filter(entry => /update/.test(entry.kind));
    const update = select("update");
    const previous = update.value;
    const entries = new Map(
        [...updateMaps, ...maps.filter(entry => /update/.test(entry.kind))].map(entry => [entry.key, entry]),
    );
    update.replaceChildren(
        option("Select an update", ""),
        ...[...entries.values()].map(entry => option(entry.id, entry.key)),
    );
    if (entries.has(previous)) update.value = previous;
    renderMaps();
    refreshControls();
}

let locationSearch = 0;
async function searchLocations() {
    const search = ++locationSearch;
    const list = await get<Location[]>("locations", { q: value("location-query") });
    if (search !== locationSearch) return;
    locations = list;
    renderLocations();
}
function renderLocations() {
    el("locations").replaceChildren(
        ...(locations.length
            ? locations.map(location =>
                result(
                    location.id,
                    location.floors.map(z => `z${z}`).join(", "),
                    activeLocation?.id === location.id,
                    () =>
                        run(() => openLocation(location, location.floors.includes(0) ? 0 : location.floors[0])),
                )
            )
            : [create("p", "No matching locations.")]),
    );
    select("floor").replaceChildren(
        ...(activeLocation?.floors.map(z => option(`Floor ${z}`, String(z))) ?? [option("Floor —", "")]),
    );
    if (currentFloor !== undefined) select("floor").value = String(currentFloor);
    const ghostSelect = select("ghost");
    const previous = ghostSelect.value;
    const floors = (activeLocation?.floors ?? []).filter(z => z !== currentFloor);
    ghostSelect.replaceChildren(option("None", ""), ...floors.map(z => option(`z ${z}`, String(z))));
    if (ghost && floors.some(z => String(z) === previous)) ghostSelect.value = previous;
    enabled("ghost", !!activeLocation && floors.length > 0);
    el("segments").replaceChildren(
        ...editor.segments.map((segment, index) =>
            result(segment.label, `${segment.x}, ${segment.y}`, selectedSegment === index, () => {
                setFocus(segment);
                viewport.reveal(segment);
            })
        ),
    );
}

function renderTiles() {
    const selected = brush[layer()];
    const node = el("tiles");
    node.replaceChildren();
    const ordered = new Set<string>();
    const add = (tiles: Tile[], label: string) => {
        const unique = tiles.filter(tile => tile.layer === layer() && !ordered.has(tile.id));
        if (!unique.length) return;
        node.append(create("h3", label));
        for (const tile of unique) {
            ordered.add(tile.id);
            const button = result(tile.name || tile.id, tile.id, selected === tile.id, () => selectBrush(tile.id));
            const swatch = create("canvas");
            swatch.width = 28;
            swatch.height = 28;
            swatch.setAttribute("aria-hidden", "true");
            renderer.swatch(swatch, tile);
            button.prepend(swatch);
            node.append(button);
        }
    };
    const remembered = (ids: string[]) =>
        ids.flatMap(id => {
            const tile = definitions.byId.get(id);
            return tile ? [tile] : [];
        });
    const query = value("tile-query").trim();
    if (!query) {
        add(remembered([...favorite]).filter(tile => tile.layer === layer()).slice(0, 4), "Favorites");
        add(remembered(recent).filter(tile => tile.layer === layer() && !ordered.has(tile.id)).slice(0, 4), "Recent");
    } else {
        add(tiles, layer() === "terrain" ? "Terrain" : "Furniture");
    }
    if (!ordered.size) node.append(create("p", query ? "No matching tiles." : "Search by name or tile ID."));
    const tile = selected && definitions.byId.get(selected);
    el("tile-detail").replaceChildren(
        ...(tile
            ? [
                create("strong", tile.name || tile.id),
                ...(tile.description ? [create("p", tile.description)] : []),
                ...(tile.flags?.length ? [create("small", tile.flags.join(" · "))] : []),
                inspectAsset(tile.id),
            ]
            : []),
    );
    refreshControls();
}

let tileSearch = 0;
async function searchTiles() {
    const search = ++tileSearch;
    const query = value("tile-query").trim();
    if (!query) {
        tiles = [];
        renderTiles();
        return;
    }
    const result = await get<Tile[]>("tiles", { q: query, layer: layer(), limit: 8 });
    if (search !== tileSearch) return;
    tiles = result;
    definitions.remember(result);
    await Promise.all(result.flatMap(tile => tile.parent ? [definitions.load(tile.parent, tile.layer)] : []));
    if (search === tileSearch) renderTiles();
}

function selectBrush(id: string) {
    brush = { ...brush, [layer()]: id };
    if (navigationTool(activeTool) || activeTool === "eyedropper" || activeTool === "erase") activeTool = "pencil";
    closeDrawer("palette-pane", canvas);
    const at = recent.indexOf(id);
    if (at >= 0) recent.splice(at, 1);
    recent.unshift(id);
    if (recent.length > 12) recent.pop();
    renderTiles();
    run(async () => {
        await definitions.load(id, layer());
        renderTiles();
    });
}

async function hydrate(docs: MapDocument[]) {
    await definitions.loadCells(docs.flatMap(doc => doc.cells.flat()));
    viewport.request();
}
let tilesetRequest = 0;
async function changeTileset(id: string) {
    const request = ++tilesetRequest;
    const next = new Renderer(id ? await get<RawTileset>("tileset", { id }) : undefined, definitions);
    const warning = await next.load();
    if (request !== tilesetRequest) return;
    renderer = next;
    tilesetWarning = warning;
    viewport.fit();
    renderTiles();
    renderWarnings();
}

let navRequest = 0;
async function refreshFileMaps() {
    const request = ++navRequest;
    const doc = activeDoc();
    fileMaps = [];
    if (doc && !generation?.current) {
        const list = await get<MapEntry[]>("maps", { q: doc.file, limit: 500 });
        if (request === navRequest) {
            fileMaps = list.filter(entry => entry.file === doc.file).sort((a, b) => a.index - b.index);
        }
    }
    refreshControls();
}

function activate(
    segments: Segment[],
    docs: MapDocument[],
    { preserve = false, keepCamera = false, keepFocus = false, offset = { x: 0, y: 0 }, plan }: {
        preserve?: boolean;
        keepCamera?: boolean;
        keepFocus?: boolean;
        offset?: Point;
        plan?: RoomPlan;
    } = {},
) {
    const previous = editor.extent;
    const rememberedFocus = focused && { x: focused.x + offset.x, y: focused.y + offset.y };
    if (!preserve) {
        checkpointHighlight = undefined;
        roomPlan = plan;
        roomPlanOverride = undefined;
        editor.saved([]);
        selectedSegment = 0;
        focused = segments[0] ? { x: segments[0].x, y: segments[0].y } : undefined;
        if (!keepFocus) selection = null;
        else if (selection) {
            selection = [
                selection[0] + offset.x,
                selection[1] + offset.y,
                selection[2] + offset.x,
                selection[3] + offset.y,
            ];
        }
        hover = undefined;
        ghost = undefined;
        gesture = undefined;
        keyboardAnchor = undefined;
        updatePreview = undefined;
        actionWarnings = [];
    }
    editor.setSegments(segments, docs);
    const terrainOption = select("layer").options[0];
    terrainOption.disabled = terrainProtected();
    if (terrainOption.disabled && layer() === "terrain") {
        select("layer").value = "furniture";
        tiles = [];
        renderTiles();
        if (!el("palette-pane").hidden) run(searchTiles);
    }
    if (keepFocus && rememberedFocus && editor.owner(rememberedFocus)) {
        focused = rememberedFocus;
        selectedSegment = editor.segments.indexOf(editor.owner(rememberedFocus)!.segment);
    }
    if (keepCamera && previous && editor.extent) {
        viewport.preserveCamera([
            previous[0] + offset.x,
            previous[1] + offset.y,
            previous[2] + offset.x,
            previous[3] + offset.y,
        ]);
    } else viewport.fit();
    renderLocations();
    renderMaps();
    renderInspector();
    renderWarnings();
    refreshControls();
    run(() => hydrate(docs));
    run(refreshFileMaps);
}

const fetchMap = (key: string) => get<MapDocument>("map", { key });
async function openMap(key: string) {
    if (generation.pending || !canLeave()) return;
    await serial(async () => {
        const doc = await fetchMap(key);
        generation.detach();
        activeLocation = undefined;
        currentFloor = undefined;
        locationWarnings = [];
        activeTool = "select";
        activate([{ key: doc.key, x: 0, y: 0, label: doc.id }], [doc]);
        closeDrawer("left-pane", canvas);
        notice("");
    });
}

async function obtainFloor(location: Location, z: number) {
    const floor = await get<Floor>("location", { id: location.id, z });
    const docs = await Promise.all([...new Set(floor.segments.map(segment => segment.key))].map(fetchMap));
    return { ...floor, docs };
}
async function openLocation(location: Location, z: number | undefined) {
    if (z === undefined || generation.pending || !canLeave()) {
        renderLocations();
        return;
    }
    try {
        await serial(async () => {
            const floor = await obtainFloor(location, z);
            generation.detach();
            const sameLocation = activeLocation?.id === location.id;
            if (!sameLocation) activeTool = "select";
            activeLocation = { ...location, floors: [...location.floors].sort((a, b) => a - b) };
            currentFloor = z;
            locationWarnings = floor.warnings;
            activate(floor.segments, floor.docs, { keepCamera: sameLocation });
            closeDrawer("left-pane", canvas);
            notice(floor.docs.length ? "" : "No available segments on this floor.");
        });
    } finally {
        renderLocations();
    }
}

async function reload() {
    if (!editor.documents.size || !canLeave()) return;
    await serial(async () => {
        if (activeLocation && currentFloor !== undefined) {
            const floor = await obtainFloor(activeLocation, currentFloor);
            locationWarnings = floor.warnings;
            activate(floor.segments, floor.docs);
        } else {
            activate(editor.segments, await Promise.all([...editor.documents.keys()].map(fetchMap)));
        }
        notice("Reloaded source.");
    });
}

function setFocus(p: Point) {
    const owner = editor.owner(p);
    if (!owner) return;
    const index = editor.segments.indexOf(owner.segment);
    const changedSegment = index !== selectedSegment;
    selectedSegment = index;
    if (!focused || pointKey(focused) !== pointKey(p)) {
        focused = p;
        renderInspector();
    }
    if (changedSegment) {
        renderLocations();
        renderMaps();
        run(refreshFileMaps);
    }
    refreshControls();
}

function toCanvas(changes: CellChange[]): CellChange[] {
    const { x = 0, y = 0 } = editor.segments[0] ?? {};
    return changes.map(change => ({ ...change, x: change.x + x, y: change.y + y }));
}

const placementKinds = {
    place_npcs: ["NPC", { class: "" }],
    place_monster: ["Monster", { monster: "" }],
    place_monsters: ["Monster group", { monster: "", chance: 100, population: [1, 1] }],
    place_item: ["Item", { item: "" }],
    place_items: ["Item group", { item: "", chance: 100 }],
    place_traps: ["Trap", { trap: "" }],
    place_vehicles: ["Vehicle", { vehicle: "", rotation: 0 }],
    place_nested: ["Nested mapgen", { chunks: [] }],
    place_computers: ["Computer", { name: "", security: 0 }],
    place_signs: ["Sign", { signage: "" }],
} as const;
type PlacementKind = keyof typeof placementKinds;
const knownPlacement = (kind: string): kind is PlacementKind => Object.hasOwn(placementKinds, kind);
const currentPlacements = () => focused ? editor.read(focused)?.placements ?? [] : [];
const chosenPlacement = () => currentPlacements().find(p => placementKey(p) === value("placement-index"));
const editablePlacement = (p: EditingPlacement) =>
    knownPlacement(p.kind) && (p.index !== undefined || p.editKey)
    && Number.isInteger(p.data?.x) && Number.isInteger(p.data?.y)
    && p.data.x2 === undefined && p.data.y2 === undefined && !p.data.mission_target && !p.data.target;

function fillPlacementForm() {
    const placement = chosenPlacement();
    if (placement && knownPlacement(placement.kind)) select("placement-kind").value = placement.kind;
    const kind = value("placement-kind") as PlacementKind;
    const data = placement ? { ...placement.data } : { ...placementKinds[kind]?.[1] };
    delete (data as Record<string, unknown>).x;
    delete (data as Record<string, unknown>).y;
    area("placement-data").value = JSON.stringify(data, null, 2);
    input("placement-x").value = focused ? String(focused.x) : "";
    input("placement-y").value = focused ? String(focused.y) : "";
    refreshPlacementControls();
}

function refreshPlacementControls() {
    const placement = chosenPlacement();
    const ok = !!focused && !editor.read(focused)?.locked && !frozen();
    const placementEdits = ok && !generation?.current;
    enabled("placement-save", placementEdits);
    enabled("placement-delete", placementEdits && !!placement);
    enabled("placement-kind", !placement && placementEdits);
    enabled("placement-index", placementEdits);
    enabled("placement-x", placementEdits);
    enabled("placement-y", placementEdits);
    enabled("placement-data", placementEdits);
    const form = el<HTMLFormElement>("cell-edit");
    for (const node of [...form.elements] as HTMLInputElement[]) {
        node.disabled = !ok || (node.name === "terrain" && terrainProtected());
    }
}

function renderInspector() {
    const p = focused;
    const owner = p && editor.owner(p);
    const cell = p && editor.read(p);
    if (!p || !owner || !cell) {
        el("inspector").replaceChildren(create("p", "Select a map cell to inspect it."));
        show("cell-edit", false);
        show("placement-panel", false);
        return;
    }
    const proposed = toCanvas(updatePreview?.changes ?? []).find(change => pointKey(change) === pointKey(p));
    el("inspector").replaceChildren(
        create("p", `${owner.segment.label} · local ${owner.x}, ${owner.y} · symbol ${JSON.stringify(cell.symbol)}`),
        create("p", `Terrain: ${cell.terrain ?? "unresolved"} · Furniture: ${cell.furniture ?? "none"}`),
        ...(proposed
            ? [create(
                "p",
                `Preview: ${proposed.terrain ?? cell.terrain ?? "unresolved"} / ${
                    (proposed.furniture === undefined ? cell.furniture : proposed.furniture) ?? "none"
                }`,
            )]
            : []),
        ...(cell.locked ? [create("p", `Read-only: ${cell.locked}`)] : []),
        ...cell.warnings.map(warning => create("p", warning)),
        ...cell.placements.flatMap(
            placement => [
                create(
                    "strong",
                    (knownPlacement(placement.kind) ? placementKinds[placement.kind][0] : placement.kind)
                        + (editablePlacement(placement) ? "" : " (read-only)"),
                ),
                create("pre", JSON.stringify(placement.data, null, 2)),
            ]
        ),
    );
    show("cell-edit", true);
    const form = el<HTMLFormElement>("cell-edit");
    (form.elements.namedItem("terrain") as HTMLInputElement).value = cell.terrain ?? "";
    (form.elements.namedItem("furniture") as HTMLInputElement).value = cell.furniture ?? "";
    show("placement-panel", !generation?.current);
    select("placement-index").replaceChildren(
        option("New placement", ""),
        ...cell.placements.filter(editablePlacement).map(p =>
            option(`${placementKinds[p.kind as PlacementKind][0]} · ${p.index ?? "staged"}`, placementKey(p))
        ),
    );
    fillPlacementForm();
}

function apply(changes: Iterable<CellChange>, label: string) {
    if (frozen()) return;
    const preserve = terrainProtected();
    const blocked = editor.apply(
        preserve ? [...changes].map(({ terrain: _terrain, ...change }) => change) : changes,
        label,
    );
    notice(blocked.length ? `Skipped read-only cells: ${blocked.join("; ")}` : "");
    actionWarnings = [];
    renderWarnings();
    renderInspector();
    refreshControls();
}

function brushChange(p: Point, erase = false): CellChange | undefined {
    if (layer() === "furniture" && erase) return { ...p, furniture: null };
    const tile = erase ? value("erase-terrain").trim() : brush[layer()];
    if (!tile) return;
    return layer() === "terrain" ? { ...p, terrain: tile } : { ...p, furniture: tile };
}

function paint(points: Iterable<Point>, label: string, erase = false) {
    const changes = [...points].flatMap(point => {
        const change = brushChange(point, erase);
        return change ? [change] : [];
    });
    if (!changes.length) return notice("Choose a brush tile or configure the terrain eraser.");
    apply(changes, label);
}

function use(p: Point, current = tool()) {
    if (!editor.owner(p)) return;
    setFocus(p);
    if (current === "select") {
        selection = bounds(p, p);
        keyboardAnchor = p;
        refreshControls();
    } else if (current === "eyedropper") {
        const tile = editor.read(p)?.[layer()];
        if (tile) selectBrush(tile);
        else notice("This cell has no tile on the active layer.");
    } else if (!frozen()) {
        if (current === "fill") paint(flood(p, q => editor.read(q), layer()), "Flood fill");
        else if (["pencil", "erase", "line", "rectangle", "outline"].includes(current)) {
            paint([p], current === "erase" ? "Erase" : "Paint", current === "erase");
        }
    }
}

function copySelection() {
    if (!selection) return;
    const [x, y] = selection;
    clipboard = [...rectangle(selection)].flatMap(point => {
        const cell = editor.read(point);
        return cell
            ? [{
                x: point.x - x,
                y: point.y - y,
                ...(cell.terrain ? { terrain: cell.terrain } : {}),
                furniture: cell.furniture,
            }]
            : [];
    });
    notice(`Copied ${clipboard.length} cells (terrain and furniture).`);
    refreshControls();
}
function pasteSelection() {
    if (!focused || !clipboard.length) return;
    const { x, y } = focused;
    apply(clipboard.map(change => ({ ...change, x: x + change.x, y: y + change.y })), "Paste");
}

function history(action: "undo" | "redo") {
    if (frozen() || !(action === "undo" ? editor.undoLabel : editor.redoLabel)) return;
    const label = action === "undo" ? editor.undoLabel : editor.redoLabel;
    editor[action]();
    notice(`${action === "undo" ? "Undid" : "Redid"}: ${label}`);
    actionWarnings = [];
    renderWarnings();
    renderInspector();
    refreshControls();
}

async function validateOrSave(save: boolean) {
    if (frozen()) return;
    if (generation.current) {
        generation.saveCurrent();
        return;
    }
    const doc = activeDoc();
    if (!doc) return;
    const edits = editor.payloads();
    if (save && !edits.length) return;
    await serial(async () => {
        const payloads = edits.length ? edits : [editor.payload(doc.key)];
        const results = await Promise.all(payloads.map(payload => post<{ warnings: string[] }>("validate", payload)));
        actionWarnings = results.flatMap(result => result.warnings);
        renderWarnings();
        if (!save) {
            notice(actionWarnings.length ? "Validation finished with warnings." : "Validation passed.");
            if (actionWarnings.length) el<HTMLDetailsElement>("warning-panel").open = true;
            return;
        }
        const updated = edits.length === 1
            ? [await post<MapDocument>("save", edits[0])]
            : await post<MapDocument[]>("save-batch", { maps: edits });
        const otherChanged = new Map(updated.map(doc => [doc.file, doc.revision]));
        const updatedKeys = new Set(updated.map(doc => doc.key));
        for (const doc of editor.documents.values()) {
            if (!updatedKeys.has(doc.key) && otherChanged.has(doc.file)) {
                updated.push({ ...doc, revision: otherChanged.get(doc.file)! });
            }
        }
        editor.saved(updated);
        notice("Saved to source.");
        renderInspector();
        renderWarnings();
    });
}

function clamped(p: Point): Point {
    const [x1, y1, x2, y2] = viewport.extent;
    return { x: Math.max(x1, Math.min(x2, p.x)), y: Math.max(y1, Math.min(y2, p.y)) };
}

function beginGesture(current: string, start: Point) {
    gesture = { tool: current, start, end: start, points: new Map([[pointKey(start), start]]) };
    viewport.request();
}
function extendGesture(end: Point) {
    if (!gesture) return;
    end = clamped(end);
    const { tool: current, start, end: last, points } = gesture;
    if (pointKey(last) === pointKey(end)) return;
    gesture.end = end;
    if (current === "select") {
        viewport.request();
        return;
    }
    let next: Iterable<Point>;
    if (current === "pencil" || current === "erase") next = line(last, end);
    else {
        points.clear();
        next = current === "line" ? line(start, end) : rectangle(bounds(start, end), current === "outline");
    }
    for (const p of next) if (editor.owner(p)) points.set(pointKey(p), p);
    viewport.request();
}

function finishGesture() {
    const completed = gesture;
    gesture = undefined;
    if (!completed) return;
    if (completed.tool === "select") {
        selection = bounds(completed.start, completed.end);
        keyboardAnchor = completed.start;
    } else {
        const label = [...select("shape-tool").options].find(option => option.value === completed.tool)?.text
            ?? (completed.tool === "erase" ? "Erase stroke" : "Brush stroke");
        paint(completed.points.values(), label, completed.tool === "erase");
    }
    refreshControls();
}

canvas.addEventListener("pointerdown", event => {
    if (event.button !== 0 && event.button !== 1 && event.button !== 2) return;
    canvas.focus({ preventScroll: true });
    const current = tool();
    if (current === "pan" || spacePan || event.button !== 0 || event.altKey) {
        panAt = { x: event.clientX, y: event.clientY };
        canvas.classList.add("panning");
    } else {
        const p = viewport.point(event.clientX, event.clientY);
        if (!editor.owner(p)) return;
        use(p, ["inspect", "eyedropper", "fill"].includes(current) ? current : "inspect");
        if (
            ["select", "pencil", "erase", "line", "rectangle", "outline"].includes(current)
            && (current === "select" || !frozen())
        ) beginGesture(current, p);
    }
    canvas.setPointerCapture(event.pointerId);
    event.preventDefault();
});
canvas.addEventListener("pointermove", event => {
    const p = viewport.point(event.clientX, event.clientY);
    hover = editor.owner(p) ? p : undefined;
    if (panAt) {
        viewport.pan(event.clientX - panAt.x, event.clientY - panAt.y);
        panAt = { x: event.clientX, y: event.clientY };
    }
    extendGesture(p);
    renderStatus();
    viewport.request();
});
canvas.addEventListener("pointerup", event => {
    extendGesture(viewport.point(event.clientX, event.clientY));
    finishGesture();
    panAt = undefined;
});
canvas.addEventListener("lostpointercapture", () => {
    gesture = undefined;
    panAt = undefined;
    canvas.classList.remove("panning");
    viewport.request();
});
canvas.addEventListener("pointerleave", () => {
    hover = undefined;
    renderStatus();
    viewport.request();
});
canvas.addEventListener("contextmenu", event => event.preventDefault());
canvas.addEventListener("wheel", event => {
    event.preventDefault();
    viewport.scaleBy(Math.exp(-event.deltaY * .002), event);
    renderStatus();
}, { passive: false });
canvas.addEventListener("keydown", event => {
    if (event.metaKey || event.ctrlKey) return;
    if (event.code === "Space" && !event.altKey) {
        event.preventDefault();
        spacePan = !gesture;
        canvas.classList.toggle("space-pan", spacePan);
        return;
    }
    if (!focused || !editor.extent) return;
    const key = event.key.toLowerCase();
    if (!event.altKey && Object.hasOwn(toolKeys, key)) {
        event.preventDefault();
        if (!event.repeat) chooseTool(toolKeys[key as keyof typeof toolKeys]);
        return;
    }
    if (!event.altKey && ["f", "[", "]", "d"].includes(key)) {
        event.preventDefault();
        if (key === "f") frameMap();
        else if (key === "d") el("inspect-toggle").click();
        else stepFloor(key === "[" ? -1 : 1);
        return;
    }
    const directions: Record<string, Point> = {
        ArrowLeft: { x: -1, y: 0 },
        ArrowRight: { x: 1, y: 0 },
        ArrowUp: { x: 0, y: -1 },
        ArrowDown: { x: 0, y: 1 },
    };
    const dir = directions[event.key];
    if (dir) {
        event.preventDefault();
        if (event.altKey || spacePan || tool() === "pan") {
            viewport.pan(dir.x * -40, dir.y * -40);
            return;
        }
        const old = focused;
        let next = { x: old.x + dir.x, y: old.y + dir.y };
        while (pointKey(next) === pointKey(clamped(next)) && !editor.owner(next)) {
            next = { x: next.x + dir.x, y: next.y + dir.y };
        }
        if (!editor.owner(next)) return;
        setFocus(next);
        viewport.reveal(next);
        if (event.shiftKey) {
            keyboardAnchor ??= old;
            selection = bounds(keyboardAnchor, next);
            refreshControls();
        } else keyboardAnchor = undefined;
        extendGesture(next);
    } else if (event.key === "Enter") {
        event.preventDefault();
        if (gesture) finishGesture();
        else if (["line", "rectangle", "outline"].includes(tool()) && !frozen()) beginGesture(tool(), focused);
        else use(focused);
    }
});
function endSpacePan() {
    spacePan = false;
    canvas.classList.remove("space-pan");
}
window.addEventListener("keyup", event => {
    if (event.code === "Space") endSpacePan();
});
canvas.addEventListener("blur", endSpacePan);
window.addEventListener("blur", endSpacePan);

const drawers = { "left-pane": "open", "palette-pane": "palette-toggle", "inspector-pane": "inspect-toggle" };
type Drawer = keyof typeof drawers;
function closeDrawer(pane: Drawer, focus?: HTMLElement) {
    if (el(pane).hidden) return;
    show(pane, false);
    el(drawers[pane]).setAttribute("aria-expanded", "false");
    focus?.focus();
}
function toggleDrawer(pane: Drawer, focus: string) {
    if (!el(pane).hidden) return closeDrawer(pane, el(drawers[pane]));
    for (const other of Object.keys(drawers) as Drawer[]) closeDrawer(other);
    show(pane, true);
    el(drawers[pane]).setAttribute("aria-expanded", "true");
    el(focus).focus();
}
click("close-browser", () => closeDrawer("left-pane", el("open")));
click("close-palette", () => closeDrawer("palette-pane", el("palette-toggle")));
click("inspect-toggle", () => toggleDrawer("inspector-pane", "close-inspector"));
click("close-inspector", () => closeDrawer("inspector-pane", el("inspect-toggle")));
click("open", () => {
    toggleDrawer("left-pane", "map-query");
    if (!el("left-pane").hidden) run(() => Promise.all([searchMaps(), searchLocations()]));
});
function openPalette() {
    if (!el("palette-pane").hidden) return;
    toggleDrawer("palette-pane", "tile-query");
    run(searchTiles);
}
click("palette-toggle", () => {
    if (el("palette-pane").hidden) openPalette();
    else closeDrawer("palette-pane", canvas);
});
function chooseTool(choice: string) {
    if (!editor.extent || (frozen() && !navigationTool(choice))) return;
    activeTool = choice;
    gesture = undefined;
    refreshControls();
    if (choice === "pencil" && !brush[layer()]) openPalette();
    else if (choice === "erase" && layer() === "terrain") {
        openPalette();
        input("erase-terrain").focus();
    } else canvas.focus();
}
for (const button of toolButtons) button.addEventListener("click", () => chooseTool(button.dataset.tool!));
onInput("map-query", debounce(() => run(searchMaps)));
onInput("location-query", debounce(() => run(searchLocations)));
onInput("tile-query", debounce(() => run(searchTiles)));
onChange("layer", () => {
    tiles = [];
    renderTiles();
    run(searchTiles);
});
onChange("shape-tool", () => {
    const shape = value("shape-tool");
    if (!shape) return;
    el<HTMLDetailsElement>("more-menu").open = false;
    chooseTool(shape);
});
onChange("tileset", () => run(() => changeTileset(value("tileset"))));
onChange("update", refreshControls);
onInput("erase-terrain", refreshControls);
for (const key of ["terrain", "furniture", "grid", "placements", "annotations"] as const) {
    onChange(`show-${key}`, () => {
        visible[key] = input(`show-${key}`).checked;
        viewport.request();
    });
}
click("previous", () => run(() => openMap(fileMaps[fileMaps.findIndex(map => map.key === activeDoc()?.key) - 1].key)));
click("next", () => run(() => openMap(fileMaps[fileMaps.findIndex(map => map.key === activeDoc()?.key) + 1].key)));
click("reload", () => run(reload));
click("favorite", () => {
    const id = brush[layer()];
    if (!id) return;
    if (!favorite.delete(id)) favorite.add(id);
    try {
        localStorage.setItem("cataclysm-map-editor-favorites", JSON.stringify([...favorite]));
    } catch {
        notice("Favorites cannot be stored in this browser.");
    }
    renderTiles();
});
function frameMap() {
    viewport.fit(selection ?? undefined);
    renderStatus();
}
click("fit", frameMap);
click("zoom-in", () => {
    viewport.scaleBy(1.25);
    renderStatus();
});
click("zoom-out", () => {
    viewport.scaleBy(.8);
    renderStatus();
});
click("copy", copySelection);
click("paste", pasteSelection);
click("undo", () => history("undo"));
click("redo", () => history("redo"));
let designPreview = 0;
async function previewGeneration(draft: LocationDraft | undefined, z?: number, checkpoint?: MapCheckpoint) {
    const request = ++designPreview;
    const sameDraft = !!draft && activeLocation?.id === draft.id;
    if (!draft) {
        activeLocation = undefined;
        currentFloor = undefined;
        locationWarnings = [];
        activate([], []);
        return;
    }
    const floor = z ?? (sameDraft ? currentFloor : draft.scope?.z);
    const choices = [...(checkpoint?.floors ?? draft.floors)].sort((a, b) => a - b);
    const nextFloor = floor !== undefined && choices.includes(floor) ? floor : choices.includes(0) ? 0 : choices[0];
    const source = nextFloor === undefined ? undefined : await generation.data(nextFloor, draft.id, checkpoint?.id);
    if (request !== designPreview || generation.current?.id !== draft.id) return;
    const sourceMap = !activeLocation && single() ? editor.segments[0] : undefined;
    const resolvedMap = draft.scope && sourceMap && source?.segments.find(segment => segment.key === sourceMap.key);
    const sameSource = !!draft.scope
        && (activeLocation?.id === draft.scope.id && nextFloor === currentFloor || !!resolvedMap);
    const offset = sourceMap && resolvedMap
        ? { x: resolvedMap.x - sourceMap.x, y: resolvedMap.y - sourceMap.y }
        : undefined;
    const keepFocus = (sameDraft && nextFloor === currentFloor || sameSource) && !checkpoint && !checkpointHighlight;
    if (!sameDraft && !sameSource) activeTool = "select";
    activeLocation = { id: draft.id, floors: choices };
    currentFloor = nextFloor;
    locationWarnings = source?.warnings ?? [];
    activate(source?.segments ?? [], source?.docs ?? [], {
        keepCamera: sameDraft || sameSource,
        keepFocus,
        offset,
        plan: source?.room_plan,
    });
    if (checkpoint && source) {
        const cells = (source.changed ?? []).map(([x, y]) => ({ x, y }));
        checkpointHighlight = { cells, area: source.focus ?? undefined };
        let fit = checkpointHighlight.area;
        if (!fit && cells.length) {
            const first = cells[0];
            fit = cells.reduce<Bounds>(
                (
                    [x1, y1, x2, y2],
                    { x, y },
                ) => [Math.min(x1, x - 1), Math.min(y1, y - 1), Math.max(x2, x + 1), Math.max(y2, y + 1)],
                [first.x - 1, first.y - 1, first.x + 1, first.y + 1],
            );
        }
        if (z === checkpoint.focus_floor && fit) viewport.fit(fit);
        else if (!sameDraft) viewport.fit();
    }
}

generation = new GenerationPanel({
    canLeave,
    dirty: () => editor.dirty,
    blocked: () => busy || !!updatePreview,
    hasProvider: () => aiEnabled,
    contextHint: () =>
        activeLocation && currentFloor !== undefined && !showingSourcePreview()
            ? { id: activeLocation.id, z: currentFloor, bounds: selection }
            : undefined,
    sourceSelection: () => {
        const doc = activeDoc();
        return !activeLocation && doc && selection
            ? { id: doc.id, key: single() ? doc.key : null, bounds: selection }
            : undefined;
    },
    changed: refreshControls,
    preview: previewGeneration,
    roomPlanVisible,
    toggleRoomPlan: () => {
        roomPlanOverride = !roomPlanVisible();
        refreshControls();
    },
    focusSpace: (space, attach) => {
        if (currentFloor !== space.z || showingSourcePreview()) {
            throw new Error("The room’s floor is not open.");
        }
        if (attach) {
            selection = space.bounds;
        } else {
            selection = null;
            checkpointHighlight = { cells: [], area: space.bounds };
        }
        keyboardAnchor = undefined;
        viewport.fit(space.bounds);
        refreshControls();
    },
    manual: () =>
        currentFloor === undefined ? [] : editor.payloads().flatMap(payload => {
            const segment = editor.segments.find(item => item.key === payload.key);
            if (!segment || currentFloor === undefined) return [];
            const z = currentFloor;
            return payload.changes.map(({ x, y, ...rest }) => ({
                ...rest,
                at: [x + segment.x, y + segment.y, z] as [number, number, number],
            }));
        }),
    saved: async () => {
        if (!el("left-pane").hidden) await Promise.all([searchLocations(), searchMaps()]);
        notice("Saved the location to game data.");
    },
});
generation.initialize();

click("validate", () => run(() => validateOrSave(false)));
click("save", () => run(() => validateOrSave(true)));
click("refresh", () =>
    run(() =>
        serial(async () => {
            const status = await post<{ ai: boolean; warnings: string[] }>("refresh");
            aiEnabled = status.ai;
            baseWarnings = status.warnings;
            updateMaps = [];
            definitions = new TileDefinitions();
            await Promise.all([searchMaps(), searchLocations(), searchTiles(), initTilesets()]);
            notice("Repository index refreshed. Reload to read source changes.");
            renderWarnings();
        })
    ));
click("replace", () => {
    if (frozen()) return;
    text(
        "replace-context",
        `${layer() === "terrain" ? "Terrain" : "Furniture"} in ${selection ? "the selection" : "the entire canvas"}.`,
    );
    el<HTMLDialogElement>("replace-dialog").showModal();
});
onSubmit("replace-form", data => {
    const from = String(data.get("from")).trim() || null;
    const to = String(data.get("to")).trim() || null;
    const active = layer();
    if (active === "terrain" && !to) return notice("A replacement terrain ID is required.");
    const points = selection ? [...rectangle(selection)] : editor.points();
    apply(
        points.flatMap<CellChange>(p => {
            if (editor.read(p)?.[active] !== from) return [];
            return active === "terrain" ? [{ ...p, terrain: to! }] : [{ ...p, furniture: to }];
        }),
        "Replace tiles",
    );
    el<HTMLDialogElement>("replace-dialog").close();
});
for (const button of document.querySelectorAll<HTMLButtonElement>("[data-close]")) {
    button.addEventListener("click", () => el<HTMLDialogElement>(button.dataset.close!).close());
}
click("help", () => el<HTMLDialogElement>("help-dialog").showModal());
click("new", () => {
    if (generation.pending || !canLeave()) return;
    text("new-error", "");
    el<HTMLDialogElement>("new-dialog").showModal();
});
onSubmit("new-form", data =>
    run(() =>
        serial(async () => {
            const form = el<HTMLFormElement>("new-form");
            const submit = form.querySelector<HTMLButtonElement>("button:not([type])")!;
            submit.disabled = true;
            try {
                const field = (name: string) => String(data.get(name)).trim();
                const { id, file, kind, terrain, palette } = Object.fromEntries(
                    ["id", "file", "kind", "terrain", "palette"].map(name => [name, field(name)]),
                );
                const doc = await post<MapDocument>("new", {
                    id,
                    file,
                    kind,
                    terrain,
                    palette: palette || undefined,
                    width: Number(field("width")),
                    height: Number(field("height")),
                });
                generation.detach();
                activeLocation = undefined;
                currentFloor = undefined;
                locationWarnings = [];
                activate([{ key: doc.key, x: 0, y: 0, label: doc.id }], [doc]);
                el<HTMLDialogElement>("new-dialog").close();
                notice("Created source map.");
                updateMaps = [];
                run(searchMaps);
            } catch (error) {
                text("new-error", errMessage(error));
            } finally {
                submit.disabled = false;
            }
        })
    ));

function goToFloor(z: number) {
    const location = activeLocation;
    if (!location?.floors.includes(z) || z === currentFloor || busy || generation.pending) return;
    if (showingSourcePreview()) return;
    select("floor").value = String(currentFloor);
    if (generation.current) generation.goToFloor(z);
    else run(() => openLocation(location, z));
}
function stepFloor(direction: number) {
    if (currentFloor === undefined || !activeLocation) return;
    goToFloor(activeLocation.floors[activeLocation.floors.indexOf(currentFloor) + direction]);
}
onChange("floor", () => goToFloor(Number(value("floor"))));
click("floor-down", () => stepFloor(-1));
click("floor-up", () => stepFloor(1));
let ghostRequest = 0;
onChange("ghost", () =>
    run(async () => {
        const request = ++ghostRequest;
        const location = activeLocation;
        const floor = currentFloor;
        const z = value("ghost");
        ghost = undefined;
        if (location && z) {
            const data = generation.current
                ? await generation.data(Number(z), undefined, generation.historical?.view.id)
                : await obtainFloor(location, Number(z));
            if (request !== ghostRequest || location !== activeLocation || floor !== currentFloor) return;
            ghost = new Editor();
            ghost.setSegments(data.segments, data.docs);
            run(() => hydrate(data.docs));
        }
        viewport.request();
    }));
onSubmit("assemble", data =>
    run(() =>
        serial(async () => {
            if (generation.current) return;
            if (generation.pending || updatePreview) {
                notice("Close the current preview before assembling segments.");
                return;
            }
            const key = value("assemble-key");
            if (!key) return;
            const doc = editor.documents.get(key) ?? await fetchMap(key);
            const x = Number(data.get("x"));
            const y = Number(data.get("y"));
            const occupied = editor.segments.some(segment => {
                const other = editor.documents.get(segment.key)!;
                return x < segment.x + other.width && x + doc.width > segment.x
                    && y < segment.y + other.height && y + doc.height > segment.y;
            });
            if (occupied) return notice("The segment overlaps an existing map.");
            const old = [...editor.documents.values()];
            activate([...editor.segments, { key: doc.key, x, y, label: doc.id }], [
                ...old.filter(other => other.key !== doc.key),
                doc,
            ], { preserve: !!old.length });
            if (old.length) setFocus({ x, y });
            notice("Added segment to the current view.");
        })
    ));
onSubmit("cell-edit", data => {
    if (!focused || frozen()) return;
    const terrain = String(data.get("terrain") ?? "").trim();
    const furniture = String(data.get("furniture")).trim() || null;
    apply([{ ...focused, ...(terrain ? { terrain } : {}), furniture }], "Edit cell");
});
for (const [kind, [name]] of Object.entries(placementKinds)) select("placement-kind").add(option(name, kind));
onChange("placement-kind", fillPlacementForm);
onChange("placement-index", fillPlacementForm);
function editPlacement(remove: boolean) {
    if (!focused || frozen() || generation.current) return;
    try {
        const placement = chosenPlacement();
        const kind = value("placement-kind");
        const data: unknown = remove ? undefined : JSON.parse(value("placement-data"));
        if (!remove && (!data || typeof data !== "object" || Array.isArray(data))) {
            throw new Error("Placement properties must be a JSON object.");
        }
        const at = remove ? focused : { x: input("placement-x").valueAsNumber, y: input("placement-y").valueAsNumber };
        editor.placement(focused, placement, kind, data as Record<string, unknown> | undefined, at);
        notice(remove ? "Placement deletion staged." : "Placement staged.");
        setFocus(at);
        renderInspector();
        refreshControls();
    } catch (error) {
        unexpected(error);
    }
}
onSubmit("placement", () => editPlacement(false));
click("placement-delete", () => editPlacement(true));

click("overlay", () =>
    run(() =>
        serial(async () => {
            const doc = activeDoc();
            if (!doc || !single()) return;
            const { x, y } = (focused && editor.owner(focused)) || { x: 0, y: 0 };
            const overmapTileSize = 24;
            const corner = (coordinate: number) => Math.floor(coordinate / overmapTileSize) * overmapTileSize;
            const origin = [corner(x), corner(y)];
            const { placement_changes: _, ...payload } = editor.payload(doc.key);
            const preview = await post<Preview>("overlay", { ...payload, update: value("update"), origin });
            updatePreview = {
                ...preview,
                changes: preview.changes.flatMap(change => {
                    const cell = editor.read(toCanvas([change])[0]);
                    if (!cell) return [];
                    const terrain = change.terrain !== cell.terrain ? change.terrain : undefined;
                    const furniture = change.furniture !== cell.furniture ? change.furniture : undefined;
                    return terrain !== undefined || furniture !== undefined ? [{ ...change, terrain, furniture }] : [];
                }),
            };
            notice(`Update preview only · ${updatePreview.changes.length} affected cells`);
            renderInspector();
            renderWarnings();
        })
    ));
click("clear-overlay", () => {
    updatePreview = undefined;
    notice("Update preview closed.");
    renderInspector();
    renderWarnings();
    refreshControls();
});
const toolMenus = [...document.querySelectorAll<HTMLDetailsElement>(".tool-menu")];
document.addEventListener("click", event => {
    if (!(event.target instanceof Element)) return;
    const target = event.target;
    for (const menu of toolMenus) {
        if (!menu.contains(target)) menu.open = false;
        else if (target.closest("button, a") && menu.id === "more-menu") {
            menu.open = false;
            menu.querySelector("summary")?.focus();
        }
    }
}, { capture: true });

document.addEventListener("keydown", event => {
    if (event.key === "Escape") {
        const menu = toolMenus.find(menu => menu.open);
        if (menu) {
            menu.open = false;
            menu.querySelector("summary")?.focus();
            event.preventDefault();
        } else if (!document.querySelector("dialog[open]")) {
            const pane = (Object.keys(drawers) as Drawer[]).find(id => !el(id).hidden);
            if (pane) {
                closeDrawer(pane, el(drawers[pane]));
                event.preventDefault();
            }
        }
    }
    const target = event.target;
    if (
        event.defaultPrevented
        || (target instanceof HTMLElement && target.closest("input, textarea, select, dialog, [contenteditable]"))
    ) return;
    const chord = event.metaKey || event.ctrlKey;
    if (chord && !event.altKey) {
        switch (event.key.toLowerCase()) {
            case "s":
                event.preventDefault();
                run(() => validateOrSave(true));
                break;
            case "z":
                event.preventDefault();
                history(event.shiftKey ? "redo" : "undo");
                break;
            case "y":
                event.preventDefault();
                history("redo");
                break;
            case "c":
                if (selection && target === canvas) {
                    event.preventDefault();
                    copySelection();
                }
                break;
            case "v":
                if (target === canvas) {
                    event.preventDefault();
                    pasteSelection();
                }
                break;
        }
    } else if (event.key === "Escape") {
        if (gesture) gesture = undefined;
        else {
            selection = null;
            keyboardAnchor = undefined;
        }
        refreshControls();
    }
});
window.addEventListener("beforeunload", event => {
    if (editor.dirty) event.preventDefault();
});

async function initTilesets() {
    const list = await get<TilesetEntry[]>("tilesets");
    const node = select("tileset");
    const previous = node.value;
    node.replaceChildren(...list.map(set => option(set.name, set.id)), option("Symbol fallback", ""));
    node.value = list.some(set => set.id === previous) ? previous : pickTileset(list) ?? "";
    try {
        await changeTileset(node.value);
    } catch (error) {
        node.value = "";
        await changeTileset("");
        tilesetWarning = errMessage(error);
        renderWarnings();
    }
}
renderInspector();
renderLocations();
refreshControls();
run(() =>
    get<{ ai: boolean; warnings: string[] }>("status").then(status => {
        aiEnabled = status.ai;
        baseWarnings = status.warnings;
        renderWarnings();
        refreshControls();
    })
);
run(initTilesets);
