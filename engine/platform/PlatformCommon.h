// Internal helpers shared by platform implementations.
#pragma once
#include "Platform.h"
#include "engine/pack/Chunks.h"
#include "engine/pack/Pack.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>

namespace aiverse::platform::detail {

struct State {
    AppConfig cfg;
    AppCallbacks cb;
    float winW = 0, winH = 0;
    int fbW = 0, fbH = 0;
    float scale = 1.0f;
    bool quit = false;
    bool touch = false;
    std::string contentRoot = ".";
    std::string engineAssets;   // setEngineAssetsDir: fallback for "engine/x" content paths
    std::string userDir = ".";
    std::string clipboard; // fallback clipboard
    pack::PackSet packs;   // mounted .rpak files, searched before loose content files
    std::string packsRoot; // content root the auto-mounted packs belong to
    bool packsInit = false;
    pack::ChunkManager chunks;   // downloads of split-pack chunks
    bool sourcesSet = false;     // setContentSources() overrides game.json
    double contentWait = 30;     // native: seconds readContentFile waits for a file being downloaded
    bool textInput = false;   // startTextInput() called and not stopped
    TextInputArea textArea;
    float keyboardH = 0;      // logical points covered by the on-screen keyboard
    Insets safe;              // safe area insets from the OS, logical points
    float bannerTop = 0, bannerBottom = 0; // ad banner shown by a plugin ("app.banner"), logical points
    bool fullscreen = false;
    std::vector<std::string> openFiles;   // OpenFile requests waiting for the next frame (may arrive before init)
};
State& state();

inline void dispatch(const Event& e) { if (state().cb.event) state().cb.event(e); }

inline bool readFileStd(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss; ss << f.rdbuf();
    out = ss.str();
    return true;
}

// Auto-mounts `<contentRoot>/content.rpak` (once per content root) using the platform's opener.
using PackOpener = std::function<std::unique_ptr<pack::Source>(const std::string& path)>;
void ensurePacks(const PackOpener& open);
bool mountPackWith(const PackOpener& open, const std::string& path);
// True when `path` is a full path under the content root (contentRoot()/file); `inside` is the file's content path.
bool insideContentRoot(const std::string& path, std::string& inside);
// Queues the download of the pack chunk holding `rel`, if it isn't here yet.
void requestChunkFor(const std::string& rel);
// The content overlay's answer for `rel` (player mods); false when there is no overlay, it does not provide the file,
// or the file belongs to a protected build's own encrypted pack. Call after ensurePacks.
bool overlayRead(const std::string& rel, std::string& out, const ContentBaseReader& base);
// Once per frame on the game thread: delivers plugin replies/events, tells plugins the game is ready.
void pluginFrame();
// Per-platform on-screen keyboard (PlatformCommon.cpp has the no-op for desktops).
void showSoftKeyboard(bool show, const TextInputArea& area);
// Called by the platform when the OS keyboard changes (any thread on Android: queued, see there).
void setKeyboardHeight(float logicalPoints);
// The user dismissed the keyboard (Done / Back / hide key) while a field was focused.
void textInputEndedByUser();
// Send a typed string (UTF-8) as Char events; '\n' becomes Enter, '\b' Backspace (KeyDown + KeyUp).
void dispatchText(const std::string& utf8);
void dispatchKeyPress(Key k);
// Updates the safe area; dispatches Resized when it changed.
void setSafeArea(const Insets& in);
// The OS asked to open a document (macOS openURLs, ...): queued, dispatched as EventType::OpenFile
// from pluginFrame(), i.e. after init and outside the OS callback.
void requestOpenFile(const std::string& path);
// Per-platform fullscreen switch (no-op on mobile, where the app is always fullscreen).
void applyFullscreen(bool on);

// Evens out the measured frame times. Frames appear on the display's beat, but the time taken when a frame starts is a
// little early or late, and browsers round it to a millisecond: motion advanced by it trembles. A time close to a
// whole number of beats becomes that number of beats; what is left over is returned bit by bit, so no time is lost.
class FrameSmoother {
public:
    double tick(double dt) {
        if (dt <= 0 || dt > 0.1) { reset(); return dt; }
        if (beat_ <= 0) { beat_ = dt; return dt; }
        const double n = std::max(1.0, std::floor(dt / beat_ + 0.5));
        if (n > 4 || std::abs(dt - n * beat_) > 0.25 * beat_) {   // no beat: as measured; for good: another display rate
            if (++misses_ >= 6) { beat_ = dt; misses_ = 0; }
            const double out = std::max(0.0, dt + left_);
            left_ += dt - out;
            return out;
        }
        misses_ = 0;
        beat_ += (dt / n - beat_) * 0.05;
        left_ += dt - n * beat_;
        const double back = left_ * 0.05;
        left_ -= back;
        return n * beat_ + back;
    }
    void reset() { beat_ = left_ = 0; misses_ = 0; }
private:
    double beat_ = 0, left_ = 0;
    int misses_ = 0;
};

// Frame timing shared by all backends. Clamps dt so a frame after a long stall (app in background,
// tab hidden, window dragged, debugger break) doesn't teleport the camera or flood the sim with
// catch-up ticks. In capture mode (AIVERSE_EXIT_AFTER_FRAMES) frames advance by exactly 1/60 s so CI
// screenshots show the same moment of the match on every platform regardless of GPU speed.
class FrameClock {
public:
    static constexpr double kMaxDt = 0.25;
    explicit FrameClock(bool fixedStep = false) : fixed_(fixedStep) {}
    double tick(double nowSeconds) {
        pollContent();   // pack chunk downloads progress between frames
        pluginFrame();   // native plugin replies/events reach the game thread
        double dt = started_ ? nowSeconds - last_ : 1.0 / 60.0;
        last_ = nowSeconds; started_ = true;
        if (fixed_) return 1.0 / 60.0;
        return smoother_.tick(dt < 0 ? 0 : dt > kMaxDt ? kMaxDt : dt);
    }
    void reset() { started_ = false; smoother_.reset(); } // call when rendering resumes after a pause
private:
    FrameSmoother smoother_;
    double last_ = 0;
    bool started_ = false, fixed_ = false;
};

// AIVERSE_SCREENSHOT=out.ppm AIVERSE_EXIT_AFTER_FRAMES=N: render N frames, save the last one, quit.
// AIVERSE_SCREENSHOT_EVERY=K: also save every K-th frame before it as out_<frame>.ppm (a strip of an animation in one
// run; the Linux backend).
struct CaptureRequest {
    std::string path;
    long frames = 0;
    long every = 0;
    bool active() const { return frames > 0; }
    // the file of an intermediate frame (1-based), empty when it is not one of the strip
    std::string stripPath(long frame) const {
        if (every <= 0 || path.empty() || frame >= frames || frame % every != 0) return {};
        const size_t dot = path.rfind('.');
        const std::string stem = dot == std::string::npos ? path : path.substr(0, dot);
        const std::string ext = dot == std::string::npos ? std::string() : path.substr(dot);
        return stem + "_" + std::to_string(frame) + ext;
    }
};
CaptureRequest captureRequestFromEnv();
// rgba: bottom-up rows (as glReadPixels returns them); written as a top-down binary PPM.
bool writePPM(const std::string& path, int w, int h, const unsigned char* rgba);

// Map an ASCII letter/digit to Key.
inline Key keyFromAscii(int c) {
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 'A' && c <= 'Z') return Key(int(Key::A) + (c - 'A'));
    if (c >= '0' && c <= '9') return Key(int(Key::Num0) + (c - '0'));
    return Key::Unknown;
}

} // namespace aiverse::platform::detail
