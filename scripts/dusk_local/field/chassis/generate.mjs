// Dusk installed vehicle components for Cataclysm: Fault Lines.
// Draw east-facing mounts, export north-facing art and corresponding paint masks.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
import { paintShatteredPane } from "../../vehicle_art.mjs";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out, { recursive: true });
let seed = 0,
    grid,
    ox = 0,
    oy = 0;
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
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
    for (let i = 0; i <= count; i++)
        r(x + ((X - x) * i) / count, y + ((Y - y) * i) / count, t, t, c);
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
                xs.push(
                    Math.round(p[i] + ((p[j] - p[i]) * (y - p[i + 1])) / (p[j + 1] - p[i + 1])),
                );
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
        for (let i = 0; i < row.length; i++)
            if (colors[row[i]]) r(x + i, y + j, 1, 1, colors[row[i]]);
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

const slip = "#354f5e",
    steel = "#537380",
    edge = "#99b2ac",
    wood = "#855843",
    walnut = "#4d3739",
    honey = "#d9a16d",
    cedar = "#ad7756";
function rotate(src, n) {
    let a = src;
    for (let j = 0; j < ((n % 4) + 4) % 4; j++)
        a = a[0].map((_, x) => a.map((row) => row[x]).reverse());
    return a;
}
const chassis = "#20404e",
    body = "#316575",
    lit = "#76abad",
    rim = "#173443",
    shadowEdge = "#0e2936";
function floorPan() {
    r(0, 0, 32, 32, rim);
    r(0, 0, 31, 31, chassis);
    dash(0, 0, 31, slip);
    r(0, 0, 1, 30, slip);
}
function roofLight() {
    r(0, 5, 32, 27, body);
    r(0, 4, 32, 3, rim);
    dash(0, 7, 32, lit);
    r(0, 28, 32, 4, shadowEdge);
    dash(0, 27, 32, steel);
}
function pane(x, y, w, h) {
    tile(x, y, w, h, "#153443");
    poly(
        "#265364",
        x + 2,
        y + 2,
        x + w - 2,
        y + 2,
        x + w - 2,
        y + 6,
        x + 4,
        y + h - 4,
        x + 2,
        y + h - 4,
    );
    line(x + 4, y + h - 6, x + w - 6, y + 3, "#3e7782", 2);
    line(x + 10, y + h - 5, x + w - 4, y + 6, "#3d6875");
}
function shatteredPane(x, y, w, h) {
    paintShatteredPane({ tile, poly, trail }, x, y, w, h);
}
function crack(x = 16, y = 16, radius = 12) {
    for (let i = 0; i < 7; i++) {
        const a = i * 0.9 + 0.1,
            ex = Math.round(x + radius * Math.cos(a)),
            ey = Math.round(y + (radius - 1) * Math.sin(a));
        trail(
            i % 2 ? edge : steel,
            x,
            y,
            Math.round(x + radius / 2 * Math.cos(a - 0.34)),
            Math.round(y + radius / 2 * Math.sin(a - 0.34)),
            ex,
            ey,
        );
    }
    oval(x, y, 4, 3, deep);
    dash(x - 2, y - 3, 5, silver);
}
const entries = [],
    masks = new Map(),
    art = new Map(),
    states = [];
const paint = new Map([
    ["#316575", "#f5947c"],
    ["#3b7480", "#f5947c"],
    ["#2a5565", "#d17d72"],
    ["#2d5564", "#d17d72"],
    ["#76abad", "#834962"],
    ["#173443", "#734b44"],
    ["#20404e", "#543d3f"],
    ["#47838e", "#66395b"],
]);
function save(cache, id, data) {
    const signature = data
        .flat()
        .map((c) => c || "_")
        .join("");
    if (!cache.has(signature)) {
        cache.set(signature, id);
        png(new URL(id + ".png", out), data);
    }
    return cache.get(signature);
}

const registered=new Set(),files=new Set();
function list(ids){return typeof ids==="string"?ids.split(" "):ids}
function part(names,draw,paintable=false,opening=false){
    const ids=list(names),stem="chassis_"+ids[0].toLowerCase().replaceAll(/[^a-z0-9_]+/g,"_");
    if(files.has(stem))throw Error(stem);
    files.add(stem);
    for(const k of ids){
        if(!k||registered.has(k))throw Error("Duplicate key "+k);
        registered.add(k)
    }
    const rows=[];
    for(const state of opening?["intact","open","broken"]:["intact","broken"]){
        grid=blank(32,32);seed=hash(stem);
        draw(state==="broken",state==="open");
        const pixels=rotate(grid,-1),name=stem+"_"+state;
        if(!pixels.flat().some(Boolean))throw Error("Empty "+name);
        const row={id:state,fg:save(art,name,pixels)};
        if(row.fg===name)states.push(grid);
        if(paintable){
            const mask=pixels.map(row=>row.map(c=>paint.get(c)??"#000000"));
            if(mask.flat().every(c=>c==="#000000"))throw Error("No tint for "+name);
            row.masks=[{type:"tint",fg:save(masks,stem+"_tint_"+state,mask)}]
        }
        rows.push(row);
    }
    const [base,...additional_tiles]=rows;
    if(rows.some((r,i)=>i>0&&r.fg===base.fg))throw Error("Missing state "+stem);
    const keys=ids.map(k=>"vp_"+k);
    entries.push({...base,id:keys.length===1?keys[0]:keys,rotates:true,multitile:true,additional_tiles});
}
function tear() {
    poly(ink, 6, 7, 17, 12, 24, 8, 19, 19, 25, 26, 12, 24, 9, 18);
    trail(cedar, 6, 7, 10, 13, 15, 15, 11, 21, 17, 25);
    trail(steel, 24, 8, 18, 16, 21, 22);
    dash(14, 19, 4, walnut);
}
function ribbed() {
    r(0, 0, 32, 32, body);
    for (let y of [6, 15, 24]) {
        dash(0, y, 32, "#2a5565");
        dash(0, y + 1, 32, "#3b7480");
    }
}

const flipX=()=>{grid=grid.map(row=>row.reverse())};
const flipY=()=>{grid.reverse()};
const turn=(n=1)=>{grid=rotate(grid,n)};
function corners(id){
    if(/_(sw|se)(_|$)/.test(id)||id.endsWith("_rear"))flipX();
    if(/_(ne|se)(_|$)/.test(id)||id.endsWith("_right"))flipY();
}
function cut(x=16,y=16){
    trail(ink,x-6,y-6,x-2,y-1,x+2,y-2,x+4,y+5);
    trail(cedar,x-7,y-5,x-3,y,x+1,y-1,x+3,y+6);
    r(x-3,y-2,6,5,ink);dash(x-2,y+2,3,steel)
}
function bolt(x,y){
    r(x-1,y-1,3,3,ink);dash(x-1,y-1,2,edge);dash(x,y,1,steel)
}
function four(x=4,y=4){
    for(const u of [x,31-x])for(const v of [y,31-y])bolt(u,v)
}
function conduit(x,y,X,Y,mid=steel,high=edge){
    line(x-1,y-1,X-1,Y-1,ink,5);line(x,y,X,Y,mid,3);line(x,y,X,Y,high)
}
function drum(x,y,d,c=steel,h=edge,s=deep){
    oval(x,y,d,d,ink);oval(x,y,d-1,d-1,s);oval(x-1,y-1,d-2,d-2,c);
    trail(h,x-d+2,y-1,x-Math.round(d*.6),y-Math.round(d*.6),x-1,y-d+2);
}
function foot(){
    floorPan();
    for(const y of [3,27]){dash(0,y,32,slip);dash(0,y+1,32,deep)}
}
function mount(){
    ribbed();
    for(const x of [2,27])r(x,0,2,32,rim);
    four(5,4)
}
function mesh(x,y,w,h,c=slip){
    tile(x,y,w,h,deep);
    for(let i=x+3;i<x+w-2;i+=4)r(i,y+1,1,h-2,c);
    for(let j=y+3;j<y+h-2;j+=4)dash(x+1,j,w-2,c)
}
function treads(x,y,w,h,step,c){
    for(let dx=2;dx<w-2;dx+=step){
        line(x+dx,y+1,x+dx+2,y+h/2-1,c,2);
        line(x+dx+2,y+h/2-1,x+dx,y+h-3,c,2)
    }
}
const trim={
    metal:[steel,edge,slip],timber:[wood,honey,walnut],heavy:[slate,silver,deep],
    carbon:["#384c5e","#668c98","#122739"],canvas:["#846352","#cc9d6b","#513d3a"],
    alloy:["#54737c","#bad5cc","#243d4c"],rubber:["#293948","#4c5d69",ink]
};

// Tubular frames and two-wheelers. Midline is y=16 in the east-facing layout.
for(const [id,mat] of [["frame_handle",false],["frame_wood_handle frame_wood_light_handle",true]]){
    part(id,b=>{
        const [c,h,d]=mat?trim.timber:[body,lit,rim];
        panel(-1,11,34,10,c,h,d);
        if(!mat){
            poly(ink,0,9,10,7,20,11,20,21,10,25,0,23);
            poly(body,0,11,9,9,18,12,18,20,9,23,0,21);
            dash(0,11,10,lit);drum(10,15,4,slip,silver);
        }
        for(const s of [-1,1]){
            const y=16+s*11;
            conduit(22,15,17,y,c,h);
            panel(10,y-2,10,5,deep,slate,ink);
            dash(12,y-1,5,s===1?steel:silver)
        }
        panel(20,10,9,12,slate,edge,deep);dash(22,13,5,b?rust:teal);bolt(23,17);
        if(b)cut(18,16)
    },!mat)
}
part("saddle",b=>{
    panel(-2,13,36,6,steel,edge,ink);
    poly(ink,4,6,12,5,24,11,27,11,27,21,22,21,12,27,4,26);
    poly(wood,6,8,12,7,23,13,25,13,25,19,22,19,12,25,6,24);
    trail(honey,7,23,7,9,12,8,20,12);
    trail(walnut,8,23,12,23,21,18,24,18);
    if(b)cut(14,16)
});
function motorcycle(ids,offroad,rear){
    part(ids,b=>{
        const width=offroad?16:12,y=16-width/2;
        for(const u of [10,19])conduit(0,15,13,u,steel,edge);
        poly(ink,4,y+2,9,y-1,25,y-1,30,y+3,30,29-y,25,33-y,9,33-y,4,30-y);
        panel(6,y,23,width,deep,slip,ink);
        treads(7,y,21,width,offroad?5:4,offroad?steel:slate);
        dash(6,15,23,ink);dash(6,16,23,ink);
        if(rear){
            panel(1,y-2,15,width+4,body,lit,rim);
            panel(2,y+2,4,width-4,b?ink:rust,b?steel:red,ink);
            dash(8,y,6,lit);bolt(12,16);
        }else{
            panel(4,y-3,13,width+6,body,lit,rim);
            r(9,y-3,3,width+6,slate);dash(6,y-3,9,edge);
            for(const v of [y-1,31-y]){dash(12,v,5,ink);dash(13,v,3,b?slip:amber)}
            dash(10,15,6,silver)
        }
        if(b){cut(17,16);line(19,10,23,19,ink,2);line(20,11,24,20,wood)}
        if(rear)flipX()
    },true)
}
motorcycle("wheel_motorbike wheel_motorbike_steerable",false,false);
motorcycle("wheel_motorbike_or wheel_motorbike_or_steerable",true,false);
motorcycle("wheel_motorbike_rear",false,true);
motorcycle("wheel_motorbike_or_rear",true,true);
function spoked(ids,d,rugged,rear,wooden=false){
    part(ids,b=>{
        const c=wooden?wood:steel,h=wooden?honey:edge;
        oval(16,16,d,d,ink);oval(16,16,d-2,d-2,h);oval(16,16,d-3,d-3,deep);
        for(let i=0;i<16;i++){
            const a=i*Math.PI/8,x=16+Math.round((d-3)*Math.cos(a)),y=16+Math.round((d-3)*Math.sin(a));
            if(i%2===0||!wooden)line(16,16,x,y,c,wooden?2:1);
            if(rugged)r(15+Math.round((d-1)*Math.cos(a)),15+Math.round((d-1)*Math.sin(a)),3,3,slate);
        }
        if(!wooden){
            conduit(0,14,15,15,cedar,amber);
            if(!rear){conduit(3,5,4,23);r(2,4,5,6,ink);r(3,22,5,6,ink)}
        }
        drum(16,16,4,c,h);
        if(b){line(7,22,22,11,ink,3);line(8,22,23,11,wood)}
        if(rear)flipX()
    })
}
spoked("wheel_bicycle_or wheel_bicycle_or_steerable",14,true,false);
spoked("wheel_bicycle_or_rear",14,true,true);
spoked("wheel_bicycle_rear",14,false,true);
spoked("wheel_bicycle_steerable",14,false,false);
spoked("wheel_tricycle",10,false,false);
spoked("wheel_unicycle",13,false,true);
spoked("wheel_wheelchair",12,true,true);
spoked("wheel_wood",11,false,false,true);
spoked("wheel_wood_b",14,false,false,true);
for(const [id,w,h,mode] of [
    ["wheel_steerable",30,14,"steer"],["wheel_small_steerable",22,12,"steer"],
    ["wheel_wide_steerable",30,20,"steer"],["wheel_wide_or_steerable",30,22,"rugged"],
    ["wheel_slick wheel_slick_steerable",30,21,"slick"],["wheel_armor wheel_armor_steerable",30,20,"armored"],
    ["wheel_10",20,12,"plain"],["wheel_skateboard",16,8,"plain"],["metal_wheel",25,14,"steel"]
]){
    part(id,b=>{
        const x=(32-w)>>1,y=(32-h)>>1;
        panel(x,y,w,h,mode==="steel"?steel:deep,mode==="steel"?silver:slip,ink);
        if(mode==="slick"){
            for(const j of [-6,-3,3,6])dash(x+2,16+j,w-5,j===-6?steel:slip)
        } else if(mode==="steel"){
            for(const j of [-4,-3,2])dash(x+2,16+j,w-4,j===2?deep:edge)
        } else treads(x,y,w,h,mode==="rugged"?6:4,slate);
        dash(x,16,w,ink);
        if(mode==="steer"||mode==="rugged"){conduit(2,15,12,15);bolt(12,16)}
        if(mode==="armored"){
            for(const yy of [y-2,y+h-3])panel(1,yy,30,6,steel,edge,deep);
            panel(3,y,7,h,slate,silver,deep);bolt(6,15)
        }
        if(b)cut()
    })
}
for(const [id,h] of [["tread1",17],["tread2",23],["tread3",29]]){
    part(id,b=>{
        const y=(32-h)>>1;
        r(0,y,32,h,ink);
        for(let x=0;x<32;x+=8){
            r(x+1,y+1,7,h-2,slip);r(x+1,y+1,1,h-2,steel);
            r(x+3,y+3,4,h-6,deep);
            for(const v of [y+3,y+h-5]){dash(x,v,8,ink);dash(x+1,v+1,5,steel)}
            dash(x+2,15,5,slate);dash(x+2,16,5,ink);
        }
        if(b){r(12,y,9,h,ink);trail(cedar,11,y+3,18,y+6,13,17,19,22);cut(18,16)}
    })
}
for(const [id,pair] of [["rail_wheel rail_wheel_steerable",false],["rail_wheel_small_pair",true]]){
    part(id,b=>{
        for(const x of pair?[7,23]:[16]){
            const d=pair?6:12;
            panel(x-d,9,2*d,14,slate,silver,deep);
            dash(x-d,11,2*d,edge);dash(x-d,16,2*d,deep);
            r(x-2,5,4,22,steel);r(x-1,5,1,22,edge);
            bolt(x,15)
        }
        if(b)cut(pair?20:16,16)
    })
}
part("makeshift_sled_runner_part",b=>{
    for(const y of [6,22]){
        panel(-1,y,30,5,wood,honey,walnut);line(27,y+1,30,y-3,steel,2);
    }
    conduit(12,8,12,22,wood,honey);if(b)cut(13,18)
});


