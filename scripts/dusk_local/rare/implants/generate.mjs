// Cataclysm: Fault Lines • Dusk Compact Bionics Modules and clinical supplies, 32px. Run from the checkout root.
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
const stem = "implants";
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

// A CBM has a short bank of gold contacts below a hardware-specific assembly.
// Each drawing is a pickup. No overlays, active effects or installed body parts.
const pearl = "#cad9d9",
    ruby = "#a33949",
    rose = "#ef9992",
    wine = "#71364f",
    jade = "#459583",
    ochre = "#da823e",
    lilac = "#d9a6c9",
    navy = "#334867";
function dock(x = 10, y = 20, w = 12, c = iron, edge = steel) {
    const width = Math.max(2, Math.floor((w - 3) / 2));
    const a = x + Math.floor((w - 2 * width) / 2);
    rails(x, y, w, 5, c, edge, deep);
    tile(a, y + 2, width * 2 + 1, 5, deep);
    for (let u = a + 1; u < a + 2 * width; u += 2) {
        r(u, y + 3, 1, 3, copper);
        dash(u, y + 3, 1, gold);
        dot(u, y + 4, honey);
    }
}
function lead(c, ...points) {
    for (let j = 2; j < points.length; j += 2) {
        const [x, y, u, v] = points.slice(j - 2, j + 2);
        line(x - 1, y - 1, u - 1, v - 1, ink, 3);
    }
    trail(c, ...points);
}
function bevel(x, y, w, h, c, hi, lo) {
    const X = x + w - 1,
        Y = y + h;
    poly(ink, x, y + 3, x + 3, y, X - 2, y, X + 1, y + 3, X + 1, Y - 3, X - 2, Y, x + 3, Y, x, Y - 3);
    poly(
        lo,
        x + 1,
        y + 3,
        x + 3,
        y + 1,
        X - 2,
        y + 1,
        X,
        y + 3,
        X,
        Y - 3,
        X - 2,
        Y - 1,
        x + 3,
        Y - 1,
        x + 1,
        Y - 3,
    );
    poly(
        c,
        x + 1,
        y + 3,
        x + 3,
        y + 1,
        X - 2,
        y + 1,
        X - 1,
        y + 3,
        X - 1,
        Y - 4,
        X - 3,
        Y - 2,
        x + 3,
        Y - 2,
        x + 1,
        Y - 4,
    );
    trail(hi, x + 1, y + 6, x + 1, y + 3, x + 3, y + 1, X - 3, y + 1);
}
function cell(x, y, w, h, c, edge = steel) {
    tile(x, y, w, h, c);
    r(x + 1, y + 1, w - 2, 2, edge);
    dash(x + 1, y + h - 2, w - 2, iron);
    r(x + 1, y + 3, 1, h - 6, pearl);
    dash(x + 2, y + 1, w - 4, cold);
}
function hex(x, y, a, c, h) {
    poly(
        ink,
        x - a - 1,
        y - a + 2,
        x,
        y - a - 1,
        x + a + 2,
        y - a + 2,
        x + a + 2,
        y + a - 2,
        x,
        y + a + 1,
        x - a - 1,
        y + a - 2,
    );
    poly(
        c,
        x - a,
        y - a + 3,
        x,
        y - a,
        x + a + 1,
        y - a + 3,
        x + a + 1,
        y + a - 2,
        x,
        y + a,
        x - a,
        y + a - 2,
    );
    line(x - a, y - a + 3, x, y - a, h);
}
function shield(x, y, w, h, c, hi, lo) {
    poly(
        ink,
        x,
        y + 3,
        x + Math.floor(w / 2),
        y,
        x + w,
        y + 3,
        x + w - 1,
        y + h - 5,
        x + Math.floor(w / 2),
        y + h,
        x + 1,
        y + h - 5,
    );
    poly(
        lo,
        x + 1,
        y + 4,
        x + Math.floor(w / 2),
        y + 1,
        x + w - 1,
        y + 4,
        x + w - 2,
        y + h - 5,
        x + Math.floor(w / 2),
        y + h - 1,
        x + 2,
        y + h - 5,
    );
    poly(c, x + 1, y + 4, x + Math.floor(w / 2), y + 1, x + Math.floor(w / 2), y + h - 2, x + 2, y + h - 6);
    trail(hi, x + 2, y + 7, x + 1, y + 4, x + Math.floor(w / 2), y + 1, x + w - 2, y + 4);
}
function coil(x, y, w, h, c, hc) {
    for (let j = 0; j < h; j += 3) {
        line(x + 1, y + j + 2, x + w - 1, y + j, ink, 2);
        line(x + 1, y + j + 1, x + w - 1, y + j - 1, c, 2);
        line(x + 1, y + j + 1, x + w - 1, y + j - 1, hc);
    }
}
function bars(x, y, n, w, c, h) {
    for (let j = 0; j < n; j++) {
        r(x, y + 3 * j, w, 2, c);
        dash(x, y + 3 * j, w, h);
    }
}

// Structural components, protection and powered movement.
part("bio_armor_torso", () => {
    dock();
    shield(5, 5, 22, 19, steel, silver, iron);
    for (let j = 0; j < 3; j++) {
        trail(ink, 8 + j, 10 + 3 * j, 15, 13 + 3 * j, 23 - j, 10 + 3 * j);
        trail(teal, 8 + j, 11 + 3 * j, 15, 14 + 3 * j, 23 - j, 11 + 3 * j);
    }
    line(15, 8, 15, 20, slate);
    dash(13, 9, 5, cold);
});
part("bio_armor_head", () => {
    dock();
    ring(15, 14, 9, 9, slate, silver);
    arc(15, 14, 7, 7, 188, 327, teal, 2);
    tile(6, 13, 19, 7, deep);
    poly(iron, 10, 19, 21, 19, 19, 23, 12, 23);
    rod(8, 17, 10, 21, steel, 2, silver);
    rod(21, 18, 20, 21, steel, 2, silver);
    rails(13, 7, 5, 8, steel, cold, slate);
    dash(10, 15, 11, teal);
});
batch(
    [
        ["bio_armor_arms", false],
        ["bio_armor_legs", true],
    ],
    (legs) => {
        dock(8, 20, 16);
        for (let x of [6, 17]) {
            const y = legs ? 5 : 8;
            if (legs) {
                shield(x, y, 9, 17, steel, silver, slate);
                tile(x + 1, 18, 9, 5, iron);
                dash(x + 2, 19, 6, teal);
                line(x + 3, y + 4, x + 4, 16, cold);
                hub(x + 5, 10, 2, slate, teal);
            } else {
                bevel(x, y, 10, 15, steel, silver, slate);
                for (let j = 0; j < 3; j++) {
                    dash(x + 1, y + 4 + 3 * j, 8, iron);
                    dash(x + 2, y + 5 + 3 * j, 5, teal);
                }
                ring(x + 4, 9, 4, 3, iron, teal);
                dash(x + 2, 8, 5, silver);
            }
        }
    },
);
part("bio_ads", () => {
    dock();
    for (const x of [6, 22]) cell(x, 9, 5, 12, teal, silver);
    shield(7, 5, 18, 19, slate, blue, iron);
    arc(15, 14, 6, 6, 190, 340, teal);
    hex(15, 14, 4, teal, cold);
    oval(15, 14, 2, 2, iron);
    dash(14, 13, 3, blue);
});
part("bio_carbon", () => {
    dock();
    poly(ink, 4, 12, 13, 5, 27, 7, 23, 20, 14, 24, 4, 21);
    poly(iron, 5, 12, 13, 6, 26, 8, 22, 19, 14, 23, 5, 20);
    for (let j = 0; j < 3; j++)
        for (let i = 0; i < 3; i++) {
            const x = 10 + i * 5 - j,
                y = 10 + j * 4;
            line(x - 1, y + 2, x + 1, y, steel);
            line(x + 1, y, x + 3, y + 2, deep);
        }
    trail(teal, 5, 14, 13, 7, 24, 8);
    ring(8, 19, 4, 3, steel, silver);
    oval(8, 19, 2, 1, deep);
});
part("bio_faraday", () => {
    dock();
    shield(5, 5, 22, 19, iron, steel, slate);
    for (let i = 0; i < 3; i++) {
        const x = 9 + 5 * i,
            y = i === 1 ? 8 : 10;
        cell(x, y, 5, 10, copper, honey);
        dash(x + 1, y + 5, 3, deep);
    }
    trail(amber, 8, 17, 15, 21, 23, 17);
});
part("bio_storage", () => {
    dock();
    bevel(5, 7, 22, 16, slate, silver, iron);
    tile(8, 10, 16, 11, deep);
    poly(ink, 5, 7, 9, 4, 24, 4, 27, 7, 27, 12, 5, 12);
    poly(steel, 6, 8, 10, 5, 23, 5, 26, 8, 26, 11, 6, 11);
    dash(9, 6, 12, cold);
    tile(13, 9, 7, 4, teal);
    dash(10, 18, 12, iron);
    dash(9, 20, 14, teal);
});
batch(
    [
        ["bio_weight", steel, silver, 0],
        ["bio_shock_absorber", slate, teal, 1],
        ["bio_hydraulics", copper, amber, 2],
        ["bio_str_enhancer", cherry, rose, 3],
    ],
    (c, h, form) => {
        dock(8, 20, 16);
        if (form === 0) {
            rod(9, 10, 19, 17, iron, 3, steel);
            rod(9, 17, 19, 10, iron, 3, steel);
            for (let x of [6, 19]) {
                rails(x, 6, 6, 17, c, h, iron);
                for (let y of [7, 20]) hub(x + 3, y, 3, slate, silver);
            }
        }
        if (form === 1) {
            rails(6, 6, 20, 5, iron, teal, deep);
            rails(6, 18, 20, 5, iron, teal, deep);
            for (let x of [7, 17]) {
                tile(x + 2, 9, 5, 12, c);
                coil(x, 10, 7, 9, steel, silver);
            }
            r(13, 7, 6, 2, amber);
        }
        if (form === 2) {
            lead(copper, 7, 12, 4, 15, 4, 20, 9, 22);
            for (let x of [8, 17]) {
                rod(x + 2, 7, x + 2, 15, steel, 3, silver);
                hub(x + 3, 7, 3, iron, steel);
                cell(x, 12, 8, 11, c, h);
                dash(x + 1, 18, 6, slate);
            }
        }
        if (form === 3) {
            for (let x of [7, 14, 21]) {
                rod(x, 8, x + 1, 19, c, 3, h);
                line(x, 13, x + 2, 17, copper);
            }
            rails(5, 5, 21, 6, steel, silver, iron);
            rails(7, 18, 20, 6, slate, teal, deep);
            dash(10, 7, 11, slate);
        }
    },
);
batch(
    [
        ["bio_torsionratchet", false],
        ["bio_jointservo", true],
    ],
    (servo) => {
        dock();
        rod(6, 7, 12, 13, iron, 5, steel);
        rod(16, 13, 22, 18, slate, 5, silver);
        if (servo) {
            rails(16, 9, 10, 12, slate, silver, deep);
            bars(18, 11, 3, 6, iron, teal);
            ring(12, 15, 7, 7, iron, steel);
            hub(12, 15, 5, slate, teal);
            arc(12, 15, 3, 3, 175, 286, silver);
            dash(19, 21, 4, blue);
        } else {
            radial(15, 15, 8, 8, 12, (x, y) => tile(x - 1, y - 1, 4, 4, steel));
            ring(15, 15, 7, 7, steel, silver);
            ring(15, 15, 5, 5, iron);
            arc(15, 15, 4, 4, 15, 245, amber);
            hub(15, 15, 2, copper, honey);
        }
    },
);
part("bio_wings", () => {
    dock();
    bevel(11, 5, 10, 17, slate, teal, deep);
    vent(13, 8, 3, silver, 1, 8, 2);
    for (let [x, d] of [
        [9, -1],
        [21, 1],
    ]) {
        rod(x, 9, x + d * 3, 17, iron, 4, steel);
        poly(ink, x + d * 3, 14, x + d * 7, 22, x - d * 2, 23, x - d * 2, 16);
        poly(slate, x + d * 2, 15, x + d * 6, 21, x - d, 22, x - d, 16);
        line(x, 19, x + d * 4, 18, amber);
        hub(x + 1, 9, 3, steel, silver);
    }
});
part("bio_underwater_propellers", () => {
    dock();
    rails(6, 12, 20, 10, iron, teal, deep);
    for (let x of [9, 22]) {
        ring(x, 13, 6, 7, teal, silver);
        ring(x, 13, 4, 5, iron);
        radial(x, 13, 3, 4, 3, (u, v) => line(x - 1, 12, u - 1, v - 1, silver, 2), 0.25);
        oval(x, 13, 1, 1, deep);
        dot(x, 13, teal);
    }
});

