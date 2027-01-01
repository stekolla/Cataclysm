// Cataclysm: Fault Lines — Dusk woodland art. Native pixels, Node 22.2+.
// Uses existing sprite names from the Dusk preview for the shared ground layers.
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

const tallDir=new URL("./tall/",import.meta.url);
mkdirSync(tallDir,{recursive:true});
const tiles=[],tall=[],pictures=new Map(),known=new Set();
const grass="dusk_t_grass_00",dirt="land_dirt_0",mud="land_mud_0";
const spruce="#193e3b",leaf="#557958",sky="#8aaead",walnut="#4d3739",wood="#855843",cedar="#ad7756",honey="#d9a16d",shade="#08192288";
function image(name,draw,large=false,seedName=name){
    seed=hash(seedName);
    const n=large?96:32;
    grid=blank(n,n);
    const key="flora_"+name;
    if(pictures.has(key))throw Error(key);
    draw();
    png(new URL(key+".png",large?tallDir:out),grid);
    pictures.set(key,grid);
    return key;
}
function assign(names,fg,bg,large=false){
    const ids=typeof names==="string"?names.split(" "):names;
    for(const k of ids){
        if(!k||known.has(k))throw Error(k);
        known.add(k);
    }
    const entry={id:ids.length===1?ids[0]:ids,rotates:false,fg};
    if(bg)entry.bg=bg;
    (large?tall:tiles).push(entry);
}
function small(id,fn,bg){
    const name=(Array.isArray(id)?id[0]:id).split(" ")[0].replace(/^[tf]_/,"");
    assign(id,image(name,fn),bg);
}
function silhouette(x,y,w){
    oval(x,y,w,Math.max(1,Math.floor(w*.24)),shade);
}
function sprig(x,y,dx,h=6){
    const s=Math.sign(dx);
    poly("#143237",x-s,y+1,x+dx*.48,y-h,x+dx+s,y-h-1,x+dx*.76,y,x+2*s,y+2);
    poly(leaf,x,y,x+dx*.55,y-h+1,x+dx-s,y-h,x+dx*.7,y-1);
    line(x+s,y-1,x+dx-s,y-h,pine);
    dash(x+dx-s,y-h,2,moss);
}
function stem(x,y,tx,ty){
    line(x,y,tx,ty,spruce,2);
    line(x,y-1,tx,ty,pine);
}
function groundLeaves(w=10) {
    silhouette(16,25,10);
    sprig(16,24,-w);sprig(16,24,w);
}
function daisy(x,y,p,c,center){
    stamp(["  k k  "," kpppk ","kpcpcpk"," pchcp ","kpcpcpk"," kpppk ","  k k  "],x-3,y-3,{p,c,h:center});
}
small("f_dandelion",()=>{
    groundLeaves(12);
    for(const [x,y] of [[9,15],[16,9],[23,12]]){
        stem(16,23,x,y);
        stamp([" kgagk","kgggggk","kawwgak"," kggak","  kkk"],x-3,y-2);
    }
    sprig(16,24,-5,8);sprig(16,24,6,8);
});
small("f_burdock",()=>{
    groundLeaves(13);sprig(16,20,9,7);sprig(16,18,-10,8);
    for(const [x,y] of [[20,8],[12,6]]){
        stem(16,23,x,y);
        stamp([" a a a "," kaapak","kapaaak","kppjppk"," kpmjk ","  kpk  "],x-3,y-3,{a:"#c178a4",j:"#794069"});
    }
});
small("f_chamomile",()=>{
    groundLeaves(9);
    for(const [x,y] of [[8,14],[15,8],[23,13],[15,16]]){
        stem(16,24,x,y);daisy(x,y,cold,bone,amber);
    }
});
small("f_flower_tulip",()=>{
    groundLeaves(12);
    for(const [x,y] of [[10,13],[21,8]]){
        stem(16,24,x,y);
        stamp(["k  k  k","kbkbkbk","kbbssss","kbsssvk"," kssvk ","  kkk"],x-3,y-4,{b:"#c8bce7",s:"#797fbf",v:"#534675"});
    }
    sprig(16,24,6,10);
});
small("f_flower_spurge",()=>{
    groundLeaves();
    for(const [x,y] of [[9,16],[18,14],[24,10],[8,10],[15,6]]){
        stem(16,24,x,y);
        stamp(["  lkml"," kmmmlk"," kllplk","  kmmk"," kmhpmk","  h h"],x-3,y-2);
    }
});
small("f_black_eyed_susan",()=>{
    groundLeaves(12);
    for(const [x,y] of [[8,12],[22,13],[15,7]]){
        stem(16,23,x,y);daisy(x,y,gold,"#e59149",ink);
        r(x-1,y-1,3,3,walnut);r(x,y-1,2,2,ink);
    }
});
small("f_lily",()=>{
    groundLeaves();
    for(const [x,y] of [[9,12],[21,9]]){
        stem(16,24,x,y);
        stamp(["   k k    ","a  b b   a","kababbaabk"," kbabbabk","  kgggak","  abbbaak"," abkakkba","k  k    k"],x-5,y-4,{a:"#ce6682",b:"#f0a89d"});
    }
    sprig(16,22,8,7);
});
small("f_sunflower",()=>{
    groundLeaves(11);r(15,7,3,18,spruce);r(15,9,1,15,moss);
    sprig(16,21,-9,7);sprig(16,18,11,4);
    stamp(["     kkk","   kgkgkgk"," kagggggggak"," kggakkakggk","kggaoooooaggk"," agkojooookga","kgakoookookgk"," agkoookookga","kggaoooooaggk"," kggakkakggk"," kagggggggak","   kgkgkgk","     kkk"],10,2);
});
small("f_chicory",()=>{
    groundLeaves(11);
    for(const [x,y] of [[11,8],[22,6],[10,16],[21,15]]){
        stem(16,23,x,y);daisy(x,y,"#6999bf",blue,slate);
    }
});
small("f_mustard",()=>{
    groundLeaves(12);
    for(const [x,y] of [[8,12],[15,5],[23,10]]){
        stem(16,23,x,y);
        stamp(["  kgk ","kgkggk"," gpg  ","  pgkg","gkp gg","kgp   "],x-2,y-1);
    }
    sprig(16,20,-6,6);sprig(16,19,7,7);
});

