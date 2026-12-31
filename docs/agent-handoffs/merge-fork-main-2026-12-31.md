# The fork's two projects on one engine

Branch `claude/project-thread-vxjuuo` (a top-down 3D shooter's additions on 5.2.2, ae172cf26) merges the fork's `main` (41d99124c: 5.2.2 with the
additions of the portrait RTS, see [astra-craft-v5-sync](astra-craft-v5-sync-2026-12-30.md)), merge commit 016d26a2e; then the result goes into
`main` as one squash.

## How the fifteen conflicts were settled
- `Renderer3D*`: the picture so far lives in `CustomDrawQueue`, as in `main`; our copy of it in `Renderer3D` is gone.
- `Game2DView.h`, `GameSprites.cpp`, `GameView*`: `main`'s text (corpses that move on, pictures of the last match given back, no shadow of haze).
- `GameViewScript.*`, `GameClient.cpp`: both sides, `view.node` and `view.preload`.
- `GameClientMatch.cpp`: both rules for the resolution. `"adaptiveQuality": "between-matches"` keeps its own ladder; in the default `"live"` mode
  `"quality": {"resolutionSlowMs", "resolutionChanges"}` holds and the next match begins at the level of the last one.
- `GfxGL.cpp`: `main`'s `copyColor` (the browser is asked about the first copy of a pair only).
- `AiverseActivity.java`: our flag "screen always on" is dropped, `platform::keepScreenOn` of `main` keeps it on in a match.

## What changes for a game that used `main` until now
- Web: `platform::setRenderScaleFactor` works there now, so the live quality governor may lower the resolution of a slow browser as it did on
  Android. `"quality"` and `"adaptiveQuality"` of game.json rule it.
- The hardware sun shadow filter is for weak phone GPUs only (`HostShaderDefines.h`), Medium and High keep the soft edge.
- Android: the language comes from the user's own list. Web: a press in an embedded page takes the keyboard focus.
- Metal: programs are warmed while loading. Everything else is new API or a switch that is off by default.

## Verification
Linux x86-64, software OpenGL, on the merged tree:
- `aiverse_tests`: 282870 checks, 0 failed; `aiverse_ui_viewport_tests`: 0 failures; layer and genre registry checks pass;
- the shooter: the headless runner is byte for byte the one of ae172cf26, 24 battles with the same results; its web build (Emscripten) in Chromium:
  menu, settings, start of a battle, pause, a charge of the squad, no error in the console.

NOT RUN at the merge: the portrait RTS itself (its repository is not here; see below), the rest of ctest, the Mac quick gate, Metal, Vulkan, D3D,
an Android or iOS build of this tree, a real phone.

## The portrait RTS on this `main` (2026-12-31)
**One line had been lost.** `copyColor` had kept its question (is this pair of pictures known to work?) but not the line that writes the answer down,
`provenCopy_ = {from.id, to.id, sw, sh};`, so in a browser every copy of the screen asked again and waited for the graphics process, once a picture
with moving air (`haze` of `view.entity_fx`). It is back. A lost line makes no conflict: whoever merges next reads what the merge takes away,
`git diff OLD-MAIN NEW-MAIN -- engine apps`, and looks at every line with a minus.

Run with that line in, Linux x86-64, software OpenGL, against the programs of 41d99124c:
- 60 matches one against one on five maps and six of three and four players: the same results and the same numbers;
- eight pictures of battles: five the same to the pixel, three taken at another tick; six pages of the menu the same; the processor's cost of a frame in a big
  battle 5.9 against 5.9 ms and 8.1 against 8.3 ms;
- the game's own gate: 33 checks of 33; the changes its store build makes in a copy of the engine all find their places;
- its web build (Emscripten 6.0.13) in Chromium, with a mouse and with a finger: green, no error in the console; every soldier drawn as moving air:
  no `getError` in a picture (five once, for the first copy after a change of size);
- the live governor on a slow browser takes one step to 2/3, a canvas of 720 becomes 480: the interface keeps its size and taps hit, the picture is
  visibly softer. The RTS keeps its size with `AIVERSE_RESOLUTION_GOVERNOR=0` in its page; `resolutionChanges` limits the number of steps, not their size.
- 64 of 64 test programs that touch the RTS's additions, `aiverse_tests` among them, and 84 of 87 checks written in scripts. Two of the three asked for
  lists the merge had left out: the environment map in `ComputeTwinCatalog.h`, two uses less in `numeric_mode_debt.json`; both are in now. The third,
  `video_demo_frames`, hears no sound of its clip on that machine, with the programs of 41d99124c neither.

NOT RUN: an Android or iOS build of this tree, a real phone, Safari, the Mac quick gate, Metal, Vulkan, D3D.

## Next step
The next build of either game for a phone checks Android and Metal.
