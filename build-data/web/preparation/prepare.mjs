// Standalone browser preparation kernels. Input offsets come from the Emscripten packages.
const decoder = new TextDecoder("utf-8", { fatal: true });
const encoder = new TextEncoder();

function buildDefinitionIndex(bytes, original) {
    const text = (original ? new TextDecoder("utf-8", { fatal: true }) : decoder).decode(bytes);
    const parsed = JSON.parse(text);
    const definitions = Array.isArray(parsed) ? parsed : [parsed];
    const index = definitions.map(({ type, id, abstract, "copy-from": parent }) => [
        type ?? null, id ?? null, abstract ?? null, parent ?? null,
    ]);
    return encoder.encode(JSON.stringify(index)).buffer;
}

export function makePreparer(workload, original = false) {
    if (workload === "content") {
        return bytes => buildDefinitionIndex(bytes, original);
    }
    // The integrated comparison also tests a path that avoids canvas alpha conversion.
    if (workload === "rgba") {
        return async bytes => {
            const decoder = new ImageDecoder({ data: bytes, type: "image/png", colorSpaceConversion: "none" });
            try {
                const { image } = await decoder.decode({ frameIndex: 0 });
                try {
                    if (!["RGBA", "BGRA", "RGBX", "BGRX"].includes(image.format)) {
                        throw Error("Unsupported frame layout: " + image.format);
                    }
                    const options = {};
                    const output = new Uint8Array(8 + image.allocationSize(options));
                    const header = new DataView(output.buffer);
                    header.setUint32(0, image.codedWidth, true);
                    header.setUint32(4, image.codedHeight, true);
                    const pixels = output.subarray(8);
                    await image.copyTo(pixels, options);
                    if (image.format.startsWith("B")) {
                        for (let i = 0; i < pixels.length; i += 4) {
                            const b = pixels[i];
                            pixels[i] = pixels[i + 2];
                            pixels[i + 2] = b;
                        }
                    }
                    if (image.format.endsWith("X")) {
                        for (let i = 3; i < pixels.length; i += 4) pixels[i] = 255;
                    }
                    return output.buffer;
                } finally {
                    image.close();
                }
            } finally {
                decoder.close();
            }
        };
    }
    // Reusing one context avoids setting up a canvas for every decoded atlas.
    const surface = original ? null : new OffscreenCanvas(1, 1);
    return async bytes => {
        const bitmap = await createImageBitmap(new Blob([bytes], { type: "image/png" }));
        try {
            const canvas = surface ?? new OffscreenCanvas(1, 1);
            canvas.width = bitmap.width;
            canvas.height = bitmap.height;
            const ctx = canvas.getContext("2d", { willReadFrequently: true });
            ctx.drawImage(bitmap, 0, 0);
            const rgba = ctx.getImageData(0, 0, bitmap.width, bitmap.height).data;
            const output = new Uint8Array(8 + rgba.byteLength);
            const header = new DataView(output.buffer);
            header.setUint32(0, bitmap.width, true);
            header.setUint32(4, bitmap.height, true);
            output.set(rgba, 8);
            return output.buffer;
        } finally {
            bitmap.close();
        }
    };
}

export function archive(parts) {
    const lengths = new Uint32Array(parts.length + 1);
    lengths[0] = parts.length;
    for (let i = 0; i < parts.length; i++) lengths[i + 1] = parts[i].byteLength;
    return new Blob([lengths, ...parts], { type: "application/octet-stream" });
}

export function checkArchive(buffer, workload, entryCount) {
    const view = new DataView(buffer);
    const tableBytes = 4 * (entryCount + 1);
    if (view.byteLength < tableBytes || view.getUint32(0, true) !== entryCount) {
        throw Error("Invalid archive table");
    }
    let offset = tableBytes;
    for (let i = 0; i < entryCount; i++) {
        const length = view.getUint32(4 * (i + 1), true);
        if (length === 0 || offset + length > view.byteLength) throw Error("Invalid archive entry");
        if (workload === "images") {
            if (length < 8) throw Error("Invalid image header");
            const width = view.getUint32(offset, true);
            const height = view.getUint32(offset + 4, true);
            if (width === 0 || height === 0 || 8 + width * height * 4 !== length) {
                throw Error("Invalid image dimensions");
            }
        }
        offset += length;
    }
    if (offset !== view.byteLength) throw Error("Invalid archive length");
}

export async function digest(bytes) {
    return Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256", bytes)),
        byte => byte.toString(16).padStart(2, "0")).join("");
}