// Vision, hearing, environmental sensors and communications.
part("bio_armor_eyes", () => {
    dock();
    bevel(4, 9, 24, 13, steel, silver, iron);
    for (let x of [10, 21]) {
        ring(x, 14, 5, 5, slate, teal);
        oval(x, 14, 4, 4, teal);
        line(x - 2, 15, x + 1, 12, cold);
        dot(x + 2, 13, blue);
        dash(x - 2, 17, 5, steel);
    }
    dash(5, 8, 21, silver);
});
part("bio_sunglasses", () => {
    dock();
    rails(7, 13, 18, 9, slate, teal, iron);
    for (let x of [4, 16]) {
        poly(ink, x, 9, x + 12, 9, x + 10, 18, x + 4, 20, x, 17);
        poly(navy, x + 1, 10, x + 11, 10, x + 9, 17, x + 4, 19, x + 1, 16);
        line(x + 2, 15, x + 6, 11, ice);
    }
    dash(4, 8, 24, silver);
    dash(14, 12, 4, steel);
});
part("bio_eye_enhancer", () => {
    dock();
    ring(15, 14, 10, 9, slate, silver);
    ring(15, 14, 8, 7, teal, cold);
    poly(ink, 8, 13, 11, 9, 19, 9, 23, 13, 15, 21);
    poly(blue, 9, 13, 12, 10, 19, 10, 22, 13, 15, 20);
    poly(ice, 12, 13, 19, 13, 15, 20);
    dash(10, 13, 11, cold);
    line(13, 10, 15, 13, bone);
    line(17, 10, 15, 13, bone);
});
part("bio_eye_optic", () => {
    dock();
    rails(9, 10, 14, 12, steel, teal, deep);
    ring(22, 12, 6, 6, slate, silver);
    lens(22, 12, 4, ice, blue);
    rod(9, 12, 15, 9, iron, 6, steel);
    lens(11, 16, 6, teal, cold);
    arc(11, 16, 3, 3, 23, 108, ice);
});
part("bio_membrane", () => {
    dock();
    rails(8, 12, 16, 10, slate, teal, deep);
    ring(15, 14, 11, 7, teal, blue);
    oval(15, 14, 9, 5, cold);
    oval(15, 14, 5, 5, teal);
    oval(15, 14, 3, 3, ink);
    poly("#79b7d1c8", 8, 11, 17, 9, 23, 12, 11, 19, 7, 16);
    line(10, 18, 21, 11, blue);
    dash(12, 11, 4, cold);
});
part("bio_night_vision", () => {
    dock();
    rails(8, 11, 16, 12, pineDark, olive, ink);
    for (const x of [10, 21]) {
        ring(x, 12, 6, 6, steel, silver);
        lens(x, 13, 4, x === 10 ? mint : amber, x === 10 ? lichen : gold);
        dash(x - 2, 17, 5, x === 10 ? jade : copper);
    }
    dash(13, 20, 6, moss);
});
part("bio_targeting", () => {
    dock();
    bevel(7, 6, 18, 17, slate, silver, iron);
    lens(15, 14, 6, cherry, red);
    arc(15, 14, 4, 4, 18, 138, red);
    for (let x of [6, 20]) tile(x, 12, 6, 4, silver);
    line(15, 7, 15, 11, teal);
    line(15, 17, 15, 21, steel);
    dot(15, 14, red);
});
part("bio_face_mask", () => {
    dock();
    shield(6, 4, 20, 20, whiteCase, cold, steel);
    trail(iron, 8, 11, 12, 13, 15, 11, 18, 13, 23, 11);
    dash(10, 13, 4, ink);
    dash(18, 13, 4, ink);
    line(15, 12, 14, 16, steel);
    dash(14, 18, 5, iron);
    for (let j = 0; j < 2; j++) {
        dot(9 + j, 14 + j, teal);
        dot(22 - j, 14 + j, blue);
    }
});
part("bio_ears", () => {
    dock();
    rails(8, 13, 15, 10, steel, silver, iron);
    for (let x of [10, 21]) {
        ring(x, 13, 5, 7, slate, silver);
        arc(x, 13, 4, 6, 135, 393, teal);
        arc(x, 13, 2, 3, 190, 440, blue);
        r(x - 2, 15, 3, 5, deep);
        dash(x - 2, 18, 3, honey);
    }
});
part("bio_alarm", () => {
    dock();
    bevel(6, 11, 20, 12, iron, steel, deep);
    ring(15, 12, 7, 6, teal, blue);
    arc(15, 12, 5, 5, 200, 349, cold);
    arc(15, 12, 3, 4, 190, 352, silver);
    dash(8, 15, 15, deep);
    r(12, 17, 7, 3, copper);
    dash(13, 17, 5, amber);
});
part("bio_infolink", () => {
    dock();
    rod(7, 11, 5, 4, iron, 1, silver);
    rod(23, 14, 25, 7, steel, 1, blue);
    bevel(5, 9, 21, 14, slate, silver, deep);
    tile(8, 12, 10, 8, ink);
    trace(9, 17, teal, 12, 17, 13, 15, 16, 15);
    for (let y of [12, 15, 18]) dash(19, y, 4, y === 12 ? amber : steel);
});
part("bio_remote", () => {
    dock();
    bevel(9, 8, 14, 16, iron, teal, deep);
    for (let x of [7, 23]) rod(x, 8, x, 20, slate, 2, silver);
    ring(15, 13, 5, 5, steel, blue);
    oval(15, 13, 3, 3, slate);
    arc(15, 13, 3, 3, 160, 334, blue);
    dash(12, 20, 7, teal);
    dot(17, 13, amber);
});
part("bio_geiger", () => {
    dock();
    rails(6, 9, 20, 14, pine, moss, iron);
    cell(5, 6, 6, 16, slate, steel);
    tile(11, 11, 13, 9, deep);
    arc(17, 17, 5, 4, 180, 355, lichen);
    line(16, 17, 19, 14, red);
    dash(14, 18, 6, teal);
    dash(12, 10, 10, silver);
});
part("bio_ground_sonar", () => {
    dock();
    rails(7, 12, 18, 11, steel, silver, slate);
    for (const [x, y] of [
        [11, 12],
        [20, 15],
    ]) {
        ring(x, y, 6, 6, iron, teal);
        arc(x, y, 4, 4, 0, 360, ice);
        oval(x, y, 2, 2, steel);
        dot(x, y, blue);
    }
});
part("bio_electrosense", () => {
    dock();
    for (const x of [6, 22]) {
        rod(x, 6, x, 18, slate, 2, silver);
        r(x, 8, 2, 3, x === 6 ? red : ice);
    }
    bevel(7, 11, 18, 12, iron, teal, deep);
    tile(10, 13, 12, 7, deep);
    trail(ice, 11, 17, 13, 17, 15, 14, 16, 18, 18, 15, 20, 15);
    dash(11, 20, 8, steel);
});
// Neural chips share a fine contact grid. The cable and die layouts distinguish
// motor response processing from memory and autonomous stimulus generators.
part("bio_int_enhancer", () => {
    dock();
    for (let j = 8; j < 23; j += 4) rod(6, j, 24, j, steel);
    bevel(8, 5, 16, 18, slate, teal, deep);
    tile(10, 8, 12, 12, iron);
    for (let x of [13, 18]) {
        for (let y of [11, 15]) oval(x, y, 2, 2, teal);
        trail(blue, x - 1, 12, x - 1, 10, x, 10);
        dot(x, 16, blue);
    }
    r(15, 9, 1, 10, iron);
});
part("bio_memory", () => {
    dock(8, 20, 16);
    for (const [x, y] of [
        [9, 6],
        [6, 11],
        [4, 16],
    ]) {
        rails(x, y, 19, 7, steel, teal, deep);
        for (let j = 0; j < 4; j++) r(x + 2 + 4 * j, y + 2, 3, 3, iron);
        dash(x + 2, y + 5, 13, slate);
    }
});
batch(
    [
        ["bio_cqb", pine, moss, 0],
        ["bio_dex_enhancer", slate, ice, 1],
        ["bio_speed", copper, amber, 2],
        ["bio_uncanny_dodge", navy, blue, 3],
    ],
    (c, h, style) => {
        dock();
        if (style === 1 || style === 2) {
            for (const d of [-1, 1]) {
                const x = d < 0 ? 11 : 20;
                lead(h, x, 18, x + d * 5, 17, x + d * 7, 11, x + d * 5, 6);
                tile(x + d * 5 - 2, 5, 5, 5, c);
            }
        }
        bevel(7, 7, 18, 16, c, h, iron);
        if (style === 0) {
            tile(9, 9, 14, 11, pineDark);
            vent(10, 11, 4, steel, 2, 5);
            dash(12, 17, 8, honey);
        } else if (style === 1) {
            tile(10, 9, 12, 11, deep);
            trace(12, 17, ice, 12, 12, 15, 12, 15, 10);
            trace(15, 17, teal, 18, 15, 19, 12);
            r(13, 13, 5, 4, steel);
            dash(14, 14, 3, blue);
        } else if (style === 2) {
            tile(10, 9, 12, 11, iron);
            vent(11, 11, 3, amber, 2, 7);
            dash(11, 12, 8, steel);
            dash(11, 16, 8, copper);
        } else {
            for (let x of [6, 24]) {
                ring(x, 12, 3, 4, slate, silver);
                dash(x - 1, 12, 3, h);
            }
            hex(15, 14, 5, teal, h);
            hex(15, 14, 3, navy, h);
            dot(15, 14, blue);
        }
    },
);
batch(
    [
        ["bio_soporific", violet, lilac, 0],
        ["bio_painkiller", steel, rose, 1],
        ["afs_bio_dopamine_stimulators", teal, mint, 2],
    ],
    (c, h, form) => {
        dock();
        lead(steel, 9, 17, 5, 15, 5, 9, 9, 6, 13, 6);
        hub(13, 6, 2, c, h);
        if (form === 2) {
            lead(teal, 21, 18, 26, 13, 25, 9, 22, 6);
            hub(22, 6, 2, c, h);
        }
        bevel(8, 10, 16, 13, slate, steel, deep);
        if (form === 0) {
            oval(15, 15, 5, 4, iron);
            arc(15, 15, 4, 3, 10, 330, lilac);
            arc(15, 15, 2, 1, 180, 490, c);
        } else if (form === 1) {
            tile(10, 12, 12, 9, c);
            r(14, 13, 3, 7, bone);
            r(12, 15, 7, 3, bone);
        } else {
            for (let x of [12, 19]) {
                ring(x, 15, 3, 3, c, h);
                oval(x, 15, 1, 1, deep);
            }
            dash(12, 20, 7, h);
        }
    },
);
part("bio_synaptic_regen", () => {
    dock();
    lead(copper, 8, 15, 6, 11, 9, 6, 20, 6, 24, 10, 24, 16);
    for (let i = 0; i < 4; i++) {
        const y = 7 + 4 * i;
        rails(10 - (i % 2), y, 12, 6, slate, silver, deep);
        r(13 - (i % 2), y + 2, 6, 2, teal);
        dot(16, y + 2, cold);
    }
});

