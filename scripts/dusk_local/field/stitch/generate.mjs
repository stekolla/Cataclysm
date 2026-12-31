// Cataclysm: Fault Lines. Dusk armor, field clothing and scarf states. Node 22.2+.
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

inks.carbon=["#344653","#63899b","#142b3b"];
inks.superalloy=["#548c99","#b4ddd4","#27485c"];
inks.hide=["#b37349","#f2bb79","#603d34"];
const tiles=[],proof=[],sprites=new Map(),used=new Set();
function add(ids,draw,source=null){
    if(!Array.isArray(ids))ids=[ids];
    for(const id of ids){
        if(used.has(id))throw Error("Duplicate "+id);
        used.add(id)
    }
    grid=blank(32,32);draw();
    if(!grid.some(row=>row.some(Boolean)))throw Error("Empty "+ids[0]);
    proof.push(grid);
    const pixels=JSON.stringify(grid);
    let fg=source??sprites.get(pixels);
    if(!fg){
        fg="stitch_"+ids[0];png(new URL(fg+".png",out),grid);
        sprites.set(pixels,fg)
    }
    tiles.push({id:ids.length===1?ids[0]:ids,fg,rotates:false})
}
const contact=()=>oval(16,25,10,2,"#08192272");
const tinted=(pal)=>({H:pal[1],M:pal[0],S:pal[2],I:ink,A:gold});
const ground=(ids,draw,source)=>add(ids,()=>{contact();draw()},source);
const worn=(id,draw)=>add("overlay_worn_"+id,draw);
function both(id,floor,actor){ground(id,floor);worn(id,actor)}
function trim(x,y,w,m,h,s){dash(x,y,w,s);dash(x+1,y+1,w-2,m);dash(x+1,y,w-2,h)}
function rivet(x,y){r(x,y,2,2,ink);dash(x,y,1,silver)}
// The player's right-facing pose has a visible left shoulder at (9,10) and a waist at y=18.
function torso(color,sleeves=false){
    const hues=tinted(inks[color]);
    if(sleeves)stamp(["    IHHHI ","  IHHMMMMI"," IHMMMSSMI"," HMMSSISMI"," MMSSI  S "," MSSS ","ISSI","ISI "],8,9,hues);
    stamp([" IHHHHI "," SMMMMSI"," SMMMMHI"," SMMMMSI","ISMMHHSI","ISMMHMSI","ISMMMSI "," SMMMSI "," SSSSSI "],13,10,hues)
}
function sleeves(m,h,s){
    for(const [x,end] of [[8,3],[19,24]]){
        line(x,7,end,17,ink,6);line(x+1,8,end+1,18,m,4);
        line(x+1,8,end+1,18,h);dash(end+1,20,4,s)
    }
}
// Paired guards. Rigid carbon chevrons, overlapping alloy lames and uneven tied scrap.
function guards(id,position,color){
    const leg=position==="leg",scrap=color==="stone",carbon=color==="carbon";
    const [m,h,s]=inks[color];
    both(id,()=>{
        for(const x of [6,17]){
            const y=leg?4:7;
            panel(x,y,9,leg?23:18,m,h,s);
            for(const v of [11,20])r(x-1,v,11,2,ink);
            if(scrap){
                for(const [v,shift] of [[y,-1],[y+6,1],[y+11,-1]]){
                    panel(x+shift,v,9,7,m,silver,s);dash(x+shift+2,v+3,3,rust);
                    rivet(x+shift+5,v+1)
                }
                for(const yy of [y+5,y+11])line(x,yy,x+8,yy+1,"#e9c18b");
                if(leg)panel(x+1,21,8,6,slate,silver,deep)
            }else if(carbon){
                for(const v of [y+1,12,17]){
                    trail(h,x+1,v,x+4,v+2,x+7,v);trail(s,x+1,v+1,x+4,v+3,x+7,v+1)
                }
                r(x+2,19,1,leg?6:4,slate);dash(x+2,leg?25:23,5,teal)
            }else{
                panel(x-1,12,11,6,m,h,s);r(x+3,13,3,4,h);
                for(const v of [y+2,19,22])dash(x+1,v,7,h);
                dash(x+3,13,2,cold);rivet(x+1,14);rivet(x+7,14);
                if(leg){dash(x+2,8,5,s);dash(x+2,24,5,h)}
            }
        }
    },()=>{
        for(const [x,y] of leg?[[10,20],[18,20]]:[[8,12]]){
            const length=leg?8:6;
            panel(x,y,5,length,m,h,s);
            if(carbon){dash(x+1,y+2,3,s);dash(x+1,y+3,2,h)}
            else if(scrap){
                r(x+1,y+2,3,2,rust);dash(x,y+3,5,"#dfb882");dash(x+1,y+4,3,s)
            }else{
                dash(x,y+2,5,h);dash(x+1,y+3,3,cold);dash(x+1,y+4,3,s)
            }
            if(leg)dash(x+1,26,3,h)
        }
        if(!leg){r(20,14,2,3,s);dash(20,15,2,h)}
    })
}
guards("armguard_scrap","arm","stone");
guards("legguard_scrap","leg","stone");
guards("armguard_lightplate_superalloy","arm","superalloy");
guards("legguard_lightplate_superalloy","leg","superalloy");
guards("carbon_armguard","arm","carbon");
guards("carbon_legguard","leg","carbon");
for(const [id,color] of [["cuirass_lightplate_superalloy","superalloy"],["carbon_chestguard","carbon"]]){
    const [m,h,s]=inks[color],carbon=color==="carbon";
    both(id,()=>{
        for(const x of [7,19])panel(x,4,6,10,m,h,s);
        poly(ink,6,9,12,8,16,11,20,8,26,9,25,19,22,26,10,26,7,19);
        poly(m,8,10,12,10,16,13,20,10,24,10,23,19,21,24,11,24,9,19);
        trail(h,8,10,12,10,16,13,20,10,24,10);r(9,11,1,8,h);
        if(carbon){
            for(const y of [12,16,20]){trail(h,10,y,16,y+3,22,y);trail(s,10,y+1,16,y+4,22,y+1)}
            dash(13,22,6,slate)
        }else{
            trail(h,9,15,11,17,21,17,23,15);r(15,13,2,9,s);
            r(15,13,1,8,cold);for(const y of [19,22])trim(10,y,12,m,h,s)
        }
        rivet(9,6);rivet(21,6)
    },()=>{
        torso(color);panel(12,10,8,8,m,h,s);
        if(carbon){trail(h,13,12,17,14,19,13);dash(14,15,5,slate)}
        else{r(17,11,1,5,cold);dash(13,14,6,h);dash(14,16,5,s)}
        dash(12,18,7,s)
    })
}

