// directly controlled hero controls on the client (DirectControls.h). Floats are fine here: only the quantized integers of
// compose() reach the simulation, inside an ordinary Command.
#include "engine/data/ProjectKeys.h"
#include "DirectControls.h"
#include <algorithm>
#include <cmath>
#include "../../game/GameData.h"
#include "../../platform/Platform.h"
#include "../../platform/KeyNames.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"   // the library header's one-line else (not ours to restyle)
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include "engine/gameplay/Input.h"

namespace aiverse::game {

namespace {
constexpr float kPi = 3.14159265358979f;

// Shared key names (engine/platform/KeyNames.h, the same table as InputFlow action assets); 0 = no key.
int parseKey(const std::string& s) { return int(platform::keyFromName(s)); }
void readPair(const Json& j, float* out) {
    if (j.isArray() && j.items().size() >= 2) { out[0] = float(j[0].toDouble(out[0])); out[1] = float(j[1].toDouble(out[1])); }
}
DirectControlStickConfig readStick(const Json& j, DirectControlStickConfig c) {
    if (!j.isObject()) { if (!j.isNull()) c.enabled = j.boolean(c.enabled); return c; }   // "aimStick": true
    c.enabled = j.getBool("enabled", c.enabled);
    c.floating = j.getStr("mode", c.floating ? "floating" : "fixed") != "fixed";
    c.follow = j.getBool("follow", c.follow);
    c.restInPlace = j.getStr("rest", c.restInPlace ? "stay" : "center") == "stay";
    c.radius = std::max(8.0f, float(j["radius"].toDouble(c.radius)));
    c.deadzone = std::clamp(float(j["deadzone"].toDouble(c.deadzone)), 0.0f, 0.9f);
    if (j["area"].isArray() && j["area"].items().size() == 4)
        for (int i = 0; i < 4; ++i) c.area[i] = std::clamp(float(j["area"][size_t(i)].toDouble(c.area[i])), 0.0f, 1.0f);
    readPair(j["center"], c.center);
    if (const Json& f = j["flick"]; f.isObject()) {
        c.flickAbility = f.getStr("ability", c.flickAbility);
        c.flickTravel = std::clamp(float(f["travel"].toDouble(c.flickTravel)), 0.1f, 3.0f);
        c.flickTime = std::clamp(float(f["time"].toDouble(c.flickTime)), 0.03f, 0.5f);
        c.flickCone = std::clamp(float(f["cone"].toDouble(c.flickCone)), 5.0f, 90.0f);
        const float pull = float(f["pull"].toDouble(c.flickPull));
        c.flickPull = pull > 0 ? std::clamp(pull, 1.1f, 4.0f) : 0;
    }
    if (const Json& d = j["doubleTap"]; d.isObject()) {
        c.doubleTapAbility = d.getStr("ability", c.doubleTapAbility);
        c.doubleTapPress = std::clamp(float(d["press"].toDouble(c.doubleTapPress)), 0.05f, 0.5f);
        c.doubleTapTime = std::clamp(float(d["time"].toDouble(c.doubleTapTime)), 0.05f, 0.8f);
        c.doubleTapOnStick = d.getStr("on", c.doubleTapOnStick ? "stick" : "area") == "stick";
        c.doubleTapTaps = std::clamp(int(d.getInt("taps", c.doubleTapTaps)), 1, 2);
        c.doubleTapRing = d.getBool("ring", c.doubleTapRing);
        c.doubleTapSlack = std::clamp(float(d["slack"].toDouble(c.doubleTapSlack)), 0.05f, 2.0f);
    }
    return c;
}
// Screen vector (x right, y down) -> world ground direction for a camera with this yaw (Camera: the camera
// looks along -(sin yaw, cos yaw); screen up is that direction on the ground).
void screenToWorld(float sx, float sy, float yaw, float& wx, float& wz) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    const float fwdX = -s, fwdZ = -c, rightX = c, rightZ = -s;
    wx = rightX * sx - fwdX * sy;
    wz = rightZ * sx - fwdZ * sy;
}
int32_t binaryAngle(float wx, float wz) {   // 0 = +z, a quarter turn = +x (DirectControl.h)
    float t = std::atan2(wx, wz) / (2 * kPi);
    if (t < 0) t += 1;
    return int32_t(std::lround(t * 65536.0f)) & 0xFFFF;
}
uint32_t rgba(int r, int g, int b, int a) { return uint32_t(r) << 24 | uint32_t(g) << 16 | uint32_t(b) << 8 | uint32_t(a); }
void disc(ViewDrawBatch& b, float cx, float cy, float r, uint32_t col, float from = 0, float to = 1) {
    const int n = 40;
    const int k0 = int(std::floor(from * n)), k1 = int(std::ceil(to * n));
    for (int k = k0; k < k1; ++k) {
        float a0 = std::max(from, float(k) / n) * 2 * kPi - kPi / 2, a1 = std::min(to, float(k + 1) / n) * 2 * kPi - kPi / 2;
        b.verts.push_back({cx, cy, 0, 0, col});
        b.verts.push_back({cx + std::cos(a0) * r, cy + std::sin(a0) * r, 0, 0, col});
        b.verts.push_back({cx + std::cos(a1) * r, cy + std::sin(a1) * r, 0, 0, col});
    }
}
void ring(ViewDrawBatch& b, float cx, float cy, float r, float w, uint32_t col, float to = 1) {   // clockwise from the top
    const int n = 48;
    for (int k = 0; k < int(std::ceil(to * n)); ++k) {
        float a0 = float(k) / n * 2 * kPi - kPi / 2, a1 = std::min(to, float(k + 1) / n) * 2 * kPi - kPi / 2;
        float ix0 = cx + std::cos(a0) * (r - w), iy0 = cy + std::sin(a0) * (r - w), ox0 = cx + std::cos(a0) * r, oy0 = cy + std::sin(a0) * r;
        float ix1 = cx + std::cos(a1) * (r - w), iy1 = cy + std::sin(a1) * (r - w), ox1 = cx + std::cos(a1) * r, oy1 = cy + std::sin(a1) * r;
        b.verts.push_back({ix0, iy0, 0, 0, col}); b.verts.push_back({ox0, oy0, 0, 0, col}); b.verts.push_back({ox1, oy1, 0, 0, col});
        b.verts.push_back({ix0, iy0, 0, 0, col}); b.verts.push_back({ox1, oy1, 0, 0, col}); b.verts.push_back({ix1, iy1, 0, 0, col});
    }
}
} // namespace

