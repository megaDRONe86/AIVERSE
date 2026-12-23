#include "ScriptHaptics.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

namespace aiverse::game {
namespace {
ScriptHaptics* host(lua_State* L) {
    auto* const* h = static_cast<ScriptHaptics* const*>(lua_touserdata(L, lua_upvalueindex(1)));
    return h ? *h : nullptr;
}
// haptics.play(effect [, scale = 1]) -> true when it was sent to a device. Unknown effects, no device and the
// player's switch give false. AIVERSE_HAPTICS_LOG=1 prints every call, so a machine without a motor can check a game.
int hPlay(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    const lua_Number scale = luaL_optnumber(L, 2, 1);
    luaL_argcheck(L, std::isfinite(scale) && scale >= 0, 2, "scale must be a finite number from 0 up");
    ScriptHaptics* h = host(L);
    const bool sent = h && scale > 0 && h->play(name, float(scale));
    static const bool log = [] { const char* e = std::getenv("AIVERSE_HAPTICS_LOG"); return e && *e && *e != '0'; }();
    if (log) {
        std::fprintf(stdout, "haptics| %s %.2f %s\n", name, double(scale), sent ? "sent" : "silent");
        std::fflush(stdout);
    }
    lua_pushboolean(L, sent);
    return 1;
}
int hAvailable(lua_State* L) {
    const ScriptHaptics* h = host(L);
    lua_pushboolean(L, h && h->available());
    return 1;
}
int hEnabled(lua_State* L) {
    const ScriptHaptics* h = host(L);
    lua_pushboolean(L, h && h->enabled());
    return 1;
}
} // namespace

void openScriptHaptics(lua_State* L, ScriptHaptics* const* h) {
    static const luaL_Reg fns[] = {{"play", hPlay}, {"available", hAvailable}, {"enabled", hEnabled}, {nullptr, nullptr}};
    lua_createtable(L, 0, 3);
    for (const luaL_Reg* f = fns; f->name; ++f) {
        lua_pushlightuserdata(L, const_cast<ScriptHaptics**>(h));
        lua_pushcclosure(L, f->func, 1);
        lua_setfield(L, -2, f->name);
    }
    lua_setglobal(L, "haptics");
}

} // namespace aiverse::game
