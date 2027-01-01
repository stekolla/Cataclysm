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
const stem='machines';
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


// Shop furniture. The table is a bare deck with the tool fixed to it.
// Loose stock can therefore come and go without any painted clutter.
const ironBlue="#3e686e", mint="#9dd4c8", painted="#40787e", foot="#183242", hard="#344956";
const shadow=()=>r(2,25,28,6,"#07161d7a")
function dial(x,y,c=ceramic){rim(x,y,3,3,c,silver);r(x,y-1,1,2,ink)}
function warning(x,y){for(let a=0;a<3;a++)line(x+3*a,y+2,x+2+3*a,y,gold)}
function deck(x,y,w,c=steel){
 cap(x,y,w,7,c,silver);dash(x+1,y+5,w-2,hard)
 for(let v of [x+2,x+w-4])r(v,y+3,2,1,slate)
}
function bench(c=painted,full=false){
 shadow()
 if(full)panel(4,14,24,16,c,teal,deep)
 else for(let x of [4,22])panel(x,14,6,16,c,teal,deep)
 if(!full)beam(7,22,18,5,iron)
 deck(1,11,30)
}
function wheel(x,y,z=5){rim(x,y,z,z,deep,teal);r(x-1,y-1,3,3,steel);dash(x-1,y-1,2,silver)}
function control(x,y,n=2){
 tile(x,y,3+4*n,6,deep);for(let i=0;i<n;i++)r(x+2+4*i,y+2,3,2,[red,moss,teal][i%3])
}
function blade(x,y,a){for(let i=0;i<10;i++){const t=2*Math.PI*i/10;r(x+Math.cos(t)*a-1,y+Math.sin(t)*a-1,2,2,ink)}
 rim(x,y,a-1,a-1,steel,cold);rim(x,y,3,3,iron);r(x,y,1,1,gold)}
