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
    night:["#344354","#819ba3","#192938"], smoke:["#71858b","#bbc9c2","#374c5c"],
    linen:["#c5d6cb",bone,"#79939a"], sea:["#47838e","#87cabc","#264756"],
    grape:["#8c5e7f","#dd97a0","#4f364f"], sun:["#d98742",gold,"#874b3a"],
    red:["#bd5041","#fb8a63","#712e3e"], pine:["#42624d","#9eb575","#283c37"],
    plum:["#754158","#d48280","#412c43"], stone:["#777477","#bbb29d","#444552"]
};
const tiles=[], images=[], compiled=new Map();
const stem='apparel';
const asList=keys=>Array.isArray(keys)?keys:keys.trim().split(/ +/);
function add(names,draw,spec={}){
    const ids=asList(names).filter(id=>!existing.has(id));
    if(!ids.length)return;
    for (const id of ids) {
        if(used.has(id))throw Error("Repeated art "+id);
        used.add(id);
    }
    grid=blank(32,32);ox=0;oy=0;
    draw();
    if(decoration) decoration(ids[0].startsWith('overlay_worn_'));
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
    png(new URL("../sample.png",out),proof,2);
    console.log(stem,images.length,"unique sprites with",tiles.flatMap(e=>e.id).length,"keys");
}
const contact=()=>oval(16,25,10,2,"#08192272");
const tinted=(pal)=>({H:pal[1],M:pal[0],S:pal[2],I:ink,A:gold});
function ground(names,draw){add(names,()=>{contact();draw()})}

