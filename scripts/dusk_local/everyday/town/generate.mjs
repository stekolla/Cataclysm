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
    night:["#344354","#64808b","#192938"], smoke:["#71858b","#bbc9c2","#374c5c"],
    linen:["#c5d6cb",bone,"#79939a"], sea:["#47838e","#87cabc","#264756"],
    grape:["#8c5e7f","#dd97a0","#4f364f"], sun:["#d98742",gold,"#874b3a"],
    red:["#bd5041","#fb8a63","#712e3e"], pine:["#42624d","#9eb575","#283c37"],
    plum:["#754158","#d48280","#412c43"], stone:["#777477","#bbb29d","#444552"]
};
const tiles=[], images=[], compiled=new Map();
const stem='town';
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

const cedar="#996047",wood="#784e40",dim="#422f36",honey="#da9764", iron="#324f5d",sky="#84b3b9",carbon="#1b313e";
const floor="dusk_t_floor_02", yard="dusk_t_grass_00", concrete="dusk_t_concrete_00";
function pattern(id,bg,paint){
    const names=[];
    for(let i=0;i<16;i++){
        add(id+"_"+String(i).padStart(2,"0"),()=>paint(i));
        names.push(tiles.pop().fg)
    }
    const shapes={center:[15],corner:[3,10,12,5],t_connection:[7,11,14,13],edge:[9,6],end_piece:[1,2,8,4],unconnected:[0]};
    const additional_tiles=Object.entries(shapes).map(([id,list])=>({id,fg:list.length===1?names[list[0]]:list.map(i=>names[i]),bg}));
    tiles.push({id,fg:names[0],bg,rotates:false,multitile:true,additional_tiles});
}
for(const [id,surface,rim,shade,linecolor,facer,course] of [
 ["t_adobe_brick_wall","#ad7655","#ebad71","#633f38","#8d5e48","#915748",7],
 ["t_rock_wall","#575d63","#949990","#292f3c","#43444c","#434858",6],
 ["t_wall_wood",cedar,honey,dim,wood,"#774b41",4],
 ["t_wall_log","#76503e","#b68257","#3c2a31","#533636","#623c35",8],
 ["t_strconc_wall","#697882","#a4b6b4","#303e4a","#53606a","#465c67",14]
]){
    const timbers=id.startsWith("t_wall_");
    pattern(id,concrete,(mask)=>{
        const top=(x,y)=>(x>=6&&x<26&&y>=(mask&8?-40:4)&&y<(mask&1?48:18))||
                  (y>=4&&y<18&&x>=(mask&4?-40:6)&&x<(mask&2?48:26));
        for(let y=0;y<32;y++)for(let x=0;x<32;x++){
            const q=y+((id==="t_rock_wall"&&x>15)?2:0);
            let c=null;
            if(top(x,y)){
                c=surface;
                if(timbers){
                    const seam=(mask&9)&&x>=6&&x<26?x:q;
                    if((seam+2)%course===0)c=linecolor;
                    if((seam+1)%course===0)c=id==="t_wall_log"?"#91654d":"#af7150";
                }else{
                    const odd=Math.floor((q+1)/course)%2===0;
                    if(q%course===course-1||x%(timbers?14:18)===(odd?13:4))c=linecolor;
                    if(q%course===0&&x%7<3)c=id==="t_rock_wall"?"#70757b":rim;
                }
                if(!top(x+1,y)||!top(x,y+1))c=shade;
                if(!top(x-1,y)||!top(x,y-1))c=rim;
                if(top(x,y+1)&&!top(x,y+2))c=linecolor;
            }else if(top(x,y-10)){
                c=facer;
                if(y===18||y===27||(!timbers&&x===(y<23?10:20))||y===23)c=shade;
                if(y===19||y===24)c=surface;
                if(!top(x-1,17)||!top(x+1,17))c=ink;
            }else if(top(x,y-12)||top(x+1,y)||top(x-1,y)||top(x,y+1))c=ink;
            else if(top(x-3,y-13)||top(x-4,y-1))c="#0b202c99";
            grid[y][x]=c;
        }
        if(mask&2)grid[30][31]="#0b202c99";
    });
}
for(const [id,hue,style,bg] of [["t_privacy_fence","clay",0,yard],["t_railing","steel",1,concrete],["t_glass_railing","sea",2,concrete],["t_screened_porch_wall","forest",3,floor],["t_gutter","smoke",4,"dusk_t_metal_floor"]]){
    const [mid,light,shade]=inks[hue];
    pattern(id,style===4?concrete:bg,(mask)=>{
        const x0=mask&4?0:14,x1=mask&2?32:18,y0=mask&8?0:14,y1=mask&1?32:18;
        const top=style===4?11:style?9:4,bot=style===4?19:25;
        if(mask&9){
            r(11,y0,10,y1-y0,ink);r(12,y0,8,y1-y0,shade);r(13,y0,3,y1-y0,mid);r(12,y0,1,y1-y0,light);
            if(style===0)for(let y=y0;y<y1;y++)if(y%5===1)dash(12,y,7,dim);
            if(style===2||style===3)r(14,y0,3,y1-y0,teal);
        }
        if(mask&6){
            const dx=x1-x0;
            if(style===0){r(x0,top,dx,bot-top,dim);for(let x=x0;x<x1;x++)if(x%5!==4)r(x,top+2,1,17,x%5===0?cedar:wood)}
            if(style===2){r(x0,top+2,dx,bot-top-5,"#315565ce");for(let x=x0;x<x1;x++)if(x%12===3)line(x,18,Math.min(x1-1,x+4),14,sky)}
            if(style===3){for(let y=top+2;y<bot-3;y++)for(let x=x0;x<x1;x++)if((x+2*y)%4===0)r(x,y,1,1,iron)}
            if(style===1)for(let x=x0;x<x1;x++)if(x%6===2)r(x,top+3,2,bot-top-5,iron);
            for(let y of [top,bot-3]){r(x0,y,dx,4,ink);dash(x0,y+1,dx,light);dash(x0,y+2,dx,mid)}
            if(style===4)dash(x0,top+4,dx,shade)
        }
        if(style!==4){
            panel(12,top-1,8,23-top+5,mid,light,shade);dash(13,top+3,6,shade);dash(14,top+4,4,light);
        }else panel(11,10,10,11,mid,light,shade);
    });
}
for(const [color,base,grain,rim] of [["yellow","#89603d","#745234","#ae8451"],["purple","#5b435b","#49364d","#805c73"],["green","#3e5b4c","#354f43","#5b7c58"]]){
    add("t_carpet_"+color,()=>{r(0,0,32,32,base);for(let i=1;i<32;i+=3)dash(0,i,32,grain);for(let y of [2,28])dash(0,y,32,rim)});
}
for(const [id,p] of [["t_shingle_flat_roof","night"],["t_flat_roof","stone"],["t_glass_roof","sea"]]){
    add(id,()=>{
        const [m,h,s]=inks[p];r(0,0,32,32,m);
        if(p==="night")for(let y=0;y<32;y+=8){dash(0,y,32,s);dash(0,y+1,32,"#465961");for(let x=(y%16?0:8);x<32;x+=16)r(x,y,1,8,s)}
        else if(p==="sea"){panel(0,0,32,32,m,h,s);line(3,19,17,5,h,2);line(6,22,22,6,h)}
        else{dash(0,0,32,s);r(0,0,1,32,s);for(let i=0;i<10;i++)dash((i*19)%32,(i*17)%32,2,(i%2)?"#828283":"#626269")}
    })
}
add("t_gutter_drop",()=>{panel(0,10,32,11,slate,sky,deep);oval(16,15,7,6,ink);oval(16,15,6,5,silver);oval(16,15,5,4,deep);for(let x of [13,16,19])r(x,12,1,7,slate)},{bg:concrete});
for(const [id,grain] of [["t_floor_waxed t_floor_wax t_floor_waxed_y",1],["t_floor_red",2],["t_floor_green",3],["t_floor_blue",4]]){
    add(id,()=>{const [a,c,b]=[[],["#865442","#986344","#603e39"],["#81413a","#9c5245","#622e33"],["#435d51","#547463","#294438"],["#405567","#547284","#29394d"]][grain];
        r(0,0,32,32,a);for(let y=0;y<32;y+=8){dash(0,y,32,b);dash(0,y+1,32,c);r(y%16?6:22,y,1,8,b);dash((y+7)%27,y+4,4,c)}
    });
}
for(const [id,open] of [["t_privacy_fencegate_c",false],["t_privacy_fencegate_o",true],["t_screen_door_c",false],["t_screen_door_o",true]]){
    const privacy=id.includes("privacy");
    add(id,()=>{for(const x of [1,27])panel(x,4,5,23,cedar,honey,dim);
        if(open){panel(5,6,5,24,privacy?cedar:slate,privacy?honey:silver,deep);return}
        if(privacy){panel(5,5,23,21,wood,honey,dim);for(let x=7;x<27;x+=4)r(x,7,1,17,dim);line(6,22,24,7,cedar,2)}
        else{tile(5,4,23,23,iron);for(let y=6;y<25;y+=2)for(let x=6;x<27;x+=2)r(x,y,1,1,sky);dash(6,16,21,cedar)}
        pip(23,15,gold);
    },{bg:privacy?yard:floor});
}
add("t_column",()=>{panel(5,21,22,9,slate,sky,deep);panel(8,4,16,21,iron,slate,deep);r(11,8,3,15,slate);panel(5,1,22,9,sky,silver,iron)},{bg:concrete});
add("t_gates_mech_control",()=>{panel(7,8,18,20,iron,sky,deep);oval(16,13,10,9,ink);oval(16,13,9,8,rust);oval(16,13,7,6,deep);r(15,6,2,15,red);dash(9,13,15,red);pip(15,12,silver)},{bg:concrete});
for(const [id,c,pump,broken] of [["t_gas_pump t_gas_pump_a",rust,red,false],["t_diesel_pump",pine,moss,false],["t_gas_pump_smashed",rust,red,true],["t_diesel_pump_smashed",pine,moss,true]]){
    add(id,()=>{
        panel(3,25,25,6,iron,slate,deep);panel(6,9,17,19,c,pump,dim);
        if(broken){r(5,8,19,8,ink);r(5,7,14,3,c);line(6,9,12,17,iron,2);line(18,12,25,21,slate,2);dash(9,24,10,dim);return}
        panel(4,2,20,15,silver,cold,iron);tile(7,5,14,8,carbon);dash(9,7,8,teal);dash(11,10,8,teal);
        trail(ink,24,6,28,9,28,25,25,25,24,19);tile(23,11,5,9,deep);r(24,12,2,4,pump);
        dash(7,21,14,bone);dash(7,22,14,bone);
    },{bg:concrete});
}
const strip=(x,y,len,color)=>r(x,y,1,len,color);
const inset=(x,y,w,h)=>{tile(x,y,w,h,carbon);dash(x+1,y+h-2,w-2,cedar);dash(x+2,y+1,w-3,dim)};
const glass=(x,y,w,h)=>{tile(x,y,w,h,"#325461");dash(x+1,y+1,w-2,sky);line(x+2,y+h-4,x+w-3,y+3,teal);dash(x+w-5,y+4,3,blue)};
const cabinet=(x,y,w,h,m=wood,hc=honey,d=dim)=>{
    panel(x,y,w,h,m,hc,d);dash(x+2,y+3,w-4,d);
    for(let xx of [x+2,x+Math.floor(w/2)]){const dx=Math.floor(w/2)-2;
        tile(xx,y+5,dx,h-7,d);r(xx+2,y+7,dx-4,h-11,m);strip(xx+2,y+7,h-11,hc);
        const handle=xx===x+2?xx+dx-3:xx+2;strip(handle,y+Math.floor(h/2)+2,3,gold);
    }
};
for(const [id,c] of [["f_floor_lamp",slate],["f_floor_lamp_off","#96735e"],["f_floor_lamp_on",gold]]){
    add(id,()=>{oval(16,28,8,3,"#08192289");oval(16,26,7,3,ink);oval(16,26,5,2,iron);tile(14,10,5,17,iron);strip(15,13,12,silver);
        poly(ink,9,3,23,3,28,15,5,15);poly(c,10,4,22,4,26,14,7,14);line(11,5,9,12,silver);dash(8,13,17,dim);dash(11,4,11,id.endsWith("on")?bone:sky);
        strip(21,15,4,dim);dash(21,18,2,honey)});
}
for(const id of ["f_bigmirror","f_bigmirror_b"]){
    add(id,()=>{oval(16,28,12,2,"#08192288");panel(5,1,22,29,wood,honey,dim);glass(8,4,16,22);
        line(10,19,19,7,"#6b9daa",2);if(id.endsWith("_b")){trail(ink,9,5,13,12,11,15,21,24);line(13,12,22,9,ink);line(16,19,12,24,ink)}});
}
add("f_entertainment_center",()=>{panel(0,1,32,30,wood,cedar,dim);inset(4,6,24,15);dash(5,20,22,honey);
    for(let x of [2,16]){tile(x,22,14,7,cedar);dash(x+5,24,4,honey);dash(x+5,25,4,dim)}});
