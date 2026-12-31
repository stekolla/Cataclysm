// Dusk, 32px. Run from the checkout root.
import { mkdirSync, writeFileSync } from "node:fs";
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
const stem='wardrobe';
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
function jacket(ids,color,shape){
    const pal=inks[color], [mid,light,dark]=pal;
    const hood=shape==="hood", coat=shape==="coat", vest=shape==="vest", t=shape==="t", button=shape==="smart"||shape==="plaid";
    ground(ids,()=>{
        const h=coat?22:18;
        for(const s of [-1,1]){
            const start=s<0?8:19, end=s<0?3:24;
            if(!vest&&shape!=="tank"){
                line(start,7,end,t?12:17,ink,6);
                line(start+1,8,end+1,t?13:18,mid,4);
                line(start+1,8,end+1,t?13:18,light);
                dash(end+1,t?15:20,4,dark);
            }
        }
        panel(8,6,16,h,mid,light,dark);
        if(hood){oval(16,7,7,5,ink);oval(16,7,6,4,light);oval(16,7,5,3,dark);dash(12,10,8,mid)}
        else {poly(ink,11,6,21,6,16,12);dash(13,7,6,dark)}
        if(shape==="plaid"){
            for(let x of [10,13,18,21]) r(x,10,1,11,dark);
            for(let y of [12,16,20])dash(9,y,13,dark);
        }
        if(["smart","plaid","coat","jacket","field"].includes(shape)){
            r(15,10,2,h-5,dark);r(15,11,1,h-6,light);
            if(button)for(let y=12;y<21;y+=4)r(16,y,1,1,bone);
            else for(let x of [10,18]){r(x,14,4,4,dark);dash(x,14,4,light)}
        }
        if(hood){for(let x of [13,18])r(x,10,1,4,bone);dash(12,17,8,dark);dash(13,18,6,light)}
        if(shape==="stripe")for(let y=12;y<22;y+=3)dash(9,y,13,cold);
        if(shape==="field"||vest)for(let x of [10,17]){tile(x,12,5,6,dark);dash(x+1,13,3,light)}
        if(vest){dash(9,19,14,ink);dash(10,20,8,slate)}
        if(shape==="suit"){trail(silver,10,7,16,15,21,7);r(15,8,2,4,rust)}
        if(shape==="knit"){dash(9,15,13,light);dash(9,18,13,light);dash(10,16,11,dark)}
    });
    if(ids==="longshirt")return;
    worn(ids,()=>{
        const hues=tinted(pal);
        if(coat)stamp(["   SMMMMMMS","  SMHHMMMMMS","  SMMS  SMS"," SMMS   SS"],8,18,hues);
        if(!vest&&shape!=="tank")stamp(["    IHHHI ","  IHHMMMMI"," IHMMMSSMI"," HMMSSISMI"," MMSSI  S "," MSSS     "],8,9,hues);
        if(!vest&&shape!=="tank"&&!t)stamp(["ISSI","ISSI","ISI "],8,14,hues);
        stamp([" IHHHHI "," SMMMMSI"," SMMMMHI"," SMMMMSI","ISMMHHSI","ISMMHMSI","ISMMMSI "," SMMMSI "," SSSSSI "],13,10,hues);
        if(hood){oval(13,10,4,2,dark);dash(12,8,5,light);r(18,11,1,3,silver);dash(15,16,3,light)}
        if(button||coat||shape==="jacket")r(18,11,1,6,dark);
        if(shape==="plaid"){for(let y of [11,14,17])dash(14,y,5,dark);r(15,10,1,8,dark)}
        if(shape==="suit"){trail(cold,15,10,18,14,19,10);r(17,11,1,4,red)}
        if(shape==="field"||vest){tile(14,12,4,5,dark);dash(14,12,4,light);dash(18,15,2,ink)}
        if(shape==="knit"||shape==="stripe")for(let y of [13,16])dash(14,y,5,light);
    });
}
for(const rule of [
 ["longshirt","clay","shirt"],["tshirt tshirt_text tshirt_tour","sea","t"],["striped_shirt","denim","stripe"],["dress_shirt","linen","smart"],
 ["tank_top","smoke","tank"],["sweater","brick","knit"],["sweatshirt","forest","shirt"],["hoodie","denim","hood"],["wool_hoodie","smoke","hood"],
 ["jacket_army","forest","field"],["jacket_light","sea","jacket"],["jacket_leather jacket_leather_mod","clay","jacket"],
 ["jacket_jean","denim","jacket"],["jacket_flannel","red","plaid"],["coat_lab","linen","coat"],["trenchcoat","sand","coat"],
 ["coat_rain","sun","coat"],["cassock","night","coat"],["thawb","smoke","coat"],["coat_winter","denim","coat"],["winter_jacket_army","forest","coat"],["suit tux","night","suit"],
 ["blazer","steel","suit"],["ballistic_vest_esapi kevlar","night","vest"],["jumpsuit","sun","field"],["thermal_suit","grape","field"],
 ["under_armor","night","shirt"],["polo_shirt","grape","t"]
])jacket(...rule);
for(const [ids,color,kind] of [
 ["jeans","denim"],["pants","stone"],["pants_cargo","sand","cargo"],["pants_army","forest","cargo"],["winter_pants_army","pine","cargo"],
 ["shorts","sea","shorts"],["shorts_cargo","sand","shorts"],["shorts_denim","denim","shorts"],["breeches","clay"],["striped_pants","night","stripe"],
 ["stockings stockings_wool","plum"],["pants_leather","night"],["long_underpants","linen"]
]){
    const [m,h,s]=inks[color],short=kind==="shorts";
    ground(ids,()=>{
        panel(8,6,16,9,m,h,s);
        for(let i=0;i<2;i++){
            const x=8+8*i;
            line(x,11,x+(i?1:-1),short?14:20,ink,8);
            line(x+1,11,x+(i?2:0),short?15:21,m,6);
            r(x+1,11,1,short?7:14,h);dash(x+(i?2:0),short?20:25,6,s);
            if(kind==="cargo"){tile(x+(i?4:-1),14,5,5,m);dash(x+(i?4:-1),14,5,h)}
            if(kind==="stripe")r(x+4,12,1,13,h);
        }
        dash(9,9,14,s);dash(15,9,2,gold);dash(11,12,3,s);dash(18,12,3,s);
    });
    if(ids==="jeans")continue;
    worn(ids,()=>{
        for(let i=0;i<2;i++){
            const x=i?17:12;
            const end=i?x+2:x-2;
            line(x,20,short?x:end,short?21:25,m,3);
            line(x+1,20,short?x:end,short?22:26,h);
            dash(end,short?22:26,3,s);
            if(kind==="cargo"){dash(x,22,3,s);dash(x,23,2,m)}
        }
        dash(12,19,8,m);
    });
}
for(const [ids,color,form] of [
 ["boxer_shorts","denim","short"],["boxer_briefs","steel","short"],["boy_shorts","grape","short"],["under_armor_shorts","night","short"],
 ["panties","grape","brief"],["bikini_bottom","sea","brief"],["bikini_top","grape","top"],["bra","linen","top"],["sports_bra","sea","top"],["chestwrap","sand","top"]
]){
    const [m,h,s]=inks[color];
    ground(ids,()=>{
        if(form==="top"){
            for(let x of [7,17]){
                tile(x,9,8,12,h);r(x+2,10,4,5,deep);oval(x+3,19,6,5,ink);oval(x+3,18,5,4,m);dash(x,16,5,h);
            }
            r(14,17,3,3,s);dash(7,22,17,s);return;
        }
        if(form==="brief"){poly(ink,5,11,27,11,19,24,13,24);poly(m,7,12,25,12,18,23,14,23)}
        else for(let x of [6,16])panel(x,12,10,12,m,h,s);
        panel(6,10,20,6,m,h,s);dash(12,12,6,cold);
    });
    worn(ids,()=>{
        if(form==="top"){r(14,11,6,4,m);dash(14,11,5,h);r(15,10,1,2,m);dash(14,14,5,s)}
        else {r(12,19,8,2,m);dash(13,19,6,h);if(form==="short")for(let x of [12,17])dash(x,21,3,s)}
    });
}
for(const [ids,color,isBoot] of [
 ["slippers","grape",0],["straw_sandals","sand",0],["sneakers","sea",0],["lowtops","denim",0],["dress_shoes","night",0],["boots","clay",1],["boots_hiking","forest",1],
 ["boots_combat","night",1],["boots_steel","smoke",1],["boots_rubber","sun",1],["boots_winter","sand",1],
 ["socks socks_ankle","linen",2],["socks_wool socks_thick","stone",2]
]){
    const [m,h,s]=inks[color];
    ground(ids,()=>{
        for(let j=0;j<2;j++){
            const x=j?5:14,y=j?16:9;
            const size=isBoot?10:4;
            const start=y-(isBoot?6:0);
            tile(x,start,9,size+6,m);dash(x+1,start+1,7,h);r(x+1,start+2,2,size,h);
            if(isBoot!==2)dash(x+2,start+2,5,ink);
            r(x,y+5,14,6,ink);r(x+1,y+3,10,6,m);r(x+9,y+6,4,3,m);dash(x+2,y+8,10,s);
            if(isBoot!==2){for(let i=0;i<3;i++)dash(x+5+i,y+2*i+1,4,cold);dash(x+1,y+9,12,h)}
        }
    });
    if(ids==="sneakers")continue;
    worn(ids,()=>{
        for(const x of [9,19]){
            if(isBoot===2){r(x+1,25,3,3,m);dash(x+1,25,3,h);dash(x+1,27,3,s);continue}
            if(isBoot){r(x+1,24,3,4,m);dash(x,24,4,h);dash(x+1,25,3,s)}
            r(x,27,4,2,m);dash(x,27,2,h);dash(x,28,5,s);dash(x+3,28,2,h);dash(x,29,6,ink);
        }
    });
}
for(const [ids,col,tip] of [["gloves_liner gloves_liner_wool","stone"],["gloves_wool","grape"],["gloves_work","sun"],["gloves_leather","clay"],["gloves_tactical","forest"],["gloves_fingerless gloves_fingerless_mod","night",true],["gloves_medical","sea"]]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        for(const [x,y] of [[6,10],[17,7]]){
            panel(x,y+5,9,12,m,h,s);
            for(let i=0;i<4;i++){const top=y+[2,0,1,3][i]+(tip?3:0);r(x+2*i,top,3,y+7-top,ink);r(x+2*i+1,top+1,1,y+7-top,h)}
            r(x-2,y+6,3,5,ink);r(x-1,y+7,2,4,h);dash(x+1,y+13,7,h);
        }
    });
    worn(ids,()=>{r(10,16,3,3,m);dash(10,16,3,h);dash(10,18,2,s);dash(21,16,2,m)});
}
for(const [ids,col] of [["wristwatch","steel"],["diving_watch","sun"],["game_watch","night"],["gold_watch","sand"],["silver_watch","smoke"]]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{panel(12,3,9,26,m,h,s);oval(16,16,8,8,ink);oval(16,16,7,7,h);oval(16,16,6,6,deep);
        if(ids==="game_watch"){r(12,14,3,5,teal);r(17,14,3,5,teal)}
        else {line(16,16,16,11,cold);line(16,16,20,18,gold);r(15,15,2,2,cold)}
    });
    worn(ids,()=>{r(9,15,3,2,s);dash(9,15,3,h);dash(10,16,2,bone)});
}
for (const [ids,col,kind] of [
 ["hat_ball","brick","cap"],["hat_boonie hat_hunting","forest","brim"],["hat_knit","red","knit"],["kufi","linen","knit"],
 ["hat_fur","clay","knit"],["hat_hard","sun","hard"],["helmet_army","pine","hard"],["helmet_steel","smoke","hard"],["helmet_liner","night","knit"],
 ["helmet_motor","steel","motor"],["firehelmet","red","hard"]
]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        oval(15,17,10,9,ink);oval(15,17,9,8,m);dash(10,11,9,h);r(11,12,2,4,h);
        if(kind==="cap"){r(6,17,18,6,ink);r(7,17,16,4,m);dash(13,8,4,h);panel(16,19,13,5,m,h,s);tile(16,14,6,6,bone)}
        if(kind==="brim"){oval(16,21,14,5,ink);oval(16,21,13,4,h);oval(16,20,10,3,m);dash(6,18,19,s)}
        if(kind==="knit"){panel(5,18,21,8,m,h,s);for(let x=7;x<24;x+=3)r(x,20,1,3,s)}
        if(kind==="hard"){panel(4,17,23,6,s,h,m);tile(6,20,6,6,s);r(12,8,2,7,h);dash(18,22,5,ink)}
        if(kind==="motor"){panel(7,15,19,11,m,h,s);tile(13,14,13,8,teal);dash(15,15,8,cold);line(17,18,19,15,cold)}
    });
    if(ids!=="hat_ball")worn(ids,()=>{
        stamp(["  IHHHHHII "," IHMMMMMMSI","IHMMMMMMMSI","IMMSSSSSSSI","III    IIII"],11,0,tinted(inks[col]));
        if(kind==="hard"||kind==="brim"){dash(10,4,15,ink);dash(11,3,13,m)}
        if(kind==="motor"){tile(16,4,7,4,teal);dash(19,5,2,cold);dash(17,8,5,m)}
    });
}
for(const [ids,col] of [["glasses_eye glasses_reading glasses_bifocal","steel"],["glasses_safety glasses_bal","sun"],["goggles_welding","forest"],["sunglasses fancy_sunglasses aviators fitover_sunglasses","night"]]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        for(let x of [4,17]){line(x+1,15,x+5,8,ink,2);tile(x,14,11,9,s);dash(x+1,15,9,h);line(x+2,19,x+5,16,m,2);dash(x+3,19,4,silver)}
        dash(13,16,5,ink);dash(14,17,3,h);
    });
    if(ids.startsWith("glasses_eye"))continue;
    worn(ids,()=>{r(15,4,8,3,ink);dash(16,4,6,m);dash(18,5,2,h)});
}
for(const [ids,col,form] of [
 ["daypack","sea","pack"],["backpack_leather","clay","pack"],["molle_pack backpack_tactical_large rucksack","forest","pack"],["backpack_hiking","brick","pack"],["slingpack","denim","sling"],
 ["purse","plum","sling"],["duffelbag","pine","duffel"],["fanny","sun","sling"],["dive_bag","steel","duffel"],
 ["golf_bag","steel","tall"],["quiver_large quiver","clay","tall"],["suitcase_l suitcase_m","sand","case"],["plastic_shopping_bag","linen","shop"]
]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        if(form==="pack"){
            tile(12,4,9,7,s);panel(7,7,18,20,m,h,s);panel(5,15,22,10,m,h,s);
            for(let x of [10,20]){r(x,8,2,16,s);dash(x,16,2,gold)}dash(14,12,4,h);
        } else if (form==="tall"){
            panel(10,8,12,20,m,h,s);oval(16,9,6,2,ink);
            for(const x of [12,16,19]){r(x,4,1,6,cold);dash(x-1,4,3,h)}
            dash(11,20,10,gold);dash(11,23,10,s);
        } else if(form==="shop"){
            for(let x of [7,18]){tile(x,5,7,14,h);r(x+2,7,3,6,deep)}
            panel(6,12,20,15,m,h,s);dash(12,18,8,teal);dash(14,20,5,teal);r(9,20,1,4,s);
        } else {
            tile(11,form==="sling"?5:8,11,11,s);r(13,form==="sling"?7:10,7,7,deep);
            const wide=form==="duffel"||form==="case";panel(wide?3:6,12,wide?26:20,14,m,h,s);dash(8,17,16,ink);
            for(let x of [10,20]){r(x,13,2,11,s);dash(x,17,2,gold)}
        }
    });
    if(form==="case"||form==="shop")continue;
    worn(ids,()=>{
        if(form==="pack"){panel(4,8,8,15,m,h,s);tile(3,14,7,6,m);dash(4,15,4,h);dash(6,17,2,gold);trail(s,11,10,15,9,16,15,12,16)}
        if(form==="tall"){panel(5,8,6,15,m,h,s);for(let x of [6,9])r(x,4,1,5,h)}
        if(form==="duffel"){panel(3,14,13,9,m,h,s);for(let x of [6,12])r(x,15,1,7,ink)}
        if(form==="sling"){line(11,17,19,10,ink,2);line(11,17,19,10,h);panel(7,16,9,7,m,h,s);dash(10,19,2,gold)}
    });
}
for(const [ids,col,kind] of [
 ["holster","clay","holster"],["sheath","night","sheath"],["scabbard","clay","sheath"],["legpouch legpouch_large","forest","pouch"],
 ["flintlock_pouch","clay","pouch"],["shoulder_holster","night","holster"],["police_belt","night","belt"],
 ["webbing_belt","forest","belt"],["tool_belt","sand","belt"],["leather_belt","clay","belt"],
 ["grenadebandolier","pine","ammo"],["bandolier_pistol","clay","ammo"],["bandolier_shotgun","red","ammo"]]){
    const [m,h,s]=inks[col];
    const sheath=kind==="sheath",belt=kind==="belt"||kind==="ammo";
    ground(ids,()=>{
        if(sheath||kind==="holster"){
            const l=ids==="scabbard"?3:7;
            line(l,20,20,l,ink,sheath?6:8);line(l+1,21,21,l+1,m,sheath?4:6);
            line(l+1,20,20,l+1,h);line(18,l,25,l+7,s,3);line(19,l,26,l+7,h);
            dash(7,23,3,gold);if(!sheath){panel(11,7,8,10,m,h,s);dash(14,11,2,gold)}
        }else if(belt){
            oval(16,14,13,6,ink);oval(16,14,12,5,m);oval(16,14,10,3,ink);oval(16,14,8,2,deep);
            panel(3,16,26,8,m,h,s);
            if(kind==="belt"){tile(13,15,7,9,gold);tile(14,16,5,7,m);dash(15,19,4,h)}
            if(kind==="ammo")for(let x=6;x<27;x+=4){tile(x,14,4,10,s);r(x+1,15,2,6,amber);dash(x+1,15,2,gold)}
        }else{panel(8,5,16,22,m,h,s);panel(7,8,18,9,m,h,s);tile(14,14,5,6,gold)}
    });
    worn(ids,()=>{
        if(sheath){line(9,22,13,17,ink,3);line(10,23,14,18,m);dash(13,18,3,h)}
        else if(belt){r(12,18,9,3,s);dash(12,18,8,h);dash(17,19,2,gold);if(kind==="ammo")for(let x of [13,15,17,19])r(x,18,1,3,amber)}
        else{panel(9,18,6,kind==="pouch"?6:8,m,h,s);dash(10,20,4,h);dash(11,21,1,gold)}
    });
}
for(const [ids,col,shape] of [["bandana","red","mask"],["mask_dust","linen","mask"],["mask_filter","steel","mask"],["mask_gas","night","gas"],["knit_scarf knit_scarf_loose","plum","scarf"],["scarf scarf_loose","sea","scarf"]]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        if(shape==="scarf"){
            for(let x of [7,16]){panel(x,11,8,14,m,h,s);dash(x+1,21,6,h);for(let i=1;i<8;i+=2)r(x+i,25,1,3,m)}
            oval(16,12,12,6,ink);oval(16,12,11,5,m);oval(16,11,8,3,s);dash(9,15,14,h);
        }else if(shape==="gas"){
            oval(16,15,11,11,ink);oval(16,14,10,10,m);
            for(let x of [10,21]){oval(x,13,5,5,ink);oval(x,13,4,4,teal);dash(x-2,11,4,blue)}
            panel(11,18,10,10,slate,silver,s);dash(13,21,6,ink);dash(13,23,6,ink);
        }else{
            for(let x of [7,24]){oval(x,15,5,6,ink);oval(x,15,4,5,s);oval(x,15,3,4,deep)}
            panel(7,10,18,13,m,h,s);for(let y of [14,17])dash(10,y,12,s);
        }
    });
    worn(ids,()=>{
        if(shape==="scarf"){r(12,8,9,3,s);dash(13,8,8,h);dash(13,9,7,m);line(13,10,12,15,m,2);dash(12,13,2,h)}
        else {r(16,6,6,3,s);dash(17,6,5,h);dash(18,7,3,m);if(shape==="gas"){tile(16,3,7,4,teal);tile(19,6,5,4,m);dash(20,7,3,h)}}
    });
}
for(const [ids,col] of [["wearable_light","steel"],["wearable_light_on","sun"]]){
    const [m,h,s]=inks[col];
    ground(ids,()=>{oval(15,16,13,8,ink);oval(15,16,12,6,slate);oval(15,15,10,4,deep);
        panel(8,14,16,11,m,h,s);tile(12,15,9,8,ids==="wearable_light"?teal:bone);dash(14,17,5,cold)});
    worn(ids,()=>{r(13,2,10,2,ink);dash(14,3,8,slate);r(19,2,3,2,h);dash(20,2,2,cold)});
}
ground("ear_plugs",()=>{for(let x of [7,17]){const y=x===7?9:13;tile(x,y,7,11,amber);panel(x-1,y+7,9,6,red,gold,rust);dash(x+2,y+2,3,gold)}});
worn("ear_plugs",()=>{r(15,6,2,2,rust);dash(15,6,2,amber)});
ground("knee_pads elbow_pads armguard_soft",()=>{for(const x of [6,16]){panel(x,7,10,18,slate,silver,deep);tile(x,11,10,10,deep);dash(x+2,12,6,slate)}});
worn("knee_pads",()=>{for(const x of [11,18]){tile(x,21,4,4,slate);dash(x+1,21,2,silver)}});
worn("elbow_pads armguard_soft",()=>{tile(8,13,5,5,slate);dash(9,13,3,silver)});
ground("ceramic_ballistic_plate",()=>{panel(8,6,16,20,slate,silver,deep);dash(11,19,9,teal);dash(12,22,7,silver)});
worn("ceramic_ballistic_plate",()=>{tile(14,11,6,6,slate);dash(15,12,4,silver)});
ground("towel",()=>{panel(7,6,18,20,teal,cold,slate);dash(9,19,14,blue);dash(9,21,14,blue);r(19,7,2,16,silver)});
ground("sleeping_bag_roll",()=>{panel(5,9,21,15,pine,moss,"#354c46");oval(23,16,6,7,ink);oval(23,16,5,6,moss);oval(23,16,4,4,pine);oval(23,16,2,2,slate);for(let x of [9,15]){r(x,9,2,14,ink);dash(x,15,2,gold)}});
ground("afs_quilt_patchwork",()=>{panel(5,7,22,19,rust,gold,deep);for(let i=0;i<4;i++)for(let j=0;j<3;j++)r(6+i*5,8+j*5,5,5,[teal,amber,"#864864",slate][(i+3*j)%4])});
ground("child_book",()=>{panel(6,6,20,21,"#98629b","#e294a0",deep);r(8,8,2,15,slate);oval(17,16,5,4,amber);dash(15,15,4,ink);dash(13,10,9,cold);dash(9,24,16,bone)});
ground("news_regional",()=>{panel(4,8,24,17,silver,cold,slate);dash(6,11,19,deep);dash(6,12,19,deep);r(7,15,7,5,rust);for(const y of [15,17,19])dash(15,y,9,slate);dash(6,21,18,bone)});
worn("bandana_head",()=>{r(12,2,10,3,rust);dash(13,3,8,red);dash(11,4,4,amber);line(11,5,9,8,rust)});
worn("gloves_light gloves_winter",()=>{tile(9,15,5,5,slate);dash(10,16,3,silver);dash(21,16,2,slate)});
worn("gloves_rubber",()=>{r(10,16,3,3,amber);dash(10,16,3,gold);dash(21,16,2,amber)});
worn("briefs",()=>{r(12,19,8,2,slate);dash(13,19,6,silver)});
worn("undershirt long_undertop",()=>{r(14,10,6,8,silver);dash(15,11,5,cold);dash(15,17,5,slate)});
worn("jacket_evac",()=>{stamp(["    IHHHHHHI","   IHHMMMMMH","  IHMMMMMMMM","  HHHHHHHHHH","  MSSIMMMMMM","  MSI MMMMMM","  SSI HHHHHH","      SMMMSS"],8,10,{...tinted(inks.sun),H:bone})});
worn("hat_cotton",()=>{oval(17,3,5,3,slate);dash(12,4,11,deep);dash(13,3,8,teal)});
worn("helmet_bike",()=>{oval(17,3,6,3,ink);oval(17,2,5,2,slate);dash(12,3,10,red);for(const x of [14,17,20])dash(x,1,2,ink)});
worn("straw_fedora",()=>{panel(13,0,9,5,amber,gold,rust);dash(10,4,15,ink);dash(11,3,13,gold)});
const grip=()=>{r(20,15,4,3,ink);dash(21,16,2,gold)};
for(const [ids,c] of [["pockknife knife_folding knife_swissarmy switchblade",red],["knife_steak knife_hunting knife_carving knife_butcher",rust],["multitool",slate]]){
    carry(ids,()=>{line(18,17,24,12,ink,4);line(23,13,29,7,ink,3);line(24,14,30,8,silver,2);line(24,14,29,9,cold);line(19,18,24,13,c,2);grip()});
}
carry("rock sharp_rock",()=>{oval(23,15,5,4,ink);oval(23,14,4,3,slate);dash(21,12,4,silver);grip()});
carry("flashlight_on",()=>{panel(15,13,15,6,slate,teal,deep);tile(25,11,7,10,gold);r(29,12,2,8,bone);grip()});
carry("smart_phone cell_phone",()=>{panel(21,10,8,10,slate,teal,deep);r(23,11,4,5,blue);grip()});
carry("lighter ref_lighter",()=>{tile(22,10,5,8,red);dash(23,11,3,slate);grip()});
for(const [ids,head] of [["hammer","hammer"],["hatchet","axe"],["screwdriver","point"],["machete katana","blade"],["wrench","spanner"]]){
    carry(ids,()=>{
        line(15,20,27,8,ink,4);line(16,21,28,9,head==="spanner"?slate:"#a16645",2);
        if(head==="hammer"){line(21,6,28,12,ink,4);line(22,7,29,13,silver,2)}
        if(head==="axe"){poly(ink,22,5,28,6,32,13,27,17,23,10);poly(slate,23,6,28,7,31,12,27,16,24,10);line(27,14,30,11,cold)}
        if(head==="point"){line(22,15,30,7,silver);line(18,18,21,15,red,2)}
        if(head==="blade"){line(21,15,28,5,ink,4);line(22,16,29,6,cold,2);line(21,16,28,6,slate)}
        if(head==="spanner"){tile(24,6,7,7,silver);r(28,6,3,3,deep)}
        grip();
    });
}
for(const [ids,head] of [["spear_wood spear_knife spear_pipe spear_steel spear_stone","tip"],["shovel e_tool","spade"],["cudgel baton","club"]]){
    carry(ids,()=>{
        line(9,26,27,9,ink,4);line(10,27,28,10,head==="club"?slate:"#c9885d",2);
        if(head==="tip"){poly(ink,22,9,32,4,29,14);poly(silver,24,10,31,5,28,12);dash(23,12,4,deep)}
        if(head==="spade"){oval(26,10,5,6,ink);oval(26,10,4,5,slate);line(24,12,28,8,teal)}
        if(head==="club"){line(22,13,26,8,ink,5);line(23,14,27,9,slate,3);line(23,14,27,9,teal)}
        grip()
    });
}
carry("glock_17 glock_19 m1911 m17 m9 usp_45 usp_9mm",()=>{tile(19,11,13,6,slate);tile(20,14,5,7,deep);dash(21,12,9,silver);dash(21,15,6,ink);grip()});
carry("m4a1 ar15 ak47",()=>{tile(11,12,21,5,slate);r(9,13,6,5,ink);r(10,14,4,3,slate);tile(23,16,5,5,slate);dash(16,13,14,teal);dash(17,11,5,ink);grip()});
carry("remington_870 remington_1100 shotgun_d shotgun_s",()=>{tile(10,13,22,4,slate);tile(9,13,9,6,rust);dash(18,14,13,silver);r(23,16,5,2,"#9c593c");grip()});
carry("crossbow",()=>{tile(13,13,17,5,rust);trail(ink,29,5,25,13,28,23);trail(silver,30,5,26,13,29,23);trail(ink,28,5,18,15,28,23);grip()});
for(const [ids,col] of [["classic_literature","clay"],["scots_cookbook","forest"],["philosophy_book","plum"],["recipe_arrows","sand"]]){
    const [m,h,s]=inks[col];ground(ids,()=>{
        panel(6,5,20,23,m,h,s);tile(9,8,14,15,s);r(10,9,12,13,m);dash(10,9,12,h);dash(12,11,8,bone);
        if(ids==="recipe_arrows"){line(13,20,20,13,bone);dash(17,13,4,bone);r(20,13,1,4,bone)}
        else if(ids==="scots_cookbook"){oval(16,17,5,3,s);dash(11,16,10,h);dash(12,17,8,bone)}
        else {oval(16,16,3,3,s);dash(15,15,3,h);dash(12,21,8,h)}
        dash(8,25,17,silver);r(7,7,2,16,h);
    });
}
ground("bead_bracelet",()=>{for(let i=0;i<14;i++){const angle=2*Math.PI*i/14,x=Math.round(16+9*Math.cos(angle)),y=Math.round(17+7*Math.sin(angle));
    oval(x,y,2,2,ink);oval(x,y,1,1,[red,gold,teal][i%3]);dash(x,y-1,1,bone)}});
