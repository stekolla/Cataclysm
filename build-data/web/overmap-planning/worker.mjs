import { loadSampler } from "./sampler.mjs";

let sample;
self.onmessage = async ({ data }) => {
    try {
        if (!sample) {
            sample = await loadSampler();
            self.postMessage({ result: sample.memoryBytes() });
            return;
        }
        const result = sample(data.seed, data.x, data.y);
        self.postMessage({ result }, [result]);
    } catch (error) {
        self.postMessage({ error: String(error) });
    }
};