// ================================================================= config

DirectControlControlConfig parseDirectControls(const Json& g, const std::vector<std::string>& heroAbilities, const Json& mapCamera) {
    DirectControlControlConfig c;
    const Json& j = project_keys::control(g);
    if (!j.isObject()) return c;
    c.enabled = j.getBool("enabled", true);
    const std::string touch = j.getStr("touchControls", "auto");
    c.touch = touch == "always" ? DirectControlControlConfig::Touch::Always : touch == "never" ? DirectControlControlConfig::Touch::Never : DirectControlControlConfig::Touch::Auto;
    c.screenStick = j.getStr("stick", "world") == "screen";
    if (const Json& ma = j["moduleActions"]; ma.isArray())
        for (size_t i = 0; i < ma.size(); ++i) {
            const Json& a = ma[i];
            const int64_t command = a.getInt("command", 0);
            if (!a.isObject() || a.getStr("action").empty() || command < 32768 || command > 65535) continue;   // module command range
            c.moduleActions.push_back({a.getStr("action"), uint16_t(command), a.getInt("param", 0)});
        }
    const std::string ma = j.getStr("mouseAim", "hold");
    c.mouseAim = ma == "always" ? DirectControlControlConfig::MouseAim::Always : ma == "off" ? DirectControlControlConfig::MouseAim::Off : DirectControlControlConfig::MouseAim::Hold;
    c.move = readStick(j["joystick"], c.move);
    DirectControlStickConfig aimDef;
    aimDef.enabled = false;
    aimDef.area[0] = 0.5f; aimDef.area[2] = 1.0f;
    aimDef.center[0] = 0.86f;
    c.aim = readStick(j["aimStick"], aimDef);
    c.padDeadzone = std::clamp(float(j["gamepad"]["deadzone"].toDouble(c.padDeadzone)), 0.0f, 0.9f);
    const Json& aj = j["aimAssist"];
    if (aj.isObject()) {
        c.assist.touch = aj.getBool("touch", true);
        c.assist.pad = aj.getBool("pad", false);
        c.assist.mouse = aj.getBool("mouse", false);
        c.assist.cone = std::clamp(float(aj["cone"].toDouble(c.assist.cone)), 1.0f, 90.0f);
        c.assist.range = std::max(0.0f, float(aj["range"].toDouble(c.assist.range)));
        c.assist.stickiness = std::clamp(float(aj["stickiness"].toDouble(c.assist.stickiness)), 1.0f, 3.0f);
        c.assist.tapFire = aj.getBool("tapFire", c.assist.tapFire);
        c.assist.tapTime = std::clamp(float(aj["tapTime"].toDouble(c.assist.tapTime)), 0.05f, 1.0f);
        c.assist.tapFireTime = std::clamp(float(aj["tapFireTime"].toDouble(c.assist.tapFireTime)), 0.05f, 3.0f);
    } else if (!aj.isNull() && aj.boolean(false)) {
        c.assist.touch = c.assist.pad = true;
    }
    for (auto& bj : j["buttons"].items()) {
        DirectControlButtonConfig b;
        b.ability = bj.getStr("ability");
        for (size_t i = 0; i < heroAbilities.size(); ++i) if (heroAbilities[i] == b.ability) b.abilityIndex = int(i);
        if (const std::string ws = bj.getStr("weapon"); ws == "next") b.weaponStep = 1; else if (ws == "prev") b.weaponStep = -1;
        if (b.ability == "escape" && b.abilityIndex < 0) b.abilityIndex = direct_control::kEscapeAbility;
        const std::string mode = bj.getStr("mode", "tap");
        b.mode = mode == "aim" ? DirectControlButtonConfig::Mode::Aim : mode == "hold" ? DirectControlButtonConfig::Mode::Hold : DirectControlButtonConfig::Mode::Tap;
        b.dragRadius = std::max(16.0f, float(bj["dragRadius"].toDouble(b.dragRadius)));
        b.key = parseKey(bj.getStr("key"));
        b.padButton = int(bj.getInt("gamepad", -1));
        readPair(bj["anchor"], b.anchor);
        readPair(bj["offset"], b.offset);
        b.radius = std::max(12.0f, float(bj["radius"].toDouble(b.radius)));
        b.action = bj.getStr("action");
        b.id = bj.getStr("id", b.action);
        b.icon = bj.getStr("icon");
        b.shown = bj.getBool("shown", true);
        b.drawn = bj.getBool("drawn", true);
        if (const Json& cj = bj["color"]; cj.isArray() && cj.items().size() >= 3)
            for (int k = 0; k < 3; ++k) b.color[k] = std::clamp(float(cj[size_t(k)].toDouble(b.color[k])), 0.0f, 1.0f);
        if (!b.action.empty()) b.abilityIndex = -1;   // an action button is never an ability
        c.buttons.push_back(b);
    }
    render::readCameraFollow(j["camera"], c.camera);
    if (mapCamera.isObject()) render::readCameraFollow(mapCamera, c.camera);   // the map's own framing on top
    render::finishCameraFollow(c.camera);
    return c;
}

