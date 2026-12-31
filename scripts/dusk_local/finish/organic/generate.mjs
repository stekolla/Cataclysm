// Dusk, 32px. Run from the checkout root.
import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
import { deflateSync, inflateSync, crc32 } from "node:zlib";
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
const stem='organic';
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
// Workshop and camp kit. The overlay intentionally sits across the glove.
const holdBox=(c,h=teal,accent=gold)=>()=>{panel(19,11,10,9,c,h,deep);dash(22,14,5,accent)};
const stickPose=(c,h,cap=steel)=>()=>{strut(16,19,24,11,c,h);line(26,13,29,10,cap,2)};
function loop(x,y,w,h,c=steel,hc=cold){
  oval(x,y,w,h,ink);oval(x,y,w-1,h-1,c);dash(x-w+3,y-h+1,Math.max(1,w-1),hc);oval(x,y,w-3,h-3,deep);
}

const steel2="#476375", gun="#254258",coal="#142b35", brass="#cd8550", ash="#9a9d94",tan="#dcad73",ceramic="#ddded1",sage="#7f9972",grape="#754459";
function lid(x,y,w,c){tile(x,y,w,5,c);dash(x+1,y+1,w-2,silver)}
function hatch(x,y,w,h,c=deep){for(let dx=x;dx<x+w;dx+=3)r(dx,y,1,h,c)}
function tab(x,y,w,c,glint=silver){tile(x,y,w,4,c);dash(x+1,y+1,w-2,glint)}
function striped(x,y,w,h,c=deep){for(let j=0;j<h;j+=3)dash(x,y+j,w,c)}
function eyelet(x,y,c=amber){r(x,y,3,3,ink);r(x+1,y+1,1,1,c)}
function cap(x,y,w,h,c,shine=silver){tile(x,y,w,h,c);dash(x+1,y+1,w-2,shine)}
function beam(x,y,w,h,base=steel2){panel(x,y,w,h,base,silver,deep);eyelet(x+2,y+2);eyelet(x+w-5,y+2)}
function tubing(x,y,w,h,face,hi,lo){panel(x,y,w,h,face,hi,lo);r(x+2,y+2,2,h-5,hi);tab(x-1,y-1,w+2,lo,hi);tab(x-1,y+h-3,w+2,lo,face)}
function triangle(x,y,c){poly(ink,x,y+8,x+5,y-1,x+10,y+8);poly(c,x+1,y+7,x+5,y+1,x+9,y+7);r(x+5,y+3,1,2,ink);r(x+5,y+6,1,1,ink)}
function metalDisk(x,y,n){rim(x,y,n,n,steel,cold);rim(x,y,n-3,n-3,iron,teal)}
function mount(x,y,w,h,c=iron){panel(x,y,w,h,c,steel,deep);dash(x+2,y+h-3,w-4,ink)}

const db=JSON.parse(readFileSync(new URL("../index.json",import.meta.url)))
const original=new Map(Object.entries(db).map(([k,[path,e]])=>[k,{dir:new URL("../"+path+"/",import.meta.url),fg:e.fg}]))
const art=new Map()
const rows=readFileSync(new URL("../prior.csv",import.meta.url),"utf8").trim().split(/\r?\n/).slice(1).map(s=>s.split(","))
function stock(id){
    if(art.has(id))return art.get(id).map(row=>row.slice());
    const info=original.get(id);
    if(!info)throw Error("No original Dusk art for "+id);
    const {dir,fg}=info;
    const img=readFileSync(new URL(fg+".png",dir));
    if(img.readUInt32BE(16)!==32||img.readUInt32BE(20)!==32||img[25]!==6)throw Error("Unexpected size or format "+fg);
    const src=inflateSync(img.subarray(41,41+img.readUInt32BE(33)));
    const frame=blank(32,32);
    for(let y=0;y<32;y++){
        if(src[129*y]!==0)throw Error("Expected unfiltered Dusk pixels "+fg);
        for(let x=0;x<32;x++){
            const p=129*y+1+x*4,a=src[p+3];
            if(a)frame[y][x]="#"+src.toString("hex",p,p+(a===255?3:4))
        }
    }
    art.set(id,frame);
    return frame.map(row=>row.slice())
}

