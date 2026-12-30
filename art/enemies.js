const palettes={
 spider:{shell:'#c55727',lit:'#ff9976',deep:'#401c3f',rim:'#65ddca'},mite:{shell:'#ad45dd',lit:'#f6c0ff',deep:'#521a9b',rim:'#70f3ec'},
 sun:{shell:'#f23d35',lit:'#ffef72',deep:'#a40f39',rim:'#ffc24b'},weight:{shell:'#28c94c',lit:'#b9ff6b',deep:'#087d56',rim:'#9bffe6'},
 ufo:{shell:'#9aaacc',lit:'#b5ffdc',deep:'#087b9b',rim:'#7efbff'},brown:{shell:'#c47d43',lit:'#ffe2a2',deep:'#5b3444',rim:'#85e5df'},
 orb:{shell:'#2eae35',lit:'#c5ff76',deep:'#075c34',rim:'#b1ffe6'},coin:{shell:'#a8d0d5',lit:'#ffffff',deep:'#4d738c',rim:'#87fff0'}
};
function doc(w,h,inner,defs=''){
 const s=Math.min(w/28,h/20),tx=(w-28*s)/2,ty=(h-20*s)/2;
 return `<defs>${defs}</defs><g transform="translate(${tx} ${ty}) scale(${s})">${inner}</g>`;
}
const common=(p)=>`<linearGradient id="skin" x1="12%" y1="0%" x2="85%" y2="100%"><stop stop-color="${p.lit}"/><stop offset=".24" stop-color="${p.shell}"/><stop offset=".76" stop-color="${p.shell}"/><stop offset="1" stop-color="${p.deep}"/></linearGradient><radialGradient id="gloss" cx="28%" cy="18%" r="78%"><stop stop-color="${p.lit}" stop-opacity=".86"/><stop offset=".38" stop-color="${p.shell}" stop-opacity=".24"/><stop offset="1" stop-color="${p.deep}" stop-opacity=".06"/></radialGradient><linearGradient id="rim" x1="0%" y1="0%" x2="0%" y2="100%"><stop stop-color="${p.rim}"/><stop offset="1" stop-color="${p.deep}"/></linearGradient>`;
const outline='#21192c';
function path(d,fill,sw=.6,stroke=outline){return `<path d="${d}" fill="${fill}" stroke="${stroke}" stroke-width="${sw}" stroke-linecap="round" stroke-linejoin="round"/>`}
function ellipse(x,y,rx,ry,fill,sw=.6,stroke=outline){return `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="${fill}" stroke="${stroke}" stroke-width="${sw}"/>`}
function glow(x,y,r,c,opacity=.35){return `<circle cx="${x}" cy="${y}" r="${r}" fill="${c}" opacity="${opacity}"/>`}
function spider(f,w,h){const p=palettes.spider, leg=[-1,-.25,1,.25][f];let s='';
 // Eight articulated, offset legs, with luminous joints and tapered feet.
 for(const side of [-1,1]) for(let i=0;i<4;i++){
    const dy=(i%2?1:-1)*leg;
    const knee=14+side*(8+i*.8),y=2+i*3.4+dy;
    const d=`M${14+side*5} ${7+i*2}L${knee} ${y}Q${knee+side*1.6} ${y-.3} ${14+side*(12.8-i*.05)} ${y+4-dy}`;
    s+=path(d,'none',1.65,outline)+path(d,'none',.91,'#b5b3cc')+ellipse(knee,y,.56,.52,'#ffe7b5',.12);
 }
 s+=path('M10 14 L12 18 L13 14 M15 14L16 18L18 14','#ffefcc',.4);
 s+=ellipse(14,10,8.2,6,'url(#skin)',.65); s+=ellipse(14,10,7.6,5.5,'url(#gloss)',.1,'none');
 s+=path('M7.1 8.6 Q8.1 4.7 11 5.2 Q12.8 5.5 12.2 7.3Z','#f1b188',.4);
 // Four tiny polished eyes retain the source creature's spider identity without a cartoon face.
 for(const [x,y] of [[10.7,9],[13.2,8.2],[15.6,8.2],[18,9]]){s+=ellipse(x,y,1.1,1.3,'#e90014',.18);s+=ellipse(x-.15,y-.18,.23,.3,'#ffd3a0',.1,'none')}

 return doc(w,h,s,common(p));}
