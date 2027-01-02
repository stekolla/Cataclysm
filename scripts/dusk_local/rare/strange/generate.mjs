// Cataclysm: Fault Lines. Dusk uncommon creatures, special encounters and corpses.
// Run with Node 22.2 or newer. External sprite names are resolved at pack time.
import {mkdirSync, writeFileSync} from 'node:fs';
import {crc32,deflateSync} from 'node:zlib';
import {fileURLToPath} from 'node:url';
const root = fileURLToPath(new URL('.',import.meta.url));
mkdirSync(root+'tiles',{recursive:true});
const sprites = new Map(), entries=[];
const ink='081922', deep='122d3b', shade='253e50', steel='41677b', aqua='75b5be',
      frost='a6dfd9', bone='fff1cc', grey='b6d0ca', gold='ffcf78',
      amber='ef9b54', coral='ff7960', red='ae553c', moss='b0c377', mint='e0ecae';
const n = (count,fn) => Array.from({length:count},(_,i)=>fn(i));
function board(w,h){return n(h,()=>Array(w).fill(null))}
function uint(v){const b=Buffer.alloc(4); b.writeUInt32BE(v); return b;}
function chunk(type,buf) {
    const dat=Buffer.concat([Buffer.from(type),buf]);
    return Buffer.concat([uint(buf.length),dat,uint(crc32(dat))]);
}
function save(path,grid,scale=1){
    const w=grid[0].length*scale,h=grid.length*scale,stride=1+w*4;
    const raw=Buffer.alloc(stride*h);
    for(let y=0;y<h;++y)for(let x=0;x<w;++x) {
        const col=grid[Math.floor(y/scale)][Math.floor(x/scale)];
        if (col) raw.writeUInt32BE(Number.parseInt(col.length===6?col+'ff':col,16),stride*y+1+x*4);
    }
    writeFileSync(root+path,Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),
        chunk('IHDR',Buffer.concat([uint(w),uint(h),Buffer.from([8,6,0,0,0])])),
        chunk('IDAT',deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]));
}
let grid;

const pal = { k:ink, d:deep, s:steel, t:aqua, u:frost, c:'d6eae3', w:bone, b:grey,
    r:red, a:amber, g:gold, x:coral, p:'658468', m:moss, l:mint, h:'334f4f', o:'755042',
    v:shade, j:'c47a50', e:'d6bdad', y:'c77b73', i:'614045', z:'302b38', n:'884644',
    f:'9eae7e', q:'4b6352', F:'ebdfac', A:'b58747', B:'5e4d39', V:'655e76', P:'cabcd1',
    T:'99899f', D:'3d415a', R:'af9a83', U:'796555', H:'b8a183', G:'dad2b3', Y:'dcad60',
    S:'859aa1', W:'b7c6bd', M:'475b69', Z:'182735', L:'7b8664', X:'4d4137', C:'b47440',
    J:'8a5437', E:'917552', O:'de8a46', N:'d59d67', I:'76ada8', K:'984936' };
function role(spec) {
    let obj={};
    '12345'.split('').forEach((key,i)=>obj[key]=spec[i]);
    return obj;
}
const greyFur='cWSMv', tawny='FGHEB', fox='wNOJK', darkFur='bSMvZ', charcoal='SMvdk', tan='FYACB',
    olive='lfLqh', yellow='wgaJB', rose='eijnz', lavender='cPTVD', blue='butsv', brown='GNJUx';
let map;
function put(x,y,ch) {
    if(!ch || ch===' ')return;
    if(!map[ch])throw new Error('Unknown color '+ch);
    x=Math.round(x); y=Math.round(y);
    if(x>=0 && x<32 && y>=0 && y<32)grid[y][x]=pal[map[ch]];
}
function stamp(x,y,rows) {
    if(typeof rows==='string')rows=rows.split('/');
    rows.forEach((r,j)=>r.split('').forEach((ch,i)=>put(x+i,y+j,ch)));
}
function box(x,y,w,h,ch){
    for(let i=0;i<w;i++)for(let j=0;j<h;j++)put(x+i,y+j,ch);
}
function link(c,w,...points){
    for(let i=2;i<points.length;i+=2){
        const x=points[i-2],y=points[i-1],dx=points[i]-x,dy=points[i+1]-y;
        const steps=Math.max(Math.abs(dx),Math.abs(dy),1);
        for(let j=0;j<=steps;j++)box(x+dx*j/steps,y+dy*j/steps,w,w,c);
    }
}
function ellipse(x,y,rx,ry,c) {
    for (let u=-rx;u<=rx;u++)for (let v=-ry;v<=ry;v++)
        if(u*u*ry*ry+v*v*rx*rx<=rx*rx*ry*ry)put(x+u,y+v,c);
}
// Use the same dark one-pixel exterior keyline on light and dark surfaces.
function outline() {
    const original=grid;
    grid=board(32,32);
    original.forEach((row,y)=>row.forEach((c,x)=>{
        if(c){put(x+1,y,'k');put(x-1,y,'k');put(x,y+1,'k');put(x,y-1,'k');}
    }));
    original.forEach((row,y)=>row.forEach((c,x)=>{if(c)grid[y][x]=c;}));
}
function shadow(radius,y=29,x=16) {
    for(let i=0;i<32;i++)for(let j=0;j<32;j++)if(!grid[j][i] && ((i-x)/radius)**2+((j-y)/1.45)**2<=1)grid[j][i]=ink+'78';
}
function create(id,colors,paint,{standing=false,foot=0,footY=29,swap={}}={}){
    grid=board(32,32);
    map={...Object.fromEntries(Object.keys(pal).map(k=>[k,k])),...role(colors),...swap};
    paint();
    outline();
    if(foot)shadow(foot,footY);
    const ids=[id].flat().map(n=>n.startsWith('corpse_mon_')||n.startsWith('debug_mon')?n:'mon_'+n);
    const name='strange_'+ids[0].replace(/^mon_/,'');
    // Sprite profiles are drawn facing west. The north-up renderer expects
    // an east-facing base frame and mirrors it when the creature turns west.
    if (ids[0].startsWith('mon_')) {
        grid.forEach(row => row.reverse());
    }
    const entry={id:ids.length===1?ids[0]:ids,fg:name,rotates:false};
    if(standing)entry.bg='dusk_shadow';
    entries.push(entry);
    save('tiles/'+name+'.png',grid);
    if(standing)shadow(13);
    sprites.set(name,grid);
}
// Street silhouettes share their foot line, staggered legs, and olive flesh ramp.
// The ornament on each body is anchored to the kind of creature it identifies.
function trousers(gait='loose'){
    if(gait==='loose')stamp(6,19,[
        '        sssvvsvv', '       tssvvvkkdv', '     bssvvvkk  dvv',
        '    tsvvv      svv', '   tsvv         svv', '  tsvv           svv',
        '  svd            svd', '  vdd             vd', ' hhp              hd',
        'pph              hhh', 'hh              hhh'
    ]);
    if(gait==='narrow')stamp(8,19,[
        '      33334455','      34444445','     2344  455','     344   455',
        '    344    345','    445    345','    455    445','    455    455',
        '   hhh     hhh','  qhh     qhhh',' hhh     hhh'
    ]);
    if(gait==='stride')stamp(5,19,[
        '          343455','        233444455','       23345   445','     12345     345',
        '    23445       345','   2345         445','   344          445','  345           445',
        '  SSR           hvv',' vvd           svvd','vvv           vvvv'
    ]);
}
function shambling(coat=false) {
    stamp(8,7,[
        '       112233','     112233334','    12233344334','  12233444433345',
        '  23334454442345','  33344444333345','   4445533423445',
        '   3445344234445','   234544233444','   334542344445','   334553445545',
        '   2344433455445','   3333344455555','  23444445545555'
    ]);
    if(coat) stamp(10,17,[
        ' 2334455444445',' 2343455444445',' 3344455544455',' 34444k5544445',
        '23444k 55344445','3444k  53444445','45 4   54  5445','5           54'
    ]);
}
function face(x=8,y=2){
    stamp(x,y,['   llmm','  lmmpphp',' llmmpphhp',' lmkkhhphh',' kxxkmpqhk',' lpphmphh',' llkkhph',' mmmkh',' oo']);
}
function grab(low=false) {
    if(low){
        stamp(3,12,['    lmm12333444','  llmmp3333445',' lmmpk  qhhh',' mpqk',' pp p',' h  h']);
        stamp(6,14,['             12333','           1233344','        k12333445','       12333345','     lmmp3345','   llmmpph','  mmpk  hp','  ph h  h',' h']);
    } else {
        stamp(2,11,['  lllmmb12333444',' lmmppk  334455',' mp p h',' h  h']);
        stamp(5,13,['            22334','           123345','         1123445','   llmmp123344','  mmmpph3345',' pp h  h',' h  h']);
    }
}
function dead(id,ramp,paint,swap={}){create('zombie_'+id,ramp,paint,{standing:true,swap});}

function beast(id,ramp,paint,foot=12){create(id,ramp,paint,{foot})}
const sea='cutsh', verdigris='butsh', rust='wajni', brass='wYAJB', china='wcWSM', iron='bSMvd';
function shell(x,y,w,h) {
    box(x,y,w,h,'5');box(x+1,y,w-2,h-1,'3');box(x+1,y,w-2,1,'2');box(x+1,y,1,h-1,'2');box(x+2,y,w-4,1,'1');
    box(x+w-3,y+1,2,h-2,'4');
}
function skull(x,y){
    stamp(x,y,'  wwGGW/ wGGWWbM/wGGWbWbM/WkkkWkkM/GkkkWkkM/ WGbkkb/  Gkkb/ wGkWb');
}
function arc(large=false){
    stamp(2,3,'    u/   t/  u/ ttu/   c/  u/ u');
    stamp(23,1,'    u/   t/  u/ tu/  u/ tu/t');
    stamp(23,15,'    u/   t/  uc/ uu/  tu/   c/  t/  u');
    if(large)stamp(1,17,' t/  c/  uu/   u/  tt/   c/    u');
}
function carapace(x,y){
    stamp(x,y,'  wGGWWW/ wwGGGbbb/wWWbbbbbM/WbbMMMbMM/GGkbkkkk/ bbWbbbW/ WWbbMM/ bkkkkkM/  WbbMM/');
}

function bloom(x,y){
    stamp(x,y,'    bwwb/  cuuuWcWb/ cWccWbbbbb/WWbbccbbbbM/  MMssMsvv/   b M');
    stamp(x+2,y-1,'b  w/    w    c/  u/      c');
}

function vapor(x,y,kind){
    stamp(x,y,'     2/  12 2/  122/ 12333/  23334/  333334/  433444/    344/   23/    3');
    if(kind==='acid')stamp(x,y,'  ll/  mmm/   mp/ m/    mp/   lmp/    mp');
}

function longHands(claws=false){
    link('4',3,12,10,7,15,4,24);link('2',2,12,10,7,15,4,23);
    link('4',4,19,12,20,17,17,25);link('3',3,19,12,19,17,17,24);
    link('2',1,18,11,18,19,16,23);
    stamp(1,22,'   1234/ 112334/122334/23 34 4/2  3  4/   3');
    stamp(14,23,'   1234/ 112334/122334/23 34 4/2  3  4/   3');
    if(claws)stamp(1,26,'w   w          w  w/    w          w');
}

function openMouth(x,y,c='x'){
    stamp(x,y,'  iii/ iwwWi/izzzzi/izzkki/ izzki/ iwwi/  ni');box(x+2,y+4,2,1,c);
}

