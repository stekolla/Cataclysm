// Cataclysm: Fault Lines • Dusk stowed robots, kits and wrecks, 32px. Run from the checkout root.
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
const stem = "robots";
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

const jade = "#459583",
    pearl = "#cad9d9",
    rose = "#dc9782";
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

// Recessed catches belong to the folded housings. Nothing projects light or
// carries a UI symbol. Deployed actors and generic salvage use their own art.
function latch(x, y, c = steel) {
    tile(x, y, 7, 4, c);
    dash(x + 2, y + 2, 3, deep);
}
function closedLens(x, y, a, h = teal) {
    ring(x, y, a, a, slate, h);
    oval(x, y, a - 1, a - 1, deep);
    arc(x, y, a - 1, a - 1, 170, 280, iron);
    dash(x - 1, y - 1, 2, h);
}

// Low top views with nested housings distinguish transport packs from live bots.
// Hub android variants have matching ceramic shoulder inserts and dark visors.
batch(
    [
        ["hub_bodyguard", steel, silver, "plate"],
        ["hub_assault", slate, ice, "light"],
        ["hub_regenerative", jade, mint, "flex"],
        ["hub_electric", iron, blue, "coil"],
        ["bot_nursebot", whiteCase, cold, "nurse"],
        ["bot_grocerybot", teal, blue, "smile"],
        ["bot_grocerybot_busted", steel, slate, "dent"],
        ["bot_broken_cyborg", olive, moss, "broken"],
        ["bot_prototype_cyborg", pine, silver, "proto"],
    ],
    (c, h, shape) => {
        const medical = shape === "nurse",
            shop = shape === "smile" || shape === "dent",
            cyborg = shape === "broken" || shape === "proto";
        const wide = shape === "plate" || medical;
        bevel(7, 10, 18, 16, c, h, iron);
        // Bent knees and forearms lie across the chest instead of extending down.
        for (let [x, d] of [
            [6, 1],
            [22, -1],
        ]) {
            const u = x + (wide ? -d : 0);
            if (medical) rod(u, 12, u - d, 21, steel, 2, silver);
            rod(u, 11, u + d, 18, slate, 3, steel);
            if (shape === "flex") ring(u + 1, 13, 3, 4, c, h);
            else rails(u - 1, 9, wide ? 7 : 6, 9, c, h, iron);
            if (shape === "coil") {
                r(u, 11, 4, 5, iron);
                for (let y of [11, 14]) dash(u, y, 4, amber);
            }
            if (shape === "plate") dash(u, 14, 5, iron);
            rod(u + d, 18, u + 5 * d, 20, c, 3, h);
            tile(x + d * 3, 21, 7, 5, iron);
            dash(x + 1 + d * 3, 22, 5, h);
        }
        bevel(10, 5, 12, 11, cyborg ? c : whiteCase, h, slate);
        if (medical || shop) {
            dash(12, 10, 3, deep);
            dash(17, 10, 3, deep);
            if (shop) trail(iron, 13, 12, 14, 13, 17, 13, 18, 12);
            if (medical) {
                r(12, 6, 7, 4, "#237353");
                dash(13, 8, 5, bone);
                r(15, 6, 1, 4, bone);
                r(12, 15, 7, 7, "#237353");
                r(14, 16, 3, 5, bone);
                dash(13, 18, 5, bone);
            }
            if (shape === "dent") {
                split(18, 6, slate);
                dash(7, 14, 3, rust);
            }
        } else if (cyborg) {
            r(12, 8, 6, 5, rose);
            dash(12, 10, 4, deep);
            r(16, 8, 4, 6, slate);
            dash(17, 10, 3, ink);
            if (shape === "broken") {
                fray(21, 11);
                split(12, 15);
                r(11, 6, 4, 3, iron);
            } else dash(12, 8, 6, silver);
        } else {
            tile(11, 8, 10, 6, deep);
            dash(13, 9, 6, slate);
            dash(14, 14, 4, jade);
            if (shape === "plate") {
                r(10, 12, 12, 2, steel);
                dash(12, 13, 8, slate);
            }
            if (shape === "light") {
                for (let x of [9, 20]) r(x, 11, 2, 6, teal);
            }
            if (shape === "flex") ring(15, 17, 3, 2, pineDark, mint);
            if (shape === "coil") dash(12, 17, 8, amber);
        }
        if (!medical) latch(12, 19, h);
    },
);
// Folding rotors, intact lens shutters and clean conduits distinguish these
// pickups from crumpled, disconnected wrecks.
function rotor(x, y, c, h) {
    ring(x, y, 4, 3, iron, steel);
    dash(x - 3, y, 7, h);
    r(x - 1, y - 1, 3, 3, c);
    dot(x, y, silver);
}
batch(
    [
        ["bot_EMP_hack", teal, blue, "pulse"],
        ["bot_c4_hack", steel, silver, "block"],
        ["bot_mininuke_hack", plum, violet, "heavy"],
        ["bot_eyebot", steel, silver, "lens"],
        ["hub_recon", jade, blue, "hub"],
    ],
    (c, h, k) => {
        const wide = k === "heavy",
            camera = k === "lens" || k === "hub";
        for (let [x, y] of [
            [8, 10],
            [23, 10],
            [8, 21],
            [23, 21],
        ]) {
            rod(14, 15, x, y, iron, 2, steel);
            rotor(x, y, c, h);
        }
        if (camera) {
            bevel(9, 7, 14, 16, c, h, iron);
            closedLens(15, 15, k === "hub" ? 6 : 5, k === "hub" ? blue : steel);
            if (k === "hub") for (let x of [10, 19]) dash(x, 8, 3, pearl);
            else vent(12, 20, 4, iron, 1, 2, 2);
        } else {
            bevel(wide ? 9 : 10, wide ? 5 : 8, wide ? 14 : 12, wide ? 21 : 15, c, h, iron);
            if (k === "pulse") {
                for (let y of [11, 14, 17]) line(12, y + 1, 19, y - 1, deep, 2);
            }
            if (k === "block") {
                r(12, 10, 8, 11, slate);
                r(15, 10, 2, 11, silver);
                dash(12, 14, 8, silver);
            }
            if (wide) {
                tile(11, 8, 10, 15, plum);
                r(12, 9, 2, 12, violet);
                dash(12, 13, 8, iron);
            }
            latch(12, 20, h);
        }
    },
);
part("hub_recon_kit", () => {
    hollow(10, 4, 12, 9, slate, steel);
    bevel(4, 9, 24, 17, steel, pearl, iron);
    tile(6, 11, 20, 12, deep);
    rod(8, 13, 16, 19, teal, 1);
    rod(8, 19, 16, 13, teal, 1);
    closedLens(12, 16, 3, mint);
    rails(19, 12, 6, 10, jade, silver, deep);
    r(20, 14, 4, 4, slate);
    dash(21, 19, 2, blue);
    latch(12, 22);
});
batch(
    [
        ["bot_copbot", false],
        ["bot_riotbot", true],
    ],
    (riot) => {
        for (let [x, y] of [
            [7, 18],
            [15, 22],
            [23, 18],
        ])
            hub(x, y, 4, iron, steel);
        bevel(6, 8, 20, 15, riot ? iron : slate, steel, deep);
        rails(8, 6, 16, 8, steel, silver, iron);
        tile(10, 9, 12, 6, deep);
        dash(11, 10, 5, slate);
        r(9, 7, 5, 2, cherry);
        r(18, 7, 5, 2, ice);
        if (riot) {
            for (let x of [7, 16]) rails(x, 14, 9, 9, slate, ice, deep);
        } else {
            vent(10, 16, 4, iron, 2, 3, 3);
        }
        latch(12, 20);
    },
);
part("bot_hazmatbot", () => {
    for (let x of [5, 21]) {
        tile(x, 10, 6, 13, pine);
        dash(x + 1, 12, 4, moss);
        hub(x + 2, 22, 3, iron, steel);
    }
    bevel(7, 6, 18, 19, copper, amber, iron);
    tile(10, 8, 12, 6, slate);
    dash(12, 10, 8, deep);
    closedLens(15, 18, 5, steel);
    arc(15, 18, 3, 3, 15, 150, teal);
    for (let x of [6, 23]) dash(x, 16, 3, amber);
});
part("bot_molebot", () => {
    for (let j = 0; j < 8; j++) {
        let a = Math.PI * (0.5 + j * 0.22),
            x = 15 + Math.round(8 * Math.cos(a)),
            y = 15 + Math.round(6 * Math.sin(a));
        ring(x, y, 4, 4, iron, steel);
        oval(x - 1, y - 1, 3, 3, pine);
        dash(x - 2, y - 2, 4, moss);
    }
    poly(ink, 12, 16, 22, 11, 27, 21, 15, 22);
    poly(steel, 13, 16, 21, 12, 26, 20, 16, 21);
    line(19, 14, 22, 20, iron, 2);
    line(16, 15, 18, 20, slate);
    dash(20, 14, 3, cold);
});
batch(
    [
        ["bot_skitterbot", slate, teal, 0],
        ["bot_science_bot", whiteCase, silver, 1],
        ["bot_tripod", pine, moss, 2],
        ["bot_chickenbot", pineDark, olive, 3],
    ],
    (c, h, t) => {
        for (let [x, d] of [
            [6, 1],
            [24, -1],
        ]) {
            if (t === 3) {
                rod(x, 9, x + d * 5, 15, iron, 3, steel);
                rod(x + d * 5, 15, x, 22, iron, 3, teal);
                hub(x + 1, 21, 3, steel, silver);
            } else {
                for (let y of [t === 0 ? 10 : 8, 15, 21]) {
                    rod(x, y, x + d * 5, y + 2, slate, 2, steel);
                    rod(x, y, x + d * 2, y - 3, iron, 1, h);
                }
            }
        }
        if (t === 3) {
            bevel(8, 6, 16, 17, c, h, deep);
            rails(8, 9, 16, 7, olive, moss, iron);
            dash(11, 12, 10, deep);
        } else {
            ring(15, 15, 7 + t, 7 + t, c, h);
            ring(15, 15, 5 + t, 4 + t, iron, steel);
        }
        if (t === 1) for (let y of [13, 16]) vent(11, y, 4, silver, 1, 1, 3);
        else if (t === 2) {
            closedLens(15, 15, 4, steel);
            rod(14, 19, 14, 24, slate, 3, silver);
        } else latch(12, t === 0 ? 13 : 17, h);
    },
);

