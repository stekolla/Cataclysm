// Cataclysm: Fault Lines  •  Dusk landscape tiles, native 32px
// Node 22.2+  |  the only dependencies are Node built-ins.
import { mkdirSync, writeFileSync } from "node:fs";
import { crc32, deflateSync } from "node:zlib";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const out = dirname(fileURLToPath(import.meta.url));
const path = name => resolve(out, name);
mkdirSync(path("tiles"), {recursive:true});
const tiles = new Map(), entries = [];
const size = 32;
const seq = n => Array.from({length:n}, (_, i) => i);
const blank = (w=32,h=32,fill=null) => seq(h).map(()=>Array(w).fill(fill));
let seed, grid;
function surface(name, draw) {
    if (tiles.has(name)) throw Error(name);
    grid = blank();
    seed = crc32(name);
    draw();
    tiles.set(name,grid);
    return name;
}
function rnd(n) {
    seed = (Math.imul(1664525, seed) + 1013904223) >>> 0;
    return Math.floor((seed / 2**32) * n);
}
function px(x,y,c) {
    x=Math.round(x); y=Math.round(y);
    if (x>=0 && y>=0 && x<size && y<size) grid[y][x]=c;
}
function row(x,y,w,c) {
    for(let i=0; i<w; i++) px(x+i,y,c);
}
function line(x,y,s,t,c) {
    const n = Math.max(Math.abs(x-s),Math.abs(y-t),1);
    for(let i=0;i<=n;i++) px(x+(s-x)*i/n,y+(t-y)*i/n,c);
}
function pathLine(c,...points) {
    for(let i=0;i<points.length-2;i+=2) line(...points.slice(i,i+4),c);
}
function ellipse(x,y,w,h,c) {
    for(let i=-h;i<=h;i++){
        const r = Math.round(w * Math.sqrt(1-(i/(h+.22))**2));
        row(x-r,y+i,r*2+1,c);
    }
}
function polygon(c,...pts){
    for(let y=0;y<32;y++){
        const edge = [];
        for(let i=0;i<pts.length;i+=2){
            const j=(i+2)%pts.length;
            if((pts[i+1]>y)!=(pts[j+1]>y))
                edge.push(Math.round(pts[i]+(pts[j]-pts[i])*(y-pts[i+1])/(pts[j+1]-pts[i+1])));
        }
        edge.sort((a,b)=>a-b);
        for(let k=0;k+1<edge.length;k+=2) row(edge[k],y,edge[k+1]-edge[k],c);
    }
}
function fill(c) {grid.forEach(row => row.fill(c));}
function spriteSet(key,count,draw,weight=1){
    const result=seq(count).map(i=>({
        sprite:surface("land_"+key+"_"+i,()=>draw(i)),weight
    }));
    return count===1 ? result[0].sprite : result;
}
function spec(key) {
    const ids=key.split(" ").map(k=>"t_"+k);
    return ids.length===1?ids[0]:ids;
}
function simple(key,count,draw) {
    const fg=spriteSet(key.split(" ")[0],count,draw);
    entries.push({id:spec(key),fg,rotates:false});
}
const sides={corner:[8,4], t_connection:[8], edge:[4,2],end_piece:[4,8,2],unconnected:[8,4,2,1]};
function marker(c,side,i,j){
    if(side===8) px(i,j,c);
    if(side===4) px(j,i,c);
    if(side===2) px(31-j,i,c);
    if(side===1) px(i,31-j,c);
}
function edgeKit(key,draw){
    // The engine rotates the foreground according to the missing neighbors.
    // It leaves the independent shaded ground layer in place.
    return Object.entries(sides).map(([id,missing])=>({
        id,fg:surface("land_"+key+"_"+id,()=>draw(missing))
    }));
}
function joined(key,count,draw,kit,tempo=0){
    const fill=spriteSet(key.split(" ")[0],count,draw,tempo||1);
    const animation=tempo?{animated:true}:{};
    entries.push({id:spec(key),fg:fill,rotates:false,multitile:true,...animation,
        additional_tiles:[
            {id:"center",fg:fill,...animation},
            ...kit.map(({id,fg})=>({id,bg:fill,fg,...animation}))
        ]});
}

