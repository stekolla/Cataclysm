import { get } from "./api";
import { create, debounce, el, errMessage, onChange, onInput, option, select, show, text, value } from "./dom";
import { loadDusk, type Renderer } from "./renderer";

type Location = { key: string; name: string };
type View = { label: string; cells: [id: string, position: [x: number, y: number], raw: string][] };
type Site = { views: View[]; partial: boolean };

export function setupOvermapArt() {
    const panel = el<HTMLDetailsElement>("overmap-art-panel");
    const siteSelect = select("overmap-art-site");
    const viewSelect = select("overmap-art-view");
    const canvas = el<HTMLCanvasElement>("overmap-art-preview");
    const status = (message: string) => text("overmap-art-status", message);
    let renderer: Renderer;
    let locations: Location[] = [];
    let site: Site | undefined;
    let ready = false;
    let pending = false;
    let selectionRequest = 0;

    function render() {
        show("overmap-art-preview", false);
        if (!site) return;
        const view = site.views[viewSelect.selectedIndex];
        if (!view?.cells.length) {
            status("This location has no fixed preview. Inspect its generated layout in game.");
            return;
        }
        const x = view.cells.map(([, point]) => point[0]);
        const y = view.cells.map(([, point]) => point[1]);
        const x0 = Math.min(...x);
        const y0 = Math.min(...y);
        const width = Math.max(...x) - x0 + 1;
        const height = Math.max(...y) - y0 + 1;
        if (width * height > 1024) {
            status("This floor is too large for an editor preview.");
            return;
        }
        canvas.width = width * renderer.width;
        canvas.height = height * renderer.height;
        const ctx = canvas.getContext("2d");
        if (!ctx) {
            status("The browser could not create an artwork preview.");
            return;
        }
        ctx.imageSmoothingEnabled = false;
        const missing = new Set<string>();
        for (const [id, [x, y], raw] of view.cells) {
            const dx = (x - x0) * renderer.width;
            const dy = (y - y0) * renderer.height;
            if (renderer.drawOvermap(ctx, id, raw, dx, dy)) continue;
            missing.add(id);
            ctx.fillStyle = "#653143";
            ctx.fillRect(dx, dy, renderer.width, renderer.height);
        }
        show("overmap-art-preview", true);
        canvas.setAttribute(
            "aria-label",
            `${siteSelect.selectedOptions[0].text} · ${view.label} · Dusk overmap artwork`,
        );
        status(
            [
                missing.size ? `Missing artwork for ${Array.from(missing).join(", ")}.` : "",
                site.partial ? "Shows fixed placements and authored chunks. Check alternate layouts in game." : "",
            ].filter(Boolean).join(" "),
        );
    }

    async function openSite() {
        const request = ++selectionRequest;
        site = undefined;
        viewSelect.replaceChildren();
        viewSelect.disabled = true;
        show("overmap-art-preview", false);
        status("Loading location…");
        try {
            const selected = await get<Site>("overmap-art/site", { key: siteSelect.value });
            if (selectionRequest !== request) return;
            site = selected;
            viewSelect.replaceChildren(...site.views.map((view, index) => option(view.label, String(index))));
            viewSelect.disabled = site.views.length < 2;
            render();
        } catch (error) {
            if (selectionRequest === request) status(errMessage(error));
        }
    }

    function filterSites() {
        if (!ready) return;
        const previous = siteSelect.value;
        const terms = value("overmap-art-query").trim().toLowerCase().split(/\s+/);
        const groups = new Map<string, HTMLOptGroupElement>();
        for (const location of locations) {
            if (!terms.every(term => location.name.toLowerCase().includes(term))) continue;
            const [kind] = location.key.split("/");
            let group = groups.get(kind);
            if (!group) {
                group = create("optgroup");
                group.label = kind === "city_building" ? "City buildings" : "Overmap specials";
                groups.set(kind, group);
            }
            group.append(option(location.name, location.key));
        }
        siteSelect.replaceChildren(...groups.values());
        siteSelect.disabled = groups.size === 0;
        if (!groups.size) {
            selectionRequest++;
            site = undefined;
            viewSelect.replaceChildren();
            viewSelect.disabled = true;
            show("overmap-art-preview", false);
            status("No matching locations.");
        } else if ([...siteSelect.options].some(option => option.value === previous)) {
            siteSelect.value = previous;
        } else {
            void openSite();
        }
    }

    onInput("overmap-art-query", debounce(filterSites));
    onChange("overmap-art-site", () => void openSite());
    onChange("overmap-art-view", render);
    panel.addEventListener("toggle", async () => {
        if (!panel.open || ready || pending) return;
        pending = true;
        status("Loading Dusk overmap artwork…");
        try {
            const [entries, [dusk, warning]] = await Promise.all([
                get<Location[]>("overmap-art"),
                loadDusk(undefined, "overmap"),
            ]);
            if (warning) throw new Error(warning);
            renderer = dusk;
            locations = entries;
            ready = true;
            filterSites();
        } catch (error) {
            status(errMessage(error));
        } finally {
            pending = false;
        }
    });
}
