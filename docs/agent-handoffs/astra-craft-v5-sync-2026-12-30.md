# Fork synced with upstream releases 5.2.1 and 5.2.2 (branch `claude/project-thread-cojrti`), 2026-12-30

The fork `megadrone86/aiverse` (upstream 5.0.0 plus the hooks of an external data project, a portrait RTS in its own repository) merges
the upstream tags `v5.2.1` (6bd3c8d27f47) and, on the day it came out, `v5.2.2` (2bc6b8b5dcd2), each with a merge commit of its own. Upstream's
`main` and `6.0.0` are not taken: only tags of finished releases of the 5.x line come in. The last version of the game was built from
c505f01d2, which stays in the history.

## What the release brings the game

- Android: a watchdog finishes touches that arrive during a frame of more than two seconds, so the system does not call the first frames
  "not responding" (`engine/platform/android/InputWatchdog.h`); linked GL programs are kept in the app's files and built on a second thread
  where the driver has no parallel compiler (`ProgramBuildPool.h`).
- Web: 4 MB of stack instead of 64 KB. A frame may need about 80 KB, and what went over it was written into globals.
- The simulation searches paths, targets and evasions on several threads with the same result.
- 5.2.2, Android: a lost or refused EGL surface is made again up to three times instead of a black screen or a crash, a lost context ends the
  program in order; a first screen that fails to open is tried again; the splash and the interface share one texture of the same picture;
  after the player's consent `startup_stage` says how far the start came and `startup_previous`, at the next start, where the last run
  stopped and why the system says it ended (`docs/android-startup.md`).

## What the fork still adds on top of 5.2.2

| Addition | Where |
|---|---|
| `camera.bounds`, dragging with the camera's plane, a lifted finger is forgotten whoever takes the event | `engine/render/CameraBehavior.h`, `apps/client/GameClient*.cpp` |
| Sprites: shot-synced clips, barrels, heads, tint, haze, outline, corpses, pictures among the sprites, `view.preload` | `engine/view/game/Game2DView.h`, `GameSprites.cpp`, `GameViewDraw.cpp`, `GameViewScript.*` |
| Paint layers: picture, lobed edge, rim, eraser, stencil | `engine/render/PaintLayer.h`, `engine/view/game/GamePaintLayers.*` |
| A map's own ground (`terrainLook`), `fogOfWar.maxSlope`, `view.set_fog` | `GameTerrainRender.*`, `engine/view/VisibilityField.*` |
| Splash: opens as a whole, music, a bar that goes on, fade without a flash; loading in slices | `engine/splash/*`, `apps/client/ClientSplash.cpp`, `ClientUi.cpp` |
| Sound banks decode on every core or in the background; music that can be held and started at a second | `engine/audio/*` |
| Menu: `swipe`, a limit for pictures, the keyboard comes when a page asks for it | `engine/ui/*`, `platform/android/.../AiverseActivity.java`, `engine/platform/web/PlatformWeb.cpp` |
| `game.speed`, `game.keepScreenOn`, `haptics`, `"quality"`, `"readout"`, a view clock at the pace of the match, Lua's collector a little per frame | `apps/client/*`, `engine/view/game/ScriptHaptics.*`, `engine/render/QualityGovernor.*`, `engine/core/LuaCollector.h` |
| `"analytics": { "diagnostics": ["name"], "startupStages": "first" }`: only these providers get `startup_stage` and `startup_previous`, and the stages come from a player's first launch only; without the two every provider gets them from every launch, as upstream | `engine/services/Analytics.*`, `Privacy.cpp`, `engine/platform/android/StartupTrace.h`, `tests/tests_services.inc`, `tests/android_startup_trace.cpp`, `docs/plugins.md` |
| The pictures the splash shares with the interface count in the menu's picture memory | `engine/ui/UiRender.cpp` |
| Pictures larger than the chip takes are halved; the browser is asked about the first copy of a pair of formats only | `engine/gfx/TextureFit.h`, `engine/gfx/gl/GfxGL.cpp` |

## Dropped, because upstream has its own