void DirectControls::configure(const Json& gameJson, const DirectControlRules& rules, const Rules& rts, const Json& mapCamera) {
    rules_ = rules;
    std::vector<std::string> abilities;
    if (rules.enabled && !rules.heroTypes.empty() && rules.heroTypes[0] < rts.types.size())
        for (auto& a : rts.types[rules.heroTypes[0]].abilities) abilities.push_back(a.id);
    cfg_ = parseDirectControls(gameJson, abilities, mapCamera);
    move_.configure(cfg_.move);
    aim_.configure(cfg_.aim);
    buttonPointers_.assign(cfg_.buttons.size(), -1);
    dragX_.assign(cfg_.buttons.size(), 0); dragY_ = downX_ = downY_ = dragX_;
    keyHeld_.assign(cfg_.buttons.size(), 0);
    shown_.assign(cfg_.buttons.size(), 1);
    moveDrawn_ = aimDrawn_ = true;
    for (size_t i = 0; i < cfg_.buttons.size(); ++i) shown_[i] = cfg_.buttons[i].shown ? 1 : 0;
    events_.clear();
    escape_ = {};
    haveSent_ = false;
    follow_.reset(); stickLook_ = true;
    tapPending_ = false; tapUntil_ = 0; lockId_ = tapId_ = 0;
    tapDownAt_ = tapUpAt_ = -1; tap2Id_ = -1; lifted_ = false;
}

// ================================================================= sticks

bool VirtualStick::begin(int64_t id, float x, float y, float W, float H) {
    if (!cfg_.enabled || active_ || W <= 0 || H <= 0) return false;
    if (cfg_.floating) {
        if (!inArea(x, y, W, H)) return false;
        ox_ = x; oy_ = y;
    } else {
        ox_ = cfg_.center[0] * W; oy_ = cfg_.center[1] * H;
        if (std::hypot(x - ox_, y - oy_) > cfg_.radius * 1.6f) return false;
    }
    active_ = rested_ = true;
    pointer_ = id;
    vx_ = x - ox_; vy_ = y - oy_;
    return true;
}

bool VirtualStick::move(int64_t id, float x, float y) {
    if (!active_ || id != pointer_) return false;
    vx_ = x - ox_; vy_ = y - oy_;
    const float len = std::hypot(vx_, vy_);
    const bool pulls = cfg_.flickPull > 0 && !cfg_.flickAbility.empty();
    if (pulls && len > cfg_.radius * cfg_.flickPull) pulled_ = true;
    if (cfg_.floating && cfg_.follow && len > cfg_.radius * (pulls ? cfg_.flickPull : 1.5f)) {   // a floating base follows a finger that runs away
        const float k = (len - cfg_.radius) / len;
        ox_ += vx_ * k; oy_ += vy_ * k;
        vx_ = x - ox_; vy_ = y - oy_;
    }
    return true;
}

bool VirtualStick::end(int64_t id) {
    if (!active_ || id != pointer_) return false;
    cancel();
    return true;
}

// A jab is a fast move along the direction the stick was already held in. "Held" means deflected with the finger not
// running outwards, so the first quick push that starts a movement cannot count, and neither can a reversal or a turn.
bool VirtualStick::flicked(float time) {
    constexpr float kHeldDeflection = 0.7f, kRestShare = 0.35f, kArmedFor = 0.35f;
    if (cfg_.flickAbility.empty() || !active_) return false;
    if (pulled_) { pulled_ = armed_ = false; trailCount_ = 0; return true; }
    const float fx = ox_ + vx_, fy = oy_ + vy_, len = std::hypot(vx_, vy_);
    if (trailCount_ >= 2 && trail_[trailCount_ - 1].t == time && trail_[trailCount_ - 2].t == time) --trailCount_;   // one frame's events
    if (trailCount_ == kTrail) { std::copy(trail_ + 1, trail_ + kTrail, trail_); --trailCount_; }
    trail_[trailCount_++] = {time, fx, fy};
    // the longest jump along the armed direction inside the window
    const float need = cfg_.flickTravel * cfg_.radius, slope = std::cos(cfg_.flickCone * 0.017453293f);
    if (armed_ && time - armedAt_ <= kArmedFor && len >= cfg_.radius * kHeldDeflection) {
        // at a low frame rate the previous frame may be older than the window: it still counts
        bool lastFrame = false;
        for (int i = trailCount_ - 2; i >= 0; --i) {
            const float age = time - trail_[i].t;
            if (age > cfg_.flickTime && (lastFrame || age > kArmedFor)) break;
            lastFrame = lastFrame || age > 0;
            const float dx = fx - trail_[i].x, dy = fy - trail_[i].y, along = dx * armX_ + dy * armY_;
            if (along < need || along < slope * std::hypot(dx, dy) || vx_ * armX_ + vy_ * armY_ < slope * len) continue;
            armed_ = false;
            trail_[0] = trail_[trailCount_ - 1];   // the same jab is not counted twice
            trailCount_ = 1;
            return true;
        }
    }
    // (re)arm: deflected, and over the whole window the finger did not run outwards
    if (len >= cfg_.radius * kHeldDeflection) {
        const float ux = vx_ / len, uy = vy_ / len;
        int start = trailCount_ - 1;
        const auto outward = [&] { return (fx - trail_[start].x) * ux + (fy - trail_[start].y) * uy; };
        while (start > 0 && time - trail_[start].t < cfg_.flickTime * 0.5f && outward() <= need * kRestShare) --start;
        if (time - trail_[start].t >= cfg_.flickTime * 0.5f && outward() <= need * kRestShare) {
            armed_ = true; armedAt_ = time; armX_ = ux; armY_ = uy;
            std::copy(trail_ + start, trail_ + trailCount_, trail_);   // a jab begins from here: the push that led here is spent
            trailCount_ -= start;
        }
    }
    return false;
}

