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
const stem='devices';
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

// On-screen state indicators live on the devices themselves. No baked light.
const mint="#83c59e",rose="#c98080"
function meter(x,y,w,h,c){
  tile(x,y,w,h,deep)
  for(let i=2;i<w-2;i+=3){
    const n=1+(i*2)%(h-3)
    r(x+i,y+h-1-n,2,n,c)
  }
}
for(const [id,c,k] of [["laptop",slate,0],["control_laptop",steel,1],["laptop_boris",pine,2]]){
 for(const mode of k===2?[""]:["_screen_lit","_music"]){
   const music=mode==="_music", color=k===2?moss:music?teal:blue
   loose(id+mode,()=>{
     if(k===1){tile(23,4,4,13,iron);dash(24,5,2,cold)}
     panel(4,7+k,24,15,c,silver,iron)
     if(music)meter(6,10,20,10,teal)
     else{tile(6,9+k,20,10,color);for(let y=12+k;y<18+k;y+=2)dash(9,y,y%3?11:6,c)}
     if(k===1){dash(6,18,12,amber);pip(23,19,red)}
     panel(2,20,28,6,silver,cold,slate);hatch(6,21,20,2,iron);dash(13,24,6,steel)
   },holdBox(c,silver,color))
 }
}
for(const [id,c,k] of [["smart_phone",slate,0],["afs_atomic_smartphone",teal,1],["wrist_comp_budget",iron,2]]){
 for(const mode of ["music","flashlight"]){
   const light=mode==="flashlight",key=id+"_"+mode,h=light?gold:teal
   loose(key,()=>{
    if(k===2){
      panel(11,4,10,24,steel,ash,iron);panel(6,9,20,14,c,silver,iron)
      if(light)tile(9,12,13,8,bone);else meter(9,11,13,9,blue)
      pip(23,13,h)
    }else{
      panel(9,5,14,21,c,silver,iron)
      if(light){tile(11,8,10,12,blue);r(12,6,5,3,bone);dash(13,17,6,teal)}
      else meter(11,8,10,13,h)
      dash(14,22,4,k===1?amber:silver)
      if(k===1){r(20,10,2,6,amber);dash(13,6,6,gold)}
    }
   },()=>{panel(21,9,8,11,c,teal,deep);r(23,11,4,5,light?bone:blue)})
   if(k===2)worn(key,()=>{tile(17,15,4,4,iron);dash(18,16,2,h)})
 }
}
loose("directional_antenna",()=>{
 for(let k=0;k<4;k++)bevel(5+k*4,14-3*k,14+3*k,23-4*k,3,steel,silver)
 strut(5,23,23,5,slate,cold);tile(3,21,7,6,iron);dash(5,23,3,red)
},stickPose(slate,silver))
for(const [id,c,k] of [["noise_emitter",steel2,0],["noise_emitter_on",steel2,1],["radio_repeater_mod",pine,2]]){
 loose(id,()=>{
    tile(7,5,4,13,iron);dash(8,6,2,silver)
    panel(4,10,24,16,c,silver,iron);rim(13,18,7,7,steel);rim(13,18,5,5,k===1?teal:deep)
    if(k===2)hatch(10,15,7,7,cold);else oval(13,18,2,2,k===1?bone:steel)
    for(let y of [15,19])pip(22,y,k===0?ash:y===15?amber:mint)
    if(k===1){trail(gold,21,9,23,4);trail(amber,25,9,28,7)}
 },holdBox(c,steel,k===1?gold:teal))
}
for(const [id,c,k] of [
 ["radio_mod",pine,0],["light_detector",teal,1],["battery_ups_toggle",amber,2],
 ["bio_powershot",steel,3],["unbio_powershot",rust,4],["robofac_test_data",blue,5]
]){
 loose(id,()=>{
   tile(7,10,18,14,c)
   for(let x=9;x<=21;x+=3)r(x,22,2,3,gold)
   if(k===0){r(10,6,2,7,silver);r(21,4,2,11,silver);trail(ink,14,15,20,15,20,19,11,19);pip(10,13,amber)}
   if(k===1){rim(16,13,6,6,slate);oval(16,12,3,3,blue);dash(14,11,3,bone);dash(10,20,11,teal)}
   if(k===2){trail(red,9,12,8,5,15,6,16,8);trail(ink,12,11,12,8,19,4,23,6)
       tile(11,12,11,9,iron);dash(13,15,7,teal);dash(13,18,5,amber)}
   if(k===3||k===4){tile(9,7,6,14,iron);tile(17,7,6,14,slate);for(let y of [10,13,16]){dash(10,y,4,blue);dash(18,y,4,k===4?amber:cold)}}
   if(k===5){tile(10,13,10,8,iron);dash(11,15,7,gold);dash(13,18,4,teal);r(22,11,1,8,ceramic)}
 })
}
for(const [id,c,k] of [["hub_robotics_controller",steel2,0],["bionic_scanner_on",teal,1],["genome_sampler",steel,2],["mind_splicer",plum,3],["item_var_viewer",pine,4]]){
 loose(id,()=>{
   if(!k){tile(6,3,4,12,steel);tile(22,3,4,12,steel);panel(3,10,26,15,c,teal,iron)
     for(let x of [8,24]){rim(x,17,4,4,deep);r(x-1,13,2,5,ash)}
     dash(12,14,8,blue);pip(13,18,amber);return}
   if(k===3){panel(3,9,26,17,ash,cold,steel2);trail(plum,6,20,5,10,11,6,24,5,24,18)
     line(20,13,25,22,slate,2);line(25,13,20,22,slate,2)}
   if(k===2){
     bevel(9,22,13,14,7,steel2,silver)
     panel(6,8,18,11,c,cold,iron);tile(9,10,11,5,teal);dash(11,12,6,blue)
     tile(21,10,6,6,iron);dash(26,12,4,teal);pip(7,9,amber);return
   }
   const x=k===3?7:10
   panel(x,6,12,20,c,silver,iron);tile(x+2,9,8,8,deep)
   trail(blue,x+3,13,x+4,13,x+5,11,x+6,14,x+8,12)
   for(let y of [18,21])for(let i=0;i<3;i++)r(x+2+i*3,y,2,2,y===18?blue:slate)
   if(k===1){dash(13,7,6,gold);dash(14,5,4,bone)}
 },holdBox(c,teal,k===2?mint:blue))
}
loose("e_handcuffs",()=>{
 for(const x of [9,23])loop(x,17,7,8,steel,cold)
 tab(10,14,13,iron);dash(14,15,5,red)
},()=>{loop(24,15,5,5,steel);dash(20,15,4,red)})
loose("bullet_vibrator_on",()=>{bevel(7,20,20,7,7,silver,cold);dash(12,19,4,red);dash(13,12,4,plum)})
loose("power_portal_key",()=>{panel(4,10,24,15,slate,silver,deep);dash(6,13,20,teal);loop(18,18,6,5,plum);tile(7,16,5,5,gold)})
for(const [id,c,k] of [["pocket_dimension_key",blue,0],["debug_testing_dimension_travel",gold,1],["debug_testing_dimension_travel_return",plum,2]]){
 loose(id,()=>{bevel(7,21,19,9,5,steel,c);loop(21,10,7,7,c);dash(7,23,6,c);dash(12,19,4,cold);if(k)dash(19,10,4,c)})
}
loose("canister_goo",()=>{tubing(8,9,16,17,steel,silver,slate);tile(13,5,7,5,iron);tile(12,12,9,10,pine);dash(13,15,6,lichen);pip(18,7,moss)},holdBox(steel,moss))
loose("vortex",()=>{
 poly(ink,3,24,10,8,22,8,29,24);poly(steel2,5,23,11,9,21,9,27,23)
 tab(4,22,24,steel);rim(16,15,5,5,deep,silver);r(14,14,4,3,red)
})
loose("scrap_trader_power_controller",()=>{panel(3,8,26,17,pine,moss,iron);tab(4,12,24,slate);hatch(7,17,10,5,deep);tile(19,11,6,9,steel);dash(8,10,7,gold)})
for(const [id,c,n] of [["hub_energy_thermal_assembly",rust,0],["hub_energy_plasma_equipment",plum,1],["hub_energy_pulse_generator",teal,2]]){
 loose(id,()=>{panel(4,11,24,14,slate,silver,iron);tile(8,6,16,16,c)
   if(!n)hatch(10,9,13,10,amber);if(n===1){rim(16,13,7,7,c);rim(16,13,4,4,blue)}
   if(n===2)for(let x of [10,15,20])tile(x,4,4,15,blue)
   pip(24,18,n===2?amber:cold);dash(11,22,9,teal)
 })
}

loose("hub_energy_field_equipment_case",()=>{
    tile(11,6,10,7,iron);dash(13,8,6,silver);
    panel(3,10,26,17,slate,steel,deep);dash(5,16,22,ink);
    for(const x of [7,22])tile(x,14,3,6,silver);
    dash(12,20,8,gold);
},holdBox(slate,silver));
loose("hub_conductive_root_junction",()=>{
    bevel(10,20,21,9,7,brass,gold);loop(22,9,5,5,silver);
    for(const [x,y,X,Y] of [[4,13,12,17],[6,23,13,17],[14,27,16,18],[24,24,18,16],[27,15,19,16],[10,6,14,15]]){
        bevel(x,y,X,Y,4,oak,gold);
    }
    loop(15,16,6,5,oak,gold);trail(gold,10,18,15,15,20,17);
});

finish(13);
