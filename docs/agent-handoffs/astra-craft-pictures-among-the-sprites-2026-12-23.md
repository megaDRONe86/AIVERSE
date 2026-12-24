# Astra Craft: pictures of a script among the sprites, a hidden pointer, the splash's bar off the middle (2026-12-23)

Branch `claude/project-thread-cojrti` of the fork, on top of 11ea29a14.

## Problem

The owner of the game, on the web build: "a burning building burns over the soldiers", "the mouse and what I drag under it are a little out of
step", "the ring of the loading screen beside the bar, with the word LOADING", "when the enemy's base blows up, the soldiers should rejoice, jump and wave
their arms".

- A script could draw under all 2D sprites (`layer` below 0) or over all of them, and particles lie over all of them, too. Nothing it drew could stand
  behind one soldier and in front of the building he fights at.
- The system's pointer is a frame or two ahead of every picture, so whatever hangs at it seems to lag.
- The bar of the splash stood in the middle of the screen, whatever else was there.
- The clip a 2D sprite shows was the simulation's alone: a view script could neither have a soldier cheer nor raise him from the ground without moving
  his place among the others (`offset` draws him behind his neighbours).

## Change

- `view.draw_ground(verts, {image =, at = {x, z}})`: the batch takes its turn among the 2D sprites as a sprite standing at that point would
  (`Rts2DView::addStanding`: layer 2 and the painter's key of that point, after the objects of the frame). Batches with another `at` do not merge. A game
  without sprites gets them with the ordinary marks. The client clears them, and those under the sprites, when a match begins or ends.
- `view.set_cursor(name | nil)`: the pointer while a match is played, `"none"` hides it (`ProjectCursors`: a 1 x 1 transparent picture; the web host
  writes `cursor: none`, for a browser may refuse so small a picture). `nil` and a new match give the choice back to the client.
- game.json `"splash": {"progress": {"x": 0.5}}`: the middle of the bar, fraction of the width.
- `view.entity_fx(h, {action = "work" | false})`: the clip a 2D sprite shows, whatever its entity does and however it shoots (`Rts2DView::shownAction`; the
  shots of a clip with `"sync": "shot"` do not break in). It changes at once, `time` does not apply.
- `view.entity_fx(h, {lift = cells})` now raises a 2D sprite, too, up its own picture: its place in the painter's order and its layer stay those of its
  look, so a soldier that jumps is still drawn over the one behind him and under a flyer.
- rules.json `sprite.actions.<clip>` in the object form takes `"facings": 1`: the clip looks the same from every side, its frames go down the rows of a
  column and then on to the next one, so eight frames of a sheet with four facings cost two columns and not eight.
- `docs/scripting.md`, `docs/game-format.md` and their Russian twins.

Everything is presentation and changes nothing for a game that does not use it. GPU-TWIN: exempt: no bulk computation. SIMD: not applicable. No feature
manifest, as for the fork's earlier hooks.

## Evidence

- Linux, release build of `aiverse_client`, `aiverse_headless`, `aiverse_tests`; the whole of `aiverse_tests`: 281067 checks, 0 failed, on this very tree.
  New cases in `tests/tests_script_commands.cpp` and `tests/tests_view.cpp`: `entity_fx{action}` (set, read back, `false`, wrong values, clips a sprite does
  not have), the cells of a one-sided clip, the batches of `draw_ground{at}`, `view.set_cursor`, `splash.progress.x`. The `lift` of a sprite has no case
  of its own: it was looked at on the screen only.
- In the game, looked at in frames of the client without a window: fires of buildings of all three races behind the soldiers in front of them, a card
  dragged by the mouse, the cheer of all three races (leaps of two cells among their neighbours), an aircraft that crouches and shoots up.
- Not run: `./run-tests.sh`, a Mac, Metal, a real graphics card, a real phone. The web build is made and looked at from the game's side.

## Next

Nothing is open here. The game's side: `deck_fire.lua`, `deck_joy.lua` and `deck_launch.lua` in `game/scripts/view/` of Astra Craft.
