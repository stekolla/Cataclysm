// Cataclysm: Fault Lines · Dusk handheld weapons, magazines and supplies. Node 22.2+.
import { mkdirSync, writeFileSync } from "node:fs";
import { deflateSync, crc32 } from "node:zlib";
const out = new URL("./tiles/", import.meta.url);
mkdirSync(out,{recursive:true});
let grid, ox=0, oy=0;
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
const tiles=[], images=[], compiled=new Map();
const stem='arsenal';
const asList=keys=>Array.isArray(keys)?keys:keys.trim().split(/ +/);
function add(names,draw,spec={}){
    const ids=asList(names).filter(i=>!previous.has(i)); if(!ids.length)return; for(const id of ids){if(used.has(id)) throw Error("Duplicate key "+id);used.add(id)}
    grid=blank(32,32);ox=0;oy=0;
    draw();
    const content=JSON.stringify(grid);
    if(!grid.some(row=>row.some(Boolean)))throw Error(names);
    let fg=compiled.get(content);
    if(!fg){
        fg=stem+"_"+ids[0].toLowerCase().replace(/[^a-z0-9]+/g,"_");if(files.has(fg))throw Error("Duplicate file "+fg);files.add(fg);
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

// Existing Dusk keys keep their original art even when grouped with one of these families.
const previous=new Set(asList("223 556 9mmfmj battery m4a1 overlay_wielded_m4a1 shot_00 light_battery_cell 9mm medium_battery_cell duct_tape m17 overlay_wielded_m17 overlay_wielded_usp_45 overlay_wielded_m9 45_jhp glock_19 overlay_wielded_glock_19 crossbow overlay_wielded_crossbow light_disposable_cell 45_acp soap glockmag nail thread overlay_wielded_usp_9mm stanag30 tinyweldtank overlay_wielded_m1911 medium_plus_battery_cell 9mmP overlay_wielded_remington_870 overlay_wielded_ar15 overlay_wielded_shotgun_d light_plus_battery_cell medium_disposable_cell glock_18c light_minus_disposable_cell scrap rock overlay_wielded_rock steel_chunk charcoal glass_shard cable overlay_wielded_ak47 aluminum_foil glock40mag glock_17 overlay_wielded_glock_17 heavy_battery_cell p320mag_17rd_9x19mm 40sw glock_20 glock_21 glock_22 glock_31 weldtank 40fmj 9mmP2 glock17_17 glock_21mag p226mag_12rd_357sig ppq40mag_10rd overlay_wielded_shotgun_s glock20mag overlay_wielded_remington_1100 bp_9mm bp_9mmfmj bp_shot_00 heavy_disposable_cell heavy_plus_battery_cell light_minus_battery_cell bp_223 bp_556")),used=new Set(),files=new Set();

// Body pixels only. One outer ink edge surrounds the whole object, including sloping details.
function edge(draw, shadow=9){
    draw();
    const art=grid;
    grid=blank(32,32);
    if(shadow)oval(16,25,shadow,2,"#08192272");
    for(let y=0;y<32;y++)for(let x=0;x<32;x++)if(art[y][x]){
        dash(x-1,y,3,ink);
        r(x,y-1,1,3,ink);
    }
    for(let y=0;y<32;y++)for(let x=0;x<32;x++)if(art[y][x])grid[y][x]=art[y][x];
}
function ground(ids,draw,shadow){add(ids,()=>edge(draw,shadow))}
function hold(ids,draw){add(asList(ids).map(i=>"overlay_wielded_"+i),()=>{
    edge(draw,0);
    r(20,15,4,3,ink);
    dash(21,16,2,gold);
})}
const walnut={J:"#d7905b",U:"#9d5b3d",D:"#603f3b"};
const black={J:"#688b9b",U:"#334e63",D:"#1c3346"};
const sand={J:"#e9c184",U:"#b38457",D:"#775145"};
const green={J:"#b0bc8b",U:"#637961",D:"#394b4b"};
const white={J:cold,U:silver,D:slate};
const modern={J:"#80ccc9",U:"#258593",D:"#243947"};
const rescue={J:"#ffc158",U:"#e06438",D:"#81383c"};
const blueSteel={t:"#86acbc",s:"#446277",v:"#263d52"};
const nickel={t:cold,s:silver,v:"#64869a",d:"#304757"};
// The grip line stays at the player's right hand. Only the ground view uses a diagonal.
function arms(ids,shape,material=black,finish={},carryWidth=21,level=3,slope=0.36){
    const rows=shape.trimEnd().split("/"), w=Math.max(...rows.map(row=>row.length)),h=rows.length;
    const colors={...paints,...material,...finish};
    for(const row of rows)for(const p of row)if(!colors[p]&&p!==" ")throw Error("Bad swatch "+p+" "+ids);
    ground(ids,()=>{
        const minY=Math.min(...rows.map((row,y)=>y-Math.round((row.length-1)*slope)));
        const maxY=Math.max(...rows.map((row,y)=>y-Math.round(row.search(/\S/)*slope)));
        for(let x=0;x<w;x++)for(let y=0;y<h;y++){
            const color=colors[rows[y][x]];
            if(color)r(Math.floor((32-w)/2)+x,Math.round(16-(minY+maxY)/2)+y-Math.round(x*slope),1,1,color);
        }
    },Math.ceil(w*.43));
    hold(ids,()=>{
        const H=Math.round(h*.78);
        for(let x=0;x<carryWidth;x++)for(let y=0;y<H;y++){
            const ix=Math.floor((x+.5)*w/carryWidth), iy=Math.floor((y+.5)*h/H);
            const color=colors[rows[iy][ix]];
            if(color)r(31-carryWidth+x,14-Math.round(level*.78)+y,1,1,color);
        }
    })
}
// Pistols and revolvers
const service="   s          s/  tttttttttttttt/  svsvsttssssssv/  vvvvddvvvvvvvd/ dsJJJsssvvvvvv/  JUUUd  d/ JUUUDddd/ JUDUD/ JUUDD/ UUDD/ dddd";
const pocket="   s       s/  ttttttttttt/  ssvsssstsvv/ vsJJJssssvv/  JUUUd d/ JUUUDdd/ JUUDD/ UUDD/ dddd";
const revolver="   s         s/    tttttttttttt/  tstssstsssssss/   svsvsvvvvvdd/   svsvsds/  JJJUUvd/ JUUUDddd/ JUUDD/ JUDD/ UUDD";
const bigiron="  s              s/   sstttttttttttttt/   stsssbstssvsvsvv/  vsvsvsvsssssssssv/   vvsvsvd/  JJJUssd/ JUUUDv d/ JUDUDdd/ JUUD/ UUDD/ DDDD";
const pistol=(ids,shape,mat,finish={})=>arms(ids,shape,mat,finish,11,3,.2);
pistol("usp_45 usp_9mm mk23 hptjhp hptjcp hptcf380 hptc9",service,black,blueSteel);
pistol("m9 90two 90two40 cz75 hi_power_9mm hi_power_40 walther_p38",service,walnut,nickel);
pistol("m1911",service,walnut);
pistol("m1911_MEU p320_357sig",service,sand);
pistol("walther_ppq_45 walther_ppq_40 walther_ppq_9mm px4 px4_40 p226_357sig sig_40",service,black,nickel);
pistol("glock_20 glock_21 glock_22 glock_31 glock_18c",service,black);
pistol("fn1910 walther_ppk sig_p230 j22",pocket,walnut,nickel);
pistol("rugerlcp taurus_spectrum kpf9 kp32 kp3at walther_ccp sig_mosquito walther_p22",pocket,black);
pistol("deagle_44 rm103a_pistol","    s            s/  stttttttttttttttt/  ssvsvvsssssssvvvv/  vvvsssssvsssssssv/ dsJJJJssvvvvvvvvv/  JUUUUvd d/  JUUDUddd/ JUUUUD/ JUUDD/ UUDDD/ ddddd",black,nickel);
pistol("sw_619 sw_610",revolver,black,nickel);
pistol("model_10_revolver handmade_revolver",revolver,walnut);
pistol("colt_python ruger_redhawk",bigiron,walnut,nickel);
pistol("sw629 bfr taurus_judge",bigiron,black,nickel);
pistol("colt_navy colt_army colt_saa lemat_revolver","  s            s/   tttttttttttttttt/  gtsvsvsdddddddddd/  asvvsvssvvvvv/  Jggaaa/ JUUUDdg/ JUUDdd/ JUUD/ JUUU/ UUDDD",walnut);
pistol("ruger_lcr_22 ruger_lcr_38 rm99_pistol","  s      s/   sttttttt/  svsvsvvvv/  svsvsd/  JJJsv/ JUUDdd/ JUUD/ UUDD",black,nickel);
pistol("cop_38 bond_410 moss_brownie ashot 2_shot_special","  s/  ttttttttt/  ssssvssvv/  vvvssssvv/ JJJUdd/ JUDD/ JUUD/  UUD",walnut,nickel);
pistol("sw_22","  s           s/ stttttttttttttt/ svsvssvvvvvvvvv/  JJJUss/ JUUUDvd/ JUUDdd/ UUDD/ dddd",black);
pistol("pistol_flintlock","      s/      gg        g/   JJJaUtttttttttt/  JUUUaaUsvvvvvvvd/ JUUUUUUUUUUUUUUUU/ JUDDDggaD/ UUD ddgd/ ggg",walnut);
pistol("flaregun","     s      d/    JJJJJJJJJJ/  tJUUUUUUUUUU/  vUDDDDDDDDDD/  vvssvv/ svvdd d/ svvddd/ svvd/ vvvd",rescue);
pistol("v29 needlepistol","   ttttttt/  stJJJJJJJttu/  vsUsvsvUUbss/  dsUUUUUUDddu/  JDDDDDDD/ JUUUd  d/ JUUDddd/ JUUD/ DDD",modern);
pistol("nailgun","    d/   JJJJJJJJJJ/  JUUUUUUsUUUUtt/  JUvsvUUsUUUDvv/   DDDDDDDD vv/    ss   vvsvv/   svd vvvsvv/   svvvvsvv/  vvvvsvv/ svvddv",rescue);


// Shoulder arms. The wood, nickel and polymer shades change with the model.
const musket="          s/          gg              t/       JJJasttttttttttttttttt/ JJJJJJUUUagUssssssssssssssss/JUUUUUUUDUUUUUUUUUagUUUUUUUag/JUUDDDDD ddgd/UDDD      dd/DD";
arms("rifle_flintlock longrifle_flintlock",musket,walnut,{},22);
arms("carbine_flintlock carbine_flintlock_double shotgun_paper",musket.replaceAll("tttttt","tttt").replace("ssssss","ss").replace("UUUagUUUUUUU","UagUUUU"),walnut,{},20);
arms("blunderbuss","          s          t/          gg        tt/       JJJasttttttttst/ JJJJJJUUUagUssssssvvt/JUUUUUUUDUUUUUUUUUsss/JUUDDDDD ddgd       st/UDDD      dd         t/DD",walnut);
const sport="           s            t/       JJJtttttttttttttttttt/ JJJJJJUUUssbsssssssssssssss/JUUUUUUUDUUUvJJJJUUUUU/JUUUDDDD ddssDDDDDD/UDDD      dd/DD";
arms("remington_700 savage_111f win70 weatherby_5",sport,walnut,nickel,22);
arms("oldguard_rifle","         tt   ttt/          ssstss/           d   d/"+sport,walnut,{},22,5);
arms("mosin91_30 mosin44 m1903","          s             s/       JJJttttttJJJJJJJsttttt/ JJJJJJUUUssbsssUUUUUUUssssss/JUUUUUUUDUUUvUUUUUUUUUUUsUU/JUUUDDDD ddsDDDDD/UDDD      dd/DD",walnut,{},22);
arms("garand m1a sks","        ss               s/       JttttttJJJJJJJJJJstttt/ JJJJJJUUssssvUUUUUUUsUUsssvv/JUUUUUUUDUUUUUUUUUUUUsUUsvv/JUUUDDDD ddsddddd/UDDD      dd vvvv/DD",walnut,{},22);
arms("ruger_1022 ruger_mini bbgun","         s            s/       Jttttttttttttttttt/ JJJJJJUUsvsvssssssssssss/JUUUUUUUDUUUUUUUUUUU/JUUUDDDD ddsDDD/UDDD      dd",walnut,{},20);
const lever="        s         t       s/       Jttttttttttttttttttt/ JJJJJJUtsssvsddddddddddddv/JUUUUUUUDsssssJJJJJJJJUUUUv/JUUUDDDD ddsddUUUUUUUUvvvvv/UDDD    d   d/DD       ddd";
arms("browning_blr marlin_9a marlin_1894c colt_lightning winchester_1887 sharps",lever,walnut);
arms("1895sbl",lever,walnut,nickel);
arms("henry_big_boy colt_ring colt_ring_36",lever.replace("tsssvs","gaaaag").replace("Dsssss","Daaaaa"),walnut);
const field="         t                s/        tttttttttttttttttttt/ JJJJJJJsssssvvvvvvvvvvvvvvv/JUUUUUUUDssssssJJJJJJJJsvvv/JUUUDDDD ddsdd JUUUUUUD/UDDD      dd   DDDDDDDD/DD";
arms("mossberg_500 winchester_1897 remington_870",field,walnut);
arms("mossberg_500_security remington_870_express mossberg_590",field,black,blueSteel);
arms("mossberg_930 m1014 SPAS_12","         s               t/        ttttttttttttttttttt/ JJJJJJJssvsvsvvvvvvvvvvvvs/JUUUUUUUDsssssJsJsJsJsJsvvv/JUUDDDDUDddsddUUUUUUUUDDD/DD    JUd dd  DDDDDDDDD/      UD",black);
arms("shotgun_s shotgun_410","          s/        tttttttttttttttttttt/ JJJJJJJssbsssvvvvvvvvvvvvvv/JUUUUUUUDUUUUUUUUUUU/JUUUUDDD ddsdd/UDDD      dd",walnut);
arms("shotgun_d combination_gun browning_a5 remington_1100","          s/        tttttttttttttttttttt/ JJJJJJJssbsssvvvvvvvvvvvvvv/JUUUUUUUDsssssbbbbbbbbbbbbbb/JUUUUDDD ddsdUUUUUUUvvvvvvvv/UDDD      dd",walnut);
arms("m6_asw handmade_carbine pipe_combination_gun pipe_rifle pipe_shotgun pipe_double_shotgun","        t     t/        sbbbbbssttttttttttt/ JJJJJJJUUsvsssvvvvvvvvvvvv/JUUUUUUUDUUUUUDJJJUUUU/JUUUDDDD ddsdd UUUUUDD/UDDD      dd",walnut);
arms("pipe_pistol remington_870_breacher","    t            t/   stttttttttttttt/  Jsssvsvvvvvvvvvv/  JUUDssJJJJJJUsvv/ JUUD ddUUUUUUD/ JUUD/ UUD",black,{},14);
const bull="            tttttt/           v     v/ JJJJJJJJJJttttttttttttttt/JUUUUsvsvsUsvssvvvvvvvvvvv/JUUUDDDDDDJUUUUsJJJJJJsdd/D  sssv    JUD dUUUUUD/   vvvv    JUddd DDDDD/   vvvd    UD";
arms("ksg ksg-25 tavor_12 dp-12",bull,black);
arms("BP_12 steyr_aug iwi_tavor_x95_300blk famas",bull,green);
const ar="          tttttt      s/         v     v     ss/ JJJJJJsttttttttJJJJJJttttts/JUUUUUUusssvsssvUUUUUUvsvvsv/JUUDDDDvsvvvvvvvDDDDDD/UDD     vvddsssv/DD      vd  vssv/       vvd  vsvv/       dd    vsvv/             dddd";
arms("ar15 ar15_retool_300blk ar10 ar_357sig m16a4 m27iar h&k416a5 hk417_13 sig552 mkg_guard",ar,black);
arms("acr acr_300blk scar_l scar_h arx160 m7 sig_mcx",ar.replace("tttttt ","ttt    ").replace("v     v","v v    "),sand);
arms("hk_g36",ar,green);
arms("fn_fal hk_g3 m14ebr mosin44_ebr mosin91_30_ebr","         s             s/        ttttttttttJJJJJsttttt/ JJJJJJJUsssvvsssvUUUUUvsvvsv/JUUUUUUDDsvvvvvvvvDDDDDD/JUUDDDD vvdd dsssv/DD      vd   vsssv/       vvd   vsssv/       dd    ddddd",black,{},22);
arms("m1918",ar,walnut);
const ak="        s             s/       tttttttJJJJJJJJsttttt/ JJJJJJsssvssvUUUUUUUUsssvvv/JUUUUUUDvvvvvvDDDDDDDD/JUUDDDDDvvdsssv/UDD     vd  vssv/DD     vvd   vssv/       dd     vssvv/                vv";
arms("ak47 aksemi",ak,walnut);
arms("saiga_12 saiga_410 USAS_12",ak,black);
arms("draco oa93 mkg_banshee ar_pistol","  s            s/ sttttttttJJJJJsttt/ sssvsssvvUUUUUUsvv/ vvvvvvvvvDDDDD/  vvddvssv/  vd  vssv/ vvd   vssv/ dd     vvv",black,{},16);
const scout="         ttt    ttt/         vssttttvss/           dv   d/       JJJttttttttttttttttttt/ JJJJJJUUUssbsvvvssssssssssss/JUUUUUUUDUUUvJJJJUUUUUD/JUUUDDDD ddssDDDDDDDD/UDDD      dd svvv/DD           dddd";
arms("M24",scout,green,{},22,4);
arms("SVD",scout,walnut,{},22,4);
arms("m2010 m110a1 rm11b_sniper_rifle",scout,black,{},22,4);
arms("tac50 m107a1 as50 bfg50 m2browning_sawn","        tt    ttt/        vsttttvss           t/          d   d             s/JJJJJJJttttttttttttttttttttss/JUUUUUUsvsbsvsUsUsUsvvvvvvvvs/JUDDDDDvvvvvvvDDDDDD        v/DD     vvdsvvv   d/      vvd vvvv  vs/      dd  dddd vd",black,{},23,4);
const mp="        t         t/       ttttttttttttttt/JJJJJJJsvsvsvUUUUUUvvv/UUUUUUDvvvvvvDDDDDD/UD     vvddsvv/D     vvd  svv/      vd    svv/      dd    vsv/             dd";
arms("hk_mp5 hk_ump45 hk_ump45_retool_40 hk_ump45_retool_9mm",mp,black,{},18);
arms("hk_mp5sd",mp.replace("tttttt/","ttttttttttt/").replace("UUUvvv","UUUvssssssss").replace("DDD/","DDDvvvvvvvv/"),black,{},21);
arms("hk_mp5k hk_mp5_semi_pistol skorpion_61","  s        s/ sttttttttttttt/ ssvsvvUUUUUvvv/ vvvvvvDDDDD/  vvddsvv/ vvd   svv/ vd    svv/ dd     dd",black,{},14);
arms("tec9 smg_luty","   t           t/ ttttttttttttttttt/ ssbsvvvsvsvsvsvsvv/ vvvvvvvsvsvsvsvs/  vvd svv/ vvd  svv/ vd   svv/ dd   svv/      ddd",black,{},15);
arms("uzi mac_10 mac_11 carbon_pistol","   s         s/  ttttttttttttt/  svssvsvsvsvsvtt/  vvvvvvvvJJJJJvv/    svvdd UUUUD/    svvdd/    vvv/    ssv/    ssv/    ddd",black,{},14);
arms("kriss_vector kriss_vector_9mm TDI rm2000_smg rm228","      s           s/     tttttttttttttt/JJJJJsssvsvsvvvvvsstt/U   DvvvvvvUsUUUUsddd/U     vvddJUUUUUDD/     vvd  UUUUUD/     vd   svv/          svv/          svv/          ddd",black,{},17);
arms("tommygun","         s         s/        ttttttttttttttttt/ JJJJJJJsssvsvsvsvvvvvvvv/JUUUUUUDvvvvvvvvvJJJJJ/UDDD   JUd ssssv UUUUD/DD    JUD vsvsvvv/      UD  vsdvvsv/           vvvvv",walnut);
arms("sten american_180 calico hipoint_3895 asr_10mm ksub2000 cx4","       t     t/      tttttttttttttttt/ JJJJJsssvvsUUUUUUUvvv/J   JvvvvvvvDDDDDDDD/UUUUU vvddsvv/D     vd  svv/     vvd  svv/          ddd",black,{},18);
arms("briefcase_smg","      tttttt/      v    v/ttttttttttttttttttt/svvvvsvvvvvvsvvvvvs/sggssssssssssssggss/svvvvvvvvvvvvvvvvvs/svvvvvvvvvvvvvvvvvs/svvvvvvvvvvvvvvvvvs/svvvvvvvvvvvvvvvvvs/vvvvvvvvvvvvvvvvvvv",black,{},14,2,0);


// Heavier silhouettes and energy weapons
const heavy="        tttt    tttt/       ts  s    v  v      s/     tttttttttttttttttttttttt/JJJJJssvvssvsssvsvsvsvvvvvvvv/UUUUDvvggagagvvUUUUUUUddds/DD   vdJJJJJJJDddddddd  s/    vvdJUUUUUUD     d  s/    dd UUUUUUUD      ds/       DDDDDDDD      sv";
arms("m249 m250 m240 m60 PKM",heavy,green,{},23,4);
arms("m2browning rm298 m1919browning m1919browning_stinger",heavy,black,{},23,4);
arms("rm614_lmg",heavy,modern,{},23,4);
arms("m134 bigun m1874_gatling","     tttt/    t   s      t        t/ tttttttttttttttttttttttttt/ vssvsssvvvssvsvvvvvvvvsvsv/ dsagagaavsbbbsbbbbbbbbsssv/ vdsssssddvssvsvvvvvvvvsvsv/ vdsssss d     d        d/   svvsv/   vvvvd",black,{},23,3);
arms("m3_carlgustav AT4 LAW atgm_launcher mininuke_launcher surv_rocket_launcher","         tt    t/         s     s/ttJJJJJJJsstttttsJJJJJJJJJtt/ssUUUUUUUssvvsvssUUUUUUUUUss/vvUUUUUUUvvvvvvvvUUUUUUUUUvv/ddDDDDDDDsvvssvvvDDDDDDDDDdd/        vvd d  vd/        vd     vd/        dd",green,{},22);
arms("RPG","          t            g/         ts         JJUUUJ/tttttttttttttttttttJUUUUUUJa/ssvvvJJJJJJsvvvJJJJUDDDDDDUU/     UUUUUUsvvvUUUU  DDDD/       svd  svd/       vd   vd",green,{},22);
arms("m202_flash","         tttt/        s   s/ttJJJJJJJJJJJJJJJJJJtt/ssUUUUUUUUUUUUUUUUUUss/vvDDDDDDDDDDDDDDDDDDvv/ssUUUUUUUUUUUUUUUUUUss/vvDDDDDDDDDDDDDDDDDDvv/    svd   svd/    vd    vd",green);
arms("m79 launcher_simple","         t      t/        tstttttttttt/ JJJJJJJsvvsssssssss/JUUUUUUDvvvsvvvvvvvv/JUUDDDD ddsJJJJUUUU/DD       dd",walnut,{},17);
arms("m320 triple_launcher_simple","   tt/   sv   t/  tttttttttttttt/  ssvvsssssssssv/  vsvvsvvvvvvvvv/  vvvvsssvvvvvvv/  vvddssv/  vv  svv/ vd   vv",sand,{},14);
arms("mgl rm802 streetsweeper mark19","         tttt/         svvs/JJJJJttttttttttttttttttt/UUUUUsssssvsssvsvvvvvvvv/UDDDDvvsstttttssUUUUUUU/DD   vvsvssvsssvvDDDDDD/    vvdvsdvvvvdvv/    vd  vssvvssv/         vvvvvv",black,{},20);
const energy="         uuutttt/          svvvd        t/ JJJJJJJJtttttttJJJJJJJJuutt/JUUUUUUDUsvvsgsvUsUsUsUDsssv/JUDDDDDDDsvsvvsvUsUsUsUDvvvd/UD      vvvvvvvvDDDDDDDD/D      vvd  JUUUD/       vd   DDDDD";
arms("laser_rifle hub_precision_laser hub_rapid_laser laser_rifle_cheap",energy,modern);
arms("rm51_assault_rifle rm88_battle_rifle rm20 rm120c carbon_rifle",energy,black);
arms("needlegun hk_g80 coilgun rebar_railgun heavy_rail_rifle",energy,white);
arms("emp_gun hub_concussive_pulse_rifle hub_gravitic_rifle hub_arc_rifle plasma_rifle",energy,green,{u:"#f2bd82",g:"#b5edcf"});
arms("laser_cannon plasma_gun","         ttttt/        s    s     t  t  t/ JJJJJJttttttttttttsttsttst/JUUUUUUsvvuuuvvsuussuusuuss/JUUUUUUsvvvvvvvsuussuusuuss/JUDDDDDsvvuuuvvsuussuusuuss/DD      vvvvvvvvvvvdvvdvvdv/       vvd  svv/       vd   svv",modern);
const spray="   JJJJJJ/  JUUUlUUD   t/  JUUUDUUD  ss/  DUUUUUUDtttttttttttttttstt/JJJJJJJJJJssvsvvvvvvvvvvvvvv/UUUUUUUUUDvvvvvUUUUUUD/DD      vvd  s    sv/       vvd  s     sv/   dddddddds";
arms("flamethrower rm451_flamethrower flamethrower_simple",spray,rescue);
arms("professional_chemical_thrower chemical_thrower watercannon",spray,green);
arms("super_soaker",spray,modern,{s:gold,t:red,v:amber});
arms("paintballgun","         JJJJJJ/        JUUUUUUD/         DDDDDD/           s/  ttttttttttttttttttttt/ tsbsssvsvvvvvvvvvvvvvv/ svssvvvsJUUUD/ svvd  vv  UD/  dd   vd/       dd",green,{},18);
arms("flamethrower_crude","   stttttt/    s  g/  tttt/  JJJJ/  UUUU/  UUDD/  UUUU/  DDDD",rescue,{},9,4,0);
// Stringed and thrown weapons have dedicated vertical silhouettes.
function bow(ids,len,spread,material,compound=false,recurve=false){
    function draw(x,y,l,width){
        const a=y-l,b=y+l,bend=Math.floor(l*.55),tip=recurve?x+2:x;
        line(tip,a,x,b,slate);
        for (const s of [-1,1]){
            const path=[tip,y+s*l,x,y+s*(l-2),x+width-2,y+s*bend,x+width,y+s*3,x+width,y];
            for(let n=0;n<path.length;n+=2)line(path[n],path[n+1],path[n+2]??path[n],path[n+3]??path[n+1],material.U,2);
            trail(material.J,...path);
            if(compound){
                line(x,y+s*l,x+4,y-s*(l-2),teal);
                oval(x,y+s*l,2,2,slate);r(x-1,y+s*l-1,2,2,silver);r(x,y+s*l,1,1,ink);
                line(x+width-2,y+s*bend,x+width-2,y+s*3,teal);
            }
        }
        r(x+width-1,y-2,3,6,material.D);dash(x+width-1,y-2,3,gold);dash(x+width-1,y+3,3,amber);
        if(compound){r(x+width+1,y-3,4,2,slate);dash(x+width+1,y-3,3,silver)}
    }
    ground(ids,()=>draw(15-Math.floor(spread/2),15,len,spread),7);
    hold(ids,()=>draw(22-spread,16,Math.round(.8*len),spread));
}
bow("shortbow",10,7,walnut);
bow("longbow selfbow reach_bow",13,9,walnut);
bow("compositebow_short",10,7,sand,false,true);
bow("compositebow",13,9,sand,false,true);
bow("compbow compbow_high compbow_low",12,9,black,true);
bow("woodgreatbow",14,11,walnut);
bow("compgreatbow",14,11,sand,false,true);
function cross(ids,material,len,half,repeat=false,wheels=false){
    function draw(end,y,w,h){
        const start=end-w;
        for (const s of [-1,1]){
            line(end-4,y+s*h,end-4-Math.ceil(w*.42),y,slate);
            line(end-4,y+s*h,end-1,y,material.U,2);
            line(end-4,y+s*h,end-1,y,material.J);
            if(wheels){oval(end-4,y+s*h,2,2,slate);r(end-5,y+s*h-1,2,2,teal)}
        }
        r(start,y-1,w,3,material.U);
        dash(start,y-1,w,material.J);dash(start,y+1,w,material.D);
        line(start,y+3,start+3,y,material.U,2);
        dash(start+3,y,w-1,silver);
        if(repeat){panel(end-11,y-5,9,5,slate,silver,deep);dash(end-10,y-4,7,silver)}
    }
    ground(ids,()=>draw(16+Math.floor(len/2),16,len,half,repeat));
    hold(ids,()=>draw(29,15,Math.round(.78*len),Math.round(.75*half),repeat));
}
cross("hand_crossbow",black,14,7);
cross("crossbow_makeshift",walnut,21,10);
cross("compositecrossbow bullet_crossbow",sand,22,11);
cross("rep_crossbow",walnut,23,11,true);
cross("compcrossbow",black,23,11,false,true);
cross("crossbow_carbon",black,23,11,true,true);
cross("huge_crossbow launcher_ballista",walnut,27,13);
arms("speargun airspeargun doublespeargun","                         t/tttttttttttttttttttttttttttt/ssssvssssssssssssssssssv t/  ssvJJJJJJJJJJJJJJJJJJD/  vvdd/  vd/ vd",modern,{},20);
arms("minispeargun","                t/tttttttttttttttttt/ssvsssssssssssv t/  svJJJJJJJJJJD/  vd/ vd",modern,{},14);
for(const [id,c] of [["slingshot",walnut],["wristrocket",black]]){
    const draw=()=>{
        trail(amber,0,-9,5,-6,11,-9);
        for(const dir of [-1,1]){
            const x=dir<0?0:10;
            r(x,-9,2,5,c.U);line(x,-5,5,0,c.U,2);line(x,-5,5,0,c.J);
            dash(x,-9,2,gold);
        }
        r(4,0,4,9,c.U);r(4,0,1,9,c.J);dash(4,6,4,c.D);
        if(id==="wristrocket")trail(silver,7,3,11,9,0,9,4,3)
    };
    ground(id,()=>at(10,16,draw),7);hold(id,()=>at(16,15,draw));
}
for(const [id,short] of [["sling",true],["staff_sling",false],["atlatl",false]]){
    const draw=()=>{
       if(id==="atlatl"){line(0,9,12,-11,walnut.U,2);line(0,9,12,-11,amber);line(12,-11,10,-10,gold);line(0,9,-2,9,rust)}
       else{trail(sand.J,0,7,-2,-4,4,-8,10,-5,0,7);oval(5,-7,4,2,walnut.U);dash(3,-8,5,amber);if(!short)line(-5,12,3,-4,walnut.U,2)}
    };
    ground(id,()=>at(12,15,draw),7);hold(id,()=>at(17,16,draw))
}


arms("revolver_shotgun","   s           t/ sssttttttttttttt/ svssvsvsvvvvvvvv/  vvsvsvsvvvvvvvv/  JUUDsss/ JUUDddd/ JUDD/ UUD",walnut,{},14);
cross("slingshot_cannon",black,26,10,false,true);
arms("cannon_3in_ordnance cannon_3in_makeshift","      tttttttt             t/   sttsssssssssttttttttttttts/  sssssssssssssssssssssssssss/   vvvvvvvvvvvvvvvvvvvvvvvvvv/     JJJJJJJJJJUUUUUUUUDDD/ DDDDDDDUsUsUsUUUDD/       JU  s  UD/       J JJgJJ D/       JU  s  UD/        UUsUsUU/          DDD",walnut,{},22,5,.14);

// Magazines. No status lights or protruding rounds on empty-capable containers.
function boxMag(ids,w,h,curve=0,finish=black,stripe=false){
    ground(ids,()=>{
        const y0=24-h, x0=16-Math.floor((w+curve)*.5);
        for(let y=0;y<h;y++){
            const t=y/(h-1),x=x0+Math.round(curve*t*t),Y=y0+y;
            dash(x,Y,w,finish.U);
            dash(x,Y,1,finish.J);
            dash(x+w-2,Y,2,finish.D);
            if(y>2&&y<h-3){
                if(w>8){
                    dash(x+3,Y,1,finish.D);dash(x+4,Y,1,finish.J);dash(x+w-4,Y,1,finish.D)
                }else if(y%3===1)dash(x+2,Y,2,ink);
                if(stripe&&Math.abs(t-.55)<.12)dash(x,Y,w,amber);
            }
            if(y===0){dash(x,Y,w,silver);dash(x+1,Y,w-2,finish.D)}
            if(y===1||y===h-2)dash(x,Y,w,finish.D);
            if(y===h-1){dash(x-1,Y,w+2,deep);dash(x-1,Y-1,w+2,finish.J)}
        }
    },Math.floor(w/2)+3)
}
boxMag("usp45mag usp9mag m9mag ppq45mag 90two40mag bhp40mag bhp9mag_13rd bhp9mag_15rd deaglemag p320mag_13rd_357sig ppq9mag_10rd px4_40mag px4mag sig40mag cz75mag_12rd hptjcpmag hptjhpmag ppq40mag_12rd ppq40mag_14rd ppq9mag_15rd ppq9mag_17rd hptc9mag_10rd hptc9mag_15rd hptcf380mag_10rd",7,15,-2);
boxMag("m1911mag p38mag mosquitomag sw22mag wp22mag sigp230mag",6,15,-2,{J:silver,U:slate,D:deep});
boxMag("ccpmag fn1910mag j22mag kp32mag kp3atmag kpf9mag ppkmag rugerlcpmag taurus_spectrum_mag hptc9mag_8rd hptcf380mag_8rd",6,12,-1);
boxMag("glock40bigmag glockbigmag glock17_22 m9bigmag glock_21mag26 m1911bigmag cz75mag_20rd cz75mag_26rd glock20bigmag hipoint_3895mag",7,19,-2);
boxMag("mp5mag skorpion61mag kriss_mag kriss_vector_9mm_mag tdi_mag",7,19,4);
boxMag("mp5bigmag",7,22,6);
boxMag("stenmag tec9mag ump45mag mac10mag mac11mag thompson_mag ump40mag ump9mag uzimag",7,20);
boxMag("thompson_bigmag",8,22);
boxMag("survivor9mm_mag smg_40_mag smg_45_mag thompson_makeshiftmag ump45_makeshiftmag",7,19,0,black,true);
boxMag("akmag10 ruger10 stanag10 augmag_10rd hk417mag_10rd m14smallmag",11,11,1);
boxMag("stanag5 ruger5 blrmag ruger1022mag",10,8);
boxMag("akmag20 SVDmag",10,15,4);
boxMag("akmag30 ruger1022bigmag",10,19,7);
boxMag("akmag40",10,22,9);
boxMag("ar10mag_20rd m14mag m1918mag m2010mag falmag g3mag hk417mag_20rd stanag20 scarhmag ruger20",11,16,1);
boxMag("m107a1mag tac50mag as50mag",14,16,0);
boxMag("augmag_30rd g36mag_30rd ruger30 scarhmag_30rd carbonmag_223",11,18,3);
boxMag("stanag40 augmag_42rd m1918bigmag falbigmag",11,21,4);
boxMag("stanag60 stanag100",14,22,4);
boxMag("saiga10mag saiga410mag_10rd USAS10mag",13,19,3,green);
boxMag("survivor223mag ar10_makeshiftmag fal_makeshiftmag g3_makeshiftmag hk417_makeshiftmag m14_makeshiftmag ruger_makeshiftmag scarh_makeshiftmag",11,16,0,black,true);
boxMag("5x50_50_mag hk_g80mag 8x40_50_mag 20x66_10_mag",12,15,0,modern);
boxMag("5x50_100_mag 8x40_100_mag 20x66_20_mag",14,19,0,modern);
boxMag("20x66_40_mag",16,21,0,modern);
boxMag("8x40_10_mag",7,14,0,modern);
boxMag("8x40_25_mag",7,19,0,modern);
boxMag("nailmag",6,17,1,black,true);
function drum(ids,radius,centers=[16],c=black){
    ground(ids,()=>{
        panel(12,5,8,13,c.U,c.J,c.D);r(14,5,4,1,deep);
        for(const x of centers){
            const y=24-radius;
            oval(x,y,radius,radius,c.D);oval(x,y-1,radius-1,radius-1,c.J);
            oval(x+1,y,radius-1,radius-1,c.U);oval(x+1,y,3,3,c.D);oval(x+1,y-1,1,1,c.J);
            dash(x-2,y-3,3,c.D);dash(x+3,y+2,2,c.D)
        }
    })
}
drum("thompson_drum stanag60drum stanag50 akdrum75 a180mag g3bigmag saiga30mag saiga410mag_30rd scarhbigmag USAS20mag drum_mag50",8);
drum("glock40drum50rd glock_drum_50rd glock21drum40rd glock20drum50rd",6);
drum("stanag100drum stanag150 augmag_100rd g36mag_100rd ruger100 glock_drum_100rd",6,[9,22]);
drum("ruger90 stanag90",8,[13]);
drum("gatlingdrum240",10,[16],green);
drum("8x40_250_mag 8x40_500_mag",9,[16],modern);
for(const [id,n] of [["38_speedloader5 45_speedloader5 8x40_speedloader5",5],["38_speedloader6 40_speedloader6 44_speedloader6 9mm_speedloader6",6],["38_speedloader",7],["22_speedloader8",8]]){
    ground(id,()=>{
        oval(16,17,9,8,deep);oval(16,15,9,8,slate);oval(16,15,8,7,teal);
        for(let i=0;i<n;i++){
            const a=i*2*Math.PI/n,x=Math.round(16+6*Math.sin(a)),y=Math.round(15-5*Math.cos(a));
            oval(x,y,2,2,slate);oval(x,y,1,1,deep)
        }
        oval(16,15,3,3,deep);oval(16,14,2,2,silver);dash(15,14,3,slate)
    })
}
ground("garandclip",()=>stamp(["t          t","tt        tt","st        ts","svttttttttvs","ssvvvvvvvvss","ssddddddddss","stvvvvvvvvss","ssvvvvvvvvss","ssttttttttss","vsvvvvvvvvsv","vssssssssssv"," vvvvvvvvvv"],10,11),8);
ground("3006_clip 762x39_clip 762R_clip",()=>{
    line(6,17,24,12,slate,4);line(6,17,24,12,silver);line(6,20,24,15,teal);
    for(let i=0;i<5;i++)r(8+4*i,18-i,1,1,deep);r(6,15,2,5,teal);r(24,11,2,5,teal)
});
ground("m74_clip",()=>{for(let i=0;i<4;i++)panel(8+4*i,6,5,17,green.U,green.J,green.D);tile(7,10,19,5,slate);dash(8,11,16,teal)});
for(const [ids,c] of [["calicomag",black],["shot_speedloader6 shot_speedloader8",green],["marlin_tubeloader",sand]]){
    ground(ids,()=>{line(6,20,22,7,c.D,4);line(6,20,22,7,c.U,3);line(6,20,22,7,c.J);r(5,19,2,5,teal);r(23,7,2,4,deep)})
}
function belt(ids,height,color){
    ground(ids,()=>{
        const path=[15,13,12,13,16,17];for(let i=0;i<path.length;i++){
            const x=4+4*i,y=path[i]-Math.floor(height/2);
            r(x,y,4,height,color.D);r(x,y+1,2,height-2,color.J);
            r(x+1,y+1,2,height-2,color.U);dash(x,y,4,ink);
            r(x-1,y+Math.floor(height/2),5,3,deep);dash(x,y+Math.floor(height/2),3,teal)
        }
    },12)
}
belt("belt223 belt277 belt3006 belt762R belt308",10,black);
belt("belt25mm belt50",14,black);
belt("belt40mm",10,green);belt("shotbelt_20",8,sand);
// Batteries and tanks are defined in the MAGAZINE class too.
function battery(ids,w,h,c){
    ground(ids,()=>{
        const x=Math.floor((32-w)/2),y=24-h;
        panel(x,y,w,h,c.U,c.J,c.D);
        r(x+2,y-2,4,3,deep);dash(x+2,y-2,4,red);r(x+w-6,y-2,4,3,deep);dash(x+w-6,y-2,4,teal);
        dash(x,y+2,w,ink);tile(x+3,y+4,w-6,6,slate);dash(x+4,y+5,w-8,gold);dash(x+4,y+7,w-10,silver)
    },Math.ceil(w/2))
}
battery("battery_car",21,14,black);battery("battery_motorbike battery_motorbike_small sea_scooter_battery",15,11,black);
battery("storage_battery large_storage_battery",25,17,green);
battery("small_storage_battery",16,12,green);battery("medium_storage_battery",20,15,green);
function cell(ids,w,h){
    ground(ids,()=>{
        const x=16-Math.floor(w/2),y=24-h;
        panel(x,y,w,h,modern.U,modern.J,modern.D);
        r(x+2,y-2,w-4,3,deep);dash(x+2,y-2,w-4,silver);
        for(let i=3;i<w-2;i+=3)r(x+i,y-1,1,2,gold);
        tile(x+2,y+3,w-4,7,deep);dash(x+3,y+4,w-6,moss);r(15,y+6,2,2,lichen);
        dash(x+1,21,w-2,teal)
    },Math.floor(w/2)+1)
}
cell("huge_atomic_battery_cell",18,19);cell("heavy_atomic_battery_cell laser_pack reloaded_laser_pack",15,18);
cell("medium_atomic_battery_cell hub_talon_cell",12,17);cell("light_atomic_battery_cell plut_cell",10,15);cell("light_minus_atomic_battery_cell",9,13);
function cylinder(ids,w,h,c,band=gold){
    ground(ids,()=>{
        const x=16-Math.floor(w/2),y=24-h;
        r(x,y+1,w,h-2,c.D);r(x+1,y,w-2,h,c.U);r(x+1,y+2,2,h-4,c.J);r(x+w-3,y+2,2,h-3,c.D);
        dash(x+2,y,w-4,c.J);r(13,y-3,6,3,slate);dash(13,y-3,6,silver);
        r(x,y+4,w,3,band);dash(x+1,y+4,3,bone);r(x+3,y+8,w-6,3,deep)
    },Math.floor(w/2)+2)
}
cylinder("pressurized_tank fuel_bunker",16,17,rescue);
cylinder("pressurized_tank_chem",16,17,green);
cylinder("aux_pressurized_tank rm4502",10,15,rescue);
cylinder("rm4504",12,17,rescue);
cylinder("plasma",10,16,modern,silver);
cylinder("nitrox",11,17,green,cold);
cylinder("nanomaterial",11,16,white,blue);


// Pneumatic and salvage pieces.
const pressure="            ttttttttt/           tsbsssssssv/      ttttttddddddddddtttttt/JJJJJJvsbsvsvsvvvvvvvvvvvvvv/UUUUUDvsvvvsvvJJJJJJJJJUU/UD    vvddsvvvUUUUUUUUD/D     vd  svvv/     vd   vvvv";
arms("tihar helsing pneumatic_shotgun",pressure,walnut);
arms("nailrifle",pressure,rescue);
arms("bola_net_launcher","         s/   JJJJJJJJJtttttt/  JUUUUUUUUsvsvsvs/JJJDDDDDDDUsssssss/UUUvsvsvsvsvvvvvvvv/UD  svd ds/    vd  vd",modern,{},16);
arms("rebar_rifle laser_maxim",energy,walnut);
arms("recon_mech_laser recon_mech_laser_rebuilt unbio_blaster_gun",energy,modern,{g:red,u:gold});
arms("gatling_mech_laser gatling_mech_laser_rebuilt","         tttt/     JJJJsvvsJJJJJt  t  t/ ttJJUUUUUUtUsUsUssuusuuuss/JUUUUsvsvsvvUsUsUsvsvsvsvsv/UUUUUssuuussUsUsUssuusuuuss/UDDDDDsvsvsvUsUsUsvsvsvsvsv/DD    vvddvvDDDDDDsuuuuuuus/      vd   UUUUD/      vd   DDDDD",modern,{},22,4);
arms("hub_talon_laser","      tttttt/  JJJJsuuuuvtt/  UUsUsvvsvvss/  UUsUsuuuuuss/  DDDDvsvsvsvv/    svsvv/   ss  sv",modern,{},13);

// Ground-only attachments. Detached from the weapon, optics and barrels read in profile.
function part(ids,shape,colors=black,slope=.29){
    const rows=shape.split("/"),w=Math.max(...rows.map(row=>row.length)),h=rows.length;
    const pal={...paints,...colors};
    for(const row of rows)for(const p of row)if(!pal[p]&&p!==" ")throw Error("Bad swatch "+p+" "+ids);
    ground(ids,()=>{
        for(let x=0;x<w;x++)for(let y=0;y<h;y++){
            const c=pal[rows[y][x]];
            if(c)r(Math.floor((32-w)/2)+x,Math.round(17-h/2+y+(w/2-x)*slope),1,1,c);
        }
    },Math.max(5,Math.round(.45*w)))
}
part("rifle_scope rifle_scope_mod riv_scope tele_sight","          tt        tttt/ tttt    svv      ttsssu/ttssvtttttttttttttsssssu/bsssvssvssgssvssssssvvut/bsssvvvvvvdvvvvvvvssvvut/ vvvv  dv    dv   vvvvvv/       dv    dv     vvvv/      tttttttttt");
part("acog_scope acog_scope_mod bow_scope","      ttttt/    stsssvv/ ttstttttttt/Jsssvsssvsvsu/Jssvvsvvvvvvt/ vvvvsvvvvvd/     s  s/   tttttttt",sand);
part("pistol_scope tele_sight_pistol","      tt   tt/ stttttttttssu/bsssvsssvvvssu/bsvvvsvvvvvsst/ vvv v  v  vv/    tttttt");
part("holo_sight","  tttttt/ tsvvvssv/ svtuusvv/ svcttsvv/ svtxusvvtttt/ svtuusvvsvss/ svvvvsvvvvvd/ svsssvsvvsvv/vvvvvvvvvvvvvv/tttttttttttttt",black,.04);
part("hybrid_sight","           ttttt/          ssvuvv/  stttt   ssucuv/ ttsssvtttssuxuvt/ bsvvvvsvvssttuvs/ svsssvvvvvvvvvvv/ vvsvvvvvsvssvsvv/tttttttttttttttttt",black,.04);
part("red_dot_sight","   ttttt/  svuuusv/  suttutv/  sutxutv/  svttuvv/ ssvvvvsvvt/ svssvsvvsv/tttttttttttt",black,0);
part("laser_sight rail_laser_sight","   ttttttt/   svsvsvsv/ sttttttttss/ svsvvvvvsvsr/vvvvsbbbbvvsx/ vvvvssssvvsr/  ddddddddd");
part("improve_sights offset_sights offset_sights_mod","  tt   tt/ ssb   sbs/ ss    svv     g/ sstttttsv    tbt/ ddddddddv   svvsv/tttttttttt  tttttt",black,.08);
part("offset_sight_rail offset_sight_rail_mod"," t t t t t t t/ ststststststs/vvvvvvvvvvvvvvv/  sd       sd/  ss       ss");
part("suppressor mp5sd_suppressor riv_suppressor","    tttttttttttttttt/  ssvsssssvssssssvssv/ttsvsvsvvvsvsvsvvvvvd/vvsvsvvvvvdvvvvvvvvvd/  vvvvvvvvvvvvvvvvvv/    ddddddddddddddd",black,.5);
part("suppressor_compact","   ttttttttt/  svsssssvssv/ttsvsvsvvvvsv/vvsvvvvvvvvvd/  vvvvvvvvvv",black,.45);
part("shot_suppressor","    tttttttttttttttttt/   ssvssvsssssssssvssss/tttssvssvsvsvsvsvsvsssv/sssvsvvvvvvvvvvvvvvvvvv/vvvvsvsvsvsvsvsvsvsvsvv/   vvvvvvvvvvvvvvvvvvvv/    dddddddddddddddddd",black,.4);
part("crafted_suppressor shot_crafted_suppressor","    ttttttttttttttttt/  ssUUsvsvsvsvsvUsvssv/ttsvUUvsvsvsvsvsUsvvvd/vvsvUUvvvvvvvvvvUvvvvv/  vvDDvvvvvvvvvvDvvvvv/    ddddddddddddddddd",sand,.45);
part("bottle_suppressor","       ttttttttttttt/     ttbbsbbbbbbbsbt/tttstbbssttttttttsbt/vvvstsssUUUUUUUUUsst/    sttsUUUUUUUUUsss/      ssvvvvvvvvsvss/        vvvvvvvvvvv",modern,.4);
part("filter_suppressor","  tttttttttttt/ stJJJJJJJJJJJs/ttvUUUUUUUUUUUsv/vvvUUUUUUUUUUUsv/ svDDDDDDDDDDDv/  vvvvvvvvvvvv",rescue,.45);
part("muzzle_brake muzzle_brake_mod barrel_ported","    tttttttttttt/   svvsvvsvvsssv/tttssvssvssvvsvv/sssvvvsvvsvvvsvv/   vvvvvvvvvvvvv");
part("barrel_small","    ttt/ tttssstttttttttttttttt/ svvsssvsvvvvvvvvvvvvvv/ vvv   d",black,.38);
part("m203 m203_mod m320_mod m320_mod_mod pipe_launcher40mm","    tttttttttttt/ sttttttttttttttttt/ svssvvssvsvsvsvsvsu/ vvvsvvsstststststsu/  vvsssvsvsvsvsvsvss/  svvdsvvvvvvvvvvvv/  vv  v");
part("masterkey masterkey_mod u_shotgun u_shotgun_mod rm121aux rm121aux_mod M6_shotgun combination_gun_shotgun combination_gun_shotgun_pipe lemat_revolver_shotgun","  ttttttttttt/ tstttttttttttttttttttt/ svsvsssvvvvsvvvvvvvvvv/ vvvvvvvJJJJJJJJssssssv/  vvdd  JUUUUUUDvvvvvvv/  v     DDDDDDDD",black);
part("pistol_bayonet inter_bayonet","      s/      s  ccccccccccc/tttttttccbbbbbbbbb/UUUUUUtbbbbbbbbb/vvvvvvsvvvvvv/      s",walnut,.5);
part("grip grip_mod breacher_grip","tttttttttt/sssvsvvvss/ vvvvvvvv/  tsbssv/  ssvsvv/  tvvvsv/  ssvsvv/  tvvvsv/  ssvsvv/  svvvsv/  svvvsv/ tttttttt/ vvvvvvvv",black,.18);
part("pistol_grip light_grip carbon_grip fluted_grip","   tttttttt/  svsvsvvvsv/  ssvvvvsvv/  svssvvvd/  svsvssvd/ svvssvvd/ svsvsvvd/ svvssvvd/ svsvsvvd/svssvvvvd/svvvvvvdd/vvvvvvvd",black,.16);
part("adjustable_stock recoil_stock pistol_stock stock_small carbon_stock"," JJJJJJJJJJJtttttt/ JUUUUUUUUUUsvsvsv/JUUsssUUUUUUvvvvvv/JUUUUUUUUUDD/JUUUDDUUDD/JUUUDDDDD/JUUD DD/JUD/UDD/DD");
part("folding_stock wire_stock"," tt/ sttttttttttttttt/ svvvvvvvvvvvvsvv/ sv       ss  svv/ sv     ss    svv/ sv   ss/ sv ss/ sss/ sv/ vv");
part("cheek_pad"," ssssssssssssssss/stJJJJJJJJJJJJtts/svUUUUUUUUUUUUUsv/svUUUUUUUUUUUUUsv/svDDDDDDDDDDDDDsD/ssvvvvvvvvvvvvvsv/ dd            dd",green);
part("bipod bipod_mod","       ttttt/      svvvvsv/      ssbbssv/       vvsvv/      ss  ssv/     sv    sv/    sv      sv/   sv        sv/  sv          sv/ sv            sv/ sv            sv/tttt          tttt/vvvv          vvvv",black,0);
part("match_trigger tuned_mechanism"," tttttttttt/ ssbvssvsvv/ vvvvvvvvvv/    ss/    sv/    sv/     ss/      sst/       vv",black,.1);
part("glockswitch dias llink autofire universal_autolink","  ttttttt/ ssbssvsv/ vvvvvvsv/  ss svvvttt/  sv   vvvvv/  sv/ ttt");
part("brass_catcher","   tttttttttttt/  svvvvvvvvvvvs/  JUUDUUDUUUUUs/ JUUDUUDUUUUUDs/ JUDUUDUUUDUUDv/JUDUUDUUUDUUDDv/JUUUDUUUDUUDDDv/UDDDDDDDDDDDDDv/ DDDDDDDDDDDDD",green,.05);
part("arredondo_chute g36_stanag_adapter hc_bar_mag_adapter beltfeed belt_clip","    tttttttt/   ssvvvvvsv/   ss  sv sv/  ssv  sv sv/ ssv   ss sv/tttttttttttttt/sssvsvsvsssvsv/vvvvvvvvvvvvvv");
part("carbon_receiver","    ttttttttttttt/ tttssvsvsvvsssvvttt/vvvvsvtttttsssvvvsvv/    svvvvvvvvvvvvvvv/    ssvsvvvvvsvvv/    sv       vvv",black);
part("bow_sight bow_sight_pin arrowrest","     tttttt/    s      s/   s        s/   s  g   ttt/   s     gtts/   s   gtttts/    s      s/     tttttt/      ss/ tttttss/ vvvvvvv",black,.05);
part("bow_stabilizer bow_stabilizer_set xbow_string","            tttt/ tt        svsssvtttt/tssvtttttttsvsssvsvsv/vvvvsssssssvvsvvvsvsv/ vv        vvvvvvvvv",black,.54);
part("bow_silencer","   ttt      ttt/  svbsv    svbsv/  stbtv    stbtv/  ssssv    ssssv/   vvv      vvv",black,.4);
part("crossbow_lever","   tt/  sstttttttttttttts/  vvvvsvvvvvvvvvvvs/  sv            vss/ ttv           tss/ sv            sv/ sv/ vv");
part("crossbow_draw_assist mod_air_pump","            tt/   ttttttttsst/  svsssvssvsssv/ttsvsvsvsvvvsvv/vvsvsvsvsvsssvv/  svsvsvsvvvvvv/   vvvvvvvv  v");
ground("gun_crossbow gun_crossbow_mod",()=>{trail(silver,20,7,23,16,20,24);trail(slate,20,7,10,16,20,24);r(6,14,19,4,slate);dash(6,14,19,silver);dash(8,16,14,deep)});
for(const [id,w,c] of [["shoulder_strap",12,green],["pistol_lanyard",7,black]]){
    ground(id,()=>{
        const x=16-w;
        trail(c.U,x+3,9,x,14,x+3,21,14,24,16+w,17,15+w,10,20,7,x+3,9);
        trail(c.J,x+3,10,x+1,14,x+4,20,14,23,15+w,17,14+w,11,20,8,x+3,10);
        panel(x+1,7,6,7,slate,silver,deep);dash(x+2,10,4,ink);
        r(14+w,14,3,5,slate);dash(14+w,14,3,silver);
    })
}
function kit(ids,c,type){
    ground(ids,()=>{
        panel(5,9,22,15,c.U,c.J,c.D);
        r(6,15,20,1,ink);dash(8,17,16,c.D);
        r(11,6,10,3,deep);dash(12,6,8,silver);dash(13,8,6,ink);
        tile(8,13,4,5,teal);tile(20,13,4,5,teal);
        if(type==="tube")dash(10,12,13,gold);
        if(type==="round")oval(15,13,2,2,gold);
        if(type==="square")r(13,11,6,3,gold);
        dash(13,19,6,silver)
    },11)
}
kit("retool_mcx_223 retool_mcx_762 retool_ar15_300blk retool_hc_223 retool_hc_308 aug_nato_conversion",green,"tube");
kit("retool_ump45_40 retool_ump45_9mm retool_luty_40 retool_luty_45",green,"square");
kit("retool_hmr_40 retool_hmr_44 retool_hmr_45 retool_hmr_9mm",green,"round");
kit("retool_pipe_22 retool_pipe_223 retool_pipe_3006 retool_pipe_308 retool_pipe_38 retool_pipe_40 retool_pipe_44 retool_pipe_45 retool_pipe_9mm retool_pipe_410",walnut,"tube");
kit("40x53mm_conversion_kit barrel_takedown_kit universal_auto_conversion_kit",black,"tube");
kit("waterproof_gunmod",modern,"square");
part("focusing_lens","    ttttt/  ttuuuubtt/ ttcbbbbuutt/ tbcuuuuuuut/ tuuuuttttut/ tutttttttut/  suttuuuuv/    sssss",black,.25);
part("beam_scatterer effective_emitter electrolaser_conversion accelerator_gunmod accelerator_pistol_gunmod","   ttttttttttttt/  sJJJuuuuUUsvsv/ttvUUUvsvvUUsutu/ssvUUUvsvvUUsuuu/  vDDDDDDDDDvsvu/   vvvvvvvvvvvvv",modern);
part("high_density_capacitor mod_makeshift_capacitor","   tttt    tttt/  stttts  stttts/  sggggs  sggggs/  sUUUUs  sUUUUs/  sUUDDs  sUUDDs/  vvvvvv  vvvvvv/   s  s    s  s/   s  s    s  s",modern,.21);
part("stabilizer stabilizer_mod hub_advanced_cooling hub_plasma_containment hub_plasma_regulator hub_pulse_modulator","   t t t t t/ ttttttttttttt/svJJJJJJJJJJsv/svUUuUUuUUuUsv/svUUuUUuUUuUsv/svDDDDDDDDDDsv/ vvvvvvvvvvvv/  tt      tt",modern);
part("mod_flamethrower_nozzle aux_flamer","        ttttt/     tttsvsvs/ tJJJsvvsvsvsvv/ sUUUssvsvvvvttt/ vDDDvvvsvvvvvvv/     vvvvvvvv",rescue,.35);


// Cartridges and loose projectiles
const blackPowder=new Set(asList("22_cphp 22_lr 45colt_jhp 380_FMJ 380_JHP 40fmj 40sw 410shot_000 45_acp 45_jhp 9mm 9mmfmj shot_00 shot_slug 10mm_fmj 223 25mm_slug 3006 3006_incendiary 3006fmj 300_winmag 308 32_acp 357mag_fmj 357mag_jhp 357sig_fmj 357sig_jhp 38_fmj 38_special 44fmj 44magnum 556 556_incendiary 762_51 762_51_incendiary 762_54R 762_54R_7n1 762_m43 762_m87 shot_bird shot_dragon shot_flechette shot_scrap 105mm_he_reloaded 105mm_slug 120mm_usable_he_reloaded 120mm_usable_shot 120mm_usable_slug 155mm_he_reloaded 155mm_shot 155mm_slug 25mm_he_reloaded 277_fmj 277_hybrid 300blk 50_incendiary 50_mk211 50bmg 50ss shot_he"));
function variants(ids){
    return asList(ids).flatMap(i=>blackPowder.has(i)?[i,"bp_"+i]:[i])
}

const brass={U:"#ca864b",J:gold,D:"#794a39"};
function rounds(ids,h,tip,kind=brass,count=3,caseHeight=4){
    // Keep the cartridge family below handgun scale, with a taller
    // shoulder for rifles and a contrasting tip for special ammunition.
    count=Math.min(2,count);
    h=Math.round(h*.74);
    caseHeight=Math.min(caseHeight,Math.floor(h*.4));
    ground(variants(ids),()=>{
        for(let i=0;i<count;i++){
            const x=14+(i-(count-1)*.5)*6,y=23-h-(i===1?2:0);
            r(x+1,y+1,3,h,kind.U);dash(x+1,y,3,tip);
            r(x+1,y+1,3,caseHeight,tip);dash(x+1,y+1,1,bone);r(x+3,y+1,1,caseHeight,kind.D);
            if(caseHeight>=5)r(x+2,y-1,1,1,tip);
            r(x,y+caseHeight,5,h-caseHeight,kind.D);
            r(x,y+caseHeight,4,h-caseHeight-1,kind.U);
            r(x+1,y+caseHeight,1,h-caseHeight-1,kind.J);dash(x+1,y+caseHeight,2,bone);
            dash(x,y+h-1,5,kind.D);dash(x,y+h,5,kind.J);
        }
    },6)
}
rounds("22_lr 22_cphp 22_ratshot",10,rust);
rounds("380_p 380_FMJ 380_JHP 32_acp",11,slate);
rounds("10mm_fmj 357sig_fmj 357sig_jhp 45_super 40fmj 40sw 45_acp 45_jhp",12,rust);
rounds("38_special 38_fmj",13,slate);
rounds("357mag_fmj 357mag_jhp 44fmj 44magnum 45colt_jhp",14,rust);
rounds("3006 300_winmag 3006fmj",18,rust,brass,3,6);
rounds("762_51 308 762_54R 762_54R_7n1 277_fmj 277_hybrid",17,slate,brass,3,6);
rounds("300blk 300blk_ss 762_m43 762_m87",15,rust,brass,3,5);
rounds("3006_incendiary 762_51_incendiary 556_incendiary",17,red,brass,3,6);
rounds("4570_low 4570_sp 4570_pen reloaded_4570_bp",17,rust,brass,2,5);
rounds("50bmg 50match 50ss 50_mk211",20,slate,brass,2,7);
rounds("50_incendiary",20,red,brass,2,7);
rounds("5x50heavy 5x50dart",16,teal,black,3,7);
rounds("8mm_caseless 8mm_hvp 8mm_jhp 8mm_civilian 8mm_caseless_reloaded 8mm_hvp_reloaded 8mm_jhp_reloaded",13,black.U,green,3,3);
rounds("8mm_inc 8mm_inc_reloaded",13,red,green,3,3);
rounds("12mm 12mm_makeshift",10,silver,black,2,3);
function shells(ids,c,height=11,paper=false){
    ground(variants(ids),()=>{
        for(const [x,y] of [[9,23],[17,21]]){
            r(x,y-height,6,height,c.D);r(x,y-height,5,height-3,c.U);
            r(x+1,y-height,1,height-4,c.J);dash(x+1,y-height,4,c.J);
            if(paper){line(x+2,y-height-1,x+5,y-height+2,c.D);dash(x,y-4,6,c.D)}
            else{r(x,y-4,6,4,brass.U);r(x+1,y-4,2,4,brass.J);dash(x,y-1,6,brass.D);dash(x-1,y,8,gold)}
            dash(x+1,y-height+4,4,c.D)
        }
    },9)
}
shells("shot_slug rubber_slug",black);shells("shot_bird shot_scrap",green);
shells("shot_beanbag",modern);shells("shot_flechette",sand);
shells("shot_dragon shot_he",rescue);shells("410shot_000",rescue,16);
shells("shot_paper_00 shot_paper_bird shot_paper_slug flintlock_shot",sand,14,true);
shells("shot_paper_dragon",walnut,14,true);
shells("36navy 36navy_smokeless 44army 44army_smokeless",sand,10,true);
shells("flintlock_ammo",sand,16,true);
shells("20x66_beanbag 20x66_slug 20x66_flechette 20x66_shot 20x66_flechette_reloaded 20x66_shot_reloaded 20x66_slug_reloaded",modern,16);
shells("20x66_exp 20x66_inc 20x66_frag 20x66_flare",rescue,17);
function charge(ids,c,band,height=15){
    ground(variants(ids),()=>{
        const y=24-height;
        oval(16,y+4,4,4,c.D);oval(15,y+4,3,4,c.U);
        r(12,y+4,9,height-5,c.D);r(13,y+3,6,height-4,c.U);
        r(13,y+2,1,height-4,c.J);dash(14,y+1,3,c.J);
        r(12,y+4,9,2,band);r(12,18,9,5,brass.U);r(13,18,2,5,gold);
        dash(12,22,9,brass.D);dash(11,23,11,gold)
    },7)
}
charge("40x46mm_m433 40x46mm_makeshift_he 40x53mm_m430a1 40x53mm_makeshift_he",green,amber);
charge("40x46mm_m651 40x46mm_m1006",modern,cold);
charge("40x46mm_m576 40x46mm_flechette 40x46mm_slug 40x53mm_buckshot_m169 40x53mm_m1001 40x53mm_slug_m169",black,silver);
charge("25mm_hei 25mm_he_reloaded",black,red,19);
charge("25mm_apds 25mm_slug",black,teal,19);
charge("bola_cartridge net_cartridge",sand,teal,14);
charge("shotcanister_bearing shotcanister_flechette shotcanister_pebble shotcanister_scrap",black,amber,13);
function shellLarge(ids,c,band){
    ground(variants(ids),()=>{
        for(let i=0;i<23;i++){
            const w=Math.min(5,1+Math.floor(i*.6));
            dash(16-w,3+i,w*2,c.D);dash(16-w,3+i,Math.max(1,w*2-2),c.U);dash(16-w+1,3+i,1,c.J);
            if([10,11,19].includes(i))dash(16-w,3+i,w*2,band);
        }
        dash(10,25,12,ink);dash(10,26,12,silver)
    },7)
}
shellLarge("105mm_heat 120mm_HEAT 120mm_usable_heat 155mm_heat",green,amber);
shellLarge("105mm_he_reloaded 120mm_usable_he_reloaded 155mm_he_reloaded 155mm_frag",green,red);
shellLarge("105mm_ap 120mm_usable_ap",black,silver);
shellLarge("105mm_slug 120mm_usable_slug 120mm_usable_shot 155mm_shot 155mm_slug",black,amber);
shellLarge("155mm_nuke",black,lichen);
part("RPG-7_ammo RPG-7_og7v RPG-7_pg7vr RPG-7_tbg7v","               JJJ/  J          JJUUUUJ/ JU         JUUUUUUUUJ/JUUssssssssJUUUUUUUUUDDUU/ UDvvvvvvvvDUUUUUUUUUUD/  D         DDDDDDDDD/              DDDD",green,.64);
part("hellfire_heat hellfire_ninja atgm_heat 66mm_HEAT 84x246mm_he 84x246mm_hedp 84x246mm_smoke m235tpa"," JJ        JJ/ JUU       JUU/ JJJJJJJJJJJJJJJJJJJJJJJ/JUUUUUgUUUUUUUUUgUUUUUUUDD/JUUUUUgUUUUUUUUUgUUUUUUUUUDD/ DDDDDgDDDDDDDDDgDDDDDDDD/ UDD       UDD/ UD        UD",green,.63);
part("explosive_hm_rocket incendiary_hm_rocket spiked_rocket mininuke_mod"," JJ        JJJJJJJJJ/ JUU      JUUUUUgUUUUU/ JJJJJJJJJUUUUUUgUUUUUUU/JUUUUUUUUUUUUUUUgUUUUUUUDD/ DDDDDDDDDDDDDDDgDDDDDD/ UDD        DDDDDDD/ UD",rescue,.65);
part("signal_flare signal_flare_test","     g/  JJxJJJJJJJJJJJJJJJttt/  JUxUUUUUUUUUUUUUUUsss/  UUxUUUUUUUUUUUUUUUvvv/  DDxDDDDDDDDDDDDDDD",rescue,.4);
function arrows(ids,long,shaft,head,fletch,shape="point"){
    ground(ids,()=>{
        const n=long?17:12,x=long?6:9,y=long?23:21;
        for(const offset of [-2,3]){
            const a=x+offset,b=y+offset;
            line(a,b,a+n,b-n,shaft,2);line(a,b,a+n,b-n,shaft);
            line(a,b-2,a+3,b-5,fletch,2);line(a+2,b+1,a+5,b-2,fletch,2);
            line(a,b,a+n,b-n,shaft);
            const tx=a+n,ty=b-n;
            if(shape==="broad")poly(head,tx-5,ty,tx+1,ty-2,tx,ty+4,tx-2,ty+1);
            else if(shape==="blunt")r(tx-2,ty,4,4,head);
            else line(tx-2,ty+2,tx,ty,head,2);
            dash(tx-1,ty,2,cold)
        }
    },10)
}
for(const [type,long] of [["arrow",true],["bolt",false]]){
    arrows(type+"_wood",long,walnut.J,silver,red,"broad");
    arrows(long?"arrow_metal":"bolt_steel",long,teal,silver,amber,"broad");
    arrows(type+"_cf",long,slate,silver,lichen,"broad");
    arrows(long?"arrow_metal_bodkin arrow_metal_sharpened_fletched":"bolt_steel_bodkin bolt_metal",long,teal,silver,amber);
    arrows(long?"arrow_metal_target":"bolt_steel_target",long,teal,slate,amber,"blunt");
    arrows(long?"arrow_field_point_fletched arrow_wood_heavy":"bolt_wood_bodkin bolt_makeshift",long,walnut.J,silver,cold);
    arrows(long?"arrow_fire_hardened_fletched arrow_heavy_fire_hardened_fletched":"bolt_simple_wood bolt_crude",long,walnut.J,walnut.U,sand.J);
    arrows(long?"arrow_small_game_fletched arrow_heavy_field_point_fletched arrow_plastic":"bolt_wood_small_game bolt_simple_small_game",long,walnut.J,slate,sand.J,"blunt");
    arrows(type+"_stinger "+type+"_tooth "+type+"_triffid",long,pine,bone,moss,"broad");
    arrows(long?"arrow_exploding arrow_flamming":"bolt_explosive",long,slate,red,amber,"blunt");
}
function spear(ids,material,head,tines){
    ground(ids,()=>{
        line(5,25,23,7,material.U,2);line(5,25,24,6,material.J);line(21,9,26,4,head,2);
        line(25,5,19,7,head);line(25,5,23,11,head);
        if(tines){line(20,8,24,4,head);line(22,10,26,6,head)}
        line(10,20,12,18,material.D,2)
    })
}
spear("fishspear",walnut,bone,true);spear("m_fishspear",black,silver,true);spear("c_fishspear",modern,silver,true);
spear("atlatl_dart_wood atlatl_dart_stone",walnut,slate,false);
spear("atlatl_dart_copper atlatl_dart_iron ammo_ballista_wood ammo_ballista_copper ammo_ballista_iron",walnut,silver,false);
part("steel_rail combatnail blun_flechette","    ttttttttttttttttttttttt/ ssssssssssssssssssssssss/ vvvvvvvvvvvvvvvvvvvv",black,.73);
part("rebar_rail","    J J J J J J J J J J J/ JJJJJJJJJJJJJJJJJJJJJJJJ/ UUUUUUUUUUUUUUUUUUUUUUUU/ DDDDDDDDDDDDDDDDDDDDD",walnut,.7);
function beads(ids,c,size=3){
    ground(ids,()=>{
        for(const [x,y]of [[13,13],[19,11],[22,18],[10,19],[16,21]]){
            oval(x,y,size,size,c.D);oval(x-1,y-1,size-1,size-1,c.U);dash(x-1,y-1,size-1,c.J)
        }
    },9)
}
beads("bb bearing blun_shot sling_bullet_small",white,2);
beads("marble",modern);beads("paintball",rescue);beads("wooden_bead pebble_clay",sand,2);
beads("sling_bullet pebble blun_slug",black);
beads("lgpistol_primer lgrifle_primer shotgun_primer smpistol_primer smrifle_primer primer_155mm electric_primer_120mm",brass,2);
ground("cannon_round_ball cannon_explosive_shell cannon_scrap_shot cannon_canister_shot",()=>{
    oval(16,16,9,9,deep);oval(15,15,8,8,slate);oval(17,17,6,6,black.U);
    trail(teal,9,15,12,10,16,9);dash(11,11,3,silver)
});



// Uncontained liquids are drawn as spills. Their packaging is a separate item.
function spill(ids,shade,liquid,rim){
    add(ids,()=>{
        for(const [x,y,w,h] of [[11,19,7,3],[18,16,8,4],[20,20,6,3],[25,11,3,1],[8,12,2,1],[12,24,2,1]]){
            oval(x,y+1,w,h,shade+"a8");
        }
        for(const [x,y,w,h] of [[11,19,7,3],[18,16,8,4],[20,20,6,3],[25,11,3,1],[8,12,2,1],[12,24,2,1]]){
            oval(x,y,w,h,liquid+"c2");
        }
        dash(7,17,4,rim);dash(6,18,2,rim);dash(13,14,4,rim);dash(16,13,4,rim);
        dash(7,11,2,rim);dash(24,10,2,rim);dash(11,23,2,rim);
        dash(20,20,4,rim);dash(21,15,2,cold);dash(16,13,2,cold);dash(9,17,2,cold)
    })
}
spill("bleach chem_hydrogen_peroxide_conc soapy_water",deep,"#9abbb4",cold);
spill("ammonia ether chem_chloroform chem_phenol chem_acetic_acid chem_formaldehyde lye",deep,"#7899a0",blue);
spill("denat_alcohol chem_ethanol chem_methanol anesthetic",deep,"#697f97",silver);
spill("chem_sulphuric_acid chem_muriatic_acid chem_nitric_acid",deep,"#9a9a56",lichen);
spill("salt_water",deep,"#457ba0",blue);
spill("gas_insecticidal gas_fungicidal gas_chloramine",deep,"#72814e",lichen);
spill("gasoline avgas jp8","#392938","#9d6f47",gold);
spill("diesel biodiesel industrial_lubricant","#302637","#775142","#efb264");
spill("motor_oil",ink,"#282c40","#779caa");
spill("lamp_oil","#563637","#be9558",bone);
spill("superglue","#364257","#91a3aa",bone);
spill("napalm gelled_gasoline flamethrower_fuel","#5e2836","#a85031",amber);
spill("oxyacetylene c_hydrogen_gas","#354356","#628998",silver);
spill("chem_butane","#354356","#648d92",blue);
spill("plut_slurry plut_slurry_dense","#23353d","#4c8670",lichen);
spill("sewage water_sewage","#352f36","#625239",moss);
spill("thc_wax thc_liquid_unrefined thc_liquid nicotine_liquid","#553d37","#967838",gold);
spill("foamcrete_slurry spray_paint",deep,"#777984",silver);
spill("fertilizer_liquid",deep,"#719151",lichen);
spill("dna biomaterial","#493345","#975a65","#f0c6aa");

// Powder colors follow the bulk substance. Container art is kept separate.
const chalk={U:"#a5b5ad",D:"#657e82",J:"#e0ebd7"};
function pile(ids,c,grains=c.J){
    ground(ids,()=>{
        poly(c.D,5,21,10,18,14,12,18,12,24,19,27,21,23,24,9,24);
        poly(c.U,5,21,10,18,14,12,18,12,22,19,25,21,18,23,8,23);
        poly(c.J,7,20,11,17,14,12,18,12,20,16,16,15,13,18);
        for(const [x,y] of [[6,18],[10,22],[16,18],[20,20],[24,16],[22,23],[14,20]])dash(x,y,2,grains);
        dash(17,17,2,c.D);dash(14,15,2,c.J);dash(11,20,3,c.D);
    },11)
}
pile("detergent soap_flakes",chalk,teal);
pile("insecticide fertilizer_commercial",green,lichen);
pile("oxy_powder lye_powder material_quicklime chem_saltpetre material_niter chem_aluminium_sulphate chem_potassium_hydroxide chem_potassium_chloride chem_zinc chem_potassium_alum",chalk);
pile("chem_anfo chem_ammonium_nitrate chem_hmtd chem_rdx cac2powder chem_carbide",chalk,sand.J);
pile("chem_black_powder gunpowder",black,slate);
pile("chem_manganese_dioxide material_cement chem_rocket_fuel",black,teal);
add("ash",()=>{
    // Broken, low mounds with stray flecks for residue left on the floor.
    oval(16,21,11,3,"#0819226b");
    stamp([
        "              v",
        "     s  vbnssv    s",
        "       bnnggsssv",
        "   v vnggnsgsgsvv  v",
        "  vsngnsssgsnssssvb",
        "  sssvnsbssnsvvssvsv",
        " snnsvssvssvsvssvvsv",
        "vsvvssvssvvvsvvvvsvsv",
        "  vvsvsvvv k vvvvs",
        "  sv    vv  v     v b",
        "     s     vs      v",
    ],5,12,{s:"#646a70",b:"#b9b8a7",n:"#969892",g:"#868989",v:"#424555"})
});
pile("chem_thermite chem_match_head_powder",walnut,red);
pile("chem_chromium_oxide",green,modern.U);pile("chem_sulphur",brass,lichen);
pile("chem_aluminium_powder magnesium",white,cold);pile("dye_powder",{J:"#de89a9",U:"#95537e",D:"#53324b"});
pile("material_sand",sand,bone);pile("material_soil",walnut,sand.J);pile("rennet",chalk,bone);
beads("chem_ammonium_nitrate_pellets chem_hexamine",chalk);
beads("fungal_seeds",green,2);beads("fish_bait",{J:"#f3b093",U:"#b96652",D:"#6e383e"});
function lump(ids,c){
    part(ids,"      JJJJJ/    JJJJJUUUU/  JJUUUUUUUUUU/ JJUUDUUUUUUDUU/ JUUUDUUUUDDDUUU/JUUDDDDDDUUUUUDD/UUDDUUUDUUUUUDDD/ DDDUUUUUUDDDDD/   DDDDDDDDD",c,.08)
}
lump("steel_lump shrapnel",black);lump("chunk_sulfur",brass);lump("material_limestone unfinished_cac2",chalk);
lump("coal_lump unfinished_charcoal",{U:"#273847",J:"#889597",D:"#13232d"});
lump("chunk_rubber pitch_wood",{U:"#493744",J:"#aa897b",D:"#241f2d"});
lump("nuclear_waste",green);
function metal(ids,c){
    part(ids,"   JJJJJJJJJJ/  JJJJJJJJJJJJ/ JUUUUUUUUUUDD/JUUUUUUUUUUDDD/UUUUUUUUUUDDD/UDDDDDDDDDDD/ DDDDDDDDDD",c,.18)
}
metal("gold_small",brass);metal("silver_small",white);metal("tin zinc_metal",chalk);
metal("platinum_small bismuth",{J:cold,U:"#a09eac",D:"#6a6c88"});metal("lead",black);
metal("copper",walnut);metal("scrap_bronze",sand);
part("sheet_metal_small","   tttttttttttttt/  tssssssssssssst/ tssssssstsssssst/tssssssstsssssst/tsssssstssssssst/tssssstsssssssst/tsssstsssssssst/tssssssssssssst/tsssssssssssst/tttttttttttttt",black,.2);
part("hinge","       tt/tttttttssstttttt/ssvvssstvvssvvss/ssvvssstvvssvvss/sssssssdddssssss/ssssssstvvssssss/ssvvssstvvssvvss/ssvvsssdddssvvss/sssvssstvvssvsss/vvvvvvvtttvvvvvv",black,.27);
ground("chain_link",()=>{
    for(const [x,y] of [[11,19],[20,13]]){
        trail(silver,x-4,y+2,x-4,y-1,x,y-5,x+4,y-5,x+4,y-2,x,y+2,x-4,y+2);
        trail(slate,x-4,y+3,x-4,y,x,y-4,x+4,y-4,x+4,y-1,x,y+3,x-4,y+3)
    }
});
ground("money",()=>{for(const [x,y] of [[12,19],[18,14],[21,20]]){
    oval(x,y,5,3,walnut.D);oval(x,y-2,5,3,walnut.J);oval(x,y-2,4,2,walnut.U);dash(x-2,y-3,4,gold)
}});
for(const [id,c] of [["RPG_die",{J:"#ffc092",U:"#ae534d",D:"#723c48"}],["metal_RPG_die",white]]){
    ground(id,()=>{
        poly(c.U,9,13,16,8,23,13,22,21,16,24,9,21);poly(c.D,16,8,23,13,22,21,16,24,18,16);
        trail(c.J,9,13,16,8,23,13,9,13,16,23,23,13);trail(c.J,9,21,16,18,22,21);dash(15,15,3,bone);r(16,16,1,2,bone)
    },8)
}
part("rolling_paper","  wwwwwwwwwwwwwwwww/  wcccccccccccccccc/  wcccccccccccccccb/ tttttttttttttttts/ tuuuuuuuuuuuuuuut/ tsssgggggggggssst/tsssvvvvvvvvvvvvvv/vvvvvvvvvvvvvvvvv",black,.28);
part("pouch_autoclave","  ttttttttttttttt/  tbbbbbbbbbbbbbt/  bbwwwwwwwwwwwbt/ bbwwwwwwwwwwwbb/ bbwwwwwwwwwwwbb/ bbwwwwwwwwwwwbb/ bbwwwwwwwwwwwbb/ bbwwwwwwwwwwwbb/ bbwwwwwwwwwwwbb/ bbbbbbbbbbbbbbb/ ttttttttttttttt",black,.12);
ground("medical_tape",()=>{
    oval(15,19,9,5,slate);r(6,14,19,6,silver);oval(15,14,9,5,cold);oval(15,14,5,3,slate);oval(15,15,4,2,deep);
    r(7,17,2,4,bone);r(22,16,2,5,slate);dash(9,10,10,bone);line(21,16,26,19,silver,3);line(21,16,26,19,cold)
});
ground("solder_wire",()=>{
    r(9,11,13,10,slate);oval(15,21,8,3,rust);
    for(let i=19;i>=11;i-=2){oval(15,i,6,2,slate);dash(10,i+1,10,teal);dash(11,i+1,4,silver)}
    oval(15,10,8,3,amber);oval(15,10,3,1,deep);trail(silver,20,16,25,18,26,22,23,24)
});
ground("yarn",()=>{
    oval(15,16,9,8,walnut.D);oval(14,15,8,7,rust);
    for(let i=0;i<3;i++){line(8+i*2,15+i*2,15+i*2,9+i*2,amber);line(14+i*3,15-i,17+i*3,21-i,walnut.J)}
    trail(amber,20,20,22,23,27,23)
});
for(const [id,c] of [["sinew",sand],["plant_fibre",green],["tinder",walnut],["fuse",black]]){
    ground(id,()=>{
        for(let i=0;i<5;i++){
            const y=18+i;trail(i%2?c.U:c.J,7,y,10,y-i,18,y-7,24,y-9+i);trail(c.D,10,y+2,18,y-6,22,y-8);
        }
        line(12,13,18,19,c.D,2);line(13,13,19,19,c.J)
    })
}
for(const [id,n] of [["feather",9],["down_feather",6]]){
    ground(id,()=>{
        for(let i=0;i<n+3;i++){
            const x=12+i,y=20-i;
            line(x,y,x-1,y-Math.min(i+1,5,n+2-i),i%3?bone:silver);
            line(x,y,x+Math.min(i+1,5,n+2-i),y+1,i%3?cold:teal)
        }
        line(8,24,14+n,18-n,slate)
    })
}
part("throwing_stick","            JJ/           JUU/         JJUUD/       JJUUDD/     JJUUDD/   JJUUDD/ JJUUDD/JUUDD/UDD",walnut,.4);
ground("bolas",()=>{trail(sand.J,8,20,15,13,22,20,15,13,15,8);for(const [x,y] of [[8,20],[22,20],[15,8]]){oval(x,y,4,4,slate);oval(x-1,y-1,2,2,teal);dash(x-1,y-2,2,silver)}});
ground("net",()=>{for(let i=0;i<5;i++){line(6+i*3,12-i,13+i*3,24-i,teal);line(6+i*2,12+i*3,18+i*2,8+i*3,silver)}});
ground("barb_paralysis",()=>{line(9,22,22,9,pine,3);line(9,22,22,9,moss);trail(lichen,18,10,24,8,23,14)});
for(const [id,c] of [["rebreather_filter gasfilter_l",green],["gasfilter_m",black],["gasfilter_s",sand]]){
    ground(id,()=>{
        oval(16,20,8,4,c.D);r(8,12,17,8,c.U);r(10,14,2,7,c.J);oval(16,12,8,4,c.J);oval(16,12,6,3,c.D);
        for(let i=11;i<22;i+=3)r(i,11,1,3,c.J);r(14,18,8,2,amber)
    })
}
part("ampoule","   cccc/   tuut/   tuut/  tcuuut/  tcssut/  tcxxst/  tcxxst/  tcxxst/  tcxxst/  tuuuut/   tttt",black,.2);
part("stimpack_ammo","  tttttttttttt/  suuuuuuuuuss/ ssuuuuxuuuuss/ ssuuuxxxuuuss/ ssuuuuxuuuuss/ ssuuuuuuuuuss/  vvvsvsvsvvvv/     g g g",black,.2);
part("nuclear_fuel","    lllllll/   lmmmmmmp/   lmpppmmp/   lmpppmmp/   lmpppmmp/   lmpppmmp/   pppppppp",black,.26);
part("incendiary chem_compositionb"," JJJJJJJJJJJ/ JUUUgUUUgUUU/ JUUUgUUUgUUU/ JUUUgUUUgUUU/ DDDDDDDDDDDD",walnut,.5);
// Each paint or carpet charge represents a physical can or a roll.
const shades={
    b:{J:"#93beeb",U:"#45689c",D:"#273866"},c:modern,g:green,k:black,
    p:{J:"#cd91c7",U:"#9f517f",D:"#663756"},r:{J:"#fd9778",U:"#ba4842",D:"#712d34"},
    w:chalk,y:brass
};
for(const [id,c] of Object.entries(shades)){
    ground(id+"_paint",()=>{
        oval(16,21,8,3,slate);r(8,11,17,10,c.U);r(9,13,2,8,c.J);r(22,13,3,8,c.D);
        r(13,14,7,5,bone);dash(14,16,5,c.D);oval(16,11,8,3,silver);oval(16,11,6,2,c.U);dash(12,10,4,c.J);
        trail(silver,8,13,9,8,14,5,19,5,24,9,24,13)
    })
    if("gpry".includes(id))ground(id+"_carpet",()=>{
        for(let i=0;i<14;i++)oval(22-i,11+Math.floor(i*.8),5,5,c.U);
        line(7,17,20,6,c.J,2);line(14,23,26,13,c.D,2);
        oval(9,21,5,5,c.D);oval(9,21,4,4,c.J);oval(9,21,3,3,c.U);oval(9,21,2,2,c.D);r(8,20,2,2,c.J)
    })
}


finish(14);