// Power supplies, cables, interfaces and conversion kits.
part("bio_batteries", () => {
    dock();
    bevel(7, 7, 18, 16, slate, teal, deep);
    for (let x of [9, 16]) {
        tile(x + 1, 6, 5, 6, steel);
        cell(x, 9, 7, 12, iron, steel);
        r(x + 1, 12, 5, 4, amber);
        dash(x + 2, 12, 3, honey);
    }
});
batch(
    [
        ["bio_power_storage", false],
        ["bio_power_storage_mkII", true],
    ],
    (mk2) => {
        const x = mk2 ? 4 : 7;
        dock(x + 2, 20, 28 - 2 * x);
        bevel(x, 8, 32 - 2 * x, 15, iron, steel, deep);
        for (let j = 0; j < (mk2 ? 3 : 2); j++) {
            const u = x + 2 + j * 7;
            cell(u, 6, 6, 13, mk2 ? ice : teal, mk2 ? teal : silver);
            r(u + 1, 10, 4, 6, slate);
            dash(u + 1, 10, 4, mk2 ? blue : teal);
            dash(u + 1, 17, 4, mk2 ? cold : steel);
        }
        dash(x + 4, 20, 24 - 2 * x, mk2 ? blue : steel);
        if (mk2) {
            r(12, 15, 8, 3, iron);
            studs(amber, 14, 16, 16, 16, 18, 16);
        }
    },
);
batch(
    [
        ["bio_cable", false],
        ["bio_cable_mkII", true],
    ],
    (mk2) => {
        const h = mk2 ? mint : teal;
        dock(8, 20, 14);
        lead(mk2 ? blue : steel, 15, 18, 22, 22, 26, 19, 26, 10, 22, 6, 16, 6);
        if (mk2) lead(mint, 15, 15, 22, 18, 23, 16, 23, 12, 20, 9, 16, 9);
        rails(7, 8, 14, 15, slate, steel, deep);
        ring(12, 14, 7, 7, steel, silver);
        ring(12, 14, 5, 5, iron, h);
        oval(12, 14, 3, 3, deep);
        r(10, 13, 1, 3, h);
        r(14, 13, 1, 3, h);
        dash(12, 16, 1, honey);
        tile(20, 5, 8, 7, iron);
        r(21, 6, 5, 2, h);
        dash(22, 9, 4, silver);
        if (mk2) {
            r(18, 10, 2, 8, mint);
            dash(10, 20, 7, teal);
        }
    },
);
part("bio_ups", () => {
    dock();
    lead(copper, 18, 18, 23, 22, 27, 17, 27, 12, 24, 8, 19, 8);
    panel(6, 8, 15, 15, iron, teal, deep);
    hollow(8, 5, 10, 6, slate, steel);
    tile(9, 11, 9, 9, slate);
    poly(gold, 14, 11, 17, 11, 14, 15, 17, 15, 11, 20, 12, 16, 10, 16);
    tile(21, 11, 7, 7, steel);
    dash(22, 13, 5, iron);
    dash(22, 15, 4, iron);
});
batch(
    [
        ["bio_power_armor_interface", false],
        ["bio_power_armor_interface_mkII", true],
    ],
    (mk2) => {
        dock();
        for (let x of [6, 22]) {
            rails(x, 9, 5, 12, iron, steel, deep);
            r(x + 1, 11, 3, 3, mk2 ? mint : teal);
        }
        shield(8, 5, 16, 19, mk2 ? teal : steel, mk2 ? blue : silver, slate);
        hex(15, 13, 5, iron, steel);
        if (mk2) {
            for (let x of [11, 16]) {
                tile(x, 9, 5, 8, deep);
                r(x + 2, 11, 1, 4, gold);
            }
            dash(11, 18, 9, mint);
        } else {
            tile(12, 10, 8, 7, deep);
            for (let x of [14, 17]) r(x, 12, 1, 3, honey);
        }
    },
);
part("bn_bio_solar", () => {
    dock();
    for (let [x, y] of [
        [6, 6],
        [10, 8],
        [13, 11],
    ]) {
        rails(x, y, 13, 12, steel, teal, iron);
        for (let i = 0; i < 2; i++)
            for (let j = 0; j < 2; j++) {
                r(x + 2 + 5 * i, y + 2 + 4 * j, 4, 3, deep);
                dash(x + 2 + 5 * i, y + 2 + 4 * j, 3, teal);
            }
    }
});
batch(
    [
        ["bio_fuel_cell_gasoline", cherry, amber, "fuel"],
        ["bio_fuel_cell_hydrogen", teal, blue, "gas"],
        ["bio_ethanol", copper, gold, "burner"],
        ["debug_bio_fuel_cell", violet, lilac, "test"],
    ],
    (c, h, shape) => {
        dock();
        bevel(5, 9, 22, 14, slate, steel, deep);
        if (shape === "fuel") {
            tile(9, 5, 7, 6, steel);
            poly(ink, 7, 12, 10, 9, 17, 9, 19, 12, 19, 21, 7, 21);
            poly(c, 8, 12, 11, 10, 16, 10, 18, 12, 18, 20, 8, 20);
            trail(h, 9, 13, 13, 11, 16, 13);
            r(12, 14, 2, 4, rust);
            bars(20, 12, 3, 5, iron, silver);
        } else if (shape === "gas") {
            for (let x of [7, 15]) {
                ring(x + 3, 9, 3, 3, c, h);
                cell(x, 9, 8, 12, c, h);
                dash(x + 1, 15, 6, iron);
            }
            tile(20, 13, 7, 6, steel);
            dash(21, 15, 5, blue);
        } else if (shape === "burner") {
            tile(8, 6, 6, 7, steel);
            cell(7, 9, 9, 13, c, h);
            r(9, 12, 4, 6, amber);
            tile(16, 6, 9, 15, iron);
            coil(16, 9, 7, 10, c, h);
        } else {
            tile(8, 10, 16, 10, navy);
            trace(10, 17, c, 12, 15, 14, 16, 16, 13, 18, 17, 21, 14);
            dash(18, 12, 3, h);
            dot(10, 12, cold);
            pad(9, 6, 6);
        }
    },
);
function isotope(x, y, c) {
    ring(x, y, 5, 5, c, bone);
    // Three broad rotor sectors set into the round plate.
    for (let j = 0; j < 3; j++) {
        const from = 0 + j * 120;
        for (let a = 2; a <= 4; a++) arc(x, y, a, a, from, from + 56, ink);
    }
    oval(x, y, 1, 1, ink);
}
part("bio_atomic_battery", () => {
    dock();
    rails(8, 8, 16, 15, steel, silver, slate);
    ring(15, 8, 7, 3, slate, teal);
    dash(12, 7, 7, honey);
    r(10, 10, 11, 11, iron);
    isotope(15, 15, gold);
});
batch(
    [
        ["bio_reactor", false],
        ["bio_advreactor", true],
    ],
    (advanced) => {
        const c = advanced ? mint : amber;
        dock(8, 20, 16);
        if (advanced) {
            for (let x of [5, 21]) {
                cell(x, 6, 6, 14, slate, teal);
                bars(x + 1, 11, 3, 4, jade, c);
            }
        }
        bevel(advanced ? 8 : 6, 7, advanced ? 16 : 20, 16, slate, steel, deep);
        if (!advanced) {
            r(7, 11, 2, 8, copper);
            r(23, 11, 2, 8, copper);
        }
        rails(10, 5, 12, 6, iron, silver, deep);
        ring(15, 15, 7, 7, iron, teal);
        isotope(15, 15, c);
        if (advanced) {
            dash(12, 5, 8, blue);
            dash(13, 21, 6, mint);
        }
    },
);
part("bio_reactoroverride", () => {
    dock();
    bevel(7, 8, 18, 15, iron, steel, deep);
    rails(9, 10, 13, 11, cherry, red, wine);
    tile(12, 12, 8, 7, deep);
    rod(15, 15, 18, 8, silver, 2, cold);
    ring(20, 8, 3, 3, cherry, red);
    dash(10, 19, 10, amber);
});
// Conversion kits are deliberately split into two nested parts. Each has its
// own pickup ID even when it installs the same ultimate bionic as a full module.
batch(
    [
        ["bio_cable_upgrade", teal, blue, "plug"],
        ["bio_atomic_battery_upgrade", amber, gold, "cell"],
        ["bio_reactor_upgrade", jade, mint, "shield"],
    ],
    (c, h, form) => {
        dock();
        rails(4, 14, 21, 9, iron, silver, deep);
        for (let x of [6, 21]) r(x, 16, 2, 4, h);
        rails(13, 6, 14, 14, slate, c, iron);
        if (form === "plug") {
            lead(steel, 10, 16, 5, 12, 6, 7, 12, 6, 20, 13);
            tile(16, 8, 8, 9, deep);
            vent(17, 10, 3, c, 1, 5, 2);
            hub(10, 16, 4, steel, silver);
        } else if (form === "cell") {
            cell(6, 7, 9, 14, c, h);
            ring(20, 12, 5, 5, iron, h);
            oval(20, 12, 2, 2, c);
            dot(20, 11, h);
        } else {
            bars(16, 8, 3, 8, iron, mint);
            shield(5, 7, 13, 15, teal, h, iron);
            hex(11, 14, 3, c, h);
        }
    },
);
part("bio_perpetual_test", () => {
    dock();
    bevel(6, 9, 20, 14, navy, violet, deep);
    for (let x of [10, 21]) {
        ring(x, 12, 5, 5, violet, lilac);
        oval(x, 12, 3, 3, deep);
    }
    line(12, 9, 19, 15, lilac, 2);
    line(12, 15, 19, 9, ice, 2);
    dash(11, 20, 10, lilac);
});