function terrain(ids, draw, background) {
    const keys = asList(ids);
    if (keys.some(id => supplied.has(id))) throw Error("Overwrites original tile " + ids);
    add(keys, draw, background ? {bg:background} : {});
}
function flecks(seed, palette, count, margin=1) {
    let value = seed;
    for (let index = 0; index < count; index++) {
        value = (Math.imul(value, 1664525) + 1013904223) >>> 0;
        const x = margin + (value >>> 10) % (32 - 2 * margin);
        const y = margin + (value >>> 20) % (32 - 2 * margin);
        dash(x, y, index % 4 === 0 ? 3 : 1, palette[index % palette.length]);
    }
}
function bedding(base, veins, tint) {
    r(0, 0, 32, 32, base);
    for (const [x,y,flip] of [[3,6,1],[17,2,1],[21,16,-1],[4,27,-1],[14,22,1]]) {
        trail(veins, x,y, x+4,y+flip*2, x+7,y+flip*2, x+12,y+flip*4);
        dash(x+3,y+flip*2+1,5,tint);
    }
    flecks(172,[veins,tint,base],51);
}
function bark(raised, texture, breaks=0) {
    const c=["#4e3630","#71453a","#936345","#ac8058"];
    bedding(raised ? "#382a2b" : c[0], "#3f2c29", "#624438");
    for (const [index,x] of [0,5,12,19,26].entries()) {
        const high=raised ? c[2] : c[1];
        for (let y=0; y<32; y++) {
            const step=Math.floor(y/7);
            const edge=x+((index*3+step)%3)-1;
            if (breaks>0 && ((y>16+index*2) || (breaks===2 && y<9+index))) continue;
            const cut=texture==="smooth" ? 1 : 0;
            r(edge,y,texture==="root" ? 5 : 4,1,high);
            r(edge+1,y,1+cut,1,raised ? c[3] : c[2]);
            r(edge+3,y,1,1,c[0]);
        }
    }
    if (raised && !breaks) {
        dash(0,27,32,"#281f25");
        dash(0,28,32,"#241c23");
    }
}
terrain("t_barkfloor",()=>bark(false,"rough"));
terrain("t_triffid_bark_wall",()=>bark(true,"rough"));
terrain("t_triffid_wood_wall",()=>bark(true,"smooth"));
terrain("t_bark_wall_chipped",()=>bark(true,"rough",1));
terrain("t_bark_wall_broken",()=>bark(true,"rough",2));
terrain("t_root_floor",()=>{
    bedding("#4a3632","#362c2c","#61493c");
    for (let i=0;i<4;i++) {
        bevel(-5+i*10,0,7+i*9,32,6,"#72503c","#906745","#2c2525");
        trail("#916b48",4+i*8,14,7+i*8,17,10+i*8,17);
    }
});
terrain("t_root_wall",()=>bark(true,"root"));
for (const [id,closed] of [["t_bramble_door_c",true],["t_bramble_door_o",false]]) {
    terrain(id,()=>{
        for (const x of [0,26]) {
            r(x,0,6,32,"#2b2325");
            trail("#86563c",x+1,31,x+3,20,x+2,11,x+4,0);
            trail("#a7774d",x+2,28,x+3,16,x+3,9);
        }
        if (closed) for (const [i,y] of [5,12,19,25].entries()) {
            bevel(4,y,27,y+(i%2 ? -4:2),5,"#795540","#ad7d4e","#342625");
            trail("#976546",11+i*2,y,14+i*2,y-5,15+i*2,y-6);
        }
        else {
            bevel(4,26,9,13,4,"#795540","#ad7d4e");
            bevel(27,28,23,16,4,"#795540","#ad7d4e");
        }
    },"land_dirt_0");
}
for (const [id,down] of [["t_triffid_slope_down",true],["t_triffid_slope_up",false]]) {
    terrain(id,()=>{
        bedding("#4e3b37","#382c2b","#684c38");
        for (let y=1;y<30;y+=5) {
            const x=down ? Math.floor(y/5) : 6-Math.floor(y/5);
            r(6+x,y,20-2*x,3,"#382b29");
            dash(6+x,y+1,20-2*x,down?"#72513c":"#996b48");
            r(4,y,2,4,oak);
            r(26,y,2,4,oak);
        }
    });
}

