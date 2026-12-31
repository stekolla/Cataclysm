// Dusk, 32px. Run from the checkout root.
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
const stem='arms';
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
function mount(x,y,w,h,c=iron){panel(x,y,w,h,c,steel,deep);dash(x+2,y+h-3,w-4,ink)}

const bronze = "#be8c59";
const carbon = "#38445a";
const lightSteel = "#8daeb0";

function weapon(id, paint) {
    loose(id, () => at(13,17,paint), () => {
        const output = grid;
        grid = blank(32, 32);
        at(13,17,paint);
        const art = grid;
        grid = output;
        const scale = art.some(row => row.slice(24).some(Boolean))
            || art.slice(0,3).some(row => row.some(Boolean)) ? 0.72 : 1;
        for (let y=0; y<32; y++) {
            for (let x=0; x<32; x++) {
                const color = art[Math.round((y-15)/scale)+17]?.[Math.round((x-21)/scale)+13];
                if (color) r(x,y,1,1,color);
            }
        }
    });
}

function haft(material = wood, highlight = tan, top = 2) {
    strut(-9,9,top,-top,material,highlight);
    trail(iron,-8,8,-7,9,-6,8);
}

function blade(points, edges, fill = steel, gleam = blue) {
    poly(ink,...points);
    poly(fill,...edges);
    line(edges[0],edges[1],edges[2],edges[3],gleam);
}

function sword(kind, id, shape, edge, material, gleam) {
    weapon(id, () => {
        strut(-7,7,0,0,kind === "bone" ? ash : oak,kind === "bone" ? silver : tan);
        metalDisk(-7,8,3);
        blade(shape,edge,material,gleam);
        strut(-3,-3,4,4,kind === "bronze" ? bronze : iron,kind === "bronze" ? gold : steel);
    });
}

weapon("2h_flail_steel", () => {
    haft();
    trail(ink,2,-1,5,-4,7,-6,7,-10);
    for (let i=0; i<3; i++) rim(5+i,-4-2*i,2,2,iron,silver);
    rim(10,-11,5,5,steel,blue);
    trail(iron,7,-14,10,-7,12,-14);
    r(9,-16,2,9,silver);
});
weapon("2h_flail_wood", () => {
    haft();
    trail(ink,2,-1,6,-6,8,-6,8,-9);
    trail(tan,2,-2,6,-6,7,-6,8,-8);
    bevel(7,-9,12,-14,6,wood,tan);
    r(8,-13,3,2,oak);
});
weapon("homewrecker", () => {
    haft(wood,tan,4);
    bevel(0,-1,8,-10,8,oak,tan);
    for (const [x,y] of [[2,-7],[6,-9],[8,-14]]) panel(x,y,5,8,iron,steel,deep);
    trail(tan,1,-7,7,-3,5,-12,11,-8,8,-15);
});
weapon("mjolnir", () => {
    haft(oak,tan,4);
    panel(0,-13,15,11,steel,blue,iron);
    r(2,-14,2,11,steel);
    r(13,-13,2,9,lightSteel);
    trail(blue,7,-11,9,-10,7,-8,9,-6);
    dash(4,-5,7,amber);
});
weapon("battletorch_done", () => {
    haft(oak,tan,4);
    bevel(0,-1,12,-13,6,iron,ash);
    for (const [x,y] of [[3,-5],[6,-8],[9,-11]]) line(x-1,y-1,x+2,y+2,ash);
});
weapon("spike_staff", () => {
    haft(wood,tan,10);
    for (const [x,y] of [[1,-2],[5,-6],[8,-9]]) {
        line(x-2,y-2,x+2,y+2,ink,2);
        line(x-2,y-2,x+2,y+2,silver);
    }
    blade([8,-10,14,-15,13,-8,10,-6],[9,-10,13,-13,12,-8,11,-7]);
});
weapon("glaive_bone", () => {
    haft(wood,tan,4);
    blade([1,-3,5,-13,15,-16,15,-9,9,-2,3,1],[3,-3,6,-12,14,-14,13,-9,8,-3,4,-1],bone,silver);
    trail(ash,6,-10,8,-11,11,-11);
    line(1,-1,5,2,oak,2);
});
weapon("lajatang", () => {
    bevel(-9,10,9,-10,5,wood,tan);
    blade([4,-11,10,-16,15,-14,17,-9,12,-11,7,-6],[6,-11,10,-15,15,-13,15,-11,12,-12,7,-8],steel,cold);
    blade([-14,9,-10,10,-5,6,-3,8,-9,14,-13,13],[-13,10,-10,11,-5,8,-6,10,-10,13,-12,12],steel,cold);
});
for (const [id, forged] of [["makeshift_scythe_war",false],["scythe_war",true]]) {
    weapon(id, () => {
        haft(forged ? iron : wood,forged ? steel : tan,5);
        blade([0,-5,2,-12,9,-16,16,-15,12,-12,7,-10,4,-3],
              [2,-6,3,-11,9,-15,14,-14,11,-13,6,-11,3,-5],forged ? steel : ash,cold);
        if (!forged) trail(tan,0,-7,5,-5,2,-8,7,-6);
    });
}

