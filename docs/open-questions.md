# Dave fidelity notes

References such as U-M3 are entries of the reconstruction's `docs/UNDERSTANDING_LEDGER.md`.

## Open

- **Level -1 (U-M3).** About thirty bytes of its map and path are variables of the DOS program: the speaker driver, the unpacker's work words and addresses that depend on where DOS loaded the game. The port keeps their initial values. Far off the screen the monsters therefore drift apart. Once the death timer has given Dave back after 15 minutes, the ground in rows 0 and 1 could differ, too. A DOS run of 22 minutes, two deaths and the restart with F3 showed no such case. Missing: a run with another DOS memory layout that walks those rows.
- **Level -1 in EGA and CGA.** The picture was compared with DOS only in VGA. On EGA the numbers past the 53 tiles are drawn black, because the tile cache ends there and nothing in the program writes behind it. Missing: a DOS capture of the warp in both modes.
- **Computation time (U-P1).** The port waits exactly the retraces that the program asks for. A slow PC misses more of them while it draws, for example 31 instead of 16 in a CGA scroll. Missing: a timing model of such a PC. The VGA captures contain no case.
- **Speaker and devices.** Requests, waits and tone periods are compared, the sound of a real speaker is not. DOS mouse and joysticks are not offered, and the control panel shows them as missing. Gamepads press the bound keys.

## Small differences that stay

- After a change of adapter in F2, DOS can keep the first title flame of the old adapter. The port always takes the one of the current adapter.
- On level -1 four animated tiles start with another frame, because DOS reads the start from its own memory.
- A sprite that crosses the last line of the screen ends there. In CGA and VGA, DOS writes the rest to other places of the picture. Only the monsters of level -1 go that low, and in 17 hours of random play there none of them did so inside the view.

## Faults of the original that are kept

- **The way out of level 6.** Level 6 has an opening in its ceiling but no warp zone. The warp leads to level -1, the bytes in front of the first level, drawn from level 8 and past its end. Dave is not alive there and only the function keys help, until the 16-bit death timer wraps and takes a life. `logic_failed_warp` follows a DOS run into it, and `retrace_order` waits for the life.
- **The map has no sides.** Cells follow each other row after row, so beside the map lies the end of the row above. With a jetpack Dave can jump over the ceiling, fly round the left edge and come up there. The last byte of the monster path then is a trophy. `dos_hidden_trophy` collects it in level 5. Under the hole in level 8 lies a byte that is a door, for a Dave who holds the trophy.
- **A shot from under the floor** reads the cell 640 places into the map. This lasts two pixels of a fall through the floor.
- **One foot on a wall and one in fire.** Falling tests two points and adds the results. Solid and deadly together mean neither, and Dave hangs there. Level 2 already has such edges. The side probes of the jetpack and of a jump let him through.
- **Falling goes before climbing.** A ladder caught with the last step of a jump sets both. The warp captures contain it.
- **Left is not right.** The foot probes differ, and a step to the left does not remember its direction.
- **The demo past the last one.** The random choice can be one too high, when the DOS clock gives 3501 or 7002. Then the CGA tileset plays as a demo on level 3. `original_editions` checks that it ends inside the data.
- **F3 on the score screen.** Y does not restart there. The screen runs out after its time and then the title comes without its picture, only the flames move. A demo follows as usual.
- **A pickup in the last tick of a demo** stays taken for the rest of the program, because the map was restored just before.
- **Scores from 65536 points** count only with their low 16 bits when a later score is compared. Level 6 alone holds more than 40,000 points, so a good game gets there.
- **Initials.** A deleted letter stays in the file until another one replaces it.
- **Several marks, one life.** An award that passes more than one 20,000-point mark gives one life.
- **The ending** never lights the bottom-left corner. The next cell of the chase overwrites it.
- **Background above the screen.** Dave's Y is one byte. When he jumps over the top or falls through the floor, VGA saves his background through the words behind its line table and puts it back into the playfield. `dos_campaign_complete` has 33 pictures that show it.
- **EGA border.** The routine clears one plane at the wrong lines.
