 // Cataclysm: Fault Lines. Dusk shields, packs and protective equipment.
import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out,{recursive:true});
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


const inks={
    denim:["#486a92","#8cb4ce","#28445b"], brick:["#b45a44","#ef9d68","#633443"],
    clay:["#936249","#d79663","#4b3339"], sand:["#b99268","#f0ce92","#705343"],
    forest:["#698363","#b2c680","#354c46"], steel:[slate,teal,"#203948"],
    night:["#344354","#64808b","#192938"], smoke:["#71858b","#bbc9c2","#374c5c"],
    linen:["#c5d6cb",bone,"#79939a"], sea:["#47838e","#87cabc","#264756"],
    grape:["#8c5e7f","#dd97a0","#4f364f"], sun:["#d98742",gold,"#874b3a"],
    red:["#bd5041","#fb8a63","#712e3e"], pine:["#42624d","#9eb575","#283c37"],
    plum:["#754158","#d48280","#412c43"], stone:["#777477","#bbb29d","#444552"]
};
const tiles=[], images=[], compiled=new Map();
const stem='fittings';
const asList=keys=>Array.isArray(keys)?keys:keys.trim().split(/ +/);
function add(names,draw,spec={}){
    const ids=asList(names);
    grid=blank(32,32);ox=0;oy=0;
    draw();
    const content=JSON.stringify(grid);
    if(!grid.some(row=>row.some(Boolean)))throw Error(names);
    let fg=compiled.get(content);
    if(!fg){
        fg=stem+"_"+ids[0];
        png(new URL(fg+".png",out),grid);
        compiled.set(content,fg);images.push(grid);
    }
    tiles.push({id:ids.length===1?ids[0]:ids,fg,rotates:false,...spec});
}
function finish(columns=10){
    writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
    const proof=blank(columns*32,Math.ceil(images.length/columns)*32,deep);
    for(const [n,art] of images.entries())for(let y=0;y<32;y++)for(let x=0;x<32;x++){
        const backdrop=(n+Math.floor(n/columns))%2?"#345262":"#5b6969";
        proof[Math.floor(n/columns)*32+y][n%columns*32+x]=blend(backdrop,art[y][x]);
    }
    png(new URL("../sample.png",out),proof,3);
    console.log(stem,images.length,"unique sprites with",tiles.flatMap(e=>e.id).length,"keys");
}
const contact=()=>oval(16,25,10,2,"#08192272");
const tinted=(pal)=>({H:pal[1],M:pal[0],S:pal[2],I:ink,A:gold});
function ground(names,draw){add(names,()=>{contact();draw()})}

const worn=(ids,draw)=>add(asList(ids).map(i=>"overlay_worn_"+i),draw);
const carry=(ids,draw)=>add(asList(ids).map(i=>"overlay_wielded_"+i),draw);

const supplied = new Set(JSON.parse(readFileSync(new URL("../stock.json",import.meta.url))));
const grip=()=>{r(20,15,4,3,ink);dash(21,16,2,gold)};
const wood="#ab6943",oak="#71412f",steel="#72969c",iron="#2f4d60",cherry="#c34f42",plum="#985670";
function loose(ids,draw,held){
    const list=asList(ids);
    const need=list.filter(k=>!supplied.has(k));
    if(need.length)ground(need,draw);
    const hold=list.filter(k=>!supplied.has("overlay_wielded_"+k));
    if(hold.length && held)carry(hold,()=>{held();grip()});
}
function bevel(x,y,X,Y,w,base,hi,s=ink){
    line(x,y,X,Y,s,w);line(x+1,y+1,X+1,Y+1,base,w-2);
    if(hi)line(x+1,y+1,X+1,Y+1,hi);
}
function rim(x,y,a,b,c,h=bone){oval(x,y,a,b,ink);oval(x,y,a-1,b-1,c);dash(x-a+2,y-b+2,Math.max(1,a-1),h)}
const strut=(x,y,X,Y,mid=wood,light=gold)=>bevel(x,y,X,Y,4,mid,light);
function ticks(x,y,n,cold){
 for(let i=0;i<n;i++)dash(x+i*2,y-i*2,2,cold)
}
// Workshop and camp kit. The overlay intentionally sits across the glove.
const holdBox=(c,h=teal,accent=gold)=>()=>{panel(19,11,10,9,c,h,deep);dash(22,14,5,accent)};
const stickPose=(c,h,cap=steel)=>()=>{strut(16,19,24,11,c,h);line(26,13,29,10,cap,2)};
function loop(x,y,w,h,c=steel,hc=cold){
  oval(x,y,w,h,ink);oval(x,y,w-1,h-1,c);dash(x-w+3,y-h+1,Math.max(1,w-1),hc);oval(x,y,w-3,h-3,deep);
}

