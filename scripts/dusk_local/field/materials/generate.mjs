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
const stem='materials';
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


// Fibers, hide and sewing materials. Keep the curled edge and the stitch legible.
for(const [id,c,h,s,selvage] of [
 ["nylon",teal,blue,slate,1],["nomex",tan,bone,oak,1],["neoprene",iron,steel,deep,1],
 ["felt_patch",plum,"#df9d92",grape,0],["faux_fur",ash,bone,steel2,2],
 ["bundle_leather",wood,tan,oak,3],["bundle_rag",silver,cold,slate,3],["bundle_wool",bone,cold,ash,3],
 ["leather_tarp",oak,tan,"#472b28",1],["fiber_mat",moss,lichen,deep,3],
 ["wool_staple",ceramic,bone,steel2,2]
]){
 loose(id,()=>{
  panel(5,12,22,14,s,c,deep);panel(5,8,22,13,c,h,s)
  if(selvage===2)for(let i=5;i<=24;i+=3){const j=2+(i*i%4);r(i,15,j,3+j,c);r(i+1,9,1,j,h);dash(i,20+j/2,2,s)}
  if(selvage===0||selvage===1)for(let i=8;i<25;i+=3){dash(i,16,2,h);if(selvage)dash(i,22,2,h)}
  if(selvage===3){for(let x of [9,20]){tile(x,7,4,19,oak);dash(x+1,8,2,amber);dash(x+1,18,2,tan)}}
  else {poly(s,17,9,26,9,26,17);poly(h,19,9,26,9,26,15)}
 })
}

