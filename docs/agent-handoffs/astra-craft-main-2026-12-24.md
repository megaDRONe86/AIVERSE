# Astra Craft: the hooks of the fork go into its main (2026-12-24)

What the game needs of the engine on top of upstream release 5.0.0, one squash on the fork's `main` (`2f776b5e2` before it). The stages stay on the
branch `claude/project-thread-cojrti`, each with its own note in this folder (`astra-craft-*.md`, `facebook-activate-after-consent-2026-12-24.md`):

- a map's own ground, painted layers that cost only what they cover, their eraser and their soft edge at land;
- shots that leave the barrel on every side, pictures and outlines among the 2D sprites, clips and lifts told by a view script, the fallen that stay;
- the loading screen: music from its first frame, a bar that creeps on, sounds and effect pictures read on the workers;
- vibration from a game's Lua and the switch for it, a hidden pointer;
- web and Android: a lifted finger is gone also while a match is paused, the interface keeps its size when the render scale changes, a picture larger
  than the device takes goes up at half its size;
- the Facebook plugin counts the launch once consent is given, also with `autoLogAppEvents` off.

New in this last stage: the row `texture.fit` (exempt) in `engine/compute/ComputeTwinCatalog.h`, which the catalog's check missed for `engine/gfx/TextureFit.h`; constant data, no other code.

## Evidence (Linux, Release; stage by stage in the notes above)

- `aiverse_tests` built from `6c8c92626`: passed. The code after it: `aed7c1cfb` (covered by `texture_contract`, 0 failures), `1878bf398` and `21c359971` (the client's touch
  input, the web and the Android platform files; tried in the browser with real touch events and on an emulator, no unit test), the Java of the Facebook plugin, the row of the catalog.
- `ctest` on `e39f0b667` on a machine where only the client, the headless runner, the builder and a few test programs are built: 85 passed, 2 skipped, 922 without their program, 58 failed. 57 of these need
  a program or a tool that machine does not have (`aiversemcp`, `aiverse_modeling`, the video and neural tools, example games); one was the catalog's check, repaired in this stage.
- `python3 tools/compute/check_twin_catalog.py .`: OK, 253 algorithms.
- The merged tree built whole for these programs afterwards (`5db2fb810`, the same tree as `58ba7f79e` on `main`): the client, the headless runner, the builder, `aiverse_tests`. `ctest` with the 86 tests that
  machine has the programs for: 86 passed, `aiverse_tests` and `compute_twin_catalog` among them. Four matches of the game are the same to the tick as on `e39f0b667`.
- The game on this engine: its own gate, all its lessons, matches the same to the tick; the web build (Emscripten 6.0.13) in Chromium and WebKit.
- Not run: the Mac quick gate, `./run-tests.sh` as a whole, the tests of the programs that machine does not build, Metal, an iOS device.