const steel2="#476375", gun="#254258",coal="#142b35", brass="#cd8550", ash="#9a9d94",tan="#dcad73",ceramic="#ddded1",sage="#7f9972",grape="#754459";
function lid(x,y,w,c){tile(x,y,w,5,c);dash(x+1,y+1,w-2,silver)}
function hatch(x,y,w,h,c=deep){for(let dx=x;dx<x+w;dx+=3)r(dx,y,1,h,c)}
function tab(x,y,w,c,glint=silver){tile(x,y,w,4,c);dash(x+1,y+1,w-2,glint)}
function striped(x,y,w,h,c=deep){for(let j=0;j<h;j+=3)dash(x,y+j,w,c)}
function eyelet(x,y,c=amber){r(x,y,3,3,ink);r(x+1,y+1,1,1,c)}
function cap(x,y,w,h,c,shine=silver){tile(x,y,w,h,c);dash(x+1,y+1,w-2,shine)}
function beam(x,y,w,h,base=steel2){panel(x,y,w,h,base,silver,deep);eyelet(x+2,y+2);eyelet(x+w-5,y+2)}
function tubing(x,y,w,h,face,hi,lo){panel(x,y,w,h,face,hi,lo);r(x+2,y+2,2,h-5,hi);tab(x-1,y-1,w+2,lo,hi);tab(x-1,y+h-3,w+2,lo,face)}
function triangle(x,y,c){poly(ink,x,y+8,x+5,y-1,x+10,y+8);poly(c,x+1,y+7,x+5,y+1,x+9,y+7);r(x+5,y+3,1,2,ink);r(x+5,y+6,1,1,ink)}
function metalDisk(x,y,n){rim(x,y,n,n,steel,cold);rim(x,y,n-3,n-3,iron,teal)}

// Reuse the pickup drawing at layer scale, dropping the ground contact shadow.
function wearAt(id, draw, x, y, width, height) {
    if (supplied.has("overlay_worn_" + id)) return;
    worn(id, () => {
        const original = grid;
        grid = blank(32, 32);
        draw();
        const object = grid;
        grid = original;
        for (let dy = 0; dy < height; dy++) {
            for (let dx = 0; dx < width; dx++) {
                const color = object[4 + Math.floor(dy * 24 / height)][4 + Math.floor(dx * 24 / width)];
                if (color) r(x + dx, y + dy, 1, 1, color);
            }
        }
    });
}

