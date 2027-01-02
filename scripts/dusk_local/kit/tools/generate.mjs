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
const stem='tools';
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
function bagKit(ids,c,h,badge){
 loose(ids,()=>{tile(9,5,14,9,c);r(12,8,8,5,deep);panel(4,10,24,16,c,h,iron);
 dash(5,15,22,ink);for(let x of [7,22])tile(x,14,4,5,steel);
 if(badge==="med"){r(13,17,6,2,bone);r(15,15,2,6,bone)}
 else if(badge==="tool"){bevel(12,21,17,16,3,glint);dash(18,16,3,silver)}
 else if(badge==="lock"){tile(14,13,5,6,gold);r(16,15,1,3,iron)}
 else if(badge==="fire"){poly(amber,12,21,16,14,19,21);dash(15,20,3,bone)}
 else {for(let i of [13,16,19])r(i,16,2,5,badge)}
 },holdBox(c,h))
}
const glint=cold;
bagKit("survival_kit",pine,moss,"lock");
bagKit("premium_survival_kit survival_kit_box",steel,teal,"lock");
bagKit("anesthetic_kit",silver,bone,"med");
bagKit("misc_repairkit small_repairkit",rust,amber,"tool");
bagKit("large_repairkit toolbox_workshop plumber_toolkit",steel,silver,"tool");
bagKit("chemistry_set",iron,teal,blue);
bagKit("radio_car_box",rust,red,gold);
bagKit("tinderbox",wood,gold,"fire");
bagKit("toolbox",rust,gold,"lock");
loose("picklocks crude_picklock hairpin_picklock",()=>{
 for(let i=0;i<4;i++){const x=5+i*5;bevel(x,19,x+3,6+i,3,steel);dash(x+4,7+i,3,silver)}
 panel(4,17,23,9,oak,wood,deep);r(12,17,7,6,wood);pip(14,20)
},stickPose(slate,silver));
loose('fire_drill',()=>{
 strut(5,21,23,21,oak,wood);line(14,6,14,21,ink,4);line(15,7,15,21,amber,2);
 trail(ink,6,7,4,13,7,19,24,12,19,6,6,7);trail(wood,6,7,5,12,7,18,23,12,19,7,6,7);line(7,8,21,14,silver);dash(13,22,6,amber)
},stickPose(wood,amber));
loose('flint_steel',()=>{loop(11,17,7,8,steel);line(12,24,23,14,oak,5);bevel(12,22,22,12,5,slate,teal);for(const x of [19,23,26])r(x,7+x%5,2,2,gold)},holdBox(iron));
loose("chisel", () => {
    bevel(9, 22, 15, 16, 6, wood, amber);
    line(8, 21, 11, 24, ink, 3);
    line(8, 21, 11, 24, silver);
    line(13, 15, 16, 18, amber, 2);
    poly(ink, 14, 14, 17, 12, 20, 6, 25, 11, 19, 16, 17, 18);
    poly(steel, 15, 14, 18, 13, 20, 7, 24, 11, 18, 15, 17, 17);
    line(20, 7, 24, 11, cold);
    trail(silver, 15, 14, 18, 12, 20, 7);
}, stickPose(wood, cold));

