// Cataclysm: Fault Lines. Dusk wildlife and street encounters.
// Run with Node 22.2 or newer. The only external sprite reference is dusk_shadow.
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
function create(id,colors,paint,{standing=false,foot=0,swap={}}={}){
    grid=board(32,32);
    map={...Object.fromEntries(Object.keys(pal).map(k=>[k,k])),...role(colors),...swap};
    paint();
    outline();
    if(foot)shadow(foot);
    const ids=[id].flat().map(n=>n.startsWith('corpse_mon_')?n:'mon_'+n);
    const name='wildlife_'+ids[0].replace(/^mon_/,'');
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
// Huge enemies face left like the stock shamblers. A raised spine and a low
// knuckle line keep the brutes and bone juggernauts distinct at one tile.
function huge(id,ramp,kind){
 const titan=['hulk','titan','power','fungal','kevlar2','acid'].includes(kind), boneBody=['bone','titan','fungal'].includes(kind);
 create(id,ramp,()=>{
    trousers('stride');
    stamp(5,18,'        223333444/       23334444455/    2333444  444455/   233444     34445/   23445      334455/  34445        34455/ 34445         34455/ 4445           3445/ 445            455/ 45             55');
    ellipse(17,titan?11:12,titan?11:9,titan?10:8,'4');
    ellipse(16,titan?9:11,titan?10:8,7,'3');
    stamp(9,titan?1:3,'      112222/    12223333344/   1223333333344/  22334443334444/ 233345444444445/ 334455334442345/ 34454443444445/ 44552444334445/ 44534442344455/ 45544444445555/ 34445544444555/ 3444445555555/ 434455444555/ 44454445555');
    link('4',5,8,10,5,14,4,20);link('3',3,9,10,5,14,5,19);
    stamp(2,17,' 122335/12334455/23344445/34545445/4 5 5 5/5');
    stamp(17,titan?5:7,'  122223/ 122333344/12333333445/23333334445/23334444445/ 345444455/  4544455/  2333445/  23444455/  23334445/ 123333445/ 133344455/ 233444455/ 44544545/ 45 45 5/ 5  5');
    if(titan){ellipse(22,9,7,6,'3');ellipse(21,8,5,4,'2');stamp(16,7,' 1111222233/ 122223333334/122333333344/233334434445/ 33444344445/  4444444555');box(20,15,8,6,'3');stamp(18,17,'   1223334/  223333345/ 1223344444/ 2233444455/ 345454545/ 45 5 5 5/ 5')}
    if(boneBody){
        skull(7,5);carapace(17,6);stamp(19,16,' GGGWbMM/GGGWbMM/WbbbbMM/ kkkbMM/GWbbbbb/bMMM MM');stamp(9,13,'GWWbbbM/ kkkkkWW/ GWWbbbM/ kkkkbb/  WbbMM');
        if(kind==='fungal')bloom(19,2);
    }else if(kind==='power'){
        shell(6,4,11,10);shell(17,5,12,9);shell(19,14,9,8);stamp(6,7,'kxxxxrggrrk/kkrrkkkkkk/  MvMvMvk/  vvvvvk');stamp(20,8,'bb kkbb/bb unk/kkkrrr');stamp(9,15,'bSSSMMM/Wvvvvvv/SSSMMMM');box(26,2,2,5,'s');
    }else{
        face(6,5);
        stamp(12,13,'  ii433/ iii435/  i3445/ 444455/  45555');
        if(kind==='kevlar'||kind==='kevlar2'||kind==='iron'){
            shell(15,7,11,7);shell(18,14,9,5);shell(4,13,6,5);
            stamp(10,10,' lmqqh/  pqLqh/  pmpqh');if(kind==='kevlar2')box(17,10,7,1,'L');
            if(kind==='iron'){stamp(7,2,'  bSSSSS/ bbbbbSS/ SMMMMMMM/ vvvvvvvv/ tttkttt');stamp(20,2,'bV s M/ WbbSS/  SBSM/ MMvvM');box(18,9,6,1,'u')}
        }
        if(kind==='acid'){stamp(7,7,' kkttkkt/  ttttt/  kkmmkk/  mmmmq/  lmqmp/  lpplm/  m   l/      p');stamp(17,11,'lmpplm/ mmppp/  mppq/  l  m/  m');}
        if(kind==='shock'){arc(true);stamp(17,8,' uuu/  stu/   sttu/    ttuc/     st/     ut/     c');}
        if(kind==='fury')stamp(16,5,'  yxxr/  xxrrr/ yrxrnr/yyrrrn/ rnnrn');
        if(kind==='grapple'){link('3',2,6,12,2,11,3,5);stamp(1,3,'3 3 3/33333/ 344/ 44');stamp(21,9,'   4g/   4g/   4g/    a/     a')}
        if(kind==='wing')for(let x=19;x<31;x++){let y=30-x;box(x,y,1,x%4===0?8:5,'i');put(x,y,'e');put(x,y+1,'y');}
        if(kind==='fragment'){face(19,2);stamp(24,13,' lmmp/ lmpph/ mp hp/  p  h/     p');}
    }
 },{standing:true,swap:kind==='shock'?{l:'c',m:'u',p:'t',h:'s',x:'w'}:kind==='night'?{l:'S',m:'M',p:'v',h:'Z'}:{}});
}
for(const [suffix,ramp,kind] of [
 ['kevlar_1','bfLqh','kevlar'],['kevlar_2','fLpqh','kevlar2'],['technician_evolved_iron2','WSMvZ','iron'],['soldier_acid_3','Ympqh','acid'],
 ['brute','lmpqi','raw'],['brute_shocker','cutsh','shock'],['brute_grappler','eHJnz','grapple'],
 ['brute_ninja','SMvZd','night'],['hulk','bfLqh','hulk'],['armored','WSMvd','power'],
 ['brute_frenzy','Yyjni','fury'],['brute_fragmenting','lLqhi','fragment'],['brute_winged','wPTVD','wing']
])huge('zombie_'+suffix,ramp,kind);
huge('skeleton_brute','wGWbM','bone');
huge('skeleton_hulk','wWbSM','titan');
huge('skeleton_hulk_fungus','wcPTV','fungal');
function bloom(x,y){
    stamp(x,y,'    bwwb/  cuuuWcWb/ cWccWbbbbb/WWbbccbbbbM/  MMssMsvv/   b M');
    stamp(x+2,y-1,'b  w/    w    c/  u/      c');
}


// A hood, a coat and a pack are assembled on common pivots. The raised
// shoulder, mouth and hand describe what makes each threat distinctive.
const frostSkin={l:'c',m:'u',p:'t',h:'s',q:'s',x:'u'};
const ashSkin={l:'S',m:'M',p:'v',h:'Z',q:'Z'};
const boneSkin={l:'w',m:'G',p:'W',h:'S',q:'M'};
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
for(const [id,ramp,kind] of [
 ['spitter','lfLqB','acid'],['shrieker','ePTVi','wail'],['screecher','FPTVD','wail'],
 ['grabber','eHyoi','reach'],['grappler','eWRSz','reach'],['hollow','bSMvZ','reach'],
 ['smoker','bSMvZ','ash'],['smoker_evolved_grappler','WSMvd','ash'],['smoker_evolved_toxic','lfLqZ','ash'],
 ['shady','SMvZk','dark'],['darkfield','TVDZk','dark'],
 ['electric','cutsh','arc'],['conduit','uItsd','arc'],['stormbringer','utIsv','arc'],['nullfield','wwcut','arc'],
 ['biter','lfpqh','bite'],['fungus','cWbSM','mold'],['smoker_fungus','bWSMv','mold'],
 ['scorched','ajrni','ember'],['fiend','gxrni','ember'],['skull','wGWMS','bones']
]){
    const black=kind==='dark'||kind==='ash',electric=kind==='arc',wail=kind==='wail';
    dead(id,ramp,()=>{
        trousers(wail||black?'narrow':id==='stormbringer'?'stride':'loose');
        shambling(id==='darkfield'||id==='conduit');
        if(wail){ellipse(16,13,6,6,'4');ellipse(15,12,5,5,'3');stamp(10,11,'   11222/  122332/ 122332/ 233344/  3344')}
        if(kind==='reach'||id==='smoker_evolved_grappler')longHands(id==='grappler');
        else grab(black||wail||kind==='acid');
        face(wail?7:8,wail?1:kind==='acid'?5:3);
        if(black){
            stamp(8,4,'  334445/ 34445555/344554445/ kkxxkk44/ 4455555/ 455555/  5555');
            stamp(15,9,'   24445/  345445/  454545/  543545/  54455/    55');
            if(id!=='shady')vapor(18,1,id==='smoker_evolved_toxic'?'acid':kind);
            if(id==='darkfield'||id==='smoker_evolved_grappler')vapor(23,6,kind);
            if(id==='smoker'||id==='smoker_evolved_toxic')vapor(5,2,kind);
            if(id==='smoker_fungus')bloom(14,2);
        }
        if(kind==='acid'){
            stamp(6,7,'   kxklmk/  mpppmplmm/ lmmplllplm/ mlmlllmmmp/llllmmmpppp/ mpppqqqph/   qqqqph');
            link('l',1,5,13,3,13,2,16);put(2,19,'m');box(8,15,1,2,'l');
        }
        if(wail){openMouth(6,7);if(id==='screecher'){link('k',1,10,12,10,16,9,20);stamp(15,10,'  ccc/ ctIII/ tIIss/  ssMv');}}
        if(kind==='bite'){
            stamp(2,7,'    mmmllmmp/ llmlmmmpqhp/lmpphppphhh/ w w w w kk/   wkwwkwh/  mmmmppp');
            box(3,11,1,4,'t');put(8,15,'u')
        }
        if(kind==='reach'){
            if(id==='grappler'){ellipse(20,9,5,5,'4');stamp(15,6,'   122/  12334/ 1233444/ 234444/ 34444')}
            if(id==='hollow')stamp(8,4,'   WbMS/  WbbMSv/ WWbMSMv/ kkkMkkk/ kkMskk/  MMkM/  bMkk/   v');
        }
        if(electric){
            arc(id==='stormbringer'||id==='nullfield');
            stamp(15,10,'   u/  ct/  u/ tuc/  u/ ut/ c');
            if(id==='stormbringer'){stamp(7,2,'   ttuutuu/ ttucccutu/ uutuuttst/cuttuttt/ cctsstu');box(9,7,3,1,'w')}
            if(id==='conduit'){stamp(18,5,'   u/  uc/  t u/ ut u/ utut/ cucu/  uc/  uc');box(12,20,9,1,'u')}
            if(id==='nullfield'){ellipse(13,7,4,5,'w');box(10,8,3,1,'u');link('w',3,16,9,17,18)}
        }
        if(kind==='mold'){bloom(10,1);bloom(17,6);stamp(16,14,'  c  W/ b  c/ c  bb');if(id==='smoker_fungus')vapor(22,1,kind)}
        if(kind==='ember'){stamp(11,3,'   x x/  xagga/  aagxx/ xgaxrr');stamp(15,10,'  gx  g/   x ax/  xgax/    xx/   gx');if(id==='fiend'){stamp(17,1,'      g/  x  ax/  g xax/ xxagxr/ xraxr/  xrn');openMouth(7,9)}}
        if(kind==='bones')skull(8,3);
    },black?ashSkin:electric?frostSkin:kind==='ember'?{l:'g',m:'a',p:'r',h:'i'}:{});
}
for(const [id,ramp] of [['master','wGWbS'],['necro','WSMvZ'],['electric','wWbtM'],['guardian','wGWbM']]){
    create('skeleton_'+id,ramp,()=>{
        trousers(id==='guardian'?'stride':'narrow');shambling(id==='master'||id==='necro');grab(id==='guardian');
        if(id==='master'||id==='necro'){
            stamp(7,1,'     112222/   122333333/  12233444444/ 122334455555/ 123344555555/ 234455555555/ 344455555555/ 34444555555/   344455555/    344555');
            if(id==='master'){stamp(9,1,'g  g  g/ggagagg/gaaaaag/ aajaj');stamp(18,11,'rrrxxr/rrrnr/rrnnn/rnnn/ nn')}
            else{link('U',2,3,6,4,27);stamp(1,2,'   u/ c t/ctutc/ tIt/  S');stamp(16,12,'b  b/ b b/  G/  MW/  b');}
        }
        skull(8,4);if(id==='necro')box(9,8,2,1,'u');else box(9,8,2,1,'x');
        stamp(14,12,'GbbWbW/kkkMbW/bbbMbW/kkkMbW/bbWbbW/kkkMbW/ bbMM');
        if(id==='electric')arc(true);
        if(id==='guardian'){carapace(16,7);shell(9,16,9,7);stamp(6,6,' wwGGWbMM/WWWbMMMS/  GGGbMM/    bbbb')}
    },{standing:true,swap:boneSkin});
}
for(const [id,ramp,kind] of [
 ['boomer','ePyVi','pink'],['boomer_huge','Feyni','huge'],['boomer_fungus','wcWSM','fungal'],
 ['zombie_brood','ePTVi','brood'],['zombie_corrosive','wlmfq','acid'],['zombie_wretched','flLqh','waste'],
 ['zombie_gasbag','wbTVi','gas'],['zombie_gasbag_fungus','cwWSM','spore'],
 ['beekeeper','FGyJi','scar']
]){
    create(id,ramp,()=>{
        const big=kind==='huge'||kind==='gas'||kind==='spore';
        trousers('narrow');shambling();ellipse(17,15,big?11:9,big?12:9,'4');ellipse(16,14,big?11:9,big?11:9,'3');
        ellipse(14,18,big?10:8,6,'4');ellipse(14,17,big?10:8,5,'3');
        stamp(10,9,'   1122223333/  12233333333/ 123333444333/ 233334444444/ 33444333333/  1122223/ 12233333/ 233333/ 33333');
        stamp(20,10,'  122/ 12233/ 233334/ 234444/  34445/  33445/ 233445/ 233445/  33445/  3444/   445/   45');
        face(7,3);stamp(6,5,'  1223334/ 12233334/  kxxk334/  334444/  23kk44/  23ii34/   344');
        if(kind==='gas'||kind==='spore'||kind==='acid'){
            for(let [x,y] of [[15,5],[20,6],[23,10],[12,17],[19,13],[7,16],[16,20]]){ellipse(x,y,2,2,'4');ellipse(x-1,y-1,2,2,kind==='acid'?'m':'2');put(x-2,y-2,'1')}
            if(kind==='acid'){link('l',1,6,12,5,14,5,20);put(5,22,'l');box(13,20,1,5,'m')}
        }else if(kind==='scar')stamp(12,12,'i   i  ii/ y i ii/  iiii/ ii  i/     ii/    i  i/   ii   i');
        else{openMouth(5,9);link(kind==='waste'?'m':'y',1,7,14,6,16,5,21);put(5,23,'x')}
        if(kind==='brood'){for(let y of [8,11,14,17,20])link('2',1,11,y,17,y+3,22,y+3);stamp(17,11,'ViV/ iyy/yyii')}
        if(kind==='fungal'||kind==='spore'){bloom(14,2);bloom(18,9)}
    },{standing:true});
}
// Scrambling predators carry weight on the front claws.
for(let [id,ramp] of [['hunter',tan],['predator',olive],['anklebiter',rust]]){
    create('zombie_'+id,ramp,()=>{
        const y=id==='anklebiter'?6:0;
        link('4',3,15,17+y,10,19+y,10,26);link('5',3,21,15+y,26,21+y,24,28);
        ellipse(18,14+y,8,5,'4');ellipse(17,13+y,8,4,'3');link('2',2,11,13+y,17,9+y,23,12+y);
        link('3',4,16,13+y,14,18+y,4,26);link('2',2,14,13+y,12,18+y,4,25);
        link('3',4,23,13+y,19,20+y,26,26);link('2',2,23,14+y,20,20+y,26,25);
        face(4,10+y);
        stamp(2,25,'  2334            2344/ 23344           334455/ 344             445 55/w w w           w w');
        stamp(3,16+y,'  mmmmhh/wwwwkh/ kkkkh/  wwwh');
        if(id==='predator'){stamp(14,4,'     G/    BQ/  G BQ  G/ GQBBQ BQ/ BQBQQBBQ/ BBBBBBBB'.replaceAll('Q','q'));box(6,15,2,1,'g')}
        if(id==='anklebiter')openMouth(4,22);
    },{foot:13});
}

// Smaller, lower silhouettes for juvenile variants.
for(let [id,ramp,kind] of [
 ['child_scorched','gaKni','burn'],['child_fungus','cwWSM','fungal'],['waif','wcWbS','wail'],
 ['shriekling','ePTVi','shriek'],['snotgobbler','eHyrn','bloat'],['sproglodyte','WSMvZ','crouch'],['creepy','SMvZk','bug']
]){
    dead(id,ramp,()=>{
        const low=kind==='crouch'||kind==='bug',y=low?16:10;
        link('4',2,14,23,11,27,9,28);link('5',2,17,23,20,26,20,28);
        ellipse(16,y+(low?5:9),kind==='bloat'?7:4,low?4:6,'4');ellipse(15,y+(low?4:8),kind==='bloat'?6:4,low?3:5,'3');
        link('2',2,13,y+5,9,y+8,6,y+(low?11:6));link('3',2,18,y+6,22,y+8,24,y+(low?11:5));
        face(8,y);if(['wail','shriek'].includes(kind))openMouth(8,y+5);
        if(kind==='fungal')bloom(12,7);
        if(low){stamp(7,y+2,'  233334/ kkk3kkk/ kwk3kwk/ kkk3kkk/  33444');stamp(4,26,' ww                ww/w w               w w')}
        if(kind==='bloat')link('m',2,10,16,11,20,10,22);
        if(kind==='burn')stamp(8,9,'   a ag/  gaxxr/ axrnn/ nnnrn');
    },kind==='burn'?{l:'a',m:'r',p:'n',h:'i'}:kind==='bug'?ashSkin:{})
}
for(let [id,ramp,kind] of [
 ['zombie_technician_evolved_electric','usMvZ','arc'],['zombie_technician_evolved_iron','bSMvZ','iron'],
 ['zombie_miner_evolved_moleman','cWbSM','claw'],['zombie_miner_evolved_shady','SMvZk','shade'],
 ['zombie_radiation_1','Glmpq','rad'],['zombie_radiation_2','mLvZk','rad2'],['charred_nightmare','axniZ','burn'],
 ['zombie_soldier_camo_1','GfLqh','camo'],['zombie_soldier_camo_2','fLqhv','hunt'],
 ['zombie_soldier_acid_1','lmLqh','acid'],['zombie_soldier_acid_2','GfLqh','acid2'],
 ['zombie_ears','Flmpq','ears'],['zombie_resort_dancer','eHynV','summer'],['zombie_resort_staff','wGUbM','staff'],
 ['zombie_resort_bouncer','bSMvZ','guard'],['chud','wcWbS','pale'],['one_eye','ePTVD','eye'],
 ['mutant_experimental','FHRUB','fur'],['mutant_evolved','GHUBo','fur2']
]){
    const ghost=['burn','rad2','shade'].includes(kind),pale=['pale','claw'].includes(kind);
    create(id,ramp,()=>{
        trousers(ghost?'narrow':pale?'loose':'stride');shambling(kind==='camo');face(8,3);
        if(kind==='claw'||kind==='hunt')longHands(true);else grab(kind!=='summer');
        if(kind==='camo'||kind==='hunt')for(let i=0;i<15;i++){
            let x=10+i,y=i%4+4;
            link(i%3===1?'2':i%3===2?'3':'4',1,x,y,x-1,y+4,x,y+5+i%5);box(x,15,1,4+(i%5),'3')
        }
        if(kind==='camo'||kind==='hunt')box(10,7,3,1,'x');
        if(kind==='claw'||kind==='shade'){helmet('mine');if(kind==='shade'){box(9,5,10,1,'v');vapor(19,1,'dark')}}
        if(kind==='arc'||kind==='iron'){
            helmet('mine');shell(17,10,7,6);stamp(9,6,'uttttbv/ kkkkkk');
            if(kind==='arc')arc(true);else{shell(10,14,7,6);shell(19,17,8,7);box(18,12,4,1,'u')}
        }
        if(kind==='rad'||kind==='rad2'||kind==='burn'){
            vapor(18,1,kind==='burn'?'ash':'acid');
            for(let [x,y] of [[14,12],[20,14],[16,18],[7,15],[11,21]])stamp(x,y,kind==='burn'?'xx/ra/ x':'mlm/ m/ m');
        }
        if(kind==='acid'||kind==='acid2'){
            helmet('army');harness();stamp(7,6,' kttkktt/ ttMttMM/ kkmmmkk/  lmmpq/  mmpmq/  m m l/  l');
            if(kind==='acid2')for(let [x,y] of [[20,11],[18,14],[23,15]])stamp(x,y,'  ll/ mlmp/lmmpq/ mpq');
        }
        if(kind==='ears'){stamp(9,2,'  illy/ iyyHyH/iyiiyny/iyieHny/ yyiiny/  iyniy');stamp(16,4,'  iy/ iyy/ iry/ iy/  y')}
        if(kind==='staff'){stamp(14,10,' Rppc/  cpp/   G/   G');box(19,12,3,2,'w')}
        if(kind==='guard'){harness();stamp(11,3,'  ZZZZ/ kkkkkk/  vvvv');box(18,12,3,2,'G')}
        if(kind==='eye'){stamp(8,2,'  PPTTTT/ PTVVVTV/ PTTTVVV/ PTTVVD/   VV');ellipse(12,8,4,3,'r');ellipse(12,8,3,2,'w');ellipse(11,8,1,2,'n');put(10,7,'c')}
        if(kind==='fur'||kind==='fur2'){stamp(9,3,'3     3/ 333333/233333334/333333334/ 1gk3344/12233344/kk33334/  444');stamp(15,10,'  12222/ 123332/  234444/ 2334444/ 4 34 4');if(kind==='fur2')box(17,9,6,2,'Y')}
    },{standing:true,swap:ghost?ashSkin:pale?boneSkin:kind==='eye'||kind.startsWith('fur')?{l:'F',m:'H',p:'R',h:'U'}:{}})
}
for(let [id,ramp] of [[['zombie_pupa','zombie_pupa_decoy'],'PTVDZ'],[['zombie_pupa_shady','zombie_pupa_decoy_shady'],'SMvZk']]){
    create(id,ramp,()=>{
        ellipse(16,18,8,11,'4');ellipse(15,17,7,10,'3');
        for(let y=9;y<=23;y+=3){link('4',2,10,y,17,y+3,21,y+4);link('2',1,10,y,17,y+3,21,y+4)}
        stamp(9,24,' 333344445555/ 34444555555/3445555555555/44555 5555555/45 5    5  55');
        face(10,2)
    },{foot:11,swap:ramp[0]==='S'?ashSkin:{}})
}
create(['irradiated_wanderer_1','irradiated_wanderer_2','irradiated_wanderer_3','irradiated_wanderer_4'],'fmLqh',()=>{
    trousers('narrow');shambling();face(7,3);grab();
    stamp(11,9,'  LLqh/  lph/ m Lh/ mlLh/ plph/  lqh/   Lh');
    for(let [x,y] of [[7,13],[19,6],[22,10],[20,16],[14,20]])stamp(x,y,' llm/ lmpp/ m p/ l')
},{standing:true});


// Uniforms and carried tools are part of these monsters' definitions. Ferals
// keep the warm skin, low stance and close-set red eye of the street batch.
function harness(camo=false){
    stamp(12,9,'  B k 3334/   kk 233344/  kkkk33445/ 2345k34445/ 233344455/  44455555/  kkkkkkkk/  22332234/  33443345/  44445555/ bkkkkgkkk');
    if(camo)stamp(15,9,'qfLphhL/ pqLLqf/ LhhpLf/ qfLLh/  hhhL/ Lfqq/  hL');
}
function backpack(kind){
    if(kind==='fuel'){
        for(let x of [22,26]){box(x,6,4,14,'n');box(x,6,3,13,'r');box(x,8,1,8,'x');box(x,6,4,2,'S');box(x,5,2,1,'v');box(x,11,4,2,'X')}
        link('Z',1,27,17,26,20,20,20,17,16);
    }else{
        stamp(21,6,'  112233/ 1223334/ 2334445/ 4444555/ 3333445/ 3344555/ 4444555/ 4444445/ 2223334/ 3344445/ 4444455/ 4555555/  55555');
        stamp(24,7,' B/ B/ X/  X/  X/  X/  X/  g/  X/  X');
        if(kind==='veteran')stamp(21,2,'  WW/  bb/  M/  M/  Mb/  bMWb/   v');
    }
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
function lab(kind){
    stamp(12,10,'wGWZwcW/ wGZcwW/  wZcw/  WZc/   Z/   Z/   B/   B/   B');
    stamp(19,12,'kkkk/bttb/bWWb');
    if(kind==='admin'){stamp(18,15,'yrr  c/gnr tt/ ckg p');stamp(8,3,' WWbbb/ bMSSMb/  MMvSS')}
    if(kind==='lab'||kind==='emp'||kind==='admin')goggles();
    if(kind==='igor'){ellipse(21,7,5,5,'S');stamp(17,3,'  Wbbb/ bWbSSM/WbbSSM/SSSMMM/ vvMZ');link('h',2,16,14,19,19,12,21)}
    if(kind==='emp'){stamp(9,4,'  uuuuu/   ssssMt/   uuuuuu/   ttttMM');arc()}
    if(kind==='void'){vapor(20,1,kind);stamp(8,4,'  MvZvv/ vZZkkkk/ kkxxkkk/ ZZkkkk/ ZkZkk');}
}
for(const [id,ramp,kind] of [
    ['survivor','GYAJB','survivor'],['survivor_elite','flLqh','veteran'],['scientist','wcWbS','lab'],
    ['scientist_admin','wcWbM','admin'],['scientist_evolved_igor','GWWbM','igor'],
    ['scientist_evolved_emp','ubWSM','emp'],['scientist_evolved_possessed','bSMvZ','void'],
    ['labsecurity','bSMvd','guard'],['surgeon','cuIsh','surgeon'],['bio_op','bSMvZ','bio'],
    ['bio_op2','utMvZ','elite'],['flamer','YAjri','fuel'],['military_pilot','bfLqh','pilot'],
    ['soldier_blackops_1','SMvZk','spec'],['soldier_blackops_2','SMvdZ','spec2'],['kevlar_0','bfLqh','kevlar'],
    ['supply_sergeant','GFUqX','pack'],['soldier_minion','lfLqh','army'],['soldier_shieldman','bfLqX','shield'],
    ['grenadier','flLqh','frag'],['grenadier_elite','GSqhv','frag2'],['prisoner','wbSMv','stripe'],
    ['miner','GSsMv','mine'],['foreman','gYjJB','chief'],['foreman_minion','bSMvZ','worker']
]){
    const coat=['lab','admin','emp','igor','void','surgeon'].includes(kind);
    dead(id,ramp,()=>{
        trousers(coat?'narrow':kind==='stripe'?'loose':'stride');shambling(coat);
        if(!coat&&kind!=='stripe')harness(['army','frag','shield','pack','frag2'].includes(kind));
        if(kind==='survivor'||kind==='veteran'||kind==='pack'||kind==='fuel')backpack(kind);
        face(8,3);grab(!coat||kind==='void');
        if(coat){
            lab(kind);
            if(kind==='surgeon'){
                stamp(7,2,'    cuuu/  cuuuttt/ IuuttItI/ IIIsssss');stamp(8,8,' ttttu/  uutt');
                for(let j=0;j<3;j++)link('W',1,7,15+j,2,18+j);
                link('S',1,6,12,2,10);put(2,11,'r')
            }
        }else if(kind==='survivor'||kind==='veteran'){
            stamp(7,1,'     11122/   12223333/  223334444/  334455444/  44    445/  45     45/  5      45/         45/        345');
            stamp(17,11,' bWSMM/ bbMMM/ kkkkk/  bSb/  Mv');
            if(kind==='veteran'){goggles();stamp(5,14,' SSSM/ bSbM/  SSM/   S');stamp(10,20,'  kSMM/  bSS/ bSv')}
        }else if(kind==='stripe'){
            for(let y of [9,12,15,18])box(13,y,10,1,'w');
            stamp(9,22,'  bb    bb/  kk    kk/ bb      bb/kk        kk');
        }else if(kind==='mine'||kind==='chief'||kind==='worker'){
            helmet('mine');if(kind==='mine'){stamp(7,3,' uu/uccu/ uu');stamp(12,9,'  kk  k/ kk k  k/   k');}
            if(kind==='chief'){box(11,17,11,2,'g');box(15,13,4,1,'w')}
            if(kind==='worker')stamp(13,13,' k b/  kvv/ vvk');
        }else{
            if(kind!=='bio'&&kind!=='elite'&&kind!=='kevlar')helmet(kind==='pilot'?'pilot':['spec','spec2','guard'].includes(kind)?'leather':'army');
            if(kind==='guard'){stamp(14,12,'  kkkkkkk/  bbcbcbk/  kkkkkkk');box(10,3,3,1,'g')}
            if(['bio','elite','spec2'].includes(kind)){
                stamp(9,3,'    bSM/   bSMvb/   MMbSv/  uuuMM/  tttM/    k');
                stamp(15,10,'  buuMM/ tMMvMt/ ktttt/ kMvvst/  uuuu');
                if(kind==='elite'){arc();stamp(2,11,' u/  tu/   tt/  u')}
                if(kind==='spec2')box(8,6,6,2,'r');
            }
            if(kind==='fuel'){stamp(7,3,'  rbSSSSM/  rrrrvvM/  rrrrkkk/  kxtxkk/  bMvSMM/ kkkkkM/ SvkMSk/  MvM');stamp(2,14,' SSSSSSSSSM/ MMMMMMMMv/ Mv    MM')}
            if(kind==='kevlar'){stamp(14,9,'  plmpq/ lmpphph/pmqhhpph/pqq S qp/ qqk h');stamp(11,18,'mpqhmmp/ pqqph');}
            if(kind==='shield'){shell(4,10,12,15);stamp(5,11,'kkkkkkkkkk/kbtttsvvkk/kkkkkkkkkk/  pppq/ GppLqff')}
            if(kind==='frag'||kind==='frag2')for(let x=12;x<22;x+=3)stamp(x,15,kind==='frag'?'g /aA/gA/AB':'x /rA/rJ/JB');
        }
    },kind==='bio'||kind==='elite'?frostSkin:{});
}
function weapon(arm){
    if(['rifle','lmg','sniper','shotgun','carbine'].includes(arm)){
        box(1,13,20,2,'M');box(1,13,11,1,'S');box(6,13,11,3,'v');box(7,13,9,1,'s');
        box(2,12,1,3,'M');stamp(15,12,'     UU/  vbUUU/vvUUUU/ vv XX/  X');
        if(arm==='shotgun'){box(3,14,6,2,'J');box(4,14,5,1,'H');box(2,13,8,1,'S')}
        else if(arm==='lmg'){box(8,15,5,4,'M');box(9,16,2,3,'L');box(2,13,4,2,'Z');box(4,12,3,1,'S')}
        else if(arm==='sniper')stamp(9,10,'  bbbbbb/ SSSSSSSS/   vv');
        else{stamp(9,15,'  MM/vvM/vv');if(arm==='carbine')box(5,14,5,1,'o')}
        stamp(6,14,' NNN       HH/ JJJ       NJ/  J         J');
    }else if(arm==='mace'||arm==='battleaxe'){
        link('U',2,5,6,9,23);link('R',1,5,6,9,22);
        if(arm==='mace'){node(5,6,3,3);stamp(1,2,'  W  W/  b  b/ W    S/        W/W/     S/ W    W/   b')}
        else stamp(1,3,' W       W/ Wb     bW/ WbbbSbbbW/ WbSSMSSbW/ bMSMvMSMb/ bM     Mb/ M       M');
    }else if(arm==='hammer'){
        link('o',2,5,6,7,21);stamp(1,4,'  WWWW/ bbbbbMM/ SSMMMMM/ MM  MM');
    }else if(arm==='club'){
        link('B',2,3,5,7,21);link('A',2,3,5,5,13);link('G',1,3,5,4,12);stamp(2,5,'b b/  b /b bbb/  H');
        stamp(1,16,' SSSSSSSSv/ vvvvvvvv/     JM/      M');
    }else if(arm==='blade'||arm==='scalpel'||arm==='sword'||arm==='knife'){
        const y=arm==='sword'?2:arm==='scalpel'?9:6;
        link('B',2,6,11,8,18);link('S',2,6,12,3,y);link('w',1,6,12,3,y);box(4,12,6,1,'M');
        if(arm==='sword')stamp(2,2,' c/ bc/ cW/  W/  W');
        if(arm==='blade')stamp(2,17,'tuSSSSS/ubMMMM/t bS');
    }else if(arm==='flash'){stamp(2,10,' btt/ cwwM/ cwwM/ btt/   MM/   MM/   MM')}
    else if(arm==='pistol')stamp(1,10,' bbbbbbb/ MMMMMSS/   vvMvv/     vvv/      v');
    else if(arm==='broom'){link('E',2,3,5,8,25);stamp(6,19,' AAAA/ GEEE/ HHHH/HHHHHH/EHHEHE/EHHEHE/E HE H')}
    else if(arm==='lamp'){stamp(2,5,' g g g/ A A A/ ggYgg/   A/   A/   A/   Y/  YYY')}
    else if(arm==='crossbow'){stamp(1,10,'  H/   j/    J/wwwwwwwwwwwwwwww/  kkJkkJkJJJJJJ/   J/ HH')}
}
for(const [suffix,ramp,arm,gear] of [
    ['armored_mace','bWSMv','mace','armor'],['armored_battleaxe','WSMvZ','battleaxe','armor'],
    ['human_tool','butsv','hammer','worker'],['prepper','gNAJB','club','pack'],['survivalist','bfLqh','blade','pack'],
    ['militia','GYLqB','carbine','camo'],['jackboot','SMvZk','shotgun','leather'],['soldier','lfLqh','knife','army'],
    ['soldier_rifle','lfLqh','rifle','army'],['soldier_shotgun','lfLqh','shotgun','army'],
    ['soldier_lmg','lfLqh','lmg','army'],['soldier_sniper','lfLqh','sniper','army'],
    ['labsecurity_9mm','bSMvZ','pistol','guard'],['labsecurity_flashlight','bSMvZ','flash','guard'],
    ['scientist_scalpel','wcbSM','scalpel','lab'],['maid_broom','wWSvZ','broom','maid'],
    ['maid_candlestick','wWSvZ','lamp','maid'],['maid_knife','wWSvZ','knife','maid'],
    ['fancy_rapier','wTViz','sword','fancy'],['fancy_rapier_fake','FTViB','sword','fancy'],
    ['fancy_crossbow','GYJVZ','crossbow','fancy']
]){
    create('feral_'+suffix,ramp,()=>{
        trousers('stride');shambling(gear==='lab'||gear==='maid'||gear==='fancy');
        stamp(9,2,'   BBRRB/  BHHBHBX/ BUBBBXXBB/ HNNHBBBXX/NrrJBNBBX/NNJONJRBB/ NRkkAJB/ BNNNJX/  BJB');
        stamp(12,10,'Fw 3B/ wFeB/  NB/  N');stamp(10,18,' kkkkAkkBkBk/ UBBBGkkBGXk');
        stamp(9,21,'  svvvs     sv/  svv        sd/ svv         vs/ss           vs');
        if(gear==='army'||gear==='camo'){harness(true);if(gear==='army')helmet('army');else stamp(8,3,'  grrrrrr/ rrrrnnnn/     nnnn');}
        if(gear==='pack'){backpack(arm==='blade'?'veteran':'plain');harness(false)}
        if(gear==='leather'){helmet('leather');stamp(12,12,'S  bb/ bbb/  W/ SS/ b')}
        if(gear==='lab')lab('feral');
        if(gear==='armor'){helmet('leather');shell(15,9,9,7);shell(9,12,5,6);stamp(9,7,' Wbbbbbb/ WMMMMMM/ bMMvvMM/  bMMvM');}
        if(gear==='guard'){harness();stamp(8,2,'   bSSMMM/  SMvvvvvv/ SSSSMvvv/ vvvvvvvvv');box(18,12,3,2,'g')}
        if(gear==='maid'){stamp(13,13,' WccWc/ cWbbW/ WWWbb/ bWWbb/ cbWbb/  WWWW/ WWWWWW/ cWccWc');stamp(11,1,' G WG W/GcWcWcWG/ W b b')}
        if(gear==='fancy'){stamp(13,9,' GG G/  GGG/  ccc/ cWWc/   W');stamp(11,1,' ccccc/ GGGGWG/   WWGGG/      cGW/       cWW');}
        stamp(6,12,'NH223344/JR3455/ NXd/     HN11223/ JNNNR223345/   JJNUU3445/   JJ');
        weapon(arm);
    },{standing:true});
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
function cat(pattern='plain'){
    stamp(5,10,[
        '  1    1           2','  12  22          222','  123333          3 3',
        ' 1222333           3',' 12mk233          3',' 1222333          3',
        '  1144332222222  23','   122333333333323','   12233333333334','   22333333333444',
        '   23344444443344','   23344444443344','   2344     3344','    34      3444',
        '    34      3444','    34       344','    34        34','    34        34',
        '   123       123','   444       444'
    ]);
    if(pattern==='tabby')stamp(11,15,[' 44  44   44',' 44  44  44','  4  44  44','  4   4  4']);
    if(pattern==='calico')stamp(8,13,['  JJ','  JJ','  JJ   44','     4444  JJ','    4444  JJJ','    444  JJJ','         JJ']);
    if(pattern==='siamese')stamp(6,12,['  44444',' 444444',' 4tk444',' 44444','  444']);
    stamp(8,14,['mk']);
    if(pattern==='long')stamp(7,14,['         11122222','          2222222',' 112        23333',' 11222      333333',' 12223       33333','  1122        33333','  1222         3444','  12             34','   1']);
}

// Smaller pets have their own head and limb proportions, not scaled adult sprites.
for(let [breed,ramp,ear,coat] of [
 ['gshepherd','GNAJX','point','saddle'],['beagle','wGYJX','flop','patch'],
 ['bcollie','wGSvd','flop','blaze'],['dachshund','eCJJX','flop','short'],
 ['boxer','wYAJX','stub','blaze'],['bull','wcHRJ','flop','patch'],
 ['pitbullmix','wRSSM','stub','plain'],['rottweiler','HUMvZ','flop','saddle'],
 ['auscattle','GSsMd','point','patch'],['gpyrenees','wcGWS','flop','fluff'],
 ['chihuahua','FYACB','big','plain']
]){
    beast('dog_'+breed+'_pup',ramp,()=>{
        const top=coat==='short'?2:0;
        stamp(6,16+top,'    111/  1222333/  12k3344         1/k12223344     22222/k12223444222223334/  111452333333344/    1233333333344/    1233333333344/     334444433344');
        if(top)stamp(10,26,'  234      334/  345      345/ 1234     1234/ 4444     4444');
        else stamp(10,25,' 234    3344/ 235     345/ 24      234/1234    1234/4444    4444');
        if(ear==='flop')stamp(12,17+top,'3445/3445/4455/ 45');
        if(ear==='point'||ear==='big')stamp(8,13,ear==='big'?'2      2/23    32/234  432/23433432/ 233334':' 2    2/ 22  23/ 234434/  33334');
        if(ear==='stub')stamp(8,15,' 23  23/ 333333');
        if(coat==='saddle')stamp(15,20,'55555555/ 555555/  5555');
        if(coat==='blaze'||coat==='fluff')stamp(10,20,' 111/  11/  122/  122/  12');
        if(coat==='fluff')stamp(16,19,'  11222/ 1122222/ 22333333/ 33333333/   334433/       34');
        if(coat==='patch')stamp(14,20,' 55  555/5555 555/ 55   55');
        stamp(9,18+top,'wk/ k');
    },9);
}
for(const [breed,ramp,coat] of [
 ['longhair',greyFur,'long'],['maine_coon',tawny,'long'],['siamese','wGHJX','siamese'],
 ['persian','wcGWS','long'],['tabby',fox,'tabby'],['bengal','GYAEX','tabby'],
 ['calico','wcGZZ','calico'],['black',charcoal],['devon_rex','eWHSv','curl'],
 ['sphynx','FeHyi','bare'],['chonker','wGNyB','fat'],['void','MvZkk','void']
]){
    if(['curl','bare','fat','void'].includes(coat))beast('cat_'+breed,ramp,()=>{
        cat();
        if(coat==='fat'){
            ellipse(16,20,9,6,'4');ellipse(16,19,9,5,'3');ellipse(15,18,8,4,'2');
            stamp(6,14,' 1mk222/ 122222/  1122222/  1122222/   122222/   122222/    1122');
            stamp(11,14,' 33  33  33/ 33  33  33/  3   3   3/      3   3');
        }
        if(coat==='curl'||coat==='bare'){
            stamp(5,8,'1        1/12      21/123    321/1y332233y1/ 12223333/  2m33333');
            if(coat==='bare')stamp(10,16,'4 3     3/ 4 3   3/4 3   3/ 4    4/ 4');
            else stamp(9,15,' 11      22/    11222/  1122222/  23  3  3')
        }
        if(coat==='void')stamp(7,13,' ll/ lk/  m');
    },10);
    beast('cat_'+breed+'_kitten',ramp,()=>{
        stamp(8,17,' 1    1/ 122222      2/ 122223     23/1mk3333     2/1222333    23/ 11143322223/  122333333/  1233333333/  1234443333/   344  344/   34    34/  123   123/  444   444');
        if(coat==='long')stamp(10,20,'      112222/     112222/ 11     22/ 112    333/  12    333/  12     34');
        if(coat==='siamese')stamp(8,19,' 44444/4tk444/44444');
        if(coat==='calico')stamp(12,19,'JJJ/JJ/  44/  444 JJ/   44JJJ');
        if(coat==='tabby')stamp(13,22,'44 44/ 4 44/    4');
        if(coat==='curl'||coat==='bare')stamp(8,15,'1      1/12    21/1y2332y1/ 122222');
        if(coat==='fat'){ellipse(15,24,5,3,'3');ellipse(15,23,5,2,'2');box(17,22,1,2,'3')}
        if(coat==='void')box(9,20,2,1,'l');
    },7);
}
beast('coyote_wolf','FGRUo',()=>uprightDog('pointed','bush','normal','saddle'));
beast('dog_skeleton','wGWbM',()=>{
    uprightDog('pointed','short','normal','plain');
    stamp(2,10,'   bkkkbb/ wwGkkkb/WGGWWbbb/ kkkkkk/ w w w');
    for(let x of [11,14,17,20])stamp(x,14,' wG/ kG/ kG/ kG/ kG/ kG');
});
beast('dog_mutant_mongrel','GWUqi',()=>{uprightDog('stub','low','heavy','plain');stamp(4,11,'   xkxxk/  kkmxkh/wwkkkkkh/ kkkkkk/ wwwkww');stamp(14,11,'     o/  J Uo/  U UU  U/JUUUUUUU')});
beast('wolf_mutant_huge','bSMvZ',()=>{uprightDog('pointed','bush','heavy','blaze');stamp(2,12,'     xxk/  11133/kkk33333/  wwwW/   W W');stamp(10,6,'   b   b/ b S  S/ SSbSSS  S/ bbbbbSSSSS/ SSSSSSSSSSS/ MMMMMMMMMMM')});
// Broad shoulders, long faces and different hoof profiles distinguish farm
// stock, woods animals and their undead forms even on a monochrome screen.
function hooves(y=16){
    for(let [x,dx] of [[12,0],[22,2],[9,-1],[20,-2]]){
        const near=x===9||x===20;
        link(near?'3':'5',2,x,y,x-1,y+5,x+dx,27);
        if(near)link('2',1,x,y+1,x-1,y+5,x+dx,27);
        stamp(x+dx-1,27,' 44/555/555');
    }
}
function mane(){
    link('4',3,24,12,27,13,28,25);link('5',1,27,15,30,24);link('2',1,25,12,28,16,28,23);
    stamp(8,3,'  555/  44455/  445555/  3444555/  33445555/  23344555/  22334445/   2333344/    233334');
}
function horseHead(x,y){
    stamp(x,y,'     2  2/     32 23/    233334/   12233334/   2k333344/  1223333444/ 12223443344/123334  3344/33444   2344/444      234/kk');
}
beast('horse','GNAJX',()=>{
    hooves();mane();ellipse(17,15,9,5,'4');ellipse(17,14,9,4,'3');box(13,10,10,2,'2');horseHead(1,1);stamp(9,10,' 1223344/ 1233344/12233333/123333/ 23333/ 3344/ 3444');
});
beast('deer_fawn','wYAJB',()=>{
    hooves(19);ellipse(17,19,8,4,'3');ellipse(16,18,7,3,'2');
    stamp(3,7,'   2     22/   22   23/  122333/  1k3333/ 12223334/k11334334/  44  234/      1234/      1234/       234/       234');
    for(let [x,y] of [[16,17],[20,17],[18,19],[22,18],[14,19]])put(x,y,'w');
    stamp(23,15,'   w/  ww/ 2w/23')
},10);
function horned(id,ramp,kind){
    beast(id,ramp,()=>{
        const fluffy=kind==='wool',undead=kind==='dead',hog=kind==='pig'||kind==='boar'||kind==='zpig';
        hooves(hog?20:18);ellipse(17,hog?18:15,10,hog?5:7,'4');ellipse(17,hog?17:14,10,hog?5:7,'3');
        ellipse(16,hog?15:12,9,3,'2');
        if(hog){
            stamp(1,11,'     2   22/     23 233/    123333/    1223333/   12k33334/  123333344/ 122333334/1222233344/333334444/44 44444');
            if(kind==='pig')stamp(1,18,' yyy/ynyny/ yyyy');
            else{stamp(2,15,'   kkkx/  22333/ 33434/ 4 w44/  wW/  w');stamp(11,9,'     33/   33333/  333333343/ 333434444444/ 444434444444')}
            if(kind==='zpig')stamp(12,13,' iyiy   i/ yyrr   i/ inrii nn/  iiii');
            link('3',1,25,16,29,13,29,16,27,16,27,14);
        }else if(fluffy){
            for(let x of [10,14,18,22]){ellipse(x,11,4,4,'1');ellipse(x,17,4,4,'2')}
            stamp(3,9,'  111112/ 11122222/ 22333445/ 3344455/ 4wk4455/3444445/445555/55555');
            stamp(25,15,'111/122/223/33');
        }else{
            link('4',1,25,13,28,19,27,24);box(26,22,3,4,'5');
            stamp(2,6,'w       w/Wb     bW/ bWWWWbb/  1123445/ 123333345/ 1k3333344/ 12334444/ 1233444/ 1122344/ yyy334/ nyny44/  nnn');
            stamp(10,9,'    555  55/   5555  555/  5555  55555/  555   55555/          555/  5555   5555/  55555  555/   5555');
            if(undead){stamp(1,2,'w         w/W         W/bb       bb/ Wb     bW/  Wb   bW');stamp(3,10,' kxxkk/ kkk33/   h/   h');stamp(14,11,' rnrn  W/   nniW/   krri/   krr');}
        }
    });
}
horned('cow','wcWbZ','cow');horned('zow','cfLqh','dead');horned('sheep','wcWMS','wool');
horned('pig','FeHyi','pig');horned('boar_wild','HRUBX','boar');horned('zombie_pig','FmLqi','zpig');
for(let [id,ramp,mark] of [['horse_foal','wNAJX','long'],['cow_calf','wGWbZ','spots'],['sheep_lamb','wcWMS','wool'],['pig_piglet','FeHyi','pig'],['boar_wild_piglet','GYAUB','boar']]){
    beast(id,ramp,()=>{
        const top=mark==='pig'||mark==='boar'?3:0;
        for(let [x,f] of [[13,0],[22,1],[9,-1],[19,-1]]){link(x===13||x===22?'5':'3',2,x,21+top,x+f,28);box(x+f-1,28,3,2,'5')}
        ellipse(17,18+top,8,4,'4');ellipse(17,17+top,8,4,'3');ellipse(16,15+top,7,2,'2');
        stamp(4,10+top,'  2   2/  23 23/  123334/ 12k3334/ 12333334/122333334/123344334/3444  344/       33');
        if(mark==='long'){horseHead(3,5);link('4',2,24,15,27,19,27,23)}
        if(mark==='wool'){for(let x of [13,17,21])ellipse(x,15,4,3,'1');stamp(5,13,' 12223/ 4wk45/ 44445/45555')}
        if(mark==='spots')stamp(12,14,'  55  555/ 555  555/ 555  555/ 55    55/     5');
        if(mark==='pig')stamp(4,18,' yyyy/ynyny/ yyyy');
        if(mark==='boar')for(let x of [12,15,18,21])link('1',1,x,18,x+1,21);
    },10);
}
function bear(id,ramp,kind){
    beast(id,ramp,()=>{
        for(let [x,y] of [[24,18],[11,17],[18,17],[6,17]]){
            link('4',4,x,y,x,25);stamp(x-1,24,' 3344/ 3444/ 3344/33344/44444/55555');if(x===6||x===18)stamp(x,21,' 23/ 23/ 34/ 34/ 34/ 34/ 34/ 34/1 1')
        }
        ellipse(17,15,11,8,'3');ellipse(13,12,8,7,'3');ellipse(14,10,7,4,'2');
        stamp(1,7,'    22   22/   2333 2333/   22333444/  122333334/  122333333/  12k333444/ 1222334444/122223344444/kk22233444/ 44444444/   444444/   444444/    44444');
        stamp(12,13,'  3333344444/  3333444444/   334444444/   344444444/   44444444/    444444');
        if(kind==='z'){stamp(2,11,'   kkxxkk/   kkkkk/    kk/ kkkkh/ wwkwk/   k');stamp(14,10,'  nnwr/  Wnriin/  iWnriin/  innrnn/    ni')}
        if(kind==='armored'){shell(11,5,13,8);shell(7,13,7,8);stamp(6,9,'bMMbMMM/ MMMMM/  kkxxx')}
        if(kind==='triple'){stamp(13,2,'  2   2     2  2/ 2222233   222222/ 2k33344   2k33344/12223344  12223344/k1223344  k1223344/  44444    444444/  33444   33444/  33344  33444')}
    },13);
}
bear('bear','HSMvZ','plain');bear('zombear','bLqhi','z');
bear('bear_armored','bSMvZ','armored');bear('bear_mutant_3headed','GRUBX','triple');
beast('bear_cub','HSMvZ',()=>{ellipse(17,21,8,5,'3');ellipse(17,19,7,3,'2');stamp(5,13,'   22   22/  2333 2333/  22233333/  2k333334/ 1223333344/k112334444/  444444');for(let x of [9,19])stamp(x,23,'2334/3344/3344/3444/4444/5555')},10);
for(const [id,ramp] of [['cougar','wYAJB'],['zougar','fmLqh'],['bobcat','GHURX'],['fungal_cougar','wcWSM']]){
    beast(id,ramp,()=>{
        uprightDog('stub','short','normal','plain');
        stamp(1,8,'     11222333/     12233333/     1k333334/   122333333/   k12233344/111112223444/111122224444/   14444444');
        for(let y of [12,13,14])for(let x=1;x<4;x++)grid[y][x]=null;
        stamp(3,9,'   123333/  1wk3334/ 11123334/1y1122334/ 11144444/  11444');
        if(id==='bobcat'){stamp(4,6,'  2      2/  22    22/  22333222');for(let x of [13,16,19,23])stamp(x,14,' 5/5 / 5');box(24,14,3,2,'4')}
        else link('3',2,23,15,25,16,26,22,28,23,30,21,30,17);
        if(id==='zougar'){box(6,10,3,1,'x');ellipse(22,18,4,5,'4');stamp(20,14,'pknn/rrnn/ rnn')}
        if(id==='fungal_cougar')bloom(10,7);
    });
}

// Small game, marsh mammals, forest birds and their young.
for(let [kind,ramp] of [['beaver','GYAJX'],['zombeaver','lfLqi'],['beaver_mutant_huge','FHEUB'],['beaver_mutant_avian','gtIri'],['muskrat','GRUBX']]){
    const big=kind==='beaver_mutant_huge',small=kind==='muskrat';
    beast(kind,ramp,()=>{
        if(small)link('U',1,19,24,25,28,29,27,30,23);
        else {link('U',3,16,21,24,24,27,26);ellipse(25,26,5,2,'B');stamp(21,24,'  UUUU/ UEUEUEU/ EUEUEU/  UEUEU/   UU');}
        ellipse(15,small?24:22,small?7:big?12:8,small?4:big?7:6,'4');
        ellipse(14,small?23:21,small?6:big?11:8,small?3:big?7:6,'3');
        stamp(3,small?18:big?11:14,'   2   22/  1222234/ 12223334/ 12k33334/122333334/k1123333344/ Ww133333334/ WW122333334/    12333333/    12333445');
        stamp(7,25,' 234       3344/ 345      3344/ 345      4455/344      4445/555     5555');
        if(kind==='zombeaver'){box(6,17,2,1,'x');stamp(14,17,' ipnr/ krnn/  nin')}
        if(kind==='beaver_mutant_avian'){stamp(11,15,' ttuttt/ wttutt/  gtutt/  gggatt/   ggaar/    agar');link('a',1,22,21,28,19)}
        if(big){stamp(3,16,'  ww/  WW/  WW/   W');link('2',2,10,15,15,14,20,16)}
    },small?9:12);
}
for(let [id,ramp] of [['weasel','wGEUX'],['otter','HRUBX'],['mink','BSMvZ']]){
    beast(id,ramp,()=>{
        const high=id==='otter'?1:4;
        link('4',2,19,23,24,24,27,27,30,27);
        if(id==='otter')link('3',3,18,23,22,23,26,26);
        stamp(2,14+high,'   2   2/  1223334/  1k33334/ 12233334/k112233334/  111233334/     123334/      233334');
        ellipse(16,24,7,3,'3');link('2',1,10,21,19,21,22,23);
        stamp(7,25,' 233444443334/ 344     334/ 344     344/334     344/445     445');
        if(id==='weasel')box(5,22,4,1,'1');if(id==='mink')box(5,23,3,1,'b');
    },10);
}
for(let [id,ramp,size] of [['lemming',tawny,1],['deer_mouse','wHRUB',0],['shrew','GUMvZ',0],['nakedmolerat_giant','eHyin',3]]){
    beast(id,ramp,()=>{
        const y=24-2*size;
        if(id!=='lemming')link('H',1,17,y+1,24,y+3,29,y+1,30,y-2);
        ellipse(15,y+1,5+size,3+size,'3');ellipse(14,y,4+size,2+size,'2');
        stamp(7-size,y-1,'  2322/  1k233/ 122233/k112233/  11144');
        box(10-size,28,3,1,'H');box(16,28,3,1,'H');
        if(id==='deer_mouse')stamp(10,y-3,'222/2y2/233');
        if(id==='shrew')stamp(4,y+1,'   22/y11122');
        if(size===3){stamp(3,18,'   2333/  22k333/ 2233333/ yy3333/ wwii/ ww');stamp(12,17,' 3 3  3/ 4  4  4/ 3 3  3/  3 3  3');box(14,25,5,3,'3');box(8,23,3,5,'3');box(16,24,3,4,'3')}
    },6+size);
}
for(const [id,ramp] of [['grouse','GHEUB'],['pheasant','GYJXB'],['cockatrice','gyKir']]){
    beast(id,ramp,()=>{
        for(let x of [12,17]){link('E',1,x,22,x,27,x-2,28);box(x-2,28,4,1,'H')}
        if(id==='grouse'){
            for(let [x,y] of [[22,11],[25,12],[27,14],[28,16],[28,19],[27,22]]){
                link('3',2,18,20,x,y);box(x,y,2,2,'2');put(x-1,y+1,'5')
            }
        }else {link('4',2,17,19,29,11);link('2',1,17,19,30,10);link('3',1,20,20,30,15)}
        ellipse(15,20,8,5,'4');ellipse(15,19,8,4,'3');
        stamp(3,11,'    122/   12234/   1k234/ 4222334/gg1123344/   123334444/    23333333/    23334444/    123333/     2333');
        stamp(11,15,'   112222/  122333333/ 12323233344/ 2334344444/  23434444/   344444');
        if(id==='pheasant'){stamp(5,10,'   tII/  tpqhh/  prkxp/ pprrnq/ aahphp/  ppppq/   WWWW');box(17,17,3,1,'m')}
        if(id==='cockatrice'){
            stamp(4,6,'   r  x/  xr xr/  rxrxr/   rnrn/   rrrr/  rrrnn/  rrxrr/  rrkr/ gggrr/ g  nn/    nr');
            link('q',2,18,18,23,16,27,10,29,10);
            stamp(13,21,' f m/  f m/   pp/    m');
        }
    },9);
}
for(let [id,ramp] of [['crow','SMvZk'],['pheasant','wYAEB'],['grouse','GHEUB'],['turkey','GUBXz'],['cockatrice','gyKir']]){
    beast(id+'_chick',ramp,()=>{
        stamp(8,18,'   122/  12233/  1k234/ gg2334/   23332222/    23333334/    23433344/     344444/      4  4/      A  A/     AA AA');
        if(id==='turkey')stamp(9,18,'  yy/ YnJ/  kY/   n/   n');
        if(id==='pheasant')box(14,23,4,1,'1');if(id==='cockatrice')box(11,17,3,2,'r');
    },6);
}
beast('bat_pup','HRUBX',()=>{stamp(8,18,' 22 22/ 23333/ 2k3k3/ 23444/ 22444/  2334/  3344/  3444/  4455/  55 5');link('4',2,14,22,18,17,21,24);stamp(14,21,'    33/   3344/  33444/ 334455/ 444  5/ 45')},6);
for(const [kind,ramp] of [['fungal_cat','cbWSM'],['cat_mutant_prism','gPuIV']])beast(kind,ramp,()=>{
    cat('tabby');if(kind==='fungal_cat')bloom(11,11);
    else {stamp(9,16,'P  tu rr/PP ut rry/PP  uu ry/ V  t PT/    g');put(8,14,'a')}
},9);
beast('cat_mutant_kitten_prism','gPuIV',()=>stamp(8,17,' 1    1/ 122222      2/ 122223     23/1mk3333     2/1222333    23/ 1PP433gg22y/   2Pr3rrrt/  1yy33Ptu33/  1234443333/   344  344/   34    34/  123   123/  444   444'),7);
for(const [id,ramp,ear,tail,build] of [['fungal_dog','cwWSM','flop','up','normal'],['fungal_coyote','cWbSM','pointed','low','normal'],['fungal_wolf','cGWSM','pointed','bush','heavy'],['dermatik_incubator_dog','GHUoX','flop','low','heavy']]){
    beast(id,ramp,()=>{
        uprightDog(ear,tail,build,'plain');
        if(id==='dermatik_incubator_dog')for(let x of [12,16,20])stamp(x,13,'  Y/ gAa/gaar/ Arr');else bloom(13,7);
    });
}


// Arthropods share segmented legs with light on the upper joint only. Their
// eye colour, pincers, wings and stingers live on the individual bodies.
function leg(x,y,u,v,a,b,c='4',wide=1){
    link(c,wide,x,y,u,v,a,b);
    link('2',1,x,y,u,v);
    box(u,v,wide+1,wide,'3');
}
function pairLegs(y=18){
    for(let [x,d] of [[12,-7],[15,-1],[17,6]]){
        link('5',1,x,y,x+d,y+3,x+d+1,y+9);
        leg(x,y,x+d+1,y+4,x+d,y+11,'4');
    }
}
function node(x,y,w,h){
    ellipse(x,y,w,h,'4');ellipse(x,y-1,w,h-1,'3');
    ellipse(x-1,y-h+2,Math.max(1,w-2),1,'2');box(x-2,y-h+1,2,1,'1');
}
for(const [id,ramp,kind] of [
 ['ant_soldier','gyrii','soldier'],['ant_queen','Fyjni','queen'],['ant_acid','GYAoX','acid'],
 ['ant_acid_queen','lfmoB','queen'],['ant_acid_soldier','FlJni','soldier'],['ant_fungus','wcWSM','mold']
]){
    beast(id,ramp,()=>{
        const acid=id.includes('acid'),queen=kind==='queen',soldier=kind==='soldier';
        pairLegs(16);leg(17,17,24,22,25,28);
        link('3',1,9,13,6,8,2,7);link('3',1,10,13,11,7,8,4);
        node(21,14,queen?9:7,queen?8:5);
        if(queen){
            stamp(16,8,'   112222/ 123333333/ 233333334/ 344444444/ 333333333/ 444444444/ 333333333/ 444444444/ 344444444/ 344444444');
            link('2',1,18,15,18,11,22,9);link('5',1,22,17,25,12,29,12)
        }
        if(acid){
            stamp(20,queen?11:12,'  llmmmp/ lmmppppp/mmpplmppq/mppmmppqq/ ppqqqqq/  qqqqq');
            stamp(26,13,'lmpp/lmpq/ ppq');box(28,16,1,3,'l');put(28,20,'l')
        }
        node(14,16,4,4);node(8,15,soldier?6:4,soldier?5:4);
        stamp(4,12,'  1kk/ 1wkk/  kk/  4');
        if(soldier){
            stamp(1,15,' 1   34/ 12 344/ 233444/  3344/  44222/  32211/  21/  1');
            link('2',2,11,16,9,22,5,24);box(4,23,2,2,'1')
        }else stamp(3,16,' 223/  34/  4/ 23');
        if(kind==='mold')bloom(15,6);
    },12);
}
for(let [id,ramp,kind] of [
 ['ant_larva','wcWbM','small'],['ant_acid_larva','wlmfq','small'],['wasp_larva','wFGHE','wasp'],['wasp_pupa','GWRUB','pupa'],
 ['dermatik_larva','eHyJi','grub'],['unstable_grub','utIsv','grub']
]){
    beast(id,ramp,()=>{
        const pupa=kind==='pupa';
        for(let i=5;i>=0;i--){
            const x=7+i*3,y=21+Math.round(2*Math.sin(i*0.75));
            node(x,y,pupa?4:3,pupa?6:4);
            if(i>0)box(x+1,y-1,1,3,'4');
        }
        if(pupa){link('4',1,9,20,17,18,21,19);link('4',1,10,22,17,23,21,20);box(7,18,2,2,'i')}
        else{stamp(4,18,'  233/  2kk/ 2234/ 3344/  44');if(kind==='grub')stamp(6,20,'  ra/  rn/  n/  n');if(kind==='wasp')box(16,20,2,5,'B')}
    },10);
}
for(const [id,ramp] of [['centipede_small','YmfqX'],['centipede_giant','gLpqh'],['centipede_mom','Yfpqh'],['centipede_mega','bSMvZ']]){
    beast(id,ramp,()=>{
        const huge=id==='centipede_mega',eggs=id==='centipede_mom',small=id==='centipede_small';
        let paths=small?[[7,23],[10,22],[13,22],[16,23],[19,23],[22,22],[24,20]]:[[5,20],[8,19],[11,18],[14,18],[17,19],[20,19],[23,18],[25,15],[25,12],[23,9],[20,7]];
        if(eggs){
            for(let [x,y] of [[17,11],[19,14],[14,14],[21,12],[16,14]])node(x,y,3,3);
            for(let [x,y] of [[17,11],[19,14],[14,14],[21,12],[16,14]]){ellipse(x,y,2,2,'W');put(x-1,y-1,'w')}
        }
        for(let i=0;i<paths.length;i++){
            let [x,y]=paths[i],upright=i>6;
            link('A',1,x,y,x+(upright?4:-1),y+3,x+(upright?5:-2),y+(upright?4:6));
            link('Y',1,x,y,x+(upright?2:0),y-3,x+(upright?4:-1),y-4);
        }
        for(let i=paths.length-1;i>=0;i--){
            const [x,y]=paths[i];
            node(x,y,small?2:huge?4:3,small?2:huge?5:3);
            if(!small)box(x+2,y-1,1,3,'5');put(x,y,huge?'u':'a')
        }
        const [x,y]=paths[0];stamp(x-3,y-1,'11gg3/ kkkk/ 2244/  4');
        link('A',1,x-2,y-2,x-3,y-6,x-4,y-7);link('A',1,x,y-2,x+1,y-6,x+3,y-7);
    },12);
}
for(let [name,ramp,age] of [
    ['spider_cellar_giant','GHJUB','long'],['spider_cellar_giant_s','GHJUB','young'],
    ['spider_trapdoor_giant','butsv','heavy'],['spider_widow_giant','SMvZk','widow'],
    ['spider_widow_giant_s','SMvZk','young'],['spider_web_s','wgaBX','young'],
    ['spider_fungus','wcWSM','fungal'],['dermatik_incubator_spider','YAJni','eggs'],
    ['spider_jumping','WbMvZ','tiny'],['spider_trapdoor','butsv','tiny'],
    ['spider_widow','SMvZk','tiny'],['spider_wolf','RBUXv','tiny']
]){
    const small=age==='young',tiny=age==='tiny',huge=age==='heavy',long=age==='long';
    beast(name,ramp,()=>{
        const y=tiny?23:small?21:17,d=tiny?5:small?7:11;
        for(let side of [-1,1])for(let i=0;i<4;i++){
            const x=15+side*(d-i),bottom=26-2*i;
            leg(15+side*2,y-i,x,y-(long?7:2)-i*2,15+side*(d+2-i*2),bottom,'4',huge?2:1)
        }
        const r=tiny?3:small?4:huge?7:6;
        node(16,y-3,r,r);node(14,y+1,tiny?2:small?3:5,tiny?2:3);
        stamp(10+(tiny?2:0),y, tiny?'wkx/34':' wkwwkw/ kkkkk/ 2 34 2/   3');
        if(name.includes('widow'))stamp(15,y-(tiny?5:7),tiny?'rr/ r':'rxxr/ rr/ rr/rxxr');
        if(age==='fungal')bloom(11,6);
        if(age==='eggs')stamp(13,9,'  aag/ ggaag/ agrrg/ rrarn/ rnnn');
        if(name==='spider_web_s')box(16,16,2,2,'w')
    },tiny?5:small?7:11);
}
for(let [name,ramp,kind] of [['giant_cockroach_nymph','GYJoX','small'],['pregnant_giant_cockroach','GHAoX','ootheca'],['dragonfly_naiad','WSLMv','naiad'],['locust_nymph','Gmlqh','hop']]){
    beast(name,ramp,()=>{
        const young=kind==='small'||kind==='hop',y=young?21:17;
        for(let i=0;i<3;i++){leg(13+i*3,y,9+i*6,y+2,7+i*9,27);leg(13+i*3,y,10+i*5,y-4,7+i*8,y-2)}
        node(18,y,young?6:9,young?4:6);node(10,y,4,4);
        stamp(7,y-2,'  wk/ kkk/  34');
        link('2',1,8,y-2,4,y-7,1,y-7);link('2',1,10,y-2,9,y-8,5,y-10);
        if(kind==='hop'){leg(19,20,23,13,27,27,'3',2);link('2',1,19,20,23,13);box(23,26,5,1,'3')}
        if(kind==='ootheca'){stamp(23,16,'   33/  AAAA/ AJJAJ/ AJJAJ/ AJJAJ/  AJJJ');link('4',1,13,16,24,15)}
        if(kind==='naiad'){stamp(5,18,'www/ kkk/  w');for(let x of [17,20,23])box(x,14,1,7,'4');box(25,16,5,1,'2')}
    },10);
}
function wing(x,y,dx,dy,h=3){
    link('s',h,x,y,x+dx,y+dy);link('I',h-1,x,y,x+dx,y+dy);link('u',1,x,y,x+dx,y+dy);
    link('b',1,x+2,y+1,x+dx,y+dy+1)
}
for(let [id,ramp,kind] of [['dragonfly_giant','utIqh','adult'],['dragonfly_mega','clfph','mega'],['dragonfly','cutsh','tiny']]){
    create(id,ramp,()=>{
        const mini=kind==='tiny',big=kind==='mega',d=mini?5:big?12:10,y=mini?20:15;
        for(let q of [-1,1]){
            wing(11,y+q,d-3,q*(d-1),mini?2:4);
            wing(13,y+q,d+2,q*(d-5),mini?2:3);
        }
        if(big){node(21,15,7,4);link('4',1,26,15,30,19)}
        else for(let x=12;x<(mini?24:30);x+=2){box(x,y,2,2,'4');box(x,y,1,1,'2');put(x+1,y,'1')}
        node(12,y,mini?3:4,mini?2:3);node(7,y,mini?2:3,mini?2:3);
        stamp(4,y-2,' wtk/ tsk/  3/ wtk/ tsk');
        if(big)for(let x of [18,21,24])box(x,13,1,5,'4');
    });
}
for(let [id,ramp,kind] of [
    ['mosquito_giant','bSRUv','mosquito'],['mosquito','bSMvZ','tiny'],
    ['dermatik','gaxri','parasite'],['dermatik_midwife','GYrni','midwife'],
    ['wasp_queen','wgAJX','queen'],['wasp_mega','wgABZ','mega'],['wasp_mega_acid','glmqi','acid'],
    ['firefly','gYABX','light']
]){
    const tiny=kind==='tiny',mosquito=kind==='mosquito'||tiny,big=kind==='mega'||kind==='acid',mid=kind==='midwife';
    create(id,ramp,()=>{
        const y=tiny?18:mid?18:14;
        for(let i=0;i<3;i++){
            if(mid)leg(10+2*i,y,7+6*i,y+3,5+8*i,28);
            else link('4',1,10+2*i,y,7+5*i,y+4,6+6*i,y+(mosquito?9:7));
        }
        if(!mid){wing(11,y-2,-5,tiny?-5:-10,tiny?2:4);wing(11,y-2,9,tiny?-6:-10,tiny?2:4)}
        if(mosquito){
            link('5',2,11,y,21,y+1,25,y-3);link('2',1,11,y,21,y+1,25,y-3);
            ellipse(21,y+1,tiny?2:4,tiny?1:2,'r');link('1',1,8,y+1,2,y+7)
        }else{
            node(21,y+1,big||mid?8:6,big||mid?6:4);
            if(kind==='light'){ellipse(22,y+2,5,4,'g');ellipse(23,y+2,3,2,'w');box(21,y-2,3,1,'l')}
            else for(let x of [18,22,26])if(big||x!==26)link('5',2,x,y-2,x+1,y+(big?4:3));
            if(kind==='acid')box(25,20,1,5,'l');
            if(kind==='parasite'){link('4',1,25,y+2,28,21,25,26,18,27);link('2',1,26,y+2,29,21,26,26)}
            if(!mid&&kind!=='light')box(big?28:26,y,3,1,'5')
        }
        node(11,y,tiny?2:4,tiny?2:4);node(6,y,tiny?2:3,tiny?2:3);
        stamp(4,y-1,' wk/ kk/  4');
        if(!mosquito)link('2',1,7,y-2,4,y-6,2,y-6);
        if(kind==='queen'||big)box(10,y-3,1,6,'1');
    },{foot:mid?12:0});
}


// Sensor bars stay dark except for a single bright lens. Small flyers have
// visible negative space between their rotors and no ground contact patch.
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
for(let [id,ramp,kind] of [
 ['secubot','bSMvZ','m16'],['talon_m249','bSMvZ','m249'],['talon_m2hb','WLMvZ','heavy'],
 ['talon_m202a1','bSMvZ','rocket'],['tankbot','fLqhv','tank'],['copbot','btsvZ','cop'],
 ['riotbot','WbsvZ','riot'],['dispatch','glLqh','dispenser'],['dispatch_military','bSMvZ','dispenser']
]){
    beast(id,ramp,()=>{
        const tank=kind==='tank',police=kind==='cop'||kind==='riot',drone=kind==='dispenser';
        treads(6,19,21,6);shell(5,tank?14:18,23,tank?10:5);treads(4,22,25,7);
        if(tank){shell(9,7,18,10);shell(11,3,12,7);barrel(2,6,13,3);barrel(4,11,16,2);box(18,12,7,2,'v');lens(7,15);stamp(21,6,' kkkk/ SSMv/ bvbv/ MvMv/ kkkk')}
        else if(police){
            shell(8,7,17,15);shell(10,4,12,5);stamp(10,4,'xxrrkkttuuu/rrrnkkttsts');lens(10,9);
            link('2',1,21,5,21,1);stamp(16,13,' wg/ggga/gaga/ gg');
            if(kind==='riot'){shell(3,11,11,15);stamp(4,12,'kkkkkkkk/kuuuustk/ktsssvvk/kkkkkkkk/ ttt/ ts/ t/tttbtttt/ svvvvv');box(23,12,4,6,'S');box(23,14,4,2,'g')}
            else {barrel(3,14,10);stamp(20,12,'WbMM/ bbM/  SM/  SM/  MM');box(11,18,11,1,'b')}
        }else if(drone){
            shell(7,6,20,14);shell(9,2,11,5);lens(9,3);for(let x of [9,15,21])for(let y of [9,14]){box(x,y,4,4,'k');box(x+1,y+1,2,2,'3');put(x+1,y+1,id==='dispatch'?'g':'r')}
        }else{
            box(16,10,4,10,'M');box(16,10,1,9,'S');
            shell(12,10,13,7);shell(15,6,8,5);lens(14,7);
            box(24,5,1,9,'M');put(24,5,'r');
            if(kind==='rocket'){shell(4,8,14,8);for(let x of [5,9])for(let y of [9,12]){box(x,y,3,3,'Z');put(x+1,y+1,'x')}}
            else{
                barrel(kind==='m16'?3:2,12,15,kind==='heavy'?3:2);
                if(kind==='heavy'){box(7,10,9,3,'M');box(6,10,2,5,'S');box(12,9,3,2,'k')}
                if(kind==='m249'){shell(9,14,7,5);stamp(10,15,'YAJJA/ AJJA')}
                if(kind==='m16')box(5,11,1,2,'b')
            }
            box(11,19,9,1,'2');lens(5,18,false)
        }
    },13);
}
for(let [id,ramp,kind] of [['skitterbot','butsv','skate'],['science_bot','cWSMv','lab'],['tripod','cWSMv','tri'],['robofac_prototype','bSRMv','one'],['haulerbot_haywire','GYAMv','cargo']]){
    beast(id,ramp,()=>{
        const skate=kind==='skate',tri=kind==='tri',cargo=kind==='cargo';
        const y=skate?18:tri?9:14;
        for(let [x,d] of [[12,-7],[17,1],[21,7]]) {
            if(!tri){leg(x,y,x+d,y-5,x+d-1,23,'5',2);box(x+d-2,23,4,2,'M')}
            leg(x,y+1,x+d-1,y-1,x+d-2,27,'4',2);
            box(x+d-3,27,5,2,skate?'s':'M');box(x+d-3,27,3,1,'S');
            box(x+d-1,y-1,2,2,'1')
        }
        shell(8,y-4,16,10);shell(11,y-6,11,4);lens(8,y-2);
        if(skate){for(let t of [16,20]){link('S',1,10,t,3,t-2);box(2,t-3,2,2,'u')}stamp(18,15,' u/ tt/uu/ t')}
        if(kind==='lab'){for(let x of [15,18,21])for(let t of [12,15,18])box(x,t,2,2,'v');box(9,6,1,7,'S');box(8,5,3,2,'u')}
        if(tri){barrel(1,7,10);barrel(3,11,9);barrel(6,15,9);box(14,10,6,6,'M');lens(15,7);box(18,2,1,4,'S')}
        if(kind==='one'){ellipse(14,13,6,6,'M');ellipse(14,13,5,5,'v');ellipse(14,13,3,3,'r');ellipse(13,12,2,2,'x');put(13,11,'w')}
        if(cargo){shell(9,6,16,7);box(10,7,14,4,'M');box(12,5,11,4,'S');stamp(16,10,' r   x/ xxrr/   r/  k');stamp(12,16,'gJJgJJgJJg/ JJgJJgJJg')}
    },13)
}
for(const [id,ramp,kind] of [
    ['manhack','WbSMv','blade'],['eyebot','cWSMv','lens'],['EMP_hack','utIsv','emp'],
    ['c4_hack','GyriZ','charge'],['flashbang_hack','cwWSM','flash'],['gasbomb_hack','lfLqh','gas'],
    ['grenade_hack','GHLqB','frag'],['mininuke_hack','gaJiv','atom']
]){
    create(id,ramp,()=>{
        for(let x of [7,24])for(let y of [9,20]){
            link('4',2,x-1,y+1,15,15);link('2',1,x,y+1,15,15);
            box(x-5,y,11,1,'s');box(x-3,y-1,7,1,'b');box(x-1,y,3,3,'M');box(x-1,y,3,1,'1')
        }
        shell(10,11,12,9);lens(12,13,kind!=='lens');
        if(kind==='blade'){
            stamp(5,9,'                   b/                  W/      M          b/   b  MM       MM/  b  MM/ b MMM/ bMM/ bM/ bb/ b   MMM/      MMM/       b/      b');box(9,16,6,1,'m');
            link('b',1,18,19,23,21,29,17);link('u',1,21,21,26,20)
        }else if(kind==='lens'){ellipse(14,16,6,6,'M');ellipse(14,16,5,5,'v');ellipse(14,16,4,4,'s');ellipse(14,16,3,3,'Z');box(12,13,3,2,'u')}
        else {
            // Read the exposed payload by shape first. Keep the rotors and
            // sensor housing common to the small drone chassis.
            if(kind==='gas'){
                for(let x of [11,17]){
                    shell(x,16,5,8);
                    box(x+1,17,2,6,'2');
                    box(x+1,15,3,2,'M');
                }
                box(15,22,3,2,'h');
            }else if(kind==='frag'){
                shell(13,17,7,3);
                ellipse(16,22,5,4,'5');
                ellipse(16,21,4,3,'3');
                box(13,21,7,1,'2');
                box(16,18,1,6,'4');
                box(13,23,6,1,'4');
            }else if(kind==='flash'){
                shell(11,17,10,7);
                box(12,18,8,4,'Z');
                box(13,19,6,2,'w');
                box(13,19,2,1,'c');
            }else{
                shell(12,17,8,kind==='atom'?10:8);
                box(13,19,6,2,'3');
                box(14,22,4,1,'4');
                if(kind==='atom')stamp(13,19,'ZgggZ/ZZgZZ/ggZgg/ggZgg/gZZZg');
                if(kind==='emp')stamp(14,18,'  u/ uu/uttu/  t/ u');
                if(kind==='charge')stamp(13,18,'gg rr/gg rr/gg rr/gg rr');
            }
        }
    })
}
for(let [id,ramp,kind] of [
    ['turret_light','WbSMv','light'],['turret_mini','WSMvZ','mini'],['robofac_turret_light','utSMv','light'],
    ['turret_medium','bfLqh','medium'],['turret_longrange','flLqh','long'],['turret_antimateriel','GLqhv','heavy'],
    ['turret_mark19','GHLqh','grenade'],['laserturret','wcWSM','laser'],['turret','GYUqX','improv'],
    ['turret_rifle','bLqhv','remote'],['turret_bmg','fLqhv','remoteHeavy'],['crows_m240','GHLqh','remote']
]){
    beast(id,ramp,()=>{
        const mini=kind==='mini'||kind==='improv',remote=kind.startsWith('remote'),height=mini?16:remote?9:11;
        if(remote){shell(9,21,17,7);shell(13,13,10,10);box(12,20,11,2,'4')}
        else for(let [u,v] of [[5,26],[16,28],[25,26]]){
            link('4',2,16,20,u,v);link('2',1,16,20,u,v);box(u-2,v,5,2,'v')
        }
        shell(mini?13:10,19,mini?8:14,4);box(15,height+2,5,21-height,'4');
        shell(13,height,mini?10:13,mini?5:8);
        lens(15,height+1);
        if(!mini)box(22,5,1,11,'S');
        const thick=['heavy','remoteHeavy','grenade','laser'].includes(kind);
        barrel(mini?6:kind==='light'?5:2,height+3,mini?12:17,thick?3:2);
        if(thick){box(8,height+2,6,4,'M');box(9,height+2,4,1,'S');box(8,height+5,6,1,'Z')}
        if(kind==='laser'){box(5,height+3,8,2,'u');box(3,height+2,3,4,'t');box(18,height-2,5,2,'t')}
        if(kind==='long'){shell(11,8,9,4);box(10,9,2,2,'t')}
        if(kind==='grenade')shell(12,16,8,5);
        if(remote){shell(20,5,7,6);lens(20,6);box(12,15,3,5,'A')}
        if(kind==='improv')link('J',1,17,20,22,21,24,16);
    },12);
}
for(let [id,ramp,kind] of [
 ['grocerybot','wcWbS','grocer'],['grocerybot_haywire','WSMvs','haywire'],['grocerybot_busted','WSMvZ','busted'],
 ['nursebot','wcWbM','nurse'],['nursebot_defective','cWSMv','defective'],
 ['security_android','butMv','security'],['broken_cyborg','WSMvZ','broken'],['prototype_cyborg','bSMvZ','proto']
]){
    create(id,ramp,()=>{
        const medical=kind==='nurse'||kind==='defective',cyborg=['proto','broken'].includes(kind);
        for(const dir of [-1,1]){
            const x=15+dir*3,u=15+dir*7;
            link('4',3,x,18,u,23,u-1,27);link('2',1,x,18,u,23,u-1,27);
            shell(u-2,26,5,3);
            if(kind!=='busted'||dir>0){link('4',2,u,11,u+dir*2,16,u+dir*3,19);link('2',1,u,11,u+dir*2,16,u+dir*3,19);box(u+dir*3-1,18,3,3,'3')}
            if(medical){link('3',2,u,10,u+dir*5,12,u+dir*6,7);box(u+dir*6,6,2,3,'1')}
        }
        shell(10,9,12,12);shell(11,2,9,8);
        if(cyborg){
            stamp(10,2,'   yBB/  eHHHJ/ eHnHHJ/ kkkHHJ/  HHAJJ/   kJJ/   HJ');
            lens(13,5);link('r',1,17,6,22,9,19,15);
            if(kind==='broken'){link('a',1,9,10,6,14,7,19);stamp(12,12,'ZZZZZZ/ZgrZZZ/ZyrZrZ/ZZZZZZ/ MMvMv')}
        }else if(kind==='security'){lens(11,5);barrel(2,15,14);box(19,3,1,5,'M');shell(16,10,7,5)}
        else{
            stamp(12,4,' Z  Z/      /Z   Z/ ZZZ');
            if(medical){box(12,10,8,7,'h');box(13,12,6,2,'w');box(15,10,2,6,'w');if(kind==='defective')lens(12,4)}
            else{shell(6,14,11,7);for(let x of [7,10,13])box(x,15,2,3,'s');box(7,13,8,1,'m');if(kind==='haywire'){box(12,4,2,1,'x');link('r',1,20,13,23,11,23,16);link('a',1,6,19,4,21,5,24)}}
        }
    },{standing:true})
}
for(let [id,ramp] of [['hazmatbot','lfLqh'],['hazmatbot_haywire','GYLqX']]){
    beast(id,ramp,()=>{
        treads(7,22,18,6);shell(9,9,15,14);shell(12,4,9,6);lens(12,6,id!=='hazmatbot');
        link('M',2,11,12,5,14,6,24);link('b',1,11,12,5,14,6,24);box(3,25,6,2,'S');box(3,27,6,2,'B');
        box(22,9,5,13,'M');box(23,10,3,10,'t');box(23,16,3,1,'u');
        stamp(12,13,'YgggggY/gZZgZZg/gZgggZg/gggZggg/gZZgZZg/gZZgZZg/YgggggY')
    },12);
}
beast('molebot','bSMvZ',()=>{
    for(let i=6;i>=0;i--){let x=6+3*i,y=14+Math.round(8*Math.sin(i/4));node(x,y,4,4);box(x,y-3,1,7,'5');put(x+1,y-2,'u')}
    stamp(1,8,'    W/   bSS/  bSMSM/ SSMvSMM/SMSMvSMvS/ MMvMvvM/  MvMvM/   MvM');lens(5,15)
},12);
beast('chickenbot','GYUqv',()=>{
    for(let x of [9,20]){
        link('5',3,x,13,x+4,19,x-1,26);link('2',1,x,13,x+4,19,x-1,26);
        shell(x+2,17,5,5);shell(x-3,26,8,3)
    }
    shell(9,4,18,12);shell(16,1,8,6);lens(10,5);
    barrel(2,8,15);barrel(4,12,13,3);shell(19,8,10,8);stamp(20,10,'kkMkkMk/krMkrMk/kkkkkkk/krMkrMk');
},13);


// Marshes, rivers, groundwater. The tail rattle is kept away from the eye.
for(const [id,ramp] of [['frog_giant','Glmpq'],['frog','lfLqh']]){
    const tiny=id==='frog';
    beast(id,ramp,()=>{
        if(tiny){
            stamp(8,20,'    12   22/   1gk22234/  1122233334/  23433443344/   111244444/    2234434/    234  34/   12  223/  1 1   3 3');
        }else{
            ellipse(17,19,11,8,'4');ellipse(16,17,10,7,'3');
            node(21,20,6,6);link('3',3,24,21,17,25,25,26);
            stamp(2,9,'      1122   122/     122223 12233/    12ggk2232gk23/    2ggkk223ggk33/   122gg23332g333/  1222233333333333/ 12222333333333444/12222223333344444/2344444444445555/ 11111111112233/  1122222233334/    2222223334/      2233344');
            stamp(10,19,'    23334/    2334/    2344/   1234/   2344/  1234/  234/ 1234/123/1 12');
            stamp(3,23,'  234/  334/ 234/ 34/1232/1 1 2');
            for(let [x,y] of [[17,13],[20,15],[23,14],[25,17],[22,21],[24,20]])stamp(x,y,'23/4');
        }
    },tiny?8:13)
}
for(const [id,ramp] of [['rattlesnake','GYHUB'],['sewer_snake','wgAJB'],['rattlesnake_giant','GYAUX'],['shadow_snake','SMvZk']]){
    const giant=id==='rattlesnake_giant',raised=giant||id==='shadow_snake';
    beast(id,ramp,()=>{
        const y=raised?6:12;
        link('4',3,18,24,25,20,26,15);
        if(id.startsWith('rattle'))stamp(24,10,'   1/   2/  111/  333/ 1222/ 3344/ 1222/ 3344/  44');
        else link('3',2,25,21,26,15,29,13);
        ellipse(15,24,giant?12:10,5,'4');ellipse(15,23,giant?11:9,4,'3');ellipse(15,22,8,2,'5');
        link('4',giant?6:4,14,22,15,18,12,y,7,y);
        link('3',giant?4:3,14,22,15,18,12,y,7,y);
        link('2',1,14,21,15,18,12,y,7,y);
        stamp(3,y-2,'   122222/  12223334/ 12wk33334/123333344/ 4444444/  112233');
        stamp(7,22,'  11223444/ 12233333331122/ 334433333333334/ 444444444444444/  12222222222333');
        for(let x of [10,14,18,22])stamp(x,23,' 4/454/ 4');
        for(let k=0;k<(raised?3:2);k++)stamp(13+k,y+2+k*3,' 4/454/ 4');
        if(id!=='sewer_snake')stamp(1,y+2,'r  / rr/r');
        if(giant)stamp(3,y+2,' W  W/ W  W');
    },11)
}
for(let [id,ramp] of [['sludge_crawler','bSMvZ'],['slug_giant','GYEUB'],['slug','FHRUB']]){
    const small=id==='slug',slime=id==='sludge_crawler',y=small?23:16;
    beast(id,ramp,()=>{
        const d=small?3:7;
        link('4',d,9,y-1,10,27-d,19,27-d,22,27-d);
        link('3',d-1,8,y-1,9,26-d,16,25-d,21,26-d);
        link('2',1,8,y-2,12,24-d,17,23-d,22,24-d);
        link('3',small?1:2,9,y,6,y-6);link('3',small?1:2,11,y,13,y-6);
        for(let x of [6,13]){ellipse(x,y-6,small?1:2,small?1:2,'3');put(x,y-6,'1')}
        if(!small){
            stamp(4,14,'   12223334/ 1222333334/12333333444/344444444/ 5 55555/  44444/  34444/  234/  34');
            link('2',2,9,25,23,25,28,26);link('4',1,7,27,29,27);
            if(slime){link('b',1,14,18,21,17,25,19);link('4',1,22,21,23,14);ellipse(23,13,2,2,'3');put(23,13,'u')}
            else {for(let [x,z] of [[12,17],[14,22],[17,18],[18,21],[22,19],[24,23]])stamp(x,z,'45/5');stamp(5,18,' W  W/ W  W/ m/ m/  / m')}
        }
    },small?8:12);
}
for(let [id,ramp,kind] of [['giant_crayfish','garnK','red'],['razorclaw','ePTVi','razor'],['alpha_razorclaw','GFYni','alpha']]){
    beast(id,ramp,()=>{
        for(let x of [12,16,20]){leg(x,18,x+2,23,x,28);leg(x,18,x+4,22,x+5,26)}
        for(let i=3;i>=0;i--){node(17+3*i,17-i,3,5);box(17+3*i,15-i,1,4,'4')}
        stamp(25,6,'  22/  222 2/223332/ 2333/  334/   4');
        node(13,16,6,6);
        link('2',1,10,11,5,7,2,7);link('2',1,12,10,11,5,8,2);
        stamp(8,10,'   k    k/  wk   wk/   3   3/  223333/ 2333344/ 4444444/  3 3');
        link('4',3,9,14,5,14,4,11);link('3',2,9,14,5,14,4,11);
        stamp(1,6,' 1    2/ 12  23/ 22  33/ 233334/  3334/  444');
        link('4',3,15,18,12,22,7,21);
        stamp(1,17,'  11222/ 1222334/  3333344/     3444/  223334/ 133344/  444');
        if(kind!=='red'){stamp(7,18,'  2222/ 123333/ 233444/ 33444/ 4444');stamp(1,17,'W/ WW/  W/   W/  W/ W');}
        if(kind==='alpha')stamp(13,4,'   g   g/g  ag ga/aggajagj/aaaaajj/ ajjjjj');
    },13)
}
beast('gator','lfLqh',()=>{
    link('4',4,20,19,26,16,27,10);link('3',2,20,18,26,16,28,9,26,7);
    for(let [x,z] of [[10,20],[21,19]]){leg(x,z,x+3,22,x+1,27,'4',2);box(x,27,4,1,'2')}
    ellipse(17,19,10,5,'4');ellipse(17,18,10,4,'3');
    for(let x=12;x<26;x+=3)stamp(x,13,' 2/ 23/233/ 34');
    stamp(1,14,'      12222/     12gk234/    122223334/ 12222233334/12223333444/34444444444/ w w w w w/  11122223/   444444');
},13);

// Fish vary in body depth, tail fork and marking. Small sunfish and common
// trout stay visibly below the size of larger predators and mutant fish.
function fish(id,ramp,size,kind){
    create(id,ramp,()=>{
        const y=18,x=14,round=['sun','gill','carp','spotted','mutant'].includes(kind),
          w=[5,6,8,10,11][size],h=(round?4:2)+Math.ceil(size/2),
          start=x-w,tail=x+w-1;
        if(kind!=='cat')stamp(x-1,y-h-2,'   3/  23/ 2234/22234');
        else link('2',1,x-1,y-h,x+2,y-h-2,x+3,y-h);
        for(let t=0;t<(size>2?6:4);t++){
            let top=Math.floor(t*0.8)+1;box(tail+t,y-top,1,top*2+1,'3');put(tail+t,y-top,'2');put(tail+t,y+top,'4');
            if(t>1)box(tail+t,y-Math.floor(t/3),1,Math.floor(t/3)*2+1,'4');
        }
        ellipse(x,y,w,h,'4');ellipse(x,y-1,w,h-1,'3');ellipse(x,y-1,w-2,Math.max(1,h-2),'2');
        box(start+2,y+1,w*2-4,1,'1');box(start+5,y+2,Math.max(1,w-3),1,'2');
        if(kind==='spots'||kind==='stripe'||kind==='salmon'||kind==='spotted'){
            for(let k=start+4;k<tail-1;k+=3)put(k,y-2+(k%2),'5');
            if(kind==='stripe')box(start+3,y,w*2-6,1,'y');
            if(kind==='salmon')box(start+4,y-1,w*2-7,1,'r')
        }
        if(kind==='bars'||kind==='sun'||kind==='gill')for(let k=start+4;k<tail;k+=3)box(k,y-h+2,1,h-1,'4');
        if(kind==='bass')box(start+4,y,w*2-6,1,'4');
        if(kind==='gill')box(start+4,y-1,2,3,'s');
        if(kind==='carp'||kind==='mutant')for(let i=1;i<=3;i++)for(let k=start+3;k<tail-1;k+=3)put(k+i%2,y-i,'1');
        if(kind==='cat'){link('2',1,start,y,start-2,y+1,start-2,y+4);link('1',1,start+2,y+1,start+1,y+2,start+2,y+4)}
        if(kind==='pickerel'){box(start-2,y,4,2,'4');box(start-1,y,3,1,'2')}
        if(kind==='bowfin')box(start+4,y-h,w+2,2,'4');
        if(kind==='three'){stamp(start+1,y-3,'wk wk wk/kk kk kk');box(start,y+1,4,1,'k')}
        else{stamp(start+1,y-1,'wk/kk');put(start,y+1,'5')}
        if(['mutant','mutated','sewer'].includes(kind)){stamp(start-1,y,'kkk/wwwwww/ kkkkk/ www');box(start+1,y-2,2,1,'x')}
        if(kind==='shark'){stamp(10,y-h-5,'    3/   33/  233/ 2333/ 23334/233334');stamp(start,y,' kkxxk/  kkkkw/ wwwwww/ kkkkk');}
        if(size>=2)stamp(12,y+2,' 22/  33/   4')
    })
}
for(const [suffix,ramp,size,kind] of [
 ['tiny','bWSMv',0,'plain'],['small','WbSsM',1,'plain'],['medium','cWtMv',2,'plain'],['large','bWSMv',3,'plain'],['huge','bWSMv',4,'plain'],
 ['trout','wWLMv',2,'spots'],['brown_trout','GHAUB',2,'spots'],['brook_trout','GNLqX',1,'spots'],['lake_trout','WGSMv',3,'spots'],['rainbow_trout','cWSIs',2,'stripe'],['steelhead_trout','wWbSM',3,'stripe'],
 ['salmon','bWyiv',4,'salmon'],['kokanee_salmon','Weyni',2,'salmon'],['chinook_salmon','bWSMv',4,'spots'],['coho_salmon','wPyVi',3,'salmon'],
 ['whitefish','wcWSM',2,'plain'],['lbass','GfLqh',2,'bass'],['sbass','GYLUB',1,'bass'],['pbass','GlLqX',2,'bars'],['white_bass','wWbSM',0,'bass'],
 ['perch','gYJqX',1,'bars'],['walleye','GfLUB',2,'spots'],['sunfish','GfLqh',0,'sun'],['pumpkinseed','gNJIq',0,'sun'],
 ['bluegill','gtIsq',1,'gill'],['redbreast','ejrUB',0,'sun'],['green_sunfish','lmpqh',0,'sun'],
 ['longear_sunfish','gYJIq',0,'gill'],['redear_sunfish','GjrLq',0,'gill'],['rock_bass','GHRUB',0,'spotted'],
 ['calico_bass','GWLMv',2,'spotted'],['warmouth','GNLUB',1,'sun'],['bullhead','GHUoX',1,'cat'],
 ['channel_catfish','bSMvZ',3,'cat'],['white_catfish','wWbSM',0,'cat'],['pickerel','GfLqh',0,'pickerel'],
 ['white_sucker','wcWSM',1,'plain'],['carp','GHEUB',2,'carp'],['grass_carp','GHfLq',4,'carp'],
 ['bowfin','bWLqh',3,'bowfin'],['fallfish','bWSMv',1,'spots'],['blinky','gOJKi',2,'three']
])fish('fish_'+suffix,ramp,size,kind);
fish('sewer_fish','gmlqh',3,'sewer');fish('mutant_carp','leTqh',4,'mutant');
fish('mutant_salmon','ePTni',4,'mutated');fish('zhark','lfqhv',4,'shark');
create('fish_eel','bSMvZ',()=>{
    link('4',3,4,16,10,14,15,20,20,21,25,17,27,11);link('2',1,4,16,10,14,15,20,20,21,25,17,27,11);
    stamp(2,14,' 122334/12k3334/233444/44445');
});
for(let [name,ramp] of [['lobster','gxrii'],['crayfish','GyrnB']]){
    create('fish_'+name,ramp,()=>{
        const n=name==='lobster'?2:1;node(15,18,3+n,3+n);
        link('2',2,14,17,9,14,7,14);link('3',2,14,19,9,22,7,22);
        stamp(4,11,'  12/ 2234/  234/23334/ 344');
        stamp(4,20,' 344/23334/  234/ 2234/  12');
        for(let x of [18,21,24])node(x,18,n+1,n+1);
        stamp(25,15,' 2/ 23/2334/2334/ 334/  3');box(11,16,2,1,'k');box(11,20,2,1,'k')
    });
}
// Slimes and fungal growths are intentionally discrete creatures. No terrain
// stain, tile tint or ambient illumination is part of the sprite.
for(const [id,ramp,size] of [
 ['blob_small','SMvZk',5],['blob','SMvZk',9],['blob_large','SMvZk',13],
 ['blob_brain','TPVZk',12],['gelatin','wcWSM',11],['blob_carpet','SMvZk',12],['shoggoth','PTVvZ',13]
]){
    beast(id,ramp,()=>{
        const flat=id==='blob_carpet',height=flat?4:size+2;
        ellipse(16,28-height/2,size,Math.floor(height/2),'4');ellipse(15,26-height/2,size-1,Math.floor(height/2),'3');
        for(let i=-size;i<=size;i+=4)node(16+i,25-(i%3),Math.max(2,Math.floor(size/4)),2);
        if(!flat){
            node(14,26-height/2,Math.floor(size*.8),Math.floor(height*.55));
            if(size>8)node(20,23-height/2,Math.floor(size*.5),Math.floor(height*.53));
            stamp(12,26-height,'   1/ 12/ 2');
        }
        if(id==='blob_brain'){ellipse(16,12,7,5,'V');stamp(10,9,'  PePPyeP/ PTeTPPTTT/PPTPTPyyTP/ PTPPeTTyT/  TTTTTTT')}
        if(id==='shoggoth'){
            link('3',2,6,24,3,15,7,9,5,6);link('2',1,25,23,29,13,26,8,29,6);
            for(let [x,y] of [[7,17],[16,15],[22,20],[18,9],[26,21],[11,24],[6,9]])stamp(x,y,'eeH/ekH/ y');
        }
    },Math.min(13,size+1))
}
for(let [id,ramp,kind] of [
 ['fungaloid','wcWbS','normal'],['fungaloid_young','cWbSM','young'],['fungaloid_seeder','wcuts','seed'],
 ['fungaloid_queen','wPTVI','queen'],['fungaloid_tower','wcWSM','tower'],
 ['fungal_blossom','cuIbS','flower'],['fungal_wall','wcWSM','wall'],['fungal_hedgerow','cWbSM','hedge'],
 ['fungal_tendril','wcWSM','tendril'],['spore','wcWbM','spore']
]){
    const young=kind==='young',tower=kind==='tower'||kind==='queen',low=kind==='wall'||kind==='hedge';
    create(id,ramp,()=>{
        if(kind==='spore'){node(15,17,3,3);for(let [x,y] of [[13,11],[9,18],[19,13],[20,21],[12,23]])box(x,y,2,1,'2');return}
        for(let k=-1;k<=1;k++)link('4',2,15,24,15+k*5,26,15+k*8,28);
        if(low){for(let i of [-8,0,8]){node(16+i,21,6,6);if(kind==='wall')link('3',4,14+i,11,15+i,19);bloom(11+i,kind==='wall'?7:14)}return}
        const y=young?15:tower?4:9;
        link('4',tower?9:5,13,y,14,17,13,tower?19:22);link('3',3,13,y,14,17,13,23);link('2',1,13,y,14,17,13,23);
        if(kind==='tendril'){link('3',2,14,16,12,10,6,7,9,5);return}
        if(young||tower){link('2',1,14,22,6,19,4,12,7,9);link('3',2,17,21,24,18,26,10,23,8)}
        if(!young){ellipse(16,y+3,11,5,'4');ellipse(16,y+2,10,4,'2');bloom(6,y-1);bloom(15,y-2)}
        bloom(10,y-1);
        if(kind==='seed'||kind==='flower')for(let [x,v] of [[5,14],[23,9],[15,6],[21,14],[10,10]])node(x,v,3,4);
        if(kind==='queen'){bloom(9,11);bloom(16,16);box(13,10,2,6,'P')}
    },{foot:kind==='spore'?0:11})
}

// Larger nether creatures. The triangular sensory head and scalloped wings
// stay constant, with claws, armour and tools distinguishing the castes.
for(let [id,ramp,kind] of [
 ['mi_go','ePyVi','plain'],['mi_go_scout','Fyjni','scout'],['mi_go_guard','ePTVi','guard'],
 ['mi_go_slaver','eHyni','slaver'],['mi_go_surgeon','gyrni','surgeon'],['mi_go_myrmidon','wWSMv','giant']
]){
    const large=kind==='giant'||kind==='guard',small=kind==='scout';
    beast(id,ramp,()=>{
        for(let x of [11,16,20]){leg(x,18,x+3,22,x,28,'4',2);put(x-1,29,'2')}
        for(let i=0;i<9;i++){
            let y=12-i/2;
            box(20+i,y,1,9-i%3*2,'4');box(20+i,y+1,1,6-i%3,'3');
            if(i%3===0)box(20+i,y,1,8,'2');put(20+i,y,'1')
        }
        node(17,15,large?8:small?4:6,large?9:7);
        for(let x of [1,4,7,10,13])link('2',1,12,10,x,4+(x%4),x+2,1+(x%4));
        stamp(5,4,'      11/     1223/    122334/   12233344/  1223334445/ 12233444445/122333434445/ 3443444445/ 3 4434 445/ 3  4 4 4');
        for(let k=0;k<3;k++){
            const y=11+4*k;leg(15,y,9-k,y+1,4+k,y+3,'4',2);
            stamp(3+k,y+1,'1/22/ 22/ 2/1')
        }
        if(large){carapace(15,7);carapace(15,13);if(kind==='giant')carapace(21,11)}
        if(kind==='slaver')link('Y',1,15,16,6,17,2,20,3,25,6,26,8,23);
        if(kind==='surgeon')for(let y of [11,14,17,20])link('W',1,10,y,4,y+2,1,y);
        if(small){node(10,14,7,2);box(4,13,4,1,'u')}
    },11)
}
for(let [id,ramp,kind] of [
    ['dementia','bWSMv','scar'],['blank','wcWbS','blank'],['darkman','MvZkk','shade'],
    ['gracke','SMvZk','horn'],['banshee','ePTVD','cry']
]){
    create(id,ramp,()=>{
        trousers('narrow');shambling(kind==='shade');longHands();ellipse(14,7,5,5,'3');
        stamp(10,3,'  11222/ 12223334/122233344/122233344/ 2223334/ 2333444/ 334444/  3444');
        if(kind==='scar'){stamp(10,3,'  ryrr/ HHrHHr/ eHHHrJ/ eHJrJ/  kkHJ/ HJJJ/  HJJ');box(14,11,2,8,'W')}
        if(kind==='shade'){vapor(21,2,'dark');stamp(9,6,'  w  w/ uu  uu/  u  u')}
        if(kind==='cry'){openMouth(8,7);stamp(9,5,' uuukttu/ uutkttu')}
        if(kind==='horn'){link('3',2,11,6,7,4,8,1);link('3',2,17,6,22,4,21,1);stamp(11,6,' rx  x/  r  r')}
    },{standing:true});
}
for(let [id,ramp] of [['kreck','gyrni'],['hound_tindalos','eTyni'],['hound_tindalos_afterimage','TVDvZ']]){
    beast(id,ramp,()=>{
        uprightDog('stub','low','normal','plain');
        for(let x of [13,16,19])stamp(x,14,' 1/ 2/2/ 4/ 4');
        if(id==='kreck')stamp(1,9,'    334443/   xx33444/  34444444/ 334555555/ wwwkwwkk/  444555');
        else{stamp(1,7,'  122222/ 12333344/123334444/333344445/44kk4444/wwkkwwkk/ kkkkkkk/  wkwkwk/  33344');link('2',1,5,8,4,4,1,5);put(1,5,'g')}
    });
}
create('flying_polyp','SMvZk',()=>{
    for(let x of [5,9,13,17,21,25])link('3',2,15,13,x,20,x+3,23+x%4,x+1,27);
    node(16,12,8,7);node(12,10,6,5);node(20,14,6,5);stamp(10,10,'  TT  W/ W  W T/    W/  TT  W/     W');
});
create('hunting_horror','ePTVi',()=>{
    link('4',4,11,12,22,12,26,17,24,23,17,26);link('2',2,10,12,22,12,26,17,24,23,17,26);
    node(10,11,7,5);stamp(4,9,'  3  3/ kk  kk/ 4444555/ wwwkwkw/ kkkkkkk/  wwwwww');
    for(let x of [12,18]){link('4',2,x,14,x-3,18,x-4,20);stamp(x-6,19,' 1122/ 1  2/1    2')}
    for(let x=14;x<26;x++){box(x,4,1,10-x%4,'3');put(x,4,'2')}
});
create('flaming_eye','gaxri',()=>{
    for(let x=5;x<25;x+=3)link('3',2,x,12,x+2,7,x+1,x%8+1);
    node(16,15,11,10);ellipse(15,15,9,6,'w');ellipse(14,15,5,5,'r');ellipse(13,15,3,4,'k');box(11,12,2,2,'w')
});
beast('albino_penguin','wcWbS',()=>{
    ellipse(16,19,8,10,'4');ellipse(14,19,7,9,'1');node(14,8,6,6);
    stamp(3,6,'       222/      1kk2/  ggag222/aaaaa222/  jjjj22');link('3',3,19,12,21,20,25,22);box(8,28,6,2,'a');box(17,28,6,2,'a')
});
for(let [id,ramp,kind] of [['triffid_sprig','lmpqh','tiny'],['triffid_young','lfpqh','young'],['triffid','Glmpq','tree'],['triffid_queen','gLmqi','queen'],['triffid_flower','lmpqh','flower'],['vinebeast','flLqh','tangle'],['creeper_hub','GfLqh','hub'],['creeper_vine','flpqB','vine']]){
    beast(id,ramp,()=>{
        const y=kind==='tiny'?21:kind==='young'?16:kind==='tree'?10:kind==='queen'?7:13;
        for(let x of [4,8,16,23])link('4',2,14,23,x,26,x+3,28);
        if(kind==='tangle'||kind==='hub'||kind==='vine'){
            for(let x=6;x<26;x+=3)link(x%2?'2':'3',2,x+1,25,x-2,20,x+1,12+x%5,x+3,17,x,23);
            if(kind==='hub')node(16,18,5,6);if(kind==='vine')link('3',1,17,22,23,7,29,5);return
        }
        link('4',4,14,y,14,23);link('2',1,14,y,14,23);
        if(kind!=='tiny'){link('3',2,14,18,6,17,3,10,7,6);link('2',1,14,20,22,21,25,15,22,9);put(7,6,'r')}
        for(let [dx,dy] of [[0,-3],[-4,0],[4,0],[-2,3],[2,3]])node(15+dx,y+dy,3,3);
        ellipse(15,y,3,3,'a');ellipse(15,y,2,2,'n');box(14,y,3,1,'k');
        if(kind==='queen'){link('2',2,18,19,26,12,27,4);node(26,6,3,4);put(26,6,'r')}
    },10)
}

// Uncommon predators present in several independent spawn groups.
for(let [id,ramp,tall] of [['bat_vampire_mutant','eyniZ',false],['mothman','SMvZk',true]]){
    create(id,ramp,()=>{
        for(let side of [-1,1]){
            for(let i=0;i<13;i++){
                const x=15+side*(3+i),y=12-Math.floor(i*0.7);
                const h=tall?10:7+Math.floor(i/4)-Math.round(Math.abs(3*Math.sin(i/2)));
                box(x,y,1,h,'4');box(x,y,1,h-2,'3');put(x,y,'2');
                if(i%5===1)box(x,y,1,h,'2');
                if(tall){box(x,y+11,1,6,'4');box(x,y+12,1,3,'3')}
            }
            if(tall){link('3',1,15,18,15+4*side,22,15+3*side,27);link('2',1,15,7,15+3*side,3,15+6*side,2)}
        }
        node(15,14,4,tall?8:5);
        if(tall)stamp(12,6,'  222/ 23333/ 34444/ xx4xx/ 44444/  555');
        else{stamp(11,7,'2      2/23    32/23333332/ 3k33k3/ 3x33x3/  4444/  w  w/  w  w');stamp(12,18,' 33 33/ 34 34/  4 4')}
    })
}
beast('yugg','wcWSM',()=>{
    for(let i=0;i<6;i++){const x=18+Math.round(Math.sin(i*.6)*4),y=24-3*i;node(x,y,7,4);box(x-4,y,8,1,'2')}
    node(11,9,10,6);ellipse(10,11,8,4,'i');ellipse(10,11,7,3,'y');ellipse(10,11,5,2,'n');
    for(let x of [4,7,12,15])stamp(x,9,'wW/wW/W');
    link('t',1,5,13,5,18,6,19);put(6,21,'u')
},13);
create('twisted_body','eHyin',()=>{
    link('4',3,16,17,20,22,27,20,24,28);link('3',2,16,17,20,22,27,20,24,28);
    link('3',3,14,16,8,24,15,26,9,28);node(15,15,5,6);link('3',3,15,12,10,5,6,8);node(8,10,4,4);
    stamp(5,8,'kk  k/  kk/ kk k/  i/ kk');
    link('2',2,12,13,6,17,1,15,3,23);link('2',2,17,12,23,6,21,3,28,5);
    for(let i of [0,2,4])link('B',1,7,7,3+i,4,6+i,1);
},{foot:13});
beast('crawler','eHyni',()=>{
    for(let [x,y] of [[6,20],[11,16],[18,15],[23,17],[21,22],[14,22]])node(x,y,5,5);
    for(let x of [4,9,16,21,23]){link('3',2,x,21,x+2,25,x-2,27);box(x-2,28,3,1,'2')}
    stamp(3,16,'  22/ 22333/ 3k3k3/ 34443/ 3kkk4/ 44444');
    stamp(13,15,'  33kk/ 34kk/ 3k  k/  444');link('2',2,20,13,22,8,17,5)
},13);
create('gas_zombie','SMvZi',()=>{
    trousers('narrow');node(17,15,11,11);face(6,4);stamp(5,7,'   vvMM/  kxxkkS/ vvvvvv/  kkkii/ iggggi/ ixrrni');
    stamp(1,6,' g/ a g/ xag/ xxgag/ xxaggga/  xxaaag/    xxrr');
    stamp(17,9,'  rs  n/ rnnnsn/  nin/   n/   n');
    vapor(19,1,'ash');link('4',4,21,12,25,17,23,21);link('3',2,22,12,25,17,23,21);
},{standing:true,swap:ashSkin});


// Normal death creates corpse_mon_* which would otherwise resolve to the
// general corpse tile. No live eyes, weapons, fresh blood pools, loot or
// severity marker baked in. The renderer and game supply those separately.
function bodies(rows,draw){
    for(const [names,ramp,form] of rows){
        const ids=names.split(' ').map(n=>'corpse_mon_'+n);
        create(ids,ramp,()=>{draw(form);shadow(13,24)});
    }
}
bodies([
    ['zombie zombie_brainless zombie_crawler zombie_tough zombie_swimmer zombie_ears','butsv','plain'],
    ['zombie_cop zombie_swat zombie_labsecurity zombie_resort_bouncer','bSMvZ','coat'],
    ['zombie_hazmat zombie_fireman zombie_technician zombie_foreman','gYAJB','stripe'],
    ['zombie_necro zombie_darkfield zombie_shady zombie_scientist_evolved_possessed','SMvZk','coat'],
    ['zombie_master zombie_runner zombie_resort_dancer','egyJi','plain'],['zombie_static','bSMvZ','blue'],['zombie_prisoner','bSMvZ','prison'],
    ['zombie_soldier zombie_soldier_shieldman zombie_supply_sergeant zombie_military_pilot zombie_soldier_camo_1 zombie_soldier_camo_2 zombie_kevlar_0','bfLqh','combat'],
    ['zombie_soldier_blackops_1 zombie_soldier_blackops_2 zombie_bio_op zombie_bio_op2 zombie_technician_evolved_iron','WSMvZ','combat'],
    ['zombie_survivor zombie_survivor_elite','GYUqX','pack'],
    ['zombie_scientist zombie_scientist_admin zombie_scientist_evolved_igor zombie_scientist_evolved_emp zombie_nurse zombie_surgeon zombie_resort_staff','wcWbM','coat'],
    ['zombie_grabber zombie_grappler zombie_shrieker zombie_screecher','ePTVi','plain'],
    ['zombie_rot zombie_biter zombie_thorny zombie_hunter zombie_predator zombie_radiation_1 zombie_radiation_2','fmLqi','plain'],
    ['zombie_acidic zombie_spitter zombie_corrosive zombie_wretched zombie_soldier_acid_1 zombie_soldier_acid_2','Glmpq','slime'],
    ['zombie_electric zombie_conduit zombie_stormbringer zombie_nullfield zombie_technician_evolved_electric','butsv','blue'],
    ['zombie_scorched zombie_fiend','gaKni','char'],
    ['zombie_winged zombie_brute_winged','ePTVi','wings'],
    ['zombie_fat beekeeper zombie_brood','lmpqi','big'],['crawler','eHyni','big'],
    ['zombie_brute zombie_brute_grappler zombie_brute_frenzy zombie_brute_fragmenting zombie_hulk','lfLqh','big'],
    ['zombie_brute_shocker','cutsh','big'],
    ['zombie_kevlar_1 zombie_kevlar_2 zombie_soldier_acid_3','bfLqh','big'],
    ['zombie_armored zombie_technician_evolved_iron2 zombie_brute_ninja','WSMvZ','big'],
    ['skeleton skeleton_electric skeleton_guardian zombie_skull','wGWbM','bone'],
    ['skeleton_brute skeleton_hulk','wGWbM','mass'],
    ['zombie_fungus boomer_fungus','wcWbS','fungal'],
    ['zombie_child zombie_waif zombie_shriekling zombie_sproglodyte zombie_creepy zombie_child_fungus zombie_anklebiter zombie_child_scorched','GYJni','small'],
    ['zombie_pupa zombie_pupa_decoy zombie_pupa_shady zombie_pupa_decoy_shady zombie_crawler_pupa zombie_crawler_pupa_decoy','PTVDZ','cocoon'],
    ['feral_soldier feral_soldier_rifle feral_soldier_lmg feral_soldier_sniper feral_soldier_shotgun feral_militia feral_survivalist','flLqh','feral'],
    ['feral_labsecurity_9mm feral_labsecurity_flashlight feral_jackboot feral_armored_mace feral_armored_battleaxe','bSMvZ','feral'],
    ['feral_human_axe feral_human_chainsaw feral_human_pipe feral_human_crowbar feral_human_tool feral_prepper','GYJoB','feral'],
    ['feral_scientist_scalpel feral_maid_broom feral_maid_candlestick feral_maid_knife feral_fancy_rapier feral_fancy_rapier_fake feral_fancy_crossbow','wcWbS','feral'],
    ['broken_cyborg prototype_cyborg','bSMvZ','metal'],
    ['chud one_eye mutant_experimental mutant_evolved dementia twisted_body','GHEUB','feral'],['blank','wcWbS','pale'],['gracke','SMvZk','shade'],['banshee','ePTVi','cry']
],form=>{
    const natural=form==='feral'||form==='metal',bones=form==='bone'||form==='mass';
    const big=form==='mass'||form==='big';
    if(form==='small'){
        stamp(6,16,'            233/  22     233  34/ 12233444455   44/ 123334444444455/  mmp333445/ mmppp345/ mpkhh  34/  pph   hh');return;
    }
    link('5',2,17,18,23,14,27,16);link('4',2,18,19,23,21,29,21);
    stamp(17,14,'     33344/   223 3445/  234   4455/ 2344    455/ 34445/ 445544455/   444445555/       555555');
    stamp(7,15,'     11222/    122333344/   12333333445/  122333444445/  233344444455/ 233344444555/ 3344455555/ 445555/  445');
    if(big)node(15,18,9,6);
    if(form==='wings')stamp(9,11,'       TTTTTTT/    TTTVVVVVV/ TVVVVVVVVDD/TTVDVVDVDVD/TVV DD  DD');
    if(form==='prison')for(let i of [11,14,17])link('W',1,i,17,i+2,20);
    if(form==='coat')stamp(12,20,' 2333333344/ 344444445/ 444 44555');
    if(form==='pack')shell(11,12,8,6);
    if(form==='stripe')stamp(11,16,'  gg/   gg/    gg/     gg/      gg');
    if(form==='combat'||form==='metal')shell(12,16,8,6);
    if(form==='cocoon')for(let x=9;x<21;x+=3)link('2',1,x,16,x+2,20);
    if(form==='fungal')bloom(10,12);
    if(form==='slime')stamp(8,17,' lmml/ mmpml/  mpp');
    if(bones){stamp(10,15,'WWWWGGb/ WkWkWkW/ WkWkWkW/  bWbWbW/  WbMbMW');stamp(3,17,'  WWGGW/ GWWbbb/WWkkkbM/WGkkkWM/ GWWbMM/ WkWkW');}
    else if(natural)stamp(3,17,'   BHHU/  BBJYH/ BUBHNN/ BBHAJJ/  EAAX/   EJJ');
    else if(form==='shade'||form==='cry'||form==='pale')node(7,20,4,3);
    else if(form==='char')stamp(3,17,'  YJrnr/ Yrrnnn/ Jnnini/  nkkii/   iii');
    else if(form==='blue')stamp(3,17,'  utttt/ uttsss/ uttsss/  skksv/   tss');
    else stamp(3,17,'   lmmp/  lmmmp/ lmpqhh/ mppkhh/  mppqh/   pph');
    link(bones?'b':'4',2,12,19,15,22,8,24);
    box(6,24,3,1,bones?'W':natural?'H':'p')
});
bodies([
    ['dog dog_beagle dog_bull dog_boxer dog_chihuahua dog_dachshund dog_gshepherd coyote coyote_wolf','GYAJB','hound'],
    ['fox_red','gNJKB','hound'],['dog_auscattle dog_pitbullmix dog_rottweiler','HRMvZ','hound'],
    ['dog_gpyrenees dog_bcollie wolf wolf_mutant_huge fox_gray','wGSMv','hound'],
    ['zombie_dog dog_zombie_cop dog_zombie_rot zolf dog_mutant_mongrel dermatik_incubator_dog','bfLqh','hound'],
    ['dog_skeleton fungal_dog fungal_wolf fungal_coyote','wcWSM','hound'],
    ['cat cat_devon_rex cat_longhair','WSMvZ','cat'],['cat_black cat_void','SMvZk','cat'],
    ['cat_sphynx','eHyni','cat'],['cat_siamese cat_persian cat_calico fungal_cat','wcWbM','cat'],
    ['cat_bengal cat_tabby cat_maine_coon cat_chonker cat_mutant_prism','GYAUB','cat'],
    ['cougar bobcat fungal_cougar zougar','GHJUX','cat'],
    ['bear bear_armored bear_mutant_3headed','HSMvZ','heavy'],
    ['zombear','fmLqh','heavy'],
    ['cow','wcWbZ','cow'],['sheep','wcWMS','wool'],
    ['horse','GNAJX','horse'],['deer','wYAJB','deer'],['moose','GHRUB','moose'],
    ['zow','lfLqh','cow'],['zeer','lfLqh','deer'],['zoose','lfLqh','moose'],
    ['pig','FeHyi','heavy'],['pig_piglet boar_wild_piglet','eHyJU','small'],['boar_wild zombie_pig','HRUBX','heavy'],
    ['sheep_lamb cow_calf','wcWMS','heavy'],['deer_fawn bear_cub beaver beaver_mutant_huge beaver_mutant_avian zombeaver','GYAJU','heavy'],
    ['raccoon opossum groundhog muskrat nakedmolerat_giant','GHRUX','small'],
    ['squirrel squirrel_red chipmunk lemming shrew deer_mouse','GHAUX','tiny'],
    ['black_rat sewer_rat','WSMvZ','tiny'],['mink otter weasel','GRUBX','long'],
    ['rabbit hare','GHEUB','hare'],['bat bat_vampire bat_pup bat_vampire_mutant','SMvZk','wings'],
    ['dog_pup dog_gshepherd_pup dog_beagle_pup dog_bcollie_pup dog_dachshund_pup dog_boxer_pup dog_pitbullmix_pup dog_rottweiler_pup dog_auscattle_pup dog_gpyrenees_pup dog_chihuahua_pup','GYAJB','small'],
    ['cat_kitten cat_longhair_kitten cat_maine_coon_kitten cat_siamese_kitten cat_persian_kitten cat_tabby_kitten cat_bengal_kitten cat_calico_kitten cat_black_kitten cat_devon_rex_kitten cat_sphynx_kitten cat_chonker_kitten cat_void_kitten cat_mutant_kitten_prism','WSMvZ','small'],
    ['crow','SMvZk','bird'],['grouse pheasant cockatrice turkey','GHEUB','bird'],
    ['chicken duck goose_canadian albino_penguin','wcWbM','bird'],
    ['chicken_chick goose_canadian_chick duck_chick crow_chick pheasant_chick grouse_chick turkey_chick cockatrice_chick','GHEUB','tiny']
],form=>{
    if(form==='bird'||form==='wings'){
        node(15,20,7,4);
        stamp(5,17,'    12223/ 112223344/12222334444444444/33445555555544444444/ gg 345 544 44444444/       455  455 4455');
        if(form==='wings')stamp(13,15,' 22334/  2333444/   3344444/   44 55555');
        else stamp(12,14,'  A A/ EEE/   E/  E');
        return;
    }
    if(['tiny','small','hare'].includes(form)){
        node(16,21,form==='tiny'?4:6,3);
        stamp(8,20,'  22/ 1233/ 34344/  444  44');
        if(form==='hare')stamp(7,17,'  112222/  12334444/ 2334');
        if(form==='tiny')link('4',1,18,22,24,23,26,21);
        return;
    }
    if(form==='long'){node(14,21,7,3);stamp(5,20,' 2233/12334/23444/ 444');link('4',1,20,20,26,22,27,21);return}
    const hoof=['cow','wool','horse','deer','moose'].includes(form);
    const large=form==='heavy'||hoof;
    node(16,19,large?10:8,large?6:4);
    stamp(3,17,'    22    2/   1223334/  12333344/1222344444/334444555/444555');
    if(hoof){
        link('4',2,12,21,8,24,11,26);
        link('4',2,20,21,25,24,23,25);
    }
    if(form==='cow'){
        stamp(6,15,' W  W/  bb/  bb');
        stamp(13,15,' 55        55/5555       555/ 5555     5555/   55     555');
    }
    if(form==='wool'){
        for (const [x,y] of [[11,18],[15,16],[19,16],[22,18]]){
            ellipse(x,y,4,3,'2');
            ellipse(x-1,y-1,2,2,'1');
        }
        stamp(6,17,'  3444/444455/  445');
    }
    if(form==='horse'){
        stamp(6,14,'    444/   4455/  444455/  44555');
        link('4',2,23,17,27,18,29,22);
        stamp(4,19,'  233/ 2334/23344/344');
    }
    if(form==='deer'){
        link('2',1,10,18,6,14,4,14);
        link('2',1,7,15,8,12);
        link('1',1,8,17,5,18,2,17);
        stamp(23,16,'w w/ ww');
    }
    if(form==='moose'){
        stamp(3,12,'  w  ww/ w bww/wwwwww/bbwwbb/ bbw/   bb/    bb');
        stamp(3,19,'  334/ 3344/33445/4445');
    }
    if(!hoof){link('4',2,12,20,16,23,10,24);link('3',1,19,20,22,23,18,24)}
    if(form==='cat'){stamp(3,15,'    2   2/   23  23/  1233334/ 12223334/ 3344444/1111445/  444');link('2',1,19,19,22,20,23,22)}
    if(form==='cat'||form==='hound')link('4',1,23,20,27,20,28,17,26,16);
});

bodies([
    ['ant ant_soldier ant_queen','garnK','ant'],['ant_acid ant_acid_queen ant_acid_soldier ant_fungus','GlmqB','ant'],
    ['centipede_small centipede_giant centipede_mom','GfLqX','centipede'],
    ['spider_cellar_giant spider_trapdoor_giant spider_widow_giant spider_fungus dermatik_incubator_spider spider_jumping_giant spider_web spider_wolf_giant','bSMvZ','spider'],
    ['spider_jumping spider_trapdoor spider_widow spider_wolf spider_cellar_giant_s spider_web_s spider_widow_giant_s','WSMvZ','tiny'],
    ['giant_cockroach giant_cockroach_nymph pregnant_giant_cockroach','GHAUX','shell'],
    ['dragonfly_naiad locust locust_nymph','GfLqB','shell'],
    ['dragonfly_giant dragonfly_mega dragonfly mosquito_giant mosquito fly','cutsh','wing'],
    ['dermatik dermatik_midwife','gyrni','wing'],
    ['bee wasp wasp_guard wasp_small wasp_small_guard wasp_queen wasp_mega wasp_mega_acid','gYABX','wing'],
    ['ant_larva ant_acid_larva dermatik_larva','wcWSM','slug'],['slug_giant slug','GYHUB','slug'],['yugg','weHyi','slug'],
    ['frog_giant frog','Glmpq','frog'],['rattlesnake sewer_snake rattlesnake_giant','GYHUB','snake'],
    ['giant_crayfish fish_lobster fish_crayfish','garnK','claw'],['razorclaw alpha_razorclaw','ePTVi','claw'],
    ['gator','lfLqh','gator'],
    ['fish_tiny fish_small fish_white_bass fish_fallfish fish_white_sucker fish_pickerel','wWbSM','minnow'],
    ['fish_perch fish_sunfish fish_pumpkinseed fish_bluegill fish_redbreast fish_green_sunfish fish_longear_sunfish fish_redear_sunfish fish_rock_bass fish_warmouth fish_blinky','GfLqh','minnow'],
    ['fish_trout fish_brown_trout fish_brook_trout fish_lake_trout fish_rainbow_trout fish_steelhead_trout fish_medium fish_whitefish','wcWSM','fish'],
    ['fish_salmon fish_kokanee_salmon fish_chinook_salmon fish_coho_salmon mutant_salmon','weHyn','fish'],
    ['fish_lbass fish_sbass fish_pbass fish_walleye fish_calico_bass fish_bowfin fish_carp fish_grass_carp','GfLqB','fish'],
    ['fish_bullhead fish_channel_catfish fish_white_catfish','bSMvZ','catfish'],
    ['fish_large fish_huge fish_muskellunge fish_pike','WbSsM','pike'],
    ['sewer_fish mutant_carp zhark','lfLqh','pike'],['fish_eel','bSMvZ','snake'],
    ['fungaloid fungaloid_young fungaloid_seeder fungaloid_queen fungaloid_tower','wcWSM','spores'],
    ['mi_go mi_go_scout mi_go_slaver mi_go_surgeon','ePTVi','alien'],['mi_go_guard mi_go_myrmidon','wPTVD','alienArmor'],
    ['flaming_eye','gxrni','eye'],['triffid_sprig triffid_young triffid triffid_queen triffid_flower vinebeast','Gflqh','vine']
],form=>{
    if(form==='snake'||form==='slug'||form==='centipede'){
        for(let i=0;i<7;i++){
            const x=6+i*3,y=20+Math.floor(2*Math.sin(i));
            node(x,y,3,form==='slug'?4:2);
            if(form==='centipede')link('2',1,x,y-1,x+1,y-4,x+3,y-4);
        }
        return;
    }
    if(['fish','catfish','pike','minnow'].includes(form)){
        const small=form==='minnow',w=small?5:form==='pike'?11:8;
        ellipse(14,21,w,small?2:4,'4');ellipse(14,20,w,small?2:3,'2');
        box(16-w,19,2*w-4,1,'1');put(16-w,19,'5');
        stamp(13+w,18,'   2/  23/ 233/3344/  34/   4');
        if(form==='catfish')link('3',1,7,20,4,19,3,21);
        if(form==='pike')box(2,20,5,1,'3');
        return;
    }
    if(form==='spores'){link('3',3,8,20,23,21);bloom(4,17);return}
    if(form==='vine'){for(let x of [8,13,17,21])link('3',2,x+3,23,x,20,x+3,17,x+5,19);node(12,21,5,3);return}
    if(form==='eye'){node(16,20,8,5);link('4',1,10,19,16,21,22,19);return}
    if(form==='tiny'){node(16,22,4,2);for(let x of [13,16,19])link('4',1,x,22,x-2,19,x,18);return}
    if(form==='gator'){node(16,21,8,4);stamp(2,19,'   22222/222233333/  333444');link('3',2,21,21,26,20,28,17);return}
    if(form==='frog'){node(14,21,7,4);link('3',2,17,22,23,23,21,19,24,20);box(8,23,6,1,'1');return}
    node(17,21,7,3);node(10,20,4,3);
    for(let x of [11,15,19]){
        link('4',1,x,21,x-2,18,x,15,x+2,16);
        if(form==='spider')link('3',1,x,22,x+2,17,x+5,16);
    }
    if(form==='claw'){node(6,17,4,2);node(7,23,4,2);box(5,23,3,1,'4')}
    if(form==='wing'||form==='alien'){link('s',2,13,20,24,16);link('b',1,13,20,24,16);link('u',1,14,20,24,19)}
    if(form==='alienArmor'){stamp(11,16,'   wwGGG/  GWbbWWb/ GWWMSMSM/ bbMMMSMM/  MMvvvM');link('b',1,13,20,24,16)}
    if(form==='alien')for(let y=18;y<23;y+=2)link('2',1,11,y,6,y-2,3,y);
    if(form==='ant'){link('3',1,9,19,4,16,3,17);box(15,18,1,5,'5')}
    if(form==='shell')box(16,18,6,1,'1');
});

writeFileSync(root+'tiles/entries.json',JSON.stringify(entries,null,2)+'\n');
const cols=12,rows=Math.ceil(sprites.size/cols);
grid=board(cols*36+4,rows*36+4);
for(let y=0;y<grid.length;y++)grid[y].fill(ink);
let s=0;
for(const spr of sprites.values()){
    let x=4+(s%cols)*36,y=4+Math.floor(s/cols)*36;
    for(let v=0;v<32;v++)for(let u=0;u<32;u++){
        let c=spr[v][u];
        grid[y+v][x+u]=c?(c.length===6?c:'182e39'):'28424b';
    }
    s++;
}
save('sample.png',grid,3);
console.log(sprites.size+' images for '+entries.flatMap(v=>v.id).length+' IDs');
