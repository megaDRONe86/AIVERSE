# Even flight of the directly controlled hero, silhouettes close behind a wall (2026-12-29)

Reported by a player: the hero moves in small jerks while the stick is led, on a phone and on a computer; he has no silhouette behind obstacles.

- Cause 1: the lead of `DirectControlPrediction` was (delay + 1 - alpha) ticks. It shrank as fast as the interpolated position advanced and was back on the next tick, so the drawn speed swung by half, 20 times a second.
- Cause 2: the offset was full before the sim set off: a dip of the speed in the first 0.2 s after a start or a turn.
- Cause 3: at walls the offset was halved until it fitted: leaps.
- Now: `engine/view/game/DirectControlPrediction.h` integrates the stick minus the sim's own answer to the older stick (docs/direct-control.md). `apps/client/ClientDirectControl.cpp` fills its `Frame`.
- `platform::detail::FrameSmoother` (PlatformCommon.h) evens out measured frame times on every platform; the total never drifts.
- `Renderer3D::seeThroughDepth()` 0.8 to 0.25 with the split opaque pass: a flying hero just behind a roof edge was closer to it than 0.8 and got no silhouette.
- Simulation, saves and network data are untouched. SIMD / GPU twin: not applicable (one object a frame).

Checks: the new tests of tests/tests_direct_control.inc compiled and run on their own (g++, headers only), not the whole suite; a web build drawn in software: see the numbers in the the shooter repository, tools/dev/scenes/smooth.py. Not checked: phones, other GPU backends, network play.

Measured in the web build at 60 frames a second, change of the drawn speed from frame to frame in a straight flight at 6 units a second: 2.99 on average before, 0.002 now.

Next: the player's word on the feel; the whole suite before main.
