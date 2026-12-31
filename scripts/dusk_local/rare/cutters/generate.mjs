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
const stem='cutters';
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

// Mechanical cutters, fencing gear and unusual powered tools.
// The active ID changes only the blade and indicator, preserving grip and scale.
function glint(x,y,c=blue){
 dash(x-2,y,5,c);r(x,y-2,1,5,c);r(x,y,1,1,bone)
}
function flame(x,y){
 poly(cherry,x-4,y,x-4,y-5,x-2,y-4,x-1,y-10,x+1,y-5,x+4,y-8,x+4,y)
 poly(amber,x-3,y,x-2,y-3,x,y-6,x+2,y,x+3,y)
 dash(x-1,y-2,3,gold)
}
function energy(x,y,heat){
  if(heat)flame(x,y)
  else{trail(teal,x-4,y-2,x-1,y-5,x,y-3,x+4,y-7);dash(x,y-4,2,cold)}
}
function shaft(a,b,c,d,h,edge){
 bevel(a,b,c,d,5,h,edge);line(a+2,b+3,c+2,d+3,steel2)
}
loose("lobotomizer",()=>{
  strut(4,22,20,6,slate,silver)
  poly(ink,11,7,19,8,20,3,28,3,28,11,24,12,24,18,19,15)
  poly(steel,13,8,20,9,21,4,27,4,27,10,22,12,23,16,19,14)
  line(14,9,21,16,cold);line(23,10,26,6,silver);pip(18,9,amber)
},()=>{strut(13,24,26,10,slate,silver);bevel(22,7,28,13,4,steel,silver);dash(26,7,4,teal)})
loose("machete_gimmick",()=>{
 bevel(5,21,13,13,5,oak,tan)
 poly(ink,11,14,20,5,28,4,26,11,15,20);poly(steel,12,14,21,6,27,5,25,11,15,18)
 line(15,17,25,9,cold);for(let k of [16,19,22])dash(k,25-k,2,ink);dash(8,21,2,gold)
},()=>{bevel(19,16,28,7,4,steel,cold);dash(25,9,4,silver)})
for(const [id,c,k]of [["battletorch",wood,0],["shock_staff",slate,1]]){
 for(const on of [false,true]){
   loose(id+(on?(k?"_on":"_lit"):""),()=>{
     shaft(3,23,22,5,c,k?silver:tan)
     if(k){for(let j of [5,9,17,21])line(j,26-j,j+3,29-j,teal,2)
       tile(13,12,6,6,iron);pip(15,14,on?blue:ash)
       if(on){energy(15,13,false);glint(26,5)}
     }else{
       bevel(13,12,21,5,9,oak,wood)
       for(let d of [16,19,22])line(d,26-d,d+5,31-d,ash)
       if(on){flame(22,11);flame(16,15);dash(20,7,5,gold)}
     }
   },()=>{strut(11,26,28,8,c,k?silver:tan);bevel(25,11,28,8,4,k?teal:ash,k?cold:tan)
     if(on){if(k)glint(28,8);else flame(27,11)}})
 }
}
for(const [id,c,k]of [["shock_foil",slate,0],["shock_epee",iron,1],["shock_sabre",brass,2],["shock_rapier",grape,3]]){
 for(const on of [false,true]){
   loose(id+(!on?(k===3?"_off":""):"_on"),()=>{
     const tip=k===1?4:3
     if(k===2){
       poly(ink,10,18,19,10,28,2,27,10,21,14,14,21)
       poly(steel,11,18,26,6,25,10,15,20);line(15,19,26,8,cold)
     }else bevel(10,17,25,tip, k===1?4:3,steel,cold)
     if(on){trail(blue,12,19,16,14,18,15,22,9,24,11,27,5);glint(26,5)}
     bevel(4,23,10,17,5,c,tan)
     if(k===0)bevel(7,14,13,20,4,slate,silver)
     if(k===1)rim(12,19,5,4,c,steel)
     if(k===2)trail(gold,9,16,16,22,12,26,6,26,5,23)
     if(k===3){loop(11,20,6,5,c,tan);bevel(7,14,15,22,3,steel,silver)}
     pip(8,20,on?teal:brass)
   },()=>{bevel(18,18,29,5,k===2?4:3,steel,cold);line(20,12,25,17,c,2)
     if(on){trail(blue,23,13,27,11,27,7,30,8);glint(29,5)}})
 }
}
for(const [id,c,k]of [["shishkebab",rust,0],["firekatana",iron,1],["broadfire",slate,2],["zweifire",steel2,3]]){
 for(const on of [false,true]){
   loose(id+(on?"_on":"_off"),()=>{
     const s=k===0?4:2
     bevel(s-1,24-s,11,14,5,c,tan)
     poly(ink,10,16,18,8,29-s,2,28,6+k,14,22)
     poly(steel,11,16,18,9,28-s,4,27,6+k,14,20)
     line(14,18,25,8,cold)
     if(k===1)line(11,17,26,5,slate)
     if(k>=2)bevel(7,11,16,20,4,c,amber)
     else tab(9,16,7,wood)
     tile(5,19,7,6,c);dash(6,21,4,on?gold:rust)
     if(on){flame(14,16);flame(22,12);line(13,17,23,7,gold)}
   },()=>{
      bevel(16,19,28,6,k>1?4:3,steel,cold);bevel(18,12,24,17,3,c,amber)
      if(on){flame(24,14);flame(28,10)}
   })
 }
}
function saw(x,y,w,c,on){
  panel(x,y,w,7,steel,silver,iron)
  for(let j=x+2;j<x+w-1;j+=3){r(j,y-1,2,2,on?amber:ink);r(j+1,y+6,2,2,on?gold:ink)}
  dash(x+3,y+3,w-6,c)
}
for(const [id,c,double]of [["combatsaw",rust,false],["e_combatsaw",teal,false],["cs_lajatang",wood,true],["ecs_lajatang",slate,true]]){
 for(const on of [false,true]){
   loose(id+(on?"_on":"_off"),()=>{
     if(double){
        strut(8,13,21,13,steel,silver)
        saw(1,10,10,c,on);saw(21,10,10,c,on)
        for(const x of [8,18])panel(x,9,7,12,c,c===wood?tan:teal,iron)
        for(const x of [6,22])dash(x,22,5,on?gold:slate)
     }else{
       loop(8,18,6,6,iron,ash);saw(14,12,16,c,on);panel(7,10,14,14,c,c===rust?amber:blue,iron)
       tile(10,7,9,6,steel);hatch(9,15,9,5,deep);dash(12,21,6,on?gold:ash)
       if(on)for(let x of [22,27])trail(amber,x,10,x+2,7)
     }
   },()=>{
     if(double){strut(12,19,27,13,iron,steel);tile(11,18,7,6,c)}
     tab(21,13,11,steel,on?amber:silver);for(let x of [25,28,30])r(x,12,1,6,on?gold:slate)
     tile(18,12,7,7,c);dash(19,13,5,on?gold:steel)
   })
 }
}

finish(13);