// Medical modules, environmental regulation and internal filters.
// Thin tubing links each reservoir to a sealed pump, sensor or filter bank.
part("bio_adrenaline", () => {
    dock();
    lead(cherry, 10, 13, 6, 12, 5, 8, 9, 5, 18, 5, 23, 10);
    bevel(6, 12, 19, 11, steel, silver, iron);
    cell(8, 8, 9, 13, cherry, rose);
    r(10, 12, 5, 6, red);
    dash(11, 12, 3, rose);
    ring(21, 16, 5, 5, iron, steel);
    oval(21, 16, 3, 3, cherry);
    trail(rose, 19, 16, 21, 14, 22, 16);
});
part("bio_blood_anal", () => {
    dock();
    bevel(5, 10, 22, 13, slate, teal, deep);
    cell(7, 6, 7, 15, wine, steel);
    r(9, 12, 4, 6, cherry);
    dash(9, 12, 4, red);
    tile(14, 11, 11, 9, deep);
    trace(15, 16, rose, 17, 16, 18, 13, 20, 17, 21, 15, 23, 15);
});
part("bio_blood_filter", () => {
    dock();
    for (const [x, c] of [
        [6, cherry],
        [18, teal],
    ]) {
        lead(c, x + 3, 18, x + 3, 8, x + 7, 8, x + 7, 16);
        cell(x, 10, 8, 12, c, silver);
        dash(x + 1, 16, 6, steel);
    }
    rails(12, 6, 8, 17, slate, teal, iron);
    bars(14, 9, 4, 4, iron, pearl);
});
part("bio_leukocyte", () => {
    dock();
    lead(rose, 7, 11, 4, 17, 6, 21, 12, 22);
    lead(steel, 22, 8, 26, 11, 26, 16, 20, 20);
    ring(15, 14, 9, 9, steel, cold);
    ring(15, 14, 7, 7, ruby, rose);
    for (let [x, y] of [
        [11, 15],
        [16, 11],
        [18, 17],
    ]) {
        oval(x, y, 2, 2, pearl);
        dot(x, y, rose);
    }
});
part("bio_nanobots", () => {
    dock();
    bevel(8, 8, 16, 15, steel, cold, iron);
    rails(7, 6, 18, 5, silver, cold, slate);
    tile(10, 11, 12, 10, slate);
    for (let [x, y] of [
        [12, 14],
        [16, 17],
        [19, 13],
        [19, 18],
        [13, 18],
        [15, 12],
    ]) {
        r(x, y, 2, 2, teal);
        dot(x, y, cold);
    }
    r(14, 7, 4, 2, red);
});
part("bio_syringe", () => {
    dock();
    lead(steel, 15, 18, 23, 21, 27, 17, 27, 12, 24, 9, 19, 9);
    lead(cherry, 17, 20, 22, 17, 22, 12, 18, 10);
    rod(6, 20, 20, 6, iron, 4, steel);
    line(4, 26, 11, 19, cold);
    rod(9, 16, 17, 8, teal, 5, silver);
    line(12, 17, 18, 11, blue, 2);
    for (let i = 0; i < 3; i++) line(12 + i * 2, 16 - i * 2, 13 + i * 2, 17 - i * 2, iron);
    rod(15, 6, 22, 13, slate, 2, silver);
});
part("bio_digestion", () => {
    dock();
    bevel(6, 8, 20, 15, iron, teal, deep);
    for (let x of [10, 16, 22]) {
        ring(x, 12, 3, 5, rose, pearl);
        oval(x, 13, 2, 3, cherry);
        dash(x - 1, 10, 3, rose);
    }
    trail(honey, 9, 16, 9, 19, 13, 19, 13, 17, 17, 17, 17, 20, 22, 20, 22, 17);
});
part("bio_metabolics", () => {
    dock();
    lead(copper, 12, 7, 7, 5, 4, 10, 4, 18, 9, 22);
    bevel(7, 8, 19, 15, iron, silver, deep);
    ring(12, 14, 5, 6, ruby, rose);
    arc(12, 14, 3, 4, 112, 260, red);
    cell(18, 7, 7, 15, slate, steel);
    r(19, 12, 5, 5, amber);
    dash(20, 12, 4, gold);
    trail(copper, 11, 14, 12, 18, 15, 19, 21, 19);
});
part("bio_recycler", () => {
    dock();
    bevel(6, 8, 20, 15, slate, steel, deep);
    lead(teal, 20, 18, 24, 15, 24, 8, 18, 5, 8, 8, 7, 15, 11, 19, 15, 16);
    lead(moss, 12, 12, 16, 9, 21, 11, 21, 17, 18, 20, 14, 20);
    hub(13, 13, 4, steel, cold);
    dash(9, 17, 3, blue);
});
part("bio_taste_blocker", () => {
    dock();
    ring(15, 14, 9, 8, steel, silver);
    oval(15, 14, 7, 6, wine);
    for (let x of [10, 14, 18]) {
        r(x, 10, 3, 8, rose);
        dash(x, 11, 3, red);
        dot(x + 1, 13, pearl);
    }
    rails(8, 18, 16, 5, slate, teal, deep);
});
part("bio_gills", () => {
    dock();
    for (let d of [-1, 1]) {
        const x = 15 + d * 6;
        ring(x, 15, 5, 7, iron, steel);
        for (let j = 0; j < 4; j++) line(x - d * 2, 9 + 3 * j, x + d * 3, 11 + 3 * j, teal, 2);
    }
    rails(13, 5, 6, 17, steel, blue, slate);
    dash(14, 10, 4, teal);
    dash(14, 14, 4, teal);
});
batch(
    [
        ["bio_purifier", teal, blue, false],
        ["bio_radscrubber", olive, lichen, true],
    ],
    (c, h, double) => {
        dock();
        if (double) {
            lead(amber, 11, 12, 11, 7, 16, 5, 21, 7, 22, 11);
            for (let x of [6, 17]) {
                cell(x, 9, 9, 13, c, h);
                bars(x + 2, 12, 3, 5, iron, steel);
            }
            tile(10, 15, 11, 5, iron);
            dash(12, 17, 7, gold);
        } else {
            ring(15, 18, 8, 5, iron, teal);
            rails(7, 10, 17, 11, c, h, iron);
            ring(15, 10, 8, 4, steel, silver);
            oval(15, 10, 5, 2, iron);
            vent(9, 14, 5, slate, 1, 5);
        }
    },
);
part("bio_gas_remover", () => {
    dock();
    bevel(7, 11, 18, 12, slate, steel, deep);
    for (const [x, y] of [
        [8, 10],
        [14, 6],
        [20, 10],
    ]) {
        rod(x, 17, x, y, iron, 3, teal);
        ring(x + 1, y, 2, 2, ice, cold);
        dash(x, y, 3, slate);
    }
    r(10, 19, 12, 2, blue);
});
part("bio_scent_mask", () => {
    dock();
    rails(6, 10, 20, 12, iron, steel, deep);
    for (const x of [9, 22]) {
        ring(x, 14, 5, 6, slate, teal);
        for (let y of [11, 14, 17]) dash(x - 3, y, 7, iron);
    }
    tile(13, 6, 6, 14, steel);
    r(14, 8, 4, 6, moss);
    dash(15, 9, 2, lichen);
});
part("bio_evap", () => {
    dock();
    bevel(6, 9, 20, 13, slate, teal, deep);
    for (let j = 0; j < 5; j++) rod(8 + 3 * j, 7, 8 + 3 * j, 14, steel, 1, silver);
    ring(15, 17, 5, 5, iron, steel);
    poly(blue, 15, 12, 19, 18, 16, 20, 13, 20, 12, 18);
    dot(14, 17, cold);
});
part("bio_water_extractor", () => {
    dock();
    lead(steel, 11, 9, 6, 6, 4, 9, 5, 17, 9, 20);
    cell(8, 8, 10, 14, slate, silver);
    r(10, 14, 6, 5, ice);
    for (let i = 0; i < 3; i++) {
        const y = 8 + i * 4;
        lead(teal, 16, 17, 20, y + 2, 26, y);
        dot(27, y, blue);
    }
    ring(16, 17, 4, 4, iron, steel);
    dash(15, 16, 3, teal);
});
part("bio_climate", () => {
    dock();
    bevel(6, 9, 20, 14, slate, steel, iron);
    lead(red, 9, 19, 8, 9, 11, 6, 15, 6, 15, 14);
    lead(blue, 23, 10, 23, 18, 19, 20, 13, 20, 13, 11);
    ring(16, 14, 4, 4, steel, teal);
    arc(16, 14, 3, 3, 80, 270, red);
    arc(16, 14, 3, 3, 271, 439, blue);
});
part("bio_heat_absorb", () => {
    dock();
    rails(6, 9, 20, 13, iron, steel, deep);
    for (let i = 0; i < 4; i++) {
        let x = 7 + i * 5;
        cell(x, 6 + (i % 2) * 2, 5, 14, i < 2 ? rust : slate, i < 2 ? amber : teal);
    }
    lead(copper, 8, 15, 9, 18, 23, 18, 24, 15);
});
part("bio_heatsink", () => {
    dock();
    rails(5, 13, 22, 9, iron, steel, deep);
    for (let j = 0; j < 5; j++) {
        const x = 6 + 4 * j,
            y = 5 + Math.abs(2 - j) * 2;
        rails(x, y, 4, 20 - y, slate, teal, iron);
        r(x + 1, y + 2, 1, 17 - y, steel);
    }
    dash(6, 19, 20, copper);
    dash(7, 20, 17, amber);
});