float VirtualStick::rawDeflection() const {
    return active_ && cfg_.radius > 0 ? std::hypot(vx_, vy_) / cfg_.radius : 0.0f;
}

void VirtualStick::value(float& x, float& y) const {
    x = y = 0;
    if (!active_) return;
    const float len = std::hypot(vx_, vy_);
    if (len <= 0) return;
    // per-mille dead zone of the shared gameplay input helpers, applied to the length
    const int64_t m = lib::gameplay::deadzone(int64_t(std::min(1.0f, len / cfg_.radius) * 1000.0f), int64_t(cfg_.deadzone * 1000.0f));
    const float k = float(m) / 1000.0f / len;
    x = vx_ * k; y = vy_ * k;
}

void VirtualStick::geometry(float W, float H, float& bx, float& by, float& kx, float& ky) const {
    if (active_ || (cfg_.floating && cfg_.restInPlace && rested_)) { bx = std::clamp(ox_, 0.0f, W); by = std::clamp(oy_, 0.0f, H); }
    else { bx = cfg_.center[0] * W; by = cfg_.center[1] * H; }
    float dx = active_ ? vx_ : 0, dy = active_ ? vy_ : 0;
    const float len = std::hypot(dx, dy);
    if (len > cfg_.radius) { dx *= cfg_.radius / len; dy *= cfg_.radius / len; }
    kx = bx + dx; ky = by + dy;
}

// ================================================================= pointers

void DirectControls::buttonCenter(size_t i, float W, float H, float& x, float& y) const {
    const auto& b = cfg_.buttons[i];
    x = b.anchor[0] * W + b.offset[0];
    y = b.anchor[1] * H + b.offset[1];
}

int DirectControls::buttonAt(float x, float y, float W, float H) const {
    for (size_t i = 0; i < cfg_.buttons.size(); ++i) {
        if (!shown(i) || !cfg_.buttons[i].drawn) continue;
        float bx, by;
        buttonCenter(i, W, H, bx, by);
        if (std::hypot(x - bx, y - by) <= cfg_.buttons[i].radius) return int(i);
    }
    return -1;
}

bool DirectControls::pointerDown(int64_t id, float x, float y, float W, float H, bool touchUi) {
    if (!active() || !touchUi) return false;
    if (int b = buttonAt(x, y, W, H); b >= 0) {   // buttons first: they sit inside the aim stick's area
        if (buttonPointers_[size_t(b)] >= 0) return true;   // a second finger on a held button
        buttonPointers_[size_t(b)] = id;
        downX_[size_t(b)] = dragX_[size_t(b)] = x; downY_[size_t(b)] = dragY_[size_t(b)] = y;
        buttonDown(b);
        return true;
    }
    const bool here = !cfg_.move.doubleTapOnStick || onStick(x, y, W, H);   // asked before the stick moves to the finger
    if (move_.begin(id, x, y, W, H)) {
        if (const auto& c = cfg_.move; !c.doubleTapAbility.empty()) {
            const float reach = c.radius * (c.doubleTapOnStick ? 1.0f : c.doubleTapSlack * 2);
            const bool second = c.doubleTapTaps > 1 && here && tapUpAt_ >= 0 && clock_ - tapUpAt_ <= c.doubleTapTime && std::hypot(x - tapX_, y - tapY_) <= reach;
            tapUpAt_ = -1;
            tapDownAt_ = second || !here ? -1 : clock_;   // the second tap is not the first one of another pair
            tapX_ = x; tapY_ = y; tapDrift_ = 0;
            if (second) tapAbility(c.doubleTapAbility);
        }
        stickFlick();
        return true;
    }
    if (!aim_.begin(id, x, y, W, H)) {
        // "taps": 1: the other thumb may tap while the first one steers
        if (cfg_.move.doubleTapAbility.empty() || cfg_.move.doubleTapTaps > 1 || !here || tap2Id_ >= 0 || !move_.inArea(x, y, W, H)) return false;
        tap2Id_ = id; tap2At_ = clock_; tap2X_ = x; tap2Y_ = y; tap2Drift_ = 0;
        return true;
    }
    aimDownAt_ = clock_;
    aimMaxDefl_ = aim_.rawDeflection();
    return true;
}

bool DirectControls::pointerMove(int64_t id, float x, float y) {
    if (!active()) return false;
    bool used = move_.move(id, x, y);
    if (used) tapDrift_ = std::max(tapDrift_, std::hypot(x - tapX_, y - tapY_));
    if (used) stickFlick();
    if (!used && id == tap2Id_) { used = true; tap2Drift_ = std::max(tap2Drift_, std::hypot(x - tap2X_, y - tap2Y_)); }
    if (!used && aim_.move(id, x, y)) { used = true; aimMaxDefl_ = std::max(aimMaxDefl_, aim_.rawDeflection()); }
    for (size_t i = 0; i < buttonPointers_.size(); ++i)
        if (buttonPointers_[i] == id) { dragX_[i] = x; dragY_[i] = y; used = true; }
    return used;
}