// Reinforced respirators. Only full-face masks cover the eyes.
for(const [id,color,shape] of [
    ["mask_halfsurvivor","forest","half"],["mask_lsurvivor","forest","light"],
    ["mask_survivor","clay","standard"],["mask_hsurvivor","steel","heavy"]
]){
    const [m,h,s]=inks[color],half=shape==="half",heavy=shape==="heavy",light=shape==="light";
    both(id,()=>{
        if(half){
            trail(ink,6,19,5,13,9,9,23,9,27,13,25,20);
            trail(slate,7,19,6,13,9,10,23,10,26,13,24,20);
            panel(8,13,16,10,m,h,s)
        }else{
            oval(16,15,11,11,ink);oval(16,14,10,10,m);
            if(heavy){
                panel(5,6,22,6,m,silver,s);
                panel(6,10,20,9,deep,slate,ink);r(8,12,16,4,"#396373");
                dash(9,12,14,teal);line(10,14,13,12,cold);r(15,11,2,6,s);
                rivet(7,7);rivet(22,7)
            }else{
                dash(12,5,8,h);
                for(const x of [10,21]){
                    oval(x,13,5,5,ink);oval(x,13,4,4,slate);oval(x,12,3,3,teal);
                    dash(x-2,11,4,blue);dash(x-2,12,2,cold)
                }
            }
        }
        if(!light){
            for(const x of [5,21]){
                panel(x,17,6,8,m,h,s);dash(x+1,20,4,ink);dash(x+1,22,4,slate)
            }
        }
        panel(11,17,10,10,heavy?slate:m,h,s);
        for(const y of [20,22,24])dash(13,y,6,deep)
    },()=>{
        if(!half){
            tile(16,3,7,4,slate);dash(17,4,5,teal);dash(18,4,2,cold);
            if(heavy){r(14,2,3,6,s);dash(15,2,7,h);dash(15,3,7,slate)}
        }
        r(16,6,6,3,s);dash(17,6,5,h);dash(18,7,3,m);
        if(!light){tile(19,6,5,4,m);dash(20,7,3,h);r(16,7,2,2,m)}
        else dash(19,8,4,m)
    })
}