// Frame shapes are chassis rails, independent of the surrounding body panels.
const directions="ne nw se sw",simple="horizontal "+directions+" vertical",
    double=simple+" horizontal_2 vertical_2",allRails=double+" cover cross";
for(const [family,mat,shapes] of [
    ["frame","metal",directions+" cover cross horizontal_2"],
    ["hdframe","heavy",directions+" vertical vertical_2 cover cross"],
    ["frame_wood","timber",allRails],["frame_wood_light","timber",allRails],
    ["xlframe","alloy",allRails],["frame_plastic","rubber",allRails],
    ["frame_carbon","carbon",allRails]
]){
    const [c,h,d]=trim[mat];
    const th=mat==="heavy"?7:family==="frame_wood_light"||family==="xlframe"?4:5;
    for(const shape of list(shapes))part(family+"_"+shape,b=>{
        const rail=(x,y,w,height)=>panel(x,y,w,height,c,h,d);
        if(shape.length===2){
            rail(-1,3,24,th);rail(23,9,th,24);
            line(21,4,24,8,ink,th);line(21,4,24,8,c,th-2);line(21,4,24,8,h);
            rail(-1,23,10,th);rail(5,23,th,10);conduit(6,24,24,6,c,h);
            bolt(24,8);bolt(7,24);if(b)cut();corners("_"+shape)
        }else{
            for(const y of [3,23])rail(-1,y,34,th);
            if(shape==="cover"){
                rail(3,5,th,22);rail(23,5,th,22);mesh(8,8,16,16,c)
            }else if(shape==="cross"){
                conduit(4,5,26,24,c,h);conduit(4,24,26,5,c,h);bolt(15,15)
            }else if(shape.endsWith("_2"))conduit(4,5,26,24,c,h);
            else rail(13,5,6,22);
            if(b){
                for(let y=21;y<30;y++)grid[y].fill(null,7,20);
                line(6,21,17,26,ink,3);line(6,21,17,26,cedar)
            }
            if(shape.startsWith("horizontal"))turn()
        }
    })
}
for(const [id,wooden] of [["folding_frame",false],["folding_wooden_frame",true]]){
    part(id,b=>{
        const [c,h]=wooden?trim.timber:trim.metal;
        for(const y of [9,20]){conduit(-1,y,32,y,c,h);drum(15,y+1,4,c,h)}
        conduit(9,10,9,20,c,h);conduit(22,10,22,20,c,h);if(b)cut(15,17)
    })
}
function planks(){
    for(let y=0;y<32;y+=8){
        r(0,y,32,8,walnut);r(0,y+1,32,6,wood);
        dash(0,y+1,32,cedar);dash(y%16===0?2:18,y+4,9,walnut)
    }
}
part("frame_wood_deck",b=>{planks();four();if(b)tear()});

// Edge profiles follow the existing sedan. A corner starts at front-left and mirrors to mate its neighbors.
const straight=simple+" horizontal_front horizontal_rear vertical_left vertical_right",
    quarters=straight+" horizontal_2 vertical_2 horizontal_2_front horizontal_2_rear",
    lightPanels=quarters+" cover vertical_2_left vertical_2_right vertical_T_left vertical_T_right";
function bodyPanel(family,shape,material,b){
    const id=family+"_"+shape, [c,h,d]=trim[material],
        stow=family.includes("stow"),half=family.includes("half"),canvas=material==="canvas",
        heavy=family.startsWith("hd"), natural=canvas||material==="timber",
        base=natural?c:body, shade=natural?d:rim, high=natural?h:lit;
    const corner=shape.length===2,bar=shape.includes("_2"),rear=shape[0]==="s"||shape.endsWith("rear");
    if(corner){
        const inset=half&&!heavy?5:2;
        poly(ink,0,inset-2,21,inset-2,32,10,32,32,0,32);
        poly(base,0,inset+1,20,inset+1,29,11,29,32,0,32);
        trail(high,0,inset+1,20,inset+1,28,11,28,31);
        trail(c,0,11,14,11,22,18,22,31);
        trail(shade,0,13,13,13,20,19,20,31);
        trail(d,0,26,8,26,11,29,11,31);
        if(heavy){
            trail(h,0,6,18,6,25,13,25,31);
            bolt(6,7);bolt(23,13);bolt(25,28)
        }
        if(!natural&&!stow){
            if(half){
                r(1,3,12,4,ink);dash(2,4,10,c);
                panel(21,14,7,12,b?slip:rear?rust:steel,b?slate:rear?red:silver,ink);
                r(23,16,2,7,b?ink:rear?red:cold)
            }else if(rear)panel(22,16,5,10,b?slip:rust,b?slate:red,ink);
        }
        if(natural){
            trail(d,0,17,10,17,16,23,16,31);
            if(canvas)trail(h,0,9,13,9,23,18,23,31);
            else{bolt(4,7);bolt(24,27)}
        }
    }else{
        if(!natural)ribbed();else if(!canvas)planks();else r(0,0,32,32,c);
        const horizontal=shape.startsWith("horizontal");
        if(shape==="cover"){
            panel(2,2,28,28,base,high,shade);
            for(const yy of [7,12,17,22]){dash(7,yy,18,d);dash(7,yy+1,18,h)}
        }else{
            if(half){
                r(0,0,32,4,ink);dash(0,4,32,high);r(0,26,32,6,shade);dash(0,26,32,c);
                r(0,11,32,11,natural?d:"#2a5565");dash(0,11,32,c);
                if(horizontal){
                    for(let x=2;x<32;x+=5){
                        r(x,8,3,6,rear?slate:deep);
                        r(x+1,8,1,6,rear?edge:c)
                    }
                    if(rear){panel(9,8,14,9,steel,silver,deep);dash(12,12,8,ink)}
                }else{
                    for(const x of [6,23]){r(x,8,4,16,shade);dash(x+1,9,2,h)}
                    if(shape.includes("_T")){
                        r(12,0,8,13,c);r(14,0,4,12,d);bolt(15,10)
                    }
                }
            }else{
                r(0,0,32,4,ink);dash(0,4,32,high);r(0,27,32,5,shade);dash(0,27,32,h);
                if(!canvas){r(4,6,3,21,d);r(4,6,1,21,h)}
                else{
                    trail(h,0,6,8,10,22,10,31,6);
                    for(const x of [3,15,27])r(x,12,1,13,d)
                }
            }
            if(bar)for(const y of [6,23]){dash(0,y,32,d);dash(0,y+1,32,h)}
            if(heavy){
                r(0,1,32,4,d);dash(0,2,32,h);dash(0,25,32,c);four(5,6);
                if(!stow&&!half){r(0,13,32,6,c);dash(0,13,32,h);dash(0,18,32,d);bolt(15,15)}
            }
            if(horizontal)turn()
        }
    }
    if(stow){
        panel(corner?2:4,corner?10:5,corner?19:24,corner?18:22,base,h,shade);
        const x=corner?5:8,y=corner?16:11;
        panel(x,y,13,7,d,steel,ink);dash(x+3,y+2,7,silver);
        if(heavy){bolt(x+1,y+8);bolt(x+12,y+8)}
    }
    if(b)tear();corners(id)
}
for(const [family,material,shapes] of [
    ["halfboard","metal","horizontal_rear horizontal_2 horizontal_2_front horizontal_2_rear vertical_2 vertical_2_left vertical_2_right vertical_T_right vertical_T_left"],
    ["xlhalfboard","alloy",quarters],
    ["stowboard","metal",simple],
    ["hdboard","heavy",simple],["hdhalfboard","heavy",double],["hdstowboard","heavy",simple],
    ["hdboard_superalloy","alloy",simple],["hdhalfboard_superalloy","alloy",double],["hdstowboard_superalloy","alloy",simple],
    ["clothboard","canvas",simple],["cloth_halfboard","canvas",double],
    ["woodboard","timber",simple],["woodhalfboard","timber",double],
    ["aluminum_board","alloy",straight],["aluminum_halfboard","alloy",lightPanels],["aluminum_stowboard","alloy",simple],
    ["carbon_board","carbon",straight],["carbon_halfboard","carbon",lightPanels],["carbon_stowboard","carbon",simple],
])for(const shape of list(shapes)){
    part(family+"_"+shape,b=>bodyPanel(family,shape,material,b),!["timber","canvas"].includes(material))
}

// Glass, shutters and doors. Closed glazing, clear openings and visible damage are separate exports.
const glassCorners="nw ne sw se nw_edge ne_edge sw_edge se_edge";
for(const [family,shapes] of [
    ["windshield","sw se nw_edge ne_edge sw_edge se_edge vertical_left vertical_right horizontal_front_edge horizontal_rear"],
    ["plastic_windshield","plain "+glassCorners+" vertical_left vertical_right horizontal_front horizontal_front_edge horizontal_rear"],
    ["reinforced_windshield","plain nw ne sw_edge se_edge vertical_left vertical_right horizontal_front horizontal_rear_edge"]
])for(const shape of list(shapes)){
    const id=family+(shape==="plain"?"":"_"+shape);
    part(id,b=>{
        const armored=family.startsWith("reinforced"),flexible=family.startsWith("plastic"),
            corner=/^(nw|ne|sw|se)/.test(shape),hasEdge=shape.endsWith("edge"),side=shape.startsWith("vertical");
        if(corner){
            floorPan();roofLight();
            poly(ink,0,9,11,9,31,23,31,32,0,32);
            poly(flexible?"#356f74":"#295369",2,12,11,12,29,24,29,32,2,32);
            line(4,26,14,17,lit,2);line(9,29,18,20,steel);
            if (b && !armored) shatteredPane(4, 18, 17, 13);
            trail(edge,1,8,11,8,29,20);
            if(armored){
                line(5,10,5,31,steel,2);line(11,12,11,31,slip,2);line(17,15,17,31,slip,2);
                bolt(4,8);bolt(24,17)
            }
            if(hasEdge){r(0,0,4,32,rim);r(3,0,1,32,lit)}
        }else{
            r(0,0,32,32,rim);r(3,0,26,32,flexible?"#25565b":"#1b3e4f");
            r(4,0,2,32,"#47838e");r(28,0,2,32,steel);
            poly("#2e596a",6,0,28,0,28,6,6,25);line(7,24,26,6,"#578697",2);
            line(10,29,25,15,"#3f727e");
            if (b && !armored) shatteredPane(6, 0, 22, 32);
            if(armored){
                for(const y of [5,15,25]){dash(4,y,24,deep);dash(4,y+1,24,steel)}
                for(const x of [5,26]){r(x,0,2,32,slip);bolt(x,5);bolt(x,25)}
            }
            if(hasEdge||shape==="plain")dash(0,0,32,ink);
            if(side)turn(-1)
        }
        if (b && armored) crack();
        corners(id)
    },true)
}
// A self-contained pane with two straight jambs. Shape the outside edge
// last so reflections and broken glass stay inside the silhouette.
function cornerGlass(rounded, armored, broken) {
    r(0, 0, 32, 32, ink);
    r(1, 0, 31, 31, body);
    r(2, 0, 1, 30, lit);
    dash(2, 29, 30, rim);
    if (broken && !armored) {
        shatteredPane(3, 0, 29, 29);
    } else {
        pane(3, 0, 29, 29);
        line(6, 17, 16, 7, teal);
        line(8, 17, 14, 11, blue);
        if (broken) crack(15, 19, 8);
    }
    if (armored) {
        for (const x of [9, 19]) {
            r(x, 0, 4, 29, ink);
            r(x + 1, 0, 2, 29, steel);
            bolt(x + 1, 29);
        }
    }

    // Inset bands follow the same radius or 45-degree bevel as the outline.
    const bands = [ink, lit, body, body, rim, ink, deep, slate];
    for (let y = 0; y < 32; y++) {
        for (let x = 0; x < 32; x++) {
            const dx = Math.max(0, x - 4), dy = Math.max(0, 27 - y);
            const inset = rounded
                ? 27.5 - Math.hypot(dx, dy)
                : Math.min(y, 31 - x, (9 - x + y) / Math.SQRT2);
            if (inset < 0) grid[y][x] = null;
            else if (inset < bands.length) grid[y][x] = bands[Math.floor(inset)];
        }
    }
}
for (const family of ["windshield", "reinforced_windshield"]) {
    for (const profile of ["angular", "rounded"]) {
        for (const corner of ["nw", "ne", "sw", "se"]) {
            const id = family + "_" + corner + "_" + profile;
            part(id, broken => {
                cornerGlass(profile === "rounded", family === "reinforced_windshield", broken);
                corners(id);
            }, true);
        }
    }
}
function door(id,b,open){
    const armored=id.startsWith("hd"), timber=id.includes("_wood"),carbon=id.includes("_carbon"),
        internal=id.includes("internal"),hatch=id.includes("hatch"),trunk=id.includes("trunk"),
        plain=id.includes("opaque")||internal,sliding=id.includes("sliding"),
        across=id.endsWith("_door_front")||id.endsWith("_door_rear")||trunk;
    const [c,h,d]=timber?trim.timber:carbon?trim.carbon:[body,lit,rim];
    if(open){
        floorPan();r(0,25,32,7,d);dash(0,24,32,amber);
        if(sliding||hatch||internal||trunk){
            r(0,0,7,32,c);r(1,0,2,32,h);r(6,0,1,32,ink);
            if(armored||hatch)r(26,0,6,32,c);
            else r(29,0,3,32,c);
            if(sliding)r(5,0,1,32,amber);
            if(armored)for(const y of [4,14,24])dash(2,y,3,silver)
        }else{
            const w=id.includes("rear")?3:8;
            line(26,22,w,2,ink,6);line(27,22,w+1,2,c,4);line(27,22,w+1,2,h);
            r(27,6,5,23,c);dash(27,6,5,h);
            if(armored)line(28,20,w+3,0,steel,2)
        }
    }else{
        if(timber)planks();else if(carbon)r(0,0,32,32,c);else ribbed();
        r(0,0,32,4,ink);dash(0,4,32,h);r(0,27,32,5,d);dash(0,27,32,c);
        for(const x of [1,29])r(x,5,2,22,ink);
        if(plain){
            panel(4,6,24,20,c,h,d);
            if(internal){r(15,6,2,20,ink);dash(7,12,16,h)}
            else{dash(7,12,17,d);dash(7,13,17,h);dash(7,20,17,d)}
        }else{
            (b && !armored ? shatteredPane : pane)(4, 8, 24, 17);
            if(armored)for(const x of [8,15,22]){r(x,9,2,15,deep);r(x,9,1,15,steel)}
            if(id.includes("front_"))panel(19,0,8,11,c,h,d)
        }
        if(armored){
            r(0,2,32,4,slip);dash(0,3,32,edge);
            for(const x of [4,27])for(const y of [4,26])bolt(x,y)
        }
        if(hatch){
            drum(15,15,7,slip,silver);drum(15,15,4,steel,deep);
            dash(10,15,11,edge);r(15,10,1,11,edge)
        }else{
            panel(5,5,9,4,slip,edge,ink);dash(7,6,5,silver);
            if(sliding)dash(4,26,22,amber)
        }
        if (b) {
            if (plain) tear();
            else if (armored) crack();
        }
    }
    if(across)turn(trunk||id.endsWith("_rear")?-1:1);
    else if(id.endsWith("_right"))flipY()
}
for(const id of list("door_wood door_wood_opaque door_sliding_carbon door_trunk_carbon hddoor_trunk door_opaque door_carbon door_carbon_opaque hddoor hddoor_opaque door_internal hatch_opaque door_internal_carbon hatch_carbon hatch_opaque_carbon hdhatch hdhatch_opaque door_vertical_left door_vertical_right door_door_front door_door_rear door_carbon_front_left door_carbon_front_right door_carbon_vertical_left door_carbon_vertical_right door_carbon_rear_left door_carbon_rear_right door_carbon_door_front door_carbon_door_rear hddoor_left hddoor_right hddoor_opaque_left hddoor_opaque_right door_internal_left door_internal_right hdhatch_left hdhatch_right hdhatch_opaque_left hdhatch_opaque_right")){
    part(id,(b,o)=>door(id,b,o),!id.includes("wood")&&!id.includes("carbon"),true)
}
for(const [ids,mat] of [
    ["aisle_curtain v_curtain","canvas"],["v_woodshutter","timber"],["v_shutter","metal"],
    ["v_hdshutter v_hdshutter_superalloy","heavy"]
]){
    part(ids,(b,o)=>{
        floorPan();
        if (!o && !ids.includes("aisle")) pane(2, 2, 28, 28);
        if (o) dash(8, 30, 16, edge);
        const [c,h,d]=trim[mat];
        for(let x=0;x<32;x+=4){
            if(o&&x>=8&&x<24)continue;
            r(x,0,4,32,c);r(x,0,1,32,h);r(x+3,0,1,32,d)
        }
        if(o){r(7,0,1,32,amber);r(24,0,1,32,amber)}
        else if(b)tear()
    },false,true)
}