bool DirectControls::pointerUp(int64_t id, float x, float y) {
    if (!active()) return false;
    bool used = move_.end(id);
    if (used) { liftX_ = x; liftY_ = y; lifted_ = true; }
    if (used && tapDownAt_ >= 0) {
        const auto& c = cfg_.move;
        const bool tap = clock_ - tapDownAt_ <= c.doubleTapPress && std::max(tapDrift_, std::hypot(x - tapX_, y - tapY_)) <= c.radius * c.doubleTapSlack;
        tapUpAt_ = tap ? clock_ : -1;
        tapDownAt_ = -1;
        if (tap && c.doubleTapTaps == 1) { tapUpAt_ = -1; tapAbility(c.doubleTapAbility); }
    }
    if (!used && id == tap2Id_) {
        const auto& c = cfg_.move;
        used = true;
        tap2Id_ = -1;
        if (clock_ - tap2At_ <= c.doubleTapPress && std::max(tap2Drift_, std::hypot(x - tap2X_, y - tap2Y_)) <= c.radius * c.doubleTapSlack) tapAbility(c.doubleTapAbility);
    }
    if (!used && aim_.end(id)) {
        used = true;
        // a short tap that barely moved the stick: shoot at the nearest target (aim assist)
        if (cfg_.assist.touch && cfg_.assist.tapFire && clock_ - aimDownAt_ <= cfg_.assist.tapTime && aimMaxDefl_ < 0.35f) tapPending_ = true;
    }
    for (size_t i = 0; i < buttonPointers_.size(); ++i)
        if (buttonPointers_[i] == id) {
            dragX_[i] = x; dragY_[i] = y;
            buttonUp(int(i));
            buttonPointers_[i] = -1;
            used = true;
        }
    return used;
}

void DirectControls::pointerLost(int64_t id) {
    if (move_.end(id)) tapDownAt_ = tapUpAt_ = -1;
    aim_.end(id);
    if (id == tap2Id_) tap2Id_ = -1;
    for (size_t i = 0; i < buttonPointers_.size(); ++i) {
        if (buttonPointers_[i] != id) continue;
        if (cfg_.buttons[i].mode != DirectControlButtonConfig::Mode::Tap)
            events_.push_back({int(i), direct_control::Phase::Cancel, false, 0, 0});
        buttonPointers_[i] = -1;
    }
}

void DirectControls::stickFlick() {
    if (!move_.flicked(clock_)) return;
    for (size_t i = 0; i < cfg_.buttons.size(); ++i)
        if (cfg_.buttons[i].ability == cfg_.move.flickAbility) {
            float x, y;
            move_.value(x, y);
            events_.push_back({int(i), direct_control::Phase::Tap, true, x, y});
            return;
        }
}

bool DirectControls::onStick(float x, float y, float W, float H) const {
    float bx, by, kx, ky;
    move_.geometry(W, H, bx, by, kx, ky);
    const float r = cfg_.move.radius * 1.3f;   // a thumb is wider than the picture
    return std::hypot(x - bx, y - by) <= r || (lifted_ && std::hypot(x - liftX_, y - liftY_) <= r);
}

void DirectControls::tapAbility(const std::string& ability) {
    for (size_t i = 0; i < cfg_.buttons.size(); ++i)
        if (cfg_.buttons[i].ability == ability && shown(i)) {
            events_.push_back({int(i), direct_control::Phase::Tap, false, 0, 0});
            return;
        }
}

void DirectControls::cancelAll() {
    move_.cancel();
    tapDownAt_ = tapUpAt_ = -1; tap2Id_ = -1;
    aim_.cancel();
    for (size_t i = 0; i < buttonPointers_.size(); ++i)   // held aim / hold buttons: nothing is cast
        if ((buttonPointers_[i] >= 0 || keyHeld_[i]) && cfg_.buttons[i].mode != DirectControlButtonConfig::Mode::Tap)
            events_.push_back({int(i), direct_control::Phase::Cancel, false, 0, 0});
    tapPending_ = false; tapUntil_ = 0;
    std::fill(buttonPointers_.begin(), buttonPointers_.end(), -1);
    std::fill(keyHeld_.begin(), keyHeld_.end(), 0);
}

void DirectControls::buttonDown(int b) {
    if (b < 0 || size_t(b) >= cfg_.buttons.size()) return;
    const auto& bc = cfg_.buttons[size_t(b)];
    if (buttonPointers_[size_t(b)] < 0) keyHeld_[size_t(b)] = 1;
    if (bc.mode == DirectControlButtonConfig::Mode::Tap) events_.push_back({b, direct_control::Phase::Tap, false, 0, 0});
    else events_.push_back({b, direct_control::Phase::Press, false, 0, 0});
}

void DirectControls::buttonUp(int b) {
    if (b < 0 || size_t(b) >= cfg_.buttons.size()) return;
    const auto& bc = cfg_.buttons[size_t(b)];
    const bool touch = buttonPointers_[size_t(b)] >= 0;
    if (!touch && !keyHeld_[size_t(b)]) return;
    keyHeld_[size_t(b)] = 0;
    if (bc.mode == DirectControlButtonConfig::Mode::Tap) return;
    DirectControlButtonEvent e{b, direct_control::Phase::Release, false, 0, 0};
    if (touch && bc.mode == DirectControlButtonConfig::Mode::Aim) {   // the drag aims: direction + share of the range
        const float dx = dragX_[size_t(b)] - downX_[size_t(b)], dy = dragY_[size_t(b)] - downY_[size_t(b)];
        const float len = std::hypot(dx, dy);
        if (len > bc.radius * 0.35f) {
            const float k = std::min(1.0f, len / bc.dragRadius) / len;
            e.hasDir = true; e.dirX = dx * k; e.dirY = dy * k;
        }
    }
    events_.push_back(e);
}

