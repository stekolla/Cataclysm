// Cataclysm: Fault Lines • Dusk loose-item art. Node 22.2+. No external assets.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out,{recursive:true});
let grid, ox=0, oy=0
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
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
// The caller supplies the visible top item. Leave the bottom right clear for the stack marker.
const entries=[],sprites=[]
const wood="#755042",dark="#263e4e",plum="#834764",pink="#ef9b9f",wine="#753740",rose="#d56059",metal="#365a69"
function item(ids,draw){
 const name=ids.split(" ")[0]
  const fg="supply_"+name
  const keys=ids.split(" ")
  entries.push({id:keys.length===1?keys[0]:keys,rotates:false,fg})
  grid=blank(32,32)
  oval(16,24,10,2,"#08192280")
  draw()
  sprites.push(grid)
  png(new URL(fg+".png",out),grid)
}

// Draw centered shafts and tools with a continuous outline, even through diagonals.
const cedar="#b67951",honey="#e8ad67",bark="#573d38",leaf="#446e59",night="#10232e",sky="#5a9fc6"
function rod(x,y,u,v,c,w=2){
  line(x-1,y-1,u-1,v-1,ink,w+2)
  line(x,y,u,v,c,w)
}
function ring(x,y,a,b,c) {
  oval(x,y,a+1,b+1,ink)
  oval(x,y,a,b,c)
}
function dot(x,y,c){r(x,y,1,1,c)}