const worn=(ids,draw)=>add(asList(ids).map(i=>"overlay_worn_"+i),draw);
const existing = new Set("blanket down_blanket afs_quilt_patchwork crocs heels leathersandals glasses_bifocal glasses_reading sleeping_bag_roll briefcase plastic_shopping_bag suitcase_l suitcase_m touring_suit towel electric_blanket electric_blanket_on".split(" "));
const used = new Set();
let decoration=null;
const run=(callback)=>{callback();decoration=null;};
const both=(ids,groundLayer,wornLayer)=>{ground(ids,groundLayer);worn(ids,wornLayer);};
const box=(x,y,w,h,color)=>panel(x,y,w,h,...inks[color]);
const patch=(x,y,shape,color)=>stamp(shape.split("/"),x,y,tinted(inks[color]));
const bead=(x,y,col)=>{oval(x,y,2,2,ink);oval(x,y,1,1,col);dash(x,y-1,1,bone);};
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
function pants(ids,color,kind){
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
function under(ids,color,form){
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
function shoes(ids,color,isBoot=0){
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

    worn(ids,()=>{
        for(const x of [9,19]){
            if(isBoot===2){r(x+1,25,3,3,m);dash(x+1,25,3,h);dash(x+1,27,3,s);continue}
            if(isBoot){r(x+1,24,3,4,m);dash(x,24,4,h);dash(x+1,25,3,s)}
            r(x,27,4,2,m);dash(x,27,2,h);dash(x,28,5,s);dash(x+3,28,2,h);dash(x,29,6,ink);
        }
    });
}
function glove(ids,col,tip=false){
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
function watch(ids,col){
    const [m,h,s]=inks[col];
    ground(ids,()=>{panel(12,3,9,26,m,h,s);oval(16,16,8,8,ink);oval(16,16,7,7,h);oval(16,16,6,6,deep);
        if(ids.startsWith("wrist_comp")){r(12,14,3,5,teal);r(17,14,3,5,teal)}
        else {line(16,16,16,11,cold);line(16,16,20,18,gold);r(15,15,2,2,cold)}
    });
    worn(ids,()=>{r(9,15,3,2,s);dash(9,15,3,h);dash(10,16,2,bone)});
}
function hat(ids,col,kind){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        oval(15,17,10,9,ink);oval(15,17,9,8,m);dash(10,11,9,h);r(11,12,2,4,h);
        if(kind==="cap"){r(6,17,18,6,ink);r(7,17,16,4,m);dash(13,8,4,h);panel(16,19,13,5,m,h,s);tile(16,14,6,6,bone)}
        if(kind==="brim"){oval(16,21,14,5,ink);oval(16,21,13,4,h);oval(16,20,10,3,m);dash(6,18,19,s)}
        if(kind==="knit"){panel(5,18,21,8,m,h,s);for(let x=7;x<24;x+=3)r(x,20,1,3,s)}
        if(kind==="hard"){panel(4,17,23,6,s,h,m);tile(6,20,6,6,s);r(12,8,2,7,h);dash(18,22,5,ink)}
        if(kind==="motor"){panel(7,15,19,11,m,h,s);tile(13,14,13,8,teal);dash(15,15,8,cold);line(17,18,19,15,cold)}
    });
    worn(ids,()=>{
        stamp(["  IHHHHHII "," IHMMMMMMSI","IHMMMMMMMSI","IMMSSSSSSSI","III    IIII"],11,0,tinted(inks[col]));
        if(kind==="hard"||kind==="brim"){dash(10,4,15,ink);dash(11,3,13,m)}
        if(kind==="motor"){tile(16,4,7,4,teal);dash(19,5,2,cold);dash(17,8,5,m)}
    });
}
function glasses(ids,col){
    const [m,h,s]=inks[col];
    ground(ids,()=>{
        for(let x of [4,17]){line(x+1,15,x+5,8,ink,2);tile(x,14,11,9,s);dash(x+1,15,9,h);line(x+2,19,x+5,16,m,2);dash(x+3,19,4,silver)}
        dash(13,16,5,ink);dash(14,17,3,h);
    });

    worn(ids,()=>{r(15,4,8,3,ink);dash(16,4,6,m);dash(18,5,2,h)});
}
function bag(ids,col,form){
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

    if(form==="case"||form==="shop"){
        worn(ids,()=>{tile(19,16,5,5,s);panel(18,19,10,8,m,h,s);dash(19,22,8,s);dash(22,22,2,gold)});
        return;
    }
    worn(ids,()=>{
        if(form==="pack"){panel(4,8,8,15,m,h,s);tile(3,14,7,6,m);dash(4,15,4,h);dash(6,17,2,gold);trail(s,11,10,15,9,16,15,12,16)}
        if(form==="tall"){panel(5,8,6,15,m,h,s);for(let x of [6,9])r(x,4,1,5,h)}
        if(form==="duffel"){panel(3,14,13,9,m,h,s);for(let x of [6,12])r(x,15,1,7,ink)}
        if(form==="sling"){line(11,17,19,10,ink,2);line(11,17,19,10,h);panel(7,16,9,7,m,h,s);dash(10,19,2,gold)}
    });
}
function holster(ids,col,kind){
    const [m,h,s]=inks[col];
    const sheath=kind==="sheath",belt=kind==="belt"||kind==="ammo";
    ground(ids,()=>{
        if(sheath||kind==="holster"){
            const l=ids==="spearsling"?3:7;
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
function mask(ids,col,shape){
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


// Group declarations describe the actual cut of each garment. The right-facing
// actor's shoulder starts at (9,10), waist at (12,18), and cuffs at y=16.
function batch(recipe, rules){
    for(const [ids,col,shape,detail] of rules){
        if(detail)decoration=(actor)=>detail(actor,...inks[col]);
        recipe(ids,col,shape);
        decoration=null;
    }
}
function piping(actor,m,h,s){
    if(actor){dash(14,14,6,gold);dash(9,14,3,gold);dash(14,17,6,gold);}
    else {for(let y of [11,20]){dash(9,y,14,ink);dash(9,y+1,14,gold)};for(let x of [4,25])dash(x,17,4,gold)}
}
function lapel(actor,m,h,s){
    if(actor){trail(bone,15,10,17,13,19,10);dash(15,15,5,s)}
    else{trail(h,10,8,16,16,22,8);dash(10,18,12,s);for(let i=0;i<3;++i)dash(17,13+i*3,1,gold)}
}
function double(actor,m,h,s){
    if(actor){for(let y=12;y<=16;y+=2){dash(15,y,1,h);dash(18,y,1,h)}}
    else{for(let y=12;y<=20;y+=3)for(let x of [12,19])dash(x,y,2,ink)}
}
function scale(actor,m,h,s){
    if(actor){for(let i=0;i<4;i++)for(let j=0;j<3;j++)dash(14+2*j+i%2,11+i*2,1,i%2?s:h)}
    else{for(let i=0;i<6;i++)for(let j=0;j<4;j++){dash(10+3*j+i%2,10+i*2,2,s);dash(10+3*j+i%2,11+i*2,1,h)}}
}
function badge(actor){
    if(actor){dash(15,11,2,gold);dash(15,12,1,bone)}
    else{tile(17,10,5,5,gold);dash(19,14,1,gold);dash(18,11,2,bone)}
}
function armor(actor,m,h,s){
    if(actor){tile(14,11,6,6,m);dash(15,12,4,h);dash(15,15,4,s);dash(11,10,3,h)}
    else{panel(10,10,12,11,m,h,s);dash(11,14,10,h);dash(11,15,10,s);dash(11,18,10,s)}
}
function fabric(actor,m,h,s){
    if(actor){dash(15,12,3,h);dash(15,15,2,s);dash(17,16,2,h)}
    else{for(const [x,y] of [[10,12],[18,14],[13,16],[20,18],[9,20]]){dash(x,y,3,h);r(x+1,y-1,1,3,h);dash(x+1,y,1,gold)}}
}
function fur(actor,m,h,s){
    if(actor){patch(11,9,'lbllllbll/bblbblbl/ b  l b', 'sand')}
    else{stamp(['bbbllblbbblbbb',' blbbblblblbb','  b  l bl  b'],9,8)}
}
function mail(actor,m,h,s){scale(actor,m,h,s);if(actor)dash(13,17,7,ink);else dash(9,22,14,s)}
function ghillie(actor,m,h,s){
    for(let i=0;i<(actor?13:23);i++){
        let x=(actor?9:4)+i,y=(actor?11:11)+(3*i)%4;
        r(x,y,1,actor?5+i%4:10+i%5,i%2===0?h:s);
    }
}
batch(jacket,[
  ['army_top','forest','tank'],['camisole','sea','tank'],['halter_top','grape','tank',lapel],
  ['sheriffshirt','sand','smart',badge],['technician_shirt_gray','smoke','t'],['postman_shirt','steel','smart',badge],
  ['linuxtshirt','night','t',(a)=>{if(a){r(16,12,2,4,bone);dash(16,15,2,gold)}else{oval(16,15,4,5,ink);oval(16,16,2,3,bone);dash(14,13,4,gold);dash(13,20,6,gold)}}],
  ['alohashirt','sea','t',fabric],['jersey','sun','t',(a)=>{if(a){dash(15,12,3,bone);r(17,13,1,3,bone)}else{for(let x of [12,17]){dash(x,12,3,bone);r(x+2,13,1,5,bone)}dash(10,20,12,gold)}}],['flag_shirt','brick','stripe'],['tshirt_cropped','linen','t',(a)=>{for(let y=a?15:20;y<32;y++)grid[y].fill(null);dash(a?14:9,a?14:19,a?6:14,slate)}],
  ['peacoat','denim','coat',double],['greatcoat','steel','coat',double],['jacket_chef','linen','jacket',double],
  ['duster','stone','coat'],['duster_leather','clay','coat'],['duster_fur duster_faux_fur','clay','coat',fur],
  ['duster_survivor','forest','coat',armor],['trenchcoat_leather','night','coat',double],
  ['trenchcoat_fur trenchcoat_faux_fur coat_fur coat_faux_fur','sand','coat',fur],['coat_fur_sf','smoke','coat',fur],
  ['jacket_leather_red','brick','jacket'],['jacket_tacticool','forest','field',piping],['ski_jacket','grape','hood',piping],
  ['vest_leather','clay','vest'],['waistcoat','stone','tank',lapel],['vest','smoke','vest'],['vest_leather_mod','clay','vest',armor],
  ['bunker_coat','night','coat',piping],['survivor_vest','pine','vest'],['flotation_vest','sun','vest',(a)=>{if(a){dash(14,13,6,gold);dash(14,16,6,gold)}else for(let y of [10,20]){dash(9,y,14,ink);dash(9,y+1,14,gold)}}],['flotation_vest_sandbag','sand','vest',armor],
  ['tacvest','night','vest',(a)=>{if(a)for(let x of [14,17])dash(x,14,2,moss);else for(let x of [10,16]){tile(x,13,6,6,pine);dash(x+1,14,4,moss)}}],['chestrig','pine','vest',scale],['ballistic_vest_light','smoke','vest',armor],['ballistic_vest_heavy','night','vest',armor],
  ['dragonskin','brick','vest',scale],['cuirass_bone','linen','tank',scale],['armor_lamellar','clay','tank',scale],
  ['chestguard_hard','night','tank',armor],['football_armor','red','t',armor],['fencing_jacket','linen','jacket',lapel],
  ['motorbike_armor','night','jacket',piping],['plastron_cotton','linen','tank'],['plastron_plastic','smoke','tank',armor],
  ['chainmail_hauberk','smoke','coat',mail],['chainmail_vest','smoke','vest',mail],
  ['cuirass_lightplate','smoke','tank',armor],['armor_cuirass','steel','tank',armor],['armor_lorica','brick','tank',armor],
  ['thermal_shirt','brick','shirt',piping],['sleeveless_tunic','clay','tank'],['tunic','forest','shirt',lapel],['tunic_rag','brick','shirt',scale]
]);
// Trousers, shorts, wraps, boots and underlayers.
function waistTufts(actor,m,h,s){
    if(actor){dash(13,19,6,h);for(let x of [13,16,19])dash(x,20,1,s)}
    else stamp(['gblblgblbglblb',' b l lb   b l'],9,7)
}
function checkLeg(actor,m,h,s){
    if(actor){for(let i=0;i<3;i++)for(let x of [12-i,18+i])dash(x,21+2*i,2,h)}
    else for(let i=0;i<5;i++)for(let x of [9,12,18,21]){dash(x+i%2,12+i*3,2,s);dash(x+i%2,13+i*3,1,h)}
}
function knee(actor,m,h,s){
    if(actor)for(const x of [11,18]){tile(x,22,4,4,s);dash(x+1,23,2,h)}
    else for(let x of [7,17]){panel(x,15,8,7,m,h,s);dash(x+1,17,6,s)}
}
function check(actor,m,h,s){
    if(actor){for(let x of [12,18])for(let i=0;i<3;i++)dash(x+i%2,20+i*2,2,h)}
    else for(let x of [8,16])for(let i=0;i<4;i++)for(let j=0;j<2;j++)r(x+j*4+(i%2)*2,11+i*3,2,3,h)
}
batch(pants,[
 ['pants_checkered','stone','long',check],['technician_pants_gray','smoke','cargo'],['bunker_pants','night','cargo',(a)=>{for(let x of a?[10,19]:[8,17])dash(x,a?24:23,a?3:7,gold)}],
 ['pants_fur pants_faux_fur','clay','long',waistTufts],['chaps_leather','clay','cargo',knee],['jeans_red','brick','long'],['fencing_pants','linen','long'],
 ['b_shorts','sea','shorts'],['hot_pants','red','shorts'],['hot_pants_fur','clay','shorts',waistTufts],['hot_pants_leather','night','shorts'],
 ['postman_shorts','denim','shorts'],['motorbike_pants','night','long',knee],['trunks','steel','shorts'],['tights','plum','long'],['leggings','grape','long'],
 ['pants_ski','denim','stripe'],['pants_tacticool pants_survivor','forest','cargo',knee],['chainmail_legs','smoke','long',checkLeg]
]);
batch(under,[['bikini_top_fur','clay','top',furTop],['bikini_top_leather','night','top'],['chestwrap_fur','sand','top',furTop]]);
function furTop(actor,m,h,s){
    if(actor){dash(14,11,6,h);dash(17,12,1,h)}
    else for(let x of [6,17])stamp(['bblbllbl', ' l  b b'],x,16);
}
function band(actor,m,h,s){
    if(actor)for(let x of [10,20])dash(x,25,3,gold);
    else for(let [x,y] of [[15,6],[6,13]])dash(x,y,7,gold);
}
function wheels(actor,m,h,s){
    if(actor){for(let x of [10,13,20,23])dash(x,30,2,amber)}
    else for(const [x,y] of [[16,21],[7,28]]){for(let i=0;i<3;i++)bead(x+i*4,y,h)}
}
function bootPlate(actor,m,h,s){
    if(actor){for(let x of [10,20]){dash(x,25,3,silver);dash(x,26,3,s);dash(x+2,28,2,h)}}
    else for(let [x,y] of [[5,16],[14,9]]){tile(x,y-2,9,6,s);dash(x+1,y-1,7,silver);dash(x+3,y+1,4,h);dash(x+8,y+6,5,silver)}
}
function scalyBoots(actor,m,h,s){
    if(actor){for(let x of [10,20]){dash(x,25,3,m);dash(x+1,26,2,h);dash(x+1,27,2,s)}}
    else for(let [x,y] of [[5,16],[14,9]])for(let i of [0,1,2,3]){dash(x+1+i%2,y-3+i*2,2,s);dash(x+3+i%2,y-3+i*2,2,h)}
}
function warmBoots(actor,m,h,s){
    if(actor){for(let x of [10,20]){dash(x,24,3,bone);dash(x+1,25,2,h)}}
    else for(let [x,y] of [[5,16],[14,9]])stamp(['bblbblblb',' l b l  l'],x,y-5)
}
function clogHole(a,m,h,s){
   if(a){for(let x of [10,20])dash(x+1,27,1,s)}
   else for(let [x,y] of [[5,16],[14,9]]){r(x+1,y+1,7,5,m);for(let i=0;i<3;i++)r(x+2+i*2,y+3,1,2,ink)}
}
batch(shoes,[
 ['footrags','stone',2,(a)=>{if(a)for(const x of [10,20])dash(x,26,3,bone);else for(const [x,y] of [[6,14],[15,7]])for(let i=0;i<4;i++)line(x,y+i*3,x+6,y+i*3-2,i%2?slate:bone)}],['footrags_fur','clay',2],['nomex_socks','smoke',2],['thermal_socks','brick',2],['tabi_dress','night',2],
 ['boots_western','clay',1,band],['boots_fur','sand',1,warmBoots],['knee_high_boots thigh_high_boots','night',1,(a,m,h,s)=>{if(a)for(let x of [11,18]){r(x,22,3,4,m);dash(x,22,3,h)}else{dash(6,11,7,h);dash(15,4,7,h)}}],
 ['wetsuit_booties','steel',0],['motorbike_boots','night',1,band],['boots_bunker','smoke',1,band],['mocassins','clay',0,(a)=>{if(a)for(let x of [10,20])dash(x+1,28,2,gold);else for(const [x,y] of [[6,17],[15,10]]){dash(x,y,7,amber);for(let i=0;i<4;i++)r(x+2*i,y+1,1,3,ink)}}],['boots_plate','smoke',1,bootPlate],['boots_larmor','clay',1,bootPlate],
 ['chainmail_feet','steel',1,scalyBoots],['boots_survivor','clay',1,scalyBoots],['boots_lsurvivor','forest',1],['boots_plarmor','night',1,bootPlate],['boots_scute','pine',1,scalyBoots],
 ['shoe_covers_noslip','smoke',0],['golf_shoes','linen',0],['dance_shoes heels','night',0],['clownshoes','red',0,clogHole],
 ['roller_blades','smoke',1,wheels],['rollerskates','clay',1,wheels],['roller_shoes_off','red',0],['crocs crocs_sport','brick',0,clogHole],['clogs','clay',0]
]);
for(const [id,col] of [['flip_flops','denim'],['bastsandals','sand'],['leathersandals','clay'],['geta','sun'],['swim_fins','steel']]){
 const [m,h,s]=inks[col],fin=id==='swim_fins';
 both(id,()=>{for(let x of [9,22]){
     oval(x,16,5,11,ink);oval(x,16,4,10,m);oval(x,14,3,6,h);
     if(fin){poly(ink,x-6,4,x+7,4,x+4,17,x-4,17);poly(m,x-5,5,x+6,5,x+3,16,x-3,16);for(let i of [-2,2])r(x+i,6,1,9,h);oval(x,21,3,4,ink)}
     else {trail(ink,x-4,17,x,11,x+4,17);trail(s,x-4,16,x,10,x+4,16);dash(x-3,22,7,s)}
   }},()=>{for(let x of [9,19]){r(x,28,fin?9:6,2,s);dash(x+1,28,fin?7:4,h);dash(x+1,27,3,m)}})
}
function cuff(actor,m,h,s){if(actor){tile(9,14,4,4,m);dash(9,15,4,h);dash(20,15,3,h)}else for(let [x,y] of [[6,22],[17,19]])panel(x,y,9,6,m,h,s)}
function handWrap(a,m,h,s){
    if(a){dash(9,15,4,bone);dash(11,16,1,h);dash(21,15,2,h)}
    else for(let [x,y] of [[6,21],[17,18]])stamp(['bblbllbl',' l ll  l'],x,y);
}
function handMail(a,m,h,s){
    if(a){dash(10,17,3,bone);dash(21,17,1,h)}
    else for(let [x,y] of [[6,16],[17,13]])for(let i=0;i<3;i++){dash(x+1+i%2,y+i*2,2,h);dash(x+4+i%2,y+i*2,2,h)}
}
batch(glove,[
 ['wetsuit_gloves','steel'],['fire_gauntlets','sun',false,cuff],['gloves_light_fingerless','stone',true],['gloves_wraps','linen',true],['gloves_fur','clay',false,handWrap],['nomex_gloves','smoke'],
 ['beekeeping_gloves','linen',false,cuff],['gauntlet_fencing','linen',false,cuff],['gauntlets_scute','pine',false,cuff],['gauntlets_larmor','clay',false,cuff],
 ['gloves_plate','smoke',false,cuff],['chainmail_hands','steel',false,handMail],['long_glove_white','linen',false,cuff],['gloves_golf','night'],['gloves_wraps_fur','sand',true,handWrap],
 ['gloves_lsurvivor','forest',false,cuff],['gloves_survivor','clay',false,cuff],['winter_gloves_army','forest'],['thermal_gloves','red',false,cuff],
 ['mittens','brick',false,(a,m,h,s)=>{if(a)r(9,16,4,3,m);else for(let [x,y] of [[10,14],[21,11]]){oval(x,y,5,6,ink);oval(x,y,4,5,m);dash(x-2,y-3,5,h)}}]
]);


// Hem silhouettes and cloth folds, visible under the torso only for full dresses.
function pleats(ids,col,shape){
    const [m,h,s]=inks[col], kilt=shape==="kilt", long=["gown","wedding","hakama"].includes(shape),
        dress=["gown","wedding","maid","dress","sun"].includes(shape), apron=shape==="apron", short=shape==="mini";
    ground(ids,()=>{
        const waist=dress||apron?13:8,hem=long?28:short?18:25,near=apron?7:long?3:5;
        poly(ink,10,waist,22,waist,32-near,hem,near,hem);
        poly(m,11,waist+1,21,waist+1,31-near,hem-1,near+1,hem-1);
        for(let i of [-1,1]){
            line(16+i*4,waist+3,16+i*(13-near),hem-2,i<0?h:s,1);
            line(16+i*1,waist+4,16+i*3,hem-2,s);
        }
        dash(near+2,hem-3,28-near*2,h);
        if(kilt)for(let y=11;y<hem-3;y+=3)dash(9,y,14,"#4b2936");
        if(dress||apron){
            for(let x of [10,19])tile(x,4,3,8,h);
            if(shape==="maid"||shape==="dress"){oval(9,9,4,4,ink);oval(9,9,3,3,m);oval(22,9,4,4,ink);oval(22,9,3,3,m);}
            panel(9,8,14,8,m,h,s);
            if(!apron){poly(ink,12,8,20,8,16,12);trail(h,12,9,16,12,20,9)}
            if(shape==="maid"){poly(cold,12,15,20,15,23,22,9,22);dash(8,22,16,bone);dash(13,11,6,silver)}
            if(apron){tile(12,16,9,5,s);dash(13,17,7,h)}
        }
        if(shape==='wedding')for(let x=5;x<=25;x+=3)oval(x,26,1,1,bone);
        if(shape==='hakama')r(15,16,2,12,ink);
        panel(9,waist-1,14,5,m,h,s);dash(15,waist+1,2,gold);
    });
    worn(ids,()=>{
        if(dress||apron)stamp([" IH  HI"," IM HHM","IMMMMMMI","IMMMMSMI","SMMMSMSI","SMMSMMSI"," SMMMSI"," SMMMSI"],13,10,tinted(inks[col]));
        const bottom=long?27:short?22:24;
        poly(ink,12,18,20,18,23,bottom,9,bottom);
        poly(m,13,18,19,18,22,bottom-1,10,bottom-1);
        line(13,19,12,bottom-2,h);line(18,19,19,bottom-2,s);
        dash(12,18,8,s);dash(13,18,5,h);
        if(shape==='hakama')line(16,21,15,26,ink);
        if(shape==='maid'){poly(cold,14,18,19,18,20,22,13,22);dash(13,21,7,bone);dash(15,13,4,bone)}
        if(shape==='kilt')dash(12,21,8,s);
        if(shape==='apron')dash(16,19,4,h);
        if(shape==='wedding')dash(10,25,12,bone);
    });
}
batch(pleats,[
 ['skirt','stone','skirt'],['skirt_leather','clay','skirt'],['kilt','brick','kilt'],['nanoskirt','grape','mini'],
 ['dress','grape','dress'],['gown','plum','gown'],['maid_dress','denim','maid'],['sundress','sun','sun'],['dress_wedding','linen','wedding'],
 ['hakama','denim','hakama'],['hakama_gi','night','hakama'],['apron_leather','clay','apron']
]);
for(const [id,col] of [['loincloth','clay'],['loincloth_fur','sand']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    poly(ink,8,10,24,10,20,25,14,28);
    poly(m,10,11,23,11,19,24,15,26);
    line(12,14,15,23,h);line(19,14,18,21,s);panel(4,7,24,6,m,h,s);dash(13,10,5,gold);
    if(id.endsWith('fur'))stamp(['bllbbbl',' b blb','    b'],12,11);
 },()=>{
    r(12,18,8,2,s);dash(12,18,8,h);
    stamp(['IMMMMI','IMMMSI',' HIMSI','  MI'],14,19,tinted(inks[col]));
 })
}
for(const [id,col] of [['cloak_fur','clay'],['cloak_wool','denim'],['cape_fp','grape'],['jedi_cloak','sand'],['cloak','night'],['optical_cloak','steel'],['poncho folding_poncho_on','sun'],['holo_cloak','sea'],['cloak_leather','clay'],['pirate_flag','night'],['american_flag','brick']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    if(id.endsWith('_flag')){
        panel(3,7,26,17,m,h,s);
        if(id==='pirate_flag'){
            oval(16,13,5,4,cold);tile(12,12,3,3,ink);tile(18,12,3,3,ink);
            line(10,17,22,21,silver);line(10,21,22,17,silver);
        }else{
            for(let y=10;y<23;y+=3)dash(4,y,23,bone);
            r(4,8,11,8,slate);for(let x=5;x<14;x+=3)for(let y=9;y<16;y+=3)dash(x,y,1,bone);
        }
        return;
    }
    const cut=id.includes('poncho');
    poly(ink,11,6,21,6,30,cut?19:26,16,29,2,cut?19:26);
    poly(m,12,7,20,7,28,cut?19:25,16,28,4,cut?19:25);
    for(let d of [-1,1])line(16+3*d,11,16+7*d,cut?20:25,d<0?h:s,2);
    oval(16,9,7,5,ink);oval(16,9,6,4,h);oval(16,9,4,3,s);
    bead(16,14,gold);
    if(id==='cloak_fur')fur(false);
 },()=>{
    poly(ink,11,9,16,9,14,24,3,26,8,15);poly(m,11,10,15,10,12,23,5,24,9,15);
    line(12,11,8,22,h);line(13,12,11,22,s);dash(12,9,7,s);dash(17,10,3,gold);
    if(id==='cloak_fur')fur(true);
    if(id==='american_flag'){for(let y=16;y<23;y+=3)dash(8,y,5,bone);r(10,11,4,5,slate)}
    if(id==='pirate_flag'){oval(11,17,2,2,cold);dash(10,17,1,ink);dash(12,17,1,ink)}
 });
}
batch(jacket,[
  ['haori','night','coat',lapel],['robe','clay','coat',lapel],['karate_gi judo_gi','linen','jacket',lapel],['kariginu kittel','linen','coat',lapel],
  ['kimono','linen','coat',fabric],['yukata','grape','coat',lapel],['house_coat','denim','coat',lapel]
]);
for(const [id,col] of [['sleeveless_trenchcoat sleeveless_duster','night'],['sleeveless_trenchcoat_fur sleeveless_duster_fur sleeveless_trenchcoat_faux_fur sleeveless_duster_faux_fur','sand'],['sleeveless_trenchcoat_leather sleeveless_duster_leather','clay']]){
 const [m,h,s]=inks[col];
 decoration=(actor)=>{
    if(actor)stamp(["  HMMMMSI"," SMMSMMMMS","SMMS  SMS"," MS   SS"],10,18,tinted(inks[col]));
    else{panel(8,19,16,8,m,h,s);r(15,20,2,7,s);dash(10,24,12,h)}
    if(col==='sand')fur(actor);
 };
 run(()=>jacket(id,col,'tank'));
}
function coverall(ids,col,kind){
 const [m,h,s]=inks[col],heavy=['plate','armor','rig','power'].includes(kind),hood=['hazmat','beekeeper','animal','dino'].includes(kind),vest=kind==='waders'||kind==='overalls';
 both(ids,()=>{
    for(let side of [0,1]){
        let x=side?17:9;
        panel(x,14,7,15,m,h,s);dash(x+1,25,5,s);
        if(!vest){line(x,8,side?25:2,17,ink,5);line(x+1,9,side?26:3,18,m,3);line(x+1,9,side?26:3,18,h)}
    }
    panel(9,7,15,11,m,h,s);dash(10,16,13,ink);dash(15,16,3,gold);
    if(vest){
        r(12,5,8,5,deep);for(let x of [10,20]){r(x,4,2,7,h);dash(x,10,2,gold)}
        tile(13,11,6,4,s);dash(14,12,4,h);
    }
    else{poly(ink,12,7,21,7,16,11);r(15,10,1,6,s)}
    if(hood){oval(16,7,7,6,ink);oval(16,7,6,5,m);tile(12,5,9,5,kind==='beekeeper'?deep:teal);dash(13,6,6,cold)}
    if(heavy){
        for(let x of [5,21])panel(x,7,6,6,m,h,s);
        for(let x of [8,17])panel(x,20,8,5,m,h,s);
        tile(10,10,13,7,s);dash(11,11,11,h);dash(12,14,9,m);
        if(kind==='power'||kind==='rig'){dash(12,12,7,teal);dash(12,13,3,cold);for(let x of [10,20])r(x,15,2,6,s)}
        if(kind==='rig')for(let x of [5,20])r(x,13,3,14,silver);
    }
    if(kind==='chain'||kind==='scute')scale(false,m,h,s);
    if(kind==='fur')fur(false);
    if(kind==='ghillie')ghillie(false,m,h,s);
    if(kind==='wet')for(let x of [10,21])r(x,10,1,15,teal);
    if(kind==='clown'){for(let y=10;y<23;y+=4)bead(16,y,gold)}
    if(kind==='animal'||kind==='dino'){stamp(['hh  hh','ph  ph'],12,1);dash(13,6,7,m);dash(14,7,1,ink);dash(18,7,1,ink)}
    if(kind==='thermal'){for(let x of [12,19])r(x,9,1,16,teal);dash(15,11,3,blue)}
 },()=>{
    const hues=tinted(inks[col]);
    for(let i=0;i<2;i++){
        const x=i?17:12, end=i?x+2:x-2;
        line(x,20,end,25,m,3);line(x+1,20,end,26,h);dash(end,26,3,s);
    }
    stamp([" IHHHHI "," SMMMMSI"," SMMMMHI"," SMMMMSI","ISMMHHSI","ISMMHMSI","ISMMMSI "," SMMMSI "," SSSSSI "," MMMMMM"],13,10,hues);
    if(!vest)stamp(["    IHHHI ","  IHHMMMMI"," IHMMMSSMI"," HMMSSISMI"," MMSSI  S "," MSSS ","ISSI","ISI "],8,9,hues);
    else{r(15,9,1,5,h);dash(15,13,4,s)}
    if(hood){stamp(["   IHHHHHII","  IHHMMMMMSI"," IHMMSSSSSSI"," IMMSIII","IMHMSI","IMMSI","IMMSI","ISMMI","ISMMMII","ISSSMMSI"],9,0,hues);tile(16,3,7,5,teal);dash(17,4,4,cold);dash(17,8,6,s)}
    dash(12,18,8,s);dash(17,18,2,h);
    if(heavy){armor(true,m,h,s);knee(true,m,h,s);panel(9,9,6,5,m,h,s);if(kind==='power')dash(15,13,3,teal)}
    if(kind==='chain'||kind==='scute')scale(true,m,h,s);
    if(kind==='fur')fur(true);
    if(kind==='ghillie')ghillie(true,m,h,s);
    if(kind==='wet'){r(18,11,1,6,teal);dash(14,10,5,teal)}
    if(kind==='clown'){for(let y=12;y<18;y+=2)dash(17,y,1,gold)}
    if(kind==='animal'||kind==='dino'){stamp(['hk  hk','mh  mh'],13,0);dash(17,4,4,h);dash(20,6,3,ink)}
    if(kind==='thermal')r(17,11,1,6,teal);
 });
}
batch(coverall,[
 ['subsuit_xl','sun','suit'],['nomex_suit','smoke','suit'],['swat_armor','night','armor'],['survivor_suit','clay','armor'],['touring_suit','steel','suit'],
 ['cleansuit','linen','hazmat'],['hazmat_suit','sun','hazmat'],['anbc_suit','forest','hazmat'],['beekeeping_suit','linen','beekeeper'],['armor_riot','steel','armor'],
 ['nature_ghillie','forest','ghillie'],['urban_ghillie','stone','ghillie'],['thermal_cooling_suit thermal_outfit','denim','thermal'],['fishing_waders','pine','waders'],['overalls','denim','overalls'],
 ['chainmail_suit','smoke','chain'],['armor_farmor','clay','fur'],['armor_scute','pine','scute'],['armor_lightplate armor_plate','smoke','plate'],['armor_samurai','brick','scute'],['armor_plarmor','steel','plate'],
 ['armor_trench','pine','armor'],['armor_nomad_light','sand','armor'],['gambeson','sand','suit'],['armor_larmor','clay','plate'],
 ['wetsuit wetsuit_spring','night','wet'],['unitard','plum','suit'],['union_suit','red','suit'],['bondage_suit zentai','night','suit'],['clown_suit','grape','clown'],
 ['wolfsuit','smoke','animal'],['dinosuit','forest','dino'],['robofac_jumpsuit','steel','suit'],
 ['exosuit_military','pine','rig'],['exosuit_industrial','sun','rig'],['power_armor_exo_2','smoke','rig'],['power_armor_exo_1','steel','rig'],
 ['power_armor_plating_3','night','power'],['power_armor_plating_2','steel','power'],['power_armor_plating_1','pine','power'],['depowered_armor','stone','plate'],['rm13_armor','forest','power']
]);


// Hat silhouettes differ at crown, brim and visor. The eye remains exposed
// at (20,5) unless the actual garment has a visor, hood, goggles or face plate.
function brim(ids,col,kind) {
    let [m,h,s]=inks[col];
    const narrow=kind==='bowl'||kind==='top',low=kind==='pork';
    both(ids,()=>{
        const high=kind==='top'?4:low?11:8;
        const w=narrow?11:14;
        oval(16,21,w,4,ink);oval(16,21,w-1,3,m);dash(16-w+2,21,w*2-4,h);
        if(kind==='top'){panel(8,4,16,17,m,h,s);dash(7,4,18,ink)}
        else if(kind==='bowl'){oval(16,16,9,9,ink);oval(16,16,8,8,m);dash(11,11,7,h)}
        else{poly(ink,6,20,9,high,14,high,16,high+2,19,high,23,high,26,20);
             poly(m,7,19,10,high+1,14,high+1,16,high+3,19,high+1,22,high+1,25,19);
             line(10,high+2,9,16,h);dash(11,high+1,3,h);}
        dash(8,17,16,s);dash(8,18,16,s);dash(12,17,3,gold);
        if(kind==='cow'||kind==='tri'||kind==='sombrero'){
            for(let d of [-1,1]){line(16+d*9,21,16+d*13,16,ink,2);line(16+d*9,20,16+d*13,15,h)}
            if(kind==='tri'){poly(ink,2,16,16,11,30,16,25,24,7,24);poly(m,4,17,16,13,28,17,24,23,8,23);trail(gold,5,17,16,13,27,17)}
            if(kind==='sombrero')for(let x=5;x<28;x+=2)r(x,22,1,2,rust);
        }
    },()=>{
        patch(12,0,kind==='top'?'IHHHHHHHHI/IHMMMMMMSI/IMMMMMMMSI/ISSSSSSSSI/ISSSSSSSSI':'  IHHHHII / IHMMMMMSI/ IHMMMMMSI/ ISSSSSSSI',col);
        dash(narrow?11:9,4,narrow?13:17,ink);dash(narrow?12:10,3,narrow?11:15,m);
        if(kind==='cow'||kind==='tri'||kind==='sombrero'){dash(9,2,3,h);dash(23,2,3,h)}
        if(kind==='tri')dash(14,2,5,gold);
    });
}
batch(brim,[['cowboy_hat 10gal_hat','clay','cow'],['bowhat','night','bowl'],['fedora','clay','fedora'],['straw_hat','sand','cow'],['porkpie','smoke','pork'],['tricorne','night','tri'],['tophat','night','top'],['hat_sombrero','sun','sombrero']]);
function visor(a,m,h,s){
    if(a){tile(16,3,7,5,teal);dash(17,4,5,cold);dash(17,8,6,s)}
    else{panel(10,14,16,9,m,h,s);tile(13,14,13,7,steelBlue);line(17,18,19,15,cold);dash(20,15,5,blue)}
}
const steelBlue='#4e8c97';
function platehelm(a,m,h,s){
    if(a){tile(16,3,7,6,m);dash(18,5,5,ink);r(19,6,1,3,h);dash(17,8,5,s)}
    else{panel(8,14,17,13,m,h,s);dash(12,16,12,ink);dash(12,17,12,ink);r(16,18,1,7,h);for(let x of [13,15,19,21])r(x,21,1,3,ink)}
}
function lamp(a){
    if(a){tile(19,1,5,4,gold);dash(20,2,2,bone)}
    else{oval(21,15,5,5,ink);oval(21,15,4,4,gold);oval(21,15,3,3,bone)}
}
function hoodShell(a,m,h,s){
    if(a){r(11,4,4,6,s);dash(12,9,5,h)}
    else{panel(5,17,6,11,m,h,s);dash(11,26,5,ink)}
}
function headScales(a,m,h,s){
    if(a){for(let x of [13,16,19])dash(x,2,2,h)}
    else for(let i=0;i<3;i++)for(let x of [10,13,16,19]){dash(x+i%2,11+2*i,2,h);dash(x+i%2,12+2*i,1,s)}
}
function headTufts(a,m,h,s){
    if(a)stamp(['bllbbllblb',' l   l b'],12,3)
    else stamp(['bllbblbllblllbblbb',' l   lb b l  b l b'],6,18)
}
batch(hat,[
 ['hat_newsboy','stone','cap'],['postman_hat','denim','cap',(a)=>{if(a)dash(18,2,2,gold);else tile(17,14,4,4,gold)}],['hat_golf','night','cap'],['hat_faux_fur','clay','knit',headTufts],
 ['beret beret_wool','brick','knit',(a,m,h)=>{if(a){dash(11,2,3,m);dash(19,3,2,gold)}else{dash(4,17,20,m);tile(18,17,6,5,gold)}}],
 ['tac_helmet','night','hard'],['tac_fullhelmet','night','motor',visor],['helmet_riot','steel','motor',visor],
 ['helmet_skid','stone','hard'],['helmet_larmor','clay','hard'],['helmet_survivor','forest','motor'],['helmet_scute','pine','hard',headScales],['helmet_bone','linen','hard'],
 ['helmet_ball','brick','hard'],['helmet_football','denim','motor',(a,m,h,s)=>{if(a){r(22,4,1,5,silver);dash(18,7,5,silver)}else{tile(16,17,12,8,deep);for(let y of [18,21,23])dash(17,y,11,silver);r(25,18,1,6,silver)}}],
 ['cap_arming','linen','knit',hoodShell],['miner_hat','sun','hard',lamp],['hat_hard_hooded','sun','hard',hoodShell],
 ['helmet_barbute helmet_plate','smoke','hard',platehelm],['helmet_kabuto','brick','hard',platehelm],['helmet_lobster','steel','hard',platehelm],
 ['helmet_galea','clay','hard',hoodShell],['helmet_nasal','smoke','hard',hoodShell],['helmet_conical pickelhaube','steel','hard',(a,m,h)=>{if(a)dash(15,0,3,gold);else{poly(ink,10,10,15,1,20,10);poly(h,12,10,15,4,18,10)}}],
 ['power_armor_helmet_light','night','motor',lamp],['power_armor_helmet_heavy','pine','motor',lamp],['power_armor_helmet_basic','steel','motor',lamp],['depowered_helmet','stone','motor'],
 ['headgear','red','hard',hoodShell],['welding_mask_raised','steel','hard',(a)=>{if(a){tile(17,0,7,4,deep);dash(18,1,5,teal)}else{box(12,5,13,13,'steel');tile(14,8,10,6,deep);dash(15,9,7,teal)}}]
]);
for(const [ids,col,shape] of [['kippah','denim','half'],['turban','linen','wrap'],['maid_hat','linen','frill'],['hat_chef','linen','chef'],['eboshi','night','tall'],['clown_wig','grape','wig']]){
 const [m,h,s]=inks[col];
 both(ids,()=>{
    if(shape==='wig'||shape==='frill'||shape==='chef'){
        for(const [i,x] of [7,13,19,25].entries()){const y=i===0||i===3?15:10;oval(x,y,6,6,ink);oval(x,y,5,5,m);dash(x-3,y-3,5,h)}
        if(shape==='chef')panel(8,14,16,11,m,h,s);
        else if(shape==='frill')panel(6,16,20,6,s,h,m);
        else for(let x of [8,15,22]){oval(x,18,6,6,m);dash(x-3,15,5,h)}
    }else if(shape==='tall'){
        poly(ink,9,22,10,6,16,2,22,9,23,22);poly(m,10,21,11,7,16,3,21,10,22,21);line(13,7,13,16,h);panel(7,18,18,6,s,h,m)
    }else{
        oval(16,17,11,shape==='wrap'?9:5,ink);oval(16,17,10,shape==='wrap'?8:4,m);dash(9,16,14,h);dash(8,19,16,s);
        if(shape==='wrap'){line(8,14,23,20,s,2);line(7,18,23,12,h,2)}
    }
 },()=>{
    if(shape==='half')patch(12,0,' IHHHHHHI /IHMMMMMMSI/ISSSSSSSSI',col);
    else if(shape==='wig'||shape==='frill'||shape==='chef'){for(const x of [11,14,17,20]){oval(x,2,2,2,m);dash(x-1,1,3,h)}dash(12,4,8,s);if(shape==='wig')oval(11,5,3,3,m)}
    else patch(11,0,'  IHHHHHHI/ IHHMMMMMSI/IMMMHHMMMSI/IMMHMMMMSSI/ISSMMMMSSSI/ISI    III',col)
 });
}
function hood(ids,col,kind) {
 const [m,h,s]=inks[col];
 const sealed=kind==='face'||kind==='mask',net=kind==='net',solid=kind==='hard';
 both(ids,()=>{
    oval(16,14,10,11,ink);oval(16,14,9,10,m);dash(12,6,8,h);
    if(!solid)panel(6,21,20,7,m,h,s);
    if(sealed||solid){
        for(let x of [9,18]){tile(x,12,6,4,ink);dash(x+1,13,3,s)}
        if(solid){for(let x of [12,16,20])for(let y of [18,21])dash(x,y,1,ink)}
        else if(kind==='face')tile(12,19,8,3,s);
    } else{
        oval(16,15,7,8,s);oval(16,15,6,7,deep);dash(12,8,8,h);
        if(net){for(let y=10;y<21;y+=2)dash(11,y,10,slate);for(let x=11;x<22;x+=2)r(x,10,1,11,slate);panel(4,6,24,4,m,h,s)}
    }
 },()=>{
    if(solid){r(17,3,6,6,m);dash(17,3,5,h);dash(19,5,3,ink);dash(18,8,4,s)}
    else{
        patch(10,0,'   IHHHHHI/  IHHMMMMSI/ IHMMSSSSMSI/IHMMI    ISI/IMMS/IMMS/IMMS/ISMSI    ISI/ISMMMMMMMSSI/ISSSSSSSSSSI',col);
        if(sealed){r(15,3,7,6,m);dash(16,4,6,ink);dash(19,5,3,ink);dash(18,7,4,s)}
        if(net){tile(15,3,8,6,slate);dash(16,4,6,teal);dash(16,6,6,teal)}
    }
 });
}
batch(hood,[
 ['nomex_hood','smoke'],['hood_survivor','clay'],['hood_rain','sun'],['wetsuit_hood','steel'],['chainmail_hood','smoke','chain',(a,m,h,s)=>{if(a)headScales(a,m,h,s);else{for(let x of [7,10,13,16,19,22])dash(x,24,2,h)}}],
 ['beekeeping_hood','linen','net'],['fencing_mask','night','net'],['balclava mask_ski','night','face'],['bondage_mask','night','mask'],['thermal_mask','brick','face'],
 ['mask_hockey','linen','hard'],['mask_rioter mask_guy_fawkes','sand','hard'],['mask_cavalry_iron','smoke','hard'],['foodperson_mask','grape','hard',(a)=>{if(a)dash(17,3,3,gold);else dash(12,8,8,gold)}]
]);
batch(mask,[['rebreather','steel','gas'],['mask_bal','night','mask'],['mask_bunker','sun','gas'],
 ['long_knit_scarf','stone','scarf'],['scarf_long','denim','scarf'],['scarf_fur','clay','scarf',(a,m,h,s)=>{if(a)fur(a,m,h,s);else stamp(['bllbbllbllbllb',' b l  b l l b'],9,15)}],['long_patchwork_scarf','grape','scarf',(a)=>{if(a){dash(14,9,4,gold);dash(12,13,2,teal)}else for(let x of [8,17])for(let y of [18,22])dash(x,y,6,y===18?red:teal)}]]);
function nv(a,m,h,s){
    if(a){tile(19,3,5,4,m);dash(21,4,3,h)}
    else for(let x of [9,22]){oval(x,15,6,6,ink);oval(x,15,5,5,s);oval(x,15,3,3,h);dash(x-2,13,4,bone)}
}
batch(glasses,[
 ['glasses_reading glasses_bifocal','steel'],['goggles_swim','sea'],['survivor_goggles','forest'],['eclipse_glasses','night'],['goggles_ski','sun'],
 ['goggles_nv','forest',null,nv],['goggles_nv_enhanced','sea',null,nv],['goggles_ir','red',null,nv]
]);
for(const [ids,col] of [['mil_scouter','sea'],['scouter','steel'],['glasses_monocle','sand']]){
 const [m,h,s]=inks[col];both(ids,()=>{oval(16,13,9,9,ink);oval(16,13,8,8,m);oval(16,13,6,6,teal);line(12,13,16,9,blue,2);trail(s,8,15,7,26,16,28,23,22);dash(12,6,7,h)},()=>{r(15,5,5,1,m);tile(19,3,5,5,teal);dash(20,4,2,h)})
}
for(const [ids,col] of [['army_powered_earmuffs','forest'],['powered_earmuffs','denim'],['hat_noise_cancelling','night']]){
 const [m,h,s]=inks[col];
 both(ids,()=>{
    oval(16,16,11,12,ink);oval(16,16,10,11,h);oval(16,17,9,10,deep);for(let y=19;y<30;y++)grid[y].fill(null,10,22);
    for(let x of [5,19])panel(x,13,8,12,m,h,s)
 },()=>{r(14,1,2,5,m);tile(12,4,5,5,m);dash(13,5,3,h);dash(15,1,5,h)});
}


// Shoulder straps, external pockets, ties and weapon retention.
function pouch(ids,col,position){
    const [m,h,s]=inks[col],triple=position==='chest'||position==='shoulder';
    both(ids,()=>{
        if(position==='shoulder'){line(8,12,24,4,ink,4);line(9,13,25,5,m,2)}
        else{panel(4,9,24,5,m,h,s);dash(13,11,6,gold)}
        for(let x of triple?[5,13,21]:[8]){
            const w=triple?7:16;
            panel(x,11,w,15,m,h,s);panel(x,10,w,7,m,h,s);dash(x+(w>>1)-1,15,2,gold);
        }
    },()=>{
        const [x,y]=({leg:[9,18],chest:[13,12],shoulder:[10,10],belt:[9,17]})[position];
        if(position==='shoulder')line(11,11,18,16,h,2);
        if(position==='leg')dash(x+2,y+5,5,ink);
        if(position==='belt')dash(12,18,9,s);
        if(triple){for(let i=0;i<3;i++){tile(x+i*3,y,3,5,m);dash(x+i*3,y+1,2,h)}}
        else{panel(x,y,6,6,m,h,s);dash(x+1,y+2,4,h);dash(x+2,y+3,1,gold)}
    });
}
batch(pouch,[['legrig','steel','leg'],['ammo_satchel_leg mag_satchel_leg','clay','leg'],['chestpouch','night','chest'],['shoulder_pouch','steel','shoulder'],
 ['leather_pouch','clay','belt'],['ragpouch','stone','belt'],['dump_pouch','forest','belt'],['ammo_pouch','sand','belt'],['grenade_pouch power_armor_grenadebandolier','pine','chest']]);
function carrier(id,col,shape){
 const [m,h,s]=inks[col];
 both(id,()=>{
    const loop=shape==='ring';
    line(6,8,22,19,ink,6);line(7,9,23,20,m,4);line(7,9,23,20,h);
    if(loop){oval(17,19,8,8,ink);oval(17,19,7,7,silver);oval(17,19,5,5,ink);oval(17,19,4,4,deep);tile(14,8,5,6,m)}
    else{line(8,24,18,7,ink,6);line(9,25,19,8,m,4);line(10,24,20,7,h);dash(15,11,6,s);dash(16,12,4,gold)}
 },()=>{
    let [x,y]=({ring:[11,18],boot:[9,24],wrist:[9,14],shoulder:[12,10],back:[7,11]})[shape];
    if(shape==='ring'){tile(x,y,5,6,silver);r(x+1,y+1,3,4,deep);dash(x+1,y,3,m)}
    else{
        if(shape==='shoulder'||shape==='back')line(12,18,19,10,h);
        let wide=shape==='back'?4:2,len=shape==='back'?8:3;
        line(x,y+len,x+len,y,ink,wide+1);line(x+1,y+len,x+len+1,y,m,wide);dash(x+len,y+1,3,h);
    }
 });
}
batch(carrier,[['axe_ring','clay','ring'],['wristsheath wristholster','clay','wrist'],['bootsheath bootstrap','night','boot'],['baldric_holster baldric','clay','shoulder'],['back_holster bholster','night','back']]);
function crossed(ids,col,knife=false){
    const [m,h,s]=inks[col];
    both(ids,()=>{
        line(3,20,21,3,ink,8);line(4,21,22,4,m,6);
        for(let i=0;i<5;i++){
            const x=3+i*4,y=20-i*4;
            line(x,y,x+6,y+6,ink,3);line(x+1,y,x+6,y+5,knife?silver:amber,2);dash(x+1,y+1,2,h);
        }
    },()=>{line(11,17,19,9,ink,3);line(12,17,20,9,m,2);for(let x=12;x<20;x+=2)line(x,28-x,x+2,30-x,knife?silver:gold)});
}
crossed('bandolier_knife','clay',true);crossed('bandolier_rifle','night');crossed('torso_bandolier_shotgun','brick');
batch(holster,[['fireman_belt','sun','belt'],['belt_magazine','night','ammo'],['sholster','clay','holster'],['XL_holster','steel','holster'],['spearsling bow_sling','sand','sheath'],['bscabbard','clay','sheath']]);
for(let [name,col] of [['black','night'],['orange','sun'],['green','forest'],['blue','denim'],['white','linen'],['yellow','sand'],['brown','clay'],['obi','steel']]){
 const [m,h,s]=inks[col];
 both(name==='obi'?'obi_gi':'judo_belt_'+name,()=>{
    oval(16,13,12,6,ink);oval(16,13,11,5,m);oval(16,13,9,3,deep);
    for(let d of [-1,1]){line(14,14,14+d*7,23,ink,5);line(15,15,15+d*7,24,m,3);line(15,15,15+d*7,24,h)}
    panel(5,14,22,6,m,h,s);tile(13,13,6,7,m);
 },()=>{r(12,17,9,3,s);dash(13,17,7,h);line(17,18,15,21,m,2);line(17,18,19,21,h)});
}
batch(bag,[
 ['briefcase','clay','case'],['suitcase_l suitcase_m','steel','case'],['boxpack','sand','pack'],['runner_bag','forest','sling'],['swag_bag','sand','sling'],
 ['plastic_shopping_bag','linen','shop'],['personal_gobag gobag','brick','pack'],['travelpack','denim','pack'],['bigback','pine','pack'],
 ['petpack','sea','pack',(a,m,h,s)=>{if(a)tile(5,10,5,5,s);else{panel(10,9,12,11,m,h,s);tile(12,10,8,8,deep);for(let x=13;x<20;x+=2)r(x,10,1,8,slate)}}],
 ['solarpack','night','pack',(a)=>{if(a)tile(5,10,5,9,teal);else{tile(9,10,14,13,slate);for(let i=0;i<3;i++)for(let j=0;j<2;j++)tile(10+j*6,10+i*4,6,4,teal)}}],
 ['quiver_birchbark quiver_large_birchbark','sand','tall'],['quiver_atlatl','clay','tall'],
 ['ammo_satchel','clay','sling'],['survivor_pack','forest','pack'],['survivor_rucksack','clay','pack'],['survivor_duffel_bag','forest','duffel']
]);
for(let [id,col] of [['basket_laundry','sea'],['straw_basket','sand']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    oval(16,13,8,10,ink);oval(16,13,7,9,h);oval(16,13,6,8,deep);
    poly(ink,3,11,29,11,25,27,7,27);poly(m,5,12,27,12,24,26,8,26);dash(5,13,22,h);
    for(let x=9;x<25;x+=3)r(x,15,1,10,s);
    for(let y=16;y<25;y+=3)dash(8,y,16,h);
 },()=>{tile(7,14,6,8,m);panel(5,17,11,8,m,h,s);dash(6,20,9,h);dash(6,22,8,h)})
}
both('bindle',()=>{
 line(4,26,24,4,ink,4);line(5,27,25,5,'#c58a59',2);
 oval(17,18,8,7,ink);oval(17,18,7,6,silver);poly(silver,12,13,19,8,23,15);line(18,15,14,20,slate);dash(17,11,4,gold);
},()=>{line(5,5,19,12,ink,3);line(6,6,20,13,'#c58a59');oval(9,11,6,5,ink);oval(9,11,5,4,silver);dash(6,9,5,bone)});
for(const [id,col,large] of [['small_scuba_tank','smoke',false],['scuba_tank','sun',true]]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    for(let x of large?[6,17]:[11]){
        tile(x+2,3,6,6,slate);dash(x+1,3,7,red);oval(x+4,11,5,5,ink);oval(x+4,11,4,4,m);
        panel(x,10,10,18,m,h,s);for(let y of [13,22])dash(x,y,10,ink)
    }
 },()=>{panel(5,9,6,large?15:11,m,h,s);dash(6,8,4,red);dash(5,15,6,ink);trail(s,8,9,13,7,17,8)});
}
for(const [id,col,pos] of [['power_armor_frame','steel','frame'],['power_armor_back_hardpoint','smoke','back'],['power_armor_leg_hardpoint','night','leg']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    for(let x of [6,20])panel(x,5,6,22,m,h,s);
    for(let y of [8,20])panel(9,y,14,5,m,h,s);
    if(pos!=='frame')panel(11,11,10,9,slate,teal,deep);
 },()=>{
    let x=pos==='leg'?9:4,y=pos==='leg'?18:9;
    for(let dx of [0,5])tile(x+dx,y,3,pos==='leg'?7:13,m);dash(x,y+2,8,h);dash(x,y+6,8,s);
    if(pos!=='frame')tile(x+1,y+1,6,6,h);
 });
}
for(const [ids,col] of [['super_ballistic_plate','sea'],['steel_ballistic_plate','smoke'],['hard_ballistic_plate','steel'],['scrap_ballistic_plate','stone']]){
 const [m,h,s]=inks[col];
 both(ids,()=>{panel(8,6,16,21,m,h,s);dash(11,19,9,teal);dash(12,22,7,silver);tile(14,9,5,4,h)},
    ()=>{tile(14,11,6,6,m);dash(15,12,4,h);dash(16,15,3,s)})
}
for(const [part,col,location] of [
 ['armguard_hard','night','arm'],['armguard_lightplate','smoke','arm'],['vambrace_larmor armguard_larmor','clay','arm'],['armguard_bone','linen','arm'],['armguard_scute','forest','arm'],
 ['legguard_hard','night','leg'],['legguard_metal legguard_lightplate','smoke','leg'],['greaves_bone','linen','leg'],['legguard_bronze','sun','leg'],
 ['arm_warmers','grape','arm'],['leg_warmers','grape','leg'],['chainmail_arms','steel','arm']
]){
 const [m,h,s]=inks[col],leg=location==='leg';
 both(part,()=>{
   for(let x of [6,17]){
        panel(x,leg?4:7,9,leg?23:18,m,h,s);for(let y of [11,20])dash(x+1,y,7,s);dash(x+2,14,5,h);dash(x+2,15,5,s);
        if(leg)dash(x+2,8,5,h);
   }
 },()=>{
    if(leg){for(let x of [10,18]){panel(x,21,5,7,m,h,s);dash(x+1,25,3,h)}}
    else{panel(8,12,5,6,m,h,s);dash(9,14,3,h);dash(20,15,2,m)}
 });
}
for(const [id,col,kind] of [
 ['shield_spiked','night','round'],['shield_welded','smoke','plate'],
 ['shield_leather','clay','round'],['shield_leather_large','clay','large'],['shield_banded','steel','round'],['shield_banded_large','steel','large'],
 ['shield_wooden','sand','round'],['shield_wooden_large','sand','large'],['shield_ballistic','forest','plate'],['shield_ballistic_large','pine','plate'],['shield_riot','sea','clear']
]){
 const [m,h,s]=inks[col];
 const plate=kind==='plate'||kind==='clear';
 both(id,()=>{
    if(id==='shield_welded'){
        panel(6,3,20,26,m,h,s);
        for(let y of [4,12,20]){
            panel(5,y,22,8,m,h,s);dash(7,y+3,2,s);dash(23,y+3,2,s)
        }
    }else if(plate){panel(6,3,20,26,m,h,s);tile(8,7,16,7,deep);dash(10,9,11,teal);line(10,11,12,9,cold);dash(9,18,14,h);dash(9,20,14,s)}
    else{
        let rr=kind==='round'?11:14;
        oval(16,16,rr,rr,ink);oval(16,16,rr-1,rr-1,h);oval(16,16,rr-3,rr-3,m);
        for(let x of [12,16,20])r(x,9,1,14,s);
        oval(16,16,4,4,ink);oval(16,16,3,3,silver);dash(14,15,4,cold);
        if(id==='shield_spiked')for(let [x,y] of [[9,13],[21,13],[10,21],[19,21],[15,16]]){
            poly(ink,x-2,y+2,x+2,y-6,x+3,y+1);
            line(x,y,x+2,y-4,bone);
        }
    }
 },()=>{
    if(id==='shield_welded'){
        for(let y of [10,15,20]){panel(5,y,11,6,m,h,s);dash(7,y+2,1,s);dash(13,y+2,1,s)}
    }else if(plate){panel(5,10,11,16,m,h,s);tile(6,12,9,5,teal);dash(7,13,7,cold)}
    else{let radius=kind==='round'?5:7;oval(10,17,radius,radius,ink);oval(10,17,radius-1,radius-1,m);dash(8,14,5,h);bead(10,17,silver);
        if(id==='shield_spiked')for(let y of [14,18,20])line(12,y,16,y-2,bone)}
 })
}


