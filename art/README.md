# Aqueduct HD

This optional VGA pack uses a 128 × 128 illustration for each 16 × 16 map cell. The game still owns the collision map, pose selection, pickup timing and score. The pack contains no DOS program, maps, music or game data.

On Windows, start `Dave HD.cmd` in the installed game directory. The launcher selects VGA, HD art and interpolation. F12 can switch art and interpolation independently. HD art starts with linear sampling and has its own saved Linear or Nearest preference. The original filter setting is unchanged. The Windows preview includes the generated pack. Keep your own data under `gamedata`.

## Build and verify

The game needs SDL 3.4+ for PNG. The artwork build uses Node 24, sharp, the Windows Arial and Segoe UI fonts, and Python with Pillow. Font rasterization can vary across host installations.

Run from the client root after configuring a normal SDL build with `DAVE_DATA`.

```powershell
npm install --prefix art
node art/build.js
node art/check.js
./build/dave_definitive.exe --data-dir ../dave_recon/assets --export-pack build/faithful-reference
python tools/convert_aqueduct.py build/faithful-reference/pack.json art/out build/aqueduct
./build/dave_definitive.exe --data-dir ../dave_recon/assets --check-pack build/aqueduct
cmake -S . -B build "-DDAVE_HD_PACK=$((Resolve-Path build/aqueduct).Path)"
cmake --build build -j 4
ctest --test-dir build -j 3 --output-on-failure
cmake --install build --prefix dist/Dave
```

The Windows icon is checked in. Run `node art/icon.js` to rebuild it from the life portrait. See [LICENSE](../LICENSE) for the separate status of artwork and code.

The converter reads names and dimensions from the private reference manifest. Its output copies PNGs from `art/out`. Keep the reference folder private. Distribute the `aqueduct` folder, or set `DAVE_HD_PACK` to that folder for installation. Use a fresh output folder when rebuilding.

## Artwork

- `build.js` rasterizes the authored SVG paths and gradients at 8× and copies three landscape paintings unchanged. The converter maps the original level assignments onto named landscape slots in the manifest. The paintings pan over ten percent of their width. The control panel and HUD trim use separate plates. [Prompts and provenance](prompts.txt)
- `masonry.js`, `wild.js` and `shapes.js` define brick courses, stone, pipes, hazards and foliage. The manifest selects existing beam joints and submerged water using neighbour groups. It adds bevels to exposed brick edges and alternates the shade of interior brick columns.
- `hero.js` shares a joint rig between the player, help poses and life icon. `treasure.js` draws objects and pickups. The converter makes each crystal bob in a four-frame cycle with a separate phase per map cell and adds an attached glow. `enemies.js` supplies the eight enemy families, projectiles and a 12-frame explosion strip synced to the original 52-retrace cycle.
- `hud.js`, `pages.js` and `trim.js` provide the interface, title, controls, printable ASCII and the game's special frame, block and cursor glyphs. The four cursor glyphs (9–12) rotate the highlight by a quarter turn on each step. A glass panel backs transparent letters over gameplay.

`check.js` checks the intermediate art. The `sdl_hd_pack` test runs `page_test DATA --verify-hd build/aqueduct` under dummy SDL. It compares original pixels and scene submissions and requires 8× art or a clip for every observed part. It visits all ten level starts and includes seeded transitions. The full campaign test also checks the converted pack throughout the original DOS route when campaign references are configured.
