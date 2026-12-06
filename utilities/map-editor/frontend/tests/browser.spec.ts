import { expect, type Page, test } from "@playwright/test";
import type { AssistantRequest, MapDocument, Save } from "../src/api";
import { cell, map, tile } from "./fixture";

const west = map("west", [[cell(), cell()], [cell("t_wall"), cell("t_floor", { locked: "Randomized" })]]);
const east = map("east");
const basement = map("basement", Array.from({ length: 28 }, () => Array.from({ length: 28 }, () => cell())));
const update = { ...map("after_quest"), kind: "update" };
const documents = [west, east, basement, update];
const serve = async (page: Page) => {
    const requests: { assistant: AssistantRequest[]; validate: Save[]; batch: Save[][]; save: Save[] } = {
        assistant: [],
        validate: [],
        batch: [],
        save: [],
    };
    const errors: string[] = [];
    page.on("pageerror", error => errors.push(error.message));
    const saved = ({ key, changes }: Save): MapDocument => {
        const doc = documents.find(doc => doc.key === key)!;
        const cells = doc.cells.map((row, y) =>
            row.map((cell, x) => ({ ...cell, ...changes.find(change => change.x === x && change.y === y) }))
        );
        return { ...doc, cells, revision: "saved" };
    };
    await page.route("**/api/**", async route => {
        const url = new URL(route.request().url());
        const path = url.pathname.replace("/api/", "");
        const q = url.searchParams.get("q") ?? "";
        let json: unknown;
        switch (path) {
            case "status":
                json = { ai: true, warnings: [] };
                break;
            case "maps":
                json = documents.filter(doc => [doc.id, doc.kind, doc.file].some(term => term.includes(q)));
                break;
            case "map":
                json = documents.find(doc => doc.key === url.searchParams.get("key"));
                break;
            case "tiles": {
                const layer = url.searchParams.get("layer");
                json = [tile("t_grass"), tile("t_floor"), tile("t_wall"), tile("f_desk")].filter(tile =>
                    tile.layer === layer && tile.id.includes(q)
                );
                break;
            }
            case "tilesets":
                json = [];
                break;
            case "locations":
                json = [{ id: "Compound", floors: [0, -1] }];
                break;
            case "location":
                json = {
                    segments: url.searchParams.get("z") === "-1"
                        ? [{ key: "basement", x: -12, y: 30, label: "Basement" }]
                        : [{ key: "west", x: -2, y: 0, label: "West wing" }, {
                            key: "east",
                            x: 0,
                            y: 0,
                            label: "East wing",
                        }],
                    warnings: [],
                };
                break;
            case "validate":
                requests.validate.push(route.request().postDataJSON());
                json = { warnings: [] };
                break;
            case "save": {
                const payload: Save = route.request().postDataJSON();
                requests.save.push(payload);
                if (requests.save.length === 1) {
                    await route.fulfill({ status: 409, json: { detail: "The source changed externally." } });
                    return;
                }
                json = saved(payload);
                break;
            }
            case "save-batch": {
                const { maps } = route.request().postDataJSON();
                requests.batch.push(maps);
                json = maps.map(saved);
                break;
            }
            case "overlay": {
                const { origin: [x, y] } = route.request().postDataJSON();
                json = { changes: [{ x, y, furniture: "f_desk" }], warnings: ["Preview warning"] };
                break;
            }
            case "assistant": {
                const body: AssistantRequest = route.request().postDataJSON();
                requests.assistant.push(body);
                const events = [{ type: "text", text: body.draft?.length ? "Refined." : "Placed a desk." }, {
                    type: "usage",
                    input: 30,
                    output: 8,
                }, {
                    type: "proposal",
                    changes: body.draft?.length
                        ? [{ x: 0, y: 0, furniture: "f_desk" }, { x: 1, y: 0, furniture: "f_desk" }]
                        : [{ x: 0, y: 0, furniture: "f_desk" }],
                }];
                await route.fulfill({
                    contentType: "application/x-ndjson",
                    body: events.map(item => JSON.stringify(item)).join("\n"),
                });
                return;
            }
            default:
                return route.fulfill({ status: 404, json: { detail: "Unexpected fixture request" } });
        }
        await route.fulfill({ json });
    });
    await page.goto("/");
    return { requests, errors };
};

