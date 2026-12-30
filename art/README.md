# Aqueduct HD

This optional VGA pack uses a 128 × 128 illustration for each 16 × 16 map cell. The game still owns the collision map, pose selection, pickup timing and score. The pack contains no DOS program, maps, music or game data.

On Windows, start `Dave HD.cmd` in the installed game directory. The launcher selects VGA, HD art and interpolation. F12 can switch art and interpolation independently. HD art starts with linear sampling and has its own saved Linear or Nearest preference. The original filter setting is unchanged. The Windows preview includes the generated pack. Keep your own data under `gamedata`.

## Build and verify

The game needs SDL 3.4+ for PNG. Only the offline artwork build needs Node 24, sharp and the Windows Arial and Segoe UI fonts. The generated images are ready for use without Node. Font files are not included. Rasterization can vary across host font installations.

Run from the client root after configuring a normal SDL build with `DAVE_DATA`.

```powershell
npm install --prefix art
node art/build.js
node art/check.js
cmake -S . -B build "-DDAVE_HD_PACK=$((Resolve-Path art/out).Path)"
cmake --build build -j 6
ctest --test-dir build -j 3 --output-on-failure
cmake --install build --prefix dist/Dave
```

The Windows icon is checked in. Run `node art/icon.js` to rebuild it from the life portrait. See [LICENSE](../LICENSE) for the separate status of artwork and code.

An empty `DAVE_HD_PACK` keeps the standard build independent. Use a fresh output directory when changing the set of stems. Installation does not remove other packs or user overrides.

## Artwork

- `build.js` rasterizes the authored SVG paths and gradients at 8× and copies three landscape paintings unchanged. [Prompts and provenance](prompts.txt) cover the built-in image generation step. The paintings sit behind the playable plane and pan over ten percent of their width. `backgrounds/levels.txt` assigns one plate per level in order. Zero selects `default.png`. The control panel and HUD trim use separate plates.
- `masonry.js`, `wild.js` and `shapes.js` define the repeating courses of brick and stone, pipes, hazards and foliage. A vertical beam uses `left/29`, `right/29` or `both/29` at a horizontal connection. The lower water cells use `submerged/36` through `submerged/40`. Missing variants retain the ordinary tile. The adapter checks visible tile IDs before drawing and never writes to the map.
- `hero.js` shares a joint rig between the player, help poses and life icon. Walking uses two opposing strides and the original shared passing pose. `treasure.js` draws objects and pickups. `enemies.js` supplies the eight enemy families, projectiles and a 12-frame explosion strip synced to the original 52-retrace cycle.
- `hud.js`, `pages.js` and `trim.js` provide the interface, title, controls, printable ASCII and the game's special frame, block and cursor glyphs. The four cursor glyphs (9–12) rotate the highlight by a quarter turn on each step. A glass panel backs transparent letters over gameplay.

`check.js` checks alpha coverage, dimensions, blank images, explosion frame boundaries and specific edge pairs. The optional `sdl_hd_pack` test runs `page_test DATA --verify-hd art/out` under dummy SDL. It compares original pixels and scene submissions, then requires actual 8× art or the matching clip for every observed part. The test visits all ten level starts and includes seeded transitions. It does not certify every route or replace DOS capture comparisons.
