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
const stem='service';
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

// Camp, fire service, animal care and small hand tools.
loose("crude_firestarter",()=>{
 panel(5,11,18,14,steel,teal,iron);tile(7,14,7,8,deep);dash(8,15,5,red)
 trail(red,9,11,8,6,21,6,25,10);trail(silver,15,13,18,9,24,7);dash(16,18,5,amber)
},holdBox(slate,teal,amber))
loose("fire_drill_large",()=>{
 panel(4,20,25,7,wood,tan,oak);tile(13,5,5,18,wood);dash(14,6,3,tan)
 trail(ink,6,7,23,7,25,12,8,15);trail(tan,6,8,22,8,24,12,9,15)
 bevel(6,6,8,19,4,wood,tan);dash(12,23,6,deep)
})
loose("tinderbox_on",()=>{
 tubing(7,10,18,16,wood,tan,oak);rim(16,11,9,5,steel2,silver);oval(16,11,7,3,oak)
 for(let [x,y] of [[12,10],[17,12],[18,9]])dash(x,y,3,amber)
 hatch(10,17,13,5,gold)
},holdBox(wood,tan,amber))
loose("survivor_lighter",()=>{panel(9,11,14,15,rust,tan,oak);tile(10,7,12,6,iron);rim(12,8,3,3,steel);dash(17,9,5,red);tab(9,17,14,iron)},()=>{tile(21,11,5,6,rust);dash(22,12,3,amber)})
for(const [id,c,k] of [["pike_pole",amber,0],["ny_hook",steel,1],["propick_debug",teal,2]]){
 loose(id,()=>{
   bevel(4,23,23,4,5,c,k?cold:gold);bevel(6,21,10,17,5,iron,steel)
   if(k===2){bevel(13,4,24,13,5,iron,teal);dash(13,4,6,gold)}
   else{
     trail(ink,18,10,24,13,28,12,22,10);trail(silver,19,10,25,13,28,11)
     if(k===1){bevel(4,17,9,24,4,iron,silver);trail(cold,16,5,16,8,20,11)}
     else{line(24,6,29,2,steel,2);dash(25,5,3,silver)}
   }
 },()=>{strut(12,24,28,8,c,k?silver:gold);trail(silver,26,9,29,12,31,10);if(k)dash(24,8,4,iron)})
}
loose("throw_extinguisher",()=>{
 rim(16,18,10,9,cherry,red);tile(11,6,10,7,slate)
 dash(14,7,8,iron);dash(10,13,12,cold);tile(13,15,7,7,ceramic);dash(15,18,3,red)
},()=>rim(23,14,5,5,cherry,red))
loose("trimmer_on",()=>{
 bevel(9,16,23,3,6,steel,cold)
 for(let n=0;n<5;n++)bevel(12+3*n,12-2*n,16+3*n,16-2*n,3,steel,silver)
 loop(7,22,5,5,iron);panel(5,13,14,11,rust,amber,slate)
 dash(9,17,6,iron);dash(12,19,4,gold);trail(gold,18,9,22,5)
},()=>{bevel(19,15,28,6,4,steel,cold);tile(17,13,9,7,rust);dash(19,14,6,amber)})
loose("snare_trigger",()=>{
 strut(5,21,21,6,wood,tan);strut(14,15,21,19,wood,tan);dash(19,20,6,ash)
},stickPose(wood,tan))
loose("lifestraw",()=>{
 bevel(6,20,21,5,6,slate,teal);bevel(12,14,18,8,6,teal,blue);bevel(3,23,7,19,5,steel,cold);dash(22,6,5,cold)
},stickPose(teal,blue))
loose("super_spray_can",()=>{tubing(10,9,12,17,plum,"#c98080",slate);tile(12,6,8,6,steel);tile(14,4,6,4,amber);dash(12,17,8,gold)},holdBox(plum,steel))
loose("whistle_multitool",()=>{bevel(5,19,18,6,9,slate,teal);rim(21,10,7,7,steel,blue);rim(21,10,5,5,deep);line(19,13,23,7,red);dash(8,20,5,gold)},stickPose(teal,cold))
loose("tindalos_whistle",()=>{rim(12,19,7,7,grape);bevel(11,16,22,5,6,ash,ceramic);for(let i=0;i<3;i++)r(14+3*i,17-3*i,2,2,ink);pip(8,18,red)},stickPose(ash,bone))
loose("clay_fish_trap",()=>{
 trail(ink,5,15,12,4,20,7,22,13);trail(tan,6,15,12,5,20,8,21,13)
 for(let [x,y] of [[10,18],[21,20]]){
    rim(x,y,7,7,wood,tan);rim(x,y-5,6,4,rust,tan);oval(x,y-5,4,2,deep);dash(x-3,y+3,7,oak)
 }
})
for(const [id,c,k] of [["chair_folding",ash,0],["camp_chair",pine,1]]){
 loose(id,()=>{
   for(let x of [8,21])strut(x,7,x,24,steel,cold)
   panel(6,5,20,k?15:10,c,k?moss:ceramic,steel2)
   if(k){bevel(7,24,20,10,4,steel,silver);bevel(7,10,20,24,4,steel,silver)}
   else panel(8,12,16,11,ceramic,cold,slate)
   dash(8,25,4,ink);dash(20,25,4,ink)
 })
}
for(const [id,c,chicken] of [["chicken_cage",wood,true],["pet_carrier_wooden",oak,false]]){
 loose(id,()=>{panel(3,8,26,18,c,tan,oak);tile(5,11,chicken?22:14,12,deep)
    hatch(7,12,chicken?20:10,10,chicken?steel:tan)
    if(!chicken){striped(20,12,6,11,tan);tile(11,5,9,5,iron)}
    tab(3,8,26,c,tan);dash(15,16,4,amber)})
}
loose("survivor_hairtrimmer",()=>{panel(10,9,11,17,wood,tan,slate);tile(8,6,16,6,steel);hatch(9,5,14,5,cold);dash(13,16,5,silver)},holdBox(wood,silver))
for(const [id,c,shave] of [["survivor_shavingkit",steel2,true],["wash_kit",teal,false]]){
 loose(id,()=>{panel(4,15,24,11,c,silver,iron);tile(6,10,8,12,shave?steel:bone)
    if(shave){tile(18,9,5,13,wood);tab(15,8,12,silver)}
    else{tile(18,7,6,14,blue);dash(18,7,6,red)}
    tab(4,18,24,c);eyelet(15,19,amber)},holdBox(c,steel))
}
loose("pocketwatch_crude",()=>{rim(15,17,10,10,brass);rim(15,17,7,7,ceramic);trail(iron,15,12,15,17,19,18);loop(15,6,4,4,steel);trail(tan,16,5,23,6,26,12,25,16)},()=>rim(24,15,4,4,brass))
loose("safe_box",()=>{panel(3,9,26,17,iron,steel,deep);tile(6,12,19,11,slate);metalDisk(18,17,5);tab(5,15,6,steel)})
for(const [id,c] of [["labpass",teal],["sarcophagus_access_code",amber]]){
 loose(id,()=>{panel(7,5,18,22,ceramic,cold,ash);dash(9,8,14,c);hatch(11,11,10,5,iron);for(let i of [18,20,22])dash(10,i,i===20?8:12,steel2)})
}
for(const [id,c] of [["embryo",rust],["embryo_empty",slate]]){
 loose(id,()=>{panel(5,11,22,15,steel,blue,iron);rim(16,14,10,9,teal);oval(16,14,8,7,c)
  if(c===rust){oval(17,13,4,4,tan);trail(amber,13,13,11,16,14,18,18,18)}
  line(9,12,12,9,cold,2);dash(11,23,9,c===rust?moss:steel)})
}
loose("vortex_stone",()=>{rim(16,16,10,10,slate);trail(teal,15,15,17,14,19,17,15,20,11,17,12,12,19,10,22,14);for(let [x,y]of[[14,8],[8,15],[14,22],[22,20]])r(x,y,2,2,deep)})
loose("etched_skull",()=>{rim(16,14,10,9,ash);panel(10,18,12,8,ash,ceramic,steel2);for(let x of [10,18])oval(x+2,16,3,3,deep)
 trail(wood,14,7,17,11,20,7);hatch(12,21,8,3,iron)})