// Jewelry has deliberately small actor footprints. Color a single gem or
// clasp, allowing an earring to survive on a covered ear at normal zoom.
const metals={gold:[gold,bone,amber],silver:[silver,cold,slate],platinum:[cold,bone,teal],copper:['#d58256','#ffd18e','#864a3b']};
function jewel(id,material,where,gem=null){
 const [m,h,s]=metals[material],p=gem||m;
 const compact = ["ear","ring","pin","bracelet"].includes(where);
 const draw = () => {
    if(where==='ear'||where==='cuff'){
        for(let x of (where==="ear"?[11,21]:[9,23])){
            if(where==='cuff'){
                line(x-1,7,x+1,21,ink,4);line(x,8,x+2,22,m,2);tile(x-1,20,8,5,s);
                panel(x-5,7,11,10,m,h,s);tile(x-2,9,5,5,p);
            }else{
                bead(x,11,m);r(x,12,1,4,h);
                oval(x,17,4,5,ink);oval(x,17,3,4,m);oval(x,17,2,3,deep);dash(x-1,20,3,h);
                if(gem)bead(x,17,p)
            }
        }
    }else if(where==='ring'||where==='bracelet'){
        const width=where==='ring'?5:9;
        oval(16,16,width,6,ink);oval(16,16,width-1,5,m);
        oval(16,16,width-2,3,ink);oval(16,16,width-3,2,deep);
        dash(14,11,5,h);dash(14,21,5,s);
        if(gem){tile(13,8,7,6,p);dash(14,9,3,bone)}
    }else if(where==='pin'){
        line(11,21,20,12,ink,3);line(11,21,20,12,m);line(12,22,21,13,h);
        oval(20,12,4,4,ink);oval(20,12,3,3,p);dash(18,11,3,h);dash(19,14,3,s);
    }else if(where==='grill'){
        poly(ink,4,9,15,13,28,9,28,20,16,25,4,20);
        for(let j=0;j<6;j++){let x=j*4+4,y=10+Math.min(j,5-j)*2;panel(x,y,5,10,m,h,s);dash(x+1,y+4,3,p)}
    }else{
        const pendant=where==='locket'||where==='medal';
        for(let i=0;i<20;i++){
            const a=i*Math.PI/10,x=Math.round(16+11*Math.cos(a)),y=Math.round((pendant?13:16)+8*Math.sin(a));
            if(id==='bead_necklace'||id==='pearl_collar')bead(x,y,id==='bead_necklace'?[teal,gold,red][i%3]:m);
            else{tile(x-1,y-1,4,4,m);dash(x,y,2,h)}
        }
        if(pendant){oval(16,22,6,6,ink);oval(16,22,5,5,m);oval(16,22,4,4,s);oval(16,22,3,3,p);dash(14,20,4,h)}
        if(where==='medal'){line(6,5,13,16,ink,5);line(7,6,14,17,red,3);line(22,5,15,16,ink,5);line(23,6,16,17,slate,3)}
    }
 };
 if(compact) add(id,()=>{oval(16,22,where==="ring"?5:8,1,"#08192272");draw()});
 else ground(id,draw);
 worn(id,()=>{
    if(where==='ear'){r(14,6,1,3,m);dash(14,8,2,p);dash(14,6,1,h)}
    else if(where==='cuff'){dash(9,16,3,s);dash(10,16,1,p);dash(21,15,1,p)}
    else if(where==='ring'){dash(11,17,2,s);dash(11,17,1,p)}
    else if(where==='bracelet'){dash(9,15,4,m);dash(10,15,1,p);dash(11,15,1,h)}
    else if(where==='pin'){line(13,4,16,2,m);dash(15,2,2,p)}
    else if(where==='grill'){dash(19,7,3,s);dash(20,7,2,p)}
    else{trail(m,14,10,17,13,19,10);if(where==='locket'||where==='medal'){r(16,13,3,3,s);dash(16,13,2,h);dash(17,14,1,p)}}
 });
}
for(let material of Object.keys(metals))for(let where of ['ear','ring','bracelet','pin','necklace','locket']){
    jewel(material+'_'+(where==='pin'?'hairpin':where),material,where);
}
for(let args of [
 ['gold_chain','gold','necklace'],['diamond_ring ring_engagement','gold','ring',blue],['ring_signet','gold','ring',rust],
 ['ring_wedding','gold','ring'],['ring_purity','silver','ring'],['silver_medal','silver','medal'],['bronze_medal','copper','medal'],['gold_medal','gold','medal'],
 ['cufflinks','silver','cuff'],['cufflinks_intricate','silver','cuff',slate],['blue_topaz_platinum_cufflinks','platinum','cuff',teal],
 ['diamond_platinum_earring','platinum','ear',blue],['blue_topaz_platinum_earring','platinum','ear',teal],['ear_spool','copper','ear',rust],
 ['bead_ear','gold','ear',red],['bead_necklace','gold','necklace'],['pearl_collar','platinum','necklace'],['bracelet_friendship','copper','bracelet',teal],
 ['hairpin','copper','pin'],['barrette','silver','pin',red],['fc_hairpin','gold','pin','#dd91a8'],
 ['diamond_dental_grill','silver','grill',blue],['gold_dental_grill','gold','grill'],['platinum_dental_grill','platinum','grill'],
 ['small_relic','gold','locket',pine]
])jewel(...args);
for(let [id,col] of [['diamond_platinum_tiara','platinum'],['crown_golden','gold']]){
 const [m,h,s]=metals[col];
 both(id,()=>{
    panel(4,17,24,8,m,h,s);
    for(let i=0;i<5;i++){let x=6+i*5,y=6+Math.abs(2-i)*3;poly(ink,x-3,19,x,y,x+3,19);poly(m,x-2,18,x,y+1,x+2,18);bead(x,y,col==='gold'?red:teal)}
    dash(8,20,16,h);
 },()=>{dash(12,3,11,s);dash(13,2,9,m);for(let x of [13,16,19])r(x,1,1,3,h);dash(16,0,2,col==='gold'?red:teal)});
}
for(let [id,col] of [['badge_deputy','gold'],['badge_swat','silver'],['badge_detective','platinum'],['badge_IRS','silver'],['badge_cybercop','copper'],['badge_doctor','silver'],['badge_marshal','gold'],['badge_foodkid','copper']]){
 const [m,h,s]=metals[col];
 both(id,()=>{
    if(id==='badge_doctor'||id==='badge_IRS'){
        panel(6,6,20,20,m,h,s);tile(13,4,6,5,deep);r(10,12,6,7,slate);for(let y of [12,15,18])dash(17,y,5,deep);
        if(id==='badge_doctor'){r(11,13,2,5,red);dash(10,15,5,red)}
    }else{
        poly(ink,16,3,20,8,28,9,25,16,27,23,19,23,16,29,12,23,5,23,7,16,4,9,12,8);
        poly(m,16,5,19,10,26,10,23,16,25,22,18,21,16,27,13,21,7,22,9,16,6,10,13,10);
        oval(16,16,6,6,s);oval(16,16,5,5,h);oval(16,16,4,4,id==='badge_swat'?deep:slate);dash(13,14,6,m);dash(14,17,4,h);
    }
 },()=>{tile(14,11,4,5,m);dash(15,12,2,h);dash(15,14,1,s);if(id==='badge_doctor')dash(15,13,2,red)});
}
for(let [id,col,location] of [['tieclip','silver','tie'],['collarpin','gold','collar'],['jade_brooch','gold','chest']]){
 const [m,h,s]=metals[col];
 both(id,()=>{
    line(5,19,23,9,ink,4);line(6,20,24,10,m,2);line(8,22,26,12,h);
    if(location==='chest'){oval(15,16,7,7,ink);oval(15,16,6,6,gold);oval(15,16,5,5,pine);dash(12,14,5,moss)}
    else bead(21,11,s);
 },()=>{let y=location==='tie'?14:11;dash(15,y,4,m);dash(16,y,1,location==='chest'?pine:h)});
}
for(let [id,col] of [['tie_skinny','night'],['tie_clipon','denim'],['tie_necktie','pine'],['tie_bow','brick']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    if(id==='tie_bow'){for(let x of [4,17])panel(x,10,11,12,m,h,s);panel(12,12,8,8,m,h,s);return}
    let width=id==='tie_skinny'?3:5;
    poly(ink,14,8,18,8,16+width,24,16,29,16-width,24);poly(m,15,8,17,8,15+width,24,16,27,17-width,24);
    line(14,18,17,16,h);line(14,22,18,19,h);panel(11,4,10,7,m,h,s);dash(13,7,5,h);
    if(id==='tie_clipon'){tile(9,5,3,5,silver);tile(20,5,3,5,silver)}
 },()=>{
    dash(16,10,5,m);if(id!=='tie_bow'){r(17,10,2,7,m);dash(17,12,2,h);dash(17,15,2,h);dash(17,16,1,s)}
    else{r(16,10,5,2,m);dash(18,10,1,h)}
 });
}
for(let [id,col] of [['fur','sand'],['leather','night'],['faux_fur','clay']]){
 const [m,h,s]=inks[col];
 both(id+'_cat_ears',()=>{
    trail(ink,5,21,9,16,22,16,26,21);trail(m,5,22,9,17,22,17,26,22);
    for(let x of [8,22]){poly(ink,x-5,19,x-3,6,x+6,17);poly(m,x-4,18,x-2,8,x+5,16);poly(red,x-2,16,x-1,11,x+3,16)}
 },()=>{for(let x of [12,19]){poly(ink,x-1,5,x,0,x+5,5);poly(m,x,4,x+1,1,x+4,4)}dash(14,3,6,h)});
 both(id+'_cat_tail',()=>{
    for(let [x,y,a,b] of [[21,8,25,17],[25,17,19,25],[19,25,9,24],[9,24,5,15],[5,15,12,11]])line(x-2,y-2,a-2,b-2,ink,6);
    for(let [x,y,a,b] of [[21,8,25,17],[25,17,19,25],[19,25,9,24],[9,24,5,15],[5,15,12,11]])line(x-1,y-1,a-1,b-1,m,4);
    dash(10,11,4,h);
 },()=>{line(11,19,5,23,m,2);line(5,23,2,17,m,2);dash(2,17,2,h)});
 both(id+'_collar',()=>{oval(16,16,13,7,ink);oval(16,16,12,6,m);oval(16,15,10,4,deep);panel(4,17,24,6,m,h,s);bead(16,23,gold)},()=>{dash(13,9,7,m);dash(17,10,2,gold)});
}
both('holy_symbol_wood',()=>{trail(ink,4,7,16,16,28,7);trail(gold,4,6,16,15,28,6);box(13,10,6,18,'clay');box(8,14,16,6,'clay');dash(10,16,12,amber)},()=>{trail(amber,14,10,17,13,19,10);r(17,13,1,4,amber);dash(16,14,3,silver)});
batch(watch,[['sf_watch','sun'],['platinum_watch','linen'],['wrist_comp_budget','smoke'],['rad_monitor','forest']]);


