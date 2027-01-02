import { execFileSync } from "node:child_process";
import { createReadStream } from "node:fs";
import { chmod, mkdtemp, readdir, readFile, rm, stat } from "node:fs/promises";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { socketPath } from "./browser-client.mjs";
import { artifactWarnings, BrowserArtifacts } from "./browser-artifacts.mjs";
import { browserSnapshots } from "./browser-snapshot-harness.mjs";

const requestedWorkers = process.env.CATA_BROWSER_PTHREADS || undefined;
const preset = requestedWorkers === undefined ? "wasm-tiles" : "wasm-pthreads";
const isolated = requestedWorkers !== undefined || process.env.CATA_BROWSER_BENCHMARK === "1";
const build = `out/build/${preset}/web`;
const candidate = process.argv.includes("--candidate");
const artifactPath = file => join(candidate && file.startsWith("cataclysm-data.") ? "/tmp/candidate" : build, file);
const entry = "cataclysm-tiles.html";
const executable = "cataclysm-tiles.wasm";
const playerFiles = new Map([
    [entry, "text/html; charset=utf-8"],
    ["index.html", "text/html; charset=utf-8"],
    ["dusk.js", "application/javascript"],
    ["cataclysm-tiles.js", "application/javascript"],
    [executable, "application/wasm"],
    ["cataclysm-data.js", "application/javascript"],
    ["cataclysm-data.data", "application/octet-stream"],
    ["cataclysm-graphics.js", "application/javascript"],
    ["cataclysm-graphics.data", "application/octet-stream"],
]);
const timeout = 120_000;
const profile = await mkdtemp("/tmp/cataclysm-browser-");
const storage = process.env.CATA_BROWSER_STORAGE;
const logs = [];
const keys = { Up: "ArrowUp", Down: "ArrowDown", Left: "ArrowLeft", Right: "ArrowRight", Esc: "Escape" };
let errors = 0;
let runtime = "starting";
let message;
let artifacts;
const artifactTracker = new BrowserArtifacts(undefined, preset);
let context;
let page;
let devtools;
let url;
let stopping = false;
let busy = false;
let viewport = { width: 1280, height: 720, scale: 1 };
const developmentSnapshots = browserSnapshots({
    engine,
    page: () => page,
    reload: reloadPlayer,
    artifacts: () => artifactTracker.refresh(),
    artifactWarnings,
});

function log(level, source, text) {
    const entry = { at: new Date().toISOString(), level, source, text: String(text).slice(0, 4000) };
    logs.push(entry);
    if (logs.length > 500) logs.shift();
    if (level === "error") {
        errors++;
        console.error(`${entry.at} [${source}] ${entry.text}`);
    }
}

function failed(source, text) {
    runtime = "error";
    message = String(text);
    log("error", source, message);
}

function listen(server, ...args) {
    return new Promise((resolve, reject) => {
        server.once("error", reject);
        server.listen(...args, () => {
            server.off("error", reject);
            resolve();
        });
    });
}

const web = createServer((req, res) => {
    const path = req.url?.split("?", 1)[0];
    const file = path === "/" ? "index.html" : path?.slice(1);
    if (isolated) {
        res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
        res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
    }
    if (req.method === "GET" && file === "favicon.ico") {
        res.writeHead(204).end();
        return;
    }
    const workerScript = requestedWorkers !== undefined && file === "cataclysm-tiles.worker.js";
    if (req.method !== "GET" || (!playerFiles.has(file) && !workerScript)) {
        res.writeHead(404).end();
        return;
    }
    const stream = createReadStream(artifactPath(file));
    stream.once("open", () => {
        res.writeHead(200, {
            "Content-Type": workerScript ? "application/javascript" : playerFiles.get(file),
            "Cache-Control": "no-store",
        });
        artifactTracker.track(file, stream, res);
        stream.pipe(res);
    });
    stream.on("error", (error) => {
        log("error", "HTTP", error.message);
        if (res.headersSent) res.destroy(error);
        else res.writeHead(500).end();
    });
    res.on("close", () => stream.destroy());
});