function ripple(y){
    dash(4,y,22,"#142e4166");dash(7,y+1,12,"#6eacb6");dash(22,y-1,5,"#508b97");
}
function pads(){
    for(const [x,y,w] of [[10,10,6],[22,21,7],[9,23,4]]){
        oval(x,y+2,w,3,"#163745");
        oval(x,y,w,3,"#386052");oval(x-1,y-1,w-1,2,"#5c865e");
        dash(x-w+2,y-3,6,moss);
        poly("#234951",x,y,x+w,y-1,x+w,y+1);
    }
}
small("f_lilypad",()=>{ripple(25);pads();});
small("f_lotus",()=>{
    ripple(25);pads();
    stamp(["     k "," k   wk  k","kbk kwkwkwk","kbwbwwwbwbk"," kbwgagwbk "," kbwgggwbk","  kbbwbkk","   kkkkk"],11,9,{b:"#e4a68d"});
});
for(const cut of [false,true]){
    small(cut?"f_cattails_harvested":"f_cattails",()=>{
        ripple(26);
        for(let i=0;i<8;i++){
            const x=5+i*3;
            const tx=x-3+rnd(7),ty=cut?16+rnd(6):7+rnd(9);
            stem(x,24,tx,ty);
            line(tx,ty,tx-(i%2?1:-1),ty+4,moss);
        }
        for(const [x,y] of [[9,7],[17,3],[23,9]]){
            if(!cut){
                line(x,24,x,y,"#aa9558");
                stamp([" k ","kok","kjk","kjk","kjk","kok"," k "],x-1,y);
            }else{
                r(x,17,2,8,leaf);dash(x,17,2,honey);
            }
        }
    });
}

