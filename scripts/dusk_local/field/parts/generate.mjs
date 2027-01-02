// Cataclysm: Fault Lines • Dusk vehicle salvage pickups, 32px. Run from the checkout root.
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
const stem = "parts";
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
    oak = "#71412f",
    steel = "#72969c",
    iron = "#2f4d60",
    cherry = "#c34f42",
    plum = "#985670",
    rubber = "#182f3d",
    tread = "#213d4f",
    copper = "#c47a50",
    mint = "#89c695",
    carbon = "#314451",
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
function gauge(x, y, rx, ry, d = teal, h = cold) {
    ring(x, y, rx, ry, d, h);
    trail(ink, x - 1, y + 1, x + 1, y - 1);
    dot(x, y, red);
}

// Tires face left. Wide and armored tires expose their tread, bike and cart wheels
// retain the open space between their spokes.
function hub(x, y, a, c = steel, h = silver, n = 5) {
    ring(x, y, a, a, c, h);
    if (a > 3) radial(x, y, a - 2, a - 2, n, (u, v) => dot(u, v, ink), 0.05);
    r(x - 1, y - 1, 3, 3, deep);
    dash(x - 1, y - 1, 2, h);
}
function tire(x, y, a, b, width, face, rim, knobby = 0) {
    if (width > 0) {
        ring(x + width, y, a, b, face, slate);
        r(x, y - b - 1, width, 2 * b + 3, ink);
        r(x, y - b, width, 2 * b + 1, face);
        dash(x, y - b, width, slate);
        if (knobby)
            for (let z = x; z <= x + width; z += 3) {
                arc(z, y, a, b, -70, 60, ink, 1);
                for (let j = -2; j < 3; j++) {
                    const u = Math.round(z + a * Math.cos(0.42 * j)),
                        v = Math.round(y + b * Math.sin(0.42 * j));
                    line(u - 1, v - 1, u + 1, v, knobby === 2 ? steel : slate);
                }
            }
        else {
            arc(x + width - 1, y, a, b, -85, 85, iron);
            arc(x + width - 2, y, a, b, -67, -24, slate);
        }
    }
    ring(x, y, a, b, face, steel);
    arc(x, y, a - 1, b - 1, 180, 241, slate);
    if (knobby) radial(x, y, a, b, 14, (u, v) => r(u - 1, v - 1, 2, 2, knobby === 2 ? steel : slate));
    ring(x, y, a - 3, b - 3, rim, teal);
    oval(x, y, a - 4, b - 4, iron);
    radial(x, y, a - 5, b - 5, 5, (u, v) => line(x, y, u, v, rim, 1), 0.05);
    oval(x, y, 1, 1, silver);
}
batch(
    [
        ["wheel_slick", 12, 7, 10, 7, rubber, steel, 0],
        ["wheel_armor", 12, 8, 10, 7, carbon, moss, 2],
        ["wheel_barrow", 14, 7, 7, 3, rubber, cherry, 0],
        ["wheel_wide", 12, 8, 10, 7, tread, silver, 0],
        ["wheel_wide_or", 12, 8, 10, 7, tread, steel, 1],
        ["wheel_motorbike", 14, 9, 10, 3, iron, teal, 0],
        ["wheel_motorbike_or", 14, 9, 10, 3, rubber, silver, 1],
    ],
    (x, a, b, w, c, h, t) => tire(x, 16, a, b, w, c, h, t),
);

function spoked(x, y, radius, edge, middle, h, rays, width = 1, knobby = false) {
    const a = radius;
    for (const [t, col] of [
        [a + 1, ink],
        [a - 2, ink],
        [a, edge],
        [a - 1, middle],
    ])
        arc(x, y, t, t, 0, 360, col);
    arc(x, y, a, a, 187, 320, h);
    if (knobby) radial(x, y, a, a, 16, (u, v) => r(u - 1, v - 1, 2, 2, slate));
    radial(x, y, a - 2, a - 2, rays, (u, v) => line(x, y, u, v, middle, width));
    hub(x, y, 2, middle, h);
}
part("wheel_bicycle_or", () => spoked(15, 15, 11, rubber, steel, silver, 12, 1, true));
part("wheel_wheelchair", () => {
    spoked(19, 15, 9, deep, iron, teal, 8);
    spoked(12, 17, 9, iron, silver, cold, 8);
});
part("hand_rims", () => {
    for (const [x, y] of [
        [18, 14],
        [12, 18],
    ]) {
        arc(x, y, 9, 9, 0, 360, ink);
        arc(x, y, 8, 8, 0, 360, ink);
        arc(x, y, 7, 7, 0, 360, ink);
        arc(x, y, 8, 8, 0, 360, steel);
        arc(x, y, 8, 8, 188, 285, cold);
    }
});
batch(
    [
        ["wheel_wood", wood, amber],
        ["wheel_wood_b", steel, silver],
    ],
    (c, h) => {
        spoked(15, 15, 11, c, oak, h, 8, 2);
        arc(15, 15, 11, 11, 0, 360, c);
        radial(15, 15, 9, 9, 8, (u, v) => line(15, 15, u, v, wood));
        ring(15, 15, 3, 3, wood, honey);
        dot(15, 15, h);
        arc(15, 15, 11, 11, 190, 310, h);
    },
);
part("wheel_metal", () => {
    ring(17, 16, 10, 10, iron, steel);
    ring(14, 16, 10, 10, slate, silver);
    ring(14, 16, 7, 7, iron, steel);
    radial(14, 16, 5, 5, 6, (u, v) => oval(u, v, 1, 1, ink));
    hub(14, 16, 3, steel, cold);
});
function railWheel(x, y, a, b, w) {
    ring(x + w, y, a, b, slate, silver);
    ring(x + w - 1, y, a - 2, b - 2, steel);
    r(x, y - b + 2, w, b * 2 - 3, steel);
    dash(x, y - b + 2, w, silver);
    dash(x, y + b - 2, w, iron);
    ring(x, y, a - 2, b - 2, slate, cold);
    hub(x, y, a - 4, steel, silver);
}
part("wheel_rail", () => railWheel(12, 16, 9, 11, 7));
part("wheel_rail_small_pair", () => {
    railWheel(18, 13, 7, 7, 3);
    railWheel(10, 20, 7, 7, 3);
});
part("hd_steel_drum", () => {
    ring(21, 16, 7, 10, iron, silver);
    r(10, 5, 12, 23, ink);
    r(10, 6, 12, 21, steel);
    dash(10, 6, 12, silver);
    r(10, 21, 12, 6, iron);
    dash(10, 12, 15, silver);
    dash(10, 13, 14, blue);
    ring(10, 16, 7, 10, slate, silver);
    oval(10, 16, 6, 8, deep);
    radial(10, 16, 6, 8, 6, (u, v) => line(10, 16, u, v, steel), 0.08);
    ring(10, 16, 2, 3, steel, cold);
});
batch(
    [
        ["wheel_caster", steel, 1],
        ["wheel_skateboard", amber, 0],
        ["wheel_10", iron, 2],
    ],
    (c, mode) => {
        for (let [x, y] of [
            [10, 12],
            [21, 12],
            [10, 21],
            [21, 21],
        ]) {
            ring(x + 1, y, 4, 4, mode === 0 ? rust : rubber);
            hub(x, y, mode === 0 ? 4 : 3, c, silver);
            if (mode === 1) {
                tile(x - 4, y - 6, 8, 3, silver);
                rod(x + 1, y - 4, x - 1, y - 1, slate, 2, teal);
            }
            if (mode === 2) arc(x, y, 4, 4, 180, 270, steel);
        }
    },
);
part("wheel_tricycle", () => {
    ring(15, 13, 8, 8, deep, teal);
    hub(15, 13, 5, cherry, gold);
    for (let x of [9, 21]) {
        ring(x, 21, 5, 5, rubber, slate);
        hub(x, 21, 3, red, bone);
    }
});
part("makeshift_sled_runners_item", () => {
    for (const y of [13, 21]) {
        rod(4, y, 22, y, oak, 3, honey);
        rod(21, y, 26, y - 5, wood, 2, amber);
        tile(9, y - 3, 4, 4, steel);
        tile(18, y - 3, 4, 4, steel);
    }
});
batch(
    [
        ["tread1", rubber, slate, steel],
        ["tread2", slate, steel, silver],
        ["tread3", iron, pine, moss],
    ],
    (c, h, s) => {
        ring(9, 16, 6, 7, c);
        ring(22, 16, 6, 7, c);
        r(9, 8, 13, 17, ink);
        r(9, 9, 13, 15, c);
        for (let y of [8, 22])
            for (let x = 6; x < 26; x += 4) {
                tile(x, y, 4, 4, h);
                dash(x + 1, y + 1, 2, s);
            }
        for (let x of [5, 25]) {
            r(x, 13, 2, 7, h);
            dash(x, 14, 2, s);
            dash(x, 17, 2, ink);
        }
        for (let x of [9, 16, 23]) hub(x, 17, 3, h, s);
        dash(10, 12, 13, s);
    },
);
batch(
    [
        ["wheel_mount_medium", steel, 7],
        ["wheel_mount_heavy", iron, 9],
    ],
    (c, a) => {
        panel(7, 10, 19, 13, c, silver, deep);
        rod(22, 14, 25, 14, steel, 4, silver);
        ring(13, 16, a, a, c, silver);
        radial(13, 16, a - 2, a - 2, 6, (x, y) => {
            r(x - 1, y - 1, 2, 2, ink);
            dot(x - 1, y - 1, silver);
        });
        hub(13, 16, 3, steel, teal);
    },
);
batch(
    [
        ["wheel_mount_light", steel, silver],
        ["wheel_mount_light_wood", wood, amber],
    ],
    (c, h) => {
        rod(7, 18, 18, 7, c, 7, h);
        for (let j = 0; j < 3; j++) ring(10 + 5 * j, 21 - 5 * j, 1, 1, deep);
        line(10, 23, 23, 10, c);
    },
);
part("wheel_mount_skateboard", () => {
    for (const [x, y] of [
        [4, 10],
        [10, 19],
    ]) {
        rod(x, y, x + 15, y, steel, 2, silver);
        rails(x + 4, y - 3, 10, 8, iron, teal, deep);
        ring(x + 8, y + 1, 2, 2, steel, cold);
    }
});

