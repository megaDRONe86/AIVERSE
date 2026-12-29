# Astra Craft: a long session gives back the pictures it no longer needs (2026-12-29)

A match on this engine keeps every sprite sheet it has loaded, and the interface keeps every picture of every page it has shown: nothing was
ever released but at shutdown. In the game that asked for it that made 654 MB of textures after nineteen battles of three races against 244 MB when
the same battle is played again and again, too much for phones with 3 GB. Branch `claude/project-thread-cojrti`, on `ab87acc41`.

- **`TextureCache::setPeriod`, `forget(since, held)`, `holds`** (`engine/render/TextureCache.{h,cpp}`): the store marks a picture with the owner's
  period whenever somebody asks for it (`resolve`, `resolveSprite`, `preload`); `forget` releases what nobody has asked for since a period. Generated
  pictures, atlas pages and what was loaded with `kAlways` stay. A picture that has gone is read again by the next request.
- **The 2D view, the overlays and the ground canvases count the matches** (`GameView::forgetSprites`, which the client already calls when it starts one):
  in the first frame of a match everything goes that the whole match before did not draw. A match and the one before it stay, so a rematch and a
  short way back cost nothing. A sprite type whose sheet has gone keeps its look (frames, muzzles, facings: `hasSprite` answers as before)
  and has the sheet read again when an object of it is drawn (`Rts2DView::use`).
- **`view.preload{..., keep = {image, ...}}`** (`Rts2DView::preload(images, keep)`, `TextureCache::touch`): a script that knows all sheets its match needs names them,
  and what earlier matches have left goes before anything is read: the session then holds the sheets of one match, not of two. `preload` now loads a
  sheet with the filter its type declares; before, one without `"filter": "linear"` was loaded a second time when it was drawn.
- **`"ui": {"pictureMemory": MB}`** of game.json (`UiLayer::setPictureMemory`, `UiRenderer::trimPictures`): over the limit the pictures go that have not been
  drawn for the longest time, never one of the last 600 frames. RmlUi reads one again when it is drawn. Without the key nothing changes.

Files: the ones named, `engine/view/game/{Game2DView.h,GameSprites.cpp,GameOverlays.h,GameOverlaysDraw.cpp,GameGroundCanvas.{h,cpp},GameView.{h,cpp}}`,
`engine/ui/{UiInternal.h,UiRender.cpp,UiLayer.{h,cpp}}`, `apps/client/ClientUi.cpp`; docs: `game-format.md`, `ru/game-format.md`, `scripting.md`.

Evidence (Linux, Release, OpenGL ES on a software rasteriser):

- `aiverse_tests`: 281,117 checks, 0 failed (new: `texture_cache_gives_back_what_no_period_asked_for`, `sprite_sheets_of_a_match_before_the_last_are_given_back`);
  `aiverse_ui_viewport_tests`: 0 failures (new: the pictures of three pages under a limit).
- The game, walked through its menu with real clicks (`night/journey.sh` of the game), the textures counted before the driver: battles 0 to 11 of the campaign
  with defeats, draws and the league, nineteen battles, 110 pages: 654 MB and growing before, at most 437 MB with the periods alone and 404 MB with `keep`.
  Battles 22 to 32 with the largest decks and the league: 741 MB before, at most 521 and 461 MB. `pictureMemory` 128. Every page looked at: no picture is missing.
- What comes back has to be read again: in the first walk 293 of 1093 reads, 533 ms over all nineteen battles; in the second 360 of 1023, 671 ms (212 ms
  before, the grounds of the maps), nearly all of it in the first frame of a battle. After its first seconds no sheet of a unit was read, only small pictures, 7 ms at most.

GPU-TWIN: exempt, control logic over a few hundred names once a match (the interface: every thirtieth frame, only over its limit). SIMD: exempt for the same reason.
Not run: the Mac quick gate, `./run-tests.sh` as a whole, Metal, a phone.
Next step: the game's own gate on this commit, then one squash into `main`.
