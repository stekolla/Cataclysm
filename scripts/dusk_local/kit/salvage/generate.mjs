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
const stem='salvage';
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
// Kitchenware, provisions, carry bags, components and finds.
const carryBag=c=>()=>{tile(19,14,11,9,c);dash(20,15,9,silver);tile(22,11,6,5,slate)};
const bands=(y,w,c)=>{dash(16-Math.floor(w/2),y,w,c)};
for(const [id,c,lip,n] of [['jar_3l_glass',teal,slate,0],['jar_3l_glass_sealed',teal,red,1],['jar_sauerkraut_pickled',moss,gold,1],['flask_glass',blue,silver,2],['flask_hip',steel,wood,3],['power_armor_canteen power_armor_2lcanteen',slate,silver,3],['2lcanteen',pine,steel,4],['canteen_wood',wood,amber,4],['waterskin waterskin2 waterskin3',oak,wood,5],['jerrycan_big jerrycan_carbon',cherry,steel,6]]){
 loose(id,()=>{
 if(n<2){panel(8,9,16,17,c,blue,slate);r(10,12,12,10,iron);r(11,12,2,9,silver);line(13,20,19,14,c);tile(9,6,14,5,lip);dash(10,7,12,silver);if(!n)dash(12,8,8,deep)}
 if(n>=2&&n<6){if(n===5){
   poly(ink,15,7,21,12,26,22,19,27,8,24,7,15);
   poly(wood,15,8,20,13,25,21,19,26,9,23,8,15);
   trail(amber,10,20,10,15,15,10);line(11,23,18,25,oak);
   trail(oak,15,9,6,6,3,12,7,17)}
 else if(n===4){rim(16,17,10,10,c,lip);dash(9,17,14,iron);dash(10,18,12,lip)}
 else if(n===2){rim(15,18,8,8,c);rim(15,18,6,6,slate,silver)}
 else {panel(8,9,16,17,c,silver,iron);tile(10,14,12,7,lip);dash(11,16,6,bone)}
 tile(13,6,6,6,c);tile(12,4,8,5,lip);dash(13,5,6,bone)}
 if(n===6){tile(12,4,12,9,c);r(14,6,8,5,deep);tile(7,6,5,6,lip);panel(5,9,21,18,c,red,oak);line(9,12,20,22,oak,2);line(9,22,20,12,amber,2)}
 },carryBag(c))
}
for(const [id,c,top,b] of [['bucket',slate,silver,0],['plastic_pot_flower',rust,amber,0],['pot_makeshift',iron,silver,1],['pot_makeshift_copper',rust,amber,1],['clay_pot clay_hydria jug_clay clay_canister clay_watercont',wood,amber,2],['bowl_clay',wood,amber,1],['can_food_unsealed',moss,steel,3],['can_drink_unsealed',cherry,silver,4],['can_medium_unsealed can_food_big_unsealed',rust,steel,3],['styrofoam_cup',bone,cold,5],['55gal_drum',slate,teal,6],['30gal_drum',teal,silver,6],['hazardous_waste_drum',amber,gold,6],['keg keg_steel',steel,silver,6],['wooden_barrel wooden_barrel_small 30gal_barrel',wood,oak,6],['trash_can_empty',iron,steel,6],['crucible',iron,steel,2]]){
 loose(id,()=>{
 const h=[14,11,12,14,15,13,17][b], w=[9,10,9,7,6,6,10][b], y=25-h;
 rim(16,23,w-2,3,c,top);r(16-w,y,w*2+1,h,ink);r(17-w,y,2*w-1,h-2,c);r(18-w,y,2,h-2,top);
 if(b===0||b===5){poly(ink,15-w,y,18-w,y+h,15-w,y+h);poly(ink,17+w,y,17+w,y+h,14+w,y+h)}
 if(b===1){tile(2,14,7,5,slate);tile(23,14,7,5,slate)}
 if(b===2){rim(16,18,10,8,c,top);bands(15,18,top);bands(21,18,oak)}
 if(b===3||b===4){r(17-w,y+4,w*2-1,5,bone);dash(18-w,y+6,w,iron)}
 if(b===6)for(let a of [13,20]){bands(a,21,ink);bands(a-1,19,top)}
 rim(16,y,b===2?6:w,3,id.includes("drum")?c:ink,top);bands(y-2,b===2?8:w,top);
 if(id==="bucket"){trail(steel,8,13,9,7,14,4,19,4,23,9,24,13);dash(13,4,6,bone)}
 if(id.includes("drum"))r(20,7,3,2,deep)
 },id==="bucket"?carryBag(c):null)
}
for(const [id,c,h] of [['mess_kit',steel,silver],['mil_mess_kit',pine,moss],['mess_tin',teal,cold],['survivor_mess_kit',wood,gold]]){
 loose(id,()=>{panel(5,11,21,13,c,h,iron);rim(15,11,10,4,c,h);dash(6,16,19,deep);for(let x of [7,20]){r(x,10,2,13,ink);r(x,13,2,4,h)}strut(13,14,15,9,steel,silver);dash(14,9,11,silver)},carryBag(c))
}
for(const [id,c,shape] of [['esbit_stove',iron,0],['gasoline_cooker popcan_stove',pine,0],['hotplate',steel,1],['waffleiron',silver,2],['dehydrator',slate,3],['toaster',teal,4],['microwave',silver,5],['vac_sealer',blue,4],['can_sealer',slate,6],['soda_machine',red,6],['coffeemaker',iron,7],['atomic_coffeepot',teal,7],['multi_cooker water_purifier',silver,3],['pastaextruder',steel,8]]){
 loose(id,()=>{
 if(shape<3){panel(5,12,22,13,c,silver,iron);rim(16,13,10,6,iron);rim(16,13,7,4,shape===0?rust:slate,silver);
 if(shape===0){dash(6,12,20,ink);r(15,8,2,11,deep);dash(13,20,6,amber)}
 if(shape===1)rim(16,13,4,2,deep,red);
 if(shape===2){for(let x=10;x<23;x+=3)r(x,10,1,7,iron);for(let y of [11,14])dash(10,y,13,ink)}
 pip(21,21,red);return}
 const narrow=[6,7].includes(shape);
 panel(narrow?8:4,shape===4?12:narrow?5:9,narrow?16:24,narrow?21:shape===4?14:17,c,silver,iron);
 if(shape===3)for(let y of [12,15,18,21]){dash(6,y,19,ink);dash(8,y+1,15,teal)}
 if(shape===4){dash(7,14,17,ink);dash(7,16,17,ink);pip(21,20,red)}
 if(shape===5){panel(5,10,17,13,iron,teal,deep);line(8,18,13,13,slate);dash(23,12,3,moss);pip(23,16,red)}
 if(narrow){tile(10,11,12,12,deep);dash(12,9,6,amber);panel(12,16,8,7,shape===7?wood:blue,silver,deep);dash(15,12,3,teal);r(21,7,2,3,red)}
 if(shape===8){tile(7,6,10,6,slate);tile(20,13,10,6,silver);for(let x of [24,26,28])r(x,16,1,9,gold);rim(13,17,5,5,iron);dash(11,17,5,silver)}
 })
}
loose("leather_funnel",()=>{tile(14,15,5,12,oak);poly(ink,4,8,28,8,18,21,14,21);poly(wood,6,9,26,9,18,19,14,19);rim(16,9,11,4,oak,gold)});
for(const [id,c,n] of [['box_medium',wood,17],['box_large box_huge',wood,24],['carton_sealed carton_unsealed',silver,14],['heatpack',red,15],['condom',plum,13],['shavingkit',teal,18],['bag_iv',blue,13]]){
 loose(id,()=>{const x=16-Math.floor(n/2),y=26-Math.min(n,20);
 panel(x,y,n,26-y,c,c===wood?amber:bone,oak);
 if(c===wood){dash(x+1,y+5,n-2,oak);r(14,y+1,4,9,amber);dash(15,y+3,2,bone);r(x+3,18,6,4,bone);dash(x+4,20,4,slate)}
 else if(id==="condom")rim(16,19,5,5,plum,silver);
 else {tile(x+2,y+3,n-4,6,deep);dash(x+3,y+5,n-6,cold);dash(x+4,y+7,4,gold)}})
}
loose("leather", () => {
    poly(ink, 5, 11, 19, 6, 27, 18, 27, 21, 12, 26);
    poly("#855843", 6, 11, 19, 7, 26, 18, 12, 23);
    poly(oak, 6, 11, 12, 23, 26, 18, 26, 20, 12, 25);
    trail("#b9754d", 7, 11, 19, 7, 25, 17);
    poly(oak, 16, 8, 19, 7, 23, 13, 16, 12);
    trail("#b9754d", 16, 8, 16, 12, 22, 13);
    for (let i = 0; i < 5; i++) r(12 + i * 3, 21 - i, 1, 1, amber);
});
loose("plastic_sheet", () => {
    poly(ink, 4, 8, 23, 7, 27, 22, 10, 24);
    poly("#4f9398", 5, 9, 22, 8, 26, 22, 10, 23);
    line(10, 23, 26, 22, teal);
    line(17, 10, 20, 19, teal);
    panel(5, 6, 21, 7, "#4f9398", blue, steel);
    r(22, 8, 3, 4, teal);
    r(23, 9, 2, 2, ink);
});
for(const [id,c,mode] of [["bag_body_bag",iron,1],["bag_canvas bag_canvas_small",wood,0],["camelbak",pine,2],["rag_bloody",silver,4]]){
 loose(id,()=>{if(mode>=3){poly(ink,5,9,14,6,25,10,27,20,17,26,6,21);poly(c,6,10,13,7,24,11,26,19,16,25,7,20);line(8,11,14,9,amber);line(16,24,21,14,steel);if(mode===4){oval(15,14,5,3,rust);r(16,16,3,6,cherry)}return}
 tile(11,5,10,9,slate);tile(7,10,19,13,iron);panel(9,8,15,19,c,silver,deep);
 if(!mode){tile(12,16,9,8,c);dash(13,19,7,amber)}
 if(mode===1){r(16,8,1,17,steel);pip(15,12)}
 if(mode===2){trail(blue,18,10,24,6,26,7,28,16);tile(12,13,8,11,teal);dash(13,16,6,cold)}})
}
loose("balloon",()=>{rim(15,12,8,9,cherry);tile(13,20,5,4,rust);trail(silver,15,23,18,25,14,28)});
loose("diamond",()=>{poly(ink,4,13,10,7,22,7,28,13,16,26);poly(blue,6,13,10,9,22,9,26,13,16,24);poly(teal,6,14,26,14,16,24);trail(cold,12,14,16,9,20,14,16,23,12,14);dash(7,13,16,bone)});
for(const [ids,c,k] of [['spiral_stone',steel,0],['petrified_eye',slate,1],['magic_8_ball',deep,2],['frisbee disc_golf',red,3]]){
 loose(ids,()=>{rim(16,16,10,k===3?6:10,c);if(k===0)trail(blue,10,19,10,13,14,10,20,10,22,14,22,19,18,22,15,22,13,19,13,15,17,14,19,17,16,18);
 if(k===1){rim(16,16,9,5,bone);rim(16,16,4,5,teal);r(16,14,2,5,deep)}
 if(k===2){rim(16,16,6,6,bone);stamp(['kkk','k k','kkk','k k','kkk'],15,14)}
 if(k===3)dash(11,17,10,amber)})
}
for(const [ids,c] of [['creepy_doll',plum],['straw_doll',wood]])loose(ids,()=>{for(let a of [-1,1]){line(16+a*2,19,16+a*6,25,wood,4);line(16+a*4,15,16+a*10,12,amber,2)}
 panel(11,12,11,10,c,gold,deep);rim(16,10,6,6,amber);for(let i of [13,18])r(i,9,2,2,ink);dash(15,13,3,rust);dash(12,5,10,c)});
