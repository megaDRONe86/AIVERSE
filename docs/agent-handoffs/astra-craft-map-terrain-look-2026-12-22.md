# Astra Craft: a ground of its own for every map (2026-12-22)

Branch `claude/project-thread-5vnt3h` of the fork, on top of its `main` 2f776b5e2 (AIVERSE 5.0.0).

## Problem

The look of the ground (`terrain`: layers, cells, cliff, detailLook) was read once from the rules and game.json. All maps of a
game had the same four textures; Astra Craft needs a city, a jungle, a steel station and a desert.

## Change

- Map key `terrainLook` (visual, optional): the keys of the `terrain` block, laid over the game's for this map.
- `TerrainRenderer::setMapLook(const Json&)`, called by `GameView::setTerrainDetail(map)`: keeps the game's look aside
  (`gameLook_`), applies the map's keys to a copy, releases the textures of the previous look behind an idle barrier and
  asks for a full rebuild. The same block again changes nothing; a map without the key gets the game's look back.
- No shader, no uniform, no simulation change. `docs/game-format.md` describes the key.

- `view.paint_layer{landSmooth = true}` (default false): with `landOnly` the mesh of the layer ends at a rounded outline of the
  land (the half level of the cells blurred by 0.62 cells, `smoothLandCell` in `GamePaintLayers.cpp`) instead of the steps of its
  cells. On a painted ground nothing stands over those steps any more. The mesh is built once per map, as before.

GPU-TWIN: not applicable: a choice of textures, no computation.

## Evidence

The changed files compile (gcc, Linux). The unit test `map_terrain_look_covers_the_games_and_goes_with_its_map`
(`tests/tests_script_commands.cpp`), the client, `./run-tests.sh` and the Mac quick gate had not been run when this was written;
what was run later stands in a commit of its own on this branch.

### Run later (2026-12-23, Linux, build of a2d87750f)

- The native client draws Astra Craft maps with and without `terrainLook`, each captured from its own launch: every map shows its own
  ground. Going from one map to another inside one running client was not checked by itself.
- `view.paint_layer{landSmooth = true}`: a layer that grows up to painted rock ends in a smooth line there.
- The game's own gate (headless bot matches, client captures, clicks) is green on this build.
- Not run: the unit test above, `./run-tests.sh`, the Mac quick gate, the web build of this commit by this branch.