// Powertrains. Bare castings have empty bores. Complete engines carry a pulley,
// valve covers and exhaust. Blue-gray housings and brass fittings identify diesel.
batch(
    [
        ["engine_block_tiny", 8, 1],
        ["engine_block_small", 12, 2],
        ["engine_block_medium", 16, 3],
        ["engine_block_large", 20, 4],
        ["engine_block_massive", 24, 5],
    ],
    (w, n) => {
        const x = 16 - w / 2,
            y = 13 - n;
        rails(x, y + 4, w, 10 + n, iron, steel, deep);
        poly(
            ink,
            x - 1,
            y + 4,
            x + 2,
            y - 1,
            x + w + 1,
            y - 1,
            x + w + 1,
            y + 6,
            x + w - 2,
            y + 9,
            x - 1,
            y + 9,
        );
        poly(steel, x, y + 4, x + 2, y, x + w, y, x + w, y + 5, x + w - 2, y + 8, x, y + 8);
        dash(x + 2, y, w - 2, silver);
        dash(x, y + 7, w - 2, teal);
        for (let j = 0; j < n; j++) {
            const u = x + 3 + j * 4;
            oval(u + 1, y + 3, 1, 1, ink);
            oval(u, y + 4, 1, 1, ink);
            dash(u - 1, y + 5, 3, slate);
            r(u - 1, y + 9, 2, n + 1, slate);
            dot(u - 1, y + 9, silver);
        }
        tile(x + 1, 22, w - 2, 5, slate);
        dash(x + 3, 23, w - 6, steel);
        if (n > 1) {
            ring(x + 3, y + 10, 2, 2, steel, silver);
            oval(x + 3, y + 10, 1, 1, deep);
        }
        if (n > 3) {
            rod(x + w - 4, y + 6, x + w - 4, y + 11, iron, 2, steel);
            dash(x + w - 5, y + 8, 3, honey);
        }
    },
);
batch(
    [
        ["1cyl_combustion", 0],
        ["1cyl_combustion_large", 2],
    ],
    (d) => {
        const x = 10 - d,
            y = 9 - d;
        rod(18, 14, 24, 14, steel, 3, silver);
        rod(24, 14, 24, 17, iron, 2);
        panel(x + 2, y - 2, 9 + d, 14 + d, iron, steel, deep);
        tile(x + 1, y - 3, 10 + d, 5, cherry);
        dash(x + 2, y - 2, 8 + d, red);
        for (let j = 0; j < 3; j++) dash(x, y + 3 + 2 * j, 13 + d, silver);
        ring(15, 20, 6 + d, 5 + d, slate, silver);
        hub(15, 20, 3, iron, silver);
        r(19, 17, 4, 2, iron);
        dash(19, 17, 4, gold);
    },
);
batch(
    [
        ["i4_combustion", 4, cherry, red],
        ["i6_diesel", 6, slate, gold],
    ],
    (count, c, h) => {
        const x = count === 4 ? 6 : 4,
            y = count === 4 ? 8 : 6,
            w = 32 - 2 * x;
        panel(x + 2, y + 5, w - 4, 21 - y, iron, steel, deep);
        panel(x + 1, y, w - 2, 8, slate, silver, iron);
        rails(x, y - 1, w, 6, c, h, deep);
        for (let i = 0; i < count; i++) {
            const u = x + 2 + (count === 4 ? 4 : 3) * i;
            r(u, y + 3, 2, 3, deep);
            dash(u, y + 3, 2, bone);
            rod(u, y + 7, u + 2, y + 11, steel, 2, silver);
        }
        tile(x + 5, 19, w - 6, 6, slate);
        dash(x + 6, 20, w - 8, steel);
        dash(x + 9, 22, w - 13, h);
        hub(x + 3, 20, 4, slate, teal);
        if (count === 6) {
            tile(23, 10, 6, 7, iron);
            dash(24, 11, 3, gold);
        }
    },
);
part("v2_combustion", () => {
    for (const [x, s] of [
        [7, 1],
        [22, -1],
    ]) {
        rod(x - 1, 8, x + 4 * s - 1, 17, steel, 5);
        rod(x - 2, 9 - s * 2, x + 3, 9 + s * 2, cherry, 2, red);
        for (let j = 0; j < 3; j++) rod(x + j * s, 11 + j * 2 - s, x + 4 + j * s, 11 + j * 2 + s, silver);
    }
    ring(16, 20, 6, 6, iron, steel);
    hub(16, 20, 4, steel, cold);
});
batch(
    [
        ["v6_combustion", 3, cherry, red],
        ["v6_diesel", 3, slate, gold],
        ["v8_combustion", 4, cherry, red],
        ["v8_diesel", 4, slate, gold],
        ["v12_combustion", 6, cherry, red],
        ["v12_diesel", 6, slate, gold],
    ],
    (n, c, h) => {
        const x = 6 - Math.floor(n / 2),
            y = 9 - Math.floor(n / 2);
        panel(8, 13, 16, 13, slate, steel, deep);
        rails(11, y - 1, 10, 7, iron, steel, deep);
        vent(13, y + 1, 3, silver, 1, 3, 2);
        for (let d of [-1, 1]) {
            const ax = d === 1 ? 25 - x : x;
            rod(ax + 1, y + 1, 13 + 3 * d, 16, steel, 6);
            for (let j = 0; j < 3; j++) {
                let u = ax + 1 + d * -j;
                line(u, y + 4 + 2 * j, u + 5, y + 4 + 2 * j, iron);
                line(u, y + 5 + 2 * j, u + 5, y + 5 + 2 * j, j === 0 ? cold : teal);
            }
            const u = d === 1 ? 28 - x - n : x - 1;
            rails(u, y, n + 4, 6, c, h, iron);
            dash(u + 2, y + 3, n, h);
            if (n === 4) {
                dot(u + 2, y + 3, steel);
                dot(u + 5, y + 3, steel);
            }
            if (n === 6) {
                rod(u + 1, y - 2, u + 6, y - 2, iron, 2, silver);
                vent(u + 2, y + 1, 3, deep, 1, 3, 2);
            }
        }
        if (c === slate) {
            tile(11, 12, 10, 5, steel);
            dash(13, 14, 6, h);
        } else {
            line(10, 13, 15, 16, iron, 2);
            line(21, 13, 16, 16, iron, 2);
        }
        ring(15, 20, 5, 5, iron, teal);
        hub(15, 20, 3, slate, cold);
        ring(21, 17, 2, 2, c, h);
        if (n === 6) {
            rails(11, 7, 10, 7, iron, steel, deep);
            vent(13, 9, 3, teal, 1, 3, 2);
        }
        if (n >= 4) {
            ring(9, 19, 2, 2, steel, silver);
            dot(9, 19, ink);
        }
    },
);
batch(
    [
        ["motor_large", iron, steel, teal],
        ["motor_enhanced", slate, teal, blue],
        ["motor_super", carbon, amber, gold],
    ],
    (s, c, h) => {
        rod(21, 14, 25, 14, iron, 4, silver);
        panel(11, 8, 14, 16, s, c, deep);
        for (let i = 0; i < 3; i++) dash(15, 11 + i * 4, 9, c);
        rails(12, 5, 9, 5, iron, c, deep);
        dash(14, 7, 4, h);
        ring(11, 16, 8, 8, c, h);
        ring(11, 16, 6, 6, s, c);
        radial(11, 16, 4, 4, 6, (x, y) => r(x, y, 1, 2, deep));
        hub(11, 16, 2, c, silver);
        dash(9, 23, 4, silver);
        tile(16, 23, 8, 4, c);
    },
);
batch(
    [
        ["alternator_motorbike", 6, steel],
        ["alternator_car", 8, teal],
        ["alternator_truck", 9, silver],
    ],
    (a, h) => {
        const x = 14;
        rod(x - a, 22, x + a - 2, 22, iron, 4, steel);
        tile(x + a - 5, 14 - a, 9, 6, slate);
        dot(x + a, 16 - a, cold);
        ring(x + 4, 16, a, a, iron, h);
        for (let j = 0; j < 3; j++) dash(x + a - 2, 12 + j * 3, 6, amber);
        ring(x, 16, a, a, steel, silver);
        radial(x, 16, a - 2, a - 2, 8, (u, v, j, angle) =>
            line(u, v, u + Math.cos(angle - 0.6), v + Math.sin(angle - 0.6), deep, 2),
        );
        ring(x - 1, 16, a - 4, a - 4, slate, h);
        hub(x - 1, 16, 2, iron, cold);
    },
);
part("alternator_bicycle", () => {
    rod(6, 22, 19, 9, iron, 5, steel);
    rod(14, 15, 20, 21, slate, 3, silver);
    ring(21, 10, 4, 4, steel, silver);
    hub(21, 10, 2, iron, silver);
    line(8, 22, 14, 16, copper, 2);
    tile(17, 20, 8, 5, steel);
    dot(20, 22, deep);
});
part("generator_7500w", () => {
    hollow(3, 6, 26, 21, cherry, red);
    panel(5, 10, 16, 13, slate, silver, iron);
    tile(19, 10, 8, 13, steel);
    for (let y = 12; y <= 20; y += 3) dash(20, y, 6, deep);
    ring(11, 16, 6, 6, iron, silver);
    hub(11, 16, 3, slate, silver);
    dash(14, 9, 10, amber);
    r(14, 9, 2, 3, gold);
});
part("steam_watts_small", () => {
    rails(4, 21, 24, 6, slate, teal, deep);
    tile(7, 4, 5, 13, steel);
    tile(6, 4, 7, 4, iron);
    panel(4, 11, 13, 13, iron, steel, deep);
    for (let x of [6, 12]) r(x, 12, 2, 11, copper);
    gauge(10, 15, 3, 3, bone, amber);
    rod(12, 10, 20, 10, copper, 2, amber);
    rod(21, 10, 21, 18, copper, 2, amber);
    spoked(21, 19, 6, deep, steel, silver, 6);
});
batch(
    [
        ["small_turbine_engine", 6, iron, steel],
        ["medium_turbine_engine", 8, slate, teal],
        ["large_turbine_engine", 9, pineDark, pine],
        ["steam_turbine", 9, iron, copper],
        ["jet_thruster", 7, carbon, teal],
        ["vtol_thruster", 8, carbon, ice],
    ],
    (a, c, h) => {
        const jet = c === carbon,
            steam = h === copper;
        if (jet) {
            poly(ink, 14, 10, 27, 5, 29, 8, 28, 22, 24, 24, 14, 22);
            poly(steel, 15, 11, 26, 7, 28, 9, 27, 21, 24, 23, 16, 21);
            for (const y of [11, 14, 17, 20]) dash(21, y, 6, iron);
            if (a === 8) rails(12, 4, 13, 6, slate, teal, deep);
        }
        if (steam) {
            rod(15, 6, 24, 6, copper, 2, honey);
            rod(24, 6, 24, 14, copper, 2, amber);
        }
        panel(11, 15 - a, jet ? 13 : 17, 2 * a + 2, c, steel, deep);
        for (let x = 17; x < (jet ? 24 : 28); x += 4) {
            r(x, 16 - a, 2, a * 2, h);
            r(x, 16 - a, 1, a * 2 - 2, silver);
        }
        ring(11, 16, a - 1, a, steel, silver);
        ring(11, 16, a - 3, a - 2, deep);
        radial(11, 16, a - 3, a - 2, 7, (u, v) => line(11, 16, u, v, h));
        oval(11, 16, 1, 1, silver);
    },
);
part("hover_repulsor", () => {
    ring(16, 19, 12, 7, iron, slate);
    ring(16, 16, 12, 7, teal, blue);
    ring(16, 13, 10, 6, slate, silver);
    ring(16, 13, 7, 4, iron, steel);
    oval(16, 13, 4, 2, blue);
    dash(15, 12, 3, cold);
    for (let x = 8; x < 25; x += 5) r(x, 20, 1, 4, deep);
});

