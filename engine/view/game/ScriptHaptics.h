// Lua `haptics` table for presentation scripts (view scripts and the client's UI Lua): vibration effects of game.json
// "haptics" and the built-in library, played by name. Presentation only: nothing here reaches the simulation.
// The host implements ScriptHaptics over its device system (apps/client/ClientScriptHaptics.h); without one (headless,
// tests) the table exists and nothing vibrates. docs/haptics.md § Lua, docs/scripting.md § Sound.
#pragma once
#include <string>

struct lua_State;

namespace aiverse::game {

class ScriptHaptics {
public:
    virtual ~ScriptHaptics() = default;
    virtual bool play(const std::string& effect, float scale) = 0;   // true when it was sent to a device
    virtual bool available() const = 0;                              // a phone or gamepad that can vibrate is there
    virtual bool enabled() const = 0;                                // the player's switch
};

// Registers the global `haptics` table. *host may change or be null later (read on every call).
void openScriptHaptics(lua_State* L, ScriptHaptics* const* host);

} // namespace aiverse::game
