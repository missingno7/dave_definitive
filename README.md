# Dave Definitive

An unofficial native port of **Dangerous Dave** for DOS, built on [Definitive Engine](https://github.com/missingno7/definitive_engine). Play with the original CGA, EGA or VGA graphics, or switch to [Aqueduct HD](art/README.md) for illustrated VGA artwork and smooth motion. Both use the same game rules and timing.

## Play on Windows

1. Extract the entire Windows x64 ZIP.
2. Copy `DAVE.EXE` and `EGADAVE.DAV` from your own DOS game into the extracted `gamedata` folder. Both are required. The reader accepts the packed and unpacked editions with the same DOS load image.
3. Launch **`dave_definitive.exe`** for normal play or **`Dave HD.cmd`** for VGA with HD artwork and interpolation.
4. Press **Space** on the title screen, then move to begin.

| Keys | Action |
|---|---|
| Arrows | Move and jump |
| Ctrl / Alt | Fire / toggle the jetpack, once collected |
| F1 / F2 | Help / original game configuration |
| F9 / Esc | Pause / quit prompt |
| F11 / F12 | Fullscreen / display, audio and touch settings |

Use **F12** to switch artwork and interpolation independently. Settings and scores are shared between the two launchers. See [controls and settings](docs/DEVELOPMENT.md#controls-and-settings) for gamepad and touch input.

## Build from source

Use CMake 3.20+, a C11/C++20 toolchain and the SDL3 and SDL3_ttf development packages (3.2+, SDL3 3.4+ for PNG). CMake downloads and verifies the pinned Definitive Engine source archive. Set `DEF_ENGINE` to use a local checkout. If CMake cannot find SDL, set `SDL3_DIR` and `SDL3_ttf_DIR` to the directories containing their CMake configuration files.

```sh
git clone https://github.com/missingno7/dave_definitive.git
cd dave_definitive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist/Dave
```

Put your game files in `dist/Dave/gamedata`. The default build uses classic art. To build the HD pack and install its launcher, follow the [artwork instructions](art/README.md). The [development guide](docs/DEVELOPMENT.md) covers custom paths, headless builds, packaging and verification.

## Preview status

One continuous keyboard run matched the DOS VGA game through all ten levels, the level 5 warp, the ending and high-score entry. It finished with 53,550 points and three lives. The [verification results](docs/DEVELOPMENT.md) cover that route, including the original image at each gameplay tick. Full CGA and EGA runs and sample-accurate sound remain unverified.

## License

The [MIT grant](LICENSE) covers the original integration code, tools and tests. The [reconstruction](native/README.md) and artwork are excluded and have no separate license yet. Original game files are not included.
