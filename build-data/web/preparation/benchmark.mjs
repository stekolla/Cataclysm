import { archive, checkArchive, digest, makePreparer } from "./prepare.mjs";

let generation = 0;
const residents = [];

async function fetchBytes(path) {
    const response = await fetch(path, { cache: "no-store" });
    if (!response.ok) throw Error(`Fetch failed (${response.status}): ${path}`);
    return response.arrayBuffer();
}

async function startWorker() {
    const worker = new Worker("/worker.mjs", { type: "module" });
    try {
        await new Promise((resolve, reject) => {
            worker.onmessage = ({ data }) => data.ready ? resolve() : reject(Error("Missing worker greeting"));
            worker.onerror = reject;
        });
        return worker;
    } catch (error) {
        worker.terminate();
        throw error;
    }
}

function runBatch(worker, kind, batch, fault) {
    const request = ++generation;
    return new Promise((resolve, reject) => {
        worker.onmessage = ({ data }) => {
            if (data.request !== request) reject(Error("Discarded stale worker output"));
            else if (data.error) reject(Error(data.error));
            else resolve(data.output);
        };
        worker.onerror = reject;
        worker.onmessageerror = reject;
        worker.postMessage({ request, kind, batch, fault }, batch.map(entry => entry.bytes));
    });
}

async function serial(kind, entries, source, original) {
    const prepare = makePreparer(kind, original);
    const parts = [];
    for (const { start, end } of entries) {
        const bytes = original
            ? source.slice(start, end)
            : new Uint8Array(source, start, end - start);
        parts.push(await prepare(bytes));
    }
    return archive(parts);
}

async function parallel(kind, entries, source, mode, count, fault) {
    const residentCount = mode === "persistent" ? count : mode === "hybrid" ? 1 : 0;
    const workers = [];
    let fallback = null;
    try {
        const launched = await Promise.allSettled(Array.from({ length: count }, async (_, index) => {
            const worker = residents[index] ?? await startWorker();
            workers[index] = worker;
            if (index < residentCount) residents[index] = worker;
        }));
        const failed = launched.find(result => result.status === "rejected");
        if (failed) throw failed.reason;
        const batches = workers.map(() => []);
        const loads = workers.map(() => 0);
        // Spread the largest inputs first. PNG input size approximates decode cost.
        const bySize = entries.map((entry, index) => ({ ...entry, index }))
            .sort((first, second) => (second.end - second.start) - (first.end - first.start));
        for (const { index, start, end } of bySize) {
            const lane = loads.indexOf(Math.min(...loads));
            batches[lane].push({ index, bytes: source.slice(start, end) });
            loads[lane] += end - start;
        }
        const output = await Promise.all(workers.map((worker, index) =>
            runBatch(worker, kind, batches[index], index === 0 ? fault : undefined)
        ));
        const parts = new Array(entries.length);
        for (const batch of output) {
            for (const { index, bytes } of batch) {
                if (index < 0 || index >= parts.length || parts[index]) throw Error("Invalid worker result index");
                parts[index] = bytes;
            }
        }
        if (parts.includes(undefined)) throw Error("Incomplete worker output");
        return { product: archive(parts), fallback };
    } catch (error) {
        fallback = String(error.message ?? error);
        for (const worker of workers) worker?.terminate();
        residents.length = 0;
        return { product: await serial(kind, entries, source, false), fallback };
    } finally {
        for (const worker of workers.slice(residentCount)) worker?.terminate();
    }
}

function openCache() {
    return new Promise((resolve, reject) => {
        const request = indexedDB.open("preparation-benchmark", 1);
        request.onupgradeneeded = () => request.result.createObjectStore("products");
        request.onsuccess = () => resolve(request.result);
        request.onerror = () => reject(request.error);
    });
}

async function transact(action, key, value) {
    const db = await openCache();
    try {
        return await new Promise((resolve, reject) => {
            const transaction = db.transaction("products", action === "get" ? "readonly" : "readwrite");
            const request = transaction.objectStore("products")[action](...(action === "put" ? [value, key] : [key]));
            transaction.oncomplete = () => resolve(request.result);
            transaction.onabort = () => reject(transaction.error);
        });
    } finally {
        db.close();
    }
}

function cacheKey(manifest) {
    return `v1:${navigator.userAgent}:${manifest.kind}:${manifest.source}`;
}

export async function corruptCache(manifest) {
    const key = cacheKey(manifest);
    const record = await transact("get", key);
    if (!record) throw Error("Expected a populated cache");
    await transact("put", key, { ...record, checksum: "invalid" });
}

export async function measure({ manifest, mode, count, fault, stage = false }) {
    const { kind, entries, source } = manifest;
    const start = performance.now();
    let lastTick = start;
    let maxTickGapMs = 0;
    const ticker = setInterval(() => {
        const now = performance.now();
        maxTickGapMs = Math.max(maxTickGapMs, now - lastTick);
        lastTick = now;
    }, 8);
    const phases = {};
    let fallback = null;
    let cache = null;
    let packed;
    let product;
    let checksum;
    try {
        if (mode === "cache") {
            const before = performance.now();
            const key = cacheKey(manifest);
            try {
                const record = await transact("get", key);
                if (record) {
                    packed = await record.product.arrayBuffer();
                    checksum = await digest(packed);
                    if (checksum !== record.checksum) throw Error("Invalid cached checksum");
                    checkArchive(packed, kind, entries.length);
                    cache = "hit";
                } else {
                    cache = "miss";
                }
            } catch (error) {
                packed = undefined;
                cache = "rejected";
                fallback = String(error.message ?? error);
            }
            phases.cacheReadMs = performance.now() - before;
        }
        if (mode === "prebuilt") {
            packed = await fetchBytes(`/prebuilt/${kind}`);
            checkArchive(packed, kind, entries.length);
            phases.prebuiltReadMs = performance.now() - start;
        }
        if (!packed) {
            const beforeFetch = performance.now();
            const bytes = await fetchBytes(`/source/${kind}`);
            if (bytes.byteLength !== manifest.packageBytes) throw Error("Package length changed");
            phases.sourceReadMs = performance.now() - beforeFetch;
            const beforePrepare = performance.now();
            if (count) {
                ({ product, fallback } = await parallel(kind, entries, bytes, mode, count, fault));
            } else {
                product = await serial(kind, entries, bytes, mode === "original");
            }
            packed = await product.arrayBuffer();
            checkArchive(packed, kind, entries.length);
            phases.prepareMs = performance.now() - beforePrepare;
            if (mode === "cache") {
                const before = performance.now();
                checksum = await digest(packed);
                try {
                    await transact("put", cacheKey(manifest), { checksum, product });
                } catch (error) {
                    fallback ??= String(error.message ?? error);
                }
                phases.cacheWriteMs = performance.now() - before;
            }
        }
    } finally {
        clearInterval(ticker);
    }
    const done = performance.now();
    maxTickGapMs = Math.max(maxTickGapMs, done - lastTick);
    // Verification and staging are outside the preparation interval.
    if (mode !== "cache" || cache !== "hit") checksum ??= await digest(packed);
    if (stage) {
        const response = await fetch(`/prebuilt/${kind}`, { method: "PUT", body: product });
        if (!response.ok) throw Error("Could not stage prebuilt archive");
    }
    return {
        source,
        kind,
        files: entries.length,
        mode,
        count,
        cache,
        fallback,
        checksum,
        outputBytes: packed.byteLength,
        totalMs: done - start,
        maxTickGapMs,
        ...phases,
    };
}
