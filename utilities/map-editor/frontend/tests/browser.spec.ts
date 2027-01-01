import { expect, type Page, type Route, test } from "@playwright/test";
import type { MapDocument, Save } from "../src/api";
import type { LocationDraft } from "../src/generation";
import { cell, map, tile } from "./fixture";

const west = map("west", [[cell(), cell()], [cell("t_wall"), cell("t_floor", { locked: "Randomized" })]]);
const east = map("east");
const basement = map("basement", Array.from({ length: 28 }, () => Array.from({ length: 28 }, () => cell())));
const update = { ...map("after_quest"), kind: "update" };
const documents = [west, east, basement, update];
const serve = async (page: Page, options: { ai?: boolean; generation?: (route: Route) => Promise<void> } = {}) => {
    const requests: { validate: Save[]; batch: Save[][]; save: Save[] } = { validate: [], batch: [], save: [] };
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
                json = { ai: options.ai ?? true, warnings: [] };
                break;
            case "generation":
                json = [];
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
            case "tileset": {
                const overmap = url.searchParams.get("view") === "overmap";
                json = {
                    config: {
                        tile_info: [{ width: 16, height: 16 }],
                        "tiles-new": [{
                            file: "base.png",
                            tiles: overmap ? [{ id: "building", fg: 0, rotates: true }] : [],
                        }],
                    },
                    atlases: overmap ? { "base.png": { width: 16, height: 16, url: "/api/atlas" } } : {},
                };
                break;
            }
            case "atlas":
                return route.fulfill({
                    contentType: "image/svg+xml",
                    body:
                        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"><rect width=\"16\" height=\"8\" fill=\"red\"/></svg>",
                });
            case "overmap-art":
                json = [{ key: "overmap_special/Compound", name: "Compound" }];
                break;
            case "overmap-art/site":
                json = {
                    views: [{
                        label: "Floor 0",
                        cells: [["building", [-1, 0], "building"], ["building", [1, 0], "building"]],
                    }, { label: "Floor -1", cells: [["building", [1, 3], "building_east"]] }],
                    partial: false,
                };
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
            default:
                return route.fulfill({ status: 404, json: { detail: "Unexpected fixture request" } });
        }
        await route.fulfill({ json });
    });
    if (options.generation) await page.route("**/api/generation**", options.generation);
    await page.goto("/");
    return { requests, errors };
};

async function openWest(page: Page) {
    await page.getByRole("button", { name: "Open", exact: true }).click();
    await page.locator("#maps").getByRole("button", { name: /^west / }).click();
}

async function pickGrass(page: Page) {
    await page.getByRole("button", { name: "Tile palette" }).click();
    await page.getByRole("searchbox", { name: "Find tiles" }).fill("t_grass");
    await page.locator("#tiles").getByRole("button", { name: /^t_grass / }).click();
}

const openMore = (page: Page) => page.getByText("More", { exact: true }).click();

