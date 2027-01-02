// Dusk, 32px. Run from the checkout root.
import { mkdirSync, writeFileSync, readFileSync } from "node:fs";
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
const stem='edge';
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
// Blade families use separate silhouettes for grip, guard, edge and point.
function edge(ids,shape,hilt=wood,metal=steel,shine=cold){
 const sword=['sword','saber','foil','katana','long','cutlass','bone','machete','wood'].includes(shape);
 const curve=['katana','cutlass','saber','kukri'].includes(shape);
 const short=['small','shiv','tool','scalpel'].includes(shape);
 const guard=['sword','saber','cutlass','katana','foil','long','dagger','tanto'].includes(shape);
 const fat=['bone','cleaver','kukri','machete'].includes(shape);
 function blade(held){
  const w=shape==='foil'||shape==='scalpel'?0:fat?4:shape==='sword'||shape==='long'?3:shape==='katana'||short?1:2;
  const x=held?20:sword?10:13,y=held?15:sword?19:16;
  const len=held?sword?12:short?5:8:sword?16:short?8:12;
  const dx=held?(fat?5:Math.min(8,len)):fat?len-2:len;
  const dy=curve&&(!held||!sword)?len-2:len;
  const cut=shape==='cleaver'||shape==='machete'||shape==='bone'||shape==='tanto';
  const h=held?(sword&&shape!=="foil"?9:5):7;
  const p=(i,j=0)=>[x+Math.round(dx*i/len)+j-(curve?Math.round(1.9*Math.sin(Math.PI*i/len)):0),y-Math.round(dy*i/len)+j];
  bevel(x-h,y+h,x-1,y+1,5,hilt,hilt===ink?slate:amber);
  if(shape==='shiv')ticks(x-h+1,y+h+2,3,silver);
  if(shape==='tool')r(x-h+3,y+h,2,2,bone);
  if(sword||guard)r(x-h,y+h+2,3,2,gold);
  for(let j=0;j<2;j++){
    for(let i=0;i<=len;i++){
      let u=w;
      if(fat&&i<len*.3)u-=2;
      if(!cut&&i>len*.62)u=Math.round(u*(len-i)/(len*.38));
      if(cut&&i===len&&shape==='tanto')u=0;
      if(held&&fat)u=Math.min(u,3);
      const [px,py]=p(i);
      if(!j){line(px-1,py-1,px+u,py+u,ink,3);continue}
      line(px,py,px+u,py+u,metal,2);
      r(px+u+1,py+u,1,2,shine);
      if(i>1&&i<len-1){const [hx,hy]=p(i-1);r(hx+u+1,hy+u,1,2,shine)}
      if(shape==='shiv'&&i%3===0)r(px+2,py+1,2,1,blue);
    }
  }
  if(w>0)for(let i=1;i<len;i++){
    let u=w;
    if(fat&&i<len*.3)u-=2;
    if(!cut&&i>len*.62)u=Math.round(u*(len-i)/(len*.38));
    if(cut&&i===len&&shape==='tanto')u=0;
    if(held&&fat)u=Math.min(u,3);
    const [tx,ty]=p(i,u);
    r(tx+1,ty,1,2,shine);
  }
  if(guard||shape==='trench'){
    bevel(x-3,y-3,x+4,y+4,3,shape==='foil'?silver:gold);
    if(shape==='cutlass'||shape==='saber'||shape==='trench'){
      trail(ink,x+5,y+4,x+5,y+7,x-1,y+10,x-5,y+10);
      trail(amber,x+4,y+4,x+4,y+7,x-1,y+9,x-4,y+9)}
    if(shape==='foil')rim(x+2,y+2,3,3,steel);
  }
  if(shape==='cleaver'){const [a,b]=p(len-2);r(a+1,b+1,2,2,ink)}
  if(shape==="survivor")ticks(x+1,y-2,3,ink);
  if(shape==="hook")line(x+dx-2,y-dy,x+dx-1,y-dy+4,slate,2);
 }
 loose(ids,()=>blade(false),()=>blade(true));
}
edge('switchblade','small',slate);
edge('knife_swissarmy','tool',cherry);
edge('knife_rambo knife_combat_mod','survivor',iron);
edge('knife_trench','trench',pine);
edge('diveknife','short',amber);
edge('knife_rm42 knife_carbon','survivor',slate,iron,blue);
edge('knife_heat','survivor',cherry,iron,red);
edge('knife_meat_cleaver knife_vegetable_cleaver','cleaver');
edge('knife_carving knife_bread','knife',oak);
edge('base_kitchen_knife knife_paring','small',wood);
edge('kukri','kukri',oak);
edge('glass_shiv','shiv',slate,teal,blue);
edge('resin_knife','shiv',oak,pine,lichen);
edge('makeshift_knife knife_baselard','shiv',rust);
edge('primitive_knife bone_knife','shiv',wood,moss,bone);
edge('knife_stinger knife_tooth','hook',pine,slate,lichen);
edge('copper_knife','small',oak,rust,gold);
edge('honey_scraper','cleaver',gold);
edge('scalpel','scalpel',teal);
edge('throwing_knife','dagger',slate);
edge('machete','machete',pine);
edge('makeshift_machete','machete',rust,slate);
edge('survivor_machete','machete',iron,silver);
edge('katana nodachi','katana',iron);
edge('katana_inferior nodachi_inferior','katana',rust,slate,silver);
edge('katana_fake nodachi_fake','katana',plum,slate,silver);
edge('cavalry_sabre fencing_sabre','saber',oak);
edge('cavalry_sabre_fake fencing_sabre_sharpened','saber',iron);
edge('cutlass scimitar dao','cutlass',rust);
edge('cutlass_inferior scimitar_inferior','cutlass',oak,slate);
edge('scimitar_fake','cutlass',pine,iron);
edge('rapier estoc','foil',iron);
edge('rapier_fake estoc_fake estoc_inferior','foil',wood);
edge('fencing_foil fencing_epee fencing_epee_sharpened fencing_foil_sharpened','foil',silver,silver,blue);
edge('longsword zweihander','long',rust);
edge('longsword_inferior zweihander_inferior','long',slate,iron);
edge('longsword_fake zweihander_fake','long',plum,silver);
edge('arming_sword broadsword jian','sword',oak);
edge('arming_sword_inferior broadsword_inferior jian_inferior','sword',slate,iron);
edge('arming_sword_fake broadsword_fake jian_fake','sword',pine);
edge('sword_carbon broadsword_carbon greatsword_carbon','long',iron,iron,teal);
edge('sword_bone','bone',oak,moss,bone);
edge('bokken bokken_inferior bokken_fake sword_wood','wood',oak,wood,gold);
edge('tanto wakizashi','tanto',iron);
edge('tanto_inferior wakizashi_inferior','tanto',oak);
edge('tanto_fake wakizashi_fake','tanto',plum);
edge('kris kris_fake dagger_medieval','dagger',rust);
edge('dagger_bronze','dagger',iron,rust,gold);
edge('sword_bayonet sword_bayonet_mod','dagger',pine,iron,silver);
edge('sharp_toothbrush','shiv',blue,slate,silver);

