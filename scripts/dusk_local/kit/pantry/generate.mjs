// Cataclysm: Fault Lines • Dusk provisions and medical supplies. Node 22.2+. No external assets.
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
// The caller supplies the visible top item. Leave the bottom right clear for the stack marker.
const entries = [],
    sprites = [],
    registered = new Set();
let currentItem;
const wood = "#755042",
    dark = "#263e4e",
    plum = "#834764",
    pink = "#ef9b9f",
    wine = "#753740",
    rose = "#d56059",
    metal = "#365a69";

function item(ids, draw) {
    const name = ids.split(" ")[0];
    currentItem = name;
    const fg = "pantry_" + name;
    const keys = ids.split(" ");
    for (const key of keys) {
        if (registered.has(key)) throw Error("Duplicate ID " + key);
        registered.add(key);
    }
    entries.push({ id: keys.length === 1 ? keys[0] : keys, rotates: false, fg });
    grid = blank(32, 32);
    oval(16, 24, 10, 2, "#08192280");
    if (draw) draw();
    if (fluids.has(name)) {
        if (draw) study.push(grid);
        grid = blank(32, 32);
        spill(name, ...fluids.get(name));
    }
    sprites.push(grid);
    png(new URL(fg + ".png", out), grid);
}

// Draw slender details with a continuous outline, even through diagonals.
const cedar = "#b67951",
    honey = "#e8ad67",
    bark = "#573d38",
    leaf = "#446e59",
    night = "#10232e",
    sky = "#5a9fc6";
function rod(x, y, u, v, c, w = 2) {
    line(x - 1, y - 1, u - 1, v - 1, ink, w + 2);
    line(x, y, u, v, c, w);
}
function ring(x, y, a, b, c) {
    oval(x, y, a + 1, b + 1, ink);
    oval(x, y, a, b, c);
}
function dot(x, y, c) {
    r(x, y, 1, 1, c);
}

// Group keys by visible form. Any sharing is specified here, never through ID prefixes.
// Every variation is deterministic and every package can be replaced by itself later.
const cocoa = "#75403b",
    cream = "#eed69e",
    tan = "#d89b61",
    yolk = "#edb747",
    mushroom = "#966f5c",
    wheat = "#d6a873",
    olive = "#839353",
    mint = "#91cf9c",
    grape = "#a3739d",
    lilac = "#d2a6c1",
    berry = "#b24354",
    herb = "#2c6354",
    jade = "#4e9681",
    hazel = "#885642",
    paper = "#eee3c9",
    ginger = "#da7a44",
    peppermint = "#dbe8ce";
function variations(rows, draw) {
    for (const [ids, ...args] of rows) item(ids, () => draw(...args));
}
function flecks(c, points) {
    for (const [x, y, w = 1] of points) dash(x, y, w, c);
}
function cross(x, y) {
    const c = "#ffffff";
    r(x - 1, y - 1, 9, 9, "#237353");
    r(x + 2, y, 3, 7, c);
    r(x, y + 2, 7, 3, c);
}

// An item directly visible on the ground is the loose substance. Sealed packages
// were explored first. Keep that study separate, outside tiles/ and entries.json.
// The explicit groups here use the phase and copy-from chains from data_query.
const study = [],
    fluids = new Map(),
    pending = [];
function substance(ids, c, s, h, form = "thin", bits = null, extra = false) {
    for (const id of ids.split(" ")) {
        if (fluids.has(id)) throw Error("Duplicate liquid " + id);
        fluids.set(id, [c, s, h, form, bits]);
    }
    if (extra) pending.push(ids);
}
for (const [form, groups] of Object.entries({
    thin: [
        ["saline", blue, teal, cold],
        ["disinfectant_makeshift", honey, cedar, cream],
        ["eyedrops", cold, teal, blue],
        ["ghb", silver, slate, blue],
        ["iv_purifier", mint, jade, blue],
        ["purifier", blue, jade, cold],
        ["sports_drink", sky, slate, blue],
        ["water_mineral", teal, slate, cold],
        ["juice", amber, ginger, cream],
        ["cranberry_juice", rose, wine, pink],
        ["lemonade", gold, honey, bone],
        ["rehydration_drink", jade, pine, blue],
        ["sweet_water", blue, slate, teal],
        ["V8", red, rust, cream],
        ["whiskey", honey, hazel, cream],
        ["rum", cedar, wood, amber],
        ["brandy", ginger, rust, honey],
        ["gin", blue, slate, cold],
        ["vodka", silver, teal, cold],
        ["tequila", lichen, olive, bone],
        ["triple_sec", cream, amber, bone],
        ["wine_noir", plum, wine, rose],
        ["wine_marsala", wine, bark, pink],
        ["wine_chardonnay", cream, wheat, paper],
        ["sherry", cedar, cocoa, honey],
        ["fruit_wine", berry, plum, pink],
        ["pine_wine", moss, leaf, mint],
        ["mead", yolk, honey, cream],
        ["sake", silver, teal, bone],
        ["vinegar", silver, pine, lichen],
        ["soysauce", bark, night, wheat],
        ["maple_sap", honey, cedar, paper],
        ["bum_wine", wine, plum, pink],
        ["moonshine", silver, metal, blue],
        ["apple_cider", amber, cedar, gold],
        ["oj", amber, rust, gold],
        ["coffee", bark, night, honey],
        ["atomic_coffee", cocoa, bark, teal],
        ["milk_coffee", wheat, hazel, cream],
        ["milk_atomic_coffee", honey, cedar, blue],
        ["coffee_substitute", wood, bark, wheat],
        ["tea", cedar, hazel, gold],
        ["milk_tea", wheat, cedar, cream],
        ["irish_coffee", hazel, bark, cream],
        ["herbal_tea", olive, leaf, lichen],
        ["drink_rumcola", cocoa, bark, gold],
        ["drink_screwdriver", gold, ginger, paper],
        ["drink_hobo", honey, hazel, bone],
        ["drink_boozeberry", berry, wine, lilac],
        ["drink_wild_apple", lichen, olive, bone],
        ["drink_martini", blue, jade, lichen],
    ],
    foam: [
        ["beer", yolk, cedar, paper],
        ["pale_ale", honey, cedar, bone],
        ["india_pale_ale", ginger, hazel, gold],
        ["european_pilsner", gold, cedar, bone],
        ["stout", bark, night, cream],
        ["hb_beer", cedar, wood, wheat],
        ["cola", cocoa, bark, wheat],
        ["zero_cola", wood, night, cream],
        ["cola_meth", bark, night, lilac],
        ["colamdew", mint, jade, lichen],
        ["lemonlime", lichen, moss, paper],
        ["orangesoda", ginger, rust, gold],
        ["creamsoda", honey, ginger, bone],
        ["rootbeer", hazel, bark, paper],
        ["purple_drink", grape, plum, lilac],
        ["crispycran", berry, wine, pink],
        ["pine_soda", jade, leaf, mint],
        ["spezi", cedar, cocoa, amber],
        ["energy_drink", mint, leaf, gold],
        ["energy_drink_atomic", amber, rust, mint],
        ["suicidesoda", grape, wine, amber],
    ],
    thick: [
        ["nyquil", jade, herb, blue],
        ["dayquil", amber, rust, gold],
        ["pepto", pink, rose, paper],
        ["poppysyrup", plum, wine, lilac],
        ["mugwort_oil", olive, leaf, lichen],
        ["cattail_jelly", moss, olive, cream],
        ["protein_drink", wheat, hazel, paper],
        ["cooking_oil", gold, olive, paper],
        ["coffee_syrup", cocoa, wood, cream],
        ["syrup", rust, hazel, gold],
        ["molasses", wood, bark, cedar],
        ["milk", cold, teal, paper],
        ["milk_UHT", paper, silver, cold],
        ["milk_reconstituted", silver, slate, cold],
        ["almond_milk", paper, wheat, bone],
        ["soy_milk", cream, moss, paper],
        ["buttermilk", bone, wheat, cold],
        ["choc_drink", cedar, wood, wheat],
        ["eggnog", cream, amber, bone],
        ["hot_chocolate", hazel, bark, wheat],
        ["milkshake", pink, rose, cold],
        ["protein_shake", wheat, cedar, cream],
        ["sizzurp", grape, wine, pink],
        ["horchata", cream, cedar, bone],
        ["sikhye", wheat, moss, paper],
        ["con_milk", bone, honey, paper],
        ["milk_evap", cream, cedar, paper],
        ["can_coconut", cold, silver, bone],
        ["jam_fruit", berry, wine, pink],
        ["honey_bottled", yolk, ginger, bone],
        ["ghee", gold, honey, paper],
        ["horseradish", paper, olive, cream],
        ["mayonnaise", bone, wheat, paper],
        ["peanutbutter", cedar, hazel, gold],
        ["sauce_red", red, wine, amber],
        ["sauce_pesto", olive, herb, moss],
        ["ketchup", rose, wine, red],
        ["mustard", yolk, cedar, gold],
    ],
    soup: [
        ["kompot", rose, wine, pink, gold],
        ["salsa", red, berry, amber, moss],
    ],
}))
    for (const [ids, c, s, h, bits] of groups) substance(ids, c, s, h, form, bits);

function spill(name, c, s, h, form, bits) {
    // Low irregular margins, with purposefully separated drops. No cast item shadow.
    const thick = form === "thick" || form === "ice",
        foam = form === "foam",
        soup = form === "soup";
    const n = [...name].reduce((v, x) => (v * 31 + x.charCodeAt(0)) >>> 0, 0);
    const d = (n % 3) - 1,
        e = ((n >>> 3) % 3) - 1;
    const body = thick
        ? [
              [15, 17, 7, 4],
              [11, 14, 4, 2],
              [20 + d, 18, 4, 3],
              [12, 21, 3, 1],
          ]
        : [
              [15, 17, 8, 4],
              [9 + d, 19, 5, 2],
              [21, 15, 5, 3],
              [13 + e, 13, 4, 2],
              [17, 21, 4, 1],
          ];
    for (const [x, y, a, b] of body) oval(x, y, a + 1, b + 1, ink + "a8");
    for (const [x, y, a, b] of body) oval(x, y, a, b, s);
    for (const [x, y, a, b] of body) oval(x, y - 1, a - 1, b, c + (thick || soup ? "f2" : "ce"));
    oval(6 - d, 13 + e, 1, 1, c);
    dash(5 - d, 12 + e, 2, h);
    oval(24 + d, 21, 1, 1, s);
    dash(23 + d, 20, 2, c);
    // Clear, flat reflections on liquids. Leave broken highlights for foam
    // and solid ingredients so a spill does not read like a gravel pile.
    if (!thick && !soup) {
        dash(10 + d, 14, 8, h);
        dash(17 + d, 13, 4, h);
        dash(20, 17 + e, 3, h);
        dash(8, 20, 6, s);
    } else {
        dash(17, 18 + e, 4, h);
        dash(8, 19, 4, s);
    }
    if (foam) {
        for (const [x, y] of [
            [9, 17],
            [12, 15],
            [13, 11],
            [16, 12],
            [21, 14],
            [18 + d, 20],
        ]) {
            oval(x, y, 1, 1, h);
            dot(x, y - 1, paper);
            dot(x + 1, y + 1, c);
        }
    }
    if (thick) {
        dash(12, 19, 6, s);
        dash(15 + d, 15, 6, h);
        dot(10, 14, bone);
        dash(15, 10, 3, c);
    }
    if (soup || form === "ice") {
        for (const [x, y] of [
            [12, 16],
            [19, 13],
            [16, 18],
            [22, 16],
            [10, 19],
        ]) {
            r(x, y, 3, 2, s);
            r(x, y - 1, 2, 2, bits);
            dot(x, y - 1, h);
        }
    }
    if (form === "ice") {
        oval(14 + d, 13, 5, 3, c);
        dash(11 + d, 11, 6, h);
        dash(15 + d, 14, 3, bits);
        dot(13, 12, bits);
    }
    if (form === "serum") {
        flecks(bits, [
            [11, 17, 2],
            [15, 14],
            [20, 16, 2],
            [16, 19],
            [21, 12],
            [10, 14],
        ]);
        dash(8, 17, 2, h);
    }
}

