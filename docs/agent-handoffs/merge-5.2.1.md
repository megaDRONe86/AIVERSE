# Fork branch moved to 5.2.1

Branch `claude/project-thread-vxjuuo`: our additions (silhouettes of hidden units, even flight of a directly controlled hero, taps of the
stick, light of the mobile tiers, Android loading) on top of the release tag `v5.2.1`.

## How
- Two merge bases gave false conflicts, so the tree was made with `git merge-tree --merge-base=v5.0.0`; 25 real conflicts were resolved by hand.
- Renderer3D is split into modules upstream. The silhouettes and `pictureSoFar` moved into `Renderer3DMainOpaque`, `Renderer3DModelBatches`,
  `Renderer3DPipelines`, `Renderer3DOverlays` and `ModelDraw.h`.
- `GfxGL.cpp`: upstream's frame error handling replaces ours; `depthTest` 3 (greater) for `depthFarther` stays.
- Android ABIs: upstream's default (arm64, armv7, x86_64) unless `packaging.targets.android.abis` lists them.

## New with it
- `warmShaders` on Metal: the HDR variants of the listed programs are started while the match loads. Before, only GL did it and Metal compiled a
  program at its first draw, in the middle of the game.
- `loading.shaderWait` works in native builds too; what is missed compiles in the background and its draw is skipped until it is ready.
- `joystick.doubleTap.taps: 1`: one short tap, also by a second finger while the first one steers (`docs/direct-control.md`).

## Checked
- Host build of `aiverse_headless` and `aiversebuild`; web build of a game with a native module: both complete.
- 24 matches by autopilot in a game with a directly controlled hero: the same results as before the merge.
- `direct_control_double_tap_on_stick` and `direct_control_single_tap`, compiled on their own.

## Not checked
- `GfxMetal.mm` was not compiled here (no Mac): the next iOS build is the first check.
- Vulkan and Android builds, the full test suite, frames on a real phone.

## Next
Build iOS, look at the first shot, parcel and upgrade on a phone.