const charcoal = "#344654";
const honey = "#bc8b54";
function backpack(size, canvas, highlight, accent, straps) {
    const left = size === "giant" ? 4 : size === "hiking" ? 6 : 8;
    const right = 32 - left;
    const top = size === "runner" ? 8 : 5;
    loop(16, 6, 5, 3, iron, highlight);
    panel(left + 1, top, right - left - 2, 27 - top, canvas, highlight, iron);
    const pocket = size === "runner" ? 14 : 17;
    panel(left + 3, pocket, right - left - 6, 26 - pocket, canvas, highlight, iron);
    dash(left + 4, pocket + 3, right - left - 8, deep);
    pip(right - 7, pocket + 3, accent);
    if (straps) {
        line(left + 1, top + 3, left + 1, 23, iron, 2);
        line(right - 3, top + 3, right - 3, 23, iron, 2);
        pip(left + 1, 21, accent);
        pip(right - 3, 21, accent);
    }
    if (size === "hiking") {
        panel(5, 4, 22, 5, sage, tan, deep);
        dash(7, 6, 18, pine);
    }
    if (size === "giant") {
        tab(6, 10, 20, "#755264", tan);
        dash(8, 23, 16, tan);
    }
}
const packs = [
    ["backpack_giant", () => backpack("giant", "#86576d", "#d08f98", gold, true), 3, 8, 17, 17],
    ["survivor_hiking_backpack", () => backpack("hiking", pine, sage, amber, true), 4, 8, 15, 16],
    ["survivor_runner_pack", () => backpack("runner", gun, teal, blue, false), 6, 9, 11, 13],
    ["jerrypack", () => {
        panel(6, 9, 20, 17, "#5e695e", sage, iron);
        tab(10, 5, 13, sage, silver);
        r(13, 6, 6, 2, ink);
        cap(6, 6, 5, 5, rustyOrange, gold);
        trail(ink, 10, 12, 20, 21, 20, 12, 10, 21);
        line(24, 12, 24, 22, tan, 2);
        pip(22, 22, brass);
    }, 4, 9, 14, 15],
    ["makeshift_knapsack", () => {
        poly(ink, 5, 8, 9, 5, 24, 7, 26, 22, 22, 26, 11, 26, 5, 23);
        poly(slate, 6, 9, 9, 7, 23, 8, 24, 22, 21, 25, 11, 25, 6, 22);
        trail(teal, 8, 8, 21, 10, 22, 16, 17, 19);
        dash(9, 12, 14, gun);
        for (const x of [9, 18]) {
            cap(x, 19, 6, 5, gun, slate);
            dash(x, 23, 6, tan);
        }
        trail(tan, 8, 9, 11, 5, 17, 5, 22, 8);
    }, 4, 10, 14, 13],
    ["makeshift_sling", () => {
        poly(ink, 4, 15, 10, 8, 13, 5, 16, 8, 20, 12, 27, 15, 25, 23, 20, 27, 9, 25);
        poly("#b99979", 5, 16, 12, 10, 16, 10, 20, 13, 26, 16, 23, 23, 19, 25, 9, 24);
        line(9, 21, 20, 13, tan, 2);
        trail(oak, 10, 24, 18, 22, 24, 17);
        loop(14, 9, 3, 4, tan, bone);
        dash(12, 10, 5, gold);
    }, 4, 10, 15, 13],
    ["pack_basket", () => {
        poly(ink, 4, 8, 26, 8, 27, 12, 22, 27, 9, 27, 5, 22);
        poly(honey, 6, 10, 25, 10, 25, 14, 21, 25, 10, 25, 7, 22);
        dash(6, 9, 19, tan);
        dash(8, 11, 14, oak);
        for (const y of [14, 18, 22]) dash(9, y, 14, tan);
        for (const x of [10, 15, 20]) {
            r(x, 14, 1, 10, oak);
            r(x + 1, 15, 1, 9, wood);
        }
        trail(oak, 6, 10, 5, 18, 10, 25);
        trail(oak, 24, 10, 26, 16, 22, 25);
    }, 4, 9, 13, 15]
];
const rustyOrange = "#a44e39";
for (const [id, draw, x, y, width, height] of packs) {
    loose(id, draw);
    wearAt(id, draw, x, y, width, height);
}

function shield(profile, face, highlight, shadow, texture) {
    if (profile === "round" || profile === "buckler") {
        const radius = profile === "buckler" ? 8 : 11;
        rim(16, 15, radius, radius, shadow, highlight);
        oval(16, 15, radius - 2, radius - 2, face);
        trail(highlight, 17 - radius, 12, 19 - radius, 10, 16, 16 - radius);
    } else if (profile === "oval") {
        rim(16, 16, 9, 12, shadow, highlight);
        oval(16, 16, 7, 10, face);
        trail(highlight, 9, 15, 11, 9, 15, 6);
    } else if (profile === "riot") {
        poly(ink, 6, 5, 23, 5, 26, 8, 25, 23, 21, 27, 8, 27, 6, 23);
        poly(face, 7, 7, 23, 7, 24, 9, 23, 22, 20, 25, 8, 25, 7, 22);
        trail(highlight, 8, 22, 8, 9, 10, 7, 21, 7);
        r(11, 10, 10, 5, shadow);
        dash(12, 11, 8, highlight);
    } else if (profile === "spike") {
        poly(ink, 4, 9, 9, 4, 22, 4, 28, 9, 25, 20, 16, 28, 7, 21);
        poly(face, 6, 9, 10, 6, 22, 6, 26, 9, 23, 19, 16, 26, 9, 20);
        trail(highlight, 7, 10, 10, 7, 22, 7);
        trail(shadow, 8, 19, 16, 25, 23, 18, 25, 11);
    } else {
        poly(ink, 6, 7, 12, 5, 24, 6, 25, 11, 24, 22, 22, 26, 7, 26, 5, 18);
        poly(face, 7, 9, 12, 7, 23, 8, 23, 21, 21, 24, 8, 24, 7, 18);
        trail(highlight, 7, 17, 8, 9, 12, 7, 22, 8);
        trail(shadow, 9, 23, 21, 23, 23, 20, 23, 11);
        for (const point of [[9, 11], [19, 11], [9, 20], [19, 20]]) eyelet(...point, highlight);
    }
    switch (texture) {
        case "wood":
            for (const x of [11, 15, 19]) r(x, 11, 1, 9, shadow);
            dash(10, 14, 12, shadow);
            break;
        case "fiber":
            for (const y of [15, 18, 21]) {
                for (let x = 11; x < 21; x += 3) r(x + (y % 2), y, 2, 1, shadow);
            }
            break;
        case "scales":
            for (const y of [10, 14, 18, 22]) {
                for (let x = 11; x < 20; x += 4) {
                    dash(x, y, 3, shadow);
                    dash(x + 1, y - 1, 2, highlight);
                }
            }
            break;
        case "weld":
            trail(shadow, 10, 12, 18, 20, 21, 20);
            dash(13, 17, 7, highlight);
            break;
        case "spikes":
            for (const [x, y] of [[11, 10], [20, 10], [16, 17], [13, 22], [20, 21]]) {
                poly(shadow, x - 3, y + 3, x + 3, y + 2, x + 1, y - 3);
                line(x, y, x + 1, y - 2, highlight);
            }
            break;
        default:
            rim(16, 15, profile === "buckler" ? 4 : 5, 4, shadow, highlight);
            dash(14, 14, 3, highlight);
    }
}