// Seating, instrument clusters and standalone electronics. The screens and lamps
// show unpowered reflective surfaces. The game supplies their lighting.
batch(
    [
        ["seat", slate, teal, iron],
        ["seat_leather", wood, honey, oak],
    ],
    (c, h, s) => {
        rod(11, 6, 14, 11, steel, 4, silver);
        rails(6, 4, 12, 6, c, h, s);
        poly(ink, 5, 10, 20, 10, 23, 20, 20, 24, 8, 23);
        poly(c, 6, 11, 19, 11, 21, 20, 19, 22, 9, 22);
        trail(h, 8, 17, 7, 11, 17, 11);
        for (const x of [11, 16]) line(x, 12, x + 1, 18, s);
        dash(10, 17, 8, c === wood ? h : c);
        tile(9, 21, 15, 6, iron);
        rails(8, 18, 19, 7, c, h, s);
        dash(10, 23, 13, s);
        dash(10, 26, 10, steel);
        tile(6, 19, 5, 5, steel);
        dash(7, 20, 3, red);
    },
);
part("saddle", () => {
    rod(14, 14, 14, 23, iron, 4, silver);
    rod(9, 17, 14, 21, steel, 2);
    rod(21, 15, 17, 19, steel, 2);
    poly(ink, 4, 10, 8, 7, 14, 8, 18, 11, 28, 11, 28, 16, 18, 17, 13, 19, 6, 17);
    poly(oak, 5, 11, 8, 8, 14, 9, 18, 12, 27, 12, 27, 15, 17, 16, 13, 18, 7, 16);
    poly(wood, 6, 10, 9, 8, 14, 9, 18, 12, 27, 12, 26, 14, 14, 15, 7, 13);
    trail(honey, 7, 11, 10, 9, 13, 10, 16, 12, 21, 13);
});
part("vehicle_controls", () => {
    // Steering wheel with a Y-spoke horn and a shifter.
    rod(14, 16, 19, 22, iron, 4, steel);
    for (const [a, c] of [
        [11, ink],
        [10, tread],
        [9, steel],
        [8, ink],
    ])
        arc(13, 15, a, a, 0, 360, c);
    arc(13, 15, 10, 10, 193, 310, silver);
    for (const [x, y] of [
        [5, 12],
        [20, 12],
        [13, 23],
    ])
        rod(12, 15, x, y, slate, 2, teal);
    ring(13, 15, 3, 3, iron, steel);
    dash(12, 14, 3, silver);
    rails(18, 20, 10, 6, iron, steel, deep);
    rod(22, 21, 25, 13, slate, 2, silver);
    ring(26, 12, 2, 2, cherry, red);
});
part("vehicle_dashboard", () => {
    poly(ink, 2, 12, 7, 7, 20, 7, 29, 11, 28, 23, 3, 23);
    poly(iron, 3, 13, 8, 8, 20, 8, 28, 12, 27, 22, 4, 22);
    trail(steel, 4, 12, 8, 8, 19, 8, 27, 12);
    tile(5, 10, 16, 11, deep);
    gauge(9, 15, 3, 3, silver, cold);
    gauge(16, 15, 3, 3, teal, cold);
    vent(22, 12, 2, slate, 2, 5);
    dash(22, 18, 4, steel);
    studs(red, 22, 20, 24, 20);
    dash(7, 19, 5, teal);
});
part("electronics_controls", () => {
    rails(5, 8, 22, 17, iron, teal, deep);
    tile(7, 10, 11, 9, deep);
    gauge(12, 14, 3, 3, teal, cold);
    tile(18, 10, 7, 9, slate);
    dash(19, 12, 5, blue);
    dash(19, 14, 3, teal);
    for (let i = 0; i < 4; i++) r(8 + 4 * i, 20, 3, 2, i === 0 ? red : steel);
});
part("camera_control", () => {
    tile(13, 18, 6, 8, steel);
    tile(7, 23, 18, 4, iron);
    for (const [x, y] of [
        [3, 7],
        [16, 10],
    ]) {
        rails(x, y, 13, 12, iron, steel, deep);
        tile(x + 1, y + 2, 11, 9, slate);
        line(x + 3, y + 8, x + 7, y + 4, teal);
        dot(x + 9, y + 8, blue);
    }
});
part("omnicamera", () => {
    ring(16, 17, 8, 8, iron, steel);
    oval(16, 16, 6, 7, slate);
    ring(17, 19, 4, 4, teal, silver);
    oval(17, 19, 3, 3, deep);
    dash(16, 17, 3, blue);
    ring(16, 12, 11, 4, steel, silver);
    ring(16, 10, 11, 3, silver, cold);
    dash(12, 10, 9, steel);
    dot(23, 13, red);
});
part("veh_tracker", () => {
    rod(19, 12, 21, 4, iron, 2, silver);
    panel(8, 10, 16, 16, slate, steel, iron);
    tile(10, 12, 12, 8, deep);
    trail(teal, 12, 15, 15, 15, 15, 17, 19, 17);
    dash(13, 14, 2, cold);
    dash(11, 21, 3, amber);
    dash(16, 21, 5, iron);
});
part("drive_by_wire_controls", () => {
    // An electronic steering box with two routed leads.
    for (let j = 0; j < 2; j++) {
        const shift = 2 * j;
        trail(ink, 12, 22, 16, 24 + shift, 23 + shift, 24 + shift, 27 + shift, 19, 26 + shift, 14);
        trail(
            j === 0 ? red : teal,
            12,
            21,
            16,
            23 + shift,
            23 + shift,
            23 + shift,
            27 + shift,
            18,
            26 + shift,
            13,
        );
    }
    panel(4, 8, 18, 15, steel, silver, iron);
    tile(6, 10, 13, 9, deep);
    vent(7, 11, 4, teal, 2, 5);
    tile(22, 9, 7, 6, slate);
    dash(23, 10, 4, cold);
    dash(8, 20, 8, copper);
});
part("robot_controls", () => {
    rod(5, 19, 23, 19, iron, 5, steel);
    rails(7, 7, 18, 16, pine, moss, pineDark);
    r(9, 9, 8, 9, iron);
    r(10, 10, 6, 7, deep);
    vent(10, 18, 4, gold, 1, 2, 2);
    ring(22, 13, 5, 5, slate, silver);
    hub(22, 13, 2, teal, cold);
    tile(4, 21, 8, 5, steel);
    tile(18, 20, 10, 5, iron);
});
part("turret_controls", () => {
    rails(5, 11, 23, 14, iron, steel, deep);
    tile(8, 6, 16, 9, slate);
    r(9, 7, 14, 2, steel);
    ring(13, 12, 6, 6, slate, silver);
    ring(13, 12, 4, 4, teal, silver);
    oval(13, 12, 2, 2, deep);
    dot(12, 11, cold);
    tile(20, 10, 6, 8, deep);
    dash(21, 12, 4, red);
    dash(21, 14, 3, steel);
    vent(8, 20, 5, steel, 2, 2);
});
part("laser_designator_item", () => {
    rod(13, 16, 23, 16, iron, 6, steel);
    panel(9, 8, 15, 12, pineDark, moss, deep);
    ring(11, 14, 7, 7, iron, steel);
    ring(11, 14, 5, 5, plum, red);
    oval(11, 14, 3, 3, deep);
    dash(10, 12, 3, red);
    rails(7, 21, 17, 5, slate, teal, deep);
    r(22, 12, 4, 2, amber);
});
part("bomber_controls", () => {
    for (let x of [7, 20]) {
        rod(x, 11, x, 20, slate, 4, steel);
        hub(x + 1, 10, 5, iron, silver);
        ring(x + 1, 21, 3, 3, steel, silver);
    }
    rails(8, 13, 16, 7, slate, teal, deep);
    dash(10, 15, 12, amber);
    studs(ink, 12, 15, 16, 15, 20, 15);
});
part("reins_tackle", () => {
    for (let [x, y, c] of [
        [12, 15, wood],
        [19, 17, oak],
    ]) {
        for (let [a, b, h] of [
            [8, 10, ink],
            [7, 9, c],
            [6, 8, honey],
            [5, 7, ink],
        ])
            arc(x, y, a, b, 0, 360, h);
    }
    tile(9, 20, 8, 6, steel);
    r(10, 21, 6, 4, oak);
    dash(12, 22, 4, silver);
});
part("yoke_harness", () => {
    for (let x of [9, 22]) {
        arc(x, 16, 5, 9, 0, 360, ink, 2);
        arc(x, 16, 5, 9, 0, 360, wood);
        tile(x - 3, 22, 7, 5, steel);
        dash(x - 2, 24, 5, oak);
    }
    rails(3, 9, 26, 7, wood, honey, oak);
    r(12, 10, 2, 5, iron);
    r(18, 10, 2, 5, iron);
    dash(15, 13, 2, silver);
});
// Separate pickup headlight silhouettes. No light cones, pulses or baked light.
batch(
    [
        ["car_headlight", 0, false],
        ["car_wide_headlight", 3, false],
        ["headlight_reinforced", 0, true],
        ["wide_headlight_reinforced", 3, true],
    ],
    (wide, cage) => {
        const x = 7 - wide,
            w = 32 - 2 * x,
            y = 8 + wide;
        tile(12, 20, 8, 6, slate);
        panel(x - 1, y, w + 2, 24 - y, iron, steel, deep);
        tile(x + 1, y + 2, w - 2, 20 - y, teal);
        r(x + 3, y + 3, w - 8, 17 - y, silver);
        line(x + 3, 19, x + 7, 15, cold, 2);
        dash(x + 4, y + 3, w - 9, cold);
        r(x + w - 5, y + 3, 3, 17 - y, amber);
        if (cage) {
            for (let i = x + 3; i <= x + w - 4; i += 4) r(i, y + 1, 1, 21 - y, iron);
            dash(x + 1, 16, w - 2, iron);
        }
        dash(x + 3, 22, w - 6, slate);
    },
);
part("motorcycle_headlight", () => {
    tile(10, 18, 11, 8, iron);
    ring(17, 15, 8, 8, iron, steel);
    ring(14, 15, 8, 8, steel, silver);
    ring(14, 15, 6, 6, teal, silver);
    oval(13, 14, 5, 5, silver);
    line(10, 16, 15, 11, cold, 2);
    dash(14, 19, 5, teal);
});
batch(
    [
        ["light_emergency_red", cherry, red],
        ["light_emergency_blue", slate, ice],
        ["light_emergency_white", steel, cold],
    ],
    (c, h) => {
        ring(15, 13, 8, 6, c, h);
        r(6, 13, 19, 9, ink);
        r(7, 13, 17, 8, c);
        r(10, 10, 4, 9, h);
        dash(12, 9, 7, h);
        r(14, 12, 6, 6, h);
        r(15, 13, 3, 4, c);
        r(9, 12, 1, 5, bone);
        rails(5, 20, 21, 6, slate, steel, deep);
        studs(silver, 8, 23, 22, 23);
    },
);
batch(
    [
        ["floodlight", false],
        ["directed_floodlight", true],
    ],
    (directed) => {
        hollow(4, 10, 24, 17, slate, steel);
        const x = directed ? 8 : 6;
        panel(x, 6, 32 - x * 2, 17, steel, silver, iron);
        if (directed) {
            ring(15, 14, 7, 7, slate, teal);
            ring(15, 14, 5, 5, silver, cold);
            line(13, 16, 17, 12, bone, 2);
        } else {
            tile(8, 8, 16, 12, teal);
            for (let y of [10, 15]) for (let z of [10, 14, 18]) r(z, y, 3, 3, bone);
        }
        dash(11, 25, 9, silver);
    },
);
part("beeper", () => {
    rails(6, 11, 20, 13, iron, steel, deep);
    ring(13, 16, 6, 6, slate, silver);
    ring(13, 16, 4, 4, deep);
    for (let i = 0; i < 3; i++) dash(10, 14 + 2 * i, 7, steel);
    r(21, 14, 2, 6, amber);
});
part("chimes", () => {
    rails(7, 15, 18, 10, slate, steel, deep);
    for (let x of [9, 22]) {
        tile(x - 3, 8, 7, 10, silver);
        ring(x, 11, 6, 6, steel, silver);
        ring(x, 11, 4, 4, deep);
        oval(x, 11, 2, 2, teal);
    }
    tile(9, 18, 14, 5, iron);
    dash(11, 20, 5, silver);
    dash(18, 20, 3, amber);
});

