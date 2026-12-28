# Render textures and Lua paint layers

Persistent GPU canvases are available to **view scripts only**. They never change simulation
ownership, checksums or victory. The implementation uses `gfx::Device` and has matching GLSL/MSL
shaders. A canvas can be used independently of territory: trails, ground markings and accumulated
masks use the same brush path.

## Lua

```lua
-- Pixel coordinates on an offscreen texture. No world surface is drawn yet.
local mask = view.render_texture { width=512, height=512 }
mask:stroke(30,40,200,120,{radius=12,softness=3})

-- Display the texture over a rectangular part of the terrain.
local surface = view.paint_layer {
    texture=mask, bounds={0,0,96,64},
    color={0.15,0.5,1}, opacity=0.45, border=0.06, lift=0.08,
}

-- Alternatively create a canvas and its surface together: coordinates are world x/z.
local trails = view.paint_layer {
    resolution=768, bounds={0,0,96,64}, color={0.2,0.12,0.06},
    opacity=0.6, border=0,
}
trails:stroke(10,12,14,15,{radius=0.4,softness=0.1})
-- A zero-length stroke paints a circle. Lines are capsules, so fast movement leaves no gaps.
trails:erase(12,13,12,13,{radius=0.5,softness=0.2}) -- the same brush takes the mask away again; what is painted later lies over it
trails:copy_from(mask) -- overwrite from an earlier-created canvas (scaled to fit)
trails:clear()     -- transparent; discards pending strokes/copy
trails:destroy()   -- releases the layer and GPU resources on the next rendered frame
```

Options: `bounds={x,z,width,height}` (required for a surface), `resolution` (longest texture side,
32..2048; default 512), RGB `color`, `opacity` (0..1), `border` (0..0.4 in mask-value units),
`lift` (0..2 world units), `landOnly` (default true), `landSmooth` (default false: with `landOnly`, the layer ends at a rounded outline of the
land instead of the steps of its cells; for grounds that are painted, map key `terrainLook`). Texture attachments use the source canvas;
paint that canvas directly. `copy_from(source)` requires an earlier-created source canvas,
preventing cycles and making the per-frame processing order explicit. It discards earlier pending
brushes on the destination; later brushes are drawn over the copy. Destroying its source makes the attachment invisible. Texture-reference
chains are rejected. Canvas dimensions are 32..2048 each. A surface's implicit canvas preserves
approximately equal world texel density along x/z.

Textured surfaces (2026-12-21, Astra Craft's creep): `image="textures/x.png"` (a content path, at most 256
characters, no `..`, not absolute) fills the mask with a repeating picture sampled at world x/z times `1/imageScale`
world units per repeat (`imageScale` 0.1..1000, default 4) and multiplied by `color`; `edgeNoise` (0..0.5, default 0)
moves the 0.5 threshold by a world-anchored value noise of `edgeScale` world units (0.1..1000, default 2), so a round
brush gets a living, lobed edge instead of a drawn circle; `rimColor={r,g,b[,a]}` colours the inner outline that `border`
draws (default white at 0.55). The image is decoded from the content folder once per layer (`atlas::ImageSource` and
`render::decodeImage`, so it also works from packed content), uploaded with mipmaps and a linear repeat sampler, and
released with the layer. Categorical layers (`cells`) take none of these options.