// Medication forms
variations(
    [
        ["adderall", amber, bone, "capsule"],
        ["caffeine", cold, slate, "score"],
        ["iodine", gold, rust, "round"],
        ["prussian_blue", sky, deep, "round"],
        ["antiparasitic", moss, leaf, "score"],
        ["pur_tablets", blue, slate, "ring"],
        ["melatonin_tablet", lilac, paper, "round"],
        ["xanax", teal, deep, "score"],
        ["poppy_pain", pink, cream, "capsule"],
        ["poppy_sleep", grape, cold, "capsule"],
    ],
    (color, band, shape) => {
        // The small foil lip and pressed sockets separate a drug strip from candy.
        poly(ink, 9, 5, 25, 8, 22, 26, 5, 23);
        poly(metal, 10, 6, 24, 9, 21, 25, 6, 22);
        poly(silver, 10, 6, 23, 9, 20, 23, 6, 21);
        line(10, 6, 23, 9, cold);
        for (let y of [10, 18])
            for (let x of [12, 19]) {
                const a = x - (y === 18 ? 2 : 0),
                    b = y + (x === 19 ? 2 : 0);
                if (shape === "capsule") {
                    rod(a - 2, b, a, b - 2, color);
                    r(a - 2, b, 2, 2, band);
                    dash(a, b - 2, 2, bone);
                } else {
                    ring(a, b, 2, 2, color);
                    if (shape === "score") line(a - 1, b + 1, a + 1, b - 1, band);
                    if (shape === "ring") oval(a, b, 1, 1, band);
                    if (shape === "round") dash(a - 1, b + 1, 3, band);
                    dash(a - 1, b - 1, 2, cold);
                }
            }
    },
);
variations(
    [
        ["adrenaline_injector", red, amber],
        ["morphine", slate, blue],
        ["vaccine_shot", plum, pink],
        ["iv_purifier", jade, lichen],
        ["purifier_smart_shot", mint, cold],
    ],
    (cap, serum) => {
        line(5, 26, 13, 18, silver);
        line(4, 26, 6, 24, cold);
        rod(12, 16, 19, 9, silver, 4);
        rod(18, 9, 23, 4, slate);
        line(11, 17, 17, 11, serum, 3);
        line(11, 17, 17, 11, cold);
        for (let i = 0; i < 3; i++) line(13 + i * 2, 17 - i * 2, 14 + i * 2, 18 - i * 2, slate);
        rod(16, 7, 23, 14, cap, 1);
        rod(21, 3, 25, 7, cap, 2);
    },
);
variations(
    [
        ["quikclot", red],
        ["bfipowder", teal],
    ],
    (lineColor) => {
        panel(7, 6, 17, 20, paper, bone, silver);
        for (let x = 9; x < 23; x += 2) {
            dash(x, 8, 1, slate);
            dash(x, 23, 1, slate);
        }
        r(8, 10, 15, 2, lineColor);
        cross(12, 13);
        dash(10, 21, 11, lineColor);
    },
);
variations(
    [
        ["saline", teal, silver],
        ["disinfectant_makeshift", honey, wood],
    ],
    (cap, c) => {
        panel(8, 7, 16, 15, c, cold, slate);
        tile(13, 21, 6, 6, cap);
        r(11, 9, 10, 4, deep);
        dash(12, 10, 8, cap);
        r(10, 15, 11, 4, bone);
        dash(12, 17, 5, slate);
    },
);
item("eyedrops", () => {
    panel(10, 11, 11, 15, teal, cold, metal);
    tile(12, 8, 7, 5, slate);
    poly(ink, 12, 9, 14, 3, 17, 3, 19, 9);
    r(14, 4, 3, 5, cold);
    dash(12, 10, 7, blue);
    r(11, 16, 9, 5, bone);
    r(14, 17, 3, 3, teal);
});
item("contacts", () => {
    for (let x of [7, 16]) {
        panel(x, 10, 10, 13, silver, cold, slate);
        ring(x + 4, 16, 3, 3, teal);
        oval(x + 4, 16, 2, 2, metal);
        dash(x + 3, 15, 3, blue);
    }
});
variations(
    [
        ["ghb", silver, metal],
        ["nyquil", leaf, teal],
        ["dayquil", rust, amber],
        ["pepto", rose, pink],
        ["poppysyrup", plum, lilac],
        ["fungicide", grape, pink],
        ["mugwort_oil thyme_oil", olive, lichen],
    ],
    (c, h) => {
        tile(10, 6, 11, 6, silver);
        for (let x = 11; x < 21; x += 2) r(x, 7, 1, 4, cold);
        ring(15, 13, 6, 3, c);
        panel(8, 13, 15, 13, c, h, bark);
        r(10, 15, 11, 6, paper);
        dash(11, 16, 8, c);
        dash(13, 18, 5, c);
        r(10, 12, 2, 4, h);
    },
);
variations(
    [
        ["coke", cold, slate],
        ["meth", blue, sky],
        ["crack", cream, mushroom],
        ["heroin", wheat, bark],
    ],
    (c, s) => {
        panel(7, 7, 17, 18, metal, silver, slate);
        dash(8, 9, 15, red);
        dash(10, 11, 9, cold);
        for (const [x, y] of [
            [11, 19],
            [16, 16],
            [20, 20],
            [14, 21],
        ]) {
            poly(s, x - 3, y + 1, x - 1, y - 3, x + 2, y - 2, x + 3, y + 2, x - 1, y + 3);
            poly(c, x - 3, y + 1, x - 1, y - 3, x + 2, y - 2, x + 1, y + 1);
        }
    },
);
item("lsd", () => {
    panel(6, 9, 20, 16, cold, bone, silver);
    for (let i = 0; i < 3; i++)
        for (let j = 0; j < 2; j++) {
            r(8 + i * 5, 11 + j * 6, 4, 5, [plum, teal, red][(i + j) % 3]);
            r(9 + i * 5, 12 + j * 6, 2, 2, gold);
        }
});
item("nic_gum", () => {
    panel(5, 11, 22, 12, teal, cold, metal);
    r(9, 13, 14, 7, paper);
    cross(12, 13);
});
variations(
    [
        ["chaw", honey, bark],
        ["cattail_jelly", moss, leaf],
    ],
    (c, s) => {
        ring(15, 19, 10, 5, s);
        ring(15, 15, 10, 5, c);
        oval(15, 15, 8, 4, s);
        dash(10, 14, 11, paper);
        dash(13, 16, 6, c);
        dash(7, 20, 9, honey);
    },
);
variations(
    [
        ["cigar", cedar, honey, 5],
        ["joint handrolled_cig", silver, paper, 3],
        ["blunt", wood, cedar, 4],
    ],
    (base, c, w) => {
        rod(5, 20, 21, 7, base, w);
        line(6, 20, 21, 8, c);
        line(18, 10, 18 + w - 1, 10 + w - 1, w === 5 ? red : wood, 2);
        if (w === 5) line(15, 12, 19, 16, gold, 2);
    },
);
variations(
    [
        ["tobacco", cedar, honey, bark],
        ["weed", pine, lichen, leaf],
        ["tea_raw", leaf, moss, herb],
    ],
    (c, h, s) => {
        for (const [x, y] of [
            [9, 17],
            [11, 13],
            [18, 12],
            [22, 17],
            [16, 19],
            [9, 22],
            [20, 22],
        ]) {
            poly(ink, x - 4, y, x, y - 4, x + 4, y - 2, x + 2, y + 3, x - 2, y + 3);
            poly(s, x - 3, y, x, y - 3, x + 4, y - 2, x + 1, y + 2, x - 1, y + 2);
            line(x - 2, y, x + 2, y - 1, c, 2);
            dash(x, y - 2, 2, h);
        }
    },
);

item("panacea", () => {
    ring(15, 16, 8, 5, wine);
    oval(14, 15, 7, 4, berry);
    oval(13, 14, 5, 3, rose);
    dash(10, 13, 5, pink);
    dash(11, 12, 3, cold);
    dash(18, 18, 3, grape);
});
// Both forms of a strain share a material accent. Syringe and flask silhouettes
// remain distinct so an injectable never looks like a drink.
for (const [suffix, cap, fluid] of [
    ["", metal, teal],
    ["_alpha", honey, blue],
    ["_beast", bark, red],
    ["_bird", cream, sky],
    ["_cattle", slate, honey],
    ["_cephalopod", lilac, grape],
    ["_chimera", rust, mint],
    ["_elfa", pine, lichen],
    ["_feline", wine, amber],
    ["_fish", jade, blue],
    ["_insect", leaf, amber],
    ["_lizard", amber, moss],
    ["_serpent", slate, mint],
    ["_lupine", leaf, silver],
    ["_medical", cold, pink],
    ["_plant", mint, pine],
    ["_rabbit", pink, silver],
    ["_raptor", yolk, rust],
    ["_rat", pink, hazel],
    ["_slime", teal, mint],
    ["_spider", night, grape],
    ["_troglobite", metal, lilac],
    ["_ursine", hazel, honey],
    ["_mouse", silver, pink],
]) {
    substance("iv_mutagen" + suffix, fluid, metal, blue, "serum", cap);
    substance("mutagen" + suffix, fluid, slate, cold, "serum", cap);
    item("iv_mutagen" + suffix, () => {
        line(4, 26, 12, 18, cold);
        rod(10, 16, 20, 6, slate, 5);
        line(11, 17, 18, 10, fluid, 3);
        line(12, 15, 17, 10, cold);
        rod(17, 5, 24, 12, cap, 2);
        r(22, 5, 4, 4, silver);
        rod(22, 2, 27, 7, metal, 1);
        dash(13, 18, 3, cap);
    });
    item("mutagen" + suffix, () => {
        tile(11, 4, 9, 9, slate);
        r(12, 5, 7, 4, cap);
        poly(ink, 11, 11, 20, 11, 25, 19, 23, 25, 8, 25, 6, 19);
        poly(metal, 12, 12, 19, 12, 24, 19, 22, 24, 9, 24, 7, 19);
        poly(fluid, 10, 15, 21, 15, 24, 19, 22, 24, 9, 24, 7, 19);
        line(10, 18, 12, 13, cold, 2);
        r(18, 18, 3, 3, cap);
        dash(14, 22, 6, slate);
    });
}
item("purifier", () => {
    panel(9, 8, 13, 17, blue, cold, metal);
    tile(10, 5, 11, 6, silver);
    dash(11, 6, 9, cold);
    r(10, 14, 11, 7, paper);
    cross(12, 14);
    dash(11, 23, 8, sky);
});

// Drinks and dairy. These are direct food IDs. Outer container layers still use the
// existing generic item when the renderer displays a bottle, can or wrapper instead.
variations(
    [
        ["sports_drink", sky, blue, amber],
        ["protein_drink", metal, cream, yolk],
        ["water_mineral", teal, cold, blue],
        ["juice", ginger, gold, leaf],
        ["cranberry_juice", wine, rose, red],
        ["lemonade", yolk, bone, pine],
        ["rehydration_drink", jade, blue, lichen],
        ["sweet_water", blue, bone, teal],
    ],
    (c, s, cap) => {
        tile(12, 4, 8, 8, slate);
        r(13, 5, 6, 3, cap);
        dash(13, 5, 5, bone);
        poly(ink, 12, 9, 20, 9, 24, 13, 23, 24, 20, 26, 11, 26, 8, 24, 8, 13);
        poly(c, 12, 10, 20, 10, 23, 13, 22, 24, 20, 25, 11, 25, 9, 24, 9, 13);
        r(9, 14, 14, 6, s);
        r(11, 12, 2, 10, cold);
        poly(cap, 12, 20, 17, 14, 21, 14, 16, 20);
        dash(11, 23, 10, s);
    },
);
variations(
    [
        ["beer", yolk, bark, silver],
        ["pale_ale belgian_ale", moss, cream, leaf],
        ["india_pale_ale", ginger, mint, leaf],
        ["european_pilsner", honey, bone, pine],
        ["stout imperial_stout", dark, cream, cedar],
        ["cola", berry, bone, wine],
        ["zero_cola", dark, red, slate],
        ["cola_meth", wine, lilac, plum],
        ["colamdew", jade, gold, leaf],
        ["lemonlime", pine, lichen, gold],
        ["orangesoda", ginger, bone, amber],
        ["creamsoda", honey, paper, rose],
        ["rootbeer", bark, cream, wood],
        ["purple_drink", plum, lilac, wine],
        ["crispycran", wine, red, blue],
        ["pine_soda", leaf, mint, dark],
        ["spezi", dark, amber, red],
        ["energy_drink", dark, mint, leaf, "bolt"],
        ["energy_drink_atomic", slate, amber, wine, "bolt"],
        ["V8", rose, paper, leaf, "leaf"],
        ["suicidesoda", grape, gold, sky],
    ],
    (c, h, b, mark) => {
        const x = mark === "bolt" ? 10 : 9,
            w = 32 - 2 * x,
            y = mark === "bolt" ? 4 : 7;
        panel(x, y, w, 26 - y, c, silver, b);
        ring(15, y, w / 2 - 1, 2, silver);
        dash(13, y, 6, metal);
        r(x + 2, y + 2, 1, 20 - y, cold);
        dash(x + 1, 23, w - 2, silver);
        if (mark === "bolt") poly(h, 16, 9, 20, 9, 16, 14, 20, 14, 12, 22, 15, 16, 12, 16);
        else if (mark === "leaf") {
            oval(16, 16, 4, 4, h);
            dash(14, 14, 5, b);
            r(15, 14, 2, 5, b);
        } else {
            line(11, 18, 18, 12, h, 2);
            dash(15, 19, 4, h);
        }
    },
);
variations(
    [
        [
            "whiskey single_malt_whiskey single_pot_whiskey canadian_whiskey cheap_whiskey",
            wood,
            gold,
            wine,
            1,
        ],
        ["rum", bark, cream, amber, 1],
        ["brandy", rust, honey, dark, 1],
        ["gin", jade, blue, cold, 0],
        ["vodka", slate, cold, sky, 0],
        ["tequila", olive, bone, leaf, 1],
        ["triple_sec", ginger, cold, amber, 0],
        ["wine_noir wine_cabernet", wine, paper, bark, 0],
        ["wine_marsala wine_vermouth wine_barley", rust, cream, dark, 0],
        ["wine_chardonnay wine_riesling", leaf, cream, honey, 0],
        ["sherry bristol_sherry madeira", cocoa, honey, rose, 0],
        ["fruit_wine", berry, lichen, leaf, 0],
        ["pine_wine dandelion_wine burdock_wine", pine, gold, jade, 0],
        ["mead", honey, paper, rust, 0],
        ["hb_beer", wood, lichen, moss, 0],
        ["sake", silver, paper, rose, 0],
        ["vinegar", metal, lichen, red, 0],
        ["soysauce", bark, paper, red, 1],
        ["cooking_oil cooking_oil2", yolk, cream, olive, 1],
        ["coffee_syrup", cocoa, cream, teal, 0],
        ["syrup beet_syrup", rust, bone, honey, 1],
        ["molasses", cocoa, bone, wine, 1],
        ["maple_sap", amber, honey, red, 1],
    ],
    (c, h, cap, wide) => {
        const x = wide ? 8 : 10;
        tile(13, 3, 6, 10, c);
        r(14, 4, 4, 3, cap);
        dash(14, 4, 4, h);
        poly(ink, 13, 9, 19, 9, 32 - x, 13, 32 - x, 25, 30 - x, 27, x + 2, 27, x, 25, x, 13);
        poly(c, 14, 10, 18, 10, 31 - x, 13, 31 - x, 25, x + 1, 25, x + 1, 13);
        r(x + 1, 14, 30 - 2 * x, 7, h);
        dash(x + 3, 15, 25 - 2 * x, cap);
        dash(14, 18, 5, c);
        r(x + 2, 12, 1, 11, cold);
        dash(x + 2, 24, 26 - 2 * x, metal);
    },
);
variations(
    [
        ["bum_wine", wine, rose],
        ["moonshine", slate, cold],
        ["apple_cider", cedar, amber],
    ],
    (c, h) => {
        panel(6, 12, 19, 14, c, h, bark);
        tile(7, 6, 8, 8, c);
        tile(16, 7, 8, 7, h);
        r(18, 9, 4, 3, deep);
        dash(8, 7, 6, cold);
        r(10, 15, 11, 6, paper);
        dash(11, 16, 9, c);
        dash(13, 18, 5, h);
    },
);
variations(
    [
        ["milk milk_raw", sky, cold],
        ["milk_UHT", berry, paper],
        ["milk_reconstituted", teal, bone],
        ["almond_milk", honey, bone],
        ["soy_milk", moss, paper],
        ["buttermilk", yolk, cream],
        ["oj", ginger, bone],
        ["choc_drink", wood, cream],
        ["eggnog eggnog_spiked", gold, red],
    ],
    (c, h) => {
        panel(8, 10, 16, 16, h, cold, silver);
        poly(ink, 8, 10, 11, 4, 21, 4, 24, 10);
        poly(c, 9, 10, 12, 5, 21, 5, 23, 10);
        dash(12, 5, 9, h);
        r(20, 11, 3, 13, c);
        r(9, 13, 11, 8, c);
        poly(h, 14, 14, 17, 18, 15, 20, 12, 20, 11, 18);
        dash(10, 23, 9, c);
    },
);
variations(
    [
        ["coffee coffee_sweetened", slate, bark],
        ["atomic_coffee atomic_coffee_sweetened", teal, cocoa],
        ["milk_coffee milk_coffee_sweetened", metal, wheat],
        ["milk_atomic_coffee milk_atomic_coffee_sweetened", teal, honey],
        ["coffee_substitute coffee_substitute_sweetened chicory_coffee", cedar, cocoa],
        ["hot_chocolate mex_chocolate", berry, cocoa],
        ["tea tea_sweetened", jade, cedar],
        ["milk_tea milk_tea_sweetened chai_tea", olive, wheat],
        ["irish_coffee irish_coffee_atomic", pine, wood],
        [
            "herbal_tea chamomile_tea bee_balm_tea dandelion_tea dandelionburdock_tea pine_tea spurge_tea tea_bark lotus_tea coca_tea",
            pine,
            olive,
        ],
    ],
    (c, brew) => {
        ring(21, 17, 6, 5, silver);
        oval(21, 17, 4, 3, deep);
        panel(6, 10, 16, 15, c, paper, metal);
        ring(13, 10, 7, 3, cold);
        oval(13, 10, 6, 2, brew);
        dash(10, 10, 3, honey);
        r(9, 15, 2, 6, silver);
    },
);
variations(
    [
        ["milkshake milkshake_fastfood milkshake_deluxe", pink, paper],
        ["protein_shake protein_shake_fortified", teal, wheat],
        ["sizzurp", plum, lilac],
        ["horchata", wheat, bone],
        ["sikhye", moss, cream],
    ],
    (c, h) => {
        poly(ink, 6, 9, 25, 9, 22, 26, 9, 26);
        poly(c, 7, 10, 24, 10, 21, 25, 10, 25);
        ring(15, 9, 10, 3, cold);
        oval(15, 9, 8, 2, h);
        rod(17, 8, 21, 3, red, 1);
        r(11, 14, 9, 5, h);
        dash(11, 22, 9, silver);
    },
);
variations(
    [
        ["drink_rumcola drink_kalimotxo mixed_alcohol_strong", wine, honey],
        ["drink_screwdriver drink_beeknees drink_wsour", amber, lichen],
        ["drink_hobo long_island", cedar, gold],
        ["drink_boozeberry drink_strawberry_surprise", berry, mint],
        ["drink_wild_apple mixed_alcohol_weak", olive, amber],
        ["drink_martini", silver, olive],
    ],
    (c, h) => {
        ring(15, 25, 6, 1, slate);
        tile(13, 15, 5, 10, sky);
        poly(ink, 3, 7, 28, 7, 17, 19, 13, 19);
        poly(silver, 5, 8, 26, 8, 16, 18, 14, 18);
        poly(c, 7, 9, 24, 9, 16, 16, 14, 16);
        ring(22, 8, 4, 4, h);
        dash(10, 10, 5, cold);
        dash(14, 24, 5, blue);
    },
);

