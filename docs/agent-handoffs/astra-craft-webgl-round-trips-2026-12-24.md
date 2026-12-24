# The first frame of a page no longer waits for the graphics process (branch `claude/project-thread-cojrti`), 2026-12-24

Found by an external data project: its web page stood still for two seconds after the first tap, and the music that the tap starts was silent as long. A profile of
that frame: 1100 calls of `getError`, 1.6 s of it. In a browser each is a question to the graphics process, which answers only after all it was given is done;
`createBuffer` and `createTexture` ask twice for every small buffer and picture, and RmlUi makes hundreds of them for the first picture of a menu.

| Change, web only | Where |
|---|---|
| `createBuffer` up to 1 MiB and `createTexture` of a plain 8-bit picture up to 1024 x 1024 do not ask for an error (`kUnaskedBufferBytes`, `kUnaskedPicturePixels`; both 0 on every other platform) | `engine/gfx/gl/GfxGL.cpp` |
| the row length and image height of the unpack state are not read back: on the web only this file sets them and puts them back after each upload (`readUnpackRows`) | the same |
| `copyColor` asks (two questions about the framebuffers, two about errors) only the first time for a pair of pictures of one size (`kTrustProvenCopies`): moving air (`haze` of `view.entity_fx`) copies the screen in every frame | the same |

What is no longer noticed is running out of memory on a small upload; the next larger one, a render target or a checked section still reports it. A lost context
shows as before: it hands out no names.

GPU-TWIN and SIMD: exempt, calls of the graphics API.