add("f_wardrobe",()=>cabinet(2,0,28,31));
add("f_glass_cabinet",()=>{panel(2,0,28,31,wood,honey,dim);for(let x of [4,16])glass(x,4,12,20);for(let y of [11,17,24])dash(4,y,24,cedar);
    dash(12,14,3,gold);dash(17,14,3,gold);dash(4,27,24,dim)});
for(const [id,p] of [["f_filing_cabinet","steel"],["f_file_cabinet","stone"]]){
    const [m,h,s]=inks[p];add(id,()=>{
        panel(4,0,24,31,s,h,deep);
        for(let y of [5,13,21]){panel(5,y,22,9,m,h,s);tile(12,y+1,8,4,cold);dash(13,y+5,6,ink)}
    });
}
add("f_workbench",()=>{for(let x of [2,25])tile(x,12,6,18,wood);
    panel(0,5,32,18,cedar,honey,dim);dash(2,12,28,wood);dash(2,16,28,wood);dash(2,21,28,deep);
    panel(22,16,9,9,iron,sky,deep);tile(21,20,11,5,slate);strip(25,22,7,silver);dash(23,27,5,silver)});
add("f_warehouse_shelf",()=>{r(1,3,30,28,ink);for(let x of [2,27])panel(x,0,4,31,rust,amber,dim);
    for(let y=2;y<=26;y+=8){r(5,y,22,4,iron);dash(5,y,22,silver);dash(5,y+3,22,slate)}});
