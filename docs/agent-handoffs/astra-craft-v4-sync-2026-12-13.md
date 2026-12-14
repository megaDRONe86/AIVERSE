# Fork synced with upstream release 4.0.0 (branch `claude/project-thread-69rrwx`), 2026-12-13

The fork `megadrone86/aiverse` carried upstream 3.1.0 plus the generic hooks an external data project (a portrait
RTS in its own repository) uses. This branch merges the upstream tag `v4.0.0` (76fcc9211) into it, together with the
fork branch `claude/project-thread-qnhmjs` (fork PR 3: smooth terrain on GL backends, `fogOfWar.maxSlope`), which
was not in the fork's `main` yet. Merge commit: 77a42e1f4. After it `git diff v4.0.0` shows only the fork's own
changes (19 files, 244 insertions): nothing of upstream was dropped or edited beyond them.

## What the fork still adds on top of 4.0.0

| Addition | Where it lives in 4.0.0 |
|---|---|
| `game.json` `camera.bounds` | `engine/render/CameraBehavior.h`; the client part moved with upstream's split of `GameClient.cpp`: `clampCameraToBounds` and the `fitCamera` hook are in `apps/client/GameClientMatch.cpp`, the pan clamps in `apps/client/GameClientInput.cpp` (mouse pan and the new two-finger pan), the per-frame clamp in `apps/client/GameClient.cpp` |
| `view.set_fog(bool)`, `fogOfWar.remember` | `engine/view/game/GameViewScript.*`, `GameView.*`, `VisibilityField.*`; the client reads them in `GameClient.cpp` at both `sceneFromSim` sites (the new Debug LivePatch re-extract and the normal one), `view_->draw` and `drawPreparedTerrainFog` |
| `AIVERSE_WINDOW_WIDTH`, canvas-relative mouse-up on the web | `engine/platform/web/PlatformWeb.cpp`: the logical window is applied after upstream's new render-scale / pixel-budget code, so `AIVERSE_RENDER_SCALE` and `AIVERSE_WEB_MAX_PIXELS` keep working |
| Smooth terrain on GL backends (detail maps within 16 texture units) | `engine/view/game/GameTerrainRender.*`, `GameTerrainShaders.h`: upstream's new `capTerrainTier` (GLES sampler budget) is applied first, the fork's cap (below the normal-map tier while the detail maps share units) second. `GLDevice::setTexture` still serves units 0..15 in 4.0.0, so the fix is still needed |
| `fogOfWar.maxSlope` | `engine/view/VisibilityField.*` (merged without conflict) |

Conflicts were in `apps/client/GameClient.cpp`, `engine/platform/web/PlatformWeb.cpp` and
`engine/view/game/GameTerrainRender.cpp`. None of the additions exists upstream in 4.0.0 (checked by search).

## Verification (cloud container, Linux x86_64, gcc, Ninja)

- Release build of `aiverse_client aiverse_headless aiversebuild`: built (1050 steps).
- The external project on this build, without any content change: headless matches with seeds 1 to 4 end with a
  winner and print no script error; its balance tool (many short headless fights) gives a sane table; the client
  under Xvfb (Mesa llvmpipe, GLES3) draws the map textured, camera bounds, fog and HUD work.
- Web: `aiversebuild --target web` with Emscripten 6.0.13 (the version in `platform/web/emscripten-version.txt`):
  built, 13.8 MB `index.wasm`. Loaded in headless Chromium (SwiftShader) on a cold and a repeat visit: first map
  frame after 3.4 s and 1.4 s, clicks on HUD buttons arrive at the right place with `AIVERSE_WINDOW_WIDTH=420`.
- Debug build of `aiverse_client`: built. MARKUP with the external project: F9 on the Vulkan backend (lavapipe)
  pauses the match, captures the frame and opens the annotation overlay.
- **Found, not fixed (upstream code):** on the native GLES3 backend MARKUP never opens. `GLDevice::captureNextFrameTagged`
  calls back from `endFrame` after `frameActive_` was cleared, so `frameSerial()` returns 0 and `MarkupDebugHost`
  rejects the capture and resumes the match. On the web `frameSerial()` returns 0 by design. MARKUP therefore needs
  Metal or Vulkan in 4.0.0.
- `./run-tests.sh`, the Mac quick gate, ctest, Metal, D3D, Android, iOS: **NOT RUN** (cloud container).

## Next step

The owner merges the pull request into the fork's `main` with a merge commit (a squash would cut the fork off from
upstream history and make the next sync conflict on every file). Fork PR 3 is contained in this branch and can be
closed after the merge. Upstream `main` is 183 commits past `v4.0.0` (WebGPU work in progress); the fork stays on
the release tag.

## 2026-12-14: map taps on raised ground (branch claude/project-thread-l6r5nc)

`GameClient::groundAt` (apps/client/GameClientInput.cpp) used to intersect the tap ray with the plane y = 0. On maps
with cliff levels or heightfields a tap on a plateau then landed several cells behind what was tapped (Astra Craft:
the enemy base plateau, level 3 = 2.85 high; focus taps on buildings and units there missed). It now marches the ray
against the drawn ground (`GameView::heightAt`) and refines the crossing by bisection; flat ground is unchanged.
Checked in the Linux client under Xvfb with xdotool taps on the Astra Craft enemy plateau: a tap on the extractor
picture now gives (38.05, 18.63) for the extractor at (37.5, 19.5). The engine test suite was not run.
