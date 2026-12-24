# Handoff: every shot leaves the barrel it is fired from (Astra Craft, 2026-12-23)

Branch `claude/project-thread-cojrti`, on top of 9d13ac499. Asked for by the owner of the game after playing it: "the muzzle
flash is in the wrong place, above all when they shoot sideways, the bullet leaves from somewhere else and flies crooked", and the
same for turrets and main bases. The points were right for a unit in four directions with one barrel; everything else (eight
directions, two barrels, a gun on a roof, shots that a view script draws) had no way to say where its barrel is.

- Sprite fields (`docs/game-format.md`, "type `sprite`"): `muzzle` takes one entry for 1, 4, 8, 16 ... sides and several barrels an
  entry that fire in turn; `turn`, a picture that turns at its own speed and follows whom it shot at; `head`, a second picture on
  the first that turns by itself (the gun on a tower or a roof), with a `muzzle` of its own. Four pairs mean what they meant.
- The direction of a muzzle effect and of a tracer runs from the barrel to the body it hits as both are seen on the screen
  (`GameView::muzzleOf` with a target); before it was the flat facing of the unit, up to 22 degrees off for eight directions.
  A projectile whose target stands nearer than the end of the barrel is there at once and no longer flies backwards.
- View scripts (`docs/scripting.md`): `view.muzzle(e [, target [, barrel]])`, `view.body(e [, attacker])`, a direction for
  `view.effect`, `view.entity_fx` with `offset` (a recoil: all that is drawn of the entity moves).
- Paths: `engine/view/game/{Game2DView.h, GameSprites.cpp, GameView.h, GameView.cpp, GameViewDraw.cpp, GameAnimate.cpp, GameFx.cpp,
  EntityFx.h, GameViewScript.h, GameViewScript.cpp}`, `engine/fx/GameFx.h`, `apps/client/{ClientFx.h, ClientFx.cpp,
  GameClient.cpp}`, `tools/aiversebuild/main.cpp` (the sheet of a `head` is packed like the sprite's own),
  `tests/tests_script_commands.cpp`.

All of it is presentation: no simulation state, no checksum, no save field. `GPU-TWIN` and `SIMD` do not apply (a few points a shot).

Evidence (Linux, Release, no graphics card, software rasteriser):

- `aiverse_tests`: 905 tests, 281015 checks, 0 failed. New: `sprite_muzzles_heads_and_turning_guns` (sides, barrels in turn, the next one, a
  head, the turn, a shot that ends it, following the target), `view_shot_points_and_effect_direction`, `offset` in
  `view_entity_fx_script_api`.
- The game: every soldier, gun and main base of its three races filmed shooting in eight directions before and after; the flash
  sits at the barrel and the shot goes on from there.

Not run: `./run-tests.sh` as a whole, the Mac quick gate, Metal, a real graphics card, the editor's play-test (it does not set
`ViewScripts::setShotReaders`, there `view.muzzle` and `view.body` answer `nil`; offsets are applied by the client only). No feature
manifest was written, as for the fork's earlier hooks.

Next step: the readers and `applyEntityOffsets` for the editor's play-test; a test that a `"sync": "shot"` clip shows column `hit` in
the frame of the shot.