test(
    "design conversation restores draft history, opens checkpoints and answers without saving",
    async ({ page }, info) => {
        const spaces: LocationDraft["spaces"] = [{
            name: "workshop",
            purpose: "Workshop",
            z: -1,
            bounds: [6, 8, 10, 12],
            workgroups: 1,
        }];
        const view = { id: "layout", floors: [-1, 0], focus_floor: -1, label: "Show fitted layout", spaces };
        const draft: LocationDraft = {
            id: "checkpoint",
            content_id: "test_depot",
            title: "Test depot",
            status: "running",
            stage: "compile",
            version: 1,
            floors: [-1, 0],
            completed: ["concept", "architecture", "furnishing", "storytelling", "gameplay", "review"],
            issues: [],
            findings: [],
            evidence: [],
            input_tokens: 1628,
            output_tokens: 350,
            calls: 8,
            seconds: 22,
            target: false,
            has_layout: true,
            protected_edits: 0,
            spaces,
            work: {
                stage: "semantic_review",
                action: "Waiting for the designer",
                elapsed: 22,
                steps: [],
                stopping: false,
            },
            timeline: [{
                id: "user",
                kind: "user",
                text: "Design a freight depot with a workshop.",
                view: null,
                details: [],
            }, {
                id: "map",
                kind: "activity",
                text: "I fitted the workshop behind receiving and kept the loading aisle clear.",
                view,
                details: [],
            }],
        };
        const maps: [number, string | null][] = [];
        let waitingForAnswer = "";
        let checkpointQuestion = false;
        let messages = 0;
        let savedToGame = false;
        let painted = false;
        let offline = false;
        const { requests, errors } = await serve(page, {
            generation: async route => {
                const url = new URL(route.request().url());
                const path = url.pathname.replace("/api/generation", "");
                if (path === "/checkpoint" && offline) return route.abort();
                if (path === "/checkpoint/cancel") draft.work!.stopping = true;
                if (path === "/checkpoint/floor") {
                    const z = Number(url.searchParams.get("z"));
                    const checkpoint = url.searchParams.get("checkpoint");
                    maps.push([z, checkpoint]);
                    const doc = z === -1
                        ? painted && !checkpoint
                            ? {
                                ...basement,
                                cells: [[cell("t_grass"), ...basement.cells[0].slice(1)], ...basement.cells.slice(1)],
                            }
                            : basement
                        : west;
                    return route.fulfill({
                        json: {
                            docs: [doc],
                            segments: [{ key: doc.key, x: 0, y: 0, label: doc.id }],
                            warnings: [],
                            changed: checkpoint ? [[7, 9], [8, 9]] : [],
                        },
                    });
                }
                if (path === "/checkpoint/resume") {
                    expect(route.request().postDataJSON()).toMatchObject({ version: 1 });
                    draft.status = "ready";
                    draft.stage = "done";
                    draft.version += 1;
                    draft.evidence = ["Natural placement found."];
                    draft.issues = [];
                    draft.timeline!.push({
                        id: "validated",
                        kind: "result",
                        text: "The draft passed validation. Nothing has been saved to the game.",
                        view: null,
                        details: draft.evidence,
                    });
                }
                if (path === "/checkpoint/message") {
                    messages += 1;
                    const { message, version, focus, checkpoint } = route.request().postDataJSON();
                    expect(version).toBe(draft.version);
                    checkpointQuestion = message === "What was in this workshop?";
                    expect(checkpoint).toBe(checkpointQuestion ? "layout" : undefined);
                    expect(focus).toEqual({
                        z: -1,
                        bounds: checkpointQuestion ? [6, 8, 10, 12] : message.startsWith("Why") ? null : [0, 0, 1, 0],
                    });
                    if (!checkpointQuestion && !message.startsWith("Why")) expect(painted).toBe(true);
                    draft.timeline!.push({
                        id: `message-${messages}`,
                        kind: "user",
                        text: message,
                        view: null,
                        details: [],
                    });
                    draft.status = "running";
                    draft.stage = "conversation";
                    waitingForAnswer = message;
                }
                if (path === "/checkpoint" && waitingForAnswer) {
                    const question = checkpointQuestion || waitingForAnswer.startsWith("Why");
                    waitingForAnswer = "";
                    draft.status = checkpointQuestion ? "paused" : "ready";
                    draft.stage = checkpointQuestion ? "compile" : "done";
                    draft.timeline!.push({
                        id: `answer-${messages}`,
                        kind: question ? "reply" : "result",
                        text: checkpointQuestion
                            ? "This checkpoint shows a workbench."
                            : question
                            ? "Receiving has a direct path from the loading doors."
                            : "The new desk fits beside your edit.",
                        view: null,
                        details: [],
                    });
                }
                if (path === "/checkpoint/manual") {
                    expect(route.request().postDataJSON()).toEqual({
                        version: 2,
                        changes: [{ at: [0, 0, -1], terrain: "t_grass" }],
                    });
                    painted = true;
                    draft.protected_edits = 1;
                    draft.status = "paused";
                    draft.stage = "compile";
                    draft.version += 1;
                    draft.timeline!.push({
                        id: "painted",
                        kind: "activity",
                        text: "I kept your direct edits.",
                        view: { ...view, id: "painted", label: "Show direct edits" },
                        details: [],
                    });
                }
                if (path === "/checkpoint/save") {
                    expect(route.request().postDataJSON()).toEqual({ version: 3, confirm_source: false });
                    expect(draft.status).toBe("ready");
                    draft.status = "saved";
                    savedToGame = true;
                }
                return route.fulfill({ json: path ? draft : [draft] });
            },
        });
        await page.getByText("Designs", { exact: true }).click();
        await page.getByRole("button", { name: /Test depot/ }).click();
        const activity = page.getByRole("region", { name: "Design activity" });
        await expect(activity.getByText("Checking the design against your brief")).toBeVisible();
        await expect(activity.getByText("Waiting for the designer")).toBeHidden();
        await expect(page.getByRole("log")).not.toContainText("Waiting for the designer");
        await expect(page.getByRole("button", { name: "Save to game" })).toBeHidden();
        await expect(page.locator("#map-title")).toContainText("floor 0");
        await page.getByRole("button", { name: "Show fitted layout", exact: true }).click();
        await expect(page.locator("#map-title")).toContainText("floor -1 · Map checkpoint");
        await expect(page.getByRole("button", { name: "Brush", exact: true })).toBeDisabled();
        await expect(page.locator("#generation-context")).toContainText("Read-only checkpoint");
        offline = true;
        await expect(activity).toContainText("Status unavailable");
        draft.work = {
            stage: "compile",
            action: "Generating in-game sample 1 of 5",
            elapsed: 25,
            steps: ["Static registration and references passed."],
            stopping: false,
        };
        offline = false;
        await expect(activity.getByText("Validating in the game engine")).toBeVisible();
        await activity.getByText("Work details").click();
        await expect(activity.getByText("Generating in-game sample 1 of 5")).toBeVisible();
        await expect(activity.getByText("Static registration and references passed.")).toBeVisible();
        await page.screenshot({ path: info.outputPath("design-activity.png") });
        await page.setViewportSize({ width: 690, height: 520 });
        const mapBounds = await page.locator("#canvas").boundingBox();
        expect(mapBounds?.width).toBeGreaterThan(350);
        await expect(activity).toBeInViewport();
        await expect(activity.getByRole("button", { name: "Stop", exact: true })).toBeInViewport();
        await page.screenshot({ path: info.outputPath("design-activity-compact.png") });
        await activity.getByText("Work details").click();
        await activity.getByRole("button", { name: "Stop", exact: true }).click();
        await expect(activity.getByRole("button", { name: "Stopping…", exact: true })).toBeDisabled();
        draft.status = "paused";
        draft.issues = [{ code: "cancelled", message: "Cancelled." }];
        draft.timeline!.push({
            id: "stop",
            kind: "problem",
            text: "I stopped at the last completed checkpoint.",
            view: { ...view, label: "Show last checkpoint" },
            details: [],
        });
        await expect(activity).toContainText("Stopped");
        await expect(activity.getByRole("button")).toHaveCount(0);
        await expect(page.getByRole("log")).toContainText("I stopped at the last completed checkpoint.");
        await page.getByRole("button", { name: "Locate Workshop on floor -1" }).click();
        await expect(page.locator("#map-space-label")).toHaveText("Workshop");
        await expect(page.locator("#generation-context")).toHaveText("Read-only checkpoint · Floor -1 · Workshop");
        await page.getByLabel("Message designer").fill("What was in this workshop?");
        await page.getByLabel("Message designer").press("Enter");
        await expect(page.getByRole("log")).toContainText("This checkpoint shows a workbench.");
        await expect(page.locator("#map-title")).toContainText("Map checkpoint");
        await expect(page.getByRole("button", { name: "Brush", exact: true })).toBeDisabled();
        await page.screenshot({ path: info.outputPath("design-checkpoint-question.png") });
        await page.getByRole("button", { name: "Back to current map" }).click();
        await expect(page.locator("#map-title")).toContainText("floor -1 · Location draft");
        await page.getByRole("button", { name: "Validate draft", exact: true }).click();
        await expect(activity).toContainText("Ready to save");
        await expect(page.getByRole("button", { name: "Save to game" })).toBeEnabled();
        await page.getByText("Validation details", { exact: true }).click();
        await expect(page.getByText("Natural placement found.", { exact: true })).toBeVisible();
        await page.getByLabel("Message designer").fill("Why is receiving there?");
        await page.getByLabel("Message designer").press("Enter");
        await expect(page.getByRole("log")).toContainText("Receiving has a direct path from the loading doors.");
        await expect(page.getByRole("button", { name: "Save to game" })).toBeEnabled();
        expect(maps).toEqual([[0, null], [-1, "layout"], [-1, null]]);
        expect(messages).toBe(2);
        expect(savedToGame).toBe(false);
        await page.reload();
        await expect(page.getByRole("log")).toContainText("Why is receiving there?");
        await expect(page.getByRole("log")).toContainText("Receiving has a direct path from the loading doors.");
        await expect(page.getByLabel("Message designer")).toBeVisible();
        await page.getByRole("button", { name: "Go down a floor" }).click();
        await expect(page.getByLabel("Floor", { exact: true })).toHaveValue("-1");
        await pickGrass(page);
        const canvas = page.locator("#canvas");
        await canvas.press("Enter");
        await expect(page.locator("#cell-summary")).toContainText("t_grass");
        await page.getByRole("button", { name: "Undo", exact: true }).click();
        await expect(page.locator("#cell-summary")).toContainText("t_floor");
        await page.getByRole("button", { name: "Redo", exact: true }).click();
        await expect(page.getByRole("button", { name: "Save to game" })).toBeHidden();
        await canvas.press("V");
        await canvas.press("Shift+ArrowRight");
        await expect(page.locator("#generation-context")).toHaveText(
            "Working draft · Floor -1 · Selection · 2 × 1 cells",
        );
        await page.getByLabel("Message designer").fill("Add a desk beside this tile.");
        await page.getByLabel("Message designer").press("Enter");
        await expect(page.getByRole("button", { name: "Brush", exact: true })).toBeDisabled();
        await expect(page.getByRole("button", { name: "Hand" })).toBeEnabled();
        await expect(page.getByRole("log")).toContainText("The new desk fits beside your edit.");
        expect(savedToGame).toBe(false);
        await page.getByRole("button", { name: "Zoom in" }).click();
        const zoom = (await page.locator("#status").textContent())?.match(/Zoom \d+%/)?.[0];
        expect(zoom).toBeTruthy();
        await canvas.press("]");
        await expect(page.getByLabel("Floor", { exact: true })).toHaveValue("0");
        await expect(page.locator("#status")).toContainText(zoom!);
        await expect(page.locator("#generation-context")).toHaveText("Working draft · Floor 0");
        await canvas.press("[");
        await expect(page.getByLabel("Floor", { exact: true })).toHaveValue("-1");
        await expect(page.locator("#cell-summary")).toContainText("t_grass");
        await page.screenshot({ path: info.outputPath("design-conversation.png") });
        page.once("dialog", dialog => dialog.accept());
        await page.getByRole("button", { name: "Save to game" }).click();
        await expect(page.locator("#map-title")).toContainText("Saved to game");
        await expect(activity).toContainText("Written to game data.");
        expect(savedToGame).toBe(true);
        expect(requests.save).toEqual([]);
        expect(errors).toEqual([]);
    },
);