function harness(camo=false){
    stamp(12,9,'  B k 3334/   kk 233344/  kkkk33445/ 2345k34445/ 233344455/  44455555/  kkkkkkkk/  22332234/  33443345/  44445555/ bkkkkgkkk');
    if(camo)stamp(15,9,'qfLphhL/ pqLLqf/ LhhpLf/ qfLLh/  hhhL/ Lfqq/  hL');
}

function helmet(kind='army'){
    stamp(6,1,'     111222/    122233334/   2223333344/   2344444444/ 334444444444/ 555555555555/           55');
    if(kind==='army')stamp(10,2,' fLLqqL/ fqLqqhh/LpqhqfLLq/qhqhhLqhh');
    if(kind==='mine')stamp(7,1,'    ggaaa/  gggggajj/ aggaaajjj/ogwgggjjjj/ogwgggggggg/  JJjjjjJJJ');
    if(kind==='pilot')stamp(8,6,' kkkktMk/ MtuMkkM/  M  kk');
    if(kind==='leather')stamp(10,3,'bWbSMMM/bSSMMMv/ kkkkkk');
}

function goggles(){
    stamp(8,6,' kkkkkkkkk/ ttuMtubvk/  MMMMM');
}

function uprightDog(ear,tail,build,coat) {
    // Paired hind and forefeet, thick shoulder, dipped belly, hock.
    const stub=build==='short', stout=build==='heavy', top=stub?5:stout?1:0;
    const add=(x,y,rows)=>stamp(x,y+top,rows);
    if(!stub){
        stamp(9,20,['445         4455',' 445        4555','  45         455','  45          45','  45          45','  45          45','  45          45',' 445         445']);
        stamp(5,19,['   234        33455','   3344       33445','   334        33455','   334         2455','   34          335','   34           35','   34           345','  34            345','  34            35',' 234          2345',' 444          4445']);
    } else stamp(6,25,[' 2344  45    334 45',' 345  45      34 45',' 345  45      34 45','234  445    233 445','444  445    445 445']);
    if(tail==='up')add(23,7,['       2','      22','     23','     23','    234','    34','  2344',' 3444','3444']);
    if(tail==='bush')add(22,14,['34','234',' 2344','  22344','  23334','   23344','    33344','     3344','     3444','      344','       44']);
    if(tail==='curl')add(22,9,['    222','    3422','      22','      23','  222234',' 233344','344']);
    if(tail==='low')add(22,15,['234',' 234','  234','    34','    234','     34','     345','      34','       4']);
    add(5,10,[
        '    2344','   123344','   233333344','  1233322222222222',
        '  12332222222222333','  123333333333333334','  223333333333333334','  2333333333333333344',
        '  2333344444444433344','  2333344555554433344','   334445      433444','   34445        4444','   344           44'
    ]);
    if(stout) add(5,15,[' 1233',' 2233',' 2334',' 3333',' 3344',' 4444','  444','   44']);
    if(coat==='saddle')add(11,13,[' 55555555555','  55555555555','  55555555555','   555555555','    55555']);
    if(coat==='blaze')add(6,12,['   1122','  111122',' 111122',' 11112',' 21122','  1222','  122','  122','  12']);
    if(coat==='patch')add(12,13,['   5555   555','  54555   555','  5555  55555','   554  55555','        5555']);
    if(ear==='fox')add(5,4,[' 2    2',' 22  22',' 232 232',' 2423442',' 3323432',' 3334332']);
    if(ear==='pointed')add(5,4,['  2    2',' 23   23',' 24  234',' 24 2344',' 2343444']);
    if(ear==='stub')add(6,6,[' 33  33',' 3443444',' 234344']);
    add(stout?3:1,8,[
        '     1222333','    122333333','    21k334444','  2233k334443','k122233344433','k122234444433','  111155544','    445555'
    ]);
    if(ear==='flop')add(9,8,[' 33444',' 34445','444445','455445',' 4554','  45']);
    if(ear==='pointed')add(9,8,[' 5554',' 5544',' 555','  55']);
    if(ear==='fox')add(3,12,[' 2223333','  1111111','   111123','    11123','     1122','       12']);
    if(coat==='blaze')add(5,8,[' 111',' 11',' 1k',' 1k','11']);
    add(stout?8:6,10,['wk','kk']);
}

function hooves(y=16){
    for(let [x,dx] of [[12,0],[22,2],[9,-1],[20,-2]]){
        const near=x===9||x===20;
        link(near?'3':'5',2,x,y,x-1,y+5,x+dx,27);
        if(near)link('2',1,x,y+1,x-1,y+5,x+dx,27);
        stamp(x+dx-1,27,' 44/555/555');
    }
}

function leg(x,y,u,v,a,b,c='4',wide=1){
    link(c,wide,x,y,u,v,a,b);
    link('2',1,x,y,u,v);
    box(u,v,wide+1,wide,'3');
}

function node(x,y,w,h){
    ellipse(x,y,w,h,'4');ellipse(x,y-1,w,h-1,'3');
    ellipse(x-1,y-h+2,Math.max(1,w-2),1,'2');box(x-2,y-h+1,2,1,'1');
}

function wing(x,y,dx,dy,h=3){
    link('s',h,x,y,x+dx,y+dy);link('I',h-1,x,y,x+dx,y+dy);link('u',1,x,y,x+dx,y+dy);
    link('b',1,x+2,y+1,x+dx,y+dy+1)
}

function lens(x,y,bad=true){
    box(x,y,6,3,'Z');box(x+1,y+1,4,1,bad?'x':'u');put(x+1,y+1,bad?'g':'w')
}

function treads(x,y,w,h){
    box(x,y,w,h,'v');box(x+1,y,w-2,1,'S');box(x+1,y+h-1,w-2,1,'v');
    for(let k=x+2;k<=x+w-2;k+=4){
        ellipse(k,y+Math.floor(h/2),2,2,'Z');ellipse(k,y+Math.floor(h/2),1,1,'M');
        put(k,y+Math.floor(h/2)-1,'S');put(k-1,y+h-1,'S')
    }
}

function barrel(x,y,length,thick=2){
    box(x,y,length,thick,'v');box(x,y,length,1,'S');box(x+1,y,1,thick,'b');box(x+3,y,2,thick,'M');
    box(x+5,y,1,thick,'k');box(x-1,y,1,thick,'Z');
}

function shared(names,fg,standing=false){
    const ids=names.split(' ');
    const entry={id:ids.length===1?ids[0]:ids,fg,rotates:false};
    if(standing)entry.bg='dusk_shadow';
    entries.push(entry);
}
function actor(name,ramp,draw){
    create(name,ramp,draw,{standing:true})
}
const fossil={l:'G',m:'W',p:'b',h:'S'},ice={l:'c',m:'u',p:'t',h:'s'},dark={l:'S',m:'M',p:'v',h:'Z'};


// Ferals use the same stride, flesh swatches and grip positions as street
// ferals. Control surfaces and weapons identify variants within a squad.
function feralFace(){
    stamp(9,2,'   BBRRB/  BHHBHBX/ BUBBBXXBB/ HNNHBBBXX/NrrJBNBBX/NNJONJRBB/ NRkkAJB/ BNNNJX/  BJB');
}
function hands(armored=false){
    if(armored)stamp(5,11,'    112223334/   123334445/   33445555/       1223344/ 122233334455/ 23334444455/ 344455555');
    else stamp(6,12,'NH223344/JR3455/ NXd/     HN11223/ JNNNR223345/   JJNUU3445/   JJ');
}
function rifle(kind='rifle'){
    box(1,13,20,2,'M');box(1,13,11,1,'S');box(6,13,11,3,'v');box(7,13,9,1,'s');
    box(2,12,1,3,'M');stamp(15,12,'     UU/  vbUUU/vvUUUU/ vv XX/  X');
    stamp(9,15,'  MM/vvM/vv');stamp(6,14,' NNN       HH/ JJJ       NJ/  J         J');
    if(kind==='sniper'){stamp(8,10,'  bbbbbb/ SSSSSSSS/   vv');box(1,13,4,1,'b')}
}
function shield(){
    shell(5,10,12,16);stamp(6,11,'kkkkkkkkkk/kbtttsvvkk/ktsssvvvkk/kkkkkkkkkk/');
    stamp(7,17,'  bSSMbb/  SvvbMM/  kkkkkk');box(7,23,8,1,'M');
    stamp(1,10,'bbbbbb/MMMMMM/  vvv/   M');
}
function plateLegs(){
    trousers('stride');
    for(let [x,y] of [[9,21],[21,21]])shell(x,y,5,5);
    stamp(5,25,'  2233           344/ 23445           445/ 3444           4455/34444          44455/55555          55555');
}
function powerSuit(kind){
    plateLegs();shambling();
    shell(11,10,13,11);shell(16,7,11,7);shell(8,10,6,7);
    stamp(14,13,' bSSSMMMM/  vvvvvvv/  Mttttv/   svvvv/    bbb');
    stamp(8,2,'   12222233/  1233333344/ 12333444444/ 23444445555/ kkkkkkkkk45/ kxxgrrkkk45/  23k344445/   3MMM333/   4vZvZv4/    MMMMM');
    hands(true);
    if(kind==='melee'||kind==='blades'){
        for(let x of [2,4,6]){link('W',1,x,6,x+3,13);link('W',1,x,20,x+4,15)}
        if(kind==='blades'){
            link('c',2,1,22,10,15);link('w',1,1,21,10,14);link('u',1,1,22,10,15);
            link('w',2,3,5,7,13);box(19,10,6,1,'r');box(14,14,5,1,'x')
        }else arc();
    }else if(kind==='shotgun'){
        barrel(2,12,12,4);box(2,14,8,1,'Z');box(12,13,4,3,'M');box(9,12,7,1,'b');
        box(17,11,6,1,'u')
    }else if(kind==='grenade'){
        shell(3,11,13,7);stamp(3,12,'SSSSMvvv/MMMMvMMv/kkkkkMMv/SSSSMvvv');
        for(let x of [12,15,18,21])stamp(x,17,'g/JA/JA/AB')
    }else if(kind==='blaster'){
        shell(4,11,14,7);box(2,12,5,5,'s');box(3,13,5,3,'t');box(3,14,5,1,'w');
        for(let x of [9,11,13])box(x,12,1,5,'u');
        link('u',1,16,12,20,12,23,9)
    }else{
        shell(6,13,7,5);box(7,14,3,1,'u');arc();
    }
}
for(const [id,ramp,kind] of [
    ['pa_boss','WSMvZ','basic'],['pa_boss_melee','WbSMv','melee'],['pa_boss_shotgun','bSMvZ','shotgun'],
    ['pa_boss_grenade','HRSMv','grenade'],['pa_boss_blaster','utSMv','blaster'],['fpf_boss','GSMvZ','blades']
])actor('feral_'+id,ramp,()=>powerSuit(kind));
for(const [id,ramp,role] of [
    ['blackops_boss_commander','SMvZk','leader'],['blackops_boss_bioop','SMvZk','bio'],
    ['blackops_boss_technician','SMvZk','tech'],['blackops_boss_sniper','SMvZk','sniper'],
    ['swat_boss_commander','bSsvZ','command'],['swat_boss_shieldman','WSsvZ','shield'],
    ['swat_boss_grenadier','bSsvZ','gas'],['swat_boss_cloaker','SMsvZ','quiet']
]){
    const black=id.startsWith('blackops');
    actor('feral_'+id,ramp,()=>{
        trousers('stride');shambling();feralFace();harness();helmet('leather');hands(true);
        if(black){vapor(20,1,'dark');stamp(8,6,' kkkkxrrkk/ rxxkknnk/  kkMvMv/  vvvvZ')}
        else {stamp(9,6,' rkkkttbk/ rrkMsssk/  kMMMvv');stamp(18,10,' bcb/ bbb/  S')}
        if(role==='shield')shield();
        if(role==='bio'){stamp(7,10,'   uu/  utI/ cuu/  uu');arc();shell(10,16,9,3);box(13,17,4,1,'u')}
        if(role==='tech'){stamp(6,10,'  kkkk/  kttk/  kttk/  kkkk/  kSSk');box(6,7,1,5,'S');link('t',1,6,15,6,19,16,19);box(21,9,3,2,'g')}
        if(['leader','command','sniper'].includes(role)){rifle(role);if(role!=='sniper'){box(16,3,3,1,'G');box(17,4,2,1,'G')}}
        if(role==='gas'){stamp(3,7,'  WW/ WW M/  bbb/ bMMMb/ bMtMb/ bMMMb/  SSS');for(let x of [12,15,18,21])stamp(x,16,'bS/ss/st/ss')}
        if(role==='quiet'){vapor(20,1,'dark');stamp(8,5,'  kkkkMM/ lklklkk/  kvvvM');link('M',2,4,9,8,20);link('S',1,4,9,7,15)}
    })
}
for(let [id,ramp] of [['corpo','bSMvZ'],['bodyguard','SMvZk']])actor('feral_'+id,ramp,()=>{
    trousers('stride');shambling();feralFace();hands();
    stamp(14,9,' wwWWb/  WrW/  WrW/   r/   n/   n/   n');box(20,10,2,1,'W');
    if(id==='corpo'){stamp(11,2,'  bbWWb/ bHWWbbb/ WUURRRb/   UUURRR');rifle()}
    else {box(9,6,7,2,'v');box(9,6,4,1,'S');stamp(1,11,' bbbbbbbb/ MMMMMMMM/   MMMMMM/    MMMv/     MMv');box(16,11,1,3,'b')}
});