// Outer layers. The parka is a light stitched hide, the trenchcoat extends below the waist.
for(const [id,color,coat] of [["coat_gut","sand",false],["trenchcoat_survivor","forest",true]]){
    const [m,h,s]=inks[color];
    both(id,()=>{
        sleeves(m,h,s);panel(8,6,16,coat?23:19,m,h,s);
        oval(16,7,7,5,ink);oval(16,7,6,4,h);oval(16,7,5,3,s);
        dash(12,10,8,m);r(15,10,2,coat?17:12,s);r(15,11,1,coat?16:11,h);
        if(coat){
            for(const y of [14,21])for(const x of [9,17]){
                panel(x,y,6,5,m,h,s);dash(x+1,y+2,4,s)
            }
            for(const y of [12,19])dash(9,y,14,ink);
            dash(14,19,4,gold);dash(5,17,4,s);dash(24,17,4,s)
        }else{
            for(const y of [12,17,22]){
                dash(9,y,13,s);
                for(let x=10;x<22;x+=3)r(x,y-1,1,2,h)
            }
            dash(11,8,9,lichen);dash(10,21,11,h);
            for(const x of [5,24]){dash(x,16,4,s);dash(x,18,4,bone)}
        }
    },()=>{
        if(coat)stamp(["   SMMMMMMS","  SMHHMMMMMS","  SMMS  SMS"," SMMS   SS"," SMS   SS"],8,18,tinted(inks[color]));
        torso(color,true);oval(13,10,4,2,s);dash(12,8,5,h);r(18,11,1,6,s);
        if(coat){
            for(const y of [12,17]){tile(13,y,5,4,m);dash(14,y+1,3,h)}
            dash(18,17,2,gold);dash(10,13,3,h)
        }else{
            for(const y of [12,15,18]){dash(13,y,7,s);dash(14,y-1,3,h)}
            dash(9,14,3,bone)
        }
    })
}
both("flotation_vest_ms",()=>{
    const [m,h,s]=inks.hide;
    poly(ink,8,4,13,4,16,11,19,4,24,4,25,10,27,21,24,26,8,26,5,20,7,10);
    for(const x of [6,17]){
        panel(x+2,5,6,12,m,h,s);
        for(const y of [14,21]){
            oval(x+4,y,5,5,ink);oval(x+4,y,4,4,s);oval(x+3,y-1,3,3,m);dash(x+2,y-3,3,h)
        }
    }
    for(const y of [16,22]){dash(6,y,20,s);dash(8,y,16,h);dash(14,y,4,bone)}
},()=>{
    torso("hide");
    for(const x of [12,17]){panel(x,10,5,9,...inks.hide);dash(x+1,14,3,inks.hide[2])}
    dash(12,15,9,inks.sand[1]);dash(16,15,2,bone)
});
both("hk_briefcase",()=>{
    tile(11,7,11,8,slate);tile(13,9,7,6,deep);dash(14,7,5,silver);
    panel(3,12,26,15,...inks.night);dash(4,16,24,ink);
    for(const x of [7,22]){tile(x,14,4,5,slate);dash(x+1,15,2,silver)}
    dash(6,24,18,slate);r(26,19,2,3,ink)
},()=>{
    tile(19,16,5,5,slate);panel(18,19,10,8,...inks.night);
    dash(19,22,8,ink);dash(20,22,2,silver);dash(24,22,2,silver)
});

