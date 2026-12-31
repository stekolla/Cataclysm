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
const stem='transit';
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

const shadow = "#08192280";
const floor = "dusk_t_concrete_01", road = "dusk_t_pavement_01";
const walkway = "dusk_t_sidewalk_00", plank = "dusk_t_floor_02";
const soil = "land_dirt_0", stone = "land_rock_floor_0", ballast = "land_railroad_rubble_0";
const grass = "dusk_t_grass_00", steelDeck = "site_t_metal_floor";
function terrain(ids, base, draw) {
    add(ids,draw,{bg:base});
}
const joins = {
    center:[15], corner:[3,10,12,5], edge:[9,6],
    t_connection:[7,11,14,13], end_piece:[1,2,8,4], unconnected:[0]
};
function connected(ids, base, draw) {
    const id = asList(ids)[0];
    const additional_tiles = [];
    for (const [part,bits] of Object.entries(joins)) {
        const frames = [];
        for (const n of bits) {
            add(id+"_"+n,()=>draw(n));
            frames.push(tiles.pop().fg);
        }
        additional_tiles.push({id:part,fg:frames.length===1 ? frames[0] : frames,bg:base});
    }
    const fg = additional_tiles.at(-1).fg;
    tiles.push({id:ids.includes(" ") ? asList(ids) : ids,fg,bg:base,multitile:true,rotates:false,additional_tiles});
}
function connectedLines(bits, middle, material, bright, wide) {
    const span = [[middle,31],[31,middle],[0,middle],[middle,0]];
    const draw = (color,t,dx=0,dy=0) => {
        span.forEach(([endX,endY],i)=>{
            if (bits & (1 << i)) {
                line(middle+dx,middle+dy,endX+dx,endY+dy,color,t);
                if (i===0) r(middle+dx,26,t,6,color);
                if (i===1) r(26,middle+dy,6,t,color);
            }
        });
    };
    draw(ink,wide);
    draw(material,wide-2,1,1);
    draw(bright,1,1,1);
}
const metalRail = (bits) => {
    connectedLines(bits || 9,14,slate,blue,4);
    if (!bits) dash(12,15,8,iron);
};
connected("t_railroad_track",ballast,metalRail);
connected("t_railroad_track_on_tie",ballast,(bits)=>{
    if (bits === 6) bevel(15,0,15,29,5,oak,tan);
    else bevel(0,15,29,15,5,oak,tan);
    metalRail(bits);
    rim(15,15,2,2,steel,cold);
});
connected("t_railroad_tie",ballast,(bits)=>{
    // Mapgen lays chains of sleepers across pairs of track tiles.
    if (bits === 9 || bits === 1 || bits === 8) bevel(15,0,15,29,5,oak,tan);
    else bevel(0,15,29,15,5,oak,tan);
});
connected("t_railroad_track_small",ballast,(bits)=>{
    connectedLines(bits || 9,11,iron,silver,3);
    connectedLines(bits || 9,19,iron,silver,3);
    for (const y of [4,14,24]) {
        if (bits === 6) r(y,10,2,12,oak);
        else dash(10,y,12,oak);
    }
});
terrain("t_buffer_stop",ballast,()=>{
    metalRail(9); strut(5,22,11,9,iron,silver); strut(23,22,18,9,iron,silver);
    panel(4,9,24,8,cherry,red,oak);
    for (let i=0; i<4; i++) line(5+6*i,15,8+6*i,10,bone,2);
    r(5,9,1,7,shadow);
});
for(const [ids,color] of [["t_crossbuck_wood",oak],["t_crossbuck_metal",iron],["t_railroad_crossing_signal",slate]]) {
    terrain(ids,ballast,()=>{
        r(8,25,17,4,shadow);
        panel(13,8,6,19,color,silver,deep);
        line(7,6,22,12,ink,4); line(22,6,7,12,ink,4);
        line(8,7,22,13,bone,2); line(22,7,8,13,silver,2);
        if(ids==="t_railroad_crossing_signal") {
            panel(3,14,26,9,iron,steel,deep);
            rim(9,18,4,4,rust,red);rim(22,18,4,4,rust,red);
        }
    });
}
for (const [ids,base,color] of [
    ["t_guardrail_bg_dp t_guardrail t_guardrail_hw_air",road,steel],
    ["t_concrete_railing",floor,ash]
]) connected(ids,base,bits=>{
    connectedLines(bits || 6,13,color,silver,7);
    for (const [x,y] of [[11,11],[17,17]]) panel(x,y,4,5,iron,steel,deep);
});