test("the location designer develops a catalog function without a brief", async ({ page }, info) => {
    const brief = "Develop equipment workshop · moderate";
    let stopped = false;
    const { errors } = await serve(page, {
        generation: async route => {
            if (new URL(route.request().url()).pathname.endsWith("/catalog")) {
                return route.fulfill({
                    json: {
                        functions: [{ id: "equipment_workshop", purpose: "Service equipment." }],
                        difficulties: [{ id: "moderate", rank: 1 }],
                    },
                });
            }
            const starting = route.request().method() === "POST";
            if (starting || new URL(route.request().url()).pathname.endsWith("/workshop_design")) {
                if (starting) {
                    expect(route.request().postDataJSON()).toEqual({
                        brief: "",
                        mode: "develop",
                        location_function: "equipment_workshop",
                        difficulty: "moderate",
                        include_encounters: false,
                        references: [],
                        reference_policy: { plans: false, furnished_examples: false },
                        site_constraints: {},
                        provider_consent: true,
                    });
                }
                return route.fulfill({
                    json: {
                        id: "workshop_design",
                        construction: true,
                        include_encounters: false,
                        content_id: null,
                        title: brief,
                        status: stopped ? "failed" : "running",
                        review_report: { blockers: ["Unavailable route"], warnings: ["Move the shelf"] },
                        stage: stopped ? "furnish_drawing" : "site_concept",
                        version: stopped ? 2 : 1,
                        floors: [],
                        completed: [],
                        issues: stopped
                            ? [{
                                code: "budget",
                                message: "Token budget reached for this run.",
                                limit: "tokens",
                                stage: "furnish_drawing",
                                calls: 24,
                                call_limit: 36,
                                input_tokens: 228_000,
                                output_tokens: 7_000,
                                budget_tokens: 216_000,
                                token_limit: 240_000,
                                seconds: 103,
                                time_limit: 600,
                            }]
                            : [],
                        findings: [],
                        evidence: [],
                        input_tokens: 0,
                        output_tokens: 0,
                        calls: 0,
                        seconds: 0,
                        target: false,
                        has_layout: false,
                        protected_edits: 0,
                        timeline: [{ id: "user", kind: "user", text: brief, view: null, details: [] }, {
                            id: "property",
                            kind: "activity",
                            context: "Property program",
                            text: "A small repair team",
                            details_label: "Requirements, arrivals and property features",
                            details: ["Receiving · Leave tools for repair."],
                            view: null,
                        }, {
                            id: "grammar",
                            kind: "activity",
                            context: "Architectural grammar",
                            text: "Shared principles",
                            details_label: "What the style leaves open",
                            details: ["Open design choices"],
                            view: null,
                        }, {
                            id: "decisions",
                            kind: "activity",
                            context: "Three approaches to sketch",
                            text: "Differences in arrival and circulation",
                            details_label: "All five architectural decisions",
                            details: [
                                "A · First option",
                                "Second option",
                                "B · Test",
                                "Fourth option",
                                "C · Fifth option",
                            ],
                            view: null,
                        }, {
                            id: "comparison",
                            kind: "activity",
                            context: "Selected sketch B · Test",
                            text: "Clearest entrance",
                            details_label: "Compare the three sketches",
                            details: ["A · Shared entry", "B · Separate entrance", "C · Side entrance"],
                            view: null,
                        }, {
                            id: "brief",
                            kind: "activity",
                            context: "Architectural brief",
                            text: "Test identity",
                            details_label: "Use, site and form",
                            details: ["Use of the site", "Placement", "Form", "Organization"],
                            view: null,
                        }],
                    } satisfies LocationDraft,
                });
            }
            return route.fulfill({ json: [] });
        },
    });
    await expect(page.getByLabel("Design brief")).toBeVisible();
    await expect(page.getByRole("complementary", { name: "Map browser" })).toBeHidden();
    await page.getByLabel("Location function").selectOption("equipment_workshop");
    await expect(page.getByLabel("Include site encounters")).not.toBeChecked();
    await expect(page.getByText("Service equipment.")).toBeVisible();
    await page.screenshot({ path: info.outputPath("construction-request.png") });
    await page.setViewportSize({ width: 520, height: 820 });
    await expect(page.getByRole("button", { name: "Generate", exact: true })).toBeEnabled();
    await page.screenshot({ path: info.outputPath("construction-request-narrow.png") });
    await page.getByRole("button", { name: "Generate", exact: true }).click();
    await expect(page.getByRole("log")).toContainText(brief);
    await expect(page.locator("#generation-context")).toContainText("Location only");
    await expect(page.getByRole("status").filter({ hasText: "Inspecting the floor plan" })).toBeVisible();
    await page.getByText("Requirements, arrivals and property features").click();
    await expect(page.getByText("Receiving · Leave tools for repair.")).toBeVisible();
    await page.getByText("What the style leaves open").click();
    await expect(page.getByText("Open design choices")).toBeVisible();
    await page.getByText("Use, site and form").click();
    await expect(page.getByText("Use of the site")).toBeVisible();
    await page.getByText("All five architectural decisions").click();
    await expect(page.getByText("B · Test", { exact: true })).toBeVisible();
    await page.getByText("Compare the three sketches").click();
    await expect(page.getByText("B · Separate entrance")).toBeVisible();
    await page.screenshot({ path: info.outputPath("decisions-narrow.png") });
    await page.setViewportSize({ width: 1280, height: 800 });
    await page.screenshot({ path: info.outputPath("decisions.png") });
    await expect(page.getByRole("button", { name: "Stop", exact: true })).toBeEnabled();
    stopped = true;
    const activity = page.getByRole("region", { name: "Design activity" });
    await expect(activity).toContainText("Token budget reached");
    await expect(page.getByRole("log")).toContainText("Production blocked");
    await expect(page.getByRole("log")).toContainText("Optional: Move the shelf");
    await page.getByText("What happened", { exact: true }).last().click();
    await expect(page.getByText("Required: Unavailable route")).toBeVisible();
    await page.getByText("Optional: Move the shelf").scrollIntoViewIfNeeded();
    await page.screenshot({ path: info.outputPath("review.png") });
    await page.setViewportSize({ width: 520, height: 820 });
    await page.getByText("Optional: Move the shelf").scrollIntoViewIfNeeded();
    await page.screenshot({ path: info.outputPath("review-narrow.png") });
    await expect(activity).toContainText(
        "Furnishing the accepted drawing · 24/36 calls · 216,000/240,000 budget tokens · 103/600s",
    );
    await expect(page.getByRole("button", { name: "Resume", exact: true })).toBeEnabled();
    expect(errors).toEqual([]);
});