for(const [id,c,h,s] of [["cured_pelt",wood,tan,oak],["cured_hide",tan,gold,wood]]){
 loose(id,()=>{
   const border=[3,9,8,5,13,8,18,8,23,5,29,8,25,16,29,23,23,27,18,23,13,23,9,27,3,23,7,16]
   poly(ink,...border);poly(s,5,10,8,6,13,9,18,9,23,6,28,9,24,16,27,23,23,25,18,22,13,22,9,25,5,23,8,16)
   poly(c,5,9,8,6,13,9,19,9,23,6,27,9,22,15,25,22,22,23,18,20,13,21,10,24,6,22,9,16)
   trail(h,6,10,8,7,13,10,18,10,23,7)
   if(id==="cured_pelt")for(let i=10;i<23;i+=3){line(i,13,i-1,16,h);line(i+1,17,i,19,s)}
   else {dash(10,13,4,h);trail(s,11,20,16,18,16,16)}
 })
}
for(const [ids,c,hi,band] of [
 ["cordage_6 cordage_36",tan,bone,wood],["cordage_6_leather cordage_36_leather",wood,amber,oak],
 ["string_6_plastic string_36_plastic",blue,cold,slate],["rope_6_plastic rope_30_plastic",amber,gold,rust],
 ["vine_6 vine_30",pine,lichen,moss]
]){
 for(const [size,id] of asList(ids).entries())loose(id,()=>{
   const w=size?11:8
   for(let n=0;n<2+size;n++){const y=20-4*n;oval(15,y,w,5,ink);oval(15,y,w-1,4,c);oval(15,y,w-3,2,deep);dash(11,y-4,7,hi);dash(16,y+3,w-3,band)}
   for(let x of [9,19]){r(x,14-size*4,3,9+4*size,ink);r(x+1,15-size*4,1,7+4*size,band===wood?pine:tan)}
   trail(ink,20,23,24,25,27,21);trail(c,20,22,24,24,27,20)
   if(ids.startsWith("vine")){poly(moss,21,11,23,5,28,5,27,10);line(21,11,25,8,pine)}
 })
}
loose("string_floss",()=>{panel(6,10,18,15,silver,bone,steel);tile(8,7,15,6,teal);trail(cold,12,8,14,5,20,5,25,9,27,20);dash(10,17,10,teal)})
loose("bone_glue",()=>{panel(9,10,14,16,tan,bone,wood);tile(12,7,8,6,gold);tab(10,6,12,wood,gold);tile(9,14,14,9,bone);for(let i of [11,18]){r(i,16,2,2,oak);r(i,19,2,2,oak)}dash(12,18,8,oak)})
loose("bone_heavy",()=>{bevel(7,18,19,6,7,ceramic,bone);for(const [x,y] of [[6,20],[11,25],[20,6],[25,11]])rim(x,y,4,4,ceramic)})
loose("skewer_bone",()=>{bevel(5,23,23,5,3,bone,ceramic);line(24,6,28,2,cold);tile(5,21,5,6,tan)})
for(const [id,c,h,k] of [["acidchitin_piece",pine,lichen,0],["scute_piece",oak,tan,1],["resin_chunk",plum,red,2],["plastic_scrap",blue,cold,3],["link_sheet",steel,cold,4],["wire_mesh",slate,silver,5],["screen_mesh",teal,silver,5],["steel_grille",silver,cold,6],["platinum_grille",ceramic,bone,6]]){
 loose(id,()=>{
   if(k<4){
    for(const j of [0,1])at(7-j*5,0+j*4,()=>{poly(ink,2,9,11,6,19,9,20,15,15,22,5,19);poly(c,4,10,11,7,18,10,19,15,14,20,6,18);trail(h,4,10,11,7,17,10);trail(slate,7,16,10,11,17,12);dash(11,17,4,h)})
   }else{
    tile(5,7,22,18,deep);dash(6,8,20,h)
    if(k===4)for(let j=0;j<4;j++)for(let i=0;i<4;i++){tile(6+5*i+j%2,8+4*j,5,5,c);dash(7+5*i+j%2,9+4*j,2,h);dash(8+5*i+j%2,10+4*j,1,ink)}
    if(k===5){striped(6,9,20,15,c);hatch(7,9,18,15,steel);dash(7,12,11,h)}
    if(k===6){for(let i=7;i<26;i+=4){r(i,9,2,14,c);dash(i,9,2,h)}dash(6,21,20,h)}
   }
 })
}
for(const [id,c,h,s] of [["birchbark",silver,bone,steel],["tanbark",wood,amber,oak],["willowbark",moss,lichen,pine]]){
 loose(id,()=>{for(let i of [0,1,2])at(i*4,-i*2,()=>{panel(5,11,14,15,c,h,s);for(let y of [14,17,20])dash(y%2?6:12,y,4,s);dash(6,23,10,h)})})
}
loose("long_pole",()=>{bevel(2,25,25,2,5,wood,tan);dash(4,28,2,oak);dash(12,19,3,oak)},()=>{bevel(11,23,28,6,4,wood,tan)})
for (const [id,c,h] of [["teeth_serrated",bone,cold],["bee_sting",gold,amber],["wasp_sting",amber,gold],["fighter_sting",rust,amber]]) {

 loose(id,()=>{
   if(id==="teeth_serrated"){for(let i=0;i<3;i++){const x=5+7*i;poly(ink,x,9,x+9,9,x+4,25);poly(c,x+1,10,x+7,10,x+4,22);dash(x+2,10,4,tan)}}
   else{poly(ink,4,26,14,11,23,6,26,10,22,17);poly(c,6,24,15,12,23,8,24,10,21,16);rim(23,9,5,5,c,h);line(16,13,19,16,deep,2);line(11,18,14,20,h)}
 })
}
for(const [id,c,h,n] of [["hickory_root",wood,tan,1],["spurge",moss,gold,3],["sunflower",gold,amber,3],["chamomile",ceramic,gold,4],["lotus",plum,bone,2],["poppy_bud",red,cherry,1],["pinecone",wood,oak,0],["cannabis",pine,moss,2],["biollante_bud",teal,red,2]]){
 loose(id,()=>{
    if(n===0){rim(16,16,7,10,c);for(let y=10;y<23;y+=4)for(let x of [12,16,20])trail(h,x-1,y,x,y+1,x+2,y);return}
    line(9,23,21,9,ink,3);line(10,24,22,10,pine,2)
    for(let x of [10,15]){poly(moss,x,32-x,x-4,26-x,x-3,21-x,x+1,24-x);poly(pine,x+1,34-x,x+10,31-x,x+7,36-x)}
    if(id==="hickory_root"){bevel(7,23,17,13,5,wood,tan);trail(tan,5,26,10,22,11,17);return}
    if(n===1)rim(22,10,5,6,c,h)
    else{for(let i=0;i<6;i++){const a=i*1.0472;rim(21+Math.round(5*Math.cos(a)),11+Math.round(5*Math.sin(a)),4,4,c,h)}rim(21,11,4,4,id==="sunflower"?oak:h)}
 })
}
// Metals, ceramics, glass and mineral samples.
for(const [id,c,h,side] of [
 ["iron_ore",rust,amber,oak],["lead_ore",steel2,silver,deep],["tin_ore",ash,cold,slate],["silver_ore",teal,cold,iron],
 ["gold_ore",brass,gold,steel2],["copper_ore",wood,amber,pine],["material_rhodonite",plum,"#df9d92",grape],
 ["material_zincite",rust,red,deep],["material_shrd_limestone",ceramic,bone,ash],["geode",grape,"#c497cb",steel2],
 ["fuel_briquette",steel2,ash,ink],["concrete",ash,ceramic,steel2]
]){
 loose(id,()=>{
  seed=hash(id)
  for(const [x,y,sz] of [[2,4,0],[9,1,1],[13,7,2]]){
    at(x,y,()=>{
        const shift=rnd(3)
        poly(ink,1,13,4,8+shift,11,6+shift,16,12,12,19,4,19)
        poly(side,2,13,5,9+shift,11,7+shift,15,12,11,18,4,18)
        poly(steel2,2,13,5,9+shift,11,7+shift,9,14,5,17)
        poly(c,3,13,5,10+shift,11,7+shift,13,11,9,15)
        trail(h,4,12,6,10+shift,10,8+shift);dash(7,13,2,h)
        if(sz===2)r(10,12,2,2,c)
    })
  }
 })
}
for(const [id,c,h,s] of [["ruby",cherry,red,grape],["sapphire",slate,blue,iron],["emerald",pine,moss,deep],["amethyst",plum,"#e1bfed",grape],["diamond",blue,cold,slate],["garnet",grape,red,oak],["opal",silver,blue,plum],["peridot",moss,lichen,pine],["alexandrite",teal,"#e1bfed",slate],["citrine",brass,gold,rust],["tourmaline",teal,blue,pine],["aquamarine",teal,cold,slate],["blue_topaz",slate,teal,iron]]){
 loose(id,()=>{poly(ink,5,13,10,7,22,7,27,13,16,26);poly(c,6,13,11,8,21,8,26,13,16,24);poly(s,16,23,19,13,25,13);poly(h,7,13,11,8,15,8,12,13);dash(7,13,18,h);line(13,14,16,21,h);line(15,9,19,12,s);dash(12,9,4,bone)})
}
loose("pearl",()=>{rim(16,17,7,7,silver,bone);oval(15,16,5,5,ceramic);dash(12,14,4,bone)})
for(const [id,c,h,n] of [["steel_armor",steel2,silver,0],["hard_steel_armor",iron,teal,0],["glass_tinted",iron,steel,1],["tempered_glass_sheet",teal,cold,1],["reinforced_glass_sheet",blue,cold,2]]){
 loose(id,()=>{
   panel(3,7,26,19,c,h,slate)
   if(n){line(7,21,15,13,h);line(8,18,12,14,h);line(18,17,23,12,h)
    if(n===2){hatch(6,9,19,14,slate);striped(5,10,22,13,slate);dash(11,16,6,cold)}
   }else{for(let x of [6,23])for(let y of [10,19])eyelet(x,y,silver);dash(11,14,9,h);dash(11,16,9,deep)}
 })
}
for(const [ids,c,h] of [["soft_adobe_brick",tan,gold],["adobe_brick",wood,amber],["fire_brick",cherry,red],["cartridgebrass",brass,gold],["mortar_build",steel,ceramic],["mortar_adobe",wood,tan]]){
 loose(ids,()=>{for(let [x,y] of [[6,9],[4,17],[15,16]]){
    panel(x,y,13,8,c,h,ids==="cartridgebrass"?wood:oak);dash(x+2,y+2,7,h)
 }})
}
for(const [id,c] of [["sandbag",tan],["earthbag",ash]]){
 loose(id,()=>{panel(3,11,25,13,c,bone,oak);rim(5,17,3,6,c);dash(9,14,16,bone);trail(wood,13,19,16,16,20,16);dash(23,16,7,tan)})
}
for(const [id,c,h,t] of [
 ["105mm_casing",brass,gold,0],["120mm_case_base",iron,steel,1],["120mm_casing",steel,silver,0],["25mm_casing",tan,gold,2],
 ["40x53mm_casing",brass,amber,2],["40x46mm_casing",pine,moss,2],["22_casing_new",brass,gold,3],["410shot_hull",rust,red,2],["5x50_hull",plum,tan,3]
]){
 loose(id,()=>{
    const w=t<2?14:t===2?10:8,x=(32-w)/2,y=[6,16,11,10][t]
    tubing(x,y,w,25-y,c,h,oak);rim(16,y,w/2,3,c,h);oval(16,y,w/2-2,1,deep);dash(x+1,22,w-2,gold)
 })
}
for(const [id,c] of [["cannonball_4lb",iron],["cannonball_explosive",steel2]])loose(id,()=>{rim(16,17,10,10,c,steel);dash(10,12,4,teal);if(c===steel2)tile(19,6,6,6,brass)})
for(const [id,c,width] of [["blade",steel,5],["blade_scythe",teal,8]]){

 loose(id,()=>{poly(ink,4,25,6,16,19,4,27,3,19,13,9,24);poly(c,5,23,7,17,19,5,25,4,18,13,9,23)
   line(7,18,18,7,cold);tile(4,21,width,5,slate);eyelet(6,22,cold);if(width===8)trail(silver,9,21,18,16,24,6)})
}
loose("grinder_blade",()=>{metalDisk(16,16,11);rim(16,16,4,4,slate);r(15,15,3,3,deep);line(8,15,10,12,silver)})
loose("manhole_cover",()=>{rim(16,16,13,10,iron);rim(16,16,11,8,steel2);striped(9,12,15,10,ink);hatch(10,11,13,11,ink);dash(14,10,5,silver)})
loose("lock",()=>{loop(16,12,7,8,steel);panel(7,13,18,13,brass,gold,oak);oval(16,18,2,2,ink);r(15,18,3,5,ink)})
loose("welding_components",()=>{panel(3,11,13,15,wood,tan,oak);for(let j=0;j<3;j++)strut(8+4*j,19,18+3*j,6,steel,silver);tab(8,17,16,teal)})