// Grocery tins. A pictogram on the label shows the general food family.
variations(
    [
        ["can_beans", cream, rust, amber, "beans"],
        ["pork_beans", red, cocoa, gold, "beans"],
        ["chili", rose, wine, bone, "beans"],
        ["ravioli", pine, rust, cream, "pasta"],
        ["can_tomato", red, wine, berry, "tomato"],
        ["can_corn", moss, pine, gold, "corn"],
        ["con_milk", blue, sky, bone, "drop"],
        ["milk_evap", berry, wine, cream, "drop"],
        ["can_coconut", herb, slate, paper, "drop"],
        ["can_tuna", sky, slate, paper, "fish"],
        ["can_salmon", pink, rose, wine, "fish"],
        ["can_sardine", teal, slate, metal, "fish"],
        ["can_herring", lilac, plum, paper, "fish"],
        ["can_clams", slate, deep, cream, "shell"],
        ["can_chowder", lichen, olive, slate, "shell"],
        ["can_chicken", gold, ginger, rust, "bird"],
        ["can_pineapple", leaf, pine, yolk, "ring"],
        ["can_peach", amber, rust, paper, "fruit"],
        ["dogfood", ginger, rust, bone, "pet"],
        ["catfood", grape, plum, pink, "pet"],
        ["can_cheese", amber, ginger, bone, "wedge"],
        ["potted_meat", plum, wine, pink, "meat"],
        ["can_spam", slate, deep, pink, "meat"],
    ],
    (c, s, f, m) => {
        const wide = ["fish", "meat"].includes(m),
            x = wide ? 7 : 9,
            y = wide ? 12 : 8,
            w = 32 - 2 * x;
        tile(x, y, w, 24 - y, s);
        r(x + 1, y + 2, w - 5, 20 - y, c);
        dash(x + 1, 22, w - 2, silver);
        dash(x + 2, y + 3, w - 6, cream);
        ring(15, y, wide ? 8 : 6, 2, silver);
        oval(15, y, wide ? 6 : 4, 1, slate);
        dash(14, y, 4, cold);
        if (m === "fish") {
            oval(14, 18, 3, 2, f);
            dot(12, 18, s);
            poly(f, 17, 18, 20, 16, 20, 21);
        }
        if (m === "pet") {
            oval(15, 18, 2, 1, f);
            for (let j = 0; j < 3; j++) r(11 + 3 * j, 14 - (j % 2), 2, 2, f);
        }
        if (m === "beans") {
            for (const [x, y] of [
                [12, 14],
                [16, 16],
                [12, 18],
            ]) {
                dash(x, y, 3, s);
                dash(x + 1, y + 1, 2, f);
            }
        }
        if (m === "meat") {
            r(11, 16, 8, 4, f);
            dash(12, 16, 5, cream);
            r(17, 17, 2, 3, rose);
        }
        if (m === "tomato" || m === "fruit") {
            oval(15, 17, 3, 3, f);
            dash(13, 14, 5, leaf);
            dot(14, 16, cream);
        }
        if (m === "drop") {
            poly(f, 15, 13, 18, 18, 12, 18);
            oval(15, 18, 3, 2, f);
            dot(13, 18, cold);
        }
        if (m === "pasta" || m === "wedge") {
            poly(f, 12, 17, 18, 14, 18, 20, 12, 20);
            dot(16, 16, c);
        }
        if (m === "shell" || m === "ring") {
            oval(15, 17, 3, 3, f);
            oval(15, 17, 1, 1, c);
        }
        if (m === "bird") {
            oval(14, 17, 2, 2, f);
            line(15, 17, 18, 14, bone, 2);
        }
        if (m === "corn") {
            oval(15, 17, 2, 3, f);
            trail(leaf, 12, 16, 14, 20, 18, 17);
        }
    },
);

// Square jam jars, preserve brines and sliced fruit.
variations(
    [
        ["meat_pickled", wheat, rose, wine, pink],
        ["fish_pickled", silver, slate, deep, teal],
        ["veggy_pickled", teal, pine, leaf, lichen],
        ["meat_canned", silver, rust, cocoa, honey],
        ["veggy_canned", silver, moss, pine, amber],
        ["fish_canned", slate, teal, metal, bone],
        ["apple_canned", red, cream, honey, paper],
        ["offal_canned canned_liver", silver, cocoa, wine, rose],
        ["offal_pickled", honey, plum, wine, pink],
        ["pickled_egg", blue, cream, wheat, paper],
        ["kimchi kimchi_raw", berry, ginger, rust, lichen],
        ["sauerkraut sauerkraut_onions", moss, lichen, olive, paper],
        ["jam_fruit", berry, berry, wine, pink],
        ["honey_bottled", gold, yolk, ginger, bone, true],
        ["honey_glassed", honey, gold, amber, cream],
        ["royal_jelly", yolk, cream, honey, paper, true],
        ["ghee", jade, cream, amber, yolk],
        ["kompot", moss, rust, wine, red],
        ["horseradish", pine, bone, wheat, silver, true],
        ["mayonnaise", sky, paper, cream, amber, true],
        ["peanutbutter peanutbutter_imitation", red, cedar, hazel, honey, true],
        ["sauce_red", moss, rose, rust, amber, true],
        ["salsa", rust, berry, wine, lichen],
        ["sauce_pesto", gold, olive, leaf, lichen],
        ["gochujang", rose, wine, bark, rust, true],
        ["marloss_gel", blue, grape, plum, mint],
        ["nectar", teal, honey, hazel, gold],
        ["jellied_insects_petfood", slate, hazel, bark, amber],
    ],
    (lid, c, s, f, tag) => {
        tile(8, 10, 16, 13, s);
        panel(9, 7, 14, 4, lid, bone, lid);
        r(10, 11, 11, 11, c);
        dash(9, 22, 13, silver);
        if (tag) {
            r(10, 14, 11, 6, bone);
            r(17, 14, 4, 6, wheat);
            oval(15, 16, 3, 2, lid);
            dash(14, 15, 3, f);
        } else
            for (const [x, y] of [
                [11, 13],
                [16, 13],
                [13, 17],
                [18, 18],
            ]) {
                line(x, y + 1, x + 2, y, f, 2);
                dash(x + 1, y + 3, 2, s);
            }
        r(9, 11, 1, 9, teal);
        r(10, 12, 1, 4, cold);
        r(22, 12, 1, 8, slate);
    },
);
variations(
    [
        ["ketchup", rose, wine],
        ["mustard", yolk, ginger],
    ],
    (c, s) => {
        panel(10, 11, 11, 13, c, cream, s);
        panel(11, 8, 9, 4, s, c, c);
        tile(14, 4, 3, 5, c);
        oval(15, 17, 3, 3, bone);
        dash(14, 17, 3, s);
    },
);
// Spices with perforated tops, a slim glass base and no fake text.
variations(
    [
        ["salt", paper, silver, slate],
        ["pepper", dark, metal, wood],
        ["seasoning_italian", olive, herb, leaf],
        ["seasoning_salt", honey, ginger, rose],
        ["chilly-p", rose, wine, berry],
        ["cinnamon", cedar, wood, hazel],
        ["curry_powder", yolk, rust, amber],
        ["mustard_powder", gold, honey, moss],
        ["sprinkles", lilac, grape, pink],
    ],
    (c, s, lid) => {
        panel(11, 12, 10, 12, c, blue, s);
        r(12, 13, 7, 1, cold);
        dash(12, 22, 8, silver);
        flecks(s, [
            [14, 16],
            [17, 18],
            [15, 19],
            [16, 15],
        ]);
        panel(10, 9, 12, 5, lid, silver, lid);
        flecks(ink, [
            [12, 11],
            [15, 11],
            [18, 11],
        ]);
    },
);
// Gusset bags, resealable pouches, half-litre paper sacks.
variations(
    [
        ["sugar", paper, teal, slate],
        ["flour", wheat, paper, rust],
        ["cornmeal", gold, cream, leaf],
        ["coffee_raw coffee_raw_kentucky", hazel, cream, cocoa],
        ["powder_eggs", cream, yolk, ginger],
        ["milk_powder", cold, blue, sky],
        ["protein_powder", slate, silver, rose],
        ["lemonade_powder", gold, leaf, bone],
        ["dry_rice", cream, wheat, berry],
        ["oatmeal", honey, cocoa, paper],
        ["granola", moss, honey, hazel],
        ["birdfood", pine, moss, gold],
        ["dry_beans", rose, cream, wine],
        ["dry_lentils", olive, lichen, herb],
        ["dry_fruit", plum, pink, amber],
        ["dry_veggy", pine, lichen, rust],
        ["dry_tofu", paper, moss, olive],
        ["dry_meat", rust, red, bark],
        ["dry_mushroom", wheat, hazel, paper],
        ["dry_meat_tainted", wine, plum, lichen],
        ["dry_veggy_tainted", herb, olive, plum],
        ["starch", paper, slate, teal],
        ["meal_bone", dark, silver, paper],
        ["meal_bone_tainted", plum, lichen, moss],
        ["meal_chitin_piece", wood, amber, rust],
        ["yeast", red, paper, cedar, 3],
        ["chem_peptone_broth", slate, wheat, paper, 2],
        ["chem_agar", slate, cold, teal, 2],
    ],
    (c, h, s, d = 0) => {
        panel(8 + d, 10 + d, 16 - d * 2, 14 - d, c, h, c);
        tile(9 + d, 7 + d, 14 - d * 2, 5, h);
        r(10 + d, 10 + d, 12 - d * 2, 1, c);
        r(20 - d, 12 + d, 3, 10 - d, wood + "52");
        dash(11 + d, 21, 9 - d * 2, h);
        oval(15, 16 + d, (4 - d / 2) | 0, (3 - d / 2) | 0, h);
        line(14, 17 + d, 16, 15 + d, s, 2);
        dot(14, 15 + d, s);
        dot(17, 18 + d, s);
    },
);
// Seeds and loose dry foods
variations(
    [
        ["fried_seeds", hazel, cream],
        ["pine_nuts", wheat, bone],
        ["coffee_bean", olive, lichen],
        ["roasted_coffee_bean", bark, wheat],
        ["choco_coffee_beans", cocoa, cedar],
        ["kernels", amber, cream],
        ["soybean", gold, paper],
        ["raw_beans", rust, pink],
        ["raw_lentils", cedar, moss],
        ["cacao_nibs", wood, hazel],
        ["datura_seed", slate, blue],
        ["marloss_seed seed_mycus_fruit", grape, mint],
        ["peanut", cedar, cream],
        ["pistachio", olive, moss],
        ["pistachio_roasted", moss, cream],
        ["almond", rust, wheat],
        ["almond_roasted", hazel, honey],
        ["cashews", cream, paper],
        ["beech_nuts", rust, gold],
    ],
    (c, h) => {
        for (const [x, y] of [
            [12, 13],
            [18, 12],
            [8, 18],
            [15, 17],
            [22, 16],
            [12, 22],
            [20, 21],
        ]) {
            ring(x, y, 2, 1, c);
            trail(h, x - 1, y + 1, x, y, x + 1, y);
        }
    },
);
item("honeycomb", () => {
    for (const [x, y] of [
        [12, 11],
        [19, 11],
        [9, 17],
        [16, 17],
        [23, 17],
        [13, 22],
        [20, 22],
    ]) {
        ring(x, y, 3, 3, yolk);
        oval(x, y, 2, 2, ginger);
        dash(x - 1, y + 1, 2, amber);
        dash(x - 1, y - 2, 3, bone);
    }
});
item("seed_hops", () => {
    rod(8, 20, 22, 11, cedar, 4);
    for (const [x, y] of [
        [10, 20],
        [14, 17],
        [20, 13],
    ]) {
        trail(ink, x, y + 1, x + 3, y + 5, x + 2, y + 7);
        trail(wheat, x, y, x + 2, y + 4, x + 1, y + 6);
        dash(x, y, 2, gold);
    }
    rod(19, 14, 20, 8, pine);
    line(20, 10, 16, 8, moss, 2);
    line(21, 10, 24, 7, mint, 2);
});
item("cattlefodder", () => {
    for (let j = 0; j < 7; j++) {
        let x = 5 + j * 2;
        rod(x, 21 - (j % 2), x + 7, 9 - (j % 3), olive);
        line(x, 21, x + 7, 9, [lichen, moss, wheat][j % 3]);
    }
    rod(9, 12, 20, 19, honey);
    line(10, 12, 20, 18, bone);
});

