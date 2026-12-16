# Astra Craft: camera drag on relief (2026-12-16)

Branch `claude/project-thread-75gt0g` of the fork.

## Problem

Since the tap fix of 2026-12-14 (`GameClient::groundAt` meets the drawn ground, commit 004ad547), every camera drag
(mouse pan, one-finger drag, two-finger pan, MARKUP navigation) also used `groundAt` for its two anchor points. On a
map with cliff levels and ramps the two points lie at different heights, so `cam_.target += a - b` moved the target
up and down: the view rose and fell with every slope it was dragged over (reported by a playtester of Astra Craft).

## Change

`apps/client/GameClientInput.cpp`: `GameClient::panPointAt(sx, sy, out)` anchors a drag on the horizontal plane at
the height of the camera target (`Camera::screenToGround(..., cam_.target.y)`); planets keep surface picking. The four
drag paths use it; taps and picking keep `groundAt`. Declared in `apps/client/GameClient.h`.

## Evidence

Built `aiverse_client aiverse_headless aiversebuild` (Linux, Release). Checked in the Astra Craft client and web
build (see the game's thread). `./run-tests.sh` and the Mac quick gate were not run.