// Passenger and cargo spaces. The renderer alone adds the cargo highlight.
for(const [family,mat] of [["aisle_carbon","carbon"],["wooden_aisle","timber"],["lit_aisle","metal"]]){
    for(const dir of ["vertical","horizontal"])part(family+"_"+dir,b=>{
        const [c,h,d]=trim[mat];floorPan();
        r(0,4,32,24,mat==="metal"?slip:c);
        for(const y of [3,27])dash(0,y,32,h);
        for(let x=3;x<32;x+=mat==="timber"?8:6){
            r(x,6,1,20,d);r(x+1,6,1,20,mat==="timber"?cedar:steel)
        }
        if(mat==="metal")for(const y of [1,26])for(const x of [3,19]){
            tile(x,y,10,5,steel);dash(x+1,y+1,8,silver);dash(x+2,y+2,6,b?slip:bone)
        }
        if(b)tear();if(dir==="horizontal")turn()
    })
}
for(const id of ["seat_wood","seat_wood_light","seat_leather","reclining_seat_leather","folding_seat"]){
    part(id,b=>{
        floorPan();const timber=id.includes("wood"),fold=id==="folding_seat";
        if(timber){
            const lite=id.endsWith("light");
            for(const y of [6,23])panel(4,y,24,4,walnut,cedar,ink);
            for(let x=9;x<28;x+=6)panel(x,4,5,24,lite?cedar:wood,honey,walnut);
            panel(3,3,7,26,lite?wood:walnut,cedar,ink);
            for(const y of [6,25])bolt(6,y)
        }else{
            const [c,h,d]=fold?trim.metal:["#56373d","#ac7255","#2f2530"];
            panel(5,3,23,26,c,h,d);
            for(const y of [7,12,17,22]){dash(12,y,12,d);dash(13,y+1,10,h)}
            panel(4,3,8,26,c,h,d);
            if(id.startsWith("reclining"))panel(1,7,9,18,"#74453f",h,d);
            if(fold)for(const y of [3,27])dash(7,y,19,silver)
        }
        if(b)tear()
    })
}
part("bed",b=>{
    floorPan();panel(1,3,30,26,"#aabbb3",cold,steel);
    panel(3,6,9,20,silver,bone,"#778a8c");
    panel(12,4,18,24,"#5a7977","#95b2a1","#2b4c55");
    r(13,5,4,22,silver);r(14,5,1,20,cold);
    for(const y of [7,22])dash(18,y,10,slate);
    if(b)tear()
});
for(const [id,c,h] of [["veh_table",steel,silver],["veh_table_wood",wood,honey]]){
    part(id,b=>{
        floorPan();panel(2,5,28,22,c,h,deep);
        if(id.endsWith("wood")){
            for(const y of [12,19]){dash(3,y,24,walnut);dash(3,y+1,24,cedar)}
        }else four(5,8);
        if(b)tear()
    })
}
part("cargo_bag",b=>{
    foot();panel(3,6,26,20,wood,honey,walnut);panel(5,5,21,11,cedar,honey,wood);
    for(const x of [8,21]){r(x,5,3,21,walnut);panel(x-1,14,5,6,steel,edge,deep)}
    if(b)tear()
});
function basket(id,size,fold=false,external=false){
    part(id,b=>{
        const x=(32-size)/2,y=x+2;
        if(!external)floorPan();else conduit(0,15,x+3,15);
        panel(x,y,size,size-4,steel,edge,deep);
        mesh(x+2,y+2,size-4,size-8,steel);
        if(fold)for(const xx of [x+1,29-x]){r(xx,y+2,2,size-8,slip);bolt(xx,y+4)}
        if(b)tear()
    })
}
basket("basketlg",30);basket("basketlg_folding",30,true);basket("basketsm",22,true);
basket("basketlg_external",30,false,true);basket("basketsm_external",22,false,true);
for(const [id,size,mat,fold] of [
    ["box_carbon",26,"carbon"],["carbon_box_small",20,"carbon"],
    [["wood box"],28,"timber"],[["folding wood box"],26,"timber",true]
]){
    part(id,b=>{
        foot();const [c,h,d]=trim[mat],x=(32-size)/2;
        panel(x,x,size,size,c,h,d);
        for(let y=x+5;y<30-x;y+=6)dash(x+2,y,size-5,d);
        for(const xx of [x+4,25-x]){r(xx,x+1,2,size-2,d);if(fold)bolt(xx,x+5)}
        panel(12,13,8,6,d,silver,ink);if(b)tear()
    })
}
for(const id of ["trunk_carbon","trunk_floor","trunk_floor_carbon","trunk_carbon_flat","cargo_space_carbon","cargo_space_external","cargo_space_carbon_external"]){
    part(id,b=>{
        const [c,h,d]=id.includes("carbon")?trim.carbon:trim.metal;
        if(!id.endsWith("external"))foot();
        panel(0,0,32,32,c,h,d);
        for(let y=5;y<28;y+=5){dash(3,y,25,d);dash(3,y+1,25,steel)}
        if(id.includes("floor")||id.endsWith("flat")){
            panel(3,3,26,26,c,h,d);
            if(!id.endsWith("flat"))for(const y of [9,15,21])dash(6,y,20,d);
            panel(5,11,6,10,ink,edge,deep);r(7,13,2,5,silver)
        }else for(const x of [4,25]){r(x,3,3,25,d);r(x+1,3,1,25,h)}
        if(id.includes("external"))four(5,5);
        if(b)tear()
    })
}
part("livestock_stall",b=>{
    planks();for(const x of [1,25])panel(x,0,6,32,wood,honey,walnut);
    for(const y of [3,11,19,27])conduit(2,y,28,y);
    if(b)tear()
});
part("travois",b=>{
    for(const y of [3,26])conduit(0,y,32,15,wood,honey);
    for(let x=5;x<21;x+=5)conduit(x,6+x/3,x,24-x/3,wood,honey);
    if(b)cut()
});

// Integrated appliances. No pickups are baked into any work surface.
function fixture(id,draw,c=steel,h=edge){
    part(id,b=>{
        foot();panel(2,2,28,28,c,h,deep);draw();if(b)tear()
    })
}
for(const [id,large,frozen] of [["minifridge",false,false],["fridge",true,false],["minifreezer",false,true],["freezer",true,true]]){
    part(id,b=>{
        foot();const x=large?1:4,y=large?1:3;
        panel(x,y,32-2*x,32-2*y,"#849c9e",silver,slip);
        panel(x+2,y+2,27-2*x,27-2*y,frozen?"#6f939f":"#9fb3ab",cold,steel);
        r(x+4,y+6,3,11,slip);r(x+4,y+6,1,11,edge);
        if(frozen){
            for(const [dx,dy] of [[4,0],[0,4],[3,3],[3,-3]])
                line(18-dx,15-dy,18+dx,15+dy,blue)
        }else for(const j of [0,2,4])dash(16,18+j,5,steel);
        if(b)tear()
    })
}
fixture("kitchen_unit",()=>{
    panel(4,4,13,24,slip,edge,ink);
    for(const y of [10,21]){drum(10,y,5,steel,edge);drum(10,y,3,ink,slip)}
    panel(17,6,11,20,deep,silver,ink);
    tile(19,8,7,15,slate);bolt(22,16);trail(silver,23,6,23,10,21,12)
});
fixture("craft_rig",()=>{
    drum(14,14,10,slip,silver);drum(14,14,7,steel,slip);bolt(14,14);
    for(const y of [8,13,18])panel(23,y,5,5,slip,silver,ink)
});
fixture("welding_rig",()=>{
    for(const [y,c,h] of [[5,"#803938",red],[17,"#3b6584",teal]]){
        panel(5,y,19,10,c,h,deep);r(24,y+3,4,4,ink);dash(24,y+3,3,silver);
        for(const x of [9,19])r(x,y+1,2,8,slip)
    }
    trail(ink,26,9,28,11,28,19,26,22)
});
fixture("chemlab",()=>{
    for(const y of [8,20]){drum(11,y,5,slate,blue);drum(11,y,3,"#398389",blue)}
    r(18,6,7,18,ink);
    for(const y of [7,11,15,19]){
        dash(18,y,7,honey);dash(18,y+1,7,wood)
    }
    trail(silver,11,7,12,5,21,5,21,6);trail(silver,11,20,12,24,21,24,21,22)
});
for(const id of ["3d_printer_basicrig","3d_printer_advancedrig"]){
    fixture(id,()=>{
        tile(5,5,22,22,deep);
        mesh(7,7,18,18);
        for(const x of [7,23])r(x,6,2,20,silver);
        r(7,12,18,4,steel);dash(7,12,18,edge);panel(12,10,7,9,slip,silver,ink);
        r(14,18,3,3,amber);
        if(id.includes("advanced")){r(3,3,26,2,teal);for(const x of [7,11,15,19])dash(x,26,2,silver)}
    })
}
for(const id of ["veh_forge","veh_kiln","autoclave"]){
    fixture(id,()=>{
        drum(15,15,12,slate,silver);drum(15,15,9,id==="autoclave"?steel:ink,edge);
        if(id==="veh_kiln")for(const y of [9,14,19])dash(10,y,11,wood);
        else if(id==="autoclave"){
            drum(15,15,5,slip,silver);dash(8,15,15,ink);dash(8,14,15,silver);r(14,9,2,13,edge)
        }else for(const x of [10,14,18])r(x,9,2,13,slip);
        bolt(26,16)
    },slip)
}
for(const id of ["veh_reloading_station","veh_hydraulic_press","adv_butchery"]){
    fixture(id,()=>{
        panel(5,6,22,21,deep,edge,ink);panel(6,19,20,6,slate,silver,ink);
        for(const x of [7,23])r(x,7,2,15,steel);
        if(id==="adv_butchery"){
            trail(silver,10,7,10,15,12,16,13,14);trail(steel,20,7,20,13,18,14,17,12)
        }else{
            panel(12,4,8,12,id==="veh_hydraulic_press"?rust:wood,amber,ink);
            r(14,15,4,4,edge);
            if(id==="veh_reloading_station")conduit(14,11,24,5)
        }
    })
}
fixture("vehicle_shower",()=>{
    panel(5,5,22,22,slate,silver,slip);drum(17,17,5,slip,edge);
    trail(silver,5,6,11,6,11,11);drum(11,11,4,silver,cold)
});
for(const id of ["workbench","survivors_workbench","robobench"]){
    fixture(id,()=>{
        panel(4,5,24,22,id==="robobench"?slate:wood,id==="robobench"?silver:honey,deep);
        if(id!=="robobench")for(const y of [11,19])dash(5,y,20,walnut);
        panel(3,7,7,17,slip,silver,ink);dash(5,15,9,edge);
        if(id==="survivors_workbench")r(21,7,3,18,steel);
        if(id==="robobench"){conduit(23,22,19,12);drum(19,12,5,slip,silver)}
    })
}
fixture("washing_machine",()=>{
    drum(16,17,11,steel,cold);drum(16,17,8,deep,edge);dash(11,14,5,teal);
    bolt(22,5);dash(7,5,8,slip)
},silver,cold);
fixture("dishwasher",()=>{
    panel(4,7,24,20,silver,cold,steel);
    tile(8,10,16,5,slip);dash(9,11,14,edge);dash(5,5,22,deep)
},steel,cold);
fixture("autodoc",()=>{
    panel(6,4,20,22,deep,silver,ink);pane(8,6,16,13);
    r(14,8,4,9,bone);r(11,11,10,3,bone);dash(10,22,11,edge)
},teal,cold);
part("autodoc_couch",b=>{
    floorPan();panel(0,5,32,22,"#739496",silver,deep);
    panel(2,7,8,18,silver,cold,steel);
    for(const x of [12,21])r(x,6,3,20,deep);if(b)tear()
});
for(const id of ["recharge_station","battery_charger"]){
    fixture(id,()=>{
        panel(5,6,21,18,slip,silver,ink);
        for(const y of [7,20])for(const x of [8,14,20])r(x,y,3,3,edge);
        poly(gold,16,9,20,9,17,14,21,14,13,21,15,16,11,16);
        if(id==="battery_charger")trail(ink,25,10,28,10,28,25,18,25)
    },slip)
}
function storage(ids,w,h){
    part(ids,b=>{
        const x=(32-w)/2,y=(32-h)/2;
        floorPan();panel(x,y,w,h,slip,edge,ink);
        for(const [u,c] of [[x+3,red],[x+w-7,teal]])tile(u,y+2,5,5,c);
        tile(x+4,y+8,w-8,h-11,steel);dash(x+5,y+9,w-10,gold);
        for(const xx of [x+1,x+w-3])r(xx,y+5,2,h-8,deep);
        if(b)cut()
    })
}
storage("battery_motorbike battery_motorbike_small",18,16);
storage("battery_car sea_scooter_battery small_storage_battery",24,18);
storage("medium_storage_battery",24,22);
storage("storage_battery storage_battery_removable",28,24);
storage("large_storage_battery large_storage_battery_removable",30,28);
fixture("storage_battery_mount",()=>{
    tile(5,6,22,20,ink);for(const x of [8,21])r(x,7,3,18,slip);
    r(5,5,4,5,rust);r(22,5,4,5,teal)
});
for(const [id,c] of [["vp_plut_generator",moss],["minireactor",amber],["hydrogen_cell_part",teal]]){
    fixture(id,()=>{
        for(const x of [5,9,13,17,21,25])r(x,6,2,20,slip);
        drum(15,15,10,deep,edge);drum(15,15,6,c,edge);drum(15,15,4,slate,edge)
    })
}

