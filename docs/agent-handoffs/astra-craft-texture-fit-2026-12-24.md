# A picture larger than the device takes goes up at half its size (branch `claude/project-thread-cojrti`), 2026-12-24

Found by an external data project (a portrait RTS in its own repository): one of its sprite sheets was 8384 texels wide. `GL_MAX_TEXTURE_SIZE` is 8192 on
most phones and 4096 on about every fifth Android browser (web3dsurvey.com, MAX_TEXTURE_SIZE), so `glTexImage2D` refused it, `createTexture` gave back an
invalid handle, and the building was drawn as the box of its placeholder, without a word in the log.

| Addition | Where |
|---|---|
| `canHalve(desc)`, `halvedRgba8(pixels, w, h)`: half as wide and high, colours weighted by alpha | `engine/gfx/TextureFit.h` |
| `GLDevice::createTexture`: an RGBA8 picture beyond `GL_MAX_TEXTURE_SIZE` is halved until it fits, with one line in the log (`[gfx] NAME: W x H, this device takes N`) | `engine/gfx/gl/GfxGL.cpp` |
| `AIVERSE_GL_MAX_TEXTURE=4096`: pretends a weaker device, for tests | `GLDevice::GLDevice` |

Nothing changes for a picture that fits, and nothing else had worked before for one that does not. Users of a texture keep the size of the source
(`TextureRef::width`, `height`) and count in parts of the whole picture, so frames of a sheet stay in place. Left out on purpose: render targets, storage,
depth, compressed payloads and explicit mip chains; those are still refused. The Metal and Vulkan backends are unchanged (their limits are 16384 where the
engine runs today).

GPU-TWIN: exempt, it runs because the GPU cannot hold the source. SIMD: exempt, a load-time fallback for a few pictures.

Tests: `texture_contract` (an edge pixel keeps its colour, the average of four, one pixel, what may be halved): 0 failures. On software GL (Mesa) a scene with
`AIVERSE_GL_MAX_TEXTURE=4096` showed the same buildings as without it, two sheets of 4640 and 5920 texels halved. Not run: `./run-tests.sh` as a whole, a real phone.
