// Cataclysm: Fault Lines. Dusk trap overlays and ground items. Node 22.2+.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out,{recursive:true});
let grid;
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
function r(x, y, w, h, c) {
    x = Math.round(x);
    y = Math.round(y);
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

const steel="#5c7e8b", iron="#344c5d", wood="#855843", bark="#4d3739", cedar="#b57b52", honey="#dfac76",
      ember="#b54237", violet="#95669c", lilac="#df9ccd",
      ocean="#436d91", glacier="#8cbace", olive="#5f765b", shade="#08192273";
const tiles=[], proof=[], used=new Set();
// draw_trap gates discovery. Never select a shape based on adjacent trap IDs.
function sprite(id,draw){
    if(used.has(id))throw Error("Duplicate "+id);
    used.add(id);
    grid=blank(32,32);draw();
    const fg="hazards_"+id;
    if(!grid.some(row=>row.some(Boolean)))throw Error("Empty "+fg);
    png(new URL(fg+".png",out),grid);
    proof.push({id,grid});tiles.push({id,fg,rotates:false})
}
function placed(id,draw){sprite("tr_"+id,draw)}
function pickup(id,draw,rx=10){
    sprite(id,()=>{oval(16,25,rx,2,shade);draw()})
}
function pin(x,y,c=silver){
    r(x-1,y-1,3,3,ink);dash(x-1,y-1,2,c);dash(x,y,1,steel)
}
function glint(x,y,c=cold){
    dash(x-2,y,5,c);r(x,y-2,1,5,c);dash(x,y,1,bone)
}
function rod(x,y,X,Y,c=steel,h=silver){
    line(x-1,y-1,X-1,Y-1,ink,4);
    line(x,y,X,Y,c,2);line(x,y,X,Y,h)
}
function disc(x,y,w,h,m=slate,hi=silver,d=deep){
    oval(x,y+1,w,h,ink);oval(x,y,w-1,h,d);
    oval(x,y-1,w-2,h-1,m);dash(x-Math.floor(w/2),y-h+1,w-1,hi)
}
function wire(x,y,X,Y,c){
    line(x,y-1,X,Y-1,ink);line(x,y+1,X,Y+1,ink);line(x,y,X,Y,c)
}
function anchor(x,y,c=amber){
    tile(x-2,y-4,5,9,iron);dash(x-1,y-3,3,silver);
    r(x-1,y-1,3,3,c);dash(x-1,y+2,3,deep)
}
function tension(c=red){
    wire(3,19,28,12,c);
    anchor(3,19,c);anchor(28,12,c);
    dash(10,17,3,bone);dash(21,14,2,gold)
}
function coil(x,y,c=steel){
    for(const v of [y+3,y]){
        oval(x,v,8,6,ink);oval(x,v-1,7,5,c);
        oval(x,v-1,5,4,ink);oval(x,v-1,4,3,deep);
        dash(x-3,v-6,7,silver)
    }
    r(x-5,y+2,3,7,bark);dash(x-5,y+3,3,honey)
}
function disturbedSoil() {
    // Patches obscure the body, leaving its identifying jaw or cap visible.
    for (const [x, y, width, height] of [
        [5, 17, 5, 4], [8, 11, 4, 3], [23, 11, 4, 3],
        [26, 18, 4, 4], [22, 23, 6, 3], [11, 24, 5, 3],
    ]) {
        oval(x, y + 1, width, height, "#31262c9c");
        oval(x, y, width, height - 1, "#644d40");
        dash(x - width + 2, y - 1, width, "#9c7958");
        dash(x, y + 1, Math.min(3, width), "#514137");
    }
    for (const [x, y] of [[3, 23], [23, 7], [8, 7], [12, 28], [27, 25]]) {
        dash(x, y, 2, "#937459b0");
    }
}
function shard(x,y,size,lean=1){
    const tip=x+Math.round(size*.5)*lean;
    poly(ink,x-4,y-1,tip,y-size-2,x+3,y-2,x,y+2);
    poly(teal,x-2,y-1,tip,y-size,x+2,y-1,x,y+1);
    line(x-2,y-1,tip,y-size,blue);dash(x-2,y-1,2,cold)
}

// Low, scattered or spread-out hazards keep most of the host floor readable.
placed("bubblewrap",()=>{
    poly("#123140bd",2,8,27,6,30,22,6,26);
    poly("#7dc6c090",3,8,26,7,29,21,6,24);
    trail(blue,3,8,26,6,28,14);line(6,23,28,20,teal);
    for(let j=0;j<3;j++)for(let i=0;i<5;i++){
        const x=6+4*i+j,y=11+5*j-Math.floor(i/2);
        oval(x,y,1,1,slate);dash(x-1,y-1,2,cold);dash(x,y,1,teal)
    }
    line(26,7,28,19,silver);dash(24,21,4,cold)
});
placed("glass",()=>{
    for(const [x,y,l,d] of [[5,18,4,1],[11,11,5,1],[11,24,8,1],[19,17,5,-1],[24,23,6,1],[25,10,4,-1]])shard(x,y,l,d);
    dash(6,23,2,blue);dash(19,25,2,teal);glint(19,9)
});
placed("nailboard",()=>{
    oval(16,21,14,6,shade);
    for(const y of [9,18]){
        poly(ink,1,y+3,27,y-1,31,y+6,5,y+11);
        poly(wood,3,y+4,26,y+1,29,y+5,5,y+9);
        line(4,y+4,26,y+1,honey);line(8,y+7,26,y+4,bark);
        for(const x of [7,14,22]){
            const v=y+7-Math.floor(x/6);
            line(x-1,v,x+1,v-6,ink,3);line(x,v,x+2,v-6,silver);
            dash(x+2,v-6,1,cold);dash(x-1,v,3,ink)
        }
    }
});
for(const buried of [false,true]){
    placed(buried?"beartrap_buried":"beartrap",()=>{
        oval(16,19,14,8,shade);
        disc(16,16,14,9,slate,silver,iron);
        oval(16,15,10,6,ink);
        panel(9,12,14,9,steel,silver,deep);
        r(10,14,12,3,slate);dash(11,14,10,amber);
        for(const x of [3,26]){panel(x-1,12,5,9,slate,silver,deep);pin(x+1,16)}
        for(const x of [6,11,16,21]){
            const y=x===11||x===16?6:8;
            poly(ink,x-1,y-1,x+5,y-1,x+2,y+7);
            poly(silver,x,y,x+4,y,x+2,y+5);
            poly(ink,x-1,31-y,x+5,31-y,x+2,24-y);
            poly(teal,x,30-y,x+4,30-y,x+2,25-y);dash(x+1,29-y,2,silver)
        }
        if(buried)disturbedSoil()
    })
}
function caltrop(x,y,glass){
    const h=glass?blue:silver,m=glass?teal:steel;
    line(x-4,y+3,x+3,y-2,ink,3);line(x,y-5,x+2,y+4,ink,2);
    line(x-4,y+3,x+4,y-2,m,2);
    line(x-4,y+3,x+4,y-2,h);line(x,y-5,x+2,y+4,h);
    if(glass){
        poly(teal,x-1,y,x+3,y-6,x+2,y+1);
        line(x-1,y,x+2,y-4,cold);dash(x+2,y-5,1,blue)
    }else{dash(x-1,y-1,3,slate);dash(x,y-4,1,cold)}
}
for(const glass of [false,true]){
    placed(glass?"caltrops_glass":"caltrops",()=>{
        for(const [x,y] of [[7,10],[21,9],[14,18],[25,21],[6,24]]){
            oval(x,y+3,4,1,shade);caltrop(x,y,glass)
        }
        if(glass)glint(23,9)
    })
}
for(const fire of [false,true])for(const buried of [false,true]){
    placed((fire?"mine_incendiary":"landmine")+(buried?"_buried":""),()=>{
        oval(16,20,13,7,shade);
        disc(16,17,13,8,fire?rust:olive,fire?amber:moss,fire?bark:"#344841");
        for(const x of [6,24]){r(x,14,3,6,deep);dash(x,15,3,silver)}
        disc(16,15,8,5,fire?ember:slate,fire?red:silver);
        if(fire){
            stamp(["   g ","  aga"," ragr"," rgar","  rr "],13,11)
        }else{
            dash(11,14,10,red);dash(13,15,6,ember)
        }
        for(const x of [11,21])pin(x,20,fire?amber:silver);
        if(buried)disturbedSoil()
    })
}


// Tension wire stays inside a single cell. A weapon's silhouette does not imply a firing direction.
placed("tripwire",()=>tension());
function can(x,y){
    panel(x,y,6,9,steel,silver,deep);dash(x+1,y+3,4,"#876f60");
    dash(x+1,y+5,4,slate);dash(x+1,y+7,4,silver)
}
placed("can_alarm",()=>{
    for(const [x,y] of [[5,18],[13,16],[21,14]]){
        r(x+2,y,1,4,ink);can(x,y+2)
    }
    tension(silver)
});
function device(kind,x,y){
    if(kind==="incendiary"){
        panel(x,y+2,10,11,ember,red,bark);tile(x+2,y,6,4,slate);
        r(x+3,y+5,4,5,rust);dash(x+4,y+6,2,gold);
        dash(x+2,y+8,6,amber)
    }else if(kind==="acid"){
        tile(x+2,y,6,5,steel);panel(x,y+4,10,10,pine,blue,deep);
        r(x+2,y+7,6,4,moss);dash(x+2,y+7,5,lichen);r(x+2,y+6,1,5,cold)
    }else if(kind==="shock"){
        panel(x,y+2,11,11,slate,silver,deep);
        for(const dx of [1,7])r(x+dx,y,3,3,steel);
        stamp(["  uuu"," utt ","utt  "," uuuu","  ut "," ut  ","u    "],x+3,y+4)
    }else if(kind==="emp"){
        disc(x+5,y+7,7,7,slate,teal);
        for(const d of [2,5,8]){r(x+d,y+3,2,8,deep);r(x+d,y+3,1,8,blue)}
        panel(x+1,y+5,9,5,ocean,teal,deep)
    }else if(kind==="boobytrap"){
        panel(x,y+2,11,11,olive,moss,deep);
        r(x+2,y+1,2,12,bark);r(x+7,y+1,2,12,bark);
        dash(x+1,y+6,9,red);dash(x+1,y+7,9,ember);pin(x+5,y+6,gold)
    }else if(kind==="tesla"){
        for(const i of [0,6]){
            panel(x+i,y+2,6,12,steel,silver,deep);
            for(const v of [4,7,10])dash(x+i+1,y+v,4,gold);
            r(x+i+2,y,2,3,amber)
        }
    }
}
const wireKinds=[
    ["boobytrap","boobytrap","boobytrap",red],
    ["tripwire_incendiary","tripwire_incendiary","incendiary",amber],
    ["tripwire_acid","tripwire_acid","acid",lichen],
    ["tripwire_shock","tripwire_shock","shock",blue],
    ["emp","emp_trap","emp",glacier],
    ["tesla_wire","tesla_wire","tesla",gold]
];
for(const [id,,kind,h] of wireKinds){
    placed(id,()=>{
        if(kind==="tesla"){
            wire(3,11,28,18,h);anchor(3,11,h);anchor(28,18,h);
            r(2,5,3,6,slate);r(27,18,3,6,slate);
            for(const y of [6,9])dash(1,y,5,amber);
            for(const y of [19,22])dash(26,y,5,amber)
        }else{
            wire(3,20,27,13,h);anchor(3,20,h);
            r(9,17,2,3,ink);dash(10,18,4,cold);
            oval(23,22,8,2,shade);device(kind,17,7);
            if(kind==="shock"||kind==="emp"){
                wire(17,14,14,13,silver);pin(15,13,h)
            }
        }
    })
}
function bow(x,y){
    wire(x+15,y-8,x+6,y,silver);wire(x+6,y,x+15,y+8,silver);
    rod(x+15,y-8,x+18,y,wood,honey);rod(x+18,y,x+15,y+8,wood,honey);
    panel(x,y-2,21,6,wood,cedar,bark);dash(x+5,y,17,steel);
    dash(x+12,y,10,silver);r(x+5,y-2,3,5,slate);
    dash(x+19,y-1,3,cold)
}
function longArm(x,y,n,spent=false){
    const two=n===2;
    poly(ink,x,y+1,x+8,y-1,x+13,y-1,x+13,y+5,x+7,y+5,x,y+8);
    poly(wood,x+1,y+2,x+9,y,x+12,y,x+12,y+4,x+7,y+4,x+1,y+6);
    line(x+1,y+2,x+7,y+1,honey);tile(x+8,y-1,16,two?7:5,slate);
    dash(x+9,y,14,silver);dash(x+9,y+2,14,deep);
    if(two)dash(x+9,y+3,14,spent?steel:teal);
    r(x+9,y+1,4,3,steel);dash(x+14,y+3,5,wood);
    r(x+22,y,2,two?5:3,ink)
}
placed("crossbow",()=>{
    oval(16,19,12,4,shade);bow(4,13);wire(4,24,27,21,red);
    rod(8,14,8,22,slate,steel);anchor(3,24);anchor(28,21)
});
for(const [id,n,spent] of [["shotgun_1",1,false],["shotgun_2",2,false],["shotgun_2_1",2,true]]){
    placed(id,()=>{
        oval(15,15,13,4,shade);
        rod(9,10,9,21,wood,cedar);rod(19,10,19,20,wood,cedar);
        longArm(4,8,n,spent);
        for(let j=0;j<n;j++){
            tile(13+j*4,14,4,5,spent&&j?slate:ember);
            dash(14+j*4,15,2,spent&&j?steel:gold)
        }
        wire(3,24,28,21,red);anchor(3,24);anchor(28,21)
    })
}

// The center drive and its outer blade cells are separate trap IDs.
placed("engine",()=>{
    oval(16,22,13,5,shade);
    panel(3,7,26,19,iron,silver,ink);
    for(const x of [7,12,17,22])r(x,9,2,14,steel);
    disc(16,15,10,9,rust,red,bark);
    disc(16,15,7,6,steel,silver);
    for(const x of [7,24])for(const y of [9,22])pin(x,y);
    pin(16,14,amber)
});
placed("blade",()=>{
    trail("#081922b0",3,16,5,11,10,7,16,6,25,9);
    trail(teal,3,15,5,10,10,6,16,5,22,7);
    trail("#081922b0",10,25,17,27,24,24,28,17);trail(steel,11,24,17,26,24,23,28,16);
    poly(ink,3,7,9,9,27,20,29,26,21,24,7,14);
    poly(steel,5,9,10,11,26,21,27,24,21,22,8,14);
    line(5,9,25,21,cold);line(10,14,21,21,teal);
    panel(13,13,6,6,slate,silver,deep);pin(16,16)
});

// Flush fittings remain at rest. No firing, spray, electric arc or released creature.
function compartment(isDrone,compact){
    const x=compact?6:3,y=compact?7:5,w=32-2*x,h=32-2*y;
    panel(x,y,w,h,steel,silver,deep);
    tile(x+2,y+2,w-4,h-4,iron);
    if(isDrone){
        r(15,y+3,2,h-6,ink);
        for(const yy of [y+5,25-y]){
            dash(x+4,yy,5,slate);dash(23-x,yy,5,slate)
        }
        if(!compact){
            for(const xx of [x,28-x])for(const yy of [y+4,24-y])panel(xx,yy,4,5,slate,silver,deep)
        }
        tile(11,12,10,7,deep);
        stamp(["m   m"," pmp ","  l  "," pmp "],14,13)
    }else{
        for(let u=x+5;u<28-x;u+=4){
            r(u,y+4,2,h-8,ink);r(u,y+4,1,h-9,slate);
            dash(u,y+5,1,silver)
        }
        panel(10,12,12,8,steel,silver,deep);dash(12,15,8,iron);
        for(const xx of [12,15,18])dash(xx,16,1,amber)
    }
    for(const u of [x+2,29-x])for(const v of [y+2,29-y])pin(u,v)
}
placed("snare_spear",()=>compartment(false,false));
placed("manhack_hatch",()=>compartment(true,false));
function sprinkler(x,y){
    disc(x,y+4,8,5,slate,silver);r(x-3,y-4,6,9,ink);r(x-2,y-4,4,9,teal);
    r(x+1,y-3,1,8,deep);disc(x,y-4,7,4,steel,blue);
    for(const dx of [-3,0,3])dash(x+dx,y-5,2,ink);dash(x-2,y-7,4,cold)
}
placed("sprinkler",()=>{
    rod(2,21,29,21,iron,steel);for(const x of [6,24])panel(x,17,4,9,slate,silver,deep);
    sprinkler(16,16)
});
placed("dissector",()=>{
    for(const x of [3,22]){
        panel(x,3,7,26,steel,silver,deep);
        for(const y of [6,11,16,21]){tile(x+1,y,5,4,slate);dash(x+2,y+1,3,blue)}
        pin(x+3,5)
    }
    for(const y of [5,25]){dash(9,y,14,ink);dash(10,y+1,12,steel)}
    for(const x of [11,15,19]){r(x,11,2,10,"#102a358c");r(x,13,1,6,teal)}
});


// Freestanding phenomena. Keep the portal and pad recognizable against indoor and outdoor floors.
placed("telepad",()=>{
    poly(ink,3,12,10,5,22,5,29,12,29,23,22,28,10,28,3,23);
    poly(iron,4,12,11,7,21,7,28,12,28,21,21,26,11,26,4,21);
    trail(silver,4,20,4,12,11,7,21,7,27,12);
    disc(16,16,10,7,deep,violet);
    trail(lilac,10,16,16,12,22,16,16,20,10,16);dash(14,16,5,teal);
    for(const x of [6,24]){pin(x,12);pin(x,20);r(x,15,2,3,lilac)}
    dash(12,24,8,violet);dash(15,24,2,cold)
});
placed("portal",()=>{
    oval(16,25,12,3,shade);
    oval(16,16,11,14,"#4e355ac0");oval(16,15,9,13,violet);oval(16,16,8,11,deep);
    oval(16,16,6,9,ink);
    trail(lilac,7,14,9,8,13,4,18,4,23,8,24,13);
    trail("#776393",10,20,11,24,16,27,20,26,24,22,25,16);
    trail(teal,14,8,19,9,21,14,19,19,16,20,14,17);
    trail(blue,11,20,11,14,13,11,16,10);
    dash(15,16,2,lilac);dash(22,12,2,cold);dash(4,17,1,lilac);
    glint(9,7,blue);glint(25,21,lilac)
});
placed("goo",()=>{
    for(const [x,y,w,h] of [[13,18,10,6],[19,14,9,5],[21,21,7,4],[7,9,3,2],[9,26,3,1]]){
        oval(x,y+1,w,h,"#081922be");oval(x,y,w,h,"#35324dc2");
    }
    oval(13,18,8,4,"#293743");oval(20,15,6,4,"#293743");
    trail("#8d7898",4,18,6,15,10,14);trail("#695a80",14,12,18,10,23,11);
    dash(17,10,4,silver);dash(19,20,5,"#8d7898");dash(6,8,3,teal);
    for(const [x,y] of [[12,16],[22,13],[17,22]]){oval(x,y,2,2,iron);dash(x-1,y-1,2,teal)}
});
placed("sinkhole",()=>{
    oval(16,18,10,6,"#472d3773");
    for(const p of [[5,6,11,12,9,15,15,17],[26,4,21,10,24,14,18,17],[3,24,10,19,15,20],[26,27,23,23,24,19,17,17]]){
        for(let j=0;j<p.length-2;j+=2)line(p[j],p[j+1],p[j+2],p[j+3],ink,2);
        trail(wood,...p)
    }
    oval(16,18,5,3,ink);dash(13,15,6,cedar);dash(9,23,4,cedar);
    dash(18,11,2,honey);dash(19,22,2,bark);dash(5,14,3,wood)
});
placed("temple_flood",()=>{
    // The trigger is a loose stone. Water belongs to the triggered event.
    poly("#08192260",6,10,24,7,27,23,9,26);
    trail(ink,6,16,5,9,23,6,24,11);
    trail(silver,7,16,6,10,22,7,23,11);
    trail(ink,8,19,9,25,26,22,25,14);
    trail(steel,9,19,10,23,25,20,24,13);
    trail(amber,18,8,22,8,23,11);
    dash(18,23,5,ink);dash(13,21,3,steel)
});

// Surface accents only. The terrain layer is responsible for the actual hole, spikes or lava.
placed("pit",()=>{
    // Let the connected excavation be the cue. Small earth flecks can
    // carry across the full floor without turning it into a row of icons.
    dash(9, 13, 3, "#a5795c81");
    dash(20, 22, 3, "#4434328a");
    dash(22, 21, 2, "#a5795c81");
});
placed("spike_pit",()=>{
    for(const [x,y] of [[9,18],[15,22],[22,16]]){
        trail(bark,x-2,y+1,x,y-5,x+2,y+1);line(x-1,y,x,y-4,honey);dash(x,y-4,1,bone)
    }
});
placed("glass_pit",()=>{
    for(const [x,y] of [[10,19],[17,15],[22,21]]){
        line(x-2,y,x+1,y-4,teal);dash(x,y-3,2,cold)
    }
    glint(14,21,blue)
});
placed("lava",()=>{
    dash(8, 11, 4, "#f79c5166");
    dash(9, 10, 2, "#ffcf7880");
    dash(21, 19, 4, "#f79c5166");
});

// These are marks on the world, not pickup stacks or extra furniture.
placed("firewood_source",()=>{
    line(8,10,21,23,ink,4);line(8,23,21,10,ink,4);
    for(const [y,Y] of [[11,24],[24,11]]){
        line(9,y,22,Y,pine,2);line(9,y,22,Y,moss)
    }
    dash(10,11,3,lichen);dash(20,22,3,lichen);
    trail(ink,19,7,22,5,27,5,24,9,20,9,19,7);dash(21,7,4,moss)
});
placed("practice_target",()=>{
    for(const [x,y,radius] of [[16,16,10],[16,16,5]]){
        for(let n=0;n<64;n++){
            const a=n*Math.PI/32,u=x+Math.round(Math.cos(a)*radius),v=y+Math.round(Math.sin(a)*radius);
            r(u-1,v-1,3,3,ink)
        }
        for(let n=0;n<64;n++){
            const a=n*Math.PI/32,u=x+Math.round(Math.cos(a)*radius),v=y+Math.round(Math.sin(a)*radius);
            r(u,v,1,1,radius===10?red:bone)
        }
    }
    r(14,14,5,5,ink);r(15,15,3,3,red);
    for(const d of [3,24]){dash(d,16,6,red);r(16,d,1,6,red)}
});
placed("unfinished_construction",()=>{
    for(const x of [5,25])for(const y of [5,25]){
        const sx=x===5?1:-1,sy=y===5?1:-1;
        wire(x,y,x+6*sx,y,silver);
        r(x-1,Math.min(y,y+6*sy),3,7,ink);line(x,y,x,y+6*sy,silver);
        tile(x-2,y-2,5,5,wood);dash(x-1,y-1,3,amber)
    }
    for(const p of [4,24]){
        dash(14,p,4,ink);dash(14,p+1,4,amber);
        r(p,14,2,4,ink);r(p+1,14,1,4,amber)
    }
});

// Deployed camp gear uses wider silhouettes and resting hardware.
placed("cot",()=>{
    oval(16,25,14,3,shade);
    for(const x of [6,22]){
        rod(x,16,x+4,26);rod(x+4,16,x,26)
    }
    panel(2,6,28,17,olive,moss,"#364744");
    for(const y of [6,21]){dash(1,y,30,ink);dash(2,y+1,28,steel)}
    for(const x of [5,25]){r(x,9,2,11,"#384842");pin(x,7);pin(x,21)}
    dash(9,11,12,moss);dash(11,18,11,"#445847")
});
for(const fur of [false,true]){
    placed(fur?"fur_rollmat":"rollmat",()=>{
        const m=fur?wood:ocean,h=fur?honey:glacier,s=fur?bark:deep;
        oval(16,24,14,2,shade);
        panel(2,7,28,18,m,h,s);
        if(fur){
            for(const y of [9,20])stamp(["alggjjlgjlaglgglj"," l aj l  gj j   a"],9,y);
            for(const [x,y] of [[12,13],[16,16],[20,14],[24,12]])trail(s,x,y,x+2,y+2,x+3,y)
        }else{
            for(const x of [10,14,18,22,26]){r(x,9,1,13,slate);r(x+1,9,1,13,steel)}
        }
        panel(2,6,8,19,m,h,s);
        disc(6,23,4,3,m,h);dash(4,22,3,s)
    })
}
for(const [name,m,h,s] of [
    ["funnel","#ae793e",gold,bark],["metal_funnel",steel,silver,iron],["leather_funnel",wood,honey,bark],
    ["birchbark_funnel","#b7a883",bone,"#715648"],["makeshift_funnel",pine,moss,"#2d4845"]
]){
    placed(name,()=>{
        oval(16,25,10,2,shade);rod(9,14,6,24,wood,honey);rod(22,14,25,24,wood,honey);
        r(13,17,6,9,ink);r(14,18,4,7,m);r(14,19,1,6,h);
        poly(ink,4,10,28,10,18,22,14,22);
        poly(m,6,11,26,11,17,21,15,21);line(11,15,15,19,h);
        oval(16,11,12,6,ink);oval(16,10,11,5,h);oval(16,10,9,4,s);
        oval(16,11,6,2,m);dash(14,11,4,ink);dash(10,6,8,h);
        if(name==="birchbark_funnel"){dash(9,9,4,s);dash(17,6,3,s);dash(14,17,3,s)}
        if(name==="makeshift_funnel"){r(5,9,3,6,slate);dash(6,11,4,silver)}
    })
}
placed("raincatcher",()=>{
    poly(ink,2,6,29,6,25,24,16,28,6,24);
    poly(ocean,4,7,27,7,23,22,16,26,8,22);
    for(const x of [3,28])for(const y of [6,23]){
        wire(x,y,15,19,y===6?glacier:slate);pin(x,y,honey)
    }
    trail(blue,4,7,15,10,27,7);
    disc(16,19,5,4,ocean,teal);dash(15,18,3,deep)
});


// The inventory-size forms keep tension wire coiled and parts together in a single bundle.
pickup("blade_trap",()=>{
    panel(7,10,18,15,iron,steel,deep);disc(16,16,7,6,rust,amber,bark);
    for(const y of [13,18]){
        poly(ink,3,y+4,21,y-5,29,y-4,24,y+1,4,y+9);
        poly(steel,5,y+4,21,y-4,27,y-4,24,y,5,y+7);
        line(5,y+4,22,y-4,silver);
        dash(21,y-4,6,cold)
    }
    panel(12,11,7,11,iron,steel,deep);pin(15,16)
});
pickup("board_trap",()=>{
    for(const y of [15,20]){
        panel(4,y,24,6,wood,honey,bark);
        for(const x of [7,13,19,24]){
            line(x-1,y,x+1,y-6,ink,3);line(x,y,x+2,y-6,silver);
            dash(x+2,y-6,1,cold);dash(x-1,y+1,3,ink)
        }
    }
    r(8,14,3,11,bark);r(9,14,1,11,cedar);
    r(20,14,3,11,bark);r(21,14,1,11,cedar)
});
for(const [,id,kind,h] of wireKinds){
    pickup(id,()=>{
        coil(11,16,kind==="tesla"?cedar:steel);
        wire(12,15,17,9,h);
        device(kind,16,10);
        if(kind==="shock"||kind==="emp")pin(13,18,h)
    })
}
for(const glass of [false,true]){
    pickup(glass?"caltrops_glass":"caltrops",()=>{
        caltrop(16,14,glass);caltrop(10,20,glass);caltrop(21,21,glass);
        if(glass)glint(20,10)
    })
}
pickup("glass_shard_trap",()=>{
    shard(10,23,9,1);shard(21,21,11,-1);
    shard(17,24,12,1);dash(9,24,5,silver);glint(14,11)
},8);
for(const fire of [false,true]){
    pickup(fire?"mine_incendiary":"landmine",()=>{
        const m=fire?rust:olive,s=fire?bark:"#344841",h=fire?amber:moss;
        disc(16,20,11,5,m,h,s);tile(5,14,23,8,s);
        r(8,18,16,5,m);dash(7,20,18,h);
        disc(16,15,11,5,m,h,s);disc(16,13,7,4,fire?ember:slate,fire?red:silver);
        if(fire)stamp(["   g ","  aga"," xagx"," xgax","  xx "],13,9);
        else {dash(12,12,8,red);dash(13,13,6,ember)};
        for(const x of [8,24]){tile(x-1,16,3,7,steel);pin(x,18)}
    })
}
pickup("crossbow_trap",()=>{
    coil(12,17);bow(5,13);wire(9,15,7,21,red)
});
for(const n of [1,2]){
    pickup(n===1?"shotgun_trap_single":"shotgun_trap",()=>{
        coil(17,17);longArm(4,10,n);wire(7,17,14,21,red);
        r(12,10,3,n===1?5:8,bark);r(13,10,1,n===1?5:8,honey)
    })
}
pickup("can_alarm_trap",()=>{
    coil(17,15);can(7,16);can(13,14);can(19,16);
    wire(8,20,23,20,cedar);pin(15,20,honey)
});
pickup("snare_spear",()=>compartment(false,true));
pickup("manhack_hatch",()=>compartment(true,true));
pickup("sprinkler_trap",()=>{
    coil(12,16);sprinkler(20,15);
    panel(10,19,8,6,slate,teal,deep)
});
pickup("cot",()=>{
    for(const x of [8,17]){
        rod(x,10,x+6,24);rod(x+7,10,x+1,24)
    }
    rod(5,11,26,11);rod(5,23,26,23);
    panel(5,11,22,11,olive,moss,"#364744");
    for(const x of [9,20]){r(x,10,3,13,deep);pin(x+1,16)}
    dash(13,14,5,moss);dash(14,18,5,pine)
});

writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
const cols=10,stride=34,sheet=blank(cols*stride+2,Math.ceil(proof.length/cols)*stride+2,ink);
for(const [i,{grid:cell}] of proof.entries()){
    const x=2+i%cols*stride,y=2+Math.floor(i/cols)*stride;
    const bg=(i+Math.floor(i/cols))%2?"#345262":"#5b6969";
    for(let v=0;v<32;v++)for(let u=0;u<32;u++)sheet[y+v][x+u]=blend(bg,cell[v][u])
}
png(new URL("../sample.png",out),sheet,3);
console.log(tiles.length+" Dusk hazards");
