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
const stem='workshop';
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


// Workshop tools, metalworking and textiles. A fixed base and lead belong
// only to appliances that the player has installed on the power grid.
function appliance(id,installed,draw,held){
  loose(id,draw,held)
  for(let item of installed?asList(installed):[])add(item,()=>{
     panel(1,24,30,7,iron,steel,deep);tile(23,25,7,5,deep);dash(24,27,3,amber)
     trail(ink,3,27,0,25,0,19,6,18)
     trail(silver,3,26,1,25,1,20,6,19)
     at(-2,-4,()=>{draw()})
  })
}
for (const [ids,c,h] of [["metal_funnel",steel,cold],["makeshift_funnel",teal,blue],["birchbark_funnel",tan,bone],["funnel_separation",blue,silver]]){
 loose(ids,()=>{
   tile(14,17,5,10,c);poly(ink,4,11,28,11,18,22,14,22);poly(c,6,12,26,12,17,21,15,21)
   rim(16,11,12,5,c,h);oval(16,11,9,3,iron);dash(12,9,9,c);dash(15,22,2,h)
   if(ids==="funnel_separation"){tab(10,20,12,slate);tile(13,3,7,7,teal)}
   if(ids==="makeshift_funnel")dash(10,16,12,amber)
 })
}
for(const [ids,c,h,sd,k] of [["crucible_clay",rust,tan,oak,1],["clay_quern",wood,amber,oak,2],["rock_quern",ash,ceramic,steel2,2],["mortar_pestle",silver,cold,steel2,3],["tin_cup",steel,blue,slate,4],["clay_teapot",brass,tan,oak,5]]){
 loose(ids,()=>{
  if(k===4||k===5)loop(23,16,6,6,c,h)
  if(k===5)bevel(8,16,3,11,5,c,h)
  const w=k===2?12:k===4?7:9,y=[0,9,16,14,10,13][k]
  rim(15,22,w-1,4,sd,h);tile(15-w,y,w*2+1,24-y,c);r(16-w,y+1,2,21-y,h)
  rim(15,y,w,5,c,h);oval(15,y,w-2,3,deep)
  if(k===2){rim(15,13,10,5,c,h);rim(15,13,3,2,sd);bevel(19,10,21,4,4,wood,tan)}
  if(k===3)bevel(15,12,22,3,6,ash,bone)
  if(k===5){rim(15,11,7,3,c,h);tile(13,6,6,5,wood)}
  if(k===1)dash(9,17,13,amber)
 })
}
loose("anvil_bronze",()=>{panel(6,21,20,5,brass,gold,oak);tile(12,13,10,10,wood);poly(ink,1,9,29,9,29,15,23,15,20,18,10,18);poly(brass,2,10,28,10,28,14,23,14,19,17,11,17);dash(3,10,25,gold);dash(9,12,11,amber)})
loose("mold_plastic",()=>{panel(3,10,26,15,steel,silver,iron);for(let x of [6,18]){tile(x,12,8,9,deep);r(x+3,13,2,6,teal);dash(x+1,16,6,teal)}dash(15,11,1,cold);r(15,13,2,10,slate)})
loose("grip_hook",()=>{loop(10,18,7,7,iron);bevel(12,15,21,6,5,steel,silver);tile(18,6,8,4,silver);tile(21,8,4,7,teal)},stickPose(iron,steel))
for(let [id,c] of [["wood_smoother",wood],["metal_smoother",steel]]){
 loose(id,()=>{panel(3,19,26,7,c,silver,deep);tile(9,11,14,9,oak);tile(12,14,8,6,deep);dash(6,22,20,cold)},holdBox(c))
}
loose("pin_reamer",()=>{bevel(5,19,11,13,7,wood,amber);bevel(13,15,24,4,3,steel,silver);strut(9,10,17,18,iron,teal)},stickPose(wood,tan))
loose("auger",()=>{bevel(13,7,13,23,5,iron,teal);strut(6,5,22,5,wood,tan);for(let y of [11,15,19])line(10,y+4,19,y,steel,2);dash(14,26,3,silver)},stickPose(iron,teal))
for(const [id,on] of [["masonrysaw_off",0],["masonrysaw_on",1]])loose(id,()=>{tile(4,9,11,11,slate);tile(6,11,7,6,deep);panel(2,14,18,11,rust,amber,oak);metalDisk(21,17,9);rim(21,17,3,3,steel);if(on){ticks(23,8,3,gold);ticks(27,24,2,red)}},()=>{panel(16,14,11,8,rust,amber,deep);rim(26,16,5,5,steel);if(on)dash(25,10,5,amber)})
loose("misc_repairkit_makeshift",()=>{tile(10,5,12,8,slate);r(12,7,8,5,deep);panel(4,10,24,16,wood,tan,oak);tile(7,12,18,11,iron);strut(10,18,18,12,ash,cold);dash(12,22,9,gold)},holdBox(wood))
loose("needle_curved",()=>{trail(ink,9,6,5,12,5,19,10,25,17,25,22,22,25,16,25,9);trail(silver,9,6,6,12,6,19,11,24,17,24,21,22,24,16,24,9);trail(cold,5,11,5,17,9,22);loop(24,9,3,5,steel);trail(amber,24,9,26,6,29,6,29,14,25,22)})
loose("awl_bone",()=>{bevel(4,18,10,12,8,tan,bone);line(13,16,26,3,ink,3);line(14,17,27,4,bone);dash(11,15,5,oak)},stickPose(wood,tan))
loose("sewing_machine",()=>{panel(3,21,26,5,slate,silver,iron);panel(17,8,10,15,teal,cold,iron);panel(6,7,19,7,teal,blue,slate);tile(6,10,6,7,teal);r(8,16,2,6,steel);rim(25,12,4,5,slate);r(18,4,4,4,amber);dash(6,22,9,bone)})
loose("tailoring_pattern_set",()=>{panel(6,6,20,21,tan,bone,wood);tile(9,8,13,15,ceramic);trail(oak,11,20,13,12,17,10,20,20,11,20);dash(13,22,7,amber)})
loose("carding_paddles",()=>{for(let n of [0,1])at(n*8,-n*3,()=>{strut(8,19,8,24,wood,tan);panel(3,9,14,12,wood,tan,oak);for(let y of [12,15,18])for(let x of [6,9,12])dash(x,y,2,cold)})})
loose("distaff_spindle",()=>{strut(7,5,7,23,wood,tan);rim(9,12,5,7,ceramic);strut(20,8,20,23,wood,tan);rim(22,18,6,3,wood);trail(cold,12,15,16,6,22,11,22,15);dash(19,14,6,ceramic)})
loose("survival_marker",()=>{bevel(6,21,21,6,5,amber,gold);bevel(17,10,22,5,5,deep,steel);dash(6,25,5,iron)},stickPose(brass,amber))
loose("wrist_comp_control wrist_comp_control_music wrist_comp_control_flashlight",()=>{panel(11,4,10,24,iron,steel2,deep);panel(6,9,20,13,steel,teal,iron);tile(8,11,14,8,deep);dash(10,13,10,blue);dash(11,16,4,moss);dash(23,16,2,amber)})
worn("wrist_comp_control wrist_comp_control_music wrist_comp_control_flashlight",()=>{tile(17,15,4,4,steel);dash(18,16,2,blue)})
for(let [id,c,k] of [["adobe_pallet_full",rust,0],["adobe_pallet_done",tan,0],["clay_pallet_full",wood,1],["clay_pallet_done",amber,1]]){
 loose(id,()=>{panel(3,20,26,6,wood,tan,oak);for(let j of [0,1])for(let i=0;i<3;i++)panel(4+8*i,8+6*j,8,7,c,k?amber:bone,oak);for(let x of [6,22])r(x,23,4,3,ink)})
}
for(let [id,grid,c,k] of [["forge","f_gridforge",steel2,0],["char_forge","",wood,0],["char_kiln","",ash,1],["metal_charcoal_kiln","",steel,1],["kiln_full","",tan,1],["kiln_lit","",rust,2],["kiln_done","",iron,1],["kiln","f_gridkiln",ceramic,3],["brick_kiln","",rust,4]]){
 appliance(id,grid,()=>{
   if(k<=2){rim(16,21,10,5,iron);panel(5,11,22,13,c,silver,iron);rim(16,11,11,5,c,tan);oval(16,11,8,3,deep)
     if(k===1){rim(16,10,8,4,c);tab(12,6,8,slate)}
     if(k===2){for(let i=9;i<23;i+=4)poly(i%3?amber:gold,i,13,i+2,4+(i%4),i+4,13)}
     tile(11,17,10,6,deep);striped(13,18,6,4,k===2?red:slate)
   }else{
     panel(5,7,22,20,c,tan,oak);tile(10,12,12,13,deep);rim(16,13,6,4,deep,c)
     if(k===4){tile(13,3,8,6,rust);for(let j of [9,14,20]){dash(6,j,4,oak);dash(22,j,4,oak)}}
     else{rim(15,16,7,7,slate);rim(15,16,4,4,deep);pip(23,12,red)}
   }
   if(id==="forge")pip(23,18,amber)
 })
}
loose("hydraulic_press",()=>{panel(5,22,22,5,iron,silver,deep);for(let x of [6,21])panel(x,6,5,18,rust,amber,oak);tab(5,5,22,rust,amber);tile(13,7,6,10,steel);tab(10,15,12,slate);dash(11,21,10,blue)})
appliance("con_mix","f_gridcon_mix",()=>{bevel(6,23,20,9,4,iron,steel);bevel(21,23,13,11,4,iron,steel);rim(15,13,10,8,brass);rim(22,10,7,6,amber);rim(22,10,5,4,deep);rim(9,24,4,4,steel2);dash(18,26,10,iron)})

