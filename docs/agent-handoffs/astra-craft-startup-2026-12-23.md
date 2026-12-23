# Astra Craft: a shorter start, and numbers on the screen of a test build (2026-12-23)

Branch `claude/project-thread-sudcf1` of the fork, on top of 9da70e3e1 of the fork (AIVERSE 5.0.0 with the game's additions).

## Problem

The player of an Android test build on a budget phone found the start long. On Linux, with the start timed step by step, `AudioEngine::loadBank`
took 0.8 to 1.0 s of the 1.0 to 1.2 s before the menu: the bank of the game has some 590 sound and voice files (about 11 minutes of mono
sound, 60 MB decoded), and they were decoded one after another on the main thread. Music is streamed and was no part of it.

## Change

- `engine/audio/AudioEngine.cpp`: the files of a bank are decoded by a `WorkerPool` (up to 7 threads and the caller) before the sounds are
  read. The reader is still called on the caller's thread only, in batches of 16 files a thread, so the compressed bank is never in memory as a
  whole. One decode a file, one warning a bad file, as before. Without threads (WebAssembly) the pool runs on the caller.
- Second commit: `AudioConfig::decodeInBackground` (the game client sets it): `loadBank` reads the files and returns, half the cores (4 at most)
  decode them, `update()` puts the clips into the sounds on the main thread. A sound without a clip yet does not play; of several variations one
  that is there is taken. `soundsDecoding()` counts the rest. A new bank and `shutdown` stop the threads. Ignored without threads (web).
- `TextureCache::prefetch` / `dropPrefetched`: a known list of images is decoded on several cores and kept until `resolve` asks. `ClientFx`
  hands it the pictures of all effects of `fx/fx.json`.
- `apps/client/ClientSplash.cpp`: every step of the start prints its time (`[loading] step audio in 283 ms`).
- `apps/client/ClientReadout.h` (new), game.json `"readout": true`: frame rate and slowest frame of the last second, size of the picture, time
  from the start of the process to the menu with its long steps, time of the last map, shader builds, memory, heat. Over every screen, no
  input. Off by default; a release build leaves the key out.
- `platform::processAgeMs()` (Linux and Android; 0 elsewhere), `pipelineBuildStats()` for the OpenGL device.

No simulation change. GPU-TWIN: exempt: file decoding at load time and a text overlay.

## Evidence

Linux x86_64, gcc 13, Release, 4 cores, software rasteriser, the content of the game's store build.

- Step "audio": 810 to 1040 ms before, 283 to 291 ms after. First menu frame 2400 to 1926 ms, of which 1.6 s is the shortest splash the game asks for.
- With the second commit: step "audio" 54 to 140 ms, step "effects" 57 to 112 ms (120 to 125 before).
- Android emulator without hardware support, first commit: of 245 s of steps "audio" took 151, "effects" 67, "interface" 22.
- `aiverse_tests`, second commit: 280,985 checks, 0 failed. New: `audio_bank_decodes_files_in_parallel` (300 sounds with a file of their own and one shared
  file: order, one read a file, on the caller's thread, one warning a bad file), `audio_bank_decodes_in_background`. `aiverse_device_telemetry_test`: OK.
- Android arm64 Release build made. Not run: `./run-tests.sh`, the Mac gate, Metal, the web build, a real phone.

## Next step

Read the numbers off the phone. If "shaders" is a large part of "map", keep linked programs on disk (`glProgramBinary`) for the second start.

## Second stage: numbers from a phone, and a loading screen that never stops

First screenshot of the readout (Android 14, Mali-G52, a packed and encrypted build of 89981308c): start 17.3 s, effects 11.8, interface 2.0,
audio 0.7, map 1.0.

- **Cause.** The build packs small pictures into 2048 atlas pages. Trimmed regions are cut out on the CPU, and `atlas::ImageSource` keeps one
  decoded page, so the order of the effects decoded a whole page again for most pictures: 67 decodes for 133 pictures, 1960 ms on Linux
  (76 ms with the pictures as files). `prefetch` did not see atlased pictures at all. A run from loose files never shows this.
- `TextureCache::prefetch` cuts atlased pictures page by page; `resolve` takes a prefetched picture first.
- `ClientFx::initSlice`, `GameClient::initSlice`, `initUiSlice`: the steps of the effects and the interface run in pieces (Boot's `stepUntil`),
  so the loading screen keeps moving. The longest piece of the effects: 12 ms on Linux. Still in one piece: the game's `ui/main.lua` (120 ms)
  and the sound bank (45 to 60 ms).
- `AudioConfig::decodeInBackground` also reads the files on the workers. A missing file is reported by `update()`, not by `loadBank`.
- The readout is drawn over full-screen UI.

Evidence: `aiverse_tests` 281,040 checks, 0 failed; the client from loose files and from an atlased pack on Linux, captures of the splash and of a
full-screen screen with the readout. NOT run: `run-tests.sh`, the Mac gate, Metal, a web build, a phone with this version.
The UI has the same one-page cache (`ClientUi.cpp`, `setImageSource`); a game with many atlased UI pictures should group them or set
`"atlas": {"enable": false}`, as Astra Craft does.