const ink="081922",slate="41677b",pine="658468",moss="a8b47c",lichen="d4d79d";
const earth={
    dirt:["574740","453b3a","695348","87674b"],
    packed:["544541","463c39","665044","866445"],
    sand:["897254","6c5b49","a1875f","bc9968"],
    clay:["75493f","523b3a","905840","b07350"],
    mud:["3d393a","312e35","554440","785643"],
    gravel:["384d58","263b47","52646a","738283"],
    stone:["324854","273946","445863","63757a"],
    chips:["58443e","433834","806049","a07752"]
};
function worn(p,marks){
    fill(p[0]);
    for(let j=0;j<marks;j++){
        const x=1+rnd(28),y=1+rnd(30),w=rnd(4)+1;
        row(x,y,w,p[1]);
        if(rnd(4)) row(x+1,y-1,w-1,p[2]);
        if(!rnd(3)) px(x-2,y+2,p[2]);
    }
}
function clump(x,y,w,p) {
    row(x,y,w,p[1]); row(x+1,y-1,w-2,p[2]);
    row(x+1,y-2,Math.min(2,w-2),p[3]);
}
function soil(key,i){
    const p=earth[key];
    worn(p,key==="packed"?5:8);
    if(key==="dirt"){
        for(let j=0;j<3;j++) clump(2+rnd(24),3+rnd(27),3+rnd(3),p);
        if(i===2 || i===5) {
            const x=6+rnd(16), y=9+rnd(16);
            pathLine("34443a",x-4,y-2,x,y,x+3,y-4);
            line(x,y-1,x-1,y-5,"597251");row(x+3,y-5,2,pine);
        }
    }else if(key==="mud"){
        for(let j=0;j<2;j++){
            const x=7+rnd(17), y=4+12*j+rnd(10),w=3+rnd(4);
            ellipse(x,y,w,2,p[1]);ellipse(x,y,w-1,1,"28404a");
            row(x-w+3,y,3,"517078");row(x+2,y+1,2,"3e5c67");
        }
    }else if(key==="clay"){
        const x=10+rnd(12),y=8+rnd(12);
        pathLine(p[1],x-6,y-4,x-3,y-1,x+2,y,x+3,y+4,x+7,y+6);
        pathLine(p[1],x+2,y,x+5,y-5,x+7,y-5); row(x-3,y,4,p[2]);
    }else if(key==="sand"){
        for(let j=0;j<3;j++){
            const x=2+rnd(16), y=4+10*j+rnd(6);
            row(x,y,7,p[2]); row(x+7,y-1,4,p[2]); row(x+4,y+1,4,p[1]);
        }
    }else if(key==="gravel"){
        for(let j=0;j<25;j++) clump(rnd(30),2+rnd(29),3+rnd(3),p);
    }else if(key==="chips"){
        for(let j=0;j<17;j++){
            const x=rnd(28),y=2+rnd(28),ox=rnd(3)+2,oy=rnd(5)-2;
            line(x,y,x+ox,y+oy,p[1]);line(x,y-1,x+ox,y+oy-1,rnd(4)?p[2]:p[3]);
        }
    }else if (key==="stone"){
        const x=6+rnd(12),y=6+rnd(18);
        pathLine(p[1],x-5,y-4,x,y-1,x+7,y-1,x+9,y+3,x+13,y+4);
        row(x,y,7,p[2]);line(x+4,y-2,x+6,y-5,p[1]);
    }
}
function mound(key){
    const p=earth[key];
    worn(p,6);
    polygon("282932",1,21,6,16,11,9,20,7,27,15,31,24,24,26,3,26);
    polygon(p[1],2,21,8,14,13,9,19,8,26,14,30,23,17,25,4,24);
    polygon(p[2],3,20,10,12,15,9,19,8,24,14,20,16,20,20,10,18);
    polygon(p[3],5,19,11,11,17,9,20,10,13,12,11,16);
    for(let j=0;j<8;j++) clump(4+rnd(19),16+rnd(9),3+rnd(5),p);
}
simple("dirt dirt_underground",6,i=>soil("dirt",i));
simple("dirtfloor dirtfloor_no_roof dirtfloor_thatchroof",3,i=>soil("packed",i));
simple("clay clay_underground",2,i=>soil("clay",i));
simple("sand sand_underground",3,i=>soil("sand",i));
simple("mud mud_underground",3,i=>soil("mud",i));
simple("woodchips",2,i=>soil("chips",i));
simple("railroad_rubble",3,i=>soil("gravel",i));
simple("dirtmound dirtmoundfloor",2,()=>mound("dirt"));
simple("claymound claymound_underground",1,()=>mound("clay"));
simple("sandmound",1,()=>mound("sand"));

