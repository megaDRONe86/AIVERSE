# Astra Craft: the loading screen fades without a flash of its background colour (2026-12-27)

A game whose first page shows the same picture as its loading screen should not notice the handover. It did: for the length of `fadeOut` the
background colour was blended over the page as well, under the picture, so up to a quarter of that colour came through in the middle of the fade
(the picture turned greenish for a sixth of a second). Branch `claude/project-thread-cojrti`, on `648ba2380`.

- `SplashScreen::draw` leaves the background colour out of the fade while an opaque picture covers the whole screen. Whether a picture covers it says
  `splash::covers(item, W, H)` (`SplashData`: upright, at full strength, over the target but for half a pixel); whether it is opaque is looked at once,
  as it is loaded (a layer of one still picture that is not fitted inside the screen). Everything else fades as it did.

Files: `engine/splash/SplashData.{h,cpp}`, `engine/splash/SplashScreen.{h,cpp}`; docs `game-format.md` (both languages); test `tests/splash/choice.cpp`.

Evidence (Linux, clang, Release): `aiverse_splash_choice_tests` and `aiverse_splash_boot_steps_tests` pass. The game filmed from its first picture on:
the mean colour of the picture went off by up to 8.2 of 255 for five frames before, by 0.5 at most now.

GPU-TWIN: exempt, presentation only. SIMD: exempt, one look at one picture while it is loaded.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal, a phone.
Next step: with the stencil of the paint layers one squash into `main` after the game's own gate.
