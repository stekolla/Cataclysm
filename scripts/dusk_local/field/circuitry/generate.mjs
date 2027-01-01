// Cataclysm: Fault Lines • Dusk robot module and chassis pickups, 32px. Run from the checkout root.
// Node 22.2+ uses only built-in modules. Open edges leave room for in-game stack marks.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out, { recursive: true });
let grid;
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
function r(x, y, w, h, c) {
    x = Math.round(x);
    y = Math.round(y);
    const a = Math.max(x, 0),
        b = Math.min(grid[0].length, x + Math.round(w));
    if (b <= a) return;
    for (let k = Math.max(0, y); k < Math.min(y + Math.round(h), grid.length); k++) {
        if (c.length === 7) grid[k].fill(c, a, b);
        else for (let j = a; j < b; j++) grid[k][j] = blend(grid[k][j], c);
    }
}
function blend(bg, fg) {
    if (!fg) return bg;
    if (!bg || fg.length === 7) return fg;
    const a = parseInt(fg.slice(7), 16) / 255,
        b = (bg.length === 7 ? 1 : parseInt(bg.slice(7), 16) / 255) * (1 - a);
    const color =
        "#" +
        [1, 3, 5]
            .map((i) =>
                Math.round(
                    (parseInt(fg.slice(i, i + 2), 16) * a + parseInt(bg.slice(i, i + 2), 16) * b) / (a + b),
                )
                    .toString(16)
                    .padStart(2, "0"),
            )
            .join("");
    return a + b < 1
        ? color +
              Math.round((a + b) * 255)
                  .toString(16)
                  .padStart(2, "0")
        : color;
}
const ink = "#081922",
    deep = "#122d3b",
    slate = "#41677b",
    teal = "#75b5be",
    blue = "#a6dfd9",
    cold = "#d6eae3",
    bone = "#fff1cc",
    silver = "#b6d0ca",
    rust = "#ae553c",
    amber = "#f79c51",
    gold = "#ffcf78",
    red = "#ff7960",
    pine = "#658468",
    moss = "#a8b47c",
    lichen = "#d4d79d";

function dash(x, y, w, c) {
    r(x, y, w, 1, c);
}
function line(x, y, X, Y, c, t = 1) {
    let count = Math.max(1, Math.abs(X - x), Math.abs(Y - y));
    for (let i = 0; i <= count; i++) r(x + ((X - x) * i) / count, y + ((Y - y) * i) / count, t, t, c);
}
function trail(c, ...xy) {
    for (let j = 2; j < xy.length; j += 2) line(xy[j - 2], xy[j - 1], xy[j], xy[j + 1], c);
}
function poly(c, ...p) {
    const yy = p.filter((v, i) => i % 2);
    for (let y = Math.min(...yy); y < Math.max(...yy); y++) {
        const xs = [];
        for (let i = 0; i < p.length; i += 2) {
            const j = (i + 2) % p.length;
            if (p[i + 1] > y !== p[j + 1] > y)
                xs.push(Math.round(p[i] + ((p[j] - p[i]) * (y - p[i + 1])) / (p[j + 1] - p[i + 1])));
        }
        xs.sort((a, b) => a - b);
        for (let i = 0; i + 1 < xs.length; i += 2) dash(xs[i], y, xs[i + 1] - xs[i], c);
    }
}
function oval(x, y, rx, ry, c) {
    for (let a = -ry; a <= ry; a++) {
        let n = Math.round(rx * Math.sqrt(1 - (a * a) / (ry + 0.35) ** 2));
        dash(x - n, a + y, n * 2 + 1, c);
    }
}

function uint(n) {
    const bytes = Buffer.alloc(4);
    bytes.writeUInt32BE(n);
    return bytes;
}
function chunk(type, data) {
    const payload = Buffer.concat([Buffer.from(type), data]);
    return Buffer.concat([uint(data.length), payload, uint(crc32(payload))]);
}
function png(path, grid, scale = 1) {
    const width = grid[0].length * scale,
        height = grid.length * scale;
    const header = Buffer.concat([uint(width), uint(height), Buffer.from([8, 6, 0, 0, 0])]);
    const data = Buffer.alloc(height * (width * 4 + 1));
    for (let y = 0; y < height; y++) {
        let p = y * (width * 4 + 1) + 1;
        for (let x = 0; x < width; x++, p += 4) {
            const color = grid[Math.floor(y / scale)][Math.floor(x / scale)];
            if (color)
                data.writeUInt32BE(
                    parseInt(color.length === 7 ? color.slice(1) + "ff" : color.slice(1), 16),
                    p,
                );
        }
    }
    writeFileSync(
        path,
        Buffer.concat([
            Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
            chunk("IHDR", header),
            chunk("IDAT", deflateSync(data)),
            chunk("IEND", Buffer.alloc(0)),
        ]),
    );
}
function tile(x, y, w, h, col) {
    r(x, y, w, h, ink);
    r(x + 1, y + 1, w - 2, h - 2, col);
}
function panel(x, y, w, h, face, high, side) {
    tile(x, y, w, h, face);
    dash(x + 1, y + 1, w - 2, high);
    r(x + 1, y + 2, 1, h - 4, high);
    r(x + 2, y + h - 4, w - 3, 3, side);
    r(x + w - 3, y + 2, 2, h - 4, side);
}
const tiles = [],
    images = [],
    compiled = new Map();