const shieldLooks = [
    ["shield_bronze", "round", brass, gold, "#724939", "boss", 15],
    ["shield_targe_wooden", "buckler", wood, tan, oak, "wood", 13],
    ["shield_buckler", "buckler", slate, silver, deep, "boss", 13],
    ["shield_buckler_superalloy", "buckler", steel2, blue, gun, "boss", 13],
    ["carbon_buckler", "buckler", charcoal, teal, gun, "fiber", 13],
    ["carbon_shield", "riot", charcoal, teal, gun, "fiber", 16],
    ["shield_kevlar", "round", "#69725c", sage, oak, "fiber", 15],
    ["shield_kevlar_large", "oval", "#69725c", sage, oak, "fiber", 17],
    ["shield_scute", "oval", "#778265", moss, pine, "scales", 17],
    ["shield_spiked_large", "spike", iron, cold, deep, "spikes", 17],
    ["shield_welded_hard", "welded", charcoal, silver, gun, "weld", 17],
    ["shield_welded_composite", "welded", "#5c6a67", sage, deep, "weld", 17],
    ["shield_welded_superalloy", "welded", slate, blue, gun, "weld", 17]
];
for (const [id, profile, color, highlight, shadow, texture, size] of shieldLooks) {
    const draw = () => shield(profile, color, highlight, shadow, texture);
    loose(id, draw);
    wearAt(id, draw, 4, size > 15 ? 9 : 11, size, size);
}

// Ground artwork follows the same construction across the small and medium
// fit ranges. The monster renderer draws neither pet tack nor armor layers.
function barding(face, highlight, shadow, technique) {
    poly(ink, 4, 14, 7, 8, 12, 6, 15, 9, 24, 9, 27, 12, 28, 21, 23, 25, 20, 20, 12, 21, 9, 25, 5, 23);
    poly(face, 5, 15, 8, 9, 12, 8, 15, 11, 24, 10, 26, 13, 26, 21, 23, 23, 21, 19, 11, 20, 9, 23, 6, 22);
    trail(highlight, 6, 16, 9, 10, 12, 9, 15, 12, 24, 11);
    trail(shadow, 7, 21, 10, 22, 12, 18, 21, 18, 24, 22);
    for (const x of [12, 21]) {
        r(x, 13, 2, 8, shadow);
        pip(x, 19, brass);
    }
    if (technique === "links") {
        for (const y of [13, 16, 19]) {
            for (const x of [7, 11, 15, 19, 23]) {
                dash(x + (y % 2), y, 2, highlight);
                r(x + (y % 2), y + 1, 1, 1, shadow);
            }
        }
    } else if (technique === "bones") {
        trail(ash, 7, 19, 11, 14, 15, 16, 20, 13, 24, 15);
        for (const [x, y] of [[8, 17], [12, 14], [16, 16], [20, 13], [24, 15]]) {
            line(x, y, x - 1, y + 3, bone, 2);
        }
    } else if (technique === "shell") {
        for (const x of [8, 14, 20]) {
            poly(shadow, x - 1, 12, x + 5, 12, x + 4, 16, x + 1, 19, x - 1, 16);
            trail(highlight, x, 13, x + 4, 13, x + 3, 15);
        }
    } else if (technique === "plate") {
        for (const x of [9, 14, 19, 22]) {
            tile(x, 13, 4, 5, shadow);
            dash(x + 1, 14, 2, highlight);
        }
    } else if (technique === "quilt") {
        for (const x of [9, 13, 17, 21, 24]) {
            trail(highlight, x, 13, x + 2, 15, x, 17);
        }
        dash(12, 19, 9, olive);
    } else {
        line(11, 13, 23, 14, highlight, 2);
        dash(15, 16, 7, shadow);
        dash(13, 17, 10, highlight);
    }
}
const olive = "#566452";
const models = [
    ["acidchitin", "#7a847b", blue, "#38575c", "shell", true],
    ["chitin", "#956252", tan, "#55364b", "shell", true],
    ["chainmail", steel2, silver, gun, "links", true],
    ["leatherbone", oak, tan, ink, "bones", true],
    ["superalloy", iron, teal, slate, "plate", true],
    ["plate", steel, cold, deep, "plate", false],
    ["rubber", "#46505d", ash, deep, "sheet", false],
    ["kevlar", "#667650", "#c2c68a", "#343f33", "quilt", false]
];
for (const [model, color, highlight, shadow, technique, sharedSize] of models) {
    const ids = [model + "_armor_medium_quadruped"];
    if (sharedSize) ids.push(model + "_armor_small_quadruped");
    loose(ids, () => barding(color, highlight, shadow, technique));
}