function paper(base, seam, edge, wall, capped=false) {
    bedding(base,seam,edge);
    for (let y=-3;y<32;y+=7) {
        const shift=(y%3)*3;
        trail(seam,0,y+2,8,y+1,14,y+3,23,y+2,32,y+4);
        trail(edge,0,y+3,8,y+2,14,y+4,23,y+3,32,y+5);
        dash(4+shift,y+2,3,edge);
    }
    if (wall) {
        r(0,25,32,7,seam);
        dash(0,26,32,edge);
        dash(0,31,32,ash);
    }
    if (capped) for (const [x,y] of [[6,9],[18,8],[12,21],[24,22]]) {
        poly(seam,x-4,y,x-2,y-3,x+3,y-3,x+5,y,x+3,y+4,x-3,y+4);
        oval(x,y,3,2,edge);
        dash(x-1,y-2,3,bone);
    }
}
terrain("t_floor_paper t_floor_paper_noroof t_roof_paper",()=>paper("#929085","#6a6b65","#aaa698",false));
terrain("t_floor_paper_hard t_roof_paper_hard",()=>paper("#7e817c","#555d60","#969b92",false));
terrain("t_floor_brood_wasp",()=>paper("#a19b8a","#646057","#b6ab96",false,true));
terrain("t_paper t_paper_brood",()=>paper("#a29c8b","#747067","#c4baa1",true));
terrain("t_paper_hard",()=>paper("#7e817c","#505b5d","#aaab99",true));
terrain("t_wax",()=>{
    bedding("#987444","#765838","#ac8952");
    for (let row=0;row<5;row++) for(let col=-1;col<4;col++) {
        const x=col*9+(row%2)*4,y=row*7+2;
        trail("#684b35",x-4,y,x-2,y-3,x+2,y-3,x+5,y,x+2,y+3,x-2,y+3,x-4,y);
        dash(x-1,y-2,4,"#c5a565");
    }
    r(0,27,32,5,"#695137");
});

const resinBase="#485558";
function resin(wall=false) {
    bedding(wall?"#505959":resinBase,"#333f43","#697672");
    for (const x of [1,8,16,22,27]) {
        trail("#82908a",x,3,x+1,9,x,11,x+3,15,x+3,23);
        if (wall) trail("#384446",x+3,5,x+4,10,x+3,16,x+4,24);
    }
    if (wall) {
        r(0,24,32,8,"#354043");
        dash(0,24,32,"#72807d");
        dash(0,30,32,deep);
    }
}
terrain("t_floor_resin t_platform_resin t_resin_roof",()=>resin());
terrain("t_wall_resin",()=>resin(true));
terrain("t_wall_resin_cage",()=>{
    r(0,2,32,5,deep);
    r(0,26,32,5,deep);
    dash(0,3,32,"#89978c");
    dash(0,27,32,"#89978c");
    for (const x of [2,10,18,26]) bevel(x,1,x+1,30,5,"#596365","#a5aea0");
},"land_dirt_0");
for (const [id,style] of [["t_resin_hole","pit"],["t_resin_hole_c","closed"],["t_resin_hole_o","open"]]) {
    terrain(id,()=>{
        resin();
        const y=style==="pit" ? 17 : 15;
        rim(16,y,13,style==="pit" ? 9 : 12,"#65726c","#a5aea0");
        oval(16,y,10,style==="pit" ? 6 : 9,deep);
        if (style==="closed") {
            oval(16,y,9,8,"#798780");
            trail("#354245",11,9,16,15,16,21);
            trail("#354245",21,9,16,15);
        } else {
            oval(16,y+2,8,style==="pit" ? 4 : 6,ink);
            dash(12,y-2,7,"#35474d");
        }
    });
}