// Tanks and barrels. Bands and fittings, with no painted-in fluid gauges.
function tank(ids,w,h,style="metal",external=false){
    part(ids,b=>{
        const x=(32-w)/2,y=(32-h)/2,painted=style==="body";
        const [c,hi,d]=painted?[body,lit,rim]:trim[style];
        if(!external)floorPan();
        else for(const v of [11,19])conduit(0,v,31,v);
        r(x+2,y,w-4,h,ink);r(x,y+2,w,h-4,ink);
        r(x+2,y+1,w-4,h-2,d);r(x+1,y+3,w-2,h-6,c);
        r(x+3,y+2,w-6,h-6,c);dash(x+4,y+3,w-8,hi);
        for(const xx of [x+4,x+w-7]){r(xx,y,3,h,deep);r(xx,y+1,1,h-2,edge)}
        drum(16,14,4,slip,silver);
        if(style==="timber")for(const v of [y+6,y+h-6])dash(x+2,v,w-4,walnut);
        if(b)cut(16,18)
    },style==="body")
}
tank("tank_little",16,14);tank("tank_small",20,16);tank("tank_medium",22,18);
tank("tank_small_carbon",20,16,"carbon");tank("tank",26,22);
tank("tank_30gal_drum",28,24);tank("tank_55gal_drum fuel_bunker",30,28);
tank("tank_barrel tank_barrel_roof",28,26,"timber");tank("tank_barrel_small",22,20,"timber");
tank("external_tank_small afs_small_roof_external_tank",24,18,"body",true);
tank("external_tank afs_roof_external_tank",30,26,"body",true);
part("afs_mounted_external_tank",b=>{
    ribbed();r(0,4,32,24,"#3b7480");dash(0,5,32,lit);dash(0,25,32,body);
    for(const x of [3,26]){r(x,0,3,32,rim);r(x,0,1,32,steel);bolt(x,5);bolt(x,25)}
    drum(15,15,6,body,lit);bolt(15,15);if(b)tear()
},true);
part("fridgetank",b=>{
    floorPan();drum(15,15,15,steel,silver);drum(15,15,11,slip,teal);
    drum(15,15,8,edge,cold);r(12,14,8,3,slate);bolt(16,15);
    if(b)cut()
});
part("mountable_cooler",b=>{
    mount();panel(4,6,24,20,"#426681",blue,deep);panel(5,7,21,14,silver,cold,steel);
    tile(12,19,9,5,deep);if(b)tear()
},true);


// Roof equipment. Glass has a restrained specular edge; actual illumination is a game effect.
for(const id of ["roof_cloth","hdroof","hdroof_superalloy","roof_carbon","roof_wood"]){
    const timber=id==="roof_wood",fabric=id==="roof_cloth";
    part(id,b=>{
        if(timber)planks();
        else if(fabric){
            r(0,0,32,32,"#715a52");
            for(const y of [0,15,31]){dash(0,y,32,walnut);dash(0,y+1,32,cedar)}
            for(const x of [3,14,25])line(x,1,x+2,13,wood)
        }else{
            ribbed();const hi=id==="hdroof_superalloy"?silver:lit;
            for(const x of [1,26]){
                r(x,0,4,32,id==="roof_carbon"?slip:rim);r(x+1,0,1,32,hi)
            }
            if(id.startsWith("hd"))four(5,4)
        }
        if(b)tear()
    },!(timber||fabric))
}
for(const [id,n,heavy] of [
    ["solar_panel",1,false],["solar_panel_v2",2,false],["solar_panel_v3",3,false],
    ["reinforced_solar_panel",1,true],["reinforced_solar_panel_v2",2,true]
]){
    part(id,b=>{
        const c=["","#27486d","#294b65","#364b79"][n],h=["","#6793b8","#5aa5ad","#8da9d5"][n];
        panel(0,0,32,32,heavy?slip:steel,edge,deep);
        for(const y of [2,16])for(const x of [2,9,16,23]){
            tile(x,y,7,14,c);
            dash(x+1,y+1,5,h);r(x+1,y+2,1,10,h);
            for(let yy=y+4;yy<y+13;yy+=4)dash(x+1,yy,5,"#405d80")
        }
        if(n>=2){dash(2,15,28,teal);dash(2,16,28,deep)}
        if(n===3){r(15,2,2,28,silver);four(3,3)}
        if(heavy){
            for(const x of [1,15,28]){r(x,0,3,32,slip);r(x,0,1,32,edge)}
            four(2,3)
        }
        if(b)crack()
    })
}
part("floodlight",b=>{
    mount();drum(16,16,14,slip,edge);
    for(const x of [6,17])for(const y of [7,17]){
        panel(x,y,10,9,b?slate:silver,b?slip:bone,deep);
        for(const yy of [y+3,y+5])dash(x+2,yy,6,b?deep:cold)
    }
    if(b)crack()
},true);
part("directed_floodlight",b=>{
    mount();drum(13,16,11,slip,edge);
    panel(8,5,17,22,steel,edge,ink);
    for(const y of [7,16]){
        panel(15,y,13,9,b?slip:silver,b?steel:cold,deep);
        for(const xx of [20,24])r(xx,y+2,2,5,b?deep:bone)
    }
    if(b)cut(21,13)
},true);
part("light_white",b=>{
    floorPan();panel(7,1,18,30,steel,edge,ink);
    panel(9,3,14,26,b?slip:silver,b?steel:cold,deep);
    for(let y=8;y<26;y+=5)dash(11,y,9,b?ink:bone);
    if(b)crack()
});
part("chimes",b=>{
    mount();panel(6,4,13,24,slip,edge,ink);
    for(const y of [6,16]){
        poly(ink,12,y+2,19,y+2,27,y,27,y+10,19,y+8,12,y+8);
        poly(steel,13,y+3,20,y+3,26,y+2,26,y+8,20,y+6,13,y+6);
        r(24,y+2,2,6,silver);r(25,y+3,1,4,ink)
    }
    if(b)cut()
},true);
for(const [ids,mat] of [["leather_funnel","canvas"],["birchbark_funnel","timber"],["makeshift_funnel","rubber"],["funnel","alloy"],["metal_funnel","metal"]]){
    part(ids,b=>{
        const [c,h,d]=trim[mat];
        mount();drum(16,16,13,c,h,d);drum(16,16,9,d,c);drum(16,16,5,ink,h);
        if(b)cut()
    },true)
}
part("tarp_raincatcher_part",b=>{
    floorPan();panel(1,1,30,30,"#3e6967","#8db8ab",slip);
    for(const x of [3,27])for(const y of [3,27])line(x,y,16,16,slip,2);
    four();drum(16,16,4,deep,edge);if(b)tear()
});

// Directional fixtures share a bolted pedestal. The game rotates the entire part by its facing.
const olive=["#627262","#9cae84","#2c4140"],brass=["#ad7746","#f2bd69","#643f38"];
function baseRing(size=13){
    mount();
    drum(15,15,size,slip,edge);
    drum(15,15,size-3,body,steel,rim);
    for(const y of [15-size+2,15+size-2])bolt(15,y)
}
function barrel(y,w,h,c,hi,d,b){
    if(!b){
        r(14,y,w,h,ink);r(15,y+1,w-1,h-2,c);dash(15,y+1,w-1,hi);
        r(13+w,y,2,h,d);dash(13+w,y+1,2,edge)
    }else{
        const end=14+Math.max(7,w-6);
        line(15,y,end,y+1,ink,h);line(16,y+1,end,y+3,c,h-2);
        line(end,y+2,end+3,y+6,ink,3);line(end,y+2,end+3,y+6,cedar)
    }
}
function mounted(ids,form,colors=trim.metal,width=5){
    part(ids,b=>{
        const [c,h,d]=colors;
        const short=form==="automatic",fat=form==="cannon"||form==="heavy",rotary=form==="rotary";
        baseRing(fat?15:12);
        if(form==="cannon"){
            poly(ink,2,7,11,3,20,4,25,10,25,22,20,28,11,29,2,25);
            poly(c,4,8,12,5,19,6,23,11,23,21,19,26,12,27,4,24);
            trail(h,4,23,4,8,11,5,18,5,22,10);trail(d,4,24,12,26,18,26,23,20);
            drum(10,10,5,d,h);bolt(10,10);panel(6,19,10,5,d,h,deep);
            barrel(16-(width>>1),17,width,c,h,d,b);r(16,10,4,12,ink);r(17,11,2,10,h)
        }else if(form==="missile"||form==="rack"){
            const multiple=form==="rack";
            for(const y of multiple?[5,13,21]:[8,17]){
                panel(3,y,26,8,c,h,d);r(23,y+1,4,6,ink);r(24,y+1,1,6,h);
                dash(6,y+2,9,c);dash(7,y+2,3,amber)
            }
            r(10,4,4,25,d);r(10,4,1,25,h)
        }else if(form==="bow"){
            panel(3,13,22,6,c,h,d);dash(4,14,21,silver);
            trail(edge,20,2,10,15,20,29);conduit(20,2,25,15,c,h);conduit(25,15,20,28,c,h);
            if(width>5){panel(5,8,10,5,c,h,d);panel(5,19,10,5,c,h,d)}
        }else if(form==="spray"||form==="hose"){
            const water=form==="hose";
            if(water){
                drum(13,16,10,rust,red,walnut);drum(13,16,6,steel,silver);
                trail(ink,2,9,6,5,14,5,17,8)
            }else{
                for(const y of [5,20]){panel(5,y,15,8,c,h,d);r(12,y+1,2,6,d)}
            }
            barrel(13,15,6,steel,silver,ink,b);
            if(!b){
                panel(24,11,7,10,water?rust:c,water?red:h,ink);
                r(29,12,2,8,silver)
            }
            if(water){r(8,6,2,20,walnut);dash(8,7,6,red)}
        }else if(form==="laser"||form==="coil"){
            const coil=form==="coil";
            panel(4,9,19,14,c,h,d);panel(7,7,7,18,d,edge,deep);
            barrel(12,17,8,slip,edge,deep,b);
            if(!b)for(const x of [17,21,25]){
                r(x,11,2,10,coil?amber:teal);
                r(x,13,1,6,coil?gold:blue)
            }
            if(width>5){r(15,6,6,5,d);r(15,21,6,4,d);dash(16,7,4,h)}
        }else{
            if(rotary){
                for(const y of [10,15,20])barrel(y,16,4,c,h,d,b);
                if(!b){r(25,9,3,15,deep);r(25,9,1,15,h)}
            }else{
                barrel(16-(width>>1),short?15:17,width,c,h,d,b)
            }
            panel(4,10,16,12,c,h,d);panel(2,13,8,6,d,h,ink);
            panel(9,12,10,8,slip,h,deep);dash(12,14,5,silver);
            if(fat||rotary){
                panel(6,5,11,7,olive[0],olive[1],olive[2]);
                for(let x=8;x<15;x+=3)r(x,6,1,5,d)
            }
            if(!short){r(12,20,4,6,d);r(12,21,1,4,h)}
            if(form==="launcher"){drum(14,16,8,c,h,d);drum(14,16,4,d,h)}
        }
        if(b)cut(13,16)
    },true)
}
mounted("m249 mounted_m1918 mounted_m250","automatic");
mounted("mounted_1919browning mounted_m1919browning_stinger mounted_m240 mounted_m60 mounted_PKM","heavy",trim.metal,5);
mounted("mounted_browning mounted_m2browning_sawn","heavy",trim.heavy,7);
mounted("mounted_rm298 mounted_rm614","heavy",trim.carbon,6);
mounted("mounted_25mm_autocannon mounted_25mm_autocannon_sawn","heavy",olive,8);
mounted("mounted_25mm_autocannon_crude","heavy",trim.timber,8);
mounted("mounted_m134 mounted_bigun mounted_25mm_rotary_cannon","rotary",trim.heavy);
mounted("mounted_m1874_gatling","rotary",brass);
mounted("mounted_gatling_mech_laser_rebuilt","rotary",trim.alloy);
mounted("mounted_mk19","launcher",olive,9);
mounted("tow_launcher tow_turret","missile",olive);
mounted("hellfire_turret mounted_m202_flash","rack",trim.heavy);
mounted("mounted_surv_rocket_launcher mounted_mininuke_launcher","missile",trim.timber);
mounted("mounted_tank_manual mounted_tank_auto","cannon",olive,9);
mounted("mounted_tank_manual_105mm","cannon",olive,7);
mounted("mounted_howitzer","cannon",trim.heavy,11);
mounted("mounted_tank_crude mounted_tank_crude_105mm mounted_howitzer_crude","cannon",trim.metal,9);
mounted("mounted_3in_ordnance_rifle mounted_makeshift_cannon","cannon",trim.timber,8);
mounted("mounted_huge_crossbow mounted_launcher_ballista mounted_slingshot_cannon","bow",trim.timber,6);
mounted("mounted_rep_crossbow mounted_carbon_rep_crossbow","bow",trim.carbon);
mounted("mounted_helsing mounted_tihar mounted_nailrifle","automatic",trim.timber);
mounted("mounted_emp_gun mounted_hk_g80 mounted_coilgun","coil",trim.carbon);
mounted("mounted_heavy_rail_rifle mounted_rebar_rifle","coil",trim.heavy,7);
mounted("fusion_gun laser_rifle mounted_recon_mech_laser_rebuilt","laser",trim.alloy);
mounted("mounted_laser_rifle_cheap mounted_laser_maxim","laser",trim.metal);
mounted("laser_cannon mounted_plasma_gun plasma_gun","laser",trim.carbon,8);
mounted("watercannon","hose");
mounted("mounted_chemical_thrower mounted_paintballgun","spray",olive);
mounted("flamethrower mounted_rm451_flamethrower","spray",[rust,red,walnut]);
for(const [id,c,fold] of [
    ["turret_mount turret_mount_manual_steel",trim.metal,false],
    ["turret_mount_manual_wood",trim.timber,false],["turret_mount_manual_carbon",trim.carbon,false],
    ["turret_mount_manual_foldablewood",trim.timber,true],["turret_mount_manual_foldablesteel",trim.metal,true]
]){
    part(id,b=>{
        baseRing(12);drum(15,15,8,...c);drum(15,15,4,ink,c[1]);
        for(const y of [8,20])panel(5,y,21,4,c[0],c[1],c[2]);
        if(fold){bolt(9,9);bolt(9,21)}
        if(b)cut()
    },true)
}


