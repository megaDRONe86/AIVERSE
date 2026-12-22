# Handoff: several captures from one run (Astra Craft, 2026-12-21)

Branch `claude/project-thread-cojrti`. Asked for by the game's unattended run: judging an animation or an effect needs
a strip of frames a few ticks apart from one and the same run, and one run per picture was too slow under llvmpipe.

- `AIVERSE_SCREENSHOT_EVERY=K` (with `AIVERSE_SCREENSHOT` and `AIVERSE_EXIT_AFTER_FRAMES=N`): every K-th frame before
  the last is saved too, as `<name>_<frame>.ppm`; the last frame keeps its name. Off by default, nothing changes
  without the variable. Capture mode steps exactly 1/60 s a frame, so K = 6 is 0.1 s.
- Files: `engine/platform/PlatformCommon.h/.cpp` (the option and the name), `engine/platform/linux/PlatformLinux.cpp`
  (the call in the frame loop), `docs/overview.md`, `skills/verification/aiverse-visual-qa/SKILL.md`.

Evidence: native Linux build green; `night/shot.sh --strip 4 20 --crop zergling` of the game (four frames 20 apart of
one match) gives four different pictures that follow each other. Not run: `./run-tests.sh`, the Mac quick gate, other
platforms (the option is read in shared code, the loop hook exists on Linux only).

Next step: the same hook in the macOS and Windows frame loops if somebody needs it there.
