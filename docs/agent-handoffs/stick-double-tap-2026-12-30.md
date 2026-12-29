# Double tap on the stick itself, its charge around the stick (2026-12-30)

Asked for by a player: steer, let go, tap the stick twice for the ability; no separate button, the recharge is a ring around the stick.

- `joystick.rest: "stay"`: a floating stick that was let go stays where it was (default as before: back at `center`).
- `joystick.doubleTap.on: "stick"`: both taps must land on the resting stick or where the finger last left it (default as before: the whole area).
- `joystick.doubleTap.ring: true`: the charge of the ability is a ring around the stick in the colour of its button, a soft beat when ready.
- `buttons[].drawn: false`: no picture and no touches, the key, the pad and the gesture stay; `view.control_button` still gates gesture and ring.
- Files: engine/view/game/DirectControls.h, DirectControls.cpp, docs/direct-control.md, tests/tests_direct_control.inc.
- Simulation, saves and network data are untouched. SIMD / GPU twin: not applicable (one object a frame).

Checks: `direct_control_stick_double_tap`, `direct_control_double_tap_on_stick`, `direct_control_stick_flick` compiled and run on their own against the host libraries: pass. The whole suite was not run.

Next: the player's word on the gesture; the whole suite before main.