worn("bead_bracelet",()=>{r(9,16,3,1,amber);dash(10,16,1,teal)});
ground("holy_symbol",()=>{trail(ink,6,9,16,19,26,9);trail(gold,6,8,16,18,26,8);
    tile(13,12,6,15,gold);tile(10,16,12,5,gold);r(14,15,4,9,amber);r(15,15,2,8,bone)});
worn("holy_symbol",()=>{trail(gold,14,10,17,13,19,10);r(17,13,1,4,gold);dash(16,14,3,bone)});
ground("boxing_gloves",()=>{for(const [x,y] of [[9,15],[22,12]]){panel(x-4,y+1,9,11,rust,red,"#76373c");oval(x,y,6,7,ink);oval(x,y-1,5,6,rust);dash(x-3,y-5,5,red);dash(x-3,y+7,7,cold)}});
worn("boxing_gloves",()=>{for(const [x,y] of [[11,17],[22,15]]){oval(x,y,3,3,ink);oval(x,y,2,2,rust);dash(x-1,y-2,3,red)}});
ground("headscarf",()=>{poly(ink,3,17,10,6,22,6,29,21,21,27,10,24);poly("#905b87",5,17,11,7,21,7,27,20,21,25,11,23);trail("#d4919c",9,14,12,9,20,9,24,18);line(13,17,21,23,"#543d52")});
worn("headscarf",()=>{stamp(["   IHHHHHII","  IHHMMMMMSI"," IHMMSSSSSSI"," IMMSIII","IMHMSI","IMMSI","IMMSI","ISMMI","ISMMMII","ISSSMMSI"],9,0,tinted(inks.grape))});
ground("corpse_generic_boy corpse_generic_girl",()=>{
    oval(16,23,11,2,"#542e38");stamp(["  kkkk kkkkkkkkk  "," kssjjktttsskddvkk","  koookvttsskvvsdk","    kkkjhkkkjkkkk "],7,18)
});
finish(16);