function mold(raised) {
    bedding(raised?"#4d595c":"#435557","#303f44","#607274");
    for (const [x,y,sz] of [[4,4,4],[15,2,3],[26,4,5],[12,14,6],[20,18,4],[4,25,4],[28,26,5],[13,29,3]]) {
        oval(x,y+2,sz,sz-1,"#778787");
        oval(x-1,y,sz-2,sz-2,"#9daaa1");
        dash(x-1,y-1,2,"#bfc6b3");
        trail("#96a39d",x,y+2,x+4,y+4,x+7,y+3,x+10,y+6);
    }
    flecks(696, ["#a1afa6","#758684","#546969"], 34);
}
terrain("t_fungus t_fungus_floor_in t_fungus_floor_out t_fungus_floor_sup",()=>mold(false));
terrain("t_fungus_wall t_fungus_wall_transformed",()=>{
    mold(true);
    for (const x of [7,12,24,29]) bevel(x,12,x-1,25,4,"#758382","#9ea9a1");
    r(0,26,32,6,"#36474c");
    dash(0,26,32,"#788885");
});
function fungalPlant(plant, marloss=false) {
    const large=plant==="tree";
    const shrub=plant==="shrub";
    const base=marloss?"#68465f":"#455c60";
    const center=marloss?"#aa7085":"#8caaa5";
    const light=marloss?"#eab0a8":"#bfd0bf";
    const trunk=marloss?"#a47072":"#899a86";
    if (!shrub) {
        bevel(13,28,15,10,large?9:6,trunk,light);
        bevel(15,25,7,28,4,base,center);
        bevel(15,25,24,28,4,base,center);
        bevel(16,16,23,11,4,trunk,light);
    }
    const start=large?9:shrub?17:13;
    for (const [dx,dy,sz] of [[-7,1,6],[5,1,6],[0,-4,7],[-2,4,7],[8,5,4],[-8,5,4]]) {
        rim(15+dx,start+dy,sz,Math.max(3,sz-2),base);
        oval(14+dx,start+dy-1,sz-2,Math.max(1,sz-4),center);
        dash(13+dx,start+dy-2,2,light);
    }
    for (const [x,y] of [[10,11],[17,6],[23,12],[12,17],[18,14]]) {
        r(x,y+(start-10),2,1,marloss?"#f3b87e":"#667e77");
        if (marloss) r(x,y+(start-10)+1,1,1,red);
    }
}
terrain("t_fungus_mound",()=>fungalPlant("shrub"),"land_dirt_0");
terrain("t_shrub_fungal",()=>fungalPlant("shrub"),"dusk_t_grass_00");
terrain("t_tree_fungal",()=>fungalPlant("tree"),"dusk_t_grass_00");
terrain("t_tree_fungal_young",()=>fungalPlant("sapling"),"dusk_t_grass_00");
terrain("t_marloss",()=>fungalPlant("shrub",true),"dusk_t_grass_00");
terrain("t_marloss_tree",()=>fungalPlant("tree",true),"dusk_t_grass_00");

function crown(kind) {
    const branch=kind==="dead" ? "#977955" : "#71583e";
    const tip=kind==="dead" ? "#bd9a69" : "#aa8760";
    for (const [x,y] of [[8,7],[3,17],[5,27],[22,4],[29,13],[23,28],[14,3]]) {
        bevel(15,16,x,y,5,branch,tip);
        trail(tip,x,y,Math.floor((x+15)*.5),Math.floor((y+16)*.5),Math.round((x+16)*.5)+3,Math.round((y+16)*.5)-4);
    }
    if (kind==="dead") return;
    const green=kind==="pine"?["#274644","#426558","#63836a"]:["#405342","#63805c","#879769"];
    for (const [x,y,n] of [[8,7,6],[20,6,7],[24,15,6],[15,19,7],[7,22,5],[22,24,5],[13,12,8]]) {
        if (kind==="pine") {
            poly(green[0],x,y-n,x+n,y+n-1,x,y+n+1,x-n,y+n-1);
            trail(green[2],x,y-n+2,x-3,y+1,x-4,y+4);
            trail(green[1],x+1,y-n+3,x+5,y+2,x+2,y+4);
        } else {
            oval(x,y,n,n-2,green[0]);
            oval(x-1,y-1,n-2,n-3,green[1]);
            dash(x-3,y-3,4,green[2]);
            dash(x-3,y-1,3,green[2]);
        }
    }
}
terrain("t_treetop",()=>crown("leaf"));
terrain("t_treetop_evergreen",()=>crown("pine"));
terrain("t_treetop_dead",()=>crown("dead"));
terrain("t_triffid_leaves",()=>crown("leaf"),"dusk_t_grass_00");

terrain("t_paddy",()=>{
    bedding("#5c5542","#404844","#76674c");
    for (let x=-5;x<32;x+=9) {
        trail("#444a42",x,29,x+11,7,x+14,0);
        trail("#667671",x+1,28,x+4,22,x+3,20,x+7,15,x+11,8);
        dash(x+4,23,3,"#8c8770");
    }
});
terrain("t_slime",()=>{
    bedding("#495746","#364a40","#6c7747");
    for(const [x,y] of [[5,8],[18,5],[25,13],[11,22],[24,25]]) {
        oval(x,y,6,3,"#657846");
        oval(x+1,y+1,3,1,"#425a42");
        dash(x-4,y-1,4,"#8a9852");
        r(x+1,y,2,1,"#96a263");
    }
});

