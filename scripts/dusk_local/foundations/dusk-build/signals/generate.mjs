// Original Dusk interaction and visibility art. Native pixels, no interpolated edges.
// Generate inside this isolated art directory with Node 22.2 or newer.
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
function dot(x,y,c) {
    const u=Math.round(x),v=Math.round(y);
    if(grid[v] && u>=0 && u<grid[0].length)grid[v][u]=c;
}
function bar(x,y,w,h,c) { for(let i=0;i<h;++i)for(let j=0;j<w;++j)dot(x+j,y+i,c); }
function path(c,w,...pts){
    for(let i=2;i<pts.length;i+=2){
        const x=pts[i-2],y=pts[i-1],ddx=pts[i]-x,ddy=pts[i+1]-y,
        extent=Math.max(Math.abs(ddx),Math.abs(ddy),1);
        for(let p=0;p<=extent;++p)bar(x+p*ddx/extent,y+p*ddy/extent,w,w,c);
    }
}
function oval(x,y,w,h,c) {
    for(let u=-w;u<=w;++u)for(let v=-h;v<=h;++v)
        if(u*u*h*h+v*v*w*w<=w*w*h*h)dot(x+u,y+v,c);
}
function outline(c=ink) {
    const fg=grid;
    grid=board(32,32);
    fg.forEach((row,y)=>row.forEach((v,x)=>{ if(v)bar(x-1,y-1,3,3,c); }));
    fg.forEach((row,y)=>row.forEach((v,x)=>{ if(v)dot(x,y,v); }));
}
function draw(name,paint) {
    const key='signal_'+name;
    grid=board(32,32);
    paint();
    if(sprites.has(key))throw Error(key);
    sprites.set(key,grid);
    save('tiles/'+key+'.png',grid);
    return key;
}
function tile(id,paint,rotates=false) {
    const name=Array.isArray(id)?id[0]:id;
    entries.push({id,fg:draw(name,paint),rotates});
}
function variants(id,frames,paint,duration=0){
    const fg=n(frames,i=>({weight:duration||1,sprite:draw(id+'_'+i,()=>paint(i))}));
    entries.push({id,fg,rotates:false,...duration?{animated:true}:{}});
}
// Quiet opaque fog. Keep these covers unobtrusive even across a large area.
const covers=[
    ['hidden','081722','081620','0a1924','ff'],
    ['lowlight_dark','122734','102633','152b38','cc'],
    ['lowlight_light','48717c','456c78','4b737f','bf']
];
for(const [id,b,d,l,alpha] of covers){
    variants('lighting_'+id,6,frame=>{
        bar(0,0,32,32,b+alpha);
        let v=234+frame*49;
        function noise(limit){v=(Math.imul(1103515245,v)+12345)>>>0;return (v>>>12)%limit;}
        for(let j=0;j<10;++j){
            const x=noise(31),y=noise(32),col=(j%2?d:l)+alpha;
            bar(x,y,noise(4)+1,1,col);
            if(j===4||j===5)bar(x-2,y+1,2,1,col);
        }
    });
}
// Small, slow-moving suspended bubbles. Avoid sharply defined edges between cells.
for(const light of [false,true]){
    const [bg,dim,light1,light2] = light ?
        ['73865a','6c8056','7b8c5a','93a367']:['263f36','223c33','2c463a','36533e'];
    variants('lighting_boomered_'+(light?'light':'dark'),6,i=>{
        bar(0,0,32,32,bg);
        for(const [a,b,size] of [[10,27,3],[23,11,2],[2,7,1],[26,29,1],[17,15,1]]){
            const y=(b+i*(size===1?1:2))%36-2;
            const x=a+[0,0,1,1,0,0][i];
            oval(x,y,size+1,size+1,dim);
            oval(x,y-1,size,size,light1);
            if(size>1){
                oval(x,y-1,size-1,size-1,bg);
                bar(x-1,y-size,2,1,light2);
            }
        }
    },12);
}
// Presence without revealing creature type, attitude or facing.
variants('infrared_creature',6,i=>{
    const d=[0,1,2,1,0,-1][i];
    oval(16,16,10+d,12+d,'ac413941');
    oval(16,16,7+d,10+d,'ce564488');
    oval(16,16,5+d,7+d,coral+'dc');
    oval(16,16,4,5,amber);
    oval(16,15,2,3,gold);
    bar(15,13,2,3,bone);
    for(let y=4;y<29;++y) if((y-i)%6===0) for(let x=2;x<30;++x) {
        const c=grid[y][x];
        if(c)dot(x,y,c.slice(0,6)+'70');
    }
},6);
// Corner brackets keep the selected item visible under the cursor.
tile('cursor',()=>{
    for(const x of [1,30])for(const y of [1,30]){
        const l=x===1?1:21,t=y===1?1:21;
        bar(l,y===1?1:29,10,2,gold);
        bar(x===1?1:29,t,2,10,gold);
        bar(x===1?1:26,y===1?1:30,5,1,bone);
        bar(x,y===1?1:26,1,5,bone);
    }
    outline();
});
tile('highlight',()=>{
    bar(0,0,32,32,'75b5be36');
    for(const i of [0,31]){
        bar(i,0,1,32,frost+'bb');
        bar(0,i,32,1,frost+'bb');
    }
});
tile('graffiti',()=>{
    path('88513d',2,4,20,16,11,20,9,16,17,26,9);
    path(gold,1,4,19,16,10,20,8,16,16,26,8);
    path(amber,2,6,22,22,17,24,17,15,22);
    path(gold,1,6,22,22,17,24,17);
    bar(9,23,1,3,amber);
    bar(25,12,1,2,amber);
    dot(27,11,gold);
    outline('081922c0');
});
tile('zombie_revival_indicator',()=>{
    // Rising pulse at the upper left, clear of the item stack marker.
    bar(1,2,13,9,ink);
    path(coral,2,1,6,4,6,6,2,9,9,11,5,13,5);
    bar(6,2,2,2,bone);
    outline();
});
// Raised tread at the toe, heel gap and opposing orientation.
function steps(level){
    for(const [x,y,flip] of [[5,13,false],[14,5,true]]){
        const base=x+(level===0?2:0);
        const tone=level===0?gold:frost;
        const toe=base+(flip?1:0);
        bar(toe+1,y,4,1,bone);
        bar(toe,y+1,6,6,tone);
        bar(toe+1,y+7,4,1,tone);
        bar(toe+1,y+4,4,1,level===0?amber:aqua);
        const heel=base+(flip?0:1);
        bar(heel,y+10,5,3,tone);
        bar(heel+1,y+13,3,1,level===0?amber:aqua);
    }
    if(level!==0){
        const top=level>0?4:26;
        path(gold,2,21,top+4*level,25,top,29,top+4*level);
        bar(25,level>0?5:18,2,9,gold);
        bar(25,top,2,2,bone);
    }
    outline();
}
for(const [suffix,level] of [['',0],['_above',1],['_below',-1]])
    tile('footstep'+suffix,()=>steps(level));
