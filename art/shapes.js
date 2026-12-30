'use strict';
// Common palette and drawing vocabulary. Local coordinates span 128 units per tile.
module.exports = function(emit) {
    const ink='#110e25';
    const p=(d,c='none',s='none',w=1)=>`<path d="${d}" fill="${c}" stroke="${s}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round"/>`;
    const o=(x,y,w,h,c,s='none',t=2)=>`<ellipse cx="${x}" cy="${y}" rx="${w}" ry="${h}" fill="${c}" stroke="${s}" stroke-width="${t}"/>`;
    const rect=(x,y,w,h,r,c)=>`<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${c}"/>`;
    const group=(t,body)=>`<g transform="${t}">${body}</g>`;
    const tr=(x,y,body)=>group('translate('+x+' '+y+')',body);
    const g=name=>'url(#'+name+')';
    const colors={
        brick:'f6a067 d24f33 bb382d 972338 741c35', brick2:'ffad66 de633b c8442d af2c30 7d1e30',
        blue:'68c6ff 3c76ca 224eaf 182f75 12173f', copper:'ffda83 e68e39 8f4129 4a2042 b56339',
        steel:'365476 8297af d4ecff ffffff 92aec7 537190 2a3656 141c38 527690',
        silver:'f5fffe 96b8cc 48577e 28294b 789baa',
        wood:'ffbc6c cd6c31 a04328 7c332a 44172a',
        purple:'f8a5fc b338c2 8523a5 461662 250f46',flame:'ff1749 f7350f ff7400 ffcb11 fff6af',
        leaf:'a7f548 56c733 0f9354 066051 0d3741',pine:'57d346 1da654 09694b 073743',
        rock:'f0b575 cb8052 a85c42 7c3840 502536', shale:'cf885e 9d5143 723444 3c2036',
        sea:'d0ffff 149ef3 1174cf 1b51b8 132975', bark:'402037 6b2e2a a65930 f0a550 af592c 703024 3d1a31',
        aqua:'144789 2d8be4 86e3ff 4dbdff 2067cc 173570'
    };
    const defs=Object.entries(colors).map(([k,a])=>
        '<linearGradient id="'+k+'" '+(k==='sea'?'gradientUnits="userSpaceOnUse" x2="0" y1="10" y2="128"':['bark','aqua'].includes(k)?'':'x2="0" y2="1"')+'>'+
        a.split(' ').map((v,i,b)=>'<stop offset="'+i/(b.length-1)+'" stop-color="#'+v+'"/>').join('')+'</linearGradient>').join('');
    function tile(n,body,extra=''){
        emit(n,16,16,'<defs>'+defs+extra+'</defs><g transform="scale(.125)">'+body+'</g>');
    }
    function repeat(f,n){return Array.from({length:n},(_,i)=>f(i)).join('');}
    return {p,o,rect,group,tr,g,ink,tile,repeat};
};
