import { loadSampler } from "./sampler.mjs";

const radius = 2;
const widthInOvermaps = 2 * radius + 1;
const workerCounts = [0, 1, 2, 4];
const workerTimeoutMs = 30_000;
class NoiseMismatch extends Error {}

function exampleRegion(seed) {
    const areas = [];
    for (let y = -radius; y <= radius; y++) {
        for (let x = -radius; x <= radius; x++) {
            areas.push({ seed, x, y });
        }
    }
    return areas;
}

function workerRequest(worker, request, signal) {
    return new Promise((resolve, reject) => {
        if (signal.aborted) {
            reject(signal.reason);
            return;
        }

        function finish(response, error) {
            clearTimeout(timer);
            signal.removeEventListener("abort", cancel);
            worker.onmessage = null;
            worker.onerror = null;
            worker.onmessageerror = null;
            if (error) {
                reject(error);
            } else {
                resolve(response);
            }
        }

        const timer = setTimeout(
            () => finish(null, new Error("The planning worker timed out")),
            workerTimeoutMs,
        );
        const cancel = () => finish(null, signal.reason);
        signal.addEventListener("abort", cancel, { once: true });
        worker.onmessage = ({ data }) => {
            finish(data.result, data.error ? new Error(data.error) : null);
        };
        worker.onerror = (event) => {
            event.preventDefault();
            finish(null, new Error(event.message || "The planning worker could not start"));
        };
        worker.onmessageerror = () => {
            finish(null, new Error("The planning worker returned an unreadable result"));
        };
        try {
            worker.postMessage(request);
        } catch (error) {
            finish(null, error);
        }
    });
}

async function runWorkers(workers, tasks, signal, reverse) {
    const results = new Array(tasks.length);
    let nextTask = 0;
    await Promise.all(workers.map(async (worker) => {
        while (nextTask < tasks.length) {
            const index = reverse ? tasks.length - 1 - nextTask++ : nextTask++;
            results[index] = await workerRequest(worker, tasks[index], signal);
        }
    }));
    return results;
}

function checkResults(actual, reference) {
    for (let area = 0; area < reference.length; area++) {
        const expected = new Uint32Array(reference[area]);
        const received = new Uint32Array(actual[area]);
        if (expected.length !== received.length
            || !expected.every((value, index) => value === received[index])) {
            const x = area % widthInOvermaps - radius;
            const y = Math.floor(area / widthInOvermaps) - radius;
            throw new NoiseMismatch(`The noise bytes differ in area (${x}, ${y})`);
        }
    }
}

function middle(values) {
    const sorted = [...values].sort((a, b) => a - b);
    const index = Math.floor(sorted.length / 2);
    return sorted.length % 2 ? sorted[index] : (sorted[index - 1] + sorted[index]) / 2;
}

async function measure(run) {
    const started = performance.now();
    // The timer measures when the main thread can process another task.
    const timer = new Promise((resolve) => setTimeout(() => resolve(performance.now() - started), 0));
    const results = await run();
    const elapsedMs = performance.now() - started;
    return { results, elapsedMs, mainThreadDelayMs: await timer };
}

// A test can request an invalid worker URL to exercise the same fallback as a missing worker asset.
export async function runBenchmark({ seed, repeats = 5, failWorker = false, onResult = () => {} }) {
    if (!Number.isInteger(seed) || seed < 0 || seed > 0xffffffff) {
        throw new Error("Choose an unsigned 32-bit seed");
    }
    if (!Number.isInteger(repeats) || repeats < 1 || repeats > 20) {
        throw new Error("Choose between 1 and 20 repetitions");
    }

    const tasks = exampleRegion(seed);
    const mainStart = performance.now();
    const sample = await loadSampler();
    const mainStartupMs = performance.now() - mainStart;
    const runMain = () => tasks.map(({ seed, x, y }) => sample(seed, x, y));
    let reference = null;
    const measurements = [];

    for (const count of workerCounts) {
        const workers = [];
        let fallback;
        let startupMs = mainStartupMs;
        let workerHeapBytes = 0;
        let samples = [];
        const once = async (run) => {
            const result = await measure(run);
            if (reference !== null) {
                checkResults(result.results, reference);
            } else {
                reference = result.results;
            }
            samples.push({ elapsedMs: result.elapsedMs, mainThreadDelayMs: result.mainThreadDelayMs });
        };

        if (count) {
            const started = performance.now();
            const controller = new AbortController();
            try {
                const url = new URL(failWorker ? "./missing-worker.mjs" : "./worker.mjs", import.meta.url);
                for (let i = 0; i < count; i++) {
                    workers.push(new Worker(url, { type: "module" }));
                }
                const heaps = await Promise.all(
                    workers.map((worker) => workerRequest(worker, {}, controller.signal)),
                );
                workerHeapBytes = heaps.reduce((sum, bytes) => sum + bytes, 0);
                startupMs = performance.now() - started;
                for (let i = 0; i < repeats; i++) {
                    await once(() => runWorkers(workers, tasks, controller.signal, i % 2 === 0));
                }
            } catch (error) {
                if (error instanceof NoiseMismatch) {
                    throw error;
                }
                fallback = String(error);
                startupMs = performance.now() - started;
                samples = [];
            } finally {
                controller.abort();
                for (const worker of workers) {
                    worker.terminate();
                }
            }
        }

        if (!count || fallback) {
            for (let i = 0; i < repeats; i++) {
                await once(runMain);
            }
        }
        const measurement = {
            requestedWorkers: count,
            workers: fallback ? 0 : count,
            startupMs,
            workerHeapBytes,
            mainHeapBytes: sample.memoryBytes(),
            medianElapsedMs: middle(samples.map((sample) => sample.elapsedMs)),
            medianMainThreadDelayMs: middle(samples.map((sample) => sample.mainThreadDelayMs)),
            samples,
            fallback,
        };
        measurements.push(measurement);
        onResult(measurement);
    }

    return {
        seed,
        areas: tasks.length,
        bytesPerRun: reference.reduce((sum, result) => sum + result.byteLength, 0),
        logicalProcessors: navigator.hardwareConcurrency,
        matchingBytes: true,
        measurements,
    };
}