// Neck-worn instruments and carried tools. Ground lenses point at the
// viewer. At the actor scale keep the two barrels clear of the arm.
both('binoculars',()=>{
    panel(9,10,15,10,slate,teal,deep);
    for(let x of [9,22]){
        panel(x-4,6,8,14,deep,slate,ink);
        oval(x,20,6,6,ink);oval(x,20,5,5,slate);oval(x,20,4,4,deep);oval(x,19,3,3,teal);dash(x-2,17,4,cold);
    }
    dash(14,14,4,silver);
},()=>{
    trail(slate,13,10,16,14,19,10);
    for(let x of [15,19]){tile(x,13,4,5,slate);dash(x+1,16,2,blue)}
});
both('stethoscope',()=>{
    for(let d of [1,-1]){
        line(12+d*4,6,12+d*6,11,ink,3);line(12+d*6,11,12,17,ink,3);
        line(13+d*4,7,13+d*6,12,silver,1);line(13+d*6,12,13,18,cold);
        bead(13+d*4,7,teal);
    }
    trail(ink,13,18,13,25,22,25,24,19);trail(blue,14,18,14,24,21,24,23,19);
    oval(23,15,5,5,ink);oval(23,15,4,4,silver);oval(23,15,3,3,slate);dash(21,13,4,cold);
},()=>{trail(ink,14,10,14,15,17,17,20,15,19,10);trail(silver,14,10,14,14,17,16,19,14,19,10);tile(18,13,4,4,teal);dash(19,14,2,cold)});
both('whistle',()=>{
    trail(ink,6,7,16,17,26,7);trail(amber,6,6,16,16,26,6);
    line(12,21,22,12,ink,6);line(13,22,23,13,silver,4);line(13,22,23,13,cold);
    oval(12,21,6,6,ink);oval(12,21,5,5,silver);oval(12,21,3,3,slate);dash(9,18,5,cold);tile(18,15,5,4,deep);
},()=>{trail(amber,14,10,17,14,19,10);r(16,13,3,4,ink);dash(17,14,2,cold);dash(16,15,2,silver)});
both('mouthpiece',()=>{
    for(let [width,col] of [[7,ink],[5,gold],[2,bone]]) {
        const d=(7-width)/2;
        for(let x of [5,19])line(x+d,7+d,x+d,16+d,col,width);
        line(5+d,16+d,12+d,20+d,col,width);line(19+d,16+d,12+d,20+d,col,width);
    }
},()=>{dash(19,7,4,amber);dash(20,7,2,gold)});
both('clown_nose',()=>{oval(16,16,10,10,ink);oval(16,16,9,9,rust);oval(15,15,8,8,red);dash(10,10,5,bone);dash(10,11,3,amber)},()=>{oval(22,6,2,2,rust);oval(22,6,1,1,red);dash(21,5,2,bone)});
both('attached_ear_plugs_off',()=>{trail(ink,7,11,7,24,16,27,24,23,24,10);trail(silver,8,11,8,23,16,26,23,22,23,10);for(let x of [4,20]){box(x,6,8,10,'sun');dash(x+2,9,4,bone)}},()=>{trail(slate,13,6,12,11,16,12);dash(15,12,2,gold)});
both('veil_wedding',()=>{
    poly(ink,11,6,21,6,29,28,3,28);poly('#b6d0cac0',12,6,20,6,27,26,5,26);
    for(let x of [6,12,18,24])line(16,8,x,25,blue);
    panel(9,5,14,5,silver,cold,teal);
    for(let x=5;x<29;x+=3)dash(x,26,2,cold);
},()=>{
    poly('#d6eae396',12,2,17,2,13,19,5,19);line(12,3,5,18,cold);dash(12,1,8,cold);dash(6,18,7,blue);
});
both('corset',()=>{
    poly(ink,6,6,26,6,23,16,26,25,6,25,9,16);poly('#492e3d',8,7,24,7,21,16,24,24,8,24,11,16);
    for(let y=9;y<21;y+=3){line(13,y,18,y+3,amber);line(18,y,13,y+3,'#dc97a2')}
    dash(8,7,16,'#dd91a8');dash(8,23,16,'#dd91a8');
},()=>{r(13,12,7,6,'#492e3d');dash(13,12,7,'#dd91a8');trail(amber,16,13,18,14,16,15,18,16)});
both('leotard',()=>{
    for(let x of [8,19])panel(x,6,5,10,'#905e7d','#dda3b7','#4f364f');
    poly(ink,7,11,25,11,23,19,18,26,14,26,9,19);poly('#905e7d',8,12,24,12,22,19,17,25,15,25,10,19);
    dash(10,13,11,'#dda3b7');dash(11,17,10,'#4f364f')
},()=>{patch(12,10,'  H  H/  HMMMHI/ ISMMMMSI/ ISMMMMSI/ ISMMMMSI/  MMMMMS/  MHHMMS/  MMMMMS/  SMMMMS/  SMMMS/   SMS', 'grape')});
for(let [ids,col] of [
 ['blanket','sand'],['down_blanket','linen'],['afs_quilt','grape'],['afs_quilt_patchwork','brick'],['sheet','smoke'],['tarp','steel'],['electric_blanket electric_blanket_on','pine'],['sleeping_bag','forest'],['towel','sea'],['towel_wet','steel']
]){
 const [m,h,s]=inks[col],towel=ids.startsWith('towel');
 both(ids,()=>{
     panel(5,6,22,20,m,h,s);dash(7,21,17,h);dash(8,19,16,h);r(20,8,2,12,s);
     if(ids.includes('quilt'))for(let x of [7,13,19])for(let y of [8,14,20])tile(x,y,6,5,h);
     if(ids==='towel_wet'){stamp([' u  u','utu t',' t'],12,22)}
     if(ids==='sleeping_bag'){oval(16,10,10,7,ink);oval(16,10,9,6,s);dash(9,11,14,h)}
 },()=>{
     if(towel){r(12,14,8,9,m);dash(12,14,8,h);dash(12,20,8,h);dash(12,22,8,s);r(18,15,1,6,s)}
     else{
         poly(ink,10,8,20,8,24,28,6,28);poly(m,11,9,19,9,23,27,7,27);
         line(12,9,9,25,h);line(18,10,20,25,s);dash(9,24,13,h);dash(9,26,13,s);
         if(ids.includes('quilt'))for(let x of [11,15,19])for(let y of [13,17,21])tile(x,y,3,3,ids.includes('patchwork')?teal:h);
     }
 });
}
worn('sleeping_bag_roll',()=>{panel(2,17,12,7,pine,moss,'#354c46');oval(12,20,3,3,ink);oval(12,20,2,2,pine);dash(11,19,2,moss);r(6,17,1,6,ink)});
for(let [id,col] of [['acoustic_guitar','sand'],['guitar_electric','red']]){
 const [m,h,s]=inks[col];
 both(id,()=>{
    oval(11,21,8,8,ink);oval(11,21,7,7,m);oval(16,16,6,6,ink);oval(16,16,5,5,m);
    if(id==='guitar_electric'){poly(m,9,14,10,8,16,16,24,20,19,23);tile(10,18,7,5,cold)}
    else{oval(14,18,4,4,ink);oval(14,18,3,3,s)}
    line(15,14,25,4,ink,5);line(16,15,26,5,'#805641',3);line(9,23,27,5,h);dash(7,24,5,s);tile(23,3,6,6,s);dash(25,4,3,gold);
 },()=>{
    line(10,16,2,5,ink,3);line(11,17,3,6,'#be8553');oval(10,20,5,5,ink);oval(10,20,4,4,m);
    oval(9,17,3,3,m);dash(7,17,4,h);dash(9,21,3,s);line(12,17,20,11,h)
 });
}
both('harmonica_holder',()=>{trail(silver,6,15,6,23,16,27,26,23,26,15);box(4,10,24,9,'steel');for(let x=7;x<26;x+=3)r(x,13,1,3,ink)},()=>{line(14,10,22,10,slate);tile(19,7,7,4,silver);dash(21,9,4,deep)});
for(const id of ['tuba','saxophone']){
 let big=id==='tuba';
 both(id,()=>{
    for(let [w,color] of [[5,ink],[3,amber],[1,gold]]){
        let d=(5-w)/2;
        line(10+d,6+d,8+d,21+d,color,w);line(8+d,21+d,13+d,24+d,color,w);line(13+d,24+d,20+d,21+d,color,w);line(20+d,21+d,20+d,11+d,color,w);
    }
    for(let y of [10,14,18])dash(13,y,big?7:3,gold);
    if(big){poly(ink,13,4,30,4,24,18,20,18);poly(gold,14,5,29,5,23,17,21,17);oval(21,5,9,3,ink);oval(21,5,8,2,amber)}
    else{line(8,5,15,6,slate,2);oval(22,12,5,3,ink);oval(22,12,4,2,gold)}
 },()=>{line(10,13,11,20,amber,2);trail(gold,10,14,10,20,16,22,17,16);oval(17,15,big?4:2,big?3:1,gold);dash(15,14,4,bone)});
}
both('bagpipes',()=>{
    for(let x of [9,14,19]){line(x,4,x+2,16,ink,3);line(x+1,5,x+3,16,silver);dash(x,5,3,gold)}
    oval(16,20,11,7,ink);oval(16,20,10,6,rust);
    for(let i of [10,15,20])r(i,15,1,10,deep);for(let j of [17,21,24])dash(8,j,16,slate);
},()=>{oval(11,16,5,4,rust);for(let x of [6,8,10]){r(x,5,1,9,ink);dash(x,6,1,gold)}dash(7,16,8,slate)});
for(const id of ['rx11_stimpack','dimensional_anchor']){
    let disc=id==='dimensional_anchor';
    both(id,()=>{
        line(5,4,24,24,ink,4);line(5,24,24,4,ink,4);line(6,5,25,25,slate);line(6,25,25,5,slate);
        if(disc){oval(16,16,10,10,ink);oval(16,16,9,9,silver);oval(16,16,7,7,slate);dash(12,10,9,blue)}
        else{box(7,9,18,14,'steel');box(10,8,6,16,'linen');tile(17,12,6,5,red);dash(11,12,4,red)}
    },()=>{line(12,11,19,17,slate,2);line(19,10,13,17,slate,2);if(disc){oval(16,14,4,4,ink);oval(16,14,3,3,silver)}else{panel(14,11,6,7,slate,teal,deep);dash(15,13,4,red)}});
}