// Hub 01 prototypes use angular enamel shells with a single sensor eye.
// Four different arm and hip assemblies separate the androids.
for(let [role,ramp] of [['bodyguard','cWSMv'],['assault','btSMv'],['regenerative','cuIsh'],['electric','wgSMv']]){
    actor('hub_'+role,ramp,()=>{
        const agile=role==='assault',heavy=role==='bodyguard';
        for(let side of [-1,1]){
            const x=15+side*4,dx=agile&&side===-1?x-4:x+side*2;
            link('4',3,x,17,dx,22,dx+side,27);link('2',1,x,17,dx,22,dx+side,27);
            if(agile){link('3',2,x,17,x+side*4,20,dx,25);box(dx,21,3,2,'t')}
            else shell(dx-1,21,5,5);
            shell(dx-2,26,6,4);
        }
        shell(9,9,14,10);shell(10,2,11,8);lens(10,5);
        stamp(14,10,' 4ii444/ 4tttt4/ 444444/  22/  44');
        if(heavy){shell(17,6,10,8);shell(7,10,8,10);shell(17,14,8,8);stamp(9,12,' 3W33/33333/44444/22222/33333');box(6,19,7,2,'S')}
        else{
            link('4',3,10,11,7,14,4,12);link('2',1,10,11,7,14,4,12);
            link('4',3,21,11,21,17,13,19);link('2',1,21,11,21,17,13,19);
        }
        if(role==='electric'){
            for(let [x,y] of [[2,10],[9,16]]){
                shell(x,y,6,7);stamp(x,y+1,'ut ss/cusss/cu su/ut ss');
            }
        }
        if(role==='regenerative'){for(let [x,y] of [[12,10],[9,20],[18,19]])stamp(x,y,' 2b2/ b2b/ 2b2/ b2b');stamp(13,13,' m/mmm/ m')}
        if(agile){stamp(3,12,'  bbMM/ bMMMM/ bbbMM');stamp(20,8,' 1/ 12/ 123/ 234/ 345');box(10,6,4,1,'u')}
    })
}
create('hub_recon','cutMv',()=>{
    for(let x of [7,24])for(let y of [9,19]){
        link('4',2,x,y,14,14);box(x-4,y,9,2,'M');box(x-3,y,7,1,'t');box(x-1,y+1,3,2,'W');
    }
    shell(9,10,14,9);node(15,16,5,5);ellipse(15,16,4,4,'v');ellipse(15,16,3,3,'s');ellipse(15,16,2,2,'Z');put(14,15,'u');box(20,12,2,1,'g');
});
beast('hub_talon','WbSMv',()=>{
    treads(7,19,21,6);shell(6,17,22,7);treads(4,22,25,7);shell(16,7,8,12);
    shell(9,13,13,5);lens(10,14);
    shell(8,6,14,7);box(4,8,10,3,'s');box(3,8,6,3,'t');box(2,9,6,1,'w');box(4,7,2,5,'u');
    for(let x of [10,13,16])box(x,7,1,5,'u');link('s',2,21,9,25,10,26,17);box(20,3,1,5,'S');
},13);
beast('uafv_xm246e1','WSMvZ',()=>{
    treads(3,17,25,8);shell(2,13,28,11);treads(2,21,28,8);shell(11,6,17,10);shell(16,3,8,5);
    barrel(1,9,17,5);box(1,8,4,7,'M');box(1,8,4,1,'b');box(2,10,1,4,'Z');lens(16,4);
    for(let x of [4,9,14,19,24])shell(x,16,5,5);box(25,1,1,7,'W');box(26,7,2,6,'A');
},14);
for(let [role,ramp] of [['combat','YjJvZ'],['recon','butMv'],['lifter','wgAJB']]){
    actor('mech_'+role,ramp,()=>{
        for(let side of [-1,1]){
            const x=15+side*6;
            link('5',4,x,16,x+side*2,22,x-1,26);link('2',2,x,16,x+side*2,22,x-1,26);
            shell(x+side*2-1,19,5,5);shell(x-2,26,7,4);
        }
        shell(8,5,16,13);shell(11,2,10,9);stamp(11,5,' MMMMMMMM/ MuttssvM/ MtsvvvMM/ MMMMMMMM');
        shell(6,8,6,8);shell(20,7,7,9);box(14,14,6,2,'v');
        if(role==='combat'){
            shell(2,8,9,8);for(const x of [3,6])for(const y of [9,12])stamp(x,y,'ZZ/Zx');
            barrel(4,15,14,3);shell(17,12,8,6);box(19,14,5,1,'x');
        }
        if(role==='lifter'){
            for(let x of [2,23]){shell(x,10,6,11);stamp(x,19,' 2  2/ 2222/ 3  3/ 3  3/ 4  4');box(x+1,14,4,1,'Z');box(x+2,15,2,1,'Z')}
            box(12,3,6,1,'g')
        }
        if(role==='recon'){box(22,1,1,8,'S');box(24,4,1,4,'t');barrel(2,13,16,2);shell(9,11,10,4);box(8,12,4,2,'t');box(20,8,2,6,'t')}
    })
}


// Human mutants. Elfa's decoy and both forms of the hallucination should
// not leak a state the player cannot distinguish by appearance.
for(let [variant,ramp] of [['marloss_zealot_m','ePTVi'],['marloss_zealot_f','cPTVD']]){
    actor(variant,ramp,()=>{
        trousers('narrow');shambling(true);feralFace();
        stamp(9,4,'   VVaVU/  TeHHTUV/  ccHbJJ/ eWHHJUB/  WWHJU/  cbyJ/  bbb');
        if(variant.endsWith('_f'))stamp(14,1,' TTTT/ TUVVV/  TVVVD/  VVVDD/  VVVDD/   VVDD/   VUVDD/   UVVD/   UVVVD/     DDD');
        else stamp(10,1,'    HHH/  EEHHHU/ UUUUBUU/      BB');
        // Hands lifted close to face in prayer.
        link('3',3,18,13,12,18,8,13);link('2',1,18,13,12,18,8,13);
        stamp(6,9,'e e/eeHe/ HHJ/ eHJ/  HJ/  JJ');
        stamp(14,11,'  cVVc/  VVV/  PT/  Tu/  TT');
        if(variant.endsWith('_f'))stamp(12,20,'2  2334/   2344/    345/     5')
    })
}
actor('mutant_alpha','wgAJB',()=>{
    trousers('narrow');shambling();
    stamp(10,1,'   EEEEEE/  GYAHHHE/  GHEEJBE/ HHHHHHUB/ FHHHHJJB/ HkJHJJE/ eHHHHJJ/  HJJJJ/   HJJ');
    stamp(12,9,' 12HHJ32/  2HH32/   2233/    1/    1/    1/    1/    1/  555555555/    g');
    for (let [x,d] of [[10,-1],[21,1]]){
        link('4',3,x,10,x+2*d,15,x+d,19);link('2',2,x,10,x+2*d,15,x+d,19);
        stamp(x+d,19,'eHJ/HHJ/JJ')
    }
    stamp(10,26,' BBB    BBB/ BBX    BBX/GEE    GEE/XXX    XXX')
});
actor('mutant_medical','GYAJX',()=>{
    trousers('stride');shambling();
    stamp(5,4,'    eWHH/   eeHHyH/  eeHHynU/  eHHJyyJ/  kkHJJyy/ HHJHHnH/  HyHHJ/   yJJ');
    stamp(10,11,' GYyJJA/  GYUy/  J yY/   Jy/    yJ');
    link('4',3,19,11,22,14,17,19);link('2',2,19,11,22,14,17,19);
    link('3',2,11,12,7,19,4,17);stamp(2,13,' e e/eeHe/ HHH/  HH/  HH');
    stamp(12,18,'   eHJ/ eHJJ/HHH/ HJ');stamp(9,21,'  Hyy/  yJy/  n');box(17,11,3,1,'G')
});
create(['mutant_medical_summon','mutant_medical_summon_hostile'],'SMvZk',()=>{
    trousers('narrow');shambling(true);longHands(true);
    for(let [x,y] of [[6,5],[11,2],[20,4],[22,9],[4,13]])vapor(x,y,'ash');
    stamp(10,3,'    334/  33444/ 3344555/ 34555555/ 4b455b54/ 4555555/ 55  555/  5  55');
    link('3',1,13,13,18,11,20,12,16,16,19,18);box(13,14,2,1,'2');
});
actor(['mutant_elfa','mutant_elfa_decoy'],'Glmpq',()=>{
    trousers('narrow');shambling(true);
    stamp(9,2,'    ggYYYY/   gFggggYY/  lllmYggAY/  lmmppYgAAY/ lwmlpppYgAY/ llmppppYgAY/  mmmpppYJAY/   mmpppYJAY/   pppp YJA/   pll  YJ');
    for(let x of [10,14,18])stamp(x,1,' rr/ryxr/ nrr/  p');
    link('4',2,18,11,20,17,14,20);link('2',1,18,11,20,17,14,20);
    link('3',2,13,11,9,15,5,12);stamp(3,10,' m  m/ llm/  mp/  pp');
    stamp(13,11,' lYpl/ mglp/  lm/  ml/   g/  g p/  pl');
    stamp(12,18,'  lmgggl/   pmlmp/   l  p/      p');
    for(let x of [8,18,20])link('m',1,x,22,x-1,25,x+1,27)
});
shared('mon_mutant_elfa_protector','wildlife_bear');
// Composite aberrations. Multiple secondary mouths and the carefully placed
// extra heads should remain readable on top of overlapping masses.
function ribMouth(x,y){
    stamp(x,y,'  yyrr/ ywwwrr/ inkkki/  wkww/   n');
}
for(const [id,ramp] of [['fleshy_shambler','eyniZ'],['flesh_golem','eHrni'],['jabberwock','eTyni']]){
    const giant=id!=='fleshy_shambler',many=id==='jabberwock';
    actor(id,ramp,()=>{
        trousers('stride');
        for(let x of [9,21]){
            link('4',giant?4:3,x,17,x-2,21,x,26);link('3',2,x,17,x-2,21,x,26)
        }
        node(16,14,giant?10:7,giant?11:9);
        for(let [x,y,r] of [[10,10,5],[15,7,5],[20,12,6],[13,16,5],[18,19,4]])node(x,y,r,r);
        for(let [x,d] of [[8,-1],[21,1]]){
            link('4',giant?5:3,x,12,x+3*d,16,x+4*d,21);
            link('2',2,x,11,x+3*d,16,x+4*d,21);
            stamp(x+4*d-1,21,' 23334/233344/4 4 5/ 4  5')
        }
        if(many){
            stamp(5,3,'  eyyr  eyyr/  yyrryiiyyyi/ wwkkkHyywkkk/  iyyrriyrnni/  wwww nnwww/   ni    ni');
            stamp(19,4,'  eyy/ eyyrn/  kkrr/   iin/ wwkkk/  ii');
            ribMouth(8,12);ribMouth(15,16);
        }else{
            stamp(9,4,'  12222/ 1223334/ 23kk3kk/  43434');
            ribMouth(9,8);ribMouth(16,11);ribMouth(11,16);
            if(giant){node(20,7,4,5);stamp(17,6,' eHHHH/  HHHJJ/  kkkJ/   JJ')}
        }
    })
}