function mite(f,w,h){const p=palettes.mite;let s='';const phases=[0,11,22,33];
 const angles=[-150,-105,-68,-25,25,68,105,150]; for(let i=0;i<angles.length;i++){const a=(angles[i]+phases[f])*Math.PI/180, x=14+Math.cos(a)*5.7,y=10+Math.sin(a)*4.5, ex=14+Math.cos(a)*11.5,ey=10+Math.sin(a)*8.5;
  s+=path(`M${x} ${y} Q${14+Math.cos(a)*8} ${10+Math.sin(a)*6.8} ${ex} ${ey}`,'none',.8,i%2?p.rim:'#ddd5f3');s+=ellipse(ex,ey,.48,.42,p.lit,.12,'none');}
 s+=ellipse(14,10,7.3,6.1,'url(#skin)',.62);s+=ellipse(14,10,6.4,5.4,'url(#gloss)',.1,'none');
 for(const [x,y,r] of [[11,8,1.1],[16,7.7,.75],[17.7,11,1],[12.2,13,.7]])s+=ellipse(x,y,r,r*.75,'#f9d5ff',.2,'#63308a');
 s+=path('M9 10 Q10 8 11 10 M17 9 Q18 7 19 9','none',.55,'#521a7c');
 return doc(w,h,s,common(p));}
function sun(f,w,h){const p=palettes.sun;let s='';const pulse=[1,.5,-1,0][f];
 // Alternating long and short tapered corona tongues, animated by rotation.
 for(let i=0;i<20;i++){const a=(i/20*Math.PI*2)+f*.055,r1=6.4,r2=(i%2?13:15)+pulse;const x1=14+Math.cos(a)*r1,y1=10+Math.sin(a)*r1,x2=14+Math.cos(a)*r2,y2=10+Math.sin(a)*r2,xa=14+Math.cos(a+.12)*r1,ya=10+Math.sin(a+.12)*r1;
  s+=`<path d="M${x1} ${y1} Q${x2} ${y2} ${xa} ${ya}Z" fill="${i%3?'#f84d36':'#ffd34d'}" opacity=".92"/>`;
 }
 s+=ellipse(14,10,7.4,7.1,'url(#skin)',.68);s+=ellipse(14,10,6.6,6.2,'url(#gloss)',.1,'none');
 s+=ellipse(11.1,9.3,.55,.72,'#fff4a8',.15,'#ed8040');
 s+=ellipse(17.2,12.4,.42,.55,'#fff4a8',.15,'#ed8040');
 s+=ellipse(12.2,13,.32,.4,'#ff9b45',.1,'none');
 s+=glow(14,14,1.2,'#ffe584',.42);
 return doc(w,h,s,common(p));}
function weight(f,w,h){const p=palettes.weight,angle=[90,45,0,-45][f];let s=`<g transform="translate(14 10) scale(.91 .87) rotate(${angle}) translate(-14 -10)">`;
 s+=path('M7.6 8.1 L20.4 8.1 Q22 10 20.4 11.9 L7.6 11.9 Q6 10 7.6 8.1Z','url(#rim)',.48);
 for(const x of [6.8,21.2]){s+=ellipse(x,10,4.7,5.6,'url(#skin)',.62);s+=ellipse(x-.8,8.2,2.4,2.2,'url(#gloss)',.1,'none');s+=path(`M${x-1.5} 8.4 Q${x} 6.4 ${x+1.2} 8.5`,'none',.4,p.lit)}
 s+=ellipse(6.7,10,1.7,2.1,'#73f365',.2,'#13784a');s+=ellipse(21.3,10,1.7,2.1,'#73f365',.2,'#13784a');s+='</g>';
 return doc(w,h,s,common(p));}
function ufo(f,w,h,brown=false){const p=brown?palettes.brown:palettes.ufo;let s='';
 s+=ellipse(14,14.4,11.3,2.6,'#08172a',.1,'none');
 // saucer deck, layered rim and rounded glass canopy
 s+=path('M2.4 12 Q4.8 8.4 14 8.4 Q23.2 8.4 25.6 12 Q23.3 16.3 14 16.6 Q4.7 16.3 2.4 12Z','url(#skin)',.62);
 s+=path('M3 11.7 Q14 15.9 25 11.7','none',.76,p.rim);
 s+=path('M8.2 10 Q8.1 4.1 14 3.2 Q20 4.1 19.8 10 Q14 12 8.2 10Z','url(#skin)',.58);
 s+=path('M10 8.8 Q10 5 13.8 4.6','none',.65,p.lit);
 s+=ellipse(14,8.8,2.6,1.8,'url(#gloss)',.1,'none');
 for(let x=6;x<=22;x+=4)s+=ellipse(x,13.3,1.2,.7,(x-6)/4===f?'#fff':brown?'#ff9845':'#e31d61',.1,'none');

 return doc(w,h,`<g transform="translate(14 10) scale(${brown?1.12:1.75} 1.15) translate(-14 -10)">${s}</g>`,common(p));}
function orb(f,w,h){const p=palettes.orb;let s='';const theta=f*Math.PI/4;
 s+=ellipse(14,10,10.3,9.3,'url(#skin)',.62);s+=ellipse(14,10,9.7,8.8,'url(#gloss)',.1,'none');
 // fine cellular tracery turns with the original rotating sphere
 for(let i=0;i<6;i++){const a=theta+i*Math.PI/3, x=14+Math.cos(a)*7.5,y=10+Math.sin(a)*6.8;s+=ellipse(x,y,1.45,.82,'none',.42,i%2?p.rim:'#78d957');}
 s+=path('M9 7 Q11 4 14 5','none',.65,'#e1ff9d');s+=ellipse(10,6.2,.7,.5,'#f4ffce',.1,'none');
 s+=glow(14,10,2.1,'#d7ff70',.14);
 return doc(w,h,s,common(p));}