const grass=["26484a","193a3e","3d6460","567c5d"];
function sheaf(x,y,h) {
    const wide=h>10;
    ellipse(x,y,wide?7:4,1,grass[1]);
    for(let i=0;i<7;i++){
        const dx=(i-3)*(wide?2:1),height=h-rnd(3)-Math.abs(i-3);
        const tx=x+dx+(wide?rnd(4)-1:0),ty=y-height;
        pathLine(grass[1],x+(i-3)*.6,y,x+dx*.6,y-height*.67,tx,ty);
        pathLine(i%2?"487253":"365f51",x+(i-3)*.6+1,y-1,x+dx*.6+1,y-height*.67,tx+1,ty);
        if(i===2||i===5||i===0) line(tx,ty,x+dx*.6,y-height*.67,i===0?pine:"7f9359");
    }
    if (wide) {
        const tx=x+2+rnd(3),ty=y-h-2;
        line(x+2,y-1,tx,ty+2,"718657"); line(tx,ty+2,tx+1,ty,"a29661");
    }
}
simple("grass_long",4,i=>{
    worn(grass,5);
    for(let j=0;j<5;j++) sheaf(6+10*(j%2)+rnd(9),8+Math.floor(j/2)*8+rnd(6),7+rnd(4));
});
simple("grass_tall",4,i=>{
    worn(grass,5);
    for(let j=0;j<6;j++) sheaf(5+10*(j%3)+rnd(4),21+6*Math.floor(j/3)+rnd(4),15+rnd(6));
});
simple("moss moss_underground",3,i=>{
    worn(["2e5044","243f3e","43704e"],5);
    for(let j=0;j<7;j++){
        const x=4+rnd(22),y=3+rnd(26);
        ellipse(x,y,4,2,"21413b");ellipse(x+2,y-1,4,2,"365f46");
        row(x,y-3,4,"547255");px(x-1,y-2,"7d8956");
    }
});
function grassLine(missing){
    worn(grass,8);
    for(let y=0;y<32;y++)for(let x=0;x<32;x++){
        const k=x>=11&&x<=20;
        const v=y>=11&&y<=20;
        const painted=(k&&v)||(k&&!missing.includes(y<11?8:1))||(v&&!missing.includes(x<11?4:2));
        if(!painted)continue;
        const edge=[11,20].includes(x)||[11,20].includes(y);
        px(x,y,edge&&rnd(4)===0?"517764":!rnd(12)?"6b9686":"a2b9aa");
    }
}
const plus=surface("land_grass_white_0",()=>grassLine([]));
entries.push({id:"t_grass_white",fg:plus,multitile:true,rotates:false,
        additional_tiles:[{id:"center",fg:plus},...edgeKit("grass_white",grassLine)]});
