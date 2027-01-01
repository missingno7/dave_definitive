# Native sources

Local adaptation of the owner's C11 port at `dave_recon` revision `17f9682`.
The original checkout stays independent. Names in the C comments refer to the
reference project's evidence and documentation.

- `game/` retains the rules, input polls, continuations and ordered requests. A
  synchronous observer exposes tick boundaries for comparisons. Spawn flags
  identify replaced projectiles and explosions to the presentation adapter.
- `data/` decodes caller-owned buffers. The logic-only build links the unpacker,
  data layout and sound bank. Only the full client links graphics and pictures.
- `present/sound.*` supplies the logical speaker clock and a separate player for optional PCM. The simulation asks only the logical clock whether a sound is busy.
- `platform/` retains the native keyboard semantics. The SDL host reads and writes the legacy controls format through the engine in `src/config.cpp`.

The client-side C++ presentation adapter in `../src/present.cpp` is based on
the C renderer from the same revision. Only reference tests compile that
renderer directly. The game and its data are separate from Definitive Engine.
No license for redistributing the original game data is implied.
