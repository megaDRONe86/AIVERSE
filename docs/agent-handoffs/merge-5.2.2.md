# Fork branch moved to 5.2.2

Branch `claude/project-thread-vxjuuo`: our additions (see [merge-5.2.1](merge-5.2.1.md)) on top of the release tag `v5.2.2`.

## How
- The tags are not on one line, so the tree was made with `git merge-tree --merge-base=v5.2.1`: three conflicts.
- `ClientSplash.cpp`: loading stays in slices; the Android startup trace marks a step when all its slices are done.
- `GameClient.cpp`: the shader defines moved to `HostShaderDefines.h` upstream; our rule (hardware sun shadow filter on weak GPUs only) went there,
  so it now holds for the actor and voxel hosts too.
- `EnhancedInputAdapter.h`: on-screen buttons and axes join `readGamepad` for pad 0.

## New with it for games on a phone
- iOS: the drawable is taken at the first screen pass (upstream measured 60 instead of 30 fps on an iPhone 15 Pro).
- Android: recovery and a trace of the start.