add("f_clothing_rail",()=>{for(let x of [2,25]){panel(x,5,5,24,slate,silver,deep);dash(x-1,29,7,ink)}
    tile(3,8,26,5,slate);dash(4,9,24,silver);dash(4,27,24,iron)});
add("f_shower",()=>{panel(1,0,30,31,slate,silver,iron);tile(3,5,26,23,sky);r(5,7,22,19,"#6c8b92");
    oval(17,22,4,2,slate);dash(15,22,5,ink);r(7,3,3,13,deep);strip(8,4,10,cold);tile(8,6,10,4,slate);
    panel(13,8,7,6,slate,cold,iron);dash(4,26,24,silver);dash(21,6,5,cold)});
add("f_dishwasher",()=>{panel(2,1,28,30,sky,cold,iron);tile(4,8,24,19,slate);r(5,14,21,12,"#769097");dash(6,13,18,deep);
    tile(9,15,13,4,iron);dash(10,15,11,silver);for(let x of [6,9,20,23])dash(x,10,2,cold)});
add("f_water_heater",()=>{oval(15,26,11,5,ink);oval(15,25,10,4,slate);tile(4,7,23,19,slate);r(6,8,15,17,sky);
    oval(15,7,11,5,ink);oval(15,7,10,4,silver);r(8,10,2,14,silver);tile(10,17,10,8,iron);dash(12,19,6,rust);dash(12,22,6,silver);tile(10,1,4,7,teal);tile(17,2,4,6,rust)});