// Retractable tools and emitters. No muzzle effects, illumination or charges
// floating above the pickup. The glints belong to glass and polished metal.
part("bio_blade", () => {
    dock(6, 20, 14);
    bevel(5, 14, 15, 10, slate, teal, deep);
    poly(ink, 8, 17, 20, 5, 29, 3, 27, 10, 15, 21);
    poly(silver, 10, 17, 20, 6, 28, 4, 26, 9, 15, 20);
    poly(steel, 11, 18, 26, 6, 25, 9, 15, 20);
    line(10, 17, 20, 7, cold);
    line(20, 7, 26, 5, cold);
    rod(8, 14, 16, 21, iron, 2, teal);
    dash(7, 20, 4, amber);
});
part("bio_claws", () => {
    dock();
    rails(7, 15, 17, 9, slate, steel, deep);
    for (let x of [6, 12, 18]) {
        poly(ink, x, 19, x + 1, 11, x + 8, 3, x + 6, 10, x + 4, 20);
        poly(steel, x + 1, 17, x + 2, 11, x + 7, 5, x + 4, 13, x + 3, 19);
        line(x + 2, 11, x + 6, 6, cold);
        line(x + 1, 17, x + 2, 11, silver);
        tile(x, 16, 6, 5, iron);
        dash(x + 1, 17, 4, teal);
    }
});
part("bio_razors", () => {
    dock();
    bevel(4, 12, 24, 11, slate, steel, deep);
    for (let i = 0; i < 5; i++) {
        const x = 5 + i * 4,
            y = 5 + Math.abs(2 - i) * 2;
        poly(ink, x + 2, y, x + 5, y + 5, x + 4, 16, x, 16, x, y + 5);
        poly(silver, x + 2, y + 2, x + 4, y + 5, x + 3, 15, x + 1, 15, x + 1, y + 5);
        r(x + 1, y + 4, 1, 11 - y, pearl);
        r(x + 1, 16, 2, 4, iron);
    }
    dash(8, 20, 15, teal);
});
part("bio_surgical_razor", () => {
    dock();
    rails(7, 17, 18, 7, teal, blue, iron);
    for (const [x, d] of [
        [8, 1],
        [15, 0],
        [22, -1],
    ]) {
        rod(x, 18, x - d * 2, 10, iron, 2, steel);
        poly(ink, x - d * 2 - 1, 12, x - d * 2 - 1, 5, x - d * 2 + 4, 2, x - d * 2 + 3, 10);
        r(x - d * 2, 6, 2, 6, silver);
        line(x - d * 2, 7, x - d * 2 + 2, 4, pearl);
        hub(x, 17, 2, slate, silver);
    }
    dash(10, 21, 10, steel);
});
part("bio_monowire", () => {
    dock();
    lead(silver, 17, 14, 26, 12, 27, 9, 24, 5, 16, 5, 14, 8);
    ring(14, 15, 9, 9, slate, silver);
    for (const [r, c] of [
        [7, iron],
        [6, teal],
        [4, silver],
    ])
        arc(14, 15, r, r, 0, 360, c);
    hub(14, 15, 3, iron, honey);
    rails(21, 11, 6, 9, steel, silver, slate);
    dash(22, 14, 4, teal);
});
part("bio_tools", () => {
    dock();
    rod(13, 16, 6, 8, steel, 2, silver);
    rod(6, 11, 10, 7, slate, 4, teal);
    rod(15, 16, 15, 6, iron, 2, silver);
    r(15, 4, 2, 3, teal);
    rod(17, 17, 24, 9, slate, 2, silver);
    ring(24, 8, 3, 4, steel, silver);
    r(23, 4, 3, 5, deep);
    bevel(6, 13, 20, 11, iron, steel, deep);
    dash(10, 17, 12, amber);
    hub(10, 18, 2, steel, cold);
});
batch(
    [
        ["bio_laser", ruby, red, "lens"],
        ["bio_lockpick", steel, honey, "picks"],
        ["bio_fingerhack", jade, mint, "pads"],
        ["bio_lighter", rust, amber, "igniter"],
    ],
    (c, h, form) => {
        dock(7, 20, 13);
        bevel(6, 14, 15, 10, iron, steel, deep);
        rod(10, 15, 18, 7, slate, 6, steel);
        rod(11, 14, 17, 8, c, 4, h);
        rod(8, 14, 14, 20, steel, 2, teal);
        if (form === "lens") {
            lens(21, 9, 5, c, h);
            arc(21, 9, 2, 2, 30, 150, red);
        } else if (form === "picks") {
            rod(19, 9, 23, 5, silver);
            rod(21, 12, 26, 8, steel);
            r(25, 6, 2, 3, silver);
        } else if (form === "pads") {
            rails(17, 5, 10, 9, pine, teal, pineDark);
            pad(18, 3, 4);
            r(19, 8, 6, 4, ink);
            dot(20, 9, mint);
        } else {
            tile(18, 7, 8, 7, slate);
            rod(18, 6, 21, 9, steel, 1, silver);
            hub(24, 7, 3, steel, honey);
            dash(20, 11, 5, amber);
        }
    },
);
part("bio_shotgun", () => {
    dock();
    rod(7, 16, 17, 6, iron, 7, steel);
    rails(6, 15, 16, 9, slate, silver, iron);
    tile(9, 17, 9, 5, deep);
    dash(10, 18, 6, copper);
    ring(20, 10, 6, 6, steel, silver);
    ring(20, 10, 4, 4, deep);
    arc(20, 10, 3, 3, 178, 274, slate);
    dash(23, 15, 4, red);
});
part("afs_bio_missiles", () => {
    dock();
    bevel(5, 10, 22, 13, pine, moss, pineDark);
    ring(16, 12, 8, 8, iron, steel);
    ring(16, 12, 6, 6, steel, silver);
    oval(16, 12, 4, 4, ink);
    radial(16, 12, 5, 5, 6, (x, y) => dot(x, y, honey));
    for (let x of [5, 23]) tile(x, 10, 4, 9, olive);
    dash(10, 21, 12, amber);
});
part("bio_emp_armgun", () => {
    dock();
    rod(8, 16, 18, 7, iron, 6, steel);
    for (let j = 0; j < 4; j++) rod(7 + 3 * j, 14 - 3 * j, 14 + 3 * j, 21 - 3 * j, slate, 2, ice);
    hub(23, 9, 4, teal, cold);
    rails(6, 19, 12, 5, iron, teal, deep);
    dash(9, 21, 5, steel);
});
part("bio_railgun", () => {
    dock();
    for (let [x, y] of [
        [5, 15],
        [11, 21],
    ]) {
        rod(x, y, x + 12, y - 11, iron, 4, steel);
        for (let j = 0; j < 4; j++) line(x + 2 + 3 * j, y - 3 * j, x + 4 + 3 * j, y - 3 * j + 2, copper);
        line(x, y + 1, x + 12, y - 10, ice);
    }
    rails(6, 18, 12, 6, slate, silver, deep);
    dash(9, 21, 7, teal);
});
part("bio_shock", () => {
    dock();
    bevel(7, 12, 18, 11, slate, teal, deep);
    for (let x of [8, 19]) {
        rod(x + 1, 7, x + 1, 16, steel, 3, silver);
        ring(x + 2, 7, 3, 3, teal, cold);
        coil(x, 13, 5, 6, copper, honey);
    }
    dash(11, 20, 10, amber);
});
part("bio_chain_lightning", () => {
    dock();
    ring(15, 15, 8, 8, slate, steel);
    oval(15, 15, 6, 6, iron);
    for (let [x, y] of [
        [8, 15],
        [22, 15],
        [15, 8],
    ]) {
        rod(14, 15, x, y, copper, 2, honey);
        ring(x, y, 4, 4, slate, silver);
        oval(x, y, 2, 2, ice);
        dot(x - 1, y - 1, cold);
    }
    hub(15, 17, 2, steel, cold);
});
part("bio_magnet", () => {
    dock();
    arc(15, 14, 7, 7, 0, 180, ink, 4);
    arc(15, 14, 7, 7, 0, 180, slate, 3);
    arc(15, 14, 6, 6, 0, 180, steel, 2);
    for (let x of [6, 20]) {
        rails(x, 7, 6, 12, x === 6 ? cherry : ice, x === 6 ? red : blue, iron);
        tile(x, 5, 6, 5, silver);
    }
    dash(13, 19, 6, copper);
});
batch(
    [
        ["bio_resonator", steel, amber, true],
        ["bio_shockwave", slate, teal, false],
    ],
    (c, h, cone) => {
        dock();
        if (cone) {
            bevel(7, 8, 17, 15, slate, teal, deep);
            rod(11, 12, 19, 12, iron, 6, steel);
            ring(19, 14, 7, 8, c, h);
            ring(19, 14, 5, 6, iron, steel);
            oval(19, 14, 2, 3, h);
        } else {
            for (let [x, y] of [
                [15, 11],
                [15, 16],
                [15, 20],
            ].reverse()) {
                ring(x, y, 10, 4, c, h);
                oval(x, y, 7, 2, iron);
                dash(x - 4, y, 8, teal);
            }
            oval(15, 10, 4, 2, silver);
        }
    },
);
part("bio_minirose", () => {
    dock();
    hex(15, 14, 10, iron, steel);
    radial(15, 14, 6, 6, 6, (x, y) => {
        ring(x, y, 3, 3, ruby, rose);
        dot(x, y, red);
    });
    hex(15, 14, 4, slate, silver);
    oval(15, 14, 2, 2, gold);
});

