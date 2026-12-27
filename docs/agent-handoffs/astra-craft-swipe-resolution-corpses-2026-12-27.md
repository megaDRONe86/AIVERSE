# Astra Craft: a page that swipes, few changes of the resolution, the fallen can be thrown (2026-12-27)

Three small things a game on this engine asked for after its first testers. Branch `claude/project-thread-cojrti`, on `9ac841c68`.

- **`swipe="x" | "y" | "both"`** (`engine/ui/UiLayer.cpp`): an element that turns its page itself keeps a gesture along that axis. Before, a sideways
  swipe over a list that only scrolls up and down was taken by the list, the page never heard the finger lift and stood still half way. A finger that
  has left the window is released at its edge, and a touch the system takes away (`TouchCancel`) is no release any more.
- **`"quality": {"resolutionSlowMs", "resolutionChanges"}`** of game.json (`render::QualityGovernor::ResolutionPolicy`, `GameClientMatch.cpp`): how
  readily the resolution steps are taken, a limit of changes in a match, the level the next match begins at. Without the block nothing changes.
  The menu is drawn at the full resolution again, whatever the last match had to give up (`GameClient.cpp`).
- **What has fallen follows `view.entity_fx`** (`Rts2DView::Corpse` in `engine/view/game/Game2DView.h`): a body lies where its sprite was drawn last, and
  an `offset` or `lift` given to it afterwards moves it on, so a script can throw back whom a blow has killed. What it had before it fell stays in its
  place, and it stays where it is when the values are dropped after ten seconds.

Files: the ones named, `engine/render/QualityGovernor.{h,cpp}`, `engine/view/game/GameSprites.cpp`, `GameView.cpp`; docs: `scripting.md`,
`ui-scripting.md`, `enhanced-input.md`, `game-format.md`.

Evidence (Linux, Release):

- `aiverse_tests`: 281086 checks, 0 failed (new: `lighting_quality_governor` with a limit of changes, the block "what has fallen" in
  `sprite_muzzles_heads_and_turning_guns`); `aiverse_ui_viewport_tests`: passed (new: the swipe, a finger past the edge, a touch taken away).
- The game: a film of a blow that kills five soldiers, before and after: they fly back and lie there.

GPU-TWIN: exempt, all three are control logic of a few operations per gesture, frame window or body. SIMD: exempt for the same reason.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal, a phone.
Next step: the game's own gate on this commit, then one squash into `main`.