// Folding hardware, ventilated crates and luggage carriers. An empty carrier
// stays empty. The spare-tire item is already a tire attached to a bracket.
batch(
    [
        ["basket", 3, 9, steel, silver, false],
        ["folding_basket", 3, 9, slate, teal, true],
        ["bike_basket", 7, 11, steel, silver, true],
    ],
    (x, y, c, h, folds) => {
        const a = 30 - x;
        rod(x + 4, 23, a - 4, 23, c, 2, h);
        for (let u = x + 5; u < a - 3; u += 4) rod(u, y + 1, u, 22, c);
        rod(x, y + 1, x + 3, 23, c, 2, h);
        rod(a, y + 1, a - 3, 23, c, 2, h);
        rod(x + 2, 16, a - 1, 16, c, 1, h);
        rails(x - 1, y - 1, a - x + 3, 5, c, h, deep);
        if (folds) {
            rod(x + 4, 21, a - 4, 13, c, 1);
            tile(x + 1, 14, 5, 5, iron);
            dot(x + 3, 16, gold);
        }
    },
);
part("bike_rack", () => {
    for (const x of [6, 17]) {
        rod(x, 20, x + 7, 12, steel, 2, silver);
        rod(x + 7, 13, x + 7, 7, iron, 2, steel);
        rod(x + 4, 8, x + 7, 8, red, 2);
        rod(x + 2, 16, x + 7, 21, slate, 2, steel);
    }
    rails(4, 20, 24, 6, iron, steel, deep);
    for (let x of [7, 19]) {
        tile(x, 18, 6, 7, steel);
        dash(x + 1, 20, 4, red);
    }
});
batch(
    [
        ["cargo_rack", steel, silver, iron],
        ["cargo_rack_carbon", carbon, ice, deep],
    ],
    (c, h, s) => {
        hollow(3, 7, 26, 19, s, h);
        for (let x = 7; x < 25; x += 5) rod(x, 10, x, 21, c, 2, h);
        rod(5, 17, 25, 17, s, 1);
        for (let x of [3, 23]) {
            tile(x, 6, 6, 5, c);
            dash(x + 2, 8, 2, ink);
            tile(x, 21, 6, 6, c);
            dash(x + 2, 23, 2, ink);
        }
    },
);
batch(
    [
        ["cargo_aisle", steel, silver, iron],
        ["cargo_aisle_carbon", carbon, ice, deep],
    ],
    (c, h, s) => {
        panel(3, 9, 26, 16, c, h, s);
        r(7, 13, 18, 8, deep);
        for (const x of [6, 21]) rails(x, 17, 5, 8, c, h, s);
        poly(ink, 4, 9, 8, 5, 24, 5, 28, 9, 28, 14, 4, 14);
        poly(c, 5, 9, 8, 6, 24, 6, 27, 9, 27, 13, 5, 13);
        dash(8, 6, 15, h);
        dash(6, 9, 20, s);
        tile(11, 9, 10, 5, h);
        dash(13, 11, 6, s);
    },
);
part("livestock_carrier", () => {
    hollow(3, 5, 26, 20, slate, steel);
    for (let x = 8; x <= 23; x += 5) rod(x, 9, x, 22, steel, 2, silver);
    rod(5, 19, 26, 19, slate, 1, silver);
    rod(5, 12, 26, 12, slate, 1, silver);
    rails(3, 22, 26, 5, iron, teal, deep);
    tile(22, 13, 6, 5, steel);
    dot(25, 15, gold);
});
part("animal_locker", () => {
    hollow(10, 5, 12, 8, iron, silver);
    panel(4, 9, 24, 16, steel, silver, iron);
    tile(6, 11, 14, 12, deep);
    vent(7, 12, 4, teal, 2, 10);
    for (let y of [12, 15, 18]) dash(21, y, 5, deep);
    tile(17, 14, 5, 5, iron);
    dot(19, 16, gold);
});
part("mounted_spare_tire", () => {
    hollow(10, 5, 18, 21, iron, teal);
    rod(18, 12, 26, 21, steel, 2, silver);
    tire(12, 16, 9, 10, 3, tread, steel, 0);
    rod(10, 14, 16, 18, slate, 2, silver);
    tile(19, 22, 9, 5, steel);
    dash(22, 24, 4, deep);
});
part("it_battery_mount", () => {
    hollow(5, 10, 22, 16, iron, steel);
    rod(8, 23, 8, 10, slate, 2, teal);
    rod(22, 23, 22, 10, slate, 2, teal);
    rails(3, 18, 26, 8, slate, steel, deep);
    trail(red, 9, 16, 7, 8, 10, 5, 15, 5, 15, 9);
    trail(ink, 23, 16, 26, 8, 23, 5, 21, 5, 21, 9);
    tile(11, 17, 11, 7, pine);
    dash(13, 19, 4, lichen);
    dash(13, 21, 7, deep);
});
batch(
    [
        ["foldframe", slate, silver, iron, 1],
        ["xlframe", steel, cold, slate, 0],
        ["frame_wood", wood, amber, oak, 0],
        ["foldwoodframe", wood, honey, oak, 1],
        ["frame_wood_light", oak, honey, wood, 2],
        ["frame_plastic", teal, blue, slate, 1],
        ["frame_carbon", carbon, ice, deep, 1],
    ],
    (c, h, s, mode) => {
        const x = mode === 2 ? 5 : 4;
        hollow(x, 7, 32 - x * 2, 18, c, h);
        rod(x + 3, 21, 26 - x, 9, c, 2, h);
        if (mode === 1) {
            rod(x + 3, 10, 25 - x, 20, s, 1, c);
            tile(13, 13, 6, 6, steel);
            r(15, 15, 2, 2, silver);
        }
        if (mode === 2) {
            for (let x of [6, 22]) {
                line(x, 10, x + 3, 7, h);
                line(x, 24, x + 3, 21, h);
            }
        } else for (let y of [9, 22]) for (let u of [x + 2, 29 - x]) dot(u, y, h);
    },
);
part("frame_wood_deck", () => {
    rod(7, 20, 20, 7, oak, 6, honey);
    ring(9, 22, 4, 4, wood, honey);
    ring(22, 9, 4, 4, wood, honey);
    line(7, 19, 20, 6, wood, 5);
    line(6, 21, 21, 6, amber);
    for (let x of [8, 20]) {
        let y = 30 - x;
        studs(ink, x - 1, y - 1, x + 2, y - 1, x + 2, y + 2);
    }
});
// Broad armor stays close to the existing loose sheet-metal silhouette.
batch(
    [
        ["sheet_metal_lit", steel, silver, iron, 1],
        ["sheet_carbon", carbon, "#8298a1", deep, 2],
        ["aluminium_sheet", silver, cold, steel, 0],
        ["steel_plate", slate, steel, iron, 3],
        ["carbon_plate", carbon, ice, deep, 4],
        ["mil_plate", pine, moss, pineDark, 5],
        ["spiked_plate", slate, silver, iron, 6],
    ],
    (c, h, s, m) => {
        if (m >= 3) rails(6, 10, 22, 16, s, c, deep);
        panel(4, 7, 23, 17, c, h, s);
        if (m === 3) {
            // Stepped top corners on the heavy armor plate and a second folded lip.
            rails(6, 5, 19, 13, iron, steel, deep);
            r(8, 7, 15, 9, slate);
            line(10, 14, 15, 9, teal);
            line(14, 13, 17, 10, steel);
            for (let x of [8, 21]) {
                r(x, 7, 2, 2, iron);
                dot(x, 7, silver);
            }
            dash(8, 18, 16, steel);
            dash(10, 23, 14, iron);
        } else if (m === 1) {
            trail(cherry, 8, 20, 8, 11, 13, 11);
            tile(10, 11, 14, 9, slate);
            tile(12, 12, 8, 6, silver);
            dash(13, 13, 6, cold);
            r(21, 13, 2, 5, amber);
        } else if (m === 2 || m === 4) {
            for (let j = 0; j < 3; j++)
                for (let i = 0; i < 4; i++)
                    line(8 + i * 4 + (j % 2), 14 + j * 3, 10 + i * 4 + (j % 2), 12 + j * 3, slate);
            dash(7, 10, 8, h);
        } else if (m === 5) {
            r(6, 9, 4, 7, moss);
            r(9, 13, 7, 4, moss);
            r(17, 14, 8, 5, pineDark);
            r(15, 17, 4, 4, pineDark);
            dash(10, 19, 9, lichen);
            dash(11, 20, 7, steel);
        } else if (m === 6) {
            for (const [x, y] of [
                [8, 19],
                [15, 19],
                [22, 19],
                [11, 13],
                [19, 13],
            ]) {
                poly(ink, x - 3, y, x + 1, y - 9, x + 3, y);
                poly(steel, x - 2, y - 1, x + 1, y - 7, x + 2, y - 1);
                line(x - 1, y - 2, x, y - 5, silver);
            }
        } else {
            line(10, 17, 18, 9, h);
            line(13, 17, 18, 12, h);
        }
        if (m >= 3)
            for (const x of [6, 24]) {
                dot(x, 9, h);
                dot(x, 20, h);
            }
    },
);
part("wood_plate", () => {
    for (let j = 0; j < 3; j++) rails(4, 7 + j * 6, 24, 7, wood, honey, oak);
    for (let x of [7, 21]) {
        r(x, 7, 3, 19, iron);
        r(x, 7, 1, 18, steel);
        studs(silver, x + 1, 10, x + 1, 22);
    }
});
batch(
    [
        ["chitin_plate", pine, moss, pineDark],
        ["acidchitin_plate", teal, blue, iron],
        ["bone_plate", silver, bone, steel],
    ],
    (c, h, s) => {
        for (let j = 0; j < 3; j++) {
            const x = j * 6 + 3;
            poly(ink, x, 11, x + 6, 5, x + 13, 10, x + 12, 22, x + 6, 26, x + 1, 22);
            poly(c, x + 1, 11, x + 6, 6, x + 12, 11, x + 11, 21, x + 6, 25, x + 2, 21);
            poly(s, x + 7, 7, x + 12, 11, x + 11, 21, x + 6, 24);
            trail(h, x + 2, 12, x + 6, 8, x + 6, 21);
        }
    },
);
part("rebar_plate", () => {
    for (let i = 0; i < 5; i++) rod(6 + i * 4, 7, 8 + i * 4, 24, slate, 1, steel);
    for (let i = 0; i < 4; i++) rod(4, 10 + i * 4, 27, 9 + i * 4, iron, 1, silver);
    for (let u of [8, 20]) for (let y of [11, 18]) line(u - 1, y - 2, u + 2, y + 1, copper);
});
part("spring_plate", () => {
    rails(4, 7, 24, 6, slate, silver, iron);
    rails(4, 21, 24, 6, slate, steel, iron);
    for (let x of [8, 19]) {
        tile(x + 2, 11, 4, 12, steel);
        for (let y of [12, 16, 20]) rod(x, y + 1, x + 7, y - 1, silver);
    }
});
part("NBC_seal", () => {
    for (const [x, y, c] of [
        [12, 14, slate],
        [19, 18, steel],
    ]) {
        for (const [a, h] of [
            [9, ink],
            [8, rubber],
            [7, c],
            [6, ink],
        ])
            arc(x, y, a, a, 0, 360, h);
        arc(x, y, 8, 8, 190, 280, c);
    }
    tile(5, 19, 8, 6, iron);
    dash(7, 21, 5, gold);
    dash(7, 22, 4, amber);
});
// Cell divisions echo those on the basic panel. Heavy frames, diagonal glass
// highlights and a center hinge identify protection and portability.
batch(
    [
        ["reinforced_solar_panel", steel, teal, 0, true],
        ["solar_panel_v2", slate, blue, 1, false],
        ["reinforced_solar_panel_v2", steel, blue, 1, true],
        ["solar_panel_v3", iron, mint, 2, false],
        ["foldable_solar_panel", iron, teal, 0, false],
    ],
    (c, h, t, armored) => {
        const fold = !t && !armored;
        rails(fold ? 5 : 3, 6, fold ? 22 : 26, 20, c, silver, deep);
        for (let i = 0; i < 4; i++)
            for (let j = 0; j < 3; j++) {
                const x = fold ? 7 + i * 5 : 5 + i * 6,
                    y = 8 + j * 5;
                r(x, y, fold ? 4 : 5, 4, deep);
                dash(x, y + 1, fold ? 3 : 4, h);
                if (t === 1) dash(x + 2, y + 2, 2, slate);
                if (t === 2) {
                    line(x + 2, y + 3, x + 4, y + 1, ice);
                    dot(x + 1, y + 3, plum);
                }
            }
        if (armored) {
            for (let x of [4, 26]) for (let y of [7, 23]) r(x, y, 2, 2, silver);
            line(7, 18, 16, 9, blue);
            line(11, 18, 15, 14, cold);
            dash(6, 24, 20, steel);
        }
        if (fold) {
            tile(14, 6, 4, 20, slate);
            for (let y of [8, 15, 21]) r(15, y, 2, 3, steel);
            dash(20, 23, 5, amber);
        }
    },
);

