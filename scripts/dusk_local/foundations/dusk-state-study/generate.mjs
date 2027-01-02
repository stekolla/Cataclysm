// Cataclysm: Fault Lines • Dusk neighborhood art pilot
// Run with Node 22.2+. All coordinates are native integer pixels.
import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { crc32, deflateSync } from "node:zlib";
import { variants, shadow, joins, font } from "./parts.mjs";
import { facings, furniture } from "./furniture.mjs";
import { paintShatteredPane } from "../../vehicle_art.mjs";
const dir = dirname(fileURLToPath(import.meta.url));
const { obs, vehicles } = JSON.parse(readFileSync(join(dir, "observations.txt"), "utf8"));
const out = process.argv[2] ? resolve(process.argv[2]) : dir;
mkdirSync(out, { recursive: true });
const save = (p, data) => writeFileSync(join(out, p), data);
const json = (p, x) => save(p, JSON.stringify(x, null, 2) + String.fromCharCode(10));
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
        for (let i = 0; i < row.length; i++) if (colors[row[i]]) r(x + i, y + j, 1, 1, colors[row[i]]);
    });
}
function actor() {
    oval(16, 29, 11, 2, "#08192288");
    stamp(
        [
            "          kkkkkk",
            "        kkuuuuubkk",
            "       kccbbtttttsk",
            "      kbbtttsssttsk",
            "      kkkkkkkdsssddk",
            "      kdwgjkkkdssddk",
            "       kgjokkkddddk",
            "       kjjokkkddkk",
            "      kkaaaggggaakkk",
            "     kragaaaarrrkkpmk",
            "    karrrkssbttskmppk",
            "   arkkkuusskbtskdphk",
            "  rk  kbstsdkutskpmpk",
            "     kbsttdskttdkddhk",
            "     kttsdkktssdkpphk",
            "    kdssdkddtssdkhdhk",
            "    kokkkvsktddkddkk",
            "    kdkossskoookkk",
            "     kkdsbtkrjkdsk",
            "      kttsdkdkvssk",
            "      kssdddkkdddk",
            "     kksdvkkkkdvdk",
            "      ksvdk  ksvdk",
            "      ksvdk  kdvdkk",
            "     ksvdk    ksvdk",
            "     ksvdk    kdvdk",
            "    kkdddk    kdddk",
            "   kjojok      koojk",
            "  kddkvvk     kddvvk",
            "  kkkkkkk     kkkkkk",
        ],
        4,
        1,
    );
}

function helmet() {
    stamp(
        [
            "           ggg",
            "         ggwwwgg",
            "       gggaagaaggg",
            "     ggaaragagaarag",
            "    ggaarragagaarrag",
            "   ggaaarakkkkkarraaag",
            "  gwaaaakkgggggkkaraag",
            "  gaaaakgkrrrrrkgkaraag",
            " gaajaaagkwwwwwkgaaraag",
            " gararargkrrrrwkgrraraag",
            " gajraragkrrwwrkgjajroag",
            " gajajargkrwrrrkgjrrroag",
            " gajajargkrwrrrkgjroroag",
            "agggggggkgkrrrkgkggggaaaag",
            "wwwwwwwwwkgggggkaaaaaaaaaar",
            "gaaaaaaaaakgggkrrrrrrrrrrro",
            " rrrrrookkkkkkkkkkkkoorrro",
            "    oorrraaaaaaaaarrroo",
        ],
        2,
        7,
    );
}
function lantern() {
    trail(teal, 6, 12, 5, 7, 10, 2, 21, 2, 26, 7, 25, 12);
    r(12, 5, 8, 4, slate);
    dash(12, 5, 8, cold);
    dash(14, 7, 4, ink);
    r(7, 9, 18, 2, teal);
    dash(7, 9, 15, cold);
    r(8, 11, 16, 1, slate);
    r(7, 11, 2, 15, slate);
    r(23, 11, 2, 15, slate);
    r(7, 13, 1, 10, blue);
    r(23, 13, 1, 10, teal);
    trail(gold, 12, 12, 10, 15, 10, 20, 12, 23, 19, 23, 21, 20, 21, 15, 19, 12);
    stamp(["    a", "   aa", "  aga", "  agg a", " aggwa", " agwwg", "  gwwg", "   gg"], 12, 13);
    r(12, 22, 8, 2, amber);
    dash(14, 22, 4, bone);
    r(6, 24, 20, 2, teal);
    r(7, 26, 18, 3, slate);
    dash(7, 24, 10, cold);
    dash(8, 28, 16, teal);
    r(14, 24, 4, 4, ink);
    r(15, 25, 2, 2, gold);
    r(8, 26, 2, 2, blue);
}
function pack() {
    r(8, 9, 16, 19, "#405b51");
    r(6, 11, 19, 14, "#405b51");
    r(5, 6, 22, 5, pine);
    r(6, 5, 20, 5, moss);
    dash(7, 5, 18, lichen);
    r(23, 6, 4, 5, pine);
    r(24, 7, 2, 3, ink);
    dash(24, 8, 1, moss);
    for (const x of [10, 19]) {
        r(x, 4, 3, 8, slate);
        r(x, 4, 2, 7, silver);
        r(x, 7, 2, 2, deep);
    }
    r(8, 12, 15, 15, pine);
    r(9, 12, 13, 6, moss);
    dash(9, 12, 12, lichen);
    dash(10, 18, 12, ink);
    r(4, 17, 4, 10, "#405b51");
    r(4, 18, 3, 7, pine);
    dash(4, 18, 3, moss);
    r(23, 17, 5, 10, "#405b51");
    r(25, 18, 3, 7, pine);
    dash(25, 18, 3, moss);
    r(10, 21, 11, 5, moss);
    dash(10, 22, 11, lichen);
    r(16, 23, 5, 3, pine);
    for (const x of [10, 19]) {
        r(x, 15, 2, 6, deep);
        dash(x, 16, 2, silver);
    }
    r(13, 13, 5, 4, pine);
    r(14, 14, 3, 1, gold);
    dash(13, 25, 2, lichen);
    dash(8, 27, 12, moss);
}

function weed(x, y, dark, light) {
    trail(dark, x - 5, y - 4, x - 2, y - 3, x, y, x + 3, y - 5, x + 5, y - 6);
    line(x, y - 1, x - 1, y - 8, dark);
    trail(light, x - 4, y - 5, x - 1, y - 2, x, y - 6);
    dash(x + 3, y - 6, 2, light);
    dash(x - 5, y + 1, 9, dark);
}
function grass(bright = false) {
    const hi = bright ? "#607e68" : "#3d6460",
        lo = bright ? "#2d524b" : "#193a3e";
    r(0, 0, 32, 32, bright ? "#3c6053" : "#26484a");
    for (let j = 0; j < 4; j++) {
        const x = rnd(23),
            y = rnd(31);
        dash(x, y, rnd(6) + 1, lo);
        if (j % 2) dash(x + 5, y - 2, 2, hi);
    }
    if (!rnd(3)) weed(6 + rnd(20), 10 + rnd(20), lo, hi);
    if (!rnd(3)) {
        let x = rnd(23),
            y = 7 + rnd(24);
        line(x, y, x + 2, y - 2, hi);
        line(x + 4, y, x + 6, y - 3, hi);
    }
}
function bush(flower = false) {
    oval(16, 23, 16, 7, "#102e32");
    for (let [x, y, s] of [
        [12, 12, 9],
        [20, 12, 8],
        [9, 18, 8],
        [24, 19, 7],
        [16, 20, 9],
    ]) {
        oval(x, y, s, s - 1, "#112f32");
        poly("#31564a", x - s, y, x - 3, y - s + 1, x + s - 3, y - s + 3, x + s, y + 2, x + 1, y + 6);
        poly("#557958", x - s, y, x - 4, y - s + 1, x + 1, y - s, x + 4, y - 5, x - 3, y - 3);
        dash(x - 5, y - 5, 4, "#899959");
        line(x - 4, y + 2, x - 1, y - 1, pine);
        line(x + 1, y + 4, x + 4, y + 1, "#193e3b");
    }
    if (flower) for (let i = 0; i < 6; i++) r(5 + rnd(21), 7 + rnd(10), 2, 2, "#d18d93");
}
function asphalt() {
    r(0, 0, 32, 32, "#203641");
    if (!rnd(2)) {
        const x = rnd(26),
            y = rnd(30);
        dash(x, y, 3, "#142c38");
        dash(x + 6, y + 1, 1, "#35515c");
        dash(x + 3, y - 1, 2, "#29434c");
    }
    if (!rnd(17)) {
        trail(deep, 2, 1, 8, 7, 12, 8, 14, 16, 13, 19, 26, 26, 26, 28, 31, 31);
        trail("#354852", 3, 1, 10, 7, 13, 7, 15, 16);
        trail(deep, 14, 15, 23, 13, 28, 10);
    }
}
function cart() {
    oval(16, 28, 15, 2, "#193641");
    for (let x of [7, 24]) {
        r(x - 3, 23, 6, 6, ink);
        r(x - 1, 24, 2, 3, "#946653");
        dash(x - 1, 24, 2, silver);
    }
    r(4, 21, 23, 3, ink);
    dash(6, 21, 21, "#899895");
    line(6, 21, 18, 15, deep, 2);
    line(7, 20, 19, 14, teal);
    poly(ink, 2, 1, 32, 1, 29, 19, 6, 19);
    poly("#344f5a", 5, 4, 29, 4, 27, 15, 8, 15);
    for (let j = 9; j <= 26; j += 4) r(j, 6, 1, 10, "#718e92");
    dash(5, 5, 25, "#97aeb1");
    dash(7, 11, 21, "#718e92");
    trail("#b6c9bc", 3, 3, 7, 16, 27, 16, 30, 3, 4, 3);
    dash(5, 2, 24, silver);
    r(-3, 1, 6, 4, ink);
    r(-3, 1, 6, 2, "#c36751");
    r(5, 1, 3, 5, deep);
}
function food(type) {
    oval(16, 22, 11, 3, "#392e30");
    if (type === 0 || type === 3) {
        let c = type === 0 ? "#717641" : "#456a51";
        for (let i = 0; i < 5; i++) {
            let x = 11 + (i % 3) * 3,
                y = 18 - i * 2;
            oval(x, y, 5, 4, deep);
            oval(x, y - 1, 4, 3, c);
            dash(x - 2, y - 3, 3, moss);
        }
        line(12, 16, 8, 23, moss, 2);
    } else if (type === 6) {
        for (let i = 0; i < 3; i++) {
            const x = 8 + i * 4;
            trail(ink, x, 7, x - 2, 15, x + 4, 22, x + 11, 22);
            line(x, 8, x + 1, 16, "#d59848", 3);
            line(x + 2, 16, x + 9, 19, "#d59848", 3);
            trail("#f8cf77", x + 2, 9, x + 3, 15, x + 6, 18, x + 10, 19);
        }
        dash(9, 6, 7, ink);
    } else {
        const [c, m, h] =
            type === 1
                ? ["#60394d", "#a96275", "#d9918e"]
                : type === 2
                  ? ["#c58a41", "#e5b655", "#ffdc7a"]
                  : ["#893e38", "#d16649", "#ffb276"];
        const w = type === 2 ? 9 : 7;
        oval(16, 16, w + 1, 8, ink);
        oval(16, 16, w, 7, c);
        oval(14, 14, w - 2, 5, m);
        dash(12, 11, 4, h);
        line(16, 10, 18, 5, ink);
        line(15, 8, 12, 6, moss, 2);
    }
}
function glass(variant = 0) {
    r(0, 0, 32, 32, ink);
    r(1, 2, 30, 28, "#1c3c4a");
    r(2, 3, 28, 22, "#376378");
    poly("#50919a", 2, 3, 30, 3, 30, 11, 21, 10, 11, 15, 2, 14);
    if (variant % 3 !== 2) poly("#6dabad", 15, 3, 21, 3, 2, 22, 2, 16);
    if (variant % 3 !== 1) line(26, 4, 9, 21, "#6dabad");
    if (variant === 3) trail("#9cc5bd", 5, 3, 9, 9, 10, 11, 21, 13, 21, 16, 27, 20);
    r(1, 26, 30, 3, "#344c56");
    dash(2, 26, 28, "#729294");
    dash(2, 3, 27, "#92b6b2");
    r(0, 0, 2, 28, "#243c47");
}

function door() {
    r(0, 0, 32, 32, ink);
    r(2, 1, 28, 30, "#95604b");
    r(5, 3, 22, 27, "#402f32");
    dash(2, 1, 27, "#cd8d61");
    r(6, 5, 19, 24, "#795044");
    for (let i of [8, 17]) {
        r(i, 6, 7, 13, "#382f34");
        r(i + 1, 7, 5, 11, "#584141");
        dash(i, 19, 7, "#b67550");
        r(i, 22, 7, 6, "#563d38");
    }
    r(21, 15, 4, 5, ink);
    r(22, 16, 3, 2, gold);
    r(3, 6, 4, 2, ink);
    r(3, 23, 4, 2, ink);
}