// Mammals retain the proportions of their wildlife counterparts.
for(let [id,ramp] of [['coyote_mutant_shark','GHURX'],['coyote_mutant_venom','GHEUB']]){
    beast(id,ramp,()=>{
        uprightDog('pointed','low','normal','plain');
        if(id.endsWith('shark'))stamp(1,11,'   wk33333/ k1223334/ kkkkkkkk/ wkwkwkw/  kwkwk/ 1111444/   444');
        else {
            for(let [x,y] of [[11,10],[13,12],[9,14]]){node(x,y,3,3);box(x,y,2,1,'m')}
            stamp(1,11,'    xk/ kk223/ lmlml/ lmmpm/ m p/ m/  / l');
        }
    });
}
beast('fungal_cow','wcWbM',()=>{
    hooves(18);ellipse(17,15,10,7,'4');ellipse(17,14,10,7,'3');ellipse(16,12,9,3,'2');
    link('4',1,25,13,28,19,27,24);box(26,22,3,4,'5');
    stamp(2,6,'w       w/Wb     bW/ bWWWWbb/  1123445/ 123333345/ 1k3333344/ 12334444/ 1233444/ 1122344/ yyy334/ nyny44/  nnn');
    stamp(10,9,'    555  55/   5555  555/  5555  55555/  555   55555/          555/  5555   5555/  55555  555/   5555');
    bloom(10,4);bloom(17,7);stamp(14,15,'  lw/ mmcp/  tWc/   cc');
});
for(let [id,small] of [['deer_mutant_spider',false],['deer_mutant_spider_fawn',true]]){
    beast(id,'GYAUB',()=>{
        const y=small?18:15;
        for(let i=0;i<4;i++){
            const x=11+3*i;
            leg(x,y,x+(i-1)*3,y+1,x+(i-1)*4,27,'5');
            leg(x,y,x+(i-2)*4,y+5,x+(i-2)*4-2,29,'4',small?1:2)
        }
        node(16,y,small?7:9,4);
        stamp(3,y-10,' 2      22/ 22    23/  122333/  1223334/ 12kk3k344/ 1k3k3k334/k112334434/  444  234/       1234/        234/        234');
        if(!small){
            link('H',1,7,8,4,4,4,1);link('H',1,5,5,2,4,1,2);
            link('H',1,10,8,13,5,11,2);link('H',1,13,6,16,4,16,1)
        }else for(let x of [14,17,20])put(x,y,'w');
        stamp(22,y-3,'  w/ ww/ 2w')
    },12)
}
beast('dermatik_incubator_deer','GNAUB',()=>{
    node(17,20,10,5);stamp(4,10,'   2   2/   23 23/   22323/  122333/  12wk334/ 122333334/1123344334/k1444  334/ 44   2334/       334');
    for(let x=13;x<23;x+=3)link('2',1,x,16,x-1,19,x+1,22);
    link('4',2,11,21,7,25,14,26);link('3',2,22,21,24,24,19,26);box(12,25,3,2,'5');
    for(let [x,y] of [[13,16],[18,18],[21,16]])stamp(x,y,' xy/gyra/ rnn');
},11);
beast('mutant_crawler','bSMvZ',()=>{
    for(let i=0;i<4;i++)leg(12+3*i,19,12+4*i,22,10+5*i,28,'4',2);
    for(let [x,y] of [[23,18],[26,14],[25,10],[22,6],[18,5],[14,6]])node(x,y,3,3);
    stamp(8,5,'   1222/  233344/ 334445/ 33445/ 344/ 44/  4');
    node(16,19,8,5);node(11,18,5,4);stamp(7,15,' 12222/ 3kk3kk/ 334444');for(let x of [16,19,22])put(x,18,'t');
    stamp(1,14,'  23/  244/  334/  33444/   33444/  23344/ 23344/ 3444');
    node(9,23,4,3);stamp(2,21,'  2222/ 223344/   3334/  3344/ 23344');
    for(let x of [14,17,20])box(x,16,1,6,'4')
},13);
for(let [id,ramp,young] of [['skittering_plague','GHUqi',false],['plague_nymph','GHAUX',true],['plague_vector','GHRoi',false]]){
    beast(id,ramp,()=>{
        const y=young?22:18;
        for(let i=0;i<3;i++){leg(13+i*3,y,9+i*6,y+2,7+i*9,28);leg(13+i*3,y,10+i*5,y-4,7+i*8,y-2)}
        node(18,y,young?6:9,young?4:6);node(10,y,4,4);
        stamp(7,y-2,'  xk/ kkk/  34');
        link('2',1,8,y-2,4,y-7,1,y-7);link('2',1,10,y-2,9,y-8,5,y-10);
        for(let x of [13,17,21])stamp(x,y-2,' n/ nr/  i');
        if(id==='plague_vector'){for(let x of [15,18,22]){leg(x,y,x+5,10,x+7,15);node(x,y-4,2,3);box(x,y-5,2,1,'r')}}
    },10)
}
for(let [id,ramp] of [['dark_wyrm','butsv'],['graboid','wcWbM'],['halfworm','eyHni']]){
    beast(id,ramp,()=>{
        if(id==='halfworm'){
            for(let i=0;i<5;i++){node(8+i*3,21+Math.round(3*Math.sin(i)),4,4);box(8+i*3,21,1,2,'4')}
            stamp(6,19,' yrr/ rir/ iin/  n');return
        }
        for(let i=0;i<5;i++){node(19+Math.round(3*Math.sin(i)),24-i*3,7,5);box(16,24-i*3,8,1,'4')}
        node(13,12,10,10);ellipse(12,11,8,8,'5');
        if(id==='dark_wyrm'){
            for(let i=0;i<16;i++){
                const a=Math.PI*i/8;
                link('w',1,12+Math.round(7*Math.cos(a)),11+Math.round(7*Math.sin(a)),12+Math.round(5*Math.cos(a)),11+Math.round(5*Math.sin(a)))
            }
            ellipse(12,11,3,3,'Z');link('t',1,7,17,7,21,9,22);put(9,25,'u');
        }else{
            for(let [x,y] of [[4,6],[21,6],[12,20]]){link('2',3,x,y,12,11);link('1',1,x,y,12,11)}
            ellipse(12,11,4,4,'i');
            for(let y of [9,12,15]){link('y',1,11,11,6,y,1,y-2);put(1,y-2,'w')}
        }
    },10);
}
beast('rat_king','bSMvZ',()=>{
    for(let i=0;i<6;i++)link('i',2,8+3*i,24,22-i*2,16,9+i*2,11,12+i,5);
    for(let [x,y] of [[9,19],[18,19],[14,14],[5,12],[15,9],[10,4]]){
        stamp(x,y,'  2  2/ 2y22234/ 2k3333344/k112333334/ 144443334/   444444/  y   y');
        put(x+2,y+2,'x')
    }
    link('y',1,22,21,28,17,26,11);link('y',1,16,25,9,24,4,26);
});
function tentacle(path,color='3'){
    link('4',4,...path);link(color,3,...path);link('2',1,...path);
    for(let j=0;j<path.length;j+=2)stamp(path[j]+1,path[j+1]+1,'W/ T');
}
create('kraken_boss','ePTVi',()=>{
    tentacle([8,20,2,15,2,6,5,4]);tentacle([21,19,26,16,27,8,24,5]);
    node(15,13,10,11);node(15,17,11,7);ellipse(15,15,9,4,'4');
    stamp(7,13,' 2222      2222/  wggJ    Jggw/  gkkg    gkkg/   gg      gg');
    tentacle([11,19,6,24,1,22]);tentacle([17,19,19,25,25,24]);tentacle([15,18,12,24,12,27]);
});
create('kraken_boss_tentacle','ePTVi',()=>{
    tentacle([11,26,9,19,13,12,21,10,22,5,18,2]);
    link('3',5,12,24,15,18,18,13);link('4',2,17,23,19,17,22,12);
    for(let y=15;y<27;y+=3)stamp(19-Math.floor((y-15)/2),y,'WWb/ Wb');
    link('2',1,21,4,18,2,15,3,14,5)
});


