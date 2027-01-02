# Requests to the engine

- **A folder of our own in the packages.** `packs/light` must lie as `light` beside the program, and the packager copies only the program. Needed: a list in `android/package.json` of folders from the checkout that go into the Windows package. On Android the same folder would go into the assets of the APK, with a way for the client to load a pack from there.
- **The glow alone.** `sdl::Light::draw` lays the shade and the haze together. An original tile that shines has a black ground, so after the tile is drawn again only the haze belongs over it. The client uploads `LightMap::haze()` a second time for that and repeats the placement of the grid. Needed: a call that lays only the haze over a part of the field.