// Photonics, timing plates and anomalous-field assemblies.
part("bio_flashlight", () => {
    dock();
    bevel(6, 10, 20, 13, iron, steel, deep);
    ring(15, 13, 8, 8, steel, silver);
    ring(15, 13, 6, 6, teal, blue);
    oval(15, 13, 4, 4, bone);
    r(13, 11, 5, 4, gold);
    dash(13, 11, 4, cold);
    r(7, 15, 2, 4, slate);
});
part("bio_flashbang", () => {
    dock();
    bevel(4, 9, 24, 14, slate, silver, iron);
    tile(6, 11, 10, 9, deep);
    vent(7, 12, 3, teal, 2, 7, 3);
    ring(21, 14, 5, 6, steel, silver);
    for (const [x, y] of [
        [19, 11],
        [22, 11],
        [19, 15],
        [22, 15],
    ])
        r(x, y, 2, 3, bone);
    dash(10, 21, 11, steel);
});
part("bio_tattoo_led", () => {
    dock();
    poly(ink, 5, 10, 14, 6, 27, 9, 25, 22, 15, 21, 6, 23);
    poly(iron, 6, 11, 14, 7, 26, 10, 24, 21, 15, 20, 7, 22);
    for (let i = 0; i < 5; i++) {
        let x = 8 + i * 3,
            y = 9 + Math.abs(2 - i);
        for (let j = 0; j < 3; j++) r(x, y + j * 3, 2, 2, [blue, violet, rose][j]);
    }
    dash(21, 11, 4, teal);
});
part("bio_cloak", () => {
    dock();
    rails(7, 8, 18, 14, slate, teal, deep);
    for (let [x, y] of [
        [9, 11],
        [18, 11],
        [14, 17],
        [23, 17],
    ]) {
        hex(x, y, 4, iron, steel);
        hex(x, y, 2, teal, blue);
        dot(x, y - 1, cold);
    }
});
part("bio_night", () => {
    dock();
    ring(15, 14, 10, 9, navy, teal);
    oval(15, 14, 8, 8, ink);
    arc(15, 14, 7, 7, 86, 270, violet);
    arc(16, 13, 6, 6, 84, 246, lilac);
    arc(17, 13, 6, 6, 135, 274, ink);
    dash(18, 18, 3, slate);
});
part("bio_time_freeze", () => {
    dock();
    rails(11, 4, 10, 7, navy, lilac, deep);
    ring(15, 14, 9, 9, plum, lilac);
    ring(15, 14, 7, 7, navy);
    radial(15, 14, 6, 6, 12, (x, y) => dot(x, y, blue));
    trail(cold, 15, 9, 15, 14, 19, 16);
    dot(15, 14, gold);
});
part("bio_probability_travel", () => {
    dock();
    bevel(5, 9, 22, 13, iron, teal, deep);
    ring(12, 13, 6, 8, plum, lilac);
    oval(12, 13, 4, 6, deep);
    ring(19, 14, 6, 8, violet, lilac);
    oval(19, 14, 4, 6, iron);
    arc(12, 13, 5, 7, 277, 406, lilac);
    line(9, 15, 21, 12, ice);
    studs(cold, 9, 15, 21, 12);
});
part("bio_teleport", () => {
    dock();
    hex(15, 14, 10, slate, blue);
    hex(15, 14, 8, navy, teal);
    hex(15, 14, 6, violet, lilac);
    hex(15, 14, 4, deep, slate);
    hex(15, 14, 2, ice, blue);
});
part("bio_portal_tap", () => {
    dock();
    lead(violet, 8, 18, 5, 12, 9, 6, 20, 5, 24, 11);
    rails(6, 13, 20, 10, navy, teal, deep);
    ring(13, 13, 7, 7, slate, blue);
    arc(13, 13, 5, 5, 0, 360, violet);
    arc(13, 13, 3, 3, 0, 290, lilac);
    tile(19, 11, 8, 8, iron);
    vent(20, 13, 3, ice, 1, 4, 2);
});