const stem = "circuitry";
const registered = new Set();
function part(id, draw) {
    if (registered.has(id)) throw Error("Duplicate pickup " + id);
    registered.add(id);
    grid = blank(32, 32);
    oval(16, 25, 10, 2, "#08192272");
    draw();
    const fg = stem + "_" + id;
    const content = JSON.stringify(grid);
    if (compiled.has(content)) throw Error(id + " duplicates " + compiled.get(content));
    compiled.set(content, fg);
    images.push(grid);
    png(new URL(fg + ".png", out), grid);
    tiles.push({ id, fg, rotates: false });
}
function finish(columns = 10) {
    writeFileSync(new URL("entries.json", out), JSON.stringify(tiles, null, 2) + "\n");
    const proof = blank(columns * 32, Math.ceil(images.length / columns) * 32, deep);
    for (const [n, art] of images.entries())
        for (let y = 0; y < 32; y++)
            for (let x = 0; x < 32; x++) {
                const backdrop = (n + Math.floor(n / columns)) % 2 ? "#345262" : "#5b6969";
                proof[Math.floor(n / columns) * 32 + y][(n % columns) * 32 + x] = blend(backdrop, art[y][x]);
            }
    png(new URL("../sample.png", out), proof, 3);
    console.log(stem, images.length, "unique sprites with", tiles.length, "keys");
}
// Common steel and painted surfaces. Brass and copper provide small warm accents.
const wood = "#ab6943",
    steel = "#72969c",
    iron = "#2f4d60",
    cherry = "#c34f42",
    plum = "#985670",
    tread = "#213d4f",
    copper = "#c47a50",
    mint = "#89c695",
    ice = "#79b7d1",
    honey = "#e7ad6d",
    pineDark = "#354c46";
function batch(items, draw) {
    for (const [name, ...args] of items) part(name, () => draw(...args));
}
function dot(x, y, c) {
    r(x, y, 1, 1, c);
}
function studs(c, ...p) {
    for (let k = 0; k < p.length; k += 2) dot(p[k], p[k + 1], c);
}
function rod(x, y, u, v, c, w = 1, shine) {
    line(x - 1, y - 1, u - 1, v - 1, ink, w + 2);
    line(x, y, u, v, c, w);
    if (shine) line(x, y, u, v, shine);
}
function ring(x, y, rx, ry, c, h) {
    oval(x, y, rx + 1, ry + 1, ink);
    oval(x, y, rx, ry, c);
    if (h) {
        let span = Math.max(1, Math.round(rx / 2));
        dash(x - span, y - ry, span * 2, h);
    }
}
function hollow(x, y, w, h, c, edge) {
    const old = grid.map((row) => row.slice());
    panel(x, y, w, h, c, edge, c);
    for (let j = y + 3; j < y + h - 3; j++) for (let i = x + 3; i < x + w - 3; i++) grid[j][i] = old[j][i];
}
function rails(x, y, w, h, c, shine, s) {
    tile(x, y, w, h, c);
    dash(x + 1, y + 1, w - 2, shine);
    r(x + 1, y + 1, 1, h - 2, shine);
    r(x + w - 2, y + 2, 1, h - 3, s);
    dash(x + 2, y + h - 2, w - 3, s);
}
function arc(x, y, rx, ry, from, to, c = steel, w = 1) {
    for (let i = from; i <= to; i += 2) {
        const a = (i * Math.PI) / 180;
        r(x + Math.cos(a) * rx, y + Math.sin(a) * ry, w, w, c);
    }
}
function radial(x, y, rx, ry, step, draw, phase = 0) {
    for (let j = 0; j < step; j++) {
        const a = (j / step + phase) * Math.PI * 2;
        draw(Math.round(x + Math.cos(a) * rx), Math.round(y + Math.sin(a) * ry), j, a);
    }
}
function vent(x, y, n, c = ink, w = 2, h = 3, step = 3) {
    for (let j = 0; j < n; j++) r(x + j * step, y, w, h, c);
}
const whiteCase = "#91adb1",
    violet = "#ad70ae",
    olive = "#839353";
function hub(x, y, a, c = slate, h = silver) {
    ring(x, y, a, a, c, h);
    if (a > 2) oval(x, y, a - 1, a - 1, deep);
    dash(x - 1, y, 2, steel);
    dot(x, y - 1, h);
}
function pad(x, y, n) {
    tile(x, y, n * 2 + 1, 5, iron);
    vent(x + 1, y + 1, n, honey, 1, 3, 2);
    vent(x + 1, y + 1, n, gold, 1, 1, 2);
}
function lens(x, y, n, c = teal, h = blue) {
    ring(x, y, n + 1, n + 1, steel, silver);
    ring(x, y, n - 1, n - 1, c, h);
    oval(x, y, Math.max(n - 2, 1), Math.max(n - 2, 1), deep);
    dash(x - 1, y - 1, 2, h);
}
// Fine metal trace paths with plated contact pads. No UI symbols or labels.
function trace(x, y, c, ...xy) {
    trail(c, x, y, ...xy);
    dot(x, y, silver);
    dot(xy.at(-2), xy.at(-1), silver);
}