- taps that meet the drawn ground: `engine/view/game/GroundPick.h` with `tests/view/ground_pick.cpp`;
- detail terrain within 16 texture units on the GL backends;
- `requireLinkedPrograms` of the paint strokes;
- uploads without a question to the driver below a size: `kAskedAllocation` instead of our two limits and the switch of build flags;
- the build for `armeabi-v7a`: the settings, documents and tests are upstream's now. Ours had also played whole matches of an armeabi-v7a
  build under an emulator (2026-12-28): the same results as on x86-64. An APK carries arm64-v8a, armeabi-v7a and x86_64 unless
  `packaging.targets.android.abis` says otherwise; the game's own store script names its two.

## How the conflicts were settled

5.2.1, twenty of them:

- The renderer is made of modules now: the copy of the picture that `haze` bends lives in `CustomDrawQueue` (`drawOverlays`, `pictureSoFar`),
  `Renderer3D::pictureSoFar()` only passes the question on.
- `GameSprites.cpp`: upstream's deformation and our haze, outline and heads share one `emit` with one `submit` inside. A hazy or outlined
  picture casts no shadow; the meshes of a deformation follow `sourceLook`, not the flight only.
- `GameClientInput.cpp`: the touch loop is ours (a finger is erased by the event that lifts it), picking is upstream's.
- `GameView::forgetSprites` exists on both sides under the same name; ours stays, it also gives back pictures of the last match.

5.2.2, ten of them:

- `ClientSplash.cpp`: the loading in slices is ours; on Android each finished step is marked in upstream's startup trace with its time.
- `SplashScreen.h`, `UiInternal.h`: a layer of the splash and a picture of the interface have both sides' fields (`opaque` and `shared`;
  `source`, `bytes`, `drawn` and `splash`).
- `UiLayer.cpp`, `UiRender.cpp`: upstream's `renderEnd` of the trace and its lookup of a shared picture, then our limit for pictures.
- `CMakeLists.txt` says 5.2.2; four documents (two hand-offs, two files of the site) are upstream's.

## Verification

Linux x86-64, GCC, OpenGL through llvmpipe, no real GPU, no phone, no Mac.

PASSED on 5.2.2 with the additions above (f076556d9; of 6fd093c50, which only adds `startupStages`, the whole of `aiverse_tests` and the test of the
startup trace):

- native build of the client, the headless runner and the project builder; ctest: 67 tests of the parts the merge touches (services,
  splash, interface, sprites, input, sound, startup trace, surface recovery, hosted view) and 86 structural and tool checks;
- 61 matches of the game played on c505f01d2 and on this tree by the same scripts and seeds: every result is the same;
- the same moments of six maps drawn by both: the same pixels, or no more apart than two runs of one engine;
- the game's own full check, 15 minutes of matches, menus, campaign, league and pictures: green; a walk of 27 battles with every page of the menu
  between them, with a stand-in for the services of statistics: no error of a script;
- the game's web build (Emscripten 6.0.13), opened in Chromium with a mouse and with a finger: opening, lesson, pause, menu, second visit; no error in
  the console. The program is 13.6 MB, 5 % more than on 5.0.0.

Later the same day, an x86_64 build of the game on an Android 14 emulator: the start, the opening skipped, the first battle, the game put away
while it loads and brought back, `startup_stage` at the first launch only, `startup_previous` at the next one: in order.

NOT RUN: an arm64 build, a real phone; the Mac quick gate; Metal, Vulkan, D3D, iOS. Upstream says of 5.2.2 itself that neither an APK nor a
device has been run on that revision: the recovery of a lost surface is known only from its unit tests.

## In the fork's `main` since 2026-12-31

The fork's owner wants 5.2.2 with these additions in `main`, because a second project uses the fork too. The commit there is a merge of the
tag `v5.2.2`, its files are this branch's, so the next release can be merged on top of it as usual. A build on 5.0.0 is made from c505f01d2,
the commit before it.

The second project's own additions are not in `main`: they lie in `claude/project-thread-vxjuuo` and `claude/project-thread-whei8d`
(c9e800697, on 5.2.1). That branch merges `main` first and settles the conflicts with its own game next to it, then goes into `main` as one
squash.

## Next step

Before a build of either game for people: an arm64 build on a real phone (the start, a lost surface, `startup_stage` in the log).