loose("saddlebag_small_quadruped", () => {
    trail(ink, 4, 13, 13, 7, 21, 7, 27, 13);
    trail(tan, 5, 13, 13, 8, 21, 8, 26, 13);
    for (const x of [4, 17]) {
        panel(x, 12, 11, 12, wood, tan, oak);
        tab(x, 12, 11, oak, tan);
        pip(x + 4, 17, brass);
    }
});

loose("stab_plate", () => {
    poly(ink, 5, 12, 11, 6, 22, 6, 27, 13, 26, 23, 23, 26, 8, 26, 5, 22);
    poly(charcoal, 7, 12, 12, 8, 22, 8, 25, 13, 24, 22, 22, 24, 9, 24, 7, 21);
    trail(silver, 8, 20, 8, 13, 13, 8, 21, 8, 24, 13);
    for (const y of [14, 17, 20]) {
        for (const x of [11, 14, 17, 20]) dash(x + (y % 2), y, 2, slate);
    }
    tile(14, 10, 7, 3, "#566452");
    dash(14, 10, 5, moss);
});

loose("drinking_hat", () => {
    trail(ink, 5, 20, 5, 9, 26, 9, 26, 19, 22, 22, 12, 22);
    trail(silver, 6, 19, 6, 10, 25, 10, 25, 19, 21, 21, 14, 21);
    for (const x of [7, 19]) {
        panel(x, 8, 6, 11, "#85634c", silver, iron);
        tab(x, 6, 6, steel, blue);
        dash(x + 1, 12, 4, amber);
    }
    trail(blue, 9, 18, 13, 20, 17, 20, 20, 17, 24, 17, 24, 22, 18, 23);
});
worn("drinking_hat", () => {
    for (const x of [10, 21]) {
        tile(x, 1, 4, 6, wood);
        dash(x + 1, 2, 2, silver);
        dash(x + 1, 5, 2, amber);
    }
    dash(13, 2, 8, iron);
    trail(teal, 22, 6, 22, 8, 19, 9);
});
loose("leg_warmers_xlf", () => {
    for (const [x, y] of [[7, 7], [17, 10]]) {
        panel(x, y, 9, 14, "#967764", tan, oak);
        trail(ash, x + 2, y + 3, x + 4, y + 5, x + 6, y + 3);
        trail(oak, x + 2, y + 8, x + 4, y + 11, x + 6, y + 8);
        tab(x, y, 9, ash, ceramic);
        dash(x + 2, y + 12, 5, tan);
    }
});
worn("leg_warmers_xlf", () => {
    for (const [x, y] of [[11, 22], [19, 21]]) {
        tile(x, y, 4, 6, wood);
        dash(x + 1, y + 1, 2, tan);
        dash(x + 1, y + 2, 1, ash);
        dash(x + 2, y + 4, 1, tan);
    }
});

finish(10);
