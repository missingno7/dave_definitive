// Smooth, high-resolution page typography and framed panel artwork.
// Every bitmap keeps the original eight-pixel or 32-by-24 logical footprint.
module.exports = function (emit) {
  const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&apos;'}[c]));
  for (let code=0; code<128; ++code) {
    if ((code < 32 && !(code >= 1 && code <= 12) && code !== 15) || code === 127) continue;
    const ch = code < 32 ? '' : String.fromCharCode(code);
    const plain = ch===' ' || !ch;
    // Text is drawn in a vector viewBox and rasterized by the pack builder at 8x.
    // The full-size stroke and warm shadow hold up when the game is scaled to HD.
    let normal = plain ? '' : `<text x="4" y="6.25" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-size="${code<32?7.2:7.4}" font-weight="700" fill="#071322" opacity=".8" stroke="#071322" stroke-width=".45" paint-order="stroke">${esc(ch)}</text><text x="4" y="5.85" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-size="${code<32?7.2:7.4}" font-weight="700" fill="url(#ink)">${esc(ch)}</text>`;
    if(code>=32 && !'WwmM@'.includes(ch)) normal='<g transform="translate(4 0) scale(1.25 1) translate(-4 0)">'+normal+'</g>';
    // Dave's control panel uses glyphs 1–8 as nine-slice frame edges.
    // Their strokes reach the same cell boundaries so adjacent glyphs join.
    const edges = ['','M8 1H3Q1 1 1 3V8','M0 1H8','M0 1H5Q7 1 7 3V8',
      'M1 0V8','M7 0V8','M1 0V5Q1 7 3 7H8','M0 7H8','M7 0V5Q7 7 5 7H0'];
    const frame = edges.map(d => '<path d="'+d+'" stroke="#091326" stroke-width="1.8" fill="none"/>'+
      '<path d="'+d+'" stroke="#73a5bd" stroke-width=".76" fill="none"/>'+
      '<path d="'+d+'" stroke="#e9f4f6" stroke-width=".25" fill="none"/>');
    if (frame[code]) normal = frame[code];
    const cursor = code >= 9 && code <= 12;
    if (cursor) normal = '<circle cx="4" cy="4" r="3" fill="#8b198e" stroke="#4d145d" stroke-width=".7"/>'+
      '<circle cx="4" cy="4" r="2.05" fill="#ee48df"/><g transform="rotate('+((code-9)*90)+' 4 4)">'+
      '<path d="M2.2 2.8Q3.4 1.7 5.1 2.2" fill="none" stroke="#ffd0fc" stroke-width=".65" stroke-linecap="round"/>'+
      '<circle cx="5.5" cy="5.5" r=".5" fill="#fff"/></g>';
    if (code===15) normal = '<path d="M4 0.6L6.9 6.7L4 5.2L1.1 6.7Z" fill="url(#ink)" stroke="#061020" stroke-width=".75" stroke-linejoin="round"/><path d="M4 5.2L6.4 7.4" stroke="#fff1bb" stroke-width=".7"/>';
    let inverse = normal.replace("url(#ink)", "#f5faff");
    if (frame[code]) inverse = frame[code].replace('#73a5bd','#c7a364');
    if (cursor)
      inverse = normal.replaceAll('#ee48df','#42dfb7').replaceAll('#8b198e','#145c58').replaceAll('#4d145d','#103e43').replaceAll('#ffd0fc','#d5fff0');
    if (code===15) inverse = '<path d="M4 0.6L6.9 6.7L4 5.2L1.1 6.7Z" fill="#122440" stroke="#ffe49a" stroke-width=".75" stroke-linejoin="round"/><path d="M4 5.2L6.4 7.4" stroke="#ffe49a" stroke-width=".7"/>';
    const defs = '<defs><linearGradient id="ink" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#fff5d5"/><stop offset=".48" stop-color="#f3d996"/><stop offset="1" stop-color="#d7a950"/></linearGradient><linearGradient id="gold" x2="0" y2="1"><stop stop-color="#ffeab2"/><stop offset=".5" stop-color="#d3a94f"/><stop offset="1" stop-color="#83602c"/></linearGradient><linearGradient id="metal" x2="0" y2="1"><stop stop-color="#f0f7fa"/><stop offset=".32" stop-color="#879bad"/><stop offset=".68" stop-color="#34465c"/><stop offset="1" stop-color="#d7e5ec"/></linearGradient></defs>';
    emit(`font/normal/${code}`, 8, 8, defs + normal);
    emit(`font/inverse/${code}`, 8, 8, defs + inverse);
  }

  // The original control panel places these eight pictures in VIDEO, SOUND
  // and CONTROL rows. They are complete icons, not pieces of a tiled panel.
  for (let id=0; id<=12; ++id) {
    const label=['CGA','EGA','VGA','EGA','VGA','','PC','KEYBD','1','2','','',''][id];
    const off=id===3||id===4;
    const monitor=id<=4;
    let body=`<defs><linearGradient id="case" x2="0" y2="1"><stop stop-color="#f5f8fa"/><stop offset=".45" stop-color="#a9b5c3"/><stop offset="1" stop-color="#596a7d"/></linearGradient><linearGradient id="screen" x2="0" y2="1"><stop stop-color="#213d5c"/><stop offset="1" stop-color="#08182c"/></linearGradient><linearGradient id="key" x2="0" y2="1"><stop stop-color="#e8edf2"/><stop offset="1" stop-color="#75879b"/></linearGradient><radialGradient id="glow"><stop stop-color="#5de8db" stop-opacity=".72"/><stop offset="1" stop-color="#31b8d0" stop-opacity="0"/></radialGradient></defs>`;
    if(monitor){
      const light=['#55e4d7','#9df26d','#ee65e1','#d2d7df','#d2d7df'][id];
      body+=`<ellipse cx="16" cy="11" rx="15" ry="13" fill="url(#glow)" opacity=".48"/><path d="M4 2Q3 2 3 3V15Q3 16 4 16H28Q29 16 29 15V3Q29 2 28 2Z" fill="url(#case)" stroke="#344357" stroke-width=".7"/><path d="M5 3.5H27V13.8H5Z" fill="url(#screen)" stroke="#29394d" stroke-width=".55"/><path d="M7 4.5H25V5.2H7Z" fill="#fff" opacity=".12"/><text x="16" y="10.8" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-size="${id<3?5.4:5}" font-weight="800" fill="${light}" stroke="#071426" stroke-width=".3" paint-order="stroke">${label}</text><circle cx="26.3" cy="14.7" r=".45" fill="#79f0c1"/><path d="M12 16L11 19H21L20 16M8 20H24Q25 20 25 21V22H7V21Q7 20 8 20Z" fill="url(#case)" stroke="#485a6f" stroke-width=".55"/>`;
      if(off) body+='<circle cx="16" cy="11" r="10.2" fill="#ed4255" fill-opacity=".18" stroke="#ed4255" stroke-width=".75"/><path d="M9 18L23 4" stroke="#fff0e7" stroke-width="1.7"/>';
    } else if(id===5){
      body+='<path d="M9 4Q16 1 23 4L29 10Q31 14 27 17L23 15Q16 18 9 15L5 17Q1 14 4 10Z" fill="url(#case)" stroke="#405069" stroke-width=".7"/><circle cx="11" cy="9" r=".85" fill="#08152a"/><circle cx="21" cy="9" r=".85" fill="#08152a"/><path d="M10 12Q16 17 22 12" fill="none" stroke="#e44ea9" stroke-width="1.5" stroke-linecap="round"/><path d="M14 4L16 2L18 4" fill="none" stroke="#fff" stroke-opacity=".7" stroke-width=".55"/>';
    } else if(id===6){
      body+='<path d="M4 9H8L15 4V20L8 15H4Z" fill="url(#case)" stroke="#3d5067" stroke-width=".65"/><path d="M17 8Q22 12 17 16M19 5Q27 12 19 19" fill="none" stroke="#8cebea" stroke-width="1.15" stroke-linecap="round"/><text x="23" y="22" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-weight="700" font-size="4.3" fill="#d5eaf4">PC</text>';
    } else if(id===7){
      body+='<path d="M3 4Q3 3 4 3H28Q29 3 29 4V18Q29 19 28 19H4Q3 19 3 18Z" fill="url(#case)" stroke="#3b4e63" stroke-width=".65"/><path d="M5 5H27V17H5Z" fill="#22344c"/><g fill="#bed2df" stroke="#53687d" stroke-width=".3">';
      for(let y=0;y<3;y++) for(let x=0;x<8;x++) body+=`<rect x="${6+x*2.6}" y="${6+y*3}" width="1.9" height="1.8" rx=".35"/>`;
      body+='</g><rect x="11" y="16" width="10" height="1.2" rx=".5" fill="#e6edf2"/><text x="16" y="23" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-size="3.4" font-weight="700" fill="#d8e6ef">KEYBD</text>';
    } else {
      const pad=id===10||id===12, crossed=id===11||id===12;
      if(pad) body+='<path d="M8 5Q5 5 4 9L2 17Q2 21 6 21L11 17H21L26 21Q30 21 30 17L28 9Q27 5 24 5Z" fill="url(#case)" stroke="#43536b" stroke-width=".75"/><path d="M7 9V15M4 12H10" stroke="#25364c" stroke-width="1.5" stroke-linecap="round"/><circle cx="22" cy="10" r="1.2" fill="#e85a6d"/><circle cx="25" cy="13" r="1.2" fill="#5adac8"/><circle cx="22" cy="16" r="1.2" fill="#e9c565"/>';
      else body+=`<path d="M16 3Q19 3 19 6V11L24 15Q26 17 24 19Q22 21 20 19L16 16L12 19Q10 21 8 19Q6 17 8 15L13 11V6Q13 3 16 3Z" fill="url(#case)" stroke="#43536b" stroke-width=".75"/><path d="M15 5V13M9 17L13 14" stroke="#25364c" stroke-width="1"/><circle cx="16" cy="5.2" r="1" fill="#ee6574"/><text x="22" y="10" text-anchor="middle" font-family="Segoe UI,Arial,sans-serif" font-size="6" font-weight="800" fill="#e9d477">${label}</text>`;
      if(crossed) body+='<circle cx="16" cy="12" r="10.2" fill="#ec4052" fill-opacity=".18" stroke="#ed4255" stroke-width=".75"/><path d="M9 19L23 5" stroke="#fff0e7" stroke-width="1.7"/>';
    }
    emit(`panel/${id}`,32,24,body);
  }
};
