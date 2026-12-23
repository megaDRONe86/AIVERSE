#include "ClientSplash.h"

#include <chrono>
#include <cstdio>

namespace aiverse::client {

void ClientBoot::init(gfx::Device& dev, GameClient& client, Mode mode, std::function<void()> afterLoad) {
    client_ = &client;
    Json block;
    std::string text;
    try {
        if (platform::readContentFile("game.json", text)) {
            const Json game = Json::parse(text);
            block = game["splash"];
            client.startSplashMusic(game);   // "music": sounds before the first frame
        }
    } catch (const std::exception&) {}   // the client reports a broken game.json in its menu
    const bool contentWait = block.isObject() && block.getBool("waitForContent", false);
    if (contentWait) platform::requestAllContent();
    splash::Boot::Hooks h;
    h.steps = GameClient::kInitSteps;
    h.step = [&client](gfx::Device& d, int i) {
        static const char* const names[GameClient::kInitSteps] = {"rules", "renderer", "view", "effects", "audio", "interface"};
        const auto from = std::chrono::steady_clock::now();
        client.initStep(d, i);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        std::printf("[loading] step %s in %.1f ms\n", names[i], ms);
        client.readout().step(names[i], ms);
    };
    h.weight = [](int i) { return GameClient::initWeight(i); };
    h.frame = [&client](gfx::Device& d, double dt) { client.frame(d, dt); };
    // "statusText": false (a release build): only the project's own splash, no step names and percent under the bar
    const bool statusText = !block.isObject() || block.getBool("statusText", true);
    h.overlay = [&client, statusText](gfx::Device& d, double dt, float shown, int step) {
        if (step > 1 && statusText) client.drawLoadingStatus(d, dt, shown, client.initLabel(step));
    };
    h.moreLoading = [&client, contentWait] {   // asked once the steps are done
        if (contentWait) {
            const platform::ContentProgress c = platform::contentProgress();
            if (c.busy || c.ready + c.failed < c.chunks) return true;
        }
        return client.waitsForTouch();
    };
    if (contentWait) {   // split builds: downloads and local loading share the bar
        h.moreProgress = [] { platform::ContentProgress c = platform::contentProgress(); return c.bytesTotal ? float(double(c.bytesReady) / double(c.bytesTotal)) : 1.0f; };
    }
    h.afterLoad = std::move(afterLoad);
    h.handOver = [&client] { return client.mapLoading(); };
    h.pixelScale = [] { return platform::dpiScale(); };
    const auto m = mode == Mode::Off ? splash::Boot::Mode::Off : mode == Mode::LoadingOnly ? splash::Boot::Mode::LoadingOnly : splash::Boot::Mode::Full;
    boot_.init(dev, block, m, [](const std::string& p, std::string& out) { return platform::readContentFile(p, out); }, std::move(h));
}

void ClientBoot::frame(gfx::Device& dev, double dt) { boot_.frame(dev, dt); }

void ClientBoot::event(const platform::Event& e) {
    if (!boot_.booting()) { client_->event(e); return; }
    client_->soundInBackground(e);
    if (e.type == platform::EventType::MouseDown || e.type == platform::EventType::TouchBegin ||
        (e.type == platform::EventType::KeyDown && !e.repeat))
        boot_.skip();
}

void ClientBoot::shutdown() {
    boot_.shutdown();
    // a window closed in the middle of loading: the half-initialised client is left to the OS, but for the splash's music
    if (boot_.loaded()) client_->shutdown();
    else if (client_) client_->closeAudio();
}

} // namespace aiverse::client