const ramps = [
    ["t_ramp",road],["t_sidewalk_ramp",walkway],["t_concrete_ramp",floor],
    ["t_railroad_track_ramp",ballast]
];
function raisedArrow(up, tint) {
    const y = up ? 9 : 18;
    const d = up ? 1 : -1;
    line(11,y+5*d,15,y,tint,2); line(15,y,20,y+5*d,tint,2);
    line(15,y+1*d,15,y+7*d,tint,2);
}
for (const [id,base] of ramps) for (const up of [true,false]) for (const high of [true,false]) {
    const key = id+"_"+(up?"up":"down")+"_"+(high?"high":"low");
    if (supplied.has(key) || key==="t_concrete_ramp_up_low") continue;
    terrain(key,base,()=>{
        if (base===ballast) metalRail(9);
        r(2,high?4:8,3,high?23:20,ink); r(27,high?4:8,3,high?23:20,ink);
        r(3,high?4:8,1,high?22:19,steel); r(28,high?4:8,1,high?22:19,steel);
        const edge = high ? 3 : 27;
        r(2,edge,28,2,iron); dash(3,edge,26,high ? silver : slate);
        for (const y of [7,13,19,25]) if (base!==ballast) dash(6,y,20,shadow);
        raisedArrow(up,base===road ? silver : blue);
    });
}
for (const [id,base,up] of [
    ["t_slope_up",soil,true],["t_slope_down",soil,false],["t_slope_down_underground",stone,false]
]) terrain(id,base,()=>{
    poly(shadow,0,30,5,14,11,7,22,8,28,15,32,32);
    trail(ash,5,26,8,18,11,15,22,15,26,18,28,25);
    trail(oak,2,29,7,23,9,22,20,22,27,26,31,30);
    raisedArrow(up,silver);
});
terrain("t_rope_up",stone,()=>{
    loop(11,23,9,6,oak,tan); trail(ink,16,21,22,15,25,6,29,2);
    trail(tan,15,22,21,16,24,7,28,2); dash(22,12,4,bone); dash(25,6,3,steel);
});
for (const [id,base,count,broken] of [
    ["t_low_stairs_begin",walkway,3,false],["t_low_stairs_end",walkway,5,false],
    ["t_wood_stairs_up_half",plank,3,false],["t_wood_stairs_up_broken",plank,5,true]
]) terrain(id,base,()=>{
    for(let i=0;i<count;i++) {
        const y=23-4*i,x=4+i;
        if(broken&&i===2) { strut(x,y,x+7,y,oak,tan); continue; }
        panel(x,y,24-i*2,5,wood,tan,oak);
    }
    line(4,27,8,7,iron,2); line(27,27,23,7,iron,2);
    if(broken) trail(ink,20,23,18,20,23,18,19,13);
});