// Control modules. Shared connector pitch, distinct housings and components.
part("sensor_module", () => {
    rod(10, 15, 8, 5, slate, 1, silver);
    rod(21, 12, 23, 6, iron, 1, blue);
    pad(10, 21, 6);
    rails(5, 11, 22, 12, slate, teal, deep);
    rails(4, 10, 24, 9, iron, steel, deep);
    lens(10, 14, 4, teal, blue);
    lens(21, 14, 4, teal, blue);
    r(14, 12, 4, 4, iron);
    dash(11, 20, 10, steel);
    dot(22, 20, honey);
    dash(8, 12, 2, cold);
    dash(19, 12, 2, cold);
});
part("targeting_module", () => {
    pad(10, 21, 6);
    rails(7, 7, 18, 16, iron, steel, deep);
    tile(18, 10, 9, 9, slate);
    dash(20, 12, 5, silver);
    r(21, 14, 4, 3, cherry);
    dash(22, 14, 2, red);
    lens(12, 14, 6, cherry, red);
    arc(12, 14, 4, 4, 24, 135, red);
    dash(10, 12, 3, honey);
    dot(10, 13, bone);
    dash(9, 19, 6, steel);
    r(12, 8, 2, 3, silver);
    r(6, 14, 3, 2, silver);
});
part("identification_module", () => {
    pad(8, 21, 5);
    panel(7, 6, 18, 17, teal, blue, slate);
    tile(9, 8, 9, 12, slate);
    lens(13, 13, 3, steel, cold);
    tile(18, 8, 6, 12, iron);
    for (let y of [10, 13, 16]) dash(19, y, 4, teal);
    dash(12, 20, 7, silver);
});
part("pathfinding_module", () => {
    pad(9, 21, 7);
    rails(5, 8, 22, 15, pine, moss, pineDark);
    trace(8, 16, mint, 11, 16, 13, 18, 18, 18, 20, 16, 24, 16);
    trace(7, 19, mint, 10, 19, 12, 21, 20, 21);
    tile(8, 10, 8, 7, iron);
    r(9, 11, 5, 3, deep);
    dash(9, 14, 4, steel);
    ring(20, 12, 4, 4, iron, teal);
    line(18, 14, 22, 10, silver);
    dash(21, 10, 2, amber);
});
part("memory_module", () => {
    rails(7, 7, 20, 12, iron, silver, deep);
    vent(9, 10, 4, teal, 3, 6, 4);
    pad(6, 20, 8);
    rails(4, 12, 22, 11, teal, blue, slate);
    for (let x = 6; x <= 20; x += 5) {
        tile(x, 14, 4, 7, deep);
        dash(x + 1, 15, 2, steel);
        dash(x + 1, 19, 2, iron);
    }
});
part("self_monitoring_module", () => {
    trail(ink, 20, 19, 24, 19, 27, 16, 27, 11);
    trail(teal, 20, 20, 25, 20, 28, 16, 28, 11);
    pad(9, 22, 6);
    rails(6, 9, 17, 15, slate, steel, deep);
    tile(7, 11, 15, 10, deep);
    trail(mint, 9, 16, 11, 16, 12, 14, 14, 18, 15, 12, 17, 16, 19, 16);
    ring(25, 10, 3, 3, silver, cold);
    oval(25, 10, 1, 1, teal);
});
batch(
    [
        ["ai_module_basic", 2, steel, teal],
        ["ai_module", 0, teal, blue],
        ["ai_module_advanced", 0, violet, blue],
    ],
    (p, c, h) => {
        const x = 7 + p,
            w = 18 - 2 * p;
        for (let j = x + 2; j < 23 - p; j += 3) {
            r(j, x - 2, 2, w + 4, ink);
            r(j, x - 1, 1, w + 2, honey);
            r(x - 2, j, w + 4, 2, ink);
            r(x - 1, j, w + 2, 1, gold);
        }
        rails(x, x, w, w, iron, c, deep);
        if (c === violet) {
            for (let x of [6, 21]) for (let y of [6, 21]) tile(x, y, 5, 5, teal);
            ring(15, 15, 6, 6, c, h);
            ring(15, 15, 4, 4, deep);
            oval(15, 15, 2, 2, blue);
        } else {
            tile(x + 3, x + 3, w - 6, w - 6, slate);
            if (!p) {
                poly(deep, 15, 10, 22, 15, 16, 22, 10, 16);
                poly(c, 15, 10, 21, 15, 15, 20, 10, 15);
                poly(h, 15, 10, 20, 15, 16, 15, 11, 15);
                dot(15, 15, cold);
            } else {
                r(13, 13, 6, 5, c);
                dash(13, 13, 6, h);
                r(15, 15, 2, 2, iron);
            }
        }
    },
);
part("gun_module", () => {
    rails(6, 9, 20, 14, slate, teal, deep);
    pad(10, 22, 6);
    tile(5, 10, 13, 9, iron);
    vent(7, 12, 3, steel, 2, 5);
    rod(16, 12, 25, 12, steel, 3, silver);
    tile(21, 9, 6, 9, slate);
    dash(22, 11, 4, red);
    dash(22, 14, 4, deep);
    dash(9, 20, 12, iron);
    dot(12, 20, gold);
});
part("burnt_out_bionic", () => {
    // Cracked implant plate and frayed copper wires. No spark or active glow.
    trail(ink, 8, 9, 3, 12, 4, 18, 7, 21);
    trail(copper, 8, 10, 4, 12, 5, 18, 7, 20);
    trail(iron, 20, 18, 24, 22, 28, 19);
    trail(steel, 20, 17, 25, 21, 28, 18);
    rod(7, 21, 9, 16, steel, 2, silver);
    poly(ink, 6, 9, 12, 5, 23, 8, 26, 16, 19, 24, 10, 23, 6, 19);
    poly(slate, 7, 9, 12, 6, 22, 9, 25, 16, 18, 23, 11, 22, 7, 18);
    poly(steel, 7, 10, 12, 6, 20, 8, 19, 12, 10, 17);
    ring(15, 14, 6, 6, iron, steel);
    poly(ink, 9, 13, 12, 10, 19, 11, 21, 15, 18, 20, 12, 18);
    trail(copper, 11, 13, 13, 12, 15, 14, 17, 13, 19, 15);
    trail(ink, 22, 8, 18, 11, 20, 11, 16, 16, 18, 18, 16, 21);
    studs(silver, 8, 12, 11, 8, 23, 15, 12, 20);
    r(10, 18, 2, 3, slate);
    line(12, 21, 11, 25, steel, 2);
    line(16, 22, 15, 26, teal, 2);
    dash(15, 26, 2, copper);
    trail(cherry, 20, 8, 23, 5, 27, 6);
    dot(28, 6, honey);
});
// Mobility kits. These stay visibly disassembled.
part("quad_rotors", () => {
    for (const [x, y, d] of [
        [9, 10, 1],
        [22, 10, -1],
        [9, 21, -1],
        [22, 21, 1],
    ]) {
        rod(x, y, x, y + 3, iron, 2, steel);
        rod(x - 5, y + 3 * d, x + 3, y - 3 * d, slate, 2, teal);
        line(x - 5, y + 3 * d, x - 3, y + 2 * d, silver);
        line(x + 2, y - 2 * d, x + 4, y - 3 * d, silver);
        hub(x, y, 2, iron, cold);
        dash(x - 5, y + 3 * d, 2, amber);
    }
});
part("omni_wheel", () => {
    for (const [x, y] of [
        [20, 13],
        [11, 19],
    ]) {
        ring(x, y, 8, 8, iron, steel);
        radial(x, y, 7, 7, 8, (u, v, j, a) => {
            const dx = Math.round(Math.sin(a) * 1.3),
                dy = Math.round(-Math.cos(a) * 1.3);
            rod(u - dx - 1, v - dy - 1, u + dx - 1, v + dy - 1, slate, 2, teal);
        });
        hub(x, y, 4, silver, blue);
    }
});
part("tank_tread", () => {
    for (const [x, y] of [
        [7, 6],
        [3, 14],
    ]) {
        rails(x, y, 22, 12, slate, steel, deep);
        tile(x + 2, y + 2, 18, 8, tread);
        for (let i = 0; i < 5; i++) for (let dy of [0, 10]) r(x + 1 + i * 4, y + dy, 2, 2, iron);
        for (let i = 0; i < 3; i++) hub(x + 5 + i * 6, y + 5, 2, steel, silver);
    }
});
batch(
    [
        ["spidery_legs_small", 3, steel, teal],
        ["spidery_legs_big", 0, slate, silver],
    ],
    (a, c, h) => {
        for (const [x, d] of [
            [14, -1],
            [17, 1],
        ]) {
            for (let j = 0; j < 3; j++) {
                let y = a ? 9 + j * 4 : 8 + j * 5,
                    u = x + d * (8 - j - a);
                rod(x, y + 3, u, y, c, a ? 1 : 2, h);
                rod(u, y, u + d * 3, y + 5, c, 1, h);
                hub(u, y, a ? 1 : 2, c, h);
            }
        }
    },
);
part("reverse_jointed_legs", () => {
    for (let x of [6, 18]) {
        rod(x, 7, x + 6, 14, slate, 4, steel);
        rod(x + 6, 14, x, 22, iron, 3, silver);
        hub(x + 1, 8, 3, steel, teal);
        hub(x + 7, 15, 3, slate, teal);
        rails(x - 2, 22, 11, 5, slate, steel, deep);
        dash(x + 4, 14, 4, amber);
    }
});
part("android_legs", () => {
    for (let x of [8, 19]) {
        rod(x, 7, x - 1, 23, iron, 3, steel);
        rails(x - 1, 6, 6, 9, steel, silver, iron);
        hub(x + 1, 15, 3, slate, cold);
        rails(x - 2, 17, 6, 8, steel, silver, iron);
        tile(x - 4, 23, 9, 5, slate);
        dash(x - 2, 24, 5, teal);
    }
});
part("android_arms", () => {
    for (let [x, d] of [
        [10, -1],
        [20, 1],
    ]) {
        rod(x, 9, x + d * 3, 15, steel, 3, silver);
        rod(x + d * 3, 15, x - d, 20, slate, 2, teal);
        hub(x, 8, 4, steel, silver);
        hub(x + 3 * d, 16, 2, iron, teal);
        tile(x - 2, 19, 6, 5, steel);
        for (let j = 0; j < 3; j++) r(x - 2 + j * 2, 23, 1, 3, teal);
    }
});