loose("pheromone",()=>{rim(14,17,9,8,grape,tan);rim(22,15,5,5,rust,plum);trail(red,8,20,14,19,15,14,20,12);dash(13,12,4,amber)})
loose("jumper_cable_debug",()=>{loop(15,17,11,8,iron,teal);loop(15,17,8,5,slate);bevel(4,12,11,4,4,rust,gold);bevel(18,7,26,14,4,iron,silver)})


// Field equipment, lab supplies and deployables. The folded item is named at runtime.
loose("generic_folded_vehicle",()=>{
    loop(10,19,8,8,iron);loop(21,18,8,8,iron)
    strut(6,9,23,21,steel,cold);strut(9,21,23,6,steel,silver)
    tab(18,5,10,iron);tab(4,6,8,brass,tan);metalDisk(15,15,5)
    tile(11,12,9,6,rust);dash(12,13,7,gold);dash(14,16,4,amber)
})
loose("loom_frame",()=>{
    tile(5,6,22,19,oak);tile(8,7,16,15,deep)
    for(let x=9;x<24;x+=2)r(x,6,1,18,ceramic)
    for(let j=0;j<3;j++)dash(8,14+3*j,16,[sage,tan,wood][j])
    for(let y of [4,22])tab(3,y,26,wood,tan)
    for(let x of [4,25])r(x,5,2,2,iron)
    dash(11,10,13,ink);dash(12,11,10,red)
})
loose("wooden_plane_kit",()=>{
    tile(2,21,28,6,oak);dash(3,22,26,tan)
    for(let x of [6,13,21])dash(x,24,4,deep)
    panel(3,9,16,13,wood,tan,oak);panel(17,11,11,11,tan,ceramic,wood)
    panel(6,4,19,9,tan,ceramic,wood);tile(11,4,3,18,slate)
    r(18,13,8,6,cold);dash(19,15,6,iron);line(22,14,22,17,iron)
})
loose("beehive_empty",()=>{
    for(let y of [18,12,6]){panel(6,y,20,8,brass,tan,oak);dash(13,y+3,6,oak)}
    lid(4,4,24,steel);tab(4,23,24,wood,tan);dash(11,22,9,ink)
})
for(let [id,h,c] of [["wool_mattress",tan,brass],["down_mattress",bone,silver]]){
    loose(id,()=>{
        panel(7,4,18,24,c,h,slate);panel(7,3,16,23,h,c,ash)
        for(let y of [8,14,20])for(let x of [10,17]){dash(x,y,3,c);r(x+1,y,1,2,steel2)}
        tile(6,10,19,4,teal);dash(7,11,17,cold);dash(14,12,4,gold)
    })
}
loose("rad_badge",()=>{
    panel(8,6,16,21,blue,cold,slate);tab(12,4,8,steel);dash(11,11,9,bone)
    tile(11,14,9,7,iron);dash(12,15,7,amber);dash(12,18,7,silver);dash(12,22,7,cold)
})
worn("rad_badge",()=>{tile(12,12,5,6,teal);dash(13,13,3,cold);dash(13,15,3,tan)})
loose("test_tube_micro",()=>{
    poly(ink,4,26,8,14,17,5,26,14,17,23)
    poly(blue,6,24,10,15,18,7,24,13,16,21)
    line(10,20,20,10,teal,3);line(10,17,18,9,cold)
    bevel(15,5,25,15,5,steel,cold);trail(iron,24,14,28,12,27,6)
    tab(21,4,8,teal)
})
loose("fema_data",()=>{
    panel(7,7,17,20,steel2,silver,deep);tile(10,9,11,9,ceramic)
    dash(11,10,9,blue);dash(11,13,6,iron);dash(11,15,8,iron);pip(18,21,moss)
    trail(ink,13,7,13,4,24,4,27,7,27,16);r(26,13,3,7,iron);dash(26,19,3,silver)
})
loose("mind_scan_robofac",()=>{
    bevel(9,21,21,9,11,iron,cold);bevel(16,14,21,9,10,teal,cold)
    line(8,19,12,23,silver);line(11,15,17,21,ink,2);line(13,14,18,19,gold)
    dash(18,9,4,ceramic);pip(9,20,amber)
})
loose("RobofacCoin",()=>{
    rim(16,16,10,10,brass);rim(15,15,9,9,amber);rim(15,15,6,6,oak)
    trail(gold,10,16,13,16,13,12,15,12,15,18,19,18,19,15);dash(17,12,3,gold)
})
loose("fetid_goop",()=>{
    for(let [x,y,a] of [[11,19,8],[20,16,7],[19,22,5],[8,11,3],[26,21,2]]){
        oval(x,y,a,a-2||1,ink);oval(x,y,a-1,Math.max(1,a-3),pine);dash(x-2,y-1,3,sage)
    }
    dash(15,14,4,moss);dash(9,17,3,moss)
})
loose("rmi2_corpse",()=>{
    strut(12,20,6,24,oak,tan);strut(16,21,23,25,iron,wood)
    strut(13,13,5,16,wood,ash);strut(19,13,26,10,wood,tan)
    panel(10,11,13,12,oak,tan,slate);rim(14,8,5,5,ash,tan)
    r(11,7,2,2,ink);r(15,7,2,2,ink);dash(13,10,3,iron)
    for(let y of [14,17,20]){dash(12,y,6,tan);line(16,y+1,20,y-2,plum)}
})

finish(13);
