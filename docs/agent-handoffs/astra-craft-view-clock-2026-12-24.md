# Nothing trembles while the gameplay is held (branch `claude/project-thread-cojrti`), 2026-12-24

Found by an external data project (a portrait RTS in its own repository). Its lessons hold the battle with `gameplay_scale` 0 until the player has done what
is asked. Units, buildings and trees went on trembling meanwhile, and a little in a pause too. Two causes, both in `GameClient::frame`:

- the frame glides every entity from `Transform::prevPos` to `pos`. Ticks go on while the gameplay is held (commands still have to reach it), but the systems that
  move the two along do not run, so everybody was drawn over the last step again, twenty times a second;
- the clock handed to `GameView::draw`, the wind and the particles was the wall clock.

| Addition | Where |
|---|---|
| `GameCore::gameplayRan()`: the last tick ran the gameplay systems; `GameCore::gameplayRate(sim)`: how fast it goes now, 0 to 1 (`gameplay_scale`, or 0 while an open level-up offer holds it) | `engine/game/GameCore.h`, `.cpp` |
| `viewTime_`: the clock of what is drawn in the world. 0 a second in a pause, else the rate above. Used by `view_->draw`, `natureUpdate`, the particles and the visual frame's identity | `apps/client/GameClient.cpp`, `.h` |
| a frame after a tick that moved nobody is drawn at the end of the step; a paused or finished match stays where the last frame was drawn (`viewAlpha_`) | the same |

`time_`, the wall clock, stays for markers, cursors and notices. View scripts keep the `dt` they had. Games that never touch `gameplay_scale` are drawn as before
but for a pause, in which particles and clips now stand. The simulation is not touched: no change of a tick, a hash or a save.

GPU-TWIN: exempt, presentation only. SIMD: exempt, no loop.
