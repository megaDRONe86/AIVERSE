# The phone's keyboard comes with the field (branch `claude/project-thread-cojrti`), 2026-12-29

Found by an external data project: a window with a text field opens, a script gives the field the focus at once, and on one phone (Android, not a stock one) no
keyboard comes until the player taps the field himself. On a stock Android 14 emulator it does come by itself. The game had asked once. A tap on the field that has
the focus already asked for nothing, and an input ends on Android as soon as the height of the keyboard falls back to 0, whoever has put it away.

| Change | Where |
|---|---|
| Android: the keyboard is asked for until it is there (after 0, 0.15, 0.45, 1.05, 2.05 and 3.55 s, from the second time on through `WindowInsetsController` too), and one that goes within 0.8 s after it came is fetched back, twice at most. One the player puts away later stays away: the input ends as before | `AiverseActivity.java` (`askForKeyboard`, `onKeyboardHeight`) |
| A tap that ends on the focused field asks again while `softKeyboardHeight()` is 0, on every platform | `UiLayer::syncTextInput`, `fieldTapped` in `engine/ui/UiLayer.cpp` |
| Web: asked again for the input that has the focus, the page lets it go and takes it back: a browser brings a keyboard that Back has put away only for a new focus. That blur does not end the input | `aiverse_web_text_input` in `engine/platform/web/PlatformWeb.cpp` |

iOS is as it was; the second row holds there as well. Docs: `docs/overview.md` and its translations, `Platform.h`.

Evidence:

- `aiverse_ui_viewport_tests`: passed, with a new block: asked once when a script gives the focus, again for a tap without a keyboard, not for one with it, not
  for a touch the system takes away; closed by the player the field lets go and the next tap opens it.
- The activity compiles against the library of API 36 (`-source 11`). Its logic was run on the JVM against a made-up phone, API 34 and 29, twelve cases each: comes
  at once, comes late, does not hear the first two askings, puts the keyboard away in the moment it came (early and late), does so every time, never brings one,
  is closed while it is still asked, is closed and opened in one moment.

- Android 14 emulator (API 34, x86_64, everything in software), an external data project on `7cc6eb301`: after a cold start the window with the field opens, the
  keyboard comes by itself and stays, the letters are in the field; the same for a second window with a field. Put away with Back it stays away (42 s watched), a tap
  on the field brings it back; it goes with the window and comes when that is opened again. With the process of the input method stopped right before: there after 16
  to 30 s. The log holds 11 calls of `showSoftInput` in the first 6 s, most of them in pairs: from the second asking on the `WindowInsetsController` makes one of its
  own. No harm seen.
- Web release build in Chromium with touch, 390x823: the hidden input has the focus within the tap that opens the window; a tap on the field that has it lets go and
  takes it back within the same tap; typed letters are in the field before and after.
- The project's own gate is green on this engine.

GPU-TWIN and SIMD: exempt, a few calls of the system per tap.
Not run: a real phone (the one that showed it is not here), Safari, the Mac quick gate, iOS.
Next step: a real phone with the project's next version, then one squash into `main`.