for(const [id,c] of [['comb_pocket',teal],['hairbrush',plum],['chipper',steel]]){
 loose(id,()=>{
 if(id==='comb_pocket'){
  panel(7,12,18,4,c,silver,deep);
  for(let x=8;x<=23;x+=3){r(x,15,2,6,ink);r(x,15,1,5,silver)}
  return
 }
 bevel(7,22,16,13,5,c,gold);
 if(id==='hairbrush')rim(20,12,7,8,c);else panel(5,10,22,5,c,silver,deep);
 for(let i=0;i<7;i++)r(id==='hairbrush'?15+i*2:6+i*3,12+(i%2),1,5,iron)})
}
for(const [id,c] of [['motor motor_small',steel],['fan',slate],['wheel wheel_small',iron],['muffler',slate],['well_pump',pine],['foot_crank',silver]]){
 loose(id,()=>{if(id==='muffler'){strut(3,22,21,4,iron,steel);bevel(6,14,15,5,11,steel,silver);dash(11,20,6,slate);return}
 if(id.startsWith('motor')||id==='well_pump'){panel(7,8,17,17,c,silver,iron);tile(19,11,11,10,steel)}
 if(id==='foot_crank')bevel(6,21,22,5,4,steel,silver);
 const w=id.startsWith('motor')?7:10;rim(w===7?11:16,16,w,w,c);rim(w===7?11:16,16,5,5,steel);rim(w===7?11:16,16,3,3,iron);
 if(id==='fan')for(let j of [0,1,2,3,4]){const a=j*1.256;line(15,15,15+Math.round(7*Math.cos(a)),15+Math.round(7*Math.sin(a)),teal,3)}
 })
}
loose("glass_sheet", () => {
    panel(5, 7, 22, 19, "#2d5261", "#81cbd4", "#81cbd4");
    dash(6, 24, 20, "#81cbd4");
    r(6, 8, 1, 17, "#81cbd4");
    r(25, 8, 1, 17, "#81cbd4");
    line(7, 16, 14, 9, "#81cbd4");
    line(7, 20, 17, 10, cold, 2);
    line(18, 22, 24, 16, "#81cbd4");
    dash(21, 8, 5, cold);
});
loose("sheet_metal alloy_sheet", () => {
    panel(5, 7, 22, 19, "#72969c", silver, iron);
    r(6, 11, 20, 5, "#89a7ae");
    r(6, 11, 20, 2, silver);
    dash(8, 14, 8, steel);
    dash(20, 19, 5, iron);
    dash(18, 20, 6, silver);
    dash(6, 8, 8, cold);
});
for(const [ids,c] of [["frame",steel],["hdframe",iron],["wood_panel",wood],["kevlar_plate",pine],["hard_plate alloy_plate ceramic_armor",slate],["seatbelt",oak]]){
 loose(ids,()=>{panel(5,7,22,19,c,cold,slate);
 if(ids.includes("frame")){tile(8,10,16,13,deep);strut(8,19,20,10,c,silver)}
 else if(ids==='wood_panel'){for(let x of [10,15,20])r(x,9,1,14,oak)}
 else if(ids==='seatbelt'){r(9,8,4,16,ink);tile(10,12,10,7,steel);dash(12,15,6,deep)}
 else {line(10,19,17,12,cold);line(14,18,17,15,cold);dash(7,22,16,steel)}})
}
for(const [id,c] of [["brick",rust],["material_aluminium_ingot",silver],["scrap_copper",wood],["plastic_chunk",slate],["ceramic_shard",bone]]){
 loose(id,()=>{if(id==="brick"||id.includes("ingot")){panel(6,11,21,12,c,bone,oak);dash(7,16,19,deep);if(c===rust)for(const x of [9,15,21])tile(x,12,4,4,oak);return}
 poly(ink,4,22,10,10,17,16,24,5,28,21,17,25);poly(c,6,21,11,12,17,18,23,8,26,20,17,24);trail(teal,11,14,15,20,21,14);dash(11,22,7,steel)})
}
for(const [id,c,k] of [['shot_hull',cherry,0],['50_casing 4570_casing',amber,1],['cig_butt',wood,2],['joint_roach',pine,2],['spike',steel,3],['rebar',rust,3],['wire_barbed',slate,4],['spring',silver,5]]){
 loose(id,()=>{const b=k===2?6:k===0?4:k===1?3:0;
 bevel(6+b,20-b,21,5, k===0?7:5,c,k===2?bone:silver);
 if(k<2){bevel(5+b,20-b,10+b,25-b,3,gold);dash(19,9,4,amber)}
 if(k===2){line(18,11,22,7,iron,3);dash(16,15,4,bone)}
 if(k===4||k===5)for(let i=0;i<5;i++)bevel(3+i*4,16-i*3,10+i*4,24-i*3,3,k===4?steel:c)
 })
}
loose("water_faucet",()=>{panel(7,12,18,6,steel,cold,slate);tile(9,14,5,12,steel);tile(21,15,6,6,silver);tile(9,6,5,8,slate);dash(6,7,10,red)});
loose("material_rocksalt",()=>{for(let [x,y] of [[8,20],[13,15],[21,20],[16,22],[19,16]])rim(x,y,5,4,silver,bone)});

