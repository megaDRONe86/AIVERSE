// game.json "lighting": {"environment": {"file": "textures/sky.hdr", "intensity": 1, "rotation": 0}}
// What glossy and metal surfaces of models reflect: a small 2:1 lat-long Radiance picture, prefiltered once on
// load into the atlas of Renderer3D::setModelEnvironment. Presentation only, nothing of it reaches the simulation.
// GPU-TWIN: exempt — runs once per match on a picture of a few thousand texels.
#pragma once
#include "engine/render/EnvironmentIbl.h"
#include "engine/render/HdrTexture.h"
#include "engine/render/Renderer3D.h"
#include <algorithm>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

namespace aiverse::game {

class GameEnvironmentMap {
public:
    // Reads the block again.
    void init(gfx::Device& dev, const Json& lighting, const render::FileReader& read, const std::string& base) {
        if (atlas_.valid() && !dev.waitForResourceIdle()) return;
        shutdown(dev);
        const Json& e = lighting["environment"];
        if (!e.isObject()) return;
        const std::string file = e.getStr("file");
        intensity_ = std::clamp(float(number(e, "intensity", 1)), 0.0f, 8.0f);
        rotation_ = float(number(e, "rotation", 0)) * std::numbers::pi_v<float> / 180.0f;
        std::string bytes, error;
        render::RadianceImage picture;
        if (dev.maxFragmentTextureSlots() < 14 || !dev.supports(gfx::PixelFormat::RGBA16F)) error = "not on this GPU, models reflect the sky and ground colours";
        else if (file.empty() || !read(base + file, bytes)) error = "file missing";
        else if (render::parseRadianceHdr(bytes, picture, error, 1024 * 1024)) {
            if (picture.width != picture.height * 2) error = "the picture must be twice as wide as high";
            else atlas_ = render::uploadRadianceHdr(dev, filtered(bytes, picture), error);
        }
        std::fprintf(stderr, "[lighting] environment '%s': %s\n", file.c_str(), atlas_.valid() ? "ready" : error.c_str());
    }
    // Every frame before the models are queued, on every material tier: the picture is also the ambient light of the
    // models, so a tier without it is visibly darker (Redmi 14C, Mali-G52: asphalt 171,114,96 against 196,135,111).
    void apply(render::Renderer3D& r) {
        const bool on = atlas_.valid();
        const auto known = std::find(users_.begin(), users_.end(), &r);
        if (!on && known == users_.end()) return;
        r.setModelEnvironment(on ? atlas_ : gfx::TextureHandle{}, rotation_, intensity_);
        if (on && known == users_.end()) users_.push_back(&r);
        if (!on) users_.erase(known);
    }
    void shutdown(gfx::Device& dev) {
        for (render::Renderer3D* r : users_) r->setModelEnvironment({});
        users_.clear();
        if (atlas_.valid()) dev.destroyTexture(atlas_);
        atlas_ = {};
    }
private:
    // The next match has the same sky as a rule: the filtered picture (0.5 MB) waits for it.
    static const render::RadianceImage& filtered(const std::string& bytes, const render::RadianceImage& picture) {
        static std::string key;
        static render::RadianceImage atlas;
        if (key != bytes) { atlas = render::environment_ibl::convolveWithBrdf(picture); key = bytes; }
        return atlas;
    }
    static double number(const Json& e, const char* key, double otherwise) { return e[key].isNumber() ? e[key].fx().toDouble() : otherwise; }
    gfx::TextureHandle atlas_{};
    float rotation_ = 0, intensity_ = 1;
    std::vector<render::Renderer3D*> users_;   // borrow atlas_
};

} // namespace aiverse::game