// The planter is a shared background. Only the physical plant state changes.
const planter=image("planter",()=>{
    panel(2,12,28,16,wood,honey,walnut);
    tile(4,14,23,8,"#453535");
    for(let j=0;j<11;j++)dash(6+rnd(17),15+rnd(5),2,"#715140");
    for(const x of [7,15,23])r(x,23,2,4,walnut);
    dash(3,22,26,cedar);
});
assign("f_planter",planter);
for(const stage of ["seed","seedling","mature","harvest"]){
    const plant=image("crop_"+stage,()=>{
        if(stage==="seed"){
            oval(16,18,8,2,"#302a2f");oval(16,17,6,2,walnut);
            dash(12,16,7,cedar);
            for(let i of [11,15,19])dash(i,18,2,"#e1b27d");
            return;
        }
        silhouette(16,19,8);
        stem(16,19,16,10);
        sprig(16,16,-7,5);sprig(16,14,7,5);
        if(stage==="seedling")return;
        stem(16,17,18,6);sprig(17,12,-8,6);sprig(17,12,8,7);
        sprig(16,18,-11,5);sprig(16,18,10,4);
        if(stage==="harvest"){
            stamp(["  k  ","kgkgk","kggak","kgagk"," kpk ","kglgk","kggak"," kpk "],14,2);
            for(let x of [7,21])stamp([" kg ","kgak"," gak"],x,9);
        }else{
            stamp([" kp ","kmpk"," kp "],16,4);
        }
    });
    assign("f_plant_"+stage,plant);
    assign("f_planter_"+stage,plant,planter);
}

function stone(x,y,w,h,turned=false){
    const a=turned?["#393737","#765548","#946c54","#c8925e"]:["#253e50","#3d5564","#5c7381","#8c9d9f"];
    function shape(c,...points){
        const p=points.map((v,i)=>Math.round((i%2?y:x)+v*(i%2?h:w)));
        poly(c,...p);
    }
    shape(ink,-1,0,-.85,-.6,-.3,-1,.45,-.92,.97,-.3,1,.64,.6,1,-.55,1,-1,.73);
    shape(a[0],-.9,-.04,-.65,-.56,-.27,-.9,.42,-.81,.86,-.25,.86,.48,.45,.89,-.53,.89,-.9,.64);
    shape(a[1],-.87,-.01,-.62,-.5,-.21,-.83,.38,-.72,.65,-.34,.46,.18,0,.64,-.7,.61);
    shape(a[2],-.76,-.18,-.3,-.84,.43,-.67,.33,-.28,-.17,-.06);
    line(x-w*.62,y-h*.44,x-w*.29,y-h*.83,a[3]);
    line(x-w*.29,y-h*.83,x+w*.18,y-h*.75,a[3]);
    if(w>8){
        pathLineRock(x,y,w,h,a);
    }
}
function pathLineRock(x,y,w,h,a) {
    trail(a[0],x+Math.round(w*.4),y-Math.round(h*.4),x+1,y,x+2,y+Math.round(h*.4));
    dash(x-3,y+2,3,a[2]);dash(x-2,y+1,2,a[1]);
}
for(const [key,w,h] of [["small",7,5],["medium",11,8],["large",15,13]]){
    for(const turned of (key==="small"?[false,true]:[false])){
        const name="f_boulder_"+key;
        const ids=key==="small"?[name,name+"_underwater"]:[name];
        small(turned?ids.map(id=>id+"_harvested"):ids,()=>{
            silhouette(16,26,w);stone(16,26-h,w,h,turned);
            if(turned){
                dash(7,25,4,"#9c794e");dash(19,26,5,"#a08051");
            }else{
                dash(13,26-h*2+2,3,leaf);
            }
        });
    }
}
small("f_rubble_rock",()=>{
    silhouette(15,26,15);
    for(const [x,y,w,h] of [[12,15,7,6],[22,18,7,5],[5,21,5,4],[15,23,6,5],[25,25,4,3],[7,27,3,2]])stone(x,y,w,h);
});
for(const leaves of [true,false]){
    small(leaves?"f_leaves_pile":"f_woodchips",()=>{
        silhouette(16,25,14);
        const colors=leaves?["#443f37","#805345","#ac7946","#8f884f","#7b7845"]:["#503b37","#654337","#94634a","#b27c56","#c58c5d"];
        oval(16,21,13,6,colors[0]);oval(15,18,10,6,colors[1]);
        for(let j=0;j<51;j++){
            const y=12+rnd(13),x=15+rnd(y)-Math.floor(y/2),d=rnd(5)-2;
            line(x,y,x+3,y+d,colors[rnd(5)],leaves?2:1);
        }
    });
}
function timber(submerged){
    silhouette(15,25,14);
    const a=submerged?["#193446","#2a4c5b","#54716e","#648684"]:["#382d33",walnut,wood,honey];
    poly(ink,6,9,28,6,32,12,29,20,8,26,0,19,1,14);
    poly(a[1],7,11,27,8,30,12,27,18,7,24);
    poly(a[2],7,11,26,8,29,11,6,17);
    line(9,11,26,8,a[3]);line(11,15,30,11,a[0]);line(13,19,24,16,a[0]);
    line(19,12,15,6,ink,4);line(20,13,16,7,a[2],2);dash(16,6,4,a[3]);
    for(const [w,c] of [[7,ink],[6,a[2]],[5,a[3]],[3,a[2]],[2,a[3]]]){
        oval(8,18,w-1,w,c);
    }
    if(submerged)ripple(23);
}
small("t_trunk",()=>timber(false),grass);
small("t_lake_trunk",()=>timber(true),"land_water_dp_0");
for(const [id,depth] of [["t_pit_shallow",3],["t_pit",7],["t_bog_iron",0]]){
    small(id,()=>{
        oval(16,17,15,11,ink);oval(16,17,14,10,"#59413c");
        oval(16,18,13,9,depth<6?"#382e32":"#10242e");
        for(let i=0;i<9;i++){
            const x=4+rnd(19),y=10+rnd(7);
            dash(x,y,1+rnd(4),"#604741");
        }
        oval(16,20,10,5,depth===7?ink:depth===3?"#785243":"#3f5052");
        for(let x of [7,11,15,20,24])dash(x,Math.abs(x-16)>6?25:27,2,cedar);
        if(!depth){
            for(let x of [7,14,20]){dash(x,17+rnd(4),4,"#a24c36");dash(x+1,16+rnd(3),2,"#d58046");}
        }
    },depth?dirt:mud);
}