// Cooking, preservation and laboratory tools.
for(const [id,installed,c,mode] of [
 ["pressure_cooker","",steel,0],["afs_atompot","",teal,1],["oil_cooker","",wood,2],
 ["char_purifier","f_char_purifier",pine,3],["charcoal_cooker","",iron,2],["atomic_soda_machine","f_gridsoda_machine",slate,4],
 ["food_processor","f_gridfood_processor",teal,5],["microcentrifuge","f_gridmicrocentrifuge",steel,6],
 ["atomic_butterchurn","f_atomic_butter_churn",iron,7],["churn","f_butter_churn",wood,7],
 ["makeshift_sealer","f_gridmakeshift_sealer",pine,8]
]){
 appliance(id,installed,()=>{
   if(mode<3){tile(3,12,26,6,iron);tubing(7,11,18,14,c,cold,slate);rim(16,10,9,4,steel);tile(13,5,6,5,iron);dash(15,5,3,teal)
     if(mode===0)tile(20,4,4,6,slate)
     if(mode===1)triangle(11,14,gold)
     if(mode===2)striped(10,15,12,6,deep)}
   if(mode===3){tubing(9,8,14,18,pine,silver,iron);hatch(12,12,8,6,deep);r(21,19,6,3,teal);r(25,21,2,3,blue)}
   if(mode===4||mode===5){panel(7,18,18,8,c,blue,iron);tile(10,8,12,12,teal);r(11,9,2,10,cold);tab(8,6,16,steel)
      if(mode===4){panel(7,5,6,15,c,cold,slate);tab(7,5,18,c);dash(17,16,4,blue)}else {tile(16,4,5,5,iron);dash(13,15,6,deep)}
      pip(18,21,gold)}
   if(mode===6){panel(5,11,22,15,steel,blue,iron);rim(16,11,11,6,slate);rim(16,11,7,4,deep);for(let x of [12,16,20])r(x,9,2,4,ceramic);tile(10,19,9,5,teal)}
   if(mode===7){tubing(9,12,14,14,c,tan,oak);r(15,4,3,10,wood);tab(11,5,11,steel);if(c===iron)triangle(11,14,amber)}
   if(mode===8){panel(4,15,24,11,iron,teal,deep);bevel(4,16,21,5,5,c,moss);dash(7,20,18,silver);pip(22,22,red)}
 })
}
appliance("3d_printer_advanced","",()=>{
 panel(5,5,22,21,steel,teal,iron);tile(7,8,18,13,deep)
 tab(8,9,16,slate);tile(14,10,6,6,wood);dash(9,18,14,amber)
 rim(23,9,5,5,plum);rim(23,9,2,2,iron);dash(11,22,8,blue)
})
for(const [id,dep,c,h,k] of [
 ["autoclave","f_gridautoclave",steel,silver,0],["electrolysis_kit","f_gridelectrolysis_kit",teal,cold,1],
 ["analytical_set_basic","f_gridanalytical_set",plum,ceramic,2],["chemistry_set_basic","",pine,moss,2],
 ["melting_point","",steel2,silver,3],["spectrophotometer","",steel,cold,4],["dna_editor","f_griddna_editor",slate,blue,5],
 ["balance_small","",iron,blue,6],["ph_meter","",teal,blue,7],["weather_reader","",amber,gold,7],
 ["teleporter","",plum,silver,8],["portal","",pine,teal,8],["telepad","",steel2,blue,9]
]){
 appliance(id,dep,()=>{
   if(k===9){rim(16,17,13,7,iron);rim(16,16,11,6,teal);rim(16,16,8,4,slate);dash(14,16,4,blue);return}
   if(k===7){panel(7,6,12,20,c,h,iron);tile(9,9,8,7,deep);dash(10,11,5,lichen);pip(10,19,gold);trail(silver,14,6,17,3,22,4,25,11);tile(23,10,5,15,steel);return}
   panel(4,11,24,15,c,h,slate);tile(7,19,11,5,deep);dash(9,21,7,blue);pip(22,20,gold)
   if(k===0){panel(4,7,24,17,ash,bone,steel2);metalDisk(14,15,8);rim(14,15,3,3,slate);tile(22,10,4,9,deep);dash(23,14,2,red)}
   if(k===1||k===2){for(let x of (k===1?[8,19]:[7,14,21])){tile(x,6,6,11,x===14?plum:teal);tab(x,5,6,k===1?iron:wood);dash(x+1,13,4,h)}
     if(k===1){trail(red,10,7,10,3,15,3,15,11);trail(blue,22,7,22,3,17,3,17,11)}}
   if(k===3||k===4){panel(6,7,15,10,c,h,iron);if(k===3)tile(11,3,6,11,deep);else dash(10,11,8,amber)}
   if(k===5){tile(9,5,15,13,iron);for(let x of [11,15,19])r(x,7,2,8,teal);dash(11,10,10,cold)}
   if(k===6){rim(16,11,11,5,steel);oval(16,11,8,3,ash);dash(9,10,9,cold)}
   if(k===8){rim(16,12,9,8,iron);rim(16,12,6,5,c);rim(16,12,3,3,blue)}
 })
}
for(const [id,c] of [["microscope",slate],["microscope_dissecting",teal]]){
 loose(id,()=>{loop(16,15,9,9,c);panel(5,22,22,5,c,silver,iron);tile(6,16,14,4,steel);bevel(11,4,17,10,6,c,silver);tile(8,4,7,5,iron);if(c===teal)tile(13,3,7,5,slate)})
}
for(const [id,c] of [["glass_tube_small",teal],["burette",blue]])loose(id,()=>{bevel(6,20,21,5,6,c,cold);dash(8,22,3,slate);if(c===blue){tab(17,8,11,steel);r(20,6,2,6,rust)}})
loose("glass_prism",()=>{poly(ink,3,24,13,6,19,5,29,23);poly(teal,5,23,13,8,22,23);poly(slate,14,7,19,6,28,22,23,22);line(10,17,14,11,cold);dash(9,20,9,blue)})
for(const [id,c] of [["rotovap",teal],["still_lab",amber],["still",wood]]){
 loose(id,()=>{r(5,6,2,17,steel);tab(3,22,26,iron);rim(11,16,6,6,c);tile(9,7,5,8,teal);rim(23,19,5,4,blue);trail(silver,11,9,11,5,23,5,23,16);dash(8,17,7,ceramic);if(c===teal)line(7,13,15,5,slate,2)})
}
loose("gelbox",()=>{panel(5,10,22,14,teal,blue,iron);tile(7,12,18,9,slate);hatch(9,14,15,5,blue);dash(6,22,6,red);dash(20,22,6,deep)})
loose("hydrogen_tank",()=>{tubing(10,9,12,17,amber,gold,slate);tab(12,5,8,steel);dash(11,18,10,cold)})
loose("nitrogen_tank",()=>{tubing(10,9,12,17,steel,silver,iron);tab(12,5,8,steel);dash(11,18,10,cold)})
for(const [id,c] of [["small_space_heater",slate],["large_space_heater",steel]]){
 for(const lit of [false,true])loose(id+(lit?"_on":""),()=>{
   const y=c===slate?12:6;panel(6,y,20,26-y,c,silver,deep);tile(8,y+2,16,20-y,iron)
   hatch(10,y+3,13,18-y,lit?amber:teal);pip(20,21,lit?red:ash);dash(9,22,8,slate)
 })
}
for(const [id,c,n] of [["55gal_firebarrel",slate,9],["30gal_firebarrel",pine,7],["brazier",iron,5],["hobo_stove",rust,4]]){
 loose(id,()=>{tubing(6,23-n*2,20,n*2+2,c,silver,deep);rim(16,24-2*n,10,4,iron);oval(16,24-2*n,7,2,deep);for(let x=9;x<25;x+=4)r(x,20,2,2,ink)})
}
for(const [id,c] of [["metal_smoking_rack",slate],["metal_butcher_rack",steel]]){
 loose(id,()=>{for(let x of [4,23])tile(x,6,5,20,c);tab(3,6,26,c);if(c===slate){for(let y of [12,17,22])tab(6,y,20,c)}else for(let x of [13,19])trail(silver,x,9,x,16,x-2,17,x-3,14)})
}
loose("washboard",()=>{panel(7,6,18,21,wood,tan,oak);tile(9,11,14,13,steel);striped(10,12,12,11,silver);dash(13,8,6,oak)})
loose("sponge",()=>{panel(6,11,20,13,gold,bone,pine);for(let [x,y] of [[8,13],[13,17],[19,14],[22,17]])r(x,y,2,2,brass)})
loose("wild_yeast",()=>{panel(9,10,14,16,wood,tan,oak);tab(8,8,16,steel2);dash(10,13,12,ceramic);dash(13,20,6,amber)})