// Recognizable food profiles. Cheese and crust edges stay above the stack marker.
variations(
    [
        ["pizza_meat", berry, rose],
        ["pizza_veggy", pine, leaf],
        ["pizza_cheese", amber, cream],
        ["pizza_supreme", berry, pine],
    ],
    (a, b) => {
        poly(ink, 4, 12, 17, 5, 23, 8, 26, 14, 8, 26);
        poly(rust, 6, 12, 17, 7, 23, 10, 24, 14, 9, 24);
        poly(gold, 7, 12, 16, 8, 23, 13, 9, 22);
        trail(bone, 8, 13, 9, 18, 10, 17, 10, 20);
        rod(6, 11, 15, 6, honey, 3);
        rod(16, 6, 23, 11, honey, 3);
        trail(cream, 7, 11, 15, 7, 18, 7, 22, 10);
        oval(12, 14, 2, 2, a);
        oval(18, 12, 2, 1, b);
        line(13, 18, 14, 17, b, 2);
    },
);
variations(
    [
        ["cheeseburger", bark, gold, moss],
        ["hamburger", hazel, red, olive],
        ["sloppyjoe", rust, cocoa, rose],
        ["fish_sandwich", cedar, bone, lichen],
        ["foodplace_food", plum, mint, amber],
    ],
    (meat, sauce, garnish) => {
        ring(15, 21, 8, 2, cedar);
        dash(9, 21, 13, honey);
        ring(15, 18, 9, 2, meat);
        dash(8, 18, 6, mushroom);
        line(7, 15, 23, 15, sauce, 2);
        poly(sauce, 13, 16, 20, 16, 17, 20);
        for (let j = 0; j < 6; j++) ring(8 + j * 3, 14 + (j % 2), 2, 1, garnish);
        ring(15, 12, 8, 4, honey);
        r(7, 12, 17, 2, amber);
        dash(7, 14, 17, cedar);
        flecks(bone, [
            [10, 10, 2],
            [13, 9],
            [16, 11, 2],
            [19, 9],
            [12, 12],
        ]);
    },
);
variations(
    [
        ["sandwich_deluxe", rose, moss, gold],
        ["sandwich_deluxe_nocheese", wine, leaf, red],
        ["sandwich_t", pink, rose, cream],
        ["sandwich_pbm", hazel, paper, honey],
        ["sandwich_pb", hazel, cedar, wheat],
        ["sandwich_pbj", hazel, plum, pink],
        ["sandwich_pbh", hazel, yolk, gold],
        ["sandwich_jam", berry, grape, pink],
        ["sandwich_cheese", yolk, gold, cream],
        ["sandwich_cheese_grilled", yolk, amber, honey, true],
        ["sandwich_fairy", pink, sky, paper],
        ["sandwich_honey", honey, amber, gold],
        ["sandwich_sauce", rose, red, rust],
        ["sandwich_veggy", moss, red, leaf],
        ["sandwich_okay", olive, teal, lichen],
    ],
    (a, b, c, grill) => {
        poly(ink, 5, 12, 23, 9, 26, 21, 12, 25, 5, 21);
        poly(honey, 6, 14, 23, 11, 24, 20, 12, 24, 6, 20);
        for (const [y, col] of [
            [18, a],
            [16, b],
            [14, c],
        ]) {
            line(6, y, 11, y + 2, col, 2);
            line(12, y + 2, 23, y - 1, col, 2);
        }
        poly(ink, 4, 12, 24, 7, 26, 14, 12, 18);
        poly(grill ? honey : cream, 6, 12, 23, 8, 24, 14, 12, 17);
        trail(grill ? cedar : paper, 7, 12, 22, 9, 21, 10);
        if (grill) for (let i = 0; i < 3; i++) line(11 + i * 4, 12 - i, 14 + i * 4, 15 - i, hazel);
    },
);
variations(
    [
        ["grahmcrackers", honey, hazel, cream, 1],
        ["hardtack", wheat, cedar, cream, 2],
        ["crackers", cream, honey, paper, 2],
        ["toastem", rose, wheat, pink, 3],
        ["toastem2", paper, honey, grape, 3],
        ["toastem3", cocoa, hazel, cream, 3],
        ["toasterpastryfrozen", silver, wheat, paper, 3],
        ["toasterpastry", cream, honey, red, 3],
        ["pemmican", hazel, bark, red, 4],
        ["brownie brownie_weed", cocoa, bark, wheat, 4],
        ["cornbread", yolk, cedar, cream, 4],
        ["sponge_cake space_cake", cream, wheat, paper, 4],
        ["waffles", honey, cedar, cream, 5],
        ["fruit_waffles", honey, cedar, berry, 5],
        ["choc_waffles", hazel, cocoa, paper, 5],
        ["frenchtoast", honey, hazel, wheat, 2],
        ["smores", wheat, cocoa, bone, 1],
    ],
    (c, s, h, form) => {
        const x = form === 1 ? 6 : 8,
            y = form === 1 ? 11 : 8;
        panel(x, y, 32 - 2 * x, 24 - y, s, h, s);
        r(x + 2, y + 2, 28 - 2 * x, 18 - y, c);
        if (form === 1 || form === 2) {
            for (let j = x + 4; j < 27 - x; j += 4) for (let i = y + 3; i < 20; i += 4) dot(j, i, s);
        }
        if (form === 1) {
            r(15, y + 1, 1, 20 - y, s);
            dash(8, 21, 16, h);
        }
        if (form === 3 || form === 4)
            flecks(h, [
                [11, 12],
                [14, 11, 2],
                [18, 13],
                [20, 11],
                [14, 16],
                [17, 17, 2],
                [11, 18],
            ]);
        if (form === 5) {
            for (let i = 10; i < 21; i += 4) {
                r(i, 10, 1, 10, s);
                dash(10, i, 12, s);
            }
            r(14, 13, 4, 4, h);
        }
    },
);
variations(
    [
        ["bread", honey, cedar, cream],
        ["sourdough_bread Dana_sourdough_bread", wheat, hazel, paper],
        ["bread_garlic", gold, honey, olive],
        ["brioche", amber, rust, cream],
        ["wastebread", olive, wood, lichen],
        ["blinkie", gold, cedar, paper, 1],
        ["fried_blinkie", honey, hazel, cream, 1],
    ],
    (c, s, h, sweet) => {
        const y = sweet ? 14 : 11;
        ring(15, 19, 10, 4, s);
        ring(15, y + 2, 10, 5, c);
        r(5, y + 2, 21, 5, c);
        dash(9, y - 2, 10, h);
        if (sweet) {
            for (let x = 10; x < 23; x += 5) oval(x, 20, 1, 1, h);
        } else {
            for (let j = 11; j < 21; j += 5) {
                line(j, 10, j - 2, 13, s, 2);
                line(j + 2, 10, j, 13, h);
            }
            oval(22, 16, 3, 5, cream);
            dash(22, 15, 2, wheat);
        }
    },
);
variations(
    [
        ["cookies", honey, cedar, cocoa],
        ["biscuit", wheat, cedar, cream],
        ["mintpatties", cocoa, bark, paper],
        ["johnnycake", yolk, honey, cream],
        ["pancakes", honey, hazel, cream, 1],
        ["fruit_pancakes", honey, cedar, berry, 1],
        ["choc_pancakes", hazel, bark, wheat, 1],
        ["tortilla_corn", cream, wheat, honey, 2],
        ["flatbread", wheat, honey, cream, 2],
    ],
    (c, s, h, stack) => {
        const w = stack ? 10 : 7;
        ring(15, 18, w, 5, s);
        if (stack === 1) ring(15, 16, w, 5, wheat);
        ring(15, 15, w, stack ? 4 : 6, c);
        flecks(h, [
            [11, 13, 2],
            [14, 16],
            [18, 13],
            [18, 17, 2],
            [10, 16],
            [14, 12],
        ]);
        if (stack === 1) r(13, 13, 5, 3, h);
    },
);
variations(
    [
        ["pie", berry, cream],
        ["pie_meat", rust, honey],
        ["pie_maple", cedar, cream],
        ["pie_veggy", olive, wheat],
        ["cream_pie", paper, cream],
        ["humble_pie", plum, cedar],
    ],
    (c, h) => {
        ring(15, 18, 9, 5, slate);
        oval(15, 18, 9, 4, silver);
        ring(15, 15, 10, 5, cedar);
        oval(15, 15, 9, 4, h);
        oval(15, 15, 8, 3, c);
        for (let i = 9; i < 21; i += 4) {
            line(i, 16, i + 3, 13, h);
            line(i, 14, i + 3, 17, h);
        }
    },
);
item("jihelucake", () => {
    panel(6, 13, 19, 11, honey, cream, cedar);
    r(7, 18, 16, 2, pink);
    dash(7, 20, 16, paper);
    poly(ink, 5, 14, 17, 7, 25, 10, 25, 16, 6, 16);
    poly(bone, 7, 14, 17, 8, 24, 11, 24, 15, 7, 15);
    ring(17, 9, 2, 2, berry);
    dot(16, 8, pink);
});
variations(
    [
        ["jerky", rust, cocoa, honey],
        ["bacon", rose, berry, cream],
        ["fruit_leather", plum, wine, pink],
        ["meat_salted", pink, rust, paper],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [6, 17],
            [12, 21],
        ]) {
            rod(x, y, x + 10, y - 9, s, 4);
            line(x, y, x + 10, y - 9, c, 3);
            trail(h, x, y + 1, x + 3, y - 2, x + 5, y - 2, x + 9, y - 7, x + 11, y - 7);
        }
    },
);
variations(
    [
        ["meat_smoked", hazel, bark, pink],
        ["glazed_tenderloin", rust, cocoa, honey],
        ["royal_beef", cedar, cocoa, gold],
        ["meat_cooked meat_cooked_seasoned rehydrated_meat", cedar, hazel, cream],
        ["human_cooked human_cooked_seasoned", rust, hazel, wheat],
        ["mutant_meat_cooked mutant_meat_cooked_seasoned", plum, bark, lichen],
        ["mutant_human_cooked mutant_human_cooked_seasoned", plum, hazel, wheat],
    ],
    (c, s, h) => {
        ring(12, 16, 6, 6, s);
        ring(19, 16, 6, 6, s);
        r(12, 10, 8, 13, s);
        oval(14, 15, 7, 5, c);
        for (let x = 11; x < 20; x += 4) line(x, 11, x - 2, 15, s);
        ring(21, 17, 4, 5, h);
        oval(21, 17, 3, 4, c);
        dash(19, 15, 4, h);
    },
);

// Other loose liquids. Pale foamy beads denote fizzy drinks, chunky bits denote soups.
for (const [form, rows] of Object.entries({
    thin: [
        ["acetylene", teal, slate, lichen],
        ["acid", mint, herb, gold],
        ["water_acid", jade, olive, mint],
        ["water_acid_weak", blue, olive, lichen],
        ["chem_DMSO", cold, metal, teal],
        ["broth broth_bone", honey, hazel, bone],
        ["brew_gin brew_vodka brew_moonshine", silver, slate, teal],
        ["brew_rum brew_whiskey", honey, bark, wheat],
        ["brew_dandelion_wine brew_burdock_wine brew_pine_wine", olive, leaf, cream],
        ["brew_fruit_wine", plum, bark, lilac],
        ["brew_mead", gold, hazel, amber],
        ["brew_mycus_wine wine_mycus", grape, metal, blue],
        ["brew_sake", silver, olive, cold],
        ["brew_vinegar", moss, leaf, paper],
        ["wash_rum wash_whiskey", wheat, bark, honey],
        ["wash_moonshine wash_vodka gin_mash", silver, slate, lichen],
        ["honey_gold", gold, ginger, honey],
        ["taint_tornado", jade, wine, amber],
    ],
    thick: [
        ["blood animal_blood", wine, bark, rose],
        ["blood_concentrate animal_blood_concentrate", berry, bark, red],
        ["blood_tainted", wine, plum, lilac],
        ["blood_tainted_concentrate", plum, bark, berry],
        ["mutant_blood", plum, leaf, rose],
        ["mutant_blood_concentrate", grape, wine, pink],
        ["mutagen_jabberblood", berry, plum, red],
        ["fungus_milk_raw", silver, olive, lilac],
        ["cola_syrup", cocoa, bark, honey],
        ["colamdew_syrup", jade, herb, moss],
        ["creamsoda_syrup", honey, ginger, paper],
        ["energy_drink_syrup", mint, leaf, gold],
        ["energy_drink_atomic_syrup", amber, wine, mint],
        ["lemonlime_syrup", lichen, olive, bone],
        ["orangesoda_syrup", ginger, rust, gold],
        ["purple_drink_syrup", grape, plum, pink],
        ["rootbeer_syrup", hazel, wood, cream],
        ["pudding", hazel, cocoa, wheat],
        ["yoghurt", cold, teal, lilac],
        ["hickory_nut_ambrosia", wheat, cedar, yolk],
    ],
    foam: [
        ["pilk", wheat, cedar, cold],
        ["budget_insuls", moss, jade, blue],
        ["brew_hb_beer", wheat, hazel, cream],
        ["drink_sewerbrew", olive, bark, honey],
        ["drink_sewersoda", leaf, plum, moss],
    ],
    soup: [
        ["soup_meat", cedar, cocoa, honey, red],
        ["soup_blood", wine, plum, pink, rose],
        ["soup_veggy", ginger, rust, cream, moss],
        ["soup_chicken", gold, wheat, bone, honey],
        ["soup_tomato", rose, wine, red, amber],
        ["soup_dumplings", wheat, hazel, bone, cream],
        ["soup_mushroom", wheat, hazel, cream, mushroom],
        ["soup_cullenskink", cream, wheat, paper, honey],
        ["soup_fish", amber, cedar, paper, teal],
        ["soup_woods", olive, hazel, cream, wheat],
        ["curry_meat", yolk, rust, cream, hazel],
        ["curry_veggy", gold, ginger, cream, olive],
        ["fruit_cooked", pink, plum, bone, berry],
    ],
    ice: [
        ["icecream icecream_artificial", bone, wheat, cold, honey],
        ["icecream_candy", lilac, grape, bone, red],
        ["icecream_custard", cream, honey, paper, amber],
        ["icecream_fruit", pink, rose, bone, berry],
        ["icecream_sorbet", grape, plum, lilac, berry],
        ["icecream_gelato", mint, pine, bone, cream],
        ["icecream_yogurt", paper, silver, cold, pink],
    ],
}))
    for (const [ids, c, s, h, bits] of rows) substance(ids, c, s, h, form, bits, true);
for (const ids of pending) item(ids);

variations(
    [
        ["disinrag", teal, silver, cold],
        ["chloroform_rag", silver, paper, lichen],
    ],
    (c, s, h) => {
        poly(ink, 5, 13, 19, 7, 27, 17, 14, 24, 6, 21);
        poly(c, 6, 14, 19, 8, 26, 17, 14, 23, 7, 21);
        poly(s, 6, 14, 19, 8, 23, 14, 11, 20);
        trail(h, 7, 14, 18, 9, 22, 13);
        trail(slate, 7, 19, 14, 21, 23, 16);
    },
);
item("disincotton_ball", () => {
    for (const [x, y] of [
        [14, 12],
        [9, 19],
        [20, 18],
    ]) {
        ring(x, y, 4, 4, silver);
        oval(x - 1, y - 1, 3, 3, paper);
        dash(x - 2, y - 2, 3, cold);
    }
});
item("fungal_painkiller", () => {
    ring(15, 18, 7, 4, grape);
    ring(15, 15, 7, 4, lilac);
    line(12, 18, 18, 12, plum);
    dash(11, 14, 2, paper);
});
item("fake_ecig", () => {
    rod(7, 20, 20, 7, slate, 4);
    line(8, 20, 21, 7, silver);
    rod(18, 10, 21, 7, metal, 3);
    line(9, 20, 10, 21, blue, 2);
});