function clump(x,y,w,h,p,hilite=true){
    for(let layer=0;layer<3;layer++){
        const W=w-layer*Math.ceil(w*.17),H=h-layer*Math.ceil(h*.17),X=x-2*layer,Y=y-2*layer;
        oval(X,Y,W,H,p[layer]);
        for(let j=0;j<11;j++){
            const angle=rnd(628)*.01;
            oval(X+Math.round(W*Math.cos(angle)),Y+Math.round(H*Math.sin(angle)),1+rnd(3),1+rnd(2),p[layer]);
        }
    }
    for(let i=0;i<6;i++){
        const a=x-w+2+rnd(w+2),b=y-h+1+rnd(Math.max(1,h-1));
        dash(a,b,2+rnd(5),p[3]);
        if(!(i%3)&&hilite)dash(a+1,b-1,2,p[4]);
        const q=x-w+3+rnd(Math.max(1,w*2-5)),v=y-3+rnd(h);
        dash(q,v,2+rnd(4),p[1]);
        if(i%2)dash(q+2,v-2,3,p[2]);
    }
}
const olive=["#153037","#24443e","#3b5944","#687b50","#99a060"],
    blueGreen=["#102d37","#193d3e","#2c5753","#467a69","#86a66e"],
    fern=["#103138","#214b40","#36664a","#668753","#a8b663"],
    birch=["#15333b","#275148","#416d58","#7b995b","#b9be70"],
    green=["#0d2c32","#1c3f39","#2b5649","#4e7555","#7f9a5b"],
    oldGold=["#142c34","#2a423c","#485740","#8c7a47","#ce9853"],
    burgundy=["#22303a","#403944","#783f45","#a25844","#d79053"];
function thicket(type){
    silhouette(16,24,15);
    const p=type==="vine"?olive:type==="shrub"?green:blueGreen;
    for(const [x,y] of [[5,10],[12,5],[19,5],[26,12]]){
        line(15,25,x,y,"#122934",2);line(16,25,x+1,y,"#805348");
    }
    for(const [x,y,w] of [[8,17,6],[22,15,6],[16,20,7],[14,13,6]]){
        oval(x,y,w,5,p[0]);oval(x-1,y-1,w-1,4,p[1]);
        oval(x-1,y-3,w-2,2,p[2]);dash(x-4,y-4,3,p[3]);
    }
    if(type==="huckle"||type==="ripe"){
        for(const [x,y] of [[10,7],[21,8],[16,10],[25,16],[8,14]]) {
            oval(x,y,5,4,p[0]);oval(x,y-1,4,3,p[2]);dash(x-3,y-3,4,p[3]);
            if(type==="ripe"){
                oval(x-1,y,2,2,"#352e4a");dash(x-2,y-1,2,"#a191bd");dash(x+1,y+2,2,"#846b9e");
            }
        }
    }
}
const sparse=image("picked_shrub",()=>thicket("shrub"));
const vine=image("picked_vine",()=>thicket("vine"));
const hedge=image("picked_hedge",()=>thicket("hedge"));
assign(["blueberry","strawberry","blackberry","raspberry","huckleberry"].map(k=>"t_shrub_"+k+"_harvested"),sparse,grass);
assign(["grape","peanut"].map(k=>"t_shrub_"+k+"_harvested"),vine,grass);
assign(["rose","hydrangea","lilac"].map(k=>"t_shrub_"+k+"_harvested"),hedge,grass);
small("t_shrub_huckleberry",()=>thicket("huckle"),grass);
small("t_shrub_huckleberry_season_summer",()=>thicket("ripe"),grass);
const quiet=[];
for(const [sp,season] of Object.entries({blueberry:"spring",strawberry:"spring",blackberry:"summer",raspberry:"summer",grape:"summer",peanut:"autumn"}))
    for(const when of ["spring","summer","autumn","winter"])
        if(when!==season)quiet.push("t_shrub_"+sp+"_season_"+when);
