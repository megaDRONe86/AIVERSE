# Moving air in the shape of a 2D sprite (branch `claude/project-thread-0lzdpa`), 2026-12-24

One hook for view scripts, asked for by an external data project (a portrait RTS in its own repository): a cloaked unit has to be seen as moving
air that bends the picture behind it.

| Addition | Where |
|---|---|
| `view.entity_fx(h, {haze = 0..1})`: the picture behind the sprite is bent in the sprite's own shape, with a light rim and a band that runs over it; eased by `time` like the other fields | `engine/view/game/EntityFx.h` (`kHaze`), `GameViewScript.cpp`, `GameSprites.cpp` (`addObject`, `emit`), `Game2DView.h`, `engine/render/SpriteBatch.*` (`kSpriteHaze`), `SpriteShaders.h` (`kSpriteHazeFS`, `kSpriteHazeMSL`) |
| A cloaked enemy that nobody detects and whose haze is above 0 is drawn as that air alone, on ground the viewer sees. Without `haze` nothing changes: it is not drawn | `SceneObject::cloaked` in `GameView.h`, `GameView.cpp` |
| `Renderer3D::pictureSoFar()`: a copy of the frame as it is at this moment | `engine/render/Renderer3D.h`, `Renderer3DOverlays.cpp`, `Renderer3DDevice.cpp` |

How: all hazy sprites are drawn after every other sprite of the batch, so one copy of the picture a frame is enough however many there are. The pass is
ended, the colour copied (`Device::copyColor`), and the pass goes on without clearing. The copy, its texture and the pipeline are made only when a hazy sprite
is drawn; a frame without one costs what it did. Where the copy is refused the shader draws the rim and the band without bending anything.

GPU-TWIN: exempt, presentation only, nothing is computed for the simulation. SIMD: exempt, a few quads.

Tests: `aiverse_tests` whole, 281070 checks, 0 failed (`view_entity_fx_script_api` sets the field, reads it back and eases it). The look, with and without the
copy, was checked on captures of the client with software GL (Mesa, OpenGL). A frame of 720x1560 with 14 such units took about 6 ms of 80 more there, on one CPU
without a graphics card. WebGL, Android and Metal were not looked at here: in a browser and on a phone look at a cloaked unit once after the next build.
