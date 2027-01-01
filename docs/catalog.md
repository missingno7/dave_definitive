# Dave's catalog

`--export-pack DIR` writes a private catalog and a view of the title and
each level in CGA, EGA and VGA. It uses the original presenter. Native tiles
still supply the looks for doors and pickups. The animated tile tables give
fire, plasma, water and the trophy their ordered cels. The same decoded tables
supply the title and monster cels. Dave's movement state, selected drawing
pose, gun and fuel are separate facts. The monster publication carries the
byte cursor of the path in that level's record.

The four `dos_*` tests write `catalog-*.json` and text reports in the test
build folder. The report follows published objects through scrolling, deaths,
the warp and score entry. Set `DEF_CATALOG_ROUTES` to the reports joined by
semicolons before exporting to show observations in the private browser.
The original trace still compares indexed pictures, ordered draws, state and
sound requests. The descriptions do not feed those comparisons or the game.

Sound starts carry the Dave, monster or map-cell slot where their rules
supply one. A consumed pickup can be found in the preceding publication.
Menu sounds and starts whose emitter was outside both publications are
reported as unplaced. The indexed XOR compositor and saved background under
Dave keep ownership of the exact native picture.