for(const [ids,c,d] of [['metal_file',slate,'file'],['soldering_iron soldering_ethanol',teal,'solder'],['needle_bone',bone,'pin'],['needle_wood',wood,'pin'],['awl_steel',wood,'point'],['pipe_cleaner',silver,'brush'],['sandpaper',rust,'paper'],['paint_brush',amber,'paint'],['oxy_torch',iron,'torch']]){
 loose(ids,()=>{
  if(d==='pin'){
   line(10,22,21,11,ink,3);line(10,22,21,11,c);
   loop(20,12,2,3,c);dash(19,10,3,c===wood?amber:bone);return
  }
  if(d==='paper'){panel(6,8,20,16,rust,wood,oak);for(let i=0;i<40;i++)r(7+i*11%18,10+i*5%13,1,1,i%2?amber:oak);return}
  bevel(5,21,12,14,6,c,amber);bevel(14,15,23,6,d==='file'?6:4,steel,silver);
  if(d==='file')for(let i=0;i<5;i++)line(15+i*2,16-i*2,18+i*2,19-i*2,iron);
  if(d==='solder'){line(25,8,28,5,silver);trail(slate,6,25,3,25,2,21,3,18)}
  if(d==='brush'||d==='paint')for(let j=0;j<6;j++)line(15+j,11-j,21+j,17-j,d==='paint'?bone:teal);
  if(d==='torch'){bevel(22,6,26,9,4,wood,gold);dash(12,17,4,red);trail(cherry,6,24,9,28,19,28,22,26)}
 },stickPose(c,cold))
}
for(const [ids,c] of [["boltcutters",cherry],["pliers",amber],["scissors",blue]]){

 loose(ids, () => {
 if (ids === "boltcutters") {
     for (const side of [-1, 1]) {
         const joint = 16 + side * 3;
         const gripEnd = 16 + side * 7;
         bevel(joint, 11, gripEnd, 27, 5, cherry, red);
         bevel(gripEnd - side, 23, gripEnd, 28, 5, iron, steel);
         bevel(joint, 8, joint, 13, 5, steel, silver);
         tile(15 + side * 2, 3, 4, 7, slate);
         dash(16 + side * 2, 4, 2, cold);
         rim(joint, 9, 2, 2, steel);
     }
     tile(14, 11, 5, 3, iron);
     dash(15, 11, 3, silver);
     return;
 }
 for(let s of [-1,1]){
    const a=s===1?0:1;bevel(14,13,6+17*a,21,5,c,amber);
    line(14,15,11+6*a,9,ink,4);line(15,16,12+6*a,10,silver,2);
    tile(11+7*a,5,5,8,slate);dash(12+7*a,6,3,cold)
 }rim(16,15,3,3,steel);r(16,15,1,1,deep)},()=>{for(let y of [14,19])strut(15,y,24,14,c,red);tile(24,10,6,6,steel);dash(26,12,4,ink)})
}
for(const [ids,c,active,kind] of [['chainsaw_off',rust,0,'saw'],['chainsaw_on',rust,1,'saw'],['elec_chainsaw_off',slate,0,'saw'],['elec_chainsaw_on',slate,1,'saw'],['circsaw_off',amber,0,'circle'],['circsaw_on',amber,1,'circle'],['saw',wood,0,'hand']]){
 const draw=(carry)=>{
  const y=carry?13:15,x=carry?15:3,n=carry?14:24;
  if(kind==='circle')rim(x+Math.round(n*.65),y,carry?5:9,carry?5:9,steel);
  else {panel(x+3,y-2,n-2,carry?6:8,kind==='hand'?steel:iron,silver,slate);
   for(let i=x+6;i<x+n;i+=2){r(i,y+(carry?3:5),1,2,cold);if(kind==='saw')r(i,y-2,1,2,steel)}}
  if(kind!=='hand'){tile(x+3,y-6,9,6,iron);dash(x+4,y-5,7,silver);r(x+5,y-4,5,3,deep)}
  panel(x,y-2,carry?8:12,carry?9:12,c,amber,iron);
  if(kind==='hand')tile(x+2,y+1,4,5,ink);else for(let i=0;i<(carry?2:3);i++)r(x+2+i*2,y+1,1,4,ink);
  if(active){r(x+2,y,3,2,gold);dash(x+n-4,y-5,5,cold);dash(x+n-1,y+7,3,gold)}
 };
 loose(ids,()=>draw(false),()=>draw(true))
}
for(const [ids,c] of [["jackhammer",amber],["elec_jackhammer",teal]])loose(ids,()=>{tile(4,5,24,5,steel);panel(11,5,10,15,c,bone,iron);tile(13,17,6,6,slate);r(15,21,2,7,silver);for(let i=0;i<3;i++)dash(14,10+i*2,5,ink)},()=>{tile(14,12,16,4,slate);panel(19,12,7,11,c,silver,deep);r(22,22,2,6,cold)});
for(const [ids,c,mode] of [["cordless_drill",amber,"power"],["hand_drill makeshift_hand_drill",wood,"manual"],["puller",cherry,"pull"],["airhorn",rust,"horn"]]){
 function draw(held){let x=held?18:6,y=held?11:7;
 panel(x+2,y+4,6,held?7:14,iron,slate,deep);
 panel(x,y,held?9:14,held?6:10,c,amber,iron);
 if(mode==="manual"){strut(x-3,y+5,x+2,y+9,wood,gold);tile(x-4,y,4,7,slate)}
 if(mode==="power"){panel(x+1,y+(held?8:16),9,4,c,amber,deep);dash(x+2,y+3,4,ink)}
 if(mode==="horn"){const z=x+(held?11:19);poly(ink,x+6,y+3,z,y-2,z,y+10,x+6,y+6);r(z-2,y,2,8,red)}
 else if(!held){tile(x+12,y+2,5,6,steel);dash(x+16,y+4,6,silver)}
 else dash(x+9,y+2,4,cold)
 }loose(ids,()=>draw(false),()=>draw(true))
}
for(const [ids,c,k] of [["press",rust,"rack"],["press_dowel",oak,"wood"],["clamp",slate,"clamp"],["jack jack_small jack_makeshift",cherry,"jack"]]){
 loose(ids,()=>{panel(6,22,19,5,iron,steel,deep);panel(6,6,6,19,c,silver,iron);panel(6,5,16,6,c,teal,iron);tile(15,9,5,13,k==="wood"?wood:steel);for(let i=0;i<4;i++)dash(15,12+i*2,5,slate);
 if(k==="clamp")tile(13,19,9,3,iron);else bevel(17,k==="jack"?7:17,25,7,3,steel)},holdBox(c))
}
loose('welder',()=>{tile(11,5,10,6,iron);panel(5,9,19,16,rust,amber,oak);panel(5,9,11,16,slate,silver,deep);for(let y of [15,17,19])dash(8,y,5,ink);dash(8,12,5,gold);loop(22,21,6,6,iron);line(22,20,27,13,steel,2)},holdBox(rust,silver));
for(const [ids,c,heavy] of [["jumper_cable",iron,0],["jumper_cable_heavy hd_tow_cable",rust,1],["makeshift_hose",wood,0],["wire_saw",silver,0],["chain",slate,1]]){
 loose(ids,()=>{if(ids==="chain"){for(let i=0;i<5;i++)loop(7+4*i,23-4*i,4,4,c);return}
 loop(14,16,10,10,c);loop(14,16,6,6,c);bevel(18,23,25,17,heavy?5:4,c,silver);
 if(ids.includes("jumper")){panel(19,6,9,5,cherry,red,oak);panel(21,11,8,5,iron,silver,deep)}
 },holdBox(c))
}
loose('beartrap',()=>{loop(15,17,12,8,slate);for(let x of [6,10,14,18,22]){poly(silver,x,11,x+1,6,x+4,11);poly(teal,x,24,x+1,18,x+4,24)}tile(10,13,10,6,steel)});
loose('grapnel',()=>{strut(14,5,14,21,iron,silver);loop(16,7,4,4,steel);for(let s of [-1,1]){bevel(14,21,14+9*s,15,4,steel,silver);tile(14+s*9,12,4,7,iron)}},stickPose(iron,silver));
loose('fishing_rod_professional',()=>{strut(3,24,23,4,oak,gold);rim(11,23,4,4,steel);trail(silver,26,6,26,21,24,23,22,20)},()=>{strut(13,23,26,6,wood,amber);rim(19,20,3,3,steel);r(29,9,1,16,silver)});
loose('fish_trap',()=>{panel(4,10,24,13,deep,teal,slate);for(let i=6;i<27;i+=3)r(i,11,1,11,steel);dash(5,15,22,blue);loop(23,16,5,7,teal)});
loose("firecracker",()=>{
    trail(gold,17,10,20,6,23,7,25,4)
    bevel(8,19,16,10,6,cherry,red)
    line(14,14,17,17,gold)
},()=>{bevel(21,13,24,10,4,cherry,red);dash(26,9,3,gold)})
loose("firecracker_pack",()=>{
    trail(gold,17,10,20,6,23,7,25,4)
    for(let i=0;i<5;i++){
        const x=5+4*i
        tile(x,10,5,14,cherry)
        dash(x+1,12,3,gold)
        r(x+1,14,1,8,red)
    }
    tile(5,15,21,5,gold)
    dash(9,17,13,rust)
},()=>{panel(20,11,10,9,cherry,red,rust);dash(21,14,8,gold)})
loose("improvised_pipebomb",()=>{
    trail(silver,17,11,19,6,23,6,24,3)
    bevel(6,18,16,8,9,slate,steel)
    for(const n of [0,10])bevel(4+n,19-n,10+n,25-n,4,steel,silver)
    line(11,16,15,20,rust,2)
},()=>{bevel(20,13,25,8,6,slate,teal);line(24,8,29,13,silver,2)})
for(const [ids,c,open] of [['grenade',pine,false],['flashbang',steel,false],['gasbomb',wood,false],['smokebomb',silver,false],['grenade_emp',teal,false],['EMPbomb',blue,false],['dynamite',red,true]]){
 loose(ids,()=>{
  if(open){for(let x of [9,14,19])panel(x,9,6,16,c,amber,oak);tile(8,13,17,5,iron);trail(silver,14,9,15,6,22,6,23,4)}
  else {if(ids==="grenade"){rim(15,17,8,9,pine);for(let i of [11,15,19])r(i,11,1,13,deep);for(let y of [14,18,22])dash(9,y,13,deep)}
   else if(ids==="flashbang"){panel(10,9,12,17,steel,silver,deep);for(let y of [14,18,22])for(let x of [12,16])r(x,y,2,2,ink);dash(10,12,11,gold)}
   else{panel(10,9,12,17,iron,silver,deep);r(11,14,10,7,c);dash(12,16,8,bone)}
   tile(11,6,9,6,slate);loop(22,7,4,4,steel);line(16,7,23,16,silver,2)
  }
 },()=>{if(open){panel(20,10,9,11,c,gold,oak);dash(21,14,7,iron)}else {rim(23,15,5,6,c);tile(21,8,6,5,slate)}})
}
loose("molotov",()=>{panel(10,12,11,15,pine,moss,deep);panel(13,6,5,10,pine,moss,deep);r(11,17,9,5,bone);trail(cold,15,9,16,4,22,7,24,5);dash(14,8,5,rust)},()=>{panel(21,12,8,10,pine,moss,deep);tile(23,8,4,6,moss);dash(24,8,6,cold)});
loose("mininuke",()=>{oval(15,13,9,9,ink);oval(15,13,8,8,pine);tile(9,19,12,6,pine);panel(6,22,18,5,iron,silver,deep);rim(15,13,5,5,amber);oval(15,13,2,2,ink);dash(10,8,6,lichen)},holdBox(pine,moss));
loose("c4",()=>{panel(4,9,24,16,lichen,bone,pine);tile(9,11,14,10,iron);dash(11,14,10,red);dash(11,17,6,amber)},holdBox(lichen,bone,red));

