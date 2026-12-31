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
const stem='gear';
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
const compact=(col,top=teal,mark=silver)=>()=>{panel(20,11,9,10,col,top,iron);dash(22,14,5,mark)};
const strap=(x,y,c=slate)=>{tile(x,y,10,9,c);r(x+2,y+2,6,6,deep)};
const lid=(x,y,w,c)=>{tile(x,y,w,5,c);dash(x+1,y+1,w-2,cold)};
const knob=(x,y,c=gold)=>{rim(x,y,2,2,c)};
for(const [ids,c,h,kind] of [['oil_lamp',wood,amber,'oil'],['gasoline_lantern',rust,gold,'fuel'],['electric_lantern',steel,teal,'led'],['atomic_lamp_off',pine,lichen,'nuke'],['atomic_light_off',slate,blue,'nuke'],['smart_lamp',iron,teal,'desk'],['reading_light',rust,red,'desk'],['oxylamp',plum,silver,'oil']]){
 const on=ids.endsWith('_off')?ids.replace('_off',''):ids+'_on';
 for(const [i,b] of [[ids,0],[on,1]])loose(i,()=>{
  if(kind==="desk"){panel(8,22,15,5,c,h,deep);strut(9,20,7,11,c,h);strut(7,11,16,5,c,h);poly(ink,14,10,22,4,28,15,14,15);poly(c,16,11,22,6,26,14,15,14);dash(15,14,12,h);r(18,15,5,2,b?bone:slate);return}
  if(kind!=='oil')strap(11,3,c);
  panel(8,9,16,14,b?gold:slate,b?bone:h,iron);
  r(11,10,10,12,b?gold:steel);r(12,12,2,8,b?bone:silver);
  if(b){poly(bone,14,19,18,11,20,19);dash(3,14,3,gold);dash(26,14,3,gold)}
  else dash(14,19,5,ink);
  lid(9,6,14,c);panel(7,21,18,6,c,h,deep);
  if(kind==='oil')r(13,3,6,4,iron);
  if(kind==='nuke')dash(13,23,6,lichen)
 },compact(c,h,b?gold:iron))
}
for(const [ids,c,b] of [['candle',bone,0],['candle_lit',bone,1],['handflare',red,0],['handflare_lit',red,1],['handflare_dead',iron,0],['torch',wood,0],['torch_lit',wood,1],['glowstick_lit',lichen,1],['glowstick_dead',slate,0]]){
 const flaming=!ids.includes("glowstick");
 const draw=(x,y,w,h)=>{tile(x,y,w,h,c);r(x+1,y+1,1,h-2,b?bone:silver);
 if(ids.startsWith("candle")){dash(x-2,y+h-1,w+4,wood);r(x+3,y-2,2,3,ink)}
 else {dash(x,y+4,w,ink);dash(x+1,y+5,w-2,amber)}
 if(b&&flaming){poly(red,x-1,y,x+4,y-8,x+w,y);poly(gold,x+1,y,x+4,y-6,x+w-1,y);r(x+3,y-3,2,3,bone)}};
 loose(ids,()=>draw(12,10,8,16),()=>draw(21,11,6,11))
}
loose('electric_lighter',()=>{panel(10,9,12,16,teal,blue,slate);tile(10,6,11,7,silver);dash(12,9,5,ink);r(19,7,3,4,red)},compact(teal));
for(const [ids,c,live,big] of [['flashlight_on',slate,1,0],['heavy_flashlight',iron,0,1],['heavy_flashlight_on',iron,1,1]]){
 const draw=(x,y,l)=>{panel(x,y,l,7,c,steel,deep);tile(x+l-7,y-2,8,11,steel);r(x+l-3,y-1,3,9,live?bone:ink);dash(x+5,y+2,3,gold);if(big)strap(x+1,y-6,c)};
 loose(ids,()=>draw(4,13,22),()=>draw(14,13,15))
}
for(const [ids,c] of [['syringe',teal],['rx12_injector',red],['thermometer',silver],['vacutainer',plum]]){
 loose(ids,()=>{line(5,26,14,17,iron,2);line(5,26,14,17,silver);bevel(9,16,19,6,7,c,bone);
 if(ids!=="thermometer"){bevel(7,15,16,24,3,silver);bevel(18,4,25,11,3,cold);line(23,8,26,5,steel,3);line(23,2,28,7,silver,2)}
 else rim(11,21,3,3,red);
 for(let i=0;i<3;i++)dash(13+i*3,18-i*3,2,iron)},()=>{bevel(18,15,24,9,5,c,bone);dash(27,10,4,steel)})
}
loose('inhaler',()=>{panel(10,6,10,17,teal,blue,slate);lid(11,4,8,steel);panel(10,18,15,8,teal,blue,iron);tile(21,18,6,8,cold);dash(12,12,6,cold)},compact(teal));
for(const [ids,c,lidcolor,wide] of [['oxygen_tank',pine,silver,1],['smoxygen_tank',pine,blue,0],['carbondioxide_tank',iron,teal,1],['metal_tank',steel,iron,1],['canister_empty',iron,silver,0],['thermos',teal,cold,0]]){
 loose(ids,()=>{const n=wide?3:0;panel(11-n,8,10+2*n,19,c,silver,iron);lid(12,5,8,lidcolor);if(ids!=='thermos'){dash(14,4,9,gold);r(15,3,2,3,amber)}
 r(13-n,12,2,10,silver);dash(11-n,16,10+2*n,ink);dash(12-n,17,8+2*n,lidcolor)},compact(c,lidcolor))
}
for(const [ids,c,k] of [['cell_phone cell_phone_flashlight',slate,"phone"],['portable_game',amber,'game'],['eink_tablet_pc',silver,'ink'],['gps_device mil_gps_device',pine,'gps'],['electrohack',rust,'hack'],['control_laptop',steel,'laptop'],['afs_atomic_smartphone',teal,'phone'],['geiger_off geiger_on',pine,'meter'],['two_way_radio',iron,"radio"],['bionic_scanner',teal,'meter'],['remotevehcontrol radiocontrol',slate,'controller'],['radio radio_on',steel,'controller'],['voltmeter',amber,'meter']]){
 const wide=['game','controller','laptop'].includes(k);
 loose(ids,()=>{
 const x=wide?3:k==='ink'?7:10,y=wide?9:6,w=32-2*x,h=wide?15:20;
 if(k==='radio'||k==='controller'){r(x+3,y-6,2,9,ink);r(x+3,y-5,1,8,silver)}
 panel(x,y,w,h,c,silver,iron);
 if(k==='controller'){for(let a of [x+6,x+w-7]){rim(a,17,4,4,slate);r(a-1,10,2,7,ink);dash(a-1,10,3,steel)}pip(15,13,red);return}
 const f=k==='game'?6:2,sy=k==='ink'?15:8;
 tile(x+f,y+3,w-2*f,sy,k==='ink'?bone:k==='gps'?moss:deep);
 if(k==='ink')for(let i=0;i<5;i++)dash(12,11+i*2,7+i%2,slate);
 else{dash(x+f+2,y+5,w-2*f-4,teal);dash(x+f+2,y+7,3,blue)}
 if(k==='game'){r(6,15,1,5,deep);dash(4,17,5,deep);r(24,16,2,2,red)}
 if(k==='laptop'){panel(2,21,28,5,silver,cold,slate);dash(13,23,7,slate)}
 if(!wide&&k!=='ink'){for(let j=0;j<2;j++)for(let i=0;i<3;i++)r(x+2+i*3,y+12+j*3,2,2,j?slate:blue);
 if(k==='hack')dash(13,18,6,red)}
 },compact(c,silver,k==='ink'?bone:teal))
}
loose("camera_pro",()=>{panel(3,10,26,15,iron,steel,deep);tile(11,7,10,6,slate);rim(17,18,8,8,steel);rim(17,18,5,5,deep,blue);dash(5,12,5,bone);dash(24,14,3,red)},()=>{panel(16,12,14,8,iron,steel,deep);rim(25,16,5,5,slate)});
loose("survivor_scope",()=>{bevel(4,21,20,5,6,iron,teal);bevel(13,12,20,5,9,steel,blue);rim(24,8,5,5,teal)},()=>{bevel(16,18,25,9,5,slate,silver);tile(25,9,5,7,blue)});
for(const [id,c] of [['UPS_off',wood],['adv_UPS_off',teal],['battery_charger',slate]]){
 loose(id,()=>{strap(10,4);panel(6,10,20,16,iron,c,slate);dash(9,13,14,c);poly(gold,15,14,19,14,16,18,19,18,12,24,15,19,12,19);r(22,21,2,3,moss)},compact(iron,c))
}
for(const [id,c,k] of [['hard_drive',steel,"disk"],['RAM',pine,'ram'],['e_scrap circuit',pine,'pcb'],['transponder',teal,'pcb'],['amplifier',rust,'pcb'],['receiver',iron,'pb'],['solar_cell',slate,'solar'],['solar_panel',iron,'solar'],['small_lcd_screen',teal,'screen']]){
 loose(id,()=>{const full=k==='pcb'||k==='disk',x=full?7:3,y=k==='ram'?11:7,w=32-x*2,h=k==='ram'?11:19;
 panel(x,y,w,h,c,teal,deep);
 if(k==='disk'){rim(16,15,7,7,silver);knob(16,15,slate);line(15,15,22,23,iron,2)}
 else if(k==='solar'){for(let j=0;j<3;j++)for(let i=0;i<4;i++){r(5+i*6,9+j*5,5,4,deep);dash(5+i*6,9+j*5,4,teal)}}
 else if(k==='screen'){tile(6,10,20,12,slate);line(9,18,14,13,cold)}
 else{for(let i=x+2;i<30-x;i+=6)tile(i,y+3,5,5,slate);for(let i=x+2;i<30-x;i+=3)r(i,y+h-3,2,3,gold);
 if(full){tile(12,17,7,4,iron);r(20,16,2,5,silver);dash(9,16,4,gold)}}
 })
}
for(const [id,c] of [['barometer',wood],['hygrometer',steel]])loose(id,()=>{rim(16,16,10,10,c);rim(16,16,8,8,bone);for(let a of [0,1,2,3,4,5,6])r(16+Math.cos(a*.52+3.14)*6,16+Math.sin(a*.52+3.14)*6,1,2,slate);line(16,16,id==='barometer'?13:20,12,cherry);r(15,15,3,3,iron)});
loose("antenna",()=>{bevel(7,23,24,4,3,steel);panel(7,20,12,6,iron,steel,deep);for(let i=0;i<3;i++)line(10+i*4,13-i*4,16+i*4,19-i*4,silver)});
for(const [id,c] of [['delivery_drone_item',teal],['combat_drone_item',pine],['bot_manhack',rust],['bot_grenade_hack bot_gasbomb_hack bot_flashbang_hack',iron]]){
 loose(id,()=>{for(let x of [7,24])for(let y of [10,21]){line(x,y,16,16,ink,3);line(x+1,y+1,16,16,steel);rim(x,y,5,3,iron);dash(x-3,y,7,silver);r(x-1,y-1,2,3,c)}panel(11,10,11,13,c,teal,deep);rim(16,18,3,3,cherry)})
}
loose("bot_turret_mini",()=>{panel(5,19,22,7,slate,steel,iron);panel(9,8,13,12,iron,teal,deep);tile(15,11,14,6,steel);dash(18,13,9,ink);pip(11,12,red)});
for(const [ids,c,k] of [['folding_bicycle',teal,'bike'],['folding_skateboard',rust,'skate'],['folding_wagon',red,'cart'],['radio_car radio_car_on radio_car_base',amber,'car']]){
 loose(ids,()=>{for(let x of [8,23]){rim(x,21,k==='bike'?6:4,k==='bike'?6:4,iron);knob(x,21,silver)}
 if(k==='bike'){trail(c,8,21,12,12,17,21,8,21,20,12,23,21);r(12,9,2,7,slate);tile(7,9,8,4,oak);line(22,7,20,13,steel,2);dash(21,7,6,cold)}
 else {panel(3,k==='skate'?15:10,26,k==='skate'?5:10,c,amber,iron);if(k==='cart')line(23,12,28,5,silver,2);if(k==='car')tile(10,6,11,6,slate)}})
}
loose("sea_scooter",()=>{panel(4,9,22,15,amber,gold,slate);rim(10,16,8,8,iron);dash(4,16,12,teal);r(9,10,2,12,teal);panel(21,13,8,7,steel,blue,deep)});
loose("dog_whistle dog_whistle_wood",()=>{rim(11,18,7,7,steel);panel(11,11,16,8,steel,silver,iron);tile(16,11,5,5,deep);knob(10,19,teal)},compact(steel));
loose("horse_tack",()=>{strap(11,6,wood);panel(5,10,22,9,oak,wood,deep);for(let x of [7,20]){r(x,15,3,8,wood);tile(x-2,20,7,6,amber);r(x,21,3,3,deep)}dash(11,17,9,amber)});
for(const [ids,c] of [['kevlar_armor_small_quadruped',pine],['rubber_armor_small_quadruped',slate],['leather_armor_small_quadruped',wood]]){
 loose(ids,()=>{panel(4,9,24,14,c,steel,deep);for(let x of [7,18]){tile(x,10,5,15,iron);pip(x+1,16,gold)}dash(6,11,19,teal)})
}
loose("pet_carrier",()=>{strap(10,5);panel(3,9,26,16,teal,silver,iron);tile(5,11,12,13,deep);for(let x=7;x<=15;x+=3)r(x,12,1,11,silver);for(let i=0;i<3;i++)r(19+i*3,12,2,6,slate)});
for(const [ids,c] of [['tent_kit large_tent_kit',pine],['shelter_kit',rust],['rollmat',teal],['fur_rollmat',wood],['emer_blanket',silver],['folding_poncho',slate]]){
 loose(ids,()=>{panel(4,9,22,15,c,bone,iron);rim(23,16,6,7,c);rim(23,16,3,4,iron);for(let x of [8,14]){r(x,9,2,15,deep);dash(x,16,2,gold)}
 if(ids.includes('kit')){r(2,21,26,2,ink);dash(3,22,24,amber);strap(8,5,wood)}},compact(c))
}
for(const [id,c] of [['advanced_ecig',steel],['vibrator',plum],['bullet_vibrator',silver],['ecig dab_pen dab_pen_disposable',iron]]){
 loose(id,()=>{const w=id==='ecig dab_pen dab_pen_disposable'?4:7;bevel(7,20,20,7,w,c,silver);dash(12,19,4,gold);
 if(id==='advanced_ecig'){panel(5,13,13,13,c,teal,deep);tile(9,15,7,6,teal)}})
}
for(const [id,c] of [['pipe_tobacco',wood],['crackpipe',teal],['pipe_glass_bong',blue]]){
 loose(id,()=>{rim(11,19,7,6,c);bevel(12,18,23,10,4,c,silver);
 if(c===blue)panel(8,5,7,15,c,silver,steel);else{lid(5,12,12,c);dash(7,13,8,deep)}})
}

finish(14);
