'use strict';
// A single joint rig keeps hands, shoes, cap and pack registered across the pose table.
module.exports = function(emit) {
    const ink='#140f28';
    const p=(d,c='none',s=ink,w=3)=>`<path d="${d}" fill="${c}" stroke="${s}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round"/>`;
    const o=(x,y,w,h,c,s='none',t=2)=>`<ellipse cx="${x}" cy="${y}" rx="${w}" ry="${h}" fill="${c}" stroke="${s}" stroke-width="${t}"/>`;
    const group=(t,body)=>`<g transform="${t}">${body}</g>`;
    const tr=(x,y,body)=>group('translate('+x+' '+y+')',body);
    const colors={
        cap:['ff9461','ff3925','c40932','810b31'], skin:['fff3ce','ffcd94','f59a63','b34639'],
        hair:['70312a','381727','20142c'], tee:['ffffff','ffffff','9dd9ee','467ba4'],
        pants:['50c7fa','127be6','084092','161c55'], shoe:['ff784a','e9291a','831636'],
        pack:['ceff84','4efc64','0ba276','074c5d'],fire:['00cfff','ffffec','ffb915','ff4412']};
    const defs='<defs>'+Object.entries(colors).map(([k,a])=>
        '<linearGradient id="'+k+'" x2=".28" y2="1">'+a.map((v,i)=>'<stop offset="'+i/(a.length-1)+'" stop-color="#'+v+'"/>').join('')+'</linearGradient>').join('')+'</defs>';
    const g=name=>'url(#'+name+')';
    function face(front,back) {
        const eye=x=>o(x,1,6.8,9.3,'#fff')+o(x+2,1,4,7,ink)+o(x+3,-2,1.6,2,'white');
        const hair=p('M-28 -9Q-36 6 -26 15L-28 18Q-19 25 -8 19L23 10L25 -11Z',g('hair'));
        const cheek=back?'':p('M-21 -10Q-27 19 -3 23Q24 29 25 6L23 -14Z',g('skin'))+
            (front?'':p('M-25 -9Q-23 13 -15 12L-11 0Q-4 -1 -4 -11Z',g('hair'),'none'))+
            o(-20,7,7,7,g('skin'),ink)+o(-20,8,3,3,'#d1684d')+
            eye(front?-7:4)+eye(front?13:19)+
            p(front?'M-10 12Q3 24 13 12Q3 16 -10 12Z':'M1 12Q9 23 19 11Q10 14 1 12Z','#fff',ink,1.6)+
            o(front?3:14,8,5,3,'#f28355')+o(front?3:14,7,3,1.5,'#ffdea4');
        const cap=p('M-30 -6C-31 -37 18 -38 25 -14L25 -8Q3 -13 -30 -6Z',g('cap'))+
            p('M-27 -12Q-21 -23 -9 -24','none','#ffa274',2.4)+
            p('M-8 -10Q-7 -26 1 -28','none','#b00e2a',1.8)+
            o(-2,-29,5,2.4,'#ff5941',ink);
        const visor=back?p('M-13 -6L-12 -11Q0 -20 11 -10L12 -7Z',g('hair'))+p('M-15 -6L13 -7','none','#fb5035',4):
            o(front?0:12,-18,6,6,'#fff7d3')+p(front?'M-3 -18L0 -22L3 -18L0 -14Z':'M9 -18L12 -22L15 -18L12 -14Z','#ff3038','none')+
            p(front?'M-21 -9Q2 -16 25 -9Q29 -2 8 -5L-17 -5Z':'M-6 -9Q12 -15 38 -10Q47 -3 21 -4Z',g('cap'))+
            p(front?'M-14 -9L10 -10':'M5 -10L32 -10','none','#ffb17a',1.6);
        return hair+cheek+cap+visor;
    }
    function limb(x,y,k,l,a,b,leg,far,dir,shoeScale=1) {
        const tube='M'+x+' '+y+'L'+k+' '+l+'L'+a+' '+b;
        return p(tube,'none',ink,leg?19:15)+p(tube,'none',leg?(far?'#1254a5':g('pants')):(far?'#e6845b':g('skin')),leg?13:9)+
            (leg?tr(a,b,group('scale('+(dir*shoeScale)+' 1)',p('M-9 -4L6 -6L17 0Q22 9 10 9H-10Z',g('shoe'))+
                p('M-9 5H16','none','#f8ffff',4)+p('M3 -3L1 0M8 -2L6 0','none','#fff',2))):
                o(a,b,8,7,g('skin'),ink,3)+o(a-2,b-2,3,2,'#ffdea0'));
    }
    function pose(id) {
        const jet=id>=77, back=id>=71 && id<=73, jump=id===67||id===68, front=id===56;
        const left=id===68||(id>=57&&id<=59)||id>=80;
        const step=jet?(id-77)%3:back?id-71:front||jump?1:id-(left?57:53);
        const d=step-1, h=jet?-7:back?-2:jump?-4:front?0:step===1?0:2;
        const shoulder=67+h, waist=87+h;
        const leg=(side)=>{
            const x=side*7,s=d*side;
            if(jet) return limb(x,waist,20+x,93,26+x,103,true,side<0,1);
            if(jump) return limb(x,waist,x+side*15,89-side*7,x+side*29,103-side*5,true,side<0,side);
            if(back||front) return limb(x,waist,x*2,98+s*6,x*2.7,117+Math.min(s*14,0),true,false,side);
            // The original has a passing pose between opposite grounded strides.
            const stride=step===1?14:26, lead=step===2?-1:1;
            const footX=side*stride*lead, footY=step===1||footX>0?117:110;
            const kneeX=side*7+(footX-side*7)*.45;
            return limb(x,waist,kneeX,99,footX,footY,true,side<0,1,.8);
        };
        function arm(side){
            const x=side*12,s=side*d;
            if(back) return limb(x,shoulder,side*27,71+s*5,side*36,61+s*17,false,false);
            if(front) return limb(x,shoulder,x*1.65,78,x*1.9,87,false,false);
            if(jet) return limb(x,shoulder,x+5,77,x+21,77,false,side<0);
            if(jump) return limb(x,shoulder,x+side*14,69-side*6,x+side*26,60-side*16,false,side<0);
            return limb(x,shoulder,x-s*12,77+h,x-s*23+4,85-Math.abs(s)*13+h,false,side<0);
        }
        const tank=jet?tr(-32,50,p('M-11 44L-2 0L9 44L-1 '+(65+step*6)+'Z',g('fire'),'none')+
            p('M-13 42V7A12 12 0 0 1 11 7V42Z',g('pack'))+p('M-11 32H10L14 44H-15Z',g('tee'))+
            p('M-9 7H7','none','#fff',3)):'';
        const torso=tr(0,h,p('M-16 87L-15 76L-22 73Q-18 50 0 54Q19 53 21 73L15 76L17 87Z',g('tee'))+
            p('M-14 85H15L15 92H-14Z',g('pants'))+p('M-10 57Q0 68 10 57',g('skin')));
        const body=leg(-1)+leg(1)+tank+arm(-1)+torso+arm(1)+tr(front||back?0:3,34+h,face(front,back));
        return defs+group('scale(.125)',tr(66,0,group('scale('+(left?-1:1)+' 1)',body)));
    }
    for (const id of [53,54,55,56,57,58,59,67,68,71,72,73,77,78,79,80,81,82]) {
        emit(id,20,16,pose(id));
        if([53,57,71,73,77,80].includes(id)) emit('help/'+id,20,16,pose(id));
    }
    emit('hud/143',16,12,defs+group('scale(.125)',tr(58,52,group('scale(1.48)',face(false,false)))));
};
