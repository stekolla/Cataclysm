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
const stem='boundaries';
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
    const {dir}=info;
    const fg=Array.isArray(info.fg)?info.fg[0]:info.fg; // Use the south-facing view for derived art.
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
const earth='land_dirt_0',floor='dusk_t_floor_02',cement='dusk_t_concrete_00',water='land_water_dp_0'
const ids=s=>s.split(' ').map(k=>'t_'+k)
function same(s,k){tiles.push({...db['t_'+k][1],id:ids(s)})}
function terrain(s,bg,fn){add(ids(s),fn,{bg})}
function copy(s,k,fn){
 const e=db['t_'+k][1]
 terrain(s,e.bg,()=>{grid=stock('t_'+k);fn()})
}
same('water_cube','water_dp')
same('junk_floor_noroof','scrap_floor')
same('bulkhead_roof','metal_floor')
same('deck_coating_no_roof_w','linoleum_white')
same('floor_primitive','dirtfloor')
same('mdoor_lab_frame m_frame','door_frame')
same('secretdoor_metal_o','door_metal_o')
same('door_window_o','door_o')
same('door_glass_frosted_lab_o','door_glass_o')
same('palisade_gate_o','privacy_fencegate_o')
same('palisade_gate','privacy_fencegate_c')
same('palisade fortification_wood_underwater','wall_log')
same('wall_wattle','wall_wood')
same('scrap_wall junk_wall','wall_metal')
same('junk_palisade','privacy_fence')
same('drystone_wall fortification_drystone','rock_wall')
same('wall_rammed_earth wall_dirt','adobe_brick_wall')
same('chainfence_posts chickenwire_fence_post','little_column')
same('support_l','column')
same('support_s','little_column')
same('junk_door_o','door_metal_o')
same('door_metal_bulkhead_o_underwater','door_metal_o')
same('tacoma_fence_loose_brace','chainfence')
for(const [s,m,l] of [['dock_deep sh_bridge riverbridge_dp',wood,tan],['pontoon_dp',steel,teal],['dock_deep_frame',oak,tan],['metal_dock_deep_frame',iron,silver]]){
 terrain(s,water,()=>{
  for(let x of [2,24])panel(x,-2,6,36,m,l,deep)
  for(let y=1;y<32;y+=s.endsWith('frame')?24:6){
    tab(-2,y,36,m,l);dash(4,y+1,2,ink);dash(26,y+1,2,ink)
    if(!s.endsWith('frame'))dash(0,y+4,32,m)
  }
 })
}
terrain('floating_plastic',water,()=>{for(let n=0;n<15;n++)panel((n*11)%27,(n*7)%26,7,6,[teal,wood,ceramic,rust][n%4],silver,iron)})
terrain('pd_border',cement,()=>{r(0,0,32,32,deep);for(let n=1;n<32;n+=5)trail(n%2?teal:grape,n,0,n-2,11,n+2,17,n,31)})
copy('door_boarded_damaged_peep','door_boarded',()=>{trail(ink,18,4,14,11,19,13,13,25);rim(16,11,3,3,iron)})
copy('door_window_c','door_c',()=>{panel(10,7,12,9,teal,cold,iron);line(12,12,16,8,blue)})
copy('junk_door_c','door_metal_c',()=>{tab(8,7,12,rust);tile(15,15,9,8,iron);eyelet(17,17)})
copy('door_glass_frosted_lab_c','door_glass_c',()=>{panel(10,6,12,18,silver,cold,teal);striped(11,8,8,11,blue)})
copy('door_metal_bulkhead_c_underwater','door_metal_c',()=>{metalDisk(16,16,7);dash(11,16,11,amber);r(16,11,1,11,amber)})
for(const kind of ['lab','bulkhead','peephole','bars'])copy(kind==='lab'?'door_metal_welded door_metal_welded_lab':'door_metal_welded_'+kind,'door_metal_c',()=>{
 if(kind==='bars')hatch(9,6,15,18,ink)
 if(kind==='peephole')rim(16,8,3,3,deep)
 if(kind==='bulkhead')metalDisk(16,15,7)
 tile(5,13,22,5,rust);dash(7,14,18,amber);for(let x of [6,12,18,24])eyelet(x,15,cold)
})
for(let [s,k] of [['window_taped window_no_curtains_taped window_alarm_taped window_domestic_taped','window'],['window_empty_taped window_empty_domestic_taped','window_empty']]){
 copy(s,k,()=>{for(let n of [0,1]){line(7,10+n,24,21+n,tan);line(7,21+n,24,10+n,tan)}})
}
terrain('wall_glass_taped wall_glass_alarm_taped','dusk_t_wall_glass_00',()=>{line(6,10,25,20,tan,2);line(6,20,25,10,tan,2)})
copy('window_enhanced window_enhanced_noglass window_reinforced_noglass','window_boarded',()=>{for(let x of [7,21])beam(x,6,5,21)})
terrain('porthole_underwater','site_t_metal_floor',()=>{metalDisk(16,16,11);oval(16,16,6,6,teal);line(12,16,16,12,cold)})
terrain('fence_post',earth,()=>{panel(12,7,8,18,wood,tan,oak);tab(11,6,10,wood,tan)})
terrain('bars portcullis',cement,()=>{for(let x=1;x<32;x+=6)panel(x,4,4,24,steel,silver,iron);for(let y of [7,22])tab(-2,y,36,slate)})
terrain('reb_cage ov_reb_cage ov_smreb_cage strconc_floor_halfway',cement,()=>{for(let n=3;n<32;n+=6){r(n,0,2,32,iron);dash(0,n,32,ink);dash(0,n+1,32,steel)}})
for(let [s,c]of [['fence_wire',silver],['fence_barbed',steel],['fence_rope',tan]]){
 const e=structuredClone(db.t_chainfence[1])
 const names=new Map()
 function strand(f){
  if(Array.isArray(f))return f.map(strand)
  if(names.has(f))return names.get(f)
  const n=Number(f.slice(-2))
  add('tmp'+s+n,()=>{
    for(let [b,x,y] of [[1,16,31],[2,31,16],[4,0,16],[8,16,0]])if(n&b){
       line(16,16,x,y,ink,3);line(16,16,x,y,c)
       if(s==='fence_barbed'){const a=(16+x)>>1,v=(16+y)>>1;line(a-2,v-2,a+2,v+2,silver);line(a-2,v+2,a+2,v-2,iron)}
    }
    panel(13,11,6,11,s==='fence_rope'?oak:steel2,c,deep)
  })
  const fg=tiles.pop().fg;names.set(f,fg);return fg
 }
 for(let part of [e,...e.additional_tiles]){part.fg=strand(part.fg);part.bg=earth}
 e.id='t_'+s;tiles.push(e)
}
for(const [s,c,h]of [['wall_half wall_paintable_half wall_half_domestic wall_log_half',wood,tan],['wall_wattle_half',tan,bone],['drystone_wall_half',ash,silver],['sconc_wall_halfway strconc_wall_halfway',steel,silver],['brick_wall_halfway',rust,amber],['adobe_brick_wall_halfway',brass,tan],['scrap_wall_halfway',steel2,steel]]){
 terrain(s,earth,()=>{for(let y of [13,19])for(let x=y===13?0:-5;x<32;x+=11)panel(x,y,11,7,c,h,deep)})
}
for(let damage of ['broken','chipped'])terrain('wall_log_'+damage+' wall_wood_'+damage+(damage==='broken'?' wall_wattle_broken':''),earth,()=>{
 for(let x=0;x<32;x+=6){
   const y=damage==='broken'?9+(x*7)%13:5+(x%4)
   panel(x,y,7,27-y,oak,tan,deep)
 }
 trail(ink,11,8,15,15,13,17,20,26)
})
terrain('column_halfway',cement,()=>{for(let x of [10,16,22])r(x,7,2,16,iron);beam(7,16,19,10)})
terrain('covered_well',earth,()=>{rim(16,16,14,13,ash);rim(16,16,11,10,deep);for(let y of [9,14,19])tab(6,y,21,wood,tan)})
terrain('leanto improvised_shelter',earth,()=>{poly(ink,1,27,12,5,23,4,31,27);poly(pine,13,6,23,5,30,25,21,25);strut(2,25,12,5);strut(12,5,21,25);for(let y of [10,14,18,22])dash(y/2+10,y,9,sage)})
terrain('barndoor palisade_pulley',earth,()=>{panel(12,3,8,25,wood,tan,oak);loop(16,10,7,7,steel,cold);r(9,10,2,16,tan);r(22,10,2,13,wood);tab(20,22,6,brass)})
add('fd_unstable_ground',()=>{trail(ink,4,23,11,17,8,14,17,11,23,6);trail(oak,11,18,19,17,25,22);dash(20,11,3,tan)})