function golf(){
    worn(["375e4d","2c5149","4a7156"],4);
}
simple("grass_golf",2,golf);
simple("golf_hole",1,()=>{
    golf();
    ellipse(16,16,5,3,"1d3b38");ellipse(16,15,5,3,"b6d0ca");ellipse(16,15,4,2,ink);
});
function fern(harvested){
    worn(grass,5);
    ellipse(16,25,11,3,"142f35");
    for(let [tx,ty,bend] of [[13,4,-1],[24,7,2],[4,11,-2],[28,15,2],[3,23,-2],[27,24,2]]){
        const dx=(tx-16),dy=(ty-25);
        const n=Math.max(Math.abs(dx),Math.abs(dy));
        for(let i=0;i<=n;i++){
            const f=i/n;
            const x=16+dx*f+bend*4*f*(1-f),y=25+dy*f-4*f*(1-f)*3;
            px(x,y,"6f8c55");
            if(i%3===0 && i>0 && i<n-1){
                for(let sign of [-1,1]){
                    const span=(1-f)*3+1;
                    const u=x+(dx*1.5+dy*sign*span)/n, v=y+(dy*1.5-dx*sign*span)/n;
                    line(x,y+1,u,v+1,"183735"); line(x,y,u,v,sign===1?"3e6b47":pine);
                    px(u,v,"8c9f62");
                }
            }
        }
    }
    if(!harvested) {
        pathLine("142f35",15,24,17,13,20,10,24,11,24,14,20,15,19,12);
        pathLine(moss,16,23,18,13,20,11,23,11,23,14,20,14,20,13);
        row(20,11,3,lichen);
    }
}
simple("fern",1,()=>fern(false));
simple("fern_harvested",1,()=>fern(true));
simple("underbrush_harvested",2,()=>{
    worn(grass,5);
    for(let j=0;j<6;j++){
        const x=6+rnd(21),y=7+rnd(20);
        row(x-3,y,6,grass[1]);
        line(x,y-1,x-3,y-4,"7b7453");line(x+1,y-1,x+3,y-3,"536c4f");
        line(x-2,y-1,x-2,y-3,grass[2]);
    }
});

simple("rock_floor rock_floor_no_roof",4,i=>soil("stone",i));
const cragKit=edgeKit("crag",missing=>{
    for (const side of missing) {
        for(let i=0;i<32;i++){
            const j=1+Number(i<4||i>26||i===11);
            for(let k=0;k<j;k++) marker("10232f",side,i,k);
            marker("263742",side,i,j);
            if(i%9!==4) marker("57717b",side,i,j+1);
        }
    }
});
joined("rock",4,i=>{
    fill("243643");
    for(let [x,y,w,h] of [[-4,-3,22,13],[12,-5,24,18],[-5,8,16,19],[5,11,17,14],[20,10,17,18],[-5,24,23,14],[14,23,21,14]]){
        x+=rnd(4)-1;y+=rnd(4)-1;
        const s=3+rnd(4),f=3+rnd(3);
        polygon("192e3c",x,y+f,x+s,y,x+w-4,y+1,x+w,y+f,x+w-3,y+h,x+2,y+h);
        polygon("405867",x+1,y+f,x+s,y+1,x+w-4,y+1,x+w-1,y+f,x+w-4,y+h-3,x+4,y+h-3);
        polygon(i%2?"526776":"4c6573",x+1,y+f,x+s,y+1,x+w-4,y+1,x+w-2,y+f,x+w-7,y+f+1);
        pathLine("71878c",x+1,y+f,x+s,y+1,x+w-8,y+1);
        line(x+w-6,y+f+2,x+w-9,y+h-3,"304651");
    }
},cragKit);
const shore=edgeKit("shore",missing=>{
    for(const side of missing) for(let i=0;i<32;i++){
        const h=1+Number(i<5||i>22||i===12);
        for(let j=0;j<h;j++) marker("122d3b",side,i,j);
        marker("345a65",side,i,h);
        if((i>=2&&i<9)||(i>=15&&i<18)||i>=24)marker("629390",side,i,h+1);
        if(i===4||i===21||i===22)marker("88b0ab",side,i,h+3);
    }
});
const colors={
    shallow:["2c626e","244f60","488486","75b5b7"],
    deep:["16334e","0f283f","2c506a","527d91"],
    murk:["375552","244043","536e5d","8a9160"],
    salt:["327381","215566","4c9996","a6dfd9"],
    ocean:["173d5b","102d49","235675","76acba"],
    sewer:["343f38","263136","5c6743","999e4e"],
    pool:["31738c","255972","4296a8","78b9bc"],
    pooldeep:["23506f","1a3859","377899","7fa7b1"]
};
function water(key,i,flow=false){
    const p=colors[key];
    fill(p[0]);
    if(!flow){
        for(let j=0;j<5;j++){
            const x=3+rnd(17),y=3+j*5+rnd(4),w=4+rnd(7);
            row(x,y,w,p[1]);
            row(x+1,y-1,w-3,p[2]);
            if(j===i+1 || key==="salt" || key==="ocean")row(x-1,y-2,3,p[3]);
        }
        if(["murk","sewer"].includes(key)){
            for(let j=0;j<3;j++){
                const x=4+rnd(21),y=5+rnd(21);
                ellipse(x,y,2,1,p[1]);row(x-1,y-1,3,p[2]);px(x-1,y-1,p[3]);
            }
        }
        if(key.startsWith("pool")){
            for(let b of [0,16]){
                row(0,b,32,p[1]);line(b,0,b,31,p[1]);
            }
        }
    } else {
        // Four slow frames. Slim double crests distinguish a current even without motion.
        for(let j=0;j<3;j++){
            const x=[3,12,6][j]+[0,1,2,1][i],y=[9,18,26][j]+(i===3&&j===1?1:0);
            pathLine(p[1],x,y,x+4,y,x+8,y-3,x+13,y-3);
            pathLine(p[2],x,y-1,x+4,y-1,x+8,y-4,x+13,y-4);
            row(x+6,y,7,p[2]);row(x+8,y-4,3+i%2,p[3]);
            row(x+12,y-1,4,p[1]);
        }
    }
}
for(let [id,key,n] of [
    ["water_sh water_sh_underground","shallow",4],["water_dp water_dp_underground","deep",4],
    ["water_murky water_sh_murky_underground","murk",3],
    ["swater_sh swater_sh_underground","salt",2],["swater_dp swater_dp_underground","ocean",2]
]) joined(id,n,i=>water(key,i),shore);
joined("water_moving_sh water_moving_sh_underground",4,i=>water("shallow",i,true),shore,18);
joined("water_moving_dp water_moving_dp_underground",4,i=>water("deep",i,true),shore,18);
simple("sewage",2,i=>water("sewer",i));
simple("water_pool_shallow water_pool_shallow_outdoors",2,i=>water("pool",i));
simple("water_pool water_pool_outdoors",2,i=>water("pooldeep",i));

