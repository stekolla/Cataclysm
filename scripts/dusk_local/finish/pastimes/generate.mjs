// Dusk, 32px. Run from the checkout root.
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
function pip(x, y, c = gold) {
    r(x, y, 3, 3, ink);
    dash(x, y, 2, c);
}

const tiles = [];
const images = [];

function ground(id, draw) {
    grid = blank(32, 32);
    oval(16, 25, 10, 2, "#08192272");
    draw();
    if (!grid.some((row) => row.some(Boolean))) {
        throw new Error("Empty sprite " + id);
    }
    const name = "pastimes_" + id;
    png(new URL(name + ".png", out), grid);
    images.push(grid);
    tiles.push({ id, rotates: false, fg: name });
}

function finish(columns) {
    writeFileSync(new URL("entries.json", out), JSON.stringify(tiles, null, 2) + "\n");
    const proof = blank(columns * 32, Math.ceil(images.length / columns) * 32, deep);
    for (const [index, image] of images.entries()) {
        const row = Math.floor(index / columns);
        const column = index % columns;
        const backdrop = (row + index) % 2 ? "#345262" : "#5b6969";
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                proof[row * 32 + y][column * 32 + x] = blend(backdrop, image[y][x]);
            }
        }
    }
    png(new URL("../sample.png", out), proof, 3);
    console.log(`pastimes ${images.length} sprites with ${tiles.length} keys`);
}

const wood="#ab6943",oak="#71412f",steel="#72969c",iron="#2f4d60",cherry="#c34f42",plum="#985670";
function bevel(x,y,X,Y,w,base,hi,s=ink){
    line(x,y,X,Y,s,w);line(x+1,y+1,X+1,Y+1,base,w-2);
    if(hi)line(x+1,y+1,X+1,Y+1,hi);
}
function rim(x,y,a,b,c,h=bone){oval(x,y,a,b,ink);oval(x,y,a-1,b-1,c);dash(x-a+2,y-b+2,Math.max(1,a-1),h)}
const steel2="#476375", ash="#9a9d94", tan="#dcad73", ceramic="#ddded1", sage="#7f9972", grape="#754459";
function tab(x,y,w,c,glint=silver){tile(x,y,w,4,c);dash(x+1,y+1,w-2,glint)}
function eyelet(x,y,c=amber){r(x,y,3,3,ink);r(x+1,y+1,1,1,c)}