// Market, service station and kitchen.
item("funnel",()=>{
 poly(ink,3,9,28,9,18,20,17,27,13,27,12,20)
 poly(slate,5,10,26,10,17,19,16,26,14,26,13,19)
 line(8,12,14,20,teal,2);ring(15,9,11,4,silver);oval(15,9,10,3,deep);dash(9,10,9,metal)
})
item("cu_pipe",()=>{
 rod(5,21,22,4,rust,5);line(5,21,22,4,honey,2)
 ring(7,23,3,3,amber);oval(7,23,2,2,bark)
 line(19,7,23,11,cedar)
})
item("metal_tank_little",()=>{
 tile(11,4,9,6,metal);r(12,5,7,2,silver)
 ring(15,11,8,4,slate);ring(15,22,8,4,metal)
 r(7,11,17,11,slate);r(10,10,3,13,silver);dash(11,9,8,teal);r(20,11,3,11,metal)
 for(let y of [13,19]){dash(7,y,17,silver);dash(8,y+1,15,metal)}
})
item("hose",()=>{
 for(let i=2;i>=0;i--){ring(15,15+i*3,10,5,leaf);oval(15,14+i*3,9,4,pine);oval(15,14+i*3,7,3,ink)}
 oval(15,14,6,2,deep);dash(8,11,9,moss);rod(19,19,24,11,pine,3);tile(23,9,6,6,honey);dash(24,11,4,bark)
})
item("jerrycan",()=>{
 tile(13,5,12,11,leaf);r(15,7,8,4,ink)
 tile(6,6,7,6,slate);dash(7,7,5,silver)
 panel(5,10,21,17,"#9d443b",red,wine)
 line(9,13,20,22,rust,2);line(9,22,20,13,rust,2);line(9,13,19,21,red);line(9,21,19,13,red)
})
item("spray_can",()=>{
    tile(13,2,7,6,rust);
    r(13,4,3,2,ink);
    r(16,3,3,1,amber);
    r(15,7,2,3,silver);
    ring(16,10,6,2,silver);
    panel(9,11,14,16,red,cold,slate);
    r(10,13,12,2,dark);
    r(11,15,1,9,pink);
    dash(14,17,5,bone);
    dash(10,24,12,silver);
})
item("pilot_light",()=>{
 rod(6,22,13,17,rust);tile(6,15,13,8,metal);r(7,16,7,2,cold);r(4,16,4,5,red)
 trail(ink,17,17,19,10,25,10,27,7);trail(amber,16,17,18,9,24,9,26,6)
 tile(15,13,6,9,wood);r(16,14,2,6,gold)
})
item("pump_complex",()=>{
 tile(4,14,24,8,slate);tile(5,21,22,5,metal)
 panel(5,10,13,12,teal,blue,slate);for(let x of [8,11,14])r(x,12,1,7,metal)
 tile(19,5,6,11,slate);tile(17,4,10,4,silver);ring(20,17,6,6,metal);oval(20,17,4,4,silver);oval(20,17,2,2,ink)
})
item("recharge_station",()=>{
 panel(4,8,24,17,dark,slate,deep)
 for(let x of [7,13,19]){tile(x,11,5,10,metal);dash(x+1,12,3,silver);dash(x+1,19,3,amber)}
 dash(7,22,7,slate);dash(18,9,5,blue)
})
item("bag_zipper",()=>{
 tile(5,7,22,19,metal);r(6,8,20,16,"#7aa5a9")
 poly(teal,6,10,20,10,6,21)
 dash(6,10,20,rose);dash(7,11,18,bone);r(8,9,3,4,cold);line(8,20,13,15,blue);dash(8,23,16,silver)
})
item("regionaltransportmap",()=>{
 tile(4,7,24,18,bone)
 for(let x of [11,19])r(x,8,2,16,silver)
 trail(rose,6,12,12,12,17,17,25,17);trail(sky,8,21,14,15,21,15,24,10)
 for(let [x,y] of [[9,12],[14,15],[22,17]])r(x,y,2,2,deep)
 dash(6,9,8,slate)
})
item("sd_memory_card",()=>{
 poly(ink,7,5,19,5,24,10,24,26,7,26)
 poly(slate,8,6,19,6,23,10,23,25,8,25)
 for(let x of [9,12,15,18])r(x,7,2,5,gold)
 r(9,14,12,7,cold);r(9,14,12,3,red);dash(10,19,8,metal)
})
for(let [name,c,h] of [["veggy_sausage",wood,moss],["sausage_blood",wine,pink]])item(name,()=>{
 for(let x=6;x<24;x++){
   let y=Math.round(13+(x-15)**2/13)
   oval(x,y,4,4,ink)
 }
 for(let x=6;x<24;x++)oval(x,Math.round(13+(x-15)**2/13),3,3,c)
 trail(h,6,17,10,13,16,11,20,13,23,17)
 for(let x of [11,16,20])dash(x,14,2,h)
})
// Medication class reads from package and dose form, with no invented text.
for(let [id,c,h,shape] of [["lactaid",teal,cold,0],["diazepam",sky,bone,1],["antifungal",pine,lichen,2],["prozac",rose,bone,0],["thorazine",plum,pink,1]])item(id,()=>{
 if(shape===1){
  panel(7,7,17,18,silver,cold,slate)
  for(let y of [11,16,21])for(let x of [11,18]){ring(x,y,2,2,c);dash(x-1,y,3,h)}
 }else if(shape===2){
   tile(10,5,11,7,metal);r(11,6,9,3,h)
   panel(8,10,15,16,c,h,leaf);r(9,14,12,6,bone);r(13,15,4,4,c);dash(10,12,8,moss)
 }else{
  panel(6,8,19,16,c,h,dark);r(7,11,16,9,silver)
  for(let x of [9,14,19]){oval(x,15,2,3,metal);r(x-1,13,3,3,c);r(x-1,16,3,2,h)}
 }
})
for(let folded of [false,true])item(folded?"mop_folded":"mop",()=>{
 rod(11,16,folded?19:25,folded?8:2,teal,3)
 if(folded)rod(8,14,16,6,silver)
 for(let x=4;x<17;x+=3){rod(12,17,x,22+x%5,silver);line(12,17,x,22+x%5,cold)}
 rod(8,14,16,18,slate);line(8,14,16,18,blue)
})
item("hacksaw", () => {
    // Keep the opening and fine teeth visible at native size.
    trail(ink, 4, 20, 4, 12, 7, 8, 24, 8, 28, 12, 28, 20);
    trail(blue, 4, 19, 4, 12, 7, 9, 24, 9, 27, 12, 27, 19);
    trail(teal, 5, 17, 5, 12, 7, 10, 23, 10);
    rod(4, 20, 26, 20, silver, 1);
    for (let x = 5; x < 25; x += 2) r(x, 21, 1, 1, cold);
    rod(27, 17, 24, 25, cedar, 4);
    line(26, 17, 23, 24, honey);
});
item("curling_iron",()=>{
 rod(5,21,20,6,silver,4);line(6,21,21,6,cold)
 rod(4,22,12,14,plum,4);rod(9,17,11,10,pink,1)
 line(20,7,23,10,metal,2);trail(ink,5,24,8,28,15,26)
})
item("extinguisher",()=>{
 tile(13,5,7,6,metal);rod(14,6,24,3,slate);dash(15,8,9,red)
 panel(9,9,16,18,rose,red,wine);r(10,14,14,7,cold);r(11,10,2,12,pink)
 r(15,16,6,3,red);trail(ink,13,6,7,8,4,13,5,21);trail(slate,14,7,8,9,5,13,6,21)
 tile(3,18,6,7,dark)
})