async function checkArtifacts() {
    const files = new Map();
    const missing = [];
    await Promise.all([...playerFiles.keys()].map(async (file) => {
        try {
            const info = await stat(artifactPath(file));
            if (info.isFile() && info.size > 0) {
                files.set(file, info.mtime.toISOString());
                return;
            }
        } catch (error) {
            if (error.code !== "ENOENT") throw error;
        }
        missing.push(file);
    }));
    if (missing.length) {
        const buildCommand = requestedWorkers === undefined ? "./play"
            : "bash build-scripts/run-docker.sh bash build-scripts/build-preset.sh wasm-pthreads";
        throw new Error(`Missing or empty player artifacts in ${build}: ${missing.sort().join(", ")}. Build with ${buildCommand}, then run ./browser reset with the same Docker storage.`);
    }
    artifacts = {
        executableModified: files.get(executable),
        dataModified: files.get("cataclysm-data.data"),
        graphicsModified: files.get("cataclysm-graphics.data"),
    };
}

// Match the smoke test's observable SDL canvas and terminal sizing checks.
function pageState(expected) {
    const canvas = document.querySelector("#canvas");
    const status = document.querySelector("#status");
    const aborted = status?.textContent.startsWith("Cataclysm stopped:");
    const initialized = status?.hidden === true;
    const rect = canvas?.getBoundingClientRect();
    let terminal = null;
    let sized = false;
    const optionsPath = "/userdata/config/options.json";
    if (initialized && canvas && typeof FS !== "undefined" && FS.analyzePath(optionsPath).exists) {
        const options = JSON.parse(FS.readFile(optionsPath, { encoding: "utf8" }));
        const option = (name) => Number(options.find((entry) => entry.name === name)?.value);
        const fontWidth = option("FONT_WIDTH");
        const fontHeight = option("FONT_HEIGHT");
        terminal = { width: option("TERMINAL_X"), height: option("TERMINAL_Y") };
        const width = Math.max(expected.width, fontWidth * 80);
        const height = Math.max(expected.height, fontHeight * 24);
        sized = innerWidth === expected.width && innerHeight === expected.height
            && Math.abs(devicePixelRatio - expected.scale) < 0.00001
            && rect.width === width && rect.height === height
            && Math.abs(canvas.width - width * expected.scale) < 1
            && Math.abs(canvas.height - height * expected.scale) < 1
            && terminal.width === Math.floor(width / fontWidth)
            && terminal.height === Math.floor(height / fontHeight);
    }
    return {
        initialized,
        aborted,
        status: status?.textContent,
        crossOriginIsolated,
        sharedMemory: typeof SharedArrayBuffer === "function",
        logicalProcessors: navigator.hardwareConcurrency,
        canvas: canvas && { width: rect.width, height: rect.height, pixelWidth: canvas.width, pixelHeight: canvas.height },
        terminal,
        sized,
        actualViewport: { width: innerWidth, height: innerHeight, scale: devicePixelRatio },
        focus: !document.hasFocus() ? "page not focused"
            : canvas && document.activeElement === canvas ? "game canvas"
            : document.activeElement?.id ? `#${document.activeElement.id}`
            : document.activeElement?.tagName.toLowerCase() ?? "none",
    };
}

function snapshot(observed) {
    return {
        session: "running",
        browser: "Chromium",
        runtime: observed?.initialized && runtime === "loading" ? "initialized" : runtime,
        message: message ?? (observed?.initialized ? undefined : observed?.status),
        viewport,
        actualViewport: observed?.actualViewport,
        canvas: observed?.canvas,
        terminal: observed?.terminal,
        screen: observed?.sized ? "canvas and terminal sized; confirm the visible screen with a screenshot" : undefined,
        focus: observed?.focus,
        build,
        preset,
        requestedWorkers: requestedWorkers === undefined ? undefined : Number(requestedWorkers),
        crossOriginIsolated: observed?.crossOriginIsolated,
        sharedMemory: observed?.sharedMemory,
        logicalProcessors: observed?.logicalProcessors,
        candidate,
        storage,
        artifacts,
        artifactIdentity: artifactTracker.snapshot(),
        profile: profile.split("/").at(-1),
        ...developmentSnapshots.status(),
        errors,
    };
}

async function observe() {
    const observed = await page.evaluate(pageState, viewport);
    if (observed.aborted && runtime !== "error") failed("game abort", observed.status);
    return observed;
}

async function settle(frames = 3) {
    await page.evaluate((frames) => new Promise((resolve) => {
        function tick() {
            if (--frames === 0) resolve();
            else requestAnimationFrame(tick);
        }
        requestAnimationFrame(tick);
    }), frames);
}

