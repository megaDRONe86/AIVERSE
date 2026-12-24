// The Lua `haptics` table's host (engine/view/game/ScriptHaptics.h) over the device system (engine/platform/Haptics.h).
#pragma once
#include "engine/platform/Haptics.h"
#include "engine/view/game/ScriptHaptics.h"

namespace aiverse {

class ClientScriptHaptics final : public game::ScriptHaptics {
public:
    bool play(const std::string& effect, float scale) override {
        auto& h = platform::haptics::system();
        if (!enabled() || !h.config().effects.count(effect) || !available()) return false;
        h.play(effect, scale);
        return true;
    }
    bool available() const override { return !platform::haptics::system().devices().empty(); }
    bool enabled() const override {
        const auto& s = platform::haptics::system().settings();
        return s.enabled && s.strength > 0;
    }
};

} // namespace aiverse
