import { createHash } from "node:crypto";
import { copyFile, mkdir, mkdtemp, readFile, rename, rm, writeFile } from "node:fs/promises";
import { dirname, join, resolve } from "node:path";
import { parseArgs, promisify } from "node:util";
import { brotliCompress, constants } from "node:zlib";

const compress = promisify(brotliCompress);
const marker = /<script\b[^>]*\bid=(?:"payload-urls"|'payload-urls'|payload-urls)(?=[\s>])[^>]*>\s*\{\}\s*<\/script>/g;
const pages = ["index.html", "cataclysm-tiles.html"];
const scripts = ["dusk.js", "cataclysm-tiles.js", "cataclysm-data.js", "cataclysm-graphics.js"];
const payloads = {
    "cataclysm-tiles.wasm": "application/wasm",
    "cataclysm-data.data": "application/octet-stream",
    "cataclysm-graphics.data": "application/octet-stream",
};

function route(path, headers) {
    return { src: `^/${path.replaceAll(".", "\\.")}$`, headers, continue: true };
}

async function stage(source, root, precompressWasm) {
    const output = join(root, ".vercel", "output");
    const web = join(output, "static");
    await mkdir(join(web, "payloads"), { recursive: true });

    const urls = {};
    const routes = ["", ...pages, ...scripts].map(path => route(path, { "Cache-Control": "no-cache" }));
    const overrides = {};
    for (const [name, contentType] of Object.entries(payloads)) {
        const decoded = await readFile(join(source, name));
        if (!decoded.length) throw new Error(`Empty release payload: ${name}`);
        const digest = createHash("sha256").update(decoded).digest("hex");
        let encoded = decoded;
        if (name !== "cataclysm-tiles.wasm" || precompressWasm) {
            const compressed = await compress(decoded, {
                params: { [constants.BROTLI_PARAM_QUALITY]: 6 },
            });
            if (name !== "cataclysm-graphics.data" || compressed.length <= decoded.length * 0.95) {
                encoded = compressed;
            }
        }
        const compressed = encoded !== decoded;
        const extension = name.lastIndexOf(".");
        const url = `payloads/${name.slice(0, extension)}.${digest}${name.slice(extension)}${compressed ? ".br" : ""}`;
        urls[name] = url;
        await writeFile(join(web, url), encoded);
        overrides[url] = { contentType };
        routes.push(route(url, {
            "Cache-Control": "public, max-age=31536000, immutable",
            ...(compressed ? { "Content-Encoding": "br" } : {}),
        }));
        console.log(`${name}: ${decoded.length} decoded bytes, ${encoded.length} staged bytes${compressed ? " (br)" : ""}`);
    }

    for (const page of pages) {
        const html = await readFile(join(source, page), "utf8");
        if ([...html.matchAll(marker)].length !== 1) throw new Error(`Expected one payload URL marker in ${page}`);
        await writeFile(join(web, page), html.replace(marker, tag => tag.replace("{}", JSON.stringify(urls))));
    }
    for (const script of scripts) await copyFile(join(source, script), join(web, script));
    routes.push({ src: "^/$", dest: "/index.html" }, { handle: "filesystem" });
    await writeFile(join(output, "config.json"), JSON.stringify({ version: 3, routes, overrides }, null, 2) + "\n");
}

async function main() {
    const { values, positionals } = parseArgs({
        options: { "precompress-wasm": { type: "boolean" } },
        allowPositionals: true,
    });
    if (positionals.length !== 2) {
        throw new Error("Usage: node build-scripts/stage-web-release.mjs <built-web-dir> <new-release-dir> [--precompress-wasm]");
    }
    const [source, destination] = positionals.map(path => resolve(path));
    await mkdir(dirname(destination), { recursive: true });
    const temporary = await mkdtemp(`${destination}.tmp-`);
    try {
        await stage(source, temporary, values["precompress-wasm"]);
        await rename(temporary, destination);
    } finally {
        await rm(temporary, { recursive: true, force: true });
    }
}

main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
});