assign(quiet,"dusk_t_shrub_00",grass);
assign(["summer","autumn","winter"].map(s=>"t_fern_season_"+s),"land_fern_harvested_0",grass);
function cocaLeaf(cut) {
    silhouette(16,27,10);
    line(15,25,15,6,ink,3);line(16,25,16,7,cedar);
    for(let i=0;i<6;i++){
        const s=i%2?-1:1,y=24-i*3,x=16+s*(10-Math.floor(i/2));
        line(16,y,x,y-6,wood,2);
        if(!cut||i===0)sprig(16,y,x-16,6);
    }
    if(!cut)sprig(15,11,4,8);
}
small("t_tree_coca",()=>cocaLeaf(false),grass);
small("t_tree_coca_harvested",()=>cocaLeaf(true),grass);

// Trunk foot is (48, 84) on the same 96px sheet as the original pine and oak.
function trunk(mode,cut=false){
    const paper=mode==="birch",dead=mode==="dead";
    const bark=paper?"#8e9e91":dead?"#4a4243":"#64493f";
    const rim=paper?"#d6d2b0":dead?"#786b60":"#996344";
    const dx=mode==="willow"?-5:mode==="elm"?2:0;
    oval(48,82,24,7,"#08192277");
    oval(48,83,14,4,"#08192299");
    for(let s of [-1,1]) {
        line(46,76,46+s*9,83,ink,4);
        line(47,77,47+s*8,83,bark,2);
    }
    line(44,78,44+dx,38,ink,8);
    line(45,80,45+dx,42,bark,5);
    line(45,79,45+dx,42,rim,2);
    for(const [x,y,h] of [[21,34,62],[69,32,65],[36,23,49],[62,22,52]]){
        const a=(mode==="orchard"||mode==="juniper")?.72:1;
        const x2=48+Math.round((x-48)*a);
        const mid=48+Math.round((x2-48)*.6);
        line(46+dx,h,mid,h-11,ink,5);line(mid,h-11,x2,y,ink,4);
        line(47+dx,h,mid+1,h-10,bark,3);line(mid+1,h-11,x2+1,y,bark,2);
    }
    if(paper){
        for(let i=0;i<6;i++)dash(45+i%2,59+i*4,3+rnd(3),walnut);
        line(36,53,43,61,"#d6d2b0",2);
    }
    if(cut){
        line(44+dx*.2,71,45,79,"#3a3132",5);
        line(45+dx*.2,71,46,76,cedar,3);
        dash(45,71,3,honey);
    }
    if(mode==="tapped"){
        tile(46,72,9,5,slate);
        dash(47,73,7,silver);r(53,74,3,5,ink);r(54,74,1,4,silver);
        r(45,72,2,4,honey);
    }
}
const forms={
    elm:[[22,37,14,11],[73,33,14,12],[43,23,14,13],[52,36,17,12],[30,26,13,10],[62,22,14,10],[48,16,13,9]],
    cottonwood:[[29,46,14,12],[64,43,15,13],[41,37,17,14],[55,27,16,13],[41,22,13,10],[48,15,11,8]],
    birch:[[30,44,10,12],[60,39,12,12],[48,47,10,10],[37,25,11,12],[55,23,11,12],[47,16,10,10]],
    maple:[[28,48,14,13],[65,47,14,11],[48,54,14,12],[61,33,13,12],[37,33,17,14],[49,21,13,13]],
    willow:[[23,42,14,12],[68,40,15,13],[46,44,18,15],[31,26,15,12],[55,26,17,15],[45,19,12,8]],
    hickory:[[26,41,14,12],[57,40,16,13],[71,30,10,10],[38,29,14,12],[54,21,13,13]],
    oak:[[23,49,14,10],[69,45,15,13],[48,49,16,12],[37,40,18,16],[59,32,15,13],[39,25,13,11]],
    orchard:[[31,52,12,10],[64,49,12,12],[44,57,13,11],[43,39,17,14],[57,38,14,12],[49,28,12,10]]
};
function broad(mode,p,cut=false,fruit=null){
    const shape=mode==="tapped"?"maple":mode;
    trunk(mode,cut);
    const foliage=forms[shape];
    for(const [i,[x,y,w,h]] of foliage.entries()){
        clump(x,y,w,h,i<2?[ink,p[0],p[1],p[2],p[3]]:p,i>=2);
    }
    if(mode==="willow"){
        for(const x of [10,15,22,28,63,70,75,80]){
            const length=52+rnd(21);
            for(let y=33;y<length;y++){
                const dx=x+Math.round(Math.sin(y*.14)*2);
                dash(dx,y,2,y>52?p[1]:p[2]);
                if(rnd(3)===0)dash(dx-1,y,4,y>52?p[2]:p[3]);
                if(!(y%6))dash(dx-1,y,1,p[4]);
            }
        }
    }
    if(cut&&mode!=="birch"&&mode!=="willow"){
        line(49,69,60,63,ink,4);line(50,70,60,64,wood,2);dash(60,63,3,honey);
    }
    if(fruit){
        const [tone,hi,small,seedOffset]=fruit;
        for(const [ix,iy] of [[31,45],[23,52],[36,57],[45,43],[57,33],[59,47],[65,41],[70,51],[54,56],[45,61]]){
            const x=ix+(seedOffset%3)-1,y=iy+seedOffset%2-(mode==="hickory"?12:0);
            line(x,y-4,x+1,y-1,leaf);
            if(small){
                oval(x,y,2,2,ink);r(x-1,y-1,3,3,tone);dash(x-1,y-1,2,hi);
                oval(x+3,y+2,2,2,ink);r(x+2,y+1,3,3,tone);dash(x+2,y+1,1,hi);
            }else{
                oval(x,y,3,3,ink);oval(x,y,2,2,tone);dash(x-1,y-1,2,hi);
            }
        }
    }
}
function dead(){
    trunk("dead");
    for(const [x,y,tx,ty] of [[21,34,16,22],[69,32,79,24],[36,23,42,12],[62,22,59,10],[46,40,51,20]]){
        line(x,y,tx,ty,ink,3);line(x+1,y,tx+1,ty,"#807066");
        const dx=x<48?-8:9;
        line(x,y+3,x+dx,y-1,ink,2);line(x,y+3,x+dx,y-1,"#726157");
        line(tx,ty,tx-4,ty-6,ink);line(tx+1,ty,tx+3,ty-7,ink);
    }
}
function conifer(cut,fruit=false,pine=false){
    oval(48,83,20,5,"#08192288");
    line(45,80,45,14,ink,6);line(46,81,46,15,wood,3);
    const p=pine?blueGreen:green;
    for(let i=(cut?1:0);i<7;i++){
        const y=66-8*i,h=16-i,w=(pine?29:21)-i*2;
        for(const s of [-1,1]){
            const x=48+s*w;
            poly(p[0],48,y-h,x,y+5,x-6*s,y+4,x-5*s,y+8,48,y+2);
            poly(p[1],48,y-h+1,x-2*s,y+3,x-5*s,y,48,y-1);
            line(48,y-h+2,x-6*s,y-2,p[2],2);
            if(s===-1)dash(x+6,y-3,3,p[3]);
            if(fruit&&i%2===1){oval(x-7*s,y,2,2,ink);r(x-7*s-1,y-1,3,3,"#7383aa");dash(x-7*s-1,y-1,1,sky);}
        }
    }
    if(cut){line(47,70,55,67,ink,3);line(48,71,56,68,wood);dash(54,67,3,honey);}
}

