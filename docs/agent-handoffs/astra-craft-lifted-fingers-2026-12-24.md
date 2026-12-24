# Astra Craft: a finger that is lifted is gone (2026-12-24)

Branch `claude/project-thread-bblhpj` of the fork, on top of aed7c1cfb.

## Problem

A player of the web build could no longer drag the map with a finger: only the strip of the HUD still moved it. `GameClient::touches_` (the fingers
on the map) was only cleared in the switch at the end of `GameClient::event`, which is not reached while the match is paused, a map is loading or a
video plays. With one finger on the map a second one tapped the pause button: its press was noted, its release opened the pause and was not. From then on every
one-finger drag counted as the second finger of a pinch, so nothing panned and no tap reached the map. On iOS, where every touch has a new identifier,
that lasted until the page was loaded again.

## Change

- `apps/client/GameClientInput.cpp`: `TouchEnd` and `TouchCancel` take their finger out of `touches_` on every way out of `event()`; `FocusLost`
  empties the list, as it does in InputFlow's adapter.
- `engine/platform/web/PlatformWeb.cpp`: a browser may never report the end of a touch (a system gesture, an alert). Every `touchstart` lists the fingers
  really on the screen; one that is no longer among them gets a `TouchCancel` first.

Input only, no simulation. GPU-TWIN: exempt: no bulk computation. No feature manifest, as for the fork's earlier hooks.

## Evidence

- The web build of the game (Emscripten 6.0.13) in Chromium with real touch events (DevTools `Input.dispatchTouchEvent`, a new identifier for every
  touch, as on iOS): one finger on the map, a second taps pause, both lifted, RESUME, then two drags. Before: the map stays where it is, both times. After: it
  follows the finger, both times.
- Not run: a native build with this change, `aiverse_tests`, `./run-tests.sh`, a real phone, the lost touch of the browser (`TouchCancel` at the next `touchstart`).