// Fittings and spares.
for(const [id,c,sz] of [["lens",blue,9],["lens_small",teal,6],["peephole",steel2,5]]){
 loose(id,()=>{rim(16,16,sz+2,sz+2,ash);rim(16,16,sz,sz,slate);oval(16,16,sz-2,sz-2,c);line(13,16,16,13,cold);dash(16,19,3,slate)})
}
for(const [id,c] of [["filter_air",rust],["filter_air_makeshift",wood],["filter_liquid",amber],["filter_liquid_makeshift",teal]]){
 loose(id,()=>{
    if(id.startsWith("filter_air")){
        panel(4,8,24,17,c,amber,oak);tile(7,10,18,13,ceramic);hatch(9,11,15,11,tan)
    }else{tubing(9,9,14,16,c,gold,steel2);tile(13,5,6,6,slate);dash(10,17,12,blue)}
    if(id.endsWith("makeshift")){line(8,20,20,11,ink,3);line(9,21,21,12,silver)}
 })
}
for(const [id,c,h] of [["drivebelt",deep,steel],["drivebelt_makeshift",oak,wood]]){
 loose(id,()=>{for(let y of [19,17,15])loop(16,y,12,7,c,h);for(let i=7;i<26;i+=3)r(i,20,1,4,h);if(c===oak)tile(15,20,6,6,steel)})
}
for(const [id,c] of [["element",amber],["condensor_coil",brass],["evaporator_coil",teal]]){
 loose(id,()=>{if(id!=="element")panel(4,6,24,20,iron,silver,deep)
  for(let y=9;y<=22;y+=4){tile(7,y,17,4,c);dash(8,y+1,15,id==="element"?gold:silver);if(y<20)r(y%8===1?21:8,y+2,2,4,c)}
  r(5,10,4,2,silver);r(22,22,5,2,silver)})
}
for(const [id,c] of [["refrigerant_tank",teal],["oxygen_cylinder",pine]]){
 loose(id,()=>{const n=c===pine?3:0;panel(7+n,9,18-2*n,17,c,silver,iron);tab(12,6,8,slate);tile(14,3,4,5,steel);dash(12,3,8,gold);dash(8+n,16,16-2*n,bone);r(9+n,11,2,11,blue)})
}
loose("glowplug",()=>{bevel(6,22,21,7,5,steel,silver);bevel(10,14,15,9,8,ceramic,bone);line(22,9,27,4,amber,2)})
loose("motor_micro",()=>{panel(7,11,15,13,steel,silver,iron);tile(4,12,6,10,teal);tile(20,15,9,5,silver);hatch(13,14,6,5,deep);trail(red,4,19,3,22,10,26)})
loose("thermostat",()=>{panel(5,8,22,16,ceramic,cold,steel);tile(8,11,11,9,slate);dash(10,14,7,lichen);r(21,12,3,2,rust);r(21,17,3,2,teal)})
loose("clockworks",()=>{for(let i=0;i<2;i++){const x=11+10*i,y=19-8*i;for(const [a,b] of [[-2,-9],[6,-2],[-9,-2],[-2,6]])tile(x+a,y+b,5,5,brass);rim(x,y,7,7,brass,gold);rim(x,y,3,3,iron)}})
loose("large_lcd_screen",()=>{panel(2,7,28,18,deep,teal,ink);tile(4,9,24,13,slate);line(7,18,14,11,blue);line(10,18,14,14,teal);dash(23,23,3,moss)})
for(const [id,c] of [["lightstrip_inactive",silver],["lightstrip",lichen]]){
 loose(id,()=>{for(let i=0;i<2;i++){bevel(3+i*6,18+i*5,18+i*6,3+i*5,5,c,c===silver?steel:bone);dash(3+i*6,21+i*5,5,slate)}})
}
for(const [id,c,h] of [["laser_source",red,rust],["impact_fuze",amber,steel],["delay_fuze",teal,steel],["exploding_arrow_warhead",red,iron],["battery_ups",teal,deep],["magazine_battery_light_mod",amber,deep]]){
 loose(id,()=>{panel(9,10,14,16,h,silver,iron);tile(12,6,8,7,steel);dash(10,16,12,c);dash(11,18,10,silver)
  if(id.includes("battery")){r(12,6,2,4,gold);r(18,6,2,4,gold);r(15,15,1,3,c)}
  if(id==="laser_source")rim(16,9,5,5,red)
  if(id==="delay_fuze")rim(16,17,5,5,deep,blue)
  if(id==="exploding_arrow_warhead")poly(red,12,10,16,3,20,10)})
}
for(const [id,c] of [["blank_card",ceramic],["data_card",teal],["gasdiscount_silver",ash],["gasdiscount_gold",gold],["gasdiscount_platinum",blue]]){
 loose(id,()=>{panel(5,9,22,15,c,cold,steel2);r(6,12,20,3,deep);if(id!=="blank_card"){r(9,17,5,4,gold);dash(16,17,7,slate);dash(16,19,4,slate)}})
}
for(const [id,c] of [["medical_sample",red],["alpha_sample",teal],["elfa_sample",moss]]){
 loose(id,()=>{panel(11,7,10,19,slate,blue,deep);r(12,15,8,9,c);r(13,10,1,13,cold);tab(10,5,12,iron)})
}
for(const [id,c] of [["software_math",teal],["software_medical",red]]){
 loose(id,()=>{rim(16,16,11,11,steel,cold);rim(16,16,7,7,c);rim(16,16,3,3,deep);dash(7,12,6,bone)})
}
loose("spare_tire_carrier",()=>{panel(4,16,24,7,steel2,silver,deep);panel(13,7,6,19,steel,blue,iron);rim(16,15,6,6,iron);rim(16,15,3,3,steel)})
loose("ac_unit_item",()=>{panel(2,8,28,17,steel,silver,iron);rim(12,16,7,7,slate);rim(12,16,3,3,deep);striped(20,12,7,9,ink)})
loose("dehydrator_tray",()=>{panel(3,10,26,14,steel2,silver,iron);tile(5,12,22,9,deep);hatch(7,13,19,7,teal)})
loose("radiant_core",()=>{rim(16,16,11,11,iron,steel);rim(16,16,8,8,teal);rim(16,16,4,4,blue);dash(14,15,4,bone)})
loose("tool_rocket_candy",()=>{panel(9,9,14,16,ash,ceramic,iron);tab(8,7,16,slate);dash(10,14,12,rust);dash(13,19,6,bone)})
loose("large_stomach_sealed stomach_sealed",()=>{rim(16,18,10,8,grape,red);tile(10,6,7,9,plum);tab(9,7,10,tan);dash(11,17,6,red)})
loose("RTG_coffee",()=>{panel(7,8,18,18,tan,bone,wood);tab(6,6,20,iron);triangle(11,12,amber)})
loose("tripwire",()=>{loop(13,19,9,6,steel);loop(13,15,9,6,steel);trail(silver,16,19,23,18,28,11,27,6);tile(23,4,7,6,red)})

