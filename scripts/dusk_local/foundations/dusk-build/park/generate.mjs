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


const entries=[], images=new Map();
function sprite(name,draw){
    grid=blank(32,32);
    draw();
    png(new URL(name+".png",out),grid);
    images.set(name,grid);
    return name;
}
function furniture(name,draw,count=1){
    const frames=seq(count).map(i=>({sprite:sprite("park_"+name+"_"+i,()=>draw(i)),weight:1}));
    entries.push({id:"f_"+name,rotates:false,fg:count===1?frames[0].sprite:frames});
}
const wood="#855843", cedar="#ad7756", honey="#d9a16d", walnut="#4d3739",ash="#537380",edge="#99b2ac",slip="#354f5e";
furniture("sign",()=>{
    oval(16,29,8,2,"#08192288");
    tile(13,3,6,27,wood);r(14,5,1,24,cedar);r(17,7,1,22,walnut);
    tile(3,4,26,17,wood);dash(4,5,24,honey);dash(4,19,24,walnut);
    tile(6,7,20,11,"#dac08a");dash(7,8,18,bone);
    for(const y of [10,12,14]) {
        dash(9,y,y===14?6:11,walnut);dash(21,y,2,wood);
    }
    for(const x of [4,27]){r(x,11,1,2,ink);dash(x,11,1,silver);}
});
furniture("statue",()=>{
    oval(16,29,13,2,"#08192288");
    tile(5,26,22,5,slip);dash(6,27,20,edge);dash(7,28,10,ash);
    tile(8,21,16,6,ash);r(19,22,4,4,slip);dash(10,24,5,honey);
    tile(6,19,20,4,slip);dash(7,20,18,silver);
    // Carved bust, drapery and a faceted stone face looking west.
    stamp([
        "       kkkkkkk",
        "      kbbbbbsskk",
        "     kbcbbssbsssk",
        "    kbcbbsssbsvsk",
        "    kbbssvsvvsvvk",
        "    kbbsbbssvsvvk",
        "    kssvsssvvssvk",
        "   kbsvvssvsvvvk",
        "  kbcssssvvsvsvk",
        "   kbsbssvssvvk",
        "    kvssvvssvvk",
        "    kbbssvsbvvsk",
        "     kkkvssbvvsskk",
        "    kssvssbsvsssvsk",
        "  kkbsvvssbvvbsbsssk",
        " kbbsvssbbvvbsbsvvsk",
        " kbssvvbbsvbsssvvvsk",
        " ksvvvbbsvbssvvvvvvk",
        "  kkkkkkkkkkkkkkkkk",
    ],5,1);
});
const leafDark="#193e3b", leafDeep="#31564a", leaf="#557958";
function sprig(x,y,dx){
    const dir=dx<0?-1:1;
    poly(ink,x,y,x+dx*.55,y-6,x+dx,y-6,x+dx*.7,y-1);
    poly(leaf,x+dir,y-1,x+dx*.55,y-5,x+dx-dir,y-5,x+dx*.7,y-2);
    line(x+dir,y-2,x+dx-dir,y-5,pine);
    dash(x+dx-dir,y-6,2,moss);
}
function plant(i,roots=false){
    oval(16,25,9,2,"#08192277");
    if(roots){
        trail("#784840",7,26,11,24,16,25,20,23,24,26,26,26);
        trail("#b46b4e",11,24,15,23,18,25,17,27,20,28);
    }
    const a=i?1:-1;
    for(const [x,y] of [[15,10],[9+a,14],[23+a,13]]){
        line(16,24,x,y,leafDark,2);line(16,23,x,y,pine);
    }
    sprig(16,24,-10);sprig(16,24,10);
    sprig(16,19,i?-7:7);
}
furniture("datura",i=>{
    plant(i);
    for(const [x,y] of [[5+i*2,10],[17+i*2,8],[10+i,4]]){
        stamp([
            "kwkkwkkwk",
            "kwwwwwwwk",
            " kbwwwwk",
            " kbwwbk",
            "  kbbbk",
            "   kbk",
            "    m",
        ],x,y,{b:"#afc29f"});
    }
},2);
furniture("dahlia",i=>{
    plant(i);
    for(const [x,y] of [[5+i*2,10],[18+i,9-i],[10+i,3+i]]){
        stamp([
            "  kk kkk ",
            " kbbkbssk",
            "kbsbbsbsk",
            "kbspsspsk",
            " ksppgpsk",
            "kbpsspspk",
            "kspssbpsk",
            " ksspssk",
            "  kk kk",
        ],x,y,{b:"#ee9da7",s:"#b4567e",p:"#723c61"});
    }
},2);
furniture("mutpoppy",i=>{
    plant(i,true);
    const shift=i?-1:1;
    stamp([
        "  kk   kkk",
        " kxxkkkxxxk",
        "kagxxxxxrxxk",
        "kaxxrxkrxxrk",
        " kxxkkkkrxk",
        " krrkgkkrxk",
        " kxxrkkrrrk",
        " kaxxxrxxrk",
        "  krrrxrrk",
        "   kk kkk",
    ],10+shift,3,{r:"#b43e44",x:"#f46256"});
    stamp(["  kkk"," kxaxk","kxrkrxk","krrgrxk"," krrrk","  kkk"],5+shift,11,{r:"#b43e44"});
    stamp([" kk","kxrk","kprk"," kpk","  h"],21-shift,10);
},2);
furniture("bluebell",i=>{
    plant(i);
    for(const [x,y] of [[6+2*i,9],[12+i,6],[18+i,8],[20+i,13],[8+i,14]]){
        trail(pine,x+3,y+2,x+3,y-1,x+5,y-2,x+7,y);
        stamp(["  kk"," kbbk"," ktsk","kbtssk","ktstsk"," k k k"],x,y,{b:"#91b9de",t:"#7379c5",s:"#49468d"});
    }
},2);
function bench(mask){
    const S=mask&1, E=mask&2, W=mask&4, N=mask&8;
    const H=E||W||!mask, V=N||S, bends=!!E!==!!W&&!!N!==!!S;
    const left=W?0:V?7:2, right=E?31:V?24:29, top=N?0:H?7:2, bottom=S?31:H?24:29;
    const shades=[ink,walnut,honey,cedar,wood,walnut,cedar,wood,wood,walnut,cedar,wood,wood,walnut,cedar,wood,walnut,ink];
    function plank(u,v,x,y){
        let c=shades[u-7];
        if(v>1&&v<30&&(u===11||u===15||u===19)&&((v+u)%15)<4)c=cedar;
        r(x,y,1,1,c);
    }
    for(let y=0;y<32;y++)for(let x=0;x<32;x++){
        let vertical=V&&y>=top&&y<=bottom&&x>=7&&x<=24;
        let horizontal=H&&x>=left&&x<=right&&y>=7&&y<=24;
        if(!vertical&&!horizontal)continue;
        if(bends&&vertical&&horizontal){
            const u=W?31-x:x,v=N?31-y:y;
            if(u===v){r(x,y,1,1,walnut);continue;}
            horizontal=u>v;
        }else if(V&&N&&S)horizontal=!vertical;
        if(horizontal)plank(y,x,x,y);
        else plank(x,y,x,y);
    }
    // Capped ends, powder-coated metal cross straps and rivets.
    function strap(vertical,k,cap){
        for(let u=7;u<=24;u++){
            for(let i=-1;i<=1;i++){
                const x=vertical?u:k+i,y=vertical?k+i:u;
                const c=u===7||u===24||i!==0?ink:u===10||u===21?silver:cap?ash:slip;
                r(x,y,1,1,c);
            }
        }
    }
    if(H&&!V){if(!W)strap(false,3,true);if(!E)strap(false,28,true);}
    if(V&&!H){if(!N)strap(true,3,true);if(!S)strap(true,28,true);}
    if(E)strap(false,27,false);
    if(S)strap(true,27,false);
}
const frames=seq(16).map(i=>sprite("park_bench_"+String(i).padStart(2,"0"),()=>bench(i)));
const ids={center:[15],corner:[3,10,12,5],t_connection:[7,11,14,13],edge:[9,6],end_piece:[1,2,8,4],unconnected:[0]};
entries.push({id:"f_bench",rotates:false,fg:frames[0],multitile:true,
    additional_tiles:Object.entries(ids).map(([id,bits])=>({id,fg:bits.length===1?frames[bits[0]]:bits.map(i=>frames[i])}))
});
writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n");

