# Astra Craft: music from the first frame of the splash (2026-12-23)

Branch `claude/project-thread-cojrti` of the fork. Code: fd7842c6f, merged with d4e1cb74a (sounds of a bank decode on every core) in a5f12ba38.

## Problem

The owner of the game: "the music has to start on the loading screen already, the moment the picture is there". The music of a menu started when
the last init step was done. On the web that is after the download as well, half a minute on a slow line, and no page may sound before somebody
has touched it: a game that opens with a narrated scene would tell it to nobody.

## Change

- game.json `"splash": {"music": name}` (docs/game-format.md): the client opens the sound device before the first frame, loads a bank of that one track
  (with the levels of the bank and of the player) and plays it; the init step "audio" adds the rest of the bank and the music goes on. The menu
  does not start its own then. The background of a phone and a window closed in the middle of loading are answered during the splash too.
- Web: the page may play the track itself while engine and content are being downloaded, `Module.splashMusic = { position(), wait(), stop(fade) }`
  (`platform::hostMusic...`, Platform.h). The client's own music is held (`AudioEngine::holdMusic`) until frames come steadily (10 in a row under 0.1 s, 4 s at
  the longest), then it starts where the page is in the track and the page fades out. The engine's sound is made between two frames there, so a
  loading step would tear it. A loaded game that is still silent asks `wait()` and stays on its splash while that says so. The player's
  music level goes to `Module.splashMusicLevel(level)`, for the page's next visit.
- `AudioEngine`: `playMusic(name, fade, startAt)`, `holdMusic` / `releaseMusic(fade, startAt)`, `audible()` (a browser's device is open and mute until a touch).

Everything is presentation and off without the key. GPU-TWIN and SIMD: not applicable, no bulk computation. No feature manifest, as for the fork's
earlier hooks.

## Evidence

Linux x86-64, software rasteriser, no sound card (null device, recorded or asked for its state):

- `aiverse_tests`, whole run on a5f12ba38: 281,033 checks, 0 failed.
- Native client, first launch with an empty profile, the mix recorded: the title track is there from the first frame on and has no gap while the
  init steps run or when the game takes over.
- Web build (Emscripten 6.0.13) of the game, its check `night/webcheck.js` in Chromium with a mouse, in Chromium with touch and in WebKitGTK: nobody touches
  the page and the loaded game waits on its splash; the track sounds from the first touch on and the game goes on with it; behind another tab the
  sound is suspended and comes back; touched while the game loads on a second visit, the page plays the track before the game is there; no errors in the console.

- `aiverse_tests`, whole run on 4c74bf028 (merged with 89981308c, the bank is decoded in the background): 281,039 checks, 0 failed.

Not run: `./run-tests.sh`, a Mac, an Android device, Safari on an iPhone. Nobody has listened to it: the levels and the states of the devices were read.

## Next step

The owner listens to it in the browser and on a phone. After that: the Android build of the game with this engine, the fork's `main` with the owner's word.
