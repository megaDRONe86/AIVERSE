# Gamepads

`engine/platform/Gamepad.h`: up to four pads in the Xbox layout (`PadButton`, `PadAxis`, edges, radial dead
zone). Backends: Linux joystick API, Windows XInput (loaded at run time), web Gamepad API, macOS / iOS
GameController, Android gamepad input events. The game client turns a pad into a mouse-like cursor, so every
game (menus, UI documents, selection, orders) works with it:

```jsonc
"gamepad": { "deadZone": 0.2, "cursorSpeed": 900, "panSpeed": 1, "zoomSpeed": 1,
             "snap": { "targets": "structures", "radius": 70, "flick": true },   // "units", "all", "none"
             "buttons": { "a": "click", "b": "rightClick", "x": "key:Q", "start": "key:Escape", "up": "pan" } }
```

Left stick moves the cursor (quadratic response); with snapping on a full flick jumps to the
nearest building in that direction and a resting cursor settles on a building under it; A press / hold /
release is a mouse click / drag (drag from building to building = a send in garrison games), B right-click, right stick and
d-pad pan the camera, triggers zoom; any binding: `click`, `rightClick`, `middleClick`, `key:<platform::Key>`,
`pan`, or a game action. A real mouse hides the pad cursor.

Chords and game actions (`"chords": {"rb+a": "send:50", "a+a": "upgrade"}`: modifier + button, or a double press
within 0.3 s; `lt` / `rt` name the triggers as buttons): `send:N` (N % of the garrison of the structure under the
cursor when the modifier went down, else of the selected ones, to the structure under the cursor; also sets the
HUD percent), `ability:N` (N-th usable player ability, as its card), `upgrade`, `convert:<tag>`, `cancel`,
`event:<name>` (to view scripts as `ui.on("pad", {action})`). A chord swallows its button's own binding; a
send modifier draws the origin -> cursor arrow. A node-capture game's layout as data:

```jsonc
"gamepad": { "buttons": { "right": "ability:1", "down": "ability:2", "left": "ability:3", "up": "ability:4" },
             "chords": { "rb+b": "send:25", "rb+a": "send:50", "rb+x": "send:75", "rb+y": "send:100",
                         "lb+a": "upgrade", "lb+x": "convert:house", "a+a": "upgrade", "lt+y": "event:emotion4" } }
```

`press` clicks the main button of the front UI document on any screen: the first visible element with the attribute
`pad-default`. `"cursor": false` removes the cursor for games whose screens need nothing more. 

`"navigate": true` (with `"cursor": false`) lets the pad go through whole pages. The left stick and the d-pad move a choice from
button to button, a held direction repeats, `press` clicks the chosen button and `back` clicks the element marked `pad-back` (when
there is none, view scripts hear `ui.on("pad", {action = "back"})`). The choice starts at `pad-default`. It covers every visible
`<button>` and every element with the attribute `pad-item` that a tap would reach now, so an open window keeps it to itself. A list
without buttons scrolls. The ring round the choice is the class `.pad-ring`, for the game's skin to restyle; a touch or the mouse hides
it. A press on `pad-default` and `pad-back` also reaches only what is not covered.

While the player steers a
hero (`directControl`) there is no cursor either: the left stick and the d-pad fly the hero (InputFlow action
`DirectControlPadMove`, context `Units.DirectControl`), a button's `"gamepad": <PadButton index>` triggers its ability.
A press taken by a screen button does not reach the bindings of the match until the pad is let go. `event:<name>` actions
also work while the match is paused, so a game can use a button to go on.

UI Lua: `game.gamepad()` (true while a pad was the last device used), `game.sendPercent(p?)`, `game.useAbility(i)`. Tests: `aiverse_tests gamepad_` (tests/tests_clientkit.inc).

One pad steers the client: the one touched last (`platform::activeGamepad`). Silent devices that a system lists as pads do not
block it. On the web a PlayStation pad without the standard mapping is read by its raw layout.

iOS apps declare the extended gamepad in `Info.plist` (`GCSupportsControllerUserInteraction`, `GCSupportedGameControllers`), also for
an iPhone app that runs on a Mac.