// Faulty removals reuse the same anatomy with darker metal, split casings,
// recessed solder and a visibly incomplete contact bank. No warning badges.
function breach(x, y) {
    trail(ink, x, y, x - 2, y + 3, x + 1, y + 2, x - 1, y + 6);
    dash(x - 2, y + 4, 2, rust);
    dot(x, y + 2, copper);
}
function damaged(x = 10) {
    dock(x, 20, 12, tread, slate);
    r(x + 3, 23, 2, 3, ink);
    r(x + 7, 24, 1, 2, iron);
    trail(copper, x + 8, 22, x + 11, 23, x + 13, 26);
    dot(x + 14, 26, honey);
}
function fray(x, y, d = 1) {
    lead(copper, x, y, x + d * 3, y - 4, x + d * 5, y - 4, x + d * 7, y - 2);
    trail(cherry, x, y + 2, x + d * 4, y + 1, x + d * 6, y - 1);
    dot(x + d * 7, y - 1, honey);
}
part("bio_ankles", () => {
    damaged();
    for (const [x, y] of [
        [6, 10],
        [16, 8],
    ]) {
        rod(x, y, x + 2, 19, iron, 4, steel);
        hub(x + 1, y, 3, slate, steel);
        rod(x + 2, 18, x + 7, 20, slate, 3, steel);
        breach(x + 3, y + 3);
    }
});
part("bio_deformity", () => {
    damaged();
    for (let [x, y, c] of [
        [14, 8, iron],
        [7, 14, steel],
        [15, 16, slate],
    ]) {
        poly(ink, x - 2, y + 1, x + 2, y - 4, x + 9, y - 1, x + 7, y + 6, x + 2, y + 8);
        poly(c, x - 1, y + 1, x + 2, y - 3, x + 8, y, x + 6, y + 5, x + 2, y + 7);
        dash(x + 1, y, 4, teal);
        breach(x + 2, y);
    }
});
batch(
    [
        ["bio_dis_acid", moss, lichen],
        ["bio_leaky", copper, amber],
    ],
    (c, h) => {
        damaged();
        rails(8, 8, 15, 15, iron, steel, deep);
        for (let x of [9, 16]) {
            cell(x, 8, 7, 13, slate, steel);
            breach(x + 3, 10);
        }
        rod(6, 8, 22, 13, steel, 2);
        r(8, 15, 3, 4, c);
        oval(7, 19, 2, 2, c);
        dot(7, 18, h);
        if (c === copper) fray(18, 12);
        else {
            dash(17, 17, 4, h);
            dot(19, 18, c);
        }
    },
);
part("bio_dis_shock", () => {
    damaged();
    bevel(7, 10, 18, 13, iron, steel, deep);
    fray(14, 13, -1);
    fray(17, 12);
    tile(10, 15, 12, 6, deep);
    vent(11, 16, 3, copper, 2, 3);
    breach(16, 15);
});
part("bio_drain", () => {
    damaged();
    lead(steel, 9, 18, 5, 13, 7, 7, 12, 5, 20, 7, 23, 14);
    cell(8, 9, 8, 13, slate, steel);
    cell(16, 8, 7, 14, iron, slate);
    dash(10, 17, 4, copper);
    dash(18, 17, 4, cherry);
    breach(15, 10);
    fray(19, 16);
});
part("bio_itchy", () => {
    damaged();
    poly(ink, 4, 17, 9, 7, 12, 10, 17, 4, 20, 10, 25, 9, 23, 20, 17, 24, 9, 21);
    poly(slate, 6, 16, 9, 9, 12, 13, 17, 6, 19, 12, 23, 10, 22, 19, 17, 23, 10, 20);
    for (let x of [9, 13, 17]) line(x, 19, x + 3, 11, iron);
    breach(16, 11);
});
part("bio_glowy", () => {
    damaged();
    hex(15, 15, 9, slate, steel);
    ring(15, 14, 6, 6, pine, moss);
    oval(15, 14, 4, 4, mint);
    dash(13, 11, 4, lichen);
    breach(18, 8);
    fray(11, 17, -1);
});
part("bio_noise", () => {
    damaged();
    bevel(6, 10, 19, 13, tread, steel, iron);
    ring(14, 14, 8, 8, slate, steel);
    ring(14, 14, 5, 5, iron, teal);
    for (let y of [11, 14, 17]) dash(10, y, 9, deep);
    breach(15, 11);
    fray(20, 15);
});
part("bio_nostril", () => {
    damaged();
    poly(ink, 6, 19, 12, 6, 19, 6, 25, 19, 19, 23, 11, 23);
    poly(steel, 7, 19, 13, 7, 18, 7, 24, 19, 19, 22, 11, 22);
    line(14, 9, 11, 15, silver);
    for (let x of [11, 20]) {
        ring(x, 18, 3, 3, slate);
        oval(x, 19, 2, 2, deep);
    }
    breach(18, 7);
});
part("bio_pokedeye", () => {
    damaged();
    ring(14, 14, 9, 8, steel, slate);
    lens(14, 14, 6, slate, teal);
    breach(14, 9);
    line(16, 11, 21, 6, copper, 2);
    fray(19, 15);
});
part("bio_trip", () => {
    damaged();
    rails(6, 12, 18, 11, slate, steel, deep);
    for (let x of [10, 21]) {
        lens(x, 14, 5, slate, teal);
        dot(x + 1, 13, copper);
        r(x + 1, 16, 3, 2, steel);
    }
    breach(18, 9);
    breach(10, 11);
});
batch(
    [
        ["bio_power_weakness", false],
        ["bio_shakes", true],
    ],
    (shakes) => {
        damaged();
        bevel(6, 9, 20, 14, shakes ? slate : pineDark, steel, deep);
        tile(9, 12, 13, 9, iron);
        vent(10, 13, 4, steel, 2, 6);
        if (shakes) {
            fray(18, 10);
            trail(cherry, 9, 17, 14, 15, 21, 20);
            breach(16, 13);
        } else {
            fray(12, 10, -1);
            r(12, 14, 4, 4, ink);
            breach(19, 11);
        }
    },
);
part("bio_sleepy", () => {
    damaged();
    rails(8, 11, 16, 11, slate, steel, iron);
    cell(9, 6, 8, 15, plum, steel);
    fray(18, 16);
    r(11, 14, 4, 5, rust);
    breach(13, 10);
});
part("bio_spasm", () => {
    damaged();
    for (let x of [7, 15]) {
        rod(x, 10, x + 3, 18, iron, 5, steel);
        hub(x + 1, 11, 3, slate, copper);
        coil(x + 2, 14, 6, 6, iron, teal);
    }
    breach(12, 13);
    fray(17, 10);
});
part("bio_stiff", () => {
    damaged();
    lead(steel, 12, 20, 7, 18, 5, 10, 12, 6, 17, 9, 21, 7, 26, 11, 25, 18, 16, 21);
    lead(copper, 9, 8, 15, 12, 21, 9, 23, 14, 16, 18);
    rails(10, 17, 13, 6, iron, steel, deep);
    breach(17, 17);
});
part("bio_thumbs", () => {
    damaged();
    for (const [x, d] of [
        [6, 1],
        [22, -1],
    ]) {
        rod(x, 9, x + d * 2, 17, slate, 4, steel);
        rod(x + d * 2, 17, x + d * 5, 18, iron, 3, steel);
        hub(x + 1, 9, 3, steel, silver);
        breach(x + 1, 9);
    }
});
part("bio_voice", () => {
    damaged();
    ring(15, 16, 8, 7, tread, steel);
    rails(9, 7, 13, 13, slate, steel, deep);
    bars(11, 9, 3, 9, iron, teal);
    breach(14, 10);
    fray(19, 15);
});
part("bio_grossfood", () => {
    damaged();
    ring(15, 14, 9, 8, iron, steel);
    oval(15, 14, 6, 5, pineDark);
    vent(11, 11, 3, olive, 2, 8);
    breach(19, 9);
    fray(10, 16, -1);
});
part("bio_sleep_shutdown", () => {
    damaged();
    bevel(7, 7, 18, 16, slate, steel, deep);
    tile(9, 9, 13, 11, iron);
    r(11, 11, 9, 7, deep);
    trace(10, 17, plum, 13, 13, 17, 17, 20, 12);
    breach(14, 8);
    fray(20, 11);
});

