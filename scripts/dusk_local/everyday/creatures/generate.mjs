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
    const ids=[id].flat().map(n=>'mon_'+n),name='wild_'+ids[0].slice(4);
    // Sprite profiles are drawn facing west. The north-up renderer expects
    // an east-facing base frame and mirrors it when the creature turns west.
    grid.forEach(row => row.reverse());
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
dead('rot','FlLqB',()=>{
    trousers();shambling();face(8,4);grab(true);
    // Sallow skin, hanging tatters and blistered shoulders.
    stamp(15,6,['   lmm',' mmnnpm','lmqynmph','pqqpphqhh','qphhqynph','ph  qqpph']);
    stamp(9,7,['kkxxkmp','mpphmph','lppkqnh','mkkiqo','rk']);
    stamp(9,17,['  mppprrpp',' pphphpnnh','ph hqqphh','p   hh h','    h']);
    stamp(18,20,['pqh  p','ph   p','p']);
    stamp(6,13,['nxm','on']);stamp(15,25,['  q    h','  h']);
});
dead('brainless','PTrVD',()=>{
    trousers('narrow');shambling(true);grab(true);
    stamp(9,5,['         ', '   qkr  ph', '  mrrkznph','  przzrhp','  izzzkph','  zkzkhm','  hkiro','  moph','  hh']);
    stamp(15,9,['pkkh','mph','ph']); stamp(10,16,['  22 234','   5 34','    5']);
    // Slack left arm and trailing hand distinguish it from the common zombie.
    stamp(22,15,['35','4','mph','mpp','qph','qh','p']);
});
dead('cop','btsvd',()=>{
    trousers('stride');shambling();face(8,3);grab(true);
    stamp(6,1,['     tttssss','    btggsssvv','    ssaggvvvd','  kkkggkkkddd',' ssssddddddkk']);
    stamp(15,11,['kdkdkbb','vkkddgg','vdvddga','vdvdkkk']);
    stamp(10,19,['dddddggddkkddd','dkdkdggdkkvddd','vv   kk  v  v']);
});
dead('swat','SMvZd',()=>{
    trousers('narrow');shambling();face(9,3);grab(true);
    stamp(8,1,['    bSSMMM','  bSMMvvZvv',' sSMvvvZddZ',' kkkkkkkkdd',' ttuusdkZkd',' vsStsdkZk','  kkkkkZk']);
    stamp(15,11,['  ksssMMM','  kkzzvvv','  kSMvvv','   ddkk']);
    stamp(4,11,['   2333333','  223334455','  2kkkSk445','  2ktusb445','  2kkkkk445','  233334445','  23bcb3445','  233b33445','  233333445','  233344445','  233444445','  334444455','  344444455','   4455555']);
});
dead('soldier','flLqX',()=>{
    trousers('stride');shambling();face(8,3);grab(true);
    stamp(6,1,['      Fffpp','     fLpqhqL','   fLLLpqhqq','   pqphqqhqh','  hhqhqhhhhk','          hh']);
    stamp(14,9,['  pkhhLLR',' kqkLLhhL',' kkqkqhqh','hLRqhLLLh','hqqkqkRkL','qqLhLqhqk','hqhhLqqhh','kqqkqkqhq']);
    stamp(10,18,[' qqqqqqkkkqhhh',' fqqLpqkRqqLqq',' hhhhhhhhhhhhh']);
    stamp(13,21,['khLhh   q','LL       h','p        L']);
    stamp(23,9,['pp','YB','oo','LB']);
});
dead('runner','FGCJR',()=>{
    // Low sprint, high bent knee and trailing sneaker.
    stamp(4,16,['         224444', '      1222344555','    111344453445','   2244455  33445','   24hh      33445',
    '   mmh         qhhp  hph','    ph          hhpphppc','    mp            hhp  sc','   mmp                 ss',
    '    mp                  s','   hhp','  bss',' bttb','bWWb']);
    stamp(8,7,['           1122','        112233333','      1122334444','   11223343445','  2345333345','   3344345','   4344435','   444455','    4445','    445']);
    face(4,4);
    stamp(0,13,['  lmmp',' lmpk p',' mphh  ppp1112','   lmmppp3445','      pphhh']);
    stamp(17,9,['      mmp','  lmmpphhh','llmmpp hh    m','mpph    ppphph','hhh      hpmp','           p']);
    stamp(6,3,['   LLR','  qhqhq',' qhhhhh']);
    stamp(22,11,[' mmph',' mpphhm',' h  mm','    p']);
});
dead('fireman','bgAoB',()=>{
    trousers('narrow');shambling(true);face(9,3);grab(true);
    stamp(5,1,['       wgYjjj','      wgYAjjjr','     agggAjjrr','     YgrgrKKKK','  gggggggggggggg',' aaaajjjjjjjjrrr']);
    stamp(12,10,['  wB 33','  1B  23','  1B  33']);
    stamp(10,18,[' 2gggggggggggg',' 1wwgggggggggg',' 4444444444444']);
    stamp(11,23,['  gg     gg',' ggg     gg']);
    stamp(6,13,['  gw',' ggw']);
    stamp(17,13,['  ggw',' ggw']);
});
dead('hazmat','wglqB',()=>{
    trousers('narrow');shambling(true);grab(true);
    stamp(8,1,['    wwggg','  wwggggllg',' wgggggggllg',' ggkksskggll',' gktttsskkgl',' gkuttssdkgl',' gkstssvdkgl',' gkssvddkkgl',' ggjkddkggl','  ggduddgl','   bgddggg']);
    stamp(19,8,['   svv','  spssv','  bbsvv','  sssvv','   svdv','   svdv','   vvdv','   ssdd','   vsdd']);
    stamp(12,12,['  k  t','  k  k','  k','  k','  k','  k']);
    stamp(9,22,['    ggl   gg','   ggl    gg','   gll    gg','   Bhh    BB','   kkk    kk']);
},{m:'B',p:'v',h:'Z'});
dead('technician','btsvd',()=>{
    trousers('stride');shambling();face(8,3);grab();
    stamp(6,1,['      wggga','     gaaagaA','    gaaagaaA','   gaaogaaAA',' ggggggggggggg','  AAAAAAAA']);
    stamp(15,9,['  ga    g','  gg   ga','   gg aga','    gggg','     gg']);
    stamp(11,18,['bbbsbbbsbbbb','oooboooboooo','rgrrbbrrggro','KK      AO']);
});
dead('swimmer','bttsv',()=>{
    trousers('narrow');shambling();face(8,3);grab();
    stamp(8,3,['  guuuuuk','  ttttttt',' ssuvvvvk',' ssskkuvd']);
    stamp(10,9,['       llmmp','     llmmmpqh','   lmmpppqhph','   ppppqphpmh','   mpphppqhhh','   mmmmppqhhh','   pppqphqhhh','   mpphphqhh','   pphppppph','  qqhhhpphhph']);
    stamp(4,12,['lmmmpph','mmpphh','mpqh']);
    stamp(6,15,['        lmmpphpp','    llmmmpqphp','  llmpppqhhh',' mmpqh',' mpph']);
    stamp(10,18,['  wwewwwwwwew','  rrrrkrkrrrr','  rrrroookrrr','  rrro   roro','  mpp     mpp','  mpp     mpp','  pp      qph','  ph      phh',' qph      hhh','llmpp   llmpq','mpmp   mpmph']);
});
dead('nurse','cufqh',()=>{
    trousers('narrow');shambling(true);face();grab(true);
    stamp(10,1,['  bpppppb',' bpppwpppb',' bppwwwppb',' bhhhwhhhb','  bbbbbbb']);
    stamp(12,9,['    w11','    1k11','     1k22','      1k2']);
    stamp(1,15,['               rmpr','             rrnhh','           rxryoh','        xrrnrih','      xrnroh','    rrroi','  urroi',' uno','t']);
    stamp(1,20,['       h ','  ub','t','u','b']);
});
dead('acidic','gYAmh',()=>{
    trousers();shambling();face();grab();
    stamp(9,5,['  glqh',' kgkrmm',' ggggmph','lmmgmhh','mpkkgh','gl  gl']);
    stamp(12,9,['     glg','     hlg','    gmggphg','   g hlgppg','   gl glqlq','    gg ghpp','   lblkqgph','   g  gglh','   pgkqhg','    qpklgq']);
    stamp(2,13,[' gg    g',' gg','  g','  g','   g','   l']);stamp(8,10,[' g',' l',' g',' g']);
    stamp(11,20,['  g   g    hg','  lg   g    g','  l    g','       g']);
},{m:'Y',p:'m',h:'q',l:'l'});
dead('winged','yVPVz',()=>{
    trousers('narrow');shambling();face(9,4);
    for(const dir of [-1,1]){
        for(let i=0;i<=11;i++){
            const x=16+dir*(3+i),y=10-Math.floor(i*.5);
            const h=8+Math.floor(i*.42)-Math.floor(3*Math.abs(Math.sin(i*Math.PI/5)));
            box(x,y,1,h,'z');box(x,y+1,1,h-(i%5===2?5:3),'i');
            if(i%5===0)box(x,y,1,h,'y');
            else put(x,y+1,'V');
            put(x,y,'T');
        }
    }
    face(9,5);
    stamp(15,13,['PTV','TVV','TVV','VVV','VVD','VDD','DDV']);
    stamp(2,3,[' r','rr',' i                         ri','                          rri']);
});
dead('thorny','mlpqB',()=>{
    trousers();shambling();face(8,3);grab(true);
    for(const [x,y,X,Y] of [[11,11,1,6],[18,10,23,2],[18,12,29,9],[16,14,27,23],[12,10,9,2],[18,17,7,21]]){
        const mx=Math.floor((x+X)*.5),my=Math.floor((y+Y)*.5)-3;
        link('q',2,x,y,mx,my,X,Y); link('m',1,x,y,mx,my,X,Y);
        stamp(mx-1,my-1,['pp','qm','h']);stamp(X,Y,['yx','n']);
    }
    stamp(7,6,['     mmm',' pxxphhh',' hqphp',' qqp']);
    stamp(13,12,['gppmpqmp','qpmpqhmq','phmpprph','qqpphhnq']);
});
dead('necro','PSMvk',()=>{
    trousers('narrow');shambling(true);grab();
    stamp(9,1,['      pMM', '    SMMvvv','  MSvZddZZ',' MvvkZkZkZ',' svkkkkkZk',' kxxkkkZk',' svkkkZk','  vkMMkk','  skkkZ','  ZdkZ']);
    stamp(11,12,['     zkMkv','   M   ZkM','   Z  vkkk','      dMkZ','   MvdkMkZ','    ZZZkkk']);
    stamp(9,19,['    vkZZkkvZZd','   vdkZkkkZZvZ','  vvk  k  ZZMZ','  Mk   k   ZZZ',' M          kZ',' k           Z']);
},{l:'T',m:'M',p:'v',h:'Z'});
create('skeleton','wGWMS',()=>{
    trousers('stride');shambling();grab(true);
    stamp(8,2,['    wwGGG','  wwwGGGWb',' GwGGGGWbb',' wwGGWWbbb',' GkkkWkksb',' GkkkWkks',' wGkWWkb',' GwwkkW','  wkGkG','  WbWs']);
    stamp(15,10,[' wbbbGGG',' wkkkWGG',' wbbWWGG',' wkkkbWW',' wbbWWGG',' wkkkbWW',' wbWWWbb',' wkkkbb',' wwbbb']);
    stamp(12,19,['WWWWGGwwbbb',' bbbWGGWWbb','  WbkWbbb']);
    stamp(9,23,['  wkM       kbb',' Wkb        kbb',' bk         kb']);
},{standing:true,swap:{l:'w',m:'G',p:'b',h:'M'}});
create(['zombie_crawler_pupa','zombie_crawler_pupa_decoy'],'PTVDZ',()=>{
    stamp(3,15,[
        '         12222444','       2233223344455','      233444443344555','   4 24535555544435555',
        '  32 3443553445433555','  24444444334335544555','  3333544545345344445555',
        '  3344454435443455434555','  34453454354454454345555','  54544445534454343545555',
        '  53554354543455445345555',' 544544354454454544344555',' 45345445545545454543455','54454554555455555445554','4 5  5 5   55   5   55'
    ]);
    stamp(4,12,['    llmm','  llmmpqp',' lmppmpph',' mkkphhhh',' kxxkhphh',' lpmhpqh',' lkkhkh',' mmphk']);
    stamp(1,23,['   mmmmp','  lmppph',' mpp   h',' mp','p p']);
},{foot:14});

