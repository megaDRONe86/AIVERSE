# Astra Craft: textured paint layers with a living edge, tints on sprites (2026-12-21)

Branch `claude/project-thread-cojrti` of the fork.

## Problem

1. The game's Zerg creep is a manual paint layer (round brush strokes round every building). The product owner: it
   looks drawn, "a big round circle appears at once"; the creep needs a texture and an organic shape. A paint layer
   could only fill its mask with one flat colour and a white rim.
2. `view.entity_fx{tint=...}` changed 3D models only. The game's units and buildings are 2D sprites, so the breathing
   tints of its cards (a rushed building, stimmed soldiers, warp-ins) and any hit blink were silently not drawn.

## Change

- `engine/render/PaintLayer.h`: manual layers carry `image` (a content path), `imageScale`, `edgeNoise`, `edgeScale`,
  `rimColor`.
- `engine/view/game/GameViewScript.cpp` (`vPaintLayer`): parses them; the path must be relative, without `..`, at most
  256 characters; `imageScale` / `edgeScale` 0.1..1000; `edgeNoise` clamped to 0..0.5; categorical layers refuse them.
- `engine/view/game/GamePaintLayers.h/.cpp`: the surface shader (GLSL and MSL, one body each) samples the image at
  world x/z / `imageScale` (second texture slot, `sampler s1` on Metal), multiplies it by the layer colour, moves the 1/2
  threshold by a world-anchored value noise (`edgeNoise`, `edgeScale`) and mixes the rim towards `rimColor`. The image
  is read through `atlas::ImageSource` with `platform::readContentFile` and `render::decodeImage` (works from packed
  content), uploaded once per layer with mipmaps and a linear repeat sampler, and released on reset / erase.
- `engine/view/game/GameView.cpp`: passes the content base to the paint layers.
- `engine/view/game/GameSprites.cpp` (`Rts2DView::addObject`): an entity's `tint` multiplies the sprite's vertex colour,
  each channel clamped to 0..1 (a sprite can be darkened or shifted towards a colour, not brightened).
- `engine/view/VisibilityField.cpp`: the low tier of the fog overlay (shadows Off / Low, also after the adaptive
  quality ladder stepped them down) draws the smooth style with one bilinear tap and the smoothstep ramp (shader style
  4) instead of hard cells; the game's browser check showed the fog as a grid of squares once the ladder had stepped
  down in a slow browser. Same cost (one texture fetch).
- Docs: `docs/render-texture.md` (textured surfaces), `docs/scripting.md` (`view.entity_fx` on sprites),
  `docs/game-format.md` (fog on weak GPUs).
- Test: `script_paint_layer_image_and_edge_options` in `tests/tests_world.cpp` (options land in the layer, bad ones
  fail, the simulation checksum does not change).

Defaults are unchanged: a layer without the new keys draws as before; `tint` 1, 1, 1 leaves sprites as they were.
GPU-TWIN: not applicable (presentation shaders only, no computational algorithm moved).

## Evidence

Built `AiverseGame aiverse_headless` (Linux, Release) and the web client. Native client (Xvfb, GL) with the Astra Craft
deck build: the Zerg creep is a tiled organic texture with a lobed edge and a dark violet rim that grows from the
buildings; stimmed soldiers and hit soldiers change colour. The same client with `AIVERSE_SHADOWS=low`: the fog edges
are soft (no square cells). The web client of the game (Emscripten 6.0.13) built and started.

`aiverse_tests` built on Linux (Release): the new test 10 checks, 0 failed; the whole `script_` family 358 checks, 0
failed. Not run:
`./run-tests.sh` and the Mac quick gate.

## Next step

The Mac quick gate before anything of this branch goes to `main`.