// Keep the visible orientation and state of deployed equipment.
for(const [i,w,y,c] of [['table',30,7,wood],['tourist_table',30,8,sage],['coffee_table',23,13,oak],['bench',30,16,wood]]){
 add('f_'+i+'_flipped',()=>{
   panel(16-w/2,y,w,26-y,c,tan,oak)
   for(let x of [18-w/2,10+w/2]){tile(x,y+3,4,20-y,oak);dash(x+1,y+4,2,tan);tile(x,y+6,4,4,wood)}
   dash(17-w/2,24,w-2,tan)
 })
}
for(const [i,c] of [['CTscan',blue],['MRI',teal],['NMR',sage]])add('f_'+i,()=>{
 panel(2,6,28,19,steel2,cold,deep)
 rim(15,14,11,11,silver,cold);rim(15,14,8,8,c);oval(15,14,5,5,deep)
 if(i!=='NMR')panel(10,17,11,13,i==='MRI'?teal:silver,cold,iron)
 else{tab(7,4,17,slate);hatch(9,20,14,5)}
 pip(26,11,c)
})
for(const [i,c,mode] of [['HPLC',teal,1],['GC',sage,2],['MS',brass,3],['electron_microscope',slate,4],['server',iron,5],['dialysis',blue,6],['ventilator',teal,7],['shaker',silver,8],['autoclave',steel,9],['fume_hood',sage,10]]){
 add('f_'+i,()=>{
   panel(4,mode===5?2:7,24,mode===5?27:21,c,cold,steel2)
   tile(7,11,18,12,deep)
   if(mode===5){for(let y=5;y<=22;y+=5){tab(6,y,20,iron);dash(8,y+2,3,moss);pip(21,y,amber)}}
   if(mode===4){tubing(11,3,10,15,iron,cold,steel2);beam(8,20,16,4)}
   if(mode===9){metalDisk(15,17,10);dash(10,17,11,amber)}
   if(mode===10){r(8,12,16,9,teal);tab(5,9,22,steel);dash(8,20,16,silver)}
   if(mode===8){rim(16,17,8,5,steel);hatch(10,15,12,5,silver)}
   if(mode<=3){for(let n=0;n<mode;n++)tab(8,11+n*4,16,steel2);hatch(9,5,8,4,steel)}
   if(mode===6||mode===7){trail(moss,9,16,12,16,14,13,16,19,18,16,23,16);loop(24,20,5,8,c);if(mode===6)tubing(3,4,7,16,blue,cold,teal)}
   pip(21,24,moss)
 })
}
add('f_surgical_laser',()=>{panel(5,18,12,10,steel,silver,iron);strut(10,19,13,6,steel,cold);strut(14,6,24,12,slate,silver);tile(21,11,6,8,iron);dash(22,18,4,red)})
add('f_IV_pole',()=>{strut(16,4,16,27,steel,cold);tab(8,4,16,iron);panel(8,7,7,10,teal,blue,steel2);trail(silver,11,17,11,22,14,24);tab(9,26,14,steel)})
add('f_traffic_light',()=>{panel(9,1,14,29,steel2,silver,deep);for(const [y,c] of [[7,cherry],[15,amber],[23,pine]])rim(16,y,4,4,c,ash)})
add('f_sign_warning',()=>{tile(14,13,4,16,steel);panel(5,4,22,15,brass,gold,oak);triangle(11,6,amber)})
for(const [k,n] of [['bunkbed',2],['triple_bunkbed',3]])add('f_'+k,()=>{
  for(let x of [2,26])tile(x,2,4,28,steel2)
  for(let j=0;j<n;j++){let y=3+j*(16/(n-1));panel(4,y,24,9,teal,silver,iron);tile(6,y+1,7,6,bone)}
})
add('f_autodoc_couch f_scan_bed',()=>{panel(7,2,18,28,steel2,cold,iron);panel(10,4,12,23,teal,blue,slate);for(let y of [10,20])tab(8,y,16,iron)})
add('f_floor_mattress',()=>{panel(5,2,22,28,ash,ceramic,slate);for(let x of [10,19])for(let y of [7,14,21])eyelet(x,y,silver)})
terrain('slide',earth,()=>{for(let x of [6,10,14])strut(x,6,x,23,iron,silver);bevel(10,5,23,23,9,steel,cold);tab(20,24,10,amber)})
terrain('monkey_bars',earth,()=>{for(let x of [6,22])beam(x,3,4,26);for(let y=5;y<27;y+=5)tab(8,y,16,rust,tan)})
terrain('porthole','site_t_metal_floor',()=>{metalDisk(16,16,11);oval(16,16,6,6,teal);line(12,16,16,12,cold)})
terrain('web_bridge',water,()=>{for(let x of [2,10,20,29])line(x,0,31-x,31,silver);for(let y=2;y<32;y+=6)dash(3,y,26,ash)})
terrain('fault',cement,()=>{poly(ink,6,0,25,0,14,12,23,22,16,32,5,32,15,22,6,12);trail(ash,5,0,5,12,14,22,4,31)})
terrain('rootcellar',earth,()=>{panel(3,4,26,24,oak,tan,deep);tile(6,7,20,18,ink);for(let y=8;y<24;y+=5)dash(8,y,16,wood)})
terrain('orifice',earth,()=>{rim(15,15,13,12,plum);rim(16,16,8,7,deep,rust);for(let x of [10,15,20])r(x,10,2,4,tan)})
same("railing_underwater","railing")
same("floor_wood_underwater","floor_noroof")
same("wall_wood_underwater fortification_wood","wall_wood")
same("fortification_log","wall_log")
same("fortification_stone","rock_wall")
same("fortification_brick","brick_wall")
same("fortification_adobe","adobe_brick_wall")
same("fortification_domestic","wall")

