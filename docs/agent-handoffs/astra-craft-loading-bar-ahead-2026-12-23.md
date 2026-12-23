# Astra Craft: a loading bar that never stands still (2026-12-23)

Branch `claude/project-thread-cojrti` of the fork, on top of a005c20e8: d64c0bf19, and the commit after it, which gives the key its name (it was `creep`; a game's store build renames words like that).

## Problem

The bar of the loading screen shows the real progress and nothing else. During one long step (a slow phone, a step that reports no share of its own) it
stands still, and a bar that stands still looks like a game that hangs.

## Change

- `splash.progress.ahead` (0 to 0.9, 0 by default: as before): while nothing new is heard of the bar goes on by itself, slower and slower (a time
  constant of five seconds), up to this share of what is left. The real progress takes it over again, and it never goes back.
- `docs/game-format.md` and its Russian twin.

Presentation only. GPU-TWIN: exempt: no bulk computation. SIMD: not applicable. No feature manifest, as for the fork's earlier hooks.

## Evidence

- Linux, release build: `aiverse_splash_boot_steps_tests` has the new case (a step that says nothing for 20 s: the bar has grown in every single second and
  is at 0.697 of 0.7 allowed; the real progress finishes it) and `aiverse_splash_choice_tests`; both pass. `aiverse_client` and `aiverse_headless` build.
- In the game, its start filmed frame by frame without a window: the bar grows in every frame until it is full.
- `aiverse_tests` on 2df1a5099: 281069 checks, 0 failed.
- The game's own full check (`night/gate.sh` of Astra Craft) on the client built from 2df1a5099: green.
- Not run: `./run-tests.sh`, a Mac, a phone, a web build with this commit.

## Next

Nothing is open here. The game's side: `"ahead": 0.4` in `SPLASH` of `tools/make_map.py` of Astra Craft. Its web page draws a bar of its own over this one.