// Lower mounts and components, for incomplete vehicles and individual part previews.
function fitting(ids,draw,scar=cut){
    part(ids,b=>{draw();if(b)scar()})
}
function cog(x,y,d,c=steel,h=silver){
    drum(x,y,d,c,h);drum(x,y,Math.max(3,d-3),slip,c);
    for(const [dx,dy] of [[0,d-2],[0,2-d],[d-2,0],[2-d,0]])r(x+dx-1,y+dy-1,2,2,deep);
    bolt(x,y)
}
for(const [id,size,steer,mat] of [
    ["wheel_mount_light",6,false,"metal"],["wheel_mount_light_steerable",6,true,"metal"],
    ["wheel_mount_light_wood",6,false,"timber"],["wheel_mount_light_steerable_wood",6,true,"timber"],
    ["wheel_mount_medium",9,false,"metal"],["wheel_mount_medium_steerable",9,true,"metal"],
    ["wheel_mount_heavy",12,false,"heavy"],["wheel_mount_heavy_steerable",12,true,"heavy"],
    ["wheel_mount_skateboard",5,true,"metal"]
]){
    fitting(id,()=>{
        const [c,h,d]=trim[mat];conduit(15,1,15,30,c,h);
        if(steer){conduit(5,8,26,22,c,h);bolt(5,8);bolt(26,22)}
        panel(13-size,11,size*2+6,10,c,h,d);cog(16,16,size,c,h)
    })
}
for(const [ids,c] of [
    ["plating_bone bone_plating",["#b8ad90",bone,"#665248"]],
    ["plating_chitin",["#564b53","#9c7165","#332c35"]],
    ["plating_acidchitin",["#526357",moss,"#303942"]],
    ["plating_wood",trim.timber],["plating_steel",trim.metal],["plating_superalloy",trim.alloy],
    ["plating_carbon",trim.carbon],["plating_spiked",trim.heavy],["plating_hard",trim.heavy],["plating_military",olive]
]){
    part(ids,b=>{
        panel(0,0,32,32,...c);
        for(const y of [4,12,20])panel(2,y,28,8,...c);
        if(ids.includes("chitin")||ids.includes("bone"))for(const x of [7,16,25])drum(x,16,5,...c);
        if(ids==="plating_military")for(const x of [7,20])r(x,1,4,29,c[2]);
        if(ids==="plating_spiked")for(const y of [5,13,21])for(const x of [5,14,23])poly(edge,x-2,y+4,x+3,y-2,x+2,y+5);
        four();if(b)tear()
    })
}
fitting("rebar_plate",()=>{
    for(const i of [4,11,18,25]){
        conduit(i,1,i,30,walnut,cedar);conduit(1,i,30,i,walnut,cedar)
    }
},tear);
fitting("spring_plate",()=>{
    panel(10,3,12,26,slip,edge,ink);
    for(let i=5;i<26;i+=4)conduit(7,i+2,22,i,steel,edge)
});
for(const [id,n,diesel] of [
    ["engine_1cyl",1,false],["engine_1cyl_large",1,true],["engine_vtwin",2,false],["engine_inline4",4,false],
    ["engine_v6",6,false],["engine_v8",8,false],["engine_v12",12,false],["diesel_engine_i6",6,true],
    ["diesel_engine_v6",6,true],["diesel_engine_v8",8,true],["diesel_engine_v12",12,true]
]){
    part(id,b=>{
        const c=diesel?olive[0]:slip,h=diesel?olive[1]:edge,w=n<3?16:n===4?22:28,x=(32-w)/2;
        foot();panel(x,5,w,22,c,h,ink);
        const inline=n===1||id.includes("inline")||id.includes("_i6");
        const count=inline?n:n/2,step=Math.floor((w-4)/count);
        for(let i=0;i<count;i++){
            const u=x+2+i*step;
            for(const y of inline?[10]:[7,19]){
                const height=inline?11:6;
                panel(u,y,step,height,steel,silver,deep);
                r(u+1,y+2,Math.max(1,step-3),height-3,diesel?olive[2]:slip)
            }
        }
        if(!inline){panel(6,12,20,8,diesel?steel:rust,diesel?edge:amber,deep);dash(10,15,12,ink)}
        else r(x+2,22,w-4,2,steel);
        cog(x+2,16,5);bolt(x+w-2,10);bolt(x+w-2,22);
        if(b)tear()
    })
}
function motor(ids,d,color=teal,cover=false){
    fitting(ids,()=>{
        foot();const x=16-d,y=16-d+2;
        panel(x,y,d*2,d*2-4,steel,edge,ink);
        for(let i=x+3;i<16+d-3;i+=4){
            r(i,y+1,2,d*2-6,slip);r(i,y+1,1,d*2-7,edge)
        }
        if(cover)panel(x+3,12,d*2-6,8,slip,color,ink);
        panel(16+d-4,12,6,8,steel,silver,ink);r(x+2,y+1,3,d*2-6,color);
        cog(x+1,15,Math.max(4,Math.floor(d/2)),slate,color)
    })
}
motor("engine_electric_tiny",7);motor("engine_electric_small engine_electric_sea_scooter",9);
motor("engine_electric",11);motor("engine_electric_large",13);
motor("engine_electric_enhanced",12,blue,true);motor("engine_electric_super",14,amber,true);
motor("alternator_bicycle",7,cedar,true);motor("alternator_motorbike",8,cedar,true);
motor("alternator_car",10,cedar,true);motor("alternator_truck",12,cedar,true);
motor("generator_7500w",14,red,true);motor("door_motor",7,edge,true);
for(const [id,w] of [["engine_steam_makeshift",16],["engine_steam_small",20],["engine_steam_medium",24]]){
    fitting(id,()=>{
        foot();panel(16-w/2,6,w,20,wood,honey,walnut);
        for(const x of [10,20])r(x,6,3,20,slip);
        drum(11,13,7,slip,edge);cog(20,19,8,brass[0],brass[1])
    },tear)
}
for(const [id,size] of [["engine_turbine_small",9],["engine_turbine_medium",11],["engine_turbine_large",14],["engine_steam_turbine",13]]){
    fitting(id,()=>{
        foot();drum(16,16,size,slip,edge);
        for(let i=0;i<8;i++){
            const a=i*Math.PI/4;line(15,15,15+Math.round((size-2)*Math.cos(a)),15+Math.round((size-2)*Math.sin(a)),id.includes("steam")?cedar:steel,2)
        }
        cog(16,16,5)
    })
}
fitting("foot_pedals",()=>{
    conduit(0,15,30,15);conduit(9,5,22,25);
    for(const [x,y] of [[5,4],[18,24]])panel(x,y,11,5,steel,edge,deep);
    cog(16,16,6)
});
fitting("hand_rims",()=>{drum(16,16,14,slate,silver);drum(16,16,10,deep,steel);conduit(8,9,22,22);bolt(16,16)});
fitting("hand_paddles",()=>{
    conduit(5,26,25,5,wood,honey);line(5,26,10,21,wood,5);line(21,10,26,5,wood,5);
    line(5,26,10,21,honey);line(21,10,26,5,honey)
});
fitting("controls",()=>{
    foot();drum(16,16,12,slate,edge);drum(16,16,9,deep,ink);
    for(const [x,y] of [[8,10],[8,22],[25,16]])line(15,15,x,y,steel,2);
    drum(16,16,5,steel,silver)
});
fitting("dashboard",()=>{
    foot();panel(4,2,25,28,slip,edge,deep);
    for(const y of [9,22]){drum(15,y,6,deep,silver);line(15,y,18,y-2,amber)}
    for(const y of [8,12,16,20])r(23,y,2,2,silver)
});
function consoleUnit(ids,color,n=1){
    fitting(ids,()=>{
        panel(4,5,24,22,steel,edge,ink);tile(7,8,18,11,deep);
        dash(9,10,12,color);dash(9,12,8,color);
        if(n>=2){r(19,12,3,4,color);dash(9,15,7,color)}
        for(let i=0;i<n;i++){r(8+i*4,21,3,3,deep);dash(8+i*4,21,2,silver)}
    })
}
consoleUnit("controls_electronic",teal,3);consoleUnit("drive_by_wire_controls",edge,3);
consoleUnit("programmable_autopilot robot_controls",blue,4);consoleUnit("cam_control",teal,2);
consoleUnit("tracker",moss,2);consoleUnit("vehicle_alarm",red,1);consoleUnit("controls_turret",amber,4);
consoleUnit(["bomber controls"],red,4);
fitting("sonar_array",()=>{
    panel(3,3,26,26,slip,edge,deep);
    for(const d of [10,7,4])drum(16,16,d,deep,teal);line(16,16,22,10,moss)
});
fitting("omnicam",()=>{
    panel(5,6,22,20,slip,edge,deep);drum(16,16,9,steel,edge);drum(16,16,6,deep,teal);
    dash(14,13,3,cold)
});
fitting("vehicle_clock",()=>{
    drum(16,16,11,steel,edge);drum(16,16,9,deep,silver);
    trail(silver,11,14,16,16,19,10);bolt(16,16)
});
fitting("stereo",()=>{
    panel(3,6,26,20,slip,edge,deep);tile(10,9,12,6,deep);
    for(const y of [11,14])dash(12,y,8,teal);
    for(const x of [8,23])drum(x,17,4,steel,silver);
    for(let x=10;x<22;x+=4)r(x,21,3,2,edge)
});
fitting("black_box",()=>{
    panel(5,5,22,22,rust,amber,ink);tile(8,8,16,14,deep);
    for(const y of [11,15,19])dash(10,y,11,steel);four(6,6)
});
fitting("NBC_seal",()=>{panel(3,3,26,26,olive[0],olive[1],deep);mesh(6,6,20,20);drum(16,16,6,steel,silver)});
fitting("vp_portal_tap",()=>{
    panel(2,2,28,28,slip,teal,ink);
    for(let i=0;i<4;i++){r(5+i*3,5+i*3,22-i*6,22-i*6,i%2?deep:teal)}
    four()
});
fitting("laser_designator_part",()=>{
    panel(3,11,20,10,slip,edge,ink);panel(18,9,10,14,steel,edge,deep);r(24,13,3,6,red)
});
fitting("turret_autoloader",()=>{
    panel(3,5,26,22,deep,edge,ink);for(let x=5;x<26;x+=5)panel(x,7,5,18,slate,edge,deep);
    panel(3,13,26,6,slip,silver,ink)
});
for(const [id,w,h] of [["headlight",16,14],["motorcycle_headlight",13,12],["wide_headlight",17,24],["headlight_reinforced",18,16],["wide_headlight_reinforced",18,25]]){
    part(id,b=>{
        const x=28-w,y=16-Math.floor(h/2);
        panel(1,10,x+5,12,body,lit,rim);
        panel(x,y,w,h,steel,edge,deep);
        panel(x+4,y+2,w-6,h-4,b?slip:silver,b?steel:bone,slate);
        for(let i=y+4;i<y+h-3;i+=4)dash(x+5,i,w-8,b?deep:id.includes("reinforced")?slate:cold);
        if(b)cut(20,16)
    },true)
}
for(const [id,w,c] of [["aisle_lights",26,cold],["atomic_lamp",18,blue],["atomic_light",11,lichen]]){
    part(id,b=>{
        const x=16-(w>>1);panel(x,10,w,12,steel,edge,ink);
        panel(x+2,12,w-4,8,b?deep:c,b?slip:cold,slate);if(b)cut()
    })
}
for(const [id,w] of [["horn_bicycle",13],["horn_car",18],["horn_big",23],["horn_ship",26]]){
    fitting(id,()=>{
        const x=16-Math.floor(w/2),h=Math.round(w*.4);
        drum(x+3,16,6,slate,silver);
        poly(ink,x+3,13,x+w,15-h,x+w,17+h,x+3,19);
        poly(steel,x+4,14,x+w-1,17-h,x+w-1,15+h,x+4,18);
        line(x+4,14,x+w-2,17-h,edge);r(x+w-3,19-h,2,2*h-6,deep)
    })
}
fitting("beeper",()=>{panel(7,7,18,18,steel,edge,ink);mesh(10,10,12,12);bolt(8,8)});
fitting("inboard_mirror",()=>{conduit(4,15,17,15);panel(11,5,10,22,steel,edge,ink);pane(13,7,6,18)});
part("wing_mirror",b=>{
    conduit(4,16,14,16);panel(10,7,13,18,body,lit,ink);r(12,9,4,13,b?deep:silver);if(b)cut()
},true);
fitting("seatbelt",()=>{
    foot();conduit(4,4,24,25,deep,slate);conduit(4,26,24,25,deep,slate);panel(19,20,9,8,slate,silver,ink);dash(21,22,5,red)
});
fitting("seatbelt_heavyduty",()=>{
    foot();for(const [x,y] of [[4,4],[4,26],[23,3],[23,27],[30,15]])conduit(x,y,15,15,deep,slate);
    panel(11,11,10,10,slip,silver,ink);r(13,13,6,5,rust)
});
fitting("motorcycle_kickstand",()=>{conduit(6,6,22,23);panel(16,22,12,5,slip,edge,ink);bolt(7,6)});
fitting("muffler",()=>{
    conduit(0,15,32,15);panel(5,9,21,14,steel,silver,slip);for(const x of [9,20])r(x,9,2,14,slip)
});
fitting("towel_hanger",()=>{
    panel(5,8,5,16,slip,edge,deep);panel(22,8,5,16,slip,edge,deep);conduit(7,15,23,15)
});
fitting("bike_rack",()=>{
    for(const y of [4,15,26])conduit(0,y,26,y);conduit(13,3,13,26)
});
fitting("door_lock cargo_lock",()=>{
    panel(10,6,12,15,slate,silver,ink);tile(12,9,8,10,deep);panel(7,13,18,13,wood,honey,ink);
    r(15,17,2,5,deep);dash(14,17,4,ink)
});
for(const [id,c,s] of [["jumper_cable jumper_cable_debug",amber,1],["jumper_cable_heavy",red,2],["hd_tow_cable",steel,3]]){
    fitting(id,()=>{
        r(0,14,32,s+2,ink);r(0,15,32,s,c);
        panel(11,11,10,10,slip,edge,ink);dash(13,14,6,c)
    })
}
fixture("veh_microwave",()=>{pane(5,5,17,21);for(const y of [8,13,18])r(23,y,3,3,deep)});
fixture("mountable_heater",()=>{mesh(5,5,22,22);for(const y of [9,14,19])dash(7,y,18,wood)});
fixture("water_purifier",()=>{
    for(const x of [6,17]){panel(x,4,9,23,teal,silver,deep);r(x+2,9,5,12,slip)}
});
fitting("water_faucet",()=>{
    drum(10,18,7,slate,silver);conduit(9,17,14,8);conduit(14,8,23,8);conduit(23,8,23,15);dash(6,18,10,silver)
});
fitting("reins_tackle yoke_harness",()=>{
    for(const y of [7,23]){conduit(0,15,22,y,wood,honey);drum(23,y,6,walnut,cedar)}
    conduit(19,6,19,23,wood,honey)
});