// Attitude overlays match the renderer's four existing "sees player" states.
for(const [id,color] of [['hostile',coral],['neutral',grey],['friendly',moss],['other',gold]]){
    tile('overlay_'+id+'_sees_player',()=>{
        if(id==='hostile') {
            bar(24,1,3,5,color);
            bar(24,8,3,2,bone);
            path(color,1,20,2,22,4);
            path(color,1,28,4,30,2);
        } else if(id==='friendly') {
            bar(24,1,3,9,color);
            bar(21,4,9,3,color);
            bar(24,4,3,3,mint);
        } else if(id==='neutral') {
            path(color,2,20,5,23,2,27,2,30,5,27,8,23,8,20,5);
            bar(24,4,3,3,bone);
        } else {
            path(color,2,20,5,25,1,29,5,25,9,20,5);
            bar(25,5,2,2,bone);
        }
        outline();
    });
}
tile('animation_line',()=>{
    bar(13,14,6,4,frost);
    bar(14,13,4,6,frost);
    bar(15,15,2,2,bone);
    outline();
});
tile('line_target',()=>{
    for(const [x,dx] of [[6,1],[25,-1]])for(const [y,dy] of [[6,1],[25,-1]]){
        path(coral,2,x+dx*4,y,x+dx*2,y,x,y+dy*2,x,y+dy*4);
    }
    for(const a of [2,23]){
        bar(15,a,2,7,gold);
        bar(a,15,7,2,gold);
    }
    bar(15,15,2,2,coral);
    outline();
});
tile('line_trail',()=>{
    path(frost,2,5,15,15,5,25,15,15,25,5,15);
    bar(14,14,4,4,bone);
    outline();
});
for(const [level,intensity,tint] of [['weak',1,'75b5be'],['medium',2,gold],['strong',3,coral]]) {
    tile('shot_cone_'+level,()=>{
        const a=['','28','3b','4e'][intensity];
        bar(0,0,32,32,tint+a);
        for(let k=0;k<intensity;++k) {
            const x=12+6*k-3*(intensity-1),y=20+6*k-3*(intensity-1);
            path(tint+'df',2,x-3,y+3,x+3,y-3);
        }
    },true);
}
tile('animation_hit',()=>{
    for(const [x,y,X,Y] of [[4,7,11,12],[19,11,24,4],[19,19,26,23],[12,19,7,27]]){
        path(red,3,x,y,X,Y);
        path(coral,2,x,y,X,Y);
        bar(X,Y,2,2,bone);
    }
    path(gold,2,14,12,16,17,11,16,15,13);
    outline(ink+'ad');
});
tile(['animation_hit_vehicle','hit_vehicle'],()=>{
    for(const [x,y,X,Y] of [[14,18,6,5],[17,15,23,7],[20,18,27,15],[16,21,20,27],[10,22,5,25]]){
        path(amber,2,x,y,X,Y);
        bar(x,y,2,2,bone);
        dot(X,Y,gold);
    }
    outline(ink+'aa');
});
tile(['animation_bullet_normal_0deg','animation_bullet_normal'],()=>{
    bar(15,6,2,20,amber+'8a');
    bar(15,7,2,12,gold);
    bar(14,7,4,6,amber);
    bar(15,6,2,7,bone);
    outline(ink+'85');
},true);
tile('animation_bullet_normal_45deg',()=>{
    path(amber+'a8',2,8,22,22,8);
    path(gold,2,12,18,22,8);
    path(bone,3,18,11,21,8);
    outline(ink+'85');
},true);
tile('animation_bullet_flame',()=>{
    oval(15,12,6,6,coral+'b7');
    path(coral,2,10,10,11,19,13,16,15,23,17,15,19,19,20,10);
    oval(15,12,4,5,amber);
    oval(15,11,2,3,gold);
    bar(15,10,1,2,bone);
    bar(11,23,2,2,amber);
    bar(18,26,2,2,coral);
},true);
tile('animation_bullet_shrapnel',()=>{
    for(const [x,y] of [[15,8],[10,17],[19,14],[15,23],[22,21]]){
        bar(x,y,2,4,amber+'cd');
        bar(x,y,2,2,bone);
    }
    outline(ink+'a7');
},true);
tile('weather_rain_drop',()=>{
    path(aqua+'73',1,17,9,14,18);
    path(frost+'c1',1,15,14,14,18);
    dot(14,18,bone+'b5');
});
tile('weather_acid_drop',()=>{
    path(moss+'ac',1,17,8,14,17);
    bar(13,16,3,2,moss);
    bar(14,15,1,4,mint);
});
tile('weather_snowflake',()=>{
    bar(14,15,4,2,frost+'a0');
    bar(15,14,2,4,grey+'b8');
    bar(15,15,2,2,bone+'e0');
});
tile('weather_snowflake_season_winter',()=>{
    bar(13,15,5,1,frost+'c6');
    bar(15,13,1,5,grey+'e1');
    bar(14,14,3,3,bone+'a0');
    bar(15,15,1,1,bone);
});
tile('weather_portal_storm',()=>{
    path('cabcd1ac',1,11,18,18,9,14,18,20,13);
    path('99899faa',1,19,9,16,17,21,13);
    dot(14,17,frost);
    bar(11,21,2,2,'cabcd1cb');
});
// Rotation zero is a south-east corner or horizontal edge in explosion drawing.
for(const [name,dark,mid,lit] of [['explosion_weak','ae553c91',amber,gold],['explosion_medium','da6449ad',gold,bone],['explosion','ff7954c4',gold,bone]]){
    const size=name==='explosion'?3:name==='explosion_medium'?2:1;
    function burst(){
        oval(15,15,7+size,7+size,dark);
        oval(15,15,size*2,2+size,mid+'d9');
        for(const [x,y] of [[2,6],[19,2],[27,9],[24,27],[8,23],[4,19]]){
            bar(x,y,2,2,mid);
            path(mid+'db',2,Math.round((x+15)/2),Math.round((y+15)/2),14,14);
        }
        bar(12,15,8,2,lit);
        bar(15,12,2,8,lit);
    }
    const base=draw(name,burst);
    const additional_tiles=['edge','corner'].map(id=>({
        id,fg:draw(name+'_'+id,()=>{
            for(const [w,c] of [[size+4,dark],[size,mid+'da']]) {
                const h=16-Math.floor(w/2);
                bar(id==='edge'?0:h,h,id==='edge'?32:32-h,w,c);
                if(id==='corner')bar(h,h,w,32-h,c);
            }
            burst();
        })
    }));
    entries.push({id:name,fg:base,rotates:true,multitile:true,additional_tiles});
}
writeFileSync(root+'tiles/entries.json',JSON.stringify(entries,null,2)+'\n');
const keycount=entries.reduce((p,e)=>p+[e.id].flat().length,0);
console.log(sprites.size+' images, '+keycount+' top-level keys');
const cols=10,rows=Math.ceil(sprites.size/cols);
grid=board(cols*36+4,rows*36+4);
bar(0,0,grid[0].length,grid.length,ink);
let s=0;
for(const spr of sprites.values()){
    let x=4+(s%cols)*36,y=4+Math.floor(s/cols)*36;
    bar(x,y,32,32,'253e50');
    spr.forEach((row,j)=>row.forEach((c,i)=>{
        if(!c)return;
        if(c.length===8){
            const alpha=parseInt(c.slice(6),16)/255;
            c=[0,2,4].map(i=>Math.round(parseInt(c.slice(i,i+2),16)*alpha+parseInt('253e50'.slice(i,i+2),16)*(1-alpha)).toString(16).padStart(2,'0')).join('');
        }
        dot(x+i,y+j,c);
    }));
    ++s;
}
save('contact.png',grid,3);