test("revision conflicts preserve drafts and successful saves clear editor history", async ({ page }) => {
    const { requests, errors } = await serve(page);
    await page.locator("#maps").getByRole("button", { name: /^west / }).click();
    await page.locator("#tiles").getByRole("button", { name: /^t_grass / }).click();
    await page.locator("#canvas").press("Enter");
    await expect(page.locator("#inspector")).toContainText("Terrain: t_grass");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await expect(page.locator("#notice")).toContainText("Use Reload");
    await expect(page.locator("#status")).toContainText("Modified");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await expect(page.locator("#notice")).toHaveText("Saved to source.");
    await expect(page.getByRole("button", { name: "Undo", exact: true })).toBeDisabled();
    expect(requests.save[1]).toMatchObject({
        key: "west",
        revision: "base",
        changes: [{ x: 0, y: 0, terrain: "t_grass" }],
    });
    expect(errors).toEqual([]);
});

test("assistant drafts are refined, rejected, accepted and separately undoable", async ({ page }) => {
    const { requests } = await serve(page);
    await page.locator("#maps").getByRole("button", { name: /^west / }).click();
    await page.locator("#tiles").getByRole("button", { name: /^t_grass / }).click();
    await page.locator("#canvas").press("Enter");
    await page.getByText("AI assistant", { exact: true }).click();
    await page.getByLabel("Scope").selectOption("map");
    await page.getByLabel("Message", { exact: true }).fill("Add a desk.");
    await page.getByRole("button", { name: "Send", exact: true }).click();
    await expect(page.locator("#proposal-label")).toHaveText("1 proposed cells");
    await expect(page.getByRole("button", { name: "Save", exact: true })).toBeDisabled();
    await page.getByLabel("Message", { exact: true }).fill("Add another.");
    await page.getByRole("button", { name: "Send", exact: true }).click();
    await expect(page.locator("#proposal-label")).toHaveText("2 proposed cells");
    expect(requests.assistant[1]).toMatchObject({
        changes: [{ x: 0, y: 0, terrain: "t_grass" }],
        draft: [{ x: 0, y: 0, furniture: "f_desk" }],
    });
    await page.getByRole("button", { name: "Reject", exact: true }).click();
    await expect(page.locator("#inspector")).toContainText("Terrain: t_grass · Furniture: none");
    await page.getByLabel("Message", { exact: true }).fill("Add one desk after all.");
    await page.getByRole("button", { name: "Send", exact: true }).click();
    await page.getByRole("button", { name: "Accept", exact: true }).click();
    await expect(page.locator("#inspector")).toContainText("Terrain: t_grass · Furniture: f_desk");
    await page.getByRole("button", { name: "Undo", exact: true }).click();
    await expect(page.locator("#inspector")).toContainText("Terrain: t_grass · Furniture: none");
    expect(requests.save).toEqual([]);
});

test("a composed floor validates each segment and saves through one batch", async ({ page }, info) => {
    const { requests } = await serve(page);
    await page.getByText("Locations & segments", { exact: true }).click();
    await page.locator("#locations").getByRole("button", { name: /Compound/ }).click();
    await expect(page.locator("#map-title")).toContainText("Compound · floor 0");
    await page.locator("#tiles").getByRole("button", { name: /^t_grass / }).click();
    await page.getByRole("combobox", { name: "Tool", exact: true }).selectOption("fill");
    await page.locator("#canvas").press("Enter");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await expect(page.locator("#notice")).toHaveText("Saved to source.");
    expect(requests.validate.map(payload => payload.key).sort()).toEqual(["east", "west"]);
    expect(requests.batch).toHaveLength(1);
    expect(requests.batch[0].map(payload => [payload.key, payload.changes.length]).sort()).toEqual([["east", 4], [
        "west",
        2,
    ]]);
    await page.screenshot({ path: info.outputPath("desktop.png"), fullPage: true });
    await page.setViewportSize({ width: 390, height: 844 });
    await expect(page.locator("#canvas")).toBeVisible();
    await page.screenshot({ path: info.outputPath("narrow.png"), fullPage: true });
    const png = await page.evaluate(() => window.renderMapPNG("west"));
    expect(png).toMatch(/^data:image\/png;base64,/);
});