sword("bronze","sword_xiphos",[0,0,3,-10,13,-15,12,-6,5,2],[2,-1,4,-9,12,-13,11,-7,5,0],bronze,gold);
sword("bronze","khopesh",[0,1,2,-7,8,-8,10,-11,8,-15,11,-16,16,-11,14,-6,9,-3,5,3],
    [2,0,3,-6,9,-7,11,-11,10,-14,11,-15,14,-11,13,-7,8,-4,4,1],bronze,gold);
sword("steel","sword_metal",[0,1,3,-8,13,-16,12,-8,7,2],[2,0,4,-7,12,-14,11,-8,7,0],steel,cold);
sword("steel","nodachi_carbon",[-1,0,4,-10,14,-16,16,-16,9,-6,3,3],[1,0,5,-9,14,-15,13,-13,8,-6,3,1],carbon,cold);
sword("steel","kirpan_cheap",[0,1,3,-7,10,-10,11,-13,13,-10,10,-5,4,3],[2,0,4,-6,10,-9,12,-11,11,-8,8,-5,4,1],ash,silver);
weapon("sword_cane", () => {
    bevel(-8,9,2,-3,5,oak,tan);
    blade([0,0,14,-16,12,-9,3,3],[2,0,13,-14,10,-9,3,1],steel,silver);
    rim(-8,10,3,3,bronze,gold);
});
weapon("radiant_blade", () => {
    strut(-7,7,2,-2,oak,gold);
    blade([0,1,2,-7,14,-15,12,-7,6,3],[1,0,3,-7,13,-13,11,-7,6,1],pine,blue);
    trail(gold,3,0,4,-4,7,-5,8,-8,11,-9,12,-12);
    strut(-2,-3,4,3,pine,moss);
});
weapon("knife_triffid", () => {
    strut(-5,6,1,0,oak,tan);
    blade([0,0,1,-7,7,-11,13,-10,8,-6,5,1],[2,-1,2,-6,7,-10,11,-10,7,-6,4,0],pine,lichen);
    trail(blue,4,-5,6,-6,9,-8);
});
weapon("butterfly_swords", () => {
    for (const [x,y] of [[-4,-4],[0,2]]) at(x,y,() => {
        blade([0,1,2,-7,14,-12,13,-7,6,2],[2,0,3,-6,13,-11,11,-7,6,0],steel,cold);
        loop(-1,4,5,4,bronze,tan);
        strut(-4,6,1,1,wood,tan);
    });
});
for (const [id, active] of [["chaos_dagger",false],["chaos_dagger_on",true]]) {
    weapon(id, () => {
        strut(-6,6,1,-1,carbon,plum);
        blade([0,0,1,-7,5,-7,6,-12,12,-13,12,-7,9,-6,8,-2,4,2],
              [2,-1,2,-6,6,-6,7,-11,11,-12,11,-8,8,-7,7,-3,4,0],plum,gold);
        trail(teal,3,-2,3,-5,7,-5,7,-9,10,-9,10,-11);
        trail(gold,5,-2,7,-2,7,-4,9,-4,9,-7);
        strut(-2,-3,3,2,plum,gold);
        if (active) {
            r(12,-15,2,1,blue);
            r(14,-9,2,2,amber);
            r(10,-3,2,2,blue);
            r(5,-11,2,2,red);
        }
    });
}
for (const [id, teeth, tip] of [
    ["glass_macuahuitl",ash,silver],["razor_macuahuitl",steel,cold],["tooth_leiomano",bone,lichen],
    ["sword_crude",iron,silver],["sword_nail",steel,steel]
]) {
    weapon(id, () => {
        haft(oak,tan,3);
        bevel(0,-1,10,-11,7,wood,tan);
        for (let i=0; i<4; i++) {
            const x = i*3;
            poly(ink,x-3,-x-2,x-2,-x-7,x+2,-x-5,x+6,-x,x+5,-x+4,x+1,-x+2);
            poly(teeth,x-2,-x-2,x-1,-x-6,x+1,-x-4,x+5,-x,x+4,-x+2,x+1,-x+1);
            r(x-1,-x-5,1,2,tip);
            if (id==="sword_nail") trail(silver,x,-x-1,x+4,-x+2);
            if (id==="sword_crude") line(x,-x,x+2,-x-1,iron,2);
        }
        trail(tan,2,0,8,-6);
        if (id==="sword_nail") strut(-3,-2,3,4,oak,tan);
    });
}
weapon("sai_weapon", () => {
    strut(-6,6,1,-1,iron,ash);
    blade([0,1,11,-13,12,-13,9,-7,3,3],[2,0,10,-11,9,-8,3,2],steel,cold);
    trail(ink,0,2,-3,-3,2,-8,4,-10);
    trail(silver,0,1,-2,-3,2,-7,4,-9);
    trail(ink,2,3,7,6,12,1,14,-2);
    trail(silver,2,3,7,5,12,0,13,-2);
});
weapon("makeshift_bayonet", () => {
    bevel(-6,6,6,-6,5,iron,steel);
    trail(cold,4,-5,11,-11,9,-7,7,-5);
    trail(tan,-4,1,-1,4,-2,-1,1,2,0,-3,3,0);
});