void DirectControls::setShown(const std::string& id, bool on) {
    if (id == "joystick") moveDrawn_ = on;
    if (id == "aimStick") aimDrawn_ = on;
    for (size_t i = 0; i < cfg_.buttons.size() && i < shown_.size(); ++i) {
        if (id.empty() || cfg_.buttons[i].id != id || bool(shown_[i]) == on) continue;
        shown_[i] = on ? 1 : 0;
        if (!on && buttonPointers_[i] >= 0) {   // a finger on a button that goes away: release it (hold stops)
            buttonUp(int(i));
            buttonPointers_[i] = -1;
        }
    }
}

bool DirectControls::actionHeld(const std::string& action) const {
    for (size_t i = 0; i < cfg_.buttons.size() && i < buttonPointers_.size(); ++i)
        if (buttonPointers_[i] >= 0 && cfg_.buttons[i].action == action) return true;
    return false;
}

void DirectControls::screenToWorldDir(float sx, float sy, float yaw, float& wx, float& wz) { screenToWorld(sx, sy, yaw, wx, wz); }

direct_control::Ability DirectControls::abilityEvent(const DirectControlButtonEvent& e, int abilityIndex, float yaw) {
    direct_control::Ability a;
    a.index = abilityIndex;
    a.phase = e.phase;
    if (e.hasDir) {
        float wx, wz;
        screenToWorld(e.dirX, e.dirY, yaw, wx, wz);
        const float len = std::hypot(wx, wz);
        if (len > 1e-4f) {
            a.hasAngle = true;
            a.angle = binaryAngle(wx, wz);
            a.distance = int32_t(std::lround(std::clamp(len, 0.0f, 1.0f) * 1000.0f));
        }
    }
    return a;
}

bool DirectControlEscapePreview::update(float dt, float dirX, float dirZ, const std::function<bool(float, float)>& passable) {
    if (!active) return false;
    const float len = std::hypot(dirX, dirZ);
    float step = std::min(speed * std::min(len, 1.0f) * dt, std::max(0.0f, budget - travelled));
    if (step > 0 && len > 0) {   // walls are kept: try the full step, then each axis (slide), in small pieces
        const float ux = dirX / len, uz = dirZ / len;
        const int n = std::max(1, int(std::ceil(step / 0.2f)));
        for (int i = 0; i < n; ++i) {
            const float s = step / float(n);
            if (!passable || passable(x + ux * s, z + uz * s)) { x += ux * s; z += uz * s; travelled += s; }
            else if (passable(x + ux * s, z)) { x += ux * s; travelled += std::fabs(ux * s); }
            else if (passable(x, z + uz * s)) { z += uz * s; travelled += std::fabs(uz * s); }
            else break;
        }
    }
    timeLeft -= dt;
    if (timeLeft > 0) return false;
    active = false;
    return true;
}

// ================================================================= input

direct_control::Input DirectControls::compose(const DirectControlFrameInput& in, float yaw) {
    clock_ = in.time;
    stickFlick();
    // move: the touch stick, else the pad stick, else the keys (screen axes, +y down)
    float sx = 0, sy = 0;
    move_.value(sx, sy);
    if (sx == 0 && sy == 0) {
        const int64_t dz = int64_t(cfg_.padDeadzone * 1000.0f);
        const float plen = std::hypot(in.padMoveX, in.padMoveY);
        if (plen > 0) {
            const float m = float(lib::gameplay::deadzone(int64_t(std::min(1.0f, plen) * 1000.0f), dz)) / 1000.0f;
            sx = in.padMoveX / plen * m; sy = in.padMoveY / plen * m;
        }
    }
    if (sx == 0 && sy == 0) {
        sx = float(in.right) - float(in.left);
        sy = float(in.down) - float(in.up);
        const float l = std::hypot(sx, sy);
        if (l > 0) { sx /= l; sy /= l; }
    }
    direct_control::Input q;
    const float mag = std::min(1.0f, std::hypot(sx, sy));
    float wx = 0, wz = 0;
    screenToWorld(sx, sy, cfg_.screenStick ? 0.0f : yaw, wx, wz);   // "stick": "screen": screen axes for the sim
    q.moveAngle = binaryAngle(wx, wz);
    q.moveMag = int32_t(std::lround(mag * 1000.0f));
    const float wl = std::hypot(wx, wz);
    moveDirX_ = wl > 0 ? wx / wl * mag : 0; moveDirZ_ = wl > 0 ? wz / wl * mag : 0;

    // aim: the aim stick, else the pad's right stick, else the cursor
    float ax = 0, ay = 0, awx = 0, awz = 0;
    bool aim = false, assisted = false;
    aim_.value(ax, ay);
    if (ax != 0 || ay != 0) assisted = cfg_.assist.touch;
    else {
        const float alen = std::hypot(in.padAimX, in.padAimY);
        if (alen > cfg_.padDeadzone) { ax = in.padAimX; ay = in.padAimY; assisted = cfg_.assist.pad; }
    }
    if (ax != 0 || ay != 0) { screenToWorld(ax, ay, yaw, awx, awz); aim = true; }
    else if (in.mouseAim && cfg_.mouseAim != DirectControlControlConfig::MouseAim::Off && (in.mouseDirX != 0 || in.mouseDirZ != 0)) {
        awx = in.mouseDirX; awz = in.mouseDirZ; aim = true; assisted = cfg_.assist.mouse;
    }
    // aim assist: bend the aim to the target least off it (inside the cone; the locked one inside a wider cone),
    // nearer targets winning ties; a tap on the aim stick shoots at the nearest target for tapFireTime
    bool tapFire = false;
    const uint64_t prevLock = lockId_;
    lockId_ = 0;
    if (aim && assisted && !in.targets.empty()) {
        const float al0 = std::hypot(awx, awz);
        float best = 1e9f, maxD = 1e-3f;
        for (auto& t : in.targets) maxD = std::max(maxD, std::hypot(t.dx, t.dz));
        const DirectControlFrameInput::Target* pick = nullptr;
        for (auto& t : in.targets) {
            const float d = std::hypot(t.dx, t.dz);
            if (d <= 1e-4f || al0 <= 0) continue;
            const float cosA = std::clamp((t.dx * awx + t.dz * awz) / (d * al0), -1.0f, 1.0f);
            const float deg = std::acos(cosA) * 180 / kPi;
            const float limit = cfg_.assist.cone * (t.id == prevLock ? cfg_.assist.stickiness : 1.0f);
            if (deg > limit) continue;
            const float score = deg / cfg_.assist.cone + 0.5f * d / maxD - (t.id == prevLock ? 0.25f : 0.0f);
            if (score < best) { best = score; pick = &t; }
        }
        if (pick) { awx = pick->dx; awz = pick->dz; lockId_ = pick->id; }
        tapUntil_ = 0;   // a held stick ends a tap's burst
    }
    if (tapPending_) {
        tapPending_ = false;
        const DirectControlFrameInput::Target* near = nullptr;
        for (auto& t : in.targets) if (!near || std::hypot(t.dx, t.dz) < std::hypot(near->dx, near->dz)) near = &t;
        if (near) { tapId_ = near->id; tapUntil_ = clock_ + cfg_.assist.tapFireTime; }
    }
    if (!aim && tapUntil_ > clock_) {
        const DirectControlFrameInput::Target* t = nullptr;
        for (auto& c : in.targets) if (c.id == tapId_) t = &c;
        if (t) { awx = t->dx; awz = t->dz; aim = true; tapFire = true; lockId_ = t->id; }
        else tapUntil_ = 0;
    }
    q.aim = aim;
    if (aim) q.aimAngle = binaryAngle(awx, awz);
    const float al = std::hypot(awx, awz);
    aiming_ = aim;
    aimDirX_ = al > 0 ? awx / al : 0; aimDirZ_ = al > 0 ? awz / al : 0;
    q.fire = in.fireKey || in.padFire || tapFire;
    return directControlRequantize(rules_, q);
}

