// Dusk street encounters. Draw on a single 32px grid using material role letters.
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

const palette = { k:ink, d:deep, s:steel, t:aqua, u:frost, c:'d6eae3', w:bone, b:grey,
    r:red, a:amber, g:gold, x:coral, p:'658468', m:moss, l:mint, h:'334f4f', o:'755042',
    v:shade, j:'c47a50', e:'d6bdad', y:'c77b73', i:'614045', z:'302b38', n:'884644',
    f:'9eae7e', q:'4b6352', F:'ebdfac', A:'b58747', B:'5e4d39', V:'655e76', P:'cabcd1',
    T:'99899f', D:'3d415a', R:'af9a83'};
const sample=[];
// Shared torso and limb positions stay inside the cell. Toe line is y=30.
// Draw west-facing profiles, then store the east-facing frame expected by the
// monster renderer. Apply the same transform to every animation frame.
function eastFrame(cells) {
    return cells.map(row => row.slice().reverse());
}
function monster(id,x,rows,opts={}) {
    const cells=board(32,32);
    const y=31-rows.length;
    if(opts.grounded){
        for(let v=0;v<3;v++)
            for(let u=2+2*Math.abs(v-1);u<30-2*Math.abs(v-1);u++)cells[v+28][u]=ink+'70';
    }
    function paint(x,y,rows) {
        rows.forEach((row,j)=>row.split('').forEach((ch,i)=>{
            if(ch===' ')return;
            if(!palette[ch] || cells[y+j]?.[x+i]===undefined)throw Error(id+' '+ch+' '+(x+i)+' '+(y+j));
            cells[y+j][x+i]=palette[ch];
        }));
    }
    paint(x,y,rows);
    if(opts.more)opts.more(paint);
    const name='foe_'+id;
    save('tiles/'+name+'.png',eastFrame(cells));
    const type='mon_zombie_'+id;
    const entry={id:type,fg:name,rotates:false};
    if(!opts.grounded)entry.bg='dusk_shadow';
    if(opts.sparks){
        opts.sparks(paint);
        save('tiles/'+name+'_spark.png',eastFrame(cells));
        entry.animated=true;
        entry.fg=[{weight:66,sprite:name},{weight:7,sprite:name+'_spark'},{weight:5,sprite:name},{weight:5,sprite:name+'_spark'}];
    }
    entries.push(entry);
    sample.push(eastFrame(cells));
}
// Tough, forward lean. Broad shoulders and a torn track jersey.
monster('tough',1,[
'          kkkkkk',
'         klllmppkk',
'        klmmpphphk',
'       kllmmmhhppk',
'       kmmmkkkhhhkk',
'       kkxxkmpkhhkrkkk',
'       klmmpphhkkkxxxrkk',
'       kmkkkhhkrxxrrrnrkk',
'      kklwbkkkrrxrnnooink',
'     kmpkkkknkexxxrrnniik',
'   kklmpphqrnkrrrrnkkkdkk',
'  klmmphhkrnkkrnnklmmpqhk',
' klmmppkk  krnnnkllmmpphk',
' kmpkkk    kninkmmpqphkk',
'kmmmk     kkkklmmpphkk',
'kpppk    klmlmppphkkk',
' kkpk   klmpphkkknnkdk',
'   k    kppkkksskkkvdkk',
'         kkktsvvdvvsvdk',
'          ktsvvddkkdvdk',
'        kkssvdkkk kdvdk',
'       ktsvddk    kdvvk',
'      ktsvkkk     kssvvk',
'      ksvvk        ksvvvk',
'      kvddk         kdvdk',
'      kdddk         kdvdk',
'     khphhk         khhhk',
'   kkhhhkkk        kphhhk',
'  kphhhkk         kphhhkk',
'  kkkkkk          kkkkkk'
]);
// Smaller child silhouette, loose mustard hoodie and sneakers.
monster('child',4,[
'        kkkkk',
'      kkookookk',
'     kjjooohhok',
'    koooklkkhhkk',
'    klmmppkmhok',
'    kkkxkhmhhk',
'    kmmmpmkhk',
'    klkhhkkggak',
'     kkkkgAaaABk',
'    kkkgaAaggak',
'   klmmAaaAAakk',
'  kmmkkkaAAggBk',
' kmpk  kBAgaABk',
' kpk  klmmAABkk',
'  k  kpphkksvvk',
'     kkktsvkdvk',
'       ksvk ksvk',
'      ksvk  kdvk',
'     khpk   khhk',
'   kkbttk  kbttk',
'   kkkkkk  kkkkk'
]);
// Dog with an arched spine, torn ear, muzzle, collar and splayed running legs.
monster('dog',0,[
'          k     kkkk',
'       k kpk  kkhhphkk',
'      kpkmpkkhpmppphhhkk',
'      kpmppkmmppphhpphhkk    k',
'     klmpmhkllmhphhphphpk   kpk',
'    klmmmprkmphhhkhpmpphhkkkphk',
'   kkxxkphkrhphkpkphphmppphhhk',
' kklmmmpkkxkphkhkhhhkhhphhkkk',
'kklpppkmkxkmpphhkhhk  kpphk',
'kkkwwkphkkpmmphhkkk  khpphk',
'  kkmhk  kphkkmpk    kphhhk',
'    kk  kphk kphk   kphkkphk',
'       kphk   kphk  khk  kphk',
'     kkphk    kphk khk    kphk',
'    kphhk     khhk kphk   khhk',
'  kkmmhk     kphhk  kkk  kphhk',
'  kkkkk      kkkk        kkkk'
],{grounded:true});
// Broad, stumbling figure with an olive sweater stretched across a rounded abdomen.
monster('fat',2,[
'         kkkkkk',
'       kkllmmmqk',
'      kllmmmppqhk',
'      klmmmpppphk',
'     klmkkkhhphqk',
'     kkkkpphmphhk',
'     klmmmpmppqkkk',
'     kllkkhpphklffpkk',
'      kmppphhkffpppqhk',
'      kkkkkkkffppqqpphk',
'    kkffpqlmffppqqqpphk',
'   klffqqplffppqhqqqphk',
'  klmpkklffpppqhhpqqqhk',
' klmpkklffppppqhpppqqhk',
' kmpkkllffppppqhhppphhk',
' kphklmffpppqqqhkmpphhk',
'  k klmffpppqqhklmppkhk',
'    klffpppqqqhkmppkkhk',
'    kmpppqqqhhkppkhhhk',
'     kqpqqhhhhhkkhhqhk',
'      kkkkhhhhhhhqkkkk',
'        ktskkkkkkvdvk',
'        kssdvkkksvdvk',
'        ksvvk  ksvdvk',
'       ksvvk    kddvk',
'       kvddk    kdvvk',
'     kkpphhk    khhhk',
'    kphhhhk   kkphhhk',
'    kkkkkk    kkkkkk'
]);
// Zapper. Pale features and raised hair remain visible when idle animation is disabled.
monster('static',1,[
'       k   kck  k',
'      kck  kck kuk',
'      ktuk kckkuk k',
'    kkkkcuuuttctkck',
'     kutuucccbuutk',
'    kkkcccbbbbttkk',
'      kcbbtststtk',
'      kbkkkstttsk',
'      kkxxkbttskk',
'      kcbtsbbkkktkk',
'      kcbkkskstuttk',
'    kkktkkstvstsuvk',
'   kccbbtutstssvsvk',
'  kbtkkkssvsvdksvvk',
' kcbk   kkkkdsktvdk',
' ktkk     ksvdktsdk',
'  k      ktsvdkssdk',
'        ksvvdkcbsk',
'      kkttvkkcbtkk',
'     kccbtkkbtksvk',
'    kbtkkkktkkssvvk',
'    ktkk  ktsvdksvk',
'     k   ksvvkk ksvk',
'         ksvk   kddk',
'        ksvk    ksvk',
'       ksvk      ksvk',
'       kvvk      kdvk',
'       ktbk      khhk',
'     kkbttk    kkbttk',
'    kbtthk    kbtshk',
'    kkkkkk    kkkkkk'
],{
  more:paint=>{paint(2,3,['  u',' u','uccu','  c']);paint(24,16,[' u','ucu',' u']);},
  sparks:paint=>{paint(21,2,['  c',' u','c',' cu','  cu',' cu','u']);paint(3,19,[' c','  u',' uu','c']);paint(23,21,['    u','   uc','  cu',' cuc','u']);}
});
// Crawler, propped up on one elbow and pulling forward with the other. Trailing legs.
monster('crawler',0,[
'        kkkkk',
'      kkllmppkk',
'     klmmmpphhk',
'    kllmmpmhhpk',
'    klmkkkhhphk',
'    kkxxkmphhkkk',
'    klpphmpkkkPTTkk',
'    kllkkhkkPPTTVVDkk',
'    klmmkkTVTTVVVDDDkk    kkk',
'     kkkTTTVTVVDkDDDVkkkkkmpk',
'    kPTTVVVTTVDkkkDkssvvsphhk',
'   kmmkkkVTTVDkmpkssvvdkkkkk',
'  kmpk  kTVDDkpphkddkkkk',
' klmk  kmpmqkphkkkdvsdvvkk',
' kpk  klmpphhkk   kkkkddhhkk',
'   kkklmphkk           kkhhhkk',
'  klmmppkk               kkkkk',
' kpkpkkk',
' k k'
],{grounded:true});
writeFileSync(root+'tiles/entries.json',JSON.stringify(entries,null,2)+'\n');
const contact=board(36*6+4,40);
for(let i=0;i<sample.length;++i) for(let y=0;y<32;++y)for(let x=0;x<32;++x){
    const col=sample[i][y][x];
    contact[y+4][x+i*36+4]=col && col.length===6?col:col?'162a34':'243d49';
}
save('sample.png',contact,7);
