// Dusk, 32px. Run from the checkout root.
import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
import { deflateSync, inflateSync, crc32 } from "node:zlib";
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
const stem='interiors';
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

const db=JSON.parse(readFileSync(new URL("../index.json",import.meta.url)))
const original=new Map(Object.entries(db).map(([k,[path,e]])=>[k,{dir:new URL("../"+path+"/",import.meta.url),fg:e.fg}]))
const art=new Map()
const rows=readFileSync(new URL("../prior.csv",import.meta.url),"utf8").trim().split(/\r?\n/).slice(1).map(s=>s.split(","))
function stock(id){
    if(art.has(id))return art.get(id).map(row=>row.slice());
    const info=original.get(id);
    if(!info)throw Error("No original Dusk art for "+id);
    const {dir,fg}=info;
    const img=readFileSync(new URL(fg+".png",dir));
    if(img.readUInt32BE(16)!==32||img.readUInt32BE(20)!==32||img[25]!==6)throw Error("Unexpected size or format "+fg);
    const src=inflateSync(img.subarray(41,41+img.readUInt32BE(33)));
    const frame=blank(32,32);
    for(let y=0;y<32;y++){
        if(src[129*y]!==0)throw Error("Expected unfiltered Dusk pixels "+fg);
        for(let x=0;x<32;x++){
            const p=129*y+1+x*4,a=src[p+3];
            if(a)frame[y][x]="#"+src.toString("hex",p,p+(a===255?3:4))
        }
    }
    art.set(id,frame);
    return frame.map(row=>row.slice())
}