// Farming implements. The planter has seed tubes and a hopper. The reaper has a
// cutter bar. Advanced versions carry a separate controller above the frame.
function farmAxle(h, c) {
    rod(6, 14, 23, 14, steel, 4, silver);
    for (let x of [6, 25]) {
        rails(x - 3, 11, 6, 12, tread, slate, deep);
        for (let y of [13, 16, 19]) dash(x - 2, y, 4, iron);
    }
    rails(8, 10, 16, 11, c, h, iron);
}
batch(
    [
        ["v_planter_item", false],
        ["v_planter_item_advanced", true],
    ],
    (advanced) => {
        farmAxle(lichen, pine);
        for (let x = 10; x < 24; x += 5) {
            rod(x, 15, x, 23, steel, 2, silver);
            poly(ink, x - 1, 22, x + 3, 22, x + 1, 28);
            dash(x, 23, 2, steel);
        }
        poly(ink, 5, 7, 27, 7, 23, 15, 9, 15);
        poly(pine, 6, 8, 26, 8, 22, 14, 10, 14);
        dash(7, 8, 18, moss);
        dash(11, 13, 10, pineDark);
        tile(14, 14, 4, 4, amber);
        if (advanced) {
            rails(16, 4, 11, 10, iron, teal, deep);
            r(18, 6, 6, 4, slate);
            dash(19, 7, 3, blue);
            dot(23, 11, gold);
        }
    },
);
batch(
    [
        ["v_reaper_item", false],
        ["v_reaper_item_advanced", true],
    ],
    (advanced) => {
        farmAxle(amber, rust);
        rod(10, 15, 8, 6, iron, 2, steel);
        tile(5, 5, 7, 4, cherry);
        rails(5, 14, 22, 6, rust, red, oak);
        for (let x = 5; x <= 24; x += 4) {
            poly(ink, x - 1, 20, x + 5, 20, x + 1, 27);
            poly(steel, x, 20, x + 4, 20, x + 1, 25);
            line(x, 20, x + 1, 23, silver);
        }
        if (advanced) {
            rails(11, 5, 16, 9, iron, silver, deep);
            tile(13, 7, 8, 5, teal);
            dash(22, 8, 3, moss);
            dash(22, 11, 3, amber);
            r(10, 15, 12, 2, amber);
        }
    },
);
part("v_plow_item", () => {
    farmAxle(steel, iron);
    for (let x of [7, 14, 21]) {
        poly(ink, x - 2, 13, x + 6, 12, x + 5, 19, x, 26, x - 4, 24);
        poly(slate, x - 1, 14, x + 5, 13, x + 4, 19, x, 25, x - 3, 23);
        trail(silver, x, 14, x + 4, 14, x + 3, 19, x - 1, 23);
    }
});
part("v_scoop_item", () => {
    rails(9, 6, 14, 8, iron, steel, deep);
    rod(12, 10, 7, 17, steel, 2, silver);
    rod(19, 10, 24, 17, steel, 2, silver);
    poly(ink, 6, 12, 26, 12, 29, 24, 25, 26, 6, 26, 3, 24);
    poly(slate, 7, 13, 25, 13, 28, 24, 4, 24);
    poly(iron, 10, 14, 22, 14, 25, 22, 7, 22);
    dash(11, 15, 11, steel);
    dash(5, 23, 22, silver);
    for (let x = 8; x < 25; x += 5) dash(x, 21, 2, deep);
    r(10, 8, 11, 2, amber);
});
batch(
    [
        ["cantilever_small", steel, silver, slate, 0],
        ["cantilever_medium", amber, gold, rust, 1],
        ["pulley_crane_small_wood", wood, honey, oak, 2],
    ],
    (c, h, s, mode) => {
        rod(6, 22, 6, 8, s, 3, c);
        rod(8, 18, 18, 9, s, 2, c);
        if (mode === 0) {
            rod(7, 9, 17, 7, slate, 4, steel);
            rod(15, 8, 24, 7, c, 2, h);
        } else {
            rod(6, 8, 24, 5, s, 4, c);
            line(6, 8, 24, 5, h);
            if (mode === 1) for (let x = 11; x < 22; x += 4) line(x, 9, x + 1, 7, rust);
        }
        tile(4, 19, 10, 7, c);
        rails(3, 22, 14, 5, s, h, deep);
        line(25, 8, 25, 19, ink, 2);
        line(25, 8, 25, 18, mode === 2 ? honey : silver);
        if (mode === 2) hub(25, 16, 2, wood, honey);
        arc(22, 20, 3, 3, -30, 220, ink, 2);
        arc(22, 20, 3, 3, -30, 210, steel);
        hub(24, 8, 2, s, h);
    },
);
part("pallet_lifter", () => {
    for (let x of [5, 12]) {
        rod(x, 8, x, 22, iron, 3, steel);
        rod(x + 1, 22, x + 12, 17, steel, 2, silver);
        ring(x + 3, 24, 2, 2, deep, teal);
    }
    rails(4, 6, 13, 6, slate, teal, deep);
    for (let y of [13, 17]) dash(8, y, 5, steel);
});
part("v_airjack_item", () => {
    rails(5, 22, 22, 6, slate, steel, deep);
    panel(9, 12, 14, 13, iron, teal, deep);
    rails(12, 6, 8, 13, steel, silver, slate);
    rails(8, 5, 16, 5, slate, silver, deep);
    dash(11, 19, 10, amber);
    dash(12, 21, 8, steel);
});
part("v_motorcycle_kickstand_item", () => {
    rod(9, 22, 19, 7, iron, 3, silver);
    tile(6, 21, 10, 5, slate);
    dash(7, 22, 7, teal);
    for (let i = 0; i < 4; i++) rod(14 + i, 17 - i * 2, 17 + i, 18 - i * 2, steel);
    hub(21, 8, 4, steel, silver);
});
function toothed(x, y, a, c, h, n) {
    ring(x, y, a, a, c, h);
    radial(x, y, a, a, n, (u, v, j, t) => {
        const p = Math.round(u + 2 * Math.cos(t + 0.25)),
            q = Math.round(v + 2 * Math.sin(t + 0.25));
        line(u, v, p, q, ink, 2);
        line(u, v, p, q, h);
    });
    ring(x, y, a - 2, a - 2, iron, steel);
    radial(x, y, a - 4, a - 4, 6, (u, v) => dot(u, v, ink));
    hub(x, y, Math.max(1, a - 5), c, h);
}
part("v_rockwheel_item", () => toothed(15, 15, 10, slate, silver, 16));
part("v_roadheader_item", () => {
    rod(10, 11, 20, 11, iron, 9, steel);
    for (let i = 0; i < 3; i++) toothed(17 - 3 * i, 15, 9 - i, slate, i === 1 ? teal : silver, 12);
});
part("tearer", () => {
    rails(4, 8, 24, 12, slate, steel, deep);
    dash(7, 10, 18, amber);
    toothed(10, 17, 6, iron, teal, 9);
    toothed(20, 17, 6, slate, silver, 9);
});
// Water and wind power. A propeller has two sweeping blades. Rotor blades are
// straight, with contrasting tips. No motion streaks or installed views.
function blade(x, y, length, a, width, c, h, tip = false) {
    const point = (r, s) => [
        Math.round(x + r * Math.cos(a) - s * Math.sin(a)),
        Math.round(y + r * Math.sin(a) + s * Math.cos(a)),
    ];
    const shape = (w, end) => [
        ...point(1, -1),
        ...point(6, -w),
        ...point(end, 1 - w),
        ...point(end, 1),
        ...point(5, 1),
        ...point(2, 1),
    ];
    poly(ink, ...shape(width + 1, length + 1));
    poly(c, ...shape(width, length));
    line(...point(5, 0), ...point(length - 1, 0), h);
    if (tip) line(...point(length - 2, 1 - width), ...point(length - 2, 0), tip);
}
batch(
    [
        ["wind_turbine", 10, slate, teal],
        ["xl_wind_turbine", 12, steel, silver],
    ],
    (a, c, h) => {
        rails(12, 12, 8, 15, c, h, deep);
        tile(9, 24, 14, 4, c);
        for (let j = 0; j < 3; j++) blade(16, 15, a, -Math.PI / 2 + (j * Math.PI * 2) / 3, 3, c, h);
        hub(16, 15, 3, steel, cold);
    },
);
batch(
    [
        ["water_wheel", 8],
        ["xl_water_wheel", 10],
    ],
    (a) => {
        if (a === 10) {
            rod(7, 12, 7, 24, oak, 3, wood);
            rod(22, 12, 22, 24, oak, 3, wood);
            rails(5, 22, 22, 5, wood, honey, oak);
        }
        spoked(15, 15, a, oak, wood, honey, 8, 1);
        radial(15, 15, a, a, 8, (x, y, j, t) => {
            const dx = Math.round(2 * Math.cos(t + 1.57)),
                dy = Math.round(2 * Math.sin(t + 1.57));
            rod(x - dx, y - dy, x + dx, y + dy, oak, 2, honey);
        });
    },
);
batch(
    [
        ["metal_propeller_item", steel, silver],
        ["wood_propeller_item", wood, honey],
    ],
    (c, h) => {
        poly(ink, 3, 25, 4, 19, 12, 13, 16, 14, 21, 7, 27, 4, 29, 7, 26, 13, 18, 17, 14, 17, 11, 23, 5, 27);
        poly(c, 4, 25, 5, 20, 12, 14, 16, 15, 22, 8, 27, 5, 28, 8, 25, 12, 18, 16, 14, 16, 10, 22, 5, 26);
        line(5, 22, 13, 15, h);
        line(18, 15, 26, 8, h);
        ring(16, 15, 4, 4, iron, steel);
        hub(16, 15, 2, silver, cold);
    },
);
batch(
    [
        ["heavy_duty_military_rotor", pineDark, moss, 4, 4],
        ["small_helicopter_rotor", slate, silver, 4, 3],
        ["homebuilt_gyrocopter_rotor", wood, honey, 2, 3],
    ],
    (c, h, n, w) => {
        for (let j = 0; j < n; j++) blade(15, 15, 14, Math.PI * 0.25 + (j * Math.PI * 2) / n, w, c, h, amber);
        ring(15, 15, 4, 4, iron, steel);
        hub(15, 15, 2, steel, cold);
    },
);