function coin(f,w,h){const p=palettes.coin;const rx=[10,6.2,2.4,6.7][f],cx=14,cy=10;let s='';
 s+=ellipse(cx,cy,rx,12.4,'url(#skin)',.68);s+=ellipse(cx,cy,Math.max(.5,rx-.8),11.6,'url(#rim)',.42,'#263c58');
 if(rx>2.3){s+=ellipse(cx,cy,Math.max(.35,rx-2.1),9.2,'url(#skin)',.48,'#d8e6d9');s+=path(`M${cx-rx*.55} 7.1 Q${cx} 4 ${cx+rx*.55} 7.1 M${cx-rx*.6} 12.8 Q${cx} 16 ${cx+rx*.6} 12.8`,'none',.45,'#faffee');s+=path(`M${cx-rx*.3} 6.8 L${cx+rx*.32} 13.4 M${cx+rx*.3} 6.8 L${cx-rx*.32} 13.4`,'none',.24,'#47718a');}
 else {s+=path(`M${cx} 3.5 L${cx} 16.5`,'none',.26,'#efffff');}
 s+=ellipse(cx-rx*.45,4.2,Math.max(.25,rx*.26),.65,'#fff',.1,'none');
 return doc(w,h,s,common(p));}
function bolt(w,h,color,frame){
 const flip=w===20 ? frame>=3 : frame===1;
 const radius=1+(frame%3)*.17;
 return `<defs><linearGradient id="tail"><stop stop-color="${color}" stop-opacity="0"/><stop offset="1" stop-color="${color}"/></linearGradient></defs>
 <g transform="${flip?'translate('+w+' 0) scale(-1 1)':''}">
 <path d="M0 .6L${w-3} .25V2.75L0 2Z" fill="url(#tail)"/>
 <ellipse cx="${w-3}" cy="1.5" rx="2.8" ry="${radius}" fill="${color}"/>
 <ellipse cx="${w-3}" cy="1.35" rx="2.1" ry=".7" fill="#ffffec"/>
 </g>`;
}
function explosion(f){
 const pts=[],t=f/11,scale=.48+.51*Math.sin(Math.PI*t*.85);
 for(let i=0;i<24;i++){
   const a=i/24*Math.PI*2+t*.9,r=(i%2?.62:1)*scale;
   pts.push(`${10+Math.cos(a)*9.52*r},${6.5+Math.sin(a)*6.12*r}`);
 }
 const dust=Array.from({length:10},(_,i)=>{
   const a=i*.628+t*.4,r=.66+t*.27;
   return glow(10+Math.cos(a)*8.9*r,6.5+Math.sin(a)*6*r,.55-t*.4,'#ffb644',.9);
 }).join('');
 return `<g opacity="${1-t*t*.86}"><polygon points="${pts.join(' ')}" fill="url(#blast)" stroke="#ff8035" stroke-width=".21"/><circle cx="10" cy="6.5" r="${4.5-3.8*t}" fill="url(#core)"/>${dust}</g>`;
}
module.exports=function(emit){
 const groups=[[89,28,20,spider],[93,24,20,mite],[97,24,21,sun],[101,24,22,weight],[105,18,8,(f,w,h)=>ufo(f,w,h,false)],[109,16,12,(f,w,h)=>ufo(f,w,h,true)],[113,16,16,orb],[117,16,20,coin]];
 for(const [base,w,h,draw] of groups)for(let f=0;f<4;f++)emit(String(base+f),w,h,draw(f,w,h));
 for(let f=0;f<6;f++)emit(String(121+f),20,3,bolt(20,3,'#ffce57',f));
 for(let f=0;f<2;f++)emit(String(127+f),12,3,bolt(12,3,'#b3ebff',f));
 const bdefs='<radialGradient id="blast"><stop stop-color="#fffbdc"/><stop offset=".2" stop-color="#fff273"/><stop offset=".46" stop-color="#ffaf39"/><stop offset=".72" stop-color="#fa5344"/><stop offset="1" stop-color="#a42c75" stop-opacity=".08"/></radialGradient><radialGradient id="core"><stop stop-color="#ffffff"/><stop offset=".55" stop-color="#fffbd1"/><stop offset="1" stop-color="#fffbd1" stop-opacity="0"/></radialGradient>';
 for(let f=0;f<4;f++)emit(String(129+f),20,13,`<defs>${bdefs}</defs>${explosion(f*3)}`);
 let strip=`<defs>${bdefs}</defs>`;for(let f=0;f<12;f++)strip+=`<g transform="translate(${f*20} 0)">${explosion(f)}</g>`;
 emit('clips/explosion',240,13,strip);
};
