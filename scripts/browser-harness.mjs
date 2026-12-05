import { execFileSync } from "node:child_process";
import { createReadStream } from "node:fs";
import { chmod, mkdtemp, rm, stat } from "node:fs/promises";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { socketPath } from "./browser-client.mjs";

const build = "out/build/wasm-tiles/web";
const entry = "cataclysm-tiles.html";
const executable = "cataclysm-tiles.wasm";
const assets = "cataclysm-assets.data";
const playerFiles = new Map([
    [entry, "text/html; charset=utf-8"],
    ["cataclysm-tiles.js", "application/javascript"],
    [executable, "application/wasm"],
    ["cataclysm-assets.js", "application/javascript"],
    [assets, "application/octet-stream"],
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
let context;
let page;
let devtools;
let url;
let stopping = false;
let busy = false;
let viewport = { width: 1280, height: 720, scale: 1 };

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
    const file = req.url?.slice(1);
    if (req.method === "GET" && file === "favicon.ico") {
        res.writeHead(204).end();
        return;
    }
    if (req.method !== "GET" || !playerFiles.has(file)) {
        res.writeHead(404).end();
        return;
    }
    const stream = createReadStream(join(build, file));
    stream.once("open", () => {
        res.writeHead(200, { "Content-Type": playerFiles.get(file), "Cache-Control": "no-store" });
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
            const info = await stat(join(build, file));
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
        throw new Error(`Missing or empty player artifacts in ${build}: ${missing.sort().join(", ")}. Build explicitly with ./play, then run ./browser reset (use the same Docker storage).`);
    }
    artifacts = { executableModified: files.get(executable), assetsModified: files.get(assets) };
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
        storage,
        artifacts,
        profile: profile.split("/").at(-1),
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
        if (reload) await page.reload({ waitUntil: "commit" });
        else await page.goto(url, { waitUntil: "commit" });
        await waitForSize(timeout);
        runtime = "initialized";
    } finally {
        clear();
    }
}

async function start() {
    try {
        await checkArtifacts();
        await listen(web, 0, "127.0.0.1");
        url = `http://127.0.0.1:${web.address().port}/${entry}`;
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
        page = context.pages()[0] ?? await context.newPage();
        page.on("crash", () => failed("Chromium", "Game page crashed."));
        page.on("close", () => {
            if (!stopping && runtime !== "error") failed("Chromium", "Game page closed unexpectedly.");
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

async function dispatch(command, args) {
    if (command === "logs") {
        return logs.filter((entry) => !args.errors || entry.level === "error").slice(-args.tail);
    }
    if (command === "wait") await startup;
    if (command === "status" || command === "wait") {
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
            case "press":
            case "sequence":
                for (const key of args.keys) {
                    checkFocus(await observe());
                    await page.keyboard.press(key.split("+").map((part) => Object.hasOwn(keys, part) ? keys[part] : part).join("+"));
                    await settle();
                    if (args.delay) await sleep(args.delay);
                }
                break;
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
                await checkArtifacts();
                runtime = "loading";
                try {
                    await load(true);
                } catch (error) {
                    if (runtime !== "error") failed("reload", error.message);
                    await context.close({ reason: "Browser reload failed" });
                    throw error;
                }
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
    } finally {
        busy = false;
    }
}

const commands = createServer(async (req, res) => {
    const command = req.url.slice(1);
    const clear = watchdog(command === "wait" ? 170_000 : command === "reload" ? timeout + 15_000 : 70_000, command);
    try {
        let body = "";
        for await (const chunk of req.setEncoding("utf8")) {
            body += chunk;
            if (body.length > 32_768) throw new Error("Browser command exceeds the maximum request size.");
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