loose("mre_hashbrownbacon_box mre_asianbeef_box mre_chickennoodle_box mre_chilibeans_box mre_lemontuna_box mre_macaronimarinara_box mre_maplesausage_box mre_meatball_box mre_ravioli_box mre_bbqbeef_box mre_beef_box mre_beefstew_box mre_beeftaco_box mre_cheesetort_box mre_chicken_box mre_chickenpesto_box mre_chilimac_box mre_hotdog_box mre_mexicanchickenstew_box mre_mushroomfettuccine_box mre_omelette_box mre_southwestbeef_box mre_spaghetti_box mre_veggy_box mre_chickenburritobowl_box mre_pepperjackbeef_box",()=>{panel(6,7,20,19,wood,amber,oak);dash(7,10,17,oak);r(10,13,12,9,moss);dash(12,15,8,deep);dash(12,18,6,slate);dash(7,24,17,oak)});
loose("carbon_fiber_filament",()=>{panel(8,7,16,18,iron,slate,deep);for(let y=10;y<23;y+=2)dash(8,y,16,steel);lid2(6,6);lid2(6,22);function lid2(x,y){tile(x,y,20,5,teal)}});
loose("inflatable_boat",()=>{rim(16,16,13,8,rust,red);rim(16,16,10,5,iron);for(let x of [11,18])tile(x,10,4,12,wood)});
loose("tourist_table",()=>{for(let x of [7,22])tile(x,14,4,13,slate);panel(3,7,26,11,pine,moss,iron);dash(6,12,20,steel)});
loose("lawn_dart",()=>{bevel(12,17,24,5,3,steel);poly(cherry,5,19,17,15,13,27,10,22);dash(11,18,4,gold)});
loose("bot_haulerbot",()=>{for(let x of [6,22])tile(x,8,5,18,slate);panel(9,6,15,21,amber,gold,iron);panel(10,9,13,14,slate,teal,deep);dash(14,11,6,blue)});
loose("3d_printer_basic",()=>{panel(6,6,21,21,slate,blue,iron);tile(8,9,17,12,deep);tile(12,10,8,6,teal);dash(10,19,12,steel);r(14,17,4,2,amber);pip(20,23,red)});
for(const [id,n] of [["steam_triple_medium",0],["steam_triple_small",2]])loose(id,()=>{panel(4+n,12,24-n*2,14,iron,teal,deep);for(let i of [6,13,20]){panel(i,8+n,6,13-n,steel,silver,iron);dash(i+2,12+n,3,rust)}dash(7,22,18,gold)});