function handWeapon(id, material, spike, kind) {
    weapon(id, () => {
        if (kind === "boxing") {
            rim(0,-2,8,8,cherry,red);
            rim(5,-1,4,4,rust,amber);
            panel(-7,2,13,6,oak,tan,deep);
        } else {
            panel(-7,-3,12,11,oak,tan,deep);
            panel(-4,-7,13,9,material,silver,iron);
        }
        for (let i=0; i<3; i++) {
            let x = i*4 - 3;
            poly(ink,x-1,-5,x+1,-11,x+4,-8,x+3,-4);
            poly(spike,x,-5,x+1,-10,x+3,-8,x+2,-6);
        }
        if (kind === "leather") dash(-3,4,10,tan);
    });
}
weapon("cestus", () => {
    panel(-8,-2,13,12,oak,tan,iron);
    for (let i=0; i<3; i++) line(-7,1+i*3,2,i*3,tan,2);
    panel(-6,-6,14,9,steel,cold,iron);
    dash(-4,-2,11,lightSteel);
});
handWeapon("cestus_tooth",bone,lichen,"leather");
handWeapon("bagh_nakha",iron,silver,"claw");
handWeapon("spiked_boxing",cherry,steel,"boxing");

for (const [id, material, paired] of [["jamadhar",steel,true],["jamadhar_carbon",carbon,true],["katar_carbon",carbon,false]]) {
    weapon(id, () => {
        loop(-2,4,5,5,material,silver);
        strut(-1,-3,5,3,material,steel);
        blade([0,1,4,-7,12,-13,9,-4,3,3],[2,0,5,-6,11,-11,8,-4,4,1],material,cold);
        if (paired) blade([1,3,7,1,14,-6,11,3,6,6],[3,3,7,2,13,-4,10,3,6,5],material,silver);
    });
}

// Rifle links share the same short stamped shape. Large links have
// lugs and visibly different spacing, which distinguishes their families.
for (const [ids, size, tint] of [
    ["ammolink223 ammolink277 ammolink3006 ammolink308 ammolink762R", 4, steel],
    ["ammolink50",5,iron],["ammolink25mm",6,ash],["ammolink40mm",7,bronze]
]) {
    loose(ids, () => {
        for (let i=0; i<3; i++) {
            const x = 8+i*(size+1);
            const y = 17-i*3;
            rim(x,y,size-1,5,tint,silver);
            oval(x,y,Math.max(1,size-3),2,deep);
            r(x-2,y+4,3,2,iron);
            if (size>=6) dash(x-2,y-3,3,tan);
        }
    });
}
loose("atgm_spent", () => {
    bevel(5,22,20,6,10,iron,steel);
    loop(9,24,6,5,iron,cold);
    line(10,18,23,7,slate,2);
    line(13,18,15,20,bronze,2);
    line(19,11,22,14,steel,3);
});
finish(12);
