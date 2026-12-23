// A few lines of numbers over the running client, for test builds on real devices: frame rate, how long the start and
// the last map took, shader builds, memory, heat. game.json "readout": true; a release build leaves the key out.
// Drawn over every screen (menu, map, pause), takes no input. docs/device-telemetry.md, "On-screen readout".
// GPU-TWIN: exempt — text of a diagnostic overlay, no bulk computation.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include "engine/gfx/Gfx.h"
#include "engine/platform/DeviceVitals.h"
#include "engine/platform/Platform.h"
#include "imgui.h"

namespace aiverse::client {

class ClientReadout {
public:
    using Clock = std::chrono::steady_clock;

    void enable(bool on) { on_ = on; }
    bool enabled() const { return on_; }

    // One step of the start (ClientSplash.cpp). Kept also while the readout is off: game.json is read later.
    void step(const char* name, double ms) {
        if (ms < kShownStepMs) return;
        char text[48];
        std::snprintf(text, sizeof text, "%s%s %.1f", shown_++ % 2 ? "  " : "\n  ", name, ms / 1000);   // two to a line: phones are narrow
        steps_ += text;
    }
    // The first frame the player can use; `ms` is the client's own time, used where the process start is unknown.
    void started(double ms) {
        const double age = platform::processAgeMs();
        startMs_ = age > 0 ? age : ms;
    }
    void mapLoaded(double ms) { mapMs_ = ms; }

    // Once per presented frame, before the ImGui layer is rendered.
    void draw(gfx::Device& dev) {
        if (!on_) return;
        const auto now = Clock::now();
        if (last_ != Clock::time_point{}) {
            worst_ = std::max(worst_, seconds(now - last_));
            ++frames_;
        } else from_ = now;
        last_ = now;
        if (const double span = seconds(now - from_); text_.empty() || span >= 1) {
            compose(dev, span);
            from_ = now; frames_ = 0; worst_ = 0;
        }
        ImDrawList* list = ImGui::GetForegroundDrawList();
        const ImVec2 at{6, ImGui::GetIO().DisplaySize.y * kTop};
        float size = ImGui::GetFontSize() * kTextScale;
        ImVec2 box = ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0, text_.c_str());
        if (const float widest = ImGui::GetIO().DisplaySize.x * kMaxWidth; box.x > widest) {
            size *= widest / box.x;
            box = ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0, text_.c_str());
        }
        list->AddRectFilled({at.x - 4, at.y - 3}, {at.x + box.x + 4, at.y + box.y + 3}, IM_COL32(0, 0, 0, 150), 4);
        list->AddText(ImGui::GetFont(), size, at, IM_COL32(255, 255, 255, 255), text_.c_str());
    }

private:
    static constexpr double kShownStepMs = 50;   // shorter steps only make the line long
    static constexpr float kTop = 0.13f;         // under a phone's camera hole and a game's top panel
    static constexpr float kTextScale = 0.8f;
    static constexpr float kMaxWidth = 0.6f;     // of the screen

    static double seconds(Clock::duration d) { return std::chrono::duration<double>(d).count(); }

    void compose(gfx::Device& dev, double span) {
        static const char* const kHeat[] = {"?", "ok", "warm", "hot", "critical"};
        const platform::MemoryVitals memory = platform::memoryVitals();
        const auto builds = dev.pipelineBuildStats();
        char line[160];
        text_.clear();
        std::snprintf(line, sizeof line, "%.0f FPS  low %.0f  %dx%d\n", span > 0 ? frames_ / span : 0, worst_ > 0 ? 1 / worst_ : 0,
                      platform::framebufferWidth(), platform::framebufferHeight());
        text_ += line;
        std::snprintf(line, sizeof line, "start %.1f s", startMs_ / 1000);
        text_ += line + steps_ + "\n";
        std::snprintf(line, sizeof line, "map %.1f s  shaders %llu: %.1f s\n", mapMs_ / 1000, static_cast<unsigned long long>(builds.shaders), builds.shaderMs / 1000);
        text_ += line;
        std::snprintf(line, sizeof line, "memory %.0f MB, free %.0f\nheat %s", memory.rssMiB, memory.availMiB,
                      kHeat[size_t(platform::thermalState())]);
        text_ += line;
    }

    bool on_ = false;
    std::string steps_, text_;
    double startMs_ = 0, mapMs_ = 0, worst_ = 0;
    int frames_ = 0, shown_ = 0;
    Clock::time_point last_{}, from_{};
};

} // namespace aiverse::client
