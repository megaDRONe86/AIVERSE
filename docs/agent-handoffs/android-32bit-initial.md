# android-32bit: handoff

Owner: platforms. Target 5.2.1, branch `claude/project-thread-q2bfw1` from `origin/5.2.1`.

Why: an APK with `arm64-v8a` only is refused by phones that run a 32-bit Android on a 64-bit processor (Samsung Galaxy A13):
`INSTALL_FAILED_NO_MATCHING_ABIS`.

What changed:
- `aiversebuild`: a Release APK without `packaging.targets.android.abis` carries `arm64-v8a` and `armeabi-v7a`. Debug keeps
  `arm64-v8a` and `x86_64`. A project's own list still wins. Studio's emulator switch writes all three ABIs.
- Vulkan: 32-bit image handles are integers, so `nativeVulkanImage` (used by DLSS only) is not compiled there.
- The Android compile fixes of main's 6efe19ca6b (`Renderer3D.h`, `Renderer3DRayTracing.cpp`,
  `TerraWeaveGrownTreeModel.h`): without them 5.2.0 did not compile with NDK 27 for any ABI.

Compatibility: the APK grows by the second native library. `["arm64-v8a"]` restores the old size. An AAB is split by Google Play.
32-bit NEON is not used by `engine/core/simd`: those phones run the scalar reference, with the same results.

## In this fork (base 5.0.0, 2026-12-28)

Upstream commit ab0ee56a38 without its Android compile fixes: `drawCustomOpaqueAo` is out of line here already, and `TerraWeaveGrownTreeModel.h` does not
exist on this base. The entries of `docs/devlog/systems.json` and `docs/agents/feature-policy.json` stay upstream's.

Checked: `aiverse_headless` built with NDK 28.2 for armeabi-v7a and run under qemu-arm plays three whole matches of the game (all three race pairs, 190 to
255 s) with the same checksum in every second as the x86-64 build. No phone was at hand.