// Fresh produce. Shelf-stable irradiated items retain the silhouette of the fresh crop.
function stem(x, y, c = leaf) {
    rod(x, y, x - 2, y - 4, cedar, 1);
    line(x, y - 1, x + 4, y - 4, c, 2);
    dash(x + 3, y - 4, 3, lichen);
}
variations(
    [
        ["irradiated_apple", red, berry, gold],
        ["irradiated_orange", amber, ginger, gold],
        ["irradiated_lemon", gold, yolk, paper, 1],
        ["irradiated_pear", moss, olive, lichen, 2],
        ["grapefruit irradiated_grapefruit", gold, amber, pink],
        ["peach irradiated_peach", pink, rose, gold],
        ["mango irradiated_mango", amber, red, moss, 1],
        ["coconut", mushroom, bark, wheat, 1],
        ["pomegranate irradiated_pomegranate", berry, wine, red],
        ["apricot irradiated_apricot", honey, ginger, cream],
        ["papaya irradiated_papaya", gold, ginger, mint, 2],
        ["irradiated_tomato", red, berry, pink],
        ["irradiated_plums", grape, plum, lilac],
        ["apple_sugar", rose, cocoa, cream],
        ["marloss_berry", grape, plum, blue],
        ["mycus_fruit", lilac, grape, lichen],
        ["cacao_pod", cedar, bark, amber, 1],
        ["honey_ant", yolk, honey, bone, 1],
    ],
    (c, s, h, form = 0) => {
        if (form === 2) {
            ring(15, 12, 4, 5, c);
            r(11, 13, 9, 6, c);
        }
        if (form !== 1) stem(15, form === 2 ? 8 : 11);
        const y = form === 2 ? 18 : 16;
        ring(15, y, form === 1 ? 8 : 7, form === 2 ? 6 : 7, s);
        oval(14, y - 1, form === 1 ? 7 : 6, form === 2 ? 5 : 6, c);
        trail(h, 10, y, 11, y - 3, 14, y - 5);
        dash(11, y - 3, 2, bone);
        if (form === 1)
            flecks(h, [
                [18, 13],
                [19, 15],
                [17, 15],
            ]);
        if (currentItem === "irradiated_tomato") {
            line(11, 9, 19, 11, leaf, 2);
            line(12, 12, 19, 8, pine, 2);
        }
        if (currentItem === "peach" || currentItem === "apricot")
            trail(s, 16, 10, 18, 14, 18, 16, 17, 19, 16, 21);
        if (currentItem === "pomegranate") {
            line(13, 10, 12, 7, berry, 2);
            line(16, 10, 18, 6, rose, 2);
            dash(12, 9, 8, red);
        }
        if (currentItem === "irradiated_apple") {
            trail(s, 11, 10, 14, 11, 17, 10, 20, 10);
            dash(14, 22, 3, wine);
        }
    },
);
item("irradiated_banana", () => {
    poly(ink, 4, 13, 7, 11, 13, 16, 20, 13, 24, 5, 27, 6, 25, 18, 17, 24, 10, 23, 6, 20);
    poly(yolk, 5, 14, 7, 12, 12, 17, 21, 14, 25, 6, 26, 7, 24, 17, 17, 23, 11, 22, 7, 20);
    trail(cream, 8, 15, 12, 18, 20, 16, 24, 11);
    trail(ginger, 8, 19, 14, 21, 22, 17);
});
variations(
    [
        ["watermelon irradiated_watermelon", leaf, moss, lichen, 1],
        ["melon irradiated_melon", olive, wheat, cream, 0],
        ["pumpkin irradiated_pumpkin", ginger, amber, gold, 1],
        ["cooked_pumpkin", rust, ginger, honey, 0],
    ],
    (s, c, h, rib) => {
        rod(15, 11, 13, 6, pine);
        ring(15, 16, 11, 8, s);
        if (rib) {
            for (const x of [8, 22, 15]) oval(x, 16, x === 15 ? 3 : 2, x === 15 ? 7 : 5, c);
        } else {
            oval(14, 15, 9, 6, c);
            flecks(s, [
                [8, 16],
                [11, 13],
                [14, 18],
                [20, 14],
                [17, 11],
                [19, 16],
            ]);
        }
        trail(h, 7, 16, 8, 13, 10, 12);
        dash(14, 11, 3, h);
    },
);
item("pineapple irradiated_pineapple", () => {
    for (let x of [9, 12, 16, 19, 22])
        rod(15, 12, x, Math.abs(x - 16) / 2 + 3, Math.abs(x - 16) > 4 ? olive : moss);
    ring(15, 17, 7, 8, ginger);
    oval(14, 16, 6, 7, yolk);
    for (let x = 10; x < 19; x += 4) {
        line(x, 13, x + 2, 18, ginger);
        line(x + 2, 13, x, 18, honey);
        line(x, 18, x + 2, 21, ginger);
    }
    dash(11, 11, 7, cream);
});
item("kiwi irradiated_kiwi", () => {
    ring(14, 15, 8, 7, cedar);
    oval(13, 14, 6, 5, wheat);
    ring(19, 18, 6, 6, olive);
    oval(19, 18, 5, 5, moss);
    oval(19, 18, 2, 2, cream);
    for (let i = 0; i < 8; i++) {
        const a = (i * Math.PI) / 4;
        dot(19 + 3 * Math.cos(a), 18 + 3 * Math.sin(a), wood);
    }
});
variations(
    [
        ["strawberries irradiated_strawberries", red, berry, gold],
        ["irradiated_raspberries", rose, berry, pink],
        ["irradiated_cranberries", berry, wine, cream],
        ["rose_hips irradiated_rose_hips", ginger, rust, gold],
        ["huckleberries irradiated_huckleberries", slate, deep, lilac],
        ["mulberries irradiated_mulberries", plum, wine, pink],
        ["elderberries irradiated_elderberries", grape, deep, blue],
        ["irradiated_blueberries", sky, metal, blue],
        ["irradiated_blackberries", slate, plum, lilac],
        ["irradiated_grapes", grape, plum, paper],
        ["irradiated_cherries", berry, wine, pink],
        ["coffee_cherry", rose, rust, cream],
        ["juniper", teal, leaf, blue],
    ],
    (c, s, h) => {
        rod(12, 12, 21, 7, pine, 1);
        line(14, 10, 10, 7, moss, 2);
        for (const [x, y] of [
            [14, 13],
            [21, 14],
            [9, 18],
            [17, 20],
        ]) {
            if (currentItem === "strawberries") {
                poly(ink, x - 5, y - 3, x + 5, y - 3, x + 5, y + 1, x, y + 6, x - 5, y + 1);
                poly(s, x - 4, y - 3, x + 5, y - 3, x + 4, y + 1, x, y + 5, x - 4, y + 1);
                oval(x - 1, y - 1, 3, 3, c);
                dash(x - 2, y - 4, 5, pine);
                dot(x, y - 5, moss);
                flecks(h, [
                    [x - 2, y],
                    [x + 1, y + 1],
                    [x + 1, y - 2],
                    [x, y + 3],
                ]);
            } else {
                ring(x, y, 4, 4, s);
                oval(x - 1, y - 1, 3, 3, c);
                dash(x - 3, y - 2, 2, h);
                dot(x, y, h);
                dash(x - 2, y - 4, 5, leaf);
                dot(x + 1, y - 5, moss);
            }
        }
    },
);
variations(
    [
        ["carrot irradiated_carrot", ginger, amber, gold],
        ["carrot_wild", amber, cream, honey],
        ["horseradish_root", honey, cream, bone],
        ["dahlia_root", wheat, cream, cedar],
        ["salsify_raw", wheat, bone, honey],
        ["chicory_raw", mushroom, wheat, cream],
        ["cattail_rhizome", hazel, wheat, honey],
        ["raw_burdock", cedar, wheat, paper],
        ["salsify_baked", honey, cedar, gold],
        ["dahlia_baked", cedar, hazel, cream],
    ],
    (s, c, h) => {
        for (let i = 0; i < 3; i++) rod(19, 12, 18 + 4 * i, 5 + i * 3, i % 2 ? moss : pine, 2);
        poly(ink, 4, 25, 14, 9, 19, 8, 23, 13, 23, 16, 8, 25);
        poly(s, 5, 24, 15, 10, 19, 9, 22, 13, 22, 16, 8, 24);
        poly(c, 6, 23, 15, 10, 18, 10, 20, 13, 15, 18);
        line(8, 21, 15, 11, h);
        line(12, 16, 14, 17, s);
        dash(15, 12, 3, s);
    },
);
variations(
    [
        ["chili_pepper", red, berry, cream],
        ["chili_pepper_roasted", rust, wine, amber],
        ["pickle", olive, leaf, moss],
        ["irradiated_cucumber", moss, leaf, lichen],
        ["irradiated_zucchini", pine, herb, lichen],
        ["cactus_pad", jade, herb, mint],
        ["cholla_bud", pink, berry, moss],
        ["raw_edamame", mint, leaf, lichen],
    ],
    (c, s, h) => {
        rod(20, 11, 24, 7, leaf);
        poly(ink, 4, 21, 10, 19, 15, 10, 21, 8, 25, 12, 20, 20, 13, 24, 5, 24);
        poly(s, 5, 22, 11, 19, 16, 11, 21, 9, 24, 12, 19, 19, 13, 23, 6, 23);
        poly(c, 6, 22, 11, 19, 16, 11, 21, 9, 22, 12, 17, 18, 12, 21);
        line(14, 17, 18, 11, h);
        dash(19, 11, 2, h);
        dot(11, 20, h);
    },
);
variations(
    [
        ["onion irradiated_onion", wheat, cedar, cream],
        ["garlic", paper, wheat, cold],
        ["garlic_roasted", wheat, cedar, gold],
        ["sugar_beet", lilac, plum, pink],
        ["seed_garlic garlic_clove", cream, wheat, paper, 3],
    ],
    (c, s, h, d = 0) => {
        rod(14, 13, 17, 6 + d, pine, 1);
        line(15, 12, 13, 8 + d, moss, 2);
        ring(15, 18, 8 - d, 6 - d, s);
        oval(14, 17, 7 - d, 5 - d, c);
        poly(c, 9 + d, 15, 14, 8 + d, 17, 8 + d, 20, 15);
        trail(h, 10 + d, 19, 11 + d, 14, 14, 10 + d);
        trail(s, 16, 10 + d, 18, 15, 17, 21 - d);
        dash(14, 23 - d, 3, wheat);
    },
);
variations(
    [
        ["potato irradiated_potato", wheat, cedar, hazel],
        ["potato_baked", cedar, hazel, cream],
        ["seed_potato_raw", honey, mushroom, mint],
        ["plant_sac", mint, leaf, olive],
    ],
    (c, s, b) => {
        ring(13, 18, 7, 5, s);
        ring(19, 14, 6, 6, s);
        oval(13, 17, 7, 5, c);
        oval(18, 13, 6, 5, c);
        flecks(b, [
            [10, 15],
            [18, 12, 2],
            [20, 16],
            [13, 19, 2],
            [16, 16],
        ]);
        dash(13, 12, 4, cream);
        dash(8, 17, 3, cream);
    },
);
variations(
    [
        ["corn irradiated_corn", yolk, gold, cream],
        ["popcorn_raw", ginger, yolk, amber],
        ["hops", leaf, moss, lichen],
    ],
    (c, m, h) => {
        rod(9, 17, 19, 7, c, 7);
        for (let j = 0; j < 5; j++)
            for (let z = 0; z < 3; z++) r(10 + 2 * j + 2 * z, 17 - 2 * j + 2 * z, 2, 2, z % 2 ? m : h);
        poly(leaf, 6, 25, 4, 14, 11, 17, 17, 19, 23, 17, 15, 24);
        trail(moss, 6, 16, 10, 21, 18, 20);
        line(6, 25, 9, 22, olive, 2);
    },
);
variations(
    [
        ["rhubarb irradiated_rhubarb", berry, pink],
        ["celery irradiated_celery", moss, lichen],
        ["cattail_stalk", olive, wheat],
        ["cooked_cattail_stalk", honey, cream],
    ],
    (c, h) => {
        for (let i = 0; i < 3; i++) {
            let x = 5 + 4 * i,
                y = 18 + i * 2;
            rod(x, y, x + 9, y - 11, c, 3);
            line(x, y, x + 9, y - 11, h);
            ring(x + 11, y - 11, 3, 3, i % 2 ? leaf : pine);
            dash(x + 9, y - 13, 4, moss);
        }
    },
);
variations(
    [
        ["cabbage irradiated_cabbage", moss, pine, lichen],
        ["lettuce irradiated_lettuce", mint, leaf, lichen],
        ["spinach", jade, herb, mint],
        ["veggy veggy_wild", olive, leaf, moss],
        ["veggy_tainted", olive, plum, lichen],
        ["horseradish_greens", pine, herb, moss],
        ["grape_leaves", leaf, herb, lichen],
        ["lake_greens", jade, olive, blue],
    ],
    (c, s, h) => {
        ring(15, 16, 10, 8, s);
        for (const [x, y] of [
            [10, 13],
            [15, 11],
            [21, 14],
            [12, 18],
            [19, 18],
        ]) {
            ring(x, y, 4, 4, s);
            oval(x - 1, y - 1, 3, 3, c);
            line(x - 2, y - 2, x + 1, y + 2, h);
        }
        trail(h, 9, 19, 15, 23, 21, 18);
    },
);
item("irradiated_broccoli", () => {
    rod(14, 20, 16, 10, moss, 4);
    rod(14, 19, 8, 12, moss);
    rod(16, 19, 22, 12, moss);
    for (let [x, y] of [
        [9, 12],
        [21, 11],
        [15, 9],
        [15, 14],
    ]) {
        ring(x, y, 5, 4, leaf);
        oval(x - 1, y - 1, 4, 3, pine);
        dash(x - 3, y - 2, 3, moss);
    }
});
variations(
    [
        ["mushroom", wheat, cedar, cream],
        ["mushroom_cooked", cedar, bark, honey],
        ["mushroom_morel", wood, cedar, cream, 3],
        ["morel_cooked", cedar, wood, wheat, 3],
        ["morel_fried", amber, cedar, wheat, 3],
    ],
    (c, s, h, d = 0) => {
        for (const [x, y, a] of [
            [11, 14, 6],
            [21, 18, 4],
        ]) {
            rod(x - 1, y, x - 2, y + 6, h, 3);
            ring(x, y, a - d + 1, a - 1 + d, s);
            oval(x - 1, y - 1, a - d, a - 2 + d, c);
            dash(x - a + d - 1, y + 2, a * 2 + 3 - d * 2, ink);
            dash(x - a + d, y + 1, a * 2 + 1 - d * 2, cream);
            flecks(h, [
                [x - 2, y - 3, 2],
                [x + 1, y - 2],
                [x - 1, y - 1],
            ]);
        }
    },
);

