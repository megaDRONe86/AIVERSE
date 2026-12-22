# Astra Craft: a splash without the loading labels (2026-12-21)

Branch `claude/project-thread-cojrti` of the fork.

## Problem

The game's release build shows its own splash (key art, logo, a coloured progress bar). Under the bar the client always
wrote the loading step or the resource it was reading (for map loads a file path) and the percent, in a thin light
font over the art: fine for development, out of place in a store build.

## Change

- `engine/splash/SplashData.h/.cpp`: `Spec::statusText`, read from the splash block (`"statusText"`, default true).
- `apps/client/ClientSplash.cpp`: the start-up overlay draws `drawLoadingStatus` only when the block allows it.
- `apps/client/ClientLoading.cpp`, `GameClient.h`: map loads read the same key from the block `resolveMapBlock` picks
  (`mapStatusText_`).
- `docs/game-format.md`: the key under "Progress bar".

Default behaviour is unchanged. No simulation code. GPU-TWIN: not applicable (UI only).

## Evidence

Built `AiverseGame aiverse_headless` (Linux, Release). Native client with the Astra Craft deck build
(`"statusText": false`): the splash shows the art, the logo and the bar, no label and no percent (before: "Ready" and
"100%" under the bar). `./run-tests.sh` and the Mac quick gate were not run.