// Ground views reserve nearly the full tile for two-handed tools.
function longToolGround(type) {
    bevel(2, 28, 22, 7, 4, wood, amber);
    switch (type) {
        case "sledge":
            bevel(16, 3, 27, 14, 8, iron, silver);
            line(17, 5, 26, 14, steel, 2);
            bevel(2, 28, 7, 23, 4, slate, silver);
            break;
        case "pick":
            poly(ink, 10, 6, 17, 4, 23, 6, 28, 12, 30, 20, 25, 13, 21, 10, 16, 8);
            poly(steel, 11, 6, 17, 5, 22, 7, 27, 12, 29, 18, 25, 12, 20, 9, 16, 7);
            trail(silver, 12, 6, 17, 5, 22, 7, 26, 11, 28, 16);
            break;
        case "shovel":
            trail(ink, 1, 23, 7, 23, 7, 30, 1, 23);
            trail(silver, 2, 24, 6, 24, 6, 29, 2, 24);
            poly(ink, 18, 9, 22, 4, 28, 2, 30, 4, 30, 9, 24, 15);
            poly(steel, 19, 9, 23, 5, 28, 3, 29, 4, 29, 8, 24, 14);
            trail(silver, 19, 9, 23, 5, 28, 3, 29, 4, 29, 8);
            line(20, 11, 24, 7, iron, 2);
            break;
        case "hoe":
            bevel(21, 9, 24, 6, 4, iron, silver);
            trail(ink, 23, 5, 26, 8, 27, 14);
            trail(steel, 23, 6, 25, 8, 26, 14);
            poly(ink, 21, 12, 28, 12, 31, 19, 18, 19);
            poly(steel, 22, 13, 27, 13, 29, 18, 20, 18);
            dash(20, 18, 10, silver);
            r(24, 13, 3, 2, iron);
            break;
    }
}