// Working vehicles. The forward edge faces east before rotation.
const yellow=["#ac6839","#ffc878","#613b32"];
for(const [id,width,mat] of [
    ["crane_medium crane_medium_internal",10,yellow],["crane_small",7,trim.metal],["crane_small_wood",7,trim.timber],
    ["crane_tiny",5,yellow]
]){
    part(id,b=>{
        floorPan();drum(10,16,10,...mat);drum(10,16,6,slip,edge);
        const y=16-(width>>1);
        panel(8,y,20,width,...mat);
        panel(18,y+1,11,width-2,steel,edge,ink);
        r(24,16,3,10,ink);r(25,16,1,9,silver);
        trail(silver,25,25,24,27,21,28,19,26,20,24);bolt(10,16);
        if(b)cut(19,16)
    })
}
for(const id of ["forklift_fork","forklift_fork_carbon"]){
    fitting(id,()=>{
        const c=id.endsWith("carbon")?trim.carbon:trim.metal;
        panel(0,4,9,24,...c);
        for(const y of [6,22]){
            panel(4,y,26,5,...c);dash(26,y+2,4,silver);bolt(6,y+2)
        }
    },()=>cut(8,12))
}
fitting("air_jack",()=>{
    panel(4,6,24,19,steel,edge,ink);
    conduit(6,8,23,22,yellow[0],yellow[1]);conduit(6,22,23,8,yellow[0],yellow[1]);
    cog(16,16,5)
});
fitting("roller_drum",()=>{
    floorPan();panel(4,-1,24,34,steel,silver,ink);
    r(8,0,4,32,edge);r(18,0,8,32,slip);
    for(const y of [1,25]){panel(0,y,20,6,...yellow);bolt(16,y+2)}
},tear);
fitting("plow",()=>{
    for(const y of [5,23])conduit(0,15,19,y);
    poly(ink,9,0,18,0,27,16,18,32,9,32,16,16);
    poly(steel,11,0,16,0,24,16,16,32,11,32,18,16);
    trail(silver,16,0,24,16,16,31);trail(slip,12,0,19,16,12,31);
    for(const y of [2,26])dash(12,y,6,amber)
},()=>cut(17,16));
for(const id of ["seed_drill","seed_drill_advanced"]){
    fitting(id,()=>{
        for(let y=2;y<32;y+=6){conduit(7,y,25,y);r(19,y,4,5,slip)}
        panel(3,-1,14,34,...olive);
        for(let y=1;y<32;y+=8)panel(6,y,9,7,steel,edge,deep);
        if(id.endsWith("advanced")){r(15,0,4,32,slate);r(16,0,1,32,amber)}
    },tear)
}
for(const id of ["reaper","reaper_advanced","tearer"]){
    fitting(id,()=>{
        const c=id==="tearer"?trim.heavy:yellow;
        panel(1,-1,18,34,...c);mesh(4,2,11,28);
        for(let y=0;y<32;y+=4){
            poly(ink,18,y,31,y+2,18,y+5);dash(18,y+1,8,edge);dash(18,y+2,10,steel)
        }
        if(id==="reaper_advanced"){r(6,0,3,32,c[0]);r(6,0,1,32,c[1])}
    },tear)
}
for(const [id,n] of [["rockwheel",1],["roadheader",2]]){
    part(id,b=>{
        for(const y of n===1?[16]:[7,24]){
            const d=n===1?13:8;
            panel(0,y-4,22,9,...yellow);drum(17,y,d,slip,edge);
            for(let i=0;i<12;i++){
                const a=i*Math.PI/6,x=17+Math.round((d-1)*Math.cos(a)),yy=y+Math.round((d-1)*Math.sin(a));
                r(x-1,yy-1,3,3,steel);dash(x-1,yy-1,2,silver)
            }
            cog(17,y,d-3)
        }
        if(b)cut(16,n===1?16:10)
    })
}
for(const [id,c,heavy] of [
    ["ram_alloy",trim.alloy,false],["ram_carbon",trim.carbon,false],["ram_hardsteel",trim.heavy,true],
    ["ram_military_horizontal",olive,true],["ram_spiked",trim.metal,true],["ram_steel",trim.metal,false],
    ["ram_wood",trim.timber,false],["ram_chitin",["#69424c","#a16965","#39293b"],false],
    ["ram_bone",["#ac997f",bone,"#614e4a"],false],["ram_acidchitin",olive,false],
    ["ram_mattress",[silver,cold,steel],true]
]){
    part(id,b=>{
        for(const y of [5,23]){panel(-1,y,19,6,c[2],steel,ink);bolt(6,y+3)}
        const x=heavy?6:12;
        panel(x,-1,26-x,34,...c);r(21,0,3,32,c[2]);r(20,0,1,32,c[1]);
        for(const y of [4,14,24]){
            if(id==="ram_spiked"){poly(ink,22,y-3,32,y,22,y+4);dash(22,y,8,edge)}
            else if(id==="ram_mattress")r(x,y,19,2,wood);
            else if(id.includes("chitin")||id==="ram_bone")drum(18,y,5,...c);
            else{dash(x+1,y,8,c[2]);bolt(x+3,y)}
        }
        if(b)cut(17,16)
    })
}
for(const [id,c] of [["spike",trim.metal],["spike_wood",trim.timber]]){
    fitting(id,()=>{
        poly(ink,0,8,32,16,0,24);poly(c[0],0,10,29,16,0,21);
        line(1,11,27,16,c[1]);dash(0,16,25,c[2]);panel(2,6,6,20,...c)
    })
}
for(const id of ["blade_horizontal","blade_vertical"]){
    fitting(id,()=>{
        poly(ink,7,0,15,0,24,16,15,32,7,32,17,16);
        poly(steel,10,0,14,0,22,16,14,32,10,32,19,16);
        trail(silver,14,0,22,16,14,31);conduit(0,15,16,15);
        if(id.endsWith("vertical"))turn()
    })
}
fitting("ladder_3",()=>{
    for(const x of [6,23])conduit(x,-1,x,32,wood,honey);
    for(let y=3;y<32;y+=8)conduit(6,y,23,y,cedar,honey)
},()=>cut(9,13));

// Marine fittings and flotation.
part("boat_board",b=>{
    planks();for(const y of [1,26])panel(-1,y,34,6,wood,honey,walnut);
    for(const x of [4,24]){r(x,6,3,20,walnut);r(x,6,1,20,cedar)}
    if(b)tear()
});
part("raft_board",b=>{
    for(const y of [0,8,16,24])panel(-1,y,34,8,cedar,honey,walnut);
    for(const x of [5,25]){r(x,0,3,32,walnut);r(x,0,1,32,honey)}
    if(b)tear()
});
for(const [id,mat] of [["plastic_boat_hull","rubber"],["metal_boat_hull","metal"],["carbonfiber_boat_hull","carbon"],["aluminium_boat_hull","alloy"]]){
    part(id,b=>{
        const [c,h,d]=trim[mat];
        r(0,1,32,30,ink);r(0,3,32,26,body);r(0,6,32,20,c);
        dash(0,3,32,lit);dash(0,6,32,h);dash(0,25,32,d);dash(0,28,32,slip);
        for(const y of [10,21]){dash(0,y,32,d);dash(0,y+1,32,h)}
        r(7,7,3,17,d);r(7,7,1,17,h);if(b)tear()
    },true)
}
part("sea_scooter_hull",b=>{
    poly(ink,1,6,18,5,28,10,31,16,28,22,18,27,1,26);
    poly(body,3,8,17,7,27,12,29,16,27,20,17,25,3,24);
    trail(lit,3,8,17,8,26,13);panel(3,11,17,10,slip,silver,deep);
    if(b)tear()
},true);
for(const [id,large] of [["water_wheel",false],["xl_water_wheel",true]]){
    fitting(id,()=>{
        const x=large?2:6;
        for(let y=1;y<32;y+=6)panel(x,y,32-2*x,6,wood,honey,walnut);
        for(const xx of [x+2,27-x]){r(xx,0,3,32,deep);r(xx,0,1,32,steel)}
        conduit(0,15,31,15);bolt(16,16)
    })
}
for(const [id,d] of [["sail",10],["sail_large",14]]){
    fitting(id,()=>{
        const x=16-d;
        conduit(x,2,x,28,wood,honey);
        poly(ink,x+1,3,16+d,12,16+d,21,x+1,28);
        poly(silver,x+2,5,15+d,13,15+d,20,x+2,26);
        trail(cold,x+2,6,14+d,14,14+d,19);
        line(x+2,14,13+d,16,steel)
    },tear)
}
for(const pirate of [false,true])part(pirate?"mounted_pirate_flag":"mounted_american_flag",b=>{
    mount();conduit(6,3,6,28);panel(7,4,23,18,deep,steel,ink);
    if(pirate){
        oval(18,11,5,4,silver);r(16,13,5,3,silver);
        for(const x of [15,20])r(x,10,2,2,deep);
        line(11,15,25,19,edge);line(11,19,25,15,edge)
    }else{
        for(let j=0;j<7;j++)r(8,5+j*2,20,2,j%2?bone:rust);
        r(8,5,9,8,"#33537d");for(const y of [6,9])for(const x of [9,12,15])dash(x,y,1,cold)
    }
    if(b)cut()
},true);
for(const [id,outer] of [["gas_sac_buoyancy_cell gas_sac_buoyancy_cell_external",true],["inflatable_airbag inflatable_section",false]]){
    fitting(id,()=>{
        for(const y of outer?[0,15]:[3,16]){
            panel(-1,y,34,outer?17:13,slate,edge,deep);dash(0,y+3,32,steel)
        }
        for(const x of [6,23])r(x,outer?0:3,2,outer?32:26,ink)
    })
}
part("airship_balloon airship_balloon_external",b=>{
    r(0,0,32,32,"#aa9475");r(0,3,32,24,"#c4ae8e");
    for(const y of [2,15,28]){dash(0,y,32,"#907c66");dash(0,y+1,32,"#ead4ad")}
    r(4,0,1,32,"#715843");r(5,0,1,32,honey);
    if(b)tear()
});

