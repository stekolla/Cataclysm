import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
import { deflateSync, inflateSync, crc32 } from "node:zlib";
const out = new URL("./extra/", import.meta.url);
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

grid=blank(96,96);
r(32,64,32,32,"#284648");
for(let y of [67,76,91]){let x=32+rnd(23);dash(x,y,3,"#1e383c");dash(x+3,y,2,"#416058")}
png(new URL("tree_base.png",out),grid);

const study=new URL("../dusk-state-study/source/pngs_dusk_32x32_32x32/",import.meta.url);
const readTile=(basename)=>{
    const img=readFileSync(new URL(basename+".png",study));
    const rgba=inflateSync(img.subarray(41,41+img.readUInt32BE(33)));
    return seq(32).map(y=>seq(32).map(x=>{
        if(rgba[y*129]!==0)throw Error(basename);
        const k=129*y+4*x+1;
        return rgba[k+3] ? "#"+rgba.toString("hex",k,k+(rgba[k+3]===255?3:4)):null;
    }));
};
const vehicles=JSON.parse(readFileSync(new URL("entries.json",study))).filter(e=>e.id.startsWith?.("vp_"));
const colors=new Map([
  ["#316575","#f5947c"],["#3b7480","#f5947c"],["#2a5565","#d17d72"],
  ["#2d5564","#d17d72"],["#76abad","#834962"],["#173443","#734b44"],
  ["#20404e","#543d3f"],["#47838e","#66395b"],
]);
const masks={}, files=new Map();
for (const e of vehicles){
    if(!e.id.startsWith("vp_door")&&!e.id.startsWith("vp_windshield")&&!e.id.startsWith("vp_halfboard")&&!["vp_wheel_bicycle","vp_saddle_pedal"].includes(e.id))continue;
    for(const part of [e,...e.additional_tiles]){
        const bike=["vp_wheel_bicycle","vp_saddle_pedal"].includes(e.id);
        grid=readTile(part.fg).map(row=>row.map(rgb=>{
            const color=bike? (["#f79c51","#ad7756","#ffcf78"].includes(rgb)?"#ec8a6a":"#000000") : colors.get(rgb)??"#000000";
            return color;
        }));
        if(grid.every(row=>row.every(c=>c==="#000000")))throw Error("Empty paint mask "+part.fg);
        const hash=grid.flat().join("");
        if(!files.has(hash)){
           files.set(hash,part.fg.replace("dusk_vp_","paint_"));
           png(new URL(files.get(hash)+".png",out),grid);
        }
        masks[part.fg]=files.get(hash);
    }
}
console.log("Masked vehicle states",Object.keys(masks).length, "unique masks",files.size);
writeFileSync(new URL("masks.json",out),JSON.stringify(masks,null,2)+"\n");
const tiles=[];
function item(ids,draw) {
    const names=ids.split(" ");
    const fg="extra_"+names[0];
    grid=blank(32,32);
    draw();
    png(new URL(fg+".png",out),grid);
    tiles.push({id:names.length===1?ids:names,fg,rotates:false});
}
const brown="#915b45",oak="#714a40",warm="#da9563",walnut="#372c34",char="#233e4e";
item("f_locker",()=>{
    panel(2,0,28,31,char,teal,deep);
    for(const x of [3,16]){
      panel(x,4,13,26,slate,"#88a0a0","#283e4e");
      for(let i=0;i<3;i++)dash(x+3,8+i*2,6,deep);
      tile(x+2,16,4,6,deep);dash(x+3,17,2,silver);dash(x+3,19,2,gold);
      dash(x+4,24,5,deep)
    }
});
item("f_safe_l",()=>{
    panel(2,2,28,28,char,silver,deep);tile(5,5,22,22,slate);
    for(const y of [8,20])panel(3,y,5,5,slate,silver,deep);
    oval(15,15,6,6,ink);oval(15,15,4,4,silver);oval(15,15,3,3,deep);
    oval(15,15,1,1,gold);r(15,10,1,2,silver);r(22,12,3,9,ink);r(22,12,2,8,gold);
});
item("overlay_worn_longshirt",()=>{
    stamp(["    tcuuuutt","  uuttbbttts"," utbbbtttsst"," btskksssuts"," ssdk ksvuuk"," ssk  kvtttk"," svk  kvstsk","    kkssstsk","    ksttsssk"],8,10,{t:"#a06448",u:"#df8457",s:"#804c41",v:"#563838",b:"#c77555"})
});
item("overlay_worn_mbag",()=>{
    line(20,10,11,17,ink,2);line(20,10,11,17,"#c99864");panel(6,16,10,8,brown,warm,walnut);dash(8,19,7,walnut);pip(10,19,gold)
});
item("overlay_worn_sneakers",()=>{for(const x of [8,19]){dash(x+1,27,4,teal);dash(x+1,28,5,silver);dash(x,29,6,ink)}});
item("overlay_worn_jeans",()=>{for(let i=0;i<2;i++){const x=i?17:12;line(x,20,x+(i?2:-2),26,"#345a7d",2);line(x+1,20,x+(i?3:-1),25,"#567e99");}dash(12,19,7,"#536985")});
item("jacket_evac",()=>{panel(6,9,21,16,amber,gold,brown);dash(7,17,18,bone);r(15,9,2,15,rust);trail(ink,11,10,14,14,18,14,21,10)});
item("mbag",()=>{tile(9,6,15,15,brown);r(11,8,11,6,deep);panel(5,12,23,15,brown,warm,walnut);dash(7,18,19,walnut);tile(14,17,5,6,gold)});
item("briefcase",()=>{tile(11,7,10,8,walnut);dash(13,8,6,silver);panel(4,11,24,16,oak,warm,walnut);dash(6,16,20,ink);for(let x of [8,21])pip(x,16,gold)});
item("ceramic_plate",()=>{oval(16,18,12,9,ink);oval(16,17,11,8,silver);oval(16,16,11,7,bone);oval(16,16,8,5,teal);oval(16,16,7,4,cold);dash(12,12,7,silver)});
item("bowl_plastic",()=>{oval(16,21,8,6,ink);oval(16,19,10,6,"#678e92");oval(16,16,12,5,ink);oval(16,16,11,4,blue);oval(16,16,9,3,slate);dash(10,17,11,teal)});
item("steel_pan pan",()=>{line(17,16,28,6,ink,4);line(17,16,29,6,slate,2);oval(13,19,11,8,ink);oval(13,18,10,7,silver);oval(13,18,9,6,char);dash(7,20,5,slate)});
item("sausage",()=>{line(6,21,24,10,ink,5);line(6,21,24,10,rust,4);line(6,21,24,10,warm,1);oval(6,23,3,3,ink);oval(6,23,2,2,"#f2b088");pip(24,12,warm)});
item("tongs",()=>{for(let y of [7,17]){line(7,23,24,y,ink,3);line(8,24,25,y,silver);tile(23,y-1,5,6,teal)}pip(7,24,amber)});
item("magnifying_glass",()=>{line(5,24,13,16,ink,5);line(6,25,14,17,oak,3);oval(19,13,9,9,ink);oval(19,13,8,8,silver);oval(19,13,7,7,"#285a71");line(16,14,22,9,blue,2)});
item("crocs",()=>{for(const x of [6,16]){panel(x,x/2+4,10,17,pine,moss,"#283d36");tile(x+2,x/2+6,6,6,deep);for(const j of [2,5])pip(x+j,x/2+14,slate)}});
item("gloves_winter",()=>{for(const x of [6,16]){const y=x/2+6;panel(x,y,9,13,slate,teal,deep);r(x-2,y+5,3,5,slate);r(x,y+10,8,2,amber);for(let i=0;i<2;i++)r(x+2+i*3,y,1,4,deep);}});
item("t_stump",()=>{oval(16,22,10,6,walnut);panel(7,13,18,12,oak,brown,walnut);oval(16,13,10,6,walnut);oval(16,13,9,5,warm);oval(16,13,6,4,brown);oval(16,13,5,3,warm);dash(14,13,4,brown)});
tiles[tiles.length-1].bg="dusk_t_grass_02";
item("wool_pillow",()=>{
    oval(16,24,11,2,"#071a2260");
    for(const [x,y] of [[4,9],[24,9],[4,21],[24,21]])tile(x,y,5,5,silver);
    oval(16,17,12,8,ink);oval(16,17,11,7,teal);oval(16,16,11,6,silver);
    oval(15,15,10,5,cold);dash(9,12,11,bone);
    line(6,12,9,14,silver);line(21,19,25,22,teal);dash(8,21,9,silver);
});
item("hat_cotton",()=>{
    oval(16,24,10,2,"#08192280");oval(16,16,9,10,ink);oval(16,16,8,9,slate);
    r(8,16,16,7,slate);oval(17,17,6,8,char);line(10,12,13,9,teal);
    panel(6,17,20,8,char,slate,deep);
    for(let x=8;x<24;x+=3)r(x,19,1,4,slate);
    tile(18,18,5,6,warm);dash(19,20,3,bone);
});
item("touring_suit",()=>{
    for(const [x,dx] of [[9,-1],[17,1]]){
       line(x,17,x+dx,23,ink,6);line(x+1,17,x+dx+1,23,char,4);
       dash(x+1,23,3,rust);dash(x+dx+1,27,4,slate);
    }
    for(const [x,d] of [[7,-1],[19,1]]){
       line(x,6,x+4*d,15,ink,6);line(x+1,7,x+4*d+1,15,rust,4);
       dash(x+1,7,4,red);dash(x+3*d+1,13,4,cold);dash(x+4*d+1,18,4,deep);
    }
    panel(9,5,14,15,rust,red,walnut);tile(12,3,8,6,char);
    dash(10,10,11,bone);dash(10,15,11,deep);r(15,8,2,10,ink);dash(15,9,2,gold);
});
item("elec_hairtrimmer",()=>{
    tile(10,8,12,9,deep);panel(11,11,10,17,amber,gold,rust);
    r(10,11,12,4,amber);tile(14,14,4,7,char);dash(15,15,2,teal);
    tile(9,5,14,6,slate);dash(10,8,12,cold);
    for(let x=10;x<23;x+=2)r(x,4,1,4,silver);
    dash(14,25,4,char);
});
item("dry_fish",()=>{
    oval(16,22,12,3,"#08192280");
    for(const [x,y] of [[6,16],[14,10],[18,16],[10,20],[20,21]]){
        line(x,y,x+4,y-3,ink,4);line(x,y,x+4,y-3,brown,3);
        line(x,y,x+4,y-3,warm,2);dash(x+3,y-3,3,bone);
    }
});
item("f_indoor_plant_y",()=>{
    grid=readTile("dusk_f_indoor_plant_00");
    for(const [x,y] of [[7,9],[16,5],[23,10]]){
        line(15,17,x,y,pine);oval(x,y,4,3,"#23463d");oval(x,y,3,2,gold);
        r(x-1,y-1,3,3,rust);dash(x-2,y-2,3,bone);
    }
});
item("t_shrub_hydrangea",()=>{
    grid=readTile("dusk_t_shrub_01");
    for (const [x,y] of [[7,13],[16,9],[24,14],[13,19],[21,21]]){
        oval(x,y,4,4,"#193c42");oval(x,y-1,3,3,"#5e8cc2");
        dash(x-2,y-2,2,blue);dash(x+1,y-1,2,cold);dash(x-1,y+1,2,"#93c2e5");
    }
});
tiles[tiles.length-1].bg="dusk_t_grass_00";
item("t_shrub_peanut",()=>{
    grid=readTile("dusk_t_shrub_02");
    for(const [x,y] of [[7,15],[13,7],[21,12],[17,18],[25,20]]){
        line(x,y,x+2,y+3,"#244140",2);dash(x+1,y+1,3,moss);dash(x,y+3,2,warm);
    }
});
tiles[tiles.length-1].bg="dusk_t_grass_00";
// Second house visit. Keep appliance states, worn items and loose objects separate.
for(const [suffix,indicator] of [["",deep],["_off",amber],["_on",blue]]){
    item("f_grid_air_conditioner"+suffix,()=>{
        panel(1,5,30,21,slate,silver,deep);tile(3,10,21,12,char);
        for(const y of [11,14,17,20]) dash(4,y,19,silver);
        dash(25,12,3,indicator);tile(24,16,5,5,teal);
        if(suffix==="_on")dash(25,13,3,blue);
    });
}
item("ceramic_cup",()=>{
    oval(16,25,10,2,"#08192280");oval(22,17,6,6,ink);oval(22,17,5,5,silver);oval(22,17,3,3,char);
    panel(6,11,16,15,cold,bone,teal);oval(14,11,8,4,ink);oval(14,11,7,3,bone);
    oval(14,11,6,2,slate);dash(9,20,10,teal);r(8,15,2,5,bone);
});
item("straw_fedora",()=>{
    oval(16,21,13,5,ink);oval(16,20,12,4,warm);oval(16,19,12,4,gold);
    panel(8,10,16,11,warm,gold,brown);oval(16,10,8,4,ink);oval(16,10,7,3,gold);
    dash(12,10,8,brown);r(9,16,14,3,walnut);dash(10,16,12,oak);dash(6,20,3,bone);
});
item("nectar_collector",()=>{
    line(5,21,22,4,ink,5);line(6,22,23,5,silver,3);
    line(10,16,18,8,ink,7);line(11,17,19,9,brown,5);line(11,17,19,9,warm,2);
    r(15,14,3,3,gold);dash(16,15,2,walnut);line(18,10,21,13,slate);
});
item("down_pillow",()=>{
    oval(16,24,11,2,"#071a2260");for(const [x,y] of [[4,9],[24,9],[4,21],[24,21]])tile(x,y,5,5,teal);
    oval(16,17,12,8,ink);oval(16,17,11,7,slate);oval(16,16,11,6,teal);oval(15,15,10,5,"#8db8ce");
    dash(10,12,9,cold);line(6,12,9,14,slate);line(21,19,25,22,slate);dash(12,20,8,blue);
});
item("brush",()=>{
    tile(9,8,14,8,brown);dash(10,9,12,gold);dash(12,12,8,ink);
    tile(5,15,22,10,silver);for(let x=7;x<26;x+=3)r(x,18,1,6,slate);
    panel(4,13,24,6,warm,gold,brown);
});
for(const [id,light] of [["down_blanket",null],["electric_blanket",slate],["electric_blanket_on",red]]){
    item(id,()=>{
        const face=light?rust:slate, stripe=light?warm:teal;
        panel(4,9,24,17,face,stripe,deep);r(6,16,20,3,deep);dash(6,18,18,stripe);
        dash(6,23,17,stripe);for(let x of [8,12,16,20])r(x,10,2,6,stripe);
        if(light){trail(ink,24,22,29,22,29,12,25,12);tile(21,7,7,12,char);dash(23,9,3,light);r(23,12,3,4,cold)}
    });
}
item("glowstick",()=>{
    line(7,21,21,7,ink,5);line(8,22,22,8,pine,3);line(9,22,23,8,lichen);
    tile(20,6,6,5,slate);dash(21,7,4,blue);dash(8,24,3,deep);
});
item("bandages",()=>{
    panel(5,14,19,11,cold,bone,silver);oval(21,18,6,7,ink);oval(21,18,5,6,bone);oval(21,18,3,3,slate);
    panel(5,8,15,15,cold,bone,teal);
    r(8,11,9,8,"#237353");
    r(11,12,3,6,cold);
    r(9,14,7,2,cold);
    dash(8,20,9,silver);
});
item("bandana_head",()=>{
    poly(ink,3,10,29,9,18,26);poly(rust,5,11,27,10,18,24);dash(6,11,20,red);
    line(11,13,18,21,warm);line(18,21,23,13,warm);dash(16,15,3,cold);
    line(6,11,4,17,ink,3);line(6,11,5,16,red,2);
});
item("helmet_bike",()=>{
    oval(16,16,12,8,ink);oval(16,15,11,7,slate);oval(15,14,10,6,char);
    for(const x of [8,13,18]){line(x,15,x+3,10,ink,2);line(x+1,15,x+4,10,teal)}
    trail(ink,9,21,15,27,22,20);r(14,26,4,2,rust);dash(6,18,19,red);dash(5,19,18,deep);
});
for(const [id,heel] of [["leathersandals",false],["heels",true]]){
    item(id,()=>{
        for(const [x,y] of [[10,14],[21,17]]){
            if(heel){
                r(x-3,y,2,10,ink);line(x-3,y-4,x+2,y+4,ink,4);
                oval(x+3,y+5,5,3,ink);oval(x+3,y+4,4,2,char);dash(x+3,y+3,3,teal);
                line(x-2,y-4,x+3,y+4,slate);dash(x-3,y-4,4,rust);
            }else{
                oval(x,y,5,10,ink);oval(x,y,4,9,brown);oval(x,y,3,8,warm);
                for(const yy of [y-5,y]){r(x-4,yy,9,3,walnut);dash(x-3,yy,6,oak);dash(x+1,yy,2,gold)}
            }
        }
    });
}
item("t_shrub_grape",()=>{
    grid=readTile("dusk_t_shrub_00");
    trail(moss,5,13,10,9,17,11,20,8,24,11);
    for(const [x,y] of [[8,12],[15,13],[23,11]]){
        oval(x,y,3,2,"#6f476a");oval(x,y+3,2,2,"#704d7a");dash(x-2,y-1,2,"#d597b7");dash(x,y+2,2,"#b997d5");
    }
});
tiles[tiles.length-1].bg="dusk_t_grass_00";
for(const what of ["sofa_end_00","sofa_end_01","f_sofa","f_bathtub_00","f_bathtub_01"]){
    const original=readTile("dusk_"+what);
    grid=seq(32).map(y=>seq(32).map(x=>original[31-x][y]));
    png(new URL("vertical_"+what+".png",out),grid);
}
writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
