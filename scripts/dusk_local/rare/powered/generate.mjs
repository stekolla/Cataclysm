// Cataclysm: Fault Lines. Dusk powered clothing, headgear and wearables. Node 22.2+.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { deflateSync, inflateSync, crc32 } from "node:zlib";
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
const inks={
    linen:["#c5d6cb",bone,"#79939a"],
    stone:["#777477","#bbb29d","#444552"],
    carbon:["#344653","#63899b","#142b3b"]
};

// Resolve the original Dusk source frames by key. Drawing over a copy keeps outlines,
// folds and shoulder, lens or joint positions aligned when switching an item on.
const original=new Map(), tiles=[], proof=[], sprites=new Map(), used=new Set(), art=new Map();
for(const family of ["actors","apparel","stitch","wardrobe"]){
    const dir=new URL("../field/pngs_"+family+"_32x32/",import.meta.url);
    const rows=JSON.parse(readFileSync(new URL("entries.json",dir)));
    for(const row of rows)if(typeof row.fg==="string"){
        for(const id of [row.id].flat())original.set(id,{dir,fg:row.fg})
    }
}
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
const key=(id,worn)=>worn?"overlay_worn_"+id:id;
const pose=stock("player_male");
function pair(id,base,draw){
    for(const worn of [false,true]){
        const name=key(id,worn),source=base&&key(base,worn);
        if(used.has(name)||original.has(name))throw Error("Duplicate "+name);
        used.add(name);
        grid=source?stock(source):blank(32,32);
        if(!source&&!worn)oval(16,25,10,2,"#08192272");
        draw(worn);
        if(!grid.some(row=>row.some(Boolean)))throw Error("Empty "+name);
        proof.push({name,worn,grid});art.set(name,grid);
        const pixels=JSON.stringify(grid);
        let fg=sprites.get(pixels);
        if(!fg&&source&&original.has(source)&&pixels===JSON.stringify(stock(source)))fg=original.get(source).fg;
        if(!fg){
            fg="powered_"+name;
            png(new URL(fg+".png",out),grid)
        }
        sprites.set(pixels,fg);tiles.push({id:name,fg,rotates:false})
    }
}
function active(base,draw){pair(base+"_on",base,draw)}
function clear(x,y,w,h){for(let j=y;j<y+h;j++)grid[j].fill(null,x,x+w)}
function lamp(x,y,c=blue){r(x-1,y-1,4,3,ink);dash(x,y,2,c);dash(x,y,1,cold)}
function led(x,y,c=blue){dash(x,y,2,c);dash(x,y+1,1,ink)}
function rivet(x,y){r(x,y,2,2,ink);dash(x,y,1,silver)}
const mint="#99ecbc", lime="#c4ee8e", orchid="#de8eb6", sky="#88bbde", slateBlue="#5584aa",steel="#71939d";


