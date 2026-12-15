# Smooth terrain on GL backends and a slope limit for the fog sheet (branch `claude/project-thread-qnhmjs`), 2026-12-09

Found while moving an external data project (a portrait RTS in its own repository) to a cliff-level map drawn with
`terrain.style: "smooth"`. Nothing game-specific entered the engine.

| Change | Paths | Documentation |
|---|---|---|
| Bug fix: with `terrain.style: "smooth"` the GL backends (GL33, GLES3 / WebGL2) drew the whole terrain as grey rock. The detail normal and splat maps were bound to texture units 16 and 17, and `GLDevice::setTexture` serves units 0..15 only. On these backends the two maps now use unit 4 (the cell splat map, unused with a detail surface) and unit 14 (the cliff normal map), and the terrain stays below the normal-map tier while a detail surface is drawn (`TerrainRenderer::detailSharesUnits`, shader define `TERRAIN_DETAIL_SHARED_UNITS`). Metal, Vulkan and D3D are unchanged | `engine/view/game/GameTerrainRender.{h,cpp}`, `engine/view/game/GameTerrainShaders.h` | none (bug fix) |
| Bug fix: the second terrain shader build site (`prepareFrame...`, tier loop) did not define `TERRAIN_GL_NORMAL_ATLAS`; GLSL ES rejects an undefined macro in `#if`, so the High tier failed to compile on GLES3. The shader now defaults both defines to 0 | `engine/view/game/GameTerrainShaders.h` | none (bug fix) |
| `fogOfWar.maxSlope` (visual key, default 0 = off): the fog sheet rises at most this much per world unit. Next to a tall cliff the sheet was a wall one cell wide; seen at a gameplay camera angle it showed as a black wedge (several layers of fog behind each other). Heights only grow, so the sheet covers what it covered before | `engine/view/VisibilityField.{h,cpp}` | `docs/game-format.md` "Fog of war look" |

Compatibility: no simulation, save, replay or network change. `maxSlope` is opt-in. The shared units apply only to
GL backends with a detail surface, which did not draw correctly before.

## Verification

- Linux release build (gcc, Ninja) of `aiverse_client aiverse_headless aiversebuild`: built.
- Linux client under Xvfb (Mesa llvmpipe, GLES3), the external project's 60 x 88 cliff-level map, `AIVERSE_TERRAIN`
  `low` / `medium` / `high`: before the fix grey terrain (and a shader compile error on `high`), after it textured
  ground, bevelled cliffs with rock, ramps. Fog of war with `maxSlope: 0.7`: no wedges at the cliffs.
- `./run-tests.sh`, the Mac quick gate, Metal / Vulkan / D3D, Android, iOS: **NOT RUN** (cloud container).
- No unit tests were added. Next step before `main`: a shader compile test of the `TERRAIN_DETAIL` variants with
  `TERRAIN_DETAIL_SHARED_UNITS 1` in `tests/render`, and a test of `limitSheetSlope`.
- Not done: on GL backends a smooth terrain never uses layer normal maps or triplanar cliffs (tier capped at Medium).
  Lifting that needs more than 16 texture units in `GLDevice::setTexture` or packing the detail maps.