// Utility changes and interactable equipment that deserve more than their inherited shape.
for(let [name,c,h] of [['red',cherry,amber],['white',ceramic,bone],['green',pine,moss],['gray',ash,silver]]){
 for(let k of ['c','b','o'])copy('door_'+name+'_'+k,'door_'+k,()=>{
   for(let row of grid)for(let j=0;j<row.length;j++){
     const p=row[j]
     if(p?.length===7&&parseInt(p.slice(1,3),16)>parseInt(p.slice(5,7),16)+30&&p!==gold)
       row[j]=parseInt(p.slice(1,3),16)>170?h:c
   }
 })
 copy('door_glass_'+name+'_c','door_glass_c',()=>tab(6,4,20,c,h))
}
copy('door_bar_locked door_bar_c','door_metal_c',()=>{
 tile(9,5,14,21,deep);hatch(10,6,13,19,steel);striped(10,7,12,17,silver);tile(19,14,6,5,iron)
})
copy('door_glass_frosted_c','door_glass_c',()=>{panel(10,6,12,18,silver,cold,teal);striped(11,8,8,11,blue)})
copy('door_metal_bulkhead_c','door_metal_c',()=>{metalDisk(16,16,7);dash(11,16,11,amber);r(16,11,1,11,amber)})
terrain('metal_ventilation_shutter',cement,()=>{panel(2,5,28,23,iron,cold,deep);for(let y=7;y<=23;y+=4)tab(4,y,24,slate)})
terrain('backboard','dusk_t_pavement_00',()=>{beam(13,4,6,24);panel(2,5,28,14,ceramic,cold,ash);tile(10,8,12,9,rust);r(11,9,10,7,ceramic);loop(16,19,7,4,rust,amber)})
for(let [i,c,m] of [['radio_controls',pine,0],['nanofab',teal,1],['ticket_vendor',amber,2]]){
 copy(i,'console',()=>{
   panel(8,8,16,10,deep,c,slate)
   if(m===0){trail(moss,10,13,13,13,15,10,17,15,19,13,21,13);r(24,1,2,11,steel)}
   if(m===1){hatch(11,10,11,6,teal);dash(12,12,9,cold)}
   if(m===2){tab(11,12,10,brass);tile(13,16,6,7,bone)}
 })
}
terrain('water_pump',cement,()=>{panel(6,18,20,10,steel2,silver,iron);tubing(9,5,13,18,teal,blue,slate);tab(17,8,11,slate);tile(24,10,5,7,steel);rim(14,15,4,4,ceramic);dash(13,15,3,rust)})
for(let k of ['fresh','ready'])copy('niter_bed_'+k,'claymound',()=>{
 for(let x=5;x<27;x+=3){dash(x,15+x%5,3,k==='fresh'?pine:bone);dash(x-1,20+x%3,2,k==='fresh'?oak:silver)}
})
for(let [id,k]of [['gas_tank_smashed','f_wreckage'],['sai_box_damaged','f_wreckage'],['vat bulk_tank','f_standing_tank'],['ponywall','f_counter']])tiles.push({id:ids(id),fg:db[k][1].fg,bg:cement,rotates:false})
for(let [k,n] of [['rack_mushroom',0],['rack_mushroom_seed',1],['rack_mushroom_seedling',2],['rack_mushroom_mature',3],['rack_mushroom_harvest',4]]){
 add('f_'+k,()=>{
    for(let x of [3,25])beam(x,4,4,25)
    for(let y of [12,23]){
      tile(3,y-2,26,6,oak);tab(3,y,26,wood,tan)
      if(n)for(let x of [9,15,22]){
       r(x,y-n-1,2,n+1,bone)
       if(n>1){oval(x,y-n-2,n-1,n-2||1,n===4?rust:ash);dash(x-1,y-n-3,2,n===4?gold:bone)}
      }
    }
 })
}
for(let k of ['multicooker','multicooker_improved'])add('f_'+k,()=>{
 panel(5,8,22,19,silver,cold,steel2);tab(4,7,24,slate);tile(12,4,8,5,iron)
 panel(10,14,12,9,deep,steel,slate);dash(12,16,8,k==='multicooker'?teal:moss);dash(13,20,6,amber)
})
add('f_hive_young',()=>grid=stock('beehive_empty'))
add('f_clay_storage',()=>{for(let x of [9,22])for(let y of [10,22]){rim(x,y,7,7,wood,tan);rim(x,y-3,5,4,oak,tan)}})
add('f_tacoma_grain_sacks',()=>{for(let [x,y] of [[11,13],[21,14],[15,21]]){rim(x,y,9,7,tan,bone);dash(x-4,y+3,7,wood);tile(x-3,y-7,7,4,oak)}})
add('f_counter_gate_c',()=>{panel(0,8,32,16,oak,tan,deep);panel(4,9,24,12,wood,tan,oak);for(let y of [10,16])tab(3,y,6,iron);eyelet(23,14)})
add('f_cardboard_door',()=>{panel(4,5,24,22,wood,tan,oak);tile(13,6,5,20,tan);tab(19,14,7,oak)})
add('f_foot_locker',()=>{panel(3,8,26,18,iron,silver,deep);tab(3,12,26,steel2);tile(13,14,6,6,steel);eyelet(15,16)})
add('f_organ',()=>{panel(2,12,28,16,oak,tan,deep);for(let x=4;x<29;x+=4){const y=3+Math.floor((12-Math.abs(16-x))/2);beam(x,y,4,17-y)}tile(4,19,24,6,bone);hatch(6,20,20,3,ink)})
add('f_gun_safe_el',()=>{grid=stock('f_gunsafe_ml');tile(14,11,10,10,iron);hatch(16,14,7,5,silver);dash(16,12,6,moss)})
add('f_sample_freezer',()=>{grid=stock('f_fridge');tile(9,7,14,12,iron);dash(11,12,10,cold);line(13,9,19,16,blue);line(19,9,13,16,blue)})
add('f_autodoc',()=>{grid=stock('f_robotic_arm');panel(3,14,12,14,iron,cold,deep);dash(5,20,8,bone);r(8,17,2,7,bone)})
add('f_anesthetic',()=>{for(let x of [5,15])tubing(x,7,11,20,teal,blue,steel2);tab(6,6,20,iron);rim(16,7,5,5,ceramic);line(16,7,18,5,rust)})
add('f_still',()=>{rim(11,19,10,10,brass,tan);tab(5,10,12,wood);trail(tan,12,10,12,4,23,4,24,14);tubing(20,12,10,14,steel,teal,iron);striped(21,15,8,8,amber)})
add('f_alien_nerve',()=>{for(let x of [2,8,15,24,30])trail(grape,x,3,16,13,x,27);rim(16,15,9,9,plum);oval(16,14,5,5,grape);dash(14,12,5,amber)})
add('f_fungal_tangle',()=>{for(let n=0;n<5;n++){let x=6+n*5;trail(ink,x,29,x+2,21,x-4,13,x,4);trail(sage,x+1,29,x+3,21,x-3,13,x+1,4);rim(x,6+n%3,3,3,ash,cold)}})
add('f_fog',()=>{for(let [x,y] of [[7,15],[19,12],[24,17],[14,21]])oval(x,y,8,5,"#bdcfc84d")})
add('f_hot_spring',()=>{rim(14,21,11,6,ash);oval(14,21,7,3,deep);for(let x of [10,15,21])trail(silver,x,17,x+2,14,x-2,9,x,5)})
add('f_swamp_gas',()=>{oval(16,18,13,8,"#477f7299");for(let [x,y]of [[9,17],[18,12],[21,19]])rim(x,y,3,3,sage,moss)})
add('f_target_downed',()=>{panel(10,14,16,9,steel2,cold,iron);rim(8,18,5,4,steel);dash(13,18,7,silver)})
add('f_rain_collector_plumbed',()=>{grid=stock('tr_metal_funnel');beam(14,21,5,10);tab(16,26,16,steel2)})
for(let [k,c]of [['us',teal],['pirate',deep]])add('f_'+k+'_flag_metal f_'+k+'_flag_wood',()=>{
 beam(5,2,4,28);panel(8,4,21,14,c,cold,iron)
 if(k==='us'){striped(9,6,18,11,rust);r(9,6,8,6,slate);dash(11,8,4,bone)}
 else{line(13,8,23,15,bone);line(13,15,23,8,bone);rim(18,10,4,4,silver)}
})

finish(12)