// Power leeches grow around a pale cyan midrib. The signal tree, eggs and
// mobile roots keep this color without introducing any light on the ground.
function roots(c='4'){
    for(let [x,end] of [[12,4],[14,10],[17,20],[19,27]]){
        link(c,2,x,22,x,24,end,28);link('2',1,x,22,x,24,end+1,27)
    }
}
function fern(x,y,d,up,count){
    for(let j=0;j<count;j++){
        const u=x+j*d,v=y-up*Math.floor((j+1)/2)+(j>count-3?1:0);
        if(j%2===0){
            link('3',1,u,v,u+d*3,v+2);
            link('2',1,u,v,u+d*2,v-3);
        }
        box(u,v,1,2,'4');put(u,v,'1');
    }
}
for(let id of ['leech_stalk','leech_blossom']){
    beast(id,'cutsh',()=>{
        roots();link('4',4,14,9,15,19,14,24);link('2',2,14,9,15,20,14,24);
        for(let d of [-1,1]){
            fern(16,18,d,1,12);fern(16,22,d,0,8);fern(16,13,d,1,11);fern(16,12,d,2,7);
        }
        if(id==='leech_blossom'){
            for(let [x,y] of [[10,7],[21,7],[15,3]]){
                ellipse(x,y+1,4,3,'D');stamp(x-3,y-1,' VT  TV/TPTVTPV/ VTuTV/ VVVVD/  VDD');
            }
        }
    })
}
beast('leech_radio','cutsh',()=>{
    roots();link('4',5,14,8,13,24);link('3',3,14,7,14,23);link('2',1,14,7,14,24);
    for(let d of [-1,1])for(let i=0;i<3;i++){
        const x=15+d*(10-i*3),y=10-i*3;
        link('3',2,15,15-i*3,x,y+3,x,y);
        link('2',1,15,15-i*3,x,y+3,x,y);
        stamp(x-1,y-2,' g/wgw/ Y');
        link('3',1,x+d*3,y-1,x+d*3,y+1,x,y+3);put(x+d*3,y-2,'g')
    }
    for(let i of [0,1,2])box(14,16+i*2,4,1,'t')
});
beast('leech_pod_cluster','wcuts',()=>{
    roots();link('s',2,7,24,10,18,25,23);
    for(let [x,y] of [[15,13],[8,20],[22,19]]){
        node(x,y,5,7);ellipse(x,y,3,4,'4');ellipse(x-1,y+1,2,2,'s');put(x-2,y-2,'1');put(x+1,y,'u');
        stamp(x-3,y+4,' 2cc1/  ub2');
    }
});
beast('leech_root_runner','cutsh',()=>{
    for(let x of [9,20]){leg(x,20,x+2,24,x-2,28,'4',2);leg(x+2,19,x+6,21,x+5,26)}
    link('4',2,22,21,26,20,29,16);
    node(16,20,9,4);node(7,19,5,3);stamp(2,17,'  1122/ 1tk33/223334/ 444');
    for(let [x,y] of [[12,7],[16,4],[21,8]]){
        link('4',2,x-1,17,x+1,y+3);stamp(x-1,y,'  1/ 112/ 1223/12334/12434/23434/ 3344/  44');
    }
});
beast('leech_root_drone','cutsh',()=>{
    for(let [x,y] of [[5,16],[14,9],[24,12]]){link('4',2,15,21,x,y,x+2,y-4);link('2',1,15,21,x,y,x+2,y-4)}
    node(15,22,6,5);stamp(6,20,'   23/  233/ 2234/ 34/ 4');box(11,20,2,2,'Z');put(11,20,'w');
    box(15,26,1,3,'u')
},7);
function leaf(x,y,d){
    for(let i=0;i<10;i++){
        const u=x+d*i,v=y-Math.floor(i*.7),h=Math.min(i,9-i,3);
        box(u,v-h,1,2*h+1,'q');box(u,v-h,1,h+1,'p');put(u,v,'m')
    }
}
for(let id of ['biollante_sprig','biollante_sprout','biollante']){
    const tall=id==='biollante',low=id==='biollante_sprig',y=low?19:tall?6:12;
    beast(id,'lfpqh',()=>{
        roots();link('4',5,13,22,13,y+2,11,y);link('2',2,13,22,13,y+2,11,y);
        for(let d of [-1,1]){leaf(15,24,d);if(!low)leaf(15,19,d)}
        if(tall){
            ellipse(13,9,7,7,'V');ellipse(11,8,6,7,'T');
            stamp(6,4,'  PTePTT/  PPTTPPTT/ PTPTTVTTV/ TTVVTVTTV/ TVVTVVTVV/ TVVTTVTVD/  VVTVVVD/  VVVVVD/   VVVVD/    VVD');
            link('q',2,15,6,19,6,19,10,17,14);box(8,15,1,2,'V')
        }else for(let [x,v] of [[9,y],[14,y-3],[19,y+1]]){
            link('p',1,14,y+4,x,v);ellipse(x,v,2,low?2:4,'V');stamp(x-1,v-2,' PT/ PT/ TV/ TV')
        }
    });
}
beast('fungal_fighter','GlLqh',()=>{
    roots();node(15,18,8,7);
    for(let d of [-1,1]){
        link('4',3,15,19,15+d*10,15,16+d*11,8);link('2',1,15,19,15+d*10,15,16+d*11,8);
        for(let y of [8,11,14])link('G',1,16+d*10,y,16+d*14,y-3);
    }
    node(14,11,5,6);stamp(10,8,'   12/  12233/ 223334/ 4kk4kk/ 44444/  345');
    for(let x of [10,15,20])link('G',1,14,10,x,3)
});
beast('triffid_heart','gyriV',()=>{
    for(let [x,y] of [[2,4],[14,1],[29,5],[1,22],[29,22],[10,29],[23,29]]){
        link('q',2,x,y,14,18);link('p',1,x,y,14,18)
    }
    node(16,17,9,10);node(12,13,5,6);node(20,13,5,6);
    stamp(10,5,'  nrn rr ni/  nrn rrin/  nrn rrni/   rr rni/    iini/    22222/   22333');
    link('n',2,12,10,17,15,15,24);link('y',1,12,10,17,15,15,24);
    link('n',1,17,15,22,14,23,11);link('2',1,15,18,11,17,9,19)
});
beast('triffid_radiant_boss','wgAJB',()=>{
    roots('B');link('E',5,14,13,13,23);link('H',1,14,13,13,23);
    for(let side of [-1,1]){leaf(15,24,side);leaf(15,20,side);link('p',2,16,17,16+side*12,15,15+side*12,8)}
    for(let i=0;i<12;i++){
        const a=Math.PI*i/6,x=15+Math.round(Math.cos(a)*8),y=11+Math.round(Math.sin(a)*8);
        ellipse(x,y,3,3,'3');link('2',2,14,10,x,y);put(x,y,'w')
    }
    ellipse(15,11,6,6,'J');ellipse(15,11,5,5,'a');ellipse(15,11,3,3,'g');ellipse(15,11,2,2,'w')
});
beast('player_blob','lmphq',()=>{
    ellipse(16,24,8,4,'4');ellipse(15,23,8,4,'3');node(15,20,6,5);
    for(let x of [11,18]){link('3',2,x,20,x-1,15);node(x-1,14,2,2);box(x-2,13,2,2,'k');put(x-2,13,'w')}
    stamp(12,19,'  llm/    mp/  545/   5')
},9);


// Unusual encounters. No damage auras, particles beyond the tile boundary,
// or extra combat markers. The orbiting fragments belong to the creatures.
create('signal_maw','bTVvZ',()=>{
    stamp(10,2,'  23333/ 2344444/ 3445555/34455555/44555555/ 4445555/  44555/   455');
    stamp(9,9,'    1222  22/  2233334444/  33344555444/  33444555445/  33445555555/   34445555/  33444555/  444445555/  44445555/   445555/   4455555/  445555555/  4455 5555/  4455   55/  445     55/   45      55/  4        5/            5');
    stamp(11,4,' t   b/  utbb/ WkWb/ kkWk/ WWk  u');
    for(let d of [-1,1]){
        link('4',2,15+d*4,11,15+d*6,15,15+d*10,19);
        for(let y of [18,20,22])link('t',1,15+d*9,18,15+d*14,y)
    }
    for(let [x,y,w] of [[6,4,9],[17,7,6],[4,12,10],[16,14,8],[8,21,6],[18,24,5]]){box(x,y,w,1,'v');box(x,y,w-4,1,'I')}
});
beast('amigara_horror','wcWSM',()=>{
    link('4',3,14,15,9,22,13,27);link('4',3,17,15,23,19,22,27);
    link('2',2,14,15,9,22,13,27);link('2',2,17,15,23,19,22,27);
    link('3',4,14,8,17,15,13,18);
    link('3',2,13,9,5,16,8,18,3,25);link('2',1,13,9,5,16,8,18,3,25);
    link('4',2,16,10,24,7,26,12,24,14,28,22);link('2',1,16,10,24,7,26,12,24,14,28,22);
    stamp(9,1,'    1122/   12224/   22333/  123344/  223344/  2k3k4/  2k3k4/  2k3k4/  23434/  23k34/   2k34/   2k34/   234/    34');
    stamp(2,24,' 23/3334/  334/ 2  4');stamp(24,21,'   334/  3334/  3 4/   4')
},12);
beast('blood_sacrifice','eTyni',()=>{
    // Chains can be read against the creature even if its altar is hidden.
    trousers('narrow');shambling(true);face(8,4);
    stamp(9,5,'   rniir/ rriyyir/  iiirr/   innr/   nii');
    for(let side of [-1,1]){
        link('4',2,15+side*3,12,15+side*7,14,15+side*10,10);
        for(let i=0;i<5;i++)stamp(15+side*(9+i),10-i*2,'bM/MS');
    }
    for(let i=0;i<5;i++)stamp(10+2*i,17,'bM/MS')
},10);
for(let [id,ramp,hub] of [['breather','eTyni',false],['breather_hub','ePTyi',true]]){
    beast(id,ramp,()=>{
        if(hub)for(let x of [7,11,19,24])node(x,21,5,6);
        node(15,hub?16:20,hub?10:7,hub?12:8);
        for(let [x,y] of [[11,17],[18,15],[12,22],[20,21]]){link('4',1,x-1,y-3,x+1,y,x,y+3);link('2',1,x-1,y-2,x-2,y,x-1,y+3)}
        if(hub){node(10,10,5,5);node(18,8,4,4);stamp(11,9,' y  y   e/  yyy  T/   y  y/   yyy/    y');}
    },hub?13:8);
}
// The unrevealed dog uses the existing living mongrel exactly.
shared('mon_dog_thing','wild_dog');
beast('headless_dog_thing','bSMvZ',()=>{
    uprightDog('flop','up','normal','plain');
    for(let y=5;y<16;y++)for(let x=0;x<12;x++)grid[y][x]=null;
    for(let [x,y,u,v] of [[3,6,6,3],[2,14,4,10],[6,16,2,21],[13,9,10,3],[9,7,6,4],[8,18,5,21]]){
        link('5',2,11,14,x,y,u,v);link('3',1,11,14,x,y,u,v)
    }
    stamp(8,12,' rynnn/ nrni/ nni')
});
create('flesh_angel','eHyni',()=>{
    trousers('narrow');shambling();
    for(let side of [-1,1]){
        for(let i=0;i<11;i++){
            let x=15+side*(4+i),y=10-Math.floor(i*.8);
            box(x,y,1,11-i%3,'4');box(x,y,1,8-i%3,'3');
            if(i%3===0)box(x,y,1,9,'2');put(x,y,'1')
        }
        link('3',2,15+side*4,13,15+side*6,18,15+side*8,20)
    }
    stamp(11,1,'   2222/  223334/  23w234/  3wkw34/  34w334/  4k34k4/  333334/   3kk4/   434');
    stamp(13,10,'wbbibWW/ GwibW/  Gibb/  bbb/  3334/  344')
});
actor('gozu','GHSUv',()=>{
    trousers('stride');shambling(true);hands();
    stamp(4,1,'w             w/Wb           bW/ GWbb     bbWG/  bGWWWWWWGWb/  1wwwwGGWbMM/  GwwWwGWbbM/   GkWGbkMM/   GWGWbbMM/    eyyWbM/    nyniMM/     yyy/     bWW');
    stamp(14,11,'  WGW/  GW/   W/  c')
});
actor('homunculus','weHRU',()=>{
    trousers('stride');shambling();
    stamp(9,1,'     wee/   weeeHH/  weeeHHHR/  eehHHHHR/  kkHkkHH/  riHriHH/  eHHrHR/  HHrrH/   RRR');
    link('3',3,12,10,7,14,6,20);link('2',2,12,10,7,14,6,20);
    link('3',3,21,11,22,16,17,20);link('2',2,21,11,22,16,17,20);
    stamp(13,11,' eeReeHH/ HHJHHHR/   HRHH/  RHHRR/  RHHRR/  HRHRR');stamp(9,18,'  ZZZZZZZZZZZ/  vvvvvvvvvvv/ vvvv    vvv');
});
beast('human_snail','GHEUB',()=>{
    ellipse(15,24,13,4,'4');ellipse(14,23,12,3,'2');node(19,15,10,10);
    for(let i=0;i<55;i++){
        const d=8-i*.14,a=i*.2;
        put(19+d*Math.sin(a),15+d*Math.cos(a),'5');put(19+d*Math.sin(a),14+d*Math.cos(a),'2')
    }
    stamp(2,12,'   eeeHH/  eeHHHHH/  eHHHHJJ/ eekHkkHJ/ eHHHRHHJ/ eHJHJJHH/  ekkkJJ/  eHHJHJ/   HHHH');
    for(let x of [4,8]){link('y',1,x,15,x-1,9);ellipse(x-1,9,2,2,'e');put(x-2,9,'k')}
},13);
create('shadow','SMvZk',()=>{
    ellipse(16,23,12,3,'5');ellipse(12,20,8,3,'4');ellipse(20,19,7,3,'5');ellipse(16,17,6,4,'4');
    for(let [x,y] of [[3,19],[8,13],[17,14],[22,11]])link('4',1,16,20,x,y,x+4,y-2);
    stamp(10,17,'  M  M/   vv/ vv');
});
beast('thing','SMvZk',()=>{
    for(let [x,y,u,v] of [[1,13,7,9],[7,6,5,3],[18,7,24,1],[25,13,29,10],[26,26,30,23],[9,26,3,23]]){
        link('4',2,15,19,x,y,u,v);link('3',1,15,19,x,y,u,v)
    }
    node(15,18,10,8);node(10,18,6,6);node(18,12,5,5);node(22,20,5,6);
    stamp(8,15,'   44  1/  4wwkw4/ kk4kkkk/   wkww/     4');
},11);
function orbit(start,radius,c,step=0.15){
    let prev=null;
    for(let i=0;i<18;i++){
        const a=start+i*step,u=Math.round(16+radius*Math.cos(a)),v=Math.round(16+radius*.7*Math.sin(a));
        if(prev)link(c,1,...prev,u,v);prev=[u,v]
    }
}
create('vortex','wcWbM',()=>{
    for(let [a,r,c] of [[0,13,'2'],[3.14,12,'3'],[1,9,'4'],[4.1,9,'2'],[2,6,'3'],[5,6,'1']])orbit(a,r,c);
    node(15,16,4,4)
});
for(let [id,ramp,kind] of [
    [['shade_boss','shade_boss_clone'],'SMvZk','shade'],['suspended_shade','bSMvZ','coat'],
    ['suspended_merc','gYAJB','gear'],['task_force_shade','wgAJB','harness']
]){
    const suit=kind!=='coat',pale=kind==='shade'||kind==='coat',hang=kind!=='harness';
    create(id,ramp,()=>{
        if(hang){
            for(let x of [12,18]){link('4',3,x,19,x+1,23,x,26);link('3',1,x,19,x+1,23,x,26)}
        }else trousers('stride');
        shambling(!suit);
        for(let [x,d] of [[11,-1],[21,1]]){link('3',2,x,11,x+d*3,14,x+d*4,18);link('2',1,x,11,x+d*3,14,x+d*4,18)}
        node(14,7,6,6);
        if(suit){
            stamp(8,5,'  444444/ 4kkkttks/ 4tssstsv/  4kkksss/   45444/   45445');
            shell(13,11,9,7);stamp(14,13,' bbb b/ kk kk');box(12,18,10,2,'v');
            if(!pale){box(21,8,3,10,'M');box(21,9,2,5,'S');box(14,15,7,1,'t')}
        }
        if(pale){
            for(let [x,y] of [[6,5],[19,2],[4,14],[17,11],[24,12]])vapor(x,y,'ash');
            box(9,6,6,1,'k');box(10,6,2,1,'I');
            for(let [x,y] of [[7,13],[18,8],[20,19],[10,23]])box(x,y,5,1,'M')
        }
        if(kind==='gear')for(let [x,y] of [[3,9],[24,4],[25,24],[5,16],[27,17],[12,26]])stamp(x,y,' Y/JA/ J');
        if(kind==='harness'){harness(false);rifle();box(19,10,3,1,'b')}
    },{standing:!hang})
}
create('suspended_merc_summon','wgAJB',()=>{
    for(let [a,r] of [[0,12],[3.3,13],[5,7],[1.8,8]]){
        orbit(a,r,'5',.09);
        for(let j=0;j<3;j++){
            const u=Math.round(15+r*Math.cos(a+j*.8)),v=Math.round(15+r*.7*Math.sin(a+j*.8));
            stamp(u,v,j%2?'bW/S':' 2/23/4')
        }
    }
});
create('anomaly_boss','wlmpq',()=>{
    node(16,15,9,9);ellipse(16,15,7,7,'2');ellipse(15,14,5,5,'u');ellipse(14,13,3,3,'w');
    orbit(4.5,12,'u');orbit(1.4,12,'l');
    for(let [x,y] of [[12,3],[27,9],[20,26],[4,14]])stamp(x,y,' w/ l')
});
create('anomaly_boss_clone','bSMvZ',()=>{
    node(16,16,9,9);ellipse(16,16,7,7,'5');
    for(let [x,y] of [[7,7],[15,4],[25,7],[27,15],[23,23],[12,26],[6,22],[4,15]])stamp(x-1,y-1,' 12/ 23/344');
    orbit(.6,10,'4');orbit(3.6,10,'3')
});