// Smaller finds in homes, shops and sheds.
loose("family_photo",()=>{tile(5,6,22,20,bone);r(7,8,18,14,slate);r(7,16,18,6,pine)
    for(const [x,y,c] of [[12,13,rust],[20,12,steel],[16,16,amber]]){oval(x,20,3,2,c);r(x-2,y,5,4,"#e4ab73");dash(x-2,y,5,oak);r(x-2,y,1,3,oak)}})
loose("teddy teddy_bear",()=>{for(const x of [10,22])rim(x,7,4,4,wood,amber)
    rim(16,20,7,7,wood,amber)
    for(const x of [7,25])rim(x,18,4,3,wood,amber)
    for(const x of [10,22])rim(x,24,4,3,wood,amber)
    rim(16,11,8,7,wood,amber);oval(16,14,4,2,gold);dash(15,13,3,deep)
    for(const x of [12,20])r(x,10,2,2,ink);dash(12,18,9,red)})
loose("shark_plush",()=>{poly(ink,2,14,11,9,15,4,19,9,24,12,30,8,28,15,30,22,24,18,18,22,10,22,2,19)
    poly(steel,3,15,12,10,15,6,18,10,24,13,29,10,27,15,29,20,24,17,18,21,10,21,3,18)
    poly(cold,3,17,14,18,21,16,18,21,10,21,4,18);r(9,13,2,2,ink);dash(5,17,4,rust)
    poly(slate,13,16,20,15,17,23);dash(7,12,4,blue)})