function rock(base,shade,edge,smooth=false) {
    r(0,0,32,32,base);
    if (smooth) {
        for (let y=-4;y<32;y+=9) {
            trail(shade,0,y,12,y+3,26,y+3,32,y+2);
            dash(5,y+2,16,edge);
        }
    } else {
        poly(shade,0,14,7,11,13,15,16,26,7,32,0,29);
        poly(shade,17,0,32,0,32,11,25,14,20,9);
        trail(edge,0,9,6,6,13,7,16,3,16,0);
        trail(edge,9,28,16,23,23,25,30,22);
        trail(edge,15,13,22,17,28,16,32,19);
    }
    flecks(83,[base,shade,edge,base],38);
    r(0,28,32,4,shade);
    dash(0,28,32,edge);
}
for (const [name,base,shade,edge] of [
    ["blue","#405663","#2c3c4d","#5d7680"],
    ["green","#4b5d50","#35483d","#6a7c5e"],
    ["red","#684b47","#493839","#895e4c"]
]) terrain("t_rock_"+name,()=>rock(base,shade,edge));
terrain("t_rock_smooth",()=>rock("#626e6e","#454f54","#778582",true));
terrain("t_rock_wall_half",()=>{
    for(const [x,y,w] of [[0,13,10],[10,13,12],[22,13,10],[4,19,10],[14,19,13]]) {
        panel(x,y,w,6,"#747a70","#9b9b87","#485352");
        dash(x+1,y+2,4,"#b3ac93");
    }
},"land_rock_floor_0");

const ores = {
    banded_iron:["#a65d4a","#df996b","banded"],
    bronzium:["#8c9367","#d6bc80","nodules"],
    chalcopyrite:["#795a71","#cda85f","crystals"],
    copper:["#6d8b73","#d48b64","vein"],
    coppin:["#8f7d58","#d0c182","vein"],
    electrumite:["#7a8d92","#d5c597","crystals"],
    galena:["#738288","#b4c2be","crystals"],
    galenau:["#778975","#d3c1a6","crystals"],
    gold:["#9c754b","#e6bd6c","nodules"],
    iron:["#725248","#a77964","nodules"],
    lead:["#535567","#818a98","nodules"],
    silver:["#758d91","#d0ddd2","vein"],
    tetrahedrite:["#687181","#aaa8bd","crystals"],
    tin:["#656e7c","#9aa49e","vein"]
};
for(const [name,[low,high,pattern]] of Object.entries(ores)) {
    terrain("t_rock_ore_"+name,()=>{
        rock("#4a565b","#374349","#5a6769");
        if (pattern==="banded") {
            for (const y of [3,10,17]) {
                trail(low,0,y+9,8,y+6,14,y+3,22,y+4,32,y);
                trail(high,1,y+10,8,y+7,14,y+4,22,y+5,31,y+1);
            }
        } else if (pattern==="nodules") {
            for(const [x,y,w] of [[5,11,3],[13,6,4],[23,12,4],[11,19,4],[20,22,2],[27,20,2]]) {
                oval(x,y,w,w-1,low);
                dash(x-1,y-1,w,high);
            }
        } else if (pattern==="crystals") {
            for(const [x,y,w] of [[5,11,3],[13,6,4],[23,12,4],[11,19,4],[23,22,3]]) {
                poly(low,x-w,y,x,y-w,x+w,y,x,y+w);
                trail(high,x-w+1,y,x,y-w+1,x+1,y+1);
            }
        } else {
            bevel(1,23,11,19,4,low,high);
            bevel(11,19,19,8,5,low,high);
            bevel(19,8,29,5,4,low,high);
            trail(low,11,18,17,18,21,16,27,17);
            trail(high,19,17,22,16,25,17);
        }
    });
}

terrain("t_dimensional_portal",()=>{
    r(0,0,32,32,"#211c28");
    for (let radius=15;radius>1;radius-=2) {
        const tier=(15-radius)/2;
        oval(16,15,radius,Math.round(radius*.9),["#211c28","#331e2d","#472434","#61303d","#793b45","#944a49","#ae5c54"][tier]);
    }
    trail("#b47260",7,14,10,11,19,11,23,13,19,18,10,18);
    trail("#ca8a6c",11,15,18,15,21,14);
    flecks(978,["#6b3446","#60303c","#9a554f"],19,6);
});
terrain("t_nether_glass_floor",()=>{
    bedding("#2d3447","#343b50","#474357");
    trail("#5a5269",0,23,6,18,13,18,18,14,25,14,32,9);
    trail("#464a65",16,31,21,23,28,22,31,18);
});
terrain("t_nether_glass_wall",()=>{
    r(0,0,32,32,"#222632");
    r(3,2,27,21,"#161d29");
    trail("#4b5469",0,26,2,23,2,2,30,2);
    dash(3,26,29,"#45445c");
    dash(4,27,28,"#2f3444");
});

finish(11);
