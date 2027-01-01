// Common changes of state for Dusk's first playable street.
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

const tiles=[];
function save(name){
    png(new URL(name+".png",out),grid);
    return name;
}
function add(ids,build,bg) {
    const ks=ids.split(" ");
    const id=ks.length===1 ? ids : ks;
    grid=blank(32,32);
    build();
    const fg=save("site_"+ks[0]);
    tiles.push({id,fg,rotates:false,bg});
}
const deck="dusk_t_floor_02", cement="dusk_t_concrete_01", asphalt="dusk_t_pavement_04";
const brown="#965e48",oak="#714a40",warm="#da9563",walnut="#372c34",char="#233e4e";
function door(c,b,hi){
    panel(1,1,30,31,b,hi,ink);
    panel(4,3,24,28,c,hi,b);
    tile(20,16,7,5,ink);dash(21,17,4,gold);dash(21,18,3,amber)
}
function threshold(c,b,hi,open){
    for(let x of [2,26]){
        r(x,0,4,32,ink);r(x,2,3,28,b);r(x,2,1,23,hi);
        dash(x,1,4,c);dash(x,30,3,c);
    }
    r(6,28,20,3,b);dash(6,28,20,hi);
    if(open){tile(2,1,27,6,c);dash(4,2,21,hi);dash(22,6,3,amber);dash(20,7,4,gold)}
}
add("t_door_frame",()=>threshold(oak,walnut,warm,false),deck);
add("t_door_glass_o t_door_glass_green_o t_door_glass_red_o",()=>threshold(slate,deep,blue,true),"dusk_t_linoleum_white_01");
add("t_door_metal_o",()=>threshold(slate,deep,silver,true),cement);
add("t_door_metal_c",()=>{door(slate,char,silver);for(let y=6;y<11;y+=2)dash(7,y,15,deep);dash(7,26,14,teal);r(8,13,1,4,silver)},cement);
add("t_door_b",()=>{threshold(oak,walnut,warm,false);poly(ink,4,0,28,0,28,14,23,12,21,17,16,8,10,14,4,12);poly(brown,5,2,27,2,27,12,22,10,21,14,16,6,10,11,5,10);dash(6,2,20,warm);r(7,4,3,5,oak);dash(7,4,12,walnut);tile(5,14,5,11,oak);tile(24,15,4,13,brown)},deck);
function board() {
    for (let i=0;i<3;i++) {
        let y=6+i*9;
        let dy=i%2?2:-3;
        line(2,y,25,y+dy,ink,6);
        line(3,y+1,26,y+dy+1,i===1?oak:brown,4);
        line(3,y+1,28,y+dy+1,warm);
        pip(4,y+2,silver);pip(24,y+dy+2,silver);
    }
}
add("t_window_boarded t_door_boarded",()=>{panel(2,2,28,29,deep,slate,ink);board()},deck);
add("t_window_frame t_window_frame_domestic",()=>{threshold(oak,walnut,warm,false);panel(1,24,30,6,oak,warm,walnut);dash(5,4,23,brown)},deck);
add("t_window_empty t_window_empty_domestic",()=>{
    threshold(slate,deep,silver,false);
    panel(1,25,30,5,slate,silver,deep);
    for(let [x,h] of [[5,9],[8,3],[17,2],[22,4],[24,8]]){poly(teal,x,25,x+2,25-h,x+4,25);line(x,24,x+2,25-h,cold)}
},deck);
add("t_console",()=>{
    panel(3,2,26,27,slate,silver,deep);tile(5,4,21,14,"#0f3337");
    for(let j=0;j<3;j++)dash(7,7+3*j,12-j*3,moss);r(7,15,3,1,blue);tile(6,21,17,5,deep);
    for(let x=7;x<=18;x+=3)dash(x,22,2,silver);pip(24,22,lichen)
},cement);
tiles.push({ id: "f_hub_relay", fg: "site_t_console", rotates: false });
add("t_manhole",()=>{oval(16,16,15,15,ink);oval(16,15,14,14,slate);oval(16,16,11,11,deep);oval(16,17,10,10,ink);for(let y=10;y<21;y+=4)dash(17,y,7,silver);r(17,8,1,14,slate)},asphalt);
add("t_metal_floor t_metal_floor_olight",()=>{
    r(0,0,32,32,char);r(1,1,31,31,"#3e5969");dash(2,1,29,"#567382");for(let x of [3,28])for(let y of [4,29])pip(x,y,slate);
    for(let y=4;y<30;y+=6)for(let x=(y%4?5:9);x<27;x+=8)line(x,y,x+2,y+2,"#516b75")
});
add("t_thconc_floor_olight",()=>{panel(3,10,26,12,deep,silver,ink);r(7,13,18,5,bone);dash(7,16,18,blue)},cement);
for (let wood of [true,false])for(let up of [true,false]){
    add((wood?"t_wood_stairs_":"t_stairs_")+(up?"up":"down"),()=>{
        tile(1,1,30,30,ink);
        for(let i=0;i<6;i++){
            const y=up?3+i*4:23-i*4;
            const v=up?i:5-i;
            const width=14+2*v;
            const c=(wood?["#443638","#5b433c","#765344","#966449","#b77a54","#cb9060"]:["#193545","#244251","#355568","#456878","#5c7b88","#77939a"])[i];
            r(16-width/2,y,width,3,c);dash(16-width/2,y,width,wood?"#b6805c":"#7fa1a3");
            for(let x of [2,28])r(x,y,2,3,wood?oak:slate);
        }
        const glyph=up?["    kkk    ","   kkgkk   ","  kkgggkk  "," kkgggggkk ","kkgggggggkk","kwwwgggwwwk","kkkkgggkkkk","   kgggk   ","   kgggk   ","   kwwwk   ","   kkkkk   "]:["   kkkkk   ","   kuukk   ","   kuukk   ","   kuukk   ","kkkkuukkkkk","ktttuuutttk"," kkuuucukk ","  kkucckk  ","   kkckk   ","    kkk    "];
        stamp(glyph,10,10);
    },wood?deck:cement)
}
for(let dir of ["up","down","up_down"]){
    add("t_ladder_"+dir,()=>{
        for(let x of [7,21]){tile(x,2,4,28,slate);r(x+1,3,1,25,silver)}
        for(let y=4;y<29;y+=5){tile(9,y,14,4,slate);dash(10,y+1,12,silver)}
        if(dir!=="down")stamp(["  g  "," ggg ","ggggg"],14,1);
        if(dir!=="up")stamp(["uuuuu"," uuu ","  u  "],14,28);
    },cement)
}
add("t_fencegate_c t_chaingate_c t_chaingate_l",()=>{panel(0,4,32,24,"#213949",teal,deep);line(3,7,26,23,slate,2);line(26,7,3,23,slate,2);tile(21,13,7,6,deep);dash(22,14,5,gold)}, "dusk_t_grass_02");
add("t_fencegate_o t_chaingate_o",()=>{for(let x of [0,26])panel(x,3,6,25,slate,silver,deep);dash(4,10,4,gold)},"dusk_t_grass_02");
for(let mode of ["young","dead","cut"]) {
    add(mode==="young"?"t_tree_young":mode==="dead"?"t_tree_dead t_tree_deadpine":"t_tree_transparent t_tree_pine_transparent",()=>{
        oval(15,27,12,3,"#051a2377");
        line(14,26,15,8,ink,4);line(15,27,16,9,"#795947",2);r(15,16,1,11,"#a77955");
        for(const [x,y] of [[6,7],[26,5],[8,17],[21,12]]){
            line(15,Math.min(y+7,23),x,y,ink,2);line(16,Math.min(y+7,23),x,y,"#6b5147");
            if(mode!=="dead"){
                oval(x,y+1,5,4,"#102e31");oval(x,y,4,4,"#295849");dash(x-3,y-2,5,"#769361");
                r(x-1,y-3,2,1,moss);
            }
        }
        if(mode==="young"){oval(15,6,7,5,"#30584d");oval(14,5,6,4,pine);dash(11,2,6,moss)}
    },"dusk_t_grass_00")
}
for (let m of ["bed","bathtub","sofa"])add("f_"+m,()=>{
    if(m==="bed"){panel(1,0,30,32,"#548184",teal,"#385369");panel(1,0,30,7,oak,warm,walnut);dash(3,11,26,bone);r(3,12,26,3,silver);panel(1,26,30,6,oak,warm,walnut)}
    if(m==="bathtub"){panel(1,1,30,30,silver,cold,slate);panel(5,5,22,19,"#538295",slate,silver);r(3,13,10,3,deep);dash(4,13,9,silver);pip(6,9,red);pip(6,19,blue);oval(17,15,2,2,deep)}
    if(m==="sofa"){panel(0,2,32,28,"#537b77","#8eada1","#284d53");panel(0,2,32,12,"#537b77","#8eada1","#284d53");for(let x of [0,25])panel(x,9,7,18,"#537b77","#8eada1","#284d53")}
});
writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
