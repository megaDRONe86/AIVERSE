# Astra Craft: an eraser for painted layers (2026-12-23)

Branch `claude/project-thread-cojrti` of the fork, on top of 25c6a15ed.

## Problem

The game paints a creeping ground on a `view.paint_layer`: brush discs that merge into one region, its edge made ragged by the layer's edge noise. The
layer ends where the rock of the map begins, in whole cells. On a city map, where cars stand in small boxes of rock cells in the middle of a road,
that cut straight rectangles out of the region, and at the foot of a painted wall the edge went in steps. A script could only add to the mask.

## Change

- `layer:erase(x0, z0, x1, z1, {radius =, softness =})`: the same brush as `stroke`, black over the white mask; what is painted later lies over it.
  The surface takes the smaller of red and alpha as its mask, so a soft eraser leaves the same living edge and rim as a soft brush.
- A territory layer uploads its value in red, too (its rgb was 0): it looks as before.
- `docs/render-texture.md`, `docs/scripting.md` and its Russian twin.

Presentation only, nothing changes for a layer that is never erased from: a white brush gives red and alpha the same value. GPU-TWIN: exempt: no bulk
computation. SIMD: not applicable. No feature manifest, as for the fork's earlier hooks.

## Evidence

- Linux, release build of `aiverse_client`, `aiverse_headless`, `aiverse_tests`; `script_paint_layers_are_bounded_and_view_only` has the new cases
  (an eraser, a bad radius, a territory layer refuses it, the colours of both brushes). The whole of `aiverse_tests`: 281069 checks, 0 failed, on
  this very tree.
- In the game, looked at in frames of the client without a window: the creep round the cars, the walls, the trees and the statues of six maps.
- Not run: `./run-tests.sh`, a Mac, Metal (the MSL of the surface got the same line as the GLSL, but nobody has compiled it), a real graphics card.

## Next

Nothing is open here. The game's side: `keep_off` in `game/scripts/view/deck_land.lua` of Astra Craft.