// Tracked hulls are viewed from above, with stowed barrels and track shoes
// facing the camera. Active units in Dusk are presented in profile.
function track(x, y, w, h, c = iron, edge = steel) {
    rails(x, y, w, h, c, edge, deep);
    for (let j = y + 3; j < y + h - 2; j += 3) dash(x + 1, j, w - 2, deep);
}
batch(
    [
        ["hub_talon", jade, blue, "laser"],
        ["bot_secubot", slate, steel, "rifle"],
        ["bot_talon_m202a1", olive, lichen, "rack"],
        ["bot_talon_m249", pine, moss, "belt"],
        ["bot_talon_m2hb", iron, steel, "heavy"],
        ["bot_tankbot", pineDark, moss, "tank"],
    ],
    (c, h, k) => {
        const tank = k === "tank",
            y = tank ? 5 : 7;
        for (let x of [4, 22]) track(x, y, 6, 26 - y, iron, tank ? steel : slate);
        bevel(8, y + 1, 16, 24 - y, c, h, iron);
        tile(10, y + 4, 12, 18 - y, iron);
        if (k === "rack") {
            rails(10, 8, 12, 11, c, h, deep);
            for (let x of [12, 17]) for (let v of [10, 14]) r(x, v, 3, 3, ink);
        } else if (k === "laser") {
            closedLens(15, 14, 6, teal);
            r(14, 7, 4, 5, steel);
            dash(14, 8, 4, silver);
            dash(11, 18, 9, mint);
            r(11, 20, 3, 3, steel);
        } else if (tank) {
            ring(15, 13, 7, 7, pine, moss);
            tile(10, 9, 11, 8, pineDark);
            rod(14, 8, 14, 18, iron, 3, steel);
            for (let x of [9, 20]) tile(x, 15, 4, 7, olive);
        } else {
            rod(k === "heavy" ? 13 : 14, 9, k === "heavy" ? 13 : 14, 19, slate, k === "heavy" ? 5 : 3, steel);
            if (k === "belt") {
                tile(17, 11, 6, 8, olive);
                vent(18, 13, 2, honey, 1, 4, 2);
            }
            if (k === "heavy") {
                dash(14, 10, 4, deep);
                dash(14, 12, 4, deep);
                tile(11, 16, 9, 5, slate);
            }
            if (k === "rifle") {
                tile(10, 9, 6, 5, iron);
                dash(11, 10, 4, silver);
            }
        }
        latch(12, 21, tank ? steel : h);
    },
);
// Swivel mounts stowed flat, with the central pivot and brace visible.
batch(
    [
        ["bot_laserturret", silver, whiteCase, "laser"],
        ["bot_turret_riot", slate, red, "riot"],
        ["bot_turret_searchlight", olive, moss, "lamp"],
        ["bot_turret_light", steel, silver, "light"],
        ["bot_turret_medium", pine, moss, "medium"],
        ["bot_turret_longrange", pineDark, moss, "long"],
        ["bot_turret_antimateriel", iron, steel, "heavy"],
        ["bot_turret_mark19", olive, honey, "drum"],
    ],
    (c, h, k) => {
        const a = k === "light" ? 8 : 10;
        ring(15, 17, a, 8, iron, steel);
        for (let x of [14 - a, 13 + a]) rails(x, 12, 5, 12, c, h, deep);
        bevel(8, 8, 16, 15, c, h, slate);
        if (k === "lamp") {
            ring(15, 14, 7, 7, iron, steel);
            ring(15, 14, 5, 5, whiteCase, cold);
            line(12, 16, 17, 11, pearl);
            dash(16, 17, 3, steel);
        } else if (k === "laser") {
            closedLens(15, 13, 6, teal);
            for (let [x, y] of [
                [11, 11],
                [16, 11],
                [14, 15],
            ]) {
                r(x, y, 4, 3, slate);
                dot(x + 1, y + 1, ice);
            }
        } else if (k === "drum") {
            ring(16, 14, 6, 6, c, h);
            oval(16, 14, 4, 4, iron);
            radial(16, 14, 3, 3, 6, (x, y) => r(x - 1, y - 1, 2, 2, deep));
        } else if (k === "riot") {
            rails(7, 9, 18, 8, slate, steel, deep);
            r(9, 10, 6, 2, red);
            r(16, 10, 6, 2, ice);
            dash(10, 14, 11, deep);
        } else {
            const long = k === "long" || k === "heavy",
                width = k === "heavy" ? 5 : 3;
            const y = long ? 4 : 8;
            rod(14, y, 14, 17, iron, width, steel);
            tile(11, 15, 10, 6, slate);
            dash(12, 16, 8, h);
            if (k === "long") {
                rod(11, 8, 11, 13, steel, 1, silver);
                dash(14, 5, 3, deep);
            }
            if (k === "heavy") for (let v of [6, 9, 12]) dash(14, v, 5, slate);
            if (k === "medium") vent(18, 10, 2, iron, 1, 6, 2);
            if (k === "light") dash(13, 12, 5, deep);
        }
        latch(12, 21, steel);
    },
);
batch(
    [
        ["bot_dispatch", olive, gold],
        ["bot_dispatch_military", pineDark, moss],
    ],
    (c, h) => {
        track(5, 9, 6, 16);
        track(21, 9, 6, 16);
        bevel(8, 7, 16, 17, c, h, iron);
        rails(6, 6, 20, 7, c, h, deep);
        tile(10, 12, 12, 9, deep);
        for (let y of [13, 17])
            for (let x of [11, 17]) {
                r(x, y, 4, 3, c);
                dash(x + 1, y + 1, 2, h);
            }
        latch(12, 21, h);
    },
);
batch(
    [
        ["bot_mech_recon", slate, ice, "scope"],
        ["bot_mech_combat", cherry, red, "cannon"],
        ["bot_mech_lifter", copper, amber, "fork"],
    ],
    (c, h, kind) => {
        bevel(8, 6, 16, 19, c, h, iron);
        for (const [x, d] of [
            [5, 1],
            [22, -1],
        ]) {
            rails(x, 10, 6, 13, c, h, deep);
            hub(x + 2, 12, 3, steel, silver);
            rod(x + 1, 19, x + 1 + 4 * d, 22, iron, 3, steel);
        }
        tile(11, 8, 10, 10, deep);
        r(12, 10, 8, 6, slate);
        dash(12, 10, 6, teal);
        if (kind === "scope") {
            closedLens(21, 10, 4, teal);
            rod(7, 7, 9, 19, slate, 2, silver);
        } else if (kind === "fork") {
            rod(6, 16, 12, 20, c, 3, h);
            rod(22, 16, 16, 20, c, 3, h);
            vent(12, 10, 3, iron, 1, 6, 3);
        } else {
            for (let j = 0; j < 3; j++) dash(5, 15 + j * 2, 7, steel);
            ring(22, 16, 4, 5, iron, steel);
            vent(20, 13, 3, slate, 1, 7, 2);
        }
        latch(12, 20, h);
    },
);

