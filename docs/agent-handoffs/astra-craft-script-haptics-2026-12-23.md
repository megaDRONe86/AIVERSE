# Astra Craft: vibration from a game's scripts, and a switch for it (2026-12-23)

Branch `claude/project-thread-s1axun` of the fork, on top of 11ea29a14.

## Problem

`platform::haptics` played effects only for sim events by name and from native code, and the game client's only preference was a file
the player cannot reach. A game written in Lua could not vibrate for what only its scripts know, nor show a switch.

## Change

- `engine/view/game/ScriptHaptics.{h,cpp}` (new): the Lua table `haptics` (`play`, `available`, `enabled`) in view scripts and the UI's Lua,
  over a host interface as `sound` has; the client's host is `apps/client/ClientScriptHaptics.h`.
- Game client: data model variable `hapticsOn` (beside `musicOn`, `sfxOn`), saved in `haptics.cfg`; switched on it plays the effect `enabled`
  if the game defines one, switched off it stops the phone at once.
- `AIVERSE_HAPTICS_LOG=1` prints every `haptics.play`, also without a device.
- `docs/haptics.md`, `docs/scripting.md`, the skill `aiverse-haptics`. The MCP operations and the Studio panel edit the same effects, unchanged.

Presentation only, no simulation change. GPU-TWIN: exempt: no computation.

## Evidence

Linux x86_64, gcc 13, Release.

- `aiverse_tests`: 281,046 checks, 0 failed (new: `view_script_haptics`). `aiverse_haptics_tests`: OK.
- The client with the game: the switch goes off and is still off after a restart (`haptics.cfg`); the effects of a whole match are called at
  their moments (`AIVERSE_HAPTICS_LOG=1`).
- NOT run: any real device (the machine has no motor), the Android and web builds of this commit, `run-tests.sh`, the Mac gate.

## Next step

Feel the effects on a phone (`dumpsys vibrator_manager` lists them) and tune the shapes in the game's `game.json`.
