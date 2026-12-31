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

NOT RUN: the portrait RTS itself (its repository is not here; its own check should run once on this `main`), the rest of ctest, the Mac quick gate,
Metal, Vulkan, D3D, an Android or iOS build of this tree, a real phone.

## Next step
The portrait RTS runs its own full check on the new `main` before its next build. The next build of either game for a phone checks Android and Metal.
