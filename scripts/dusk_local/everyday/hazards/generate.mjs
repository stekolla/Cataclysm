// Cataclysm: Fault Lines • Dusk field layers. Run with Node 22.2 or newer.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out,{recursive:true});
let grid, ox=0, oy=0
const blank = (w, h, c = null) => Array.from({ length: h }, () => Array(w).fill(c));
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

const metal="#365a69",plum="#814261",sky="#5a9fc6",bark="#623e37",leaf="#446e59",wine="#753740",pink="#eb95ac"
const entries=[],art=new Map(),samples=[]
function paint(name,draw){
 grid=blank(32,32)
 draw()
 const id="hazard_"+name
 png(new URL(id+".png",out),grid)
 art.set(id,grid)
 return id
}
function ident(keys){
 const list=keys.split(" ").map(k=>"fd_"+k)
 return list.length===1?list[0]:list
}
function frames(name,keys,count,hold,draw){
 const variants=Array.from({length:count},(_,i)=>paint(name+"_"+i,()=>draw(i)))
 const fg=variants.map(sprite=>({weight:hold||1,sprite}))
 entries.push({id:ident(keys),rotates:false,fg,...(hold?{animated:true}:{})})
 samples.push(variants[0])
}
// Neighbor arms use the engine's unrotated orientation. Every exit is symmetric
// around (15.5, 15.5). SDL can turn one drawing into all cardinal orientations.
const states={unconnected:"",end_piece:"s",corner:"se",edge:"ns",t_connection:"sew",center:"nsew"}
function connected(name, keys, draw, frameCount = 1, hold = 1) {
    const additional_tiles = Object.entries(states).map(([id, arms]) => {
        const variants = Array.from({ length: frameCount }, (_, i) =>
            paint(name + "_" + id + (frameCount > 1 ? "_" + i : ""), () => draw(arms, i)),
        );
        if (frameCount === 1) return { id, fg: variants[0] };
        return { id, fg: variants.map(sprite => ({ weight: hold, sprite })), animated: true };
    });
    const first = additional_tiles[0];
    entries.push({
        id: ident(keys),
        fg: first.fg,
        rotates: false,
        multitile: true,
        additional_tiles,
        ...(first.animated ? { animated: true } : {}),
    });
    samples.push(first.animated ? first.fg[0].sprite : first.fg);
}
function pools(name,keys,c,s,h,marks=()=>{}){
 connected(name,keys,arms=>{
  // Paint the pool once so its edges cannot accumulate opacity at joins.
  const inside=(x,y)=>{
   const dx = Math.abs(x - 15.5), dy = Math.abs(y - 15.5);
   const vertical = arms.includes(y < 16 ? "n" : "s");
   const horizontal = arms.includes(x < 16 ? "w" : "e");
   const widthAt = distance => 9 + Math.floor(Math.max(0, 15.5 - distance) / 5);
   // A pool fills the quadrant between adjacent arms. Leaving a bevel
   // here punches a diamond-shaped hole at every four-cell intersection.
   const joinedCorner = vertical && horizontal;
   return ((x-13)**2/96+(y-17)**2/46<1) || ((x-21)**2/53+(y-14)**2/47<1) ||
      ((x-19)**2/29+(y-21)**2/17<1) || (vertical && dx < widthAt(dy)) ||
      (horizontal && dy < widthAt(dx)) || joinedCorner;
  }
  for(let y=0;y<32;y++)for(let x=0;x<32;x++){
    if(!inside(x,y))continue
    const rim=!inside(x-1,y)||!inside(x+1,y)||!inside(x,y-1)||!inside(x,y+1)
    grid[y][x]=rim?s+"e6":c+"b8"
  }
  if (arms.length < 4) {
    dash(7,15,6,h);dash(10,14,4,h+"bd");dash(19,11,4,h+"ac")
    dash(16,22,5,s+"aa")
  }
  if(!arms.includes("w")){oval(3,22,2,1,c+"bd");dash(2,22,2,h+"c0")}
  if(!arms.includes("e")){dash(26,23,3,s);dash(27,22,2,c)}
  marks()
 })
}
// Field tint is supplied by get_field_color. The neutral spill is deliberately
// shared by differently colored liquids. Surface details distinguish slicks and hazards.
pools("water","water salt_water milk tea soda syrup glue alcohol alcohol_strong juice chemical condiment","#588ca1","#214151","#c9e7dd",()=>{
 dash(13,18,6,blue+"dc");dash(16,20,3,blue+"92")
})
pools("runoff", "acid_water", "#678e69", "#2c5246", "#c8e9ae", () => {
    // The bubbles distinguish dilution from a clean spill even without hue.
    for (const [x, y] of [[9, 19], [16, 14], [22, 17]]) {
        oval(x, y, 2, 2, "#385f4f");
        dash(x - 1, y - 1, 3, "#b6d5a6");
        dash(x, y, 1, "#91af80");
    }
});
pools("sewage", "sewage", "#766654", "#463d36", "#a9a17a", () => {
    for (const [x, y] of [[9, 18], [17, 17], [22, 15], [20, 21]]) {
        dash(x, y, 4, "#443e39");
        dash(x + 1, y - 1, 2, "#ad9471");
    }
});
pools("slurry", "plutonium_slurry mutagen", "#688b64", "#344f46", "#b2db91", () => {
    // A luminous center and heavier ripples give lab spills their own read.
    trail("#40644e", 8, 18, 12, 20, 19, 19, 23, 16);
    trail("#a6d480", 11, 18, 15, 16, 18, 17, 22, 15);
    dash(15, 16, 3, "#e3efa0");
});
pools("slick","oil industrial_lubricant cooking_oil","#343d51","#1c2a39","#c4cacc",()=>{
 trail(teal,10,18,13,20,18,20,22,15);trail(pink,14,14,18,16,22,14)
})
pools("foam","soapy_water",slate,deep,cold,()=>{
 for(let [x,y] of [[10,18],[15,11],[22,16],[17,21]]){oval(x,y,2,2,blue+"db");oval(x,y,1,1,slate);dash(x-1,y-1,2,cold)}
})
pools("fuel","fuel sticky_fuel","#ac5738","#612e38","#ffbc63",()=>{
 trail(bark,10,18,14,20,17,20,22,14)
 trail(amber,12,18,16,18,21,14)
})
pools("acid","acid","#79af4f","#29462f","#e1f797",()=>{
 for(const [x,y,size] of [[10,10,2],[17,16,3],[20,6,2],[24,14,1]]){
  oval(x,y,size+1,size+1,"#305536")
  oval(x,y,size,size,"#dcf58d")
  oval(x,y,Math.max(1,size-1),Math.max(1,size-1),leaf)
  dash(x-1,y-size,2,bone)
 }
 dash(10,20,4,lichen);dash(20,18,4,moss)
})
pools("bile","bile","#bb6571","#5e3946","#ffd1bb",()=>{
 for(const [x,y] of [[14,16],[9,20],[18,22],[21,17],[25,7],[7,8],[11,5]])oval(x,y,1,1,wine)
 dash(15,18,4,pink)
})
pools("sap","sap","#ba7146",bark,gold,()=>{
 trail(amber,9,18,15,16,20,18,23,13);dash(15,18,3,gold)
})
pools("slime","slime","#639872","#244446","#b4df9a",()=>{
 trail(moss,8,18,12,18,16,16,21,16);dash(16,19,5,leaf)
})
pools("sludge","sludge","#55525b","#262532","#a19787",()=>{
 for(const [x,y] of [[7,19],[14,17],[19,13],[21,20]]){oval(x,y,3,1,"#393541");dash(x-1,y-1,3,"#918474")}
})