test("compact furnishings require approval for the listed rooms", async ({ page }) => {
    const draft: LocationDraft = {
        id: "needs-fit",
        content_id: "small_office",
        title: "Small office",
        status: "paused",
        stage: "fit_attention",
        version: 2,
        floors: [],
        completed: [],
        issues: [{ code: "reference_only", message: "Staff room: the authored layout has no placement contract." }],
        fixture_choices: ["Staff room"],
        findings: [],
        evidence: [],
        input_tokens: 0,
        output_tokens: 0,
        calls: 1,
        seconds: 0,
        target: false,
        has_layout: false,
        protected_edits: 0,
    };
    let approvals = 0;
    const { errors } = await serve(page, {
        generation: async route => {
            const { pathname } = new URL(route.request().url());
            if (pathname.endsWith("/resume")) {
                expect(route.request().postDataJSON()).toEqual({ version: 2, accept_fixtures: true });
                approvals++;
                return route.fulfill({
                    json: { ...draft, status: "paused", stage: "fit_program", fixture_choices: [], issues: [] },
                });
            }
            return route.fulfill({ json: pathname === "/api/generation" ? [draft] : draft });
        },
    });
    await page.getByText("Designs", { exact: true }).click();
    await page.getByRole("button", { name: /Small office/ }).click();
    const approve = page.getByRole("button", { name: "Try compact furnishings" });
    await expect(approve).toBeVisible();
    await expect(page.getByRole("button", { name: "Save to game" })).toBeHidden();
    page.once("dialog", async dialog => {
        expect(dialog.message()).toContain("Staff room");
        await dialog.dismiss();
    });
    await approve.focus();
    await page.keyboard.press("Enter");
    await expect(approve).toBeEnabled();
    expect(approvals).toBe(0);
    page.once("dialog", dialog => dialog.accept());
    await approve.click();
    await expect(approve).toBeHidden();
    expect(approvals).toBe(1);
    expect(errors).toEqual([]);
});

