import { expect, type Page, test } from "@playwright/test";
import type { Screenshot } from "../src/generated-render";

const atlas = `<svg xmlns="http://www.w3.org/2000/svg" width="32" height="16">
<path fill="#288137" d="M0 0h16v16H0z"/><path fill="#184cab" d="M24 0h8v16h-8z"/></svg>`;
const raw = {
    format_version: 1,
    generation: { seed: 17, label: "<img src='https://untrusted.invalid/'>" },
    bounds: { min: [-24, 12, -1], max: [0, 12, 0] },
    segments: [{ position: [-1, 0, 0], terrain: "facility" }, { position: [0, 0, 0], terrain: "annex" }],
    roads: [{ position: [-36, 12, 0], terrain: "road_ns" }],
    floors: [{
        z: 0,
        tiles: [{
            position: [-24, 12, 0],
            terrain: "t_floor",
            furniture: "f_desk",
            passable: false,
            door: "locked",
            vertical: ["down"],
        }, { position: [0, 12, 0], terrain: "t_floor", furniture: "f_null", passable: true }],
    }, { z: -1, tiles: [{ position: [0, 12, -1], terrain: "t_floor", furniture: "f_null", passable: true }] }],
    deferred_spawns: [{ position: [-24, 12, 0], id: "spawn", count: 5 }],
    items: [{ position: [-24, 12, 0], id: "object" }],
};

const nativeDraft = "00000000000000000000000000000000";

async function serve(page: Page, url = "/generated.html") {
    const requests: { method: string; url: string }[] = [];
    page.on("request", request => requests.push({ method: request.method(), url: request.url() }));
    await page.route("**/api/**", route => {
        const { pathname: path, searchParams } = new URL(route.request().url());
        if (path === `/api/generation/${nativeDraft}/native` && searchParams.get("revision") === "4") {
            return route.fulfill({ json: raw });
        }
        if (path === "/api/tilesets") return route.fulfill({ json: [{ id: "set", name: "Fixture atlas" }] });
        if (path === "/api/tileset") {
            return route.fulfill({
                json: {
                    config: {
                        tile_info: [{ width: 16, height: 16 }],
                        "tiles-new": [{
                            file: "base.png",
                            tiles: [{ id: "t_floor", fg: 0 }, { id: "f_desk", fg: 1 }, {
                                id: "f_join",
                                fg: 0,
                                multitile: true,
                                additional_tiles: [{ id: "unconnected", fg: 1 }],
                            }],
                        }],
                    },
                    atlases: { "base.png": { width: 32, height: 16, url: "/api/atlas" } },
                },
            });
        }
        if (path === "/api/atlas") return route.fulfill({ body: atlas, contentType: "image/svg+xml" });
        return route.fulfill({ json: [] });
    });
    await page.goto(url);
    return requests;
}

const upload = (page: Page, data: unknown, side: "A" | "B" = "A") =>
    page.locator(side === "A" ? "#export-file" : "#compare-file").setInputFiles({
        name: `map-${side}.json`,
        mimeType: "application/json",
        buffer: Buffer.from(JSON.stringify(data)),
    });

const pixels = (page: Page, options: Screenshot) =>
    page.evaluate(async options => {
        const image = new Image();
        image.src = await window.renderGeneratedPNG(options);
        await image.decode();
        const canvas = document.createElement("canvas");
        canvas.width = image.width;
        canvas.height = image.height;
        const ctx = canvas.getContext("2d")!;
        ctx.drawImage(image, 0, 0);
        const color = (x: number, y: number) => [...ctx.getImageData(x, y, 1, 1).data].slice(0, 3);
        return { size: [image.width, image.height], left: color(1, 2), right: color(12, 2) };
    }, options);