// Field fragments remain low and irregular. Their silhouette differs from
// outlined pickup icons, even when the material itself is the same.
for(const [suffix,c,s,h] of [
 ["flesh","#a94243","#562f38","#dd7864"],
 ["veggy",pine,"#253e32",moss],
 ["insect","#8a8848","#384733","#d8b961"],
 ["invertebrate","#9a858d","#464756","#dbbbac"]
]){
 if(suffix!=="flesh")frames("stain_"+suffix,"blood_"+suffix,2,0,i=>{
  for(const [x,y,rx,ry] of [[10,18,6,4],[17,15,5,6],[21,11,3,3],[22,21,3,2],[5,9,2,1],[8,25,1,2],[27,15,2,1]]){
   const u=i?31-x:x
   oval(u,y,rx,ry,s+"cc");oval(u,y-1,rx-1,Math.max(1,ry-1),c+"aa")
   dash(u-1,y-1,2,h+"bc")
  }
 })
 frames("gibs_"+suffix,"gibs_"+suffix,2,0,i=>{
  for(const [x,y,n] of [[6,13,1],[13,18,4],[20,10,3],[22,21,2],[7,24,2],[13,6,1],[27,14,1]]){
   const u=i?31-x:x
   oval(u,y,n+2,n,s+"bb")
   poly(s,u-n,y-n,u+n,y-n-1,u+n+1,y,u-1,y+n)
   poly(c,u-n,y-n,u+n-1,y-n-1,u+1,y,u-n,y+1)
   dash(u-n,y-n,n+1,h)
  }
 })
}
connected("web","web",arms=>{
 const points=[[4,5],[16,arms.includes("n")?0:5],[27,4],[arms.includes("e")?31:26,16],[27,26],[15,arms.includes("s")?31:26],[4,28],[arms.includes("w")?0:6,15]]
 for(let [x,y] of points)line(15,16,x,y,silver+"c0")
 for(let inset of [0.34,0.67])for(let i=0;i<points.length;i++){
  const lerp=([x,y])=>[15+(x-15)*inset,16+(y-16)*inset]
  let [x,y]=lerp(points[i]),[u,v]=lerp(points[(i+1)%8])
  trail(cold+"ac",x,y,(x+u+15)/3,(y+v+16)/3,u,v)
 }
 dash(14,15,3,cold)
 // Equal two-pixel join at the cell boundary.
 for(let arm of arms) {
   if(arm==="n"||arm==="s")dash(15,arm==="n"?0:31,2,blue)
   else r(arm==="w"?0:31,15,1,2,blue)
 }
})
// Shape changes are a short idle loop. Frame zero is the complete still image.
function flame(i,shadow,edge,body,hot) {
 let dx=[0,1,0,-1][i],dy=[0,2,1,-1][i]
 poly(shadow,7,25,4,17,7,18,9,9+dy,12,13,17+dx,2+dy,21,16,25,10,28,20,24,26,17,29,10,28)
 poly(edge,8,24,5,19,8,20,10,12+dy,12,16,17+dx,4+dy,20,19,25,13,27,20,23,25,17,28,11,27)
 poly(body,10,25,9,17+dx,12,20,16+dx,9+dy,19,22,23,17-dx,22,24,17,27)
 poly(hot,13,25,16+dx,17+dy,20,25,16,27)
 r(6-dx,8+dy,2,2,body)
 dash(22+dx,5-dy,2,edge)
}
frames("fire","fire fire_vent flame_burst",4,8,i=>flame(i,"#762d35",red,amber,bone))
frames("plasma","plasma",4,10,i=>flame(i,"#512e50",pink,"#e892e4",cold))
frames("arc","electricity",4,7,i=>{
 const a=[0,2,1,-2][i]
 const b=[0,-1,-2,1][i]
 const bolt=[18+a,3,10+b,17,18+a,15,12+b,28,24+a,11,16+b,13]
 poly(deep,...bolt);poly(sky,18+a,4,11+b,16,19+a,14,13+b,26,23+a,12,15+b,14)
 line(17+a,7,13+b,15,blue,2);line(13+b,15,20+a,13,blue,2);line(20+a,13,14+b,24,blue,2);trail(cold,17+a,7,13+b,15,20+a,13,14+b,24)
 trail(blue,2,10+a,7,12,5+b,14,11,16)
 trail(teal,17,21,23,22+b,23,19,29,23+b)
 dash(6+b,22,3,cold);dash(22+a,7,2,blue)
})