dead('master','yxniz',()=>{
    trousers('narrow');shambling(true);grab();
    stamp(10,1,['   llmm','  lllmmpp',' lmmpqhhh',' lkxxkphh',' kwwxkmp',' lkphmph',' lkkkmp',' mkwkwq',' mqqph']);
    stamp(13,9,['w   wtbb',' w  wwgb','  wwgw','  wgw','   gw']);
    stamp(8,19,['      g     3444','      g     34445','   2223     33445','  2234       3444',' 223         3444',' 24            44',' 4              4']);
});
// Living ferals have human flesh tones and visibly different weapons.
for(const [id,colors] of [['pipe','cWsbM'],['crowbar','Gwqph'],['axe','NRJiX'],['chainsaw','wYABX']]){
    create('feral_human_'+id,colors,()=>{
        trousers('stride');shambling();
        stamp(9,2,['   BBRRB','  BHHBHBX',' BUBBBXXBB',' HNNHBBBXX','NrrJBNBBX','NNJONJRBB',' NRkkAJB',' BNNNJX','  BJB']);
        stamp(12,10,['Fw 3B',' wFeB','  NB','  N']);
        stamp(10,18,[' kkkkAkkBkBk',' UBBBGkkBGXk']);
        stamp(9,21,['  svvvs     sv','  svv        sd',' svv         vs','ss           vs']);
        // Two hands around the leftward grip. Keep a notch between tool and face.
        if(id==='pipe'){
            link('M',3,2,3,7,21);link('b',1,2,3,7,21);stamp(1,2,['SSSS','WbMM','MM']);
        }else if(id==='crowbar'){
            link('K',2,4,6,8,20);link('x',1,4,6,8,20);stamp(1,3,['  xxx',' rxix','r  rx','r  x']);
        }else if(id==='axe'){
            link('J',2,7,8,5,23); link('F',1,7,8,5,23);stamp(1,3,[' bSSS',' bbSSSSS',' bbWWWSS',' wwbbSSS',' wbMM',' rM',' x']);
        }else{
            link('R',3,2,4,10,16);link('X',1,3,4,11,16);
            stamp(5,13,['  uuuvv',' uvkdkoO','kOOoOJOo','dOgJJkkJ',' kkkkkkk']);
        }
        stamp(6,12,['NH223344','JR3455',' NXd','     HN11223',' JNNNR223345','  JJNUU3445','   JJ']);
    },{standing:true});
}
// Fur value order is rim, light, mid, shade, folded or recessed.
function beast(id,ramp,paint,foot=12){
    create(id,ramp,paint,{foot});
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
beast('dog','wGNJR',()=>uprightDog('flop','up','normal','plain'));
beast('dog_gshepherd','GNAJX',()=>uprightDog('pointed','bush','normal','saddle'));
beast('dog_beagle','wGYJX',()=>uprightDog('flop','up','normal','patch'));
beast('dog_bcollie','wGSvd',()=>uprightDog('flop','bush','normal','blaze'));
beast('dog_dachshund','eCJJX',()=>uprightDog('flop','up','short','plain'));
beast('dog_boxer','wYAJX',()=>uprightDog('stub','low','heavy','blaze'));
beast('dog_bull','wcHRJ',()=>uprightDog('flop','curl','heavy','patch'));
beast('dog_pitbullmix','wRSSM',()=>uprightDog('stub','low','heavy','plain'));
beast('dog_rottweiler','HUMvZ',()=>uprightDog('flop','short','heavy','saddle'));
beast('dog_auscattle','GSsMd',()=>uprightDog('pointed','low','normal','patch'));
beast('dog_gpyrenees','wcGWS',()=>uprightDog('flop','bush','heavy','blaze'));
beast('dog_pup',tawny,()=>{
    stamp(6,16,['    111','  1222333','  12k3344         1','k12223344     22222','k12223444222223334','  111452333333344','    1233333333344','    1233333333344','     334444433344','     234    3344','     235     345','     24      234','   1234     1234','   4444     4444']);
},9);
beast('dog_chihuahua',tawny,()=>{
    stamp(6,10,['    2      2','    22    22','    232  232','    24423442','    1222244','   12222243','   2kk23333','  22333433      22',' k1122344       33','   114442222222  3','     1223333333333','     22233333333','      2334443434','      3344  3344','      34     34','      34     34','      24      34','      24      34','     123    1234','     444    4444']);
},8);
beast('wolf',greyFur,()=>uprightDog('pointed','bush','normal','blaze'));
beast('coyote','GHURX',()=>uprightDog('pointed','low','normal','plain'));
beast('fox_red','wNCJX',()=>{uprightDog('fox','bush','normal','plain');stamp(26,21,['1111',' 1111','  111','   11']);});
beast('fox_gray','wNUSX',()=>{uprightDog('fox','bush','normal','plain');stamp(26,21,['5555',' 5555','  555','   55']);});
function undeadDog(id,colors) {
    beast(id,colors,()=>{
        uprightDog('pointed','low','normal','plain');
        stamp(1,10,['    kkkx','   kkxxk',' 2223333','kk3kk444','  wkwkwk','  kkkkkk','   k k']);
        if(id==='dog_zombie_cop')stamp(7,13,[
            ' tksvsvsvvvvd',' ssssssvvvvvv',' sssgggsvvvvv',' vssggsvvvvvv',' vssggsssssss',
            ' ksssvvvvvvvv',' kvvvvvvvvvvv','  svd   vv','  svd   sv'
        ]);
        if(id==='dog_zombie_rot'){
            for(const [x,y] of [[13,11],[19,13],[8,16],[15,16],[22,16],[18,18]])stamp(x,y,[' gg','garr','gnrr',' rA','  g']);
            stamp(1,16,['  g g','  g','  l']);
        }
        if(id==='zolf')stamp(12,15,[' HHhhpqh',' hHhhph','phkkkk  h','hkkkk    h','hk  k','     k']);
    });
}
undeadDog('dog_zombie_cop','FmUqh');undeadDog('dog_zombie_rot','gfmqh');undeadDog('zolf','cfLqk');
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
for (const [id,ramp,mark] of [['cat',greyFur],['cat_black',charcoal],['cat_siamese','wGHJX','siamese'],['cat_calico','wcGZZ','calico'],['cat_tabby',fox,'tabby'],['cat_bengal','GYAEX','tabby'],['cat_longhair',greyFur,'long'],['cat_maine_coon',tawny,'long'],['cat_persian','wcGWS','long']])beast(id,ramp,()=>cat(mark),9);
beast('cat_kitten',greyFur,()=>{
    stamp(8,17,[' 1    1',' 122222      2',' 122223     23','1mk3333     2','1222333    23',' 11143322223','  122333333','  1233333333','  1234443333','   344  344','   34    34','  123   123','  444   444']);
},7);
function deer(large,zombie=false){
    // Long legs and hollow neck, conspicuous negative space inside the antlers.
    stamp(9,18,[' 4444     3444555',' 4344     3444455',' 4344      344455',' 3344      345 45',' 33 4       34 45',' 33 4       34 45',' 33 4        34 5',' 33 4         34',' 33 4         34',' 33 4         34',' 33 4         34',' 5  5        55']);
    stamp(3,6,['      12','      122','     1233','    12233','   1222334','  122333334','  1233333333','   123333333  2222222','    1233322222223333331','    1233333333333333341','    1233333333333333341','     123333333333333344','     123333333333333344','      12234444444443344','      11244444444553344']);
    stamp(1,7,['  123333331',' 122223344',' 21k33334',' 12233333',' 12233443','k11334443','k1144','  44']);
    if(large){
        stamp(2,9,[' 332k33344',' 33333334','223344433','233444543','33344554','3444454','k4445 4','      4','      5']);
        stamp(8,10,['    1222','  1222233333',' 1222233333333',' 223333334444333',' 33333444544444333']);
        stamp(0,1,['      F    F    F','F  F  F F  F F  F','FF FFFG GFFFGGGFF',' GGGGGR  HGGGGGR','  RHGHH  RHHHHR','   RRRH   RRR','      R  RRR','      RRRR']);
    } else stamp(3,2,['  G  G     G','  G  H G  G',' GGH H G HGG','   HH H HH','    HHHHH','     RR','      R']);
    stamp(3,9,['wk','kk']);
    if(zombie){
        stamp(3,9,[' kkxkk','  kkhr','  k kk','  k  k','    kk','    k']);
        stamp(13,15,['  gh  pph','qqhkkkphhq','rriikphhhh','roohhkkhh','roihk h','rhik  k','k  k']);
        stamp(8,22,['  rh     q','  oh     k','     k']);
    }
}
beast('deer',tawny,()=>deer(false));
beast('moose','HEUBX',()=>deer(true));
beast('zeer','GWLqh',()=>deer(false,true));
beast('zoose','HmLqX',()=>deer(true,true));

// Park and rooftop animals.
function squirrel(id,ramp){
    beast(id,ramp,()=>{
        stamp(6,10,[
            '          122222','         12333334','         123443334',
            '  2   2  1244 2334','  12222       2334',' 123333       2344',
            ' 1k43333      2344','k1223333     12344','  112333     2344',
            '   122333    2344','   1123333  12344','   1123333312344',
            '   112333333344','  211223333344','  44112223444',
            '   111233334','    12333334','    1114434','   1224444','   4444'
        ]);
        stamp(7,21,['Y 3','BG3',' B4']);
    },7);
}
squirrel('squirrel',greyFur);squirrel('squirrel_red',fox);
beast('chipmunk','wGNAJ',()=>{
    stamp(6,18,['   2  2            2','  1223            23',' 1k2332           24',
        'k1223433         24','  1143233222   224','   12412233322234','   114455455344',
        '    11222122333','   31153355334','     12223334','   122334444','  344   444']);
},7);
function rabbit(hare){
    if(hare)stamp(6,7,['4   4','44  44',' 24  24',' 224 224',' 224 224',' 124 124',' 124 124',' 124 124','  24  24','  33  34']);
    else stamp(7,11,['  2  2',' 123 23',' 1y3 243',' 1y3 143','  23 143','  23 23']);
    stamp(6,17,['   122233','  12223333','  1k233333   2222',' 12223333312233333',
        'k122233331223333334','  1112222223333333411','    12222343333333411','    112233433333334',
        '     11234433334444','     1233444333444','     123   344444','   11233  122333','   4444   44444']);
}
beast('rabbit','wGHUB',()=>rabbit(false),8);beast('hare','cGEUB',()=>rabbit(true),8);beast('hare_season_winter','wcWbS',()=>rabbit(true),8);
function rodent(id,ramp){
    beast(id,ramp,()=>{
        stamp(5,20,['    33  22','   2y32223333','  122222333333','  1k3333333333',
          'k12233333333334',' 11233333433334','    14444433334','     24  44334','   yy44   yyy4']);
        link('y',1,20,26,22,27,27,26,29,24,29,22,27,21);
    },8);
}
rodent('black_rat',darkFur);rodent('sewer_rat',greyFur);
beast('groundhog','wGRUB',()=>{
    stamp(5,15,['    22 22','  1222233','  12333334',' 1k23333343','k11223333333','  11223333333',
        '   122223333333','   1122333333333','   1122333333334','    123343333334','    1234433333344','    22244433334444','    234  4433444444','   334    3444','  4444   4444']);
},9);
function scavenger(id,ramp,mask=false){
    beast(id,ramp,()=>{
        stamp(2,15,['    22 22','   122223   2222','   223344  223332', '  12233332223333344',
            '  2k2333322333333344',' 12223333333333333334','k11223333333333333334','  114443334433333334',
            '    44 2334444433334','       334    44334','       345     4344','       344      344','      34       344',
            '     444      444','    4444     444']);
        if(mask){
            stamp(4,18,[' wwww1','kkWkkkk','1kkkkk',' wwww4']);
            stamp(20,20,['22222','222334','  4455','   5552','     222','     1223','      4555','    222555','    222','   55']);
        } else {
            stamp(3,16,['    y  y','   12111','  111111',' 1k21112',' 1111112','y1111',' 11']);
            link('y',1,22,21,25,23,25,26,28,27,30,26);
        }
    });
}
scavenger('raccoon',greyFur,true);scavenger('opossum','wWGSM');
for(const name of ['bat','bat_vampire'])create(name,darkFur,()=>{
    stamp(2,10,[
        '  2                     2','  32                   23','  342       3 3       243',
        '  3442     34343     2443','  34442    23334   224443',' 34444422  43444  24444443',
        ' 3444444422243442244444443',' 3443444444444444444443443',
        ' 3   4344444444444434    3','       4  44434444   ','       4    4444   4','            4444','             44'
    ]);
    stamp(13,15,[name==='bat'?'u3u':'x3x',name==='bat'?' 3':'w w']);
});

// Folded wings, webbed feet, neck and tail profiles identify each bird.
beast('crow',darkFur,()=>{
    stamp(5,13,['     222','    12233','   1123333','  21w433333','k23344443333',
        '   3444322233','    3443333333','    34444333333','     44444433334','      44444444443',
        '      544444444444','       555554444444','        5 5    55555','        4 4       55',
        '       4  4','      444444']);
},7);
beast('turkey','GNHJX',()=>{
    stamp(5,7,[
        '              1 11','            11G G11 1','           1 23 32111','          11 34 431311',
        '          12345 4533411','         11 3455453341','          2345545533311','  bbb     1344555432122',
        ' aksyt    1134454323411','aaxrytt     234432211','  xxvtt   NNN34334',
        '  x vttsMNNAA3433','  r vssMvoooU33','    vssMMoUHUU3','    vvvsMBBXUU',
        '     vvvvMBXBE','      vvvvXXB','       ddddd','        A  A','       A   A','       A    A','     AAA  AAA'
    ]);
},10);
beast('chicken','wcWbS',()=>{
    stamp(5,12,['    x x','   xxxx','  xrxxx','  11222          32',' a1k2222       2323',
        'a1122222     123333','   xx2222111223333','    11222222233334','    11222222333333',
        '    1122233333334','     11223333334','     1222233344','       223344','       224344',
        '        a  a','        a  a','      aaa aaa']);
},8);
function waterfowl(goose) {
    if(goose){
        stamp(3,6,['   22',' 23333',' 3c4444','k343444','  cc444','  ccc34','     34','     334',
            '      34','      344','      344','      344','       344','       344']);
    }else{
        stamp(3,12,['    pp','  pLmpp','  lkpqq','aapppqq','aamqhhh','    wwhh','     JJJJ','      JJJ']);
    }
    stamp(4,19,['       44  22222    4','      34422333333444','      1433333333444','     1144333ttt4444','     1114444444444',
        '      11111111114','        1111111','         2  2','         a  a','        aa  a','       aaa aaa']);
}
beast('duck','wHUXZ',()=>waterfowl(false),10);
beast('goose_canadian','wHSvd',()=>waterfowl(true),10);

for(const [id,colors] of [['goose_canadian_chick','FGEUX'],['duck_chick','wFgAH'],['chicken_chick','wFggY']]){
    beast(id,colors,()=>{
        stamp(9,17,['   1222','  112233','  1k2333','aa122333','   2233','   12332222 3','    122223333','    12233333','    12222333','     111222','      a a','     aa aa']);
        if(id==='duck_chick')stamp(8,19,['   hhhh',' aahkhh','aaa2222','   Fhh','    FFFhB','     gggBHB']);
        if(id==='chicken_chick')stamp(11,16,['  gg',' gggg',' 2ggg']);
        if(id==='goose_canadian_chick')stamp(10,17,['  3333',' 233344',' 2k3344','kkk4444','  11334','    234']);
    },6);
}
for(const [id,colors] of [['fish_muskellunge','GmLqX'],['fish_pike','wGfpq']]){
    create(id,colors,()=>{
        stamp(1,10,[
            '                3 3         2','                3443       23','         2222222333333    234',
            '     1222333333333333333 2344','  2221k333234234234233333344',' 22332133223423423423333334',
            'kkkk333332234234234233333334',' 11111k3411111111111122  2344','    112234331111122       234',
            '        234      44        34','         34                 4'
        ]);
        if(id==='fish_pike')stamp(10,14,['1  1  1  1',' 1  1  1 1','1  1  1  1']);
        else stamp(10,14,['4  4  4  4','4  4  4  4','4  4  4  4']);
    });
}

// Insects and arachnids. Flying silhouettes have no cast shadow.
function wasp(id,large,guard){
    create(id,guard?'wgaKK':'wgaBX',()=>{
        const shift=large?0:3;
        if(large)stamp(9,3,['        b    bb','       ut   ut','       u   ut','      ut  ut','     ut  ut','    ut  ut','   ubb uu','  ubb uu','  ubuus',' ustts',' ssst']);
        else stamp(12,6,['    b    b','    t   u','   tt  u','   t  u','  tt u',' uttt',' sts']);
        link('M',1,7+shift,14,5+shift,10,2+shift,10);
        link('M',1,9+shift,14,8+shift,9,6+shift,8);
        stamp(3+shift,12,['    22    334','  2233311334455','  2kk22234445555','  2kk3354455555',
            '  3333454445555','  343   555555','  5 5   54 54']);
        stamp(7+shift,18,['  4 4   4',' 4  4   54','4  4     4','   4      4','  4       5']);
        if(large)stamp(17,14,['     2211','    k2kk12',' 3kkk2kk22k',' kkk22kk22kk','   k22kk22kk2','   k33kk33kk2','    k33kk3kkk3','     kkkk3kk33','       kkkk44','           4','           5']);
        else stamp(19,15,['   2kk22',' k22kk22k','  22kk22kk','  33kk33kk','   33kk3kk2','      kkkk5','          5']);
        if(guard)stamp(6+shift,13,[' kkrx',' kkxx','  Kaa']);
    });
}
wasp('wasp',true,false);wasp('wasp_small',false,false);
wasp('wasp_guard',true,true);wasp('wasp_small_guard',false,true);
create('bee',yellow,()=>{
    stamp(5,5,['             uuu','      cuu   uccu','      uucu uutu','       bccbbbt','        bbutb','   2     but',
        '    2    gg22ggg','   ggggggkk22kgggg','   2kkgakkk22kaggaa','  22kkgkkk22kkaggaak',
        '  aagggkkk22kkkaggaakk','    akkkaa22kkkaaaak','       kkg22kkkaaaa',
        '      k  kggkkkaa','     k  k  k k','        k    k','        k     k']);
});
create('fly','wmLph',()=>{
    stamp(5,7,['       ucu      cu','       uccu    ccu','        uccu  uccu','         uuuuucuu','         ububbbb',
      '     222tbtubb','   22rrq44433333','   2xxrq454343334','   3rrrq4543434334','    34545544544344','      44445444554','      4 4   4',
      '    44  4   44','   4   4      4','  4    4       4']);
});
beast('ant','xjKiz',()=>{
    stamp(2,12,['  3     3','   3   3','   3  3','   3  3            222','   1222          2223344',
       '  1k2334    122  23334445','  2k233344423334433344445','  334445  344445 44445555',' 4 4  5   55555   555555',
       '4  4     4 4  4','   4   44  4   4','      4   4    44','     4    4      4','    4    4        4',
       '    5    5        5']);
});
beast('giant_cockroach','eNCJX',()=>{
    stamp(2,14,['3',' 33  33','   33  33','     3   3      2222','      3 3   22223333334','      122222333334444334',
        '      2k23333334443333445','    322233344443333444445','   3 44554444444444555555','     4  455554554554  5  4',
        '   44   4    4   4  4  4','  4    4     4    4   4 4',' 4    4     4      4   4 4','     4      4       4']);
});
beast('locust','FGALB',()=>{
    stamp(2,12,[' 2','  2          22','   2        2323','    2      23  23','    12    23   23','   1222  23     23',
       '   2kk222322222232333333','   3234333333333444444444','   3344444444444453545555','   44    4    4    34',
       '        4 4    4     34','       4   4    4      3','      4    4     4      3','      4   4       4      3',
       '     4    4        4  3333']);
});
function spider(id,ramp,jumping){
    beast(id,ramp,()=>{
        for(const d of [-1,1]){
            for(let i=0;i<4;i++){
                const x=16+d*(8+i),y=12+i*3;
                link('4',2,16+d*3,18+i,x,y,x+d*2,y+5);
                link('2',1,16+d*3,18+i,x,y,x+d*2,y+4);
            }
        }
        ellipse(16,16,6,5,'4');ellipse(15,15,5,4,'3');
        stamp(13,12,['  222',' 22122','32 2 2','3 22 3',' 23 2']);
        ellipse(16,21,5,4,'5');ellipse(15,20,4,3,'3');
        stamp(12,18,[' 112222',' 233333',' x3x3x3x',' 334443','  45454','  5   5']);
        if(jumping) stamp(10,18,['  223322233','  2kkk2kkk2','  2kwk2kwk2','  2kkk2kkk2','  224434443',' 2344x4x444',' 234  5  44',' 24       4']);
    },10);
}
spider('spider_jumping_giant',greyFur,true);
spider('spider_wolf_giant','GeUBX',false);
spider('spider_web','wgaBX',false);
beast('worm','ePinz',()=>{
    stamp(8,7,['    11222','  12222223',' 12wwwwww23',' 2wzzzzzzw3',' 2wzzrrzzw3',' 2wzzrrzzw3',' 23wzzzzw33','  22wwww334',
       '    23443344','    122233344','      22233344','      44444444','       1233344','       1233344','      44444444',
       '      1233344','     12233344','    44444444','   123333444','  122233444','  444444444',' 23333334444','33334444444555']);
},10);

writeFileSync(root+'tiles/entries.json',JSON.stringify(entries,null,2)+'\n');
const cols=8,rows=Math.ceil(sprites.size/cols);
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
save('sample.png',grid,4);
console.log(sprites.size+' images for '+entries.flatMap(v=>v.id).length+' IDs');
