#include "TextureCache.h"
#include "GpuResourceRetirement.h"
#include "../core/WorkerPool.h"
#include "../platform/Platform.h"

// Private copy of stb_image (static functions) so this file links next to the UI's copy.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

#include "engine/atlas/AtlasFormat.h"
#include "engine/pack/ProtectedKey.h"

namespace aiverse::render {

namespace {
constexpr size_t kPrefetchWorkers = 7;   // threads next to the caller in TextureCache::prefetch

// Protected builds (docs/protected-build.md, Stage 5): the encoded file and the decoded pixels are
// plaintext copies of encrypted content. Once the GPU texture exists (createTexture copies the data),
// zero them, so a memory dump finds the pixels only in GPU memory, not in freed heap blocks.
template <class Buffer>
void wipePlain(Buffer& b) {
    if (!b.empty() && pack::isProtectedBuild()) pack::wipeBytes(b.data(), b.size() * sizeof(b[0]));
}
} // namespace

bool loadContentImage(const std::string& path, atlas::Image& image) {
    auto read = [](const std::string& name, std::string& bytes) {
        return platform::readContentFile(name, bytes);
    };
    auto decode = [](const std::string& bytes, atlas::Image& out) {
        return decodeImage(bytes, out.width, out.height, out.rgba);
    };
    atlas::ImageSource source(read, decode);
    return source.loadImage(path, image);
}

bool decodeImage(const std::string& bytes, int& w, int& h, std::vector<uint8_t>& rgba) {
    int n = 0;
    unsigned char* px = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()), int(bytes.size()), &w, &h, &n, 4);
    if (!px) return false;
    rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    if (pack::isProtectedBuild()) pack::wipeBytes(px, size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

void TextureCache::shutdown() {
    auto isPage = [&](gfx::TextureHandle h) {
        for (const auto& [k, p] : atlasPages_) if (p == h) return true;
        return false;
    };
    std::vector<gfx::TextureHandle> gone;
    auto alreadyReleased = [&](gfx::TextureHandle h) {
        for (auto old : gone) if (old == h) return true;
        return false;
    };
    auto releaseOwned = [&](gfx::TextureHandle h) {
        if (!dev_ || !h.valid() || alreadyReleased(h)) return;
        // A texture may still be sampled by the old particle pipeline or
        // current ImGui preview. Never destroy before its GPU fence.
        gfx::TextureHandle owned = h;
        if (gpuRetirement_) gpuRetirement_->retire(*dev_,owned);
        else dev_->destroyTexture(h);
        gone.push_back(h);
    };
    for (const auto& [key, texture] : cache_)
        if (texture.tex.valid() && !isPage(texture.tex))
            releaseOwned(texture.tex);
    for (const auto& [key, texture] : atlasPages_)
        releaseOwned(texture);
    cache_.clear();
    atlasPages_.clear();
    sprites_.clear();
    atlas_.reset();
    dropPrefetched();
}

void TextureCache::useAtlas(const std::string& base) {
    if (atlas_ && atlasBase_ == base) return;
    atlasBase_ = base;
    atlas_ = std::make_shared<atlas::ImageSource>([base](const std::string& p, std::string& o) { return platform::readContentFile(base + p, o); },
                                                   [](const std::string& b, atlas::Image& img) { return decodeImage(b, img.width, img.height, img.rgba); });
}

gfx::TextureHandle TextureCache::atlasPage(int index, bool nearest, const std::string& base) {
    const atlas::Page& pg = atlas_->manifest().pages()[size_t(index)];
    std::string key = base + pg.file + (nearest ? "#n" : "#l");
    gfx::TextureHandle& page = atlasPages_[key];
    if (!page.valid()) {
        std::string bytes;
        atlas::Image img;
        if (!platform::readContentFile(base + pg.file, bytes) || !atlas::loadPageImage(bytes, [](const std::string& b, atlas::Image& i) { return decodeImage(b, i.width, i.height, i.rgba); }, img)) {
            wipePlain(bytes);
            return {};
        }
        wipePlain(bytes);
        gfx::TextureDesc td;
        td.filter = nearest ? gfx::Filter::Nearest : gfx::Filter::Linear;
        td.width = img.width; td.height = img.height; td.data = img.rgba.data(); td.label = "atlas-page";
        page = dev_->createTexture(td);
        wipePlain(img.rgba);
    }
    return page;
}

bool TextureCache::resolveAtlased(const std::string& path, bool nearest, const std::string& base, TextureRef& r) {
    useAtlas(base);
    const atlas::Region* reg = atlas_->manifest().find(path);
    if (!reg && !atlas_->manifest().findSheet(path)) return false;
    if (!reg || !reg->plain()) { // callers map uvs linearly over the whole image: give them the original pixels
        atlas::Image img;
        if (!atlas_->load(path, img)) return false;
        gfx::TextureDesc td;
        td.filter = nearest ? gfx::Filter::Nearest : gfx::Filter::Linear;
        td.width = img.width; td.height = img.height; td.data = img.rgba.data(); td.label = path.c_str();
        r.tex = dev_->createTexture(td);
        wipePlain(img.rgba);
        r.width = img.width; r.height = img.height;
        return true;
    }
    const atlas::Page& pg = atlas_->manifest().pages()[size_t(reg->page)];
    r.tex = atlasPage(reg->page, nearest, base);
    if (!r.tex.valid()) return false;
    r.u0 = float(reg->x) / float(pg.width); r.v0 = float(reg->y) / float(pg.height);
    r.u1 = float(reg->x + reg->w) / float(pg.width); r.v1 = float(reg->y + reg->h) / float(pg.height);
    r.width = reg->sourceW; r.height = reg->sourceH;
    return true;
}

TextureRef TextureCache::resolveSprite(const std::string& path, bool nearest, const std::string& base, int frameW, int frameH) {
    const std::string key = base + path + (nearest ? "#n" : "#l") + "#sprite" + std::to_string(frameW) + "x" + std::to_string(frameH);
    if (auto it = cache_.find(key); it != cache_.end()) return again(it->second);
    TextureRef r;
    if (dev_) {
        useAtlas(base);
        const atlas::Manifest& m = atlas_->manifest();
        auto sprite = std::make_unique<AtlasSprite>();
        int W = 0, H = 0;
        if (const atlas::Sheet* sh = m.findSheet(path)) {
            const int fw = frameW > 0 ? frameW : sh->sourceW, fh = frameH > 0 ? frameH : fw;
            if (fw == sh->frameW() && fh == sh->frameH()) {   // the renderer's grid is the build's grid
                sprite->cols = sh->cols; sprite->rows = sh->rows;
                for (int i = 0; i < sh->cols * sh->rows; ++i) sprite->frames.push_back({{}, *m.frame(path, i), 1, 1});
                W = sh->sourceW; H = sh->sourceH;
            }
        } else if (const atlas::Region* reg = m.find(path); reg && !reg->plain()) {
            sprite->frames.push_back({{}, *reg, 1, 1});
            W = reg->sourceW; H = reg->sourceH;
        }
        bool ok = !sprite->frames.empty();
        for (AtlasFrame& f : sprite->frames) {
            if (!ok) break;
            const atlas::Page& pg = m.pages()[size_t(f.region.page)];
            f.tex = atlasPage(f.region.page, nearest, base);
            f.pageW = pg.width; f.pageH = pg.height;
            ok = f.tex.valid();
        }
        if (ok) {
            r.tex = sprite->frames[0].tex;
            r.width = W; r.height = H;
            r.sprite = sprite.get();
            sprites_[key] = std::move(sprite);
            return keep(key, r);
        }
    }
    return keep(key, resolve(path, nearest, base));
}

void TextureCache::prefetch(const std::vector<std::string>& paths, bool nearest, const std::string& base) {
    struct Job { std::string key, bytes; atlas::Image image; bool ok = false; };
    std::vector<Job> jobs;
    std::set<std::string> seen;
    // Images of an atlas that need a texture of their own (trimmed, turned) are cut out page by page. The source keeps
    // one decoded page, so taking them in the order of the effects decoded a whole 2048 page for almost every image.
    std::vector<std::pair<int, std::string>> cuts;
    if (dev_) useAtlas(base);
    for (const auto& path : paths) {
        if (!seen.insert(path).second || cache_.count(base + path + (nearest ? "#n" : "#l"))) continue;
        if (dev_ && atlas_->atlased(path)) {
            const atlas::Region* region = atlas_->manifest().find(path);
            if (region && !region->plain()) cuts.emplace_back(region->page, path);
            continue;
        }
        Job job;
        job.key = base + path;
        if (platform::readContentFile(job.key, job.bytes)) jobs.push_back(std::move(job));   // reading stays on this thread
    }
    WorkerPool pool(jobs.size() > 1 ? WorkerPool::recommendedWorkers(kPrefetchWorkers) : 0);
    pool.parallelFor(jobs.size(), [&](size_t i) {
        Job& job = jobs[i];
        job.ok = decodeImage(job.bytes, job.image.width, job.image.height, job.image.rgba);
        wipePlain(job.bytes);
    });
    for (Job& job : jobs) if (job.ok) prefetched_[job.key] = std::move(job.image);
    std::sort(cuts.begin(), cuts.end());
    for (const auto& [unused, path] : cuts) {
        atlas::Image image;
        if (atlas_->load(path, image)) prefetched_[base + path] = std::move(image);
    }
    if (!cuts.empty()) atlas_->dropCache();   // 16 MB of a 2048 page
}

size_t TextureCache::preload(const std::vector<std::string>& paths, bool nearest, const std::string& base) {
    constexpr size_t kTogether = 12;
    for (size_t from = 0; from < paths.size(); from += kTogether) {
        const std::vector<std::string> some(paths.begin() + ptrdiff_t(from),
                                            paths.begin() + ptrdiff_t(std::min(paths.size(), from + kTogether)));
        prefetch(some, nearest, base);
        for (const auto& path : some) resolve(path, nearest, base);
    }
    return WorkerPool::recommendedWorkers(kPrefetchWorkers);
}

void TextureCache::touch(const std::vector<std::string>& paths, bool nearest, const std::string& base) {
    for (const auto& path : paths)
        if (auto it = cache_.find(base + path + (nearest ? "#n" : "#l")); it != cache_.end()) again(it->second);
}

void TextureCache::dropPrefetched() {
    for (auto& [unused, image] : prefetched_) wipePlain(image.rgba);
    prefetched_.clear();
}

TextureRef TextureCache::resolve(const std::string& path, bool nearest, const std::string& base, bool tiling) {
    std::string key = base + path + (nearest ? "#n" : "#l") + (tiling ? "#t" : "");
    if (auto it = cache_.find(key); it != cache_.end()) return again(it->second);
    TextureRef r;
    std::string bytes;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    // AIVERSE_LOAD_TRACE: what a texture costs the render thread, the first time it is asked for.
    struct Trace {
        const std::string& path; const int& w; const int& h;
        std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
        ~Trace() {
            static const bool on = std::getenv("AIVERSE_LOAD_TRACE") != nullptr;
            if (on) std::printf("[loading] texture %s %dx%d ms=%.2f\n", path.c_str(), w, h,
                                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
        }
    } trace{path, w, h};
    auto upload = [&] {
        gfx::TextureDesc td;
        td.width = w; td.height = h;
        td.filter = nearest ? gfx::Filter::Nearest : gfx::Filter::Linear;
        td.data = rgba.data();
        td.label = path.c_str();
        td.repeat = tiling; td.mipmaps = tiling;
        r.tex = dev_->createTexture(td);
        r.width = w; r.height = h;
    };
    if (auto it = prefetched_.find(base + path); dev_ && it != prefetched_.end()) {
        w = it->second.width; h = it->second.height;
        rgba = std::move(it->second.rgba);
        prefetched_.erase(it);
        upload();
    } else if (dev_ && !tiling && resolveAtlased(path, nearest, base, r)) {
        // packed into a texture atlas at build time
    } else if (!dev_ || !platform::readContentFile(base + path, bytes)) {
        error_ = "texture not found: " + path;
        std::fprintf(stderr, "[sprites] %s\n", error_.c_str());
    } else if (!decodeImage(bytes, w, h, rgba)) {
        error_ = "texture: cannot decode " + path;
        std::fprintf(stderr, "[sprites] %s\n", error_.c_str());
    } else {
        upload();
    }
    wipePlain(bytes);
    wipePlain(rgba);
    return keep(key, r); // failures are cached too: one message, no retry every frame
}

TextureRef TextureCache::addGenerated(const std::string& name, int w, int h, const std::vector<uint32_t>& px, bool nearest) {
    if (auto it = cache_.find(name); it != cache_.end()) return it->second;
    TextureRef r;
    if (!dev_ || px.size() < size_t(w) * size_t(h)) return r;
    gfx::TextureDesc td;
    td.width = w; td.height = h;
    td.filter = nearest ? gfx::Filter::Nearest : gfx::Filter::Linear;
    td.data = px.data();
    td.label = name.c_str();
    r.tex = dev_->createTexture(td);
    r.width = w; r.height = h;
    keep(name, r);
    cache_[name].period = kAlways;
    return r;
}

bool TextureCache::holds(gfx::TextureHandle texture) const {
    return std::any_of(cache_.begin(), cache_.end(), [&](const auto& e) { return e.second.tex == texture; });
}

size_t TextureCache::forget(uint32_t since, const std::vector<gfx::TextureHandle>& held) {
    std::set<uint32_t> stay, gone;   // one texture can stand under several keys (resolve, resolveSprite): the youngest counts
    for (const gfx::TextureHandle h : held) stay.insert(h.id);
    for (const auto& [unused, page] : atlasPages_) stay.insert(page.id);
    for (const auto& [unused, e] : cache_) if (e.period >= since || !e.tex.valid()) stay.insert(e.tex.id);
    for (auto it = cache_.begin(); it != cache_.end();) {
        gfx::TextureHandle texture = it->second.tex;
        if (stay.count(texture.id)) { ++it; continue; }
        if (gone.insert(texture.id).second) {
            if (gpuRetirement_) gpuRetirement_->retire(*dev_, texture);
            else dev_->destroyTexture(texture);
        }
        it = cache_.erase(it);
    }
    return gone.size();
}

} // namespace aiverse::render