add("f_home_furnace",()=>{panel(2,3,28,28,iron,sky,deep);tile(4,7,24,21,slate);tile(7,2,6,8,slate);tile(18,1,8,8,slate);
    for(let y of [12,15,18,21])dash(7,y,18,deep);dash(7,25,4,honey);dash(12,25,6,deep)});
add("f_woodstove",()=>{for(const x of [6,22])tile(x,20,5,10,iron);tile(6,1,8,13,iron);panel(3,8,26,19,iron,sky,deep);tile(7,13,18,11,carbon);dash(10,21,12,slate);pip(21,16,gold)});
add("f_chimney",()=>{panel(4,3,24,27,"#8e4b3a",honey,dim);for(let y of [15,20,25])dash(5,y,21,dim);panel(2,2,28,14,cedar,honey,wood);tile(7,5,18,8,carbon)});
add("f_water_dispenser",()=>{panel(7,11,19,20,sky,cold,slate);panel(9,0,15,15,teal,blue,iron);dash(11,5,11,sky);tile(10,16,12,10,iron);dash(12,18,3,red);dash(17,18,3,blue)});
for(const [id,color,broken] of [["f_vending_c","brick",false],["f_vending_o","brick",true],["f_aut_gas_console","steel",false],["f_aut_gas_console_o","steel",true]]){
    const [m,h,s]=inks[color];add(id,()=>{
        panel(2,0,28,31,m,h,s);tile(4,4,18,18,iron);panel(22,7,6,16,slate,sky,deep);dash(23,11,4,bone);dash(23,14,3,ink);
        if(broken){tile(4,4,18,18,deep);trail(sky,6,12,9,17,8,20,13,17,17,21,21,14);dash(6,6,14,slate)}
        else if(color==="brick"){oval(13,13,7,6,rust);line(8,16,15,10,amber,2);line(13,16,18,11,cold,2)}
        else{r(6,6,14,12,deep);for(let y of [8,10,13])dash(8,y,9,teal)}
        tile(6,23,16,5,deep);dash(7,24,14,s);
    });
}
for(const id of ["f_displaycase","f_displaycase_b","f_displaycase_o"]){
    add(id,()=>{panel(0,2,32,29,iron,sky,deep);inset(2,5,28,20);if(!id.endsWith("_o"))glass(3,5,26,20);
        if(id.endsWith("_b")){trail(ink,5,7,16,11,14,15,22,23);line(16,11,26,8,ink)}dash(3,26,25,honey)});
}
for(const id of ["f_freezer","f_freezer_on","f_freezer_off","f_fridge_on","f_fridge_off"]){
    add(id,()=>{panel(1,1,30,30,sky,silver,iron);const fridge=id.includes("fridge");if(fridge)dash(3,13,26,deep);
        else {tile(4,4,24,13,"#6c9ba5");dash(6,6,20,cold);dash(2,18,27,deep)}
        if(fridge)r(6,16,3,10,iron);else tile(11,16,11,5,slate);
        dash(23,23,3,id.endsWith("_on")?blue:id.endsWith("_off")?rust:iron);dash(23,24,3,deep)});
}
for(const [ids,open] of [["f_gunsafe_c f_gunsafe_ml f_gunsafe_mj",false],["f_gunsafe_o",true],["f_safe_c",false],["f_safe_o",true]]){
    const dy=ids.includes("gunsafe")?0:6;
    add(ids,()=>{panel(3,dy,26,31-dy,iron,sky,deep);tile(5,dy+4,22,25-dy,open?ink:slate);
        if(open){panel(2,dy+5,7,26-dy,slate,silver,deep);dash(10,19,16,iron)}
        else{oval(16,17,5,5,ink);oval(16,17,4,4,silver);r(14,14,2,4,slate);tile(22,14,4,9,carbon)}});
}
add("f_crate_o",()=>{panel(2,5,28,25,wood,honey,dim);tile(4,7,24,14,dim);dash(5,8,22,cedar);dash(4,23,24,honey);dash(6,26,20,dim)});
add("f_birdbath",()=>{oval(15,27,9,3,ink);panel(12,10,7,18,slate,sky,deep);oval(16,12,13,7,ink);oval(16,11,12,6,silver);oval(16,10,10,5,iron);oval(16,11,9,4,teal);dash(10,10,6,blue)});
add("f_deckchair",()=>{for(let x of [5,23])panel(x,9,4,21,wood,honey,dim);panel(6,1,20,17,pine,moss,deep);panel(6,17,20,11,pine,moss,deep);
    for(let x of [10,16,22]){r(x,3,2,13,silver);r(x,19,2,6,silver)}});