// Airframe seams, wing tips, rotor hubs and nacelles.
for(const mat of ["metal","carbon","wood"])for(const mode of ["wing","lit_wing","spoiler"]){
    if(mode==="spoiler"&&mat==="wood")continue;
    for(const side of ["left","right","horizontal"]){
        const stem=mode+"_"+mat;
        const timber=mat==="wood",tip=side!=="horizontal",spoiler=mode==="spoiler";
        part([stem+"_"+side,stem+"_external_"+side],b=>{
            const [c,h,d]=trim[timber?"timber":mat],face=timber?wood:body;
            const left=spoiler?8:0,right=spoiler?24:32;
            if(tip){
                poly(ink,left,32,left,14,left+5,1,right-5,1,right,10,right,32);
                poly(face,left+2,32,left+2,14,left+6,3,right-6,3,right-2,11,right-2,32);
                trail(h,left+3,30,left+3,14,left+7,4,right-7,4,right-3,12,right-3,31);
                if(mode==="lit_wing"){
                    panel(12,2,8,7,b?slip:side==="left"?rust:pine,b?steel:side==="left"?red:lichen,ink)
                }
            }else{
                r(left,0,right-left,32,ink);r(left+2,0,right-left-4,32,face);
                if(mode==="lit_wing")panel(5,11,6,10,b?slip:silver,b?slate:bone,deep)
            }
            const y=tip?10:0;
            r(left+2,y,3,32-y,d);r(left+3,y,1,32-y,h);
            r(right-7,y,5,32-y,c);r(right-5,y,1,32-y,h);
            if(!spoiler){
                r(12,y,2,32-y,d);r(14,y,1,32-y,c);bolt(13,19);
                if(timber)r(19,y,1,32-y,walnut)
            }else if(tip)r(4,6,24,4,d);
            if(b)cut(16,18);if(side==="right")flipY()
        },!timber)
    }
}
function rotor(id,n,d,swatch,onRoof=true,phase=0){
    part(id,b=>{
        const [c,h,dark]=swatch;
        if(onRoof)baseRing(10);else{panel(0,11,18,10,slip,edge,deep);drum(16,16,7,c,h)}
        for(let j=0;j<n;j++){
            const a=phase+2*Math.PI*j/n;
            const k=b&&j===0?Math.floor(d*.45):d;
            const x=14+Math.round(k*Math.cos(a)),y=14+Math.round(k*Math.sin(a));
            line(14,14,x,y,dark,4);line(15,15,x+1,y+1,c,2);line(14,14,x,y,h);
            r(x+1,y+1,2,2,b&&j===0?rust:gold)
        }
        cog(16,16,5);if(b)cut()
    },onRoof)
}
rotor("heavy_duty_military_rotor",5,14,olive,true,.22);
rotor("heavy_duty_military_blackhawk_rotors",4,14,olive,true,.64);
rotor("heavy_duty_military_osprey_rotors",3,14,olive,true,.4);
rotor("small_civilian_rotors",3,13,trim.metal,true,.15);
rotor("gyrocopter_rotors",2,14,trim.metal,true,.86);
rotor("wind_turbine",3,11,trim.alloy,false,.6);rotor("xl_wind_turbine",3,14,trim.alloy,false,.6);
rotor("propeller_metal",2,14,trim.metal,false,1.31);rotor("propeller_wood",2,14,trim.timber,false,1.31);
part("drone_rotors",b=>{
    for(const x of [8,24])for(const y of [8,24]){
        conduit(x-1,y-1,15,15);line(x-4,y-4,x+3,y+3,slip,3);line(x-4,y-4,x+3,y+3,silver);
        drum(x,y,3,steel,edge)
    }
    drum(16,16,5,body,lit);if(b)cut()
},true);
for(const id of ["hover_repulsor","vtol_thruster","hovercraft_section"]){
    part(id,b=>{
        floorPan();drum(16,16,15,steel,silver);drum(16,16,12,deep,slip);
        if(id==="hover_repulsor"){drum(16,16,9,teal,blue);drum(16,16,6,deep,steel)}
        else for(let i=0;i<10;i++){
            const a=i*Math.PI/5;line(15,15,15+Math.round(10*Math.cos(a)),15+Math.round(10*Math.sin(a)),id==="vtol_thruster"?steel:pine,2)
        }
        cog(16,16,5);if(b)tear()
    })
}
for(const id of ["jet_thruster","jet_thruster_external"]){
    part(id,b=>{
        if(!id.endsWith("external"))foot();
        poly(ink,0,3,13,6,28,3,32,6,32,26,28,29,13,26,0,29);
        poly(slip,2,5,13,8,28,5,32,8,32,24,28,27,13,24,2,27);
        for(const y of [9,13,17,21]){dash(2,y,27,steel);dash(2,y+1,27,deep)}
        for(const x of [3,17,26])panel(x,6,5,20,steel,silver,deep);
        if(b)tear()
    })
}

// Road vehicle bodywork joins along mount edges. The paint masks follow the
// painted panels and window frames, leaving rubber, glass and bed liners clear.
{
    function ribbedFloor(broken) {
        r(0, 0, 32, 32, ink);
        for (let y = 1; y < 32; y += 4) {
            dash(0, y, 32, "#223540");
            dash(0, y + 1, 32, "#304852");
        }
        if (broken) cut(17, 19);
    }

    part(["trunk_ribbed_floor", "cargo_space_ribbed_floor"], b => ribbedFloor(b));
    part("trunk_tailgate", b => {
        ribbedFloor(b);
        r(0, 0, 7, 32, deep);
        r(2, 0, 3, 32, "#536b74");
        dash(2, 13, 3, silver);
        r(5, 0, 2, 32, ink);
        if (b) line(2, 10, 6, 21, rust, 2);
    });

    function fenderOpening() {
        poly(ink, 4, 0, 7, 5, 11, 8, 22, 8, 26, 5, 29, 0);
        trail("#293c46", 7, 0, 10, 5, 23, 5, 26, 0);
        trail(lit, 4, 1, 7, 6, 11, 9, 22, 9, 26, 6, 29, 1);
    }

    for (const [side, right] of [["left", false], ["right", true]]) {
        for (const [kind, fender] of [["pillar", false], ["fender", true]]) {
            part("halfboard_rear_" + kind + "_" + side, b => {
                r(0, 0, 32, 32, rim);
                r(0, 1, 32, 27, body);
                r(0, 15, 32, 10, "#2a5565");
                dash(0, 15, 32, lit);
                dash(0, 27, 32, "#47838e");
                if (fender) fenderOpening();
                else {
                    poly(rim, 11, 15, 16, 15, 21, 28, 15, 28);
                    trail("#47838e", 17, 15, 21, 24);
                }
                if (b) tear();
                if (right) flipY();
            }, true);
        }

        part("windshield_split_pane_" + side, b => {
            r(0, 0, 32, 32, rim);
            r(0, 1, 32, 10, body);
            dash(0, 2, 32, lit);
            dash(0, 9, 32, "#47838e");
            r(0, 27, 32, 5, body);
            (b ? shatteredPane : pane)(2, 11, 28, 16);
            if (!b) dash(4, 14, 24, slate);
            r(14, 11, 4, 16, deep);
            if (right) flipY();
        }, true);
        part("reinforced_windshield_barred_" + side, b => {
            r(0, 0, 32, 32, rim);
            r(0, 1, 32, 10, body);
            dash(0, 2, 32, lit);
            r(0, 27, 32, 5, body);
            pane(2, 11, 28, 16);
            for (const x of [7, 12, 18, 23]) {
                r(x, 12, 2, 14, ink);
                r(x + 1, 13, 1, 12, steel);
            }
            if (b) crack();
            if (right) flipY();
        }, true);
    }

    function frontPanel(style, broken) {
        r(0, 0, 27, 32, body);
        r(0, 0, 6, 32, rim);
        r(6, 0, 2, 32, lit);
        r(22, 0, 8, 32, rim);
        if (style === "low") {
            poly("#3b7480", 8, 0, 14, 0, 20, 12, 20, 32, 16, 32, 16, 14);
            r(23, 0, 5, 32, ink);
            r(24, 0, 1, 32, slate);
            dash(25, 16, 3, steel);
        } else if (style === "smooth") {
            r(9, 0, 16, 32, "#3b7480");
            r(24, 0, 3, 32, lit);
            r(27, 0, 3, 32, "#2a5565");
            r(29, 0, 1, 32, ink);
        } else if (style === "bar") {
            r(17, 0, 13, 32, ink);
            r(17, 0, 2, 32, steel);
            r(27, 0, 2, 32, steel);
            for (let y = 1; y < 32; y += 4) dash(20, y, 7, slate);
        } else {
            r(20, 0, 9, 32, ink);
            r(20, 0, 1, 32, steel);
            r(25, 0, 1, 32, slate);
            for (let y = 1; y < 32; y += 4) dash(21, y, 6, "#304852");
        }
        if (broken) cut(21, 18);
    }

    part("halfboard_slat_grille", b => frontPanel("slat", b), true);
    part("halfboard_smooth_front", b => frontPanel("smooth", b), true);
    part(["halfboard_bar_grille", "halfboard_bar_grille_wide", "halfboard_bar_grille_cover"], b => frontPanel("bar", b), true);
    part(["halfboard_low_profile", "halfboard_low_profile_cover", "carbon_halfboard_low_profile", "xlhalfboard_low_profile"], b => frontPanel("low", b), true);

    for (const [corner, right] of [["nw", false], ["ne", true]]) {
        part(["halfboard_low_profile_" + corner, "aluminum_halfboard_low_profile_" + corner, "xlhalfboard_low_profile_" + corner], b => {
            poly(ink, 0, 3, 14, 3, 28, 15, 30, 32, 0, 32);
            poly(body, 0, 6, 13, 6, 25, 17, 26, 32, 0, 32);
            trail(lit, 0, 6, 13, 6, 25, 17, 26, 31);
            trail(deep, 8, 8, 17, 16, 23, 25, 24, 32);
            if (!b) {
                trail(ink, 17, 12, 23, 17, 26, 24);
                trail(silver, 18, 12, 24, 17, 26, 22);
                line(19, 12, 24, 16, cold);
            } else {
                cut(18, 19);
            }
            if (right) flipY();
        }, true);
    }

    for (const [side, right] of [["left", false], ["right", true]]) {
        part("board_ribbed_" + side, b => {
            r(0, 0, 32, 32, rim);
            r(0, 1, 32, 28, body);
            dash(0, 2, 32, lit);
            dash(0, 27, 32, "#47838e");
            for (const x of [1, 9, 17, 25]) {
                r(x, 4, 2, 22, "#2a5565");
                r(x + 2, 4, 1, 22, "#47838e");
            }
            dash(0, 30, 32, "#536b74");
            dash(4, 30, 4, red);
            dash(20, 30, 4, silver);
            if (b) tear();
            if (right) flipY();
        }, true);
    }

}

// Armored vehicles. Keep the gun tube continuous across the existing line of
// halfboards. Only the projecting end of a barrel has ground beneath it.
for (const section of ["mantlet", "tube", "muzzle", "muzzle_overhang", "brake"]) {
    const brake = section === "brake";
    part("hdhalfboard_gun_" + section, broken => {
        const end = brake || section.startsWith("muzzle");
        if (section !== "muzzle_overhang" && !brake) {
            r(0, 0, 32, 32, chassis);
            for (const y of [0, 25]) {
                r(0, y, 32, 7, body);
                dash(0, y, 32, lit);
                bolt(5, y + 3);
            }
        }
        const length = end ? 28 : 32;
        r(0, 10, length, 14, ink);
        r(0, 11, length, 10, slip);
        r(0, 12, length, 5, steel);
        dash(0, 13, length, silver);
        dash(0, 20, length, deep);
        if (section === "mantlet") {
            poly(ink, 0, 1, 12, 1, 24, 9, 24, 23, 12, 31, 0, 31);
            poly(body, 0, 3, 12, 3, 22, 10, 22, 22, 12, 29, 0, 29);
            trail(lit, 0, 3, 12, 3, 21, 10);
            for (const y of [6, 23]) bolt(6, y);
            panel(0, 9, 23, 14, rim, lit, deep);
            for (const x of [4, 9, 14, 19]) r(x, 11, 2, 9, steel);
        } else if (end) {
            const x = brake ? 5 : 17;
            panel(x, 7, 30 - x, 18, slip, silver, deep);
            if (brake) for (const i of [9, 14, 19]) r(i, 10, 3, 11, ink);
            panel(24, 8, 7, 16, ink, steel, deep);
        } else {
            panel(4, 9, 5, 14, steel, edge, deep);
        }
        if (broken) cut(end ? 18 : 12, 16);
    }, section !== "muzzle_overhang" && !brake);
}

// Cooling louvers on the engine deck and sloping plates on the glacis.
part("hdhalfboard_engine_deck", broken => {
    panel(0, 0, 32, 32, body, lit, rim);
    panel(3, 4, 26, 24, rim, steel, deep);
    for (let x = 6; x <= 24; x += 4) {
        r(x, 6, 3, 19, ink);
        r(x, 6, 1, 19, steel);
    }
    dash(5, 15, 22, chassis);
    four(3, 3);
    if (broken) tear();
}, true);
part("hdhalfboard_glacis", broken => {
    r(0, 0, 32, 32, body);
    r(0, 0, 3, 32, rim);
    r(4, 0, 1, 32, lit);
    r(24, 0, 8, 32, chassis);
    r(24, 0, 2, 32, lit);
    r(30, 0, 2, 32, ink);
    for (const y of [4, 26]) {
        bolt(9, y);
        bolt(21, y);
    }
    panel(12, 9, 9, 13, rim, steel, deep);
    r(15, 12, 3, 7, edge);
    if (broken) tear();
}, true);

// Exposed hydraulic ram and articulated knuckle, aligned to the cutter head.
for (const tip of [false, true]) {
    part(tip ? "hdframe_boom_tip" : "hdframe_boom", broken => {
        for (const y of [6, 20]) {
            r(0, y, 32, 7, ink);
            r(0, y + 1, 32, 4, body);
            dash(0, y + 1, 32, lit);
        }
        conduit(0, 15, 29, 15);
        if (tip) {
            drum(21, 16, 12, body, lit, rim);
            drum(21, 16, 7);
            bolt(21, 16);
        } else {
            panel(2, 10, 25, 12, steel, silver, deep);
            for (const x of [5, 22]) r(x, 9, 3, 14, rim);
            trail(ink, 0, 4, 17, 4, 24, 8, 31, 8);
        }
        if (broken) cut();
    }, true);
}

// Emergency markings remain legible independently of the body's paint.
for (const side of ["left", "right"]) {
    part("door_shield_stripe_" + side, (broken, open) => {
        door("door_front_left", broken, open);
        if (!open) {
            r(0, 22, 32, 6, cold);
            dash(0, 25, 32, slate);
            poly(ink, 9, 17, 22, 17, 21, 25, 16, 30, 10, 25);
            poly(gold, 11, 18, 20, 18, 19, 24, 16, 28, 12, 24);
            r(14, 20, 3, 4, deep);
            if (broken) cut(19, 20);
        }
        if (side === "right") flipY();
    }, true, true);
    part("board_medical_emblem_" + side, broken => {
        bodyPanel("board", "vertical", "metal", false);
        // Match the hospital sign so emergency vehicles read in the same family.
        r(0, 11, 32, 10, "#c3d0af");
        dash(0, 11, 32, "#dee5cc");
        oval(16, 16, 12, 12, ink);
        oval(16, 16, 11, 11, "#405f4b");
        dash(11, 8, 9, "#6e9270");
        r(14, 9, 5, 15, "#f5f8f1");
        r(9, 14, 15, 5, "#f5f8f1");
        if (broken) tear();
        if (side === "right") flipY();
    }, true);
    part(["board_striped_shutter_" + side, "stowboard_striped_shutter_" + side], broken => {
        panel(0, 1, 32, 30, body, lit, rim);
        tile(3, 4, 26, 19, deep);
        for (let y = 5; y < 22; y += 4) {
            dash(4, y, 24, edge);
            r(4, y+1, 24, 2, steel);
        }
        panel(10, 15, 12, 6, deep, silver, ink);
        for (let x = -4; x < 32; x += 8) {
            line(x, 28, x+4, 24, gold, 2);
            line(x+3, 28, x+7, 24, red, 2);
        }
        if (broken) tear();
        if (side === "right") flipY();
    }, true);
}