// Hub 01 parts. Jade rails and a pearl ceramic rim repeat across the clinical
// hardware. Mission inventory stays separate from the five finished implants.
part("bio_hub_adaptive_matrix", () => {
    dock(9, 20, 14, jade, blue);
    shield(5, 4, 22, 21, teal, cold, jade);
    for (const [x, y] of [
        [11, 10],
        [19, 10],
        [8, 15],
        [15, 15],
        [22, 15],
        [15, 20],
    ]) {
        hex(x, y, 3, pineDark, mint);
        hex(x, y, 2, jade, blue);
    }
});
part("bio_hub_neural_overdrive", () => {
    dock(9, 20, 14, jade, blue);
    for (let [x, d] of [
        [8, -1],
        [23, 1],
    ]) {
        lead(teal, x, 15, x + 3 * d, 12, x + 2 * d, 8, x, 6);
        r(x, 5, 2, 3, pearl);
    }
    bevel(7, 7, 18, 16, jade, pearl, deep);
    tile(9, 9, 14, 12, iron);
    for (let j = 0; j < 3; j++) trail(blue, 11 + j * 3, 12, 13 + j * 3, 14, 11 + j * 3, 17);
    dash(13, 19, 6, mint);
});
part("bio_hub_regenerative_matrix", () => {
    dock(9, 20, 14, jade, blue);
    ring(15, 14, 10, 9, jade, cold);
    ring(15, 14, 8, 7, iron, teal);
    for (let [x, y] of [
        [11, 10],
        [19, 10],
        [11, 18],
        [19, 18],
    ])
        oval(x, y, 2, 2, mint);
    r(14, 9, 3, 11, pearl);
    r(10, 13, 11, 3, pearl);
    r(15, 11, 1, 7, bone);
    dash(12, 14, 7, bone);
});
part("bio_hub_bioelectric_accumulator", () => {
    dock(8, 20, 16, jade, blue);
    bevel(5, 7, 22, 16, steel, pearl, iron);
    for (let x of [6, 13, 20]) {
        cell(x, 6, 6, 16, jade, mint);
        r(x + 1, 11, 4, 7, teal);
        dash(x + 1, 14, 4, iron);
        dash(x + 1, 17, 4, iron);
    }
    tile(11, 9, 10, 12, iron);
    poly(gold, 16, 10, 19, 10, 16, 14, 19, 14, 12, 20, 14, 15, 12, 15);
});
part("bio_hub_gravitic_repulsor", () => {
    dock(9, 20, 14, jade, blue);
    for (let [x, y] of [
        [15, 18],
        [15, 13],
        [15, 8],
    ]) {
        ring(x, y, 10, 4, jade, blue);
        oval(x, y, 7, 2, deep);
        dash(x - 4, y + 2, 8, mint);
    }
    oval(15, 8, 4, 2, lilac);
    dash(13, 7, 4, pearl);
    for (let x of [5, 23]) rails(x, 10, 4, 12, teal, silver, iron);
});
part("hub_cbm_calibration_case", () => {
    hollow(10, 5, 12, 9, steel, silver);
    bevel(4, 10, 24, 16, whiteCase, pearl, slate);
    r(6, 16, 20, 3, jade);
    for (let x of [7, 22]) {
        tile(x, 14, 4, 6, steel);
        dash(x + 1, 15, 2, silver);
    }
    tile(12, 12, 8, 10, cold);
    r(15, 13, 2, 8, jade);
    r(13, 16, 6, 2, jade);
});
part("hub_cbm_military_specs", () => {
    panel(9, 6, 16, 19, iron, teal, deep);
    panel(6, 8, 17, 18, olive, lichen, pineDark);
    r(8, 10, 12, 12, silver);
    for (let y of [12, 15, 18]) dash(9, y, y === 18 ? 5 : 9, slate);
    r(5, 13, 19, 3, pineDark);
    ring(17, 15, 3, 3, copper, amber);
    dash(16, 14, 3, honey);
});
part("hub_cbm_experimental_archive", () => {
    bevel(8, 6, 16, 20, iron, steel, deep);
    tile(11, 8, 11, 6, teal);
    dash(12, 9, 9, blue);
    dash(15, 11, 4, slate);
    tile(10, 15, 12, 10, deep);
    vent(12, 18, 4, amber, 1, 5, 2);
    dash(12, 16, 7, steel);
    r(7, 9, 2, 7, copper);
});
part("hub_cbm_polymer_unit", () => {
    hollow(3, 6, 26, 20, slate, steel);
    rails(6, 12, 20, 12, whiteCase, pearl, iron);
    cell(9, 9, 7, 12, jade, mint);
    tile(17, 14, 7, 7, slate);
    dash(18, 15, 5, blue);
    dash(18, 19, 3, honey);
    r(7, 7, 2, 13, teal);
    dash(8, 22, 15, jade);
});
part("hub_cbm_neural_interface", () => {
    bevel(4, 7, 24, 18, teal, silver, slate);
    tile(6, 10, 20, 12, iron);
    for (let x of [8, 21]) vent(x, 12, 2, silver, 1, 8, 2);
    ring(15, 15, 5, 5, jade, mint);
    ring(15, 15, 3, 3, navy, ice);
    dash(14, 14, 3, blue);
    vent(11, 21, 5, honey, 1, 3, 2);
});
part("hub_cbm_tissue_stabilizer", () => {
    rails(5, 19, 22, 7, steel, silver, slate);
    ring(15, 19, 8, 3, teal, steel);
    tile(7, 8, 17, 13, iron);
    r(8, 8, 15, 10, slate);
    r(9, 9, 2, 10, teal);
    r(21, 9, 1, 9, blue);
    ring(15, 8, 9, 4, steel, cold);
    oval(15, 8, 7, 2, teal);
    dash(12, 7, 7, silver);
    line(12, 15, 15, 12, teal);
    dash(10, 21, 11, mint);
    dot(23, 22, amber);
});
part("hub_cbm_conversion_assembly", () => {
    bevel(5, 10, 22, 15, slate, teal, deep);
    for (let x of [7, 18]) {
        rails(x, 7, 7, 14, steel, cold, slate);
        tile(x - 1, 5, 9, 6, x === 7 ? cherry : iron);
        coil(x, 13, 5, 7, copper, amber);
    }
    dash(9, 22, 14, mint);
});
part("hub_cbm_containment_assembly", () => {
    hollow(3, 6, 26, 20, slate, teal);
    for (let y of [19, 14, 9]) {
        ring(15, y, 8, 4, navy, violet);
        oval(15, y, 6, 2, deep);
        dash(10, y + 2, 8, lilac);
    }
    for (let x of [5, 23]) {
        rails(x, 5, 4, 22, steel, silver, iron);
        studs(ink, x + 1, 7, x + 1, 24);
    }
    r(19, 9, 6, 8, silver);
    dash(20, 11, 4, jade);
    dash(20, 14, 4, slate);
});

finish(15);
