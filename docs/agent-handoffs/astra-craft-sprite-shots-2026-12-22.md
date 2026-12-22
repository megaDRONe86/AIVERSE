# Handoff: sprites shoot from the muzzle and are hit in the body (Astra Craft, 2026-12-22)

Branch `claude/project-thread-cojrti`. Asked for by the game's unattended run: the units are sprites, and the engine
played their attack clip as a loop that knew nothing of the shots, started every shot at the feet and ended it at the
feet of the target.

- Sprite fields (docs/game-format.md, "type `sprite`"): `actions.attack` with `"sync": "shot"`, `hit`, `moving`;
  `muzzle` (one point or four, by facing), `body`, `bodySpread`, `shotArc`. Without them a sprite behaves as before,
  except that its shots now end at the middle of the target's picture and hit effects play there.
- `Rts2DView` (`engine/view/game/Game2DView.h`, `GameSprites.cpp`): `onShot`, `muzzlePoint`, `bodyPoint`; the frame of
  the attack clip is chosen from the time of the last shot. Points are answered for a second after the object is gone,
  so a shot in the air still lands.
- `GameView::bodyOf`, effect nodes `"muzzle"` and `"body"` for sprites (`GameViewDraw.cpp`), `GameFx::setBodyPointFn`
  (hit effects of a binding without a node; client and editor set it).
- `view.draw_ground` batches with `layer < 0` are drawn under the sprites (`GameView::setGroundUnder`,
  docs/scripting.md); before they lay over them like every other layer. The engine's own flat unit shadows (layer -1)
  are not concerned.

Evidence: native Linux build of `AiverseGame` and `aiverse_headless` green; strips of a match of the game show the
spit leaving the shooter's picture and landing on the middle of the target. Not run: `./run-tests.sh`, the Mac quick
gate, the web build (it follows in the same night), unit tests for the new fields (none written yet).

Next step: a unit test that a `"sync": "shot"` clip shows column `hit` in the frame of the shot.

## Follow-up, the same day: tests before the merge into the fork's `main`

Code commits:

- e509d2a0: names and a split shader literal, no change of behaviour; both faults were found by the tests below.
- 68942fca: a new match forgets the sprites of the last one (`GameView::forgetSprites`, called by `startMatch` and
  `startNetMatch`). After "Restart" the buildings and soldiers of the last match lay as ruins and bodies in the first
  seconds of the new one. Paths: `engine/view/game/Game2DView.h`, `engine/view/game/GameView.h`,
  `engine/view/game/GameView.cpp`, `apps/client/GameClientMatch.cpp`, `apps/client/Lobby.cpp`.

Linux, Release, the tree of 68942fca (it contains the fork's `main` 216b4ad5):

- `genre_free_engine` and `msvc_string_limits` failed before e509d2a0 and pass now.
- 174 of the 855 registered tests were built and run: the ones that touch the view, sprites, effects, terrain, fog, paint
  layers and the renderer (99), and every test that needs only the Python tools or the few binaries of this build (75,
  `aiverse_tests` among them). 169 passed, 0 failed, 5 were skipped because the machine has no Vulkan device
  (`rt_renderer_vulkan`, `sun_vsm_renderer_casters_vulkan`, `spectrafx_vulkan_allocator`, `game_orca_gpu_vulkan`,
  `rt_deform_visibility_vulkan`).
- Astra Craft on this tree: a running match restarted by mouse in the native client, pictures 0.7, 2 and 6 s later show no
  body or ruin of the old match (one second after a restart without the fix they did); the web client (Emscripten
  6.0.13) in Chromium with SwiftShader from the loader to a placed building and a second visit, no errors in the console.

Not run: the other 681 tests, `./run-tests.sh` as a whole, the merged-tree Mac quick gate (no Mac at hand; the owner of
the fork decided on 2026-12-22 to merge together with the game), a network match. No feature manifest was written for the
changes of this branch, as for the fork's earlier hooks.

Next step: the Mac quick gate on the fork's `main`; a unit test that a `"sync": "shot"` clip shows column `hit` in the
frame of the shot.
