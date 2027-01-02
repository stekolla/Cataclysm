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
const stem='library';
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
// Family-specific spine colors and stamps keep high-use manuals legible on shelves.
const categories={"bloat": ["ZSG", "guidebook", "mycenacean_hymns", "priest_diary", "visions_solitude"], "cooking": ["textbook_chemistry", "recipe_elfa", "recipe_labchem", "adv_chemistry", "brewing_cookbook", "recipe_medicalmut", "note_mutagen_conspiracy", "cookbook_italian", "recipe_serum", "cookbook", "recipe_chimera", "cookbook_indian", "family_cookbook", "recipe_alpha", "recipe_animal", "recipe_creepy", "recipe_raptor", "reference_cooking", "recipe_maiar", "cookbook_daintydishes", "cookbook_foodfashions", "cookbook_human", "distilling_cookbook", "fermenting_book", "sweets_book", "winemaking_beginner", "baking_book", "cookbook_eatyrway", "cookbook_liverforkids", "cookbook_sushi", "dairy_book", "modern_tanner", "offalcooking", "preserving_juice", "vinegar_maker", "cookbook_mexican", "cookbook_east_asian", "survivalflavor_book"], "tailor": ["tailor_portfolio", "textbook_tailor", "recipe_fauxfur", "tailor_japanese"], "survival": ["fun_survival", "pocket_survival", "atomic_survival", "survival_book", "textbook_survival", "isherwood_herbal_remedies"], "speech": ["dnd_handbook", "textbook_speech"], "computer": ["howto_computer", "computer_science", "textbook_computer", "SICP", "sa_cryptology_key"], "misc": ["poetry_book", "story_book", "record_accounting", "phonebook", "photo_album", "decoy_elfa", "collector_book", "essay_book", "tall_tales", "fairy_tales", "plays_book", "record_patient", "record_weather", "black_box_transcript", "commune_prospectus", "necropolis_datasheet", "necropolis_freq"], "firstaid": ["textbook_firstaid", "pocket_firstaid", "emergency_book", "reference_firstaid2", "reference_firstaid1", "booklet_firstaid"], "electronics": ["recipe_augs", "textbook_robots", "advanced_electronics", "radio_book", "textbook_electronics", "recipe_lab_elec", "recipe_mil_augs", "recipe_atomic_battery", "repeater_mod_guide", "schematics_antimateriel", "schematics_chickenbot", "schematics_copbot", "schematics_dispatch", "schematics_dispatch_military", "schematics_eyebot", "schematics_grocerybot", "schematics_haulerbot", "schematics_hazmatbot", "schematics_molebot", "schematics_nursebot", "schematics_riotbot", "schematics_sciencebot", "schematics_searchlight", "schematics_secubot", "schematics_skitterbot", "schematics_tankbot", "schematics_tripod"], "fabrication": ["recipe_bows", "glassblowing_book", "textbook_gaswarfare", "textbook_weapeast", "carpentry_book", "jewelry_book", "recipe_bullets", "textbook_armeast", "textbook_armwest", "textbook_weapwest", "recipe_caseless", "reference_aircraft", "welding_book", "101_carpentry", "reference_fabrication1", "textbook_armschina", "textbook_fabrication", "textbook_fireman", "textbook_carpentry", "concrete_book", "recipe_lab_cvd", "recipe_mininuke_launch", "recipe_oldguard", "recipe_melee"], "driving": ["textbook_anarch", "decoy_anarch"], "gun": ["pocket_firearms"], "archery": ["book_archery", "textbook_archery"], "launcher": ["textbook_launcher"], "traps": ["trappers_companion", "howto_traps", "textbook_traps"], "mechanics": ["book_icef", "textbook_mechanics", "textbook_biodiesel", "textbook_atomic_lab"], "barter": ["textbook_business"], "lockpick": ["book_lockpick"], "bashing": ["textbook_bashing"], "unarmed": ["textbook_brawl"], "cutting": ["textbook_cutting"], "dodge": ["textbook_dodge"], "melee": ["textbook_melee"], "stabbing": ["textbook_stabbing"], "digital_media": ["digital_adult_video", "digital_cooking_show", "digital_mechanics_show", "digital_survivor_show"], "digital_martial_arts": ["digital_aikido_video", "digital_boxing_video", "digital_eskrima_video", "digital_fencing_video", "digital_judo_video", "digital_karate_video", "digital_kickboxing_video", "digital_krav_maga_video", "digital_muay_thai_video", "digital_taekwondo_video"]};
const emblems={
 archery:'bow',barter:'coins',bashing:'hammer',bloat:'star',computer:'screen',
 cooking:'pot',cutting:'blade',dodge:'foot',driving:'wheel',electronics:'bolt',
 fabrication:'hammer',firstaid:'cross',gun:'gun',launcher:'gun',lockpick:'key',mechanics:'wheel',melee:'blade',
 misc:'star',speech:'voice',stabbing:'blade',survival:'tree',tailor:'thread',traps:'trap',unarmed:'foot'
};
const stamps={
 star:['   w   ','   w   ',' ww ww ','  www  ','  w w  ',' w   w '],
 wheel:['  www  ',' w   w ','w  w  w','wwwwwww','w  w  w',' w w w ','  www  '],
 hammer:[' wwww  ',' ww ww ','   w  w','  w    ',' w     ','w      '],
 gun:['       ','wwwwwww','wwwww  ',' w w   ',' w     ','w      '],
 foot:['   w   ',' w w w ','wwwwww ','wwwwww ',' wwww  ',' wwww  '],
 tree:['   w   ','  www  ','   w   ',' wwwww ','  www  ','wwwwwww','   w   '],
 cross:['  www  ','  www  ','wwwwwww','wwwwwww','wwwwwww','  www  ','  www  '],
 thread:[' wwwww ','  w w  ',' wwwww ','  www w',' wwwww ','  w w  ',' wwwww '],
 bolt:['    ww ','   ww  ','  ww   ',' wwwww ','   ww  ','  ww   ','  w    '],
 key:['  www  ',' w   w ',' w   w ','  www  ','   w   ','   www ','   ww  '],
 screen:['wwwwwww','w     w','w w   w','w  ww w','wwwwwww','   w   ',' wwwww '],
 pot:['  w w  ',' w w   ','       ',' wwwww ','wwwwwww',' wwwww ','  www  '],
 coins:[' www   ','w   w  ',' wwwww ',' w  w w',' wwwww ','    ww '],
 blade:['     ww','    www','   www ','w www  ',' www   ','  w    ',' w w   '],
 trap:['w  w  w','ww   ww',' wwwww ','w     w',' wwwww ','ww   ww','w  w  w'],
 bow:[' ww    ','   w   ','    w  ','wwwwwww','    w  ','   w   ',' ww    '],
 voice:[' wwwww ','w     w','w w w w','w     w',' wwwww ','  w    ',' w     '],
 chem:['  www  ','  w w  ','  w w  ',' w   w ',' wwwww ','wwwwwww','wwwwwww'],
 heart:[' ww ww ','wwwwwww','wwwwwww',' wwwww ','  www  ','   w   '],
 dice:['wwwwwww','w    ww','w     w','w  w  w','w     w','ww    w','wwwwwww'],
 wrench:['    w w','    www','    ww ','   ww  ','  ww   ',' www   ',' ww    ']
};
const swatches=Object.values(inks);
function book(id,emblem,pal,small=false){
 const [m,h,s]=pal;
 const k=hash(id);
 loose(id,()=>{
  const x=small?8:6,y=small?6:4,w=32-x*2;
  panel(x,y,w,27-y,m,h,s);
  dash(x+2,24,w-3,silver);dash(x+3,25,w-4,bone);
  r(x+2,y+1,2,22-y,s);dash(x+2,y+4,2,gold);
  dash(x+5,y+2,w-7,k%2?bone:h);
  if(!small&&k%3)dash(11,8,5+k%8,h);
  if(k%2===0)tile(12,10,11,11,s);else oval(17,15,6,6,s);
  stamp(stamps[emblem]||stamps.star,14,12,{w:emblem==="cross"?"#ffffff":k%5?bone:gold});
  dash(x+5,22,w-8,h);if(!small&&k%3===0)r(20,24,2,4,red)
 })
}
for(const [cat,ids] of Object.entries(categories)){
 for(const id of ids){
  const salt=hash(id);
  if(cat.startsWith("digital_")){
    loose(id,()=>{tile(8,5,16,22,iron);r(9,6,14,6,slate);for(let n=0;n<5;n++)r(11+2*n,6,1,5,gold);
    r(10,13,12,12,swatches[salt%16][0]);poly(bone,14,15,21,19,14,23)});continue
  }
  if(id.startsWith('schematics_')||id.startsWith('record_')||id.startsWith('note_')||id==="black_box_transcript"||id.includes("datasheet")){
    loose(id,()=>{const schematic=id.startsWith("schematics");panel(6,5,20,22,schematic?slate:silver,blue,iron);dash(8,8,15,deep);
    if(schematic){r(10,12,12,9,blue);r(11,13,10,7,slate);dash(8,16,16,cold);r(14,10,1,14,cold);dash(18,23,5,teal)}
    else{for(let i of [12,14,16,20,22])dash(9,i,7+(salt+i)%8,slate);r(20,18,3,4,rust)}});continue
  }
  let sig=emblems[cat]||'star';
  if(id.includes('chem') || id.startsWith('recipe_lab') || id.includes("mutagen") || id.includes("recipe_serum"))sig='chem';
  if(id.includes("recipe_bow"))sig='bow';
  if(id.includes("textbook_weap")||id.includes("recipe_bullet"))sig='gun';
  if(id.includes("poetry"))sig="heart";
  if(id==='dnd_handbook')sig='dice';
  if(id.startsWith('recipe_')&&['animal','maiar','elfa','alpha','medicalmut','chimera','creepy','raptor'].includes(id.substring(7)))sig='chem';
  if(id==="book_icef")sig="wrench";
  const palettes={firstaid:['forest','pine','sea'],cooking:['brick','clay','sea','sun','plum'],survival:['forest','pine','clay'],mechanics:['steel','sea','denim'],electronics:['sea','denim','night'],computer:['night','denim','sea'],archery:['forest','clay'],fabrication:['denim','brick','sea','steel']};
  const pal=palettes[cat]?inks[cycle(palettes[cat],salt)]:cycle(swatches,salt);
  book(id,sig,pal,id.startsWith('pocket')||id.startsWith('booklet'))
 }
}
const manuals="manual_krav_maga manual_taekwondo manual_eskrima manual_fencing manual_karate manual_medievalpole manual_muay_thai manual_ninjutsu manual_pankration manual_silat manual_swordsmanship manual_wingchun manual_aikido manual_boxing manual_capoeira manual_judo manual_niten manual_sojutsu manual_tai_chi manual_centipede manual_crane manual_dragon manual_leopard manual_lizard manual_scorpion manual_snake manual_tiger manual_toad manual_venom_snake manual_zui_quan".split(" ");
for(const id of manuals){
 const blade=id.includes('sword')||id.includes("fencing")||id.includes("niten")||id.includes("eskrima");
 book(id,blade?"blade":"foot",cycle([inks.red,inks.sun,inks.night,inks.grape,inks.pine],hash(id)),true)
}
for(const [i,id] of "roadmap cavemap touristmap militarymap urbexmap survivormap restaurantmap trailmap waterwaymap sewermap subwaymap satellitemap labmap_mission labmap".split(" ").entries()){
 const col=[red,slate,amber,pine,plum,wood,amber,moss,teal,slate,red,blue,pine,iron][i];
 loose(id,()=>{
 for(let j=0;j<3;j++){const x=4+j*8,y=j===1?8:6;
  tile(x,y,9,18,j===1?silver:bone);dash(x+1,y+2,7,col);r(x+2,y+5,4,4,i===8?blue:lichen);
  line(x+1,y+14,x+7,y+7,col,2)}
 trail(slate,6,16,12,19,18,15,23,18,26,17);rim(20,13,3,3,i===3?pine:red);dash(20,13,2,bone)})
}
for(const [id,c] of [['file',amber],['survnote',bone],['FMCNote',moss],['deck_of_cards',cherry]]){
 loose(id,()=>{if(id==='file'){panel(5,8,22,18,wood,gold,oak);tile(5,6,10,6,gold)}
 panel(8,6,16,19,silver,bone,slate);r(9,8,14,4,c);for(let y of [13,15,18,20])dash(11,y,y%4+7,iron);
 if(id==='file'){panel(4,12,24,14,amber,gold,wood);r(10,15,12,5,bone);dash(12,17,8,wood)}
 if(id==='deck_of_cards'){panel(11,9,15,18,bone,cold,steel);stamp(stamps.heart,15,14,{w:red})}})
}
for(const [id,c] of [['id_military',pine],['id_science',teal],['id_industrial',amber],['fp_loyalty_card',red],['wrapped_rad_badge',plum]]){
 loose(id,()=>{panel(5,9,22,15,silver,bone,steel);r(6,10,20,4,c);r(8,14,6,7,slate);rim(11,16,2,2,bone);dash(9,20,5,silver);for(const y of [15,17,20])dash(16,y,8,iron);dash(22,10,3,bone)})
}
for(const [id,c] of [['software_useless',steel],['software_utility',red],['software_hacking',pine],['digital_evacuation_map digital_urbex_map',slate]]){
 loose(id,()=>{panel(7,7,18,18,c,silver,deep);tile(10,7,12,6,silver);r(17,8,3,4,iron);r(10,16,12,8,bone);dash(11,18,9,steel);dash(11,20,6,c)})
}
finish(14);
