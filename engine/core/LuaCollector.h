// How the garbage collector works in the engine's long-lived Lua states: match and view scripts, the UI of the client.
#pragma once

extern "C" {
#include <lua.h>
}

namespace aiverse {

// With Lua's own numbers one step, taken for every 8 KB of new memory, does up to 50,000 units of work: it marks a heap of a few megabytes
// at once, 3 to 9 ms in a single frame, several times a second in a game whose view reads a fresh copy of the match's state at every tick.
// These do the same work in pieces of some microseconds over all the frames of a cycle: a step for every KB of new memory, 64 units each.
// The price is memory: such a view reached 12 MB before the garbage was swept, not 8.
// Nothing a simulation script does can notice it: `__gc`, `__mode` and `collectgarbage` are refused there.
inline void spreadLuaCollector(lua_State* L) { lua_gc(L, LUA_GCINC, 200, 1, 10); }   // pause, step multiplier, log2 of the step's bytes

} // namespace aiverse
