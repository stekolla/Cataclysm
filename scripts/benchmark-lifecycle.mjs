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
    ["quickload", ["original"]],
    ["quick", ["original", "direct"]],
    ["full", ["original", "direct", "priority"]],
    ["extended", ["original", "direct", "priority"]],
    ["storage", ["original"]],
    ["sheets", ["direct", "sheets"]],
    ["verify", ["verify"]],
    ["retention", ["direct", "sheets"]],
    ["content", ["direct"]],
    ["miss", ["miss"]],
    ["explored", ["original"]],
]);
const rounds = tier === "extended" ? 6 : ["full", "sheets", "content"].includes(tier) ? 2 : 1;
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

if (tier === "quickload") {
    const url = "/cataclysm-tiles.js";
    const loader = readFileSync(join(root, "static", url), "utf8");
    const sync = "await syncUserDirectory(true);";
    // Install a test-only shortcut before the game reads the disposable profile.
    const bindings = [{ id: "quickload", category: "DEFAULTMODE",
        bindings: [{ input_method: "keyboard", key: "F9" }] }];
    scripts.set(url, patch(loader, sync, sync + `
        FS.mkdirTree("/userdata/config");
        FS.writeFile("/userdata/config/keybindings.json", ${JSON.stringify(JSON.stringify(bindings))});
    `));
}
const server = createServer(({ url }, res) => {
    if (url === "/worker.mjs" || url === "/prepare.mjs") {
        res.setHeader("Content-Type", "text/javascript");
        return res.end(readFileSync("build-data/web/preparation" + url));
    }
    if (!files.has(url)) return res.writeHead(404).end();
    res.setHeader("Content-Type", files.get(url));
    const route = config.routes.find(r => r.headers && new RegExp(r.src).test(url));
    if (route) for (const [key, value] of Object.entries(route.headers)) res.setHeader(key, value);
    if (scripts.has(url)) return res.end(scripts.get(url));
    createReadStream(join(root, "static", url)).on("error", () => res.destroy()).pipe(res);
});
function instrument(mode) {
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
                request: i, kind: "rgba", batch,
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
            const options = mode === "priority" ? { priority: name === "data" ? "high" : "low" } : {};
            const response = await fetch(url, options);
            if (!response.ok) throw Error(String(response.status));
            return response.arrayBuffer();
        }
        const bytes = await load();
        if (bytes.byteLength !== size) throw Error("package size mismatch");
        if (name === "graphics" && ["sheets", "verify", "miss"].includes(mode)) prepareSheets(bytes, files);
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
// Feed bad bytes only to reads of this character. The real save remains available
// for a byte comparison and a same-page recovery through Continue.
function overrideSaveRead({ path, text }) {
    const node = FS.lookupPath(path).node;
    const original = node.stream_ops;
    const bytes = new TextEncoder().encode(text);
    node.stream_ops = { ...original, read(stream, buffer, offset, length, position) {
        const chunk = bytes.subarray(position, position + length);
        buffer.set(chunk, offset);
        return chunk.length;
    } };
    globalThis.restoreSaveRead = () => {
        node.stream_ops = original;
        delete globalThis.restoreSaveRead;
    };
}