// Air and water travel. Rigging and navigation fittings are intrinsic to these
// parts. Wings are single detached sections with their rib and seam pattern.
batch(
    [
        ["wing_metal_item", steel, silver, iron, false],
        ["lit_wing_metal_item", steel, silver, iron, true],
        ["wing_carbon_item", carbon, ice, deep, false],
        ["lit_wing_carbon_item", carbon, ice, deep, true],
        ["wing_wood_item", honey, bone, oak, false],
        ["lit_wing_wood_item", honey, bone, oak, true],
    ],
    (c, h, s, light) => {
        poly(ink, 3, 15, 23, 6, 29, 6, 27, 17, 3, 26);
        poly(s, 4, 15, 23, 7, 28, 7, 26, 16, 4, 25);
        poly(c, 4, 15, 23, 7, 28, 7, 26, 14, 4, 22);
        trail(h, 4, 15, 23, 7, 27, 7);
        for (let j = 0; j < 3; j++) {
            const x = 8 + 6 * j,
                y = 14 - 2 * j;
            line(x, y, x, y + 5, s);
            line(x + 1, y, x + 1, y + 5, h);
        }
        line(5, 22, 24, 14, s);
        r(4, 16, 2, 7, steel);
        if (light) {
            tile(22, 6, 7, 6, slate);
            r(23, 7, 5, 3, cherry);
            dash(23, 7, 4, red);
        }
    },
);
batch(
    [
        ["boat_board", wood, honey, oak],
        ["plastic_boat_hull", teal, blue, slate],
        ["carbonfiber_boat_hull", carbon, ice, deep],
    ],
    (c, h, s) => {
        poly(ink, 2, 10, 29, 10, 27, 19, 22, 24, 7, 24, 4, 20);
        poly(s, 3, 11, 28, 11, 26, 18, 21, 23, 8, 23, 5, 19);
        poly(c, 3, 11, 28, 11, 25, 17, 20, 21, 9, 21, 6, 18);
        dash(4, 11, 23, h);
        dash(6, 13, 19, s);
        trail(h, 7, 15, 10, 19, 20, 19, 24, 16);
        for (let x of [9, 15, 21]) {
            dot(x, 12, ink);
            if (c === wood) {
                line(x, 14, x, 18, oak);
                dot(x, 17, honey);
            }
        }
    },
);
part("raft_board", () => {
    for (let i = 0; i < 4; i++) {
        let x = 4 + i * 5;
        rod(x + 1, 18, x + 4, 7, wood, 4, honey);
        ring(x + 2, 22, 2, 3, honey, amber);
        dot(x + 2, 22, oak);
    }
    for (let y of [10, 17]) {
        rod(6, y, 25, y, oak, 2, bone);
        for (let x of [9, 14, 19]) dot(x, y, wood);
    }
});
part("hand_paddles", () => {
    for (let d of [-1, 1]) {
        const x = d === 1 ? 6 : 24;
        rod(x, 6, x + 17 * d, 23, oak, 2, honey);
        rod(x + 12 * d - 1, 18, x + 17 * d - 1, 23, wood, 5, amber);
        line(x + 12 * d + 1, 19, x + 17 * d + 1, 24, honey);
        line(x, 7, x + 2 * d, 5, wood, 2);
    }
});
batch(
    [
        ["sail", false],
        ["sail_large_item", true],
    ],
    (large) => {
        const x = large ? 14 : 9,
            y = large ? 4 : 7;
        rod(x, y, x, 26, wood, 2, honey);
        rod(large ? 5 : 7, 23, 26, 23, oak, 2, honey);
        poly(ink, x + 1, y, 27, 22, x + 1, 23);
        poly(silver, x + 2, y + 3, 25, 21, x + 2, 22);
        poly(cold, x + 2, y + 4, 23, 18, x + 2, 20);
        line(x + 2, y + 10, 22, 19, teal);
        if (large) {
            poly(ink, x - 1, y + 2, 3, 21, 13, 23);
            poly(bone, 12, 10, 5, 20, 12, 21);
            dash(8, 18, 4, honey);
            dash(16, 20, 8, cherry);
        } else trail(steel, x - 1, y + 1, 4, 22, 8, 22);
    },
);
part("inflatable_section", () => {
    for (let x of [5, 19]) {
        rails(x, 8, 8, 13, slate, teal, iron);
        ring(x + 3, 20, 4, 5, amber, gold);
        oval(x + 3, 19, 3, 3, red);
    }
    rails(9, 10, 14, 11, cherry, red, rust);
    r(11, 13, 10, 7, slate);
    dash(11, 13, 10, steel);
    r(12, 9, 7, 3, amber);
    dash(13, 9, 5, gold);
});
part("inflatable_airbag", () => {
    ring(15, 16, 11, 8, slate, teal);
    oval(15, 15, 10, 7, amber);
    arc(15, 16, 9, 6, 170, 300, gold);
    for (let x of [9, 20]) {
        r(x, 11, 2, 10, rust);
        dash(x, 13, 2, honey);
    }
    ring(15, 17, 2, 2, iron, silver);
});
part("gas_sac_buoyancy_cell", () => {
    for (let [x, y] of [
        [11, 11],
        [20, 12],
        [14, 19],
        [21, 19],
    ]) {
        ring(x, y, 5, 6, slate, steel);
        oval(x - 1, y - 1, 4, 5, teal);
        dash(x - 3, y - 4, 4, blue);
        r(x, y - 5, 1, 11, slate);
    }
    rod(6, 15, 25, 15, oak, 2, honey);
});
part("airship_balloon_item", () => {
    ring(15, 14, 12, 9, steel, silver);
    oval(15, 12, 11, 7, silver);
    for (let x of [9, 14, 19]) arc(x + 4, 14, 5, 9, 111, 233, slate);
    dash(11, 7, 9, cold);
    tile(11, 21, 10, 5, iron);
    dash(13, 23, 6, amber);
});
part("hovercraft_section", () => {
    poly(ink, 7, 11, 25, 11, 29, 21, 26, 26, 6, 26, 3, 21);
    poly(tread, 8, 12, 24, 12, 28, 21, 25, 25, 7, 25, 4, 21);
    for (let x = 8; x < 25; x += 4) r(x, 17, 2, 7, iron);
    ring(16, 12, 11, 6, steel, silver);
    ring(16, 12, 9, 4, iron);
    radial(16, 12, 8, 4, 6, (x, y) => line(16, 12, x, y, teal, 2));
    hub(16, 12, 2, steel, cold);
});

