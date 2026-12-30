'use strict';
module.exports = function(emit) {
    const {p,o,rect,group,tr,g,ink,tile,repeat}=require('./shapes')(emit);
    function stone(x,y,w,h,shade){
        const d='M4 13L16 2H'+(w-21)+'L'+(w-2)+' 14V'+(h-10)+'L'+(w-13)+' '+(h-2)+'H12L2 '+(h-16)+'Z';
        return tr(x,y,p(d,g(shade), '#492338',3)+
            p('M5 19L16 4H'+(w-21)+'L'+(w-7)+' 13L'+(w-23)+' 9L23 10Z','#ffcb86')+
            p('M5 21L19 11L13 19L10 36Z','#ec9855')+
            p('M14 '+(h-6)+'l8 -6l'+(w-44)+' 1l14 -6l-7 11Z','#582736')+
            o(25,21,6,3,'#ffb875')+o(34,26,3,2,'#ffb066')+
            (w>70?p('M62 2L50 21L60 17L51 31L68 13L58 17L73 2Z','#85473c'):''));
    }
    const base=rect(0,0,128,128,0,'#3d2232');
    const rock=base+stone(0,0,82,62,'rock')+stone(82,0,46,62,'shale')+
        stone(-27,62,80,66,'rock')+stone(53,62,48,66,'shale')+stone(101,62,80,66,'rock');
    const seam=base+stone(-26,0,80,74,'shale')+stone(54,0,48,74,'rock')+stone(102,0,80,74,'shale')+
        stone(0,74,60,54,'shale')+stone(60,74,68,54,'rock');
    tile(18,rock);
    tile(1,seam);
    // Keep the rock course unrotated even when clipping one of its four corners.
    for(const [i,d,edge] of [[21,'M0 0V128H128Z','M0 0L128 128'],[22,'M0 0H128L0 128Z','M0 128L128 0'],
            [23,'M0 0H128V128Z','M0 0L128 128'],[24,'M0 128H128V0Z','M0 128L128 0']]){
        tile(i,'<g clip-path="url(#slope)">'+rock+p(edge,'none',ink,13)+p(edge,'none','#ffb764',8)+'</g>',
            '<clipPath id="slope">'+p(d,'white')+'</clipPath>');
    }
    const leaf=(x,y,a,s,col)=>group('translate('+x+' '+y+') rotate('+a+') scale('+s+')',
        p('M0 0Q-22 -15 0 -35Q21 -14 0 0Z',g(col),'#0c4e41',1.8)+p('M0 -3Q-7 -18 0 -31Q-3 -18 0 -3','#96e64e'));
    tile(32,repeat(i=>leaf(i*8+3,134,Math.sin(i*2)*36,.67+.26*Math.cos(i*3),i%2?'leaf':'pine'),16)+
        repeat(i=>leaf(i*14+4,141,25,.7,'leaf'),10));
    tile(33,rect(12,0,104,128,0,ink)+rect(16,0,96,128,0,g('bark'))+
        repeat(i=>tr(21+i*14,0,p('M0 0C0 49 '+(i%2?-12:10)+' 88 0 128','none','#703229',3)+
            p('M3 0C3 49 '+(i%2?-9:13)+' 88 3 128','none','#cf7737',1.5)),7)+
        o(68,65,13,22,'#ac552c','#e99544',3)+o(68,65,7,15,'#703127')+o(70,62,3,8,'#883625'));
    // A wrapping canopy repeats every four rows. Corner silhouettes clip
    // only the two exposed edges and never change the facing of the leaves.
    for(const id of [34,35,43,44,45,46]){
        let canopy=rect(0,0,128,128,0,'#085540');
        for(let row=0;row<6;row++)for(let col=-1;col<6;col++){
            const t=(row%4)*5+(col+5)%5;
            canopy+=leaf(col*25.6+(row%2)*12,row*32+4,Math.sin(t*7)*35,1.42+.18*Math.cos(t*3),
                (t+(id===34?1:0))%3?'pine':'leaf');
        }
        if(id<=35) {tile(id,canopy);continue;}
        const corner='M0 128Q0 90 14 84Q6 60 41 47Q47 15 73 19Q86 1 128 0V128Z';
        const flip='translate('+(id%2===0?128:0)+' '+(id>=45?128:0)+') scale('+(id%2===0?-1:1)+' '+(id>=45?-1:1)+')';
        const mask='<path transform="'+flip+'" d="'+corner+'"/>';
        tile(id,'<g clip-path="url(#canopy)">'+canopy+'</g>','<clipPath id="canopy">'+mask+'</clipPath>');
    }
    for(let i=0;i<5;i++){
        const a=i/5*Math.PI*2;
        const wave=offset=>'M0 '+offset+'h4C24 '+(offset+9*Math.sin(a))+' 42 '+(offset-8*Math.cos(a))+
            ' 64 '+offset+'S104 '+(offset-9*Math.sin(a))+' 124 '+offset+'h4';
        const bubbles=repeat(j=>{
            const x=16+(j*43)%96,y=117-(j*19+20*i)%90,r=3+(j%3)*1.6;
            return o(x,y,r,r,'none','#78dcff',1.7)+o(x-1,y-2,1.6,1.3,'#d7ffff');
        },6);
        tile('submerged/'+(36+i),rect(0,0,128,128,0,'#132975')+bubbles);
        tile(36+i,p(wave(10)+'V128H0Z',g('sea'))+p(wave(11),'none','#9afaff',5)+p(wave(23),'none','#47cfff',2)+bubbles);
    }
    const star=(x,y,r)=>tr(x,y,group('scale('+r/10+')',p('M0 -11Q1 -1 9 0Q1 1 0 11Q-1 1 -9 0Q-1 -1 0 -11Z','#fff7cd')));
    tile(41,star(22,28,5)+star(85,71,9)+o(50,103,2,2,'#fffef9'));
    tile(42,p('M91 13C-20 1 12 144 99 107C49 95 39 42 91 13Z','#fff6c1','#94d2f7',3)+star(30,26,9)+star(94,60,6));
};