// Bare frames show open sockets and spars, with no integrated lens or barrels.
function socket(x, y, a, c, h = steel) {
    ring(x, y, a, a, c, h);
    oval(x, y, a - 2, a - 2, deep);
    dash(x - 1, y + a - 2, 3, iron);
}
part("turret_chassis", () => {
    ring(15, 20, 11, 5, iron, steel);
    ring(15, 17, 11, 5, steel, silver);
    oval(15, 17, 8, 3, deep);
    for (const x of [6, 20]) {
        rails(x, 10, 5, 11, slate, teal, deep);
        socket(x + 2, 11, 4, iron, silver);
    }
    studs(silver, 13, 21, 17, 21);
});
part("copbot_chassis", () => {
    hollow(5, 8, 22, 16, iron, steel);
    for (let x of [5, 21]) {
        rails(x, 7, 6, 19, pine, moss, pineDark);
        for (let y of [11, 15, 19]) dash(x + 1, y, 3, iron);
        studs(steel, x + 3, 9, x + 3, 22);
    }
    rod(10, 13, 20, 13, slate, 2, silver);
    rod(10, 18, 20, 18, slate, 2, steel);
});
part("policebot_chassis", () => {
    poly(ink, 5, 10, 10, 5, 22, 5, 27, 10, 23, 23, 16, 27, 9, 23);
    poly(slate, 6, 10, 11, 6, 21, 6, 26, 10, 22, 22, 16, 26, 10, 22);
    dash(10, 7, 12, teal);
    tile(9, 10, 14, 11, deep);
    for (const [x, y] of [
        [8, 11],
        [23, 11],
        [15, 22],
    ])
        socket(x, y, 3, steel, silver);
    dash(13, 15, 6, slate);
});
part("android_chassis", () => {
    rod(14, 5, 14, 23, iron, 4, steel);
    for (let j = 0; j < 3; j++) rod(8 + j * 2, 11 + 3 * j, 22 - j * 2, 11 + 3 * j, steel, 1, silver);
    rails(6, 6, 20, 6, slate, steel, iron);
    for (let x of [7, 24]) socket(x, 9, 3, steel, silver);
    rails(9, 20, 14, 6, steel, silver, iron);
    for (let x of [10, 21]) socket(x, 23, 3, slate, silver);
});
part("tankbot_chassis", () => {
    rails(3, 9, 26, 16, iron, steel, deep);
    poly(ink, 6, 10, 10, 5, 22, 5, 26, 9, 25, 22, 9, 22);
    poly(pine, 7, 11, 11, 6, 21, 6, 25, 10, 24, 21, 9, 21);
    ring(15, 13, 7, 6, pineDark, moss);
    oval(15, 13, 5, 4, deep);
    dash(12, 10, 6, iron);
    for (let x of [4, 23]) {
        tile(x, 14, 5, 10, iron);
        dash(x + 1, 16, 3, steel);
        dash(x + 1, 20, 3, steel);
    }
    dash(10, 21, 11, moss);
});
part("tripod_chassis", () => {
    for (let [x, y] of [
        [15, 8],
        [8, 21],
        [23, 21],
    ])
        rod(14, 15, x - 1, y - 1, slate, 4, teal);
    socket(15, 16, 6, iron, steel);
    for (let [x, y] of [
        [15, 8],
        [8, 21],
        [23, 21],
    ])
        socket(x, y, 4, steel, silver);
});
part("chickenbot_chassis", () => {
    hollow(8, 7, 16, 17, pineDark, moss);
    for (let x of [6, 20]) {
        rails(x, 8, 6, 14, pine, moss, iron);
        socket(x + 2, 20, 5, pineDark, steel);
        dash(x + 1, 11, 4, steel);
    }
    tile(12, 6, 8, 6, steel);
    dash(13, 8, 6, iron);
});
// Disabled machines. Low posture, interrupted outlines, exposed conductors and
// damaged shells keep them separate from live creatures and reusable chassis.
function split(x, y, h = steel) {
    trail(ink, x, y, x + 1, y + 2, x - 2, y + 4, x + 1, y + 4, x, y + 7);
    dot(x - 1, y + 1, h);
    dash(x - 2, y + 5, 2, h);
}
function fray(x, y, d = 1) {
    trail(ink, x, y, x + d * 2, y - 2, x + d * 5, y - 2, x + d * 6, y - 4);
    trail(copper, x, y + 1, x + 2 * d, y - 1, x + 5 * d, y - 1, x + 6 * d, y - 3);
    dot(x + 6 * d, y - 4, honey);
    trail(steel, x, y + 1, x + 2 * d, y + 3, x + 5 * d, y + 2);
}
part("broken_eyebot", () => {
    for (const [x, y] of [
        [8, 10],
        [23, 12],
        [7, 20],
        [24, 21],
    ]) {
        rod(15, 16, x, y, iron, 2, steel);
        if (x === 23) {
            fray(20, 11);
            continue;
        }
        rod(x - 4, y, x + 3, y - 2, tread, 1, steel);
        hub(x, y, 1, steel, slate);
    }
    ring(15, 17, 8, 7, steel, silver);
    lens(14, 18, 5, slate, teal);
    split(17, 11, teal);
    dash(13, 22, 3, iron);
});
batch(
    [
        ["broken_skitterbot", 0, slate, teal],
        ["broken_science_bot", 1, silver, cold],
        ["broken_tripod", 2, pine, moss],
    ],
    (size, c, h) => {
        for (const [x, y, u, v] of [
            [11, 15, 5, 10],
            [9, 17, 4, 18],
            [11, 20, 6, 24],
            [18, 20, 25, 23],
            [21, 16, 27, 18],
            [18, 13, 25, 10],
        ]) {
            rod(x, y, u, v, iron, size === 2 ? 2 : 1, steel);
            hub(u, v, 1, slate, steel);
            if (u === 25 && v === 10) fray(22, 10);
            if (y === 17) line(u, v, u + 1, v - 5, teal);
        }
        ring(15, 17, 6 + size, 5 + size, c, h);
        oval(13, 15, 4 + size, 3 + size, c);
        if (size === 1) {
            for (let y of [13, 16, 19]) vent(11, y, 4, iron, 1, 1, 3);
        } else if (size === 2) {
            tile(10, 12, 12, 7, iron);
            dash(12, 15, 7, steel);
            socket(11, 19, 3, pineDark, steel);
        } else {
            tile(9, 14, 10, 6, deep);
            rod(9, 19, 7, 23, steel);
            rod(12, 20, 10, 24, steel);
        }
        split(17, 11, h);
    },
);
batch(
    [
        ["broken_copbot", slate, steel, false],
        ["broken_riotbot", iron, ice, true],
    ],
    (c, h, armor) => {
        for (const [x, y] of [
            [8, 21],
            [20, 21],
            [24, 17],
        ])
            hub(x, y, 4, iron, steel);
        poly(ink, 4, 12, 8, 7, 21, 10, 25, 18, 21, 24, 7, 21);
        poly(c, 5, 12, 9, 8, 20, 11, 24, 18, 21, 23, 8, 20);
        line(9, 9, 19, 12, h, 2);
        tile(8, 13, 12, 7, deep);
        dash(10, 15, 7, slate);
        r(7, 11, 4, 2, red);
        r(18, 14, 4, 2, ice);
        split(15, 11, h);
        fray(22, 14);
        if (armor) {
            rails(3, 15, 8, 10, iron, h, deep);
            dash(5, 19, 4, teal);
        }
    },
);
batch(
    [
        ["broken_nursebot", silver, cold, "nurse", 0],
        ["broken_nursebot_defective", steel, silver, "nurse", 1],
        ["broken_grocerybot", teal, blue, "shop", 0],
        ["broken_grocerybot_busted", steel, teal, "shop", 1],
        ["broken_grocerybot_haywire", slate, steel, "shop", 2],
        ["broken_security_android", iron, steel, "armor", 1],
        ["broken_robofac_prototype", pine, moss, "proto", 2],
    ],
    (c, h, job, wear) => {
        // Fallen humanoid, with a machine-like face at left and folded legs at right.
        rod(13, 17, 20, 21, iron, 4, steel);
        rod(20, 20, 24, 13, slate, 4, steel);
        rod(18, 21, 26, 22, iron, 2, teal);
        if (job === "nurse") {
            rod(13, 16, 7, 9, iron, 2, h);
            rod(14, 19, 10, 24, slate, 2, h);
            hub(8, 9, 2, c, h);
        }
        if (job === "armor") {
            rod(14, 11, 23, 16, c, 5, h);
            rails(17, 9, 8, 9, c, h, deep);
        }
        poly(ink, 10, 9, 16, 8, 25, 15, 20, 23, 9, 20);
        poly(c, 11, 10, 16, 9, 24, 15, 20, 22, 10, 19);
        line(14, 10, 21, 14, h);
        rod(15, 18, 11, 22, slate, 2, h);
        rod(11, 22, 6, 20, steel, 2, c);
        ring(8, 15, 5, 5, c, h);
        oval(7, 15, 4, 3, job === "armor" ? deep : whiteCase);
        dash(4, 14, 3, ink);
        dot(9, 14, ink);
        if (job === "shop") trail(ink, 5, 16, 6, 17, 8, 17, 9, 16);
        if (job === "nurse") {
            r(14, 12, 7, 7, "#237353");
            dash(15, 15, 5, bone);
            r(17, 13, 1, 5, bone);
        }
        if (job === "armor") dash(5, 15, 5, slate);
        if (wear) {
            split(17, 9);
            fray(20, 13);
        }
        if (wear === 2) {
            r(13, 14, 5, 5, ink);
            dash(14, 16, 4, rust);
            split(9, 10);
        }
    },
);
batch(
    [
        ["broken_haulerbot", amber, honey],
        ["broken_haulerbot_haywire", copper, steel],
    ],
    (c, h) => {
        for (let x of [7, 21]) {
            rod(x, 14, x - 3, 20, iron, 3, steel);
            rod(x - 3, 20, x + 4, 22, slate, 3, teal);
            hub(x - 2, 20, 2, steel, silver);
        }
        rails(6, 10, 20, 12, slate, steel, deep);
        rails(6, 8, 18, 9, c, h, iron);
        vent(8, 11, 4, iron, 2, 3);
        tile(19, 13, 9, 7, slate);
        dash(21, 15, 5, deep);
        split(14, 9);
        if (c === copper) {
            fray(21, 11);
            r(19, 14, 4, 4, ink);
            dash(19, 15, 2, amber);
        }
    },
);
part("broken_hazmatbot_haywire", () => {
    rod(7, 16, 4, 21, steel, 3, teal);
    rails(6, 10, 18, 14, amber, honey, iron);
    ring(12, 14, 7, 7, steel, silver);
    socket(12, 14, 5, slate, silver);
    tile(19, 9, 7, 15, pine);
    dash(20, 11, 5, lichen);
    rod(11, 21, 19, 24, slate, 2, teal);
    split(14, 10, moss);
    fray(20, 13);
});
part("broken_molebot", () => {
    for (let [x, y] of [
        [24, 18],
        [21, 12],
        [16, 11],
        [11, 14],
        [11, 20],
    ]) {
        ring(x, y, 4, 4, slate, steel);
        oval(x - 1, y - 1, 2, 3, pine);
        dash(x - 2, y, 5, moss);
    }
    poly(ink, 3, 24, 9, 15, 15, 23);
    poly(steel, 4, 23, 9, 17, 13, 22);
    line(6, 22, 11, 19, iron);
    fray(20, 20);
});