async function startInputTiming() {
    await page.evaluate(() => {
        const previous = globalThis.__cataBrowserInputTiming;
        if (previous) window.removeEventListener("keydown", previous.observe, true);
        const timing = { inputAt: null, nextBrowserFrameMs: null };
        timing.observe = (event) => {
            if (["Alt", "Control", "Meta", "Shift"].includes(event.key)) return;
            timing.inputAt = performance.now();
            window.removeEventListener("keydown", timing.observe, true);
            requestAnimationFrame(() => {
                timing.nextBrowserFrameMs = performance.now() - timing.inputAt;
            });
        };
        window.addEventListener("keydown", timing.observe, true);
        globalThis.__cataBrowserInputTiming = timing;
    });
}

async function finishInputTiming() {
    return page.evaluate(() => {
        const timing = globalThis.__cataBrowserInputTiming;
        window.removeEventListener("keydown", timing.observe, true);
        delete globalThis.__cataBrowserInputTiming;
        if (timing.nextBrowserFrameMs === null) {
            throw new Error("No keydown followed by a browser animation frame was observed.");
        }
        return {
            next_browser_frame_ms: timing.nextBrowserFrameMs,
            sdl_present_ms: timing.sdlPresentMs ?? null,
            settled_ms: performance.now() - timing.inputAt,
        };
    });
}

async function waitForSize(ms) {
    const deadline = performance.now() + ms;
    let observed;
    do {
        requireHealthy();
        observed = await observe();
        requireHealthy();
        if (observed.sized) {
            await settle();
            return;
        }
        await sleep(100);
    } while (performance.now() < deadline);
    throw new Error(`Timed out waiting for SDL canvas/terminal sizing: ${JSON.stringify(observed)}`);
}

function requireHealthy() {
    if (runtime === "error") throw new Error(`${message} See ./browser logs or ./browser reset.`);
}

async function applyViewport({ width, height, scale } = viewport) {
    await devtools.send("Emulation.setDeviceMetricsOverride", {
        width, height, deviceScaleFactor: scale, mobile: false,
    });
}

function watchdog(ms, operation) {
    const timer = setTimeout(() => {
        failed(operation, "Browser stopped responding; the container will exit. Run ./browser logs or ./browser reset.");
        process.exit(1);
    }, ms);
    return () => clearTimeout(timer);
}

async function load(reload = false) {
    const clear = watchdog(timeout + 10_000, reload ? "reload" : "startup");
    try {
        await artifactTracker.beginLoad();
        // Quit returns to the homepage. A harness reload always targets the player.
        if (reload && page.url() === url) await page.reload({ waitUntil: "commit" });
        else await page.goto(url, { waitUntil: "commit" });
        if (requestedWorkers !== undefined && !await page.evaluate(
            () => crossOriginIsolated && typeof SharedArrayBuffer === "function",
        )) {
            throw new Error("The pthread experiment requires cross-origin isolation and browser shared memory.");
        }
        await waitForSize(timeout);
        artifactTracker.finishLoad();
        runtime = "initialized";
    } finally {
        clear();
    }
}

async function attachPlayer(target) {
    page = target;
    await page.addInitScript(benchmark => {
        globalThis.__cataBrowserGameplay = { available: false, pending: null, blocked: false, benchmark };
    }, isolated);
    page.on("crash", () => failed("Chromium", "Game page crashed."));
    page.on("close", () => {
        if (target === page && !stopping && runtime !== "error") failed("Chromium", "Game page closed unexpectedly.");
    });
    page.on("console", (entry) => log(entry.type(), "console", entry.text()));
    page.on("pageerror", (error) => log("error", "JavaScript", error.message));
    page.on("requestfailed", (request) => {
        const reason = request.failure().errorText;
        log(reason === "net::ERR_ABORTED" ? "warning" : "error", "request", `${request.url()}: ${reason}`);
    });
    page.on("response", (response) => {
        if (response.status() >= 400) log("error", "HTTP", `${response.status()} ${response.url()}`);
    });
    devtools = await context.newCDPSession(page);
    await applyViewport();
}

async function reloadPlayer({ freshPage = false } = {}) {
    await checkArtifacts();
    developmentSnapshots.clear();
    runtime = "loading";
    try {
        // Repeated benchmark worlds can retain entire Wasm heaps across navigations.
        // Release the old renderer while keeping the browser profile and viewport.
        if (freshPage) {
            const previous = page;
            await attachPlayer(await context.newPage());
            await previous.close();
        }
        await load(true);
    } catch (error) {
        if (runtime !== "error") failed("reload", error.message);
        await context.close({ reason: "Browser reload failed" });
        throw error;
    }
}

