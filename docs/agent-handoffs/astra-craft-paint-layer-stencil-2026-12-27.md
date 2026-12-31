# Astra Craft: a paint layer that comes right up to what is painted into the ground (2026-12-27)

The biomass of a game on this engine is a paint layer. It ended with the cells one can walk on, so between it and a statue, a tree or a wall that is painted
into the ground there was always a strip of bare ground. The layer now goes on over such cells and ends at the outline of the thing itself.
Branch `claude/project-thread-cojrti`, on `def1ae4c3`.

- **`view.paint_layer{ stencil = "textures/x.png", stencilBounds = {x, z, width, height} }`** (`render::PaintLayer`, `GamePaintLayers`, `GameViewScript.cpp`):
  a picture of the game laid once over that rectangle of the world. Red says how much of the layer is seen; its half level is an outline, thresholded with
  derivative antialiasing, so a coarse distance field (8 texels a cell in this game, 20 KB a map) draws a sharp one at any zoom. Green multiplies the colour:
  the shade those things throw on the ground lies on the layer too. One texture a path, shared by all layers that name it, released with the last of them; a
  picture that does not load is reported once and leaves the layer whole. The surface shader has a third texture slot and a uniform `stencil`; without the
  option it draws what it drew.
- **A layer with `landOnly = false` lies on the ground as it is drawn** (`drawnCorner` in `GamePaintLayers.cpp`): the levels mesh raises cells of rock by 0.9,
  lowers water by 0.45 and slopes to them from the cells beside, `heightAt` knows nothing of it. Such a layer lay under the rock and was torn at its foot.
  Layers with `landOnly` (the default) keep the mesh they had.

Files: the ones named; docs `render-texture.md`, `scripting.md`, `skills/visuals/aiverse-paint-layers/SKILL.md`; test `script_paint_layer_image_and_edge_options`
in `tests/tests_world.cpp` (path, bounds and their defaults, refused values).

Evidence (Linux, Release):

- `aiverse_tests` (Linux, clang, Release): 281092 checks, 0 failed; the paint layer tests alone (`./aiverse_tests paint`): 36 checks, 0 failed
- The game: pictures of 16 painted maps with the layer at statues, trees, trains, houses, cars, holes in a deck and water, before and after; the
  layer draws back from a fallen base as before.

GPU-TWIN: exempt, presentation only. SIMD: exempt, no loop over pixels on the CPU.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal, a phone.
Next step: the game's own gate on this commit, then one squash into `main`.