for (const origin of ["map selection", "location selection", "location without a selection"] as const) {
    test(`starting from a ${origin} keeps the source visible through a failed run`, async ({ page }) => {
        const selected = origin !== "location without a selection";
        const hasPartialDraft = origin === "location selection";
        const brief = "Furnish this as an office reception area.";
        const scope = { id: "Compound", z: 0, bounds: [-2, 0, -1, 0], preserve_architecture: true } as const;
        let stored: LocationDraft | undefined;
        const { errors } = await serve(page, {
            generation: async route => {
                const { pathname } = new URL(route.request().url());
                if (pathname.endsWith("/floor")) {
                    return route.fulfill({
                        json: {
                            segments: [{ key: "west", x: -2, y: 0, label: "West" }, {
                                key: "east",
                                x: 0,
                                y: 0,
                                label: "East",
                            }],
                            docs: [west, east],
                            warnings: [],
                        },
                    });
                }
                const start = route.request().method() === "POST";
                if (start) {
                    const context = origin === "map selection"
                        ? { map_selection: { key: "west", bounds: [0, 0, 1, 0] } }
                        : selected
                        ? { target: { id: "Compound", z: 0, bounds: scope.bounds } }
                        : { context_hint: { id: "Compound", z: 0, bounds: null } };
                    expect(route.request().postDataJSON()).toEqual({
                        brief,
                        mode: "redevelop",
                        ...context,
                        provider_consent: true,
                    });
                } else if (pathname === "/api/generation") return route.fulfill({ json: stored ? [stored] : [] });
                const draft: LocationDraft = {
                    id: "office-draft",
                    content_id: selected ? "Compound" : null,
                    title: "Office design",
                    status: start ? "running" : "failed",
                    stage: selected ? "redevelop" : "intent",
                    version: start ? 1 : 2,
                    floors: selected ? [0, -1] : [],
                    completed: [],
                    issues: start ? [] : [{ code: selected ? "geometry" : "brief", message: "Not enough room." }],
                    findings: [],
                    evidence: [],
                    input_tokens: 0,
                    output_tokens: 0,
                    calls: 0,
                    seconds: 0,
                    target: selected,
                    scope: selected ? { ...scope, bounds: [...scope.bounds] } : null,
                    has_layout: !start && hasPartialDraft,
                    protected_edits: 0,
                    timeline: [],
                };
                stored = draft;
                return route.fulfill({ json: draft });
            },
        });
        if (origin === "map selection") await openWest(page);
        else {
            await page.getByRole("button", { name: "Open", exact: true }).click();
            await page.getByText("Locations & segments", { exact: true }).click();
            await page.locator("#locations").getByRole("button", { name: /Compound/ }).click();
        }
        await page.getByRole("button", { name: "Zoom in", exact: true }).click();
        const status = page.locator("#status");
        const zoom = (await status.textContent())?.match(/Zoom \d+%/)?.[0];
        expect(zoom).toBeTruthy();
        if (selected) {
            await page.locator("#canvas").press("Shift+ArrowRight");
            await expect(page.locator("#generation-context")).toContainText("Selection");
        }
        await page.getByLabel("Message designer").fill(brief);
        await page.getByLabel("Message designer").press("Enter");
        await expect(page.getByRole("button", { name: "Stop", exact: true })).toBeVisible();
        await expect(page.locator("#empty")).toBeHidden();
        await expect(page.getByRole("log")).toContainText(
            selected ? "I couldn’t finish the last request." : "Not enough room.",
        );
        const activity = page.getByRole("region", { name: "Design activity" });
        const outcome = hasPartialDraft ? "Incomplete draft" : selected ? "Couldn’t finish" : "Waiting for your answer";
        await expect(activity).toContainText(outcome);
        if (selected) {
            await expect(activity).toContainText(
                hasPartialDraft ? "Nothing was saved to the game" : "No new layout was applied",
            );
        }
        await expect(page.locator("#empty")).toBeHidden();
        await expect(status).toContainText(zoom!);
        if (selected) {
            await expect(page.locator("#generation-context")).toContainText("Floor 0 · Selection · 2 × 1 cells");
        } else await expect(page.locator("#map-preview-label")).toHaveText("Source map · read-only preview");
        if (selected) {
            await page.reload();
            await expect(activity).toContainText(outcome);
            await expect(activity.getByRole("button", { name: "Stop" })).toBeHidden();
        }
        expect(errors).toEqual([]);
    });
}

