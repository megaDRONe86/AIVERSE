# Lua's collector works a little in every frame (branch `claude/project-thread-cojrti`), 2026-12-24

Found by an external data project on weak phones' behalf: about twice a second one frame of its match was 8 to 14 ms longer than the others. With timers in `lgc.c` it was
one step of Lua's collector: with the default numbers (pause 200, step multiplier 100, a step every 8 KB) a step does some 50,000 units of work and marks the whole heap of
the view's scripts at once (3 to 9 ms), again and again, because the view reads a fresh copy of the match's `state` at every tick.

| Change | Where |
|---|---|
| `spreadLuaCollector` (new): incremental, pause 200, multiplier 1, a step every KB | `engine/core/LuaCollector.h` |
| called for every state of match and view scripts and for every sandboxed UI state | `engine/game/Script.cpp` (`Vm::open`), `engine/ui/UiLua.cpp` (`luaSandbox`) |

Measured on the same 20 s of a battle with some 35 soldiers (Linux, no GPU), before and after: steps over 2 ms 81 and 0; frames whose view scripts take more than 9 ms 27 and 1;
the collector's work in all the same (454 and 489 ms); the heap of the view at its largest 8.4 and 12.2 MB, of the simulation 3.0 and 4.0 MB.

Tried and left: the generational mode (a full collection of 15 ms now and then), multipliers of 12 and 4 (all the work still falls into two or three frames).

A simulation script cannot notice when the collector runs (`__gc`, `__mode`, `collectgarbage` are refused), so matches stay the same to the tick.

GPU-TWIN and SIMD: exempt, no computation of the engine.
