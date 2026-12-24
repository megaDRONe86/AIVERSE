#pragma once
// A picture larger than the graphics chip takes. GL refuses it outright and whatever wears it is not drawn at all; 4096 texels a side are the most on
// about every fifth Android phone, 8192 on most others. Such a picture goes up at half its size instead, again and again until it fits. Whoever draws
// it counts in parts of the whole picture, so nothing but its sharpness changes.
#include "Gfx.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace aiverse::gfx {

// Only plain 8-bit colour pictures that are given whole and never drawn into.
constexpr bool canHalve(const TextureDesc& d) {
    return d.dimension == TextureDimension::Texture2D && d.data && !d.renderTarget && !d.storage && !d.compare && d.sampleCount <= 1 &&
           d.levelCount == 0 && d.mipLevels == 0 && (d.format == PixelFormat::RGBA8 || d.format == PixelFormat::RGBA8_sRGB);
}

// Half as wide and half as high (at least 1): every pixel is the average of the four it covers, their colours weighted by their alpha, so the edge
// of a cut-out picture does not take on the colour of the empty pixels beside it.
// SIMD: exempt, a load-time fallback for the few pictures a device refuses. GPU-TWIN: exempt, it runs because the GPU cannot hold the source.
inline std::vector<uint8_t> halvedRgba8(const uint8_t* px, int width, int height) {
    const int w = std::max(1, width / 2), h = std::max(1, height / 2);
    std::vector<uint8_t> out(size_t(w) * size_t(h) * 4);
    for (int y = 0; y < h; ++y) {
        const uint8_t* rows[2] = {px + size_t(std::min(2 * y, height - 1)) * size_t(width) * 4, px + size_t(std::min(2 * y + 1, height - 1)) * size_t(width) * 4};
        for (int x = 0; x < w; ++x) {
            const int cols[2] = {std::min(2 * x, width - 1), std::min(2 * x + 1, width - 1)};
            uint32_t plain[3] = {}, seen[3] = {}, alpha = 0;
            for (const uint8_t* row : rows) for (int c : cols) {
                const uint8_t* p = row + size_t(c) * 4;
                for (int k = 0; k < 3; ++k) { plain[k] += p[k]; seen[k] += uint32_t(p[k]) * p[3]; }
                alpha += p[3];
            }
            uint8_t* o = out.data() + (size_t(y) * size_t(w) + size_t(x)) * 4;
            for (int k = 0; k < 3; ++k) o[k] = uint8_t(alpha ? (seen[k] + alpha / 2) / alpha : (plain[k] + 2) / 4);
            o[3] = uint8_t((alpha + 2) / 4);
        }
    }
    return out;
}

} // namespace aiverse::gfx