function rails(){for(let x of [6,24]){r(x,8,2,9,deep);dash(x,9,2,blue)}}
function motor(x,y,c=rust){panel(x,y,11,8,c,amber,oak);hatch(x+2,y+3,6,3)}
add("f_bandsaw",()=>{
 bench(painted,true);panel(5,3,8,15,painted,mint,foot)
 panel(5,2,17,7,ironBlue,mint,foot);cap(17,3,5,7,brass,amber)
 r(18,8,2,9,deep);r(19,9,1,7,cold);dash(3,16,26,steel);wheel(13,23,6);control(21,18,1)
})
add("f_tablesaw",()=>{
 bench(painted,true);blade(16,12,8);deck(1,13,30);dash(12,14,9,deep);r(14,12,4,3,silver)
 panel(4,8,5,12,iron,silver,deep);dash(9,18,18,tan);warning(18,21);wheel(10,23)
})
add("f_mitresaw",()=>{
 bench(slate);panel(8,6,5,9,slate,cold,deep);bevel(7,4,20,7,5,brass,gold)
 blade(18,11,8);poly(ink,9,8,13,2,22,2,27,7,27,11,22,8,14,8)
 poly(brass,10,8,14,3,22,3,26,7,26,9,22,7,14,7);dash(14,3,8,gold);tab(2,15,28,iron,silver)
 bevel(21,6,26,3,4,iron,teal);r(14,18,4,3,amber)
})
add("f_planer",()=>{
 bench(ironBlue,true);panel(3,5,26,13,brass,gold,rust)
 tile(6,9,20,7,deep);striped(7,10,18,4,steel);deck(5,14,22);control(10,22,2);r(26,3,2,5,ink);dash(24,2,6,teal)
})
add("f_jointer",()=>{
 bench(ironBlue);panel(6,6,20,8,painted,mint,iron);dash(9,9,14,teal)
 deck(0,11,16);deck(16,13,16);tile(14,11,5,7,deep)
 poly(ink,11,12,13,8,20,9,22,13,18,16,12,16);poly(amber,12,12,14,9,19,10,21,13,18,15,13,15)
 motor(9,20)
})
add("f_router",()=>{
 bench();tab(3,6,11,iron,teal);tab(18,6,11,iron,teal);for(let x of [4,24])tile(x,8,4,8,rust)
 rim(16,13,6,4,iron);tile(14,7,5,8,silver);dash(15,8,3,amber);panel(11,18,10,9,brass,gold,rust);hatch(13,21,6,4)
})
add("f_drophammer",()=>{bench(iron,true);for(let x of [5,22])tile(x,3,5,17,slate);panel(3,2,26,7,ironBlue,mint,iron);tile(11,7,10,7,steel);tile(10,12,12,5,iron);tab(9,19,14,steel);warning(12,23)})
add("f_laser_cutter",()=>{bench(hard,true);panel(1,4,30,17,ceramic,cold,steel);tile(3,7,21,9,ironBlue);dash(4,9,19,teal);tile(14,8,6,6,slate);r(16,14,1,2,red);control(24,8,1);striped(7,21,17,6,ink)})
add("f_lab_bench f_hub_surgery",()=>{bench(steel,true);panel(1,3,30,16,steel,cold,slate);for(let x of [6,17]){tile(x,19,9,9,slate);dash(x+2,21,5,silver)}dash(3,16,26,mint)})
add("f_survivors_workbench",()=>{bench(wood);panel(0,4,32,15,wood,tan,oak);for(let y of [9,13])dash(1,y,30,oak);for(let x of [2,27])tile(x,4,4,15,steel);cap(3,13,10,8,iron,teal);dash(4,16,8,steel);r(7,19,2,5,slate);dash(4,22,8,silver)})
add("f_robobench",()=>{bench(hard,true);panel(1,5,30,14,iron,silver,deep);tile(4,8,24,8,steel2);control(17,21,2);bevel(1,10,6,1,5,brass,gold);bevel(6,1,14,5,5,brass,gold);wheel(8,4,4);tile(14,6,5,5,teal)})
for(const [id,c,h] of [["f_3d_printer",teal,cold],["f_3d_printer_advanced",plum,"#ebae9e"]]){
 add(id,()=>{
   shadow();panel(2,3,28,26,slate,h,deep);tile(5,7,22,15,ink);r(6,8,20,12,iron)
   for(let x of [7,23])r(x,8,2,13,steel);dash(8,10,16,h);tile(11,8,8,7,c);r(14,15,2,2,brass)
   tab(6,18,20,c,h);tile(6,23,10,4,teal);dash(19,24,7,h)
   if(c===plum){rim(23,6,5,5,c);rim(23,6,2,2,iron)}
 })
}
for(const [id,c,h,k] of [["f_welderrig",brass,gold,0],["f_forgerig",rust,amber,1],["f_craftrig",painted,mint,2],["f_reloading_station",wood,tan,3],["f_adv_butchery",slate,silver,4],["f_chemistry_set",slate,blue,5],["f_chemlab",ironBlue,cold,6]]){
 add(id,()=>{
    bench(c,true);control(9,21,3)
    if(k===0){panel(3,4,15,15,c,h,oak);tile(6,7,9,5,deep);dash(8,9,5,blue);striped(6,13,9,5,deep);tube(20,5,7,17,teal);trail(ink,10,17,14,22,23,21,28,14,27,8);dash(24,6,6,silver)}
    if(k===1){panel(4,4,24,16,c,h,deep);tile(8,8,16,9,deep);striped(9,10,14,7,iron);r(23,1,3,6,steel);dash(6,6,21,amber)}
    if(k===2){panel(3,5,26,13,c,h,deep);tile(6,7,20,8,iron);tile(17,8,8,7,ceramic);r(12,8,2,9,steel);r(22,4,2,6,silver)}
    if(k===3){panel(6,2,12,17,rust,amber,oak);tile(11,6,7,8,deep);tile(14,4,4,8,silver);bevel(16,14,25,3,4,steel,teal);rim(27,4,3,3,rust);tab(4,16,20,c,h)}
    if(k===4){r(3,1,3,14,steel);r(25,1,3,14,steel);tab(2,1,28,iron);trail(cold,12,4,12,9,9,10,8,8);panel(2,12,28,7,steel,cold,iron)}
    if(k>=5){panel(1,13,30,7,steel,cold,iron);tube(5,6,7,10,mint);tube(18,9,9,7,plum);trail(silver,8,7,8,3,22,3,22,10);if(k===6)dial(23,5)}
 })
}
function tube(x,y,w,h,c){panel(x,y,w,h,c,cold,iron);r(x+2,y+2,1,h-4,cold);tab(x,y-1,w,steel)}
add("f_robotic_arm",()=>{shadow();panel(5,21,22,9,iron,steel,deep);bevel(8,19,12,5,8,brass,gold);bevel(13,4,21,10,6,brass,gold);wheel(15,7);wheel(11,21);tile(22,11,7,5,iron);for(let x of [22,27])r(x,16,2,4,steel)})
add("f_robotic_assembler",()=>{bench(iron,true);panel(2,2,28,18,brass,gold,oak);tile(5,5,22,12,iron);for(let x of [7,19]){tile(x,5,6,6,steel);r(x+2,11,2,3,cold)}warning(12,22)})
add("f_anvil",()=>{shadow();panel(6,18,20,11,wood,tan,oak);tile(4,18,24,5,iron);tile(10,12,12,9,hard)
 poly(ink,0,6,29,6,29,13,25,13,20,17,10,17);poly(iron,2,7,28,7,28,12,24,12,20,16,11,16)
 dash(2,7,26,cold);dash(6,9,21,steel);r(22,8,3,2,deep)})