// Passive frames use the same segmented bodyglove, with distinct hinges and harnesses.
// The active state adds local status lights. Light casting stays with the game.
active("optical_cloak",worn=>{
    for(const [y,row] of grid.entries())for(const [x,c] of row.entries()){
        if(c)grid[y][x]=c.slice(0,7)+((x+3*y)%6===0?"9f":c===ink?"93":"50")
    }
    if(worn){
        trail(teal,10,13,12,10,17,10);dash(8,18,3,blue);dash(5,23,4,teal);dash(15,10,1,cold)
    }else{
        trail(teal,9,10,11,6,16,5);dash(8,15,4,teal);dash(6,20,3,blue);
        dash(20,21,6,teal);dash(16,27,5,teal);dash(22,11,3,blue);
        tile(14,12,5,5,teal);dash(15,13,2,cold)
    }
});
pair("power_armor_exo_3","power_armor_exo_2",worn=>{
    const [m,h,s]=inks.carbon;
    if(worn){
        tile(9,9,6,5,m);dash(10,10,4,h);
        dash(16,12,4,s);dash(17,13,3,h);
        for(const x of [11,18])r(x+1,22,2,4,m)
    }else{
        for(const x of [6,21]){
            tile(x,8,5,5,m);dash(x+1,9,3,h);
            r(x+1,13,2,5,s);r(x+1,13,1,5,h)
        }
        for(const x of [9,17]){
            tile(x,21,7,4,ink);dash(x+1,22,5,m);dash(x+1,23,3,h)
        }
        panel(10,10,13,7,m,h,s);trail(h,12,12,16,14,20,12)
    }
});
pair("exosuit_survivor","exosuit_military",worn=>{
    const [m,h,s]=inks.stone;
    if(worn){
        panel(9,9,6,6,m,h,s);rivet(12,10);
        dash(15,14,5,rust);r(12,21,2,4,m);dash(11,23,4,h);
        dash(18,24,4,rust);dash(14,17,5,m)
    }else{
        panel(4,7,7,8,m,h,s);panel(21,8,7,6,rust,amber,s);rivet(6,10);
        trail(ink,10,10,15,14,22,9);trail(rust,10,11,15,15,22,10);
        r(6,15,2,6,silver);r(25,16,2,4,steel);
        for(const x of [8,17]){
            panel(x,20,8,7,m,h,s);dash(x,23,8,ink);dash(x+1,24,6,rust)
        }
    }
});
function control(worn,color,plate){
    if(worn){
        if(plate){lamp(16,13,color);led(10,11,color)}
        else{led(11,11,color);led(16,14,color)}
        for(const x of [12,19])dash(x,23,2,color)
    }else{
        if(plate){tile(13,11,7,5,deep);dash(14,12,5,color);dash(15,13,3,cold)}
        else{lamp(13,13,color);dash(17,13,3,color)}
        for(const x of [7,23])led(x,9,color);
        for(const x of [11,19])led(x,22,color)
    }
}
active("depowered_plating",worn=>{
    if(worn){led(16,12,amber);dash(10,11,2,amber)}
    else{lamp(15,14,amber);dash(7,8,2,gold);dash(22,8,2,gold)}
});
for(const [tier,h] of [[1,amber],[2,mint],[3,blue]]){
    active("power_armor_exo_"+tier,worn=>control(worn,h,false));
    active("power_armor_plating_"+tier,worn=>control(worn,h,true))
}
for(const [model,h] of [["basic",mint],["heavy",amber],["light",blue]]){
    active("power_armor_helmet_"+model,worn=>{
        if(worn){
            dash(19,2,3,teal);dash(20,2,2,h);
            dash(18,5,5,h);dash(19,5,2,cold);dash(14,3,2,h)
        }else{
            oval(22,15,5,5,deep);oval(22,14,4,3,slate);dash(19,14,7,h);
            dash(21,13,4,cold);dash(18,15,2,teal);dash(12,12,4,h);
            led(10,18,h);dash(18,22,7,ink);dash(20,23,4,h)
        }
    })
}
pair("heavy_power_armor_frame","power_armor_frame",worn=>{
    if(worn){
        for(const x of [5,10]){r(x,10,1,11,silver);dash(x-1,13,3,blue)}
        dash(5,18,6,steel)
    }else{
        for(const x of [8,23]){r(x,7,2,18,teal);r(x,7,1,17,silver)}
        line(10,10,22,23,steel,2);line(22,10,10,23,steel,2);
        panel(12,13,9,8,slate,silver,deep);rivet(16,16);
        for(const x of [7,22])for(const y of [8,21])dash(x,y,4,cold)
    }
});
for(const [id,h] of [["exosuit_survivor",gold],["exosuit_military",lime],["exosuit_industrial",amber]]){
    active(id,worn=>control(worn,h,false))
}
active("rm13_armor",worn=>{
    control(worn,blue,true);
    if(worn){dash(15,17,4,teal);dash(9,14,3,teal)}
    else{trail(teal,10,10,12,13,9,15);trail(teal,22,10,20,13,23,15);dash(12,17,9,teal)}
});
active("dimensional_anchor",worn=>{
    // Only its shoulder LED changes.
    if(worn)lamp(12,11,mint);
    else{tile(6,6,5,5,pine);dash(7,7,3,mint);dash(7,8,2,lime)}
});
pair("phase_immersion_suit","power_armor_plating_2",worn=>{
    const [m,h,s]=inks.linen;
    if(worn){
        panel(9,9,6,6,m,h,s);panel(15,9,6,9,silver,cold,slate);
        dash(11,9,9,cold);r(11,11,1,3,cold);
        dash(16,13,4,slate);dash(16,14,4,teal);
        for(const x of [11,18]){r(x+1,21,2,5,m);dash(x,23,4,cold)}
        dash(13,18,7,silver)
    }else{
        for(const x of [4,21]){panel(x,7,8,8,m,h,s);dash(x+2,10,4,cold)}
        panel(10,8,13,10,m,cold,s);
        for(const y of [12,15]){trail(s,11,y-1,16,y+1,21,y-1);trail(cold,11,y,16,y+2,21,y)}
        for(const x of [9,17])for(const y of [19,24]){tile(x,y,7,5,m);dash(x+1,y+1,5,cold)}
        panel(10,4,13,6,slate,cold,s);dash(13,7,7,ink)
    }
});
active("phase_immersion_suit",worn=>{
    control(worn,blue,true);
    if(worn)dash(15,10,4,blue);
    else{dash(13,7,7,blue);dash(15,7,3,cold)}
});