add("f_piano",()=>{panel(1,1,30,29,dim,cedar,ink);panel(2,2,28,14,wood,cedar,dim);r(3,17,26,7,cold);for(let x=5;x<29;x+=3){r(x,17,1,7,iron);if(x%4!==0)r(x-1,17,2,4,ink)}dash(4,26,24,honey)});
add("f_pool_table",()=>{panel(0,1,32,29,wood,honey,dim);tile(3,4,26,21,"#29574a");dash(5,6,21,pine);for(let x of [4,16,27])for(let y of [5,23])oval(x,y,2,2,ink)});
add("f_speaker_cabinet",()=>{panel(4,0,24,31,iron,cedar,dim);for(const [y,k] of [[9,4],[21,7]]){oval(16,y,k,k,ink);oval(16,y,k-1,k-1,slate);oval(16,y,k-3,k-3,deep)}});
add("f_beaded_door",()=>{panel(0,3,32,6,wood,honey,dim);for(let x=2;x<31;x+=4){strip(x,8,20,wood);for(let y=10;y<29;y+=4)dash(x,y,2,x%3===0?teal:amber)}});
add("f_beaded_door_o",()=>{panel(0,3,32,6,wood,honey,dim);for(let x of [2,4,26,28]){strip(x,8,20,wood);for(let y=10;y<29;y+=4)dash(x,y,2,teal)}});
add("t_little_column",()=>{panel(9,17,14,9,iron,sky,deep);panel(11,9,10,13,slate,silver,iron);panel(9,7,14,7,sky,cold,iron)},{bg:concrete});
for(const [id,type] of [["t_reinforced_glass t_laminated_glass",0],["t_reinforced_glass_shutter",1],["t_reinforced_glass_shutter_open",2],["t_reinforced_door_glass_c t_laminated_door_glass_c",3],["t_reinforced_door_glass_o t_laminated_door_glass_o",4]]){
    add(id,()=>{
        if(type!==4){glass(0,2,32,28);dash(2,27,28,sky);line(10,25,28,7,sky)}
        for(let x of [0,28])panel(x,1,4,29,slate,silver,deep);
        if(type===1){panel(2,3,28,27,iron,teal,deep);for(let y=5;y<27;y+=4){dash(3,y,26,slate);dash(3,y+1,26,ink)}}
        if(type===2)panel(1,1,30,7,iron,silver,deep);
        if(type===3){tile(5,13,22,5,silver);pip(23,14,gold)}
        if(type===4){glass(4,3,7,28);dash(6,12,4,gold)}
    },{bg:type===4?floor:concrete})
}
for(const [id,col] of [["t_window_stained_green","forest"],["t_window_stained_red","red"],["t_window_stained_blue","denim"]]){
    const [m,h,s]=inks[col];
    add(id,()=>{panel(0,0,32,32,wood,honey,dim);tile(3,2,26,26,s);for(let x of [4,12,20])glass(x,4,8,22);
        oval(15,13,11,10,ink);oval(15,13,9,9,m);for(let i=0;i<8;i++){
            const a=i*Math.PI/4;line(15,13,Math.round(15+10*Math.cos(a)),Math.round(13+10*Math.sin(a)),ink)
        }
        oval(15,13,6,6,ink);oval(15,13,5,5,h);oval(15,13,2,2,gold);dash(5,27,22,honey)
    },{bg:concrete})
}
add("t_gas_tank",()=>{tile(5,18,4,11,slate);tile(22,18,4,11,slate);tile(12,3,8,8,rust);
    oval(16,16,15,11,ink);oval(16,16,14,10,iron);oval(15,14,13,8,slate);dash(7,10,17,sky);
    for(let x of [9,21])r(x,7,2,18,deep);r(2,14,28,3,rust);dash(3,14,26,red)},{bg:concrete});