// Bones, eggs and cuts of meat. Use broad shapes and a narrow accent for the cut surface.
variations(
    [
        ["bone", bone, silver, 0],
        ["bone_human", paper, wheat, 1],
        ["bone_tainted", lichen, olive, 0],
    ],
    (c, s, long) => {
        rod(9, 19, 19, 9, s, 4);
        for (const [x, y] of [
            [7, 20],
            [11, 23],
            [20, 8],
            [24, 11],
        ])
            ring(x, y, 3, 3, s);
        line(9, 19, 20, 8, c, 3);
        for (const [x, y] of [
            [7, 20],
            [11, 23],
            [20, 8],
            [24, 11],
        ])
            oval(x - 1, y - 1, 2, 2, c);
        line(9, 21, 22, 8, c, 2);
        line(10, 21, 21, 10, s);
        line(10, 20, 20, 10, cold);
        if (long) trail(cedar, 6, 21, 8, 21, 8, 23);
    },
);
variations(
    [
        ["egg_bird egg_bird_unfert", cream, wheat, cedar],
        ["egg_chicken", bone, wheat, null],
        ["egg_grouse egg_pheasant", honey, cedar, bark],
        ["egg_crow", blue, teal, slate],
        ["egg_duck egg_goose_canadian", paper, silver, olive, 1],
        ["egg_turkey", wheat, honey, hazel, 1],
        ["egg_cockatrice", lilac, plum, pink, 1],
        ["egg_reptile", mint, pine, leaf],
        ["boiled_egg boiled_egg_condiment", cold, silver, yolk, 0, true],
    ],
    (c, s, h, a = 0, cut) => {
        const w = 6 + a;
        ring(15, 17, w, 7 + a, s);
        ring(15, 14, w - 1, 6 + a, s);
        oval(14, 14, w - 2, 6 + a, c);
        oval(14, 16, w - 1, 6 + a, c);
        trail(cold, 11, 16, 12, 12, 14, 10);
        if (cut) oval(15, 17, 4, 4, h);
        else if (h)
            flecks(h, [
                [14, 14],
                [16, 12],
                [15, 18, 2],
                [19, 16],
                [12, 19],
                [18, 20],
            ]);
    },
);
variations(
    [
        ["egg_insect egg_locust egg_centipede", moss, olive, cream],
        ["ant_egg", cream, honey, bone],
        ["spider_egg", silver, slate, cold],
        ["egg_roach", honey, hazel, cream],
        ["egg_roach_plague", lilac, plum, moss],
        ["egg_firefly", mint, olive, gold],
        ["egg_dragonfly", blue, jade, cream],
        ["egg_wasp", wheat, cedar, yolk],
        ["razorclaw_roe", pink, rose, cream],
        [
            "egg_fish egg_fish_tiny egg_fish_small egg_fish_medium egg_fish_large egg_fish_huge",
            amber,
            rust,
            gold,
        ],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [12, 12],
            [19, 13],
            [8, 18],
            [15, 17],
            [22, 19],
            [14, 22],
        ]) {
            ring(x, y, 3, 3, s);
            oval(x - 1, y - 1, 2, 2, c);
            dash(x - 2, y - 2, 2, h);
        }
    },
);
variations(
    [
        ["fish", teal, slate, cold],
        ["salted_fish", silver, slate, paper],
        ["fish_smoked", honey, hazel, cream],
        ["fish_fried", yolk, ginger, gold],
        ["fish_cooked fish_cooked_seasoned rehydrated_fish", wheat, cedar, bone],
        ["lutefisk", paper, silver, cold],
    ],
    (c, s, h) => {
        poly(ink, 17, 16, 27, 9, 26, 17, 28, 22, 20, 19, 15, 20, 12, 24, 13, 17, 9, 10, 14, 8);
        poly(s, 19, 16, 26, 11, 25, 17, 27, 21, 20, 18, 15, 19, 13, 22, 14, 17, 10, 11, 14, 9);
        ring(13, 16, 9, 5, s);
        oval(13, 15, 8, 4, c);
        dash(7, 14, 12, h);
        oval(8, 15, 1, 1, ink);
        dot(7, 14, h);
        trail(s, 11, 13, 12, 16, 11, 19);
        for (let x = 13; x < 20; x += 3) line(x, 18, x + 2, 15, s);
    },
);
variations(
    [
        ["human_flesh", rose, wine, pink],
        ["meat_tainted", plum, wine, lichen],
        ["mutant_meat", grape, plum, moss],
        ["mutant_human_flesh", berry, plum, lilac],
        ["meat_scrap", pink, berry, cream, 2],
        ["mutant_meat_scrap", plum, berry, moss, 2],
        ["meat_scrap_cooked meat_scrap_cooked_seasoned", cedar, bark, cream, 2],
        ["mutant_meat_scrap_cooked mutant_meat_scrap_cooked_seasoned", hazel, plum, wheat, 2],
        ["offal", berry, wine, pink],
        ["mutant_offal", plum, herb, lilac],
        ["offal_cooked", hazel, cocoa, honey],
        ["curdled_blood", wine, bark, red],
    ],
    (c, s, h, d = 0) => {
        ring(11 + d, 16, 6 - d, 6 - d, s);
        ring(18 - d, 18, 7 - d, 5 - d, s);
        oval(11 + d, 15, 5 - d, 5 - d, c);
        oval(18 - d, 17, 6 - d, 4 - d, c);
        trail(h, 8 + d, 15, 10 + d, 12, 13, 12, 15, 16, 20 - d, 18);
        dash(11 + d, 18, 3, s);
    },
);
variations(
    [
        ["stomach stomach_large", wheat, hazel, cream],
        ["hstomach hstomach_large", pink, wine, cream],
        ["stomach_boiled small_stomach_boiled", honey, cedar, cream],
        ["hstomach_boiled small_hstomach_boiled", cedar, hazel, honey],
        ["haggis", hazel, wood, wheat],
        ["kidney", rose, wine, pink],
        ["kidney_cooked deviled_kidney", rust, cocoa, honey],
    ],
    (c, s, h) => {
        rod(12, 7, 12, 14, c, 3);
        rod(7, 19, 13, 19, s, 3);
        ring(18, 16, 7, 7, s);
        oval(16, 19, 6, 3, c);
        oval(18, 15, 6, 5, c);
        trail(h, 14, 14, 16, 12, 20, 12, 22, 14);
        dash(8, 19, 5, c);
    },
);
variations(
    [
        ["butter", gold, wheat, bone],
        ["cheese", yolk, ginger, cream, 1],
        ["cheese_hard", amber, cedar, gold, 1],
        ["cheese_fresh", paper, wheat, cold, 1],
        ["wax", cream, honey, bone],
        ["tofu_fried", honey, cedar, cream],
        ["fried_spam", rose, rust, pink],
        ["lard tallow", bone, silver, paper],
        ["human_lard human_tallow", paper, cream, bone],
        ["mutant_lard mutant_tallow", lilac, plum, pink],
        ["mutant_human_lard mutant_human_tallow", pink, plum, lilac],
        ["tallow_tainted", lichen, olive, cream],
    ],
    (c, s, h, wedge) => {
        const x = wedge ? 15 : 23;
        poly(ink, 5, 15, 16, 8, 26, 11, 26, 21, 16, 24, 5, 22);
        poly(s, 6, 16, 16, 9, 25, 12, 25, 20, 16, 23, 6, 21);
        poly(c, 6, 15, 16, 9, 25, 12, 16, 16, 16, 22, 6, 21);
        poly(h, 6, 15, 16, 9, 25, 12, x, 16);
        if (wedge) {
            oval(10, 18, 1, 1, s);
            dot(14, 20, s);
            oval(19, 17, 1, 1, c);
            dot(13, 13, c);
        } else {
            dash(8, 16, 7, h);
            dash(7, 20, 8, s);
        }
    },
);
variations(
    [
        ["lunchmeat", pink, rose, cream],
        ["bologna", rose, berry, pink],
        ["porkstick", rust, cocoa, honey],
        ["sweet_sausage", red, rust, honey],
        ["sausage_raw sausage_wasteland_raw", pink, berry, red],
        ["sausage_blood_raw", berry, wine, pink],
        ["sausage_blood_cooked", wine, wood, rose],
        ["hotdogs_frozen", pink, rust, silver],
        ["hotdogs_cooked homemade_hotdogs", rust, cocoa, red],
        ["hotdogs_campfire", cedar, bark, honey],
        ["veggy_sausage_cooked", honey, hazel, moss],
        ["sausage_wasteland sausage_wasteland_cooked", cedar, hazel, cream],
        ["sausage_condiment", rust, hazel, yolk],
        ["currywurst", cedar, cocoa, yolk],
    ],
    (c, s, h) => {
        if ((c === pink && s === rose) || (c === rose && s === berry)) {
            for (let j = 0; j < 3; j++) {
                ring(12 + j * 3, 19 - j * 2, 7, 4, s);
                oval(12 + j * 3, 18 - j * 2, 6, 4, c);
            }
            flecks(h, [
                [14, 13],
                [18, 12, 2],
                [21, 15],
                [16, 16],
                [15, 14],
            ]);
        } else {
            for (const [x, y] of [
                [8, 18],
                [14, 21],
            ]) {
                rod(x - 2, y - 2, x + 6, y - 10, s, 6);
                line(x - 2, y - 2, x + 6, y - 10, c, 4);
                line(x - 2, y, x + 6, y - 8, h);
                oval(x, y + 1, 2, 2, c);
            }
        }
    },
);