// Specialized undead extend the same anchoring, fist heights, and face as
// street variants. Acid is yellow-green. Blue-white is reserved for charge.
dead('swat_boss','WSsvZ',()=>{
    trousers('stride');shambling();face(9,4);harness();helmet('leather');
    stamp(7,6,'  kkkkkkkk/ atuuttkss/ kvsvvsvvk/  mppqh');
    hands(true);stamp(15,10,'  1223344/  3334444/  kkkkkkk/  WbWbWbk/  kkkkkkk');
    stamp(3,9,'   bbb/   b M/   b M/  SSMM/ bWbSSM/ bSMvbM/ btsttM/ bSMvvM/ SSMvvv/   vv');
    for(let x of [12,15,18])stamp(x,17,'bS/Ss/ss/bM')
});
for(const [id,ramp,kind] of [
    ['spawn_raptor','weHyn','plain'],['spawn_raptor_shady','SMvZk','dark'],
    ['spawn_raptor_unstable','gyjni','bomb'],['spawn_raptor_electric','cutsh','charge']
]){
    create(id,ramp,()=>{
        for(let side of [-1,1]){
            for(let i=0;i<13;i++){
                const x=16+side*i,y=14-Math.round(i*.75),h=7-i%4;
                box(x,y,1,h,'4');box(x,y,1,h-2,'3');put(x,y,'2');
                if(i%4===0)box(x,y,1,h+2,'1')
            }
        }
        stamp(10,15,'    1223344/   122223344/   123223334/  1223344434/  2233444445/ 23334 44445/ 23344  4445/ 234 4    45/ 34  4     5/ 3/ 3');
        node(16,14,4,4);
        if(kind==='bomb'){node(16,17,6,5);stamp(14,15,' 2r/ 2r3/ 33r/  r')}
        stamp(4,11,'       11223/    11222334/ 11223334444/12334445555/  4444  55');
        if(kind==='dark'){vapor(16,4,'dark');box(11,13,2,1,'S')}
        if(kind==='charge'){stamp(16,11,'   c/  cu/ cu/ uuc/  u/ c');stamp(24,13,'  u/ uc/  c/ u')}
    })
}
create('stormbringer_electric_ball','cutsh',()=>{
    node(16,16,9,9);node(12,12,5,4);node(20,17,6,5);
    for(let a of [0,3.14])orbit(a,12,'u');
    link('u',2,19,6,12,15,17,15,11,24);link('w',1,19,6,12,15,17,15,11,24);
    stamp(5,9,'u/ u   c/  utc');stamp(20,17,' c  c/  uuc/    cc/     u')
});
function drip(x,y){
    stamp(x,y,'lm/ ml/  m/  p/  m')
}
dead('acid_mortar','GlLqi',()=>{
    trousers('stride');shambling();grab(true);
    node(16,8,7,7);link('4',6,6,5,14,7);link('2',3,6,5,14,7);
    ellipse(7,7,5,6,'W');ellipse(7,7,4,5,'U');ellipse(7,7,3,4,'q');ellipse(6,7,3,3,'m');
    stamp(4,4,' lml/ lmml/ mmml/ mmpq/  pq');
    stamp(14,2,'  i  l/  ni l/   ni /  ni/    i');
    drip(5,11);drip(14,14)
});
dead('acid_spawner','Glpqh',()=>{
    trousers('narrow');shambling();grab(true);face(5,7);
    node(18,10,10,9);ellipse(17,9,8,7,'m');
    for(let [x,y] of [[11,6],[16,4],[20,6],[14,11],[19,11],[23,10]])stamp(x,y,' ll/lmp/mpp/ p');
    stamp(12,13,'mmpppppp/ pqqpqhh/  mqqpq/   pqq/    l/   mp');
    drip(19,16)
});
function heavyFrame(){
    trousers('stride');
    for(let [x,d] of [[12,-1],[19,1]]){
        link('5',4,x,17,x+3*d,22,x+5*d,26);link('4',3,x,17,x+3*d,22,x+5*d,26)
    }
    node(17,12,11,10);
    for(let side of [-1,1]){
        const x=15+side*7,d=side*3;
        link('4',5,x,11,x+d,16,x+d-1,21);link('3',3,x,11,x+d,16,x+d-1,21);
        stamp(x+d-2,19,' 122234/1223334/2334445/ 34 45/ 4  5')
    }
    node(19,9,7,6);node(16,13,6,5);
    stamp(9,15,'  3444455544/   233334445/   344445555/    55555555');
}
dead('ichor_brute','GfLqB',()=>{
    heavyFrame();face(6,5);
    for(let [x,y] of [[13,3],[19,4],[23,8],[8,12],[16,12],[19,15],[23,18]]){
        stamp(x,y,' llmp/ lmnmp/  nii/  mm');
        if(y%3===0)drip(x,y+2)
    }
});
beast('zombie_ichor_beast','GlLqB',()=>{
    uprightDog('stub','low','heavy','plain');node(17,14,8,6);
    stamp(2,11,'    krxk/  mmmph/ mmmpphh/kkkppqh/  WkWkW/  W   W/  l');
    for(let x of [12,17,20]){stamp(x,11,' llm/ lrmm/  nn');drip(x,15)}
});
beast('zombie_ichor_stalker','Glpqh',()=>{
    link('4',3,14,16,6,22,11,25,6,27);link('3',2,14,16,6,22,11,25,6,27);
    link('4',3,17,15,23,21,27,17,26,25);link('3',2,17,15,23,21,27,17,26,25);
    node(16,12,6,6);face(6,5);
    stamp(5,10,'  kkxxk/  mmppq/  WWWkk/   kkk/   WWW');
    link('3',2,13,12,8,18,4,16,2,21);link('2',2,21,12,27,9,25,14);
    for(let [x,y] of [[2,21],[25,13]])stamp(x,y,'W W/ WW/ W');
    drip(8,11);drip(19,12);drip(13,19)
},13);
dead('nemesis','butsh',()=>{
    heavyFrame();node(22,9,7,7);node(16,8,6,7);face(5,5);
    stamp(5,7,'  llmpmp/  kkkkkk/  kkkmkk/  lmpqh/   mpph/   mhh');
    stamp(15,8,'  ssIIt/ ttIIss/ tssvVs/  vsVvs');
    for(let x of [14,18,22])stamp(x,17,'v  /sV /vv');
},{l:'c',m:'b',p:'S',h:'M'});
for(let [id,ramp,large] of [['zomballoon','eTyni',false],['zomblimp','GYrni',true]]){
    create(id,ramp,()=>{
        for(let x of [11,19]){link('4',2,x,17,x+1,24,x-2,26);box(x-3,26,3,1,'5')}
        node(16,13,large?14:10,large?9:11);
        if(large){ellipse(16,14,13,6,'3');stamp(12,9,'3  i    y/ 3 i   yy/ 3i   y/  3  y/ i  y/  iy/  n  y');}
        face(large?3:6,10);
        for(let [x,y] of [[16,7],[12,6],[19,12],[21,14]])stamp(x,y,' 2r/  ni/   i');
        link('4',2,20,13,24,19,27,18);link('2',1,20,13,24,19,27,18)
    })
}
beast('devourer','eHyin',()=>{
    for(let x of [5,11,17,22]){link('4',3,x,22,x-2,26,x+1,27);stamp(x,27,'3333/  44')}
    node(16,16,13,11);node(13,11,10,9);
    for(let [x,y] of [[5,7],[11,2],[19,6],[15,13],[9,18],[20,17]]){
        stamp(x,y,' 12233/12k3kk/233444/ 4kk44/ 4344');
    }
    for(let x of [4,18,26])link('3',2,x,19,x+3,22,x+2,26);
    openMouth(6,12)
},14);
beast('zombie_crushed_giant','GyriB',()=>{
    for(let [x,y] of [[4,12],[20,9],[7,18],[23,15],[16,5]]){link('4',3,14,24,x,y);link('2',2,14,24,x,y);stamp(x-2,y-2,'2 2 2/22222/ 222/  2')}
    node(15,23,12,5);node(14,18,8,6);node(14,11,5,6);
    link('W',3,14,16,18,9,17,3);link('G',1,14,16,18,9,17,1);
    for(let x of [7,13,19])stamp(x,19,'  W/  GW/ 34G/  44')
},13);
beast('zombie_gasbag_immobile','eTVin',()=>{
    node(17,19,12,8);node(21,14,7,7);node(12,16,8,8);face(3,17);
    for(let [x,y] of [[10,11],[16,13],[22,10],[24,20],[13,21],[18,18]])stamp(x,y,' GG/GYJ/ iJ');
    link('4',2,14,22,8,26,15,27)
},13);
for(let impaler of [false,true]){
    beast(impaler?'zombie_gasbag_impaler':'zombie_gasbag_crawler',impaler?'wYAJB':'eTyni',()=>{
        for(let [x,d] of [[10,-5],[13,-2],[20,3],[22,6]]){
            leg(x,16,x+d,11,x+1+d,24,'4',2);leg(x,17,x+d,20,x+1+d,28,'4',2);
            link('W',1,x,16,x+d,11,x+1+d,24)
        }
        node(17,15,8,7);node(12,16,5,4);
        for(let x of [14,17,20])box(x,11,1,9,'4');
        if(impaler){ellipse(12,16,4,4,'5');link('3',3,11,16,7,12,3,11,3,4);link('2',1,11,16,7,12,3,11,3,4);box(3,4,3,2,'v');box(4,6,2,1,'W')}
        else stamp(7,14,' 22rr/ 3k3k/  4ii/  WWW')
    },13);
}
beast('zombie_living_wall','GYrni',()=>{
    for(let y of [9,16,23])for(let x of [8,16,24])node(x,y,6,5);
    for(let y of [7,12,17,22,26])link('4',1,4,y,11,y+1,22,y-1,27,y);
    for(let x of [6,12,18,24])link('4',1,x,6,x+1,13,x,20,x-2,26);
    link('2',1,6,7,13,12,11,19,16,23)
},14);
dead('vivisector','wcWbM',()=>{
    for(let [x,d] of [[11,-1],[20,1]]){
        link('4',2,x,18,x+d*3,21,x,26,x+d*3,28);link('2',1,x,18,x+d*3,21,x,26,x+d*3,28);
        stamp(x+d*3-1,26,'  W/ WW/W W')
    }
    shambling();face(9,3);stamp(7,3,'    uuuuIIII/   uuuIIIII/  ttIIsIIs');box(9,8,5,2,'t');
    link('4',3,19,10,22,15,19,18);link('2',1,19,10,22,15,19,18);
    node(18,20,5,5);ellipse(18,20,2,2,'M');for(let i=0;i<12;i++){const a=i*Math.PI/6;put(18+6*Math.cos(a),20+6*Math.sin(a),'w')}
    link('W',2,12,12,4,18);link('W',1,5,18,1,21);link('t',1,11,14,6,18);put(1,22,'r')
});
dead('conjoiner','eHyni',()=>{
    trousers('narrow');shambling(true);face(9,3);longHands();
    stamp(9,7,'  kkkW/  rWWb/  WRW/  bbb');
    for(let y of [11,14,17,20]){link('W',1,14,y,18,y+2);link('H',1,14,y+2,18,y)}
    link('c',1,4,23,6,17,11,15,14,13,17,21);stamp(14,23,' WW/ W/ W')
});
dead('mancroc','GlLqh',()=>{
    trousers('stride');shambling();grab(true);face(7,5);
    stamp(1,8,'       kxkkk/  22  22mmpp/ 12222mmmmmp/122223334445/234444444455/  w w w w w/  112222223/   33334445');
    box(12,18,12,3,'s');box(12,18,11,1,'t');box(15,19,2,2,'W')
});
dead('squidman','ePTVi',()=>{
    trousers('stride');shambling();node(12,6,6,5);stamp(8,5,'  2k22k/  33444/  4444');
    for(let i=0;i<4;i++)link(i%2?'2':'3',1,9+2*i,8,6+i*3,13,7+i*3,16,5+i*3,18);
    for(let x of [19,22,25])link('3',1,18,11,x,14,x+2,18,x,21);
    box(12,18,10,2,'t')
});
for(let giant of [false,true]){
    dead(giant?'seaweed_brute':'seaweed',giant?'mfphq':'bItsh',()=>{
        if(giant)heavyFrame();else{trousers('narrow');shambling(true);grab(true)}
        face(7,4);
        if(giant)vapor(20,2,'acid');
        for(let j=0;j<11;j++){
            let x=10+j,y=4+(j*7)%10;
            link(j%2?'3':'4',2,x,y,x+3,y+5,x-1,y+9,x,y+11);link('2',1,x,y,x+2,y+3);
            if(j%3===0)stamp(x+1,y+4,'  G/ G/G')
        }
        stamp(8,7,'  kxk/ mpq/  ph')
    })
}