function juniperCanopy() {
  oval(48, 83, 19, 5, shade);
  for (let x of [38, 47, 56]) {
    line(46, 79, x, 44, ink, 5);
    line(47, 80, x + 1, 44, wood, 3);
    line(47, 80, x + 1, 44, cedar);
  }
  for (let [x, y, w, h] of [
    [39, 49, 8, 18],
    [56, 51, 9, 17],
    [49, 33, 10, 23],
    [43, 55, 10, 15],
    [55, 48, 9, 17],
    [46, 39, 8, 16],
  ]) {
    clump(x, y, w, h, blueGreen);
    for (let i = 0; i < 12; i++) {
      let u = x - w + 2 + rnd(w * 2 - 4),
        v = y - h + 5 + rnd(h + 1);
      line(u, v, u - 2, v - 6, blueGreen[2], 2);
      line(u, v - 2, u + 1, v - 7, blueGreen[3]);
    }
  }
}

function harvestedOrchard() {
  broad("orchard", green, true);
  for (let [x, y, a, b] of [
    [45, 73, 33, 65],
    [49, 72, 62, 61],
  ]) {
    line(x, y, a, b, ink, 4);
    line(x + 1, y, a + 1, b, wood, 2);
    line(x, y, a, b, cedar);
    dash(a, b, 4, honey);
  }
}

