# Dave packages

Use the [engine packager](https://github.com/missingno7/definitive_engine/blob/main/docs/devices.md) with `android/package.json`.
The Android package uses `org.missingno7.dave.debug`. Choose a ZIP or folder
with your own `DAVE.EXE` and `EGADAVE.DAV`. Touch controls are visible at
startup. The default controls use the space alongside the picture when the
screen has wide enough margins. Game files and settings use app-private
storage.

On Windows, put the two files beside `dave_definitive.exe` or in its `game_data` folder.
Keep the `light` folder of the build beside the program. Lighting needs it. The engine packager does not add it yet, see the [engine requests](../docs/engine-requests.md).
See [Aqueduct HD](../art/README.md) for the optional artwork pack.
