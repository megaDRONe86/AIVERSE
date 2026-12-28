# Astra Craft: a match that catches up, a screen that stays on, a title that is there at once (2026-12-28)

Three things a game on a phone needed and its scripts could not do. Branch `claude/project-thread-cojrti`, on `ba63235db`.

- **`game.speed([n]) -> n`**, for the scripts of the interface: the running match goes n times faster than the clock (0.25 to 16), its picture with it (legs,
  shots, effects). A league battle that went on while the player was in another app shows him in a second and a half what he has missed. The ticks stay what they
  are, so the match itself is the same. 1 again with the next match and in the menu; `nil` where the pace is not this device's own (a match with others, a
  city, a replay). It multiplies `AIVERSE_SIM_SPEED` and the host's own speed.
- **`platform::keepScreenOn(bool)`**: a phone's screen neither dims nor locks. The client asks for it while a match runs (`Screen::Playing`), a page for
  itself with **`game.keepScreenOn([on]) -> on`** (a film that is only watched). Android: the window's flag, told again to every new window. iOS:
  `idleTimerDisabled`. Web: Screen Wake Lock, asked for again when the page comes back; a frame without the right to it goes on as before. A desktop takes no notice.
- **The loading screen opens with all its layers.** It loaded one image after the other, 8 ms of a frame, and its clock ran meanwhile: a title of ten letters
  came in letter by letter, on a slow phone with gaps. Now the first image of every layer comes before all other frames, a frame may take 30 ms until the
  screen has opened, and the clocks start when all of them are there or half a second after the first one. The first load step waits for that moment
  (`SplashScreen::opened`).

Files: `apps/client/ClientScript.cpp`, `ClientUi.cpp`, `GameClient.{h,cpp}`, `GameClientMatch.cpp`; `engine/platform/Platform.h`, `PlatformCommon.cpp`,
`android/PlatformAndroid.cpp`, `ios/PlatformIOS.mm`, `web/PlatformWeb.cpp`; `engine/splash/SplashScreen.{h,cpp}`, `SplashBoot.cpp`; the list of the `game`
table in `apps/editor/core/UiOps.cpp`; docs `ui-scripting.md`, `game-format.md` (both languages); skill `skills/ui/aiverse-game-screens`; test
`tests/splash/boot_steps.cpp` ("a title in pieces").

GPU-TWIN: exempt, control and presentation only. SIMD: exempt, no loop over data.

Evidence (Linux, clang, Release): `aiverse_splash_boot_steps_tests` (a title of six pictures opens with 6 of 6, on a slow phone with 3 of 6 after half a second),
`aiverse_splash_choice_tests`, `aiverse_ui_viewport_tests` and `aiverse_tests` (281,092 checks, 0 failed) pass. In the game, the client stopped with
`SIGSTOP` in the middle of a match: after 5, 7, 10 and 13 seconds away it ran at 4 to 8.7 times the pace for 1.3 to 1.5 s, by exactly the ticks it had missed, and before
and after that at 20 ticks a second; six sounds at the most while it caught up; a match that was decided meanwhile ended at the normal pace. The loading screen filmed on a
quarter of one core: the title came in whole, 0.6 s after the picture.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal. The Android and iOS parts of `keepScreenOn` are not compiled here (no SDK): the first Android
build has to show that the screen stays on in a match and in a film, and goes dark again in the menu.
Next step: with the stencil of the paint layers one squash into `main` after the game's own gate.