loose("fish_bowl",()=>{rim(16,17,11,10,teal,blue);oval(16,16,9,9,slate);tile(8,6,17,5,blue);dash(10,8,13,slate);line(8,18,12,14,cold,2);dash(12,24,9,teal)})
loose("bodypillow",()=>{panel(10,4,13,23,blue,cold,teal);for(const y of [7,19])line(11,y,15,y+3,teal);dash(12,23,8,cold)})
for(const [id,c,n] of [["bottle_metal",steel,0],["bottle_folding",teal,1],["sippy_cup",plum,2]]){
    loose(id,()=>{if(n===2)tile(19,13,10,9,amber)
        panel(9,10,14,16,c,silver,iron);tile(n===2?7:11,7,n===2?18:10,5,n===2?amber:iron)
        if(n===2)tile(12,4,6,5,gold)
        if(n===1)for(let y=13;y<=23;y+=3)dash(9,y,14,slate)
        if(n===0)r(12,12,2,11,blue)})
}
loose("fork",()=>{bevel(5,22,15,12,5,steel,silver);bevel(14,10,18,14,4,steel,silver);for(let i of [0,2,4]){line(14+i,11+i,21+i,4+i,ink,2);line(14+i,11+i,21+i,4+i,cold)}})
loose("spatula",()=>{bevel(4,22,16,10,4,oak,amber);bevel(13,10,20,3,9,steel,silver);for(let i of [0,2,4])line(16+i,12+i,22+i,6+i,deep)})
loose("rolling_pin",()=>{bevel(3,25,25,3,4,oak,gold);bevel(6,17,17,6,10,wood,amber);line(9,18,19,8,gold)})
loose("plastic_bowl_kids",()=>{rim(16,17,12,8,amber,gold);rim(16,14,12,6,teal,blue);oval(16,14,9,4,slate);dash(11,17,9,blue)})
loose("light_bulb",()=>{rim(16,12,9,9,lichen,bone);tile(11,19,11,8,steel);for(let y of [20,23])dash(12,y,9,silver);trail(oak,14,19,12,12,16,15,20,12,18,19);dash(11,8,4,bone)})
loose("clothes_hanger",()=>{trail(ink,13,8,15,5,18,5,19,8,16,11,16,13,3,21,29,21,16,13);trail(silver,12,8,15,4,18,4,20,8,17,11,17,13,4,20,28,20,17,13)})
loose("wood_beam",()=>{bevel(3,20,19,4,9,oak,amber);line(5,23,21,7,wood,2);tile(3,20,8,8,wood);dash(5,22,4,gold)})
loose("wood_sheet",()=>{panel(3,8,26,18,wood,amber,oak);for(let y of [12,19])trail(oak,6,y,13,y,18,y-2,25,y);dash(11,16,11,amber)})
loose("clay_lump",()=>{rim(15,19,10,7,rust,amber);oval(18,15,6,6,rust);dash(15,11,6,amber);dash(8,19,6,wood)})
loose("chitin_piece",()=>{poly(ink,4,12,14,6,26,10,29,18,19,26,10,23);poly(pine,6,13,15,7,25,11,27,18,18,24,11,22);for(let x of [8,12,16])trail(deep,x,13,x+6,13,x+9,19);dash(12,10,7,moss)})
for(const [id,c,n] of [["beaker",teal,0],["gradcylinder",silver,1],["test_tube",blue,2]]){
    loose(id,()=>{const w=n===0?16:8,x=16-w/2
        if(n===1)tile(x-4,23,w+8,5,c)
        panel(x,6,w,20,slate,c,iron);tile(x-1,5,w+2,4,c);dash(x,7,w,slate)
        for(let y=11;y<23;y+=3)dash(x+2,y,n===0?5:3,cold)})
}
for(const [id,c,n] of [["baseball",cold,0],["basketball",amber,1],["indoor_volleyball",gold,2],["golf_ball",silver,3],["bowling_ball",plum,4]]){
    loose(id,()=>{const size=[7,11,10,5,11][n]
        rim(16,16,size,size,c,bone)
        if(n===0||n===1){for(const d of [-1,1])trail(n?deep:rust,16+d*(size-3),16-size+2,16+d*3,16,16+d*(size-3),16+size-2)}
        if(n===1){dash(6,16,21,ink);r(16,6,1,21,ink)}
        if(n===2){trail(slate,10,10,16,14,23,9);r(16,14,1,11,slate);trail(slate,9,12,13,15,13,24);trail(slate,19,24,19,15,24,11)}
        if(n===3)for(let [x,y] of [[14,16],[17,17],[16,19]])dash(x,y,1,slate)
        if(n===4)for(let [x,y] of [[13,15],[18,13],[18,18]])oval(x,y,1,1,ink)})
}
loose("football",()=>{poly(ink,5,15,14,8,26,6,27,15,20,22,13,25,4,26);poly(oak,6,16,15,9,25,7,26,14,19,21,12,24,5,25);line(10,14,15,21,silver);line(18,10,23,16,silver);for(let i of [0,2,4])line(13+i,16-i,15+i,18-i,bone)})
finish(14);