// Thermal elements share seam positions. Warm orange denotes heating, cool aqua circulation.
active("thermal_socks",worn=>{
    if(worn)for(const x of [10,20])dash(x,25,3,amber);
    else for(const [x,y] of [[6,12],[15,5]]){
        dash(x,y,7,rust);dash(x,y+1,7,amber);r(x+1,y+1,1,6,gold);
        dash(x+1,y+6,3,amber)
    }
});
active("thermal_gloves",worn=>{
    if(worn){dash(10,15,3,gold);dash(21,15,2,amber)}
    else for(const [x,y] of [[7,23],[18,20]]){
        dash(x,y+1,7,amber);dash(x+1,y+2,3,gold);
        for(let i=0;i<3;i++)r(x+i*2+1,y-5,1,3,amber)
    }
});
active("thermal_suit",worn=>{
    if(worn){trail(amber,17,11,17,14,15,15);dash(10,12,2,gold)}
    else{
        for(const x of [12,19]){r(x,9,1,10,amber);dash(x-1,18,3,gold)}
        for(const x of [4,24])dash(x,20,4,amber);
        lamp(15,10,gold)
    }
});
function heatTrace(worn,c,h){
    if(worn){
        trail(c,11,11,13,11,15,13);r(17,11,1,6,c);
        for(const x of [12,18])r(x,21,1,3,c);
        dash(16,12,2,h)
    }else{
        for(const x of [12,19]){
            r(x,9,1,16,c);dash(x-1,21,3,h);
            dash(x,12,2,h);dash(x-1,25,3,c)
        }
        for(const x of [4,24])dash(x,18,4,c);
        tile(14,11,5,5,slate);dash(15,12,3,h);dash(15,13,3,c)
    }
}
active("thermal_outfit",worn=>heatTrace(worn,amber,gold));
active("thermal_cooling_suit",worn=>heatTrace(worn,teal,blue));
pair("thermal_cooling","thermal_cooling_suit",worn=>{
    if(worn){
        stamp(["  ksssssssk"," kstddddddsk","ktsdddsddddk","ksdkkkkkkkkk","ksdk","ksdk","ksdk   kdddd","kdddkkkkddsd","kddssdddddss"," kdssdddddk"],11,0);
        for(const x of [10,19])dash(x,25,3,steel);
        dash(9,15,3,teal)
    }else{
        stamp(["   kkkkk   ","  kttsssk  "," ktsddddsk "," kskkkkkdk "," kdktttkdk "," kdkdddkdk "," kdkkkkkdk ","  kssdddk  ","   kkkkk   "],11,1);
        for(const x of [10,19])dash(x,26,4,steel);
        dash(3,20,4,teal);dash(25,20,4,teal)
    }
});
active("thermal_cooling",worn=>{
    heatTrace(worn,teal,blue);
    if(worn){dash(12,2,3,blue);dash(18,8,4,teal)}
    else{dash(13,3,4,blue);dash(14,8,4,teal)}
});
function thermalTrim(worn,c,h){
    if(worn){trail(c,13,2,12,5,13,8,17,8);dash(15,8,2,h)}
    else{
        for(const x of [8,23]){r(x,10,1,7,c);dash(x-1,18,3,h)}
        dash(8,23,16,c);dash(10,24,5,h)
    }
}
active("thermal_mask",worn=>thermalTrim(worn,amber,gold));
pair("thermal_cooling_mask","thermal_mask",worn=>{
    for(const row of grid)for(const [x,c] of row.entries())if(c&&c!==ink&&c.length===7){
        const value=parseInt(c.slice(1,3),16);
        row[x]=value>160?slateBlue:value>100?slate:deep
    }
    thermalTrim(worn,slate,steel);
    if(worn)dash(15,1,3,teal);
    else{dash(12,6,8,steel);dash(14,7,4,teal);dash(13,26,6,slate)}
});
active("thermal_cooling_mask",worn=>thermalTrim(worn,teal,blue));
active("sparkledogsuit",worn=>{
    const bulbs=worn?[[13,3],[12,6],[12,10],[10,13],[16,14],[17,20],[12,22],[20,24]]:
        [[12,3],[20,3],[10,8],[21,8],[7,14],[24,14],[12,14],[16,14],[20,14],[10,22],[21,22],[5,18],[26,18]];
    bulbs.forEach(([x,y],i)=>dash(x,y,2,[orchid,gold,blue,mint][i%4]))
});
active("miner_hat",worn=>{
    if(worn){dash(19,2,3,cold);dash(20,3,3,bone);dash(23,2,1,gold)}
    else{
        oval(22,15,4,4,gold);oval(22,15,3,3,cold);r(21,13,3,5,"#fffbe0");
        dash(28,14,3,bone);dash(27,19,2,gold);line(26,10,28,8,bone)
    }
});
for(const atomic of [false,true]){
    const off=atomic?"wearable_atomic_light_off":"survivor_light",on=atomic?"wearable_atomic_light":"survivor_light_on";
    pair(off,"wearable_light",worn=>{
        if(worn){
            dash(13,2,5,slateBlue);tile(18,1,5,4,atomic?steel:slate);
            dash(19,2,3,atomic?silver:teal);dash(14,3,2,sky)
        }else{
            for(const x of [5,25]){r(x,13,2,7,slateBlue);r(x,14,1,4,sky)}
            dash(10,10,12,slateBlue);dash(12,10,5,sky);
            panel(8,14,16,11,slateBlue,sky,deep);
            if(atomic){
                panel(10,15,12,8,steel,silver,slate);
                for(const x of [12,15,18])r(x,17,1,3,deep);
                dash(13,22,6,amber)
            }else{
                tile(10,16,12,7,slate);dash(12,17,8,teal);dash(12,18,3,silver);
                dash(14,21,4,steel)
            }
        }
    });
    pair(on,off,worn=>{
        const glow=atomic?mint:gold;
        if(worn){
            r(19,2,3,2,glow);dash(20,2,2,cold);dash(22,2,1,glow)
        }else{
            tile(10,15,12,8,glow);r(12,17,8,4,atomic?blue:bone);dash(13,17,5,cold);
            if(atomic){tile(10,12,12,3,steel);dash(12,13,8,silver)}
            dash(8,17,1,glow);dash(23,17,1,glow)
        }
    })
}


