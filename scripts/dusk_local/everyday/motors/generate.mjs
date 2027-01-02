// Dusk vehicle bodywork and fixtures for Cataclysm: Fault Lines.
// Draw east-facing mounts, export north-facing art and corresponding paint masks.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
import { paintShatteredPane } from "../../vehicle_art.mjs";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out, { recursive: true });
let seed = 0,
    grid,
    ox = 0,
    oy = 0;
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
const cycle = (v, i) => v[i % v.length];
const seq = (n) => Array.from({ length: n }, (_, i) => i);
function hash(str) {
    let h = 31829;
    for (const c of str) h = (Math.imul(h, 31) + c.charCodeAt()) >>> 0;
    return h;
}
function r(x, y, w, h, c) {
    x = Math.round(x) + ox;
    y = Math.round(y) + oy;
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
                    (parseInt(fg.slice(i, i + 2), 16) * a + parseInt(bg.slice(i, i + 2), 16) * b) /
                        (a + b),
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
function rnd(n) {
    seed = (Math.imul(1664525, seed) + 1013904223) >>> 0;
    return Math.floor((seed / 4294967296) * n);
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
    for (let i = 0; i <= count; i++)
        r(x + ((X - x) * i) / count, y + ((Y - y) * i) / count, t, t, c);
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
                xs.push(
                    Math.round(p[i] + ((p[j] - p[i]) * (y - p[i + 1])) / (p[j + 1] - p[i + 1])),
                );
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

function at(x, y, draw, ...args) {
    ox += x;
    oy += y;
    draw(...args);
    ox -= x;
    oy -= y;
}
const paints = {
    k: ink,
    d: deep,
    s: slate,
    t: teal,
    u: blue,
    c: cold,
    w: bone,
    b: silver,
    r: rust,
    a: amber,
    g: gold,
    x: red,
    p: pine,
    m: moss,
    l: lichen,
    h: "#334f4f",
    o: "#755042",
    v: "#253e50",
    j: "#c47a50",
};
function stamp(rows, x, y, override = {}) {
    const colors = { ...paints, ...override };
    rows.forEach((row, j) => {
        for (let i = 0; i < row.length; i++)
            if (colors[row[i]]) r(x + i, y + j, 1, 1, colors[row[i]]);
    });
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
function pip(x, y, c = gold) {
    r(x, y, 3, 3, ink);
    dash(x, y, 2, c);
}

const slip = "#354f5e",
    steel = "#537380",
    edge = "#99b2ac",
    wood = "#855843",
    walnut = "#4d3739",
    honey = "#d9a16d",
    cedar = "#ad7756";
function rotate(src, n) {
    let a = src;
    for (let j = 0; j < ((n % 4) + 4) % 4; j++)
        a = a[0].map((_, x) => a.map((row) => row[x]).reverse());
    return a;
}
const chassis = "#20404e",
    body = "#316575",
    lit = "#76abad",
    rim = "#173443",
    shadowEdge = "#0e2936";
function floorPan() {
    r(0, 0, 32, 32, rim);
    r(0, 0, 31, 31, chassis);
    dash(0, 0, 31, slip);
    r(0, 0, 1, 30, slip);
}
function roofLight() {
    r(0, 5, 32, 27, body);
    r(0, 4, 32, 3, rim);
    dash(0, 7, 32, lit);
    r(0, 28, 32, 4, shadowEdge);
    dash(0, 27, 32, steel);
}
function pane(x, y, w, h) {
    tile(x, y, w, h, "#153443");
    poly(
        "#265364",
        x + 2,
        y + 2,
        x + w - 2,
        y + 2,
        x + w - 2,
        y + 6,
        x + 4,
        y + h - 4,
        x + 2,
        y + h - 4,
    );
    line(x + 4, y + h - 6, x + w - 6, y + 3, "#3e7782", 2);
    line(x + 10, y + h - 5, x + w - 4, y + 6, "#3d6875");
}
function shatteredPane(x, y, w, h) {
    paintShatteredPane({ tile, poly, trail }, x, y, w, h);
}
function crack() {
    for (let i = 0; i < 7; i++) {
        const a = i * 0.9 + 0.1,
            ex = Math.round(16 + 12 * Math.cos(a)),
            ey = Math.round(16 + 11 * Math.sin(a));
        trail(
            i % 2 ? edge : steel,
            16,
            16,
            Math.round(16 + 6 * Math.cos(a - 0.34)),
            Math.round(16 + 6 * Math.sin(a - 0.34)),
            ex,
            ey,
        );
    }
    oval(16, 16, 4, 3, deep);
    dash(14, 13, 5, silver);
}
const entries = [],
    masks = new Map(),
    art = new Map(),
    states = [];
const paint = new Map([
    ["#316575", "#f5947c"],
    ["#3b7480", "#f5947c"],
    ["#2a5565", "#d17d72"],
    ["#2d5564", "#d17d72"],
    ["#76abad", "#834962"],
    ["#173443", "#734b44"],
    ["#20404e", "#543d3f"],
    ["#47838e", "#66395b"],
]);
function save(cache, id, data) {
    const signature = data
        .flat()
        .map((c) => c || "_")
        .join("");
    if (!cache.has(signature)) {
        cache.set(signature, id);
        png(new URL(id + ".png", out), data);
    }
    return cache.get(signature);
}
function part(id, draw, paintable = false, openable = false) {
    const rows = [];
    for (let state of openable ? ["intact", "open", "broken"] : ["intact", "broken"]) {
        grid = blank(32, 32);
        seed = hash(id);
        draw(state === "broken", state === "open");
        states.push(grid);
        const name = "motor_" + id + "_" + state;
        const pixels = rotate(grid, -1);
        const row = { id: state === "intact" ? "vp_" + id : state, fg: save(art, name, pixels) };
        if (paintable) {
            const mask = pixels.map((line) => line.map((pixel) => paint.get(pixel) ?? "#000000"));
            if (mask.flat().every((color) => color === "#000000")) throw Error(name);
            row.masks = [{ type: "tint", fg: save(masks, "motor_mask_" + id + "_" + state, mask) }];
        }
        rows.push(row);
    }
    const [base, ...rest] = rows;
    entries.push({ ...base, rotates: true, multitile: true, additional_tiles: rest });
}
function tear() {
    poly(ink, 6, 7, 17, 12, 24, 8, 19, 19, 25, 26, 12, 24, 9, 18);
    trail(cedar, 6, 7, 10, 13, 15, 15, 11, 21, 17, 25);
    trail(steel, 24, 8, 18, 16, 21, 22);
    dash(14, 19, 4, walnut);
}
function ribbed() {
    r(0, 0, 32, 32, body);
    for (let y of [6, 15, 24]) {
        dash(0, y, 32, "#2a5565");
        dash(0, y + 1, 32, "#3b7480");
    }
}
for (const id of ["vertical", "vertical_left", "vertical_right"]) {
    part(
        "board_" + id,
        (broken) => {
            ribbed();
            if (id === "vertical") {
                for (const y of [0, 28]) {
                    r(0, y, 32, 4, rim);
                    dash(0, y + 1, 32, lit);
                }
            } else {
                r(0, 0, 32, 4, ink);
                dash(0, 4, 32, lit);
                dash(0, 5, 32, lit);
                r(0, 27, 32, 5, rim);
                dash(0, 27, 32, steel);
            }
            r(4, 6, 3, 21, "#2a5565");
            r(4, 6, 1, 21, lit);
            for (const y of [8, 24]) dash(5, y, 2, edge);
            if (broken) tear();
            if (id.endsWith("right")) grid.reverse();
        },
        true,
    );
}
for (const id of ["horizontal", "horizontal_front", "horizontal_rear"]) {
    part(
        "board_" + id,
        (broken) => {
            ribbed();
            for (const x of [1, 10, 19]) {
                r(x, 0, 2, 32, rim);
                r(x + 1, 0, 1, 32, lit);
            }
            if (id !== "horizontal") {
                r(28, 0, 4, 32, ink);
                r(26, 0, 2, 32, lit);
            } else r(30, 0, 2, 32, rim);
            if (broken) tear();
            if (id.endsWith("rear")) grid = grid.map((row) => row.reverse());
        },
        true,
    );
}
for (const corner of ["nw", "ne", "sw", "se"]) {
    part(
        "board_" + corner,
        (broken) => {
            const rear = corner.startsWith("s");
            poly(ink, 0, 0, 24, 0, 32, 8, 32, 32, 0, 32);
            poly(body, 0, 4, 23, 4, 28, 9, 28, 32, 0, 32);
            for (const offset of [4, 5])
                trail(lit, 0, offset, 22, offset, 31 - offset, 9, 31 - offset, 31);
            trail("#2a5565", 0, 15, 10, 15, 18, 23, 18, 31);
            trail(rim, 0, 27, 5, 27, 8, 30, 8, 31);
            if (rear) {
                panel(21, 11, 7, 15, broken ? slip : rust, broken ? steel : red, ink);
                dash(22, 15, 4, broken ? ink : gold);
            } else {
                r(20, 9, 3, 23, rim);
                r(19, 9, 1, 23, lit);
                dash(13, 11, 6, silver);
            }
            if (broken) tear();
            if (rear) grid = grid.map((row) => row.reverse());
            if (corner.endsWith("e")) grid.reverse();
        },
        true,
    );
}
part(
    "halfboard_cover",
    (broken) => {
        ribbed();
        r(28, 0, 4, 32, ink);
        r(27, 0, 2, 32, lit);
        panel(2, 3, 22, 26, body, lit, rim);
        for (const y of [9, 14, 19]) {
            dash(6, y, 12, deep);
            dash(6, y + 1, 12, steel);
        }
        if (broken) tear();
    },
    true,
);
part(
    "roof",
    (broken) => {
        ribbed();
        r(0, 0, 2, 32, "#2d5564");
        r(2, 0, 1, 32, lit);
        if (broken) tear();
    },
    true,
);
for (const kind of ["door_sliding", "door_shutter", "hatch"]) {
    part(
        kind,
        (broken, open) => {
            const sliding = kind === "door_sliding",
                hatch = kind === "hatch";
            if (open) {
                floorPan();
                r(0, 0, 6, 32, body);
                r(5, 0, 2, 32, amber);
                if (sliding) {
                    r(1, 0, 5, 32, rim);
                    r(2, 2, 3, 28, lit);
                    r(0, 25, 32, 4, body);
                    dash(7, 24, 25, amber);
                    r(29, 0, 3, 32, steel);
                } else if (hatch) {
                    r(24, 0, 8, 32, body);
                    r(25, 0, 2, 32, lit);
                    r(29, 0, 3, 32, rim);
                } else {
                    for (let y = 0; y < 32; y += 7) dash(2, y, 3, ink);
                    r(29, 0, 3, 32, slip);
                }
            } else if (sliding) {
                roofLight();
                (broken ? shatteredPane : pane)(2, 9, 28, 16);
                r(1, 5, 2, 25, ink);
                r(29, 5, 2, 25, ink);
                dash(0, 27, 32, lit);
                dash(6, 25, 10, silver);
                grid.reverse();
            } else if (hatch) {
                ribbed();
                (broken ? shatteredPane : pane)(6, 2, 20, 28);
                r(1, 0, 3, 32, ink);
                r(4, 0, 2, 32, lit);
                r(4, 11, 3, 10, ink);
                r(5, 13, 1, 6, silver);
            } else {
                ribbed();
                for (let x = 6; x < 30; x += 4) {
                    r(x, 0, 1, 32, steel);
                    r(x + 1, 0, 1, 32, rim);
                }
                r(0, 0, 4, 32, ink);
                r(4, 0, 1, 32, lit);
                panel(9, 10, 4, 12, ink, edge, deep);
                if (broken) tear();
            }
        },
        true,
        true,
    );
}
for (const dir of ["vertical", "horizontal"]) {
    part("aisle_" + dir, (broken) => {
        floorPan();
        r(0, 4, 32, 24, slip);
        for (const y of [3, 27]) dash(0, y, 32, edge);
        for (let x = 3; x < 32; x += 6) {
            r(x, 8, 1, 16, deep);
            r(x + 1, 8, 1, 16, steel);
        }
        if (broken) tear();
        if (dir === "horizontal") grid = rotate(grid, 1);
    });
}
part(
    "trunk_flat",
    (broken) => {
        ribbed();
        panel(2, 2, 28, 28, body, lit, rim);
        panel(4, 11, 5, 10, ink, edge, deep);
        dash(22, 5, 4, edge);
        if (broken) tear();
    },
    true,
);
for (const id of ["box", "animal_compartment"]) {
    part(id, (broken) => {
        floorPan();
        panel(3, 3, 26, 26, steel, edge, deep);
        if (id === "box") {
            for (let x of [7, 22]) r(x, 5, 2, 21, slip);
            panel(12, 13, 8, 6, deep, silver, ink);
        } else {
            tile(6, 6, 20, 20, deep);
            for (let y = 7; y < 26; y += 4) dash(7, y, 18, edge);
            r(15, 7, 2, 18, steel);
        }
        if (broken) tear();
    });
}
part(
    "box_wheelbarrow",
    (broken) => {
        panel(22, 12, 10, 9, deep, steel, ink);
        for (const y of [6, 24]) {
            r(0, y, 14, 3, ink);
            dash(0, y + 1, 14, honey);
        }
        poly(ink, 6, 4, 23, 4, 29, 10, 29, 23, 22, 29, 6, 29);
        poly(body, 8, 6, 22, 6, 27, 11, 27, 22, 21, 27, 8, 27);
        panel(10, 8, 14, 17, slip, edge, rim);
        dash(9, 6, 12, lit);
        if (broken) tear();
    },
    true,
);
part(
    "saddle_motor",
    (broken) => {
        r(0, 11, 32, 10, ink);
        r(0, 13, 32, 5, body);
        dash(0, 13, 32, lit);
        panel(4, 8, 16, 16, walnut, cedar, ink);
        panel(15, 11, 9, 10, walnut, cedar, ink);
        for (const y of [4, 19]) r(25, y, 3, 9, edge);
        for (const y of [3, 23]) r(24, y, 5, 6, deep);
        if (broken) tear();
    },
    true,
);
for (const side of ["left", "right"]) {
    part(
        "wing_mirror_" + side,
        (broken) => {
            line(8, 30, 12, 20, ink, 5);
            line(9, 31, 13, 19, steel, 3);
            panel(9, 11, 10, 15, body, lit, ink);
            r(11, 13, 3, 10, broken ? deep : edge);
            if (broken) line(10, 21, 16, 15, ink, 2);
            if (side === "right") grid.reverse();
        },
        true,
    );
}
for (const kind of [
    "wheel",
    "wheel_wide",
    "wheel_wide_or",
    "wheel_small",
    "wheel_barrow",
    "wheel_caster",
    "mounted_spare_tire",
]) {
    part(kind, (broken) => {
        if (kind === "mounted_spare_tire") {
            oval(16, 16, 15, 15, ink);
            oval(16, 16, 12, 12, deep);
            oval(16, 16, 9, 9, steel);
            oval(16, 16, 7, 7, deep);
            oval(16, 16, 4, 4, edge);
            for (let x of [11, 19]) for (let y of [11, 19]) r(x, y, 3, 3, ink);
            if (broken) {
                line(8, 19, 20, 12, ink, 3);
                line(10, 21, 21, 14, cedar, 2);
            }
        } else {
            const w =
                kind === "wheel_caster"
                    ? 7
                    : kind === "wheel_barrow"
                      ? 10
                      : kind === "wheel_small"
                        ? 12
                        : 15;
            const h = kind.includes("wide")
                ? 11
                : kind === "wheel_caster"
                  ? 4
                  : kind === "wheel_small"
                    ? 6
                    : 7;
            const d = kind.endsWith("or") ? 5 : 3;
            panel(16 - w, 16 - h, 2 * w, 2 * h, deep, steel, ink);
            for (let x = 18 - w; x < 14 + w; x += d) {
                line(x, 19 - h, x + 2, 16, slip, d === 5 ? 2 : 1);
                line(x + 2, 16, x, 13 + h, slip, d === 5 ? 2 : 1);
            }
            dash(16 - w, 16, 2 * w, ink);
            if (kind === "wheel_small") {
                r(0, 15, 15, 3, ink);
                dash(0, 15, 15, edge);
                r(13, 12, 4, 8, steel);
            }
            if (broken) {
                // Break the outside contour as well as the tread. This remains
                // visible when low light removes the color of the exposed cord.
                const top = 16 - h;
                const cut = 16 + Math.floor(w / 4);
                for (let depth = 0; depth < 4; depth++) {
                    grid[top + depth].fill(null, cut + depth, cut + 6);
                }
                line(cut - 2, top + 2, cut + 2, top + 5, ink, 3);
                line(cut - 2, top + 1, cut + 1, top + 4, "#c9aa88", 2);
            }
        }
    });
}
for (const kind of ["red", "blue"]) {
    part("light_" + kind, (broken) => {
        floorPan();
        panel(7, 1, 18, 30, steel, edge, ink);
        const color = kind === "red" ? "#ae403c" : "#376794";
        panel(
            9,
            3,
            14,
            26,
            broken ? slip : color,
            broken ? steel : kind === "red" ? red : blue,
            deep,
        );
        for (let y = 8; y < 26; y += 5)
            dash(11, y, 9, broken ? ink : kind === "red" ? red : "#71abc9");
        if (broken) crack();
    });
}
part("foldable_solar_panel", (broken) => {
    panel(1, 3, 30, 26, slip, edge, ink);
    for (let y of [5, 16])
        for (let x of [3, 12, 21]) {
            tile(x, y, 9, 11, "#285078");
            dash(x + 1, y + 1, 6, "#678fac");
            r(x + 4, y + 2, 1, 8, slate);
        }
    if (broken) crack();
});
part("vehicle_scoop", (broken) => {
    floorPan();
    panel(6, 2, 25, 28, steel, edge, ink);
    panel(9, 5, 19, 22, slip, deep, edge);
    for (let y = 4; y < 30; y += 5) dash(26, y, 6, amber);
    if (broken) tear();
});
for (const id of [
    "hdframe_horizontal",
    "hdframe_horizontal_2",
    "frame_vertical_2",
    "frame_horizontal",
    "frame_vertical",
]) {
    part(id, (broken) => {
        const heavy = id.startsWith("hdframe"),
            th = heavy ? 7 : 5;
        for (const y of [3, 23]) panel(0, y, 32, th, heavy ? steel : slip, edge, ink);
        if (id.endsWith("_2")) {
            line(4, 8, 27, 24, ink, 5);
            line(4, 8, 27, 24, steel, 3);
        } else panel(13, 5, 6, 22, heavy ? steel : slip, edge, ink);
        if (broken) {
            for (let y = 21; y < 30; y++) grid[y].fill(null, 7, 19);
            line(8, 21, 18, 26, cedar, 2);
        }
        if (id.includes("horizontal")) grid = rotate(grid, 1);
    });
}
writeFileSync(new URL("entries.json", out), JSON.stringify(entries, null, 2) + "\n");
grid = blank(12 * 34 + 2, Math.ceil(states.length / 12) * 34 + 2, ink);
for (const [i, cell] of states.entries()) {
    const x = 2 + (i % 12) * 34,
        y = 2 + Math.floor(i / 12) * 34;
    r(x, y, 32, 32, "#273e49");
    cell.forEach((row, j) =>
        row.forEach((c, k) => {
            if (c) r(x + k, y + j, 1, 1, c);
        }),
    );
}
png(new URL("./sample.png", import.meta.url), grid, 3);
console.log(
    entries.length,
    "keys",
    states.length,
    "states",
    art.size,
    "sprites",
    masks.size,
    "masks",
);
