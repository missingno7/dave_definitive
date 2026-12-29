# Dave on Definitive Engine

Windows pilot using Definitive Engine `646866e` and the native C11 game, data decoders, logical renderer and speaker driver from `dave_recon/port` at `17f9682`. No original machine code runs in the client. The SDL and headless applications both use `Session::step`. The client does not require the original checkout at runtime.

## Build and play

Use sibling checkouts of `definitive_engine`, `dave_engine` and `dave_recon`, or set `DEF_ENGINE` and `DAVE_RECON`. Use CMake 3.20+, a C11/C++20 toolchain and SDL3 and SDL3_ttf 3.2+ development packages. With MinGW and Ninja on PATH, run the following from this checkout.

```powershell
$SDL = 'C:/tools/sdl3-3.4.16-mingw/SDL3-3.4.16/x86_64-w64-mingw32'
$TTF = 'C:/tools/sdl3_ttf-3.2.2/mingw/SDL3_ttf-3.2.2/x86_64-w64-mingw32'
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSDL3_DIR=$SDL/lib/cmake/SDL3" "-DSDL3_ttf_DIR=$TTF/lib/cmake/SDL3_ttf" -DDAVE_DATA=D:/Prog/dave_recon/assets
cmake --build build -j6
ctest --test-dir build --output-on-failure --no-tests=error
./build/dave_engine.exe --data-dir ../dave_recon/assets
cmake --install build --prefix dist/Dave
```

For double-click startup place your own `DAVE.EXE` and `EGADAVE.DAV` in `dist/Dave/gamedata`. Installation leaves game files out. The original directory is read-only. An existing `DSCORES.DAV` can seed the score table. Normal play writes scores, control settings and the display filter under the SDL user preferences directory for Definitive/Dave.

Press Space on the title and use the arrows to leave the blinking start position. Up jumps, Ctrl fires and Alt toggles the jetpack when available. F1 opens help, F2 configures controls, sound and video, F9 pauses and Esc opens the game's quit prompt. F11 or Alt+Enter toggles fullscreen. F12 opens the output menu with filters and mute. This menu pauses game time. Muting the host leaves native sound timing intact.

Gamepads map to default keys. Use the D-pad for directions, the south button for Up, west for Ctrl, east for Alt, north for Enter and Start for the output menu. Use the keyboard for text and confirmation prompts. Physical gamepads and mobile touch play remain unverified.

## Verification

```powershell
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DDAVE_SDL=OFF -DDAVE_DATA=D:/Prog/dave_recon/assets
cmake --build build-core -j6
ctest --test-dir build-core --output-on-failure --no-tests=error
./build-core/dave_engine.exe --data-dir ../dave_recon/assets --frames 20000
```

`--frames N` limits retraces, uses a fixed time-of-day input for attract mode and disables persistence. `--headless` defaults to 120 retraces. `--video cga|ega|vga` selects the starting adapter. `--dump-frame FILE` writes 64,000 row-major palette indices. Interactive diagnostics use `DEF_DEBUG` and `DEF_REPORT`.

Without `DAVE_DATA`, CTest runs the synthetic continuation checks and upstream unit tests. Setting it enables the speaker and palette tests. With SDL, it also enables title comparisons and a simulated keyboard session with focus loss, menu pause, filter changes and mute. The reference executable runs on local copies under the build tree. Its phase-zero title is corrected for the two animated tiles using the initial phase measured in DOS. Later title entries have no calibration.

For the DOS comparison supply a cached VGA `level1_complete` run from the reference repository's `tools/oracle.py` with its original scenario and draw and retrace logs. The test needs Python 3.10+ and does not launch an emulator.

```powershell
cmake -S . -B build -DDAVE_LEVEL1=D:/Prog/dave_engine/build/original/level1/run1
cmake --build build -j6
ctest --test-dir build -R dos_level1 -V
```

The test reconstructs keyboard changes from the script keys at each retrace and runs the normal session. A copy of the pre-step continuation locates tick boundaries within an output batch. The comparator checks 17 fields, picture hashes after VGA activation, ordered top-level draw types and selected arguments, wait positions and sound request IDs. It covers the first level through the start of level two. It does not establish a complete campaign or sample-perfect sound match.

Keep the commercial data, its derivatives, captures and builds local. The native source checkout has no separate top-level redistribution license. Verify permissions before distributing binaries.
