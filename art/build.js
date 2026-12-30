'use strict';
const fs = require('node:fs');
const path = require('node:path');
const sharp = require('sharp');

const out = path.join(__dirname, 'out', 'vga');
const jobs = new Map();
function emit(key, w, h, body) {
    key = String(key);
    if (jobs.has(key)) throw Error('Duplicate sprite ' + key);
    jobs.set(key, async () => {
        const file = path.join(out, key + '.png');
        fs.mkdirSync(path.dirname(file), {recursive:true});
        const svg = '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="'+w*8+'" height="'+h*8+'" viewBox="0 0 '+w+' '+h+'">'+body+'</svg>';
        try {
            await sharp(Buffer.from(svg)).ensureAlpha().png().toFile(file);
        } catch(e) { throw Error(key + ': ' + e.message); }
    });
}
const targets = process.argv.slice(2);
for (const name of targets.length ? targets : ['treasure','masonry','wild','hero','enemies','hud','pages','trim']) require('./'+name+'.js')(emit);
if (!targets.length) fs.cpSync(path.join(__dirname,'backgrounds'), path.join(out,'backgrounds'), {recursive:true});
Promise.all(Array.from(jobs.values(),job=>job())).then(()=>console.log('Rendered '+jobs.size+' sprites in '+out));
