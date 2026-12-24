# Astra Craft: a painted surface costs only what it covers (2026-12-23)

Branch `claude/project-thread-cojrti` of the fork, on top of a2d87750f (AIVERSE 5.0.0 with the game's additions).

## Problem

A manual `view.paint_layer` was drawn over its whole rectangle in every frame, whatever was painted on it. Astra Craft lays one over the
whole field for the creep of every Hive player and one for the building field of every Aether player:

- the surface shader reads the mask and three noise lookups for every pixel of the field, also where nothing grows;
- a layer hidden with `opacity = 0` (the building field is shown only while a building card is held) was drawn all the same.

On a software rasteriser that was 3.4 ms of a frame for each Hive player and 3.3 ms for each Aether player, all through the match.

## Change

- `GamePaintLayers.cpp`: a manual layer is drawn in blocks of 8 x 8 cells (`kPaintBlock`), a block from the first stroke that reaches it
  until `clear` (`markPaintedBlocks`: the rectangle the stroke is drawn in and two texels round it). The mask is 0 in all other blocks, and
  the surface fills only above 1/2. The mesh is built again when a new block is reached, when the land or the vision changes, as before.
- Drawn in full as before: a layer that shows another canvas (`textureId`), one that was filled by `copy_from` (its strokes are not known),
  one with `edgeNoise` above 0.35 (there the noise alone could reach the soft edge).
- An empty mesh is remembered like any other and is not built again every frame.
- With `opacity` 0 the layer is not drawn. Its canvas and its image are kept up to date, so it can be shown again at any frame.
- No shader, no uniform, no script interface and no simulation change. `docs/render-texture.md` has the paragraph "Cost".

GPU-TWIN: not applicable: bookkeeping of which triangles are drawn, a few cells a stroke, no bulk computation. SIMD: the same.

## Evidence

Code commit: 9d13ac499. Linux x86_64, gcc 13, Release, software rasteriser (no GPU).

- `aiverse_tests`: 903 tests, 280,975 checks, 0 failed (74 s). New among them: `paint_layer_blocks_cover_every_stroke`, 300 random
  strokes, dabs and lines: no texel a stroke can reach may lie in a block that is not drawn, and a dab takes four blocks at most.
- Pictures of the game on a2d87750f and on 9d13ac499, same seed and tick: the first second of map 9, two Hives at 100 s on map 14, four sides
  with a building card held on map 19 (0 pixels apart). Differences elsewhere were soldiers and flags one frame apart, as between two runs of the
  same engine. Before the limit of `edgeNoise` 0.35 there was one real difference: 32 pixels by at most 8 of 255, where the noise alone had
  reached the soft edge.
- Processor time of a frame, both engines in turn: two Hives 50.9 to 37.7 ms, Aether against Vanguard 36.7 to 30.8 ms.
- Web build (Emscripten 6.0.13) of the game with this commit: the game's own walk through lesson, menu, sound, hidden tab and reload passed in
  Chromium, in WebKitGTK and in Chromium with touch.

NOT RUN: `./run-tests.sh`, the Mac quick gate, Metal, Direct3D, an Android build, a real GPU or phone.

## Next step

The owner decides whether the game moves to this commit. On a phone: compare frames a second in a match of two Hives (the game's FPS
readout) with the build on a2d87750f.