function nutClusters() {
  broad("hickory", oldGold);
  for (let [x, y] of [
    [17, 42],
    [31, 50],
    [43, 36],
    [54, 48],
    [65, 39],
    [74, 30],
    [55, 24],
  ]) {
    line(x, y - 6, x + 1, y - 1, ink, 2);
    line(x, y - 6, x + 1, y - 1, leaf);
    for (let [u, v] of [
      [x - 2, y],
      [x + 2, y + 2],
    ]) {
      oval(u, v, 2, 3, ink);
      oval(u, v, 1, 2, "#b67839");
      dash(u - 1, v - 1, 3, "#915329");
      dash(u - 1, v - 2, 3, "#ebbb74");
    }
  }
}

const treeNames=words=>words.split(" ").map(name=>"t_tree_"+name);
const treeShortcuts=new Map();
function tree(words,design,draw,seedName=design){
    const ids=treeNames(words);
    assign(ids,image(design,draw,true,seedName),"tree_base",true);
    for(const id of ids){
        if(id.includes("_season_"))continue;
        const close=(id.endsWith("_harvested")||id==="t_tree_harvested")?"cut":id==="t_tree_hickory_dead"?"dead":id==="t_tree_maple_tapped"?"tap":"leaf";
        if(!treeShortcuts.has(close))treeShortcuts.set(close,[]);
        treeShortcuts.get(close).push(id+"_transparent");
    }
}
tree("elm","elm",()=>broad("elm",green));
tree("cottonwood","cottonwood",()=>broad("cottonwood",blueGreen));
tree("birch","birch",()=>broad("birch",birch));
tree("birch_harvested","birch_cut",()=>broad("birch",birch,true),"birch");
tree("maple","maple",()=>broad("maple",fern));
tree("maple_tapped","tapped",()=>broad("tapped",fern),"maple");
tree("maple_season_autumn","maple_autumn",()=>broad("maple",burgundy),"maple");
tree("maple_tapped_season_autumn","tapped_autumn",()=>broad("tapped",burgundy),"maple");
tree("willow","willow",()=>broad("willow",olive));
tree("willow_harvested","willow_cut",()=>broad("willow",olive,true),"willow");
tree("hickory_dead","snag",dead);
tree("blackjack","blackjack",()=>broad("oak",olive));
tree("blackjack_harvested harvested","oak_cut",()=>broad("oak",olive,true),"blackjack");
tree("pine_harvested","pine_cut",()=>conifer(true,false,true));
tree("juniper","juniper",juniperCanopy,"juniperB");
tree("juniper_season_autumn juniper_season_winter","juniper_cones",()=>conifer(false,true));
tree("juniper_harvested","juniper_cut",()=>conifer(true));
tree("hickory beech chestnut","canopy_hickory",()=>broad("hickory",green));
tree("walnut pecan","canopy_walnut",()=>broad("hickory",blueGreen));
tree("hazelnut pistachio almond","canopy_nut",()=>broad("orchard",olive));
for(const [names,key,shape,ramp,base] of [
    ["hickory beech chestnut","nuts","hickory",green,"canopy_hickory"],
    ["walnut pecan","walnuts","hickory",blueGreen,"canopy_walnut"],
    ["hazelnut pistachio almond","hazel","orchard",olive,"canopy_nut"]]){
    tree(names.split(" ").map(k=>k+"_harvested").join(" "),key+"_cut",()=>broad(shape,ramp,true),base);
    tree(names.split(" ").map(k=>k+"_season_autumn").join(" "),key,key==="nuts"?nutClusters:()=>broad(shape,oldGold,false,["#9e6a3c","#edb861",true,0]),base);
}
const orchard=[
    ["apple","autumn","#bb4948","#f09069",false],
    ["pear","autumn","#aab859","#e4d680",false],
    ["cherry","spring","#c64c65","#f59993",true],
    ["peach apricot","summer","#dc864e","#f5b670",false],
    ["plum","summer","#80598c","#bea0b5",false],
    ["mulberry elderberry","summer","#664879","#a287a8",true],
    ["coffee","autumn","#893b42","#cb5b4c",true],
    ["cacao","summer","#a67533","#e3b16d",false],
];
const species=orchard.flatMap(([words])=>words.split(" "));
tree(species.join(" "),"orchard",()=>broad("orchard",green));
tree(species.map(k=>k+"_harvested").join(" "),"orchard_cut",harvestedOrchard,"orchard");
for(const [i,[names,season,tone,hi,smallFruit]] of orchard.entries()){
    const list=names.split(" ").map(sp=>sp+"_season_"+season).join(" ");
    tree(list,"orchard_"+names.split(" ")[0],()=>broad("orchard",green,false,[tone,hi,smallFruit,i]),"orchard");
}