test("Option-drag shows a grabbing cursor without painting or switching tools", async ({ page }) => {
    await serve(page);
    await page.locator("#maps").getByRole("button", { name: /^west / }).click();
    await page.locator("#tiles").getByRole("button", { name: /^t_grass / }).click();
    const canvas = page.locator("#canvas");
    await expect(canvas).toHaveAccessibleDescription("Option (Alt) + drag to pan");
    const box = (await canvas.boundingBox())!;
    const x = box.x + box.width / 2;
    const y = box.y + box.height / 2;
    await page.mouse.move(x, y);
    await page.keyboard.down("Alt");
    await page.mouse.down();
    await expect(canvas).toHaveCSS("cursor", "grabbing");
    await page.mouse.move(x + 60, y + 40);
    await page.mouse.up();
    await page.keyboard.up("Alt");
    await expect(canvas).toHaveCSS("cursor", "crosshair");
    await expect(page.getByRole("combobox", { name: "Tool", exact: true })).toHaveValue("pencil");
    await expect(page.getByRole("button", { name: "Undo", exact: true })).toBeDisabled();
});

test("Help opens the shortcut reference and Escape restores focus", async ({ page }) => {
    await serve(page);
    const help = page.getByRole("button", { name: "Help", exact: true });
    await help.press("Enter");
    const dialog = page.getByRole("dialog", { name: "Keyboard & mouse shortcuts" });
    await expect(dialog).toContainText("Pan without switching tools");
    await expect(dialog).toContainText("Option (Alt)");
    const close = dialog.getByRole("button", { name: "Close" });
    await expect(close).toBeFocused();
    await close.press("Escape");
    await expect(dialog).toBeHidden();
    await expect(help).toBeFocused();
});

test("toolbar menus support keyboard dismissal and open the map search", async ({ page }) => {
    await serve(page);
    const view = page.getByText("View", { exact: true });
    await view.press("Enter");
    const grid = page.getByRole("checkbox", { name: "Grid", exact: true });
    await grid.uncheck();
    await grid.press("Escape");
    await expect(view).toBeFocused();
    await expect(grid).toBeHidden();
    await view.press("Enter");
    await expect(grid).not.toBeChecked();

    await page.getByText("File", { exact: true }).press("Enter");
    await expect(grid).toBeHidden();
    await page.getByRole("button", { name: "Open", exact: true }).press("Enter");
    await expect(page.getByRole("searchbox", { name: "Find maps" })).toBeFocused();
});

test("deterministic quest overlays do not enter history", async ({ page }) => {
    await serve(page);
    await page.locator("#maps").getByRole("button", { name: /^west / }).click();
    await page.getByText("Updates", { exact: true }).click();
    await page.getByLabel("Update preview").selectOption("after_quest");
    await page.getByRole("button", { name: "Preview update", exact: true }).click();
    await expect(page.locator("#inspector")).toContainText("Preview: t_floor / f_desk");
    await page.getByRole("button", { name: "Close preview" }).click();
    await expect(page.locator("#inspector")).not.toContainText("f_desk");
    await expect(page.getByRole("button", { name: "Undo", exact: true })).toBeDisabled();
});

test("update preview targets the inspected 24-cell source tile, not its canvas offset", async ({ page }) => {
    await serve(page);
    await page.getByText("Locations & segments", { exact: true }).click();
    await page.locator("#locations").getByRole("button", { name: /Compound/ }).click();
    await page.getByRole("combobox", { name: "Floor", exact: true }).selectOption("-1");
    await expect(page.locator("#map-title")).toContainText("basement");
    const canvas = page.locator("#canvas");
    await canvas.focus();
    for (let i = 0; i < 25; ++i) {
        await page.keyboard.press("ArrowRight");
        await page.keyboard.press("ArrowDown");
    }
    await expect(page.locator("#inspector")).toContainText("local 25, 25");
    await page.getByText("Updates", { exact: true }).click();
    await page.getByLabel("Update preview").selectOption("after_quest");
    const preview = page.getByRole("button", { name: "Preview update", exact: true });
    await expect(preview).toHaveAccessibleDescription("Updates target the overmap tile containing the inspected cell.");
    const request = page.waitForRequest("**/api/overlay");
    await preview.click();
    expect((await request).postDataJSON()).toMatchObject({ key: "basement", origin: [24, 24] });
    await expect(page.locator("#notice")).toContainText("1 affected cells");
    await canvas.press("ArrowUp");
    await canvas.press("ArrowLeft");
    await expect(page.locator("#inspector")).toContainText("Preview: t_floor / f_desk");
});