async function start() {
    try {
        await checkArtifacts();
        await listen(web, 0, "127.0.0.1");
        url = `http://127.0.0.1:${web.address().port}/${entry}`;
        if (requestedWorkers !== undefined) url += `?workers=${requestedWorkers}`;
        const require = createRequire(import.meta.url);
        const globalModules = execFileSync("npm", ["root", "-g"], { encoding: "utf8" }).trim();
        const { chromium } = require(join(globalModules, "playwright"));
        context = await chromium.launchPersistentContext(profile, {
            executablePath: process.env.CHROME_BIN,
            args: ["--enable-unsafe-swiftshader"],
            viewport: null,
            timeout: 30_000,
        });
        context.on("close", () => {
            if (!stopping && runtime !== "error") failed("Chromium", "Browser process disconnected.");
        });
        context.setDefaultTimeout(15_000);
        await attachPlayer(context.pages()[0] ?? await context.newPage());
        runtime = "loading";
        await load();
    } catch (error) {
        if (runtime !== "error") failed("startup", error.message);
        if (context) await context.close({ reason: "Browser startup failed" });
        web.close();
    }
}

function checkFocus(observed) {
    if (observed.focus !== "game canvas") {
        throw new Error(`Game canvas is not focused (${observed.focus}). Inspect status or run ./browser focus.`);
    }
}

async function engine(wire) {
    const reply = await page.evaluate(async (wire) => {
        const bridge = globalThis.__cataBrowserGameplay;
        if (!bridge.available) throw new Error("This player does not have the development gameplay bridge (or has not reached the title screen).");
        if (bridge.blocked) throw new Error("A previous engine command timed out after starting. Reload before issuing more gameplay commands.");
        const pending = { bytes: new TextEncoder().encode(wire), claimed: false, reply: null };
        bridge.pending = pending;
        const start = performance.now();
        try {
            while (!pending.reply) {
                if (!pending.claimed && performance.now() - start > 1500) {
                    throw new Error("The game is not at a supported input boundary. Close the current modal or wait until gameplay is idle.");
                }
                if (performance.now() - start > 50_000) {
                    bridge.blocked = true;
                    throw new Error("The engine did not finish the command; it may have partially changed the game. Inspect screenshots or logs.");
                }
                await new Promise((resolve) => setTimeout(resolve, 25));
            }
            return pending.reply;
        } finally {
            bridge.pending = null;
        }
    }, wire);
    if (!reply.ok) throw new Error(reply.text);
    return JSON.parse(reply.text);
}

const scenarios = "tests/browser/scenarios";

async function newScenarioWorld(seed, settings) {
    await reloadPlayer({ freshPage: isolated });
    const input = settings ? JSON.stringify({ seed: String(seed), ...settings }) : seed;
    return engine(`new\n${input}`);
}

async function replaySite({ seed, origin, landing, location, segments, settings }, exportMap) {
    const position = (p) => `TripointAbsOmt.new(${p.join(",")})`;
    const expected = segments.map(({ position: p, terrain }) =>
        `{${position(p)}, ${JSON.stringify(terrain)}}`).join(",\n");
    const world = await newScenarioWorld(seed, settings);
    const observed = await engine(`lua
local expected = {${expected}}
local observed = {}
for i, segment in ipairs(expected) do
  local p, terrain = segment[1], segment[2]
  local actual = overmapbuffer.ter(p):str_id():str()
  observed[tostring(i)] = actual
end
return observed`);
    const mismatches = segments.flatMap(({ position, terrain }, index) =>
        observed[index + 1] === terrain ? [] : [{ position, expected: terrain, actual: observed[index + 1] }]);
    const diagnostics = {
        ...world, location, origin, landing, mismatches,
        runtime_identity: (await snapshot()).artifactIdentity?.loaded ?? null,
        verified_segments: segments.length - mismatches.length,
        mismatching_segments: mismatches.length,
    };
    if (mismatches.length) return { ...diagnostics, diagnostics };
    const state = await engine(`lua
local target = ${position(landing)}
gapi.place_player_overmap_at(target)
local actual = coords.project_to_omt(gapi.get_avatar():abs_pos())
assert(actual == target, "Could not place the player in the verified replay segment")
return harness.state()`);
    const map = exportMap ? await captureMap(`export\n${JSON.stringify({
        origin, segments: segments.map(({ position }) => position),
    })}`) : undefined;
    developmentSnapshots.setScenario(world.world, { scenario: "replay", location });
    return { ...diagnostics, diagnostics, state, map };
}