// Bakery, junk food and convenience meals.
variations(
    [
        ["fries fresh_fries", rose, wine, cream],
        ["cheese_fries", ginger, rust, yolk],
        ["popcorn", teal, slate, bone, 1],
        ["popcorn2", red, wine, paper, 1],
        ["popcorn3", amber, rust, gold, 1],
    ],
    (c, s, h, popped) => {
        for (let j = 0; j < 7; j++) {
            const x = 6 + 3 * j,
                y = [9, 7, 10, 5, 8, 9, 7][j];
            if (popped) {
                ring(x, y + 5, 3, 3, h);
                dash(x - 1, y + 6, 3, wheat);
                oval(x + 1, y + 2, 2, 2, h);
            } else {
                rod(9 + 2 * j, 17, x, y, amber);
                line(9 + 2 * j, 17, x, y, h);
            }
        }
        poly(ink, 5, 12, 10, 15, 19, 16, 26, 12, 23, 25, 8, 25);
        poly(s, 6, 14, 10, 16, 20, 17, 25, 14, 22, 24, 9, 24);
        poly(c, 6, 14, 10, 16, 20, 17, 22, 16, 20, 23, 9, 23);
        dash(11, 18, 8, h);
        dash(13, 20, 4, h);
        if (h === yolk) trail(gold, 8, 12, 11, 11, 15, 14, 22, 10);
    },
);
variations(
    [
        ["onion_rings", amber, cedar, cream, 1],
        ["pretzels", honey, hazel, paper],
        ["chocpretzels", cocoa, bark, cedar],
    ],
    (c, s, h, rings) => {
        const holes = [];
        const parts = rings
            ? [
                  [10, 14],
                  [21, 14],
                  [15, 20],
              ]
            : [
                  [11, 14],
                  [20, 14],
                  [15, 19],
              ];
        for (const [x, y] of parts) {
            for (let a = -3; a <= 3; a++)
                for (let b = -2; b <= 2; b++)
                    if (a * a + b * b * 2 <= 8) holes.push([x + a, y + b, grid[y + b][x + a]]);
            ring(x, y, 5, 4, s);
            oval(x, y - 1, 5, 3, c);
            for (const [i, j, color] of holes) grid[j][i] = color;
            holes.length = 0;
            dash(x - 2, y - 4, 4, h);
        }
        if (!rings) {
            line(9, 20, 19, 10, c, 2);
            line(12, 10, 21, 20, c, 2);
            dot(15, 15, h);
        }
    },
);
variations(
    [
        ["corndogs_frozen", wheat, silver, cream],
        ["corndogs_cooked corndogs_homemade", amber, cedar, gold],
        ["fchicken", ginger, hazel, honey, true],
    ],
    (c, s, h, chicken) => {
        rod(5, 23, 13, 15, wheat);
        if (chicken) {
            ring(5, 22, 2, 2, bone);
            ring(8, 25, 2, 2, bone);
        }
        rod(10, 15, 18, 7, s, 7);
        line(10, 15, 18, 7, c, 6);
        ring(21, 10, chicken ? 6 : 4, chicken ? 6 : 4, s);
        line(12, 15, 20, 8, c, 5);
        oval(20, 9, chicken ? 5 : 3, chicken ? 5 : 3, c);
        line(11, 15, 18, 8, h, 2);
        dash(18, 7, 4, h);
        if (chicken)
            flecks(s, [
                [18, 10],
                [21, 7],
                [14, 17, 2],
                [20, 12],
                [23, 10],
            ]);
    },
);
variations(
    [
        ["junk_burrito", cream, silver, teal],
        ["homemade_burrito", wheat, cedar, olive],
        ["chilidogs", honey, cedar, rose, 1],
        ["taco", gold, ginger, moss, 1],
        ["quesadilla_cheese", cream, honey, yolk, 1],
    ],
    (c, s, f, open) => {
        rod(6, 17, 18, 7, s, 8);
        line(6, 17, 18, 7, c, 6);
        line(6, 17, 18, 7, bone);
        if (open) {
            line(7, 18, 20, 7, f, 4);
            for (let i = 0; i < 4; i++) dash(9 + i * 3, 19 - i * 3, 2, i % 2 ? rust : gold);
            line(10, 21, 21, 12, c, 3);
        } else {
            line(12, 13, 16, 18, s);
            line(6, 17, 9, 21, bone);
            ring(22, 10, 4, 3, s);
            oval(22, 10, 3, 2, f);
            dash(21, 9, 2, bone);
        }
    },
);
variations(
    [
        ["frozen_dinner", sky, silver, red],
        ["cooked_dinner", slate, cream, cedar],
    ],
    (c, h, meal) => {
        panel(4, 9, 23, 15, c, h, metal);
        tile(6, 11, 11, 10, meal);
        tile(17, 11, 8, 5, moss);
        tile(17, 16, 8, 5, wheat);
        oval(11, 15, 4, 3, honey);
        dash(9, 16, 4, meal);
        dash(18, 12, 5, lichen);
        dash(19, 17, 4, cream);
        dash(7, 21, 15, h);
    },
);
variations(
    [
        ["nachos", gold, honey, cream],
        ["nachosc", yolk, amber, gold],
        ["nachosm", wheat, cedar, hazel],
        ["nachosmc", amber, rust, hazel],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [6, 10],
            [15, 10],
            [10, 15],
        ]) {
            poly(ink, x, y, x + 12, y + 1, x + 5, y + 11);
            poly(c, x + 2, y + 1, x + 11, y + 2, x + 5, y + 10);
            line(x + 4, y + 3, x + 7, y + 4, h, 2);
            dot(x + 4, y + 6, s);
        }
    },
);
item("chocolate", () => {
    panel(9, 5, 14, 22, cocoa, hazel, bark);
    for (const y of [7, 12])
        for (let x of [11, 16]) {
            tile(x, y, 5, 5, hazel);
            dash(x + 1, y + 1, 3, wheat);
            dash(x + 1, y + 3, 3, cocoa);
        }
    panel(8, 15, 16, 12, berry, silver, wine);
    poly(cold, 9, 16, 23, 16, 18, 20, 14, 18);
    dash(12, 21, 8, gold);
    dash(14, 23, 4, honey);
});
variations(
    [
        ["candy", rust, honey, gold],
        ["maple_candy", honey, yolk, cream],
        ["candy3_weed", plum, moss, lilac],
        ["sugar_fried", ginger, honey, cream],
    ],
    (s, c, h) => {
        for (const x of [6, 25]) {
            const d = x === 6 ? 1 : -1;
            poly(ink, x - d, 11, x + 8 * d, 17, x - d, 23);
            poly(c, x, 13, x + 6 * d, 17, x, 21);
            dash(Math.min(x, x + 3 * d), 17, 4, s);
        }
        ring(15, 17, 6, 5, s);
        oval(14, 16, 5, 4, c);
        line(12, 18, 16, 13, h, 2);
    },
);
variations(
    [
        ["marshmallow", paper, silver, cold],
        ["maltballs", cocoa, bark, cedar],
        ["donut_holes", honey, cedar, cream],
        ["neccowafers", pink, lilac, cream, 1],
        ["soy_nuts", wheat, cedar, gold],
        ["edamame_roasted", moss, hazel, cream],
    ],
    (c, s, h, thin) => {
        for (const [x, y] of [
            [14, 12],
            [21, 17],
            [9, 19],
            [16, 21],
        ]) {
            const a = thin ? 2 : 3;
            ring(x, y, 4, a, s);
            oval(x - 1, y - 1, 3, a, c);
            dash(x - 2, y - a, 3, h);
            if (thin) {
                oval(x, y - 1, 4, 1, y % 2 === 1 ? h : c);
                dash(x - 3, y - 2, 4, bone);
            }
        }
    },
);
variations(
    [
        ["churros", honey, cedar, cream],
        ["candycigarette", paper, silver, pink],
        ["spaghetti_raw", gold, wheat, bone],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [5, 17],
            [9, 20],
            [13, 23],
        ]) {
            rod(x, y, x + 11, y - 12, s, 3);
            line(x, y, x + 11, y - 12, c, 2);
            dash(x, y, 2, h);
        }
    },
);
variations(
    [
        ["shimmer", lilac, plum, blue, "star"],
        ["cereal", rose, wine, gold, "loops"],
        ["cereal2", honey, cedar, cream, "wheat"],
        ["cereal3", sky, metal, yolk, "loops"],
        ["lasagne_raw", red, rust, cream, "sheet"],
        ["macaroni_raw", yolk, ginger, honey, "mac"],
        ["noodles_fast", berry, wine, gold, "noodles"],
    ],
    (c, s, h, label) => {
        panel(8, 5, 16, 21, c, h, s);
        dash(9, 8, 12, bone);
        dash(10, 21, 10, h);
        tile(10, 10, 11, 10, bone);
        if (label === "star") {
            line(12, 15, 18, 15, s);
            line(15, 11, 15, 18, s);
            r(14, 13, 3, 4, c);
            dot(18, 12, sky);
        }
        if (label === "loops" || label === "mac") {
            for (const [x, y] of [
                [13, 13],
                [17, 14],
                [14, 17],
            ]) {
                oval(x, y, 1, 1, h);
                dot(x, y, c);
            }
        }
        if (label === "wheat") {
            line(13, 17, 17, 12, s);
            line(12, 15, 13, 16, c);
            line(16, 17, 18, 15, c);
        }
        if (label === "sheet") for (const y of [11, 14, 17]) dash(11, y, 9, cedar);
        if (label === "noodles") for (const y of [11, 14, 17]) trail(h, 11, y, 14, y + 1, 17, y, 19, y + 1);
    },
);
// Individual ration pouches. The family stripe changes with the main ingredient.
variations(
    [
        ["mre_chilibeans mre_chilimac", wood, rose],
        ["mre_bbqbeef mre_beeftaco mre_pepperjackbeef mre_asianbeef mre_southwestbeef", hazel, rust],
        [
            "mre_chickennoodle mre_chicken mre_mexicanchickenstew mre_chickenburritobowl mre_chickenpesto",
            olive,
            cream,
        ],
        [
            "mre_spaghetti mre_macaronimarinara mre_cheesetort mre_ravioli mre_mushroomfettuccine",
            cedar,
            wheat,
        ],
        ["mre_beef mre_meatball mre_beefstew", wood, amber],
        ["mre_veggy", leaf, moss],
        ["mre_lemontuna", metal, blue],
        ["mre_omelette mre_hashbrownbacon", wheat, gold],
        ["mre_hotdog mre_maplesausage", cedar, red],
        ["pouch_cheese", ginger, yolk],
    ],
    (c, h) => {
        panel(6, 8, 20, 17, c, h, bark);
        for (let i = 0; i < 8; i++) {
            dot(8 + 2 * i, 10, bark);
            dot(8 + 2 * i, 23, cream);
        }
        r(9, 12, 14, 8, wheat);
        r(10, 13, 12, 2, h);
        dash(12, 17, 8, wood);
        dash(13, 18, 4, h);
    },
);

// Side dishes and prepared meals. Individual ingredients sit in small piles, with
// a visible fold, crust or filling on the prepared wraps.
variations(
    [
        ["scrambled_eggs", yolk, gold, paper],
        ["deluxe_eggs", gold, cream, red],
        ["spaghetti_cooked", wheat, cream, bone],
        ["spaghetti_bolognese", honey, red, berry],
        ["spaghetti_pesto", wheat, moss, olive],
        ["macaroni_cooked", amber, gold, yolk],
        ["macaroni_helper", honey, amber, hazel],
        ["noodles_kimchi", ginger, cream, red],
        ["cracklins", cedar, honey, cream],
        ["sausagegravy", honey, cream, hazel],
        ["birria", rust, cedar, olive],
        ["deluxe_beans", rust, honey, red],
        ["deluxe_rice", wheat, cream, red],
        ["deluxe_beansnrice", wheat, hazel, red],
        ["deluxe_veggy_beans", cedar, moss, cream],
        ["rice_cooked sushi_rice", silver, paper, cold],
        ["deluxe_veggy_rice", silver, cream, moss],
        ["beansnrice", wheat, paper, rust],
        ["tofu_rice", cream, paper, honey],
        ["tofu_stirfry", honey, wheat, moss],
        ["deluxe_veggy_beansnrice", cedar, cream, moss],
        ["tofu_kimchi", red, cream, ginger],
        ["bibimbap bibimbap_simple", wheat, cream, leaf],
        ["deluxe_rice_kimchi", wheat, paper, rose],
        ["samhap bossam", leaf, honey, pink],
        ["beans_cooked", cocoa, rust, amber],
        ["lentils_cooked", cedar, hazel, cream],
        ["buckwheat_cooked", hazel, wheat, honey],
        ["hominy", wheat, cream, gold],
        ["porridge_cooked", honey, wheat, bone],
        ["oatmeal_cooked", wheat, honey, paper],
        ["oatmeal_deluxe", wheat, cream, berry],
        ["veggy_salad insta_salad", leaf, mint, red],
        ["veggy_cooked veggy_wild_cooked", pine, moss, amber],
        ["rehydrated_veggy veggy_salted", olive, pine, cream],
        ["rehydrated_fruit", rose, amber, grape],
        ["dried_salad", olive, wheat, moss],
        ["nopalitos", herb, jade, lichen],
        ["dandelion_cooked", olive, moss, gold],
        ["dandelion_fried", olive, cedar, gold],
        ["burdock_cooked", honey, cedar, cream],
        ["burdock_fried dandelionburdock_fried", hazel, honey, moss],
        ["fiddlehead_boiled", leaf, olive, lichen],
        ["fiddlehead_sauteed", pine, olive, honey],
        ["sashimi", rose, pink, paper],
        ["fried_livers", hazel, rust, honey],
        ["liver_onion", wood, hazel, wheat],
        ["stewed_tripe", wheat, cedar, cream],
        ["fried_tripe", honey, ginger, cream],
        ["lung_provence", hazel, cedar, olive],
        ["toettchen", cedar, wheat, paper],
        ["scrambledeggsandbrain", wheat, gold, pink],
        ["juice_pulp", ginger, yolk, cream],
        ["almond_pulp", wheat, paper, cedar],
    ],
    (s, c, h) => {
        if (
            ["spaghetti_cooked", "spaghetti_bolognese", "spaghetti_pesto", "noodles_kimchi"].includes(
                currentItem,
            )
        ) {
            ring(15, 18, 10, 5, s);
            ring(15, 15, 9, 4, s);
            for (const [x, y] of [
                [8, 15],
                [14, 12],
                [17, 16],
                [10, 18],
            ]) {
                oval(x + 2, y, 4, 2, c);
                oval(x + 2, y, 2, 1, s);
                trail(cream, x - 2, y, x, y - 2, x + 3, y - 2, x + 5, y - 1);
            }
            line(19, 17, 23, 20, c, 2);
            trail(cream, 19, 17, 23, 20, 21, 21);
            flecks(h, [
                [11, 13, 2],
                [14, 15, 3],
                [18, 14, 2],
                [12, 18, 2],
                [18, 19, 2],
            ]);
            return;
        }
        if (
            [
                "veggy_salad",
                "rehydrated_veggy",
                "dried_salad",
                "nopalitos",
                "veggy_cooked",
                "samhap",
            ].includes(currentItem)
        ) {
            for (const [x, y] of [
                [11, 14],
                [17, 13],
                [22, 16],
                [9, 19],
                [15, 19],
                [20, 20],
            ]) {
                ring(x, y, 4, 3, s);
                oval(x - 1, y - 1, 3, 2, c);
                line(x - 2, y - 1, x + 1, y + 1, lichen);
            }
            for (const [x, y] of [
                [13, 12],
                [16, 16],
                [9, 18],
                [20, 18],
            ])
                r(x, y, 3, 2, h);
            return;
        }
        if (
            [
                "beans_cooked",
                "deluxe_beans",
                "deluxe_veggy_beans",
                "lentils_cooked",
                "cracklins",
                "macaroni_cooked",
                "macaroni_helper",
            ].includes(currentItem)
        ) {
            for (const [x, y] of [
                [13, 12],
                [19, 13],
                [9, 15],
                [15, 16],
                [22, 17],
                [11, 20],
                [18, 21],
            ]) {
                ring(x, y, 3, 2, s);
                oval(x - 1, y - 1, 2, 1, c);
                dash(x - 2, y - 2, 2, h);
            }
            return;
        }
        if (
            [
                "sashimi",
                "stewed_tripe",
                "fried_tripe",
                "fried_livers",
                "liver_onion",
                "toettchen",
                "burdock_cooked",
                "burdock_fried",
            ].includes(currentItem)
        ) {
            for (const [x, y] of [
                [7, 16],
                [12, 18],
                [17, 20],
            ]) {
                rod(x, y, x + 5, y - 9, s, 5);
                line(x, y, x + 5, y - 9, c, 4);
                line(x, y + 1, x + 5, y - 8, h);
                dash(x + 2, y - 1, 3, h);
            }
            return;
        }
        ring(15, 19, 10, 4, s);
        ring(15, 16, 8, 5, s);
        oval(15, 18, 9, 4, c);
        for (const [x, y] of [
            [8, 17],
            [11, 13],
            [16, 12],
            [20, 14],
            [14, 16],
            [19, 17],
            [10, 20],
            [16, 20],
            [21, 19],
        ]) {
            oval(x, y, 2, 1, c);
            dash(x - 1, y - 1, 2, h);
            dash(x, y + 1, 2, s);
        }
        dash(13, 12, 3, paper);
        dash(8, 16, 2, bone);
        if (["bibimbap", "deluxe_rice_kimchi"].includes(currentItem)) {
            ring(15, 15, 5, 3, paper);
            oval(15, 15, 3, 2, yolk);
            dash(13, 14, 3, bone);
        }
    },
);
variations(
    [
        ["salsify_omelette", gold, honey, wheat],
        ["wild_veggy_omelette", gold, yolk, moss],
        ["mushroom_omelette", gold, honey, cedar],
        ["spanish_omelette", yolk, ginger, red],
        ["buchimgae_veggy", honey, cedar, leaf],
        ["lasagne", wheat, ginger, rose],
    ],
    (c, s, h) => {
        ring(15, 18, 10, 5, s);
        oval(15, 18, 9, 4, h);
        ring(15, 15, 10, 5, c);
        oval(15, 14, 8, 3, c);
        flecks(h, [
            [9, 14, 2],
            [12, 12],
            [15, 16, 2],
            [18, 13],
            [21, 15, 2],
        ]);
        dash(13, 11, 5, cream);
    },
);
variations(
    [
        ["kebab", cedar, hazel, moss],
        ["kebab_veggy", moss, leaf, amber],
        ["kebab_meat", rust, bark, honey],
    ],
    (c, s, h) => {
        rod(4, 25, 26, 5, wheat, 1);
        for (let i = 0; i < 4; i++) {
            const x = 6 + 4 * i,
                y = 18 - 4 * i;
            panel(x, y, 7, 6, i === 1 ? h : c, h, s);
        }
    },
);
variations(
    [
        ["sushi_fishroll", pink, herb],
        ["sushi_veggyroll", moss, leaf],
        ["sushi_meatroll", red, metal],
        ["onigiri", slate, cold],
        ["pelmeni", wheat, cream],
    ],
    (f, s) => {
        for (const [x, y] of [
            [11, 17],
            [20, 14],
            [18, 21],
        ]) {
            ring(x, y, 5, 4, s);
            ring(x, y - 2, 5, 3, paper);
            oval(x, y - 2, 2, 2, f);
            dash(x - 1, y - 3, 2, bone);
        }
    },
);
variations(
    [
        ["cloutie_dumpling", honey, hazel, wheat],
        ["meat_aspic", cedar, cocoa, pink],
        ["veggy_aspic", lichen, olive, moss],
        ["sourdough_young_uncovered", cream, honey, paper],
        ["sourdough_split_uncovered", wheat, honey, paper],
        ["sourdough_starter_uncovered", wheat, cedar, bone],
        ["slime_scrap", teal, jade, blue],
    ],
    (c, s, h) => {
        ring(15, 18, 9, 5, s);
        ring(15, 15, 7, 5, c);
        oval(15, 18, 8, 3, c);
        dash(11, 12, 5, h);
        flecks(s, [
            [10, 17],
            [14, 15, 2],
            [19, 13],
            [21, 18],
            [17, 20],
        ]);
        flecks(h, [
            [13, 18],
            [18, 16, 2],
            [9, 15],
        ]);
    },
);
variations(
    [
        ["pecan", cedar, hazel, wheat],
        ["pecan_roasted", hazel, bark, honey],
        ["walnut", honey, cedar, cream],
        ["walnut_roasted", cedar, wood, honey],
        ["chestnut", rust, wood, wheat],
        ["chestnut_roasted", rust, cocoa, amber],
        ["hazelnut", wheat, hazel, cream],
        ["hazelnut_roasted", honey, hazel, wheat],
        ["hickory_nut", olive, hazel, wheat],
        ["hickory_nut_roasted", hazel, wood, wheat],
        ["acorn_roasted", cedar, wood, cream],
        ["acorns_cooked", cedar, hazel, honey],
        ["coffee_pod", wood, bark, cedar],
    ],
    (c, s, h) => {
        for (let [x, y] of [
            [15, 12],
            [10, 19],
            [21, 18],
        ]) {
            ring(x, y, 4, 4, s);
            oval(x, y - 1, 3, 3, c);
            trail(h, x - 2, y, x - 2, y - 2, x, y - 3);
            line(x + 1, y - 3, x, y + 2, s);
            dash(x - 2, y + 3, 5, h);
        }
    },
);
variations(
    [
        ["wild_herbs", pine, moss, lichen],
        ["thyme", leaf, olive, moss],
        ["dogbane", pine, leaf, cream],
        ["grass", moss, olive, lichen],
        ["underbrush", olive, leaf, cedar],
        ["tobacco_raw", olive, pine, honey],
        ["bee_balm", pine, leaf, rose],
        ["buckwheat", wheat, pine, cream],
        ["mugwort", jade, herb, mint],
        ["raw_dandelion", leaf, moss, yolk],
        ["coca_leaf", jade, pine, lichen],
        ["canola", moss, leaf, gold],
        ["fiddlehead_raw", pine, herb, moss],
        ["wheat", honey, cedar, gold],
        ["oats", wheat, olive, cream],
        ["cotton_boll", silver, leaf, cold],
        ["meat_frond", rose, plum, pink],
        ["leech_flower", berry, wine, cream],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [7, 11],
            [16, 7],
            [23, 12],
        ]) {
            rod(14, 23, x, y, s, 1);
            line(14, 21, x, y, c);
            let u = Math.round((14 + x) / 2),
                v = Math.round((22 + y) / 2);
            line(u, v, u - 4, v - 3, c, 2);
            line(u, v, u + 3, v - 3, s, 2);
            ring(x, y, 2, 3, c);
            dash(x - 1, y - 1, 3, h);
            dot(x, y + 1, h);
        }
        dash(12, 22, 5, lichen);
    },
);
variations(
    [
        ["rice_bran", honey, wheat],
        ["tacoma_keene_bean_seed", rust, cream],
        ["mushroom_culture", silver, wheat],
        ["mushroom_morel_culture", wheat, cedar],
    ],
    (c, h) => {
        for (const [x, y] of [
            [7, 15],
            [12, 13],
            [18, 12],
            [21, 16],
            [11, 20],
            [18, 20],
            [14, 16],
        ]) {
            ring(x, y, 2, 1, c);
            dash(x - 1, y, 2, h);
            dot(x + 1, y - 1, paper);
        }
    },
);

