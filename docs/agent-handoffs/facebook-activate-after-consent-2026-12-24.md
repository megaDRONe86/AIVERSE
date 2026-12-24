# Facebook plugin: the launch counts after a late consent (Android)

- Scope: `plugins/facebook/android/java/com/aiverse/plugins/FacebookPlugin.java`, one paragraph in `docs/plugins.md`.
- Before: `activateApp` was called only in `init` and only with `autoLogAppEvents: true`. A game that sets it to `false` and
  asks the player first never reported its first launch, so Facebook could not attribute the install.
- Now: the first `consent` with `analytics: true` after `init` calls `activateApp` too, once a process.
- iOS is unchanged: there the SDK follows `isAutoLogAppEventsEnabled` by itself (not verified here, no Mac).
- No new capability, so no feature manifest. Simulation is not touched.
- Evidence: compiled into an Android build of a game (see the game's repository); the quick gate was not run, nothing native changed.
- Next: the integrator merges it with the branch it is on.
