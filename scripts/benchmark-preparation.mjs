// Run in the repository's Chromium Docker image with built Emscripten data and graphics packages.
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { createReadStream, createWriteStream, readFileSync } from "node:fs";
import { mkdtemp, readFile, rm, stat } from "node:fs/promises";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { pipeline } from "node:stream/promises";
import { parseArgs } from "node:util";

const { values } = parseArgs({
    options: {
        packages: { type: "string", default: "out/build/wasm-tiles/web" },
        repeats: { type: "string", default: "3" },
        workers: { type: "string", default: "2,4" },
    },
});
if (!/^(?:[1-9]|10)$/.test(values.repeats) || !/^[1-8](?:,[1-8])*$/.test(values.workers)) {
    throw Error("Expected --repeats from 1 through 10 and --workers as a comma-separated list from 1 through 8");
}
const repeats = Number(values.repeats);
const counts = [...new Set(values.workers.split(",").map(Number))];
const modes = [
    ...["original", "optimized", "prebuilt", "cache"].map(mode => ({ mode, count: 0 })),
    ...counts.flatMap(count => ["on-demand", "persistent", "hybrid"].map(mode => ({ mode, count }))),
];
const workloads = new Map([
    ["content", { name: "data", select: name => name.startsWith("/data/json/") && name.endsWith(".json") }],
    ["images", { name: "graphics", select: name => name.endsWith(".png") }],
]);
const modules = new Set(["benchmark.mjs", "prepare.mjs", "worker.mjs"]);

function fingerprint(...buffers) {
    const hash = createHash("sha256");
    for (const buffer of buffers) hash.update(buffer);
    return hash.digest("hex");
}

for (const [kind, workload] of workloads) {
    const { name, select } = workload;
    const loader = await readFile(join(values.packages, `cataclysm-${name}.js`));
    const metadata = loader.toString().match(/loadPackage\((\{"files":.*\})\);/);
    if (!metadata) throw Error(`Could not find the Emscripten ${name} package manifest`);
    const { files, remote_package_size: packageBytes } = JSON.parse(metadata[1]);
    const path = join(values.packages, `cataclysm-${name}.data`);
    const bytes = await readFile(path);
    if (bytes.byteLength !== packageBytes) throw Error(`Package size mismatch for ${path}`);
    const entries = files.filter(entry => select(entry.filename));
    if (!entries.length || entries.some(({ start, end }) =>
        !Number.isSafeInteger(start) || !Number.isSafeInteger(end) || start < 0 || end <= start || end > packageBytes
    )) throw Error(`Empty or invalid package selection for ${name}`);
    workload.path = path;
    workload.manifest = {
        kind,
        entries,
        packageBytes,
        selectedBytes: entries.reduce((sum, { start, end }) => sum + end - start, 0),
        source: fingerprint(loader, bytes),
    };
}

const require = createRequire(import.meta.url);
const npmRoot = execFileSync("npm", ["root", "--global"], { encoding: "utf8" }).trim();
const { chromium } = require(join(npmRoot, "playwright"));
const directory = await mkdtemp(join(tmpdir(), "cataclysm-preparation-"));
let staging = true;
const server = createServer(async (request, response) => {
    try {
        response.setHeader("Cross-Origin-Opener-Policy", "same-origin");
        response.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
        response.setHeader("Cache-Control", "no-store");
        if (request.method === "GET" && request.url === "/") {
            response.writeHead(200, { "Content-Type": "text/html" }).end("<!doctype html><title>Preparation benchmark</title>");
            return;
        }
        const [, route, name] = request.url.split("/");
        const workload = workloads.get(name);
        const prebuilt = workload && route === "prebuilt" ? join(directory, name) : null;
        if (request.method === "PUT" && staging && prebuilt) {
            await pipeline(request, createWriteStream(prebuilt, { flags: "wx" }));
            response.writeHead(201).end();
            return;
        }
        const script = modules.has(route) && !name ? join("build-data/web/preparation", route) : null;
        const path = script ?? prebuilt ?? (route === "source" ? workload?.path : null);
        if (request.method !== "GET" || !path) {
            response.writeHead(404).end();
            return;
        }
        response.setHeader("Content-Length", (await stat(path)).size);
        response.setHeader("Content-Type", script ? "text/javascript" : "application/octet-stream");
        await pipeline(createReadStream(path), response);
    } catch (error) {
        if (!response.headersSent) response.writeHead(500).end(error.message);
        else response.destroy(error);
    }
});

