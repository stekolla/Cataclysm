import createNoiseKernel from "./noise-kernel.mjs";

export async function loadSampler() {
    const kernel = await createNoiseKernel();
    const count = kernel._cataclysm_overmap_noise_sample_count();
    const sample = (seed, x, y) => {
        const index = kernel._cataclysm_sample_overmap_noise(seed, x, y) / Float32Array.BYTES_PER_ELEMENT;
        // Every result is independently owned so it can be transferred to the page.
        return kernel.HEAPF32.slice(index, index + count).buffer;
    };
    sample.memoryBytes = () => kernel.HEAPF32.buffer.byteLength;
    return sample;
}