// ================================================================= camera

void DirectControls::snapCamera(render::Camera& cam, render::float3 hero, float mapW, float mapH) {
    follow_.reset();
    updateCamera(cam, hero, true, 0, mapW, mapH);
}

void DirectControls::updateCamera(render::Camera& cam, render::float3 hero, bool haveHero, float dt, float mapW, float mapH) {
    render::CameraFollowInput in;
    in.focus = hero; in.haveFocus = haveHero;
    in.moveX = moveDirX_; in.moveZ = moveDirZ_;
    in.aiming = aiming_; in.aimX = aimDirX_; in.aimZ = aimDirZ_;
    in.moveLookAhead = stickLook_;
    in.mapW = mapW; in.mapH = mapH; in.dt = dt;
    follow_.update(cfg_.camera, in, cam);
}

float DirectControls::fogScale() const { return render::cameraFogScale(cfg_.camera); }

// ================================================================= drawing

void DirectControls::drawCharge(ViewDrawBatch& b, float x, float y, float r, const std::vector<float>& ready) const {
    for (size_t i = 0; i < cfg_.buttons.size(); ++i) {
        const auto& bc = cfg_.buttons[i];
        if (bc.ability != cfg_.move.doubleTapAbility || !shown(i)) continue;
        const float charge = i < ready.size() ? std::clamp(ready[i], 0.0f, 1.0f) : 1.0f;
        auto tone = [&](int a) { return rgba(int(bc.color[0] * 255 + .5f), int(bc.color[1] * 255 + .5f), int(bc.color[2] * 255 + .5f), a); };
        const float out = r * 1.2f + 6;
        if (charge < 1) {
            ring(b, x, y, out, 6, rgba(235, 240, 255, 50));
            ring(b, x, y, out, 6, tone(215), charge);
        } else {   // ready: the whole ring beats softly
            const float beat = 0.5f + 0.5f * std::sin(clock_ * 5);
            ring(b, x, y, out + 2 * beat, 8 + 2 * beat, tone(235));
        }
        return;
    }
}