// A cleared spot has no loose tools. Only the in-progress item shows a plan.
add("f_ground_crafting_spot",()=>{
 for(const x of [3,23])for(const y of [6,24]){
   dash(x,y,6,ash);dash(x,y-1,5,ceramic)
   r(x===3?x:x+5,y===6?y:y-4,1,5,ceramic)
 }
 for(const [x,y] of [[6,19],[20,10],[13,22],[17,6]])dash(x,y,3,ash)
})
loose("craft",()=>{
 panel(4,9,21,16,teal,blue,steel2)
 trail(cold,7,17,7,12,18,12,18,16,14,16,14,19,7,19,7,17)
 tile(3,6,6,20,ceramic);dash(5,23,2,wood)
 bevel(14,21,24,11,4,wood,tan);bevel(20,7,26,13,5,steel,silver)
})
loose("stone_chisel",()=>{
 bevel(5,21,21,5,6,ash,ceramic);strut(5,22,12,15,wood,tan)
 for(const k of [10,12,14])line(k,27-k,k+3,30-k,oak)
 dash(20,6,7,cold)
},stickPose(wood,tan,ash))
loose("tree_spile",()=>{
 bevel(4,20,18,6,6,steel,cold);rim(20,9,6,5,slate);oval(20,9,3,2,deep)
 trail(iron,14,16,16,22,20,22,21,19);dash(16,21,4,steel)
})
loose("shears",()=>{
 loop(9,22,5,5,rust);loop(18,23,5,5,steel)
 bevel(10,18,16,4,4,steel,cold);bevel(15,18,23,6,4,steel,silver)
 bevel(10,17,20,13,3,slate,silver);pip(14,15,gold)
},()=>{strut(19,17,24,12,steel,cold);line(23,12,25,8,silver,2);line(24,13,29,10,cold,2)})
loose("elec_shears",()=>{
 panel(10,9,12,17,teal,silver,slate);tile(8,6,16,7,steel)
 for(let x=9;x<24;x+=3)r(x,4,2,5,cold)
 tile(14,14,5,8,iron);dash(15,16,3,amber);dash(12,25,8,iron)
},holdBox(teal,silver))
loose("butchering_kit",()=>{
 panel(3,9,26,16,oak,tan,deep)
 for(let i=0;i<4;i++){
    const x=5+i*6
    tile(x,8,5,14,silver);tile(x,5+(i%3),4,8,iron);dash(x+1,7+i%3,2,wood)
 }
 tab(3,17,26,wood,tan);eyelet(14,17,amber)
})
for(const [id,c] of [["retort_clay",wood],["retort_copper",rust]]){
 loose(id,()=>{rim(11,18,8,8,c,tan);tile(9,7,6,10,c);bevel(10,6,25,15,5,c,c===wood?tan:amber);dash(6,17,3,bone)})
}
for(const [id,n,c] of [["magazine_battery_heavy_mod",3,amber],["magazine_battery_medium_mod",2,teal],["magazine_battery_mod",1,moss]]){
 loose(id,()=>{
    const x=11-2*n
    trail(red,x+3,12,x+3,6,24,6,25,10);trail(ink,x+6,13,x+6,8,22,8,22,10)
    panel(x,10,8+5*n,16,steel2,silver,deep)
    for(let i=0;i<n;i++){tile(x+4+5*i,12,5,11,iron);dash(x+5+5*i,13,3,c);dash(x+5+5*i,21,3,steel)}
 })
}
for(const up of [false,true]){
 const id=up?"welding_mask_crude_raised":"welding_mask_crude"
 loose(id,()=>{
   loop(15,16,11,9,oak,tan)
   const y=up?4:6
   panel(8,y,19,up?13:21,ash,silver,steel2)
   tile(10,y+3,15,up?7:9,iron);tile(12,y+4,11,up?4:6,pine)
   dash(13,y+5,8,moss);eyelet(7,13,amber);if(!up)striped(12,20,10,4,iron)
 })
 worn(id,()=>{
   r(11,4,7,2,oak);dash(12,4,5,tan)
   if(up){tile(14,0,10,4,ash);dash(17,2,6,pine)}
   else{panel(16,1,9,10,ash,silver,steel2);tile(17,4,7,4,pine);dash(18,5,5,moss)}
 })
}
for(const [id,n] of [["f_control_station",0],["f_cvdmachine",1]]){
 add(id,()=>{
   panel(1,16,30,15,steel2,steel,deep);panel(3,4,26,16,slate,silver,iron)
   tile(6,6,20,11,deep)
   if(n){for(let x of [8,14,20]){tile(x,7,5,9,teal);dash(x+1,9,3,blue)}}
   else{trail(teal,8,13,13,13,15,8,18,14,20,11,24,11);dash(8,8,4,blue)}
   tile(4,21,17,6,iron);hatch(5,22,15,3,steel);pip(23,22,n?amber:moss)
 })
}
function nanoDevice(){
 panel(4,7,24,19,steel2,silver,deep);tile(6,10,12,12,deep)
 tile(8,15,8,6,teal);tile(10,8,5,7,slate);dash(11,14,3,blue)
 tile(19,10,6,8,plum);dash(20,11,3,red);dash(20,21,4,cold)
}
loose("portable_nanofab",nanoDevice)
add("f_nanofab_portable",()=>{panel(1,17,30,14,iron,steel,deep);at(0,-3,nanoDevice);dash(5,26,21,teal)})
for(const water of [false,true]){
 const id=water?"water_mill":"wind_mill"
 function wheel(y,on){
    {
       rim(16,y,12,12,wood,tan);oval(16,y,9,9,deep)
       for(let a=0;a<8;a++){
          let X=Math.round(10*Math.cos(a*Math.PI/4)),Y=Math.round(10*Math.sin(a*Math.PI/4))
          line(15,y-1,15+X,y-1+Y,wood,2);tile(14+X,y-2+Y,5,5,on?teal:tan)
       }
    }
    rim(16,y,4,4,iron,on?blue:steel);dash(15,y,3,on?moss:amber)
 }
 if(!water) {
   function blades(x,y,on){
     for(const [i,j] of [[1,1],[-1,1],[-1,-1],[1,-1]]){
       line(x,y,x+9*i,y+9*j,oak,2)
       poly(ink,x+3*i,y+2*j,x+11*i,y+8*j,x+7*i,y+12*j,x+i,y+4*j)
       poly(on?ceramic:tan,x+3*i,y+3*j,x+10*i,y+8*j,x+7*i,y+11*j,x+2*i,y+4*j)
     }
     rim(x,y,4,4,iron,on?blue:steel);dash(x-1,y,3,on?moss:amber)
   }
   loose(id,()=>{tab(4,22,24,wood,tan);blades(16,14,false)})
   for(const on of [false,true])add("f_"+id+(on?"_active":""),()=>{
     panel(6,18,20,13,wood,tan,oak);tile(13,13,6,11,steel2)
     blades(16,13,on);dash(11,26,10,on?moss:deep)
   })
 }else{
   loose(id,()=>wheel(15,false))
   for(const on of [false,true])add("f_"+id+(on?"_active":""),()=>{
     panel(1,18,30,13,wood,tan,oak);wheel(14,on);tab(4,26,24,wood,on?blue:tan)
   })
 }
}

finish(13);