// Exposed and adjacent equipment in nearby blocks.
item("candlestick",()=>{
 ring(15,24,9,2,cedar);tile(12,10,7,15,honey);r(13,11,2,12,gold);ring(15,10,6,3,honey);oval(15,9,5,1,wood);dash(10,23,10,gold)
})
item("money_bundle",()=>{
 panel(4,10,24,14,pine,lichen,leaf);r(7,12,18,6,leaf);r(13,11,5,10,bone);dash(8,20,16,moss)
})
item("coin_quarter",()=>{
 ring(15,16,8,8,slate);oval(15,15,7,7,silver);oval(15,15,5,5,metal);oval(14,15,3,4,silver);dash(12,9,5,cold)
})
item("knitting_needles",()=>{
 for(const i of [-1,1]){rod(15+8*i,24,15-7*i,7,cedar,1);line(15+8*i,24,15-7*i,7,honey);ring(15-7*i,7,2,2,cedar)}
})
item("umbrella teleumbrella",()=>{
 rod(5,24,24,5,slate,1);poly(ink,6,22,15,7,23,14,8,25);poly(metal,7,22,15,9,21,14,8,24);line(9,21,16,11,teal)
 trail(cedar,20,9,24,5,26,5,27,8,24,10)
})
item("steel_chunk",()=>{
 poly(ink,3,15,14,8,28,12,26,20,14,25,4,21)
 poly(slate,4,15,14,9,27,13,25,19,14,24,5,20)
 poly(silver,4,15,14,9,27,13,14,18);line(14,18,14,23,metal)
})
item("charcoal",()=>{
 for(const[x,y]of[[9,14],[20,15],[16,21]]){ring(x,y,5,4,deep);dash(x-3,y-3,5,"#839598");line(x,y,x+2,y-2,metal)}
})
item("motor_tiny",()=>{
 rod(15,15,26,15,silver);panel(6,10,16,13,metal,silver,deep);ring(9,16,4,5,slate);dash(7,14,4,cold);dash(14,13,6,teal)
})
item("power_supply",()=>{
 panel(6,8,20,16,slate,silver,deep);ring(14,15,5,5,metal);for(let x=10;x<=18;x+=2)r(x,12,1,7,ink)
 trail(red,21,17,24,19,26,25,28,24);dash(21,10,3,amber)
})
item("hand_crank_charger",()=>{
 panel(6,12,17,13,slate,teal,dark);ring(15,18,4,4,silver);rod(15,17,22,9,metal);tile(19,6,8,6,amber)
})
item("hand_pump",()=>{
 tile(8,22,15,5,metal);tile(11,11,9,13,red);rod(14,5,14,14,silver);tile(7,4,17,4,slate)
 trail(ink,18,20,25,24,27,15,23,11);dash(22,11,4,honey)
})
for(let [id,c,h] of [["tinyweldtank",leaf,7],["weldtank",slate,4]])item(id,()=>{
 tile(12,h,7,6,silver);dash(11,h,10,amber);ring(15,h+7,6,4,c);panel(8,h+7,15,26-h-7,c,teal,metal)
 r(11,h+6,2,18-h,blue);dash(10,21,11,dark)
})
item("acetylene_machine",()=>{
 panel(6,10,20,15,wine,red,dark)
 for(const x of [10,20]){ring(x,9,4,4,silver);line(x,10,x+2,7,ink);dash(x-2,17,4,gold)}
 trail(ink,9,21,3,19,4,11,8,12)
})
for(const [id,c]of[["angle_grinder",red],["polisher",teal]])item(id,()=>{
 rod(10,14,22,4,slate,5);line(11,15,23,5,c,3);tile(7,14,10,8,metal)
 ring(11,21,8,3,id==="polisher"?cold:slate);dash(5,20,12,silver)
})
item("xacto",()=>{
 rod(5,22,17,10,slate,3);line(6,22,18,10,cold)
 poly(ink,15,10,27,4,21,13);poly(silver,17,10,25,6,21,12)
})
item("screwdriver_set",()=>{
 panel(6,7,20,19,dark,slate,metal)
 for(const x of [9,15,21]){r(x,9,1,7,silver);r(x-1,15,3,7,red);dash(x-1,16,3,gold)}
})
item("swage",()=>{
 for(let x of [8,19]){panel(x-3,11,10,12,slate,silver,deep);ring(x+1,13,2,3,metal);dash(x-1,13,5,ink)}
})
item("char_smoker",()=>{
 tile(10,4,6,7,slate);ring(15,13,10,6,dark);panel(5,13,21,10,dark,slate,deep);dash(10,10,9,silver)
 for(let x of [7,21])tile(x,22,4,5,metal)
})
item("trimmer_off",()=>{
 rod(12,14,25,3,silver)
 for(let x=13;x<25;x+=3)line(x,25-x,x+3,28-x,slate,2)
 ring(10,19,6,6,rust);panel(8,14,9,8,amber,gold,rust)
})
item("lawnmower",()=>{
 rod(18,19,26,6,slate);dash(21,5,8,silver)
 panel(4,15,23,9,rust,red,wine);panel(9,10,12,9,metal,silver,dark)
 for(let x of [8,22]){ring(x,22,4,4,deep);oval(x,22,2,2,slate)}
})
item("crossbow",()=>{
 rod(5,22,22,5,wood,3);line(5,22,22,5,honey)
 trail(ink,7,3,5,21,27,22);trail(cold,7,4,7,20,26,21)
 rod(8,3,16,6,wood);rod(16,6,23,13,wood);rod(23,13,26,21,wood)
})
item("cutlass_fake",()=>{
 rod(5,22,11,16,wood,2);ring(10,20,5,4,amber);oval(10,20,3,2,ink)
 poly(ink,10,16,22,9,27,4,25,12,15,21)
 poly(silver,12,16,22,10,26,6,23,12,15,19);line(13,18,22,12,cold)
})