// Keep the same silhouette across item transformations. Add a small burst
// that changes the outline even when the user cannot distinguish the tint.
for(const [ids,c,h] of [
    ["grenade_inc",rust,red],["scrambler",plum,silver],["gasbomb_makeshift",wood,silver],
    ["insecticidalbomb",pine,lichen],["fungicidalbomb",teal,lichen],
    ["insecticidalbomb_makeshift",pine,amber],["fungicidalbomb_makeshift",teal,amber],
    ["improvised_grenade",iron,amber],["can_bomb",slate,steel]
]){
    const tin=ids.endsWith("makeshift")||ids==="can_bomb"||ids==="improvised_grenade"
    loose(ids,()=>{
        panel(9,10,14,16,c,h,iron)
        if(tin){
            tile(8,8,16,5,steel)
            trail(silver,14,8,15,5,19,5,21,3)
            for(let y of [14,21])dash(10,y,12,h)
        } else {
            loop(22,7,4,4,steel)
            tile(11,6,9,6,slate)
            line(16,7,23,16,silver,2)
        }
        dash(11,16,9,h)
        dash(11,18,6,h)
    },()=>{panel(20,10,9,11,c,h,iron);tile(21,8,6,4,tin?steel:slate);dash(21,14,7,h)})
}
loose("c4_breaching",()=>{panel(5,7,22,19,steel,silver,iron);tile(9,10,15,11,pine);tile(12,12,8,6,iron);dash(13,14,6,red);dash(11,22,14,amber)},holdBox(steel,pine,red))
loose("dynamite_bomb",()=>{for(let x of [7,13,19])panel(x,9,7,16,cherry,amber,oak);tile(6,12,21,8,iron);dash(10,14,12,red);dash(10,17,5,gold)},holdBox(cherry,rust,red))
function armed(id,active,flame=false) {
    for(const prefix of ["","overlay_wielded_"]){
        const src=tiles.find(e=>asList(e.id).includes(prefix+id))
        const base=images[Array.from(compiled.values()).indexOf(src.fg)]
        add(prefix+active,()=>{
            grid=base.map(row=>row.slice())
            at(prefix?26:23,prefix?6:7,()=>{
                if(flame) {
                    stamp(["....k....","...kxk...","..kxak.k.","..kxakxk.",".kxagaxk.",".kxagaxk.","kxagwgaxk","kxgwwgaxk",".kagggak.","..kxxxk..","...kkk..."],-4,-6)
                } else {
                    stamp([".....k.....",".k..kxk..k.",".kx.kak.xk.","..kkkakkk..","kkkagggakkk",".xagwwwgax.","kkkagggakkk","..kkkakkk..",".kx.kak.xk.",".k..kxk..k.",".....k....."],-5,-5)
                }
            })
        })
    }
}
for(const id of ["grenade","grenade_inc","grenade_emp","EMPbomb","flashbang","gasbomb","smokebomb","gasbomb_makeshift","improvised_pipebomb","can_bomb","improvised_grenade","dynamite","dynamite_bomb","firecracker","firecracker_pack","mininuke","scrambler","insecticidalbomb","fungicidalbomb","insecticidalbomb_makeshift","fungicidalbomb_makeshift"])armed(id,id+"_act")
armed("molotov","molotov_lit",true)
armed("c4","c4armed")
armed("c4_breaching","c4_breaching_armed")