function shortTree(cut=false,tap=false,autumn=false){
    silhouette(16,26,11);
    line(14,26,14,5,ink,4);line(15,26,15,7,wood,2);
    for(const [x,y] of [[6,10],[25,9],[15,5],[9,16],[22,15]]){
        if(cut&&y===9)continue;
        line(15,22,x,y,ink,2);line(16,22,x,y,cedar);
        oval(x,y+1,5,4,spruce);oval(x,y,4,3,autumn?"#9c4c45":"#436b50");
        dash(x-3,y-2,6,autumn?amber:pine);dash(x-3,y-3,3,autumn?gold:moss);
    }
    if(cut){line(16,20,22,18,wood,2);dash(22,18,2,honey);}
    if(tap){
        tile(14,21,9,5,slate);dash(16,22,6,silver);r(21,24,2,4,ink);r(21,24,1,3,silver);
    }
}
assign(treeShortcuts.get("leaf"),"site_t_tree_transparent",grass);
assign(treeShortcuts.get("dead"),"site_t_tree_dead",grass);
assign(treeShortcuts.get("tap"),image("tap_close",()=>shortTree(false,true)),grass);
assign(treeShortcuts.get("cut"),image("picked_close",()=>shortTree(true)),grass);
small("t_tree_young_season_autumn",()=>shortTree(false,false,true),grass);
small("t_tree_young_season_winter",()=>{
    silhouette(16,26,9);
    line(15,26,14,9,ink,3);line(16,25,15,9,cedar);
    for(let [x,y] of [[5,10],[25,13],[21,4],[11,5]]){
        line(16,y+9,x,y,ink,2);line(16,y+9,x,y,wood);
        line(x,y,x+2,y-4,ink);dash(x,y-2,2,sky);
    }
},grass);

for(const [folder,entries] of [[out,tiles],[tallDir,tall]])writeFileSync(new URL("entries.json",folder),JSON.stringify(entries,null,2)+"\n");

function sample(n,columns,scale){
    const images=[...pictures].filter(([,cell])=>cell.length===n);
    const gap=2;
    grid=blank(columns*(n+gap)+gap,Math.ceil(images.length/columns)*(n+gap)+gap,ink);
    images.forEach(([key,cell],i)=>{
        const x=i%columns*(n+gap)+gap,y=Math.floor(i/columns)*(n+gap)+gap;
        r(x,y,n,n,n===96?"#496375":key.includes("lotus")||key.includes("lilypad")||key.includes("cattail")?"#295b66":key.includes("crop")?"#574740":"#26484a");
        cell.forEach((row,j)=>row.forEach((px,k)=>{if(px)r(x+k,y+j,1,1,px);}));
    });
    png(new URL("sample-"+n+".png",import.meta.url),grid,scale);
    console.log(n+"px",images.length,"sprites");
}
sample(32,10,3);sample(96,6,2);
console.log("keys",known.size,"base",[...known].filter(k=>!k.includes("_season_")&&!k.endsWith("_transparent")).length);