// The stationary silhouette joins neighboring clouds. Only the interior wisps
// animate, so staggered frames never open seams at the tile boundary.
function cloudFootprint(arms, lobes, shadow, face) {
    function depth(x, y) {
        let d = -Infinity;
        for (const [cx, cy, rx, ry] of lobes) {
            d = Math.max(d, (1 - Math.hypot((x - cx) / rx, (y - cy) / ry)) * ry);
        }
        const dx = Math.abs(x - 15.5), dy = Math.abs(y - 15.5);
        if ((arms.includes("n") && y < 16) || (arms.includes("s") && y >= 16)) {
            d = Math.max(d, 16.5 - dx + Math.min(4, 15.5 - dy) * 0.35);
        }
        if ((arms.includes("w") && x < 16) || (arms.includes("e") && x >= 16)) {
            d = Math.max(d, 16.5 - dy + Math.min(4, 15.5 - dx) * 0.35);
        }
        // Carry the interior through shared corners. Otherwise four
        // adjacent tiles punch a regularly spaced hole in dense fog.
        if (arms.includes(x < 16 ? "w" : "e") && arms.includes(y < 16 ? "n" : "s")) {
            d = Math.max(d, 6);
        }
        // Fade at a free edge. At a connected edge the same band continues
        // inside the neighboring tile in either orientation.
        if (!arms.includes("w")) d = Math.min(d, x * 0.9 - 0.4);
        if (!arms.includes("e")) d = Math.min(d, (31 - x) * 0.9 - 0.4);
        if (!arms.includes("n")) d = Math.min(d, y * 0.9 - 0.4);
        if (!arms.includes("s")) d = Math.min(d, (31 - y) * 0.9 - 0.4);
        return d;
    }
    for (let y = 0; y < 32; y++) {
        for (let x = 0; x < 32; x++) {
            const d = depth(x, y);
            if (d < 0) continue;
            const step = ((x * 7 + y * 13) % 9) < 3 ? 0.5 : 0;
            if (d + step < 1.4) grid[y][x] = shadow + "29";
            else if (d + step < 2.8) grid[y][x] = face + "38";
            else if (d < 5.5) grid[y][x] = face + "58";
            else grid[y][x] = face + "79";
        }
    }
}
for(const [kind,ids,c,s,h] of [
 ["smoke","smoke smoke_vent","#536370","#222e3a","#93a6a9"],
 ["toxic","toxic_gas gas_vent","#84ae62","#2a5039","#d2ec85"],
 ["irritant","tear_gas insecticidal_gas fungicidal_gas","#a7afa0","#4b6359","#edefb3"],
 ["fungal","fungal_haze fungal_burst fungal_dust","#6ea7a9","#315663","#b1efe1"],
 ["nuclear","nuke_gas","#c6b15f","#756635","#e8fc97"],
 ["swamp","swamp_gas","#748253","#374935","#b4c283"],
 ["sedative","relax_gas","#b8759c","#523650","#f5b2be"],
 ["pollen","pollen_triffid","#9ebc6a","#607440","#dfdb64"],
 ["tindalos","tindalos_gas","#6e6087","#3d3757","#ffa9d7"],
 ["burning","incendiary","#ae6346","#6d3d39","#ffae6b"]
])connected(kind, ids, (arms, i) => {
 const u=[0,1,0,-1][i],v=[0,1,2,1][i]
 cloudFootprint(arms, [[10, 19, 9, 8], [20, 18, 10, 9], [13, 12, 8, 6], [18, 9, 6, 6]], s, c);
 for (const [x, y, w] of [[6, 15, 8], [16, 10, 7], [17, 21, 8]]) {
    trail(h + "8a", x + u, y + 1 - v, x + u + 2, y - v, x + u + w, y - v);
 }
 switch(kind){
  case "smoke":trail(s+"be",6,20,9,18,15,18,17,20,14,22);dash(19,9-v,3,h+"bd");break
  case "toxic":
   for(let [x,y] of [[9,16],[20,12],[18,22]]){oval(x+u,y-v,2,2,s);dash(x-1+u,y-1-v,3,h)}
   break
  case "irritant":for(let j=0;j<3;j++)dash(5+j*4+u,16+j*3-v,10,h+"da");break
  case "fungal":
   for(let [x,y] of [[9,8],[5,14],[23,21],[13,20],[19,11]]){oval(x+u,y-v,2,2,s);r(x-1+u,y-1-v,2,2,h)}
   break
  case "nuclear":for(let x of [8,15,22])trail(h,x+u,20-v,x+u+3,17-v,x+u,14-v);break
  case "swamp":trail(h,5,18,9,15-v,12,19,18,17,21,21,26,17);break
  case "sedative":for(let y of [15,19])trail(h,8+u,y-v,12+u,y-v-2,20+u,y-v,24+u,y-v-2);break
  case "pollen":for(let x of [5,9,16,21,25])r(x-u,10-v+x%6*2,2,2,h);break
  case "tindalos":trail(h,9,20,17-u,15,13,11,22,9-v);break
  case "burning":for(let x of [5,10,15,21,26])line(x,21-v-x%4,x+u,16-v-x%4,h,2);break
 }
}, 4, 16);
connected("fog", "fog fog_kraken", (arms, i) => {
    cloudFootprint(arms, [[11, 13, 10, 5], [21, 16, 9, 6], [13, 20, 11, 5]], slate, silver);
    for (const [x, y, w] of [[7, 11, 5], [16, 12, 6], [9, 18, 7], [17, 21, 5]]) {
        trail(cold + "80", x + i - 1, y + 1, x + i + 1, y, x + i + w, y);
    }
}, 3, 18);
frames("wisp","cigsmoke weedsmoke bluntsmoke cracksmoke methsmoke hot_air_sauna",3,16,i=>{
 for(let x of [7,14,21])trail(silver+"ab",x,23,x+3,19-i,x,14,x+3-i,9,x+1,6)
})
frames("swarm","bees",3,11,i=>{
 for(let [x,y] of [[4,13],[14,7],[8,24],[22,11],[15,17],[24,23]]){
  x+=[-1,1,0][(i+x)%3];y+=[0,2,-1][(i+y)%3]
  oval(x,y,3,2,ink);r(x-2,y-1,2,2,gold);dash(x+1,y,2,amber);r(x-1,y-3,3,2,silver)
 }
})