// One-piece garments and salvaged powered-armor components.
function suit(id,color,style){
    const [m,h,s]=inks[color],entry=style==="entry",mail=style==="shark",heavy=style==="plates";
    both(id,()=>{
        for(const x of [9,17]){
            panel(x,14,7,14,m,h,s);
            panel(x-1,24,9,5,m,h,s);
        }
        sleeves(m,h,s);panel(9,7,15,12,m,h,s);dash(10,16,13,ink);dash(15,16,3,gold);
        if(entry||mail){
            oval(16,7,7,6,ink);oval(16,7,6,5,entry?silver:slate);
            tile(11,5,11,6,entry?"#b4754c":deep);
            dash(12,6,9,entry?gold:teal);dash(13,7,3,entry?bone:cold);
            if(entry){
                r(15,11,2,5,s);for(const x of [4,24]){r(x,17,4,4,silver);dash(x,18,4,bone)}
                for(const x of [9,17]){dash(x,21,7,slate);dash(x,22,7,bone)}
                dash(11,14,10,cold);dash(13,15,6,h)
            }else{
                for(let y=11;y<25;y+=2)for(let x=10;x<=22;x+=3){
                    dash(x+y%4/2,y,1,silver);dash(x,y+1,2,slate)
                }
                for(const x of [4,24])dash(x,18,4,silver);
                dash(11,25,4,deep);dash(19,25,4,deep)
            }
        }else if(heavy){
            for(const x of [4,20])panel(x,6,8,8,m,h,s);
            for(const x of [7,17]){
                panel(x,19,9,7,m,h,s);dash(x+2,21,5,s);rivet(x+2,23)
            }
            panel(9,7,15,11,m,h,s);dash(11,11,11,ink);dash(12,12,9,h);
            r(14,13,5,3,deep);dash(15,14,3,slate);
            for(const x of [6,22]){rivet(x,8);dash(x,11,3,h)}
        }else{
            tile(10,7,13,10,deep);
            for(const x of [8,21]){
                panel(x,4,4,21,slate,silver,s);rivet(x+1,12);rivet(x+1,20);
                dash(x,25,4,silver)
            }
            for(const y of [7,15,19])panel(9,y,15,4,m,h,s);
            tile(13,10,7,7,slate);dash(14,11,5,ink);dash(14,13,5,ink);
            for(const x of [5,24])r(x,12,3,6,slate)
        }
    },()=>{
        for(const [x,end] of [[12,10],[17,19]]){
            line(x,20,end,25,m,3);line(x+1,20,end,26,h);dash(end,26,3,s);
            panel(end-1,26,6,4,m,h,s)
        }
        torso(color,true);r(13,18,7,3,m);dash(12,18,8,s);
        if(entry||mail){
            stamp(["   IHHHHHII","  IHHMMMMMSI"," IHMMSSSSSSI"," IMMSIII","IMHMSI","IMMSI","IMMSI","ISMMI","ISMMMII","ISSSMMSI"],9,0,tinted(inks[color]));
            tile(16,3,7,5,entry?"#ae714a":deep);dash(17,4,5,entry?gold:teal);dash(18,4,2,cold);
            dash(17,8,6,s);
            if(entry){
                dash(13,12,6,silver);dash(12,17,7,bone);dash(8,15,4,silver);dash(19,22,3,bone)
            }else{
                for(let i=0;i<4;i++)for(let j=0;j<3;j++)dash(14+2*j+i%2,11+i*2,1,i%2?s:h);
                for(let x of [11,18]){dash(x,22,3,slate);dash(x,24,3,silver)}
            }
        }else if(heavy){
            panel(9,9,6,6,m,h,s);panel(14,10,7,7,m,h,s);
            dash(15,12,5,h);dash(15,14,5,ink);rivet(10,11);
            for(const x of [10,18]){panel(x,21,5,6,m,h,s);dash(x+1,23,3,slate)}
        }else{
            for(const x of [10,18]){r(x,10,2,15,s);r(x,11,1,13,h);rivet(x,14);rivet(x,22)}
            for(const y of [10,16])dash(10,y,10,h);
            tile(13,12,5,5,slate);dash(14,13,3,silver)
        }
    })
}
suit("entry_suit","linen","entry");
suit("shark_suit","smoke","shark");
suit("depowered_plating","stone","plates");
suit("depowered_exo","night","frame");

