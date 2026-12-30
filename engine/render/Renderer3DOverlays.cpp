// Overlays of the main view after the transparent models (section main.overlays): light halos, custom
// sprite renderers, immediate triangles and lines, the selection outline, the ray tracing debug view and the
// final RT reflection light refresh. render() schedules it last; order and state are unchanged.
#include "Renderer3D.h"
#include "Renderer3DDrawUniforms.h"
#include "RtScene.h"
#include <cstdint>

namespace aiverse::render {

void Renderer3D::renderOverlays(const gfx::PassDesc& mainPass, int sw, int sh, bool rtPublished) {
    lights.drawHalos(viewProj_);   // additive glows, depth-tested against the scene
    // custom renderers (sprites) after translucent meshes: they don't write depth, so water drawn
    // later would tint them; overlays (fog of war, markers) still come on top
    overlayPass_ = &mainPass; overlayW_ = sw; overlayH_ = sh;
    for (auto& fn : customDraws_.custom_) fn(*dev_);
    overlayPass_ = nullptr;
    if (!tris_.empty()) {
        dev_->updateBuffer(triVB_, tris_.data(), tris_.size() * sizeof(ColorVertex));
        dev_->setPipeline(triPipe_);
        uploadFrameUniforms(false);
        dev_->setVertexBuffer(triVB_);
        dev_->draw(uint32_t(tris_.size()));
        ++drawCalls_;
        profile_.cameraOverlayTriangles += uint64_t(tris_.size()) / 3;
    }
    if (!lines_.empty()) {
        dev_->updateBuffer(lineVB_, lines_.data(), lines_.size() * sizeof(ColorVertex));
        dev_->setPipeline(linePipe_);
        uploadFrameUniforms(false);
        dev_->setVertexBuffer(lineVB_);
        dev_->draw(uint32_t(lines_.size()));
        ++drawCalls_;
    }
    if (selectionOutline_.sceneSelectionOutline_) selectionOutline_.render(*this, mainPass, sw, sh);
    // Ray tracing debug view: over the display image (after PRISMA), else over the scene.
    if (rayTracing_.rtScene_ && rayTracing_.rtDebugView_ != RtDebugView::Off) {
        if (post_) customDraws_.displayDraws_.push_back([this](gfx::Device& d, gfx::TextureHandle, int w, int h) { rayTracing_.drawDebug(d, w, h); });
        else rayTracing_.drawDebug(*dev_, sw, sh);
    }
    // RT reflections: the hit lighting is the frame's final raster light data (selected lights, light map
    // rendered this frame, dynamic GI overlay); republish before the post chain resolves.
    if (rtPublished && post_) rayTracing_.refreshReflectionLights(*this, post_);
}

gfx::TextureHandle Renderer3D::pictureSoFar() {
    constexpr int kGiveUp = 8;   // (Metal: the screen can be read from the frame after setScreenReadable on)
    if (!overlayPass_ || soFarFailed_ >= kGiveUp || overlayW_ <= 0 || overlayH_ <= 0) return {};
    const gfx::PassDesc& pass = *overlayPass_;
    gfx::TextureInfo is{}, want{};
    if (pass.colorTarget.valid()) { if (!dev_->textureInfo(pass.colorTarget, want) || want.sampleCount != 1) return {}; }
    else { want.width = overlayW_; want.height = overlayH_; dev_->setScreenReadable(true); }
    const gfx::PixelFormat format = pass.colorTarget.valid() && want.format == gfx::PixelFormat::RGBA16F ? gfx::PixelFormat::RGBA16F : gfx::PixelFormat::RGBA8;
    if (!soFar_.valid() || !dev_->textureInfo(soFar_, is) || is.width != want.width || is.height != want.height || is.format != format) {
        if (soFar_.valid()) { retireRenderTargets(soFar_); soFar_ = {}; }
        gfx::TextureDesc d;
        d.width = want.width; d.height = want.height; d.format = format; d.renderTarget = true; d.filter = gfx::Filter::Linear; d.label = "picture so far";
        soFar_ = dev_->createTexture(d);
        if (!soFar_.valid()) { ++soFarFailed_; return {}; }
    }
    dev_->endPass();
    const bool copied = dev_->copyColor(pass.colorTarget, soFar_);
    gfx::PassDesc resume = pass;
    resume.clearColorEnabled = false;
    resume.clearDepthEnabled = false;
    dev_->beginPass(resume);
    dev_->setViewport({0, 0, overlayW_, overlayH_});
    soFarFailed_ = copied ? 0 : soFarFailed_ + 1;
    return copied ? soFar_ : gfx::TextureHandle{};
}

} // namespace aiverse::render