test("unavailable AI leaves the same canvas editable without showing server setup", async ({ page }) => {
    await serve(page, { ai: false });
    await expect(page.getByRole("status").filter({ hasText: "AI design is unavailable" })).toBeVisible();
    await expect(page.getByLabel("Message designer")).toBeHidden();
    await expect(page.getByText(/OPENAI_API_KEY/)).toBeHidden();

    await openWest(page);
    await pickGrass(page);
    await page.locator("#canvas").press("Enter");
    await page.locator("#canvas").press("D");
    await expect(page.getByRole("complementary", { name: "Cell inspector" })).toContainText("Terrain: t_grass");
    await expect(page.getByRole("button", { name: "Manual editor", exact: true })).toHaveCount(0);
});

test("revision conflicts preserve drafts and successful saves clear editor history", async ({ page }) => {
    const { requests, errors } = await serve(page);
    await openWest(page);
    await pickGrass(page);
    await page.locator("#canvas").press("Enter");
    await expect(page.locator("#inspector")).toContainText("Terrain: t_grass");
    await openMore(page);
    await page.getByRole("button", { name: "Save source map", exact: true }).click();
    await expect(page.locator("#notice")).toContainText("Use Reload");
    await expect(page.locator("#status")).toContainText("Modified");
    await openMore(page);
    await page.getByRole("button", { name: "Save source map", exact: true }).click();
    await expect(page.locator("#notice")).toHaveText("Saved to source.");
    await expect(page.getByRole("button", { name: "Undo", exact: true })).toBeDisabled();
    expect(requests.save[1]).toMatchObject({
        key: "west",
        revision: "base",
        changes: [{ x: 0, y: 0, terrain: "t_grass" }],
    });
    expect(errors).toEqual([]);
});