// Miscellaneous components from dismantling and recovery.
loose("mutant_bug_hydrogen_sacs",()=>{for(let [x,y] of [[9,18],[15,11],[22,18],[16,21]])rim(x,y,6,6,moss,lichen);trail(pine,8,19,15,15,18,17,23,14)})
loose("cobalt_60",()=>{rim(16,18,8,8,slate);rim(16,15,8,6,teal);triangle(11,10,gold)})
for(let [id,c] of [["blunt_roach",tan],["cigar_butt",wood]])loose(id,()=>{bevel(8,18,17,9,6,c,amber);bevel(16,10,18,8,6,steel2,ash)})
loose("torch_done",()=>{strut(7,23,22,8,wood,tan);bevel(15,11,21,5,8,deep,slate);line(16,11,22,17,ash)})
loose("plastic_six_dice",()=>{for(const [x,y,c] of [[14,7,rust],[6,15,ceramic]]){panel(x,y,12,12,c,bone,c===rust?oak:ash);for(let d of [2,5,8])r(x+d,y+d,2,2,ink)}})
loose("puck",()=>{rim(16,20,10,5,deep,slate);rim(16,16,10,5,iron,steel)})
loose("bowling_pin",()=>{rim(16,9,4,5,ceramic);tile(13,10,7,8,ceramic);rim(16,20,6,7,ceramic);dash(14,13,5,cherry);dash(13,15,7,cherry)},()=>{bevel(15,19,23,11,4,ceramic,cold);rim(26,10,4,5,ceramic);dash(22,13,5,rust)})
loose("leather_armor_medium_quadruped",()=>{panel(3,8,26,14,wood,tan,oak);for(let x of [7,19]){tile(x,10,6,15,oak);r(x+2,18,3,3,gold)}dash(5,12,22,tan)})
for(const [id,c,w] of [["damaged_shelter_kit",wood,6],["broketent",pine,5],["largebroketent",slate,7]]){
 loose(id,()=>{panel(4,8,22,16,c,bone,iron);rim(23,16,6,w,c);rim(23,16,3,4,iron);r(7,8,2,16,deep);trail(ink,18,8,14,13,18,17,12,23);dash(5,26,18,amber);line(19,24,27,27,amber,2)})
}
loose("kirpan",()=>{bevel(5,21,13,13,6,oak,gold);bevel(9,12,16,19,4,brass,amber);poly(ink,12,13,25,4,28,2,25,14,17,19);poly(silver,13,13,26,5,23,13,17,18);trail(cold,17,17,23,13,26,5)},()=>{bevel(16,19,21,14,4,wood,tan);poly(silver,20,15,29,6,27,14,23,17);dash(20,14,5,amber)})
loose("ugl_buttstock",()=>{panel(5,11,6,15,iron,silver,deep);bevel(8,15,21,6,6,steel2,steel);bevel(9,21,18,10,4,slate,teal);tile(21,7,6,7,iron)})
for(const [id,c,n] of [["cerberus_laser",rust,1],["gatling_mech_laser_salvaged",amber,2],["recon_mech_laser_salvaged",teal,0],["25mm_autocannon",moss,3]]){
 loose(id,()=>{panel(3,16,13,10,slate,teal,coal);bevel(10,12,20,2,7,steel2,silver);bevel(6,14,14,6,10,iron,c);if(n===2)bevel(20,10,24,6,5,slate,steel)
 if(n===1)tile(17,5,8,8,red);if(n===3)tile(8,16,10,7,slate);dash(6,19,8,c)})
}
loose("bio_blaster",()=>{panel(6,7,20,19,iron,teal,deep);rim(16,15,6,6,steel);rim(16,15,4,4,red);dash(9,23,11,gold);hatch(9,24,13,3,amber)})
loose("autodoc",()=>{panel(4,9,24,17,ash,cold,slate);tile(7,12,13,8,deep);dash(9,15,9,teal);r(19,12,8,9,"#237353");r(22,13,2,7,bone);r(20,15,6,3,bone);for(let x of [6,23])tile(x,5,4,7,steel)})
loose("autodoc_couch",()=>{panel(3,17,26,8,iron,silver,deep);panel(4,11,24,9,teal,blue,slate);panel(3,7,8,12,steel,cold,slate)})
loose("nanofab_body_item",()=>{panel(3,9,26,17,steel,blue,iron);tile(8,13,16,10,deep);r(13,10,6,7,plum);hatch(10,19,12,3,teal);tab(12,6,8,slate)})
loose("nanofab_item",()=>{panel(5,8,22,17,iron,silver,deep);tile(8,11,15,9,plum);dash(10,13,10,bone);dash(10,16,6,amber);pip(22,21,blue)})

finish(13);