// Recovery tools, work surfaces and rig modules. Draw only the components of
// the item itself. Tables and benches do not acquire decorative contents.
function baseCabinet(x, y, c, h, s) {
    const w = 32 - 2 * x;
    rails(x, y, w, 26 - y, c, h, s);
    dash(x + 2, y + 3, w - 4, s);
    tile(x + 2, y + 4, w - 4, 24 - y - 4, iron);
    dash(x + 4, y + 5, w - 8, h);
    dash(14, y + 6, 4, s);
}
part("chemlab", () => {
    baseCabinet(4, 16, slate, teal, deep);
    rod(9, 7, 22, 7, steel, 2, silver);
    for (let x of [10, 21]) {
        tile(x - 2, 5, 5, 9, teal);
        poly(ink, x - 2, 10, x + 2, 10, x + 6, 18, x - 6, 18);
        poly(x === 10 ? mint : teal, x - 1, 10, x + 1, 10, x + 4, 17, x - 4, 17);
        dash(x - 3, 16, 6, x === 10 ? pine : slate);
        dash(x - 1, 12, 2, cold);
    }
    dash(7, 18, 18, steel);
});
part("craftrig", () => {
    baseCabinet(4, 13, pine, moss, pineDark);
    rails(4, 8, 13, 9, slate, silver, deep);
    for (let y of [11, 13, 15]) dash(6, y, 9, iron);
    tile(18, 5, 9, 12, steel);
    r(19, 7, 7, 6, teal);
    r(20, 8, 1, 4, cold);
    dash(19, 14, 7, iron);
    dash(14, 20, 6, amber);
});
part("forgerig", () => {
    baseCabinet(5, 14, iron, steel, deep);
    tile(7, 9, 18, 10, slate);
    poly(ink, 4, 7, 26, 7, 21, 13, 21, 15, 10, 15, 10, 12);
    poly(steel, 6, 8, 24, 8, 19, 12, 19, 14, 12, 14, 12, 11);
    dash(7, 8, 17, silver);
    tile(8, 17, 16, 6, deep);
    vent(10, 18, 4, copper, 2, 3);
});
part("kilnrig", () => {
    ring(15, 21, 10, 5, iron, steel);
    panel(5, 8, 21, 16, copper, honey, oak);
    ring(15, 8, 10, 4, iron, steel);
    oval(15, 8, 8, 2, copper);
    dash(10, 7, 10, honey);
    tile(8, 13, 14, 9, iron);
    vent(10, 15, 4, rust, 2, 4);
    tile(19, 16, 6, 4, steel);
});
part("kitchen_unit", () => {
    baseCabinet(4, 14, steel, silver, iron);
    panel(3, 9, 26, 10, steel, silver, iron);
    tile(6, 11, 9, 6, teal);
    dash(8, 12, 4, blue);
    ring(21, 13, 4, 2, slate);
    oval(21, 13, 2, 1, iron);
    rod(8, 10, 8, 5, steel, 1, silver);
    rod(8, 5, 12, 5, teal, 2, silver);
    dash(18, 18, 8, deep);
    studs(red, 19, 18, 22, 18, 25, 18);
});
part("weldrig", () => {
    baseCabinet(4, 13, iron, steel, deep);
    rails(5, 6, 15, 12, cherry, red, rust);
    tile(7, 9, 11, 7, iron);
    dash(9, 11, 5, teal);
    dash(9, 13, 7, steel);
    rod(21, 8, 26, 15, steel, 2, silver);
    tile(23, 14, 6, 8, slate);
    dash(24, 15, 3, amber);
    trail(ink, 25, 20, 25, 25, 20, 27, 15, 26, 14, 23);
    trail(steel, 26, 20, 26, 25, 20, 27);
});
batch(
    [
        ["3d_printer_basicrig", slate, silver, amber],
        ["3d_printer_advancedrig", iron, teal, mint],
    ],
    (c, h, a) => {
        hollow(5, 5, 22, 21, c, h);
        rod(8, 10, 23, 10, iron, 2, h);
        tile(11, 8, 9, 7, c);
        tile(13, 14, 5, 4, a);
        rails(4, 20, 24, 7, c, h, deep);
        dash(8, 21, 16, a);
        dash(9, 24, 4, silver);
        r(19, 23, 5, 2, steel);
        if (a === mint) {
            ring(23, 7, 4, 4, steel, silver);
            hub(23, 7, 2, c, mint);
            dash(9, 9, 4, mint);
        }
    },
);
batch(
    [
        ["v_table", wood, honey, oak, 0],
        ["w_table", oak, copper, wood, 1],
        ["workbench", slate, silver, iron, 2],
        ["survivors_workbench", steel, silver, iron, 3],
        ["robobench", iron, teal, deep, 4],
        ["adv_butchery", steel, cold, slate, 5],
    ],
    (c, h, s, kind) => {
        for (const x of [6, 21]) rails(x, 14, 5, 13, c, h, s);
        if (kind > 1) rails(8, 21, 16, 4, s, c, deep);
        const y = kind < 2 ? 10 : 12;
        rails(3, y, 26, 7, c, h, s);
        if (kind === 0) {
            dash(6, 13, 19, honey);
            dot(15, 15, amber);
        }
        if (kind === 1) {
            dash(4, 13, 23, oak);
            studs(honey, 6, 12, 20, 12, 23, 15);
        }
        if (kind === 3) {
            rails(7, 9, 8, 8, iron, teal, deep);
            dash(9, 11, 4, amber);
            rod(6, 7, 12, 7, slate, 2, silver);
            tile(16, 18, 10, 6, slate);
            dash(18, 19, 5, steel);
        }
        if (kind >= 4) {
            rod(23, 13, 21, 6, s, 3, h);
            rod(20, 6, 12, 6, s, 3, c);
            hub(22, 7, 3, c, h);
            rod(12, 7, 10, 10, c, 2, h);
            if (kind === 5) {
                tile(8, 7, 6, 5, iron);
                r(9, 9, 3, 3, cold);
                dash(5, 14, 20, silver);
                dash(12, 16, 6, cherry);
            } else {
                tile(8, 9, 7, 6, steel);
                dash(10, 10, 3, amber);
                dash(11, 13, 2, slate);
            }
        }
    },
);
part("turret_mount", () => {
    ring(16, 21, 12, 4, iron, steel);
    ring(16, 18, 12, 4, slate, silver);
    oval(16, 18, 9, 2, deep);
    for (let x of [6, 20]) {
        rails(x, 10, 6, 11, steel, silver, iron);
        ring(x + 2, 11, 4, 4, slate, silver);
        oval(x + 2, 11, 2, 2, ink);
    }
    studs(silver, 11, 21, 20, 21, 15, 22);
});
part("turret_autoloader", () => {
    rails(4, 12, 23, 13, iron, steel, deep);
    for (let x of [6, 22]) {
        tile(x, 8, 6, 15, slate);
        hub(x + 2, 10, 4, iron, silver);
    }
    for (let i = 0; i < 5; i++) {
        tile(9 + i * 3, 10, 4, 9, steel);
        r(10 + i * 3, 12, 2, 3, honey);
    }
    dash(7, 21, 11, teal);
    dash(8, 23, 9, iron);
});

// Electrical equipment and household appliances.
batch(
    [
        ["compact_reactor_assembly", iron, steel, amber, true],
        ["minireactor", steel, silver, moss, false],
    ],
    (c, h, a, compact) => {
        if (compact) {
            for (let x of [4, 22]) rails(x, 8, 6, 16, slate, steel, deep);
        } else {
            hollow(10, 4, 12, 9, iron, steel);
        }
        rails(7, 8, 18, 18, c, h, deep);
        rails(5, compact ? 6 : 8, 22, 6, slate, h, iron);
        for (let x of [9, 20]) r(x, 11, 3, 13, deep);
        ring(15, 17, 5, 5, a, bone);
        poly(iron, 11, 15, 13, 13, 15, 16, 11, 16);
        poly(iron, 19, 15, 17, 13, 15, 16, 19, 16);
        poly(iron, 15, 18, 18, 21, 12, 21);
        dot(15, 17, ink);
        dash(8, 24, 16, h);
    },
);
part("hydrogen_cell", () => {
    hollow(10, 4, 12, 9, iron, teal);
    panel(5, 8, 22, 18, steel, silver, iron);
    tile(7, 10, 18, 11, deep);
    vent(9, 11, 5, teal, 2, 9);
    vent(9, 12, 5, silver, 1, 3);
    dash(9, 22, 14, ice);
    dash(12, 23, 6, blue);
});
batch(
    [
        ["mountable_cooler", ice, blue],
        ["mountable_heater", copper, amber],
    ],
    (c, h) => {
        rails(4, 9, 24, 16, slate, steel, iron);
        ring(12, 16, 6, 6, iron, teal);
        ring(12, 16, 4, 4, deep);
        radial(12, 16, 3, 3, 4, (x, y) => line(12, 16, x, y, c, 2), 0.1);
        oval(12, 16, 1, 1, silver);
        tile(19, 11, 7, 12, iron);
        for (let j = 0; j < 3; j++) dash(20, 13 + 3 * j, 5, h);
    },
);
part("towel_hanger", () => {
    rod(4, 8, 26, 8, oak, 3, honey);
    rails(6, 9, 11, 16, blue, cold, teal);
    rails(15, 9, 10, 13, steel, silver, slate);
    dash(8, 20, 7, slate);
    dash(17, 18, 6, teal);
});
part("programmable_autopilot", () => {
    rails(5, 8, 22, 17, slate, steel, deep);
    tile(7, 10, 14, 12, deep);
    trail(teal, 9, 19, 12, 16, 15, 16, 18, 12);
    dash(10, 13, 3, blue);
    r(16, 17, 2, 3, ice);
    for (let j = 0; j < 3; j++) dash(22, 12 + 3 * j, 3, j === 2 ? amber : silver);
    dash(9, 22, 8, iron);
});
part("black_box", () => {
    rails(6, 9, 20, 16, tread, slate, ink);
    for (let x of [8, 21]) r(x, 10, 2, 14, steel);
    tile(11, 13, 10, 8, iron);
    dash(13, 15, 6, amber);
    dash(13, 17, 4, silver);
    dash(9, 21, 14, copper);
    tile(8, 5, 16, 6, steel);
    vent(9, 7, 5, deep, 2, 2);
});
part("minifridge", () => {
    panel(7, 4, 18, 23, silver, cold, steel);
    dash(8, 12, 16, iron);
    dash(9, 13, 13, cold);
    r(10, 8, 2, 3, slate);
    r(10, 15, 2, 6, slate);
    dash(14, 24, 7, iron);
});
part("minifreezer", () => {
    panel(4, 11, 24, 15, teal, silver, slate);
    rails(3, 8, 26, 7, silver, cold, steel);
    tile(11, 11, 10, 5, slate);
    dash(13, 13, 6, cold);
    dash(7, 23, 9, steel);
    vent(20, 19, 3, iron, 1, 4, 2);
});
part("fridgetank", () => {
    ring(15, 21, 10, 5, slate, teal);
    rails(5, 9, 21, 14, steel, teal, iron);
    ring(15, 9, 10, 4, teal, cold);
    tile(11, 5, 9, 6, silver);
    for (let x of [9, 20]) r(x, 13, 2, 10, slate);
    r(13, 14, 5, 7, ice);
    dash(14, 15, 3, cold);
    tile(20, 17, 7, 5, silver);
});
part("cloning_vat", () => {
    ring(16, 21, 10, 5, slate, teal);
    panel(6, 8, 21, 16, teal, silver, iron);
    r(9, 10, 15, 12, slate);
    r(11, 11, 11, 10, pineDark);
    r(12, 12, 8, 8, mint);
    r(11, 12, 2, 7, blue);
    r(13, 13, 1, 3, cold);
    ring(16, 8, 10, 4, iron, steel);
    oval(16, 7, 6, 2, slate);
    dash(14, 6, 6, silver);
    tile(19, 18, 8, 6, iron);
    dash(20, 19, 5, mint);
    dot(24, 21, amber);
});
part("vh_autoclave", () => {
    panel(5, 7, 22, 19, steel, silver, iron);
    ring(14, 16, 8, 8, slate, silver);
    ring(14, 16, 6, 6, steel, silver);
    rod(10, 16, 18, 16, iron, 1, silver);
    rod(14, 12, 14, 20, iron, 1, silver);
    hub(14, 16, 2, slate, silver);
    tile(22, 10, 5, 10, iron);
    dash(23, 12, 3, teal);
    dash(23, 15, 3, amber);
});
part("vh_autodoc", () => {
    panel(11, 6, 13, 19, steel, silver, slate);
    tile(12, 9, 10, 9, "#237353");
    r(16, 10, 2, 7, bone);
    r(13, 12, 8, 3, bone);
    rod(13, 9, 6, 12, iron, 3, silver);
    rod(6, 12, 5, 20, slate, 2, teal);
    rod(21, 10, 26, 10, iron, 3, silver);
    rod(26, 12, 26, 18, slate, 2, teal);
    rails(8, 20, 17, 7, slate, steel, iron);
    dash(11, 22, 7, teal);
    dash(20, 22, 3, amber);
});
part("vh_autodoc_couch", () => {
    for (let x of [7, 20]) tile(x, 17, 6, 10, iron);
    rails(4, 16, 24, 7, steel, silver, iron);
    rod(8, 14, 4, 8, teal, 5, blue);
    rails(10, 13, 16, 6, teal, blue, slate);
    r(14, 14, 2, 5, iron);
    dash(8, 22, 15, steel);
});
part("vehicle_shower", () => {
    rod(8, 21, 8, 8, slate, 2, silver);
    rod(8, 8, 18, 8, steel, 2, silver);
    rod(18, 8, 20, 12, iron, 2, silver);
    ring(20, 13, 7, 4, slate, steel);
    oval(20, 14, 6, 3, silver);
    studs(steel, 17, 13, 20, 13, 23, 13, 18, 15, 21, 15);
    ring(11, 22, 6, 3, steel, silver);
    vent(8, 21, 4, iron, 1, 4, 2);
});
batch(
    [
        ["washing_machine", true],
        ["dishwasher", false],
    ],
    (laundry) => {
        panel(6, 5, 20, 22, silver, cold, steel);
        tile(8, 7, 16, 5, slate);
        dash(9, 9, 6, blue);
        r(18, 8, 2, 2, amber);
        r(21, 8, 2, 2, silver);
        if (laundry) {
            ring(15, 18, 6, 6, steel, silver);
            ring(15, 18, 4, 4, slate);
            line(13, 19, 16, 16, teal);
            dash(17, 20, 2, silver);
        } else {
            rails(8, 12, 16, 12, silver, cold, steel);
            tile(11, 13, 10, 4, iron);
            dash(12, 14, 8, slate);
            dash(10, 22, 12, steel);
        }
    },
);