// Swept sections end at the existing mount boundary and join the inboard wing.
const sweptWingFamilies = [
    ["wing_metal_external", ["left", "right"], trim.alloy, false],
    ["lit_wing_metal_external", ["left", "right"], trim.alloy, true],
    ["wing_carbon_external", ["left", "right"], trim.carbon, false],
    ["lit_wing_carbon_external", ["left", "right"], trim.carbon, true],
    ["wing_carbon", ["left"], trim.carbon, false],
];
for (const [family, sides, material, illuminated] of sweptWingFamilies) {
    const [seam, highlight, shade] = material;
    for (const side of sides) {
        part(`${family}_swept_${side}`, (broken) => {
            poly(ink, 0, 0, 7, 0, 32, 31, 32, 32, 0, 32);
            poly(body, 0, 1, 5, 1, 30, 32, 0, 32);
            poly(chassis, 0, 0, 3, 0, 20, 32, 0, 32);
            trail(shade, 4, 0, 13, 13, 21, 25, 26, 31);
            trail(lit, 6, 1, 17, 15, 29, 30);
            line(0, 24, 12, 24, seam);
            line(11, 22, 17, 29, highlight);
            if (broken) {
                poly(ink, 13, 13, 21, 17, 15, 24, 11, 19);
                trail(rust, 13, 13, 11, 19, 15, 23);
            }
            if (illuminated) {
                pip(3, 5, broken ? rust : side === "left" ? red : lichen);
            }
            if (side === "right") flipY();
        }, true);
    }
}

part("carbon_halfboard_pointed_nose", (broken) => {
    poly(ink, 0, 0, 12, 4, 29, 12, 32, 16, 29, 20, 12, 28, 0, 32);
    poly(body, 0, 2, 12, 6, 29, 14, 31, 16, 28, 18, 12, 26, 0, 30);
    poly(chassis, 0, 17, 30, 16, 12, 26, 0, 30);
    trail(lit, 0, 4, 12, 8, 24, 13);
    dash(15, 15, 13, steel);
    if (broken) cut(13, 16);
}, true);

part("windshield_framed_front", (broken) => {
    r(0, 0, 32, 32, rim);
    r(3, 0, 25, 32, body);
    pane(0, 0, 25, 32);
    r(23, 0, 5, 32, body);
    r(27, 0, 3, 32, chassis);
    r(24, 0, 1, 32, lit);
    line(3, 25, 21, 9, "#3e7782");
    if (broken) crack();
}, true);

for (const [family, material] of [["halfboard", trim.metal], ["aluminum_halfboard", trim.alloy]]) {
    part(`${family}_tail_boom`, (broken) => {
        const [seam, highlight, shade] = material;
        r(0, 7, 32, 18, rim);
        r(0, 8, 32, 15, body);
        dash(0, 9, 32, lit);
        dash(0, 21, 32, shade);
        dash(0, 16, 32, seam);
        r(2, 8, 2, 15, shade);
        r(4, 9, 1, 12, highlight);
        bolt(10, 13);
        bolt(24, 19);
        if (broken) cut(15, 16);
    }, true);
}

for (const [shape, vented] of [["jet_nacelle", false], ["vented_nacelle", true]]) {
    part(`halfboard_${shape}`, (broken) => {
        poly(ink, 0, 8, 6, 4, 25, 4, 31, 9, 31, 23, 25, 28, 6, 28, 0, 24);
        poly(body, 2, 9, 7, 6, 24, 6, 29, 10, 29, 22, 24, 26, 7, 26, 2, 23);
        r(0, 11, 8, 10, deep);
        r(1, 12, 3, 8, steel);
        trail(lit, 6, 8, 11, 7, 23, 7, 28, 11);
        r(22, 9, 3, 14, steel);
        if (vented) {
            panel(10, 11, 11, 10, chassis, slate, deep);
            for (const y of [13, 16, 19]) dash(13, y, 6, steel);
        } else {
            oval(27, 16, 4, 9, edge);
            oval(28, 16, 3, 7, deep);
            dash(26, 16, 5, steel);
        }
        if (broken) cut(16, 16);
    }, true);
}

// The stabilizers meet the gearbox on the tail centerline.
for (const side of ["left", "right"]) {
    part(["halfboard_tail_fin_" + side, "aluminum_halfboard_tail_fin_" + side], broken => {
        poly(ink, 2, 2, 13, 2, 29, 32, 3, 32);
        poly(body, 4, 4, 12, 4, 26, 32, 5, 32);
        trail(lit, 5, 30, 4, 4, 11, 4, 25, 31);
        line(9, 13, 11, 31, rim);
        dash(4, 8, 10, cold);
        r(4, 5, 9, 3, broken ? slip : side === "left" ? red : lichen);
        if (broken) cut(13, 23);
        if (side === "right") flipY();
    }, true);
}
part(["halfboard_tail_hub", "aluminum_halfboard_tail_hub"], broken => {
    r(3, 0, 26, 32, ink);
    r(5, 0, 22, 32, body);
    r(16, 7, 16, 18, rim);
    r(16, 8, 16, 15, body);
    dash(17, 9, 15, lit);
    drum(14, 16, 12, chassis, lit, rim);
    for (const d of [-1, 1]) {
        line(13, 15, 13 + d * 6, 15 + d * 13, ink, 3);
        line(13, 15, 13 - d * 12, 15 + d * 5, ink, 3);
        line(14, 16, 14 + d * 6, 16 + d * 13, silver);
        line(14, 16, 14 - d * 12, 16 + d * 5, silver);
    }
    drum(14, 16, 4);
    if (broken) cut();
}, true);

// The tapered hull ends meet at the same beam as the occupied sections.
function smallBoatOutline(material, tapered) {
    const [surface, highlight, shade] = material;
    if (tapered) {
        poly(ink, 0, 2, 9, 3, 20, 6, 29, 11, 32, 16, 29, 21, 20, 26, 9, 29, 0, 30);
        poly(surface, 0, 4, 9, 5, 19, 8, 27, 12, 30, 16, 27, 20, 19, 24, 9, 27, 0, 28);
        trail(highlight, 0, 4, 10, 5, 20, 8, 28, 13);
        trail(shade, 0, 27, 10, 26, 20, 23, 27, 19);
    } else {
        r(0, 2, 32, 28, ink);
        r(0, 4, 32, 24, surface);
        dash(0, 4, 32, highlight);
        dash(0, 27, 32, shade);
    }
}
function plankedFloor(width) {
    for (const y of [10, 15, 20]) {
        dash(0, y, width, walnut);
        dash(0, y + 1, width, cedar);
    }
}
for (const direction of ["bow", "stern"]) {
    part("boat_board_planked_" + direction, broken => {
        smallBoatOutline(trim.timber, true);
        plankedFloor(21);
        trail(honey, 21, 11, 28, 15, 27, 18);
        if (direction === "stern") flipX();
        if (broken) cut(12, 16);
    });
}
part("seat_wood_light_planked_bench", broken => {
    smallBoatOutline(trim.timber, false);
    plankedFloor(32);
    panel(12, 5, 9, 23, cedar, honey, walnut);
    r(13, 9, 1, 13, honey);
    bolt(16, 8);
    bolt(16, 24);
    if (broken) cut();
});

for (const hull of ["plastic_boat_hull", "carbonfiber_boat_hull"]) {
    for (const direction of ["bow", "stern"]) {
        part(hull + "_narrow_" + direction, broken => {
            smallBoatOutline([body, lit, rim], true);
            trail(ink, 0, 13, 11, 13, 26, 16, 11, 19, 0, 19);
            trail(cold, 0, 14, 11, 14, 24, 16, 11, 18, 0, 18);
            panel(6, 9, 8, 14, deep, silver, ink);
            dash(7, 14, 6, slate);
            if (hull.startsWith("carbon")) {
                for (const y of [9, 21]) dash(0, y, 4, slate);
            }
            if (direction === "stern") flipX();
            if (broken) cut(12, 16);
        }, true);
    }
}
part("seat_recessed_cockpit", broken => {
    smallBoatOutline([body, lit, rim], false);
    dash(0, 14, 32, cold);
    dash(0, 18, 32, cold);
    oval(15, 16, 13, 10, ink);
    oval(15, 16, 11, 8, silver);
    oval(15, 16, 10, 7, deep);
    panel(7, 11, 8, 10, slate, edge, ink);
    dash(17, 13, 6, slip);
    dash(17, 19, 6, slip);
    if (broken) cut();
}, true);
part("plastic_boat_hull_raised_bow", broken => {
    smallBoatOutline([body, lit, rim], true);
    poly(rim, 0, 6, 13, 9, 27, 16, 13, 23, 0, 26);
    poly(body, 0, 8, 12, 10, 25, 16, 12, 22, 0, 24);
    trail(lit, 0, 8, 12, 11, 22, 15);
    panel(1, 12, 9, 8, deep, silver, ink);
    if (broken) cut(12, 16);
}, true);
part("seat_straddle", broken => {
    smallBoatOutline([body, lit, rim], false);
    for (const y of [6, 22]) panel(4, y, 20, 4, deep, edge, ink);
    trail(ink, 24, 7, 27, 16, 24, 25);
    panel(4, 10, 18, 12, slip, steel, ink);
    dash(7, 12, 12, slate);
    dash(22, 16, 4, amber);
    if (broken) cut();
}, true);
part("trunk_tapered_stern", broken => {
    smallBoatOutline([body, lit, rim], true);
    panel(0, 8, 16, 16, body, lit, rim);
    panel(5, 10, 7, 12, deep, silver, ink);
    bolt(7, 16);
    flipX();
    if (broken) cut(20, 16);
}, true);
part("aluminium_boat_hull_ribbed_bow", broken => {
    smallBoatOutline([body, lit, rim], true);
    trail(silver, 0, 6, 12, 7, 22, 11, 29, 16);
    trail(slip, 0, 25, 12, 24, 22, 20, 29, 16);
    for (const y of [11, 16, 21]) dash(0, y, 16, steel);
    bolt(20, 16);
    if (broken) cut(12, 16);
}, true);

// Two-wheeler luggage and fuel tanks replace the generic cargo and seat profiles.
part("box_panniers", broken => {
    conduit(2, 16, 32, 16, steel, silver);
    for (const y of [3, 20]) {
        panel(7, y, 18, 9, body, lit, rim);
        dash(9, y + 2, 11, slip);
        bolt(19, y + 4);
    }
    panel(4, 12, 10, 8, rim, steel, ink);
    r(4, 14, 2, 4, broken ? rust : red);
    if (broken) cut(17, 21);
}, true);
part("saddle_motor_with_tank", broken => {
    conduit(0, 16, 32, 16, steel, edge);
    poly(ink, 0, 10, 10, 9, 19, 6, 28, 9, 32, 13, 32, 19, 28, 23, 19, 26, 10, 23, 0, 22);
    panel(0, 11, 15, 10, slip, slate, ink);
    poly(body, 14, 11, 20, 8, 27, 10, 31, 13, 31, 19, 27, 22, 20, 24, 14, 21);
    trail(lit, 15, 11, 20, 9, 26, 11, 30, 14);
    drum(23, 16, 3, deep, silver);
    if (broken) cut(22, 17);
}, true);
part("saddle_motor_step_through", broken => {
    panel(0, 5, 23, 22, body, lit, rim);
    panel(2, 9, 11, 14, slip, steel, ink);
    for (const y of [10, 15, 20]) dash(14, y, 8, deep);
    poly(body, 22, 3, 27, 5, 29, 11, 32, 13, 32, 19, 29, 21, 27, 27, 22, 29);
    trail(lit, 22, 4, 26, 6, 29, 12, 31, 14);
    r(29, 13, 3, 6, broken ? slate : silver);
    if (broken) cut(20, 16);
}, true);

for (const [direction, length, width] of [
    ["small_front_left", 22, 14], ["small_front_right", 22, 14],
    ["large_rear_left", 32, 25], ["large_rear_right", 32, 25],
]) {
    part("wheel_wide_or_" + direction, broken => {
        const x = (32 - length) >> 1;
        const y = (32 - width) >> 1;
        r(12, 16, 8, 16, ink);
        r(14, 16, 4, 16, steel);
        r(14, 16, 1, 16, silver);
        panel(x, y, length, width, deep, slate, ink);
        for (let step = x + 3; step < x + length - 3; step += 6) {
            trail(steel, step, y + 1, step + 3, 16, step, y + width - 2);
            trail(slip, step + 1, y + 1, step + 4, 16, step + 1, y + width - 2);
        }
        dash(x + 1, 16, length - 2, ink);
        bolt(15, 16);
        if (broken) cut(16, 15);
        if (direction.endsWith("right")) flipY();
    });
}
for (const direction of ["vented_hood", "radiator_grille", "grille_with_axle", "boiler"]) {
    part("halfboard_" + direction, broken => {
        const boiler = direction === "boiler";
        const grille = direction === "radiator_grille" || direction === "grille_with_axle";
        if (direction === "grille_with_axle") {
            r(12, 0, 8, 32, ink);
            r(14, 0, 4, 32, steel);
            r(14, 0, 1, 32, silver);
        }
        panel(grille ? 0 : -1, 7, grille ? 29 : 34, 18, body, lit, rim);
        if (boiler) {
            for (const x of [4, 22]) r(x, 8, 3, 16, steel);
            dash(1, 13, 31, lit);
            drum(15, 9, 4, deep, edge);
        } else if (grille) {
            panel(19, 8, 9, 16, deep, silver, ink);
            for (const y of [11, 14, 17, 20]) dash(21, y, 5, steel);
            r(26, 9, 2, 3, broken ? slate : amber);
            r(26, 21, 2, 3, broken ? slate : amber);
        } else {
            dash(0, 11, 32, lit);
            for (const y of [18, 20, 22]) dash(8, y, 16, rim);
            drum(23, 9, 4, deep, edge);
        }
        if (broken) cut(14, 17);
    }, true);
}

writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n");
const cols=30;
grid=blank(cols*34+2,Math.ceil(states.length/cols)*34+2,ink);
for(const [i,cell] of states.entries()){
    const x=2+(i%cols)*34,y=2+Math.floor(i/cols)*34;
    r(x,y,32,32,"#273e49");
    cell.forEach((row,j)=>row.forEach((c,k)=>{if(c)r(x+k,y+j,1,1,c)}))
}
png(new URL("./sample.png",import.meta.url),grid,2);
console.log(registered.size,"keys",entries.length,"profiles",art.size,"sprites",masks.size,"masks");
