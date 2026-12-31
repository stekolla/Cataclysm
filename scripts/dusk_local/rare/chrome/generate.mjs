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
const stem='chrome';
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

// The actor base faces right. The engine chooses the facing, composites
// implants below clothing, and draws the wielded layer above the hand.
const site=(id,fn)=>add("overlay_mutation_bio_"+id,fn)
const active=(id,fn)=>add("overlay_mutation_active_bio_"+id,fn)
function plate(x,y,w,h){
  tile(x,y,w,h,steel2);dash(x+1,y+1,w-2,silver)
  if(w>=5)r(x+1,y+2,1,Math.max(1,h-4),teal)
  dash(x+1,y+h-2,w-2,iron)
}
function joint(x,y,c=amber){r(x-1,y-1,3,3,ink);dash(x,y,1,c)}
site("armor_arms",()=>{
  line(11,11,9,13,ink,4);line(12,11,10,13,steel,2);dash(10,12,3,cold)
  plate(8,13,6,5);r(10,17,3,3,iron);dash(10,17,2,silver);joint(12,15)
  r(20,12,2,4,steel);dash(20,12,2,cold);dash(21,16,2,silver)
})
site("armor_legs",()=>{
  for(const [x,k] of [[10,-1],[17,1]]){
    line(x+2-k,20,x+1,24,iron,3);line(x+2-k,20,x+1,24,silver)
    plate(x,23,5,5);joint(x+2,23);dash(x+2,25,2,teal)
    dash(x+1,27,3,slate);dash(x+2,28,4,steel)
  }
})
site("armor_torso",()=>{
  plate(11,10,10,9);r(12,11,4,3,steel);dash(12,11,4,cold);dash(12,13,4,slate)
  line(16,14,19,13,ink);dash(14,15,6,iron);dash(15,16,4,teal);dash(16,18,3,amber)
})
site("armor_head",()=>{
  dash(13,1,7,ink);dash(13,2,7,cold);dash(13,3,8,steel)
  r(12,4,4,4,iron);r(13,4,2,3,steel);dash(14,5,2,teal)
  line(15,6,17,8,silver);dash(17,7,4,slate);dash(18,8,2,iron);r(16,3,2,2,teal)
})
function lens(c,glint){
  r(16,4,6,3,ink);dash(17,5,5,c);dash(19,5,2,glint);dash(14,4,3,steel)
}
site("armor_eyes",()=>lens(teal,bone))
site("sunglasses",()=>lens(deep,slate))
site("blindfold",()=>{lens(iron,slate);dash(16,6,6,iron)})
site("eye_optic",()=>{tile(18,3,5,5,iron);r(19,4,2,2,blue);dash(16,4,3,steel)})
site("eye_enhancer",()=>{dash(18,5,3,teal);dash(20,5,1,cold)})
site("pokedeye",()=>{r(18,4,3,3,oak);dash(19,5,2,iron)})
site("deformity",()=>{line(13,3,17,7,cherry);dash(15,7,3,rust);dash(16,6,2,tan)})
site("targeting",()=>{dash(17,4,4,steel);dash(19,5,2,cherry)})
active("night_vision",()=>lens(pine,lichen))
site("ears",()=>{tile(12,4,4,4,steel);dash(13,5,2,teal)})
active("earplugs",()=>{r(13,5,2,2,iron);dash(13,5,2,gold)})
site("face_mask",()=>{line(15,6,18,8,iron,2);dash(17,7,4,steel);dash(16,6,3,teal)})
site("purifier",()=>{tile(16,7,5,3,slate);dash(17,8,2,ash)})
site("flashlight",()=>{r(19,3,3,2,iron);dash(20,3,2,silver)})
active("flashlight",()=>{r(19,3,4,2,amber);dash(20,3,3,bone);dash(21,4,2,gold)})
active("tattoo_led",()=>{trail(blue,9,16,10,13,12,13,13,11,17,12);dash(10,16,2,cold)})
site("glowy",()=>{r(16,14,3,3,pine);dash(16,15,3,lichen)})
site("gills",()=>{for(const y of [9,11])dash(13,y,3,steel2);dash(14,10,3,teal)})
site("heatsink",()=>{r(7,11,4,7,deep);striped(7,12,3,6,silver)})
active("heatsink",()=>{r(7,11,4,7,iron);for(let y of [12,14,16])dash(7,y,3,amber)})
site("evap",()=>{tile(6,10,5,8,slate);r(7,11,2,4,teal);dash(9,10,3,steel)})
for(const [id,c] of [["cable",brass],["cable_mkII",teal],["batteries",amber],["ups",moss]]){
  const x=id==="ups"?15:id==="batteries"?9:12
  site(id,()=>{tile(x,17,5,5,slate);dash(x+1,18,3,c);dash(x+2,20,2,ink)})
}
for(const [id,c] of [["power_armor_interface",steel],["power_armor_interface_mkII",teal]]){
 site(id,()=>{r(8,10,3,8,iron);for(let y of [10,13,16])dash(8,y,2,c);dash(10,10,3,c)})
}
site("reactor",()=>{plate(6,12,5,9);r(7,14,2,4,moss);dash(7,14,2,amber)})
site("advreactor",()=>{plate(6,11,5,9);r(7,13,2,5,teal);dash(7,13,2,blue)})
site("jointservo",()=>{for(const x of [11,19]){r(x,21,2,6,steel);joint(x,23,silver)}})
active("jointservo",()=>{for(const x of [11,19]){r(x,21,2,6,teal);joint(x,23,gold)}})
site("torsionratchet",()=>{for(const x of [11,19]){tile(x-2,22,4,5,slate);dash(x-1,23,2,brass)}})
site("ankles",()=>{for(const x of [9,18]){r(x,25,5,3,steel2);dash(x+1,26,3,rust)}})
site("hydraulics",()=>{line(12,11,10,15,iron,2);line(12,11,10,15,silver);r(18,21,2,5,steel)})
active("hydraulics",()=>{line(12,11,10,15,iron,3);line(13,11,11,15,amber);r(18,21,2,5,teal);dash(10,24,3,gold)})
site("wings",()=>{plate(6,16,5,6);dash(7,20,3,brass);dash(11,24,3,steel);dash(18,24,3,steel)})
active("wings",()=>{plate(6,16,5,6);dash(7,20,3,gold);r(7,22,2,4,amber);dash(7,22,2,bone);dash(9,26,4,amber);dash(18,26,4,amber)})
active("underwater_propellers",()=>{line(5,10,10,14,slate,3);tile(4,7,4,13,steel);dash(4,12,6,teal);dash(5,11,2,cold)})
active("tools",()=>{tile(8,15,5,5,steel2);dash(9,17,3,gold);line(9,20,7,22,silver);dash(11,18,3,iron)})
site("surgical_razor",()=>{r(9,16,4,4,steel2);dash(9,16,4,silver);dash(10,18,2,teal)})
// Integrated weapons appear in the hand when the actual weapon is equipped.
carry("bio_blade_weapon",()=>{
  tile(19,13,6,6,iron);dash(20,14,4,teal);dash(21,16,3,blue)
  poly(ink,21,15,31,4,31,11,25,18)
  poly(silver,22,15,31,6,30,10,25,17);line(23,15,30,8,cold);line(25,16,29,11,teal)
})
carry("bio_claws_weapon",()=>{
 for(let x of [9,21]){
   tile(x, x===9?16:14,4,5,steel2)
   for(let n of [0,1,2]){
     const y=(x===9?19:15)+n*2
     line(x+2,y,x+7,y+(x===9?3:-2),ink,2);line(x+2,y,x+7,y+(x===9?3:-2),cold)
   }
 }
})
carry("bio_wire_weapon",()=>{
  tile(19,14,6,5,slate);dash(20,15,4,amber)
  trail(ink,23,17,28,14,31,7,27,5,26,9,29,17,27,24)
  trail(blue,23,16,28,13,30,7,27,6,26,8,28,17,26,24)
})
for(const [id,c,z] of [["bio_shotgun_gun",steel,0],["bio_emp_gun",teal,1],["bio_blaster_gun",plum,2],["afs_bionic_rocket",pine,3]]){
 carry(id,()=>{
   panel(18,12,11,7,c,silver,iron);tile(25,12,6,5,steel2);dash(26,13,4,silver)
   if(z===0){r(29,13,2,2,deep);dash(21,16,3,amber)}
   if(z===1)hatch(23,13,7,4,blue)
   if(z===2){dash(26,14,4,red);dash(25,15,5,amber)}
   if(z===3){tile(20,9,10,5,slate);dash(22,10,6,moss)}
 })
}
carry("bio_laser_gun",()=>{line(20,16,25,13,steel,2);dash(24,13,3,red);dash(20,15,3,teal)})
carry("bio_lightning",()=>{tile(19,13,6,6,slate);r(22,14,2,3,blue);trail(teal,25,14,27,12,27,15,30,13)})

finish(13);