test("a composed floor validates each segment and saves through one batch", async ({ page }, info) => {
    const { requests } = await serve(page);
    await page.getByRole("button", { name: "Open", exact: true }).click();
    await page.getByText("Locations & segments", { exact: true }).click();
    await page.locator("#locations").getByRole("button", { name: /Compound/ }).click();
    await expect(page.locator("#map-title")).toContainText("Compound · floor 0");
    await pickGrass(page);
    await openMore(page);
    await page.getByRole("combobox", { name: "Shape tool", exact: true }).selectOption("fill");
    await page.locator("#canvas").press("Enter");
    await openMore(page);
    await page.getByRole("button", { name: "Save source map", exact: true }).click();
    await expect(page.locator("#notice")).toHaveText("Saved to source.");
    expect(requests.validate.map(payload => payload.key).sort()).toEqual(["east", "west"]);
    expect(requests.batch).toHaveLength(1);
    expect(requests.batch[0].map(payload => [payload.key, payload.changes.length]).sort()).toEqual([["east", 4], [
        "west",
        2,
    ]]);
    await page.screenshot({ path: info.outputPath("desktop.png"), fullPage: true });
    const png = await page.evaluate(() => window.renderMapPNG("west"));
    expect(png).toMatch(/^data:image\/png;base64,/);
});

test("Space- and Option-drag pan without painting or switching tools", async ({ page }) => {
    await serve(page);
    await openWest(page);
    await pickGrass(page);
    const canvas = page.locator("#canvas");
    await expect(canvas).toHaveAccessibleDescription("Space + drag to pan");
    const box = (await canvas.boundingBox())!;
    const x = box.x + box.width / 2;
    const y = box.y + box.height / 2;
    for (const key of ["Space", "Alt"]) {
        await canvas.focus();
        await page.mouse.move(x, y);
        await page.keyboard.down(key);
        await page.mouse.down();
        await expect(canvas).toHaveCSS("cursor", "grabbing");
        await page.mouse.move(x + 60, y + 40);
        await page.mouse.up();
        await page.keyboard.up(key);
    }
    await expect(canvas).toHaveCSS("cursor", "crosshair");
    await expect(page.getByRole("button", { name: "Brush", exact: true })).toHaveAttribute("aria-pressed", "true");
    await expect(page.getByRole("button", { name: "Undo", exact: true })).toBeDisabled();
});

test("Help opens the shortcut reference and Escape restores focus", async ({ page }) => {
    await serve(page);
    await openMore(page);
    const help = page.getByRole("button", { name: "Help", exact: true });
    await help.press("Enter");
    const dialog = page.getByRole("dialog", { name: "Keyboard & mouse shortcuts" });
    await expect(dialog).toContainText("Pan without switching tools");
    await expect(dialog).toContainText("Option (Alt)");
    const close = dialog.getByRole("button", { name: "Close" });
    await expect(close).toBeFocused();
    await close.press("Escape");
    await expect(dialog).toBeHidden();
    await expect(page.getByText("More", { exact: true })).toBeFocused();
});

test("toolbar menus support keyboard dismissal and open the map search", async ({ page }) => {
    await serve(page);
    const more = page.getByText("More", { exact: true });
    const view = page.getByText("View", { exact: true });
    await more.press("Enter");
    await view.press("Enter");
    const grid = page.getByRole("checkbox", { name: "Grid", exact: true });
    await grid.uncheck();
    await grid.press("Escape");
    await expect(more).toBeFocused();
    await expect(grid).toBeHidden();
    await more.press("Enter");
    await expect(grid).not.toBeChecked();

    await page.getByRole("button", { name: "Open", exact: true }).press("Enter");
    await expect(grid).toBeHidden();
    await expect(page.getByRole("searchbox", { name: "Find maps" })).toBeFocused();
});