async function checkQuickload(page) {
    const lua = code => page.evaluate(command, "lua\n" + code);
    await lua('gapi.get_avatar():set_value("quickload_marker", "saved"); return true');
    const saved = await page.evaluate(command, "snapshot-save");
    const path = saved.world_path + "/" + saved.save_path + ".sav";
    const files = () => page.evaluate(snapshotFiles, saved.world_path);
    const selected = "state\n" + JSON.stringify({
        include: ["player", "inventory"], variables: ["quickload_marker"], tiles: [],
    });
    const state = () => page.evaluate(command, selected);
    const trace = () => page.evaluate(() => cataclysmLifecycle.splice(0).map(row => row.name));
    const persisted = await files();
    await lua('_G.quickload_session = true; gapi.get_avatar():set_value("quickload_marker", "unsaved"); return true');
    await page.keyboard.press("5");
    const live = await state();
    assert(live.turn > saved.turn);
    assert.equal(live.player.variables.quickload_marker, "unsaved");

    async function failRead(text, phase) {
        await trace();
        await page.evaluate(overrideSaveRead, { path, text });
        try {
            await page.keyboard.press("F9");
            await page.waitForFunction(name => cataclysmLifecycle.some(row => row.name === name), phase);
            await page.keyboard.press("Escape");
            const observed = await state();
            const steps = await trace();
            assert(steps.includes("load.validate"));
            assert(!steps.includes("save.total"));
            return { observed, steps };
        } finally {
            await page.evaluate(() => restoreSaveRead());
        }
    }

    for (const malformed of ["# version 1\n{", "[]", "{}{}"]) {
        const invalid = await failRead(malformed, "load.validate");
        assert(!invalid.steps.includes("game.setup"));
        assert.deepEqual(invalid.observed, live);
    }
    assert.deepEqual(await files(), persisted);

    await page.keyboard.press("F9");
    const loaded = await state();
    assert.equal(loaded.turn, saved.turn);
    assert.equal(loaded.player.variables.quickload_marker, "saved");
    assert.equal(await lua("return _G.quickload_session"), true);
    const success = await trace();
    assert(success.includes("load.restore"));
    assert(success.includes("game.setup") && !success.includes("content.load"));
    assert.equal(success.filter(step => step === "load.validate").length, 1);

    const prior = await files();
    assert(Object.hasOwn(prior, "/" + saved.save_path + ".sav"));
    // The outer object parses, but a dimension must itself be an object.
    const damaged = '# version ' + saved.save_version + '\n{"turn":127,"loaded_dimensions":[42]}';
    const failed = await failRead(damaged, "load.restore");
    assert(failed.steps.includes("load.restore"));
    assert.equal(failed.observed.runtime, "title");
    assert(failed.steps.includes("content.unload"));
    assert.deepEqual(await files(), prior);

    for (const key of ["c", "Enter", "Enter"]) {
        await page.keyboard.press(key);
        await page.waitForTimeout(180);
    }
    const recovered = await state();
    assert.equal(recovered.runtime, "gameplay");
    assert.equal(recovered.turn, saved.turn);
    assert.equal(recovered.player.variables.quickload_marker, "saved");
    assert.deepEqual(recovered.game, loaded.game);
    assert.equal(await lua("return _G.quickload_session"), null);
    return { turn: recovered.turn, filesCompared: Object.keys(prior).length };
}

const require = createRequire(import.meta.url);
const { chromium } = require(join(execFileSync("npm", ["root", "-g"], { encoding: "utf8" }).trim(), "playwright"));
const controls = new Map();
async function run(mode, round) {
    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN, args: ["--enable-unsafe-swiftshader"] });
    const timeout = setTimeout(() => browser.close(), 150000);
    try {
        const page = await browser.newPage();
        const cdp = await browser.newBrowserCDPSession();
        await page.addInitScript(instrument, mode);
        page.on("pageerror", error => console.error(error.message));
        const result = { mode, round, tier, seed, browser: browser.version(),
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
            if (key === "cold") {
                result.creation = await page.evaluate(command, "new\n" + seed);
                await sample("newWorld");
                if (explore) {
                    assert.equal(await page.evaluate(command, "lua\n" + explore), 8);
                    await sample("explore");
                }
                if (tier === "quickload") {
                    result.quickload = await checkQuickload(page);
                    console.log(JSON.stringify(result));
                    return;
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
        if (tier === "retention" || tier === "content") {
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
                    const name = "reentry" + visit;
                    await sample(name);
                    if (tier === "content") {
                        const state = await page.evaluate(command, "state");
                        if (!controls.has(name)) controls.set(name, state);
                        assert.deepEqual(state, controls.get(name), "Gameplay mismatch on " + name);
                        for (const prefix of ["finalize.", "verify."]) {
                            assert(Object.keys(result[name].phases).some(k => k.startsWith(prefix)));
                        }
                    }
                }
            }
        }
        if (["sheets", "verify", "miss"].includes(mode)) {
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
    const modes = tiers.get(tier);
    for (let round = 0; round < rounds; round++) {
        for (const mode of modes) await run(mode, round);
        modes.reverse();
    }
} finally {
    server.close();
}
