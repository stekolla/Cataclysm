import createModule from "./concurrency-serial.mjs";

const wasm = await createModule();
self.postMessage({ heap: wasm.HEAPU32.byteLength });
self.onmessage = ({ data: { kind, seed, index, input, fault, epoch } }) => {
    if (fault === "error") {
        self.postMessage({ error: "injected job failure" });
        return;
    }
    const start = performance.now();
    if (!wasm._prepare_batch(kind, 1)) throw Error("Invalid task");
    wasm.HEAPU32.set(input, wasm._input_data() >>> 2);
    const ready = performance.now();
    if (!wasm._run_batch(seed, index, false)) throw Error("Kernel failed");
    const end = performance.now();
    const offset = wasm._output_data() >>> 2;
    const output = wasm.HEAPU32.slice(offset, offset + wasm._output_words());
    self.postMessage({
        output, index, epoch, start: performance.timeOrigin + ready, end: performance.timeOrigin + end,
        compute: end - ready, copy: ready - start + performance.now() - end,
    }, [output.buffer]);
};
