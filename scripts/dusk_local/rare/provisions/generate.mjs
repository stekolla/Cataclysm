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
const stem='provisions';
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

// Portable versions of workshop and household equipment. The full installed
// appliance is separate furniture, with no decorative food or tools on it.
for(const [id,c,n] of [["freezer_industrial",steel,0],["glass_fridge",teal,1],["glass_freezer",blue,2],["oven",silver,3],["recycler_item",slate,4]]){
 loose(id,()=>{
  if(n===4){
    panel(4,7,24,20,pine,steel,deep);tile(8,11,16,11,deep);tab(9,13,14,steel);tile(13,8,6,6,iron)
    for(let x=9;x<24;x+=4)bevel(x,18,x+2,16,3,amber,gold)
    pip(6,9,red);return
  }
  if(n===3){
    panel(4,7,24,20,ash,ceramic,steel2)
    tile(7,14,18,10,deep);dash(8,15,16,silver);dash(9,21,13,steel2)
    for(let x=7;x<25;x+=5)eyelet(x,9,x===7?amber:steel);return
  }
  const y=n===2?12:4
  panel(5,y,22,27-y,c,cold,steel2)
  if(n===0){for(const x of [6,16])panel(x,5,10,19,steel,silver,slate);dash(12,13,8,ink);dash(13,14,6,blue)}
  else{
    tile(8,y+2,16,22-y,slate);line(10,y+8,14,y+4,blue);line(14,y+8,18,y+4,teal)
    if(n===1){dash(9,15,14,teal);r(21,11,2,8,cold)}else tab(10,20,12,steel)
  }
  dash(9,25,8,iron);pip(21,24,teal)
 })
}
loose("multi_cooker_improved",()=>{
 panel(7,11,18,15,steel,silver,slate);tab(3,12,26,steel)
 rim(16,11,9,4,teal,cold);tab(11,6,10,slate)
 tile(10,16,12,7,iron);dash(12,18,6,blue);pip(18,20,amber)
})
for(const [id,c,t] of [["flask_yeast",brass,0],["jar_yeast",tan,1],["clay_yeast",amber,2],["jar_3l_glass_yeast",tan,3],["wild_clay_yeast",moss,4],["kimchi_hydria",cherry,5],["eggs_ferment",ceramic,6],["jar_eggs_pickled",bone,7],["jar_pickles_pickled",pine,8],["pickles_ferment",moss,9],["sauerkraut_ferment",lichen,10]]){
 loose(id,()=>{
   const size=t===3?9:7,top=t===3?7:11
   if([2,4,5].includes(t)){
      rim(16,18,t===5?11:9,9,t===5?grape:wood,tan)
      rim(16,11,8,4,oak,tan);oval(16,11,6,2,c);dash(10,20,12,c)
   }else if(t===0){
      tile(12,5,8,11,teal);rim(16,19,9,8,slate);oval(16,20,7,5,c);tab(11,5,10,wood);dash(10,16,4,bone)
   }else{
      panel(16-size,top,2*size,27-top,slate,silver,iron)
      r(18-size,top+4,2*size-4,19-top,c);tab(16-size,top-3,2*size,t===7||t===8?steel:wood)
      if(t===6||t===7){oval(14,17,2,3,ceramic);oval(18,20,2,3,bone)}
      if(t===8||t===9){r(12,15,2,8,lichen);r(16,16,2,7,pine);r(19,16,2,6,lichen)}
      if(t===10)striped(11,16,10,7,ash)
   }
   if(t<=4||t===6||t>8){dash(13,top+2,2,bone);dash(17,top-5,2,cold);r(13,top-7,1,1,cold)}
 })
}
for(const [id,c,k]of [["drying_meat",rust,0],["drying_veg",pine,1],["drying_fruit",amber,2],["drying_fish",steel,3],["drying_taint",grape,4]]){
 loose(id,()=>{
   panel(3,10,26,15,oak,tan,deep);hatch(6,12,21,11,wood)
   for(const x of [9,16,23]){
     if(k===2){rim(x,16,4,4,c,gold);r(x,15,1,2,wood)}
     else if(k===3){rim(x,17,3,5,c,blue);poly(silver,x,20,x-3,24,x+3,24);dash(x,14,2,ink)}
     else{bevel(x-3,18,x-1,12,5,c,k===1?moss:k===4?plum:tan);dash(x-1,19,3,c)}
   }
 })
}
for(const [id,c,on] of [["plastic_jack_o_lantern",rust,false],["plastic_jack_o_lantern_lit",amber,true]]){
 loose(id,()=>{
   tile(14,5,5,8,pine)
   for(let x of [10,22,16])rim(x,17,7,9,c,tan)
   oval(16,17,10,7,c)
   for(let x of [11,19])poly(on?bone:deep,x-2,16,x,12,x+3,16)
   const color=on?gold:deep;trail(color,9,19,13,22,16,20,19,22,23,18)
 })
}
loose("decorative_wreath",()=>{
 for(let j=0;j<12;j++){
    const x=16+Math.round(9*Math.cos(j*Math.PI/6)),y=16+Math.round(9*Math.sin(j*Math.PI/6))
    rim(x,y,4,4,pine,moss);if(j%3===1)pip(x,y,red)
 }
 bevel(11,20,16,25,4,cherry,red);bevel(19,20,13,25,4,cherry,red)
})
// Scientific samples and anomalous artifacts have identifiable containers.
for(const [i,c,h,n] of [
 ["alien_pod_organ",rust,red,0],["alien_pod_resin",wood,gold,1],["alien_pod_storage",pine,moss,2],
 ["hub_brain_blob_specimen",plum,ash,3],["hub_shoggoth_tissue",grape,red,4],
 ["hub_migo_specimen",brass,amber,5],["hub_signal_tree_organ",sage,lichen,6],
 ["sample_t_substrate",teal,blue,7]
]){
 loose(i,()=>{
   if(n<3){
    rim(16,15,11,12,c,h)
    for(let x of [9,21]){line(16,4,x,11,oak,2);line(x,11,x+1,21,steel2,2);line(x+1,21,16,26,oak,2)}
    rim(16,15,5,8,deep,c);oval(16,15,3,6,c)
    if(n===0)trail(red,16,9,14,14,18,19)
    if(n===1)dash(14,16,4,gold)
    if(n===2)oval(16,14,3,3,slate)
   }else{
    tubing(7,7,18,19,teal,cold,steel2);tile(10,11,12,11,deep)
    if(n===6){for(let x of [11,15,20])line(15,19,x,13,c,2);dash(13,15,5,h)}
    else{oval(16,16,5,4,c);for(let j=0;j<3;j++)dash(13+(j*n)%5,14+j*2,3,h)}
    if(n===7)dash(9,8,12,amber)
   }
 })
}
for(const [id,c,t]of [["hub_migo_control_system",wood,0],["hub_migo_device",slate,1],["standard_template_construct",iron,2],["template_photonics",teal,3]]){
 loose(id,()=>{
   if(t<2){rim(16,15,12,10,c);rim(16,15,8,7,grape,red);for(let x of [9,16,23])line(16,14,x,24,brass,2);rim(16,14,t?4:6,4,t?blue:moss)}
   else{panel(7,8,18,18,c,silver,iron);tile(10,11,12,10,deep)
      trail(teal,12,18,12,13,18,13,18,17,20,17);pip(12,13,t===3?gold:blue);hatch(10,22,12,3,gold)}
 })
}
loose("digital_corrupted_file",()=>{panel(8,5,16,21,steel2,silver,iron);for(let x of [10,13,19])r(x,9,2,6,amber);dash(12,18,11,red);dash(9,20,9,teal)})
loose("architect_cube",()=>{panel(6,6,20,20,teal,silver,iron);panel(10,10,12,12,slate,blue,deep);tile(13,13,6,6,blue)})
loose("radiation_triangle",()=>{poly(ink,2,25,16,4,30,25);poly(gold,4,24,16,6,28,24);triangle(11,13,amber)})
loose("onyx_eye",()=>{rim(16,16,12,8,iron);rim(16,16,7,7,deep);oval(16,16,3,5,plum);dash(15,13,3,cold)})
for(const [id,c] of [["debug_active_relic_test",ash],["debug_active_relic_test_on",moss],["debug_gps_device",teal]]){
 loose(id,()=>{panel(8,6,16,20,iron,c,deep);tile(11,9,10,9,c);dash(12,20,7,teal);eyelet(15,12,ink);if(c===teal)r(11,3,2,6,silver)})
}

finish(13);