// Less common household and workshop pickups in adjacent-only storage.
item("permanent_marker",()=>{rod(5,21,21,5,dark,5);line(6,21,21,6,teal);line(10,17,16,11,silver,4);line(19,7,23,11,red)})
item("squeeze_tube",()=>{poly(ink,7,6,24,6,19,24,11,24);poly(silver,8,7,23,7,18,23,12,23);r(10,11,11,5,teal);dash(12,13,7,cold);tile(12,21,7,6,slate)})
item("heavy_flashlight",()=>{rod(5,21,19,7,dark,5);line(6,21,20,7,slate);rod(16,5,24,13,metal,4);line(18,5,26,13,cold,2);dash(14,15,3,red)})
item("ax",()=>{rod(4,24,22,4,wood,3);line(4,24,22,4,honey);poly(ink,13,4,19,3,27,10,30,16,20,18);poly(slate,15,5,19,4,26,10,29,15,21,17);line(21,15,28,14,cold,2)})
for(const [name,c] of [["rigid_plastic_sheet",metal],["bubblewrap",teal]])item(name,()=>{
 panel(5,7,22,18,c,silver,slate)
 if(name==="bubblewrap"){for(let y=10;y<=21;y+=4)for(let x=8;x<23;x+=4){oval(x,y,1,1,metal);dash(x-1,y,2,cold)}}
 else {line(8,18,16,10,teal,2);line(14,18,21,11,silver)}
})
item("elec_jackhammer",()=>{rod(15,15,15,27,silver);panel(10,7,12,14,amber,gold,rust);tile(4,6,24,5,slate);r(12,12,7,3,wood)})
function disk(x,y,n){
 ring(x,y,n,slate);oval(x,y,n-1,n-1,silver);oval(x,y,2,2,ink)
 for(let i=0;i<12;i++)r(x+n*Math.cos(i*Math.PI/6),y+n*Math.sin(i*Math.PI/6),2,2,cold)
}
item("circsaw_blade",()=>disk(15,16,10))
item("circsaw_off",()=>{tile(5,7,16,10,amber);r(7,9,12,4,deep);disk(17,18,7);panel(4,14,10,8,rust,honey,wood)})
item("tofu",()=>{panel(7,11,18,13,silver,bone,"#bca675");r(9,13,13,6,bone);dash(10,14,3,silver);dash(17,16,2,silver)})
item("teapot",()=>{ring(23,15,5,4,silver);oval(23,15,3,2,ink);rod(10,17,3,9,slate,3);ring(14,17,9,7,metal);oval(13,14,8,3,slate);tile(11,7,6,5,metal);dash(8,12,12,cold);dash(8,16,5,teal)})
item("stock_pot",()=>{tile(2,11,28,6,metal);panel(6,9,20,17,slate,silver,metal);ring(15,9,9,4,silver);oval(15,9,8,2,deep);r(9,14,3,8,teal)})
item("saw", () => {
    poly(ink, 8, 11, 29, 6, 29, 13, 9, 23);
    poly(silver, 9, 12, 28, 7, 28, 12, 9, 21);
    line(10, 12, 28, 7, cold);
    for (let x = 10; x < 28; x += 3) {
        const y = Math.round(21 - (x - 9) * 0.48);
        trail(silver, x, y, x + 1, y + 1, x + 2, y - 1);
    }
    panel(2, 12, 10, 12, cedar, honey, wood);
    r(5, 15, 3, 6, ink);
    r(8, 15, 1, 5, amber);
});
item("usb_drive",()=>{panel(10,5,11,12,silver,cold,slate);for(let x of [12,16])r(x,8,2,3,ink);panel(8,12,15,14,metal,teal,dark);dash(12,17,7,blue)})
item("cranberries",()=>{for(let [x,y] of [[12,10],[20,12],[8,18],[16,17],[22,21],[13,22]]){ring(x,y,3,3,wine);oval(x,y-1,3,2,rose);dash(x-1,y-2,2,pink)}})
item("talking_doll",()=>{rod(7,16,22,16,honey);for(let x of [11,18])rod(x,21,x,25,amber,3);panel(10,13,12,10,rose,pink,wine);ring(15,9,6,6,honey);dash(10,5,10,wood);for(let x of [12,17])r(x,9,2,2,deep)})
writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n")
const cols=10
const proof=blank(cols*32,Math.ceil(sprites.length/cols)*32,deep)
for(const [n,sprite] of sprites.entries()){
  for(let y=0;y<32;y++)for(let x=0;x<32;x++){
    const c=(n+Math.floor(n/cols))%2===0?"#264352":"#334f4f"
    proof[Math.floor(n/cols)*32+y][(n%cols)*32+x]=blend(c,sprite[y][x])
  }
}
png(new URL("./supplies.png",import.meta.url),proof,3)
console.log(entries.length,"images",entries.flatMap(e=>e.id).length,"names")