// Collapsed heavy robots. Open cockpits, snapped joints and detached parts.
batch(
    [
        ["broken_mech_recon", steel, teal, "scope"],
        ["broken_mech_lifter", copper, honey, "fork"],
        ["broken_mech_combat", pine, moss, "drum"],
    ],
    (c, h, arm) => {
        const recon = arm === "scope";
        for (const [x, d] of [
            [10, -1],
            [19, 1],
        ]) {
            const a = recon ? 3 : 4;
            rod(x, 13, x + 4 * d, 20, slate, a, steel);
            hub(x + 4 * d + 1, 21, a, c, h);
            rod(x + 3 * d, 22, x + 2, 23, slate, 3, steel);
        }
        poly(ink, 5, 13, 8, 5, 19, 6, 24, 14, 21, 21, 9, 22);
        poly(c, 6, 13, 9, 6, 18, 7, 23, 14, 20, 20, 10, 21);
        line(9, 7, 17, 8, h);
        tile(10, 10, 10, 9, deep);
        dash(11, 11, 6, iron);
        line(10, 16, 17, 18, steel);
        if (recon) {
            rod(4, 10, 16, 18, iron, 2, steel);
            socket(7, 12, 3, slate, steel);
            r(18, 9, 6, 4, ink);
            dash(19, 10, 4, teal);
        } else if (arm === "fork") {
            rails(4, 9, 8, 9, iron, steel, deep);
            rod(5, 17, 12, 21, c, 2, h);
            rod(4, 20, 11, 24, c, 2, h);
            rod(24, 12, 26, 21, slate, 2, teal);
        } else {
            ring(8, 14, 5, 5, slate, steel);
            socket(8, 14, 4, iron, teal);
            rod(9, 14, 17, 21, iron, 4, steel);
            line(10, 17, 17, 23, slate);
        }
        split(19, 9, h);
        fray(21, 12);
    },
);
part("broken_chickenbot", () => {
    // Bent leg ending under the damaged walker body.
    rod(6, 20, 17, 23, iron, 4, steel);
    rod(16, 22, 23, 13, steel, 4, teal);
    hub(18, 23, 4, pine, moss);
    hub(24, 15, 4, pineDark, steel);
    rails(4, 9, 16, 12, pine, moss, pineDark);
    rails(8, 6, 9, 8, iron, steel, deep);
    tile(5, 12, 11, 7, slate);
    socket(9, 15, 3, iron, steel);
    fray(18, 11);
    split(14, 11);
    rod(9, 20, 3, 23, slate, 2, steel);
});
batch(
    [
        ["broken_dispatch", moss, gold],
        ["broken_dispatch_military", pine, moss],
    ],
    (c, h) => {
        // Ruptured drone cage. Its open grid distinguishes the dispatch carrier.
        rod(6, 13, 6, 20, slate, 3, steel);
        hub(8, 20, 4, slate, teal);
        rails(10, 8, 15, 16, c, h, iron);
        tile(12, 11, 13, 10, deep);
        for (let x of [13, 16, 19, 22]) r(x, 12, 1, 8, slate);
        dash(13, 15, 10, steel);
        dash(13, 18, 10, steel);
        rod(4, 9, 11, 11, c, 4, h);
        for (let x of [16, 20]) line(x, 18, x + 2, 15, h);
        split(17, 8, h);
        fray(23, 16);
    },
);
part("broken_dissector", () => {
    rails(8, 12, 16, 12, steel, silver, slate);
    rod(12, 14, 7, 8, slate, 2, steel);
    rod(7, 8, 3, 14, steel, 2, silver);
    socket(8, 10, 3, steel, silver);
    tile(12, 8, 8, 7, iron);
    dash(13, 10, 5, teal);
    rod(20, 15, 25, 15, iron, 3, teal);
    rod(25, 15, 19, 21, slate, 1, silver);
    dash(10, 18, 8, ice);
    split(17, 13);
    fray(20, 13);
});
// Small drones have detached rotors and distinct remnants of their casings.
// The broken payloads are inert. Color refers to the original housing.
batch(
    [
        ["broken_manhack", steel, moss, "saw"],
        ["broken_grenade_hack", pine, olive, "oval"],
        ["broken_gasbomb_hack", slate, steel, "vent"],
        ["broken_EMP_hack", teal, blue, "coil"],
        ["broken_flashbang_hack", iron, silver, "band"],
        ["broken_c4_hack", silver, teal, "box"],
        ["broken_mininuke_hack", plum, violet, "heavy"],
    ],
    (c, h, kind) => {
        const wide = kind === "heavy";
        rod(8, 10, 21, 21, slate, 2, steel);
        rod(8, 20, 21, 10, iron, 2, steel);
        rod(4, 10, 10, 7, iron, 1, steel);
        rod(4, 20, 9, 21, slate, 1, steel);
        rod(19, 22, 25, 21, c, 1, h);
        hub(8, 10, 2, slate, h);
        fray(20, 12);
        if (kind === "saw") {
            for (const [x, y] of [
                [9, 14],
                [16, 10],
                [19, 18],
                [12, 20],
            ]) {
                ring(x, y, 3, 3, steel, silver);
                oval(x, y, 2, 2, slate);
            }
            socket(14, 15, 4, pine, moss);
        } else if (kind === "oval") {
            ring(14, 16, 6, 6, pine, moss);
            for (let y of [14, 17, 20]) dash(10, y, 9, pineDark);
            r(12, 12, 1, 9, pineDark);
            tile(13, 9, 5, 4, steel);
        } else if (kind === "box") {
            rails(9, 12, 13, 10, c, h, iron);
            r(12, 12, 2, 9, steel);
            tile(15, 13, 5, 7, iron);
        } else {
            const x = wide ? 7 : 10;
            rails(x, wide ? 8 : 10, 30 - x * 2, wide ? 15 : 12, c, h, iron);
            if (kind === "vent") vent(12, 13, 3, ink, 1, 6, 2);
            if (kind === "band") {
                dash(11, 13, 8, h);
                dash(11, 17, 8, h);
            }
            if (kind === "coil") {
                for (let y = 12; y < 20; y += 3) line(11, y + 1, 18, y - 1, deep);
                dash(11, 20, 7, blue);
            }
            if (wide) {
                tile(10, 11, 10, 9, plum);
                r(13, 10, 3, 10, deep);
                dash(17, 13, 5, violet);
            }
        }
        split(16, 12, h);
    },
);
// Turret wrecks lie on their sides. The detached pivots face the viewer.
// Barrels point down against the ground, with no aiming or activity effects.
batch(
    [
        ["broken_turret", steel, teal, "improvised"],
        ["broken_turret_riot", slate, ice, "riot"],
        ["broken_laserturret", pine, teal, "laser"],
        ["broken_turret_mini", pine, moss, "small"],
        ["broken_turret_light", steel, silver, "light"],
        ["broken_robofac_turret_light", silver, blue, "hub"],
        ["broken_turret_medium", pine, moss, "medium"],
        ["broken_turret_longrange", pineDark, olive, "long"],
        ["broken_turret_antimateriel", slate, steel, "heavy"],
        ["broken_turret_mark19", olive, honey, "drum"],
    ],
    (c, h, type) => {
        const small = type === "small",
            heavy = ["heavy", "drum"].includes(type),
            long = ["heavy", "long"].includes(type);
        const x = small ? 13 : long ? 12 : 9,
            y = small ? 13 : heavy ? 8 : 10;
        const a = small ? 4 : heavy ? 7 : 6;
        ring(21, 18, a, a, c, h);
        socket(22, 18, a - 2, iron, steel);
        rails(x, y, 23 - x, 23 - y, c, h, iron);
        dash(x + 1, y + 2, 20 - x, steel);
        dot(x + 2, y + 4, deep);
        if (!small) fray(21, y + 3);
        let width = long ? 2 : 3;
        if (type === "drum") {
            ring(12, 14, 6, 6, slate, steel);
            socket(12, 14, 4, iron, steel);
            rod(10, 17, 4, 20, iron, 4, steel);
        } else if (type === "laser") {
            tile(9, 8, 13, 6, iron);
            vent(10, 9, 4, teal, 2, 4);
            for (let j = 0; j < 3; j++) rod(10 + j * 2, 14 + j * 2, 3 + j * 2, 18 + j * 2, iron, 1, steel);
        } else {
            rod(x + 1, y + 4, small ? 8 : 3, small ? 20 : 21, iron, width, steel);
            if (long) {
                rod(5, 20, 3, 22, c, 3, h);
                rod(11, 11, 17, 8, iron, 2, steel);
                tile(9, 10, 6, 5, slate);
            }
            if (type === "heavy") {
                tile(4, 18, 7, 6, iron);
                dash(5, 19, 5, h);
                tile(15, 6, 7, 5, slate);
            }
            if (type === "improvised") {
                rod(12, 11, 19, 8, wood, 2, honey);
                r(13, 17, 4, 6, slate);
            }
            if (type === "riot") {
                r(11, 10, 3, 6, ice);
                r(15, 10, 3, 6, cherry);
                rails(7, 17, 11, 7, slate, teal, deep);
            }
            if (type === "hub") {
                dash(10, 16, 8, teal);
                tile(15, 8, 7, 5, slate);
            }
            if (type === "medium") {
                tile(10, 8, 10, 6, pineDark);
                vent(12, 9, 3, olive, 1, 3, 2);
                dash(10, 19, 6, amber);
            }
        }
        split(x + 6, y + 2, h);
    },
);
batch(
    [
        ["broken_secubot", slate, teal, "rifle"],
        ["broken_talon_m249", pine, moss, "belt"],
        ["broken_talon_m202a1", olive, lichen, "rack"],
        ["broken_talon_m2hb", iron, steel, "heavy"],
        ["broken_tankbot", pine, moss, "tank"],
    ],
    (c, h, top) => {
        const tank = top === "tank",
            x = tank ? 3 : 5;
        // A torn track, exposed drive wheels and an offset turret replace the empty frame.
        rails(x + 1, 10, 30 - 2 * x, 13, c, h, iron);
        rails(x, 17, 32 - 2 * x, 9, slate, steel, deep);
        for (let u = x + 4; u <= 27 - x; u += 6) hub(u, 21, 2, iron, steel);
        tile(x + 3, 17, 9, 3, ink);
        dash(x + 4, 17, 6, steel);
        if (top === "rack") {
            rails(11, 5, 11, 10, olive, lichen, pineDark);
            for (let y of [7, 11]) for (let x of [13, 18]) r(x, y, 3, 3, ink);
        } else if (tank) {
            rails(7, 6, 16, 10, pine, moss, pineDark);
            rod(14, 9, 25, 14, iron, 3, steel);
            tile(5, 8, 7, 9, slate);
            dash(6, 10, 5, steel);
            dash(6, 13, 5, deep);
        } else {
            rod(13, 10, top === "heavy" ? 26 : 22, 15, iron, top === "heavy" ? 3 : 2, steel);
            rails(8, 7, 9, 9, c, h, iron);
            if (top === "belt") {
                r(13, 13, 5, 5, iron);
                dash(14, 14, 4, honey);
                dash(14, 16, 4, honey);
            }
            if (top === "heavy") {
                dash(11, 8, 6, silver);
                dash(11, 11, 9, slate);
            }
        }
        split(15, 11);
        fray(x + 5, 13, -1);
    },
);

finish(12);
