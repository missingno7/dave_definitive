# Dave Definitive development

The rules run as C11 without SDL, graphics or the original executable running. The client decodes game data at startup. See [the build instructions](../README.md#build-from-source) for the basic setup.

- `DEF_ENGINE` overrides the pinned Definitive Engine archive with a local source directory.
- `DAVE_DATA` enables tests using your local game files. At runtime use `--data-dir DIR` to read a different directory.
- `DAVE_RECON` points to an optional independent reference checkout, normally `../dave_recon`. Set `DAVE_REFERENCE_TESTS=OFF` to skip it.
- `DAVE_HD_PACK` points to the generated directory containing `pack.json`. See [Aqueduct HD](../art/README.md).

## Controls and settings

For double-click startup place your own `DAVE.EXE` and `EGADAVE.DAV` in `game_data` beside the executable. Installation leaves game files out. The original directory is read-only. An existing `DSCORES.DAV` can seed the score table. Normal play writes scores, control settings and presentation options under the SDL user preferences directory for Definitive/Dave.

Press Space on the title and use the arrows to leave the blinking start position. Up jumps, Ctrl fires and Alt toggles the jetpack when available. F1 opens help, F2 configures controls, sound and video, F9 pauses and Esc opens the game's quit prompt. F11 or Alt+Enter toggles fullscreen. F12 opens the output menu with filters, interpolation, HD art, stereo, mute and display scale. Display scale defaults to Fit, which preserves the 4:3 image while using the largest available window area. Integer keeps the logical image dimensions at whole-number multiples when the window permits. Stretch fills the output area. This menu pauses game time. Muting the host leaves native sound timing intact.

Gamepads map to default keys. Use the D-pad for directions, the south button for Up, west for Ctrl, east for Alt, north for Enter and Start for the output menu. On a touch screen, drag from the left side to steer. Up jumps. Hold Fire to start, then move to leave the blinking start position. Menu opens the host options. Use Touch controls or F2 inside these options to move or resize controls. Saving a layout persists it in the SDL preferences directory.

Space or Fire leaves the ending. At the initials prompt, use the physical keyboard, the touch grid or the gamepad. Move with the D-pad, select with south, delete with east and confirm with Start. The virtual keyboard waits for the game's cursor to accept each press. Original F-key dialogs still use keyboard shortcuts. Physical controllers and touch hardware have not been tested with this build.

Enable **Stereo** in F12 or pass `--stereo` to position effects at their logical screen coordinates. The default is mono. Global sounds stay centered. A sound only changes position when its tone starts. Ignored requests have no effect.

## Presentation

The desktop default is the original indexed VGA picture at 4:3 with Fit scaling and the Nearest filter. Interpolation and HD art start off. This repository has no Android app. Both rendering paths use the same palette for each display mode. VGA channels expand from 0–63 to 0–255 on import. Use F12 or `--interpolate` to draw the playfield as tiles and actors at the output resolution. Interpolation follows committed movement and may trail the current game position by one movement interval. Camera motion, player movement and monster steps have independent durations. The scene draws the HUD independently of camera motion. With HD enabled and a pack for the active display mode, it also draws the title, menus, help, level transitions, warp, ending and scores. The window applies each retrace's ordered visual commands to the indexed picture so it can switch output modes immediately. The 4:3 view and collision coordinates stay fixed.

The session can step without applying visual commands. The headless player uses that path unless a frame dump was requested. The window prepares the picture bounds, options, touch editor and initials geometry before input. Painting uses those bounds. The enhanced renderer uses the engine's pixel placement for texture import and native actor masks. SDL scales and blends the finished pack textures.

Install a pack next to the executable as `hd/pack.json` with its media folders, or use `--pack DIR` to select another pack and enable it. Repeat the flag to add layers. F12 switches layered art and sounds. HD art starts with linear sampling and stores its filter separately.

Run `--export-pack DIR` to make a private reference catalog. Each declaration has a stable name, such as `vga/pickup/crystal-blue`, and the corresponding logical bounds. Run `--check-pack DIR` before using or sharing a pack. The scene composes native XOR and partial-mask sprites over indexed art. An overlap with a replacement uses a cutout.

`vga/effect/explosion` uses the game phase. The four original frames each last 13 retraces. A replacement strip follows the same 52-retrace cycle until the explosion expires after 110 retraces. See the [Aqueduct HD build and conversion](../art/README.md) for a pack with maps, UI, clips and layers.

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

The SDL and logic-only runners replay held keys and same-time down/up pairs. The latter runs `dave_logic` with only rules and speaker data from `DAVE.EXE`. Both check 17 fields, wait positions and sound requests. The SDL runner also compares indexed images at tick boundaries, palettes when available, ordered top-level draws and selected arguments. It checks the normal 320 × 200 SDL picture readback against the indexed output after every input sample.

With `DAVE_LEVEL1` and SDL, `presentation_independence` replays the level 1 recording through the window's raw SDL event path. It follows the route with a seeded score-entry sequence driven by raw pad and touch events. Each step compares the entire game state, settings, timing, input-consumption signals and ordered sound requests with their origins. Variants cover zero, one, three and seven pictures per step, an irregular cadence, fractional interpolation, host mute, a backed-up SDL dummy device, a picture without the HUD and a generated graphics and sound pack.

| DOS capture | Tick heads | VGA frames | Ordered draws | Retraces | Sound requests | Final score |
|---|---:|---:|---:|---:|---:|---:|
| level1_complete | 944 | 943 | 1,902 | 2,138 | 183 | 3,200 |
| levels_1_to_3 | 5,213 | 5,212 | 15,570 | 7,406 | 685 | 11,350 |
| warp_zone_level5 | 14,181 | 14,180 | 42,632 | 17,859 | 2,943 | 20,300 |
| campaign | 33,542 | 33,541 | 133,178 | 40,896 | 9,606 | 53,550 |

The campaign uses a single VGA session from a clean score table, with keyboard input only. It visits the level 5 warp, returns, collects all ten trophies, wins with three lives left, accepts empty initials with Enter and returns to the title. The tests compare the 45 saved bytes. The first tick precedes graphics initialization, so only the native clear is checked there. The run has 11 palette snapshots and 40,897 scene comparisons. With `DAVE_HD_PACK`, the same route also checked 9,773,908 interpolated part selections for 8× replacements, including the explosion clip. Sound checks cover the requests and waits, not waveform identity.

The separate page test seeds doors, warp entrances and score states to exercise all ten transitions, four warp entrances, the ending and initials. Starting separately in each of the ten maps, it also compares every retrace of a 240-step movement, jump and fire script in CGA, EGA and VGA. It compares native pixels, then checks logical submissions with generated 2× page replacements. The TSV lists observed image stems, logical dimensions and submission counts. It does not enumerate unvisited poses. The Escape test visits all four cursor frames. `sdl_default_picture` reuses these scenarios and reads every pixel from the normal SDL picture draw at 320×240, before host controls. Title, play and DOS menus use the independent C renderer when available. The seeded scenarios use the classic indexed reference. SDL event tests cover two simultaneous fingers, cancellation, controller button combinations, removal during movement, focus loss and initials. Hardware input still needs a hands-on pass.

## Windows package

Use the [shared packaging instructions](../android/README.md). The latest checked build is in `latest/`.