const asphalt=["203641","192f3a","294350"];
function road(turn){
    worn(asphalt,5);
    for(let y=0;y<32;y++) for(let x=0;x<32;x++){
        let d=x;
        let inv=false;
        if(turn==="ew") d=y;
        else if(turn!==""){
            const a=turn.includes("e")?31-x:x,b=turn.includes("n")?y:31-y;
            d=Math.max(a,b,Math.round((a+b)*.70));
            inv=a>b?turn.includes("e"):turn.includes("s");
        }
        if((d>=8&&d<=12)||(d>=19&&d<=23)){
            const shade=(inv?31-d:d)-8;
            const chipped=x>0&&x<31&&y>0&&y<31&&!rnd(19);
            px(x,y,chipped?"805c43":shade%11>2?"b38a51":"d6aa6a");
        }
    }
}
simple("pavement_y",2,()=>{
    worn(asphalt,5);
    for(let y=5;y<27;y++)row(13,y,6,y===26?"b38a51":"d6aa6a");
    for(let i=0;i<8;i++)row(13+rnd(5),5+rnd(21),2,"805c43");
});
simple("pavement_y_solid",2,()=>road(""));
simple("pavement_y_solid_ew",2,()=>road("ew"));
for (const turn of ["ne","es","sw","wn"])simple("pavement_y_solid_"+turn,1,()=>road(turn));
simple("pavement_w",2,()=>{
    worn(asphalt,5);
    for(let x=12;x<20;x++)line(x,3,x,28,x===12?"b6d0ca":x===19?"537380":"92a5a4");
    for(let i=0;i<10;i++)row(12+rnd(7),4+rnd(22),2,"48606b");
});
simple("pavement_w_ew",2,()=>{
    worn(asphalt,5);
    for(let y=12;y<20;y++)row(3,y,26,y===12?"b6d0ca":y===19?"537380":"92a5a4");
    for(let i=0;i<10;i++)row(4+rnd(22),12+rnd(8),2,"48606b");
});

