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


const tiles=[], sheets=[], poses={};
function save(name,art=grid){
    png(new URL(name+".png",out),art);
    sheets.push(art);
    return name;
}
function add(ids,draw,extra={}) {
    const ks=ids.split(" ");
    const id=ks.length===1 ? ids : ks;
    grid=blank(32,32);
    draw();
    const fg=save("base_"+ks[0]);
    poses[ks[0]]=grid;
    tiles.push({id,fg,rotates:false,...extra});
}
const shape=(rows,x,y,c=gold)=>{
    for (const [j,s] of rows.entries())for(const [i,p] of [...s].entries())if(p!==" "){
        r(x+i*2-1,y+j*2-1,4,4,ink);
    }
    for (const [j,s] of rows.entries())for(const [i,p] of [...s].entries())if(p!==" "){
        r(x+i*2,y+j*2,2,2,p==="+"?bone:c);
    }
};
const question=[" +++ ","+   #","   ##","  ## ","  #  ","     ","  #  "];
const label=(color)=>{
    tile(6,4,20,24,"#20394a");
    r(5,7,22,18,ink); r(6,7,20,18,"#20394a");
    dash(8,5,14,color);dash(8,26,14,slate);
};
add("unknown",()=>{label(slate);shape(question,11,9)});
add("unknown_terrain unknown_overmap_terrain",()=>{
    r(0,0,32,32,"#293b48");
    for(const y of [1,29]) for(let x=1;x<32;x+=6)dash(x,y,4,slate);
    for(const x of [1,30]) for(let y=4;y<30;y+=6)r(x,y,1,3,slate);
    shape(question,11,9,teal);
});
add("unknown_monster",()=>{label(red);shape(["+   +","## ##","# # #","#   #","#   #"],11,11,red)});
add("unknown_furniture",()=>{
    panel(3,6,26,22,"#6f5044","#deaa74","#452f31");dash(5,20,22,ink);dash(10,23,12,gold);
    shape([" +++ ","+   #","   # ","  #  ","     ","  #  "],11,8,silver);
});
add("unknown_field",()=>{
    for(let i=0;i<3;i++){const y=8+i*7;line(5,y+2,11,y,ink,4);line(11,y,18,y+2,ink,4);line(18,y+2,24,y,ink,4);
        line(6,y+3,12,y+1,amber,2);line(12,y+1,19,y+3,amber,2);line(19,y+3,25,y+1,gold,2);}
});
add("unknown_trap",()=>{poly(ink,15,2,30,27,2,27);poly(red,15,5,27,25,5,25);poly(ink,15,9,24,23,8,23);r(15,12,2,6,bone);r(15,20,2,2,bone)});
add("unknown_vehicle_part",()=>{
    panel(1,1,30,30,"#385469",teal,"#152c39");
    for(const x of [5,24])for(const y of [6,24])pip(x,y,silver);
    shape(question,11,9,silver);
});
const types=[
    ["unknown_item unknown_item_misc",question],
    ["unknown_item_AMMO",["  +  "," +#+ ","  #  "," ### "," ### "," ### ","#####"]],
    ["unknown_item_ARMOR",["++ ++","#####","## ##"," ### "," ### "," ### "]],
    ["unknown_item_BIONIC",[" # # ","+####"," # # ","## ##"," # # ","#####"," # # "]],
    ["unknown_item_BOOK",["++++ ","+   #","+## #","+   #","+## #","#### "]],
    ["unknown_item_FOOD",["   + ","  +  ","## ##","#####","#####"," ### "]],
    ["unknown_item_GUN",["+++++","###  ","# #  ","##   ","##   "]],
    ["unknown_item_TOOL",["   + ","  + #","  ###"," ##  ","##   ","#    "]]
];
for (const [key, rows] of types)add(key,()=>{
    oval(16,25,10,2,"#05151d88");
    shape(rows,11,17-rows.length,teal);
    for(const x of [6,22]){dash(x,26,4,ink);dash(x,25,4,silver)}
});

