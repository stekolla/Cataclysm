// Cataclysm: Fault Lines • Dusk fallback type
// Run with Node 22.2 or newer. No fonts, image libraries or other inputs required.
import { writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";

const edge = 32;
// scripts/gfx_tools/compose.py FALLBACK order. Dusk colors on a permanent ink rim.
// Lift black and dark blue off the map's dark surfaces.
const colors = [
    0x41677b, 0xe5e8d9, 0xb6ced2, 0x698895, 0xe66553, 0x6fac76, 0x5189b0, 0x75b5be, 0xbc7eab, 0xc98d5f,
    0xfc8e7e, 0x8ed598, 0x8bbbe2, 0xa6dfd9, 0xf49fba, 0xffb263,
];
const ink = 0x081922;
const masks = Array.from({ length: 256 }, () => new Uint8Array(edge * edge));
const paint = (mask, x, y, w, h, value = 1) => {
    if (x < 0 || y < 0 || x + w > edge || y + h > edge) throw Error("Out of cell");
    for (let i = y; i < y + h; i++) mask.fill(value, i * edge + x, i * edge + x + w);
};
const letters = new Map();
// Rows are 5-bit masks. Capitals and numerals follow the Dusk neighborhood lettering.
// Each glyph has its own shape so an uppercase enemy never reads as a lowercase one.
function series(start, ...glyphs) {
    for (const rows of glyphs) letters.set(start++, rows);
}
series(
    0,
    [],
    [14, 17, 27, 17, 21, 17, 14],
    [14, 31, 21, 31, 17, 31, 14],
    [0, 10, 31, 31, 14, 4, 0],
    [0, 4, 14, 31, 14, 4, 0],
    [4, 14, 4, 31, 31, 4, 14],
    [4, 14, 31, 31, 21, 4, 14],
    [0, 0, 14, 14, 14, 0, 0],
    [31, 31, 17, 17, 17, 31, 31],
    [0, 14, 17, 17, 17, 14, 0],
    [31, 17, 14, 14, 14, 17, 31],
    [7, 3, 5, 14, 17, 17, 14],
    [14, 17, 17, 14, 4, 14, 4],
    [7, 5, 4, 4, 28, 28, 8],
    [15, 9, 15, 9, 9, 27, 27],
    [4, 21, 14, 27, 14, 21, 4],
    [16, 24, 30, 31, 30, 24, 16],
    [1, 3, 15, 31, 15, 3, 1],
    [4, 14, 21, 4, 21, 14, 4],
    [10, 10, 10, 10, 10, 0, 10],
    [15, 29, 29, 13, 5, 5, 5],
    [14, 16, 12, 18, 12, 2, 28],
    [0, 0, 0, 0, 31, 31, 31],
    [4, 14, 4, 14, 4, 0, 31],
    [4, 14, 21, 4, 4, 4, 4],
    [4, 4, 4, 4, 21, 14, 4],
    [0, 4, 2, 31, 2, 4, 0],
    [0, 4, 8, 31, 8, 4, 0],
    [0, 0, 16, 16, 16, 31, 0],
    [0, 0, 10, 31, 10, 0, 0],
    [0, 4, 4, 14, 14, 31, 0],
    [0, 31, 14, 14, 4, 4, 0],
);
series(
    32,
    [],
    [4, 4, 4, 4, 4, 0, 4],
    [10, 10, 10, 0, 0, 0, 0],
    [10, 10, 31, 10, 31, 10, 10],
    [4, 15, 20, 14, 5, 30, 4],
    [24, 25, 2, 4, 8, 19, 3],
    [12, 18, 20, 8, 21, 18, 13],
    [6, 6, 4, 8, 0, 0, 0],
    [2, 4, 8, 8, 8, 4, 2],
    [8, 4, 2, 2, 2, 4, 8],
    [0, 4, 21, 14, 21, 4, 0],
    [0, 4, 4, 31, 4, 4, 0],
    [0, 0, 0, 0, 6, 6, 4, 8],
    [0, 0, 0, 31, 0, 0, 0],
    [0, 0, 0, 0, 0, 6, 6],
    [1, 1, 2, 4, 8, 16, 16],
);
series(
    48,
    [14, 17, 19, 21, 25, 17, 14],
    [4, 12, 4, 4, 4, 4, 31],
    [14, 17, 1, 2, 4, 8, 31],
    [30, 1, 1, 14, 1, 1, 30],
    [2, 6, 10, 18, 31, 2, 2],
    [31, 16, 16, 30, 1, 1, 30],
    [14, 16, 16, 30, 17, 17, 14],
    [31, 1, 2, 4, 8, 8, 8],
    [14, 17, 17, 14, 17, 17, 14],
    [14, 17, 17, 15, 1, 1, 14],
    [0, 6, 6, 0, 6, 6, 0],
    [0, 6, 6, 0, 6, 6, 4, 8],
    [2, 4, 8, 16, 8, 4, 2],
    [0, 0, 31, 0, 31, 0, 0],
    [8, 4, 2, 1, 2, 4, 8],
    [14, 17, 1, 2, 4, 0, 4],
);
series(
    64,
    [14, 17, 23, 21, 23, 16, 14],
    [14, 17, 17, 31, 17, 17, 17],
    [30, 17, 17, 30, 17, 17, 30],
    [15, 16, 16, 16, 16, 16, 15],
    [30, 17, 17, 17, 17, 17, 30],
    [31, 16, 16, 30, 16, 16, 31],
    [31, 16, 16, 30, 16, 16, 16],
    [15, 16, 16, 23, 17, 17, 14],
    [17, 17, 17, 31, 17, 17, 17],
    [31, 4, 4, 4, 4, 4, 31],
    [7, 2, 2, 2, 2, 18, 12],
    [17, 18, 20, 24, 20, 18, 17],
    [16, 16, 16, 16, 16, 16, 31],
    [17, 27, 21, 21, 17, 17, 17],
    [17, 25, 21, 21, 19, 17, 17],
    [14, 17, 17, 17, 17, 17, 14],
    [30, 17, 17, 30, 16, 16, 16],
    [14, 17, 17, 17, 21, 18, 13],
    [30, 17, 17, 30, 20, 18, 17],
    [15, 16, 16, 14, 1, 1, 30],
    [31, 4, 4, 4, 4, 4, 4],
    [17, 17, 17, 17, 17, 17, 14],
    [17, 17, 17, 17, 17, 10, 4],
    [17, 17, 17, 21, 21, 27, 17],
    [17, 17, 10, 4, 10, 17, 17],
    [17, 17, 10, 4, 4, 4, 4],
    [31, 1, 2, 4, 8, 16, 31],
    [14, 8, 8, 8, 8, 8, 14],
    [16, 16, 8, 4, 2, 1, 1],
    [14, 2, 2, 2, 2, 2, 14],
    [4, 10, 17, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 31],
);
series(
    96,
    [8, 4, 2, 0, 0, 0, 0],
    [0, 0, 14, 1, 15, 17, 15],
    [16, 16, 30, 17, 17, 17, 30],
    [0, 0, 15, 16, 16, 16, 15],
    [1, 1, 15, 17, 17, 17, 15],
    [0, 0, 14, 17, 31, 16, 14],
    [6, 9, 8, 28, 8, 8, 8],
    [0, 0, 15, 17, 17, 15, 1, 14],
    [16, 16, 30, 17, 17, 17, 17],
    [4, 0, 12, 4, 4, 4, 14],
    [2, 0, 6, 2, 2, 2, 18, 12],
    [16, 16, 18, 20, 24, 20, 18],
    [12, 4, 4, 4, 4, 4, 14],
    [0, 0, 26, 21, 21, 21, 17],
    [0, 0, 30, 17, 17, 17, 17],
    [0, 0, 14, 17, 17, 17, 14],
    [0, 0, 30, 17, 17, 30, 16, 16],
    [0, 0, 15, 17, 17, 15, 1, 1],
    [0, 0, 22, 25, 16, 16, 16],
    [0, 0, 15, 16, 14, 1, 30],
    [8, 8, 28, 8, 8, 9, 6],
    [0, 0, 17, 17, 17, 17, 15],
    [0, 0, 17, 17, 17, 10, 4],
    [0, 0, 17, 17, 21, 21, 10],
    [0, 0, 17, 10, 4, 10, 17],
    [0, 0, 17, 17, 17, 15, 1, 14],
    [0, 0, 31, 2, 4, 8, 31],
    [2, 4, 4, 8, 4, 4, 2],
    [4, 4, 4, 4, 4, 4, 4],
    [8, 4, 4, 2, 4, 4, 8],
    [0, 0, 8, 21, 2, 0, 0],
    [4, 14, 31, 17, 21, 21, 31],
);
// CP437 accents and symbols. Uppercase accents use reduced-height ascenders.
const accented = ["ÇüéâäàåçêëèïîìÄÅ", "ÉæÆôöòûùÿÖÜ¢£¥₧ƒ", "áíóúñÑªº¿⌐¬½¼¡«»"].join("");
for (const [i, c] of [...accented].entries()) {
    const [base, accent] = [...c.normalize("NFD")];
    if (!accent) continue;
    let rows = [...letters.get(base.charCodeAt(0))];
    if (accent === "\u0327") {
        rows.push(4, 8);
    } else {
        if (base === "i") rows[0] = 0;
        const mark = {
            "\u0301": [2, 4],
            "\u0300": [8, 4],
            "\u0302": [4, 10],
            "\u0308": [10],
            "\u030a": [4, 10, 4],
            "\u0303": [9, 22],
        }[accent];
        if (base === base.toUpperCase()) rows.splice(2, 1);
        else rows = rows.slice(2);
        rows = [...mark, 0, ...rows];
    }
    letters.set(128 + i, rows);
}
series(145, [0, 0, 10, 5, 15, 20, 15], [15, 20, 20, 31, 20, 20, 23]);
series(
    155,
    [4, 15, 20, 20, 20, 15, 4],
    [6, 9, 8, 30, 8, 8, 31],
    [17, 10, 4, 31, 4, 31, 4],
    [28, 18, 28, 16, 23, 18, 19],
    [6, 9, 8, 28, 8, 8, 16],
);
series(
    166,
    [14, 1, 15, 17, 15, 0, 31],
    [14, 17, 17, 17, 14, 0, 31],
    [4, 0, 4, 8, 16, 17, 14],
    [0, 0, 31, 16, 16, 0, 0],
    [0, 0, 31, 1, 1, 0, 0],
    [16, 16, 18, 4, 11, 1, 3],
    [16, 16, 18, 4, 9, 3, 1],
    [4, 0, 4, 4, 4, 4, 4],
    [0, 0, 9, 18, 9, 0, 0],
    [0, 0, 18, 9, 18, 0, 0],
);
series(
    224,
    [0, 0, 13, 18, 18, 18, 13],
    [14, 17, 17, 30, 17, 17, 30, 16],
    [31, 17, 16, 16, 16, 16, 16],
    [0, 0, 31, 10, 10, 10, 9],
    [31, 16, 8, 4, 8, 16, 31],
    [0, 0, 15, 18, 18, 18, 12],
    [0, 0, 17, 17, 17, 17, 30, 16],
    [0, 0, 31, 4, 4, 4, 3],
    [31, 4, 14, 21, 14, 4, 31],
    [14, 17, 17, 31, 17, 17, 14],
    [14, 17, 17, 17, 10, 10, 27],
    [7, 8, 4, 14, 17, 17, 14],
    [0, 0, 10, 21, 21, 10, 0],
    [0, 2, 14, 21, 14, 8, 0],
    [6, 8, 16, 30, 16, 8, 6],
    [14, 17, 17, 17, 17, 17, 17],
    [0, 31, 0, 31, 0, 31, 0],
    [4, 4, 31, 4, 4, 0, 31],
    [8, 4, 2, 4, 8, 0, 31],
    [2, 4, 8, 4, 2, 0, 31],
    [3, 4, 4, 4, 4, 4, 4],
    [4, 4, 4, 4, 4, 4, 24],
    [0, 4, 0, 31, 0, 4, 0],
    [0, 9, 22, 0, 9, 22, 0],
    [14, 17, 17, 14, 0, 0, 0],
    [0, 0, 6, 6, 0, 0, 0],
    [0, 0, 0, 4, 0, 0, 0],
    [3, 2, 2, 2, 18, 10, 6],
    [0, 14, 9, 9, 9, 0, 0],
    [14, 2, 14, 8, 14, 0, 0],
    [0, 0, 14, 14, 14, 0, 0],
    [],
);

for (const [code, rows] of letters) {
    const y0 = rows.length <= 8 ? 5 : 2;
    rows.forEach((row, y) => {
        for (let x = 0; x < 5; x++) {
            if (row & (16 >> x)) paint(masks[code], 8 + x * 3, y0 + y * 3, 3, 3);
        }
    });
}
// Use one grid for the complete block alphabet. Keep strokes centered on (15.5,15.5)
// so rotating a tile by ninety degrees preserves the seam of its neighbor.
for (let y = 0; y < 8; y++) {
    for (let x = 0; x < 8; x++) {
        let dot = (x % 2) + 2 * (y % 2);
        if (dot === 0) paint(masks[176], x * 4, y * 4, 4, 4);
        if (dot === 0 || dot === 3) paint(masks[177], x * 4, y * 4, 4, 4);
        if (dot !== 1) paint(masks[178], x * 4, y * 4, 4, 4);
    }
}
// Each line lists north, east, south and west arms. Uppercase arms use double strokes.
// load_ascii_set deliberately maps bytes 184 and 208 to left and right tees and
// byte 210 to the south-facing end. Other entries use their CP437 positions.
const lines = [
    "ns",
    "nsw",
    "nsW",
    "NSw",
    "Sw",
    "NSW",
    "NSW",
    "NS",
    "SW",
    "NW",
    "Nw",
    "nW",
    "sw",
    "ne",
    "new",
    "esw",
    "nes",
    "ew",
    "nesw",
    "nEs",
    "NeS",
    "NE",
    "ES",
    "NEW",
    "ESW",
    "NES",
    "EW",
    "NESW",
    "nEW",
    "NES",
    "EsW",
    "S",
    "Ne",
    "nE",
    "Es",
    "eS",
    "NeSw",
    "nEsW",
    "nw",
    "es",
];
for (const [i, arms] of lines.entries()) {
    const code = 179 + i;
    const mask = masks[code];
    const dirs = arms.toLowerCase();
    const xFull = /E|W/.test(arms);
    const yFull = /N|S/.test(arms);
    const left = dirs.includes("w") ? 0 : yFull ? 10 : 14;
    const right = dirs.includes("e") ? 32 : yFull ? 22 : 18;
    const top = dirs.includes("n") ? 0 : xFull ? 10 : 14;
    const bottom = dirs.includes("s") ? 32 : xFull ? 22 : 18;
    if (dirs.includes("e") || dirs.includes("w")) {
        if (xFull) {
            paint(mask, left, 10, right - left, 4);
            paint(mask, left, 18, right - left, 4);
        } else paint(mask, left, 14, right - left, 4);
    }
    if (dirs.includes("n") || dirs.includes("s")) {
        if (yFull) {
            paint(mask, 10, top, 4, bottom - top);
            paint(mask, 18, top, 4, bottom - top);
        } else paint(mask, 14, top, 4, bottom - top);
    }
    // Double corners, tees and crossings have a continuous center lane.
    if (xFull && yFull) {
        if (dirs.includes("n")) paint(mask, 14, 10, 4, 4, 0);
        if (dirs.includes("s")) paint(mask, 14, 18, 4, 4, 0);
        if (dirs.includes("e")) paint(mask, 18, 14, 4, 4, 0);
        if (dirs.includes("w")) paint(mask, 10, 14, 4, 4, 0);
    }
    if (code === 210) paint(mask, 10, 10, 12, 4);
}
paint(masks[219], 0, 0, 32, 32);
paint(masks[220], 0, 16, 32, 16);
paint(masks[221], 0, 0, 16, 32);
paint(masks[222], 16, 0, 16, 32);
paint(masks[223], 0, 0, 32, 16);

function scale(rgb, factor) {
    const adjust = (value) => Math.min(255, Math.round((value & 255) * factor));
    return (adjust(rgb >> 16) << 16) + (adjust(rgb >> 8) << 8) + adjust(rgb);
}
function sprite(code, fg) {
    const mask = masks[code];
    const pixels = new Uint32Array(edge * edge);
    const color = colors[fg];
    let top = scale(color, 1.115),
        bottom = scale(color, 0.86);
    const outline = fg === 0 ? 0x06141a : ink;
    // Add two pixels of outline. Punctuation stays readable on pale, dark and
    // patterned surfaces while leaving the underlying map visible elsewhere.
    for (let y = 0; y < edge; y++) {
        for (let x = 0; x < edge; x++) {
            if (!mask[y * edge + x]) continue;
            for (let v = Math.max(0, y - 2); v <= Math.min(edge - 1, y + 2); v++) {
                pixels.fill(
                    (outline << 8) | 255,
                    v * edge + Math.max(0, x - 2),
                    v * edge + Math.min(edge, x + 3),
                );
            }
        }
    }
    for (let i = 0; i < pixels.length; i++) {
        if (!mask[i]) continue;
        const colorAtPixel =
            code >= 176 && code <= 223 ? color : !mask[i - edge] ? top : !mask[i + edge] ? bottom : color;
        pixels[i] = (colorAtPixel << 8) | 255;
    }
    return pixels;
}

function u32(n) {
    const data = Buffer.alloc(4);
    data.writeUInt32BE(n);
    return data;
}
function chunk(name, buf) {
    const b = Buffer.concat([Buffer.from(name), buf]);
    return Buffer.concat([u32(buf.length), b, u32(crc32(b))]);
}
function png(name, w, h, pixels) {
    const body = Buffer.alloc((4 * w + 1) * h);
    for (let i = 0; i < pixels.length; i++) body.writeUInt32BE(pixels[i], 4 * i + 1 + Math.floor(i / w));
    writeFileSync(
        new URL(name, import.meta.url),
        Buffer.concat([
            Buffer.from("89504e470d0a1a0a", "hex"),
            chunk("IHDR", Buffer.concat([u32(w), u32(h), Buffer.from([8, 6, 0, 0, 0])])),
            chunk("IDAT", deflateSync(body, { level: 9 })),
            chunk("IEND", Buffer.alloc(0)),
        ]),
    );
}

const tileCount = 64;
const width = tileCount * edge;
const sheet = new Uint32Array(width * width);
const glyphs = colors.map((_, fg) => masks.map((__, code) => sprite(code, fg)));
for (const [fg, group] of glyphs.entries()) {
    for (const [code, glyph] of group.entries()) {
        const i = fg * 256 + code;
        const start = Math.floor(i / tileCount) * width * edge + (i % tileCount) * edge;
        for (let y = 0; y < edge; y++)
            sheet.set(glyph.subarray(y * edge, y * edge + edge), start + y * width);
    }
}
png("fallback.png", width, width, sheet);

// A small proof showing the type alphabet, all color sets and a connected sample.
// This is presentation-only. The runtime uses fallback.png.
const w = 1120,
    h = 576;
const proof = new Uint32Array(w * h).fill((ink << 8) | 255);
function swatch(x0, y0, fg, code, bg = ink, size = edge) {
    const glyph = glyphs[fg][code];
    for (let y = 0; y < size; y++) {
        for (let x = 0; x < size; x++) {
            const u = Math.floor(((x + 0.5) * 32) / size),
                v = Math.floor(((y + 0.5) * 32) / size);
            proof[(y0 + y) * w + x0 + x] = glyph[v * edge + u] || (bg << 8) | 255;
        }
    }
}
for (let i = 0; i < 256; i++) {
    const x = i % 16,
        y = i >> 4;
    swatch(24 + 32 * x, 32 + 32 * y, 13, i, (x + y) % 2 ? 0x193340 : 0x16313f);
}
for (let fg = 0; fg < 16; fg++) {
    for (const [n, c] of [..."Z%$?"].entries()) {
        swatch(568 + 32 * n, 32 + 32 * fg, fg, c.charCodeAt(0), 0x112833);
        swatch(696 + 32 * n, 32 + 32 * fg, fg, c.charCodeAt(0), 0xbdc1b7);
        swatch(848 + 16 * n, 32 + 32 * fg + 8, fg, c.charCodeAt(0), 0x21404a, 16);
    }
}
const demo = [
    [201, 205, 203, 205, 187],
    [186, 32, 186, 32, 186],
    [208, 205, 206, 205, 184],
    [186, 32, 186, 32, 186],
    [200, 205, 202, 205, 188],
];
for (let scale = 1; scale <= 2; scale++)
    demo.forEach((row, y) =>
        row.forEach((c, x) => {
            swatch(
                (scale === 1 ? 936 : 976) + x * (32 / scale),
                (scale === 1 ? 32 : 224) + y * (32 / scale),
                15,
                c,
                0x263d49,
                32 / scale,
            );
        }),
    );
for (const [i, c] of [..."@Zz~!?,)%$<*/x#"].entries()) {
    swatch(936 + (i % 5) * 32, 352 + Math.floor(i / 5) * 32, 8 + (i % 8), c.charCodeAt(0), 0x36505d);
    swatch(976 + (i % 5) * 16, 480 + Math.floor(i / 5) * 16, 8 + (i % 8), c.charCodeAt(0), 0x36505d, 16);
}
png("glyphs.png", w, h, proof);