import {readFileSync} from "node:fs";
import {inflateSync} from "node:zlib";
function dusk(name){
    const sheet=readFileSync(new URL("../../dusk-state-study/source/pngs_dusk_32x32_32x32/dusk_"+name+".png",import.meta.url));
    if(sheet.toString("ascii",37,41)!=="IDAT")throw Error("expected unfiltered PNG");
    const raw=inflateSync(sheet.subarray(41,41+sheet.readUInt32BE(33)));
    return seq(32).map(y=>seq(32).map(x=>{
        const k=1+129*y+4*x;
        return raw[k+3]?"#"+raw.subarray(k,k+3).toString("hex"):null;
    }));
}
const grass=dusk("t_grass_00"),shrub=dusk("t_shrub_00"),fence=dusk("t_fence_09");
const draw=(sprite,x,y)=>sprite.forEach((row,j)=>row.forEach((px,i)=>{if(px)r(x+i,y+j,1,1,px)}));
const sample=blank(32*10,32*6,ink);
grid=sample;
for(let y=0;y<6;y++)for(let x=0;x<10;x++)draw(grass,x*32,y*32);
for(const [x,name] of [...images.keys()].slice(0,10).entries()){
    if(!x)draw(fence,0,0);
    if(x>1&&x<6||x>7)draw(shrub,x*32,0);
    draw(images.get(name),x*32,0);
}
const arrangement=[[3,6,6,4,-1,0,-1,3,6,5],[9,-1,-1,0,-1,1,-1,9,-1,9],[9,-1,-1,-1,-1,9,-1,10,6,12],[10,6,6,4,-1,8,-1,-1,-1,-1]];
for(let y=0;y<4;y++)for(let x=0;x<10;x++){
    const id=arrangement[y][x];
    if(id!==-1)draw(images.get(frames[id]),x*32,(y+2)*32);
}
png(new URL("./sample.png",import.meta.url),sample,4);
console.log(entries.length,"entries",images.size,"sprites");