// Heads are drawn at the tip of a shaft. Keep the other hand and the face unobstructed.
function shaft(ids,type,coat=wood,head=steel,glint=cold,sz=0){
 const draw=(held)=>{
  const x=held?23:21,y=held?10:8;
  const n=held?(sz<0?7:sz>0?16:12):sz<0?12:17;
  const i=x-n,j=y+n;
  bevel(i-1,j-2,x,y-1,4,coat,coat===wood?amber:coat===oak?wood:silver);
  if(sz>=0){
   line(i,j-1,i+4,j-5,ink,3);
   line(i+1,j,i+5,j-4,coat===wood?rust:coat,2);
   dash(i,j+2,3,head);
  }
  at(x,y,()=>{
    const diag=(a,b,c,d,n=5)=>bevel(a,b,c,d,n,head,glint);
    switch(type){
    case 'sledge':case 'hammer':case 'club':
      diag(-7,-7,2,2,type==='sledge'?7:type==='club'?6:5);
      if(type!=="club"){line(-2,-1,0,1,iron,3);dash(-1,0,2,glint)}
      if(type==="hammer")trail(glint,4,4,4,7,2,9);
      break;
    case 'shovel':case 'trowel':case 'hoe':{
      if(type==='hoe'){diag(-3,-4,4,3,4);tile(3,3,5,6,head);dash(4,7,3,glint);break}
      const f=type==="trowel"?1:0;
      poly(ink,-6+f,0,0,-6+f,6,-6,6,0,0,6-f);
      poly(head,-4+f,0,1,-5+f,5,-5,5,0,0,5-f);
      trail(glint,-3+f,0,1,-4+f,4,-4);
      line(-1,1,2,-2,iron);line(0,2,3,-1,glint);
      if(type==="shovel"&&!held){tile(-n-2,n-3,7,6,iron);r(-n,n-2,4,3,deep);dash(-n,n-1,3,silver)}
      break}
    case 'axe':case 'battle':case 'pick':case 'pry':{
      diag(-4,-4,3,3,4);
      if(type==="pick"||type==="pry"){
        bevel(-8,-3,-3,-4,3,head);trail(glint,-8,-2,-4,-3,0,0);
        if(type==="pick"){bevel(4,4,4,9,3,head);trail(glint,4,4,5,7,5,9)}
        else {line(3,2,3,7,iron,3);dash(4,6,2,glint)}
      }else{
        poly(ink,-3,0,3,0,7,0,6,6,2,10,-1,6);
        poly(head,-1,1,6,1,5,6,2,9,0,5);
        trail(glint,5,1,5,4,2,8);
        if(type==="battle"){
          poly(ink,-1,-1,-8,-1,-9,-4,-5,-7,0,-7);
          poly(head,-2,-2,-7,-2,-8,-4,-5,-6,-1,-6);dash(-6,-5,4,glint)}
      }break}
    case 'spike':case 'fork':case 'glaive':case 'stone':{
      if(type==="fork"){
        for(let b of [-3,0,3]){line(-1+b,1+b,3+b,-3+b,ink,2);line(-1+b,1+b,3+b,-3+b,glint)}
        diag(-4,-2,2,4,3);
      }else{
        const thick=type==="glaive"?5:3;
        poly(ink,-4,1,0,-thick,6,-6,thick,0,-1,5);
        poly(head,-2,1,1,-thick+1,5,-5,thick-1,0,-1,4);
        line(-1,1,4,-4,glint);line(-3,2,-1,4,oak,2);
        if(type==="stone")ticks(-5,4,3,silver);
        if(type==="glaive"){trail(glint,-4,0,0,-4,5,-5);line(-5,-1,1,5,amber)}
      }break}
    case 'bat':case 'nails':case 'wire':
      diag(-8,3,-1,-4,6);
      if(type==="nails"||type==="wire"){
        for(let a of [0,3,6]){line(-9+a,4-a,-4+a,9-a,ink,2);line(-8+a,4-a,-3+a,9-a,silver)}
        if(type==="wire")line(-7,9,2,-1,glint)
      }break;
    case 'mace':case 'spiked':
      if(type==='spiked'){diag(-7,-7,4,4,3);dash(-7,0,13,silver)}
      rim(0,0,5,5,head,glint);tile(-2,-2,5,5,iron);dash(-1,-1,3,silver);break;
    case 'cane':case 'golf':case 'stick':
      if(type==="cane"){diag(-1,-2,3,2,4);line(5,5,3,7,head,2)}
      else if(type==="golf")diag(0,-2,4,-2,5);
      else diag(-1,-1,4,4,4);
      break;
    case 'tonfa':case 'stun':case 'shock':
      diag(-6,4,0,-2,4);bevel(-4,2,-7,-1,4,coat,silver);
      if(type!=='tonfa'){dash(0,0,3,red);dash(-2,2,3,gold)}
      if(type==='shock')trail(blue,0,-3,2,-6,2,-3,6,-5);
      break;
    case 'clubwood':case 'cudgel':case 'sock':
      if(type==="sock"){rim(0,1,5,4,head);dash(-5,4,4,iron)}
      else {diag(-6,1,-1,-4,type==="clubwood"?7:5);dash(0,-2,3,glint)}
      break;
    case 'crowbar':case 'claw':
      diag(-3,0,0,-3,4);
      bevel(0,-3,5,-3,4,head,glint);line(6,-1,4,3,head,2);
      if(type==='claw')dash(3,3,3,cold);
      break;
    }
  });
 };
 const standardLongTool = ["shovel", "hoe", "pickaxe", "hammer_sledge hammer_sledge_engineer"].includes(ids);
 loose(ids, standardLongTool ? () => longToolGround(type) : () => draw(false), () => draw(true));
}
shaft('shovel','shovel');
shaft('shovel_short e_tool','shovel',pine,iron,teal,-1);
shaft('primitive_shovel','shovel',wood,slate,lichen);
shaft('g_shovel','trowel',rust,silver,cold,-1);
shaft('hoe','hoe');
shaft('hammer_sledge hammer_sledge_engineer','sledge',wood,iron,silver);
shaft('hammer_sledge_short','sledge',rust,steel,cold,-1);
shaft('hammer_sledge_heavy','sledge',slate,iron,amber);
shaft('makeshift_hammer primitive_hammer','hammer',oak,slate,silver,-1);
shaft('hammer_bronze','hammer',wood,rust,gold,-1);
shaft('warhammer lucern_hammer lucern_hammerfake','hammer',oak,iron,teal);
shaft('pickaxe','pick');
shaft('propick_alpha propick_beta propick_charlie','pick',oak,slate,silver,-1);
shaft('iceaxe','pick',rust,silver,blue,-1);
shaft('halligan','pry',iron,steel,cold);
shaft('claw_bar','claw',cherry,slate,silver,-1);
shaft('makeshift_crowbar','crowbar',slate,iron,silver);
shaft('ax','axe');
shaft('crash_axe','axe',rust,red,silver,-1);
shaft('battleaxe battleaxe_inferior battleaxe_fake bowling_axe','battle',oak,iron,silver);
shaft('halberd halberd_fake makeshift_halberd ji','battle',wood,steel,blue,1);
shaft('primitive_axe tomahawk_primitive primitive_adze','axe',oak,slate,lichen,-1);
shaft('ax_bronze copper_ax','axe',wood,rust,gold);
shaft('tomahawk_copper throwing_axe','axe',oak,rust,gold,-1);
shaft('spear_stone javelin_stone','stone',wood,slate,silver,1);
shaft('spear_wood pointy_stick pointy_stick_long digging_stick pike_wood javelin','spike',oak,wood,amber,1);
shaft('spear_pipe spear_rebar','spike',iron,steel,teal,1);
shaft('spear_knife spear_homemade_halfpike spear_knife_superior spear_spike','spike',wood,silver,cold,1);
shaft('spear_steel spear_carbon spear_survivor pike pike_inferior pike_fake qiang spear_dory javelin_iron','spike',slate,iron,silver,1);
shaft('spear_copper pike_copper javelin_copper','spike',wood,rust,gold,1);
shaft('spear_stinger spear_tooth spear_triffid','spike',pine,moss,lichen,1);
shaft('pitchfork spear_forked','fork',wood,iron,silver,1);
shaft('glaive naginata naginata_fake naginata_inferior','glaive',oak,steel,blue,1);
shaft('bat_metal bat_metal_bolted','bat',iron,steel,silver);
shaft('bwirebat','wire',wood,wood,amber);
shaft('nailbat club_spiked nailboard','nails',oak,wood,gold);
shaft('bat_nerf','bat',teal,red,gold);
shaft('golf_club','golf',steel,silver,blue);
shaft('hockey_stick','stick',wood,oak,bone);
shaft('cane hollow_cane','cane',oak,wood,amber);
shaft('cudgel shillelagh shillelagh_fake shillelagh_weighted','cudgel',oak,wood,amber,-1);
shaft('greatclub_wood','clubwood',wood,oak,amber);
shaft('greatclub_iron','clubwood',iron,slate,silver);
shaft('rock_sock blackjack makeshift_sap','sock',silver,steel,cold,-1);
shaft('mace_bone','club',oak,moss,bone);
shaft('mace mace_inferior mace_fake','mace',wood,steel,silver);
shaft('morningstar morningstar_inferior morningstar_fake','spiked',oak,iron,silver);
shaft('tonfa PR24-extended','tonfa',iron,slate,steel);
shaft('tonfa_wood','tonfa',oak,wood,gold);
shaft('shocktonfa_off','stun',slate,iron,red);
shaft('shocktonfa_on','shock',slate,iron,blue);
for(const [ids,c,h,l] of [['baton PR24-retracted qstaff_retracted',iron,silver,10],['baton-extended',slate,silver,17],['q_staff pool_cue i_staff qstaff_extended',wood,amber,22],['cu_pipe',rust,amber,17],['l-stick',teal,silver,10],['l-stick_on',amber,gold,10],['2x4',wood,gold,21],['stick_long',oak,amber,21]]){
 const pose=(x,y,n)=>{
   const w=ids==='2x4'?7:4;
   bevel(x,y,x+n,y-n,w,c,h);
   if(ids.startsWith('baton')||ids.startsWith('l-stick')){bevel(x-1,y-1,x+4,y-6,6,iron,slate);dash(x,y+3,3,h)}
 };
 loose(ids,()=>pose(14-Math.floor(l/2),14+Math.floor(l/2),l),()=>{const a=l<15?4:9;pose(20-a,15+a,Math.min(l,a+(ids==='2x4'?4:7)))})
}
for(const [ids,c] of [['knuckle_brass',amber],['knuckle_steel impact_knuckle',silver],['knuckle_nail punch_dagger knuckle_katar katar',steel]]){
 const draw=(x,y,w)=>{for(let i=0;i<4;i++)tile(x+i*w,y-(i%3?1:0),w+1,w+2,c);
  tile(x+1,y+w,4*w-1,3,c);if(c===steel)poly(silver,x+2,y,x+2*w,y-6,x+3*w,y);};
 loose(ids,()=>{draw(6,12,5);for(let i=0;i<4;i++)r(8+5*i,13,2,3,deep);tile(9,19,13,5,c);dash(11,20,9,ink)},()=>draw(18,12,3))
}
loose('bullwhip bullwhip_razor',()=>{
 for(let n=9;n>=4;n-=4){oval(15,15,n,n,ink);oval(15,15,n-1,n-1,wood);oval(15,15,n-2,n-2,oak);oval(15,15,n-3,n-3,deep)}
 strut(16,24,24,16,oak,amber);trail(gold,13,6,17,6,21,8)
},()=>{strut(15,19,22,12,oak,amber);trail(wood,24,13,28,8,30,10,30,21,26,25,29,28)});
loose('tazer',()=>{panel(9,10,14,16,iron,teal,deep);for(const x of [11,18])tile(x,6,3,6,silver);dash(13,14,6,red);dash(13,16,6,gold)},()=>{panel(20,12,9,7,iron,teal,deep);dash(28,13,3,cold);dash(28,17,3,cold);dash(24,14,2,red)});
loose('shuriken',()=>{for(const s of [-1,1]){poly(ink,16,16,16+s*12,16,16+s*3,16+s*5,16,16+s*12,16-s*4,16+s*2);poly(steel,16,16,16+s*10,16,16+s*3,16+s*4,16,16+s*10,16-s*3,16+s*2)}rim(16,16,4,4,silver);oval(16,16,2,2,ink)});

finish(14);
