// Run each configuration in a fresh page. No input or output crosses runs.
const now = () => performance.now();
const names = ["terrain", "scent", "visibility", "compression"];

function response(worker) {
    return new Promise((resolve, reject) => {
        const timeout = setTimeout(() => reject(Error("Worker stalled")), 30000);
        worker.onmessage = ({ data }) => {
            clearTimeout(timeout);
            if (data.error) reject(Error(data.error));
            else resolve(data);
        };
        worker.onerror = (event) => {
            clearTimeout(timeout);
            reject(Error(event.message || "Worker startup failed"));
        };
    });
}

// Packed, deterministic stand-ins for game-owned arrays. Keep generation outside
// the timer, but include making immutable snapshots and committing all results.
function fixture(kind, size, seed, live) {
    if (live && kind === 1) return Uint32Array.from(live.scent);
    if (live && kind === 2) return Uint32Array.from(live.visibility);
    if (live && kind === 3) {
        const data = Uint8Array.from(atob(live.save), c => c.charCodeAt(0));
        const bytes = new Uint8Array(size * 4);
        if (!data.length) throw Error("Empty capture");
        for (let i = 0; i < bytes.length; ++i) bytes[i] = data[i % data.length];
        return new Uint32Array(bytes.buffer);
    }
    const grid = new Uint32Array(size);
    let state = seed;
    for (let i = 0; i < size; ++i) {
        state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
        grid[i] = kind === 3 ? (i % 31 ? (i >>> 6) % 13 : state) : state;
    }
    return grid;
}

async function digest(words) {
    const bytes = await crypto.subtle.digest("SHA-256", words);
    return Array.from(new Uint8Array(bytes), (b) => b.toString(16).padStart(2, "0")).join("");
}

async function dispatch(workers, kind, seed, reverse, sources, destination, inject) {
    let next = 0;
    let epoch = 1;
    let suspended = 0;
    let copy = 0;
    let compute = 0;
    let apply = 0;
    const intervals = [];
    await Promise.all(workers.map(async (worker) => {
        while (next < sources.length) {
            const index = reverse ? sources.length - 1 - next++ : next++;
            const start = now();
            const input = sources[index].slice();
            copy += now() - start;
            const pending = response(worker);
            const sent = now();
            worker.postMessage({ kind, seed, index, input, epoch, fault: inject }, [input.buffer]);
            // Simulate changing worlds with a request already in flight.
            if (inject === "stale") ++epoch;
            const result = await pending;
            const received = now();
            if (result.epoch !== epoch) throw Error("Discarded stale worker output");
            if (result.index !== index) throw Error("Unexpected worker result");
            intervals.push([result.start, 1], [result.end, -1]);
            suspended += received - sent - result.compute - result.copy;
            compute += result.compute;
            copy += result.copy;
            destination.set(result.output, index * result.output.length);
            apply += now() - received;
        }
    }));
    let running = 0;
    let peak = 0;
    for (const [, delta] of intervals.sort(([a, x], [b, y]) => a - b || x - y)) {
        running += delta;
        peak = Math.max(peak, running);
    }
    // Task times overlap. They are diagnostic sums, never added to wall time.
    return { peak, workerComputeSumMs: compute, messagingSumMs: suspended, copySumMs: copy, applyMs: apply };
}

function batch(wasm, sources, destination, seed, reverse) {
    const start = now();
    let offset = wasm._input_data() >>> 2;
    for (const source of sources) {
        wasm.HEAPU32.set(source, offset);
        offset += source.length;
    }
    const ready = now();
    if (!wasm._run_batch(seed, 0, reverse)) throw Error("Batch failed");
    const end = now();
    const output = wasm._output_data() >>> 2;
    destination.set(wasm.HEAPU32.subarray(output, output + destination.length));
    return { peak: wasm._concurrent_jobs(), copySumMs: ready - start,
        computeAndJoinMs: end - ready, applyMs: now() - end };
}

export async function compare({ mode, count, jobs, repeats, seed, inject, live }) {
    const pool = mode === "pool";
    const workers = [];
    const started = now();
    try {
        const factory = (await import(pool ? "./concurrency-pool.mjs" : "./concurrency-serial.mjs")).default;
        const wasm = await factory({ workerCount: count });
        if (wasm._initialize_pool(pool ? count : 0) !== (pool ? count : 0)) throw Error("Pool mismatch");
        let workerBytes = 0;
        if (mode === "workers") {
            const heaps = await Promise.all(Array.from({ length: count }, async () => {
                const worker = new Worker("./worker.mjs", { type: "module" });
                workers.push(worker);
                return (await response(worker)).heap;
            }));
            workerBytes = heaps.reduce((sum, heap) => sum + heap, 0);
        }
        const startupMs = now() - started;
        const samples = [];
        for (let kind = 0; kind < names.length; ++kind) {
            if (!wasm._prepare_batch(kind, workers.length ? 1 : jobs)) throw Error("Invalid batch");
            const sources = Array.from({ length: jobs }, (_, i) => fixture(kind, wasm._input_words(), seed + i, live));
            if (sources.some(s => s.length !== wasm._input_words())) throw Error("Invalid snapshot");
            const output = new Uint32Array(jobs * wasm._output_words());
            for (let run = 0; run < repeats; ++run) {
                output.fill(0xdeadbeef);
                const start = now();
                const eventLoop = new Promise((resolve) => setTimeout(() => resolve(now() - start), 0));
                const reverse = run % 2 === 1;
                const metrics = workers.length
                    ? await dispatch(workers, kind, seed, reverse, sources, output, inject)
                    : batch(wasm, sources, output, seed, reverse);
                const elapsedMs = now() - start;
                samples.push({ workload: names[kind], run, reverse, elapsedMs, timerDelayMs: await eventLoop,
                    ...metrics, output: await digest(output), heapBytes: wasm.HEAPU32.byteLength + workerBytes });
            }
        }
        return { mode, count, jobs, seed, startupMs, samples, isolated: crossOriginIsolated,
            processors: navigator.hardwareConcurrency };
    } finally {
        workers.forEach((w) => w.terminate());
    }
}