Things that are painted into the ground and stand in front of a layer (2026-12-27, Astra Craft's creep at the foot of statues and trees):
`stencil="textures/x.png"` (the same rules for its path) is laid once over `stencilBounds={x,z,width,height}` (world units; default: the
layer's own `bounds`), its last texels go on outside. Its red says how much of the layer is seen there, 0 behind such a thing. The half level
is the outline, thresholded with derivative antialiasing at any zoom, so a coarse picture of a distance field (0.5 at the outline, a few texels of ramp to
either side) draws a sharp one; its green multiplies the layer's colour, for the shade the things throw on the ground. With
`landOnly=false` the layer then reaches right up to the drawn outline instead of the cells nobody can walk on: such a layer lies on the
ground as it is drawn there too (rock cells raised, water lowered). One texture a path, shared by all
layers that name it, released when the last of them has gone. A stencil that does not load is reported once and leaves the layer whole.

Brushes accumulate a white alpha mask with alpha-over blending; tint is supplied by each surface. An eraser is the same brush in
black, so the mask is the smaller of red and alpha (a territory uploads both).
The surface shader thresholds the mask at 0.5 with derivative antialiasing and optional inner outline: a soft eraser leaves the
same living edge (`edgeNoise`, rim) as a soft brush, e.g. where a creeping ground flows round an obstacle.
`softness` is the brush's feather width, in the same units as `radius`. This first API is for masks:
image stamps, arbitrary shader execution, camera rendering and Lua pixel readback are not
exposed. Native code can sample the underlying RGBA texture in any RHI pipeline.

Cost: a surface costs pixels only where a brush has been. It is drawn in blocks of 8 x 8 cells, a block from the first
stroke that reaches it until `clear`, so a stain in the corner of a big map is not paid for on the whole map. (Not so for a
surface that shows another canvas, one that was filled by `copy_from`, and one with `edgeNoise` above 0.35: they are drawn in
full.) With `opacity` 0 a surface is not drawn at all; its canvas goes on taking strokes, so it can be shown again at any frame.

Limits: 16 live canvas/layer objects per VM, 8 million requested texels, 8192 queued strokes per
canvas. Invalid/nonfinite dimensions, bounds and brush parameters produce script errors. Callbacks
use the normal view-script instruction budget. Low material quality caps manual canvases at 512
pixels along x; territory sources retain map resolution. Flat maps only; planet projection is not
implemented. Do not treat a painted mask as gameplay state.

## Territory source

```lua
view.paint_layer {
    bounds={0,0,96,64}, source="territory", owner=1,
    color={0.16,0.52,0.96}, opacity=0.45, border=0.06,
}
```

Use the complete map bounds `{0,0,mapWidth,mapHeight}`. This adapter creates a compact one-texel-per-
cell coverage field from authoritative ownership; `resolution` does not increase gameplay precision.
It blends the raw field with a 3x3 binomial filter, interpolates changed values over about 0.2 seconds,
and lets the GPU reconstruct smooth edges. Only the bounding rectangle of changed texels is staged and copied into the persistent target.
Unchanged coverage skips uploads. There is no per-boundary mesh rebuild, GPU readback or dependence
of simulation on GPU precision. Visibility memory updates only on visible cells; never-seen land is
omitted. Changing observer resets that memory. The default ground territory overlay should be disabled
(`terrain.territory=false`) to avoid drawing both implementations.

TEST_TERRITORIES uses two such layers from `scripts/view/territory.lua`. Its simulation scripts still
paint ownership beneath soldiers and determine victory; no new simulation mechanic is introduced.
Manual canvases are ephemeral: view-script reload recreates them. Reconstruct persistent effects from
simulation state or recorded events if required. Territory layers reconstruct automatically.

## Native architecture and lifetime

- `engine/render/RenderTexture`: RGBA8 render target, normalized-UV capsule brush queue, clear,
  partial upload, texture blits and public texture handle. `flush()` submits one pass and one vertex upload for
  the batch, with a bounding quad and draw call per stroke. No compute shaders are required.
- Logical UV row order matches CPU uploads on both Metal and GL; the brush vertex shader accounts
  for the render-target Y convention. Other texture-producing passes must explicitly use that convention.
- Call `flush()`/`upload()`/`blit()` outside an active render pass. Sample `handle()` inside subsequent passes;
  do not simultaneously sample and render into the same target. Call `shutdown()` before device death.
- `PaintLayers` holds CPU descriptions shared by Lua and the view. GPU resources belong to
  `GamePaintLayers`, not the Lua VM. It renders before fog/UI, with depth testing and no depth writes.
- Surface geometry is cached until the visible/land mask changes or terrain is rebuilt. The current
  implementation uses one quad per map cell and one surface draw per layer; very large maps may need
  chunking. Coverage scans remain O(map cells × territory layers); this is not a GPU ownership solver.
- Client and editor both pass the active view-script layers into `GameScene`; stop/restart/reload releases
  old GPU resources. Ordinary games without paint layers use their existing rendering unchanged.

## Validation

`script_paint_layers_are_bounded_and_view_only` checks Lua brush coordinates, rejected input,
territory/manual separation, lifecycle and unchanged simulation checksum. Runtime Metal screenshot
checks cover TEST_TERRITORIES and a manual canvas. GL, Android and web require device validation.

Verified on macOS/Metal (2026-10-29): 4977 checks, 0 failures; skirmish seed 3 and
mushrooms seed 3 both finish with Blue winning. The packaged 99-file TEST_TERRITORIES app
starts successfully. The editor was rebuilt, restarted and its running game screenshot inspected.
The manual-canvas screenshot verifies an asymmetric capsule copied into a second canvas with an
additional circle: UV orientation, ordered copies and subsequent brush accumulation are correct.
No comparative frame-time speedup is claimed; GPU/CPU profiling on weak devices remains future work.

Static surface meshes use immutable buffers. Metal dynamic buffers rotate across frames in flight,
so a once-uploaded cached mesh must not use that path (otherwise the layer disappears on other frames).

## Stage 120 — GPU-fenced canvas resources (2026-11-19)

Canvas GPU lifetime is now explicit and independent of game genre:

- `engine/render/CanvasGpuRetirement.h` owns a device-bound
  `AsyncResourceRetirementQueue` of GPU buffer, texture, pipeline and
  shader handles. Each batch is released only after real GPU completion.
  Unsupported async tokens require a successful full idle barrier.
  Pending/Failed completion never authorizes destruction.
- `RenderTexture::setRetirementOwner(owner)` lets a native host borrow
  one shared queue before canvas `init`; `setGpuDeviceLease`
  supports a host GPU epoch. Standalone canvases construct their own
  owner, can call `collectRetiredResources` at a safe frame boundary,
  and must call `shutdown` before destroying their Device.
- `flush` and `blit` allocate per-batch vertex buffers *before*
  opening a pass. Invalid GPU allocations do not submit the draw;
  brushes remain queued for retry. Every transient buffer and
  temporary upload image is retired by a real GPU fence, rather than
  destroyed immediately after `endPass`.
- `GamePaintLayers` creates one shared retirement pool for all canvases,
  meshes, coast textures and shader programs. Layer removal/resize/
  source reset queues old resources; the pool survives until its
  owner-host shutdown and drains after actual GPU idle. The existing
  GameView GPU lease is forwarded. Editor and GameClient poll the pool
  once at their GPU owner frame boundary (outside render passes).
- Paint mesh replacement is transactional: failed new GPU allocation
  preserves the previous mesh. Editor Stats reports pending resources,
  orphan counts, failed completion tokens and fallback idle failures.

**Current Stage 120 source-only status:** no new native CMake build,
CTest, GPU visual comparison, sanitizer or performance test was run.
The macOS/Metal verification cited above is historical and **does
not validate this Stage 120 refactor**. Keep Draft PR #22 unmerged.
See [Stage 120 handoff](agent-handoffs/animation-stage120-canvas-gpu-retirement-2026-11-19.md).

## Stage 121 — failed canvas uploads preserve authored input

`RenderTexture::upload` returns bool (old void-style callers
may ignore the result). Failure to create the staging texture or
the GPU blit vertex buffer returns false without claiming the
partial target update succeeded. The staging texture is still
GPU-fence-retired through Stage 120's canvas owner.

`GamePaintLayers` now retries source image updates safely:
categorical palette/cell changes retain dirty flags when staging
fails; coastline texture allocation failure does not acknowledge
the new sea-mask hash; territory coverage layers remember failed
partial GPU uploads and retry the entire latest CPU image even
when no further cell changed; manual `copy_from` is retained
until its GPU blit actually submits, before later brush strokes.
No Lua command or simulation checksum semantics were changed.

This stage is **source-only and NOT COMPILED/TESTED**.
See [Stage 121 handoff](agent-handoffs/animation-stage121-universal-lod-attachments-2026-11-19.md).

## Stage 122 — checked canvas flush and failure diagnostics

Native `render::RenderTexture` now provides
`bool flushChecked()`. If the GPU cannot allocate temporary
brush vertices it returns false and keeps queued strokes and
clear intent for retry; legacy `void flush()` remains a thin
source-compatible wrapper. `blit` and partial `upload` propagate
a failed flush and do not report their own command as applied.
`SubmissionStats` separately counts failed brush-buffer,
blit-buffer and upload-texture allocations. Paint layers avoid
rendering incomplete canvas passes and the Editor statistics
reports these counters for currently live paint owners.
All transient GPU handles still retire through Stage 120's
CanvasGpuRetirement queue and genuine completion tokens.

**NOT COMPILED, GPU-TESTED or benchmarked** for Stage 122.
See [Stage 122 handoff](agent-handoffs/animation-stage122-rig-retarget-2026-11-19.md).
