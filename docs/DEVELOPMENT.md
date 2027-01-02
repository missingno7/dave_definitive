# Dave Definitive development

The rules are C11 and need neither SDL nor graphics. The client is C++20 and decodes the game data at startup. See [the build instructions](../README.md#build-from-source) for the basic setup.

- `DEF_ENGINE` overrides the pinned Definitive Engine archive with a local source directory.
- `DAVE_DATA` enables tests using your local game files. At runtime use `--data-dir DIR` to read a different directory.
- `DAVE_RECON` points to an optional independent reference checkout, normally `../dave_recon`. Set `DAVE_REFERENCE_TESTS=OFF` to skip it.
- `DAVE_HD_PACK` points to the generated directory containing `pack.json`. See [Aqueduct HD](../art/README.md).

## Controls and settings

For double-click startup place your own `DAVE.EXE` and `EGADAVE.DAV` in `game_data` beside the executable. The client reads the original directory. An existing `DSCORES.DAV` can seed the score table. Normal play writes scores and `settings.json` in the SDL preferences folder for Definitive/Dave. The first run with the system menu starts with default settings.

Press Space on the title and use the arrows to leave the blinking start position. Up jumps, Ctrl fires and Alt toggles the jetpack when available. F1 opens help, F2 opens the classic control panel, F9 pauses and Esc opens the game's quit prompt. F10 opens Pause. F12 opens Picture settings directly. Both pause game time. F11 and Alt+Enter toggle fullscreen in play and in the system menu. The system menu edits the same original keyboard and speaker values as F2. Use F2 to switch the original video adapter.

Use the D-pad for directions, south for Up, west for Ctrl, east for Alt, north for Enter and Start for the system menu by default. The Gamepad page also accepts triggers. The system Keys page swaps bindings that use the same DOS scan. The classic F2 panel allows shared keys, which are kept on restart.

On touchscreens, tap the title to start, drag the stick to steer and tap Jump to jump. Turning touch controls off leaves the original picture prompts, initials grid and Menu usable. Tap help to advance, the original Pause prompt to resume, or a quit or restart prompt to dismiss it. The original binding prompt still asks for a key. Use Touch layout or F2 inside the system menu to edit the controls.

Space or Fire leaves the ending. At the initials prompt, use the physical keyboard, the touch grid or the gamepad. Move with the D-pad, select with south, delete with east and confirm with north. The virtual keyboard waits for the game's cursor to accept each press. Original F-key dialogs still use keyboard shortcuts.

Enable **Directional sound** in Sound or pass `--stereo` to position effects at their logical screen coordinates. Global sounds stay centered. Volume defaults to the original loudness at 100. Volume and Mute leave original speaker timing intact.

## Presentation

The desktop default is the original indexed VGA picture at 4:3 with Fit scaling and the Nearest filter. Interpolation and HD art start off. Both rendering paths use the same palette for each display mode. VGA channels expand from 0–63 to 0–255 on import. Use F12 or `--interpolate` to draw the playfield as tiles and actors at the output resolution. Interpolation follows committed movement and may trail the current game position by one movement interval. Camera motion, player movement and monster steps have independent durations. The scene draws the HUD independently of camera motion. With pack artwork enabled, it also draws the title, menus, help, level transitions, warp, ending and scores. The window applies each retrace's ordered visual commands to the indexed picture so it can switch output modes immediately. The 4:3 view and collision coordinates stay fixed.

The session can step without applying visual commands. The headless player uses that path unless a frame dump was requested. The window lays out the picture, system menu and initials grid before input. The enhanced renderer uses the engine's pixel placement for texture import and native actor masks.

Install a pack beside the executable as `hd/pack.json`. A damaged installed pack is skipped. Use `--pack DIR` to add explicit layers after the installed pack. The Picture and Sound pages control pack artwork and replacement sounds. Pack artwork defaults to the Linear filter.

Run `--export-pack DIR` to make a private reference catalog. Each declaration has a stable name, such as `vga/pickup/crystal-blue`, and the corresponding logical bounds. Run `--check-pack DIR` before using or sharing a pack. The scene composes native XOR and partial-mask sprites over indexed art. An overlap with a replacement uses a cutout.

### Light

`packs/light/pack.json` is a layer of our own with lamps and a room light and no picture. The build puts its text into the program, so it is there on every platform and lies below the packs of the player. Lighting in the Picture page is off at the start and then works in all three display modes, with the original graphics and with painted ones. A pack above it can change a lamp or put it out with `"light": "none"`.

Fire, plasma, pickups, the moon, explosions and Dave carry lamps. Solid cells dim the light and cast shadows. Light changes only the brightness and the tint of a place. The image filter and the density of a pack stay as they are, and a fully lit place without glow equals the unlit picture in every pixel. The original picture is therefore filtered as a whole and the light is laid over it. What shines is drawn again over the light. An original tile has a black ground, so the glow of the air is added over it once more, or it would be a dark square. A tile behind Dave or a monster stays in the light of the room. XOR actors are composed with the unlit background first and lit together with it, so their colors do not change. Help, prompts and the high scores lie over the world and keep their own brightness. The corridor between the levels and the ending publish no scene and stay unlit.

### Artwork in EGA and CGA

Packs usually paint the VGA names. In EGA and CGA `src/adapter_art.cpp` takes what no layer gives for that adapter from the VGA twin and reduces it to the 16 or 4 colors of the adapter in a 4 × 4 ordered pattern, with two dots for each original pixel. This happens once, when the adapter is first shown with pack artwork. Art made for `ega/` or `cga/` wins. Where the images of two adapters differ in size, the painting is laid over the part that the original really draws. These pictures always use the Nearest filter. With them light is made of the same dots in the same colors. The dark leaves out dots, which would hide small figures, so everything that moves is drawn after it and stays whole.

### Effects of the original

The palette of a display mode never changes during the game and there are no fades, so nothing of that kind has to be carried over to painted art, and the menu has no Smooth effects row. A new page replaces the old one at once. The view scrolls 15 columns, one in each retrace, and Interpolation already smooths that. In the warp Dave falls one pixel in each retrace. The light that runs round the ending moves from cell to cell.

### Names and clips

`vga/effect/explosion` uses the game phase. The four original frames each last 13 retraces. A replacement strip follows the same 52-retrace cycle until the explosion expires after 110 retraces. See the [Aqueduct HD build and conversion](../art/README.md) for a pack with maps, UI, clips and layers.

## Verification

See [fidelity notes](open-questions.md) for the faults of the original that are kept and for remaining gaps.

```powershell
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DDAVE_SDL=OFF -DDAVE_DATA=../dave_recon/assets
cmake --build build-core -j6
ctest --test-dir build-core --output-on-failure --no-tests=error
./build-core/dave_definitive.exe --data-dir ../dave_recon/assets --frames 20000
```

`--frames N` limits retraces, uses a fixed time-of-day input for attract mode and disables persistence. `--headless` defaults to 120 retraces. `--video cga|ega|vga` selects the starting adapter. `--dump-frame FILE` writes 64,000 row-major palette indices from the classic path even with enhanced output. Interactive diagnostics use `DEF_DEBUG` and `DEF_REPORT`.

Without `DAVE_DATA`, CTest runs the synthetic checks `retrace_order`, `lifecycle` and `decoder_edges` and any available upstream tests. With local data, `game_scene` checks fractional motion, camera movement, slot reuse, cuts and simulation independence in all three modes. It also draws every retrace of a wait on level -1 until the death timer takes a life. `reference_video` compares 20,000 retraces per mode against the independent C renderer on the same command batches. With SDL, local data also enables title comparisons and a simulated keyboard session with focus loss, menu pause, filter changes, mute, interpolation and readback of a synthetic HD tile. The reference executable runs on local copies under the build tree. Its title starts with flame zero, and the comparison corrects that. The original counts the flames in a register that it never sets (DI at CS:08B9). Only unpacking the CGA or VGA graphics changes it, and that leaves it two frames further on than EGA. After a change of adapter in F2, see the [fidelity notes](open-questions.md).

The optional DOS tests require Python 3.10+ and local VGA captures from `dave_recon/tools/oracle.py` with the scenario script, draw log, frame hashes and retraces. Set any subset of the six paths. The complete campaign capture also needs the resulting `game/DSCORES.DAV`. The tests read the captures offline.

```powershell
$original = './build/original'
cmake -S . -B build "-DDAVE_LEVEL1=$original/level1/run1" "-DDAVE_ROUTE_123=$original/build/oracle/levels_1_to_3/run1" "-DDAVE_ROUTE_5=$original/build/oracle/warp_zone_level5/run1" "-DDAVE_CAMPAIGN=./build/route/verified" "-DDAVE_FAILED_WARP=$original/finish/nowhere" "-DDAVE_HIDDEN_TROPHY=$original/finish/trophy"
cmake --build build -j6
ctest --test-dir build -R "dos_|logic_|sdl_pages" -V
$env:SDL_VIDEO_DRIVER='dummy'
$env:SDL_AUDIO_DRIVER='dummy'
$env:SDL_RENDER_DRIVER='software'
./build/page_test.exe ../dave_recon/assets --manifest build/observed-art.tsv
```

The SDL and logic-only runners replay held keys and same-time down/up pairs. The latter runs `dave_logic` with only rules and speaker data from `DAVE.EXE`. Both check 17 fields, wait positions and sound requests. The SDL runner also compares indexed images at tick boundaries, palettes when available, ordered top-level draws and selected arguments. It checks the normal 320 × 200 SDL picture readback against the indexed output after every input sample.

With `DAVE_LEVEL1` and SDL, `presentation_independence` compares state, timing and ordered sounds across draw cadences, interpolation, mute, audio backlog, HUD omission, a generated pack and light. The level 1 replay and seeded initials entry use raw SDL events. One replay runs through the window's delta loop. The normal SDL loop also checks the recording's idle prefix after every frame.

`sdl_light` compares every level in the three modes with light and without: the bars and the game state do not change, and what shines never gets darker. It opens help, the prompts and the entry of the initials and checks that no light falls on them. It also checks that full light without glow changes no pixel, for each image filter, with and without interpolation, and for original art and packs of 2× and 3×. The glow of a shining tile, the lamp of an explosion and Dave in front of a lamp have checks of their own. With `DAVE_HD_PACK`, `sdl_hd_light` checks that painted art in EGA and CGA shows no color outside the adapter, lit or not.

`sdl_system_menu` walks the menu rows with SDL events and reloads the edited settings, bindings and touch layout. It checks pause and resume inside the classic panel and saves pictures of every sheet and the editor in `menu-pictures` under the build directory.

| DOS capture | Tick heads | VGA frames | Ordered draws | Retraces | Sound requests | Final score |
|---|---:|---:|---:|---:|---:|---:|
| level1_complete | 944 | 943 | 1,902 | 2,138 | 183 | 3,200 |
| levels_1_to_3 | 5,213 | 5,212 | 15,570 | 7,406 | 685 | 11,350 |
| warp_zone_level5 | 14,181 | 14,180 | 42,632 | 17,859 | 2,943 | 20,300 |
| campaign | 33,542 | 33,541 | 133,178 | 40,896 | 9,606 | 53,550 |
| hidden_trophy | 16,277 | 16,276 | 54,925 | 20,015 | 3,684 | 22,200 |
| failed_warp (logic only) | 18,518 | | | 23,024 | 4,997 | 25,950 |

The campaign uses a single VGA session from a clean score table, with keyboard input only. It visits the level 5 warp, returns, collects all ten trophies, wins with three lives left, accepts empty initials with Enter and returns to the title. The tests compare the 45 saved bytes. The first tick precedes graphics initialization, so only the native clear is checked there. With `DAVE_HD_PACK`, the same route also checks that each interpolated part uses an 8× replacement, including the explosion clip, and draws the picture with light. Sound checks cover the requests and waits, not waveform identity.

The last two captures follow the campaign and then leave it. `hidden_trophy` flies round the left edge of level 5. `failed_warp` leaves level 6 through its ceiling. Its pictures also match, except for the frame in which four animated tiles of level -1 start.

The separate page test seeds doors, warp entrances and score states to exercise all ten transitions, four warp entrances, the ending and initials. Starting separately in each of the ten maps, it also compares every retrace of a 240-step movement, jump and fire script in CGA, EGA and VGA. It compares native pixels, then checks logical submissions with generated 2× page replacements. The TSV lists observed image stems, logical dimensions and submission counts. It does not enumerate unvisited poses. The Escape test visits all four cursor frames. `sdl_default_picture` reuses these scenarios and reads every pixel from the normal SDL picture draw at 320×240, before host controls. Title, play and DOS menus use the independent C renderer when available. The seeded scenarios use the classic indexed reference. SDL event tests cover two simultaneous fingers, cancellation, controller button combinations, removal during movement, focus loss and initials. Hardware input still needs a hands-on pass.

## Packages

See the [package instructions](../android/README.md).
