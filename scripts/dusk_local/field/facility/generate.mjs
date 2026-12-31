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
const stem='facility';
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


// Industrial ground and modular equipment.
const concrete="dusk_t_concrete_00",floor="dusk_t_floor_02",metal="site_t_metal_floor";
function other(sheet,key,ids) {
 const rows=JSON.parse(readFileSync(new URL("../equipment/pngs_"+sheet+"_32x32/entries.json",import.meta.url)))
 const entry=rows.find(e=>asList(e.id).includes(key))
 if(!entry)throw Error(key)
 const keys=asList(ids).filter(i=>!supplied.has(i))
 if(keys.length)tiles.push({...entry,id:keys.length===1?keys[0]:keys})
}
other("town","t_strconc_wall","t_sconc_wall")
other("town","t_railing","t_metal_railing")
other("ground","t_concrete","t_thconc_floor_no_roof t_thconc_y_no_roof t_thconc_y t_thconc_floor_olight")
function joined(id,bg,draw){
 const images=[]
 for(let mask=0;mask<16;mask++){
   add(id+'_'+String(mask).padStart(2,'0'),()=>draw(mask))
   images.push(tiles.pop().fg)
 }
 const parts={center:[15],corner:[3,10,12,5],t_connection:[7,11,14,13],edge:[9,6],end_piece:[1,2,8,4],unconnected:[0]}
 const additional_tiles=Object.entries(parts).map(([id,states])=>({id,fg:states.length===1?images[states[0]]:states.map(n=>images[n]),bg}))
 tiles.push({id,fg:images[0],bg,rotates:false,multitile:true,additional_tiles})
}
joined("t_conveyor",concrete,mask=>{
  // Four rails around an inset rubber bed. A branch opens a gap in its rail.
  const n=mask&8,e=mask&2,s=mask&1,w=mask&4
  const x0=w?0:2,x1=e?32:30,y0=n?0:2,y1=s?32:30
  r(x0,y0,x1-x0,y1-y0,ink)
  r(w?0:3,n?0:3,(e?32:29)-(w?0:3),(s?32:29)-(n?0:3),"#293941")
  for(let i=0;i<32;i+=8){
    if(mask===6||mask===2||mask===4||mask===0){if(i<4&&!w)continue;r(i,6,2,20,deep);r(i+2,6,1,20,steel2)}
    else if(mask===9||mask===1||mask===8){if(i<4&&!n)continue;dash(6,i,20,deep);dash(6,i+1,20,steel2)}
    else {
       if(i>6&&i<26){
        if(n)r(i,0,1,6,slate);if(s)r(i,26,1,6,slate)
        if(e)dash(26,i,6,slate);if(w)dash(0,i,6,slate)
       }
    }
  }
  for(const [a,b] of [[n,0],[e,1],[s,2],[w,3]])for(let u=0;u<32;u++){
      const openLeft=[w,n,w,n][b],openRight=[e,s,e,s][b]
      if(!openLeft&&u<2||!openRight&&u>29||a&&u>=6&&u<=25)continue
      const edge=(i,c)=>{if(b%2)r(b===3?i:31-i,u,1,1,c);else r(u,b===0?i:31-i,1,1,c)}
      edge(2,ink);edge(3,u===10||u===21?amber:steel);edge(4,u===10||u===21?brass:slate);edge(5,ink)
  }
  if(![0,1,2,4,6,8,9].includes(mask)){
    rim(16,16,10,10,steel2,steel);rim(16,16,8,8,iron,slate);rim(16,16,3,3,slate,teal)
  }
})
joined("t_sewage_pipe",concrete,mask=>{
 const x0=mask&4?0:11,x1=mask&2?32:21,y0=mask&8?0:11,y1=mask&1?32:21
 function rail(i,c){if(mask&6)dash(x0,i,x1-x0,c);if(mask&9)r(i,y0,1,y1-y0,c)}
 for(let i=8;i<24;i++)rail(i,i===8||i===23?ink:i===10?silver:i<13?steel:i<19?steel2:iron)
 if(mask&6)for(let x of [5,24])if(x>=x0&&x<x1)cap(x,7,4,18,slate,steel)
 if(mask&9)for(let y of [5,24])if(y>=y0&&y<y1)cap(7,y,18,4,slate,steel)
 if(mask!==6&&mask!==9){rim(16,16,10,10,steel);rim(16,16,7,7,slate);eyelet(14,14,blue)}
})
add("t_scrap_floor",()=>{
 r(0,0,32,32,"#43545a")
 r(0,0,1,32,"#54686c");r(31,0,1,32,"#35464d")
 dash(0,0,32,"#526569");dash(0,31,32,"#344750")
 for(let x of [2,28])for(let y of [2,28])dash(x,y,2,"#2e4247")
 for(let [x,y] of [[5,8],[9,22],[23,18],[25,5]]){dash(x,y,3,"#3b4d54");dash(x-1,y+1,4,"#4b6167")}
})
add("t_grate t_grate_indoor",()=>{tile(0,0,32,32,steel2);tile(2,2,28,28,deep);hatch(4,4,25,24,slate);striped(3,3,26,26,iron);dash(2,2,28,steel)},{bg:concrete})
for(let [id,c] of [["t_window_alarm",teal]]){
 add(id,()=>{panel(0,1,32,29,slate,c,deep);tile(2,4,28,22,"#36616e");line(7,16,15,8,teal);line(7,20,10,17,blue);line(19,17,25,11,c);r(15,4,2,22,iron);dash(2,15,28,iron);dash(1,27,30,steel);tile(23,18,6,7,bone);dash(24,20,4,rust);dash(24,21,4,rust)},{bg:floor})
}
for(let [id,c] of [["t_gates_control_brick t_gates_control_brick_lab",rust],["t_gates_control_concrete t_gates_control_concrete_lab",ash],["t_gates_control_metal t_gates_control_metal_lab",steel2]]){
 add(id,()=>{panel(4,6,24,22,c,c===rust?tan:silver,iron);tile(7,8,18,17,deep);rim(16,16,7,7,steel);rim(16,16,5,5,iron);bevel(14,15,21,7,4,steel,blue);rim(23,9,3,3,amber);dash(10,23,11,steel2)},{bg:id.includes("metal")?metal:concrete})
}
function cabinet(c){panel(1,3,30,27,c,silver,deep);tile(4,7,23,19,iron)}
for(let [id,c,h,n] of [
 ["t_machinery_heavy",iron,amber,0],["t_machinery_light",steel2,teal,1],["t_machinery_electronic",iron,blue,2],
 ["t_machinery_old",oak,rust,3],["t_recycler",slate,amber,4],["t_sewage_pump",iron,pine,5],
 ["t_current_trans",steel2,teal,6],["t_potential_trans",iron,brass,7],["t_switchgear_s",slate,silver,8],
 ["t_switchgear_l",steel,cold,9],["t_sai_box",steel,ceramic,10],["t_generator_broken",iron,amber,11],["t_plut_generator",pine,lichen,12]
]){
 if(supplied.has(id))continue
 add(id,()=>{
   if(n<=3||n===11||n===12){
     cabinet(c)
     if(n===0||n===1||n===3){tile(4,10,24,12,c);hatch(5,11,19,10,deep);rim(10,16,8,8,h);rim(10,16,5,5,slate);rim(10,16,3,3,deep)
       if(n!==1){for(let x of [18,23])tubing(x,9,5,14,h,steel,deep)}
       else{tile(18,4,10,10,teal);tile(20,6,6,6,deep);pip(21,19,moss)}
       if(n===3){trail(rust,2,3,11,4,16,8);line(19,16,28,23,wood,2)}
     }else{r(5,9,12,8,deep);hatch(20,9,6,14,ink);dash(7,11,8,h);dash(7,14,5,h);for(let x of [6,10,14])pip(x,20,x===10?moss:amber)
       if(n===11){trail(ink,2,4,10,9,6,15,15,18,15,23);trail(red,24,22,29,29,23,30,20,27)}
       if(n===12)triangle(7,9,amber)}
     dash(5,27,22,steel2)
   }
   if(n===4){panel(1,3,30,26,c,silver,deep);tile(4,7,24,13,ink);for(let i=4;i<26;i+=4)poly(steel2,i,8,i+2,14,i+4,8);for(let i=0;i<4;i++)line(5+i*4,24,8+i*4,21,h);pip(24,22,red)}
   if(n===5){r(0,11,32,11,ink);r(0,12,32,8,slate);dash(0,13,32,steel);panel(6,4,20,25,h,moss,deep);metalDisk(16,17,9);rim(16,17,4,4,rust);dash(9,6,14,amber)}
   if(n===6||n===7){panel(2,9,28,21,c,steel,deep);for(let x of n===6?[5,13,21]:[8,18]){tubing(x,10,6,15,h,tan,iron);striped(x,12,6,12,deep);tile(x+1,2,4,9,ash);dash(x,4,6,deep);dash(x,7,6,deep)}}
   if(n>=8&&n<=10){const a=n===8?6:2;panel(a,3,32-2*a,27,c,h,iron);tile(a+3,6,26-2*a,9,slate);hatch(a+4,8,24-2*a,6,deep);if(n!==10)triangle(11,17,amber);else{dash(9,20,14,h);dash(9,23,14,h)}r(27-a,18,2,5,h)}
 },{bg:concrete})
}