// Base people have no held item, bag or headgear. Clothing uses a common silhouette.
for(const npc of [false,true]) for(const fem of [false,true]){
    add((npc?"npc_":"player_")+(fem?"female":"male"),()=>{
        const colors=npc?{c:"#eee3b5",u:"#dfc78f",t:"#b09c6d",s:"#80664c",v:"#5b463d",a:"#6aa4a4",g:"#c1ddd0",r:"#386379"}:{};
        const heads=fem?[
            "     kkkkkk  ",
            "   kkjjjjjokk",
            "  kojjrorrrrk",
            "kkooorokkkkkk",
            "koookokjewkgk",
            "kok koookjjkk",
            "kk  kkovkrjk ",
            "k   koovkkk  "]:[
            "    kkkkkkkk ",
            "   kuttsssbbk",
            "   kssvvvttsk",
            "   kvvvkkkddk",
            "   kddnjgwkgk",
            "    kekjgjjkk",
            "    kkkovrjk ",
            "     kvvkkk  "];
        stamp(heads,9,1,{...colors,e:"#b86b42",n:"#e69c5d"});
        stamp([
            "     kkaaggggk    ",
            "   kkcuuuaaarkkk  ",
            "  kcuubtttirrgsk  ",
            "  kubtttsskuuskdk ",
            "  ktttssdskttskdk ",
            "  ksstdkvskttskdk ",
            "  kssvdkdvtssk sok",
            "   kddkkdvttsk kjk",
            "   koookdsttsk  k ",
            "   krjkvkkggkk    ",
            "    kkssvvddsk    ",
            "     kssddvssk    ",
            "     ksvdkkdvdk   ",
            "    ksvdk  ksvk   ",
            "    ksvdk  ksvdk  ",
            "    ksvdk  kdvdk  ",
            "   ksvvdk  ksvdk  ",
            "   ksddk    kdddk ",
            "   krjok    krjjk ",
            "  kdvsskk   kdvvsk",
            "  kkkkkkk   kkkkkk"
        ],6,9,{...colors,i:ink});
        // Shadowed forearm behind the torso.
        r(20,15,1,2,ink);
        if(!npc){
            for(const [x,side] of [[3,1],[28,-1]]) {
                r(x-1,26,3,5,ink);r(x+(side>0?-1:-5),29,7,3,ink);
                r(x,27,1,4,gold);dash(x+(side>0?0:-4),30,5,amber);
            }
        }
    },{bg:"dusk_shadow"});
}
add("overlay_worn_backpack",()=>{
    panel(4,10,7,12,"#42624d",moss,"#263e3d");tile(4,8,7,5,pine);dash(5,9,5,lichen);
    r(6,14,2,4,slate);r(7,14,2,2,gold);trail(ink,10,10,14,9,16,11,16,15,12,17);
    trail(moss,10,11,14,10,15,11,15,15,12,16);
});
add("overlay_worn_glasses_eye",()=>{r(17,5,5,2,ink);dash(18,5,2,teal)});
add("overlay_worn_hat_ball",()=>{r(12,2,10,3,ink);r(14,0,6,3,ink);r(13,2,8,2,"#ae553c");dash(14,1,6,amber);dash(15,4,10,ink);dash(16,3,8,amber)});
add("overlay_worn_jacket_windbreaker",()=>{stamp(["   kggggk","  gaaaajrk"," kagaajjro"," gaajjroo"," aajoooro"," jrrkkroo"," jrok rro"," kok  rro"],8,10)});
function crowbarGround() {
    line(4, 27, 23, 8, ink, 4);
    trail(ink, 22, 9, 28, 8, 27, 5, 23, 5, 21, 7);
    line(5, 26, 23, 8, rust, 3);
    line(5, 25, 23, 7, red);
    trail(rust, 22, 8, 27, 7, 26, 6, 23, 6, 22, 7);
    dash(21, 7, 3, silver);
    line(3, 27, 6, 24, silver, 2);
    r(3, 27, 1, 1, slate);
}