// A part on the ground has no neighboring frame or vehicle paint.
part("cargo_lock", () => {
    ring(11, 13, 6, 8, steel, cold);
    oval(11, 13, 3, 5, deep);
    panel(4, 12, 15, 13, honey, gold, oak);
    r(10, 16, 3, 4, ink);
    ring(24, 12, 4, 4, silver, cold);
    oval(24, 12, 2, 2, iron);
    tile(21, 15, 5, 11, steel);
    dash(24, 23, 4, silver);
    dash(24, 25, 3, steel);
});
part("five-point_harness", () => {
    for (const x of [8, 20]) {
        rod(x, 6, 14, 17, cherry, 3, red);
        rod(x === 8 ? 4 : 23, 22, 14, 17, cherry, 3, red);
        rails(x - 2, 4, 7, 6, steel, silver, iron);
        dash(x, 7, 3, ink);
    }
    tile(13, 19, 6, 8, cherry);
    ring(16, 18, 4, 4, silver, cold);
    r(14, 17, 5, 3, deep);
});
part("horn_car", () => {
    rails(8, 17, 5, 10, steel, silver, iron);
    ring(12, 14, 9, 9, slate, silver);
    ring(12, 14, 5, 5, deep, steel);
    ring(12, 14, 2, 2, steel, cold);
    poly(ink, 12, 18, 28, 13, 28, 26, 12, 23);
    poly(cherry, 13, 19, 27, 15, 27, 24, 13, 22);
    tile(24, 14, 5, 12, iron);
    dash(15, 19, 6, red);
});
batch([["horn_bicycle",0],["horn_big",1],["horn_ship",2]], kind => {
    const c = kind === 0 ? honey : kind === 1 ? steel : teal;
    const h = kind === 0 ? gold : silver;
    if (kind === 0) ring(9, 16, 6, 6, cherry, red);
    else rails(4, 10, 6, 14, slate, silver, iron);
    for (const y of kind === 0 ? [16] : kind === 1 ? [11,21] : [8,16,24]) {
        const x = y === 11 ? 22 : 25;
        const n = kind === 0 ? 8 : kind === 1 ? 5 : 4;
        rod(kind === 0 ? 14 : 6, y - 1, x - 1, y - 1, c, 3, h);
        poly(ink,x-11,y-1,x+1,y-n-1,x+1,y+n+2,x-11,y+2);
        poly(c,x-9,y,x,y-n,x,y+n+1,x-9,y+2);
        ring(x, y, 3, n, c, h);
        oval(x+1, y, 1, n-2, deep);
    }
});
batch([["freezer",true],["fridge",false]], chest => {
    if (chest) {
        panel(3, 11, 26, 15, silver, cold, slate);
        rails(3, 8, 26, 6, ice, blue, steel);
        rails(10, 12, 12, 4, iron, silver, deep);
        vent(6, 21, 4, slate, 1, 2, 2);
    } else {
        panel(7, 4, 18, 24, silver, cold, steel);
        rails(7, 4, 18, 10, silver, cold, slate);
        r(10, 8, 2, 4, iron);
        r(10, 15, 2, 6, iron);
        dash(18, 7, 4, teal);
    }
});
part("mattress", () => {
    panel(3, 10, 26, 14, silver, cold, steel);
    dash(4, 19, 24, slate);
    dash(6, 21, 20, cold);
    for (const x of [7,12,17,22]) for (const y of [13,16]) dash(x, y, 2, steel);
});
part("press_workbench_item", () => {
    hollow(7, 5, 14, 17, cherry, red);
    rails(12, 15, 6, 9, steel, silver, iron);
    rod(17, 22, 25, 9, steel, 2, cold);
    ring(26, 9, 2, 3, wood, honey);
    rails(5, 22, 18, 5, cherry, red, oak);
    tile(12, 3, 5, 8, iron);
    dash(13, 4, 3, silver);
    dash(12, 14, 6, gold);
});
part("sonar_device", () => {
    trail(ink, 15, 11, 20, 6, 25, 7, 26, 21);
    trail(steel, 15, 12, 20, 7, 24, 8, 25, 21);
    panel(4, 6, 16, 20, teal, blue, iron);
    tile(6, 8, 12, 11, deep);
    arc(11, 18, 4, 6, 190, 350, mint);
    line(10, 17, 14, 10, cold);
    dash(8, 21, 4, cold);
    dot(15, 21, amber);
    ring(25, 22, 3, 4, slate, silver);
});
part("tarp_raincatcher", () => {
    rod(6, 13, 6, 24, steel, 2, silver);
    rod(24, 13, 24, 24, steel, 2, silver);
    poly(ink, 2, 8, 15, 13, 30, 8, 27, 17, 16, 24, 4, 17);
    poly(teal, 4, 10, 15, 14, 28, 10, 26, 16, 16, 22, 6, 16);
    trail(cold, 6, 12, 14, 16, 24, 13);
    tile(14, 20, 5, 6, slate);
});
part("plut_generator_item", () => {
    rails(4, 21, 24, 6, steel, silver, iron);
    panel(6, 8, 20, 15, iron, silver, deep);
    rails(9, 5, 14, 6, steel, silver, iron);
    vent(8, 11, 6, teal, 1, 8, 3);
    ring(16, 15, 5, 5, honey, gold);
    radial(16, 15, 3, 3, 3, (x,y) => r(x-1,y-1,2,2,ink), .25);
    dot(16,15,ink);
});
part("vp_portal_tap_item", () => {
    ring(16, 14, 11, 11, steel, blue);
    ring(16, 14, 8, 8, plum, red);
    ring(16, 14, 5, 5, deep, cold);
    trail(blue, 12, 14, 17, 11, 15, 17, 19, 15);
    rails(5, 22, 22, 5, iron, silver, deep);
    for (const x of [4,23]) rails(x, 11, 5, 8, slate, cold, deep);
    dash(11, 24, 10, teal);
});

// Loose vehicle weapons retain their mounting brackets.
batch([
    ["25mm_autocannon_sawn",0,steel,0],
    ["25mm_cannon_crude",1,wood,0],
    ["25mm_rotary_cannon",2,iron,0],
    ["tank_gun_manual_105mm",3,pine,0],
    ["tank_gun_crude_105mm",3,wood,1],
    ["tank_gun_manual",4,pine,0],
    ["tank_gun_crude",4,wood,1],
    ["tank_gun_auto",4,slate,2],
    ["howitzer_gun",5,pineDark,0],
    ["howitzer_gun_crude",5,wood,1],
], (k,c,version) => {
    const hi = c === wood ? honey : c === pine ? moss : silver;
    const end = k < 2 ? 21 + k*5 : 28;
    const w = k < 3 ? 3 : k === 3 ? 4 : k === 4 ? 5 : 6;
    const y = 14 - Math.floor(w / 2);
    rod(10, y, end - w + 1, y, c, w, hi);
    if (k === 2) {
        rod(10, 9, 27, 9, steel, 2, silver);
        rod(10, 17, 27, 17, steel, 2, silver);
        for (const x of [15,23]) tile(x, 8, 4, 12, slate);
    } else if (k >= 3) {
        rails(k===5?22:17, y-2, k===5?8:6, w+4, c, hi, deep);
        if (k===5) vent(24, y, 2, deep, 1, 5, 3);
        else r(28, y-1, 2, w+2, ink);
    }
    rails(4, 19, 13, 6, iron, silver, deep);
    panel(2, k===5?7:9, 12, k===5?14:12, c, hi, iron);
    if (version === 2) rails(3, 5, 14, 6, steel, silver, deep);
    if (version === 1 || k === 1) {
        rod(4, 9, 10, 18, iron, 2, steel);
        dash(4, 17, 6, amber);
    } else ring(8, 15, k===0?2:3, 3, steel, cold);
    if (k===0) dash(6, 22, 5, red);
});
batch([["atgm_turret",false],["hellfire_launcher",true]], rack => {
    rails(9, 17, 13, 9, iron, steel, deep);
    rails(5, 22, 22, 5, steel, silver, slate);
    if (rack) {
        for (const y of [6,13]) {
            rails(5,y,21,7,pine,moss,pineDark);
            for (const x of [6,24]) ring(x,y+3,3,3,iron,silver);
            dash(11,y+3,8,lichen);
        }
    } else {
        rails(5, 8, 23, 11, pine, moss, pineDark);
        ring(23,13,5,5,steel,silver);
        ring(23,13,3,3,deep,slate);
        rails(5,5,9,6,slate,silver,deep);
        dash(8,12,7,honey);
    }
});
part("ftk93", () => {
    rails(4, 10, 21, 12, carbon, silver, deep);
    rails(13, 9, 14, 13, steel, cold, iron);
    vent(15, 12, 4, blue, 1, 7, 3);
    rails(25, 11, 5, 9, teal, blue, slate);
    rails(3, 16, 7, 10, slate, silver, iron);
    dash(6, 12, 5, amber);
    tile(10, 6, 8, 6, slate);
    dash(12, 8, 5, cold);
});

finish(14);
