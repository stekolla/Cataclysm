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
// All visible groceries are independent pickup layers. A package never reveals its contents.
const entries=[],sprites=[]
const wood="#755042",dark="#263e4e",plum="#834764",pink="#ef9b9f",wine="#753740",rose="#d56059",metal="#365a69"
function stock(name,ids,draw){
  const fg="stock_"+name
  const keys=ids.split(" ")
  entries.push({id:keys.length===1?keys[0]:keys,rotates:false,fg})
  grid=blank(32,32)
  oval(16,24,10,2,"#08192280")
  draw()
  sprites.push(grid)
  png(new URL(fg+".png",out),grid)
}
stock("vial","bottle_plastic_small",()=>{
  tile(12,6,7,6,teal)
  dash(13,7,5,blue)
  tile(10,10,11,15,teal)
  r(11,11,8,2,silver)
  r(11,14,9,5,cold)
  r(12,12,2,9,blue)
  r(14,15,5,2,slate)
  r(11,21,9,3,slate)
  dash(12,21,4,silver)
})
stock("ambien","pills_sleep",()=>{
  panel(9,10,14,15,"#a95a36",amber,"#723f39")
  tile(10,6,12,6,silver)
  for(let i=11;i<21;i+=2) r(i,7,1,4,cold)
  r(10,15,12,5,cold)
  dash(12,16,7,slate)
  dash(12,18,5,plum)
  r(11,12,2,3,gold)
  dash(13,22,5,amber)
})
stock("sewing","tailors_kit",()=>{
  panel(6,6,18,11,wood,amber,"#4d383a")
  r(8,8,14,6,dark)
  for(let x of [10,13,16]) {dash(x,9,2,silver);r(x,10,1,4,cold)}
  panel(5,14,21,11,wood,amber,"#492f33")
  for(const [x,c] of [[8,red],[13,gold],[18,teal]]){
    r(x,16,3,5,c)
    dash(x-1,16,5,bone)
    dash(x-1,21,5,silver)
  }
  dash(13,23,5,gold)
})
stock("gum","caff_gum gum",()=>{
  panel(5,12,22,11,teal,blue,metal)
  r(7,14,4,6,cold)
  r(21,14,3,6,silver)
  poly(deep,10,21,15,13,21,13,16,21)
  trail(bone,13,18,16,15,16,18,19,15)
  dash(7,14,2,slate)
})
for (const sealed of [false,true]){
  stock("condiment"+(sealed?"_sealed":""),sealed?"condiment_bottle_sealed":"condiment_bottle_unsealed",()=>{
    poly(ink,8,5,23,5,23,15,19,22,12,22,8,15)
    poly("#ba7951",9,6,22,6,22,15,18,21,13,21,9,15)
    dash(10,7,9,gold)
    tile(11,20,9,6,silver)
    dash(12,21,7,cold)
    r(10,10,11,5,bone)
    dash(13,12,5,wood)
    r(10,8,2,8,"#f3c98e")
    if(sealed)r(12,21,7,2,red)
    else {tile(6,23,7,3,teal);dash(7,23,4,blue)}
  })
  stock("cup"+(sealed?"_sealed":""),sealed?"cup_plastic":"cup_plastic_unsealed",()=>{
    poly(ink,6,10,25,10,22,25,9,25)
    poly(silver,7,11,24,11,21,24,10,24)
    poly(slate,8,14,23,14,22,21,9,21)
    dash(12,16,7,blue)
    dash(13,18,5,silver)
    line(9,12,11,21,cold,2)
    oval(15,9,10,3,ink)
    oval(15,9,9,2,sealed?teal:metal)
    dash(10,8,9,sealed?cold:slate)
    if (sealed){dash(14,10,6,silver); r(6,10,3,2,blue)}
  })
}
stock("bratwurst","bratwurst_sausage",()=>{
  for (const [c,w] of [[ink,4],["#b6593d",3],["#dc8962",2]]) {
    for(const [x,y] of [[7,19],[9,16],[12,14],[15,12],[18,11],[21,11],[23,12]]) oval(x,y,w,w,c)
  }
  trail(bone,7,17,12,13,17,10,21,10)
  for(let i=0;i<3;i++)line(9+i*4,14-i*2,11+i*4,17-i*2,rust)
  dash(4,21,4,amber)
  dash(24,13,3,amber)
})
stock("cake","cake3 cake2",()=>{
  oval(15,21,11,4,ink)
  r(4,13,23,9,ink)
  r(5,13,21,9,wood)
  oval(15,21,10,2,"#98553d")
  r(6,18,19,2,"#e2b379")
  oval(15,12,11,5,ink)
  oval(15,12,10,4,bone)
  r(6,13,19,3,"#efbb96")
  for(const x of [7,12,16,21])r(x,14,2,3,bone)
  for(const x of [9,15,20]) {oval(x,10,2,2,rose);dash(x-1,9,2,pink)}
})
stock("cherries","cherries",()=>{
  line(10,17,16,6,ink,3);line(17,6,21,18,ink,3)
  line(11,17,17,5,moss);line(17,5,22,17,moss)
  poly(pine,16,7,21,4,26,5,23,9,18,9)
  dash(20,6,4,lichen)
  for(const [x,y] of [[20,18],[10,19]]){
    oval(x,y,6,6,ink);oval(x,y,5,5,wine);oval(x-1,y-1,4,4,rose);dash(x-3,y-3,3,bone);dash(x-3,y-2,2,pink)
  }
})
stock("chips","chips chips2 chips3",()=>{
  tile(7,5,17,20,amber)
  for(let y of [6,22]) for(let x=9;x<23;x+=2)r(x,y,1,2,wood)
  r(8,8,15,13,rust)
  dash(10,9,11,bone)
  dash(12,11,6,gold)
  oval(13,16,4,3,gold); oval(17,17,4,3,"#ecab55")
  dash(11,15,5,bone);dash(16,16,4,bone)
})
stock("sweets","candy2 candy3",()=>{
  for(const [x,y,c,s] of [[10,14,gold,wood],[19,12,teal,slate],[20,19,rose,wine],[12,20,moss,pine]]){
    oval(x,y,5,4,ink);oval(x,y,4,3,s);oval(x-1,y-1,3,2,c);dash(x-2,y-2,2,bone)
  }
})
stock("waterglass","glass tumbler_plastic",()=>{
  poly(ink,7,7,24,7,22,25,9,25)
  poly(metal,8,8,23,8,21,24,10,24)
  line(10,9,12,21,teal,2)
  line(11,10,12,15,cold)
  line(19,20,20,15,blue)
  dash(11,22,9,silver)
  oval(15,7,8,3,ink)
  oval(15,7,7,2,silver)
  oval(15,7,6,1,deep)
})
stock("wineglass","wine_glass",()=>{
  oval(15,24,7,2,ink);oval(15,24,6,1,silver)
  r(13,15,5,9,ink);r(14,14,3,10,slate);r(14,15,1,9,cold)
  oval(15,11,8,7,ink)
  oval(15,11,7,6,teal)
  oval(15,10,6,5,metal)
  dash(9,6,13,blue)
  line(10,10,12,14,cold,2)
})