const weapons=[
    ["bat","",()=>{line(7,23,23,6,ink,4);line(13,17,23,6,ink,5);line(8,24,24,7,"#9d6147",2);line(14,18,24,7,"#e3ae6e",3);line(14,18,24,7,bone)}],
    ["stick","",()=>{line(5,24,25,4,ink,4);line(6,25,26,5,"#966349",2);line(13,18,26,5,"#e7b077")}],
    ["pipe","",()=>{line(5,24,25,4,ink,4);line(6,25,26,5,slate,2);line(6,25,26,5,silver)}],
    ["crowbar","",()=>{line(6,25,24,7,ink,4);line(20,5,25,6,ink,4);line(7,26,25,8,rust,2);line(21,6,25,7,red,2);line(7,26,25,8,red);dash(20,6,2,silver)}],
    ["knife_combat","overlay_wielded_knife_chef",()=>{line(9,21,20,10,ink,4);line(11,22,22,11,ink,3);line(15,16,22,9,silver,2);line(17,17,22,12,cold);line(10,22,14,18,"#935942",2);line(13,16,17,20,ink,2);line(13,16,17,20,slate)}],
    ["flashlight","",()=>{tile(7,13,15,7,slate);tile(18,11,7,11,slate);r(22,12,2,9,bone);dash(8,14,10,teal);r(12,12,4,2,ink);dash(13,12,2,gold)}],
    ["fire_ax","overlay_wielded_axe",()=>{line(5,24,23,6,ink,4);line(6,25,24,7,"#cb8a55",2);poly(ink,12,6,17,2,29,14,22,19,19,13);poly(rust,14,6,17,4,27,14,23,17,20,12);line(22,16,26,13,cold,2);line(15,6,20,11,red)}]
];
for(const [id,alias,weapon] of weapons) {
    add(id, id === "crowbar" ? crowbarGround : weapon);
    add(("overlay_wielded_"+id+" "+alias).trim(),()=>{
        at(id==="flashlight"?6:5,id==="flashlight"?0:1,weapon);
        r(20,15,4,3,ink);dash(21,16,2,gold);
    });
}
add("backpack",()=>{panel(7,6,18,21,"#44654f",moss,"#293f40");panel(5,4,22,8,pine,lichen,"#354e3f");for(let x of [10,19]){r(x,5,3,19,ink);r(x,5,2,18,slate);r(x,11,2,3,gold)}dash(13,19,6,moss)});
add("corpse",()=>{oval(15,24,14,3,"#08192299");oval(15,23,12,2,"#5c2937");stamp(["    kkk kkkkkkkk    kkkkkkk  ","   kdddksttssvvvkkkkvvvsssdkk","  kkjookbtssvvvvoovddddddddk ","   krroksssvdddkvssskkkkkdk  ","    kkkkdddddkk vdsssdkkdkk  ","        krjok   kkkkkkkkk    "],2,16)});

const sample=blank(32*8,32*Math.ceil((sheets.length+4)/8),"#314a56");
function stampOn(dest,source,x,y) {for(const [j,row] of source.entries())for(const [i,c]of row.entries())if(c)dest[y+j][x+i]=blend(dest[y+j][x+i],c)}
for(const [i,im] of sheets.entries())stampOn(sample,im,32*(i%8),32*Math.floor(i/8));
for(const [i,weapon] of ["flashlight","crowbar","knife_combat","fire_ax"].entries()){
    const n=sheets.length+i;
    for(const key of ["player_male","overlay_worn_backpack","overlay_worn_hat_ball","overlay_wielded_"+weapon])stampOn(sample,poses[key],32*(n%8),32*Math.floor(n/8));
}
png(new URL("../contact.png",out),sample,4);
writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