// Fixtures around garages, loading yards and work tents.
for(const [id,c,h] of [["f_flagpole_metal",steel,silver],["f_flagpole_wood",wood,tan],["f_utility_pole",oak,tan]]){
 if(supplied.has(id))continue
 add(id,()=>{rim(16,27,8,4,slate);tile(14,1,5,26,c);r(15,2,1,24,h);rim(16,3,3,3,h);if(c===oak){for(let y of [5,11]){tab(4,y,24,c,h);for(let x of [7,22])tile(x,y-2,3,6,steel)}}else{trail(ash,19,4,22,8,21,19,18,23);dash(19,18,4,h)}})
}
add("f_cable_connector",()=>{panel(9,13,15,12,iron,silver,deep);for(const [x,c] of [[11,red],[18,teal]])tile(x,9,4,8,c);trail(ink,12,9,9,6,3,9,3,22,7,26,14,26);trail(rust,12,10,9,7,4,10,4,22,8,25,13,25);trail(blue,19,9,24,7,27,9,27,20,23,25)})
add("f_electrical_conduit",()=>{bevel(14,0,14,27,5,slate,silver);panel(10,11,12,12,steel,blue,iron);triangle(11,12,gold)})
for(const [id,c] of [["f_light_switch",slate],["f_light_switch_on",gold]]){
 add(id,()=>{panel(10,7,12,18,ash,ceramic,steel);tile(13,11,6,9,deep);r(14,c===gold?12:16,4,3,c)})
}
for(const [prefix,c,h,sd] of [["f_canvas",steel2,steel,deep],["f_large_canvas",pine,moss,"#334947"]]){
 let heavy=prefix.includes('large')
 add(heavy?"f_large_groundsheet":"f_groundsheet f_canvas_floor",()=>{r(0,0,32,32,heavy?"#525f4b":"#495b5f");dash(0,0,32,sd);dash(2,1,29,c);r(0,0,1,32,sd);r(1,3,1,27,c);dash(6,22,3,c);dash(9,21,4,c);r(25,7,1,5,c)})
 add(prefix+"_wall",()=>{r(0,0,32,32,sd);r(1,2,30,25,c);dash(2,2,28,h);dash(3,25,26,h);for(let x of [3,25])r(x,5,3,18,sd)
  for(let x of [7,21]){line(x,6,15,16,sd);line(15,16,x,24,sd)}
  for(let x of [2,27])eyelet(x,2,silver);r(14,2,3,25,c);r(16,2,1,25,h)})
 add(prefix+"_door",()=>{panel(0,1,32,29,c,h,sd);for(let x of [3,25])tile(x,4,4,25,sd);r(14,3,4,25,sd);for(let y=6;y<26;y+=4)dash(14,y,4,tan);dash(11,20,4,silver);dash(18,20,4,silver)})
 add(prefix+"_door_o",()=>{for(let x of [1,23]){panel(x,2,8,28,c,h,sd);tile(x,12,8,5,wood);dash(x+1,13,6,tan)}dash(8,4,16,c)})
}
add("f_plastic_groundsheet",()=>{r(1,2,30,28,"#345568a6");dash(1,2,30,teal);r(1,2,1,28,teal);for(let x of [2,27])for(let y of [3,26])eyelet(x,y,ash)})
add("f_leather_tarp",()=>{r(1,2,30,28,oak);r(3,4,26,23,wood);for(let i=3;i<28;i+=3){dash(i,4,2,tan);dash(i,27,2,tan)}})
add("f_fiber_mat",()=>{r(1,3,30,26,wood);striped(1,4,30,24,tan);for(let x of [3,27])r(x,3,2,26,oak)})
for(const [id,c,w] of [["f_55gal_firebarrel",iron,11],["f_30gal_firebarrel",pine,9],["f_hobo_stove",rust,7]]){
 add(id,()=>{tubing(16-w,8,w*2,20,c,steel,deep);rim(16,8,w,5,c,silver);oval(16,8,w-2,3,ink);tab(15-w,16,w*2+2,slate);hatch(18-w,22,w*2-3,4)})
}
for(const [id,c] of [["f_metal_butcher_rack",steel],["f_butcher_rack",wood],["f_hanging_meathook",slate]]){
 add(id,()=>{if(c!==slate)for(let x of [3,24])panel(x,5,5,25,c,silver,deep);tab(1,4,30,c);for(let x of c===slate?[16]:[11,21]){trail(ink,x,6,x,19,x-4,20,x-5,16);trail(silver,x+1,7,x+1,19,x-3,21,x-5,17)}})
}
for(const [type,c] of [["metal_smoking_rack",steel],["smoking_rack",wood]])for(let active of ["","_active"]){
 add("f_"+type+active,()=>{for(let x of [3,24])panel(x,4,5,25,c,silver,deep);for(let y of [5,11,17,23])tab(2,y,28,c,c===wood?tan:silver);if(active)for(let x of [8,15,22]){dash(x,27,4,rust);dash(x+1,27,2,amber)}})
}
add("f_shredder",()=>{panel(6,7,20,21,iron,silver,deep);tile(4,5,24,8,slate);dash(7,8,18,deep);hatch(11,14,11,9,steel);pip(23,10,red)})
add("f_recycler",()=>{panel(2,3,28,27,slate,teal,deep);tile(5,6,22,14,iron);hatch(6,9,20,10,ink);tab(5,11,22,steel);triangle(11,17,gold)})

finish(13);