add("t_sandbox",()=>{panel(0,1,32,30,wood,honey,dim);tile(3,4,26,23,"#c39569");for(let n=0;n<14;n++)dash(5+(n*3)%21,7+(n*7)%16,n%3+1,n%2?wood:"#dfb984")},{bg:yard});
add("f_recycle_bin",()=>{panel(6,6,20,24,"#395e81","#749fc1",deep);panel(4,3,24,8,slate,teal,deep);dash(8,6,16,ink);trail(cold,10,21,15,14,21,21,10,21);dash(15,22,4,cold);r(13,16,3,2,cold)});
add("f_barricade_road",()=>{for(let x of [4,24]){tile(x,8,4,20,slate);tile(x-2,25,8,4,iron)}
    for(let y of [6,17]){tile(0,y,32,8,cold);for(let x=1;x<31;x++)for(let j=0;j<6;j++)if((x+j)%8<4)r(x,y+1+j,1,1,rust)}
});
add("f_sandbag_wall",()=>{for(let y of [4,11,18])for(let x=y===11?-8:0;x<32;x+=16){panel(x,y,17,10,"#98805f","#c4a36f","#554d39");dash(x+5,y+3,6,"#81634c")}});
add("f_brazier",()=>{for(let x of [6,21])tile(x,15,5,13,iron);oval(16,17,13,8,ink);oval(16,16,12,7,iron);oval(16,12,13,7,ink);oval(16,12,12,6,slate);oval(16,12,10,4,deep);for(let x of [9,13,17,21])r(x,19,1,3,ink)});
add("f_eyewash",()=>{panel(5,12,22,17,pine,moss,deep);oval(16,16,13,8,ink);oval(16,15,12,7,silver);oval(16,15,10,5,iron);for(let x of [9,20]){tile(x,9,4,10,moss);dash(x-1,9,6,gold)}panel(12,1,9,13,pine,moss,deep);r(14,4,5,2,bone);r(16,3,1,5,bone)});
for(const [id,item] of [["f_drill_press","drill"],["f_hydraulic_press","press"],["f_heavy_lathe","lathe"],["t_plut_generator","reactor"],["t_generator_broken","wreck"],["f_arcfurnace_empty","forge"]]){
    add(id,()=>{
        panel(1,15,30,16,iron,sky,deep);dash(4,26,22,slate);dash(5,24,6,silver);
        if(item==="drill"||item==="press"){
            tile(5,4,6,19,slate);if(item==="press")tile(23,5,5,18,slate);
            panel(4,2,24,9,slate,sky,deep);tile(13,9,7,5,iron);
            if(item==="drill"){r(15,13,2,8,cold);line(23,8,27,16,amber,2);pip(26,16,red)}
            else {panel(11,12,11,5,iron,silver,deep);dash(7,21,18,honey)}
        }
        if(item==="lathe"){panel(2,6,9,16,pine,moss,deep);panel(22,8,8,14,slate,silver,deep);tile(9,12,16,6,sky);dash(11,13,11,cold);tile(12,22,7,5,slate)}
        if(item==="forge"){panel(4,5,24,20,iron,sky,deep);oval(16,9,13,7,ink);oval(16,9,12,6,slate);oval(16,9,10,4,carbon);for(let x of [7,11,15,19,23])r(x,15,2,6,ink)}
        if(item==="reactor"||item==="wreck"){
            panel(1,2,30,22,slate,sky,deep);tile(3,6,14,14,iron);for(let x=6;x<17;x+=3)r(x,7,1,11,ink);
            tile(18,6,11,10,carbon);dash(20,9,7,teal);dash(20,12,4,silver);pip(22,17,red);
            if(item==="wreck"){poly(ink,4,2,19,2,28,13,18,22);trail(rust,17,5,16,16,22,24);line(5,3,11,13,slate,3)}
        }
    },id.startsWith("t_")?{bg:concrete}:{});
}
for(const id of ["f_vent_pipe","f_roof_turbine_vent","f_small_satelitte_dish","f_TV_antenna","f_cellphone_booster","f_air_conditioner"]){
    add(id,()=>{
        const vent=id==="f_vent_pipe"||id==="f_roof_turbine_vent";
        panel(6,19,20,10,iron,sky,deep);
        if(vent||id==="f_air_conditioner"){
            if(id==="f_vent_pipe"){panel(10,7,12,18,slate,silver,iron);oval(16,7,6,4,ink);oval(16,7,5,3,silver);oval(16,7,3,2,deep);return}
            if(!vent)panel(2,2,28,25,slate,silver,deep);
            oval(16,14,12,11,ink);oval(16,14,11,10,iron);
            for(let a=0;a<6.2;a+=Math.PI/5)line(16,14,Math.round(16+9*Math.cos(a)),Math.round(14+8*Math.sin(a)),sky,2);
            oval(16,14,3,3,slate);
        }else{
            tile(14,4,5,20,slate);
            if(id==="f_small_satelitte_dish"){
                oval(15,12,13,10,ink);oval(15,12,12,9,silver);oval(14,11,11,8,sky);line(14,12,23,2,deep,2);pip(22,2,bone)
            }else if(id==="f_TV_antenna"){
                for(let i=0;i<4;i++){line(3+i*5,4,10+i*5,16,ink,2);line(3+i*5,4,10+i*5,16,silver)}
                dash(2,10,28,teal);
            }else{tile(10,4,13,11,sky);strip(12,2,9,silver);strip(20,2,9,silver);dash(13,12,7,deep)}
        }
    });
}
for(const id of ["f_treadmill","f_ergometer","f_exercise","f_punching_bag"]){
    add(id,()=>{
        if(id==="f_punching_bag"){tile(7,4,19,24,rust);oval(16,6,9,4,ink);oval(16,6,8,3,"#ce6846");r(10,9,2,15,red);r(7,11,18,3,deep);r(7,21,18,3,deep);return}
        panel(4,12,24,18,slate,sky,deep);tile(7,13,18,15,carbon);tile(5,5,4,20,iron);tile(23,5,4,20,iron);
        panel(4,3,24,8,slate,silver,ink);tile(10,4,12,6,carbon);dash(12,6,8,teal);
        if(id==="f_ergometer"){oval(16,18,8,7,slate);oval(16,18,6,5,ink);tile(11,13,11,6,rust)}
        if(id==="f_exercise"){tile(10,10,12,18,iron);for(let y of [12,15,18,21,24])dash(11,y,10,silver)}
    });
}
add("mon_haulerbot",()=>{
    for(const [x,y,j] of [[7,14,-3],[23,14,3],[11,17,-2],[19,17,2]]){
        line(x,y,x+j,21,ink,3);line(x+j,21,x,26,ink,3);line(x+1,y,x+j+1,21,slate);
        line(x+j+1,21,x+1,26,sky);tile(x-1,26,6,4,iron);dash(x+j,21,3,amber)
    }
    panel(4,7,23,12,"#ad623d",gold,dim);tile(7,3,16,10,iron);dash(8,4,14,silver);
    for(let x of [9,14,19])r(x,6,2,5,slate);
    tile(22,9,9,9,amber);tile(24,11,7,5,ink);dash(26,12,3,blue);
},{bg:"dusk_shadow"});
for(const id of ["mon_turret_riot","mon_turret_searchlight"]){
    add(id,()=>{
        for(let x of [4,21]){tile(x,16,7,12,iron);for(let y of [17,20,23,26])dash(x,y,7,slate)}
        panel(6,17,20,10,slate,silver,deep);tile(12,8,8,14,iron);
        if(id==="mon_turret_riot"){panel(6,6,17,11,"#365e88","#83bad9",deep);tile(17,9,14,6,slate);dash(21,10,9,silver);tile(8,8,6,5,ink);dash(9,9,3,red)}
        else for(const [x,y] of [[16,7],[10,15],[22,15]]){oval(x,y,5,5,ink);oval(x,y,4,4,teal);oval(x,y,3,3,bone);dash(x-2,y,3,cold)}
    },{bg:"dusk_shadow"});
}
for(const [id,kind] of [["f_rubble","stone"],["f_wreckage","metal"]]){
    add(id,()=>{const [m,h,s]=kind==="metal"?inks.steel:kind==="rock"?inks.stone:inks.clay;
        for(const [x,y,a] of [[10,12,6],[20,8,5],[23,18,7],[8,22,6],[17,21,5],[15,13,5]]){
            oval(x,y+2,a,a-1,ink);oval(x,y,a-1,a-2,s);oval(x-1,y-1,a-2,a-3,m);dash(x-3,y-3,4,h);
        }if(kind!=="rock"){line(3,9,20,22,ink,4);line(4,10,21,23,m,2);line(4,10,21,23,h)}
    });
}
add("f_ladder",()=>{for(let x of [7,22])panel(x,0,4,32,wood,honey,dim);for(let y=4;y<32;y+=7){tile(9,y,15,4,cedar);dash(10,y+1,13,honey)}});
add("f_bed_frame",()=>{r(0,1,32,30,dim);for(let x=2;x<31;x+=5)r(x,3,3,26,cedar);for(let y of [2,27])panel(0,y,32,4,wood,honey,dim)});
finish(16);
