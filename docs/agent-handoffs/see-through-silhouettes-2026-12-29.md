# See-through silhouettes, double tap of the stick, first system language only

Branch `claude/project-thread-vxjuuo`, on top of `23265840` (Android languages, 32-bit builds).

| What | Where |
| --- | --- |
| `view.entity_fx(h, {behind = {r, g, b, width}})`: a model hidden by something at least 2.4 world units closer to the camera shows there as a dark body with a bright edge | `EntityFx.h` (`kBehind`), `GameViewScript.cpp`, `GameViewDraw.cpp`; `ModelDraw::behind`, `Renderer3DMainOpaque.cpp` (two flat draws after the outlines), `Renderer3DModels.cpp` (pipeline "model behind"), `ModelShaders.h` (GLSL and MSL) |
| `gfx::PipelineDesc::depthFarther`: compare GREATER, no depth write | GL, Vulkan, WebGPU, Metal, Direct3D, CPU backends |
| `directControl.joystick.doubleTap`: two short taps in the stick's area tap the button of an ability | `DirectControls.{h,cpp}`, `docs/direct-control.md` |
| `"languageMatch": "first"` in game.json: only the first system language counts, any other one means the source language | `GameLanguage.{h,cpp}`, `docs/overview.md` |

Decisions: the silhouette uses the outline program, so no program is added to a game that warms its models; the pipeline is warmed with the
outline. The body is drawn after the edge with depth writes off, so neither needs a stencil. The 2.4 units keep a model's own parts, the
ground and its neighbours from hiding it. A model with a silhouette skips CPU occlusion culling. GPU twin: exempt, rendering only.
A tap with the drag of a double tap goes the way of the existing stick flick (InputFlow owns keys and pads of the same button).

Checked: `direct_control_stick_double_tap`, `direct_control_stick_flick`, `i18n_tags_and_negotiation` (52 checks, built as a small program
from the test sources, not the whole suite); WebGL 2 in Chromium with software rendering: silhouettes of robots behind a building in the
game Minidrones. GfxCpu.cpp compiles. Not run: Metal, Direct3D, WebGPU, the Mac quick gate; Vulkan is built with the Android version.
Next: look at the silhouettes on a phone with Vulkan.

## Second stage: whole silhouettes close behind a wall

The 2.4 units left holes when a model stood right behind a building. The opaque pass is now split while a visible model has a silhouette:
scenery, the two silhouette draws (0.8 units), then everything that moves (`kDrawNoSnowCoat`) or has a silhouette. A model cannot be hidden
by its own parts or by another unit any more. Hi-Z, surface G-buffer and checked macro frames keep the old order with 2.4 units.
Checked in Chromium (WebGL 2): robots right behind a workshop are drawn whole, no traces in a crowd of about 40 units. A silhouette costs
the model twice more, so the game asks for it only near tall scenery. Not run: the other backends, the Mac quick gate.