// Visors, filters and headgear. Raise the shield out of the actor's face aperture.
pair("helmet_riot_raised","helmet_riot",worn=>{
    if(worn){
        clear(17,3,8,7);
        stamp(["  kkkkkkk"," kttbbttk","kbtsssstk","skkkkkkkk","kk"],15,0);
        rivet(15,3)
    }else{
        clear(13,14,15,8);
        poly(ink,5,17,7,11,11,7,19,7,24,10,26,14,16,15,13,23,6,24);
        poly(slate,6,17,8,11,12,8,19,8,24,13,15,14,12,22,7,23);
        trail(steel,6,16,9,11,13,9,19,9);trail(silver,9,12,12,10,15,10);
        panel(7,15,6,9,slate,steel,deep);dash(13,21,13,ink);
        dash(13,22,12,slate);dash(17,22,5,steel);dash(15,23,8,deep);
        poly(ink,12,13,15,4,26,4,28,9,17,16);
        poly(slate,13,13,16,5,25,5,27,8,17,15);
        trail(teal,14,12,17,6,25,6);line(17,12,23,7,blue);
        dash(20,6,4,cold);tile(11,12,5,5,slate);rivet(13,14)
    }
});
pair("mask_ski_loose","mask_ski",worn=>{
    if(worn){
        clear(16,3,9,6);dash(15,3,7,ink);r(15,4,1,4,ink);dash(16,8,5,slate)
    }else{
        oval(16,15,8,7,steel);oval(16,14,8,7,ink);oval(16,14,6,6,deep);
        dash(12,9,8,slate);dash(13,19,6,steel);dash(8,23,16,slate)
    }
});
pair("helmet_scavenger","mask_hsurvivor",worn=>{
    if(worn){
        stamp(["  kbbbbbbk"," kbcsssssbk","kbssssssssk","ksskkkkkkkk","ksdk","ksdk","ksdk","ksdb","kdssbb","kdsssssbbbbk"," kddddddddk"],11,0);
        dash(18,4,5,gold);dash(17,5,5,rust);dash(20,7,3,silver)
    }else{
        for(const x of [4,23]){
            panel(x,8,5,18,steel,silver,slate);dash(x+1,18,3,ink);r(x+1,13,1,4,cold)
        }
        panel(7,23,18,6,steel,silver,slate);
        poly(ink,4,9,6,5,11,3,21,3,26,5,28,9,28,12,4,12);
        poly(steel,5,8,8,5,12,4,20,4,25,6,27,10,5,10);
        trail(cold,7,7,11,5,20,5);dash(5,9,22,silver);dash(11,10,10,slate);
        dash(9,13,6,gold);dash(17,13,6,gold);dash(10,14,4,amber);dash(18,14,4,amber)
    }
});
pair("rebreather_xl","rebreather",worn=>{
    if(worn){tile(15,6,5,4,slate);dash(16,7,3,silver);dash(21,8,3,steel)}
    else{
        for(const x of [3,23]){
            panel(x,16,7,9,slate,teal,deep);dash(x+2,19,3,silver);
            dash(x+1,21,5,ink)
        }
        dash(11,7,10,steel);dash(9,6,14,slate)
    }
});
function openedValve(worn){
    if(worn){dash(21,7,3,blue);dash(22,8,1,cold)}
    else{
        tile(12,19,9,7,slate);r(14,20,5,4,teal);dash(14,21,5,blue);
        for(const x of [15,17])r(x,22,1,3,deep)
    }
}
for(const id of ["rebreather","rebreather_xl"])active(id,openedValve);
pair("mask_gas_xl","mask_gas",worn=>{
    if(worn){panel(14,5,6,5,slate,silver,deep);dash(15,7,4,amber)}
    else{
        for(const x of [2,23]){
            panel(x,15,8,10,slate,silver,deep);dash(x+1,18,6,amber);
            dash(x+1,20,6,ink);dash(x+1,22,6,ink)
        }
        dash(12,7,9,steel);dash(10,6,13,slate)
    }
});
pair("mask_fsurvivor","mask_survivor",worn=>{
    if(worn){dash(17,4,5,gold);dash(16,7,3,amber);dash(20,8,3,rust)}
    else{
        for(const x of [5,21]){
            dash(x,18,6,amber);dash(x+1,21,5,red);dash(x+1,22,4,rust)
        }
        for(const x of [10,21]){
            oval(x,12,4,3,"#885545");dash(x-3,11,6,amber);dash(x-2,10,4,gold);dash(x-2,12,2,bone)
        }
        dash(11,5,10,steel);dash(13,6,6,silver)
    }
});
pair("mask_sasurvivor","mask_hsurvivor",worn=>{
    if(worn){dash(16,3,7,silver);dash(16,5,6,teal);dash(17,7,3,silver);dash(21,8,2,blue)}
    else{
        for(const x of [6,22]){r(x,8,2,10,slate);r(x,8,1,9,blue);dash(x,19,4,silver)}
        trail(cold,8,8,15,9,23,8);dash(12,7,8,teal);
        for(const y of [18,21,24])dash(13,y,6,teal);
        r(15,10,2,7,steel);r(15,11,1,5,silver)
    }
});
pair("mask_wsurvivor","mask_survivor",worn=>{
    if(worn){
        stamp(["vosw","jvo ","ov  ","jvo ","vvo "," ovvvwvo "],13,3,{s:silver,v:"#c0ac8d",o:steel,j:"#998679"})
    }else{
        for(const [x,y] of [[4,9],[6,6],[10,4],[15,4],[20,4],[24,6],[26,9],[3,14],[27,14],[3,20],[27,20],[6,24],[24,24]]){
            stamp([" kk ","kbbbk","kwws"," hbk","  k "],x-2,y-2,{w:"#d9c8a4",b:"#aa9985",s:"#765b50",h:"#604346"})
        }
        dash(10,6,12,silver);dash(12,7,8,"#ae9279")
    }
});
pair("mask_h20survivor","mask_hsurvivor",worn=>{
    if(worn){dash(17,4,5,blue);dash(16,5,6,slateBlue);r(15,6,2,3,slate)}
    else{
        panel(6,8,20,10,slateBlue,sky,deep);r(8,10,16,5,slateBlue);
        dash(9,10,13,blue);line(9,13,12,10,cold);dash(18,14,5,teal);
        for(const x of [5,22]){panel(x,17,6,8,slate,silver,deep);dash(x+1,19,4,sky)}
        dash(13,5,6,sky);dash(10,6,12,steel)
    }
});
active("mask_h20survivor",openedValve);
for(const [id,lens,spec] of [["goggles_nv",lime,pine],["goggles_nv_enhanced",mint,teal],["goggles_ir",red,rust]]){
    active(id,worn=>{
        if(worn){dash(20,4,4,lens);dash(21,5,2,cold);dash(17,4,2,spec)}
        else for(const x of [9,22]){
            oval(x,15,4,4,spec);oval(x,15,3,3,lens);dash(x-2,13,4,cold);
            line(x-3,16,x,13,cold);dash(x+1,17,2,spec);dash(x-2,16,1,cold);
            if(id==="goggles_nv_enhanced"){dash(x-3,10,6,teal);dash(x-3,19,6,blue)}
        }
    })
}
for(const mil of [false,true]){
    const base=mil?"mil_scouter":"scouter",c=mil?lime:mint;
    pair(base+"_nv_on",base,worn=>{
        if(worn){dash(20,4,3,c);dash(20,5,1,c);dash(22,6,1,c)}
        else{
            oval(16,13,8,7,mil?pine:slate);oval(16,13,6,6,deep);
            for(const x of [10,19]){dash(x,10,4,c);dash(x,16,4,c)}
            for(const x of [10,22]){r(x,10,1,2,c);r(x,15,1,2,c)}
            dash(15,13,3,c);r(16,12,1,3,c);
            if(mil){tile(6,15,6,7,pine);dash(7,16,4,lime)}
        }
    })
}
active("foodperson_mask",worn=>{
    if(worn){dash(18,5,4,orchid);dash(19,5,2,blue);dash(19,8,3,amber)}
    else{
        for(const x of [10,19]){dash(x,13,4,blue);dash(x+1,13,2,cold)}
        dash(12,8,8,gold);dash(14,9,4,amber);
        for(const x of [11,15,19])dash(x,18,1,orchid)
    }
});


