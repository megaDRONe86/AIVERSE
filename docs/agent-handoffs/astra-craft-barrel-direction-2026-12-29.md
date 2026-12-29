# Astra Craft: a flash that lies on its barrel (2026-12-29)

The gun on the roof of the HQ is a sprite of its own, drawn from above at an angle. Its flash was turned towards the target, the barrel in the picture points a little
elsewhere (eight or sixteen drawings for all directions), so the flash leaned against the barrel. Branch `claude/project-thread-cojrti`, on `a43c17265`.

- **`muzzle: [x, y, degrees]`** (also inside the lists of sides and barrels): where that barrel points in the drawing, 0 = to the right, then downwards. Muzzle effects,
  the light of a shot and `view.muzzle` then lie along the barrel. Without the third number everything stays as it was.
- **A gun without a `head`** (`turn` and `muzzle`, a picture of its own on a roof) takes the way seen on the screen from the middle of its muzzles to the body it hits, as
  a `head` does. Before, it took the way on the ground from the point it stands on, and turned to the wrong drawing for a target beside the building.

Files: `engine/view/game/Game2DView.h`, `GameSprites.cpp`, `GameViewDraw.cpp`; docs `game-format.md` (both languages), `scripting.md`; test
`sprite_muzzles_heads_and_turning_guns` in `tests/tests_script_commands.cpp`.

GPU-TWIN: exempt, presentation only. SIMD: exempt, no loop over data.

Evidence (Linux, clang, Release): `aiverse_tests` pass (281,097 checks, 0 failed). In the game the gun of the Vanguard's HQ was filmed in eight
directions at both bases, against ground and flying targets and on a damaged HQ: the flash continues the barrel in every one of them.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal.
Next step: one squash into `main` with the rest of the branch after the game's own gate.
