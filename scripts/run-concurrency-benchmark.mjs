// Run with the repository Docker wrapper after building concurrency-benchmark.
import { execFileSync } from "node:child_process";
import { createReadStream, readFileSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { join } from "node:path";

const args = process.argv.slice(2);
const live = args.at(-1) === "--snapshot" ? JSON.parse(readFileSync("out/concurrency-fixture.json", "utf8")) : null;
if (live) args.pop();
const [tier = "quick", seedText = String(live?.seed ?? 12345), ...extra] = args;
if (live && live.seed !== Number(seedText)) throw Error("Snapshot seed mismatch");
const settings = new Map([
    ["quick", [4, 2, 1]],
    ["full", [25, 6, 2]],
    ["extended", [25, 20, 3]],
]);
if (!settings.has(tier) || !/^\d+$/.test(seedText) || Number(seedText) > 0xffffffff || extra.length) {
    throw Error("Expected [quick|full|extended] [unsigned 32-bit seed] [--snapshot]");
}
const [jobs, repeats, rounds] = settings.get(tier);
const files = new Map();
for (const module of ["concurrency-serial", "concurrency-pool"]) {
    for (const ext of ["mjs", "wasm"]) {
        const file = module + "." + ext;
        files.set("/" + file, join("out/build/wasm-tiles/concurrency", file));
    }
}
for (const file of ["compare.mjs", "worker.mjs"]) {
    files.set("/" + file, join("build-data/web/concurrency", file));
}
const server = createServer(({ url }, res) => {
    res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
    res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
    if (url === "/") {
        res.writeHead(200, { "Content-Type": "text/html" }).end("<!doctype html><title>Benchmark</title>");
    } else if (files.has(url)) {
        res.setHeader("Content-Type", url.endsWith("wasm") ? "application/wasm" : "text/javascript");
        const stream = createReadStream(files.get(url));
        stream.on("error", () => res.destroy());
        stream.pipe(res);
    } else res.writeHead(404).end();
});

const require = createRequire(import.meta.url);
const root = execFileSync("npm", ["root", "--global"], { encoding: "utf8" }).trim();
const { chromium } = require(join(root, "playwright"));
await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
});
const origin = "http://127.0.0.1:" + server.address().port;
const reference = new Map();
const modes = [["serial", 0], ["pool", 0], ...[1, 2, 4].flatMap(n => [["pool", n], ["workers", n]])];

async function run(mode, count, round, inject = false) {
    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN });
    const watchdog = setTimeout(() => browser.close(), 180000);
    try {
        const page = await browser.newPage();
        page.on("pageerror", error => console.error(error.message));
        await page.goto(origin);
        const cdp = await browser.newBrowserCDPSession();
        const { processInfo } = await cdp.send("SystemInfo.getProcessInfo");
        const pids = processInfo.filter(p => p.type === "renderer").map(p => p.id);
        // Linux process high-water marks include JS and native allocations.
        const result = await page.evaluate(async config => {
            const { compare } = await import("./compare.mjs");
            return compare(config);
        }, { mode, count, seed: Number(seedText), jobs, repeats, inject, live });
        if (inject) throw Error("Failed to surface injected error");
        if (!result.isolated) throw Error("Missing browser isolation");
        for (const { workload, output } of result.samples) {
            if (mode === "serial" && !reference.has(workload)) reference.set(workload, output);
            if (reference.get(workload) !== output) throw Error("Different output for " + workload);
        }
        const peaks = pids.flatMap(pid => {
            try {
                const status = readFileSync("/proc/" + pid + "/status", "utf8");
                const match = status.match(/VmHWM:\s+(\d+)/);
                return match ? [Number(match[1])] : [];
            } catch { return []; }
        });
        const fixture = live ? { revision: live.revision, scentMs: live.scentMs,
            visibilityMs: live.visibilityMs } : null;
        console.log(JSON.stringify({ fixture, browser: browser.version(), tier, round,
            maxRendererKiB: peaks.length ? Math.max(...peaks) : null, ...result }));
    } finally {
        clearTimeout(watchdog);
        await browser.close();
    }
}

try {
    for (let round = 0; round < rounds; ++round) {
        for (const [mode, count] of round % 2 ? [...modes].reverse() : modes) {
            await run(mode, count, round);
        }
    }
    for (const [fault, message] of [["error", "injected job failure"], ["stale", "Discarded stale worker output"]]) {
        try {
            await run("workers", 1, rounds, fault);
        } catch (error) {
            if (!error.message.includes(message)) throw error;
            console.error("Verified " + message);
        }
    }
    console.error("All measured outputs matched.");
} finally {
    server.close();
}