async function captureMap(wire) {
    const result = await engine(wire);
    const artifactIdentity = await artifactTracker.refresh();
    const identity = artifactIdentity.loaded;
    return {
        ...result,
        artifact_identity: artifactIdentity,
        generation: {
            ...result.generation,
            build_identity: identity?.wasm_engine?.artifact_fingerprint ?? null,
            data_identity: identity?.game_data?.artifact_fingerprint ?? null,
        },
    };
}

async function runScenario({ name, list, variant, seed, setup, script, points, point, replay, settings, exportMap }) {
    if (replay) return replaySite(replay, exportMap);
    if (points || point) {
        return engine(`lua\nlocal inspect = assert(_G.__cataclysm_browser_inspection, "No inspection points in the active scenario.")
return inspect(${point ? JSON.stringify(point) : "nil"})`);
    }
    if (script === undefined) {
        const names = (await readdir(scenarios))
            .filter((file) => /^[a-z0-9]+(?:-[a-z0-9]+)*\.lua$/.test(file))
            .map((file) => file.slice(0, -4)).sort();
        if (list) return names;
        if (!names.includes(name)) throw new Error(`Unknown scenario: ${name}. Run ./browser scenario --list.`);
        if (variant && !["robotics-combat-sandbox", "robotics-location"].includes(name)) {
            throw new Error(`Scenario ${name} does not support variants.`);
        }
        script = await readFile(join(scenarios, `${name}.lua`), "utf8");
    }
    const [hub, scenario] = await Promise.all([
        readFile(join(scenarios, "_hub.lua"), "utf8"),
        readFile(join(scenarios, "_scenario.lua"), "utf8"),
    ]);
    const options = Object.entries(setup).map(([key, value]) => `${key} = ${JSON.stringify(value)}`).join(", ");
    const world = await newScenarioWorld(seed, settings);
    const result = await engine(`lua\nlocal hub = (function(...)\n${hub}\nend)(harness)
local scenario, finish = (function(...)\n${scenario}\nend)(harness, { ${options} })
return finish((function(...)\n${script}\nend)(hub, harness, ${variant ? JSON.stringify(variant) : "nil"}, scenario))`);
    const { inspection_context: inspection, ...publicResult } = result;
    const scenarioId = name ?? "temporary";
    const contextWarning = developmentSnapshots.setScenario(world.world, {
        scenario: scenarioId, location: setup.location ?? variant ?? inspection?.site?.terrain_id, inspection,
    });
    if (contextWarning) log("warning", "snapshot", contextWarning);
    return { scenario: scenarioId, ...world, state: null, ...publicResult };
}