// Ground items use the same restrained materials and one-pixel highlights as Dusk furnishings.
function cabinet(x, y, w, h, face, highlight) {
    panel(x, y, w, h, face, highlight, iron);
    dash(x + 2, y + h - 3, w - 5, deep);
}
ground("arcade", () => {
    poly(ink, 7, 27, 7, 7, 10, 3, 23, 3, 26, 7, 23, 17, 26, 26, 23, 28);
    poly(plum, 8, 26, 8, 8, 11, 4, 22, 4, 24, 7, 21, 17, 24, 25, 21, 27);
    tab(9, 5, 15, steel2, blue);
    panel(10, 9, 12, 8, iron, steel, deep);
    dash(12, 11, 8, teal);
    trail(cold, 13, 14, 15, 13, 17, 14, 19, 12);
    panel(8, 17, 16, 5, slate, silver, iron);
    r(11, 16, 2, 3, gold);
    dash(16, 19, 4, red);
    r(13, 23, 5, 3, deep);
});
ground("pinball", () => {
    for (const [x, y] of [[6, 20], [12, 21], [21, 16], [25, 18]]) {
        capsLeg(x, y);
    }
    panel(17, 4, 11, 13, grape, plum, iron);
    dash(18, 6, 8, gold);
    rim(22, 10, 3, 3, red, bone);
    poly(ink, 4, 16, 17, 12, 27, 15, 25, 21, 5, 24);
    poly(rust, 5, 16, 17, 13, 26, 15, 23, 20, 6, 23);
    poly(deep, 7, 17, 18, 14, 24, 16, 22, 19, 7, 22);
    trail(teal, 8, 19, 12, 17, 18, 17, 21, 16);
    pip(15, 17);
    r(9, 19, 2, 2, red);
});
function capsLeg(x, y) {
    line(x, y, x - 1, y + 6, ink, 4);
    line(x + 1, y + 1, x, y + 6, steel, 2);
}
ground("ballmachine", () => {
    rim(9, 23, 5, 5, slate, steel);
    rim(22, 24, 4, 4, slate, steel);
    cabinet(7, 12, 19, 11, iron, cold);
    poly(ink, 11, 4, 25, 4, 22, 14, 14, 14);
    poly(steel2, 12, 5, 24, 5, 21, 13, 15, 13);
    for (let i = 0; i < 3; i++) rim(14 + i * 3, 7 + (i % 2) * 3, 2, 2, moss, bone);
    rim(8, 15, 5, 4, slate, silver);
    oval(7, 15, 2, 2, deep);
    dash(14, 17, 8, teal);
});
ground("strippole", () => {
    rim(9, 23, 7, 4, slate, silver);
    rim(24, 8, 4, 3, iron, steel);
    bevel(8, 22, 24, 8, 6, steel, cold);
    dash(6, 24, 6, deep);
});
ground("table_roul", () => {
    capsLeg(8, 18);
    capsLeg(16, 20);
    capsLeg(24, 16);
    rim(16, 15, 13, 8, oak, tan);
    rim(16, 13, 12, 6, pine, moss);
    rim(11, 13, 5, 4, rust, gold);
    rim(11, 12, 3, 2, deep, silver);
    r(10, 12, 2, 2, cherry);
    for (let i = 0; i < 6; i++) r(16 + (i % 3) * 3, 11 + Math.floor(i / 3) * 2, 2, 1, i % 2 ? red : bone);
});
ground("billybass", () => {
    panel(3, 8, 26, 15, wood, tan, oak);
    for (let x of [5, 25]) eyelet(x, 10, steel);
    poly(ink, 5, 20, 9, 12, 19, 10, 24, 8, 28, 12, 24, 16, 27, 20, 20, 19, 11, 22);
    poly(sage, 6, 19, 10, 13, 20, 11, 24, 9, 27, 12, 23, 16, 25, 19, 19, 18, 11, 21);
    trail(lichen, 7, 18, 13, 18, 20, 15, 24, 12);
    r(11, 14, 2, 2, ink);
    dash(8, 17, 3, deep);
});
for (const [id, checker] of [["chess", false], ["checkers", true]]) {
    ground(id, () => {
        panel(5, 6, 22, 21, oak, wood, deep);
        for (let y = 0; y < 4; y++) {
            for (let x = 0; x < 4; x++) {
                r(7 + x * 4, 8 + y * 4, 4, 4, (x + y) % 2 ? wood : tan);
            }
        }
        if (checker) {
            rim(11, 13, 3, 2, cherry, red);
            rim(20, 19, 3, 2, iron, silver);
        } else {
            r(10, 10, 2, 7, bone);
            dash(8, 12, 6, bone);
            dash(8, 17, 6, ink);
            r(20, 16, 3, 5, ink);
            dash(19, 21, 5, deep);
        }
        dash(12, 25, 7, gold);
    });
}
function gameBox(id, palette, emblem) {
    const [face, light, shade] = palette;
    ground(id, () => {
        panel(4, 7, 24, 18, face, light, shade);
        tile(6, 9, 20, 12, shade);
        emblem();
        dash(7, 22, 8, light);
        dash(21, 22, 4, shade);
    });
}
gameBox("pictionary", [pine, moss, deep], () => {
    poly(bone, 8, 18, 12, 11, 21, 12, 23, 19);
    bevel(11, 19, 22, 11, 4, red, amber);
});
gameBox("monopoly", [cherry, red, oak], () => {
    poly(bone, 8, 18, 13, 11, 20, 12, 23, 18);
    poly(pine, 11, 17, 15, 13, 20, 16);
    dash(10, 18, 12, moss);
});
gameBox("dnd", [rust, amber, grape], () => {
    poly(amber, 8, 17, 15, 10, 22, 15, 19, 20, 12, 20);
    poly(gold, 11, 16, 15, 11, 19, 16);
    trail(oak, 10, 17, 19, 17, 15, 12);
    dash(14, 14, 2, bone);
});
gameBox("g_warhammer", [plum, red, deep], () => {
    bevel(9, 19, 22, 10, 5, slate, cold);
    bevel(10, 13, 20, 20, 5, rust, amber);
    dash(9, 19, 13, slate);
});
gameBox("g_warhammer40k", [slate, teal, deep], () => {
    poly(teal, 9, 19, 12, 14, 14, 15, 16, 10, 18, 15, 21, 14, 23, 19);
    dash(13, 17, 7, blue);
});
gameBox("catan", [wood, gold, iron], () => {
    poly(tan, 8, 19, 8, 14, 11, 12, 15, 15, 19, 11, 22, 13, 23, 19);
    poly(pine, 8, 19, 14, 16, 23, 19);
    poly(bone, 15, 17, 18, 13, 21, 17);
    r(17, 17, 4, 2, rust);
});
gameBox("battleship", [teal, blue, deep], () => {
    poly(slate, 7, 16, 25, 16, 20, 20, 11, 20);
    r(13, 13, 7, 4, silver);
    dash(16, 12, 7, steel);
    r(15, 10, 2, 3, red);
    dash(8, 20, 14, teal);
});
gameBox("clue", [grape, plum, oak], () => {
    rim(15, 14, 5, 4, steel, silver);
    oval(15, 14, 3, 2, iron);
    bevel(18, 17, 22, 20, 4, rust, tan);
});
ground("cards_magic", () => {
    poly(ink, 4, 10, 15, 4, 22, 18, 11, 26);
    poly(rust, 5, 10, 14, 5, 21, 18, 11, 24);
    panel(12, 8, 14, 18, slate, steel, deep);
    poly(gold, 15, 19, 16, 14, 16, 11, 20, 15, 23, 12, 23, 18, 21, 21);
    dash(17, 17, 5, rust);
    dash(17, 23, 5, cold);
});
function ember(id, color, trim, width, covered) {
    ground(id, () => {
        bevel(6, 22, 23, 14, width, color, trim);
        bevel(5, 22, 9, 20, width - 1, covered, bone);
        rim(24, 14, 3, 3, rust, red);
        r(24, 13, 1, 1, gold);
        trail("#b6d0ca99", 25, 11, 26, 8, 24, 6, 25, 3, 28, 2);
        dash(23, 6, 2, "#d6eae360");
    });
}
ember("cig_lit", ceramic, bone, 4, tan);
ember("cigar_lit", oak, tan, 7, rust);
ember("blunt_lit", sage, moss, 6, wood);
ember("joint_lit", ash, silver, 5, ceramic);
ground("clay_pot_flower", () => {
    poly(ink, 6, 11, 26, 11, 23, 27, 10, 27);
    poly(rust, 7, 13, 25, 13, 22, 26, 11, 26);
    trail(tan, 9, 14, 11, 22, 13, 24);
    rim(16, 11, 11, 5, wood, amber);
    rim(16, 10, 9, 3, oak, tan);
    oval(16, 11, 6, 1, deep);
    dash(16, 24, 5, oak);
});
ground("railroad_track_small", () => {
    for (let i = 0; i < 5; i++) bevel(4 + i * 3, 20 - i * 4, 18 + i * 3, 26 - i * 4, 5, oak, tan);
    for (const [x, y] of [[3, 22], [16, 26]]) bevel(x, y, x + 12, y - 17, 5, steel, cold);
    dash(10, 14, 3, iron);
});
ground("movie_poster", () => {
    panel(6, 5, 20, 22, cherry, amber, oak);
    tile(8, 7, 16, 15, iron);
    rim(17, 12, 5, 4, red, amber);
    poly(deep, 9, 19, 14, 14, 17, 17, 19, 12, 23, 19, 23, 21, 9, 21);
    dash(10, 23, 12, gold);
    dash(11, 25, 9, amber);
});
ground("necropolis_leaflet", () => {
    poly(ink, 3, 10, 12, 6, 20, 8, 28, 5, 29, 22, 21, 26, 12, 23, 4, 27);
    poly(ceramic, 4, 11, 12, 7, 20, 9, 27, 6, 28, 21, 21, 25, 12, 22, 5, 26);
    line(12, 8, 12, 22, blue);
    line(20, 9, 21, 24, blue);
    trail(rust, 7, 14, 12, 12, 16, 13, 24, 10);
    trail(teal, 10, 18, 17, 17, 17, 20, 24, 18, 24, 15);
    r(18, 17, 2, 2, iron);
    dash(6, 22, 4, steel);
});
ground("scorecard", () => {
    panel(6, 6, 20, 21, bone, ceramic, steel2);
    tab(7, 7, 18, teal, blue);
    for (let i = 0; i < 5; i++) {
        dash(9, 12 + i * 2, 14, i % 2 ? gold : steel);
        r(19, 12 + i * 2, 1, 1, cherry);
    }
    dash(9, 23, 9, slate);
});
ground("pool_ball", () => {
    rim(16, 17, 10, 10, slate, teal);
    rim(16, 16, 8, 8, deep, slate);
    rim(15, 15, 5, 4, ceramic, bone);
    r(14, 13, 3, 5, ink);
    r(15, 14, 1, 1, bone);
    r(15, 16, 1, 1, bone);
});
ground("plastic_bag_vac", () => {
    poly(ink, 3, 11, 10, 6, 24, 6, 28, 10, 26, 23, 20, 27, 8, 25, 4, 21);
    poly(slate, 4, 11, 10, 7, 24, 7, 27, 10, 25, 22, 20, 26, 9, 24, 5, 21);
    poly(teal, 5, 13, 9, 9, 22, 9, 25, 13, 23, 22, 19, 24, 10, 22);
    poly("#ae553cbb", 7, 17, 10, 12, 20, 11, 23, 16, 20, 22, 11, 21);
    trail(cold, 10, 8, 23, 8, 25, 10);
    trail(blue, 6, 14, 8, 16, 8, 21, 13, 23);
    dash(17, 20, 6, steel);
    dash(15, 13, 6, ceramic);
    dash(18, 14, 2, bone);
});
// This copy-from helper is covered by an existing sandwich if it is ever displayed.
tiles.push({ id: "sandwich_generic", rotates: false, fg: "pantry_sandwich_okay" });

finish(7);
