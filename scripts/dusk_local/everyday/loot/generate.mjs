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
function loot(name,ids,draw){
  const fg="loot_"+name
  const keys=ids.split(" ")
  entries.push({id:keys.length===1?keys[0]:keys,rotates:false,fg})
  grid=blank(32,32)
  oval(16,24,["case","rifle_case","pistol_round","rifle_round","shell"].includes(name)?5:10,2,"#08192280")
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
// Starter supplies and tools.
loot("lighter","lighter",()=>{
 panel(10,10,11,16,sky,blue,slate);tile(10,5,9,7,silver);dash(11,6,6,cold)
 r(12,7,3,3,slate);tile(17,7,5,5,red);dash(12,12,7,teal);r(12,14,2,7,blue)
})
loot("matchbook","matches",()=>{
 panel(8,8,17,17,rust,amber,wood)
 for(let i=10;i<24;i+=3){r(i,7,2,9,bone);r(i,6,2,3,red)}
 r(9,15,15,4,"#9a4643");dash(10,16,10,gold);r(9,20,15,2,dark)
})
loot("pocketknife","pockknife knife_folding",()=>{
 rod(5,22,15,15,rust,4);line(5,22,15,15,honey);r(7,23,2,2,gold);r(15,17,2,2,silver)
 poly(ink,13,16,17,9,27,3,26,10,18,17);poly(cold,15,15,18,10,25,5,24,10,18,16)
 line(17,15,24,9,slate);line(18,12,22,8,teal)
})
loot("skinner","knife_hunting",()=>{
 poly(ink,11,16,25,3,29,4,25,12,15,19);poly(slate,13,15,25,5,27,5,23,12,15,18)
 line(15,16,24,8,silver,2);line(14,17,24,9,cold);rod(5,23,12,16,wood,4);line(6,23,12,17,honey)
 rod(10,14,16,20,amber);r(7,24,2,2,gold)
})
loot("kitchen_knife","knife_chef knife_butcher",()=>{
 poly(ink,10,13,24,4,29,4,24,12,17,20);poly(silver,12,13,25,5,27,5,23,11,17,18)
 line(17,17,25,8,cold);line(13,13,23,6,slate);rod(4,20,11,13,dark,4)
 for(let i=0;i<3;i++)dash(6+i*2,21-i*2,1,bone)
})
loot("breadknife","knife_bread",()=>{
 rod(4,22,11,15,cedar,3);line(4,22,11,15,gold)
 rod(11,15,24,2,silver,4);line(11,15,24,2,cold)
 for(let i=0;i<5;i++)r(14+i*3,18-i*3,2,2,deep)
})
loot("screwdriver", "screwdriver", () => {
    rod(14, 17, 23, 8, silver);
    line(15, 16, 23, 8, cold);
    rod(9, 23, 14, 18, rust, 4);
    line(8, 22, 13, 17, red);
    line(10, 23, 14, 19, amber);
});
loot("hammer","hammer",()=>{
 rod(6,24,19,11,cedar,3);line(6,24,19,11,gold)
 poly(ink,9,4,15,3,22,7,24,11,28,13,22,20,19,16,18,14,15,11)
 poly(slate,12,5,15,4,21,8,22,11,18,14,15,10);line(13,5,19,8,silver)
 line(18,12,22,16,metal,3);line(21,17,25,13,silver,2);line(22,18,26,14,cold)
})
loot("wrench","wrench",()=>{
 rod(6,22,20,8,slate,4);line(6,22,20,8,silver);line(8,23,20,11,teal)
 ring(7,24,4,4,silver);oval(7,24,2,2,ink)
 poly(ink,16,11,16,6,19,3,23,3,20,7,23,10,28,6,28,12,24,16,19,15)
 poly(silver,17,10,17,7,20,4,21,4,19,7,23,11,27,8,27,11,24,15,21,15)
 line(18,8,21,11,cold);dash(23,13,3,slate)
})
loot("pliers", "pliers", () => {
    // Viewed diagonally, the solid grips and short offset jaws read apart from scissors.
    rod(8, 17, 15, 16, rust, 3);
    line(8, 16, 14, 15, red);
    rod(16, 18, 15, 24, rust, 3);
    line(15, 18, 14, 23, red);
    rod(15, 16, 20, 9, slate, 2);
    rod(16, 17, 24, 12, slate, 2);
    line(16, 15, 20, 9, silver);
    line(19, 15, 24, 12, silver);
    ring(16, 15, 2, 2, silver);
    r(16, 15, 1, 1, deep);
});
loot("hatchet", "hatchet", () => {
    rod(7, 25, 19, 8, cedar, 3);
    line(7, 24, 18, 8, honey);
    poly(ink, 12, 4, 17, 4, 27, 12, 27, 15, 23, 19, 16, 22, 17, 15, 13, 10);
    poly(slate, 13, 5, 17, 5, 26, 12, 26, 14, 22, 18, 17, 20, 18, 15, 14, 9);
    line(14, 5, 20, 9, silver);
    trail(cold, 26, 13, 24, 16, 21, 18, 17, 20);
});
loot("toolbox","toolbox",()=>{
 tile(10,6,12,8,slate);r(12,8,8,4,deep)
 panel(3,10,26,15,"#b54d42",red,wine)
 r(4,16,24,2,deep);tile(8,15,4,5,silver);tile(19,15,4,5,silver);dash(10,12,10,pink)
})
loot("broom","broom",()=>{
 rod(12,16,24,4,cedar);line(12,16,24,4,honey)
 poly(ink,3,18,12,14,18,20,13,29);poly(honey,4,18,12,15,17,20,13,27)
 for(let i=0;i<4;i++)line(6+i*2,18+i*2,10+i*2,16+i*2,wood)
 line(10,15,16,21,rose,2)
})
loot("extinguisher","sm_extinguisher",()=>{
 panel(10,10,13,16,rose,red,wine);r(11,15,11,6,bone);dash(12,17,7,red);dash(12,19,4,wood)
 tile(13,6,7,6,silver);rod(14,6,23,4,dark);dash(16,7,8,red)
 trail(ink,13,8,9,8,6,11,6,15,8,18);trail(metal,13,9,9,9,7,11,7,15,9,17)
 tile(5,15,5,7,dark);r(12,11,2,4,pink)
})
loot("sewing","sewing_kit",()=>{
 panel(6,13,19,12,metal,teal,dark)
 for(const [x,c] of [[8,red],[14,teal]]) {
  r(x,9,4,11,c);dash(x-1,9,6,bone);dash(x-1,19,6,silver)
 }
 line(17,17,24,5,cold);r(22,5,3,3,silver);dot(23,6,ink)
})

// Water, food, wild supplies. Fruit and seeds remain readable in low light.
loot("clean_water","water_clean",()=>{
 poly(ink,15,2,24,16,23,22,18,26,12,26,7,22,7,16)
 poly(sky,15,4,23,16,22,21,18,25,12,25,8,21,8,16)
 line(11,17,14,11,blue,2);dash(11,21,5,cold);r(18,16,2,4,teal)
})
loot("canteen","canteen",()=>{
 tile(12,4,9,6,leaf);dash(13,5,7,moss)
 poly(ink,12,8,20,8,25,13,25,23,22,26,8,26,6,22,6,13)
 poly(leaf,12,9,20,9,24,13,24,23,21,25,9,25,7,22,7,13)
 panel(9,12,13,12,pine,moss,"#345044");r(12,14,7,7,leaf);dash(13,16,5,moss)
})
loot("ration","protein_bar_evac",()=>{
 panel(4,10,24,13,pine,lichen,leaf)
 for(const x of [6,23])for(const y of [13,16,19]) dash(x,y,3,lichen)
 r(10,12,11,8,bone);r(11,13,9,2,amber);dash(12,16,6,leaf);dash(12,18,4,leaf)
})
loot("cigarette","cig",()=>{
 rod(6,21,23,8,cold,3)
 line(6,21,10,18,amber,3);line(10,18,12,20,rust);line(23,8,25,10,wood)
})
loot("plant","withered",()=>{
 for(const [x,y] of [[7,12],[20,8],[24,14]]){rod(14,23,x,y,wood,1);line(14,22,x,y,cedar)}
 for(const [x,y] of [[7,12],[17,13],[21,9],[18,19],[12,17],[23,14],[10,21]]){
  ring(x,y,3,1,wood);dash(x-2,y-1,4,honey)
 }
 dash(7,24,14,bark);dash(9,23,8,honey)
})
loot("bough","pine_bough",()=>{
 rod(6,24,23,7,wood)
 for(const [x,y] of [[10,19],[15,14],[20,11]])for(const s of [-1,1]){
   let u=x+(s<0?-3:6),v=y+(s<0?-7:0)
   rod(x,y,u,v,leaf)
   for(let i=0;i<3;i++) {line(u-3,v+i*2,u+3,v-3+i*2,pine,2);dash(u-2,v+i*2,4,moss)}
 }
})
loot("straw","straw_pile",()=>{
 for(let i=0;i<8;i++){
  const x=4+i*2,y=20-i%3
  rod(x,y,11+i*2,11+i%3,wood)
  line(x,y,12+i*2,13+i%3,honey)
 }
 for(let i=0;i<5;i++)line(6+i*3,14+i%2,10+i*3,22-i%3,gold)
 line(8,19,21,15,cedar)
})
loot("acorns","acorns",()=>{
 for(const [x,y] of [[17,12],[9,18],[21,19]]){
  ring(x,y,4,5,cedar);oval(x-1,y,2,3,honey);dash(x-2,y,2,bone)
  ring(x,y-3,4,2,bark);dash(x-2,y-4,4,wood);rod(x,y-5,x+1,y-7,wood,1)
 }
})
for(const [name,ids,c,s] of [
 ["grain","barley seed_barley seed_wheat seed_oats seed_rice",honey,gold],
 ["seed","seed_lettuce seed_celery seed_carrot seed_weed seed_cabbage seed_cotton_boll seed_broccoli seed_zucchini seed_onion seed_wildcarrot seed_lentils seed_thyme seed_wild_herbs seed_chamomile seed_mustard seed_canola seed_buckwheat seed_sugar_beet seed_flower seed_cactus seed_tobacco seed_veggy_wild seed_dogbane seed_chicory seed_cattail seed_dahlia seed_salsify_raw seed_bee_balm seed_mugwort seed_raw_dandelion seed_raw_burdock seed_rhubarb seed_horseradish seed_spurge",pine,lichen],
 ["fruit_seed","seed_raspberries seed_blackberries seed_blueberries seed_cranberries seed_huckleberries seed_mulberries seed_elderberries seed_strawberries seed_grapes seed_rose seed_tomato seed_chili_pepper seed_coffee_cherry",wood,amber],
 ["flat_seed","seed_pumpkin seed_sunflower seed_cucumber seed_beans seed_corn seed_popcorn",cedar,bone]
]) loot(name,ids,()=>{
 const size=name==="flat_seed"?3:2
 for(const [x,y] of [[12,12],[18,11],[9,15],[22,15],[15,16],[7,20],[19,19],[12,21],[22,22],[16,23]]){
  ring(x,y,size,1,c);dash(x-1,y-1,size,s);dot(x+1,y,s)
 }
})
for(const [name,c,s] of [["raspberries",rose,pink],["blueberries",slate,blue],["blackberries",plum,"#ba95b4"]])loot(name,name,()=>{
 for(const [x,y] of [[13,12],[19,11],[8,16],[14,17],[20,17],[12,21],[18,21]]){
  ring(x,y,3,3,c);dash(x-2,y-2,3,s);dot(x-1,y-1,bone)
 }
 poly(leaf,10,9,15,10,18,5,11,6);dash(12,6,4,lichen)
})
for(const [name,c,s] of [["tomato",rose,wine],["apple",red,rust]]) loot(name,name,()=>{
 ring(15,16,9,8,s);oval(13,15,6,7,c);dash(10,12,4,bone);dash(9,13,3,pink)
 if(name==="apple"){rod(15,10,17,5,bark,1);poly(pine,16,8,20,3,25,4,22,8);dash(19,5,3,lichen)}
 else {line(10,7,19,10,pine,2);line(11,11,17,6,leaf,2);dash(12,9,5,moss)}
})
for(const [name,c,s] of [["cucumber",pine,moss],["zucchini",leaf,lichen]])loot(name,name,()=>{
 rod(7,18,20,7,leaf,7);line(7,18,20,7,c,5);line(7,18,20,7,s,2)
 for(let i=0;i<4;i++)dot(10+i*3,21-i*3,moss)
 if(name==="zucchini")rod(19,8,22,4,pine)
})
loot("broccoli","broccoli",()=>{
 rod(12,20,16,10,pine,5);rod(14,20,20,14,pine,3);line(13,21,15,12,lichen,2)
 for(let [x,y] of [[9,13],[13,9],[21,13],[19,9],[15,13]]){
  ring(x,y,4,3,leaf);oval(x-1,y-1,3,2,pine);dash(x-2,y-2,3,moss)
 }
})
loot("sausage","sausage_cooked",()=>{
 for(let i=0;i<2;i++){
   rod(5+i*5,16+i*4,17+i*5,9+i*4,rust,5)
   line(5+i*5,16+i*4,17+i*5,9+i*4,honey,2)
   for(let j=0;j<3;j++)line(8+i*5+j*3,15+i*4-j*2,10+i*5+j*3,17+i*4-j*2,bark)
 }
})

// Household goods. Keep the rim and handles distinct at half resolution.
for(const [name,c,s] of [["iron_pot",dark,"#8298a1"],["pot_copper",rust,honey],["pot",slate,silver]])loot(name,name,()=>{
  tile(2,12,28,5,c);panel(6,11,20,14,c,s,ink)
  ring(15,11,9,4,s);oval(15,11,8,3,deep);dash(10,12,8,c)
  dash(8,17,6,s);dash(8,21,12,metal)
})
loot("copper_pan","copper_pan",()=>{
 rod(17,14,26,6,dark,3);line(18,14,25,7,honey)
 ring(13,18,10,6,wood);oval(13,16,10,6,rust);oval(13,15,9,5,honey)
 oval(13,15,8,4,bark);dash(8,16,7,rust)
})
loot("kettle","kettle",()=>{
 ring(15,11,7,7,silver);oval(15,11,6,6,deep)
 poly(ink,9,16,3,10,7,10,14,14,13,22);poly(silver,10,16,5,11,7,11,13,15,11,20)
 ring(16,18,9,7,slate);oval(15,17,7,5,silver);dash(11,16,4,bone)
 ring(16,12,6,2,metal);tile(14,8,5,4,dark);dash(12,12,7,cold)
})
loot("casserole","casserole",()=>{
 tile(3,13,26,5,bone);panel(6,14,20,10,rust,bone,wine)
 ring(15,13,9,4,"#e7a16d");oval(15,12,7,3,bone);tile(13,8,5,4,wood)
 dash(8,17,15,gold);dash(12,19,7,bone)
})
for(const [name,c,s] of [["glass_bowl",metal,blue],["ceramic_bowl",silver,bone]])loot(name,name,()=>{
 ring(15,16,10,7,c);tile(9,21,13,4,c)
 ring(15,14,10,5,s);oval(15,14,9,4,c);dash(10,15,8,s);dash(9,19,6,s)
 line(8,17,10,20,s);dash(11,22,5,s)
})
loot("mug","ceramic_mug",()=>{
 ring(21,16,6,5,teal);oval(22,16,3,3,ink)
 panel(6,10,16,15,teal,cold,slate);ring(13,10,7,3,cold);oval(13,10,6,2,deep)
 r(9,14,2,6,blue);dash(8,21,12,slate)
})
loot("tin","can_food_big",()=>{
 panel(6,9,20,17,slate,silver,metal)
 for(const y of [14,17,20,23])dash(7,y,17,silver)
 ring(15,9,9,4,silver);oval(15,9,7,2,slate);dash(13,9,6,cold);r(9,12,2,9,cold)
})
loot("razor","razor_shaving",()=>{
 rod(10,22,16,9,teal,3);line(10,22,15,11,blue)
 rod(10,5,22,10,silver,4);line(10,7,22,12,slate);line(10,5,22,10,cold)
})
loot("blade","razor_blade",()=>{
 panel(5,11,21,11,silver,cold,slate);dash(6,20,18,cold)
 r(9,15,13,2,dark);r(13,14,5,4,dark)
 for(const x of [5,23])r(x,15,3,2,ink)
})
loot("dryer","hair_dryer",()=>{
 rod(16,14,20,24,metal,4);r(16,18,2,2,red)
 tile(4,10,11,7,slate);dash(5,11,9,silver);panel(11,7,15,12,teal,cold,slate)
 ring(22,12,6,6,slate);oval(22,12,4,4,dark)
 for(const x of [20,22,24])r(x,10,1,5,teal)
})
loot("watch","pocketwatch",()=>{
 ring(15,7,4,4,honey);oval(15,7,2,2,ink)
 ring(15,17,9,9,cedar);oval(15,16,8,8,gold);oval(15,16,6,6,bone)
 trail(ink,15,11,15,16,19,18);r(14,15,2,2,wood)
})
loot("alarm","alarmclock",()=>{
 for(const x of [8,22]){rod(x,20,x,24,silver);ring(x,8,4,3,rose);dash(x-2,7,4,red)}
 ring(15,16,9,9,rose);oval(15,16,7,7,cold)
 trail(ink,12,12,15,16,20,14);r(14,15,2,2,red)
})
loot("flyer","flyer evac_pamphlet",()=>{
 tile(7,6,18,20,bone);r(9,8,14,4,rose);r(10,14,5,5,teal)
 for(const y of [14,16,18])dash(16,y,6,metal)
 dash(10,21,11,metal);dash(11,9,8,bone)
})
loot("tv","television",()=>{
 tile(12,19,8,6,metal);tile(7,23,18,3,slate)
 panel(2,6,28,16,deep,slate,dark);r(5,8,22,11,dark)
 poly(metal,5,8,20,8,9,19,5,19);line(8,15,13,10,slate);dash(23,20,2,red)
})
loot("laptop","laptop",()=>{
 panel(5,6,22,15,metal,silver,dark);r(8,8,16,10,dark)
 poly(slate,8,8,18,8,10,17,8,17);dash(7,19,13,slate)
 poly(ink,5,19,27,19,30,26,2,26);poly(silver,6,20,26,20,28,25,4,25)
 for(let y of [21,23])dash(7,y,17,metal);dash(13,24,6,cold)
})
loot("camera","camera",()=>{
 tile(10,6,10,6,slate);dash(11,7,8,cold);panel(4,9,23,15,dark,silver,deep)
 r(6,13,3,8,metal);dash(6,11,3,red)
 ring(17,16,6,6,silver);oval(17,16,5,5,deep);oval(17,16,3,3,slate);dash(15,14,3,blue)
})
loot("stereo","stereo",()=>{
 panel(2,8,28,16,dark,silver,deep)
 for(let x of [8,23]){ring(x,17,4,5,slate);oval(x,17,3,3,ink);oval(x,17,1,1,teal);dash(x-2,11,5,metal)}
 r(13,11,5,3,teal);r(13,16,5,5,metal);dash(13,18,5,silver)
})
loot("radio","radio radio_on",()=>{
 rod(10,11,21,3,silver,1);panel(4,10,23,15,slate,silver,dark)
 r(7,13,11,8,deep);for(let y of [14,16,18,20])dash(7,y,11,metal)
 r(19,13,5,3,amber);ring(21,19,2,2,silver)
})

// Repair parts and salvage.
loot("rock","rock",()=>{
 poly(ink,4,20,8,12,16,8,22,10,27,18,24,24,8,25)
 poly(metal,5,20,9,13,16,9,22,11,26,18,23,23,8,24)
 poly("#7c9294",6,19,10,13,16,9,22,11,17,17,10,21)
 poly(silver,9,15,12,11,16,9,21,11,13,13)
 line(15,20,22,16,slate)
})
loot("flint","sharp_rock",()=>{
 poly(ink,5,22,9,15,24,4,22,17,17,25)
 poly(slate,7,21,10,15,23,6,21,16,16,24);poly(silver,8,20,10,15,23,6,15,18)
 line(15,18,22,8,cold);line(12,21,17,20,metal)
})
loot("rag","rag",()=>{
    poly(ink, 5, 9, 22, 6, 27, 22, 10, 26);
    poly("#ad926f", 6, 10, 22, 8, 26, 21, 10, 24);
    poly("#ded1af", 6, 9, 21, 7, 25, 18, 10, 21);
    line(6, 9, 21, 7, bone);
    line(9, 9, 13, 20, rust);
    line(11, 9, 15, 19, rust);
    line(10, 21, 25, 18, wood);
    for (let x = 11; x < 25; x += 3) r(x, 23 - Math.floor((x - 11) / 5), 1, 2, "#ded1af");
})
loot("splinter","splinter",()=>{
 for(const [x,y] of [[5,18],[7,23],[15,24]]){rod(x,y,x+8,y-13,cedar,2);line(x,y,x+8,y-13,honey)}
})
loot("plank","2x4",()=>{
 rod(4,20,21,3,wood,6);line(4,20,21,3,cedar,4)
 line(4,20,21,3,honey);line(10,17,19,8,wood);line(4,20,8,24,honey)
})
loot("spool","thread",()=>{
 panel(8,7,15,17,rose,pink,wine);tile(6,5,19,5,honey);tile(6,21,19,5,cedar)
 for(const y of [11,14,17])line(10,y,20,y+1,rust)
 trail(red,20,19,23,19,26,15,28,17);dash(8,6,13,gold)
})
for(const [name,ids,c,s] of [["coil","rope_6 rope_30 rope_makeshift_6 rope_makeshift_30",cedar,gold],["wire","wire",metal,silver],["cable","cable",rust,amber],["string","string_6 string_36",slate,cold]])loot(name,ids,()=>{
 for(let y of [19,16,13]){ring(14,y,9,5,c);oval(14,y-1,7,4,s);oval(14,y-1,6,3,deep)}
 rod(19,16,25,21,c);line(19,16,25,21,s);r(10,15,3,9,name==="cable"?silver:wood)
})
loot("tape","duct_tape",()=>{
 ring(15,18,10,7,metal);ring(15,14,10,6,silver);oval(15,14,6,4,wood);oval(15,15,5,3,ink);dash(9,11,9,cold)
 r(9,19,3,4,teal)
})
loot("nails","nail",()=>{
 for(let i=0;i<3;i++){rod(6+i*4,17+i*3,14+i*4,6+i*3,silver,1);line(12+i*4,5+i*3,16+i*4,7+i*3,slate,2);line(12+i*4,5+i*3,16+i*4,7+i*3,cold)}
})
loot("glass","glass_shard",()=>{
    poly(ink, 4, 19, 14, 5, 17, 15, 12, 25);
    poly("#416e81", 5, 19, 14, 6, 16, 15, 12, 24);
    trail("#81cbd4", 5, 19, 14, 6, 16, 15);
    line(8, 18, 13, 11, cold);
    line(6, 20, 12, 24, silver);
    poly(ink, 15, 23, 27, 11, 24, 23, 17, 25);
    poly("#416e81", 16, 23, 26, 12, 23, 22);
    trail("#81cbd4", 16, 23, 26, 12, 23, 22);
    line(20, 21, 24, 16, cold);
})
loot("scrap","scrap",()=>{
    poly(ink, 4, 14, 17, 7, 23, 13, 17, 23, 8, 23);
    poly(slate, 5, 14, 17, 8, 22, 13, 17, 22, 8, 22);
    trail(silver, 6, 14, 17, 9, 20, 12);
    line(8, 16, 17, 12, metal, 2);
    tile(17, 15, 9, 8, silver);
    r(19, 17, 5, 4, ink);
    rod(9, 23, 23, 10, rust, 3);
    line(9, 22, 22, 10, amber);
})
loot("cpu","processor",()=>{
 for(let i=0;i<6;i++){r(8+i*3,5,1,22,gold);dash(5,8+i*3,22,silver)}
 panel(7,7,18,18,leaf,moss,pine);tile(10,10,12,12,dark);r(12,12,8,8,slate);r(12,12,3,2,cold)
})
loot("wheel","wheel_bicycle",()=>{
 ring(15,15,12,12,dark);oval(15,15,10,10,silver)
 for(let y=6;y<25;y++) for(let x=6;x<25;x++)if((x-15)**2+(y-15)**2<=90)grid[y][x]=null
 for(let i=0;i<12;i++){let a=i*Math.PI/6;line(15,15,15+Math.cos(a)*10,15+Math.sin(a)*10,slate)}
 ring(15,15,2,2,silver);dot(15,15,metal)
})

// Tools found in profession loadouts.
for(const lit of [false,true])loot(lit?"flip_lit":"flip",lit?"ref_lighter_on":"ref_lighter",()=>{
  panel(10,13,14,13,slate,silver,metal);panel(4,8,8,8,metal,silver,deep)
  tile(12,8,10,6,silver);r(13,9,5,3,slate);r(19,9,2,2,rust)
  dash(13,17,8,cold);dash(13,19,5,teal)
  if(lit){poly(amber,14,9,13,6,17,1,19,6,18,9);r(15,6,2,3,bone)}
})
loot("pen","pen",()=>{
  rod(6,23,24,5,sky,2);line(17,12,24,5,cold);line(4,26,7,23,silver)
  rod(19,9,23,5,slate,3);dash(23,5,3,blue);line(18,15,23,10,silver)
})
loot("multitool","multitool",()=>{
  for(const i of [-1,1]){
    rod(14+i*6,22,14+i*2,12,slate,3)
    line(14+i*6,22,14+i*2,12,silver)
    line(15+i*6,21,15+i*2,13,dark)
    rod(14+i*2,12,14+i*2,7,silver)
    line(14+i*2,7,14+i,4,cold)
  }
  ring(15,13,2,2,metal);dash(14,12,2,blue)
  rod(8,21,4,15,amber,1);line(22,21,26,17,gold)
})
loot("e_tool","e_tool",()=>{
  rod(9,20,22,7,pine,2)
  trail(ink,19,5,26,4,25,11,19,5)
  trail(silver,20,5,25,5,25,10,20,5)
  poly(ink,3,20,11,12,20,21,12,28,4,28)
  poly(leaf,4,20,11,13,18,21,12,27,5,27)
  line(5,20,11,14,moss);line(5,26,13,18,metal,2);line(5,25,14,16,silver)
})
for(const [name,ids,w,c] of [
 ["cell","battery light_battery_cell light_minus_battery_cell light_plus_battery_cell light_disposable_cell light_minus_disposable_cell",9,amber],
 ["medium_cell","medium_battery_cell medium_plus_battery_cell medium_disposable_cell",13,teal],
 ["heavy_cell","heavy_battery_cell heavy_plus_battery_cell heavy_disposable_cell",17,red]
])loot(name,ids,()=>{
 let x=15-Math.floor(w/2)
 tile(13,5,5,5,silver);panel(x,8,w,17,dark,metal,deep)
 r(x+1,9,w-2,5,c);dash(x+1,9,w-2,bone);r(x+2,10,1,12,silver);dash(x+1,22,w-2,slate)
 dash(14,17,4,cold);r(15,15,1,5,cold)
})
// Medical supplies.
for(const [name,ids,c,s] of [
 ["kit","1st_aid 1st_aid_deluxe","#237353",silver],["ifak","1st_aid_ifak",leaf,pine]
])loot(name,ids,()=>{
  tile(10,6,12,6,metal);r(12,8,8,3,deep);panel(5,10,22,15,s,bone,c);dash(6,15,20,c)
  r(10,12,11,10,"#237353");r(14,13,3,8,"#ffffff");r(11,16,9,2,"#ffffff")
  dash(6,11,19,s);r(7,14,1,4,silver);r(23,14,1,4,silver)
})
loot("gauze","medical_gauze bandages_makeshift bandages_makeshift_bleached bandages_makeshift_boiled",()=>{
  panel(5,12,21,11,silver,cold,teal);ring(11,16,6,6,cold);oval(11,16,4,4,silver);oval(11,16,2,2,metal)
  for(let x of [19,22])r(x,15,1,5,cold);dash(19,19,6,teal)
})
loot("antiseptic","disinfectant chem_hydrogen_peroxide",()=>{
  tile(11,4,9,7,cold);dash(12,7,7,slate);panel(8,10,15,16,wood,amber,bark)
  r(9,13,13,8,"#237353");r(14,14,3,6,bone);r(12,16,7,2,bone)
  dash(11,22,6,honey)
})
for(const [name,ids,c,s] of [
  ["antibiotic","antibiotics weak_antibiotic strong_antibiotic",red,wine],
  ["analgesic","codeine tramadol oxycodone",sky,slate],
]) loot(name,ids,()=>{
    panel(7, 4, 18, 23, silver, cold, slate);
    for (const x of [12, 20]) for (const y of [9, 15, 21]) {
        r(x - 3, y - 1, 7, 3, slate);
        r(x - 2, y - 2, 5, 5, slate);
        r(x - 2, y - 1, 5, 3, cold);
        r(x - 2, y - 1, 2, 3, c);
        r(x, y - 2, 1, 5, s);
    }
})
loot("cotton","cotton_ball",()=>{
  for(const [x,y] of [[12,13],[18,14],[9,20],[18,20]]){ring(x,y,5,4,silver);oval(x-1,y-1,4,3,cold);dash(x-3,y-2,4,bone)}
})

// Spent cases have a dark, open mouth. Live ammunition retains the projectile.
for(const [name,ids,tall,live] of [
  ["case","9mm_casing 357sig_casing 357mag_casing 32_casing 38_casing 40_casing 10mm_casing 44_casing 45_casing 45colt_casing 380_casing 22_casing",false,false],
  ["rifle_case","223_casing 300blk_casing 3006_casing 300_casing 308_casing 277_casing 762_51_casing 762R_casing 762_casing",true,false],
  ["pistol_round","9mm 9mmfmj 9mmP 9mmP2 bp_9mm bp_9mmfmj 40sw 40fmj 45_jhp 45_acp",false,true],
  ["rifle_round","223 556 bp_223 bp_556",true,true]
])loot(name,ids,()=>{
  // A single spent case shows its empty mouth. Keep live rounds much
  // smaller than a pistol while preserving the neck on rifle cartridges.
  const y=tall?13:15
  if(live){
    if(tall){poly(ink,13,14,15,6,17,6,19,14);r(15,8,2,6,cedar);dash(15,9,1,honey)}
    else ring(16,14,3,3,rust)
  }
  panel(12,y,8,23-y,cedar,gold,wood)
  if(tall)tile(13,y-2,6,4,cedar)
  if(!live){const lip=tall?y-2:y;ring(16,lip,3,2,honey);oval(16,lip,2,1,deep)}
  r(13,y+2,1,20-y,gold)
  tile(11,21,10,3,cedar);dash(12,22,8,gold)
})
loot("shell","shot_00 bp_shot_00",()=>{
  panel(11,10,10,13,rose,red,wine);ring(16,10,4,2,red);dash(14,10,4,wine)
  for(let x=13;x<20;x+=3)r(x,12,1,7,wine)
  panel(10,19,12,5,honey,gold,cedar)
})
for(const [name,ids,c,s,h] of [
  ["pistol","glock_17 glock_18c glock_19 glock_20 glock_21 glock_22 glock_31",slate,dark,silver],
  ["service_pistol","m17",cedar,wood,honey]
])loot(name,ids,()=>{
 tile(4,7,24,8,c);r(6,6,3,2,ink);r(23,6,3,2,ink)
 dash(5,8,22,h);r(5,12,22,2,s);tile(13,14,8,6,s);r(16,15,4,3,ink)
 line(18,15,17,17,h)
 rod(7,20,10,12,s,6);line(7,20,10,12,c,2)
 for(let x of [8,10,12])r(x,9,1,3,s)
 dash(6,25,6,metal)
})
loot("pistol_mag","glockmag glock17_17 glock40mag glock20mag glock_21mag p226mag_12rd_357sig ppq40mag_10rd p320mag_17rd_9x19mm",()=>{
  poly(ink,14,5,24,5,18,25,7,25);poly(metal,15,6,23,6,17,24,8,24)
  line(16,7,10,23,silver);tile(6,22,13,4,dark)
  for(let i=0;i<4;i++)dash(18-i,10+i*3,2,ink)
})
loot("carbine","m4a1",()=>{
  poly(ink,1,12,8,12,9,15,6,17,2,21);poly(slate,2,13,8,13,8,15,3,19)
  tile(7,10,17,7,dark);dash(8,11,15,silver)
  tile(10,7,7,5,slate);dash(12,9,4,ink)
  tile(22,12,9,4,metal);dash(23,13,7,silver);r(23,9,2,4,deep)
  rod(8,20,10,16,slate,3);rod(15,16,16,22,metal,4);line(16,16,17,22,silver)
  for(const x of [18,20,22]) r(x,12,1,3,slate)
})
loot("rifle_mag","stanag30",()=>{
  poly(ink,7,5,19,5,20,14,25,22,16,27,10,18)
  poly(metal,8,6,18,6,19,14,24,22,16,26,11,18)
  for(const x of [10,13,16])trail(silver,x,8,x+2,16,x+6,22)
  line(16,24,23,20,dark,2);dash(8,7,10,dark)
})

loot("credit","cash_card",()=>{
  panel(4,10,24,14,teal,blue,metal)
  r(5,13,22,3,deep);r(8,17,5,3,gold)
  dash(15,18,8,bone);dash(15,20,5,blue)
})
writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n")
const cols=10
const proof=blank(cols*32,Math.ceil(sprites.length/cols)*32,deep)
for(const [n,sprite] of sprites.entries()){
  for(let y=0;y<32;y++)for(let x=0;x<32;x++){
    const c=(n+Math.floor(n/cols))%2===0?"#264352":"#334f4f"
    proof[Math.floor(n/cols)*32+y][(n%cols)*32+x]=blend(c,sprite[y][x])
  }
}
png(new URL("./loot.png",import.meta.url),proof,3)
console.log(entries.length,"images",entries.flatMap(e=>e.id).length,"names")