const prop = (suffix, draw) => add("f_" + suffix, draw);
const leather = "#a77959";
const violet = "#bf8da9";
const glow = "#d698cb";
function pods(x, y, a, b, texture) {
    rim(x, y, a, b, grape, texture ? violet : plum);
    oval(x + 1, y, a - 4, b - 3, texture ? rust : deep);
    for (let i = 0; i < 4; i++) {
        const dx = x - a + 4 + 3 * i;
        trail(i % 2 ? plum : violet, dx, y - b + 4, dx - 1, y, dx + 1, y + b - 2);
    }
}
function scar(x, y, wide, clogged) {
    pods(x, y, wide, Math.max(4, wide - 4), clogged);
    poly(ink, x - wide + 3, y + 2, x - 3, y - 4, x + 1, y - 1, x + wide - 3, y - 2, x + 2, y + 4);
    if (clogged) {
        trail(amber, x - 3, y, x, y + 2, x + 4, y - 2);
        r(x + 1, y, 2, 2, tan);
    } else {
        trail(violet, x - 4, y + 2, x, y, x + 4, y);
    }
}
for (const [species, type] of [["anemone","anemone"],["gasper","tube"],["scar","scar"],["scar_small","scar"]]) {
    for (const clogged of [false,true]) {
        prop("alien_" + species + (clogged ? "_clogged" : ""), () => {
            if (type === "scar") {
                scar(16, 18, species === "scar" ? 13 : 9, clogged);
            } else {
                pods(16, 22, 12, 6, clogged);
                if (type === "tube") {
                    tubing(10, 8, 13, 17, plum, violet, grape);
                    rim(16, 8, 9, 5, clogged ? leather : violet, glow);
                    oval(16, 8, 6, 2, clogged ? tan : deep);
                } else {
                    for (let i = 0; i < 5; i++) {
                        const x = 5 + 5 * i;
                        bevel(x + 1, 20, x + (i % 2 ? -2 : 2), 7 + i % 2 * 4, 4, plum, violet);
                        rim(x + (i % 2 ? -2 : 2) + 1, 7 + i % 2 * 4, 3, 3, clogged ? tan : grape, clogged ? amber : glow);
                    }
                    rim(16, 18, 6, 4, clogged ? leather : grape, violet);
                }
            }
        });
    }
}
for (const [suffix, c] of [["pod",teal],["pod_organ",glow],["pod_resin",amber]]) {
    prop("alien_" + suffix, () => {
        scar(16, 23, 13, false);
        pods(15, 15, 10, 12, false);
        poly(c, 10, 9, 18, 6, 21, 12, 20, 17, 16, 21, 11, 18);
        poly(grape, 12, 10, 17, 9, 19, 13, 18, 17, 14, 18, 12, 15);
        trail(violet, 13, 13, 16, 12, 17, 15, 15, 17);
    });
}
prop("alien_table", () => {
    for (let x of [5,23]) bevel(x, 17, x + 2, 25, 5, plum, violet);
    pods(16, 15, 14, 7, true);
    trail(glow, 7, 13, 12, 14, 16, 11, 21, 14, 24, 13);
});
for (const [suffix, pointy] of [["tendril",false],["zapper",true]]) {
    prop("alien_" + suffix, () => {
        pods(16, 23, 10, 5, false);
        bevel(17, 23, 13, 11, 5, plum, violet);
        if (pointy) {
            for (let i=0;i<4;i++) bevel(14, 19, 6+i*6, 5+i%2*4, 4, grape, violet);
            trail(gold, 11, 8, 15, 4, 16, 9, 20, 6);
        } else {
            trail(violet, 14, 14, 13, 9, 18, 6, 21, 8);
            rim(21, 9, 3, 3, teal, blue);
        }
    });
}
function unevenPile(colors, wide=12, bottom=22) {
    const [shade, fill, hi] = colors;
    poly(ink, 16-wide-1,bottom-4,10,bottom-9,16,bottom-11,23,bottom-9,16+wide,bottom-4,27,bottom+3,8,bottom+3);
    poly(shade, 16-wide,bottom-4,10,bottom-8,16,bottom-10,23,bottom-8,16+wide-1,bottom-4,26,bottom+2,8,bottom+2);
    poly(fill, 16-wide+2,bottom-4,10,bottom-8,16,bottom-9,22,bottom-7,16+wide-3,bottom-4,23,bottom-2,9,bottom);
    for (const [x,y,w] of [[7,bottom-4,5],[14,bottom-8,6],[17,bottom-4,4],[23,bottom-3,3],[10,bottom,3]]) dash(x,y,w,hi);
}
for(const [suffix, palette] of [
    ["ash",[coal,iron,ash]],["midden",[oak,pine,wood]],
    ["rubble_landfill",[iron,slate,ash]],["rubble_water",[slate,teal,cold]],
]) {
    prop(suffix, () => {
        unevenPile(palette);
        if (suffix.endsWith("water")) {
            dash(3,25,7,blue); dash(18,27,11,teal); dash(25,21,5,slate);
        }
    });
}
function timber(x,y,w,h) {
    panel(x,y,w,h,wood,tan,oak);
    for(let i=3;i<h-2;i+=5) {
        dash(x+2,y+i,w-4,oak);
        dash(x+4,y+i+1,4,tan);
    }
}
prop("barricade_windbreak", () => {
    timber(2,10,28,13);
    for(let x of [5,23]) beam(x,6,4,21);
});
function brush(c, hi, water = false) {
    if (water) {
        dash(2,24,10,slate); dash(14,27,16,teal); dash(23,22,5,blue);
    } else {
        oval(16,21,13,6,deep);
    }
    for (let i=0;i<7;i++) {
        const x=5+i*3,y=9+i%3*3;
        bevel(16+i%3*2,23,x,y,3,c,hi);
        trail(c,x-2,y+1,x+1,y+4,x+3,y+1);
        r(x,y,2,1,hi);
    }
}
prop("brambles",()=>brush(pine,moss));
prop("lake_pondweed",()=>brush(sage,teal,true));
for(const [suffix, c, roof] of [["floor",tan,false],["door_o",tan,false],["roof",leather,true],["fort",wood,true],["wall",wood,true]]) {
    prop("cardboard_"+suffix,()=>{
        const door=suffix==="door_o";
        panel(door ? 3 : 1,roof ? 5 : 9,door ? 9 : 30,roof ? 21 : 19,c,tan,oak);
        for(let x=4;x<(door?10:29);x+=4) {
            dash(x,roof?8:11,2,oak);
            if(roof)r(x,9,1,13,leather);
        }
        if (!door) {
            dash(3,17,26,oak); dash(4,18,24,tan);
        }
        if (suffix==="fort") {
            r(8,11,6,6,deep); r(20,11,4,4,deep); tab(4,23,25,wood);
        }
    });
}
function mat(c, edge, x=3, y=11, w=26,h=15) {
    panel(x,y,w,h,c,edge,pine);
    for(let j=3;j<h-2;j+=4) {
        dash(x+2,y+j,w-5,edge);
        dash(x+4+(j%3),y+j+1,w-11,c);
    }
}
for (const [suffix,c,edge] of [
    ["center_groundsheet",slate,teal],["fema_groundsheet",pine,moss],
    ["skin_groundsheet",leather,tan],["skylight_canvas_floor",sage,cold],
    ["tatami",moss,tan],
]) prop(suffix,()=>mat(c,edge));
prop("chest",()=>{timber(4,9,24,17);timber(4,8,24,8);r(8,9,2,14,iron);r(22,9,2,14,iron);eyelet(15,15,gold);});
prop("bitts",()=>{beam(4,21,24,5);for(const x of [10,22]){tubing(x-4,10,8,13,iron,steel,slate);rim(x,10,5,3,steel,silver);}});
prop("cleat",()=>{beam(5,21,22,5);for(const x of [10,22])beam(x-2,15,4,8);cap(5,13,22,5,steel,blue);});
prop("centrifuge",()=>{mount(4,13,24,13);rim(15,13,10,8,steel,cold);rim(15,12,7,5,iron,teal);r(13,11,4,2,steel);pip(23,19,amber);});
function vessel(mode,c){
    const tall=mode.startsWith("clone"), full=mode.endsWith("full");
    const x=tall?7:6, w=tall?18:20, y=tall?5:10;
    beam(5,23,22,6,iron);
    tubing(x,y,w,21-y+5,c,teal,iron);
    rim(16,y,w/2,4,steel,blue);
    oval(16,y,w/2-2,2,full?moss:deep);
    if(tall){
        panel(10,8,12,13,mode.endsWith("active")?teal:slate,blue,iron);
        if(mode.endsWith("active")){
            poly(blue,13,18,12,14,15,10,18,12,19,17,17,20);
            dash(7,25,4,gold);
        }
    } else {
        pip(20,15,full?moss:ash);
    }
}
for(const [suffix, mode,c] of [["cloning_vat","clone",slate],["cloning_vat_active","clone_active",teal],["fvat_empty","empty",slate],["fvat_full","full",pine]])
    prop(suffix,()=>vessel(mode,c));
