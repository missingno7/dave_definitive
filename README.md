# Dave on Definitive Engine

Windows client tested with Definitive Engine `7754185`. The native C11 rules run without SDL, game art or a graphics device. The client imports the owner's original data and never executes the DOS program. Optional reference checks use a separate checkout.

## Build and play

Build beside `definitive_engine` or set `DEF_ENGINE`. Set `DAVE_DATA` to your own data directory. Only the optional reference tests need `dave_recon` (set `DAVE_RECON` to override its location). Use CMake 3.20+, a C11/C++20 toolchain and SDL3 and SDL3_ttf 3.2+ development packages. With MinGW and Ninja on PATH, run the following from this checkout.

```powershell
$SDL = 'C:/tools/sdl3-3.4.16-mingw/SDL3-3.4.16/x86_64-w64-mingw32'
$TTF = 'C:/tools/sdl3_ttf-3.2.2/mingw/SDL3_ttf-3.2.2/x86_64-w64-mingw32'
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSDL3_DIR=$SDL/lib/cmake/SDL3" "-DSDL3_ttf_DIR=$TTF/lib/cmake/SDL3_ttf" -DDAVE_DATA=D:/Prog/dave_recon/assets
cmake --build build -j6
ctest --test-dir build --output-on-failure --no-tests=error
./build/dave_engine.exe --data-dir ../dave_recon/assets
cmake --install build --prefix dist/Dave
```

For double-click startup place your own `DAVE.EXE` and `EGADAVE.DAV` in `dist/Dave/gamedata`. Installation leaves game files out. The original directory is read-only. An existing `DSCORES.DAV` can seed the score table. Normal play writes scores, control settings and presentation options under the SDL user preferences directory for Definitive/Dave.

Press Space on the title and use the arrows to leave the blinking start position. Up jumps, Ctrl fires and Alt toggles the jetpack when available. F1 opens help, F2 configures controls, sound and video, F9 pauses and Esc opens the game's quit prompt. F11 or Alt+Enter toggles fullscreen. F12 opens the output menu with filters, interpolation, HD art, stereo, mute and display scale. Display scale defaults to Fit, which preserves the 4:3 image while using the largest available window area. Integer keeps the logical image dimensions at whole-number multiples when the window permits. Stretch fills the output area. This menu pauses game time. Muting the host leaves native sound timing intact.

Gamepads map to default keys. Use the D-pad for directions, the south button for Up, west for Ctrl, east for Alt, north for Enter and Start for the output menu. Use the keyboard for text and confirmation prompts. Physical gamepads and mobile touch play remain unverified.

Enable **Stereo** in F12 or pass `--stereo` to position effects at their logical screen coordinates. The default is mono. Global sounds stay centered. A sound only changes position when its tone starts. Ignored requests have no effect.

## Presentation

The default path keeps the original ordered indexed drawing. Both paths use the same palette for each display mode. VGA channels expand from 0–63 to 0–255 on import. Use F12 or `--interpolate` to draw the playfield as tiles and actors at the output resolution. Interpolation follows committed movement and may trail the current game position by one movement interval. Camera motion, player movement and monster steps have independent durations. Menus, transitions and status bars use the classic picture. The enhanced path uses cutouts for XOR sprites, so overlapping colors can differ. The 4:3 view and collision coordinates stay fixed.

Install optional replacements next to the executable under `hd/cga`, `hd/ega` or `hd/vga`. Alternatively, `--hd-dir DIR` selects the parent of these directories and enables replacements. Use the mode's decimal image ID as the file name, for example `vga/0.bmp` for tile zero. For a live palette-linked replacement, save an 8-bit indexed BMP as `ID.idx.bmp`. Its indices use the current game palette, so palette changes recolor the replacement without changing the indexed framebuffer. Index zero is transparent for sprite images and tiles stay opaque. The loader prefers a valid indexed BMP, then tries the painted `ID.bmp` format with RGB (255, 0, 255) transparency. A 16 by 16 tile accepts a square BMP at 32, 48, 64, 80, 96, 112 or 128 pixels. Sprites use the unshifted image ID and the same integer factors on both axes. Restart after editing files. Missing and invalid files retain the base art. No replacements are bundled.

To replace the explosion cycle, put a horizontal `explosion.idx.bmp` or `explosion.bmp` strip in `hd/cga/clips`, `hd/ega/clips` or `hd/vga/clips`. Use transparent index zero for indexed art or magenta for painted art. Each frame has the original logical size at a uniform 1×–8× density. The clip loads on first use in each mode and follows the HD toggle. A missing or invalid clip falls back to individual sprite replacements and then to the original art.

The four original frames each last 13 retraces. A strip with any supported frame count spans the same 52 retraces and repeats until the explosion expires after 110 retraces. Only the game changes its position and lifetime.

## Verification

```powershell
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DDAVE_SDL=OFF -DDAVE_DATA=D:/Prog/dave_recon/assets
cmake --build build-core -j6
ctest --test-dir build-core --output-on-failure --no-tests=error
./build-core/dave_engine.exe --data-dir ../dave_recon/assets --frames 20000
```

`--frames N` limits retraces, uses a fixed time-of-day input for attract mode and disables persistence. `--headless` defaults to 120 retraces. `--video cga|ega|vga` selects the starting adapter. `--dump-frame FILE` writes 64,000 row-major palette indices from the classic path even with enhanced output. Interactive diagnostics use `DEF_DEBUG` and `DEF_REPORT`.

Without `DAVE_DATA`, CTest runs the synthetic continuation checks and any available upstream tests. With local data, `game_scene` checks fractional motion, camera movement, slot reuse, cuts and simulation independence in all three modes. `reference_video` compares 20,000 retraces per mode against the independent C renderer on the same command batches. Set `-DDAVE_REFERENCE_TESTS=OFF` for a standalone build. With SDL, it also enables title comparisons and a simulated keyboard session with focus loss, menu pause, filter changes, mute, interpolation and readback of a synthetic HD tile. The reference executable runs on local copies under the build tree. Its phase-zero title is corrected for the two animated tiles using the initial phase measured in DOS. Later title entries have no calibration.

For the DOS comparison supply a cached VGA `level1_complete` run from the reference repository's `tools/oracle.py` with its original scenario and draw and retrace logs. The test needs Python 3.10+ and does not launch an emulator.

```powershell
cmake -S . -B build -DDAVE_LEVEL1=D:/Prog/dave_engine/build/original/level1/run1
cmake --build build -j6
ctest --test-dir build -R "dos_level1|logic_level1" -V
```

The test reconstructs keyboard changes from the script keys at each retrace and runs the normal session. An observer records boundaries inside each output batch. The separate `logic_level1` check feeds the same route through `dave_logic`, which loads game resources and speaker timing from `DAVE.EXE` without linking the image decoders or loading `EGADAVE.DAV`. The comparator checks 17 fields, picture hashes after VGA activation, VGA palette entries against available indexed PNGs, ordered top-level draw types and selected arguments, wait positions and sound request IDs. It covers the first level through the start of level two. It does not establish a complete campaign or sample-perfect sound match.

Keep the commercial data, its derivatives, captures and builds local. The native source checkout has no separate top-level redistribution license. Verify permissions before distributing binaries.
