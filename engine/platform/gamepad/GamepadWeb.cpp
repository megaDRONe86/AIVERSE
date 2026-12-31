// Web: the Gamepad API (navigator.getGamepads()); pads with mapping "standard" use the W3C layout
// (buttons 0..16, axes 0..3), which is the Xbox layout of PadButton / PadAxis.
#include "engine/platform/Gamepad.h"

#include <emscripten.h>

namespace aiverse::platform::detail {
namespace {
// out: 4 pads x (connected, 17 buttons, 4 axes) floats
EM_JS(int, aiverse_web_gamepads, (float* out), {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    var n = 0;
    for (var i = 0; i < 4; i++) {
        var p = pads[i], base = (out >> 2) + i * 22;
        HEAPF32[base] = p && p.connected ? 1 : 0;
        if (!p || !p.connected) continue;
        n++;
        // A browser without a layout for a PlayStation pad (mapping "") gives it raw: square, cross, circle, triangle,
        // the right stick on axes 2 and 5, the d-pad as a hat on axis 9.
        var raw = p.mapping !== 'standard' && /054c|dualsense|dualshock|wireless controller/i.test(p.id);
        var order = raw ? [1, 2, 0, 3] : [0, 1, 2, 3];
        for (var b = 0; b < 17; b++) {
            var button = p.buttons[b < 4 ? order[b] : b];
            HEAPF32[base + 1 + b] = button && !(raw && b > 11 && b < 16) ? button.value || (button.pressed ? 1 : 0) : 0;
        }
        for (var a = 0; a < 4; a++) HEAPF32[base + 18 + a] = p.axes[raw && a === 3 ? 5 : a] || 0;
        if (raw && p.axes.length > 9 && Math.abs(p.axes[9]) <= 1.01) {
            var hat = Math.round((p.axes[9] + 1) * 3.5);   // 0 up, clockwise by eighths
            HEAPF32[base + 13] = hat === 7 || hat <= 1 ? 1 : 0;
            HEAPF32[base + 14] = hat >= 3 && hat <= 5 ? 1 : 0;
            HEAPF32[base + 15] = hat >= 5 && hat <= 7 ? 1 : 0;
            HEAPF32[base + 16] = hat >= 1 && hat <= 3 ? 1 : 0;
        }
    }
    return n;
});
} // namespace

void pollGamepadBackend(GamepadState (&pads)[kMaxGamepads]) {
    float raw[kMaxGamepads * 22] = {};
    aiverse_web_gamepads(raw);
    static const PadButton kMap[17] = {PadButton::A, PadButton::B, PadButton::X, PadButton::Y, PadButton::LB, PadButton::RB,
                                       PadButton::Count, PadButton::Count,   // 6, 7: triggers (axes below)
                                       PadButton::Back, PadButton::Start, PadButton::LStick, PadButton::RStick,
                                       PadButton::Up, PadButton::Down, PadButton::Left, PadButton::Right, PadButton::Guide};
    for (int i = 0; i < kMaxGamepads; i++) {
        const float* r = raw + i * 22;
        GamepadState& p = pads[i];
        p.connected = r[0] > 0.5f;
        if (!p.connected) continue;
        if (p.name.empty()) p.name = "Gamepad";
        for (int b = 0; b < 17; b++) if (kMap[b] != PadButton::Count) p.buttons[int(kMap[b])] = r[1 + b] > 0.5f;
        p.axes[int(PadAxis::LT)] = r[1 + 6];
        p.axes[int(PadAxis::RT)] = r[1 + 7];
        p.axes[int(PadAxis::LX)] = r[18]; p.axes[int(PadAxis::LY)] = r[19];
        p.axes[int(PadAxis::RX)] = r[20]; p.axes[int(PadAxis::RY)] = r[21];
    }
}

} // namespace aiverse::platform::detail
