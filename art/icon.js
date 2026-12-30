'use strict';
// Render the life portrait directly at each Windows icon size.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require('sharp');

async function build() {
    let portrait;
    require('./hero')((id, w, h, svg) => { if (id === 'hud/143') portrait = svg; });
    if (!portrait) throw Error('Missing life portrait');
    const sizes = [16, 24, 32, 48, 64, 128, 256];
    const header = Buffer.alloc(6 + 16 * sizes.length);
    header.writeUInt16LE(1, 2);
    header.writeUInt16LE(sizes.length, 4);
    const images = [header];
    let offset = header.length;
    for (const [i, size] of sizes.entries()) {
        const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}" viewBox="0 -2 16 16">${portrait}</svg>`;
        const png = await sharp(Buffer.from(svg)).png().toBuffer();
        const pos = 6 + 16 * i;
        header[pos] = header[pos + 1] = size % 256;
        header.writeUInt16LE(1, pos + 4);
        header.writeUInt16LE(32, pos + 6);
        header.writeUInt32LE(png.length, pos + 8);
        header.writeUInt32LE(offset, pos + 12);
        images.push(png);
        offset += png.length;
    }
    fs.writeFileSync(path.join(__dirname, 'dave.ico'), Buffer.concat(images));
}
build().catch(e => { console.error(e); process.exitCode = 1; });
