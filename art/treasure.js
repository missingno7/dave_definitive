'use strict';
module.exports = function(emit) {
    // Work in texture coordinates, with the original 16-unit footprint.
    const rect=(x,y,w,h,r,c)=>`<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${c}"/>`;
    const path=(d,c,s='none',w=1)=>`<path d="${d}" fill="${c}" stroke="${s}" stroke-width="${w}" stroke-linejoin="round" stroke-linecap="round"/>`;
    const o=(x,y,r,c,h=r)=>`<ellipse cx="${x}" cy="${y}" rx="${r}" ry="${h}" fill="${c}"/>`;
    const gradient=(id,s,vertical=false)=>`<linearGradient id="${id}" ${vertical?'x2="0%" y2="100%"':''}>`+
      s.split(' ').map((c,i,a)=>`<stop offset="${i/(a.length-1)}" stop-color="#${c}"/>`).join('')+'</linearGradient>';
    const gold='url(#gold)', ink='#170f2b', silver='url(#steel)', ruby='url(#ruby)';
    const defs=gradient('gold','9a3e18 ff9c26 fff0a3 ffffe1 ffca3f ff9a18 d05d08 ffc735 fff399')+
        gradient('band','fffccb ffcb38 b94a09 76212a',true)+gradient('ruby','fff095 ff5058 e80436 8e023e',true)+
        gradient('steel','557395 c2edf9 ffffff 95acca 596889 32446b a6d0f9')+
        gradient('chrome','f6fffe dcecff 7e96b8 475175 171d40 64859c',true);
    function light(c) {
        return `<radialGradient id="glow"><stop stop-color="${c}" stop-opacity=".85"/><stop offset=".54" stop-color="${c}" stop-opacity=".25"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient>`;
    }
    function tile(n,body,glow,extra=''){
        emit(n,16,16,'<defs>'+defs+(glow?light(glow):'')+extra+'</defs><g transform="scale(.125)">'+
            (glow?o(64,64,64,'url(#glow)'):'')+body+'</g>');
    }
    function star(x,y,r,color='#fff') {
        return `<g transform="translate(${x} ${y}) scale(${r/20})">`+
            path('M0 -21 Q2 -2 17 0 Q2 2 0 21 Q-2 2 -17 0 Q-2 -2 0 -21Z',color)+'</g>';
    }
    // A broad crown, contrasting facets and a pinpoint reflection remain readable when minified.
    for(const [id,palette] of [
        [47,'0bdfff 95ffff ffffff 27ebff 119aba 0085d9 09428e 022f71 b7fffe'],
        [49,'ff3153 ffa99a fffbdd ff5046 ec001f b50c4e 83133d 530d39 ffe1b6']]){
        const a=palette.split(' ').map(c=>'#'+c);
        const f=(d,i)=>path(d,a[i],a[i],.8);
        const body=path('M10 49L36 24H92L118 49L64 105Z',a[6],ink,7)+
         path('M10 49L36 24H92L118 49L64 105Z',a[5],a[1],3)+
         f('M10 49L36 24L42 49Z',1)+f('M36 24H64L42 49Z',3)+f('M42 49L64 24L86 49Z',1)+
         f('M64 24H92L86 49Z',0)+f('M86 49L92 24L118 49Z',4)+
         f('M10 49H42L64 105Z',4)+f('M10 49L32 54L64 105Z',6)+
         f('M42 49L86 49L64 105Z',0)+f('M42 49L70 70L64 105Z',3)+
         f('M86 49L118 49L64 105Z',7)+f('M86 49L88 67L64 105Z',5)+
         f('M86 49L118 49L100 56Z',0)+f('M10 49L36 24L27 40Z',2)+
         path('M14 48H114M43 49L62 99M37 25H90', 'none',a[8],2)+
         path('M43 49L61 29L54 44L85 49Z',a[2])+star(37,34,21)+star(96,60,8,a[1]);
        tile(id,`<g transform="translate(6 8) scale(.91 .86)">${body}</g>`,a[0]);
    }
    tile(48,o(64,64,43,ink,38)+o(64,64,40,'url(#pearl)',35)+
        path('M29 63Q44 91 70 88Q91 87 101 66Q92 101 55 96Q33 90 29 63Z','#fc87ff')+
        path('M44 44Q67 27 88 47Q60 37 44 59Z','#ffd8ff')+
        o(48,46,9,'white',5)+star(48,45,20)+star(86,78,10,'#ffc4ff'),'#df29ff',
        '<radialGradient id="pearl" cx=".35" cy=".29" r=".75">'+
        '<stop stop-color="#fff"/><stop offset=".25" stop-color="#fa83ff"/><stop offset=".55" stop-color="#bb11ee"/><stop offset=".8" stop-color="#5a038e"/><stop offset="1" stop-color="#ff73fa"/></radialGradient>');
    const cup=path('M39 31H12Q12 67 48 67M89 31H116Q116 67 80 67','none',ink,13)+
        path('M39 31H12Q12 67 48 67M89 31H116Q116 67 80 67','none','url(#band)',8)+
        path('M39 28H10M89 28H118','none','#ffea84',3)+
        path('M34 22H94Q95 73 70 78Q67 93 86 98L90 105H38L42 98Q61 93 58 78Q32 72 34 22Z',gold,ink,5)+
        path('M36 29Q49 34 92 29L92 36Q52 42 36 36Z','#c86b0f')+
        path('M39 36Q45 73 63 72Q48 62 48 37Z','#fffecc')+
        path('M79 40L80 57Q90 50 89 38Z','#fff197')+
        rect(30,18,68,12,6,'url(#band)')+o(64,19,33,'#fffebe',4)+o(64,20,29,'#c6751b',2)+
        rect(53,76,22,6,3,'url(#band)')+rect(36,99,56,12,4,ink)+rect(39,99,50,8,2,'url(#band)')+
        path('M64 41L74 52L64 65L54 52Z',ruby,'#fff29a',2)+path('M57 51L64 44L63 52Z','#fff');
    for(let i=0;i<5;i++) tile(10+i,cup+star(31+i*15,[24,24,24,23,23][i],[11,22,12,6,3][i])+star(84,91,9),'#ffb920');
    tile(50,path('M17 95L8 36L40 63L64 25L88 63L120 36L111 95Z',gold,ink,6)+
        path('M17 95L12 48L42 75L64 36L86 75L116 48L111 95Z','url(#band)')+
        path('M17 85Q64 76 111 85L110 100Q64 93 18 100Z',gold,ink,3)+
        [ [10,33],[64,23],[118,33] ].map(([x,y])=>o(x,y,7,gold)).join('')+
        [28,64,100].map(x=>o(x,76,10,gold,13)+o(x,75,7,ruby,9)+o(x-2,71,2,'white')).join('')+star(62,23,20),'#ffaa00');
    tile(51,o(64,73,37,'none')+'<ellipse cx="64" cy="73" rx="36" ry="33" stroke="#35142b" stroke-width="18" fill="none"/>'+
        '<ellipse cx="64" cy="73" rx="36" ry="33" stroke="url(#gold)" stroke-width="12" fill="none"/>'+
        path('M34 22L49 13H79L94 22L81 48H47Z',ruby,gold,6)+
        path('M39 24H89L64 45Z','#e60224')+path('M39 24L52 15L64 24Z','#ffd68a')+star(49,20,20)+star(96,88,10),'#ffc121');
    tile(52,'<g transform="rotate(42 64 64)">'+rect(54,34,20,94,8,ink)+rect(58,40,12,84,6,silver)+
        path('M42 20L47 49L64 63L81 49L86 20L64 39Z',gold,ink,3)+
        path('M44 21L64 1L84 21L64 49Z','#00fd91','#adffb1',4)+path('M64 46V7L79 22Z','#028665')+
        rect(51,58,26,8,4,gold)+rect(53,109,22,10,5,gold)+star(51,17,14)+'</g>','#02f783');
    tile(4,[28,77].map(x=>rect(x,26,27,73,12,silver)+rect(x-4,85,35,11,3,'url(#chrome)')+
        path('M'+x+' 94h27l6 18h-39Z','url(#chrome)',ink,3)+rect(x-3,108,33,5,2,'#ffb537')).join('')+
        rect(36,10,56,81,20,ink)+rect(40,13,48,74,16,'url(#fuel)')+
        rect(40,30,48,10,2,silver)+rect(40,70,48,10,2,silver)+
        path('M69 40L51 58H62L58 69L78 51H67Z','white',ink,2),'#00c773',gradient('fuel','035055 4df82d d2ff97 38da08 037a46'));
    tile(20,path('M38 52H66Q76 86 41 78','none',silver,5)+
        path('M27 29H107V55H52L37 106Q17 111 8 100L23 55L12 47V29Z','url(#chrome)',ink,6)+
        path('M24 64H45L33 101H12Z','#92452c','#ff9943',2)+o(28,85,4,gold)+
        rect(14,26,103,23,4,'url(#chrome)')+rect(12,21,6,15,2,silver)+rect(103,21,11,6,2,silver)+
        rect(34,30,34,32,8,ink)+rect(37,32,28,26,5,'url(#chrome)')+rect(39,44,21,5,2,ink)+star(96,25,11),'#c5e1fc');
};