// Garden tools and tackle.
loose("scythe",()=>{
    bevel(6,24,20,5,4,wood,amber);strut(11,14,16,18,oak,gold)
    poly(ink,2,3,14,2,23,4,27,9,23,13,17,8,9,5)
    poly(steel,3,3,13,3,22,5,25,8,23,11,16,7,9,5)
    trail(cold,4,3,13,3,21,5,24,7)
},()=>{strut(12,23,26,6);poly(ink,13,3,24,3,31,6,29,11,25,7);poly(silver,15,4,23,4,30,7,29,9,25,6)})
loose("sickle",()=>{
    poly(ink,8,7,15,3,22,3,27,8,27,15,22,21,13,22,11,18,19,16,22,12,20,7,16,6)
    poly(steel,9,7,16,4,22,4,26,8,26,14,21,20,13,21,13,19,20,17,23,12,21,7,16,5)
    trail(cold,9,7,16,4,21,4,25,8,26,12)
    bevel(5,23,12,16,5,oak,amber)
},()=>{strut(16,19,24,11);trail(ink,21,6,26,4,30,7,30,12,25,15);trail(cold,21,6,26,5,29,8,29,11,24,14);trail(steel,24,6,27,7,28,10,25,13)})
loose("fishing_rod_basic",()=>{strut(3,24,23,4,wood,gold);r(26,6,1,17,silver);r(25,14,3,4,red);dash(24,23,3,blue)},()=>{strut(13,23,26,6,wood,amber);r(29,9,1,16,silver)})
for(const [id,c] of [["fishing_hook_basic",silver],["fishing_hook_bone",lichen]]){
    loose(id,()=>{loop(21,7,4,4,c);for(const [w,col] of [[4,ink],[2,c]]){const d=w===4?0:1;for(const [x,y,m,n] of [[19,8,19,19],[19,19,16,22],[16,22,10,22],[10,22,7,18],[7,18,7,14]])line(x+d,y+d,m+d,n+d,col,w)}
    poly(c,7,18,9,12,13,18)})
}
loose("stepladder",()=>{for(let x of [5,18]){bevel(x,24,x+5,4,4,steel,silver);bevel(x+7,4,x+10,24,3,iron,teal)}for(let y=7;y<25;y+=5)tile(10-(y-7)/5,y,15,4,y===7?amber:silver)})
loose("stapler",()=>{panel(4,20,24,6,slate,silver,iron);bevel(3,15,21,9,7,cherry,red);line(10,19,25,14,cold);tile(5,16,6,8,slate)})
loose("anvil",()=>{panel(6,21,19,5,slate,steel,iron);tile(12,13,10,10,iron);poly(ink,1,9,29,9,29,15,23,15,20,18,10,18);poly(slate,2,10,28,10,28,14,23,14,19,17,11,17);dash(3,10,25,silver)})
for(const [id,on] of [["carver_off",false],["carver_on",true]]){
    loose(id,()=>{bevel(11,13,22,2,6,steel,silver);bevel(4,19,11,12,9,iron,teal);dash(7,22,6,on?gold:slate);if(on){ticks(16,6,2,gold);ticks(24,11,2,gold)}},()=>{bevel(21,14,27,7,4,steel,silver);tile(17,15,8,5,on?amber:slate)})
}

finish(14);