// Testing monsters deliberately retain the X marker used by all five
// definitions. These are targets, not animals or generic fallback sprites.
create(['debug_mon','debug_mon_threat','debug_mon_agile','debug_mon_armored','debug_mon_mixed'],'wcWSM',()=>{
    link('4',3,7,7,22,23);link('4',3,22,7,7,23);
    link('1',2,7,7,22,23);link('1',2,22,7,7,23);
});
beast('dragon_dummy','gxrni',()=>{
    for(let side of [-1,1]){
        for(let j=0;j<=10;j++){
            const x=16+side*(j+3),y=11-Math.round(j*.8),h=8+Math.round(j*.6)-j%4;
            box(x,y,1,h,'4');box(x,y+1,1,h-2,'3');if(j%4===0)box(x,y,1,h,'2');put(x,y,'1')
        }
    }
    node(17,18,9,9);
    link('3',3,22,20,27,24,29,22);link('2',1,25,22,27,23,29,21);
    link('4',3,13,13,10,19,7,25);link('2',1,13,14,10,19,7,25);
    for(let x of [10,20])stamp(x,21,' 22333/ 23334/ 33444/ 34555/ 34444/333444/2W2W2W/444444');
    stamp(2,7,'        1222/     12223334/    122333334/  122kwk23334/ 123ggk33444/12233333344/2334444455/444455555/ ggWWWWg/  ggggg/ 333444');
    link('H',2,12,9,16,6,16,3,12,1);link('G',1,12,9,16,6,16,3,12,1);
    link('W',1,8,10,5,7,6,3,9,2);
    for(let [x,y] of [[16,14],[20,15],[14,20],[18,19]])stamp(x,y,'22/ 3')
},13);
actor('hallu_mom','ePTVi',()=>{
    trousers('narrow');shambling(true);
    stamp(9,1,'    HHHR/  GHHHUUB/ GHHHUUBBB/ HHeeHHHUB/ HekHHJHB/ eeHHHHJB/ HHJHHHJB/  eHHJBB/  eHJUUB/    JUB');
    link('3',3,12,11,9,15,6,18);link('2',2,12,11,9,15,6,18);stamp(4,17,' HH/HHJ/JJJ');
    link('3',2,20,13,17,17,11,19);stamp(9,18,'eH/HHJ');
    stamp(13,10,'  eHHP/  WGH/   H/   P/   G/   V/   G')
});
beast('hallu_multicooker','gxrni',()=>{
    for(let [x,d] of [[10,-1],[19,1]]){
        link('4',2,x,22,x+d*4,27);box(x+d*4-1,27,4,2,'5');
        link('5',2,x,16,x+d*7,17,x+d*8,13);box(x+d*8-1,11,4,3,'S')
    }
    shell(7,12,17,12);box(6,11,19,3,'M');box(8,11,14,1,'S');box(10,8,10,3,'M');box(11,8,7,1,'W');
    stamp(10,15,'kkkkkkkkkk/krxgkkgxrk/kkkxkkxkkk/kkkkkkkkkk/ kkWWWWkk/  kkkkkk');
    for(let x of [12,18])link('b',1,x,7,x+2,5,x,3)
},10);
actor('hallu_hatman','SMvZk',()=>{
    trousers('narrow');shambling(true);longHands();
    stamp(8,1,'     333333/    33444444/    34444444/    44444445/  333333444455/444444444455555/    44445555/    45x55x55/    45555555/     445555');
    for(let x of [13,18])link('4',3,x,15,x+1,26);
});
create('hologram','cutsh',()=>{
    trousers('narrow');shambling();node(14,6,5,5);
    for(let [x,d] of [[11,-1],[21,1]])link('3',2,x,11,x+2*d,15,x+d,20);
    for(let y=4;y<27;y+=3)for(let x=0;x<32;x++)if(grid[y][x])put(x,y,'1');
    for(let y=0;y<32;y++)for(let x=0;x<32;x++)if(grid[y][x])grid[y][x]+='bf';
    box(11,29,12,1,'t')
});
// The default-blacklisted encounter keys receive generic infected dancers
// and a masked woodland attacker, with no portrait or character likeness.
for(let lead of [false,true])dead(lead?'jackson':'dancer',lead?'btIvZ':'ePTVi',()=>{
    trousers('stride');shambling();face(9,3);
    link('3',3,12,11,8,12,4,8);link('2',1,12,11,8,12,4,8);
    link('3',3,19,11,24,12,26,8);link('2',1,19,11,24,12,26,8);
    for(let x of [2,25])stamp(x,5,' m m/lmmp/ mpp/  hp');
    if(lead){stamp(14,11,'W  h  W/ h W h/  W Wh/   hW/    h');box(13,18,8,1,'H')}
});
actor('shia','fLqBX',()=>{
    trousers('stride');shambling();feralFace();harness();hands();
    stamp(7,1,'      112233/    122333444/   12333445555/  123345555555/ 2334455555555/ 23444rkkk5555/ 34455kkkk555/ 345555455554/  4554445555/    4444555');
    link('U',2,6,12,8,18);link('S',1,6,12,3,5);link('W',1,5,12,2,5);box(4,12,5,1,'B')
});


