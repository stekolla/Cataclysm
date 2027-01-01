// Run against a staged gameplay-enabled browser build. Only the loopback server's
// in-memory responses change. Each comparison owns a new Chromium storage context.
import { execFileSync } from "node:child_process";
import { createReadStream, readFileSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { join } from "node:path";
import { createHash } from "node:crypto";
import assert from "node:assert/strict";

const [stage, tier = "quick", seed = "12345"] = process.argv.slice(2);
const tiers = new Map([
    ["quick", ["original", "direct", "worker"]],
    ["full", ["original", "direct", "worker", "priority"]],
    ["extended", ["original", "direct", "worker", "priority"]],
    ["faults", ["worker"]],
    ["storage", ["worker"]],
    ["sheets", ["direct", "sheets"]],
    ["verify", ["verify"]],
    ["canvas", ["canvas"]],
    ["retention", ["direct", "sheets"]],
    ["miss", ["miss"]],
    ["explored", ["original"]],
]);
const rounds = tier === "extended" ? 6 : ["full", "sheets"].includes(tier) ? 2 : 1;
if (!stage || !tiers.has(tier) || !/^\d+$/.test(seed) || Number(seed) > 0xffffffff || process.argv.length > 5) {
    throw Error("Expected staged directory [" + [...tiers.keys()].join("|") + "] [seed]");
}
// Keep the explored save identical to the existing gameplay stress scenario.
const explore = tier === "explored" ? execFileSync("python3", ["-B", "-c",
    "import runpy; print(runpy.run_path('scripts/benchmark-gameplay.py')['EXPLORE'].replace('COUNT', '8'))",
], { encoding: "utf8" }) : null;
const root = join(stage, ".vercel/output");
const config = JSON.parse(readFileSync(join(root, "config.json")));
const files = new Map(Object.entries(config.overrides).map(([name, item]) => ["/" + name, item.contentType]));
files.set("/cataclysm-tiles.html", "text/html");
for (const script of ["cataclysm-data", "cataclysm-graphics", "cataclysm-tiles", "dusk"]) {
    files.set("/" + script + ".js", "text/javascript");
}
const scripts = new Map();
function patch(source, needle, insert) {
    if (source.split(needle).length !== 2) throw Error("Unsupported package loader: " + needle);
    return source.replace(needle, () => insert);
}
for (const name of ["data", "graphics"]) {
    const url = "/cataclysm-" + name + ".js";
    let code = readFileSync(join(root, "static", url), "utf8");
    code = patch(code, "fetchPromise = fetchRemotePackage(REMOTE_PACKAGE_NAME, REMOTE_PACKAGE_SIZE);",
        "fetchPromise = globalThis.receivePackage(REMOTE_PACKAGE_NAME, REMOTE_PACKAGE_SIZE, fetchRemotePackage, metadata.files);");
    code = patch(code, "await processPackageData(fetched);", `
        const started = performance.now();
        await processPackageData(fetched);
        cataclysmLifecycle.push({name: "install.${name}", ms: performance.now()-started});
    `);
    scripts.set(url, code);
}

async function packageWorker({ data: { url, fault } }) {
    try {
        if (fault === "crash") {
            setTimeout(() => { throw Error("injected"); });
            return;
        }
        const response = await fetch(url);
        if (!response.ok) throw Error(String(response.status));
        const bytes = await response.arrayBuffer();
        if (fault === "corrupt") new Uint8Array(bytes)[0] ^= 1;
        postMessage({ bytes, url: fault === "stale" ? "" : url }, [bytes]);
    } catch (error) {
        postMessage({ error: error.message });
    }
}
const server = createServer(({ url }, res) => {
    if (url === "/worker.mjs" || url === "/prepare.mjs") {
        res.setHeader("Content-Type", "text/javascript");
        return res.end(readFileSync("build-data/web/preparation" + url));
    }
    if (url === "/delivery.js") {
        res.setHeader("Content-Type", "text/javascript");
        return res.end("onmessage = " + packageWorker.toString());
    }
    if (!files.has(url)) return res.writeHead(404).end();
    res.setHeader("Content-Type", files.get(url));
    const route = config.routes.find(r => r.headers && new RegExp(r.src).test(url));
    if (route) for (const [key, value] of Object.entries(route.headers)) res.setHeader(key, value);
    if (scripts.has(url)) return res.end(scripts.get(url));
    createReadStream(join(root, "static", url)).on("error", () => res.destroy()).pipe(res);
});
function instrument({ mode, fault }) {
    globalThis.__cataBrowserGameplay = { available: false, benchmark: true };
    globalThis.cataclysmLifecycle = [];
    const record = (name, ms) => cataclysmLifecycle.push({ name, ms });
    new PerformanceObserver(list => {
        for (const task of list.getEntries()) record("longTask", task.duration);
    }).observe({ type: "longtask", buffered: true });
    let last = performance.now(), progress = last;
    function frame() {
        const now = performance.now();
        record("frameGap", now - last);
        last = now;
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
    document.addEventListener("DOMContentLoaded", () => {
        const status = document.querySelector("#status");
        if (status) new MutationObserver(() => {
            const now = performance.now();
            record("statusGap", now - progress);
            progress = now;
        }).observe(status, { childList: true, subtree: true, characterData: true });
    });
    // Speculative decode only. Unavailable, late or failed sheets use the ordinary SDL loader.
    function prepareSheets(bytes, files) {
        globalThis.cataclysmVerifySheets = mode !== "sheets";
        const ready = globalThis.cataclysmSheets = new Map();
        const workers = new Set();
        globalThis.releaseSheets = () => {
            for (const worker of workers) worker.terminate();
            workers.clear();
            ready.clear();
        };
        const png = files.filter(f => f.filename.endsWith(".png"));
        for (let i = 0; i < 2; ++i) {
            const start = performance.now();
            const worker = new Worker("/worker.mjs", { type: "module" });
            workers.add(worker);
            const batch = [];
            for (let index = i; index < png.length; index += 2) {
                const file = png[index];
                batch.push({ index, bytes: bytes.slice(file.start, file.end) });
            }
            function finish(label) {
                worker.terminate();
                workers.delete(worker);
                record(label, performance.now() - start);
            }
            worker.onerror = e => { e.preventDefault(); finish("sheet.failed"); };
            worker.onmessage = ({ data }) => {
                if (data.ready) return;
                if (!workers.has(worker)) return;
                if (data.error || data.request !== i) return finish("sheet.failed");
                for (const { index, bytes } of data.output) {
                    const header = new DataView(bytes);
                    const path = png[index].filename;
                    const sheet = { width: header.getUint32(0, true), height: header.getUint32(4, true),
                        bytes: new Uint8Array(bytes, 8) };
                    for (const key of [path, path.slice(1), "." + path]) ready.set(key, sheet);
                }
                finish("sheet.prepared");
            };
            worker.postMessage({
                request: i, kind: mode === "canvas" ? "images" : "rgba", batch,
                fault: mode === "miss" && i === 0 ? "worker-stale" : null,
            }, batch.map(f => f.bytes));
        }
    }
    globalThis.receivePackage = async (path, size, original, files) => {
        const url = new URL(path, location.href).href;
        const name = url.includes("graphics") ? "graphics" : "data";
        const start = performance.now();
        async function load() {
            if (mode === "original") return original(path, size);
            if (mode !== "worker") {
                const response = await fetch(url, mode === "priority" ? { priority: name === "data" ? "high" : "low" } : {});
                if (!response.ok) throw Error(String(response.status));
                return response.arrayBuffer();
            }
            let worker, timer;
            try {
                worker = new Worker("/delivery.js");
                const reply = await new Promise((resolve, reject) => {
                    timer = setTimeout(() => reject(Error("worker timeout")), 15000);
                    worker.onmessage = e => resolve(e.data);
                    worker.onerror = event => { event.preventDefault(); reject(Error("worker error")); };
                    worker.postMessage({ url, fault: name === "graphics" ? fault : null });
                    if (fault === "cancel" && name === "graphics") reject(Error("cancelled"));
                });
                if (reply.url !== url || reply.bytes?.byteLength !== size) throw Error("invalid reply");
                if (fault) {
                    const digest = await crypto.subtle.digest("SHA-256", reply.bytes);
                    if (!url.includes(new Uint8Array(digest).toHex())) throw Error("digest mismatch");
                }
                return reply.bytes;
            } catch (error) {
                record("fallback." + name, performance.now() - start);
                return original(path, size);
            } finally {
                clearTimeout(timer);
                worker?.terminate();
            }
        }
        const bytes = await load();
        if (bytes.byteLength !== size) throw Error("package size mismatch");
        if (name === "graphics" && ["sheets", "verify", "canvas", "miss"].includes(mode)) prepareSheets(bytes, files);
        record("receive." + name, performance.now() - start);
        return bytes;
    };
    globalThis.sample = async () => {
        await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
        const phases = {};
        for (const { name, ms } of cataclysmLifecycle.splice(0)) {
            const entry = phases[name] ??= { count: 0, total: 0, max: 0 };
            entry.count++;
            entry.max = Math.max(entry.max, ms);
            entry.total += ms;
            if (name === "longTask") entry.blocking = (entry.blocking ?? 0) + Math.max(0, ms - 50);
        }
        return { phases, now: performance.now() };
    };
}
// Hash the actual committed world tree outside timed runs, including SQLite files.
async function snapshotFiles(root) {
    const entries = {};
    async function visit(path) {
        for (const part of FS.readdir(path).sort()) {
            if (part === "." || part === "..") continue;
            const file = path + "/" + part;
            if (FS.isDir(FS.stat(file).mode)) await visit(file);
            else {
                const bytes = FS.readFile(file);
                const digest = await crypto.subtle.digest("SHA-256", bytes);
                entries[file.slice(root.length)] = new Uint8Array(digest).toHex();
            }
        }
    }
    await visit(root);
    return entries;
}

async function command(wire) {
    const bridge = globalThis.__cataBrowserGameplay;
    const pending = bridge.pending = { bytes: new TextEncoder().encode(wire) };
    const start = performance.now();
    while (!pending.reply) {
        if (performance.now() - start > 60000) throw Error("No game response: " + wire.split("\n")[0]);
        await new Promise(resolve => setTimeout(resolve, 5));
    }
    bridge.pending = null;
    if (!pending.reply.ok) throw Error(pending.reply.text);
    return JSON.parse(pending.reply.text);
}
const require = createRequire(import.meta.url);
const { chromium } = require(join(execFileSync("npm", ["root", "-g"], { encoding: "utf8" }).trim(), "playwright"));
const controls = new Map();
async function run(mode, round, fault) {
    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN, args: ["--enable-unsafe-swiftshader"] });
    const timeout = setTimeout(() => browser.close(), 150000);
    try {
        const page = await browser.newPage();
        const cdp = await browser.newBrowserCDPSession();
        await page.addInitScript(instrument, { mode, fault });
        page.on("pageerror", error => console.error(error.message));
        const result = { mode, round, fault, tier, seed, browser: browser.version(),
            payloads: Object.keys(config.overrides) };
        async function sample(key) {
            const row = result[key] = await page.evaluate(() => sample());
            if (["newWorld", "restore"].includes(key)) {
                await page.evaluate(() => globalThis.releaseSheets?.());
            }
            const { processInfo } = await cdp.send("SystemInfo.getProcessInfo");
            row.renderers = processInfo.filter(p => p.type === "renderer").flatMap(p => {
                try {
                    const status = readFileSync("/proc/" + p.id + "/status", "utf8");
                    return [{ pid: p.id, rssKiB: Number(status.match(/VmRSS:\s+(\d+)/)?.[1]),
                        peakKiB: Number(status.match(/VmHWM:\s+(\d+)/)?.[1]) }];
                } catch { return []; } // Renderer may have exited between samples.
            });
        }
        for (const key of ["cold", "warm"]) {
            await page.goto("http://127.0.0.1:" + server.address().port + "/cataclysm-tiles.html", { waitUntil: "commit" });
            await page.waitForFunction(() => globalThis.__cataBrowserGameplay?.available, null, { timeout: 60000 });
            assert.equal((await page.evaluate(command, "state")).runtime, "title");
            await sample(key);
            result[key].resources = await page.evaluate(() => performance.getEntriesByType("resource")
                .filter(e => e.name.includes("/payloads/")).map(e => ({
                    name: e.name.split("/").pop(), start: e.startTime, duration: e.duration,
                    transfer: e.transferSize, decoded: e.decodedBodySize,
                })));
            assert.equal(result[key].phases["fallback.graphics"]?.count ?? 0, fault ? 1 : 0);
            assert(!result[key].phases["fallback.data"]);
            if (key === "cold" && !fault) {
                result.creation = await page.evaluate(command, "new\n" + seed);
                await sample("newWorld");
                if (explore) {
                    assert.equal(await page.evaluate(command, "lua\n" + explore), 8);
                    await sample("explore");
                }
                const before = await page.evaluate(command, "snapshot-save");
                await sample("save");
                if (tier === "storage") result.files = await page.evaluate(snapshotFiles, before.world_path);
                await page.evaluate(() => {
                    globalThis.__cataBrowserInputTiming = { inputAt: null };
                    window.addEventListener("keydown", () => __cataBrowserInputTiming.inputAt = performance.now(), { once: true });
                });
                await page.keyboard.press("5");
                await page.waitForFunction(() => __cataBrowserInputTiming.sdlPresentMs != null);
                result.inputMs = await page.evaluate(() => __cataBrowserInputTiming.sdlPresentMs);
                if (tier === "storage") {
                    // Reject the next IDBFS flush after a real gameplay change. Reload
                    // without saving again and require recovery of the previous turn.
                    await page.evaluate(() => {
                        const sync = FS.syncfs;
                        FS.syncfs = (populate, done) => {
                            FS.syncfs = sync;
                            globalThis.failedFlush = true;
                            done(new DOMException("Injected storage failure", "QuotaExceededError"));
                        };
                    });
                    const failed = page.evaluate(command, "snapshot-save").then(() => "unexpected success", e => e.message);
                    await page.waitForFunction(() => globalThis.failedFlush);
                    await page.keyboard.press("Enter");
                    result.flushError = await failed;
                    assert.match(result.flushError, /Could not save and persist/);
                    result.saved = before;
                    continue;
                }
                const after = await page.evaluate(command, "snapshot-save");
                assert(after.turn > before.turn, "Wait failed to advance time");
                await sample("waitAndSave");
                result.saved = after;
                if (tier === "verify" || explore) result.files = await page.evaluate(snapshotFiles, after.world_path);
            }
        }
        if (!fault) {
            const { world_path, save_version, character_id, turn, player } = result.saved;
            if (result.files) {
                assert(Object.keys(result.files).length);
                assert.deepEqual(await page.evaluate(snapshotFiles, world_path), result.files);
            }
            const world = "snapshot-" + "0".repeat(32);
            await page.evaluate(({ world_path, world }) => {
                FS.rename(world_path, world_path.slice(0, world_path.lastIndexOf("/") + 1) + world);
            }, { world_path, world });
            const restored = await page.evaluate(command, "snapshot-load\n" + JSON.stringify({ world, character_id, save_version }));
            assert.equal(restored.turn, turn);
            assert.deepEqual(restored.player, player);
            await sample("restore");
            result.restoreState = createHash("sha256").update(JSON.stringify(await page.evaluate(command, "state"),
                (_, v) => v && typeof v === "object" && !Array.isArray(v) ? Object.fromEntries(Object.entries(v).sort()) : v)).digest("hex");
            if (!controls.has(seed)) controls.set(seed, result.restoreState);
            result.matchesFirst = controls.get(seed) === result.restoreState;
            if (!result.matchesFirst) process.exitCode = 1;
            if (tier === "retention") {
                // Re-enter the same world in one Wasm instance. Collect at equivalent
                // menu boundaries to distinguish reusable capacity from a transient peak.
                const session = await page.context().newCDPSession(page);
                for (let visit = 1; visit <= 4; visit++) {
                    await page.keyboard.press("S");
                    await page.waitForTimeout(120);
                    await page.keyboard.press("Y");
                    await page.waitForTimeout(300);
                    assert.equal((await page.evaluate(command, "state")).runtime, "title");
                    await session.send("HeapProfiler.collectGarbage");
                    await page.waitForTimeout(250);
                    const key = "menu" + visit;
                    await sample(key);
                    result[key].memory = await session.send("Runtime.getHeapUsage");
                    if (visit < 4) {
                        const loaded = await page.evaluate(command, "snapshot-load\n" +
                            JSON.stringify({ world, character_id, save_version }));
                        assert.equal(loaded.turn, turn);
                        assert.deepEqual(loaded.player, player);
                        await sample("reentry" + visit);
                    }
                }
            }
        }
        if (["sheets", "verify", "canvas", "miss"].includes(mode)) {
            for (const key of ["newWorld", "restore"]) {
                assert(result[key].phases["tileset.image.copy"], "No worker sheets consumed");
                const phases = result[key].phases;
                if (mode === "miss") {
                    assert(phases["tileset.image.decode"], "Rejected batch did not fall back to SDL");
                    assert(phases["sheet.equal"], "Control batch did not match SDL");
                }
                if (mode === "verify") {
                    assert(!phases["tileset.image.decode"], "Verification missed some sheets");
                    assert.equal(phases["sheet.equal"]?.count, phases["tileset.image.copy"].count);
                }
                if (phases["sheet.different"]) process.exitCode = 1;
            }
        }
        console.log(JSON.stringify(result));
    } finally {
        clearTimeout(timeout);
        await browser.close();
    }
}
await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
try {
    if (tier === "faults") {
        for (const fault of ["cancel", "crash", "stale", "corrupt"]) await run("worker", 0, fault);
    } else {
        const modes = tiers.get(tier);
        for (let round = 0; round < rounds; round++) {
            for (const mode of modes) await run(mode, round, null);
            modes.reverse();
        }
    }
} finally {
    server.close();
}
