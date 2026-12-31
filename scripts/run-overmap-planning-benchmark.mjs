import { execFileSync } from "node:child_process";
import { createReadStream } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { join } from "node:path";

const root = "out/build/wasm-tiles/web/overmap-planning";
const files = new Map([
    ["/", ["index.html", "text/html; charset=utf-8"]],
    ["/benchmark.mjs", ["benchmark.mjs", "text/javascript"]],
    ["/sampler.mjs", ["sampler.mjs", "text/javascript"]],
    ["/worker.mjs", ["worker.mjs", "text/javascript"]],
    ["/noise-kernel.mjs", ["noise-kernel.mjs", "text/javascript"]],
    ["/noise-kernel.wasm", ["noise-kernel.wasm", "application/wasm"]],
]);
const [seed = "12345", repeats = "5", fault] = process.argv.slice(2);
if (fault !== undefined && fault !== "--fail-worker") {
    throw new Error("Usage: node scripts/run-overmap-planning-benchmark.mjs [seed] [repeats] [--fail-worker]");
}
if (!/^\d+$/.test(seed) || Number(seed) > 0xffffffff
    || !/^\d+$/.test(repeats) || Number(repeats) < 1 || Number(repeats) > 20) {
    throw new Error("Expected an unsigned 32-bit seed and between 1 and 20 repetitions");
}

const server = createServer((request, response) => {
    const entry = files.get(new URL(request.url, "http://localhost").pathname);
    if (request.method !== "GET" || !entry) {
        response.writeHead(404).end();
        return;
    }
    const [filename, mime] = entry;
    const stream = createReadStream(join(root, filename));
    stream.once("open", () => {
        response.writeHead(200, { "Content-Type": mime });
        stream.pipe(response);
    });
    stream.on("error", () => response.destroy());
    response.on("close", () => stream.destroy());
});

await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
});

let browser;
try {
    const require = createRequire(import.meta.url);
    const npmRoot = execFileSync("npm", ["root", "--global"], { encoding: "utf8" }).trim();
    const { chromium } = require(join(npmRoot, "playwright"));
    browser = await chromium.launch({ executablePath: process.env.CHROME_BIN });
    const page = await browser.newPage();
    const query = new URLSearchParams({ seed, repeats, autorun: "" });
    if (fault) {
        query.set("fail-worker", "");
    }
    await page.goto(`http://127.0.0.1:${server.address().port}/?${query}`);
    await page.waitForFunction(() => {
        const state = document.querySelector("#status")?.dataset.state;
        return state === "complete" || state === "error";
    }, undefined, { timeout: 180_000 });
    const state = await page.locator("#status").getAttribute("data-state");
    if (state !== "complete") {
        throw new Error(await page.locator("#status").textContent());
    }
    const result = JSON.parse(await page.locator("pre").textContent());
    if (!result.matchingBytes || result.measurements.some(({ requestedWorkers, workers }) => (
        workers !== (fault ? 0 : requestedWorkers)
    ))) {
        throw new Error(`Unexpected result for a ${fault ? "fallback" : "normal"} run: ${JSON.stringify(result)}`);
    }
    console.log(JSON.stringify({ browser: browser.version(), ...result }, null, 2));
} finally {
    await browser?.close();
    await new Promise((resolve) => server.close(resolve));
}
