'use strict';
module.exports = function(emit) {
    const {p,o,rect,group,tr,g,ink,tile,repeat}=require('./shapes')(emit);
    tile(0,'');
    // Stagger the bond by half a brick on alternate courses. Wrap each whole
    // brick before clipping, including the bevel, chips and highlight.
    function brick(x,y,row,blue){
        let seed=row+1;
        const random=()=>{seed=(seed*16807)%2147483647;return seed/2147483647;};
        const face=blue?'blue':(row===0||row===3?'brick2':'brick');
        return tr(x,y,rect(1,1,125,30,6,blue?'#0c1134':'#45142a')+rect(2,1,123,27,5,g(face))+
            p('M3 19L4 6Q4 3 12 3H114L119 5L80 6L68 5L24 6L9 8Z',blue?'#91ddff':'#ffb567')+
            p('M4 23Q68 29 120 22L124 12L123 25Q123 28 116 28H10Z',blue?'#142760':'#7b2130')+
            p('M5 6L5 20M10 4H36','none',blue?'#c3efff':'#ffd89c',1.4)+
            '<g opacity=".24">'+repeat(i=>o((z=>Math.abs(z-64)<7?z+16:z)(9+random()*109),9+random()*12,random()*4+1,random()*1.7+.3,i%4?'#420b25':'#ffdf97'),15)+'</g>'+
            (row===1?p('M86 1L78 11L83 9L75 18L91 6L87 7L97 1Z',blue?'#193461':'#952835'):''));
    }
    for (const [id,blue] of [[17,false],[5,true]]) {
        tile(id,rect(0,0,128,128,0,blue?'#09102c':'#341326')+
            repeat(i=>i%2?brick(-64,i*32,i,blue)+brick(64,i*32,i,blue):brick(0,i*32,i,blue),4));
    }
    const rivet=(x,y)=>o(x,y,8,8,ink)+o(x,y-1,6,6,g('silver'))+o(x-2,y-3,2,2,'white');
    tile(3,rect(0,0,128,128,0,ink)+rect(0,3,128,120,0,g('steel'))+
        rect(0,22,128,84,0,ink)+rect(0,26,128,75,0,g('silver'))+
        rect(1,28,125,69,6,'#526384')+rivet(30,61)+rivet(98,61)+
        rect(0,6,128,4,0,'#defafa')+rect(0,108,128,4,0,'#c7eaff'));
    tile(19,rect(0,0,128,128,0,g('aqua'))+rect(32,0,7,128,0,'#91dfff')+
        rect(49,0,5,128,0,'#cbf3ff')+rect(110,0,3,128,0,'#449cc9'));
    const pipe=rect(0,9,92,111,0,ink)+rect(0,13,91,103,0,g('steel'))+
        rect(0,23,87,3,0,'#c1faff')+rect(0,94,83,4,0,'#365478')+
        rect(62,3,31,122,6,ink)+rect(65,7,27,114,4,g('steel'))+
        o(94,64,33,61,g('silver'),ink,3)+o(96,65,24,51,'#192444',ink,4)+o(98,60,21,45,ink)+
        p('M74 31Q92 -12 112 27','none','#effffe',3)+rivet(72,58);
    tile(15,pipe);
    tile(16,group('translate(128 0) rotate(90)',pipe));
    const gate='M8 128V55A56 52 0 0 1 120 55V128Z';
    tile(2,p(gate,g('copper'),ink,5)+p('M18 127V55A46 42 0 0 1 110 55V127Z',g('wood'),ink,4)+
        repeat(i=>tr(34+i*20,0,p('M0 '+[26,18,18,26][i]+'V126','none','#68242a',3)+
            p('M3 32V93','none','#dd8442',2)+p('M9 42Q5 66 12 64L8 84','none','#82332a',2)),4)+
        [48,97].map(y=>tr(0,y,p('M16 0H63L74 7L63 13H16Z',g('silver'),ink,2)+rivet(28,7))).join('')+
        o(94,74,13,12,g('copper'),ink,3)+o(91,70,6,5,'#fff688')+
        p('M55 5H73L70 20H58Z',g('copper'),ink,2)+rect(5,120,118,8,2,g('copper')));
    for(let i=0;i<4;i++){
        const tongue=(x,y,w,phase)=>group('translate('+x+' 128) scale('+w+' '+y+')',
            p('M-25 0Q-42 -24 -20 -61Q-20 -44 -14 -45Q-25 -77 '+phase+' -108Q-3 -84 17 -71Q30 -59 17 -37Q28 -39 30 -60Q49 -25 28 0Z',g('flame'))+
            p('M-18 0Q-26 -21 -8 -40L-5 -24Q10 -42 6 -59Q36 -12 16 0Z','#ffe636')+
            p('M-10 0Q6 -8 3 -32Q20 -4 9 0Z','#fffbea'));
        const u=Math.sin(i*Math.PI/2),v=Math.cos(i*Math.PI/2);
        tile(6+i,rect(0,101,128,27,0,g('flame'))+
            tongue(22,.93+.1*u,.82,-18*v)+tongue(102,.91-.12*u,.8,18*v)+tongue(62,1.08+.085*v,1,23*u)+
            p('M0 49Q8 31 16 22Q14 42 23 35Q34 26 37 '+(14+6*u)+'Q39 29 47 31Q59 30 63 13Q75 29 84 32Q98 35 108 '+(16+6*v)+'Q111 42 128 49V114H0Z',g('flame'))+
            p('M0 51Q18 32 22 47Q35 '+(14+10*u)+' 42 44Q51 56 66 27Q79 55 84 42Q106 '+(20+12*v)+' 105 35Q111 53 128 51V73H0Z','#ffbc0a')+
            o(37+6*u,23+10*v,2,5,'#ffb731')+o(100,14+6*u,3,6,'#ff4a26')+rect(0,123,128,5,0,'#fff5b0'));
        const zap=(x,k)=>'M'+x+' 0l'+(k*7)+' 21l'+(-k*13)+' 24l'+(k*20)+' 35l'+(-k*22)+' 19L'+x+' 128';
        const curve=zap(28,i%2?1:-1)+zap(64,i<2?.92:-.92)+zap(99,i%3?-1:1);
        tile(25+i,'<g opacity=".27">'+p(curve,'none','#bc0dff',23)+'</g>'+p(curve,'none','#d833ff',10)+p(curve,'none','#ffeaff',3));
    }
    function girder(open){
        return rect(0,0,128,81,0,ink)+rect(0,3,128,73,0,'#461741')+
            repeat(i=>o(i*32+16,40,13,14,ink)+o(i*32+15,41,9,10,open?'#892586':'#180e32'),4)+
            [2,55].map(y=>tr(0,y,rect(0,0,128,22,0,g('purple'))+
                repeat(i=>rivet(i*32+16,10),4))).join('');
    }
    const post=group('translate(105 0) rotate(90)',girder(true));
    tile(29,post);
    tile('both/29',girder(true)+post);
    tile('left/29',tr(-64,0,girder(true))+post);
    tile('right/29',tr(64,0,girder(true))+post);
    tile(30,girder(true));
    tile(31,girder(false));
};