test("previews an edited world plan and invalidates prior downloads after changes", async ({ page }) => {
    await serve(page);
    const plan = { kind: "world-plan", template: "fixture" };
    await page.route(
        "**/api/world",
        route =>
            route.fulfill({ json: [{ plan, purpose: "Fixture network", connections: ["road"], extend: ["road"] }] }),
    );
    await page.route(
        "**/api/world/preview",
        route =>
            route.fulfill({
                json: { capture: raw, special: { id: "draft_fixture" }, sample: { segments: 2, aligned_seams: 1 } },
            }),
    );
    await page.getByText("World plans", { exact: true }).click();
    await page.getByLabel("Extra tiles per road approach").fill("3");
    await page.getByLabel("Require existing road").check();
    const request = page.waitForRequest("**/api/world/preview");
    await page.getByText("Preview as Map A").click();
    expect((await request).postDataJSON().plan).toEqual({ ...plan, extend: { road: 3 }, require_existing: ["road"] });
    await expect(page.locator("#notice")).toContainText("draft_fixture.json");
    await expect(page.getByText("Save special")).toBeVisible();
    await page.getByLabel("World seed").fill("18");
    await expect(page.getByText("Save special")).toBeHidden();
});

test("loads the export locally, composes atlas layers and captures cropped independent overlays", async ({ page }) => {
    const requests = await serve(page);
    await upload(page, raw);
    await expect(page.getByRole("button", { name: "Download floor PNG" })).toBeEnabled();
    await expect(page.locator("#inspection")).toContainText("(-24, 12, 0)");
    await expect(page.locator("#inspection")).toContainText("facility (-1, 0, 0)");
    await expect(page.locator("#inspection")).toContainText("spawn × 5");
    await expect(page.locator("#inspection")).toContainText("down");
    const crop: Screenshot["crop"] = [-24, 12, -24, 12];
    const base = await pixels(page, { crop });
    expect(base).toEqual({ size: [16, 16], left: [40, 129, 55], right: [24, 76, 171] });
    expect((await pixels(page, { crop, overlays: ["doors"] })).left).not.toEqual(base.left);
    expect((await pixels(page, { crop, overlays: ["roads"] })).right).toEqual([255, 188, 77]);
    expect((await pixels(page, { crop, overlays: ["vertical"] })).right).toEqual(base.right);
    await page.getByText("Generation", { exact: true }).click();
    await expect(page.locator("#generation")).toContainText("<img src='https://untrusted.invalid/'>");
    await expect(page.locator("#generation img")).toHaveCount(0);
    await expect(page.getByRole("button", { name: /^Save|Undo|Redo|New$/ })).toHaveCount(0);
    expect(requests.every(request => request.method === "GET" && !request.url.includes("untrusted.invalid"))).toBe(
        true,
    );
});

test("changes floors, inspects sparse cells by keyboard, and retains the last valid export", async ({ page }) => {
    await page.setViewportSize({ width: 420, height: 760 });
    await serve(page);
    await upload(page, raw);
    const canvas = page.locator("#canvas");
    await expect(canvas).toBeVisible();
    expect((await canvas.boundingBox())!.height).toBeGreaterThan(200);
    await canvas.press("ArrowRight");
    await expect(page.locator("#inspection")).toContainText("(-23, 12, 0)");
    await expect(page.locator("#inspection")).toContainText("Not present in this export");
    const floors = page.getByRole("combobox", { name: "Floor", exact: true });
    await floors.selectOption("-1");
    await expect(page.locator("#inspection")).toContainText("(-23, 12, -1)");
    await expect(page.getByLabel("Doors (L / C / O)", { exact: true })).not.toBeChecked();
    await page.getByLabel("Doors (L / C / O)", { exact: true }).check();
    await upload(page, { ...raw, format_version: 2 });
    await expect(page.locator("#notice")).toContainText("only version 1 is supported");
    await expect(floors).toHaveValue("-1");
});