function memory(processes, field) {
    const values = processes.flatMap(({ id, type }) => {
        if (type !== "renderer") return [];
        try {
            const status = readFileSync(`/proc/${id}/status`, "utf8");
            const line = status.match(new RegExp(`^${field}:\\s+(\\d+)`, "m"));
            return line ? [Number(line[1])] : [];
        } catch {
            return [];
        }
    });
    return values.length ? Math.max(...values) : null;
}

async function run(origin, manifest, config, verify) {
    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN });
    const watchdog = setTimeout(() => browser.close(), 180_000);
    try {
        const page = await browser.newPage();
        await page.goto(origin);
        const cdp = await browser.newBrowserCDPSession();
        const processes = async () => (await cdp.send("SystemInfo.getProcessInfo")).processInfo;
        const rendererBaselineKiB = memory(await processes(), "VmRSS");
        const measure = async (phase, extra = {}) => {
            const result = await page.evaluate(async options => {
                const { measure } = await import("/benchmark.mjs");
                return measure(options);
            }, { manifest, ...config, ...extra });
            if (verify && result.checksum !== verify) throw Error(`Different output for ${JSON.stringify(result)}`);
            return { phase, ...result };
        };
        const first = await measure("first");
        const samples = [first];
        if (!config.stage && !config.fault) {
            if (first.fallback || (config.mode === "cache" && first.cache !== "miss")) {
                throw Error(`Unexpected first result: ${JSON.stringify(first)}`);
            }
            if (config.mode === "cache") await page.reload();
            if (config.corrupt) {
                await page.evaluate(async manifest => {
                    const { corruptCache } = await import("/benchmark.mjs");
                    await corruptCache(manifest);
                }, manifest);
            }
            const warm = await measure(config.corrupt ? "corrupt-cache" : "warm");
            if (config.mode === "cache") {
                const expected = config.corrupt ? "rejected" : "hit";
                if (warm.cache !== expected || (config.corrupt && warm.fallback !== "Invalid cached checksum")) {
                    throw Error(`Unexpected cache outcome: ${JSON.stringify(warm)}`);
                }
                if (config.corrupt && (await measure("recovered-cache")).cache !== "hit") {
                    throw Error("Cache did not recover");
                }
            } else if (warm.fallback) {
                throw Error(`Unexpected warm fallback: ${warm.fallback}`);
            }
            samples.push(warm);
        }
        return {
            browser: browser.version(),
            rendererBaselineKiB,
            maxRendererKiB: memory(await processes(), "VmHWM"),
            samples,
        };
    } finally {
        clearTimeout(watchdog);
        await browser.close();
    }
}

try {
    await new Promise((resolve, reject) => {
        server.once("error", reject);
        server.listen(0, "127.0.0.1", resolve);
    });
    const origin = `http://127.0.0.1:${server.address().port}`;
    for (const { manifest } of workloads.values()) {
        const { entries, ...reported } = manifest;
        console.log(JSON.stringify({ type: "input", revision: process.env.CATA_SOURCE_REVISION, ...reported, files: entries.length }));
        const result = await run(origin, manifest, { mode: "original", count: 0, stage: true });
        manifest.reference = result.samples[0].checksum;
        console.log(JSON.stringify({ type: "preprocess", ...result }));
    }
    staging = false;
    for (let round = 0; round < repeats; round++) {
        const byRound = round % 2 ? [...modes].reverse() : modes;
        for (const config of byRound) {
            for (const { manifest } of workloads.values()) {
                const result = await run(origin, manifest, config, manifest.reference);
                console.log(JSON.stringify({ type: "measurement", round, ...result }));
            }
        }
    }
    for (const { manifest } of workloads.values()) {
        for (const [fault, expected] of [
            ["worker-error", "Injected worker failure"],
            ["worker-stale", "Discarded stale worker output"],
        ]) {
            const result = await run(origin, manifest, { mode: "on-demand", count: 2, fault }, manifest.reference);
            if (result.samples[0].fallback !== expected) throw Error(`Did not verify ${fault}`);
            console.log(JSON.stringify({ type: "failure", fault, ...result }));
        }
        const result = await run(origin, manifest, { mode: "cache", count: 0, corrupt: true }, manifest.reference);
        console.log(JSON.stringify({ type: "failure", fault: "corrupt-cache", ...result }));
    }
    console.error("All outputs matched, including worker fallback and cache recovery.");
} finally {
    await new Promise(resolve => server.close(resolve));
    await rm(directory, { recursive: true, force: true });
}