// Carry gear. Hoses, panels and cords visibly change position with their actual state.
for(const tactical of [false,true]){
    active(tactical?"army_powered_earmuffs":"powered_earmuffs",worn=>{
        const c=tactical?lime:blue;
        if(worn){
            dash(13,6,3,c);dash(13,7,1,cold);
            if(tactical)trail(steel,14,8,16,9,19,9,20,8)
        }else{
            for(const x of [6,20]){
                tile(x,16,6,5,deep);dash(x+1,17,4,c);dash(x+1,18,2,cold)
            }
            if(tactical){
                trail(ink,21,22,18,25,12,25,10,24);trail(steel,21,21,18,24,12,24,10,23);
                tile(8,21,6,4,slate)
            }
        }
    })
}
pair("wearable_rx12",null,worn=>{
    if(worn){
        trail(ink,11,10,17,15,20,17);trail(steel,12,10,17,14,20,12);
        tile(13,12,7,7,slateBlue);r(14,13,2,5,silver);dash(14,15,2,red);
        dash(17,13,2,teal);dash(17,16,2,deep)
    }else{
        for(const x of [6,19]){
            line(x,6,27-x,24,ink,4);line(x+1,7,28-x,25,slate,2)
        }
        panel(8,8,17,17,slateBlue,sky,deep);
        for(const x of [9,14]){
            tile(x,6,5,19,slate);r(x+1,9,3,13,silver);dash(x+1,11,3,red);
            dash(x+1,12,3,rust);r(x+1,14,1,6,cold)
        }
        tile(19,12,5,7,teal);dash(20,13,3,blue);dash(20,16,3,slate);
        dash(20,20,3,gold)
    }
});
pair("makeshift_stethoscope",null,worn=>{
    if(worn){
        trail(steel,14,10,14,14,16,17,19,16,20,12,20,10);
        r(15,10,1,2,amber);tile(18,13,5,5,slate);dash(19,14,3,silver);
        dash(19,16,2,amber)
    }else{
        for(const x of [5,15]){
            r(x,6,4,12,ink);r(x+1,8,2,9,steel);dash(x+1,10,1,silver);
            tile(x===5?5:13,5,6,5,rust);dash(x===5?6:14,6,4,amber)
        }
        for(const p of [[6,16,11,20],[16,16,11,20],[11,20,16,26],[16,26,23,25],[23,25,25,20]]){
            line(...p,ink,3);line(p[0]+1,p[1]+1,p[2]+1,p[3]+1,steel)
        }
        oval(24,16,6,6,ink);oval(24,15,5,5,silver);oval(24,15,4,4,slate);dash(22,12,4,cold);
        dash(22,15,4,amber);dash(23,16,2,rust)
    }
});
active("solarpack",worn=>{
    if(worn){
        for(const y of [4,11,18]){
            tile(2,y,7,8,deep);r(3,y+1,5,5,slateBlue);
            for(const x of [4,6])r(x,y+1,1,5,deep);
            dash(3,y+1,5,sky);dash(3,y+4,5,teal);dash(4,y+6,3,steel)
        }
    }else{
        for(const x of [0,9,18]){
            panel(x+2,9,10,15,slate,steel,deep);
            for(const y of [11,15,19]){
                tile(x+3,y-1,8,5,slateBlue);
                r(x+6,y,1,3,deep);dash(x+4,y,2,sky);dash(x+7,y,3,teal)
            }
        }
        dash(10,8,12,teal);dash(14,7,4,silver)
    }
});
for(const small of [false,true]){
    active(small?"small_scuba_tank":"scuba_tank",worn=>{
        if(worn){
            trail(ink,9,7,11,7,13,10,16,11,20,8);
            trail(steel,9,8,12,10,16,12,20,9);
            tile(19,7,5,3,teal);dash(20,8,2,silver);
            dash(6,8,3,mint);dash(7,11,3,slate)
        }else{
            for(const x of small?[16]:[11,22]){
                tile(x-3,2,7,5,steel);dash(x-2,3,5,mint);dash(x-1,4,2,blue)
            }
            const x=small?18:24;
            trail(ink,x,5,28,7,29,14,26,19,20,20,17,18);
            trail(steel,x,4,29,6,30,14,27,19,20,21,17,19);
            tile(13,14,8,6,slate);dash(14,15,6,silver);dash(15,17,4,teal);
            if(!small)dash(9,8,4,amber)
        }
    })
}
// A stored pair has the same cord whether its plugs were previously in or out.
pair("attached_ear_plugs_on","attached_ear_plugs_off",worn=>{
    if(!worn)return;
    clear(0,0,32,32);
    trail(steel,15,6,14,9,16,11,18,10,19,9);tile(14,5,4,4,rust);
    dash(15,6,2,amber);dash(15,7,2,gold)
});
// Arm/leg splints fit a single limb. The sprite API exposes no side, so use the near limb.
for(const leg of [false,true])for(const large of [false,true]){
    pair((leg?"leg_":"arm_")+(large?"xl":"")+"splint",null,worn=>{
        const wood="#af7957",honey="#edb874";
        if(worn){
            const x=leg?10:8,y=leg?19:11,w=large?6:5,h=leg?10:8;
            tile(x,y,w,h,wood);
            r(x+1,y+1,1,h-2,honey);r(x+w-2,y+1,1,h-2,honey);
            for(const v of [y+1,y+h-4]){dash(x,v,w,silver);dash(x,v+1,w,cold)}
            if(large)dash(x+1,y+3,w-2,steel)
        }else{
            const x=large?8:10,w=32-2*x,y=leg?3:7,h=leg?25:19;
            panel(x+2,y+1,w-4,h-2,silver,cold,steel);
            for(const u of [x,x+w-4]){
                tile(u,y,4,h,wood);r(u+1,y+1,1,h-2,honey)
            }
            for(const v of [y+3,y+h-7,...(leg?[y+10]:[])]){
                tile(x-1,v,w+2,5,silver);dash(x,v+1,w,bone);
                dash(x+2,v+3,w-2,steel);r(x+3,v+1,1,3,cold)
            }
        }
    })
}


function sheet(frames,path,cols=12){
    const stride=34,sheet=blank(cols*stride+2,Math.ceil(frames.length/cols)*stride+2,ink);
    for(const [i,{worn,grid:cell}] of frames.entries()){
        const x=2+i%cols*stride,y=2+Math.floor(i/cols)*stride;
        const bg=(Math.floor(i/2)+Math.floor(i/cols))%2?"#345262":"#52656b";
        for(let v=0;v<32;v++)for(let u=0;u<32;u++){
            const surface=worn?blend(bg,pose[v][u]):bg;
            sheet[y+v][x+u]=blend(surface,cell[v][u])
        }
    }
    png(new URL("../"+path,out),sheet,3)
}

writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
sheet(proof,"sample.png");
console.log(tiles.length+" keys from "+sprites.size+" distinct sprites");