// Loose scarves drop below the mouth. Four existing ground drawings are referenced by name.
// Reproduce their 32px motifs in the proof only, so generation has no external file inputs.
function scarfFloor(color,fabric,long,stock=false){
    const [m,h,s]=inks[color];
    for(const x of [7,16]){
        const len=long?14:10;
        panel(x,11,8,len,m,h,s);dash(x+1,len+7,6,h);
        for(let i=1;i<8;i+=2)r(x+i,11+len,1,3,m)
    }
    oval(16,12,12,6,ink);oval(16,12,11,5,m);oval(16,11,8,3,s);dash(9,15,14,h);
    if(fabric==="fur"){
        stamp(["bllbbllbllbllb"," b l  b l l b"],9,15);
        if(!stock){
            for(const x of [8,17])stamp(["lllbbb","b lb l"," b  b"],x,22);
            for(const x of [6,12,18,24])dash(x,8,3,inks.sand[1])
        }
    }
    if(fabric==="patch"){
        if(stock)for(const x of [8,17])for(const y of [18,22])dash(x,y,6,y===18?red:teal);
        else{
            stamp(["xaaall   ttut","rraall   ttut","rar ll   tt t"],9,17);
            r(7,11,3,4,inks.brick[0]);r(21,12,4,3,teal);r(13,15,4,2,amber)
        }
    }
}
function scarfWorn(color,fabric,long,loose){
    const [m,h,s]=inks[color],y=loose?9:7;
    r(12,y,9,3,s);dash(13,y,8,h);dash(13,y+1,7,m);
    if(!loose){r(16,6,6,3,s);dash(16,6,6,h);dash(16,7,5,m)}
    const end=long?17:14;
    line(13,y+2,11,end,s,3);line(13,y+2,11,end,m,2);dash(11,end,2,h);
    if(fabric==="fur"){
        stamp(["lbllllbll"," b  l b"],12,y+1);dash(11,end,3,lichen)
    } else if(fabric==="patch"){
        dash(14,y+1,3,gold);dash(11,end-1,3,teal);dash(12,end-3,2,red)
    }
}
for(const [id,color,fabric] of [
    ["long_patchwork_scarf","grape","patch"],["scarf_long","denim","wool"],
    ["long_knit_scarf","stone","knit"],["scarf_fur","clay","fur"]
]){
    const loose=id+"_loose";
    ground(loose,()=>scarfFloor(color,fabric,true,true),"apparel_"+id);
    worn(loose,()=>scarfWorn(color,fabric,id!=="scarf_fur",true))
}
for(const [id,color,fabric,long] of [["patchwork_scarf","grape","patch",false],["scarf_fur_long","clay","fur",true]]){
    ground([id,id+"_loose"],()=>scarfFloor(color,fabric,long));
    worn(id,()=>scarfWorn(color,fabric,long,false));
    worn(id+"_loose",()=>scarfWorn(color,fabric,long,true))
}

// Fur edging and silver foil distinguish the two blankets both folded and draped.
for(const [id,color] of [["fur_blanket","clay"],["emer_blanket_on","smoke"]]){
    const fur=id==="fur_blanket",[m,h,s]=inks[color];
    both(id,()=>{
        panel(5,6,22,20,m,h,s);dash(7,21,17,h);dash(8,19,16,h);r(20,8,2,12,s);
        if(fur){
            for(const y of [7,19])stamp(["lllbbllblbbllbblll","llblblbbllblbllblb"," b  l b l  b  l b "],7,y);
            for(const [x,y] of [[9,12],[14,15],[18,11],[20,16]])trail(s,x,y,x+1,y+2,x+2,y+1)
        }else{
            poly(silver,7,8,21,8,7,18);line(9,18,22,8,cold,2);line(15,18,23,12,teal);
            line(22,9,24,18,slate);dash(7,21,17,amber);dash(7,22,17,gold)
        }
    },()=>{
        poly(ink,10,8,20,8,24,28,6,28);poly(m,11,9,19,9,23,27,7,27);
        line(12,9,9,25,h);line(18,10,20,25,s);dash(9,24,13,h);dash(9,26,13,s);
        if(fur){
            stamp(["lbllbblllbll"," b l  bb l b"],9,9);
            stamp(["bblllbllbbllbl"," b lb  l b  l "],8,24);dash(13,19,3,inks.sand[1])
        }else{
            line(12,11,16,19,cold,2);line(14,10,18,19,teal);
            line(16,20,12,23,silver);dash(9,24,13,amber);dash(10,25,11,gold)
        }
    })
}
both("towel_soiled",()=>{
    panel(5,6,22,20,...inks.sea);dash(7,21,17,teal);dash(8,19,16,teal);r(20,8,2,12,inks.sea[2]);
    stamp(["  hhpp   "," hhppmlhh","  hhppph ","    hp   ","    hp   "],9,11);
    stamp(["hph","  hp","   p"],18,16)
},()=>{
    const [m,h,s]=inks.sea;
    r(12,14,8,9,m);dash(12,14,8,h);dash(12,20,8,h);dash(12,22,8,s);r(18,15,1,6,s);
    stamp(["hpp"," hph","  p"],14,16)
});

writeFileSync(new URL("entries.json",out),JSON.stringify(tiles,null,2)+"\n");
const cols=10,sheet=blank(32*cols,32*Math.ceil(proof.length/cols),deep);
for(const [i,art] of proof.entries()){
    const dx=(i%cols)*32,dy=Math.floor(i/cols)*32,bg=(i+Math.floor(i/cols))%2?"#345262":"#5b6969";
    for(let y=0;y<32;y++)for(let x=0;x<32;x++)sheet[y+dy][x+dx]=blend(bg,art[y][x])
}
png(new URL("../sample.png",out),sheet,3);
console.log(used.size,"keys,",sprites.size,"new sprites,",tiles.filter(t=>t.fg.startsWith("apparel_")).length,"existing references");