add("f_bellows",()=>{shadow();for(let n of [8,4,0])at(0,n,()=>{poly(ink,2,8,13,3,22,6,29,15,19,20,10,17);poly(n?oak:wood,4,8,13,4,21,7,27,15,19,19,11,16);trail(tan,5,8,13,4,21,7)});rim(14,11,4,4,oak);tab(22,10,9,steel)})

// Differentiate the masonry, steel and wire-wound parts of a forge.
for(const [id,c,h,k] of [
 ["f_forge",iron,steel,0],["f_forge_rock",steel2,ash,1],["f_arc_furnace",ironBlue,mint,2],
 ["f_arcfurnace_full",ironBlue,mint,3],["f_clay_kiln",wood,tan,4],["f_kiln_empty",oak,brass,5],["f_kiln_full",oak,brass,6],
 ["f_kiln_metal_empty",slate,silver,7],["f_kiln_metal_full",slate,silver,8],
 ["f_ore_smelter_empty",steel2,brass,9],["f_ore_smelter_full",steel2,brass,10]
]){
 add(id,()=>{
   shadow()
   if(k===0){panel(3,11,26,18,c,h,deep);panel(4,4,10,12,c,h,deep);tile(1,12,30,10,steel);tile(4,14,24,5,deep);hatch(6,15,20,4,steel2);tile(10,23,13,5,ink);dash(11,24,10,slate);return}
   const full=[3,6,8,10].includes(k),arc=[2,3].includes(k),brick=k===1||k===4||k===5||k===6||k>8
   rim(16,23,13,7,hard);panel(3,11,27,14,c,h,foot);rim(16,11,13,7,c,h);oval(16,11,10,4,ink)
   if(brick){for(let j=0;j<2;j++)for(let i=0;i<4;i++){const x=3+i*6+j*2;cap(x,15+j*5,7,6,c,h)}}
   else {tab(3,16,27,iron,steel);hatch(7,21,19,5,ink)}
   if(full){rim(16,11,10,5,steel2);tab(12,8,8,iron);dash(10,13,12,rust)}
   if(arc){for(let x of [6,14,22])tile(x,1,5,11,slate);control(10,19,3)}
   if(k===1){for(let x=5;x<=26;x+=5)rim(x,20,3,4,ash);tile(12,18,9,9,deep)}
   if(k===4||k>8){panel(18,1,8,10,c,h,deep);tile(11,18,11,9,ink);striped(12,20,9,5,c)}
 })
}
for(const [id,c,n] of [["f_air_compressor",rust,0],["f_air_filter",steel,1],["f_standing_tank",teal,2],["f_standing_tank_plumbed",steel,3],["f_steam_turbine",slate,4],["f_chemical_mixer",moss,5],["f_capacitor",ironBlue,6],["f_wood_keg",wood,7]]){
 add(id,()=>{
   shadow()
   if(n===0||n===4){for(let x of [7,21])wheel(x,26,4);panel(2,13,28,14,c,silver,n?deep:oak);rim(8,20,6,6,c);panel(8,4,16,10,iron,teal,deep);hatch(10,7,9,5);dial(24,10)
     if(n)for(let x=12;x<=24;x+=4)r(x,14,2,12,silver)
     else{dash(15,18,10,amber);dash(15,20,6,tan)}return}
   if(n===1){panel(3,3,26,26,c,silver,slate);tile(6,6,20,17,deep);striped(7,7,18,16,steel);dash(8,25,6,teal);return}
   tubing(5,8,22,20,c,n===7?tan:cold,n===7?oak:iron);rim(16,8,11,5,c);tab(12,5,8,iron)
   if(n===7){hatch(10,13,12,12,oak);tab(5,14,22,iron);tab(5,21,22,iron)}
   else if(n===6){for(let x of [9,19])tile(x,3,5,8,gold);triangle(11,15,amber)}
   else if(n===5){panel(10,2,12,9,iron,silver,slate);control(10,17,2)}
   else {tile(9,2,6,6,slate);dash(7,2,10,red);r(20,13,3,11,deep);r(21,14,1,9,blue);tab(5,17,12,steel);if(n===3)bevel(23,18,27,24,5,steel,silver)}
 })
}
for(const [id,c,n] of [["f_battery_small",pine,6],["f_battery_motorbike_small",amber,6],["f_battery_motorbike",rust,7],["f_battery_car",ironBlue,9],["f_battery",slate,10],["f_battery_large",pine,12],["f_battery_huge",ironBlue,13]]){
 add(id,()=>{shadow();const x=16-n,y=21-n;panel(x,y,2*n,29-y,c,silver,deep);tile(x+1,y-3,4,5,red);tile(x+2*n-5,y-3,4,5,slate)
 dash(x,y+4,2*n,deep);poly(gold,16,y+5,20,y+5,17,y+10,20,y+10,13,26,16,y+12,12,y+12)
 trail(ink,x+3,y-3,x+2,y-5,4,y-5,2,15,2,25,9,29);trail(rust,x+3,y-3,x+2,y-4,4,y-4,3,15,3,25,9,28)})
}
for(const [id,c] of [["f_solar_unit",ironBlue],["f_solar_unit_v2",slate],["f_foldable_solar_unit",pine]]){
 add(id,()=>{shadow();for(let x of [6,22])tile(x,15,4,14,steel);panel(1,3,30,22,steel,silver,iron);for(let y of [5,11,17])for(let x of [3,10,17,24]){tile(x,y,6,6,c);dash(x+1,y+1,4,teal)};if(c===pine)r(15,3,2,22,deep)})
}
for(let [name,mode] of [["grid_floodlight",0],["water_purifier",1],["electric_well_pump",2],["space_heater",3],["space_heater_large",4],["minifridge",5],["minifreezer",6],["freezer_industrial",7]]){
 for(let state of ["","_off","_on"]){
   const id="f_"+name+state,lit=state==="_on",power=lit?amber:state?red:deep
   if(supplied.has(id))continue
   add(id,()=>{
     shadow()
     if(mode===0){tile(13,17,6,10,slate);panel(7,25,18,5,iron,silver,deep);panel(3,4,26,16,steel,silver,deep);tile(6,7,20,10,lit?gold:steel2);hatch(7,8,18,8,lit?bone:steel);pip(11,27,power);return}
     if(mode===2){panel(2,21,28,7,iron,silver,deep);panel(4,7,13,16,painted,mint,deep);wheel(10,15,5);bevel(14,12,23,12,6,steel,silver);tile(22,12,6,11,steel);pip(21,23,power);return}
     const w=mode===7?30:mode===3?19:24,x=Math.floor((32-w)/2),y=mode===3||mode===6?11:4
     panel(x,y,w,29-y,mode>4?steel:ironBlue,silver,iron)
     if(mode>4){panel(x+2,y+2,w-5,20-y,steel2,teal,hard);dash(x+4,16,w-10,silver);r(x+3,20,w-7,6,slate)}
     else if(mode===1){for(let x of [8,16])tubing(x,9,7,14,teal,cold,slate)}
     else{tile(x+3,y+3,w-6,19-y,deep);hatch(x+4,y+4,w-8,17-y,lit?amber:steel2)}
     pip(x+w-7,24,power);dash(x+4,25,5,teal)
   })
 }
}
for(const [id,c,h,k] of [
 ["f_gridwelder",brass,gold,0],["f_gridgunkit",pine,moss,1],["f_gridsmallgunkit",pine,lichen,2],["f_gridmicrowave",ash,silver,3],
 ["f_gridhotplate",steel,ceramic,4],["f_gridvac_sealer",ironBlue,blue,5],["f_gridcoffeemaker",wood,ceramic,6],["f_griddehydrator",teal,silver,7],
 ["f_gridsolderingiron",brass,amber,8],["f_recharge_station",ironBlue,blue,9],["f_charger",iron,silver,10],["f_grid_plut_generator",pine,gold,11]
]){
 add(id,()=>{shadow();const y=k===2||k===4||k===5||k===8?14:7
 panel(3,y,26,27-y,c,h,deep);tab(1,25,30,iron);trail(ink,4,20,0,23,1,28,9,29)
 if(k===0){tile(6,10,19,7,ink);dash(8,13,8,blue);control(9,18,2);loop(23,18,6,8,steel)}
 if(k===1||k===2){tile(10,y-3,12,5,steel2);dash(4,y+5,24,ink);for(let x of [8,20])tile(x,y+4,4,6,steel)}
 if(k===3){tile(5,10,17,13,deep);striped(7,12,13,9,iron);r(23,11,3,5,teal);r(24,18,2,3,red)}
 if(k===4)for(let x of [10,21])loop(x,19,5,4,slate)
 if(k===5){bevel(3,14,21,5,5,steel,blue);dash(7,19,18,cold);pip(21,21,red)}
 if(k===6){tile(7,13,16,12,deep);tube(10,14,10,10,wood);dash(9,10,8,amber)}
 if(k===7)striped(6,11,19,12,iron)
 if(k===8){strut(8,18,22,4,iron,teal);bevel(17,9,22,4,5,brass,gold);panel(16,13,10,11,slate,silver,deep);pip(6,20,red)}
 if(k===9||k===10){for(let x of [6,12,18])tile(x,11,6,12,iron);control(10,6,k===9?3:2);dash(6,18,14,teal)}
 if(k===11){triangle(11,12,gold);hatch(6,10,5,13,deep);hatch(23,10,5,13,deep)}
 })
}

finish(13);
