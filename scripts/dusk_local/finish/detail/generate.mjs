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
const stem='detail';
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
const decisions={}
const gems={alexandrite:"#65c3b3",amethyst:"#ba8cda",aquamarine:"#92e6dc",blue:"#69b2f5",citrine:"#ffbd53",diamond:"#e9faff",emerald:"#49cc83",garnet:"#b53a49",opal:"#f3d3ca",pearl:"#eee4bd",peridot:"#afcc56",ruby:"#ff5253",sapphire:"#4e77e1",tourmaline:"#e685ae"}
function alias(i,f) {
 if(!db[f])throw Error(f)
 const e=db[f][1]
 tiles.push({id:i,fg:e.fg,rotates:false})
}
function gem(x,y,c){
 r(x-2,y-1,5,3,ink);r(x-1,y-2,3,5,ink)
 r(x-1,y-1,3,3,c);r(x-1,y-1,1,1,bone)
}
function jewel(i,f){
 const c=gems[i.split('_')[0]], pale=i.includes("platinum"), yellow=i.includes("gold")||i.endsWith("grill")
 const m=yellow?gold:pale?blue:silver, low=yellow?amber:pale?teal:steel
 if(i.endsWith('tiara')){
    for(let x of [6,11,16,21,26]){
      const y=7+Math.abs(x-16)*.6
      strut(x,y,x,20,low,m);gem(x,y,c)
    }
    tab(5,19,23,low,m)
 }else if(i.endsWith('cufflinks')){
    for(let x of [9,22]){tile(x-2,14,5,10,low);tab(x-4,20,9,m);rim(x,11,6,6,low,m);gem(x,11,c)}
 }else{
   grid=stock(f)
   if(i.endsWith('earring')){gem(11,17,c);gem(21,17,c)}
   else if(i.endsWith('bracelet'))gem(16,21,c)
   else if(i.endsWith('necklace'))gem(16,24,c)
   else if(i.endsWith('grill')){gem(11,17,c);gem(21,17,c)}
   else gem(16,11,c)
 }
}
const groups={
 carbon:['#3a5264','#849eac','#243347'],chitin:['#77495b','#d29079','#432c42'],acidchitin:['#57705b','#b6d07b','#293a39'],
 bronze:[wood,gold,oak],superalloy:[teal,blue,iron],paper:[ceramic,bone,ash],leather:[wood,tan,oak],bone:[tan,bone,oak],
 wool:[ash,ceramic,steel2],metal:[steel,cold,iron],hsurvivor:[steel2,silver,deep],lsurvivor:[sage,moss,pine],
 wsurvivor:[silver,bone,steel],fsurvivor:[rust,amber,oak],sasurvivor:[teal,blue,iron],salsurvivor:[wood,amber,slate],
 h20survivor:[iron,teal,deep],faraday:[steel2,amber,iron],birchbark:[tan,ceramic,oak],fur:[oak,tan,"#482e33"],
 }
