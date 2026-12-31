# Dave packages

Use the [engine packager](../../engine/docs/devices.md) with `android/package.json`.
The Android package uses `org.missingno7.dave.debug`. Choose a ZIP or folder
with your own `DAVE.EXE` and `EGADAVE.DAV`. Touch controls are visible at
startup. The default controls use the space alongside the picture when the
screen has wide enough margins. Game files and settings use app-private
storage.

On Windows, put the two files in `gamedata` or use `--data-dir`. Pass
`--hd-pack` when packaging to include a named authored PNG pack with
`containsOriginalArt` set to false. See [Aqueduct HD](../art/README.md).