// The seven recoverable wrecks use circuitry's broken shell treatment.
// None use the compact, symmetrical deployed-unit transport pose.
batch(
    [
        ["broken_hub_assault", slate, ice, "light"],
        ["broken_hub_bodyguard", steel, silver, "plate"],
        ["broken_hub_regenerative", jade, mint, "flex"],
        ["broken_hub_electric", iron, blue, "coil"],
    ],
    (c, h, k) => {
        rod(13, 18, 23, 22, iron, 4, steel);
        rod(18, 19, 24, 13, slate, 3, teal);
        hub(22, 19, 3, iron, steel);
        poly(ink, 8, 12, 16, 6, 23, 11, 22, 20, 16, 24, 8, 18);
        poly(c, 9, 12, 16, 7, 22, 11, 21, 20, 16, 23, 9, 18);
        line(13, 10, 17, 8, h);
        if (k === "plate") {
            rails(15, 7, 9, 13, steel, silver, iron);
            dash(16, 12, 6, deep);
            dash(16, 16, 6, deep);
        } else if (k === "flex") {
            ring(19, 14, 5, 5, jade, mint);
            oval(19, 14, 3, 3, pineDark);
        } else if (k === "coil") {
            tile(15, 10, 8, 11, slate);
            for (let y = 11; y < 20; y += 3) dash(16, y, 6, amber);
        } else {
            dash(13, 14, 6, ice);
            line(21, 20, 25, 24, ice, 2);
        }
        split(17, 9, h);
        fray(22, 12);
        rod(13, 20, 7, 21, slate, 3, steel);
        ring(8, 15, 5, 5, whiteCase, silver);
        tile(5, 13, 7, 5, deep);
        dash(6, 14, 3, slate);
        split(11, 11);
    },
);
part("broken_hub_recon", () => {
    rod(5, 11, 19, 19, iron, 3, steel);
    rod(9, 20, 19, 12, teal, 2, steel);
    rotor(8, 10, jade, blue);
    rotor(22, 21, jade, blue);
    rotor(8, 21, jade, blue);
    fray(19, 12);
    ring(14, 16, 7, 7, jade, pearl);
    closedLens(13, 17, 5, teal);
    split(15, 11, blue);
});
batch(
    [
        ["broken_hub_talon", jade, blue, false],
        ["broken_uafv_xm246e1", pine, moss, true],
    ],
    (c, h, tank) => {
        rails(4, 13, 24, 11, c, h, iron);
        rod(8, 12, 22, 14, iron, 4, steel);
        if (tank) {
            poly(ink, 6, 13, 10, 6, 21, 7, 26, 15, 10, 19);
            poly(c, 7, 13, 11, 7, 20, 8, 25, 14, 10, 18);
            rod(16, 10, 25, 13, iron, 4, steel);
            tile(6, 8, 7, 10, c);
            dash(7, 10, 5, h);
            dash(7, 13, 5, deep);
        } else {
            rails(6, 10, 18, 9, slate, teal, iron);
            line(12, 12, 21, 16, silver);
            ring(13, 12, 6, 6, c, h);
            closedLens(12, 13, 4, h);
        }
        split(15, 9, h);
        fray(22, 13);
        for (let x of [7, 13, 19]) hub(x, 21, 3, iron, steel);
        rod(6, 23, 16, 24, slate, 1, steel);
        trail(ink, 17, 24, 21, 23, 24, 24, 27, 22);
    },
);

finish(10);
