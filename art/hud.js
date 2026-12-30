'use strict';
module.exports = function(emit) {
    const defs=`<defs>
        <linearGradient id="gold" x2="0" y2="1"><stop stop-color="#fffdd5"/><stop offset=".45" stop-color="#ffda54"/><stop offset=".51" stop-color="#ffae1c"/><stop offset="1" stop-color="#f36919"/></linearGradient>
        <linearGradient id="ice" x2=".10" y2="1"><stop stop-color="#ffffff"/><stop offset=".44" stop-color="#dfffff"/><stop offset="1" stop-color="#6acbe9"/></linearGradient>
        <linearGradient id="rim" x2="0" y2="1"><stop stop-color="#b5ecfe"/><stop offset=".32" stop-color="#417b9b"/><stop offset="1" stop-color="#142941"/></linearGradient>
        </defs>`;
    function text(x,y,size,label,ink,outline=0,offset=0,spacing=0,font='Arial'){
        const attrs=`x="${x}" y="${y}" text-anchor="middle" font-family="${font},sans-serif" font-weight="900" font-size="${size}" letter-spacing="${spacing}" stroke-linejoin="round"`;
        return (outline?`<text ${attrs} transform="translate(0 ${offset})" stroke-width="${outline}" stroke="#100f25" fill="#100f25">${label}</text>`:'')+
            `<text ${attrs} fill="${ink}">${label}</text>`;
    }
    for(let i=0;i<4;i++){
        const x=18+24*i;
        const glow=`<path transform="translate(${x} 20)" d="M0 -7L1 -1L6 0L1 1L0 7L-1 1L-6 0L-1 -1Z" fill="#ffffec"/>`;
        emit('title/'+(144+i),112,47,defs+
          '<g transform="skewX(-9) translate(5 0)">'+text(56,13,11.8,'DANGEROUS','url(#ice)',3,1,1.35)+
          text(56,39,33,'DAVE','#bd381e',5,3,-.6)+text(56,41,33,'DAVE','#af3019',1.8,0,-.6)+
          text(56,39,33,'DAVE','url(#gold)',0,0,-.6)+'</g>'+glow);
    }
    for(const [id,x,label] of [[133,30,'JETPACK'],[134,18,'GUN'],[135,31,'DAVES'],[136,30,'LEVEL'],[137,34,'SCORE']]){
        const gun=id===134?'<path d="M32 3H51V6H40L38 10H33L35 6H32Z" fill="url(#ice)" stroke="#06162d" stroke-width=".6"/><path d="M40 8H43V6" fill="none" stroke="#aadce2" stroke-width=".8"/>':'';
        emit('hud/'+id,62,11,defs+gun+text(x,8.65,7.15,label,'#ffdb85',.75,.3,.85));
    }
    emit('hud/138',176,14,defs+text(88,10.6,10,'GO THRU THE DOOR','url(#gold)',1,.55,.72));
    emit('hud/141',130,12,defs+'<rect x=".5" y=".5" width="129" height="11" rx="3" fill="url(#rim)" stroke="#8cccdf" stroke-width=".55"/><rect x="2" y="2" width="126" height="8" rx="2" fill="#081428"/>');
    emit('hud/142',2,4,'<rect width="1.85" height="4" rx=".28" fill="#65e4d7"/><path d="M.3.4h1.4" stroke="#d7fff1" stroke-width=".55"/>');
    for(let i=0;i<10;i++)emit('hud/'+(148+i),8,11,defs+text(4,8.8,9.3,i,'url(#ice)',.7,.3));
    emit('hud/border',320,2,defs+'<rect width="320" height="1" fill="url(#rim)"/>');
    for(const [id,w,label] of [[139,72,'WARP'],[140,68,'ZONE']])
        emit('warp/'+id,w,15,defs+text(w/2,12.4,14,label,'url(#ice)',1.8,.65,1.8));
};