function fir(h, near = false) {
    const c = near
        ? ["#071923", "#102f37", "#1d4144", "#2e5651"]
        : ["#0e2932", "#173d41", "#2c5550", "#4c7160"];
    oval(0, 1, h * 0.26, 4, "#06192379");
    r(-3, -h + 4, 6, h - 3, c[0]);
    r(-2, -13, 2, 12, "#655041");
    dash(-2, -9, 2, "#84654c");
    for (let j = 5; j >= 0; j--) {
        const y = Math.round(-h + j * h * 0.125),
            w = Math.round(h * (0.06 + j * 0.041)),
            d = Math.round(h * (0.18 + j * 0.017));
        poly(
            c[0],
            0,
            y - 1,
            w + 2,
            y + d,
            w * 0.6,
            y + d - 1,
            3,
            y + d + 4,
            -1,
            y + d + 2,
            -w * 0.66,
            y + d + 4,
            -w * 0.65,
            y + d,
            -w - 2,
            y + d + 2,
        );
        poly(
            c[1],
            -1,
            y - 2,
            2,
            y,
            w * 0.56,
            y + d * 0.6,
            w + 1,
            y + d - 1,
            2,
            y + d - 5,
            -4,
            y + d,
            -w + 1,
            y + d,
        );
        poly(
            c[2],
            -1,
            y - 2,
            -w,
            y + d - 1,
            -3,
            y + d * 0.65,
            0,
            y + d - 6,
            2,
            y + d * 0.65,
            1,
            y + d * 0.44,
        );
        for (let k = 0; k < 3; k++) {
            const x = 2 + rnd(Math.max(2, w - 1)),
                Y = y + Math.round((x * d) / w);
            line(-x, Y + 1, -x + 2, Y - 1, c[3]);
            line(x, Y - 2, x + 2, Y, c[2]);
        }
        dash(-3, y + d - 3, 2, c[0]);
    }
    line(0, -h - 2, -4, -h + 7, c[3]);
    dash(0, -h - 2, 1, moss);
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

function text(x, y, str, color, scale = 1) {
    for (const ch of str) {
        if (ch !== " ")
            font[ch].split(" ").forEach((row, j) => {
                for (let i = 0; i < 5; i++)
                    if (row[i] === "1") r(x + i * scale, y + j * scale, scale, scale, color);
            });
        x += 6 * scale;
    }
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
const groups = [],
    sprites = [],
    byId = new Map(),
    byName = new Map();
let category = "Ground";
function register(label, keys, n, method, draw, opts = {}) {
    const [w, h, dx, dy] = opts.size || [32, 32, 0, 0];
    const ids = keys.split(" "),
        g = {
            category,
            label,
            ids,
            method,
            drawings: opts.drawings || 1,
            connected: !!opts.join,
            art: [],
            w,
            h,
            dx,
            dy,
            opts,
        };
    const key = ids[0].replace(/^cataclysm_dusk_/, "");
    for (const id of ids) {
        if (byId.has(id)) throw Error("Repeated ID " + id);
        byId.set(id, g);
    }
    for (let i = 0; i < n; i++) {
        const name = "dusk_" + key + (n === 1 ? "" : "_" + ("0" + i).slice(-2));
        grid = blank(w, h);
        seed = hash(name);
        draw(i);
        const s = { name, w, h, dx, dy, grid, g, i, count: 0, index: sprites.length };
        g.art.push(s);
        sprites.push(s);
        byName.set(name, s);
    }
    groups.push(g);
    return g;
}
const single = (label, id, fn, size) => register(label, id, 1, "Single drawing", fn, { size });
const local = (s) => "cataclysm_dusk_" + s;
const one = (label, key, fn, size) => single(label, local(key), fn, size);
const copyGrid = (src) => {
    grid = src.map((row) => row.map((c) => (c ? "#" + c : null)));
};
const cluster = (x, y, w, c, l) => {
    dash(x, y, w, c);
    dash(x + 2, y - 1, w - 2, l);
};
const wood = "#855843",
    cedar = "#ad7756",
    honey = "#d9a16d",
    walnut = "#4d3739";
const steel = "#537380",
    edge = "#99b2ac",
    slip = "#354f5e",
    blueBlack = "#112832";
const worn = ["#b66954", "#5c9297", "#d99e56", "#9d9b65", "#8aa8a3", "#70454d", "#886c70", "#547370"];
register("Meadow", "t_grass", 8, "Grass tufts and light", (i) => {
    grass(i === 4 || i === 6);
    if (i === 5 || i === 7) {
        weed(12, 24, "#284648", "#668567");
        dash(12, 17, 2, i === 7 ? "#dea06a" : moss);
    }
});
register("Dry meadow", "t_grass_dead", 4, "Dry stubble", (i) => {
    r(0, 0, 32, 32, "#344f48");
    for (let j = 0; j < 6; j++) cluster(rnd(24), rnd(31), 3 + rnd(6), "#2a4441", "#4b614a");
    weed(7 + i * 5, 11 + rnd(17), "#233e3b", "#9a915f");
});
register("Sidewalk", "t_sidewalk", 6, "Poured joints and cracks", (i) => {
    r(0, 0, 32, 32, ["#405965", "#455e67", "#435b64", "#425962", "#405863", "#425863"][i]);
    dash(0, 0, 32, "#304953");
    r(0, 0, 1, 32, "#304953");
    dash(1, 1, 13 + rnd(18), "#60747a");
    r(1, 2, 1, 6 + rnd(19), "#556c75");
    cluster(3 + rnd(14), 6 + rnd(20), 3 + rnd(6), "#354e5b", "#536a72");
    if (i === 4) {
        trail("#253e4a", 0, 25, 8, 22, 14, 22, 16, 19, 14, 18, 25, 14, 31, 4);
        trail("#6a7d7f", 1, 26, 9, 23, 14, 23);
        line(17, 17, 16, 8, "#3e5159");
    }
    if (i === 5) weed(23, 31, "#243d3a", "#8d995b");
});
register("Blacktop", "t_pavement", 7, "Aggregate and fissures", (i) => {
    asphalt();
    for (let j = 0; j < 2 + (i % 3); j++) cluster(rnd(28), rnd(31), 2 + rnd(3), "#192f3a", "#294350");
    if (i === 2 || i === 3) trail("#102835", 0, 18, 6, 17, 9, 8, 21, 11, 30, 3);
});
register("Concrete", "t_concrete t_thconc_floor", 3, "Patina", (i) => {
    r(0, 0, 32, 32, "#46565b");
    for (let j = 0; j < 7; j++) cluster(rnd(25), rnd(32), 4 + rnd(4), "#3b4e56", "#506369");
});
register("Planks", "t_floor", 5, "Staggered joints and grain", (i) => {
    for (let y = 0; y < 32; y += 8) {
        const x = rnd(28) + 2;
        r(0, y, 32, 8, cycle(["#694d46", "#604944", "#684f45", "#604844"], rnd(4)));
        dash(0, y, 32, "#473d3d");
        r(x, y, 1, 8, "#473d3d");
        dash(x + 1, y + 1, 18, "#81604a");
        dash(0, y + 1, x, "#795649");
        dash(rnd(25), y + 4, 5 + rnd(11), "#56413e");
        dash(rnd(27), y + 5, 4, "#78564c");
    }
});
for (const white of [true, false])
    register(
        white ? "Shop tile" : "Bath tile",
        white ? "t_linoleum_white" : "t_linoleum_gray",
        white ? 4 : 2,
        "Glaze and scuffs",
        (i) => {
            r(0, 0, 32, 32, white ? "#50666d" : "#384f5c");
            for (let y of [0, 16])
                for (let x of [0, 16]) {
                    r(
                        x + 1,
                        y + 1,
                        15,
                        15,
                        white ? cycle(["#63787a", "#667a7b", "#65777a"], rnd(3)) : "#50656f",
                    );
                    dash(x + 1, y + 1, rnd(8) + 6, white ? "#788b88" : "#637781");
                }
            for (let k = 0; k < 1 + i; k++)
                dash(1 + rnd(25), rnd(32), 2 + rnd(5), white ? "#566e75" : "#435966");
        },
    );
single("Entry mat", "t_carpet_red", () => {
    r(0, 0, 32, 32, "#823d3a");
    for (let k = 1; k < 32; k += 3) dash(0, k, 32, "#a15542");
    for (let y of [2, 28]) dash(0, y, 32, "#e09858");
});

// One stationary light source. Generate geometry for each four-way mask.
category = "Construction";
function masonry(mask, brick) {
    const cap = brick ? "#824d43" : "#496978",
        rim = brick ? "#cd8664" : "#94b1b3",
        shade = brick ? "#432e35" : "#1d3745",
        edge = brick ? "#603d3a" : "#345160";
    const top = (x, y) =>
        (x >= 6 && x < 26 && y >= (mask & 8 ? -40 : 4) && y < (mask & 1 ? 60 : 18)) ||
        (y >= 4 && y < 18 && x >= (mask & 4 ? -40 : 6) && x < (mask & 2 ? 60 : 26));
    for (let y = 0; y < 32; y++)
        for (let x = 0; x < 32; x++) {
            let c = null;
            if (top(x, y)) {
                c = cap;
                if (y === 10 && brick) c = edge;
                if (((x === 12 && (y < 10 || y === 31)) || (x === 20 && y >= 10 && y < 31)) && brick)
                    c = edge;
                if (
                    !brick &&
                    (((y === 3 || y === 27) && x > 7 && x < 24) ||
                        ((x === 3 || x === 28) && y > 5 && y < 17))
                )
                    c = edge;
                if ((x === 10 || x === 11 || x === 13) && y === 8) c = brick ? "#9d604b" : "#65888e";
                if (!top(x + 1, y) || !top(x, y + 1)) c = shade;
                if (!top(x - 1, y) || !top(x, y - 1)) c = rim;
                if (top(x, y + 1) && !top(x, y + 2)) c = edge;
            } else if (top(x, y - 10)) {
                c = brick ? "#724338" : "#334652";
                if (y === 18 || y === 23 || y === 27 || x === (y < 23 ? 13 : 21)) c = shade;
                else if (y === 19 || y === 24) c = brick ? "#ac654a" : "#516873";
                if (!top(x - 1, 17) || !top(x + 1, 17)) c = ink;
            } else if (top(x, y - 12) || top(x + 1, y) || top(x - 1, y) || top(x, y + 1)) c = ink;
            else if (top(x - 3, y - 13) || top(x - 4, y - 1)) c = "#0b202c99";
            grid[y][x] = c;
        }
    // Ends expose a shared border for every possible adjoining piece.
    if (mask & 2) grid[30][31] = "#0b202c99";
}
for (const brick of [true, false])
    register(
        brick ? "Red brick" : "Painted wall",
        brick ? "t_brick_wall" : "t_wall_w t_wall_paintable t_wall",
        16,
        "Four-way connection",
        (i) => masonry(i, brick),
        { join: true },
    );
for (const wire of [true, false])
    register(
        wire ? "Chain link" : "Pickets",
        wire ? "t_chainfence" : "t_fence",
        16,
        "Four-way connection",
        (m) => {
            for (const [bit, x, y, w, h] of [
                [1, 13, 14, 7, 18],
                [8, 13, 0, 7, 18],
                [2, 17, 9, 15, 17],
                [4, 0, 9, 16, 17],
            ]) {
                if (!(m & bit)) continue;
                if (h === 17) {
                    for (let j = 0; j < w; j++) {
                        const u = x + j,
                            i = u > 15 ? 31 - u : u;
                        for (let k = 0; k < 17; k++) {
                            const c = wire
                                ? (k + i) % 8 === 0 || (k - i) % 8 === 0
                                    ? "#789193"
                                    : "#08192280"
                                : i % 6 === 4
                                  ? ink
                                  : i % 6 === 0
                                    ? "#ac805c"
                                    : "#765341";
                            r(u, 9 + k, 1, 1, c);
                        }
                    }
                    for (let l of [8, 25]) {
                        r(x, l, w, 3, ink);
                        dash(x, l + 1, w, wire ? edge : cedar);
                    }
                } else {
                    r(x, y, w, h, ink);
                    r(x + 1, y, 3, h, wire ? steel : wood);
                    r(x + 1, y, 1, h, wire ? edge : honey);
                    for (let i = 0; i < h; i++)
                        if ((y + i) % 8 === 5) dash(x + 1, y + i, 4, wire ? slip : walnut);
                }
            }
            panel(12, 5, 9, 23, wire ? steel : wood, wire ? edge : honey, wire ? slip : walnut);
            dash(13, 4, 7, ink);
            dash(14, 5, 4, wire ? silver : honey);
        },
        { join: true },
    );
register("Shopfront", "t_wall_glass", 4, "Sky reflection", (i) => {
    glass(i);
    r(0, 0, 32, 3, slip);
    dash(0, 0, 32, edge);
    dash(0, 28, 32, ink);
    dash(0, 29, 32, "#08192280");
});
single("Glass entrance", "t_door_glass_c", () => {
    glass(0);
    r(1, 0, 3, 32, slip);
    r(28, 0, 3, 32, slip);
    r(3, 15, 26, 3, deep);
    dash(4, 15, 24, silver);
    r(13, 11, 5, 12, deep);
    r(14, 11, 2, 9, cold);
    dash(1, 28, 30, slip);
});
function domestic(open, curtain) {
    panel(0, 1, 32, 29, "#355b66", cedar, walnut);
    tile(3, 4, 26, 20, open ? deep : "#467887");
    if (!open) {
        poly("#75a6a7", 4, 5, 25, 5, 12, 17, 4, 17);
        line(26, 7, 14, 19, "#74a8a6");
    }
    r(14, 4, 3, 21, walnut);
    dash(4, 14, 24, wood);
    r(15, 4, 1, 20, honey);
    if (curtain) {
        for (let x of [3, 21]) {
            r(x, 5, 7, 19, "#945955");
            r(x + 2, 5, 2, 19, "#cd8866");
            dash(x, 13, 7, walnut);
        }
    }
    dash(2, 25, 28, honey);
    dash(1, 2, 30, cedar);
}
for (const [n, id] of [
    "t_window_domestic",
    "t_window_no_curtains",
    "t_window_open",
    "t_window_no_curtains_open",
    "t_curtains",
].entries()) {
    single("Sash " + (n + 1), id, () => {
        domestic(n > 1, n % 2 === 0);
        if (n === 4) {
            r(4, 4, 24, 20, "#964d46");
            for (let i = 5; i <= 26; i += 4) r(i, 4, 2, 20, "#c17457");
            dash(3, 3, 26, honey);
        }
    });
}
single("Oak door", "t_door_c t_door_locked t_door_locked_interior", door);
single("Front door", "t_door_locked_peep", () => {
    door();
    pip(14, 10);
    dash(10, 22, 10, honey);
});
single("Open door", "t_door_o", () => {
    r(1, 1, 6, 29, walnut);
    r(3, 0, 2, 30, cedar);
    dash(3, 1, 27, ink);
    dash(5, 2, 26, honey);
    r(27, 1, 4, 6, wood);
    pip(4, 14);
});
single("Cellar steps", "t_wood_stairs_down", () => {
    tile(0, 0, 32, 32, walnut);
    for (let i = 0; i < 5; i++) {
        r(3, 2 + i * 6, 26, 4, [ink, walnut, "#5e4340", wood, cedar][i]);
        dash(3, 2 + i * 6, 25, [slip, "#734f47", wood, cedar, honey][i]);
    }
    r(0, 0, 3, 32, steel);
    r(29, 0, 3, 32, steel);
});
single("Downspout", "t_gutter_downspout", () => {
    panel(12, 1, 8, 25, steel, edge, slip);
    panel(10, 22, 13, 7, steel, edge, slip);
    r(12, 24, 9, 4, deep);
    dash(12, 6, 7, deep);
});
console.log("Terrain and construction", sprites.length);

// Permanent fixtures contain no suggestions of collectible stock.
category = "Interiors";
// Share identical side and rear sprites across related appliances.
const furnitureFrames = new Map();
function directional(label, id) {
    const names = [];
    for (const facing of facings) {
        grid = blank(32, 32);
        furniture(id, facing, r);
        const pixels = JSON.stringify(grid);
        if (!furnitureFrames.has(pixels)) {
            const name = facing === "south" ? id : local(id + "_" + facing);
            const frame = grid;
            single(label, name, () => { grid = frame; });
            furnitureFrames.set(pixels, byId.get(name).art[0].name);
        }
        names.push(furnitureFrames.get(pixels));
    }
    byId.get(id).opts.facing = names;
}
function rack(i, kind) {
    const timber = kind !== "metal",
        lo = timber ? walnut : deep,
        hi = timber ? cedar : edge,
        mid = timber ? wood : steel;
    r(2, 3, 30, 29, "#0b1928a0");
    panel(0, 0, 31, 30, mid, hi, lo);
    r(3, 3, 25, 24, timber ? "#37292b" : "#1b3140");
    for (let j = 0; j < 3; j++) {
        let y = 10 + j * 8;
        if (kind === "metal" && i === 1) dash(20 - j * 3, y - 1, 5, slip);
        if (kind === "metal" && i === 2) dash(4, y - 1, 9, "#2c4551");
        r(2, y, 27, 2, mid);
        dash(2, y, 26, hi);
        if (!timber) {
            dash(16 + ((i + j) % 5), y, 3, "#d8a95d");
            dash(3, y, 5, "#71868b");
        }
    }
    r(2, 28, 3, 3, ink);
    r(26, 28, 3, 3, ink);
}
register("Steel shelf", "f_rack", 3, "Shelf rail scuffs", (i) => rack(i, "metal"));
directional("Bookcase", "f_bookcase");
single("Pantry rack", "f_rack_wood f_utility_shelf", () => rack(0, "pine"));
function cooler(i, upright) {
    const trim = upright ? "#539095" : "#6093a5";
    panel(0, 0, 32, 31, steel, edge, slip);
    r(2, 3, 28, 22, ink);
    r(3, 4, 26, 20, "#244957");
    for (let y of [12, 21]) {
        dash(3, y + 1, 26, "#668e96");
    }
    if (!upright) {
        r(3, 4, 26, 20, "#6ab7cc27");
        r(14, 3, 3, 22, deep);
        dash(0, 27, 31, trim);
    }
    for (const x of [3, 17]) {
        poly("#abd8cf63", x, 5, x + 10, 5, x, 15);
        line(x, 17, x + 8, 9, "#78b4b7");
    }
    dash(2, 2, 27, "#b3d8cf");
    r(3, 26, 26, 3, "#345a6c");
    if (upright) r(26, 10, 2, 11, silver);
    else dash(10, 24, 10, silver);
    dash(4, 27, 3, i === 0 ? red : blue);
    for (let j = 18; j < 27; j += 2) r(j, 26, 1, 3, ink);
}
single("Freezer case", "f_glass_freezer", () => cooler(1, false));
single("Drink case", "f_glass_fridge f_hub_sample f_hub_culture", () => cooler(1, true));
register("Vend", "f_vending_reinforced", 2, "Fascia color", (i) => {
    const c = i ? slate : "#995246";
    panel(0, 0, 31, 32, c, i ? teal : "#dc8558", deep);
    tile(3, 4, 19, 21, blueBlack);
    poly(slip, 4, 6, 19, 6, 4, 18);
    line(4, 20, 18, 6, steel);
    dash(5, 10, 14, slip);
    dash(3, 13, 18, steel);
    r(23, 5, 5, 13, ink);
    r(24, 7, 3, 2, teal);
    for (let y = 11; y < 16; y += 2) dash(24, y, 3, edge);
    tile(4, 25, 17, 4, deep);
    dash(4, 2, 9, bone);
});
single("Cash machine", "t_atm", () => {
    panel(2, 1, 28, 30, steel, edge, slip);
    tile(5, 4, 22, 13, "#214452");
    dash(8, 7, 12, blue);
    dash(8, 9, 8, teal);
    dash(16, 12, 8, "#709b77");
    r(5, 19, 10, 7, deep);
    for (let y = 20; y < 25; y += 2) for (let x = 6; x < 14; x += 3) dash(x, y, 2, silver);
    r(17, 19, 10, 3, ink);
    dash(18, 19, 8, amber);
    dash(18, 24, 9, deep);
});
single("Broken till", "t_console_broken", () => {
    panel(0, 2, 32, 28, steel, edge, slip);
    panel(4, 1, 21, 16, deep, edge, slip);
    trail("#81a4aa", 18, 1, 13, 7, 16, 9, 11, 14);
    r(5, 19, 15, 5, deep);
    for (let j = 6; j < 20; j += 3) dash(j, 20, 2, edge);
    pip(23, 20, red);
});
function boards(w = 31, h = 29) {
    r(2, 5, w, h - 3, "#09172780");
    r(2, h - 2, 4, 4, ink);
    r(w - 6, h - 2, 4, 4, ink);
    panel(0, 0, w, h, wood, cedar, walnut);
    dash(1, h - 5, w - 2, honey);
    for (let y = 6; y < h - 4; y += 6) {
        dash(2, y, w - 5, "#734739");
        dash(4 + rnd(9), y + 1, 9, cedar);
    }
}
register("Pine tabletop", "f_table f_hub_receiving", 3, "Grain and knots", () => boards());
register("Worktop", "f_counter", 2, "Butcher block patina", (i) => {
    boards();
    r(1, 1, 29, 20, "#617279");
    dash(1, 1, 29, edge);
    r(2, 22, 26, 5, walnut);
    for (let x of [4, 16]) {
        r(x, 22, 11, 5, wood);
        dash(x + 3, 23, 4, honey);
    }
    dash(i * 12 + 5, 7, 5, edge);
});
single("Low table", "f_coffee_table", () => at(5, 2, boards, 22, 26));
single("Card table", "f_tourist_table", () => {
    panel(1, 1, 30, 27, steel, edge, slip);
    r(4, 5, 23, 17, "#638280");
    for (let x of [4, 23]) r(x, 27, 3, 3, ink);
});
directional("Writing desk", "f_desk");
single("Padded stool", "f_stool", () => {
    for (let x of [7, 21]) r(x, 17, 4, 11, walnut);
    oval(16, 16, 12, 10, ink);
    oval(16, 14, 11, 9, "#8c4840");
    oval(15, 12, 9, 6, "#bc6552");
    dash(10, 8, 7, "#dfa467");
});
function chair(c, b) {
    for (let x of [5, 23]) r(x, 12, 4, 17, ink);
    panel(4, 8, 24, 17, c, b, walnut);
    panel(4, 1, 24, 10, c, b, walnut);
    for (let x of [7, 14, 21]) r(x, 5, 2, 3, walnut);
}
directional("Kitchen chair", "f_chair");
single("Camp chair", "f_camp_chair", () => {
    chair("#527d65", moss);
    for (let x of [2, 27]) r(x, 7, 3, 18, steel);
    line(6, 24, 24, 29, slip, 2);
    line(24, 24, 6, 29, slip, 2);
});
single("Porch bench", "f_bench", () => {
    panel(4, 0, 23, 32, wood, honey, walnut);
    for (let x of [8, 14, 20]) {
        r(x, 1, 2, 30, walnut);
        r(x + 2, 3, 1, 26, cedar);
    }
});
function cushion(arm) {
    const high = arm ? "#dd9970" : "#8eada1",
        mid = arm ? "#a6614c" : "#537b77",
        low = arm ? "#6b3c40" : "#284d53";
    r(1, 5, 31, 26, "#08192290");
    panel(arm ? 0 : -2, 4, arm ? 32 : 36, 26, low, mid, deep);
    panel(arm ? 5 : 0, 10, arm ? 22 : 32, 17, mid, high, low);
    panel(arm ? 1 : -2, 1, arm ? 30 : 36, 12, mid, high, low);
    dash(9, 9, 4, low);
    dash(19, 9, 4, low);
    if (arm) for (let x of [0, 24]) panel(x, 10, 8, 18, mid, high, low);
}
single("Sofa section", "f_sofa", () => cushion(false));
register("Sofa ends", local("sofa_end"), 2, "Cap placement", (i) => {
    cushion(false);
    panel(i ? 25 : 0, 5, 7, 23, "#537b77", "#8eada1", "#284d53");
});
directional("Reading chair", "f_armchair");
directional("Kitchen cabinet", "f_cupboard");
single("Dresser", "f_dresser", () => {
    panel(0, 0, 32, 30, wood, honey, walnut);
    dash(2, 4, 25, cedar);
    for (const y of [8, 18]) {
        panel(3, y, 26, 10, wood, cedar, walnut);
        dash(13, y + 3, 6, "#ebc484");
    }
});
register("Double bed", "f_bed", 4, "Headboard, footboard and mattress seams", (i) => {
    let x = i % 2 ? 0 : 2;
    r(x, 0, 30, 32, walnut);
    r(x + 1, 0, 28, 32, "#355869");
    r(i % 2 ? 0 : 27, 0, 5, 32, "#548184");
    r(x + 2, 0, 26, 32, "#548184");
    r(x + 5, 0, 1, 32, "#719691");
    r(x + 21, 0, 2, 32, "#416b70");
    if (i < 2) {
        r(x + 1, 0, 28, 9, wood);
        dash(x + 1, 1, 28, honey);
        dash(x + 1, 7, 28, walnut);
        dash(x + 1, 10, 28, "#086176");
        r(x, 20, 30, 4, edge);
        dash(x, 21, 30, "#e2d9b3");
    } else {
        r(x + 1, 24, 28, 7, wood);
        dash(x + 1, 25, 28, honey);
        dash(x + 2, 21, 26, teal);
        dash(x + 2, 19, 26, edge);
    }
});
directional("Range", "f_oven");
directional("Kitchen fridge", "f_fridge");
directional("Powered fridge", "f_fridge_on");
directional("Unpowered fridge", "f_fridge_off");
directional("Dishwasher", "f_dishwasher");
single("Basin", "f_sink", () => {
    panel(0, 0, 32, 31, "#71919a", silver, slip);
    panel(4, 5, 24, 19, steel, slip, edge);
    oval(16, 17, 2, 2, deep);
    r(13, 2, 5, 10, ink);
    r(14, 1, 3, 9, silver);
    pip(8, 4, red);
    pip(22, 4, blue);
});
single("Porcelain", "f_toilet", () => {
    oval(16, 23, 8, 7, slip);
    oval(16, 18, 11, 10, ink);
    oval(16, 18, 10, 9, "#acbebb");
    oval(16, 18, 7, 6, steel);
    oval(16, 18, 5, 5, deep);
    panel(4, 1, 24, 10, silver, cold, steel);
    dash(7, 5, 4, slip);
});
register("Clawfoot tub", "f_bathtub", 2, "Tap and foot end", (i) => {
    panel(i ? -5 : 1, 1, 36, 30, "#9cb5b4", cold, steel);
    panel(i ? -6 : 5, 5, 33, 19, "#538295", steel, silver);
    if (!i) {
        r(3, 13, 10, 4, deep);
        dash(4, 13, 9, silver);
        pip(6, 9, red);
        pip(6, 19, blue);
        oval(19, 15, 2, 2, deep);
    } else {
        trail("#80a3ac", 1, 18, 10, 18, 14, 14, 16, 14);
        dash(13, 9, 6, "#80a3ac");
    }
});
directional("Washer", "f_washer");
directional("Dryer", "f_dryer");
console.log("With main furniture", sprites.length);

single("Coat stand", "f_rack_coat", () => {
    oval(16, 27, 11, 4, ink);
    r(15, 2, 4, 26, walnut);
    dash(4, 7, 24, wood);
    r(16, 0, 2, 27, cedar);
    for (let x of [5, 13, 21]) {
        r(x, 4, 3, 8, steel);
        dash(x, 4, 3, silver);
    }
});
single("Hearth", "f_fireplace", () => {
    panel(0, 0, 32, 32, wood, cedar, walnut);
    tile(4, 6, 24, 20, blueBlack);
    r(2, 0, 28, 4, walnut);
    dash(2, 1, 28, honey);
    for (let x of [8, 13, 18, 23]) {
        r(x, 17, 2, 9, slip);
        dash(x, 17, 2, steel);
    }
    dash(5, 24, 21, steel);
    dash(3, 27, 26, cedar);
});
single("Band crate", "f_crate_c", () => {
    boards();
    for (let x of [4, 23]) {
        r(x, 1, 4, 27, deep);
        r(x + 1, 2, 2, 23, edge);
    }
    line(8, 3, 22, 21, walnut, 3);
    line(8, 3, 22, 21, cedar, 2);
    tile(11, 8, 11, 9, "#d8bc8b");
    dash(13, 11, 5, walnut);
});
single("Carton", "f_cardboard_box", () => {
    panel(3, 4, 26, 24, "#ac7956", "#d6ae7c", "#68413d");
    r(14, 5, 5, 20, "#dac294");
    dash(7, 19, 5, walnut);
    dash(7, 21, 3, walnut);
});
single("Clothesline", "f_rotary_clothesline", () => {
    oval(15, 27, 8, 3, deep);
    r(15, 9, 3, 18, steel);
    for (let k of [2, 6, 10]) {
        const e = 32 - k;
        trail(edge, k, k, e, k, e, 24 - k, k, 24 - k, k, k);
    }
    line(0, 0, 30, 22, slip, 2);
    line(31, 0, 1, 22, slip, 2);
    r(3, 2, 8, 11, silver);
    r(20, 2, 6, 7, "#bd7055");
});
register("Plant pot", "f_indoor_plant", 3, "Leaf spread", (i) => {
    oval(16, 28, 9, 3, ink);
    panel(9, 18, 14, 12, rust, cedar, walnut);
    r(7, 17, 18, 4, "#ad614e");
    dash(8, 17, 16, honey);
    for (let j = 0; j < 7; j++) {
        const x = 4 + rnd(22),
            y = 4 + rnd(12);
        line(15, 17, x, y, "#193b3b", 3);
        oval(x, y, 3, 3, "#23463d");
        line(15, 17, x, y, pine, 2);
        line(x, y, x - 2, y - 2, i === 1 ? moss : "#91a963", 2);
    }
});
category = "Garden";
single("Red flag mailbox", "f_mailbox", () => {
    oval(17, 29, 10, 2, deep);
    r(13, 12, 6, 18, ink);
    r(14, 12, 3, 17, cedar);
    panel(3, 6, 26, 14, steel, edge, deep);
    r(3, 9, 8, 9, slip);
    r(17, 4, 2, 10, red);
    r(18, 3, 7, 4, "#db5941");
    dash(17, 3, 7, "#ffad6e");
    dash(4, 10, 6, silver);
});
register("Ground cover", "t_underbrush", 3, "Branch spread", (i) => {
    for (let j = 0; j < 6; j++) weed(6 + rnd(21), 11 + rnd(19), "#18353a", i === 0 ? pine : moss);
});
register("Hedge", "t_shrub", 4, "Leaf clusters", (i) => {
    bush();
    for (let k = 0; k < 4; k++) cluster(5 + rnd(22), 6 + rnd(17), 4, "#234740", "#6b895e");
});
for (const [i, kind] of [
    "raspberry",
    "blueberry",
    "lilac",
    "blackberry",
    "strawberry",
    "rose",
].entries()) {
    single("Flowering hedge " + kind, "t_shrub_" + kind, () => {
        bush();
        for (let j = 0; j < 6; j++) {
            let x = 4 + rnd(24),
                y = 5 + rnd(17);
            r(x, y, 3, 2, ["#ca645a", "#7295c0", "#ba8cb0", "#5a4d71", "#bd4244", "#e8907c"][i]);
            dash(x, y, 1, silver);
        }
    });
}
const crown = [96, 96, -32, -64];
register(
    "Spruce",
    "t_tree_pine",
    3,
    "Height and bough tips",
    (i) => at(48, 85, fir, 81 - i * 5, i === 1),
    { size: crown },
);
function oak(i) {
    const ramp = [
        ["#0e2c34", "#183e3d", "#28534a", "#46705a", "#759561", "#a8ae68"],
        ["#152932", "#253d39", "#415340", "#727044", "#ab8645", "#ddad62"],
        ["#0c2d34", "#164241", "#235b54", "#3a7770", "#62946f", "#8db780"],
    ][i];
    oval(49, 82, 32, 10, "#071c2699");
    oval(46, 82, 21, 6, "#091e28");
    line(42, 45, 46, 82, ink, 9);
    line(44, 49, 46, 83, "#543e39", 6);
    line(44, 59, 45, 80, "#9c694d", 2);
    for (const x of [20, 36, 60, 73]) {
        line(47, 70, x, 45, ink, 5);
        line(47, 68, x, 45, "#60413f", 3);
    }
    for (let j = 0; j < 21; j++) {
        let a = (j % 7) * 0.9,
            rho = j < 7 ? 28 : j < 14 ? 17 : 10,
            x = Math.round(46 + rho * Math.cos(a)) + rnd(5),
            y = Math.round(33 + rho * 0.65 * Math.sin(a)) + rnd(6) + (j < 7 ? 7 : j < 14 ? 0 : -9);
        let size = 11 + rnd(7);
        const d = j < 7 ? 0 : 1;
        for (let k = 0; k < 3; k++) {
            let rx = size - 3 * k,
                ry = size - 3 * k - 2,
                xc = x - 2 * k,
                yc = y - k * 4;
            oval(xc, yc, rx, ry, ramp[d + k]);
            for (let v = 0; v < 10; v++) {
                let b = rnd(62) * 0.1,
                    xx = Math.round(rx * Math.cos(b)),
                    yy = Math.round(ry * Math.sin(b));
                oval(xc + xx, yc + yy, 2 + rnd(3), 2 + rnd(2), ramp[d + k]);
            }
        }
        for (let k = 0; k < 5; k++) {
            const X = x - 10 + rnd(12),
                Y = y - 13 + rnd(9);
            dash(X, Y, 3 + rnd(4), ramp[d + 3]);
            dash(X + 1, Y - 1, 2, ramp[d + (k % 4 === 0 ? 4 : 3)]);
        }
    }
}
register("Broadleaf", "t_tree", 3, "Branching and seasonal canopy", oak, { size: crown });
category = "Loose objects";

// Draw only the item supplied by the map inspector. Multiple dairy/food types
// deliberately share container art when their exterior is the same.
const pickUp = (name, keys, fn) =>
    single(name, keys, () => {
        oval(16, 24, 10, 2, "#08192280");
        fn();
    });
pickUp("Carrier bag", "bag_plastic", () => {
    for (let x of [8, 17]) {
        tile(x, 5, 7, 10, slip);
        r(x + 2, 7, 3, 6, deep);
        dash(x + 1, 6, 5, cold);
    }
    poly(ink, 7, 10, 24, 10, 27, 24, 24, 26, 6, 26);
    poly("#86acb3", 8, 11, 23, 11, 25, 23, 7, 24);
    poly("#c2d9c9", 8, 11, 19, 11, 13, 17, 8, 20);
    line(21, 13, 22, 22, steel);
    dash(11, 20, 7, edge);
    dash(8, 12, 9, cold);
});
pickUp("Zipper bag", "bag_zipper_small", () => {
    panel(7, 9, 18, 16, "#659296", blue, steel);
    dash(7, 11, 17, red);
    line(9, 19, 14, 14, silver);
});
pickUp("Carton", "box_small", () => {
    panel(6, 7, 20, 18, cedar, honey, walnut);
    r(14, 8, 4, 15, "#f1d59b");
    dash(7, 14, 17, walnut);
    dash(9, 18, 3, bone);
});
pickUp("Sweet wrapper", "wrapper powder_candy", () => {
    poly(ink, 4, 10, 9, 13, 23, 13, 28, 10, 28, 22, 24, 20, 9, 20, 4, 22);
    panel(8, 10, 16, 12, "#b45542", gold, walnut);
    dash(12, 14, 8, bone);
    dash(14, 16, 4, honey);
    r(5, 13, 2, 6, amber);
    r(25, 13, 2, 6, amber);
});
function bottle(cap, label, fill, width) {
    const y = 8;
    tile(13, y - 5, 7, 8, fill);
    dash(14, y - 4, 5, cap);
    panel(16 - width, y, width * 2, 26 - y, fill, edge, slip);
    r(17 - width, y + 5, width * 2 - 2, 5, label);
    dash(14, y + 6, 5, bone);
    r(18 - width, y + 1, 2, 9, cold);
}
pickUp("Plastic bottle", "bottle_plastic", () => {
    poly(ink, 12, 5, 19, 5, 19, 9, 22, 12, 22, 25, 10, 25, 10, 12, 12, 9);
    poly("#679bbc", 13, 6, 18, 6, 18, 10, 21, 12, 21, 24, 11, 24, 11, 12, 13, 10);
    dash(13, 6, 6, blue);
    trail("#bce2ed", 13, 10, 11, 13, 11, 23);
    for (const y of [13, 16, 20, 23]) {
        dash(12, y, 9, slip);
        dash(12, y + 1, 9, "#a5cbdf");
    }
});
pickUp("Glass bottle", "bottle_glass", () => {
    poly(ink, 12, 3, 19, 3, 19, 9, 22, 13, 22, 25, 10, 25, 10, 13, 12, 9);
    poly("#426d61", 13, 4, 18, 4, 18, 10, 21, 13, 21, 24, 11, 24, 11, 13, 13, 10);
    trail("#97bdae", 13, 6, 13, 10, 11, 13, 11, 22);
    dash(13, 4, 6, edge);
    dash(12, 23, 8, "#7eac9c");
    r(19, 15, 1, 7, "#2a4b49");
});
pickUp("Large bottle", "bottle_twoliter", () => bottle(red, "#cc6042", "#543b43", 7));
pickUp("Jug", "jug_plastic", () => {
    // Build the handle in separate pieces so its opening remains transparent.
    panel(6, 16, 20, 11, "#adc6c4", cold, steel);
    poly(ink, 6, 16, 10, 8, 16, 8, 18, 16);
    poly("#adc6c4", 7, 16, 11, 9, 15, 9, 17, 17, 7, 17);
    r(15, 7, 11, 4, ink);
    dash(16, 8, 9, cold);
    r(22, 10, 4, 8, ink);
    r(23, 10, 2, 7, silver);
    panel(9, 4, 8, 5, blue, teal, slip);
    r(7, 17, 1, 7, cold);
    for (const y of [21, 23]) dash(10, y, 11, steel);
});
pickUp("Pill bottle", "vitamins gummy_vitamins aspirin", () => {
    panel(9, 9, 14, 18, "#c77532", honey, wood);
    panel(8, 5, 16, 6, cold, bone, silver);
    for (const x of [11, 14, 17, 20]) r(x, 7, 1, 2, edge);
    r(10, 14, 12, 8, "#237353");
    r(15, 15, 2, 6, cold);
    r(13, 17, 6, 2, cold);
});
pickUp("Food tin", "can_food can_medium", () => {
    panel(8, 10, 16, 15, "#b05740", honey, walnut);
    oval(16, 10, 8, 3, ink);
    oval(16, 10, 7, 2, silver);
    dash(12, 10, 8, steel);
    r(10, 15, 12, 5, "#d8b975");
    dash(13, 17, 7, walnut);
    dash(9, 22, 14, silver);
});
pickUp("Drink can", "can_drink", () => {
    panel(10, 5, 13, 21, "#af5247", silver, walnut);
    r(12, 7, 2, 13, "#e79473");
    line(12, 17, 19, 11, bone, 2);
    dash(11, 23, 10, silver);
    dash(12, 5, 8, cold);
});
function glassJar(sealed) {
    panel(8, 11, 16, 16, "#386072", teal, slip);
    r(10, 10, 12, 4, "#386072");
    r(10, 13, 1, 10, teal);
    r(11, 13, 1, 4, cold);
    dash(11, 24, 10, teal);
    if (sealed) {
        panel(8, 6, 16, 5, "#ad7756", honey, walnut);
    } else {
        oval(16, 8, 7, 3, ink);
        oval(16, 8, 6, 2, teal);
        oval(16, 8, 5, 1, deep);
        dash(11, 7, 4, cold);
    }
}
pickUp("Sealed glass jar", "jar_glass_sealed", () => glassJar(true));
pickUp("Open glass jar", "jar_glass", () => glassJar(false));
pickUp("Cigarette pack", "box_cigarette", () => {
    panel(9, 8, 14, 18, silver, bone, steel);
    r(10, 12, 12, 5, rust);
    dash(10, 10, 10, walnut);
});
pickUp("Soap", "soap", () => {
    panel(6, 11, 20, 12, "#eaaa8f", bone, "#93584b");
    dash(10, 15, 9, "#c57563");
    dash(13, 17, 6, bone);
});
pickUp("Paper", "paper", () => {
    tile(8, 6, 16, 20, "#f0ddae");
    for (let y of [11, 14, 17, 20]) dash(11, y, 8, cedar);
});
pickUp("Seed packet", "soybean_seed", () => {
    panel(8, 6, 16, 20, honey, gold, wood);
    r(10, 10, 12, 11, bone);
    r(15, 14, 2, 6, pine);
    oval(13, 13, 3, 2, pine);
    oval(19, 12, 3, 2, moss);
});
pickUp("Scissors", "scissors", () => {
    line(12, 18, 21, 7, ink, 3);
    line(19, 18, 11, 7, ink, 3);
    line(12, 18, 21, 7, silver, 2);
    line(19, 18, 11, 7, silver, 2);
    for (const x of [12, 20]) {
        oval(x, 21, 4, 4, ink);
        oval(x, 21, 3, 3, red);
        oval(x, 21, 1, 2, deep);
    }
    pip(16, 15, gold);
});
pickUp("Roll of foil", "aluminum_foil", () => {
    panel(5, 13, 22, 8, steel, cold, slip);
    dash(8, 16, 16, silver);
    r(6, 13, 3, 7, deep);
});
pickUp("Bucket", "plastic_bucket", () => {
    oval(15, 11, 10, 5, ink);
    panel(6, 11, 19, 15, steel, silver, slip);
    oval(15, 11, 8, 3, deep);
    trail(silver, 6, 12, 8, 6, 19, 6, 24, 12);
});
pickUp("Saucepot", "pot_canning", () => {
    r(3, 14, 26, 4, ink);
    panel(6, 11, 20, 15, steel, edge, slip);
    oval(16, 11, 10, 4, ink);
    oval(16, 11, 9, 3, silver);
    dash(12, 10, 7, deep);
    dash(8, 18, 8, edge);
});
pickUp("Water", "water", () => {
    poly(ink, 16, 3, 24, 16, 23, 22, 16, 26, 8, 22, 8, 16);
    poly("#4c94be", 16, 6, 22, 16, 21, 21, 16, 24, 10, 21, 10, 16);
    line(13, 17, 15, 11, blue, 2);
});
pickUp("Steak", "meat", () => {
    oval(16, 16, 11, 9, ink);
    oval(16, 16, 10, 8, "#f0b59b");
    oval(15, 16, 8, 6, "#be554e");
    oval(12, 15, 2, 2, bone);
    dash(18, 14, 4, "#e98770");
});
pickUp("Magazine", "mag_fabrication mag_firstaid mag_dude mag_tailor mag_guns mag_shotgun", () => {
    panel(7, 5, 18, 21, steel, silver, ink);
    r(8, 7, 16, 4, amber);
    r(11, 13, 10, 6, teal);
    dash(9, 21, 10, bone);
});
pickUp("Hardcover", "novel_road novel_adventure manual_canning", () => {
    panel(7, 5, 18, 22, "#874542", "#e59861", walnut);
    r(9, 6, 2, 17, walnut);
    dash(13, 10, 8, gold);
    dash(14, 13, 6, gold);
    dash(10, 24, 13, silver);
});
pickUp("Orange", "orange", () => food(2));
pickUp("Banana", "banana", () => food(6));
pickUp("Lemon", "lemon", () => {
    oval(16, 17, 10, 7, ink);
    oval(16, 17, 9, 6, "#e6ba45");
    dash(11, 14, 6, bone);
    dash(13, 9, 6, pine);
});
pickUp("Pear", "pear", () => {
    oval(16, 18, 8, 8, ink);
    oval(16, 18, 7, 7, moss);
    oval(16, 11, 5, 5, moss);
    line(16, 10, 18, 4, wood, 2);
    dash(13, 11, 4, lichen);
});
pickUp("Grapes", "grapes plums", () => {
    for (let [x, y] of [
        [10, 11],
        [20, 11],
        [16, 20],
        [12, 16],
        [20, 15],
        [15, 11],
    ]) {
        oval(x, y, 5, 5, ink);
        oval(x, y, 4, 4, "#926594");
        dash(x - 1, y - 2, 3, "#e0a9bc");
    }
    line(15, 6, 22, 4, pine, 2);
});
pickUp("Bowl", "bowl_pewter", () => {
    oval(16, 18, 10, 7, slip);
    oval(16, 15, 11, 6, silver);
    oval(16, 15, 8, 4, steel);
    dash(12, 18, 7, cold);
});
pickUp("Knife", "knife_steak", () => {
    line(5, 23, 22, 6, ink, 4);
    line(5, 24, 11, 18, cedar, 3);
    poly(silver, 11, 16, 26, 4, 23, 12, 14, 20);
    line(13, 15, 24, 6, cold);
});
pickUp("Firewood", "log", () => {
    line(8, 19, 18, 9, walnut, 8);
    line(8, 17, 18, 7, cedar, 5);
    oval(10, 21, 6, 5, ink);
    oval(10, 21, 5, 4, honey);
    oval(10, 21, 2, 2, wood);
});
pickUp("Glass pipe", "pipe_glass", () => {
    line(5, 21, 21, 13, ink, 4);
    line(5, 21, 21, 13, silver, 2);
    oval(22, 12, 5, 5, steel);
    oval(22, 10, 4, 3, blue);
    oval(22, 10, 2, 2, deep);
});
pickUp("Phone", "smart_phone", () => {
    panel(10, 5, 13, 23, slip, silver, ink);
    r(12, 8, 9, 13, teal);
    line(12, 17, 18, 10, blue);
    dash(15, 23, 3, silver);
});
pickUp("Scale", "bathroom_scale", () => {
    panel(6, 6, 21, 20, steel, edge, deep);
    r(11, 8, 11, 5, cold);
    r(14, 16, 4, 5, slip);
    dash(13, 10, 6, ink);
});
pickUp("Clock", "clock", () => {
    oval(16, 16, 11, 11, ink);
    oval(16, 16, 9, 9, bone);
    r(15, 9, 2, 8, deep);
    dash(16, 16, 6, deep);
});
pickUp("Mirror", "mirror", () => {
    panel(9, 5, 15, 17, teal, silver, slip);
    line(12, 15, 19, 8, cold, 2);
    r(15, 20, 4, 8, wood);
});
pickUp("Gloves", "gloves_light gloves_rubber", () => {
    for (let x of [7, 17]) {
        panel(x, 10, 9, 16, cedar, honey, walnut);
        for (let i of [0, 3, 6]) r(x + i, 6 + (i % 4), 2, 9, honey);
        r(x - 2, 16, 3, 5, wood);
        dash(x, 22, 7, gold);
    }
});
pickUp("Folded clothing", "briefs long_undertop undershirt jacket_windbreaker", () => {
    panel(6, 9, 21, 16, "#617e9c", teal, slip);
    line(10, 10, 16, 15, deep, 2);
    line(21, 10, 16, 15, deep, 2);
    dash(7, 21, 17, silver);
});
pickUp("Pillow", "pillow", () => {
    panel(5, 9, 23, 16, "#c6c4a7", bone, edge);
    dash(12, 12, 8, cold);
});
pickUp("Folded blanket", "blanket", () => {
    panel(5, 9, 23, 16, "#916455", honey, walnut);
    r(6, 14, 21, 3, "#b57a5e");
    dash(6, 18, 19, walnut);
    dash(11, 21, 12, honey);
});
single("More items or occupied cargo", "highlight_item", () => {
    // Leave the sprite center open. Two short, thick bands hold their shape
    // at reduced zoom and are used only by the renderer's item highlight.
    for (const [x, y] of [
        [19, 25],
        [22, 19],
    ]) {
        r(x + 1, y, 8, 6, ink);
        r(x, y + 1, 10, 4, ink);
        r(x + 1, y + 1, 8, 4, gold);
        r(x + 3, y + 1, 6, 3, bone);
    }
});

register("Spatter", "fd_blood", 3, "Spatter radius", (i) => {
    for (let j = 0; j < 11; j++) {
        let x = 6 + rnd(20),
            y = 6 + rnd(21),
            q = j < 3 ? 4 + i : 1;
        oval(x, y, q, q, "#622c36");
        dash(x - 1, y - 1, q, "#ac4341");
    }
});
category = "People";
single("Survivor", "player_male player_female", actor);
single("Foot shadow", local("shadow"), () => copyGrid(shadow));
register(
    "Shambler",
    "mon_zombie",
    variants.length,
    "Three poses, four head parts, six outfit parts",
    (i) => copyGrid(variants[i].variant),
    { drawings: 13, bg: local("shadow") },
);
console.log("With actors", sprites.length);

category = "Street";

// Parts are drawn facing east here, exported facing north for SDL, and
// rotated as foregrounds at each mount according to its inspected direction.
category = "Vehicle parts";
function rotate(src, n) {
    let a = src;
    for (let j = 0; j < ((n % 4) + 4) % 4; j++) a = a[0].map((_, x) => a.map((row) => row[x]).reverse());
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
const frontDoors = ["door_front_left", "door_front_right", "door_rear_left", "door_rear_right"];
function vehicleCell(id, state) {
    const broken = state === "broken",
        open = state === "open";
    if (id.startsWith("halfboard_") && id.slice(10).length === 2) {
        const nose = id.endsWith("nw") || id.endsWith("ne");
        poly(ink, 0, 4, 17, 4, 27, 9, 32, 19, 32, 32, 0, 32);
        poly(body, 0, 6, 16, 6, 26, 11, 29, 19, 29, 32, 0, 32);
        trail(lit, 0, 7, 16, 7, 25, 12, 28, 20, 28, 31);
        trail(shadowEdge, 0, 27, 10, 27, 15, 21, 15, 11);
        r(0, 29, 28, 3, body);
        tile(3, 2, 12, 6, deep);
        dash(4, 3, 9, steel);
        if (nose) {
            oval(24, 21, 5, 8, deep);
            line(22, 16, 25, 24, broken ? slip : edge, 3);
            dash(23, 20, 3, broken ? steel : silver);
        } else {
            panel(20, 12, 9, 14, broken ? slip : rust, broken ? steel : red, walnut);
            dash(22, 16, 5, broken ? ink : gold);
        }
        if (broken) {
            poly(ink, 4, 11, 13, 9, 20, 18, 16, 31, 7, 27);
            trail(cedar, 4, 12, 12, 10, 17, 16, 14, 24);
        }
        if (!nose) grid = grid.map((row) => row.reverse());
        if (id.endsWith("ne") || id.endsWith("se")) grid.reverse();
    } else if (id.startsWith("halfboard_vertical")) {
        roofLight();
        r(0, 11, 32, 11, "#2a5565");
        dash(0, 11, 32, slate);
        r(7, 10, 4, 15, rim);
        dash(8, 12, 2, lit);
        r(24, 10, 3, 15, rim);
        dash(25, 12, 2, lit);
        if (id === "halfboard_vertical") {
            dash(0, 25, 32, lit);
            r(1, 2, 30, 3, body);
        }
        if (broken) {
            poly(ink, 11, 5, 22, 5, 19, 14, 16, 22, 12, 12);
            line(17, 19, 21, 6, cedar);
        }
        if (id.endsWith("_right")) grid.reverse();
    } else if (id.startsWith("halfboard_horizontal")) {
        r(0, 0, 30, 32, body);
        r(0, 0, 18, 32, "#3b7480");
        r(28, 0, 4, 32, ink);
        r(27, 0, 2, 32, lit);
        r(2, 0, 2, 32, slip);
        r(20, 0, 5, 32, deep);
        r(21, 0, 1, 32, slate);
        if (id.endsWith("front")) for (let k = 1; k < 32; k += 4) dash(20, k, 5, steel);
        if (broken) {
            oval(14, 16, 9, 12, ink);
            for (let y = 8; y < 24; y += 3) dash(8, y, 11, steel);
            line(16, 7, 11, 24, rust, 3);
        }
    } else if (id === "door_trunk") {
        if (open) {
            floorPan();
            r(0, 0, 22, 32, "#102937");
            r(4, 0, 2, 32, honey);
            r(7, 0, 3, 32, steel);
        } else {
            r(2, 0, 30, 32, body);
            r(0, 0, 5, 32, ink);
            r(5, 0, 2, 32, lit);
            r(10, 0, 14, 32, "#2d5564");
            r(19, 8, 3, 16, ink);
            r(19, 10, 1, 12, silver);
            if (broken) crack();
        }
    } else if (id === "door" || frontDoors.includes(id)) {
        const front = id.includes("front"),
            generic = id === "door";
        if (open) {
            r(0, 23, 32, 9, rim);
            dash(0, 23, 32, amber);
            const w = generic ? 22 : front ? 27 : 19;
            line(28, 24, w - 17, 1, ink, 6);
            line(28, 24, w - 17, 1, steel, 4);
            line(28, 24, w - 17, 1, teal);
            r(28, 7, 4, 21, body);
            dash(28, 7, 4, silver);
        } else {
            roofLight();
            (broken ? shatteredPane : pane)(1, 9, 30, 17);
            r(1, 6, 2, 23, ink);
            r(29, 6, 2, 23, ink);
            dash(5, 7, 8, silver);
            if (front || generic) panel(20, 0, 8, 11, body, teal, slate);
            if (generic) dash(0, 26, 32, lit);
        }
        if (id.includes("right")) grid.reverse();
    } else if (id.startsWith("windshield")) {
        floorPan();
        if (id === "windshield_nw" || id === "windshield_ne") {
            roofLight();
            poly(ink, 0, 10, 10, 10, 31, 24, 31, 32, 0, 32);
            poly("#376d77", 2, 12, 11, 13, 28, 25, 29, 31, 2, 31);
            line(3, 26, 14, 18, lit, 2);
            dash(1, 8, 20, edge);
            if (broken) shatteredPane(4, 17, 15, 14);
            if (id.endsWith("ne")) grid.reverse();
        } else {
            r(0, 0, 32, 32, rim);
            r(3, 0, 26, 32, "#1b3e4f");
            r(4, 0, 2, 32, "#47838e");
            r(28, 0, 2, 32, steel);
            poly("#2e596a", 6, 0, 28, 0, 28, 6, 6, 25);
            line(7, 24, 26, 6, "#578697", 2);
            line(10, 29, 25, 15, "#3f727e");
            if (broken) shatteredPane(6, 0, 22, 32);
            if (id === "windshield") dash(0, 0, 32, ink);
        }
    } else if (id === "seat" || id === "reclining_seat") {
        floorPan();
        panel(4, 2, 23, 28, "#885944", "#c28a60", walnut);
        panel(3, 3, 9, 26, wood, honey, walnut);
        if (id === "reclining_seat") panel(1, 7, 9, 18, cedar, honey, walnut);
        for (let y of [8, 13, 18, 23]) dash(14, y, 9, cedar);
        if (broken) {
            poly(ink, 9, 8, 20, 12, 16, 15, 22, 23, 11, 22);
            trail(honey, 10, 8, 14, 14, 11, 21);
        }
    } else if (id === "trunk" || id === "cargo_space") {
        floorPan();
        panel(0, 0, 32, 32, id === "trunk" ? slip : "#294554", steel, deep);
        for (let j = 4; j < 29; j += 5) {
            dash(3, j, 24, deep);
            dash(3, j + 1, 24, "#52707a");
        }
        if (id === "trunk") for (let x of [5, 24]) r(x, 3, 2, 24, rim);
        if (broken) {
            poly(ink, 6, 4, 24, 8, 18, 25, 8, 21);
            line(11, 6, 18, 18, wood, 2);
        }
    } else if (id === "wheel_bicycle" || id === "basketsm_bike_rear" || id === "saddle_pedal") {
        if (id !== "saddle_pedal") {
            oval(16, 17, 14, 14, ink);
            oval(16, 17, 12, 12, edge);
            oval(16, 17, 10, 10, deep);
            for (let a = 0; a < 4; a++)
                line(
                    16 + Math.cos(0.785 * a) * 9,
                    17 + Math.sin(0.785 * a) * 9,
                    16 - Math.cos(0.785 * a) * 9,
                    17 - Math.sin(0.785 * a) * 9,
                    steel,
                );
            if (id === "wheel_bicycle") {
                line(0, 14, 16, 17, amber, 3);
                line(2, 6, 5, 22, ink, 3);
                line(2, 6, 5, 22, silver);
            } else {
                line(16, 17, 31, 14, amber, 2);
                panel(7, 6, 16, 14, steel, edge, deep);
                for (let x = 10; x < 22; x += 3) r(x, 8, 1, 9, deep);
            }
        } else {
            line(0, 14, 31, 14, cedar, 3);
            line(0, 14, 31, 14, gold);
            r(15, 5, 3, 21, slip);
            panel(7, 7, 14, 16, walnut, cedar, ink);
            dash(14, 4, 7, silver);
            dash(14, 25, 7, silver);
        }
        if (broken) {
            line(6, 26, 23, 15, ink, 4);
            line(6, 26, 23, 15, wood);
        }
    } else if (id === "basketlg_cart") {
        cart();
        if (broken) crack();
    } else if (id === "cart_handle") {
        r(22, 3, 5, 26, ink);
        r(23, 4, 2, 24, broken ? steel : red);
        dash(25, 5, 7, edge);
        dash(25, 26, 7, edge);
    } else throw Error("No part recipe " + id);
    grid = rotate(grid, -1);
}

// Give each shape a named, rotatable foreground and only legal state keys.
// Make an explicit budget of one template per part ID even if pieces mirror.
const selectedParts = [
    ...new Set(
        Object.values(vehicles)
            .flatMap((d) => d["0"].map((c) => c.part))
            .concat(obs.filter((a) => a.part).map((a) => a.part)),
    ),
];
for (const id of selectedParts) {
    const base = id.slice(3);
    const states = base.startsWith("door") ? ["intact", "open", "broken"] : ["intact", "broken"];
    register(
        base.replaceAll("_", " "),
        id,
        states.length,
        "Part states: " + states.join(", "),
        (i) => vehicleCell(base, states[i]),
        { states },
    );
}
category = "Street";

register("Paint stripe", "t_pavement_y_solid_ew", 3, "Aggregate and missing paint", (i) => {
    asphalt();
    for (let y of [9, 20]) {
        r(0, y, 32, 5, "#b38a51");
        r(0, y, 32, 3, "#d6aa6a");
        for (let j = 0; j < 4 + i; j++)
            dash(rnd(30), y + rnd(5), 1 + rnd(5), j % 2 ? "#617166" : "#805c43");
    }
});
register("Crosswalk", "t_pavement_w", 3, "Stripe wear", (i) => {
    asphalt();
    r(1, 3, 30, 17, "#92a5a4");
    dash(2, 3, 27, silver);
    dash(2, 19, 29, steel);
    for (let j = 0; j < 9; j++) {
        let y = j % 2 ? 3 + rnd(3) : 17 + rnd(3);
        dash(rnd(30), y, 2 + rnd(4), "#3d5662");
    }
});
register("Curb", local("curb"), 2, "Two sides of the street", (i) => {
    r(0, i ? 0 : 25, 32, 7, slip);
    r(1, i ? 2 : 25, 31, 4, "#6b8184");
    dash(2, i ? 2 : 25, 23, edge);
    dash(1, i ? 0 : 31, 31, ink);
});
single("Storm drain", "t_manhole_cover", () => {
    oval(16, 17, 15, 14, ink);
    oval(16, 16, 14, 13, slip);
    oval(16, 16, 12, 11, deep);
    for (let i = 0; i < 5; i++) {
        const w = 9 - Math.abs(i - 2) * 2;
        dash(16 - w, 8 + i * 4, w * 2, steel);
        dash(16 - w, 9 + i * 4, w * 2, slip);
    }
});
single(
    "Lamp post",
    "f_street_light",
    () => {
        oval(16, 56, 9, 5, ink);
        oval(16, 54, 7, 4, slip);
        dash(11, 53, 10, edge);
        r(12, 12, 8, 43, ink);
        r(13, 10, 4, 44, slip);
        r(13, 11, 1, 40, edge);
        for (let y of [21, 45]) panel(11, y, 10, 6, steel, edge, slip);
        oval(16, 8, 14, 6, ink);
        oval(16, 7, 12, 5, steel);
        dash(10, 3, 11, edge);
        dash(5, 7, 22, silver);
        r(6, 9, 20, 5, deep);
        r(8, 10, 16, 5, amber);
        r(10, 11, 12, 4, bone);
        dash(11, 15, 10, gold);
    },
    [32, 64, 0, -32],
);
one("Hydrant", "hydrant", () => {
    oval(16, 28, 12, 3, deep);
    panel(8, 7, 16, 23, "#b4483b", "#e07849", "#723339");
    panel(3, 13, 26, 8, rust, amber, walnut);
    oval(15, 17, 5, 5, ink);
    oval(15, 16, 4, 4, red);
    oval(16, 6, 9, 5, rust);
    dash(11, 3, 10, amber);
    r(13, 0, 6, 3, red);
    dash(11, 23, 11, gold);
});
one(
    "Stop sign",
    "stop",
    () => {
        r(14, 21, 4, 39, ink);
        r(14, 22, 2, 38, edge);
        for (let [o, c] of [
            [0, ink],
            [1, cold],
            [3, "#bd4b3d"],
        ])
            poly(
                c,
                2 + o,
                10 + o,
                10 + o,
                2 + o,
                22 - o,
                2 + o,
                30 - o,
                10 + o,
                30 - o,
                22 - o,
                22 - o,
                30 - o,
                10 + o,
                30 - o,
                2 + o,
                22 - o,
            );
        text(5, 13, "STOP", cold);
    },
    [32, 64, 0, -32],
);
single("Trash bin", "f_trashcan", () => {
    panel(5, 5, 23, 26, steel, edge, slip);
    for (let x of [9, 14, 19]) r(x, 12, 2, 13, slip);
    oval(16, 7, 13, 5, ink);
    oval(16, 6, 11, 4, edge);
    oval(16, 6, 9, 3, deep);
});
single("Dumpster", "f_dumpster", () => {
    panel(0, 2, 32, 29, "#466859", "#729078", "#173c44");
    panel(0, 0, 32, 17, slip, steel, deep);
    for (let x = 4; x < 30; x += 5) r(x, 2, 2, 11, steel);
    dash(8, 20, 16, honey);
    dash(8, 21, 16, wood);
    r(2, 29, 5, 3, deep);
    r(25, 29, 5, 3, deep);
});
one(
    "Night market sign",
    "market",
    () => {
        panel(0, 0, 128, 27, "#173440", "#658c89", ink);
        dash(4, 3, 119, "#b56446");
        dash(4, 21, 119, "#b56446");
        oval(14, 12, 8, 7, gold);
        oval(17, 10, 6, 6, "#173440");
        r(20, 9, 3, 1, blue);
        r(21, 8, 1, 3, blue);
        text(27, 6, "MOON", blue, 2);
        text(78, 6, "MART", gold, 2);
        for (let x = 0; x < 128; x += 8) {
            r(x, 25, 8, 6, x % 16 ? "#9f4c3b" : "#d2915f");
            dash(x, 25, 8, x % 16 ? "#db8262" : "#f4bf76");
            dash(x + 1, 30, 6, walnut);
        }
    },
    [128, 32, 0, 0],
);
one("Open sign", "open", () => {
    panel(0, 9, 32, 17, deep, teal, slip);
    text(5, 13, "OPEN", "#ff8660");
});
register("Puddle", local("puddle"), 4, "Broken reflections", (i) => {
    const c = [slate, "#b68454", "#336677", "#684e4a"][i];
    for (let j = 0; j < 5; j++) oval(8 + rnd(15), 9 + rnd(15), 5 + rnd(6), 1 + rnd(3), "#102738");
    for (let j = 0; j < 9; j++)
        dash(4 + rnd(17), 9 + rnd(14), 2 + rnd(6), j % 4 ? c : i % 2 ? honey : teal);
});
register("Windblown litter", local("leaves"), 4, "Dry leaf positions", (i) => {
    for (let j = 0; j < 7; j++) {
        let x = rnd(28),
            y = rnd(29);
        dash(x, y, 3, j % 2 ? cedar : moss);
        dash(x + 1, y + 1, 2, walnut);
        dash(x + 2, y - 1, 2, j % 2 ? honey : pine);
    }
});
one("Shards", "glass", () => {
    for (let i = 0; i < 15; i++) {
        let x = rnd(30),
            y = rnd(30);
        line(x, y, x + 2, y - 2, teal);
        dash(x, y, 1, cold);
    }
});
one("Road cone", "cone", () => {
    oval(16, 26, 13, 4, ink);
    r(4, 21, 24, 6, deep);
    r(6, 21, 20, 3, "#b14e34");
    poly(ink, 6, 22, 13, 3, 19, 3, 26, 22);
    poly("#df6438", 8, 22, 14, 4, 18, 4, 24, 22);
    poly("#f0d294", 11, 15, 12, 11, 20, 11, 22, 15);
    line(15, 6, 10, 20, amber);
    dash(14, 4, 4, gold);
});
one("Road works", "barricade", () => {
    for (let x of [4, 23]) {
        panel(x, 8, 6, 23, steel, edge, slip);
        dash(x - 2, 30, 10, ink);
    }
    for (let y of [7, 17]) {
        panel(0, y, 32, 10, "#d6c193", "#fff1cc", "#946c4a");
        for (let x = 2; x <= 26; x += 8) poly("#be5836", x, y + 1, x + 4, y + 1, x, y + 7, x - 4, y + 7);
    }
    for (let x of [6, 25]) {
        oval(x, 5, 4, 4, walnut);
        oval(x, 4, 3, 3, amber);
        dash(x - 1, 3, 3, bone);
    }
});
console.log(
    "Total",
    sprites.length,
    "designs",
    groups.reduce((n, g) => n + g.drawings, 0),
);

// Write named sources. Only count visible original RGBA images.
const seen = new Map(),
    sheets = new Map();

for (const s of sprites) {
    const k = JSON.stringify(s.grid);
    if (seen.has(k)) throw Error("Duplicate " + s.name + " / " + seen.get(k));
    if (!s.grid.some((row) => row.some(Boolean))) throw Error("Empty " + s.name);
    seen.set(k, s.name);
    for (const row of s.grid)
        for (const c of row)
            if (c !== null && !/^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$/.test(c))
                throw Error(s.name + " " + c);
    const key = s.w + "x" + s.h;
    if (!sheets.has(key)) sheets.set(key, []);
    sheets.get(key).push(s);
}

let info = [{ width: 32, height: 32 }];
for (const [key, a] of sheets) {
    const name = "dusk_" + key;
    const { w, h, dx, dy } = a[0],
        p = "source/pngs_" + name + "_" + key;
    const spec = { sprites_across: w === 32 && h === 32 ? 16 : Math.min(6, a.length + 1) };
    if (key !== "32x32")
        Object.assign(spec, {
            sprite_width: w,
            sprite_height: h,
            sprite_offset_x: dx,
            sprite_offset_y: dy,
        });
    info.push({ [name + ".png"]: spec });
    mkdirSync(join(out, p), { recursive: true });
    const entries = [];
    for (const s of a) {
        const g = s.g;
        if (s.dx !== dx || s.dy !== dy) throw Error("Mixed offsets");
        png(join(out, p, s.name + ".png"), s.grid);
        if (s.i !== 0) continue;
        const o = { id: g.ids.length === 1 ? g.ids[0] : g.ids, rotates: false, fg: s.name };
        if (g.opts.facing) {
            o.rotates = true;
            o.fg = g.opts.facing;
        } else if (g.opts.states) {
            o.rotates = true;
            o.multitile = true;
            o.additional_tiles = g.opts.states.slice(1).map((id, i) => ({ id, fg: g.art[i + 1].name }));
        } else if (g.connected) {
            o.multitile = true;
            o.additional_tiles = Object.entries(joins).map(([id, m]) => ({
                id,
                fg: m.length === 1 ? g.art[m[0]].name : m.map((i) => g.art[i].name),
            }));
        } else if (g.art.length > 1) o.fg = g.art.map((f) => ({ weight: 1, sprite: f.name }));
        if (g.opts.bg) o.bg = byId.get(g.opts.bg).art[0].name;
        entries.push(o);
    }
    json(p + "/entries.json", entries);
}
json("source/tile_info.json", info);
save(
    "source/tileset.txt",
    [
        "NAME: cataclysm_dusk_state_study",
        "VIEW: Dusk neighborhood study",
        "JSON: tile_config.json",
        "TILESET: dusk_32x32.png",
        "",
    ].join(String.fromCharCode(10)),
);

// One shared block in world coordinates. The imported lots keep every ground-floor
// cell. The item observations come from the same captures. Actors, landscaping
// and the street are staged for the study.
const W = 48,
    H = 36,
    size = W * 32,
    high = H * 32;
const lots = readFileSync(join(dir, "blocks.csv"), "utf8").trim().split(/\r?\n/).slice(1);
const surface = blank(W, H),
    fixtures = blank(W, H);
for (const row of lots) {
    const [lot, X, Y, base, object] = row.split(","),
        x = +X + (lot === "s_grocery" ? 0 : 24),
        y = +Y;
    if (surface[y][x]) throw Error("Cell overlap " + x + "," + y);
    surface[y][x] = base;
    if (object !== "f_null") fixtures[y][x] = object;
}
for (let y = 24; y < H; y++)
    for (let x = 0; x < W; x++) {
        surface[y][x] =
            y === 24 || y === 33
                ? "t_sidewalk"
                : y > 33
                  ? "t_grass"
                  : x >= 8 && x <= 10
                    ? "t_pavement_w"
                    : y === 29
                      ? "t_pavement_y_solid_ew"
                      : "t_pavement";
    }
const isWall = (id) => ["t_brick_wall", "t_wall_w", "t_wall_paintable"].includes(id);
const isBoundary = (id) =>
    isWall(id) ||
    id === "t_curtains" ||
    id === "t_wall_glass" ||
    id?.startsWith("t_door") ||
    id?.startsWith("t_window");
function mask(x, y, id) {
    let m = 0;
    for (const [j, [xx, yy]] of [
        [0, 1],
        [1, 0],
        [-1, 0],
        [0, -1],
    ].entries()) {
        const near = surface[y + yy]?.[x + xx];
        if (isWall(id) ? isBoundary(near) : near === id || (id === "t_fence" && isWall(near)))
            m |= 1 << j;
    }
    return m;
}
const scene = [],
    lights = [];
const pick = (s, x, y) => {
    let n = hash([s, x, y].join("_") + ":24391");
    n = Math.imul(n ^ (n >>> 16), 0x7feb352d);
    n = Math.imul(n ^ (n >>> 15), 0x846ca68b);
    return ((n ^ (n >>> 16)) >>> 0) % 1001;
};
function place(id, x, y, i = undefined, z = 2) {
    const g = byId.get(id);
    if (!g) throw Error("No mapping " + id);
    const f = g.art[i ?? pick(id, x, y) % g.art.length];
    if (!f) throw Error(id + " out of range " + i);
    if (g.opts.bg) place(g.opts.bg, x, y, 0, z - 0.1);
    scene.push({ s: f, id, x, y, z, pixels: f.grid, angle: null });
    f.count++;
}
function glow(x, y, radius, amt = 1, tint = 0) {
    lights.push([x * 32, y * 32, radius * 32, amt, tint]);
}
function prop(id, x, y, i = 0, z = 3) {
    place(local(id), x, y, i, z);
}

for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
        const t = surface[y][x],
            f = fixtures[y][x],
            g = byId.get(t);
        if (!g) throw Error("Unknown floor " + t);
        const ground = g.category === "Ground" || t.startsWith("t_pavement");
        const isHouse = x >= 24;
        if (!ground) {
            let under = "t_grass";
            if (isBoundary(t) || t === "t_wood_stairs_down")
                under = isHouse ? "t_floor" : "t_linoleum_white";
            if (
                t === "t_chainfence" ||
                t === "t_gutter_downspout" ||
                t === "t_atm" ||
                t === "t_console_broken"
            )
                under = "t_sidewalk";
            place(under, x, y, undefined, 0);
        }
        let idx = g.connected ? mask(x, y, t) : undefined;
        if (t === "t_wall_glass") idx = x === 18 ? 3 : x % 3;
        if (t === "t_grass" && pick("light", x, y) % 5)
            idx = cycle([0, 1, 2, 3, 5, 7], pick("shade", x, y));
        if (t === "t_pavement")
            idx =
                pick("pave", x, y) % 9
                    ? cycle([0, 1, 4, 5, 6], pick("tone", x, y))
                    : 2 + (pick("fix", x, y) % 2);
        if (t === "t_sidewalk")
            idx = pick("walk", x, y) % 14 < 12 ? pick("joint", x, y) % 4 : 4 + (pick("age", x, y) % 2);
        place(t, x, y, idx, ground ? 0 : 1);
        if (f) {
            let key;
            if (f === "f_bed")
                key = ((x - (x >= 43 ? 43 : 31)) % 2) + (fixtures[y - 1]?.[x] === f ? 2 : 0);
            if (f === "f_bathtub") key = fixtures[y][x - 1] === f ? 1 : 0;
            if (f === "f_rack") key = pick("rack", x, y) % 3;
            if (f === "f_sofa" && y === 14 && (fixtures[y][x - 1] !== f || fixtures[y][x + 1] !== f)) {
                prop("sofa_end", x, y, fixtures[y][x - 1] === f ? 1 : 0, 2);
                continue;
            }
            place(f, x, y, key);
        }
        if (y === 24 || y === 33) prop("curb", x, y, y === 24 ? 0 : 1);
    }
prop("market", 2, 19);
prop("open", 10, 19);

// Only present the engine-selected top item and optional highlight. Both
// overlays are gated by the same visibility predicate. A preview observer
// on the sidewalk sees exposed stacks. There is no FOV simulation here.
function drawStack(v, x, y, viewer) {
    if (
        !v.item ||
        v.access === "sealed" ||
        (v.access === "adjacent" && Math.max(Math.abs(x - viewer[0]), Math.abs(y - viewer[1])) > 1)
    )
        return;
    place(v.item, x, y, 0, 3.2);
    if (v.multiple) place("highlight_item", x, y, 0, 3.3);
}
function drawPart(v, x, y, state = v.state, cargo = false) {
    const g = byId.get(v.part);
    place(v.part, x, y, g.opts.states.indexOf(state), 4);
    const here = scene.at(-1);
    here.angle = v.direction;
    here.pixels = rotate(here.s.grid, 1 + v.direction / 90);
    if (cargo) place("highlight_item", x, y, 0, 4.1);
}
for (const v of obs) {
    if (v.part) drawPart(v, v.x, v.y);
    drawStack(v, v.x, v.y, [9, 23]);
}

for (const [x, y] of [
    [24, 5],
    [0, 9],
    [22, 17],
])
    place("f_dumpster", x, y);
for (const [x, y] of [
    [2, 21],
    [22, 23],
    [30, 24],
    [46, 33],
])
    place("f_trashcan", x, y);
for (const [x, y] of [
    [20, 24],
    [42, 24],
    [1, 33],
    [28, 33],
])
    place("f_street_light", x, y);
for (const [x, y] of [
    [30, 31],
    [39, 32],
    [40, 30],
    [1, 30],
])
    prop("cone", x, y);
prop("barricade", 39, 30);
prop("barricade", 39, 31);
prop("stop", 7, 24);
prop("hydrant", 12, 24);
prop("hydrant", 42, 33);
place("t_manhole_cover", 27, 27);
place("t_manhole_cover", 4, 30);
for (const [i, [x, y]] of [
    [2, 28],
    [5, 26],
    [11, 28],
    [14, 26],
    [15, 28],
    [20, 25],
    [21, 25],
    [20, 26],
    [24, 31],
    [28, 32],
    [29, 32],
    [34, 27],
    [43, 25],
    [42, 25],
    [42, 26],
    [36, 33],
    [13, 32],
    [27, 34],
    [0, 33],
    [2, 33],
    [24, 20],
].entries())
    prop("puddle", x, y, i % 4);
for (const [i, [x, y]] of [
    [9, 21],
    [14, 23],
    [10, 20],
    [22, 20],
    [24, 24],
    [25, 24],
    [29, 23],
    [32, 23],
    [35, 24],
    [43, 23],
    [47, 24],
    [6, 28],
    [6, 25],
    [4, 25],
    [14, 33],
    [30, 34],
    [39, 29],
    [41, 30],
    [39, 32],
    [21, 30],
    [43, 24],
    [46, 19],
    [29, 16],
    [40, 17],
    [39, 18],
    [33, 19],
    [3, 1],
    [24, 9],
    [28, 1],
    [44, 3],
    [6, 33],
    [1, 34],
    [47, 32],
    [40, 24],
    [19, 25],
].entries())
    prop("leaves", x, y, i % 4);
for (const [x, y, i] of [
    [10, 21, 0],
    [11, 22, 1],
    [12, 23, 0],
    [13, 23, 2],
    [12, 15, 0],
    [11, 17, 1],
    [10, 17, 0],
    [8, 31, 2],
    [7, 30, 1],
    [33, 14, 0],
    [37, 13, 0],
])
    place("fd_blood", x, y, i);
prop("glass", 8, 31);
prop("glass", 18, 20);
prop("glass", 7, 32);

// These four footprints and all their intact displayed keys come from
// the native preview. Local damage states are deliberate art exercises.
const fleet = [
    ["car", 180, 15, 25, "normal"],
    ["car", 0, 2, 29, "wreck"],
    ["pickup", 0, 31, 29, "open"],
    ["bicycle", 0, 3, 20, "normal"],
];
for (const [model, heading, col, row, condition] of fleet) {
    for (const p of vehicles[model][String(heading)]) {
        const state =
            condition === "wreck" &&
            ((p.x === 4 && p.y < 2) || (p.x === 5 && p.y === 0) || (p.x === 3 && p.y === 3))
                ? "broken"
                : condition === "open" && p.part === "vp_door" && p.y === 0
                  ? "open"
                  : p.state;
        drawPart(p, col + p.x, row + p.y, state);
    }
}

for (const [i, [x, y]] of [
    [9, 9],
    [14, 11],
    [20, 10],
    [4, 4],
    [3, 16],
    [13, 20],
    [17, 23],
    [5, 26],
    [10, 30],
    [25, 28],
    [31, 25],
    [42, 30],
    [29, 17],
    [38, 10],
    [41, 6],
    [44, 18],
    [27, 3],
].entries())
    place("mon_zombie", x, y, (7 + 13 * i) % 35, 5);
place("player_male", 9, 23, 0, 5);
for (const [i, [x, y]] of [
    [24, 3],
    [26, 2],
    [28, 6],
    [46, 2],
    [25, 19],
    [26, 22],
    [30, 21],
    [34, 22],
    [44, 22],
    [46, 21],
    [24, 23],
    [0, 35],
    [3, 36],
    [5, 35],
    [14, 36],
    [16, 35],
    [17, 36],
    [21, 35],
    [23, 36],
    [30, 35],
    [39, 36],
    [40, 35],
    [43, 36],
    [46, 35],
    [47, 35],
    [40, 2],
    [30, 2],
    [47, 18],
].entries()) {
    place(i % 3 ? "t_tree_pine" : "t_tree", x, y, Math.floor(i / 2) % 3, 4.5);
}
for (const [i, x] of [0, 2, 4, 6, 12, 13, 15, 17, 18, 20, 25, 30, 31, 33, 37, 40, 41, 44, 47].entries())
    place("t_shrub", x, 35, i % 4, 4.6);
for (const [x, y] of [
    [7, 11],
    [10, 20],
    [11, 24],
    [6, 22],
    [32, 21],
    [26, 23],
    [30, 23],
    [36, 22],
    [42, 19],
    [43, 21],
    [28, 18],
    [35, 17],
    [40, 1],
])
    place("t_underbrush", x, y, undefined, 1.2);
scene.sort((a, b) => a.z - b.z || a.y - b.y || a.x - b.x);
console.log("Placed", scene.length, "images", sprites.filter((s) => s.count).length, "unique");

// The review views use the actual sprite rasters. Track which sprites contribute
// at least one visible pixel after occlusion. Glows and shadows never count.
const base = blank(size, high, ink);
const visible = new Set(),
    seenCoords = new Set(),
    cover = new Uint8Array(size * high);
for (const { s, x, y, pixels } of scene.toReversed()) {
    for (const [v, row] of pixels.entries()) {
        let Y = y * 32 + s.dy + v;
        if (Y < 0 || Y >= high) continue;
        for (let k = 0; k < s.w; k++) {
            const X = x * 32 + s.dx + k,
                c = row[k];
            if (X < 0 || X >= size || !c || cover[size * Y + X]) continue;
            visible.add(s);
            seenCoords.add(s.index + " " + x + " " + y);
            if (c.length === 7) cover[size * Y + X] = 1;
        }
    }
}
for (const { s, x, y, pixels } of scene) {
    for (let v = 0; v < s.h; v++) {
        const Y = y * 32 + s.dy + v;
        if (Y < 0 || Y >= high) continue;
        for (let u = 0; u < s.w; u++) {
            const X = x * 32 + s.dx + u;
            if (X < 0 || X >= size) continue;
            base[Y][X] = blend(base[Y][X], pixels[v][u]);
        }
    }
}
console.log(
    "Visible",
    visible.size,
    "of which",
    Array.from(visible).filter((s) => s.g.art.length > 1).length,
    "belong to parameterized groups",
);
png(join(out, "unlit.png"), base);

// Optional exhibition lighting, kept separate from both the art and the counts.
// Fields are sampled in two-pixel steps, then snapped to a few levels per material.
const area = size * high;
const dark = new Uint8Array(area);
for (const { s, x, y, id, z, pixels } of scene) {
    if (
        z === 0 ||
        s.g.category === "Loose objects" ||
        z === 5 ||
        id.startsWith(local("puddle")) ||
        s.g.category === "People"
    )
        continue;
    const distance = s.h > 64 ? 14 : s.g.category === "Construction" ? 10 : 5;
    for (let j = 0; j < s.h; j++) {
        const Y = y * 32 + s.dy + j + distance;
        if (Y < 0 || Y >= high) continue;
        for (let i = 0; i < s.w; i++) {
            let c = pixels[j][i],
                X = x * 32 + s.dx + i + Math.floor(distance * 0.72);
            if (!c || c.length > 7 || X < 0 || X >= size) continue;
            const at = Y * size + X;
            if (cover[at] === 0) continue;
            dark[at] = Math.max(dark[at], distance === 14 ? 6 : distance === 10 ? 5 : 4);
        }
    }
}
const ceil = new Uint8Array(area);
for (const { s, x, y, z, pixels } of scene)
    if (z > 0) {
        for (let j = 0; j < s.h; j++) {
            const Y = y * 32 + s.dy + j;
            if (Y < 0 || Y >= high) continue;
            for (let i = 0; i < s.w; i++) {
                const c = pixels[j][i],
                    X = x * 32 + s.dx + i;
                if (!c || X < 0 || X >= size || c.length > 7) continue;
                ceil[Y * size + X] = 1;
            }
        }
    }
for (const { id, x, y } of scene) {
    if (id === "f_street_light") {
        glow(x + 0.5, y - 0.63, 1.35, 1.3);
        glow(x + 0.5, y + 1, 4.3, 1.25);
    }
}
for (const x of [3, 8, 12, 17]) glow(x, 2.7, 3.3, 0.87, 1);
glow(18, 7, 2.8, 0.75, 1);
glow(7, 13, 2.7, 0.75, 1);
glow(12, 8, 6, 0.55, 1);
glow(4, 19.3, 3.6, 1.3);
glow(9.5, 19.65, 3.4, 0.8, 1);
glow(10.5, 19.5, 1.6, 0.95);
glow(16, 18.5, 3.5, 1);
glow(9.45, 23.5, 1.55, 0.84);
glow(9.65, 23.35, 1.15, 0.52, 1);
glow(30.4, 13.2, 3, 0.95);
glow(32.4, 5.7, 2.9, 0.6);
glow(44.8, 5.7, 2.7, 0.58, 1);
glow(26.7, 10.5, 2, 0.7);
glow(36.3, 11.4, 5, 1.15);
glow(43.2, 11.5, 4.6, 0.98);
glow(4.5, 15.4, 3.1, 0.79);
glow(39, 31.5, 2.8, 0.95);
glow(39, 29.6, 1.8, 0.88);

const lamps = [new Float32Array(area), new Float32Array(area)];
for (const [x, y, rad, magnitude, kind] of lights) {
    const near = Math.round(y),
        mid = Math.round(x),
        dist = Math.ceil(rad),
        layer = lamps[kind];
    for (let j = Math.max(0, near - dist); j < Math.min(high, near + dist); j += 2)
        for (let i = Math.max(0, mid - dist); i < Math.min(size, mid + dist); i += 2) {
            const f = 1 - Math.hypot(i - x, j - y) / rad;
            if (f > 0) layer[(j & ~1) * size + (i & ~1)] += f * f * magnitude;
        }
}
const dusk = blank(size, high);
const channel = seq(256).map((n) => n.toString(16).padStart(2, "0"));
const bound = (n) => channel[Math.min(255, Math.max(0, Math.round(n)))];
const cached = new Map(),
    mapped = new Map();
for (let y = 0; y < high; y++)
    for (let x = 0; x < size; x++) {
        const pos = y * size + x,
            m = (y & ~1) * size + (x & ~1),
            c = base[y][x];
        if (!cached.has(c))
            cached.set(
                c,
                [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)),
            );
        const [rr, gg, bb] = cached.get(c);
        const fall = Math.min(x / 145, y / 117, (size - x) / 150, (high - y) / 110, 1);
        const shade = (ceil[pos] ? 0 : dark[pos]) + Math.round((1 - fall) * 4);
        const warm = Math.round(lamps[0][m] * 17),
            cool = Math.round(lamps[1][m] * 17);
        const key = c + "-" + (shade * 10000 + warm * 100 + cool);
        if (!mapped.has(key)) {
            const gain = 1 - shade * 0.053,
                w = warm / 17,
                cold = cool / 17;
            let r = rr * 0.73 * gain + 2 + (rr * 0.69 + 29) * w + rr * 0.04 * cold;
            let g = gg * 0.83 * gain + 3 + (gg * 0.37 + 13) * w + (gg * 0.49 + 14) * cold;
            let b = bb * 0.98 * gain + 5 + (bb * 0.04 + 2) * w + (bb * 0.47 + 18) * cold;
            if (rr > 230 || gg > 220) {
                r = Math.max(r, rr * 0.95);
                g = Math.max(g, gg * 0.92);
            }
            mapped.set(key, "#" + bound(r) + bound(g) + bound(b));
        }
        dusk[y][x] = mapped.get(key);
    }
png(join(out, "neighborhood.png"), dusk);

// Publish the provenance of every exported image. Repeated placement, aliases,
// postprocessing and blank cells contribute zero to these totals.
const unique = {};
for (const g of groups) {
    const c = (unique[g.category] ??= { inputs: 0, sprites: 0, visible: 0, draws: 0 });
    c.inputs += g.drawings;
    c.sprites += g.art.length;
    c.visible += g.art.filter((s) => visible.has(s)).length;
    c.draws += g.art.reduce((n, s) => n + s.count, 0);
}
console.table(unique);
function csv(path, rows) {
    save(
        path,
        rows
            .map((row) => row.map((value) => '"' + String(value).replaceAll('"', '""') + '"').join(","))
            .join(String.fromCharCode(10)) + String.fromCharCode(10),
    );
}
csv("sprites.csv", [
    [
        "Image",
        "Category",
        "Design",
        "Recipe",
        "Tile keys",
        "Width",
        "Height",
        "Placement count",
        "Visible placements",
        "Selection",
        "Cell in family",
    ],
    ...sprites.map((s) => [
        s.name + ".png",
        s.g.category,
        s.g.label,
        s.g.method,
        s.g.ids.join(" | "),
        s.w,
        s.h,
        s.count,
        scene.filter((d) => d.s === s && seenCoords.has(s.index + " " + d.x + " " + d.y)).length,
        s.g.opts.states
            ? s.g.opts.states[s.i]
            : s.g.connected
              ? "South 1 + east 2 + west 4 + north 8"
              : s.g.ids[0] === "mon_zombie"
                ? variants[s.i].name
                : "index",
        s.i,
    ]),
]);
csv("designs.csv", [
    [
        "Category",
        "Design",
        "Art inputs",
        "Unique outputs",
        "Additional outputs",
        "Visible on block",
        "Method",
        "First tile key",
    ],
    ...groups.map((g) => [
        g.category,
        g.label,
        g.drawings,
        g.art.length,
        g.art.length - g.drawings,
        g.art.filter((s) => visible.has(s)).length,
        g.method,
        g.ids[0],
    ]),
]);
csv("placements.csv", [
    [
        "Layer order",
        "Key",
        "Image",
        "X",
        "Y",
        "Offset X",
        "Offset Y",
        "Contributes visible pixels",
        "Vehicle direction in degrees",
    ],
    ...scene.map(({ s, x, y, id, angle }, i) => [
        i,
        id,
        s.name + ".png",
        x,
        y,
        s.dx,
        s.dy,
        seenCoords.has(s.index + " " + x + " " + y) ? 1 : 0,
        angle ?? "",
    ]),
]);
// A compact inspection atlas independent of packer sort order.
const cells = blank(768, 1024);
function drawOn(target, f, x, y) {
    f.grid.forEach((row, j) =>
        row.forEach((c, i) => {
            if (c) target[y + j][x + i] = blend(target[y + j][x + i], c);
        }),
    );
}
let X = 0,
    Y = 0,
    tall = 0;
for (const s of sprites.toSorted((a, b) => b.h - a.h || b.w - a.w)) {
    if (X + s.w > 768) {
        Y += tall;
        tall = 0;
        X = 0;
    }
    s.u = X;
    s.v = Y;
    drawOn(cells, s, X, Y);
    X += s.w;
    tall = Math.max(tall, s.h);
}
png(join(out, "inspect.png"), cells.slice(0, Y + tall));
const manifest = {
    groups: groups.map((g) => [
        g.category,
        g.label,
        g.drawings,
        g.method,
        g.art[0].index,
        g.art.length,
        g.ids[0],
    ]),
    art: sprites.map((s) => [
        s.u,
        s.v,
        s.w,
        s.h,
        s.dx,
        s.dy,
        groups.indexOf(s.g),
        s.count,
        Number(visible.has(s)),
    ]),
    scene: scene.map(({ s, x, y, angle }) => [s.index, x, y, angle]),
    lookup: Object.fromEntries(
        [...byId].map(([k, g]) => [
            k,
            g.opts.states
                ? Object.fromEntries(g.opts.states.map((s, i) => [s, g.art[i].index]))
                : g.art[0].index,
        ]),
    ),
    totals: unique,
};
save("display.txt", JSON.stringify(manifest));
// Printed plate. A small gold tick identifies images reserved for other variants.
Object.assign(font, {
    0: "01110 10001 10011 10101 11001 10001 01110",
    2: "01110 10001 00001 00010 00100 01000 11111",
    4: "00010 00110 01010 10010 11111 00010 00010",
    7: "11111 00001 00010 00100 01000 01000 01000",
    8: "01110 10001 10001 01110 10001 10001 01110",
    9: "01110 10001 10001 01111 00001 00010 01100",
});
const sections = [];
let h = 20;
for (const [name, data] of Object.entries(unique)) {
    const items = sprites.filter((s) => s.g.category === name);
    let px = 20,
        py = h + 30,
        maxRow = 0;
    const places = [];
    for (const s of items) {
        const cellW = s.w + 8,
            cellH = s.h + 8;
        if (px + cellW > 980) {
            px = 20;
            py += maxRow;
            maxRow = 0;
        }
        places.push([s, px, py]);
        maxRow = Math.max(maxRow, cellH);
        px += cellW;
    }
    sections.push([name, h, data, places]);
    h = py + maxRow + 17;
}
grid = blank(1000, h, ink);
for (const [name, y, c, places] of sections) {
    text(22, y + 4, name.toUpperCase(), blue, 2);
    text(
        345,
        y + 8,
        c.inputs + " INPUTS   " + c.sprites + " SPRITES   " + c.visible + " VISIBLE",
        silver,
    );
    dash(22, y + 24, 955, slip);
    for (const [s, x, y] of places) {
        r(x + 1, y + 1, s.w + 6, s.h + 6, "#193342");
        drawOn(grid, s, x + 4, y + 4);
        if (!visible.has(s)) dash(x + 2, y + 2, 5, gold);
    }
}
png(join(out, "catalog.png"), grid);