// Magazine covers, bound books and manuals differ in their spines, graphics,
// page block and paper depth. Names within an identical binding share one sprite.
for(const [name,ids,cover,band] of [
  ["dance","mag_dodge mag_glam mag_comic mag_gaming mag_news mag_tv mag_animecon mag_beauty mag_porn",plum,pink],
  ["fight","mag_unarmed mag_bashing mag_cutting mag_melee mag_stabbing mag_throwing mag_swimming mag_archery mag_pistol mag_rifle mag_launcher mag_smg",wine,red],
  ["craft","mag_carpentry mag_barter mag_computer mag_cooking mag_cars mag_electronics mag_fieldrepair mag_mechanics mag_survival mag_traps",metal,teal]
])stock("mag_"+name,ids,()=>{
  tile(7,5,18,21,silver)
  r(8,6,16,18,cover)
  r(8,6,16,4,band)
  dash(10,7,7,bone);dash(18,7,4,bone)
  r(9,11,13,9,dark)
  if(name==="dance"){
    oval(16,12,2,1,bone);r(15,13,2,4,pink)
    trail(bone,10,12,15,15,20,11)
    trail(pink,11,19,15,16,20,18)
  }else if(name==="fight"){
    oval(16,14,4,3,red);r(12,14,3,3,rose);r(15,17,4,2,bone);dash(14,12,3,gold)
  }else{
    r(13,13,6,6,amber)
    trail(cold,11,15,16,11,21,15)
    r(15,15,2,2,wood)
  }
  dash(9,21,10,bone);dash(9,23,6,band)
  dash(9,24,11,cold)
})
for(const [name,ids,cloth,binding] of [
  ["campaign","novel_war novel_samurai novel_swash novel_western novel_sports",pine,"#354e48"],
  ["drama","novel_drama novel_buddy novel_coa novel_erotic novel_experimental novel_romance novel_satire novel_tragedy",plum,"#522f46"],
  ["mystery","novel_spy novel_spy_comefly novel_spy_rocketsci novel_crime novel_crime_murdergrape novel_fantasy novel_horror novel_mystery novel_pulp novel_scifi novel_thriller",slate,"#233d51"],
  ["manual","manual_archery manual_business manual_bashing manual_computers manual_sealing manual_cutting manual_knives manual_dodge manual_dodge_kid manual_driving manual_electronics manual_fabrication manual_carpentry manual_first_aid manual_gun manual_luty manual_launcher manual_barbaran manual_kickboxing manual_mechanics manual_melee manual_pistol manual_rifle manual_shotgun manual_smg manual_speech manual_stabbing manual_survival manual_swimming manual_tailor manual_throw manual_traps manual_traps_mil manual_brawl","#b37348",wood],
  ["gilt","holybook_bible1 holybook_bible2 holybook_bible3 holybook_bible4 holybook_granth holybook_hadith holybook_kallisti holybook_kojiki holybook_mormon holybook_pastafarian holybook_quran holybook_scientology holybook_slack holybook_sutras holybook_talmud holybook_tanakh holybook_tripitaka holybook_upanishads holybook_vedas holybook_satanic holybook_havamal holybook_taoism holybook_confucianism holybook_paganism holybook_shamanism",wine,"#452e38"]
])stock("book_"+name,ids,()=>{
  tile(7,5,18,22,binding)
  r(8,6,15,17,cloth)
  r(10,6,2,17,binding)
  dash(8,6,15,silver)
  dash(12,23,11,silver);dash(11,24,12,bone)
  dash(13,9,8,bone);dash(15,11,5,gold)
  if(name==="campaign"){
    poly(binding,12,20,16,14,18,17,20,15,23,20)
    dash(15,15,3,lichen)
  } else if(name==="drama"){
    trail(pink,14,16,16,14,19,16,16,19,14,16)
    r(15,15,3,3,pink)
    dash(15,15,2,bone)
  } else if(name==="mystery"){
    oval(17,16,3,3,gold);oval(19,15,3,3,cloth)
    dash(13,20,8,teal)
  } else if(name==="manual"){
    r(13,13,8,7,bone);dash(14,15,6,binding);dash(14,17,4,binding)
    for(let y of [8,13,18])dash(7,y,4,silver)
  } else {
    trail(gold,13,16,17,13,21,16,17,19,13,16)
    dash(13,21,9,gold)
    r(14,23,2,5,red)
    for(let y of [8,18])dash(8,y,3,gold)
  }
})
stock("newspaper","weeks_old_newspaper months_old_newspaper one_year_old_newspaper years_old_newspaper many_years_old_newspaper newest_newspaper",()=>{
  panel(5,8,21,17,silver,cold,slate)
  dash(8,10,14,deep);dash(8,11,10,deep)
  r(8,14,6,5,slate)
  for(let y of [14,16,18,20]) dash(15,y,7,metal)
  dash(8,20,6,metal)
  dash(7,22,16,cold)
})
stock("mp3","mp3 mp3_on",()=>{
  panel(9,6,14,20,slate,silver,deep)
  tile(11,8,10,7,teal)
  dash(13,10,5,cold);dash(13,12,3,deep)
  oval(15,19,4,3,cold);oval(15,19,2,2,metal)
  dash(15,19,2,blue)
})
writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n")
const proof=blank(5*32,Math.ceil(sprites.length/5)*32,deep)
for(const [n,sprite] of sprites.entries()){
  for(let y=0;y<32;y++)for(let x=0;x<32;x++){
    const c= n%2===0?"#264352":"#334f4f"
    proof[Math.floor(n/5)*32+y][(n%5)*32+x]=blend(c,sprite[y][x])
  }
}
png(new URL("./stock.png",import.meta.url),proof,4)
console.log(entries.length,"images",entries.flatMap(e=>e.id).length,"names")
