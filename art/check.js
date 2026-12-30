'use strict';
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const sharp = require('sharp');

async function inspect() {
    const dir = path.join(__dirname, 'out', 'vga');
    const data = new Map();
    for(const file of fs.readdirSync(dir,{recursive:true}).filter(x=>x.endsWith('.png'))){
        const id=file.replaceAll('\\','/').slice(0,-4);
        const {data:bytes,info} = await sharp(path.join(dir,file)).ensureAlpha().raw().toBuffer({resolveWithObject:true});
        if(id.startsWith('backgrounds/')) {
            assert(info.width>=384 && info.height>=384,id);
            continue;
        }
        let count=0;
        for(let i=3;i<bytes.length;i+=4) if(bytes[i]) ++count;
        const empty=['0','font/normal/32','font/inverse/32'].includes(id);
        assert.equal(count===0,empty,'Blank artwork: '+id);
        data.set(id,{w:info.width,h:info.height,bytes});
    }
    const sprite=(id,w=16,h=16)=>{
        const value=data.get(String(id));
        assert(value,'Missing '+id);
        assert.deepEqual([value.w,value.h],[w*8,h*8],'Dimensions of '+id);
        return value.bytes;
    };
    for(let i=0;i<53;i++) sprite(i);
    for(const style of ['normal','inverse']){
        const frames=Array.from({length:4},(_,i)=>sprite(`font/${style}/${i+9}`,8,8));
        for(let i=0;i<frames.length;i++) for(let j=0;j<i;j++)
            assert(!frames[i].equals(frames[j]),`Repeated ${style} cursor frames ${i+9} and ${j+9}`);
    }
    for(const id of [53,54,55,56,57,58,59,67,68,71,72,73,77,78,79,80,81,82]) sprite(id,20,16);
    for(const id of [53,57,71,73,77,80]) assert(sprite('help/'+id,20,16).equals(sprite(id,20,16)));
    const columns=[[28,20],[24,20],[24,21],[24,22],[18,8],[16,12],[16,16],[16,20]];
    for(let i=0;i<32;i++) sprite(89+i,...columns[i>>2]);
    for(let i=121;i<=128;i++) sprite(i,i<127?20:12,3);
    const strip=sprite('clips/explosion',240,13);
    for(let y=0;y<104;y++)for(let x=0;x<1920;x+=160)
        for(const u of [x,x+159]) assert.equal(strip[(y*1920+u)*4+3],0,'Explosion crosses a frame');
    // A solid wall must stay opaque at the outer edges as well as inside each tile.
    for(const id of [1,3,5,17,18,19,...Array.from({length:5},(_,i)=>'submerged/'+(36+i))]){
        const bytes=sprite(id);
        for(let j=3;j<bytes.length;j+=4) if(bytes[j]!==255) throw Error('Hole in '+id+' at '+(j>>2));
    }
    const offset=(x,y)=>(y*128+x)*4;
    function compare(a,x,y,b,u,v,tolerance=0){
        const one=sprite(a),two=sprite(b);
        for(let c=0;c<4;c++)
            if(Math.abs(one[offset(x,y)+c]-two[offset(u,v)+c])>tolerance)
                throw Error('Mismatch '+a+' at '+x+','+y+' and '+b+' at '+u+','+v+' channel '+c);
    }
    for(let i=0;i<128;i++){
        for(const dir of ['left','both']) compare(dir+'/29',0,i,30,127,i);
        for(const dir of ['right','both']) compare(dir+'/29',127,i,30,0,i);
        for(const dir of ['left','right','both']) compare(dir+'/29',i,127,29,i,0);
        for(let j=36;j<=40;j++) {
            compare(j,i,127,'submerged/'+j,i,0,4);
            compare(j,0,i,36,127,i,2);
        }
        for(const id of [5,17]) {
            // The offset rows cross a tile boundary in the middle of a brick.
            if(i%64>=32) compare(id,0,i,id,127,i,18);
        }
    }
    console.log('Checked '+data.size+' images and strips, wall coverage, girder junctions and water joins.');
}
inspect().catch(e=>{console.error(e);process.exitCode=1;});