// Explicit corpse rows include normal, default-normal and the special
// handlers that call normal death. Shapes are shared when indistinguishable
// once prone. These sprites depict neither a weapon drop nor a loot state.
for(const [names,ref] of [
    ['feral_blackops_boss_commander feral_blackops_boss_bioop feral_blackops_boss_technician feral_blackops_boss_sniper feral_swat_boss_commander feral_swat_boss_shieldman feral_swat_boss_grenadier feral_swat_boss_cloaker feral_bodyguard','feral_labsecurity_9mm'],
    ['zombie_swat_boss','zombie_cop'],
    ['zombie_grenadier zombie_grenadier_elite','zombie_soldier'],
    ['zombie_flamer','zombie_hazmat'],
    ['skeleton_master skeleton_necro','skeleton'],
    ['mutant_elfa_protector','bear'],
    ['dog_bull_pup','dog_pup'],
    ['wasp_larva','ant_larva'],
    ['skittering_plague plague_nymph','giant_cockroach'],
    ['shia','feral_soldier']
]){
    shared(names.split(' ').map(n=>'corpse_mon_'+n).join(' '),'wildlife_corpse_mon_'+ref);
}
function remains(names,ramp,paint){
    create(names.split(' ').map(n=>'corpse_mon_'+n),ramp,paint,{foot:12,footY:25})
}
for(let [names,ramp,kind] of [
    ['feral_pa_boss feral_pa_boss_melee feral_pa_boss_shotgun feral_pa_boss_grenade feral_pa_boss_blaster','WbSMv','power'],
    ['feral_fpf_boss','GSMvZ','red'],
    ['feral_corpo','bSMvZ','suit'],
    ['marloss_zealot_f marloss_zealot_m','ePTVi','zeal'],
    ['mutant_alpha mutant_medical','wgAJB','sun'],
    ['mutant_elfa','Glmpq','elf'],
    ['homunculus','weHRU','human'],
    ['blood_sacrifice','eyrni','chain'],
    ['flesh_angel','eyrni','angel'],
    ['gozu','GHSUv','bull'],
    ['zombie_dancer','ePTVi','dead'],
    ['zombie_vivisector','wcWbM','doc'],['zombie_conjoiner','eHyni','hands'],
    ['zombie_seaweed','bItsh','weed'],['zombie_squidman','ePTVi','squid'],
    ['zombie_mancroc','GlLqh','croc'],
    ['zombie_miner zombie_miner_evolved_moleman zombie_miner_evolved_shady','GSsMv','coal'],
    ['zombie_acid_mortar zombie_acid_spawner','GlLqi','sac'],['zombie_ichor_stalker','Gflqh','sac'],
    ['amigara_horror','wcWSM','tall']
]){
    remains(names,ramp,()=>{
        link('4',2,16,20,25,23,28,21);
        link('5',2,18,19,24,15,27,17);
        link('3',2,19,19,24,16,27,18);
        stamp(7,16,'       122233/     122333334/   112333333344/  1223333444455/  334444444455/  33444455555/  4444555/   455');
        stamp(4,18,'   1122/  122334/ 1233344/ 3344444/ 344455/  445');
        link('3',2,13,19,16,22,11,24);box(9,24,3,1,'4');
        if(['zeal','human','sun','suit'].includes(kind))stamp(4,19,' HHHUU/ HBHUUB/  EJUUB/  EJJU/   JJ');
        if(kind==='suit'){box(14,18,4,2,'W');box(16,19,2,1,'r')}
        if(['dead','weed','croc','coal','doc','sac','hands'].includes(kind))stamp(5,18,'  lmml/ lmpqh/ mpphh/ ppkhh/  phh');
        if(kind==='coal')stamp(4,15,'   ggg/  ggaaa/ ggaajj/aaaaajjj/  YJ');
        if(kind==='elf')stamp(5,15,'   GgG/ eYgYYG/ rrrYYY/ mmmlYY/  mpqq/  mppp');
        if(kind==='power'||kind==='red'){
            shell(9,15,11,7);shell(5,17,6,6);shell(19,18,6,6);
            box(6,20,4,1,'Z');box(13,17,5,1,kind==='power'?'s':'r')
        }
        if(kind==='angel'){stamp(14,12,' 222222222/ 233333334444/ 33444444444/ 444 44 445/ 45 4  5')}
        if(kind==='chain')for(let i=0;i<6;i++)stamp(9+i*2,20,'SM/Mb');
        if(kind==='bull')stamp(3,16,' W  GG W/  WWWWW/  GWWbM/  GbbMM/  yyyM');
        if(kind==='croc')stamp(1,20,'  lmmlmm/ mmpqppp/ ppppphh/ w w w');
        if(kind==='doc'){stamp(12,16,'  WbS/  buSb/  bbbb');ellipse(12,23,3,2,'S');box(11,22,3,1,'b')}
        if(kind==='sac'){node(11,17,5,4);stamp(7,16,' lmml/llmpq/ lmp/  pq')}
        if(kind==='hands'){for(let x of [8,12,16])link('W',1,x,17,x+3,20)}
        if(kind==='weed'||kind==='squid')for(let y of [19,21,23])link('3',1,13,y,8,y-1,4,y,2,y-2);
        if(kind==='tall'){link('2',1,11,19,16,15,10,13,7,14);link('4',1,19,21,25,24,29,21)}
    })
}
for(let [names,ramp,kind] of [
    ['fleshy_shambler','eyniZ','skin'],['flesh_golem jabberwock devourer','eHyni','mass'],
    ['zombie_living_wall','GYrni','veins'],['zombie_ichor_brute','GfLqB','acid'],
    ['zombie_nemesis','butsh','blue'],['zombie_seaweed_brute','mfphq','weed']
]){
    remains(names,ramp,()=>{
        node(16,20,11,5);node(20,17,7,5);node(10,18,6,5);
        if(kind==='veins'){
            for(let x of [9,14,19,24])link('4',1,x,15,x-1,19,x,22);
            link('4',1,6,18,18,19,24,17);return
        }
        for(let x of [9,18])link('4',2,x,20,x+4,23,x+10,21);
        if(kind==='skin'||kind==='mass'){stamp(6,16,'  iiyi/  inn/  i');node(18,14,4,3);if(kind==='mass')node(13,12,5,4)}
        if(kind==='acid'){stamp(9,14,'  mm lm/ mmpqlmp/  p qq');stamp(18,17,' lmm/ mpq')}
        if(kind==='blue'){stamp(5,16,'  bWWb/ WbSSS/ bSMvv/  Mvv');box(18,21,8,2,'s')}
        if(kind==='weed')for(let x of [9,13,17,21])link('2',1,x,16,x+4,19,x,21)
    })
}
for(let [names,ramp,kind] of [
    ['coyote_mutant_shark coyote_mutant_venom','GHURX','coyote'],['zombie_ichor_beast','GlLqB','dog'],
    ['deer_mutant_spider deer_mutant_spider_fawn','GYAUB','legs'],['dermatik_incubator_deer','GNAUB','doe'],
    ['fungal_cow','wcWbM','mold'],['horse_foal','GNAJX','pony']
]){
    remains(names,ramp,()=>{
        const small=kind==='coyote'||kind==='pony';
        node(16,20,small?8:10,small?4:5);
        stamp(3,17,'    22   2/   1223334/  12233344/ 123344444/1223444555/1444455/ 455');
        link('4',2,12,21,9,23,14,24);link('3',2,18,21,23,24,18,24);
        if(kind==='legs')for(let x=12;x<25;x+=4)link('4',1,x,19,x-3,15,x-1,13);
        if(kind==='coyote'||kind==='dog'){link('4',1,23,20,27,20,29,18);box(3,22,3,1,'W');}
        if(kind==='doe')stamp(12,16,' r   r/ arr ar/ rr  r');
        if(kind==='pony')stamp(5,16,'  5 5/  255555/  1234555/ 12334555');
        if(kind==='mold'){bloom(11,11);stamp(4,16,'  W W/   W/  yyy')}
    })
}
for(let [names,ramp,kind] of [
    ['dark_wyrm','butsv','worm'],['halfworm','eyHni','worm'],
    ['centipede_mega','bSMvZ','segments'],['firefly','gYABX','light'],
    ['plague_vector','GHRoi','roach'],['mutant_crawler','bSMvZ','tail'],
    ['wasp_pupa','GWRUB','case'],['human_snail','GHEUB','snail'],
    ['spawn_raptor','weHyn','wing'],['spawn_raptor_shady','SMvZk','wing'],
    ['spawn_raptor_electric','cutsh','wing']
]){
    remains(names,ramp,()=>{
        if(kind==='worm'||kind==='segments'){
            for(let i=0;i<6;i++){
                const x=7+i*3,y=21+Math.round(2*Math.cos(i));
                node(x,y,4,3);box(x,y-1,1,3,'4');
                if(kind==='segments')link('4',1,x,y-2,x-1,y-5,x+1,y-6)
            }
            return
        }
        if(kind==='wing'){stamp(5,17,'  1   12 2/  11  12233/ 12221123333223/  23333444444443/  3444444555555/ 4444   45555/ 45        455');return}
        node(16,20,8,4);
        if(kind==='snail'){node(18,17,7,6);box(10,22,13,2,'H');box(7,21,6,2,'e');return}
        if(kind==='case'){for(let x of [10,13,16,19])box(x,18,1,5,'4');return}
        for(let x of [11,15,19])link('4',1,x,21,x-2,17,x,15);
        if(kind==='light')link('b',1,16,21,25,19);
        if(kind==='roach'){box(15,18,4,1,'n');node(9,21,4,3)}
        if(kind==='tail')for(let [x,y] of [[21,18],[23,17],[26,19],[25,22]])node(x,y,2,2);
    })
}
for(let [names,ramp,kind] of [
    ['leech_blossom leech_stalk','cutsh','fern'],['leech_radio','cutsh','tree'],
    ['leech_pod_cluster','wcuts','eggs'],['leech_root_drone leech_root_runner','cutsh','root'],
    ['biollante_sprig biollante_sprout biollante','lfpqh','bud'],
    ['fungal_fighter','GlLqh','wood'],['triffid_radiant_boss','wgAJB','petal']
]){
    remains(names,ramp,()=>{
        link('4',3,7,21,17,19,25,21);link('2',1,7,21,17,19,25,21);
        for(let x of [9,15,20])link('3',1,x,20,x+3,23,x+6,22);
        if(kind==='fern'){fern(19,20,-1,1,10);fern(15,21,1,1,9)}
        if(kind==='tree'){link('3',1,11,21,6,17,3,18);link('2',1,19,21,25,18,27,16)}
        if(kind==='eggs'){node(10,21,5,3);node(15,19,5,3);node(19,21,5,3)}
        if(kind==='root'){node(11,20,6,3);box(12,18,5,1,'s')}
        if(kind==='bud'){leaf(15,22,1);ellipse(10,20,6,4,'V');ellipse(9,19,4,2,'T')}
        if(kind==='wood'){for(let x of [10,16,20])link('2',2,x,20,x+5,16);}
        if(kind==='petal'){for(let x of [9,13,17])node(x,19,4,3);ellipse(12,18,3,2,'J')}
    })
}

writeFileSync(root+'tiles/entries.json',JSON.stringify(entries,null,2)+'\n');
const cols=10,rows=Math.ceil(sprites.size/cols);
grid=board(cols*36+4,rows*36+4);
for(let y=0;y<grid.length;y++)grid[y].fill(ink);
let s=0;
for(const spr of sprites.values()){
    let x=4+(s%cols)*36,y=4+Math.floor(s/cols)*36;
    for(let v=0;v<32;v++)for(let u=0;u<32;u++){
        let c=spr[v][u];
        const sky='28424b';
        if(c&&c.length===8){
            const a=parseInt(c.slice(6),16)/255;
            c=[0,2,4].map(i=>Math.round(parseInt(c.slice(i,i+2),16)*a+parseInt(sky.slice(i,i+2),16)*(1-a)).toString(16).padStart(2,'0')).join('');
        }
        grid[y+v][x+u]=c||sky;
    }
    s++;
}
save('sample.png',grid,3);
console.log(sprites.size+' images for '+entries.flatMap(v=>v.id).length+' IDs');