function terminal(palette, status) {
    r(5,25,24,4,shadow);
    panel(7,5,18,22,palette,steel,iron);
    panel(9,7,14,10,deep,silver,coal);
    if(status) { r(11,10,10,4,status); dash(12,11,5,bone); }
    else trail(slate,11,10,15,12,16,11,21,14);
    tab(10,18,12,iron);
    dash(12,23,9,slate); dash(13,24,6,shadow);
}
for(const [id,palette,status] of [
    ["t_card_fp",plum,red],["t_card_industrial",iron,amber],["t_card_military",pine,moss],
    ["t_card_robofac",gun,teal],["t_card_science",steel2,blue],["t_card_reader_broken",ash,null]
]) terrain(id,floor,()=>{
    r(9,25,17,4,shadow); panel(9,8,15,18,palette,steel,iron);
    r(12,10,9,5,deep);
    if (status) { dash(13,12,7,status); pip(12,20,status); }
    else { trail(amber,14,10,16,14,18,13,20,20); r(19,23,2,1,red); }
    r(19,16,2,7,ink);
});
for (const [ids,palette,status] of [
    ["t_elevator_control t_elevator_control_no_roof",steel,teal],
    ["t_elevator_control_off t_elevator_control_off_no_roof",iron,null],
    ["t_nanoforge",iron,amber],["t_ticket_machine",teal,moss]
]) terrain(ids,floor,()=>terminal(palette,status));
terrain("t_elevator t_elevator_no_roof",steelDeck,()=>{
    r(0,26,32,6,iron); dash(0,27,32,steel); dash(0,31,32,deep);
    for(let x=4;x<29;x+=6) line(x,30,x+2,28,amber,2);
});
terrain("t_rad_platform",steelDeck,()=>{
    panel(2,2,28,28,gun,steel,deep);
    for (let y=5;y<28;y+=4) for(let x=5;x<28;x+=4) r(x,y,1,1,slate);
    rim(16,16,7,7,iron,amber);
    for (const [x,y] of [[11,16],[16,11],[20,17]]) rim(x,y,2,2,amber,gold);
    r(15,15,2,2,deep);
});
for(const [id,on] of [["t_utility_light",true],["t_utility_light_off",false]]) terrain(id,floor,()=>{
    panel(11,20,10,8,iron,steel,deep); r(14,10,4,11,iron);
    panel(6,5,20,12,steel,blue,iron);
    r(9,8,14,6,on ? gold : gun); dash(11,9,10,on ? bone : slate);
    if(on) dash(8,16,16,amber);
});
terrain("t_intercom",floor,()=>{
    panel(7,6,18,20,iron,steel,deep);
    for(let y=9;y<18;y+=2) dash(11,y,10,deep);
    pip(11,21,amber); dash(16,21,6,teal);
});
terrain("t_gates_mech_control_lab",floor,()=>{
    mount(4,13,23,14); metalDisk(12,15,7);
    strut(11,15,23,7,iron,steel); rim(24,7,3,3,cherry,red);
    r(20,19,3,5,amber);
});
terrain("t_backboard_in",plank,()=>{
    r(15,14,3,13,iron); panel(4,5,24,9,ash,cold,iron);
    dash(12,8,8,steel); r(12,8,1,4,steel); r(19,8,1,4,steel);
    oval(16,15,6,3,ink); oval(16,15,4,1,cherry);
    trail(silver,12,17,14,21,18,21,20,17);
});
terrain("t_slot_machine",plank,()=>{
    panel(6,4,20,24,plum,silver,deep); panel(9,13,14,8,iron,steel,deep);
    for(let x=11;x<22;x+=4) { r(x,15,2,3,bone); dash(x,16,2,red); }
    r(9,7,14,4,amber); dash(11,8,10,gold);
    r(26,15,2,8,steel); pip(26,13,red);
});
terrain("t_milking_machine",floor,()=>{
    panel(3,22,26,5,iron,silver,deep);
    tubing(6,8,8,16,steel,silver,iron); tubing(18,12,8,12,steel,blue,iron);
    trail(teal,10,12,11,4,18,5,22,14); rim(18,7,3,3,cold,teal);
    dash(7,27,5,ink); dash(22,27,5,ink);
});
terrain("t_tacoma_water_pump",soil,()=>{
    panel(4,19,24,7,ash,silver,iron); tubing(10,8,9,14,teal,silver,iron);
    strut(13,8,20,5,iron,steel); strut(17,14,24,16,steel,silver); r(23,16,3,4,iron);
    r(25,21,2,2,blue); r(25,24,1,2,teal);
});
for (const [id,palette,color,mark] of [
    ["t_pedestal_wyrm",plum,grape,"diamond"],["t_pedestal_temple",ash,bone,"sun"],
    ["t_switch_rg",oak,gold,"switch"],["t_switch_gb",iron,teal,"switch"],
    ["t_switch_rb",grape,plum,"switch"],["t_switch_even",ash,silver,"grid"]
]) terrain(id,stone,()=>{
    const pedestal=mark==="diamond"||mark==="sun";
    panel(5,pedestal?11:15,22,pedestal?15:11,palette,silver,deep);
    poly(ink,5,pedestal?11:15,16,pedestal?4:10,27,pedestal?11:15,16,pedestal?19:23);
    poly(color,7,pedestal?11:15,16,pedestal?6:12,25,pedestal?11:15,16,pedestal?17:21);
    if(mark==="sun") rim(16,11,3,3,amber,gold);
    if(mark==="diamond") poly(deep,13,11,16,8,19,11,16,14);
    if(mark==="switch") { dash(12,15,9,iron); line(15,15,19,10,cold,2); }
    if(mark==="grid") { r(13,13,3,3,iron); r(16,16,3,3,iron); }
});
for (const [id,palette,color,round] of [
    ["t_cvdbody",iron,blue,true],["t_nanofab_body",steel2,teal,false],["t_nanoforge_body",oak,amber,true]
]) terrain(id,floor,()=>{
    panel(1,6,30,23,palette,silver,deep); panel(4,9,24,14,coal,steel,deep);
    if(round) {
        rim(15,16,9,7,palette,silver); rim(15,16,6,4,color,cold);
        trail(iron,12,15,14,17,17,14,19,15);
    } else {
        hatch(5,11,22,9,iron); panel(8,13,16,7,teal,blue,deep);
        r(14,14,4,4,deep); dash(13,16,6,color);
    }
    for(let x=6;x<27;x+=6) pip(x,24,color);
});
terrain("t_nuclear_reactor",floor,()=>{
    r(4,20,24,9,shadow); rim(16,16,14,12,iron,steel);
    rim(16,16,10,9,steel,silver); rim(16,16,7,6,gun,teal);
    rim(16,16,4,4,deep,blue);
    for (const [x,y] of [[7,16],[15,9],[22,16],[15,22]]) pip(x,y,amber);
});
terrain("t_radio_tower",grass,()=>{
    r(6,25,20,4,shadow);
    for (const [x,y] of [[6,25],[21,25],[14,16]]) panel(x,y,6,5,ash,silver,deep);
    strut(8,27,14,3,iron,steel); strut(23,27,16,3,iron,silver);
    for (const [y,w] of [[22,13],[17,10],[12,7],[7,4]]) {
        strut(15-w/2,y,16+w/2,y-5,iron,steel);
    }
    dash(9,5,15,silver); pip(14,1,red);
});
for (const [id,broken] of [["t_missile",false],["t_missile_exploded",true]]) terrain(id,steelDeck,()=>{
    rim(16,19,14,11,gun,steel);
    if (broken) {
        rim(16,18,10,8,deep,slate);
        trail(iron,7,17,12,15,11,8,17,12,20,7,21,14,27,12);
        trail(rust,10,22,13,20,19,23,24,18);
    } else {
        poly(ink,8,25,9,22,11,8,16,1,22,8,23,22,27,25);
        poly(ash,10,23,12,9,16,3,21,9,22,23);
        r(14,9,2,14,silver); dash(12,13,9,cherry); dash(12,17,9,gold);
        poly(steel,8,26,11,19,12,25); poly(steel,20,25,22,19,25,26);
    }
});
finish(11);