std::vector<ViewDrawBatch> DirectControls::draw(float W, float H, const std::vector<float>& ready) const {
    std::vector<ViewDrawBatch> out(1);
    ViewDrawBatch& b = out[0];
    b.layer = 100;
    auto stick = [&](const VirtualStick& s) {
        if (!s.config().enabled) return;
        float bx, by, kx, ky;
        s.geometry(W, H, bx, by, kx, ky);
        const float r = s.config().radius;
        if (!s.config().flickAbility.empty() && s.config().flickPull > 0) {   // the charge of the pull: a ring around the stick
            float charge = 1;
            for (size_t i = 0; i < cfg_.buttons.size() && i < ready.size(); ++i)
                if (cfg_.buttons[i].ability == s.config().flickAbility) { charge = std::clamp(ready[i], 0.0f, 1.0f); break; }
            const float pull = std::clamp((s.rawDeflection() - 1) / (s.config().flickPull - 1), 0.0f, 1.0f);
            const float out = r * 1.28f + 5;
            ring(b, bx, by, out, 7, rgba(16, 20, 28, 110));
            if (charge < 1) ring(b, bx, by, out - 1, 5, rgba(120, 220, 240, 170), charge);
            else ring(b, bx, by, out - 1 + 3 * pull, 5 + 3 * pull, rgba(150 + int(80 * pull), 245, 255, s.active() ? 200 + int(55 * pull) : 120));
            if (charge >= 1 && pull > 0) {   // the knob stretches towards the ring
                const float len = std::hypot(kx - bx, ky - by);
                if (len > 1) { const float k = 1 + 0.28f * pull; kx = bx + (kx - bx) * k; ky = by + (ky - by) * k; }
            }
        }
        if (&s == &move_ && s.config().doubleTapRing) drawCharge(b, bx, by, r, ready);
        disc(b, bx, by, r, rgba(16, 20, 28, s.active() ? 110 : 60));
        ring(b, bx, by, r, 3, rgba(235, 240, 255, s.active() ? 200 : 110));
        disc(b, kx, ky, r * 0.42f, rgba(235, 240, 255, s.active() ? 230 : 140));
    };
    if (moveDrawn_) stick(move_);
    if (aimDrawn_) stick(aim_);
    for (size_t i = 0; i < cfg_.buttons.size(); ++i) {
        if (!shown(i) || !cfg_.buttons[i].drawn) continue;
        float x, y;
        buttonCenter(i, W, H, x, y);
        const float r = cfg_.buttons[i].radius;
        const float charge = i < ready.size() ? std::clamp(ready[i], 0.0f, 1.0f) : 1.0f;
        const bool held = buttonPointers_[i] >= 0;
        disc(b, x, y, r, rgba(16, 20, 28, 150));
        const float* fc = cfg_.buttons[i].color;
        const int cr = int(fc[0] * 255 + .5f), cg = int(fc[1] * 255 + .5f), cb = int(fc[2] * 255 + .5f);
        if (charge < 1) disc(b, x, y, r * 0.86f, rgba(cr, std::max(0, cg - 10), cb, 120), 0, charge);   // recharging: a pie
        else disc(b, x, y, r * 0.86f, rgba(cr, cg, cb, held ? 250 : 200));
        ring(b, x, y, r, 3, rgba(235, 240, 255, 200));
        if (const int ws = cfg_.buttons[i].weaponStep) {   // weapon switch: an arrow, right = next, left = previous
            const float s = r * 0.45f * float(ws);
            const uint32_t col = rgba(16, 20, 28, 230);
            b.verts.push_back({x + s, y, 0, 0, col});
            b.verts.push_back({x - s * 0.7f, y - std::abs(s), 0, 0, col});
            b.verts.push_back({x - s * 0.7f, y + std::abs(s), 0, 0, col});
        }
        if (held && cfg_.buttons[i].mode == DirectControlButtonConfig::Mode::Aim) {   // the aim drag: a knob off the button
            float dx = dragX_[i] - downX_[i], dy = dragY_[i] - downY_[i];
            const float len = std::hypot(dx, dy), maxLen = cfg_.buttons[i].dragRadius;
            if (len > maxLen) { dx *= maxLen / len; dy *= maxLen / len; }
            if (len > r * 0.35f) {
                ring(b, x, y, maxLen + r * 0.3f, 2, rgba(235, 240, 255, 90));
                disc(b, x + dx, y + dy, r * 0.45f, rgba(255, 220, 120, 230));
            }
        }
    }
    std::vector<ViewDrawBatch> icons;   // pushed after the escape fill below (`b` refers into `out`)
    for (size_t i = 0; i < cfg_.buttons.size(); ++i) {   // icons: one textured quad per button, over the discs
        const auto& bc = cfg_.buttons[i];
        if (!shown(i) || !bc.drawn || bc.icon.empty()) continue;
        float x, y;
        buttonCenter(i, W, H, x, y);
        const float s = bc.radius * 0.62f;
        const uint32_t col = rgba(255, 255, 255, buttonPointers_[i] >= 0 ? 255 : 235);
        ViewDrawBatch ib;
        ib.image = bc.icon;
        ib.layer = 101;
        const ViewDrawVertex a{x - s, y - s, 0, 0, col}, b2{x + s, y - s, 1, 0, col}, c2{x + s, y + s, 1, 1, col}, d{x - s, y + s, 0, 1, col};
        ib.verts = {a, b2, c2, a, c2, d};
        icons.push_back(std::move(ib));
    }
    if (escape_.active) {   // escape preview: the time left fills the escape button
        for (size_t i = 0; i < cfg_.buttons.size(); ++i)
            if (cfg_.buttons[i].abilityIndex == direct_control::kEscapeAbility) {
                float x, y;
                buttonCenter(i, W, H, x, y);
                disc(b, x, y, cfg_.buttons[i].radius * 0.86f, rgba(255, 200, 90, 220), 0, std::clamp(escape_.progress(), 0.0f, 1.0f));
            }
    }
    for (auto& ib : icons) out.push_back(std::move(ib));
    return out;
}

ViewDrawBatch DirectControls::drawLock(float x, float y, float r, float time) {
    ViewDrawBatch b;
    b.layer = 99;
    const float pulse = 1 + 0.08f * std::sin(time * 8);
    const float rr = r * pulse;
    ring(b, x, y, rr, 2.5f, rgba(255, 70, 60, 220));
    for (int k = 0; k < 4; ++k) {   // four ticks pointing in
        const float a = float(k) * kPi / 2 + time * 1.5f;
        const float cx = std::cos(a), cy = std::sin(a), px = -cy, py = cx;
        const float o = rr + 9, i = rr + 1, w = 4;
        b.verts.push_back({x + cx * o + px * w, y + cy * o + py * w, 0, 0, rgba(255, 70, 60, 230)});
        b.verts.push_back({x + cx * o - px * w, y + cy * o - py * w, 0, 0, rgba(255, 70, 60, 230)});
        b.verts.push_back({x + cx * i, y + cy * i, 0, 0, rgba(255, 70, 60, 230)});
    }
    return b;
}

} // namespace aiverse::game
