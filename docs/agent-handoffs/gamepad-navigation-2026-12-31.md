# A gamepad goes through the pages of a game, iOS apps declare it

Branch `claude/project-thread-vxjuuo`, on top of the fork's `main` 54f688a18.

- `game.json` `"gamepad": {"cursor": false, "navigate": true}`: stick or d-pad moves a choice between the buttons of the front page, `press`
  clicks it, the new action `back` clicks `pad-back` or tells the view scripts. `UiPad` chooses only what a tap would reach (hit test), so an
  open window keeps the choice, a list scrolls to it. Without `navigate` nothing changes. Details: [gamepad](../gamepad.md).
- `platform/ios/Info.plist.in` declares `GCSupportsControllerUserInteraction` and `GCSupportedGameControllers` (ExtendedGamepad), which the
  template lacked. `GamepadApple.mm` skips controllers without an extended profile before it gives out slots.

## Verification
Linux x86-64: `aiverse_tests` 282878 checks, 0 failed; `aiverse_ui_viewport_tests` 0 failures (a new page of buttons, list and window);
`Info.plist.in` parses. A game's web build in Chromium with an imitated standard gamepad: menus, windows, scrolled list, pause, choice of a card,
an action in the match.

NOT RUN: compiling `GamepadApple.mm`, an iOS build, an iPhone app on a Mac, a real gamepad, the Mac quick gate, a Studio field for `navigate`.
Next: a build for iOS, then a real pad on a Mac and on a phone.
