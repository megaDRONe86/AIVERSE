# Android: the interface keeps its size while the render scale changes (2026-12-24)

Seen on an emulator (GLES, 720x1600, a slow machine): when `QualityGovernor` took the render resolution from 720x1600 to 360x800,
one captured frame showed the whole interface much too small; the next one was right.

Cause: `run()` in `engine/platform/android/PlatformAndroid.cpp` applies a pending `setRenderScaleFactor` between frames. On GLES the
surface still hands out one buffer of the old size (`eglQuerySurface` reports the new one after the next swap), but `state().scale`
(framebuffer pixels per point, `platform::dpiScale()`) changed at once. So that frame was laid out for the new size and drawn into a
buffer of the old one. On a phone it lasts one frame, at every step of the resolution.

Fix: on GLES the new scale waits in `g_scaleNext` and is taken together with the first buffer of another size, with the `Resized` event.
Vulkan is as before: there the swapchain follows the request in the same frame. A new window (`applyRenderScale` in
`APP_CMD_INIT_WINDOW`) forgets a waiting scale.

Not built and not run on this machine: it has no Android NDK. To be checked with the next Android build of the game: the log has
`[gfx] screen WxH, render ...` at the change, and no frame around it may show another size of the interface.