// Small specialist equipment worn at the edge of the silhouette.
both('bandolier_wrist',()=>{
    box(5,10,22,13,'night');
    for(let x=7;x<26;x+=4){tile(x,8,4,14,amber);r(x+1,9,2,3,gold);dash(x+1,20,2,bone)}
    dash(6,15,20,deep);
},()=>{tile(8,14,6,4,deep);for(let x of [9,11,13])r(x,14,1,4,amber)});
both('cowl_wool',()=>{
    oval(16,17,12,9,ink);oval(16,17,11,8,slate);oval(16,14,10,6,teal);oval(16,14,8,4,deep);
    for(let x=8;x<=24;x+=3)r(x,20,1,4,teal)
},()=>{r(12,7,10,4,slate);dash(13,7,9,teal);dash(13,9,8,deep);dash(16,8,6,blue)});
both('blindfold',()=>{
    line(6,16,2,23,ink,3);line(24,16,30,22,ink,3);box(4,11,24,10,'night');dash(7,15,10,slate)
},()=>{r(13,4,10,3,ink);dash(14,5,6,slate)});
both('welding_mask',()=>{
    oval(15,12,10,9,ink);oval(15,12,9,8,slate);box(7,6,20,22,'night');tile(9,10,16,9,deep);tile(11,11,12,6,pine);
    dash(12,12,9,teal);line(13,15,15,12,cold);dash(12,23,10,slate);bead(6,14,silver)
},()=>{r(11,4,7,2,slate);box(16,1,8,10,'night');tile(17,4,7,4,pine);dash(18,5,4,teal)});
both('case_violin',()=>{
    box(11,2,10,17,'night');oval(16,22,9,8,ink);oval(16,22,8,7,slate);oval(16,22,7,6,deep);dash(12,4,7,slate);
    tile(20,6,5,10,slate);dash(11,8,3,gold);dash(8,21,3,gold);dash(20,23,3,gold)
},()=>{box(8,2,4,14,'night');oval(8,16,4,6,ink);oval(8,16,3,5,slate);dash(7,16,4,gold);line(11,11,16,14,rust)});
both('saddlebag',()=>{
    box(10,5,12,9,'clay');
    for(let x of [2,16]){box(x,10,14,16,'clay');box(x,9,14,8,'sand');tile(x+5,13,4,9,rust);dash(x+6,15,2,gold)}
},()=>{box(6,13,6,9,'clay');box(11,14,6,9,'clay');for(let x of [7,12])dash(x,17,4,gold)});
both('pot_helmet',()=>{
    box(1,14,30,5,'night');box(5,8,22,15,'smoke');dash(4,22,24,bone);r(10,10,2,9,bone);r(20,10,3,11,slate)
},()=>{box(11,0,12,5,'smoke');dash(9,3,16,silver);dash(11,4,12,deep)});
function tieBelt(actor,m,h,s){
    if(actor){line(14,10,18,14,s);line(19,10,15,15,s);dash(12,16,9,ink);dash(12,17,9,deep);r(15,17,1,3,ink)}
    else{line(11,6,18,15,s,2);line(20,6,14,16,s,2);r(9,16,14,3,deep);line(17,18,14,22,ink,2)}
}
function scraps(a,m,h,s){
    if(a){panel(14,11,6,5,m,silver,s);r(16,15,3,2,rust);dash(15,13,3,s)}
    else for(let [x,y] of [[10,9],[15,11],[10,15],[16,17]]){panel(x,y,6,5,m,silver,s);dash(x+1,y+2,2,rust)}
}
batch(coverall,[
    ['armor_blarmor','clay','armor'],['armor_nomad','sand','suit',fabric],
    ['armor_scrapsuit','stone','armor',scraps],['lsurvivor_armor','pine','armor'],
    ['robofac_enviro_suit','steel','hazmat'],['sparkledogsuit','grape','animal'],['wool_suit','stone','suit',lapel]
]);
batch(jacket,[
    ['cuirass_scrap','stone','vest',scraps],['keikogi','linen','jacket',tieBelt],
    ['lame_foil','smoke','vest',double],['lame_saber','smoke','shirt',double],['snuggie','grape','coat',fabric]
]);
batch(pants,[['lsurvivor_pants','pine','cargo',knee],['zubon_gi','linen','long']]);
batch(shoes,[
    ['boots_scrap','stone',1,bootPlate],['sandal_armor','clay',0,bootPlate],
    ['cleats','night',0,(a,m,h,s)=>{
        if(a){dash(11,28,3,bone);dash(22,28,3,bone)}
        else for(let [x,y] of [[5,16],[14,9]])for(let i of [1,4,8,12])r(x+i,y+8,2,2,silver)
    }]
]);
batch(glove,[
    ['gauntlets_plarmor','clay',false,handMail],['gloves_cut_resistant','smoke',false,cuff],
    ['gloves_fur_fingerless','sand',true,handWrap]
]);
both('gauntlet_fencing_l',()=>{
    box(10,8,12,13,'linen');for(let x of [10,13,16,19])box(x,4+Math.abs(16-x)/3,3,9,'linen');
    box(7,12,5,7,'linen');box(9,18,14,10,'smoke');dash(12,20,9,bone)
},()=>{box(9,15,5,5,'linen');dash(9,15,5,slate)});
batch(hat,[
    ['helmet_corinthian','sun','hard',platehelm],['helmet_plarmor','clay','hard',platehelm],
    ['helmet_scrap','stone','hard',(a,m,h,s)=>{if(a){r(15,0,2,4,rust);dash(11,3,3,silver)}else{tile(14,11,7,9,silver);dash(16,14,4,rust);r(13,9,1,10,s)}}]
]);
batch(hood,[
    ['bondage_mask_zipped','night','mask',(a,m,h,s)=>{if(a)dash(18,7,4,silver);else{dash(11,19,10,silver);r(19,19,1,4,gold)}}],
    ['helmet_nomad','sand',null,hoodShell],['mask_cavalry_bronze','sun','hard'],
    ['helmet_skull','linen','hard',(a,m,h,s)=>{
        if(a){r(21,6,4,2,bone);r(22,7,1,2,h);dash(18,4,3,s)}
        else{tile(12,16,8,10,bone);tile(14,17,4,4,slate);for(let x of [11,14,17,20])r(x,23,1,4,h)}
    }]
]);
batch(pleats,[['skirt_armor','steel','skirt'],['skirt_armor_leather','clay','skirt']]);

finish(22);