function tint(pal){
 grid=grid.map(row=>row.map(c=>{
  if(!c||c.length!==7||c===ink||c===deep)return c
  const v=[1,3,5].map(p=>parseInt(c.slice(p,p+2),16)).reduce((a,b)=>a+b)/3
  return pal[v>150?1:v<71?2:0]
 }))
}
const special={armor_carbonplate:['armor_lightplate',groups.carbon],
 '2byarm_guard':['armguard_hard',groups.leather], '2byshin_guard':['legguard_hard',groups.leather],
 armguard_metal:['armguard_hard',groups.metal],aep_suit:['hazmat_suit',inks.smoke],armor_scavenger:['armor_nomad',inks.clay],
 armor_lamellar_plated:['chainmail_vest',inks.sand],bookplate:['armor_scrapsuit',inks.grape],armored_helmet_liner:['helmet_liner',inks.steel],
 helmet_chitin:['helmet_scute',groups.chitin],helmet_acidchitin:['helmet_scute',groups.acidchitin],
 bandolier_grenade:['bandolier_shotgun',inks.forest],stone_pouch:['leather_pouch',inks.clay],stillsuit:['jumpsuit',inks.sand],
 bearskin_hat:['hat_fur',inks.clay],tinfoil_hat:['hat_cotton',inks.linen],shoes_bowling:['dress_shoes',inks.red],
 socks_bowling:['socks',inks.red],roller_shoes_on:['roller_shoes_off',inks.night],glove_jackson:['gloves_leather',inks.linen],
 boots_chitin:['boots',groups.chitin],helmet_plate_superalloy:['helmet_plate',groups.superalloy],survivor_belt_notools:['webbing_belt',inks.clay],
 hood_fsurvivor:['hood_survivor',groups.fsurvivor],marloss_scarf:['scarf',inks.grape],keffiyeh:['headscarf',inks.linen],
 javelin_bag:['quiver',inks.forest],makeshift_headwrap:['headscarf',inks.clay],hoodie_drugrug:['wool_hoodie',inks.brick],
 oldguard_armor:['ballistic_vest_heavy',inks.forest],helm_trench:['helmet_steel',inks.forest],bucket_helmet:['helmet_plate',inks.smoke],
 iggaak:['sunglasses',inks.sand],skirt_armor_plate:['skirt_armor',inks.smoke],gloves_bag:['gloves_wraps',inks.linen],
 socks_bag:['socks',inks.linen],tin_plate:['ceramic_plate',inks.smoke],salt_lick:['adobe_brick',inks.linen],
 money_pile:['money_bundle',inks.forest],bag_in_a_box:['box_large',inks.clay],
 crown_golden_survivor:['crown_golden',inks.sun],sleeveless_duster_survivor:['duster_survivor',inks.clay],
 sleeveless_trenchcoat_survivor:['duster_survivor',inks.night],shark_suit_faraday:['chainmail_hauberk',groups.faraday],
 corpse_scorched:['corpse',inks.stone],corpse_bloody:['corpse',inks.brick],corpse_gunned:['corpse',inks.brick]
}
function garment(i,f,p,w){
 grid=stock(f)
 tint(p)
 if(w)return
 if(i==="roller_shoes_on"){for(let x of [9,13,21,25])rim(x,x<15?26:21,2,2,teal)}
 if(i==="bucket_helmet"){panel(6,6,20,18,steel,silver,steel2);tab(4,21,24,iron);dash(9,14,14,ink);dash(13,18,6,deep)}
 if(i==="tinfoil_hat"){poly(ink,10,14,19,2,23,16);poly(cold,12,14,19,5,21,15);line(18,8,16,14,steel)}
 if(i==="bandolier_grenade"){for(let n=0;n<3;n++){rim(10+6*n,19-4*n,4,5,pine,sage);dash(9+6*n,14-4*n,3,amber)}}
 if(i==="money_pile"){panel(3,17,17,8,sage,moss,pine);tile(9,17,4,8,tan)}
 if(i==="bag_in_a_box"){tab(18,19,10,steel);tile(21,21,5,6,iron);dash(21,20,5,red)}
 if(i==="iggaak"){tab(5,14,22,tan,bone);dash(8,16,6,ink);dash(18,16,6,ink)}
 if(i==="bookplate"){panel(10,12,12,10,oak,tan,deep);dash(13,15,6,gold)}
 if(i.startsWith('2by')){for(let x of [7,17]){panel(x,6,8,18,wood,tan,oak);for(let y of [10,18])tab(x-1,y,10,steel2)}}
 if(i==="javelin_bag"){for(let x of [16,20,24])strut(x-5,14,x,4,oak,tan)}
 if(i==="corpse_gunned")dash(9,21,7,rust)
}
function archive(i,c,mark){
 ground(i,()=>{
   panel(7,4,18,23,iron,teal,deep);tile(10,7,12,12,c)
   for(let x=11;x<22;x+=3)dash(x,22,2,gold)
   mark.forEach((s,y)=>[...s].forEach((a,x)=>{if(a==='x')r(11+2*x,8+y*2,2,2,deep)}))
 })
}
const shared={
 atomic_pseudo_churn:'atomic_butterchurn',butter_churn:'churn',base_ceramic_dish:'ceramic_plate',base_glass_dish:'ceramic_plate',base_tin_dish:'ceramic_plate',base_plastic_dish:'plastic_bowl_kids',base_cookpot:'pot',base_toiletries:'soap',
 trade_writ_scrap:'record_accounting',trade_writ_lumberyard:'record_accounting',tacoma_keene_seeds:'tacoma_keene_bean_seed',testcomest:'can_spam'
}
const pending=new Set(rows.map(r=>r[1]))
for(const [,i,f,,path] of rows){
 if(/(storage|shields|pets_medium_quadruped_armor|pets_small_quadruped_armor|swords_and_blades|spears_and_polearms|bludgeons|unarmed_weapons)\.json$/.test(path)||i==='makeshift_bayonet')continue
 const wornKey="overlay_worn_"+i
 if(i.startsWith("digital_")||i.startsWith("software")){
   const [c,m,desc]=/blueprint|sheet|plans|guide|electronics|train/.test(i)?[teal,['xxxxx','x x x','xxx x','x xxx','xxxxx'],'schematic']:
    /genome|lab|blood|science/.test(i)?[moss,['  x  ','  x  ',' xxx ','x   x','xxxxx'],'lab data']:
    /music|voice|radio/.test(i)?[amber,['  xxx','  x  ','  x  ','xxx  ','xx   '],'audio']:
    /photo|video|nft/.test(i)?[silver,['   xx','   xx',' x   ','xxx x','xxxxx'],'image']:
    [ceramic,['xxxx ','     ','xxxxx','     ','xxx  '],'document']
   archive(i,c,m);decisions[i]='Shared file symbol for '+desc;continue
 }
 if(i.endsWith('aux_shotgun')||i.endsWith('aux_shotgun2')){alias(i,"marlin_tubeloader");decisions[i]='Internal magazine integral to parent gun';continue}
 if(/^(debug_.*enchantment|generic_no_ammo|metabolism|nonsensoleum|upstest|clairvoyance_.*rod|fertilizer|mut_quills)$/.test(i)){
  ground(i,()=>{panel(8,7,16,18,deep,amber,rust);triangle(11,10,amber)})
  decisions[i]='Diagnostic marker for internal token or test item';continue
 }
 if(i in shared){alias(i,shared[i]);decisions[i]='Reuse '+shared[i];continue}
 if(!f)continue
 if(path.endsWith('jewelry.json')){
   ground(i,()=>jewel(i,f));alias(wornKey,"overlay_worn_"+f)
   decisions[i]='Stone and setting on pickup, shared worn '+f;continue
 }
 if(i.startsWith('corpse_child_')){
  ground(i,()=>{oval(16,23,9,2,deep);rim(10,20,4,4,ash,oak);panel(12,17,9,7,steel2,steel,deep);tile(20,19,5,4,slate);dash(14,20,5,teal)})
  decisions[i]='Smaller prone body, shared across backstories';continue
 }
 if(i.startsWith('genome_drive')){
  ground(i,()=>{bevel(10,21,20,11,12,pine,moss);bevel(19,12,24,7,8,steel,silver);dash(11,18,5,cold);r(13,16,1,5,cold)})
  decisions[i]='Same sample storage device, contents private';continue
 }
 if(i==="fluid_preserved_brain"){
  add(i,()=>{grid=stock(f);rim(16,18,5,4,plum,tan);dash(15,18,3,oak)})
  decisions[i]='Visible specimen in jar';continue
 }
 const mat=i.split('_').find(s=>Object.hasOwn(groups,s))
 const variation=special[i]||(mat?[f,groups[mat]]:null)
 if(variation){
    const [base,pal]=variation
    add(i,()=>garment(i,base,pal,false))
    if(db['overlay_worn_'+base])add(wornKey,()=>garment(i,'overlay_worn_'+base,pal,true))
    decisions[i]='Adapted '+base+' for construction, material or function'
 } else {
   alias(i,f)
   if(db['overlay_worn_'+f]&&!i.startsWith('fake_'))alias(wornKey,'overlay_worn_'+f)
   decisions[i]=(i.startsWith('AID_')?'Identical storage media':i.startsWith('power_armor_')?'Mount changes, pouch shape retained':i.startsWith("corpse_")?'Same prone body at map scale':i.startsWith("fake_")?'Internal helper':f.startsWith('t_')?'Same plant and harvest state':f.startsWith("f_")?'Same equipment':"Shared silhouette at map scale")+' / '+f
 }
}
writeFileSync(new URL("../decisions.json",import.meta.url),JSON.stringify(decisions))
finish(16)
