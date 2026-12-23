# An outline round a 2D sprite, and the fallen that stay (branch `claude/project-thread-cojrti`), 2026-12-23

Two hooks for view scripts, asked for by an external data project (a portrait RTS in its own repository).

| Addition | Where |
|---|---|
| `view.entity_fx(h, {outline = {r, g, b, width}})`: an outline of the sprite's own shape, `width` cells thick, eased by `time` like the other fields | `engine/view/game/EntityFx.h` (`kOutline`), `GameViewScript.cpp`, `GameSprites.cpp` (`addObject`, `emit`), `Game2DView.h`, `engine/render/SpriteShaders.h`, `SpriteBatch.h` |
| `view.hold_corpses(on)`: dead sprites keep the last frame of their `die` clip instead of fading after `corpseTime` | `EntityFx.h` (`EntityFxStore::holdCorpses`), `GameViewScript.cpp`, `GameView.cpp`, `GameSprites.cpp` (`endFrame`) |

Why: a card held over the field has to show which soldiers and buildings it will reach. `tint` cannot do it, because it only multiplies and is
clamped at 1, so a bright picture cannot be made brighter; and a result screen that waits for the player's tap stood over a base whose ruins
had faded away.

How the outline is drawn: `emit()` runs twice for an entity that has one. The first pass puts twelve copies of the picture round its place, each moved
by the width in the picture's own plane, with a team strength of exactly 1/255 (`kSpriteFlatTeam`). The sprite shader reads that as "the shape in the
team colour, in no light". So there is no new vertex attribute, no second pipeline and no texture fetch more; a sprite without an outline costs what it
did. All four variants of the shader have it (GLSL and Metal, lit and unlit, with and without HDR output). A remap of strength 1/255 meant nothing
before: it is less than one step of an 8-bit channel. The outline pass casts no shadow and is left out of the geometry kept for a second camera.

GPU-TWIN: exempt, presentation only, nothing is computed for the simulation. SIMD: exempt, a few quads for the handful of sprites that are picked out.

Tests: `view_entity_fx_script_api` (set, read back, eased out, two numbers refused, the switch reaches the store). The look was checked on captures
of the client with software GL (Mesa, OpenGL): soldiers, buildings and a building with a turning gun. Metal and WebGL were not looked at here.