// Survival supplies, animal products and monster salvage. Keep anatomy stylized.
variations(
    [
        ["hide_bag", cedar, honey, wood],
        ["hide_tainted_bag", plum, lilac, leaf],
    ],
    (c, h, s) => {
        rod(9, 12, 12, 7, c, 2);
        rod(12, 7, 18, 7, s, 2);
        rod(18, 7, 21, 11, c, 2);
        panel(6, 11, 20, 14, c, h, s);
        poly(ink, 7, 12, 25, 12, 22, 18, 13, 21, 8, 18);
        poly(c, 7, 12, 24, 12, 21, 17, 13, 20, 8, 17);
        trail(h, 9, 13, 10, 17, 15, 18, 21, 16);
        tile(14, 16, 5, 5, h);
        dash(15, 18, 2, s);
    },
);
variations(
    [
        ["raw_leather", cedar, honey, wood],
        ["raw_tainted_leather", olive, moss, plum],
        ["raw_hleather", pink, wheat, wine],
        ["raw_fur", mushroom, wheat, bark, 1],
        ["raw_tainted_fur", plum, olive, leaf, 1],
        ["raw_hfur", wood, honey, rose, 1],
        ["meat_bark", plum, blue, wine, 2],
        ["cardboard", wheat, cream, cedar, 3],
    ],
    (c, h, s, fringe) => {
        if (fringe === undefined || fringe === 1) {
            poly(ink, 5, 7, 11, 9, 16, 6, 21, 9, 27, 7, 24, 15, 27, 23, 21, 22, 16, 26, 11, 22, 5, 24, 8, 16);
            poly(s, 6, 8, 11, 10, 16, 7, 21, 10, 26, 8, 23, 15, 26, 22, 21, 21, 16, 25, 11, 21, 6, 23, 9, 16);
            poly(c, 7, 9, 11, 11, 16, 8, 21, 11, 25, 9, 22, 15, 24, 20, 20, 19, 16, 23, 11, 19, 7, 20, 10, 15);
            trail(h, 8, 10, 11, 12, 16, 9, 21, 12, 24, 10);
            trail(s, 13, 15, 16, 16, 19, 15);
            if (fringe === 1) for (const x of [10, 14, 18, 22]) line(x, 14, x - 1, 17, h);
            return;
        }
        poly(ink, 4, 12, 17, 7, 26, 10, 28, 19, 15, 25, 4, 22);
        poly(s, 5, 13, 17, 8, 25, 11, 27, 19, 15, 24, 5, 21);
        poly(c, 5, 12, 18, 8, 25, 11, 24, 17, 14, 21, 5, 19);
        trail(h, 6, 13, 17, 9, 23, 11);
        trail(h, 6, 20, 14, 22, 24, 18);
        line(12, 11, 20, 18, s);
        if (fringe === 2) trail(h, 9, 17, 12, 15, 15, 16, 17, 13, 22, 14);
        if (fringe === 3) for (let j = 0; j < 5; j++) line(7 + 3 * j, 13 - j, 11 + 3 * j, 18 - j, s);
    },
);
item("stick_fiber", () => {
    rod(5, 22, 24, 7, pine, 3);
    line(5, 23, 24, 8, lichen);
    rod(12, 17, 10, 12, moss, 1);
    trail(moss, 19, 14, 26, 13, 28, 10);
    trail(olive, 13, 18, 18, 17, 25, 18);
});
variations(
    [
        ["fat", cream, wheat, bone],
        ["human_fat", paper, pink, bone],
        ["fat_tainted", moss, olive, paper],
        ["mutant_fat", lilac, plum, bone],
        ["mutant_human_fat", pink, grape, cream],
        ["sweetbread", pink, rose, wheat],
        ["sweetbread_cooked grilled_sweetbread", wheat, cedar, bone],
        ["mutant_bug_organs", moss, plum, mint],
        ["foie_gras", wheat, hazel, pink],
        ["leverpostej", honey, mushroom, wheat],
    ],
    (c, s, h) => {
        for (const [x, y, w] of [
            [10, 17, 5],
            [16, 14, 5],
            [21, 17, 4],
            [14, 20, 5],
        ]) {
            ring(x, y, w, 4, s);
            oval(x - 1, y - 1, w - 1, 3, c);
            dash(x - 3, y - 2, 3, h);
        }
    },
);
variations(
    [
        ["lung", pink, berry, cream],
        ["mutant_bug_lungs", moss, plum, lichen],
        ["lung_cooked", wheat, wood, honey],
        ["liver", berry, wine, pink],
        ["liver_cooked", cedar, bark, honey],
    ],
    (c, s, h) => {
        rod(15, 7, 16, 15, s, 2);
        ring(11, 16, 5, 7, s);
        ring(21, 17, 4, 6, s);
        oval(10, 15, 4, 6, c);
        oval(20, 16, 3, 5, c);
        trail(h, 8, 16, 10, 11, 13, 13);
        dash(18, 14, 3, h);
    },
);
variations(
    [
        ["brain", pink, berry, cream],
        ["human_brain_embalmed", silver, teal, cold],
        ["brain_cooked", wheat, cedar, paper],
        ["fried_brain", honey, hazel, gold],
    ],
    (c, s, h) => {
        ring(15, 16, 9, 7, s);
        for (let [x, y] of [
            [10, 14],
            [14, 12],
            [20, 13],
            [10, 19],
            [14, 18],
            [20, 18],
        ]) {
            oval(x, y, 4, 3, c);
            trail(s, x - 2, y + 1, x - 2, y - 1, x, y - 1, x + 1, y);
            dash(x - 2, y - 2, 3, h);
        }
        line(16, 10, 17, 21, s);
    },
);
variations(
    [
        ["flesh_golem_heart", berry, wine, pink],
        ["jabberwock_heart", plum, wine, lilac],
        ["jabberwock_heart_desiccated", hazel, wood, moss],
    ],
    (c, s, h) => {
        rod(17, 11, 22, 7, c, 2);
        rod(15, 12, 12, 7, s, 2);
        ring(13, 15, 6, 5, s);
        ring(19, 16, 5, 5, s);
        poly(s, 9, 16, 23, 17, 18, 25, 14, 23);
        oval(12, 14, 5, 4, c);
        oval(18, 15, 5, 4, c);
        poly(c, 10, 16, 22, 16, 17, 23);
        trail(h, 9, 14, 10, 12, 14, 12);
        line(18, 13, 19, 17, s);
    },
);
variations(
    [
        ["arm", grape, plum, pink, true],
        ["leg", mushroom, wine, lilac, false],
    ],
    (c, s, h, arm) => {
        rod(18, 7, 16, 14, s, 6);
        rod(16, 14, 8, 19, s, 5);
        line(19, 8, 17, 14, c, 3);
        line(16, 15, 8, 20, c, 3);
        line(18, 9, 17, 12, h);
        line(11, 18, 15, 16, h);
        if (arm) {
            ring(8, 21, 3, 3, c);
            for (let j = 0; j < 3; j++) rod(6 + j * 2, 22, 4 + j * 2, 24 + (j % 2), s, 1);
        } else {
            rod(6, 15, 8, 21, c, 4);
            dash(6, 16, 3, h);
        }
    },
);
item("fetus", () => {
    // The folded outline carries the mutant palette.
    ring(15, 16, 7, 8, plum);
    oval(14, 15, 6, 7, grape);
    ring(13, 12, 5, 5, lilac);
    oval(15, 17, 4, 2, plum);
    line(13, 18, 17, 16, pink, 2);
    trail(lilac, 20, 16, 19, 20, 15, 22, 12, 21);
});
variations(
    [
        ["assorted_bugs", pine, olive, lichen],
        ["assorted_bugs_fried", cedar, hazel, honey],
    ],
    (c, s, h) => {
        for (const [x, y] of [
            [9, 16],
            [17, 12],
            [19, 20],
        ]) {
            for (let j = -2; j < 4; j += 2) rod(x - 3, y + j, x + 3, y + j, s, 1);
            ring(x, y, 2, 3, c);
            dash(x - 1, y - 2, 2, h);
            r(x, y, 1, 3, s);
        }
    },
);
variations(
    [
        ["clam", silver, slate, paper],
        ["clam_fried", honey, cedar, gold],
    ],
    (c, s, h) => {
        ring(15, 17, 9, 6, s);
        ring(15, 14, 9, 5, c);
        for (let j = 0; j < 5; j++) line(8 + j * 4, 13 - (j % 2), 15, 19, h);
        dash(8, 19, 14, ink);
        dash(10, 21, 9, h);
    },
);
variations(
    [
        ["sausage_casings", wheat, honey, paper],
        ["sausage_casings_plastic", blue, slate, cold],
    ],
    (c, s, h) => {
        ring(15, 17, 10, 6, s);
        oval(15, 16, 9, 5, c);
        oval(15, 16, 6, 3, s);
        oval(15, 16, 4, 2, ink);
        rod(15, 21, 24, 19, c, 2);
        dash(12, 12, 6, h);
        dash(17, 21, 4, h);
    },
);
variations(
    [
        ["feces_bird", mushroom, silver],
        ["feces_cow", wood, hazel],
        ["feces_dog", hazel, cedar],
        ["feces_manure", olive, wood],
        ["feces_roach", dark, metal],
    ],
    (s, c) => {
        for (const [x, y, a] of [
            [10, 20, 4],
            [20, 21, 5],
            [14, 16, 4],
            [18, 16, 3],
            [13, 13, 2],
        ]) {
            ring(x, y, a, 2, s);
            dash(x - a + 1, y - 1, a + 1, c);
        }
    },
);

const liquidKeys = entries.filter((e) => fluids.has(e.fg.slice(7))).flatMap((e) => e.id);
console.log(liquidKeys.length, "liquid IDs");
writeFileSync(new URL("entries.json", out), JSON.stringify(entries, null, 2) + "\n");
const cols = 16;
function sample(sprites, name) {
    const proof = blank(cols * 32, Math.ceil(sprites.length / cols) * 32, deep);
    for (const [n, sprite] of sprites.entries()) {
        for (let y = 0; y < 32; y++)
            for (let x = 0; x < 32; x++) {
                const c = (n + Math.floor(n / cols)) % 2 === 0 ? "#264352" : "#334f4f";
                proof[Math.floor(n / cols) * 32 + y][(n % cols) * 32 + x] = blend(c, sprite[y][x]);
            }
    }
    png(new URL(name, import.meta.url), proof, 2);
}
sample(sprites, "./sample.png");
sample(study, "./vessel-study.png");
console.log(study.length, "vessels replaced");
console.log(entries.length, "images", entries.flatMap((e) => e.id).length, "names");

// Shipped vessel corrections are deliberately excluded from the new IDs and proof.
const corrections = new URL("./corrections/", import.meta.url);
mkdirSync(corrections, { recursive: true });
const replacementEntries = [],
    replacementSprites = [];
for (const [id, c, s, h, form] of [
    ["water", sky, slate, blue, "thin"],
    ["water_clean", teal, sky, cold, "thin"],
    ["disinfectant", blue, slate, cold, "thick"],
    ["chem_hydrogen_peroxide", silver, slate, cold, "foam"],
]) {
    grid = blank(32, 32);
    spill(id, c, s, h, form);
    const fg = "pantry_" + id;
    replacementEntries.push({ id, fg, rotates: false });
    replacementSprites.push(grid);
    png(new URL(fg + ".png", corrections), grid);
}
writeFileSync(new URL("entries.json", corrections), JSON.stringify(replacementEntries, null, 2) + "\n");
sample(replacementSprites, "./corrections.png");
