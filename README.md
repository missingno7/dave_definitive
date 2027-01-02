# Dave Definitive

1. Put `dave_definitive.exe` in your original game folder.
2. You can also put `DAVE.EXE` and `EGADAVE.DAV` in `game_data` beside the program.
3. Start the program and choose your game folder if prompted.

An unofficial native port of **Dangerous Dave** for DOS, built on [Definitive Engine](https://github.com/missingno7/definitive_engine). Play with the original CGA, EGA or VGA graphics, or switch to [Aqueduct HD](art/README.md) for illustrated artwork. Smooth motion and light work with both. The rules and the timing stay the same.

Press **Space** on the title screen, then move to begin.
The packed and the unpacked `DAVE.EXE` both work.

| Keys | Action |
|---|---|
| Arrows | Move and jump |
| Ctrl / Alt | Fire / toggle the jetpack, once collected |
| F1 / F2 | Help / original game configuration |
| F9 / Esc | Pause / quit prompt |
| F10 / F12 | System menu / Picture settings |
| F11 / Alt+Enter | Fullscreen |

Use **F10** and select Picture to switch artwork, interpolation and lighting independently. All three start off. See [controls and settings](docs/DEVELOPMENT.md#controls-and-settings) for gamepad and touch input.

## Build from source

Use CMake 3.20+, a C11/C++20 toolchain and the SDL3 and SDL3_ttf development packages (3.2+, SDL3 3.4+ for PNG). CMake downloads and verifies the pinned Definitive Engine source archive. Set `DEF_ENGINE` to use a local checkout. If CMake cannot find SDL, set `SDL3_DIR` and `SDL3_ttf_DIR` to the directories containing their CMake configuration files.

```sh
git clone https://github.com/missingno7/dave_definitive.git
cd dave_definitive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The build puts the `light` folder beside the program. Lighting needs it, so keep them together. For Aqueduct HD, put the optional pack in `hd` beside the program and enable Pack artwork in Picture. See the [artwork instructions](art/README.md). The [development guide](docs/DEVELOPMENT.md) covers custom paths, headless builds, packaging and verification.

## Preview status

One continuous keyboard run matched the DOS VGA game through all ten levels, the level 5 warp, the ending and high-score entry. It finished with 53,550 points and three lives. The [verification results](docs/DEVELOPMENT.md#verification) cover that route, including the original image at each gameplay tick. [Fidelity notes](docs/open-questions.md) list what is still open.

## License

The [MIT grant](LICENSE) covers the original integration code, tools and tests. The [reconstruction](native/README.md) and artwork are excluded and have no separate license yet. Original game files are not included.
