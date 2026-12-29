import { type Cell, type MapDocument, post } from "./api";
import { click, create, el, enabled, errMessage, onSubmit, show, text, value } from "./dom";
import { type Renderer, renderPNG } from "./renderer";

type Sample = {
    width: number;
    height: number;
    seed: number;
    cells: (Pick<Cell, "terrain" | "furniture" | "visual"> & { items?: string[]; move_cost: number })[][];
    vehicles: {
        id: string;
        origin: number[];
        installed: { id: string; offset: number[]; hp: number; broken: boolean; cargo?: string[] }[];
        footprint: [number, number][];
    }[];
    events: { position: number[]; category: string; mapgen?: string[] }[];
    warnings: string[];
    dropped: number;
};

export function inspectAsset(id: string) {
    const container = create("div");
    const button = create("button", "Inspect registered tile");
    button.onclick = async () => {
        button.disabled = true;
        button.textContent = "Reading engine definitions…";
        try {
            const detail = await post<Record<string, string | string[] | number>>(
                "preview/asset?asset=" + encodeURIComponent(id),
            );
            container.replaceChildren(
                create("strong", "Registered tile"),
                ...Object.entries(detail).map(([k, v]) =>
                    create("p", k.replaceAll("_", " ") + " · " + (Array.isArray(v) ? v.join(", ") : v))
                ),
            );
        } catch (error) {
            button.disabled = false;
            button.textContent = "Retry";
            container.replaceChildren(button, create("p", errMessage(error)));
        }
    };
    container.append(button);
    return container;
}

export function setupEnginePreview(source: () => MapDocument | undefined, renderer: () => Renderer) {
    const dialog = el<HTMLDialogElement>("engine-dialog");
    const image = el<HTMLImageElement>("engine-image");
    let sample: Sample | undefined;
    let serial = 0;
    const sources = new Map<number, string>();
    const generate = async () => {
        const doc = source();
        if (!doc) return;
        const id = ++serial;
        sample = undefined;
        enabled("engine-run", false);
        show("engine-image", false);
        text("engine-cell", "");
        text("engine-status", "Generating from saved content…");
        try {
            const rotation = Number(value("engine-rotation"));
            const data = await post<Sample>("preview", {
                key: doc.key,
                revision: doc.revision,
                seed: Number(value("engine-seed")),
                rotation,
            });
            const rows = data.cells.map(row =>
                row.map(cell => ({
                    ...cell,
                    furniture: cell.furniture ?? null,
                    symbol: "",
                    placements: [],
                    warnings: [],
                }))
            );
            const tiles = renderer();
            await tiles.definitions.loadCells(rows.flat());
            if (id !== serial) return;
            const redraw = () => {
                const mode = value("engine-mode");
                image.src = renderPNG(tiles, data.width, data.height, ({ x, y }) => {
                    const cell = rows[y]?.[x];
                    if (!cell?.visual) return cell;
                    if (mode === "structure") return { ...cell, visual: undefined };
                    if (mode === "near" && cell.visual.access === "adjacent") {
                        return { ...cell, visual: { ...cell.visual, access: "exposed" } };
                    }
                    return cell;
                }, 2048);
            };
            el<HTMLSelectElement>("engine-mode").onchange = redraw;
            redraw();
            image.alt = doc.id + " engine preview";
            show("engine-image", true);
            sample = data;
            const nested = new Set<string>();
            sources.clear();
            for (const event of data.events) {
                if (!event.mapgen?.length) continue;
                for (const name of event.mapgen.slice(1)) nested.add(name);
                const [x, y] = event.position;
                const key = y * data.width + x;
                if (event.category === "furniture" || !sources.has(key) || !data.cells[y]?.[x]?.furniture) {
                    sources.set(key, event.mapgen.join(" → "));
                }
            }
            text(
                "engine-status",
                [
                    `${data.width} × ${data.height} · Seed ${data.seed} · ${rotation}°`,
                    nested.size ? `${nested.size} nested sources` : "",
                    data.vehicles.length
                        ? `Vehicle footprints in tile details · ${data.vehicles.map(v => v.id).join(", ")}`
                        : "",
                    ...data.warnings,
                    data.dropped ? "Partial trace" : "",
                ].filter(Boolean).join(" · "),
            );
            inspect(0, 0);
        } catch (error) {
            if (id === serial) text("engine-status", errMessage(error));
        } finally {
            if (id === serial) enabled("engine-run", true);
        }
    };
    let x = 0, y = 0;
    function inspect(a: number, b: number) {
        if (!sample) return;
        x = Math.min(sample.width - 1, Math.max(0, a));
        y = Math.min(sample.height - 1, Math.max(0, b));
        const cell = sample.cells[y][x];

        const vehicles = sample.vehicles.filter(v => v.footprint.some(([a, b]) => a === x && b === y));
        text(
            "engine-cell",
            [
                `(${x}, ${y})`,
                cell.terrain,
                cell.furniture,
                cell.visual?.access,
                cell.visual?.state,
                ...vehicles.flatMap(
                    v => [
                        v.id,
                        ...v.installed.filter(p => p.offset[0] + v.origin[0] === x && p.offset[1] + v.origin[1] === y)
                            .map(p =>
                                [p.id, p.broken ? "broken" : p.hp + " HP", p.cargo?.join(", ")].filter(Boolean).join(
                                    " ",
                                )
                            ),
                    ]
                ),
                cell.items?.join(", "),
                sources.get(y * sample.width + x),
            ].filter(Boolean).join(" · "),
        );
    }
    image.onpointermove = e => {
        if (!sample) return;
        const r = image.getBoundingClientRect();
        inspect(
            Math.floor((e.clientX - r.left) * sample.width / r.width),
            Math.floor((e.clientY - r.top) * sample.height / r.height),
        );
    };
    image.onkeydown = e => {
        const moves: Record<string, number[]> = {
            ArrowRight: [1, 0],
            ArrowLeft: [-1, 0],
            ArrowUp: [0, -1],
            ArrowDown: [0, 1],
        };
        if (moves[e.key]) {
            e.preventDefault();
            const [dx, dy] = moves[e.key];
            inspect(x + dx, y + dy);
        }
    };
    click("engine-preview", () => {
        text("engine-title", "Engine preview · " + source()?.id);
        dialog.showModal();
        void generate();
    });
    click("engine-close", () => dialog.close());
    dialog.onclose = () => {
        serial++;
        sample = undefined;
    };
    onSubmit("engine-form", () => void generate());
}