async function dispatch(command, args) {
    if (command === "logs") {
        return logs.filter((entry) => !args.errors || entry.level === "error").slice(-args.tail);
    }
    if (command === "wait") await startup;
    if (command === "status" || command === "wait") {
        await artifactTracker.refresh();
        const canObserve = runtime === "initialized" || (runtime === "loading" && !busy);
        const observed = canObserve ? await observe() : undefined;
        return snapshot(observed);
    }
    requireHealthy();
    if (runtime !== "initialized") throw new Error("Game is still starting. Run ./browser status to check progress.");
    if (busy) throw new Error("Another browser command is in progress.");

    busy = true;
    try {
        await observe();
        requireHealthy();
        switch (command) {
            case "snapshot":
                return await developmentSnapshots.dispatch(args);
            case "lua":
                return await engine(args.wire);
            case "game": {
                if (args.wire.startsWith("export\n")) return await captureMap(args.wire);
                const state = await engine(args.wire);
                if (!args.wire.startsWith("state\n") || state.runtime === "title") return state;
                await artifactTracker.refresh();
                const context = snapshot();
                return {
                    ...state,
                    artifact_identity: context.artifactIdentity,
                    scenario: context.scenario ?? null,
                    snapshot: context.snapshot ?? null,
                };
            }
            case "scenario":
                return await runScenario(args);
            case "press":
            case "sequence": {
                const timings = [];
                for (const key of args.keys) {
                    checkFocus(await observe());
                    if (args.timing) await startInputTiming();
                    await page.keyboard.press(key.split("+").map((part) => Object.hasOwn(keys, part) ? keys[part] : part).join("+"));
                    await settle();
                    if (args.timing) timings.push({ key, ...await finishInputTiming() });
                    if (args.delay) await sleep(args.delay);
                }
                if (args.timing) {
                    requireHealthy();
                    return { timings };
                }
                break;
            }
            case "type":
                for (const character of args.text) {
                    checkFocus(await observe());
                    if (/^[ -~]$/.test(character)) {
                        await page.keyboard.press(character);
                    } else {
                        // SDL's Emscripten backend reads keypress, not DOM input events.
                        await devtools.send("Input.dispatchKeyEvent", { type: "char", text: character });
                    }
                    await settle(2);
                }
                break;
            case "focus":
                await page.locator("#canvas").focus();
                checkFocus(await observe());
                break;
            case "resize": {
                const previous = viewport;
                viewport = { width: args.width, height: args.height, scale: args.scale ?? previous.scale };
                if (viewport.scale !== previous.scale) {
                    // Commit the new DPR before SDL handles the window resize. A DPR-only
                    // change in Chromium does not itself trigger a window resize event.
                    await applyViewport({ ...previous, scale: viewport.scale });
                    await settle();
                    if (previous.width === viewport.width && previous.height === viewport.height) {
                        const width = viewport.width === 4096 ? viewport.width - 1 : viewport.width + 1;
                        await applyViewport({ ...viewport, width });
                        await settle();
                    }
                }
                await applyViewport();
                await waitForSize(15_000);
                return snapshot(await observe());
            }
            case "reload":
                await reloadPlayer();
                return snapshot(await observe());
            case "screenshot": {
                await settle();
                const { x, y, width, height } = await page.evaluate((viewportOnly) => {
                    if (viewportOnly) return { x: scrollX, y: scrollY, width: innerWidth, height: innerHeight };
                    const rect = document.querySelector("#canvas")?.getBoundingClientRect();
                    if (!rect?.width || !rect.height) throw new Error("The game canvas is not visible.");
                    return { x: rect.x + scrollX, y: rect.y + scrollY, width: rect.width, height: rect.height };
                }, args.viewport);
                const { data } = await devtools.send("Page.captureScreenshot", {
                    format: "png",
                    captureBeyondViewport: true,
                    clip: { x, y, width, height, scale: 1 },
                });
                return Buffer.from(data, "base64");
            }
            default:
                throw new Error(`Unknown command: ${command}`);
        }
        const after = await observe();
        requireHealthy();
        return after.focus === "game canvas" ? {} : { warning: `Focus moved to ${after.focus}.` };
    } catch (error) {
        // Quit can replace the document while we wait for the last key to render.
        if (["press", "sequence", "type"].includes(command) && error.message.includes("Execution context was destroyed")) {
            await page.waitForURL(new URL("/", url).href, { timeout: 2000 });
            return { warning: "Returned to the homepage. Run ./browser reload to reopen the player." };
        }
        throw error;
    } finally {
        busy = false;
    }
}

const commands = createServer(async (req, res) => {
    const command = req.url.slice(1);
    const clear = watchdog(["wait", "scenario"].includes(command) ? 170_000 : command === "reload" ? timeout + 15_000 : 70_000, command);
    try {
        let body = "";
        for await (const chunk of req.setEncoding("utf8")) {
            body += chunk;
            if (body.length > 196_608) throw new Error("Browser command exceeds the maximum request size.");
        }
        const result = await dispatch(command, JSON.parse(body));
        if (Buffer.isBuffer(result)) res.writeHead(200, { "Content-Type": "image/png" }).end(result);
        else res.writeHead(200, { "Content-Type": "application/json" }).end(JSON.stringify(result));
    } catch (error) {
        res.writeHead(400, { "Content-Type": "application/json" }).end(JSON.stringify({ error: error.message }));
    } finally {
        clear();
    }
});

async function stop() {
    if (stopping) return;
    stopping = true;
    commands.close();
    web.close();
    try {
        if (context) await context.close();
        await rm(profile, { recursive: true });
    } finally {
        process.exit(0);
    }
}

process.on("SIGTERM", stop);
process.on("SIGINT", stop);
await listen(commands, socketPath);
await chmod(socketPath, 0o600);
const startup = start();