for(const [suffix,closed] of [["coffin_c",true],["coffin_o",false]]) prop(suffix,()=>{
    poly(ink,9,4,23,4,28,11,23,28,9,28,4,11);
    poly(oak,10,5,22,5,27,11,22,27,10,27,5,11);
    poly(closed?wood:deep,11,7,21,7,24,12,21,25,11,25,8,12);
    if(closed){dash(14,12,5,tan);r(16,10,1,8,tan);}
    else {dash(12,9,8,iron);dash(12,23,8,plum);}
});
prop("counter_gate_o",()=>{timber(2,13,8,12);beam(22,12,7,12);dash(9,14,5,tan);});
for(const [suffix,open,divider] of [["curtain",false,false],["curtain_open",true,false],["room_divider",false,true]]) prop(suffix,()=>{
    beam(1,6,30,4);
    for(let x of (open?[3,23]:[3,10,17,24])) {
        panel(x,10,5,12,divider?wood:slate,divider?tan:teal,divider?oak:iron);
        dash(x,22,5,divider?oak:steel);
    }
    r(3,8,2,18,steel);r(28,8,2,18,steel);
});

// The assembled games share the recognizable silhouette of their packed objects.
for (const [placed,packed] of [
    ["arcade_machine","arcade"],["ball_mach","ballmachine"],["billybass","billybass"],
    ["pinball_machine","pinball"],["roulette_table","table_roul"],
]) {
    tiles.push({id:"f_"+placed,fg:"pastimes_"+packed,rotates:false});
}
prop("dancing_pole", () => {
    rim(16, 25, 9, 4, slate, silver);
    tubing(13, 5, 6, 21, steel, cold, iron);
    rim(16, 5, 5, 2, iron, cold);
    dash(10, 25, 4, teal);
});
function ringPortal(open,power=false) {
    let face=power?moss:teal, high=power?gold:glow;
    rim(16,17,12,13,slate,cold);
    rim(16,17,9,10,open?face:iron,high);
    oval(16,17,6,7,deep);
    if(open){
        trail(high,9,20,12,13,15,16,18,11,22,14);
        trail(face,12,21,18,17,19,23,22,19);
    }else{
        r(12,9,8,16,steel);dash(13,16,6,deep);
    }
    beam(7,27,18,4);
}
prop("dimensional_portal",()=>ringPortal(true));
prop("dimensional_portal_closed",()=>ringPortal(false));
prop("power_portal",()=>ringPortal(true,true));
prop("dive_block",()=>{mount(8,12,16,15);panel(5,8,22,8,teal,cold,iron);for(let x=8;x<24;x+=4)dash(x,12,2,steel);});
function bedSurface(c, hi, frame=iron, pillow=bone) {
    for(let x of [4,24]) beam(x,8,4,20,frame);
    panel(4,7,24,19,c,hi,frame);
    if (pillow) panel(7,8,18,7,pillow,hi,c);
    for(let y of [17,20,23]) dash(8,y,15,hi);
}
for(const [suffix,c,hi,frame,pillow] of [
    ["down_mattress",ash,ceramic,iron,cold],["wool_mattress",leather,ceramic,oak,bone],
    ["makeshift_bed",sage,moss,oak,ash],["straw_bed",brass,gold,oak,null],
]) prop(suffix,()=>bedSurface(c,hi,frame,pillow));
function sacks(c,hi) {
    for(let i=0;i<3;i++){
        const x=6+9*i;
        rim(x,18,6,5,c,hi);rim(x,23,6,4,c,hi);
    }
}
prop("sandbag_half",()=>sacks(leather,tan));
prop("earthbag_half",()=>sacks(oak,wood));
function eggs(c,hi,split) {
    for(const [x,y,radius] of [[10,20,6],[20,19,7],[15,12,7]]){
        rim(x,y,radius,7,c,hi);dash(x-2,y+2,4,c);
    }
    trail(split?ink:hi, 9,16,13,15,17,19,19,16,24,17);
    if(split){
        poly(ink,9,19,16,14,22,18,18,20,23,23,14,24,11,21);
        dash(13,23,4,red);
    }
}
for(const [suffix,c,hi,split] of [
    ["egg_sackbw",plum,violet,false],["egg_sackcs",leather,tan,false],
    ["egg_sackws",sage,lichen,false],["egg_sacke",sage,lichen,true],
])prop(suffix,()=>eggs(c,hi,split));
prop("firering",()=>{
    rim(16,18,12,7,ash,tan);oval(16,17,9,4,deep);
    for(const [x,y] of [[8,18],[12,22],[21,22],[25,18],[20,13],[12,13]])rim(x,y,3,2,iron,ash);
    trail(wood,11,18,15,17,17,19,21,18);
});
function bloom(c,hi,profile) {
    if(profile==="mass") oval(16,20,13,7,deep);
    for(const [x,y,w] of profile==="flower"?[[16,12,9]]:[[8,16,4],[17,13,6],[23,18,5]]){
        line(x,y,x-1,24,profile==="flower"?sage:plum,3);
        rim(x,y,w,w-1,c,hi);
        if(profile==="flower"){
            for(let i=0;i<4;i++)oval(x-3+i*2,y+i%2*2,2,4,hi);
            rim(x,y,3,3,c,amber);
        }else{
            for(let i=0;i<3;i++)r(x-2+i*2,y+i%2,1,2,bone);
        }
    }
}
for(const [suffix,c,hi,profile] of [
    ["cave_mushrooms",slate,blue,"clump"],["flower_fungal",plum,violet,"flower"],
    ["flower_marloss",rust,red,"flower"],["fungal_clump",sage,lichen,"clump"],
    ["fungal_mass",plum,glow,"mass"],["glowingbulb",teal,blue,"flower"],
])prop(suffix,()=>bloom(c,hi,profile));
function cabinetLayer(draw) {
    const previous = grid;
    grid = blank(32, 32);
    draw();
    const layer = grid;
    grid = previous;
    return layer;
}
function overlayCabinet(layer) {
    for (let y = 0; y < layer.length; y++) {
        for (let x = 0; x < layer[y].length; x++) {
            grid[y][x] = blend(grid[y][x], layer[y][x]);
        }
    }
}
const glassHousing = cabinetLayer(() => {
    panel(5, 4, 22, 25, steel2, steel, iron);
    dash(8, 26, 13, iron);
});
const glassParts = [false, true].map((power) => ({
    chamber: cabinetLayer(() => {
        panel(8, 7, 16, 17, power ? iron : deep, power ? cold : steel, slate);
        for (const y of [12, 17, 22]) dash(9, y, 13, power ? slate : iron);
    }),
    pane: cabinetLayer(() => {
        for (const x of [10, 14, 18]) trail(power ? teal : slate, x, 10, x + 4, 8);
    }),
    handle: cabinetLayer(() => r(21, 12, 2, 8, power ? blue : steel)),
    frost: cabinetLayer(() => trail(power ? blue : steel, 10, 24, 12, 22, 14, 24, 16, 22, 18, 24)),
}));
for (const [name, freeze] of [["glass_fridge", false], ["glass_freezer", true]]) {
    for (const power of [false, true]) {
        prop(name + (power ? "_on" : "_off"), () => {
            const { chamber, pane, handle, frost } = glassParts[Number(power)];
            for (const layer of [glassHousing, chamber, pane, handle]) overlayCabinet(layer);
            pip(20, 25, power ? (freeze ? blue : moss) : ash);
            if (freeze) overlayCabinet(frost);
        });
    }
}
for(const [suffix,kind] of [["grave_head",0],["grave_monument",1],["grave_stone",2],["grave_stone_old",3],["slab",4]]) prop(suffix,()=>{
    const wide=kind===1?6:kind===4?13:10;
    const top=kind===1?4:kind===4?14:kind===0?11:7;
    oval(16,24,13,5,deep);
    poly(ink,16-wide,26,16-wide,top+5,16,top,16+wide,top+5,16+wide,26);
    poly(kind===3?ash:slate,17-wide,25,17-wide,top+5,16,top+1,15+wide,top+5,15+wide,25);
    line(16,top+2,17-wide,top+6,silver,2);
    for(let i=0;i<3;i++)dash(16-wide+3,top+7+i*2,wide+i%2,iron);
    if(kind===3)trail(ink,13,11,15,16,12,19,14,22);
    if(kind===4)dash(4,24,22,steel);
});
prop("hay",()=>{panel(5,9,22,17,brass,gold,oak);for(let y=11;y<24;y+=3)dash(7,y,18,tan);for(let x of [10,21])r(x,9,2,16,oak);});
for(const [suffix,stage] of [["hive_growing",0],["hive_ready",1],["hive_recovering",2]]) prop(suffix,()=>{
    const face=stage===2?leather:wood;
    for(let y=stage===1?8:12;y<=24;y+=4){
        panel(6,y,20,6,face,tan,oak);
        dash(9,y+2,11,stage===1?gold:brass);
    }
    tab(4,stage===1?5:9,24,ash,ceramic);dash(13,23,7,deep);
    if(stage===1){r(26,13,2,2,gold);r(27,17,2,1,gold);}
});
prop("lane",()=>{rim(16,21,7,5,steel,silver);tubing(12,6,8,16,brass,gold,oak);dash(13,16,6,ceramic);});
prop("logstool",()=>{tubing(8,12,16,13,wood,tan,oak);rim(16,12,9,6,tan,ceramic);rim(16,12,5,3,wood,tan);});
for(const [suffix,flip] of [["metal_bench",false],["metal_bench_flipped",true]]) prop(suffix,()=>{
    for(let x of [5,24])beam(x,flip?6:15,4,11);
    panel(2,flip?16:8,28,11,slate,steel,iron);
    for(let y=(flip?19:11);y<(flip?25:18);y+=2)dash(4,y,24,flip?iron:cold);
});
prop("metal_cold_vent",()=>{panel(3,7,26,19,steel2,steel,deep);hatch(6,10,21,13,ink);trail(blue,8,18,13,15,18,15,23,12);trail(teal,12,21,15,19,20,19,25,16);});
prop("mutcactus_test",()=>{oval(16,23,11,4,oak);tubing(13,5,7,19,pine,moss,deep);trail(moss,14,18,8,15,8,10);trail(sage,20,17,24,14,25,9);pip(18,8,red);});
for(const [suffix,on] of [["olight",false],["olight_base",false],["olight_nogrid",true],["olight_nogrid_off",false],["olight_off",false],["olight_on",true]]) prop(suffix,()=>{
    panel(6,7,20,9,iron,steel,deep);tile(8,9,16,5,on?gold:slate);
    dash(10,10,12,on?bone:steel);
});
prop("pillow_fort",()=>{for(let i=0;i<4;i++)panel(3+5*i,13+2*(i%2),11,11,i%2?violet:teal,ceramic,slate);panel(12,7,10,10,leather,tan,oak);});
for(const [suffix,web] of [["rope_up",false],["rope_up_web",true]]) prop(suffix,()=>{
    const c=web?silver:wood,hi=web?cold:tan;
    for(let y=0;y<27;y+=4){bevel(15+(y%8===0?1:0),y,14,y+4,5,c,hi);}
    if(web){trail(hi,11,5,16,8,23,4);trail(hi,10,11,16,14,25,10);}
    else rim(16,24,5,3,wood,tan);
});
prop("satellite",()=>{
    beam(11,20,10,8);poly(ink,3,9,9,3,25,5,28,11,23,19,15,22,7,16);
    poly(slate,5,9,10,4,24,6,26,11,22,18,14,20,8,15);
    trail(cold,6,8,11,6,23,6,25,10);trail(steel,8,13,16,14,20,10);bevel(15,17,22,8,4,iron,blue);
});
prop("shackle",()=>{loop(11,15,6,5,steel,blue);loop(21,21,6,5,steel,blue);for(let i=0;i<3;i++)rim(13+3*i,17+i,2,2,iron,teal);});
for(const [suffix,kind] of [["skin_door","closed"],["skin_door_o","open"],["skin_wall","wall"],["tarptent","tarp"],["tarptent_leather","leather"]]) prop(suffix,()=>{
    if(kind==="tarp" || kind==="leather"){
        const c=kind==="tarp"?slate:leather,hi=kind==="tarp"?teal:tan;
        poly(ink,2,25,16,5,30,25);poly(c,4,24,16,8,28,24);
        trail(hi,5,23,16,8,25,23);poly(deep,12,24,16,13,21,24);
        r(3,25,2,3,steel);r(27,25,2,3,steel);
    }else{
        const open=kind==="open";
        timber(1,6,5,22);timber(26,6,5,22);
        panel(5,7,open?8:22,17,leather,tan,oak);
        for(let y=9;y<22;y+=4)eyelet(open?9:23,y,ceramic);
        if(open)trail(tan,5,10,11,15,8,21);
    }
});
prop("supercomputer",()=>{mount(3,5,26,23);for(let y=7;y<25;y+=6){panel(6,y,20,5,gun,steel,deep);dash(8,y+2,10,slate);pip(20,y+1,teal);}});
prop("winter_wreath",()=>{loop(16,16,11,11,pine,moss);for(const [x,y] of [[7,12],[14,7],[23,10],[24,18],[10,22]])pip(x,y,red);poly(red,10,25,16,22,22,24,22,27,16,26,10,28);});
prop("xl_turbine_unit",()=>{
    beam(14,12,5,15);beam(9,26,15,4);
    for(const [x,y] of [[16,2],[5,18],[28,20]])bevel(16,13,x,y,5,steel,blue);
    rim(16,13,4,3,slate,blue);
});
prop("xl_water_wheel_unit",()=>{
    beam(5,22,23,6);rim(16,15,13,12,oak,tan);
    rim(16,15,10,9,deep,wood);
    for(const [x,y] of [[6,14],[13,5],[23,7],[26,17],[19,24],[9,22]])bevel(x,y,16,15,4,wood,tan);
    rim(16,15,4,4,steel,blue);
});
prop("debug_pump",()=>{mount(6,17,20,10);tubing(12,7,8,14,brass,gold,oak);cap(12,6,13,4,steel,blue);pip(17,11,amber);});

finish(10);
