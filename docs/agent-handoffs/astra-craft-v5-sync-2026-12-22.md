# Fork synced with upstream release 5.0.0 (branch `claude/project-thread-1rndep`), 2026-12-22

The fork `megadrone86/aiverse` (its `main` 2fc19411: upstream 4.0.0 plus the hooks of an external data project, a portrait RTS in its own
repository) merges the upstream tag `v5.0.0` (dd994f3cd2b8). Upstream's `main` and its `5.1.0` branch are work in progress and are not taken.
The game's release 1.0.0 was built from 2fc19411; that commit stays in the history.

## What the fork still adds on top of 5.0.0

| Addition | Where |
|---|---|
| `game.json` `camera.bounds` | `engine/render/CameraBehavior.h`, `apps/client/GameClientMatch.cpp`, `GameClientInput.cpp`, `GameClient.cpp` |
| Taps meet the drawn ground; camera drags anchor at the height of the camera target | `apps/client/GameClientInput.cpp` (`groundAt`, now with a bounded number of steps; `panPointAt`) |
| Smooth terrain on GL backends (detail maps within 16 texture units) | `engine/view/game/GameTerrainRender.*`, `GameTerrainShaders.h` |
| Sprites: shot-synced attack clips, `muzzle` / `body` points, tint, no bodies of the last match | `engine/view/game/Game2DView.h`, `GameSprites.cpp`, `GameViewDraw.cpp`, `GameFx.cpp`, `engine/fx/GameFx.h` |
| Paint layers with an image, a lobed edge and a rim colour; ground batches under the sprites | `engine/render/PaintLayer.h`, `engine/view/game/GamePaintLayers.*`, `GameView.*`, `GameViewScript.*` |
| `splash.statusText`, `AIVERSE_WINDOW_WIDTH` (web), `AIVERSE_SCREENSHOT_EVERY` (Linux) | `engine/splash`, `apps/client/ClientSplash.cpp`, `engine/platform` |
| `view.set_fog(bool)`, `fogOfWar.maxSlope` | `GameViewScript.*`, `engine/view/VisibilityField.*` (now inside upstream's `sheetMesh`) |

New here: `RenderTexture::flushChecked` and `blit` open their passes with `requireLinkedPrograms`. Brush strokes are drawn once and then
dropped; a browser with KHR_parallel_shader_compile skipped the draw while the brush program was still linking, so the first paint of a
layer could be lost for good. Found by reading; not reproduced on a real GPU.

## Dropped, because upstream has its own

- `fogOfWar.remember` -> upstream's `"memory": "structures"` (docs/fog-of-war.md). Not the same in one point: neutral scenery is not drawn on
  explored ground by itself. The game's `main` has no fog; its other version (branch `claude/project-thread-mjan28` here) still uses
  `remember` and has to change the key when it moves to 5.0.
- the cubic fog field and the soft low tier -> upstream's `FogStyle.h`.
- the hook in `apps/editor/Editor.cpp`: upstream removed the ImGui editor.

`tools/ecs/check_ecs.py` refuses ordinary maps keyed by entity: the shot history of the sprites is in `view::SceneRows` now.

## Verification (cloud container, Linux x86_64, gcc 13, Ninja, Release)

- `aiverse_client aiverse_headless aiversebuild` built, `aiverse_ecs_check` passes.
- The game needs no change of its content (`aiversebuild --migrate --dry-run` only offers a project file). Its whole gate passed: bot
  matches on five maps, client pictures at two sizes, the mouse from the start screen into a match, two matches drawn to their end, the
  packed game. Same seeds give other matches than on 4.0.0; over 270 bot matches the shares of the races stayed within chance.
- Web build (Emscripten 6.0.13) in Chromium with software GL: loader, menu, a match, a building placed and finished, a second visit;
  no error in the console, textured ground and painted creep.
- Engine tests: the 52 test programs around view, camera, terrain, fog, paint, GL state, input and client were built, `ctest` started all
  1067 tests. PASSED: 134, among them `aiverse_tests`, `aiverse_deferred_loading_tests`, `view_*`, `camera_*`, `terrain_*`, `local_fog`,
  `engine_layers`, `genre_free_engine`, `ecs_strict_gate`, `ecs_only_engine`, `msvc_string_limits`. SKIPPED: 2. FAILED: 57, tests that
  start tools which were not built here (`aiversemcp`, `aiverse_modeling`, `aiverse_clipinfo` and the like). The rest was NOT RUN: programs
  not built.
- NOT RUN: `./run-tests.sh`, the Mac quick gate, Metal, D3D, Android, iOS, a real GPU.

## Next step

Merge into the fork's `main` with a merge commit, never a squash: a squash cuts the fork off from upstream's history.
