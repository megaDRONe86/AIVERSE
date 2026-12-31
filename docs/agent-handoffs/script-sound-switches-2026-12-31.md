# View scripts switch sound and music

Branch `claude/project-thread-vxjuuo`, on top of 337e3f0bb.

- `sound.settings{musicOn = false, sfxOn = true}` switches the buses before it returns the table; what is not named stays. Without a host it is a
  no-op, as the rest of the table. `ScriptSound::switchOn`, `AudioScriptSound::switchOn` (sfx, ui, voice and ambient go together).
- `GameClient` notices the switch, updates the bound `musicOn` / `sfxOn` of the pages and saves the audio settings.
- Docs: [scripting](../scripting.md), Russian mirror too.

## Verification
Linux x86-64: `aiverse_tests` 282879 checks, 0 failed (`view_script_sound_table` turns the switches both ways).