test("deterministic quest overlays do not enter history", async ({ page }) => {
    await serve(page);
    await openWest(page);
    await openMore(page);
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
    await page.getByRole("button", { name: "Open", exact: true }).click();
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
    await openMore(page);
    await page.getByText("Updates", { exact: true }).click();
    await page.getByLabel("Update preview").selectOption("after_quest");
    const preview = page.getByRole("button", { name: "Preview update", exact: true });
    await expect(preview).toHaveAttribute("title", "Preview on the overmap tile containing the inspected cell");
    const request = page.waitForRequest("**/api/overlay");
    await preview.click();
    expect((await request).postDataJSON()).toMatchObject({ key: "basement", origin: [24, 24] });
    await expect(page.locator("#notice")).toContainText("1 affected cells");
    await canvas.press("ArrowUp");
    await canvas.press("ArrowLeft");
    await expect(page.locator("#inspector")).toContainText("Preview: t_floor / f_desk");
});

test("fixture stock previews edits before applying the draft version", async ({ page }) => {
    const draft = {
        id: "fixture",
        title: "Fixture draft",
        construction: true,
        can_stock: true,
        status: "paused",
        stage: "construct_population",
        version: 7,
        has_layout: true,
        floors: [0],
        completed: [],
        timeline: [],
        calls: 0,
        seconds: 0,
        issues: [],
        findings: [],
        evidence: [],
        input_tokens: 0,
        output_tokens: 0,
        spaces: [{ name: "study", purpose: "Study", z: 0, bounds: [0, 0, 2, 2], workgroups: 1 }],
    };
    let saved = false;
    const { errors } = await serve(page, {
        generation: async route => {
            const path = new URL(route.request().url()).pathname;
            if (path.endsWith("/floor")) {
                return route.fulfill({
                    json: {
                        docs: [west],
                        segments: [{ key: "west", x: 0, y: 0, label: "Study" }],
                        warnings: [],
                        changed: [],
                    },
                });
            }
            if (path.endsWith("/stock")) {
                const { version, room, overrides, apply } = route.request().postDataJSON();
                expect(version).toBe(7);
                expect(room).toBe("study");
                if (apply) {
                    expect(overrides).toEqual([{ at: [1, 0, 0], group: null }]);
                    saved = true;
                    return route.fulfill({ json: { ...draft, version: 8 } });
                }
                return route.fulfill({
                    json: {
                        conflicts: [],
                        targets: [{
                            at: [1, 0, 0],
                            space: "study",
                            asset: "f_desk",
                            options: ["paper", "tools"],
                            group: overrides.length ? overrides[0].group : "paper",
                            empty: overrides[0]?.group === null,
                        }],
                    },
                });
            }
            return route.fulfill({ json: path.endsWith("/fixture") ? draft : [draft] });
        },
    });
    await page.getByText("Designs", { exact: true }).click();
    await page.getByRole("button", { name: /Fixture draft/ }).click();
    await page.locator("#stock-open").click();
    await page.locator("#stock-preview-room").click();
    const choice = page.locator("#stock-rows select");
    await expect(choice).toHaveValue("paper");
    await page.setViewportSize({ width: 390, height: 660 });
    await choice.selectOption("tools");
    await expect(page.locator("#stock-apply")).toBeEnabled();
    await choice.selectOption("clear");
    await expect(page.locator("#stock-summary")).toContainText("0 stocked");
    expect(saved).toBe(false);
    await page.locator("#stock-apply").click();
    await expect.poll(() => saved).toBe(true);
    expect(errors).toEqual([]);
});

test("overmap art assembles the selected floor and keeps unoccupied cells blank", async ({ page }) => {
    await serve(page);
    await page.getByRole("button", { name: "Open", exact: true }).click();
    await page.locator("#overmap-art-panel summary").click();
    const canvas = page.getByRole("img", { name: "Compound · Floor 0 · Dusk overmap artwork" });
    await expect(canvas).toBeVisible();
    const pixels = await canvas.evaluate((node: HTMLCanvasElement) => {
        const context = node.getContext("2d")!;
        return [0, 16, 32].map(x => context.getImageData(x, 0, 1, 1).data[3]);
    });
    expect(pixels).toEqual([255, 0, 255]);
    await page.locator("#overmap-art-view").selectOption({ label: "Floor -1" });
    await expect(canvas).toBeHidden();
    const lower = page.getByRole("img", { name: "Compound · Floor -1 · Dusk overmap artwork" });
    await expect(lower).toHaveAttribute("width", "16");
    expect(
        await lower.evaluate((node: HTMLCanvasElement) => {
            const context = node.getContext("2d")!;
            return [2, 12].map(x => context.getImageData(x, 2, 1, 1).data[3]);
        }),
    ).toEqual([0, 255]);
});