// The laser and spotlight inherit from plasma. Supply separate shapes so
// neither inherits the flame silhouette. These are light sources in game.
frames("laser","laser",2,0,i=>{
  line(15,6,15,24,sky,2);dash(8,15,16,sky)
  r(14,12-i,4,7+i,blue);r(15,14,2,3,cold)
})
frames("spot","spotlight",2,0,i=>{
  for(let d of [-1,1]){
   dash(9,15+d*8,13,bone+"c4")
   for(let k=1;k<5;k++)r(15+d*(6+k),7+k,1,17-k*2, k<4 ? bone+"38":bone+"cc")
  }
  r(15,14,2,2+i,bone)
})
frames("flash","dazzling",2,0,i=>{
  for(let x of [-1,1])for(let y of [-1,1])line(15+x*3,15+y*3,15+x*8,15+y*8,amber,2)
  poly(gold,15,2+i,18,13,28,15,18,18,15,28-i,13,18,2,15,13,13)
  r(13,13,5,5,bone)
})
frames("sparks","gas_remover",2,0,i=>{
 for(const [x,y] of [[9,9],[21,11],[15,20],[23,24],[6,19]]){dash(x-2,y+i,5,blue);r(x,y-2+i,1,5,cold)}
})
frames("static","physical_static",3,0,i=>{
 for(let y=0;y<9;y++){
  const x=4+((i+3)*5+y*7)%13
  dash(x,6+y*2,11,pink);dash(x-2,7+y*2,8,plum)
 }
})
frames("rift","tindalos_rift",2,0,i=>{
 trail(ink,6,22,15,14,10,9,22+i,3,19,13,24,17,12,27,14,17,6,22)
 trail(pink,7,21,16,14,11,9,22+i,4,18,14,23,17,12,26)
})
frames("vortex","fatigue",2,0,i=>{
 const pts=[15,22,9,18,11,12,17,10,20,15,16,17,15,14]
 trail(ink,...pts);trail(pink,18,25,9,23,5,15,10,6,19+i,5,25,12,23,19,16,21,11,17,15,13)
 r(13,14,4,4,deep)
})
frames("mortar","foamcrete",2,0,i=>{
 for(let [x,y] of [[10,16],[20,16],[15,12],[18,20],[8,21],[24,12]]){
  oval(x+i,y,6,4,metal);oval(x+i,y-1,5,3,silver);dash(x-2,y-3,3,cold)
 }
})
writeFileSync(new URL("entries.json",out),JSON.stringify(entries,null,2)+"\n")
const cols=8
const proof=blank(cols*32,Math.ceil(samples.length/cols)*32,deep)
for(const [n,key] of samples.entries()){
 const sprite=art.get(key)
 for(let y=0;y<32;y++)for(let x=0;x<32;x++){
  const base=(n+Math.floor(n/cols))%2===0?"#2b4951":"#44585d"
  proof[Math.floor(n/cols)*32+y][(n%cols)*32+x]=blend(base,sprite[y][x])
 }
}
png(new URL("./hazards.png",import.meta.url),proof,4)
console.log(entries.length,"designs",art.size,"images",entries.flatMap(e=>e.id).length,"names")