test("opens a validated draft capture and renders offset floors and stitched construction previews", async ({ page }) => {
    await serve(page, `/generated.html?draft=${nativeDraft}&revision=4`);
    await expect(page.locator("#notice")).toContainText("Native validation capture as Map A · 2 floors");
    await expect(page.getByRole("button", { name: "Download floor PNG" })).toBeEnabled();
    expect((await pixels(page, { floor: -1, review: true })).size).toEqual([16, 16]);

    const size = await page.evaluate(async () => {
        const terrain = { terrain: "t_floor", furniture: null, symbol: "", warnings: [], placements: [] };
        const tiles = Array.from({ length: 24 }, () => Array.from({ length: 24 }, () => terrain));
        const docs = ["west", "east"].map(key => ({
            key,
            cells: tiles,
            id: key,
            ids: [key],
            kind: "draft",
            file: "",
            index: 0,
            revision: "0",
            warnings: [],
            placements: [],
            metadata: {},
            width: 24,
            height: 24,
        }));
        const segments = [{ key: "west", x: 24, y: 0, label: "West" }, { key: "east", x: 48, y: 0, label: "East" }];
        const image = new Image();
        image.src = await window.renderConstructionPNG({ segments, docs, warnings: [] });
        await image.decode();
        return [image.width, image.height];
    });
    expect(size).toEqual([48 * 16, 24 * 16]);
});

test("renders the isolated and joined sprites separately on a palette sheet", async ({ page }) => {
    await serve(page);
    const swatches = await page.evaluate(async () => {
        const image = new Image();
        image.src = await window.renderConstructionPNG({ contactSheet: { layer: "furniture", ids: ["f_join"] } });
        await image.decode();
        const canvas = document.createElement("canvas");
        canvas.width = image.width;
        canvas.height = image.height;
        const ctx = canvas.getContext("2d")!;
        ctx.drawImage(image, 0, 0);
        const pixels = ctx.getImageData(0, 0, canvas.width, canvas.height).data;
        const colors = new Set<string>();
        for (let i = 0; i < pixels.length; i += 4) {
            const rgb = pixels.slice(i, i + 3).join(",");
            if (rgb === "24,76,171" || rgb === "40,129,55") colors.add(rgb);
        }
        return [...colors];
    });
    expect(swatches).toEqual(["24,76,171", "40,129,55"]);
});

test("compares sparse exports, shares floor and selection across views, and captures difference PNGs", async ({ page }) => {
    await page.setViewportSize({ width: 420, height: 760 });
    await serve(page);
    await upload(page, {
        format_version: 1,
        map: { ...raw, segments: [...raw.segments, { position: [0, 0, -1], terrain: "basement" }] },
    });
    await expect(page.getByRole("button", { name: "Download floor PNG" })).toBeEnabled();
    const [first, second] = raw.floors[0].tiles;
    await upload(page, {
        ...raw,
        generation: { runtime: "browser" },
        segments: [...raw.segments, { position: [0, 0, -1], terrain: "basement" }],
        coverage: { unavailable_segments: [[0, 0, -1]], monsters: "active" },
        floors: [{ z: 0, tiles: [{ ...first, door: "open", passable: true }, second] }],
        deferred_spawns: undefined,
        monsters: [{ position: [-24, 12, 0], id: "live_creature" }],
    }, "B");
    const view = page.getByRole("combobox", { name: "View", exact: true });
    await expect(view).toHaveValue("difference");
    const comparison = page.locator("#comparison-status");
    await expect(comparison).toContainText("Footprints match.");
    await expect(comparison).toContainText("1 changed square");
    await expect(comparison).toContainText("Only Map A captures deferred spawns.");
    await expect(comparison).toContainText("Only Map B captures live monsters.");
    await expect(page.getByRole("list", { name: "Difference legend" })).toBeVisible();
    const inspection = page.locator("#inspection");
    await expect(inspection).toContainText("locked");
    await expect(inspection).toContainText("open");
    await expect(inspection).toContainText("live_creature");
    const crop: Screenshot["crop"] = [-24, 12, -24, 12];
    expect(await pixels(page, { crop, view: "difference" })).not.toEqual(await pixels(page, { crop, view: "b" }));
    await page.locator("#canvas").press("ArrowRight");
    await view.selectOption("a");
    await view.selectOption("b");
    await expect(inspection).toContainText("(-23, 12, 0)");
    await page.getByRole("combobox", { name: "Floor", exact: true }).selectOption("-1");
    await view.selectOption("difference");
    await expect(inspection).toContainText("(-23, 12, -1)");
    await expect(comparison).toContainText("Some map squares could not be compared");
    await page.getByRole("button", { name: "Remove Map B" }).click();
    await expect(view).toBeHidden();
    await expect(comparison).toBeHidden();
});
