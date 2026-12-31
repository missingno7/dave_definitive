# Dave Definitive development

The rules run as C11 without SDL, graphics or the original executable running. The client decodes game data at startup. See [the build instructions](../README.md#build-from-source) for the basic setup.

- `DEF_ENGINE` overrides the pinned Definitive Engine archive with a local source directory.
- `DAVE_DATA` enables tests using your local game files. At runtime use `--data-dir DIR` to read a different directory.
- `DAVE_RECON` points to an optional independent reference checkout, normally `../dave_recon`. Set `DAVE_REFERENCE_TESTS=OFF` to skip it.
- `DAVE_HD_PACK` points to the generated directory containing `vga/`. See [Aqueduct HD](../art/README.md).

## Controls and settings

For double-click startup place your own `DAVE.EXE` and `EGADAVE.DAV` in `dist/Dave/gamedata`. Installation leaves game files out. The original directory is read-only. An existing `DSCORES.DAV` can seed the score table. Normal play writes scores, control settings and presentation options under the SDL user preferences directory for Definitive/Dave.

Press Space on the title and use the arrows to leave the blinking start position. Up jumps, Ctrl fires and Alt toggles the jetpack when available. F1 opens help, F2 configures controls, sound and video, F9 pauses and Esc opens the game's quit prompt. F11 or Alt+Enter toggles fullscreen. F12 opens the output menu with filters, interpolation, HD art, stereo, mute and display scale. Display scale defaults to Fit, which preserves the 4:3 image while using the largest available window area. Integer keeps the logical image dimensions at whole-number multiples when the window permits. Stretch fills the output area. This menu pauses game time. Muting the host leaves native sound timing intact.

Gamepads map to default keys. Use the D-pad for directions, the south button for Up, west for Ctrl, east for Alt, north for Enter and Start for the output menu. On a touch screen, drag from the left side to steer. Up jumps. Hold Fire to start, then move to leave the blinking start position. Menu opens the host options. Use Touch controls or F2 inside these options to move or resize controls. Saving a layout persists it in the SDL preferences directory.

Space or Fire leaves the ending. At the initials prompt, use the physical keyboard, the touch grid or the gamepad. Move with the D-pad, select with south, delete with east and confirm with Start. The virtual keyboard waits for the game's cursor to accept each press. Original F-key dialogs still use keyboard shortcuts. Physical controllers and touch hardware have not been tested with this build.

Enable **Stereo** in F12 or pass `--stereo` to position effects at their logical screen coordinates. The default is mono. Global sounds stay centered. A sound only changes position when its tone starts. Ignored requests have no effect.

## Presentation

The desktop default is the original indexed VGA picture at 4:3 with Fit scaling and the Nearest filter. Interpolation and HD art start off. This repository has no Android app. Both rendering paths use the same palette for each display mode. VGA channels expand from 0–63 to 0–255 on import. Use F12 or `--interpolate` to draw the playfield as tiles and actors at the output resolution. Interpolation follows committed movement and may trail the current game position by one movement interval. Camera motion, player movement and monster steps have independent durations. The scene draws the HUD independently of camera motion. With HD enabled and a pack for the active display mode, it also draws the title, menus, help, level transitions, warp, ending and scores. The client maintains the indexed picture for instant switching and regression tests. The 4:3 view and collision coordinates stay fixed.

Install optional replacements next to the executable under `hd/cga`, `hd/ega` or `hd/vga`. Alternatively, `--hd-dir DIR` selects the parent of these directories and enables replacements. Use the mode's decimal image ID as the file name, for example `vga/0.bmp` for tile zero. For a live palette-linked replacement, save an 8-bit indexed BMP as `ID.idx.bmp`. Its indices use the current game palette, so palette changes recolor the replacement without changing the indexed framebuffer. Index zero is transparent for sprite images and tiles stay opaque. The loader prefers a valid indexed BMP, then an RGBA `ID.png` with straight alpha on SDL 3.4+, then a painted `ID.bmp` with RGB (255, 0, 255) transparency. A 16 by 16 tile accepts a square image at 32, 48, 64, 80, 96, 112 or 128 pixels. Sprites use the unshifted image ID and the same integer factors on both axes. Restart after editing files. Missing and invalid files retain the base art. The default build has no art dependency. [Aqueduct HD](../art/README.md) is a separate optional VGA pack. Set `DAVE_HD_PACK` to its generated root to install it and enable the real-pack test. On Windows, use `Dave HD.cmd` to launch it. F12 switches between HD and classic art. HD uses linear sampling by default and stores its filter separately.

Page images follow the same density and extension rules. Use the relative paths below inside each display mode directory.

| Stem | Contents |
|---|---|
| `hud/<id>`, `hud/border` | Score, lives, inventory, two-pixel fuel units and the horizontal rules |
| `font/normal/<code>`, `font/inverse/<code>` | 8 × 8 cells, decimal character codes |
| `title/<id>`, `panel/<id>`, `help/<id>`, `warp/<id>` | Animated logo pieces, F2 pictures, masked examples and tube signs |

In indexed packs, status icons, fuel units, help characters and warp signs use transparent index zero. Digits, borders, panel pictures and glyphs are opaque. The scene composes native XOR and partial-mask sprites over indexed art. An overlap with a replacement uses a cutout. HD mode omits stale native fragments left by tile rewrites.

To replace the explosion cycle, put a horizontal `explosion.idx.bmp`, `explosion.png` or `explosion.bmp` strip in `hd/cga/clips`, `hd/ega/clips` or `hd/vga/clips`. Use transparent index zero for indexed art, RGBA for PNG and magenta for painted BMP. Each frame has the original logical size at a uniform 1×–8× density. The clip loads on first use in each mode and follows the HD toggle. A missing or invalid clip falls back to individual sprite replacements and then to the original art.

The four original frames each last 13 retraces. A strip with any supported frame count spans the same 52 retraces and repeats until the explosion expires after 110 retraces. Only the game changes its position and lifetime.

## Verification

```powershell
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DDAVE_SDL=OFF -DDAVE_DATA=../dave_recon/assets
cmake --build build-core -j6
ctest --test-dir build-core --output-on-failure --no-tests=error
./build-core/dave_definitive.exe --data-dir ../dave_recon/assets --frames 20000
```

`--frames N` limits retraces, uses a fixed time-of-day input for attract mode and disables persistence. `--headless` defaults to 120 retraces. `--video cga|ega|vga` selects the starting adapter. `--dump-frame FILE` writes 64,000 row-major palette indices from the classic path even with enhanced output. Interactive diagnostics use `DEF_DEBUG` and `DEF_REPORT`.

Without `DAVE_DATA`, CTest runs the synthetic continuation checks and any available upstream tests. With local data, `game_scene` checks fractional motion, camera movement, slot reuse, cuts and simulation independence in all three modes. `reference_video` compares 20,000 retraces per mode against the independent C renderer on the same command batches. Set `-DDAVE_REFERENCE_TESTS=OFF` for a standalone build. With SDL, it also enables title comparisons and a simulated keyboard session with focus loss, menu pause, filter changes, mute, interpolation and readback of a synthetic HD tile. The reference executable runs on local copies under the build tree. Its phase-zero title is corrected for the two animated tiles using the initial phase measured in DOS. The original increments an uninitialized register (DI at CS:08B9). The same phase was observed at VGA startup and after score entry. The client applies the adapter phase at each title entry.

The optional DOS tests require Python 3.10+ and local VGA captures from `dave_recon/tools/oracle.py` with the scenario script, draw log, frame hashes and retraces. Set any subset of the four paths. The complete campaign capture also needs the resulting `game/DSCORES.DAV`. The tests read the captures offline.

```powershell
$oracle = './build/original/build/oracle'
cmake -S . -B build -DDAVE_LEVEL1=./build/original/level1/run1 "-DDAVE_ROUTE_123=$oracle/levels_1_to_3/run1" "-DDAVE_ROUTE_5=$oracle/warp_zone_level5/run1" "-DDAVE_CAMPAIGN=./build/route/verified"
cmake --build build -j6
ctest --test-dir build -R "dos_|logic_|sdl_pages" -V
$env:SDL_VIDEO_DRIVER='dummy'
$env:SDL_AUDIO_DRIVER='dummy'
$env:SDL_RENDER_DRIVER='software'
./build/page_test.exe ../dave_recon/assets --manifest build/observed-art.tsv
```

The SDL and logic-only runners replay held keys and same-time down/up pairs. The latter runs `dave_logic` with only rules and speaker data from `DAVE.EXE`. Both check 17 fields, wait positions and sound requests. The SDL runner also compares indexed images at tick boundaries, palettes when available, ordered top-level draws and selected arguments. It compares a separate 320 × 200 software scene readback against the classic output after every input sample.

| DOS capture | Tick heads | VGA frames | Ordered draws | Retraces | Sound requests | Final score |
|---|---:|---:|---:|---:|---:|---:|
| level1_complete | 944 | 943 | 1,902 | 2,138 | 183 | 3,200 |
| levels_1_to_3 | 5,213 | 5,212 | 15,570 | 7,406 | 685 | 11,350 |
| warp_zone_level5 | 14,181 | 14,180 | 42,632 | 17,859 | 2,943 | 20,300 |
| campaign | 33,542 | 33,541 | 133,178 | 40,896 | 9,606 | 53,550 |

The campaign uses a single VGA session from a clean score table, with keyboard input only. It visits the level 5 warp, returns, collects all ten trophies, wins with three lives left, accepts empty initials with Enter and returns to the title. The tests compare the 45 saved bytes. The first tick precedes graphics initialization, so only the native clear is checked there. The run has 11 palette snapshots and 40,897 scene comparisons. With `DAVE_HD_PACK`, the same route also checked 9,773,908 interpolated part selections for 8× replacements, including the explosion clip. Sound checks cover the requests and waits, not waveform identity.

The separate page test seeds doors, warp entrances and score states to exercise all ten transitions, four warp entrances, the ending and initials. Starting separately in each of the ten maps, it also compares every retrace of a 240-step movement, jump and fire script in CGA, EGA and VGA. It compares native pixels, then checks logical submissions with generated 2× page replacements. The TSV lists observed image stems, logical dimensions and submission counts. It does not enumerate unvisited poses. The Escape test visits all four cursor frames. `sdl_default_picture` reuses these scenarios and reads every pixel from the normal SDL picture draw at 320×240, before host controls. Title, play and DOS menus use the independent C renderer when available. The seeded scenarios use the classic indexed reference. SDL event tests cover two simultaneous fingers, cancellation, controller button combinations, removal during movement, focus loss and initials. Hardware input still needs a hands-on pass.

## Windows preview ZIP

Use a Release build with MinGW-w64 x64, SDL3 3.4+, SDL3_ttf and the generated Aqueduct HD pack. Run the tests above, including `sdl_hd_pack`. With Python 3.10+ and CMake on PATH, set `$SDL` and `$TTF` to the SDK prefixes containing `share/licenses`. Use the same libraries and toolchain used for the build. The preview used SDL3 3.4.16 and SDL3_ttf 3.2.2.

```powershell
python tools/package_windows.py --build build --data ../dave_recon/assets --sdl $SDL --ttf $TTF --mingw C:/msys64/mingw64
```

The script installs into a temporary directory, collects the runtime files, notices and verified art, then tests the extracted ZIP with a restricted PATH and dummy SDL drivers. It checks the missing-data instructions and compares the classic indexed output with and without the HD scene after 2,400 retraces. The ZIP and SHA-256 file appear in `dist/`. Never archive an existing play directory. It can contain game files, scores or local overrides.