function uint32(n) {const bytes=Buffer.alloc(4);bytes.writeUInt32BE(n);return bytes;}
function chunk(type,data) {
    const block=Buffer.concat([Buffer.from(type),data]);
    return Buffer.concat([uint32(data.length),block,uint32(crc32(block))]);
}
function png(filename,pixels,scale=1) {
    const w=pixels[0].length*scale,h=pixels.length*scale;
    const buf=Buffer.alloc((1+w*4)*h);
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
        const c=pixels[Math.floor(y/scale)][Math.floor(x/scale)];
        if(c)buf.writeUInt32BE(parseInt(c+"ff",16),1+(w*4+1)*y+x*4);
    }
    const header=Buffer.concat([uint32(w),uint32(h),Buffer.from([8,6,0,0,0])]);
    writeFileSync(path(filename),Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),
        chunk("IHDR",header),chunk("IDAT",deflateSync(buf)),chunk("IEND",Buffer.alloc(0))]));
}
for(const [name,cell] of tiles) png("tiles/"+name+".png",cell);
writeFileSync(path("tiles/entries.json"),JSON.stringify(entries,null,2)+"\n");
const all=[...tiles.keys()];
const board=blank(12*35+3,Math.ceil(all.length/12)*35+3,ink);
for(let i=0;i<all.length;i++) {
    const a=tiles.get(all[i]);
    for(let y=0;y<32;y++)for(let x=0;x<32;x++)
        board[3+y+35*Math.floor(i/12)][3+x+35*(i%12)]=a[y][x]||"26485e";
}
png("sample.png",board,3);
console.log(entries.length,"entries",entries.flatMap(e=>e.id).length,"terrain IDs",tiles.size,"sprites");

const renderGrid=blank(12*32,7*32,ink);
const assembly=[
    "D55555A-L~SS",
    "6..rl.6.~wwS",
    "6mlll.6r~ww~",
    "6ffln.6r~ss~",
    "B55555C..ss~",
    "...gmmnn.~~.",
    "...ggmmml..f"
];
const families={
    "5":"pavement_y_solid_ew","6":"pavement_y_solid",
    D:"pavement_y_solid_es", A:"pavement_y_solid_sw", B:"pavement_y_solid_ne", C:"pavement_y_solid_wn",
    "-":"pavement_w_ew", ".":"dirt",f:"fern",n:"grass_tall",l:"grass_long",m:"mud",g:"railroad_rubble",
    r:"rock",S:"sand",L:"dirtmound","~":"water_sh",w:"water_dp",s:"water_moving_sh"
};
const orientation=[
    ["unconnected",0],["end_piece",0],["end_piece",1],["corner",0],
    ["end_piece",3],["corner",3],["edge",1],["t_connection",0],
    ["end_piece",2],["edge",0],["corner",1],["t_connection",1],
    ["corner",2],["t_connection",3],["t_connection",2],["center",0]
];
function compose(key,mask,variant){
    let e=entries.find(e=>[e.id].flat().includes("t_"+key));
    const [id,r]=orientation[mask];
    let rot=0;
    if(e.multitile){e=e.additional_tiles.find(t=>t.id===id);rot=r;}
    const cell=blank();
    for(const layer of ["bg","fg"]){
        if(!e[layer])continue;
        const def=e[layer];
        let pixels=tiles.get(Array.isArray(def)?def[variant%def.length].sprite:def);
        if(layer==="fg")for(let turn=0;turn<rot;turn++)
            pixels=seq(32).map(y=>seq(32).map(x=>pixels[x][31-y]));
        for(let y=0;y<32;y++)for(let x=0;x<32;x++)
            if(pixels[y][x])cell[y][x]=pixels[y][x];
    }
    if(cell.flat().some(pixel=>!pixel))throw Error(key+" transparency");
    return cell;
}
const waterIds=new Set(["s","w","~"]);
for(const [y,line] of assembly.entries())for(const [x,c] of [...line].entries()){
    const key=families[c];
    const links=k=>waterIds.has(c)?waterIds.has(k):c===k;
    const mask=[assembly[y+1]?.[x],line[x+1],line[x-1],assembly[y-1]?.[x]]
        .reduce((v,k,i)=>v+(links(k)?1<<i:0),0);
    const pixels=compose(key,mask,rnd(101));
    for(let b=0;b<32;b++)for(let a=0;a<32;a++)renderGrid[y*32+b][x*32+a]=pixels[b][a];
}
png("assembly.png",renderGrid,3);
