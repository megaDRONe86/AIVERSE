// 2D presentation for the generic unit view: sprite-sheet units/buildings and tile maps, drawn with
// render::SpriteBatch inside Renderer3D's main pass. Used by GameView for every type with a
// "sprite" block (rules.json) and for maps with a "tiles" layer; everything else keeps the 3D
// shapes and terrain, so 2D and 3D objects can share one map.
//
// Sprite sheet layout: one row per facing (row 0 = facing east/+X, then clockwise on screen:
// south-east, south, ...), one column per animation frame; actions name column ranges.
// "mirror": true stores only the rows from north clockwise to south (facings/2 + 1 rows) and
// draws the west side flipped.
//
// Shots: "actions": { "attack": { "start", "count", "fps", "sync": "shot", "hit": 2, "moving": true } } plays the clip in
// time with the unit's shots instead of looping it. "muzzle": [x, y] or four of them (east, south, west, north) and
// "body": [x, y] name places of the frame (0..1 from its top left): attack effects and projectile trails start at the
// muzzle, projectiles end and hits play at the body of the target. "bodySpread": 0.2 scatters the hits of different
// shooters over the picture (buildings), "shotArc": 0.2 bends the path of its projectiles (docs/game-format.md).
#pragma once
#include <cstdint>
#include <algorithm>
#include <map>
#include <optional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "../../render/Renderer3D.h"
#include "../../render/SpriteBatch.h"
#include "../../render/TextureCache.h"
#include "../../game/GameData.h"
#include "engine/nav/MapGrid.h"
#include "../../game/Tiles.h"
#include "GameSpriteShadow.h"
#include "EntityFx.h"
#include "ViewCanvas.h"

namespace aiverse::render {struct SpriteDeformation;}
namespace aiverse::game {

struct SceneObject;

enum SpriteAction : uint8_t { kActIdle, kActMove, kActAttack, kActWork, kActBuild, kActDie, kActCount };

struct SpriteLook {
    enum Mode : uint8_t { Billboard, Upright, Ground };
    struct Anim {
        int start = 0, count = 1; float fps = 8; bool loop = true; bool defined = false;
        // attack with "sync": "shot": frame `hit` is on screen at the moment of a shot, the frames before it lead up to
        // the next one, those after it follow; `moving`: shown while the object walks too
        bool shot = false; int hit = 0; bool moving = false;
        bool oneSide = false;               // "facings": 1: the same picture from every side, its frames go down the rows, then on to the next column
    };
    bool valid = false;
    std::string sheet;
    render::TextureRef tex;
    int askedW = 0, askedH = 0;             // the frame grid `tex` was asked for with
    bool asleep = false;                    // its sheet has been given back (Rts2DView::forgetObjects): read again when it is drawn
    int frameW = 32, frameH = 32, facings = 1;
    bool mirror = false, team = true, nearest = true;
    Mode mode = Billboard;
    bool rotate = false;                    // ground mode: the quad turns with the object (image top = its facing)
    float anchorX = 0.5f, anchorY = 1.0f;   // pivot in the frame (0..1 from the top-left)
    float width = 1, height = 1;            // world size (cells)
    float offsetRight = 0, offsetFront = 0; // anchor point relative to the object centre (screen right / towards the camera)
    float depthBias = 0;                    // pull towards the camera so terrain does not cut the sprite
    float lift = 0;                         // air units: drawn above the ground, shadow stays
    float corpseTime = 4;                   // seconds the last die frame stays (then fades)
    float cooldown = 1;                     // seconds between shots (first weapon), until two shots have been seen
    // places in the frame, 0..1 from the top left (may lie outside): where shots leave it (per screen direction, from
    // east clockwise: 1, 4, 8, ... sides, each with one or more barrels that shoot in turn), and where hits land
    bool hasMuzzle = false, hasBody = false;
    struct Barrel { render::float2 at{0.5f, 0.5f}; float way = 0; bool aimed = false; };   // `way`: where the barrel points in the drawing (radians on the screen: 0 = right, then down), if `aimed`
    std::vector<std::vector<Barrel>> muzzle;
    render::float2 pivot{0.5f, 0.5f};       // the middle of all muzzles: what a picture that turns is seen to turn round
    render::float2 body;
    float turn = 0;                         // degrees a second the picture turns towards the facing or what it shoots at (0: at once); a shot ends the turn
    float bodySpread = 0;                   // hits of different shooters land up to this far apart (part of the frame)
    float shotArc = 0;                      // height of its projectiles' path, as a part of the path's length
    // "head": a part with a picture of its own that turns and shoots on top of this one (a turret's gun). Its anchor stands at
    // `headAt` of this frame. Only a finished, living object has it: the build and die clips show the whole drawing.
    std::shared_ptr<SpriteLook> head;
    render::float2 headAt{0.5f, 0.5f};
    bool structure = false;
    std::shared_ptr<const render::SpriteDeformation> deformation;
    std::optional<render::mat4> meshFrame;
    SpriteShadowSpec shadow;                // blob / cast shadow, lit (GameSpriteShadow.h)
    Anim anims[kActCount];
    // column and row in the sheet of the frame `k` of a clip, `row` being the side it is seen from
    std::pair<int, int> cell(int act, int k, int row) const {
        if (!anims[act].oneSide) return {anims[act].start + k, row};
        const int rows = mirror ? facings / 2 + 1 : std::max(1, facings);
        return {anims[act].start + k / rows, k % rows};
    }
};

// Two generations can appear together while a sprite disappears. Expire
// samples in packed source order to preserve draw order and the corpse cap.
// SIMD: exempt — ordered identity traversal and sparse structural removals.
// GPU-TWIN: exempt — view-only lifetime decisions before sprite submission.
class SpriteHistory {
public:
    struct Sample { uint16_t type; uint8_t owner; render::float3 pos, facing; bool visible; uint32_t frame; };

    void put(uint64_t key, Sample sample) {
        samples_[key] = sample;
    }

    const Sample* find(uint64_t key) const { return samples_.get(key); }

    // emit(sample) or emit(key, sample) for every object that was not put in this frame
    template<class Emit> void expire(uint32_t frame, Emit emit) {
        // Sort only disappearing identities, never the active sprite batch.
        std::vector<uint64_t> expired;
        for (const auto& [key, sample] : samples_)
            if (sample.frame != frame) expired.push_back(key);
        std::sort(expired.begin(), expired.end());
        for (uint64_t key : expired) {
            if constexpr (std::is_invocable_v<Emit&, uint64_t, const Sample&>) emit(key, samples_.at(key));
            else emit(samples_.at(key));
            samples_.erase(key);
        }
    }

    bool empty() const { return samples_.empty(); }
    void clear() { samples_.clear(); }

    friend void swap(SpriteHistory& a, SpriteHistory& b) noexcept {
        static_assert(std::is_nothrow_swappable_v<decltype(samples_)>);
        using std::swap;
        swap(a.samples_, b.samples_);
    }

private:
    view::SceneRows<Sample> samples_;
};

class Rts2DView {
public:
    class PreparedFrame;
    std::shared_ptr<PreparedFrame> beginFramePreparation();
    void commitFramePreparation(const std::shared_ptr<PreparedFrame>&) noexcept;
    bool collectRetiredFrames(gfx::Device& dev) {
        const bool primary=batch_.collectRetired(dev);
        const bool secondary=secondaryBatch_.collectRetired(dev);
        const bool tiles=tileRetirement_.collect(dev);
        return primary && secondary && tiles;
    }

    // `defaults`: rules/game.json "sprites" block (shadow mode, lit)
    bool init(gfx::Device& dev, const Rules& rules, const std::string& contentBase, const SpriteDefaults& defaults = {}, bool deferTypes = false);
    void loadType(uint16_t type);
    void shutdown(gfx::Device& dev);
    // Retryable recovery for partial initialization or host teardown.
    // Returns false and keeps all GPU resources owned when idle cannot
    // be established; never call shutdown() on an in-flight device.
    bool shutdownAfterGpuIdle(gfx::Device& dev);
    // Used by the owning host to retain failed staged instances until an idle
    // barrier permits teardown. Does not prove that the device is still alive.
    bool ownsGpuResources() const noexcept { return resourceDevice_ != nullptr; }
    bool hasSprite(uint16_t type) const { return type < looks_.size() && looks_[type].valid; }
    const SpriteLook& look(uint16_t type) const { return looks_[type]; }

    // ---- per frame (GameView::draw)
    // `grid`: ground for projected decals (blob shadows, ground-mode sprites); `r`: sun + shadow tier
    void beginFrame(const render::Camera& cam, double time, const render::Renderer3D& r, const MapGrid* grid, float levelHeight);
    // fx: view.entity_fx (sprite width / height scale, lift, opacity, tint, action); null = none
    void addObject(const SceneObject& o, float groundY, const EntityFxValues* fx = nullptr, const std::shared_ptr<const render::SpriteDeformation>* overrideMesh = nullptr);
    // the clip `o` shows, a SpriteAction its look defines: what it does, or what view.entity_fx{action} tells it to (shots come on top)
    static int shownAction(const SpriteLook& L, const SceneObject& o, const EntityFxValues* fx);
    // view.draw_ground{at =}: pictures of a script that stand on the map, each drawn after the sprites farther up the screen than
    // its point and before those nearer (after the objects of the frame: at the very point of one, over it)
    void addStanding(const std::vector<ViewGroundBatch>& batches);
    void endFrame(const MapGrid& grid, const EntityFxStore* fx = nullptr);   // death animations of objects that disappeared; fx->holdCorpses: their last frame stays
    // What has fallen plays its "die" clip where it was drawn last. view.entity_fx keeps its values for a while: an `offset` or
    // `lift` a script gives it only now moves it on from there (whom a blow has killed is thrown back).
    struct Corpse {
        uint16_t type; uint8_t owner; render::float3 pos, facing; double start; uint64_t entity = 0;
        render::float3 had{}, moved{};      // offset and lift when it fell, and how much they have changed since
        void fall(const EntityFxStore* fx);
        render::float3 at(const EntityFxStore* fx);
    };
    // A new match on this view: the objects of the last one are gone, but they did not die. Without this their bodies lay
    // in the first seconds of the new match, and an entity number given out again went on with the old one's shots.
    // The pictures nobody asked for in all of the last match (no object of the kind drawn, no preload, no view.draw_ground{at}) go
    // with the next frame, so a long session holds what two matches need and not every sheet it has ever shown. A kind that comes
    // back reads its sheet again.
    void forgetObjects() {
        seen_.clear(); corpses_.clear(); shots_.clear(); gone_.clear(); turns_.clear();
        textures_.setPeriod(++match_);
    }
    // queues tiles + sprites into the renderer's main pass (`grid` must outlive the frame)
    void submit(render::Renderer3D& r, const MapGrid& grid, float levelHeight);
    // Secondary camera: resubmit the already evaluated sprite queue and
    // uploaded tile mesh. Never beginFrame/addObject/endFrame/refreshTiles.
    // Rebuild per-camera billboards from immutable same-frame sprite packets.
    void submitPrepared(render::Renderer3D& r);

    // world point at the top centre of the drawn sprite (health bars)
    render::float3 barPoint(const SceneObject& o, float groundY) const;
    // ---- shots ("sync": "shot" attack clips, "muzzle" / "body" points)
    void onShot(uint64_t entity, uint64_t target = 0);   // the simulation reported an attack of this object
    // World point of an authored place of the object as drawn last, a little in front of the sprite; the body point is
    // also answered for a second after the object is gone (the blow that killed it). false: none authored / not drawn.
    // `barrel`: one of several by its number (from 0, wraps round); -1: the one the last shot left; kNextBarrel: the one the
    // next shot leaves (for whoever hears of a shot before the frame that draws it).
    // `target` (when drawn): the side is the one towards it, as the shot goes, also while the picture still turns.
    static constexpr int kNextBarrel = -2;
    // `along`: the way that barrel points on the screen, zero where the drawing does not say it
    bool muzzlePoint(uint64_t entity, render::float3& pos, render::float3& facing, int barrel = -1, uint64_t target = 0, render::float3* along = nullptr) const;
    // `attacker`: spreads the points of several attackers over the body ("bodySpread"), always the same for one of them.
    bool bodyPoint(uint64_t entity, uint64_t attacker, render::float3& pos) const;
    // Sheets of sprites and pictures of view.draw_ground{at} that are needed soon (TextureCache::preload). `keep`: with these they are all
    // this match needs, so what earlier ones have left and neither list names goes first, before more is read.
    size_t preload(const std::vector<std::string>& images, const std::vector<std::string>* keep = nullptr);
    bool bodyPointAt(uint16_t type, render::float3 ground, uint64_t attacker, render::float3& pos) const;
    render::float3 screenUp() const { return camUp_; }
    // screen-space hit test against the drawn sprite quad
    bool hit(const render::Camera& cam, const SceneObject& o, float groundY, float sx, float sy, float w, float h) const;

    // ---- tiles (GameTileView.cpp)
    void setTiles(const Json& tiles);             // map "tiles" block (null: no tile map)
    bool hasTiles() const { return tileset_ != nullptr; }
    // Geometry-only GameView still executes the sprite owner at frame end.
    // Neither an empty live actor list nor absence of a tileset is enough:
    // queued sprites and retained corpse/tile geometry also must be absent.
    bool sunVsmEmptySource() const {
        return !hasTiles()&&!tileMesh_.vb.valid()&&seen_.empty()&&corpses_.empty()&&
            preparedSprites_.empty()&&batch_.size()==0&&batch_.casterCount()==0;
    }
    render::GpuOwnedMemoryStats ownedGpuMemoryStats(const gfx::Device& dev) const {
        render::GpuOwnedMemoryCounter c(dev);
        c.buffer(tileMesh_.vb);
        auto total=c.stats(),batch=batch_.ownedGpuMemoryStats(),cache=textures_.ownedGpuMemoryStats();
        const auto add=[&](const render::GpuOwnedMemoryStats& v) {
            total.textureKnownBytes=render::GpuOwnedMemoryCounter::saturatingAdd(total.textureKnownBytes,v.textureKnownBytes);
            total.bufferKnownBytes=render::GpuOwnedMemoryCounter::saturatingAdd(total.bufferKnownBytes,v.bufferKnownBytes);
            total.textures+=v.textures;total.buffers+=v.buffers;
            total.unknownTextures+=v.unknownTextures;total.unknownBuffers+=v.unknownBuffers;
            total.multiVersionBuffers+=v.multiVersionBuffers;
        };
        add(batch);add(cache);return total;
    }
    void buildTiles(gfx::Device& dev, const MapGrid& grid, float levelHeight);
    void refreshTiles(gfx::Device& dev, const MapGrid& grid, float levelHeight); // depleted fields

private:
    struct PreparedSprite {
        // Borrowed from the fixed-size looks_ table, never from a local scaled copy.
        // Valid until the next shutdown/init; captures are consumed in this frame.
        const SpriteLook* look = nullptr;
        float width = 1, height = 1, lift = 0;
        render::float3 ground, facing;
        int action = 0;
        double startTime = 0;
        uint32_t team = 0, tint = 0;
        bool corpse = false;
        float fade = 1, hp = 1;
        std::shared_ptr<const render::SpriteDeformation> deformation;
        std::optional<render::mat4> meshFrame;
        const SpriteLook* body = nullptr;       // a "head": the look it stands on, as wide, high and far up as drawn
        float bodyWidth = 1, bodyHeight = 1, bodyLift = 0;
    };
    struct Shot { double time; float period; uint32_t count; uint64_t target; };   // last shot, the measured time between shots, shots so far, who was shot at
    struct Gone { uint16_t type; render::float3 pos; double time; };
    struct Turn { float angle, want, told; double time, shot; };   // radians: the way a turning picture ("turn") is drawn, the one it turns to, the simulation's; when it was drawn, the last shot it was turned for
    void loadLook(SpriteLook& L, const UnitType& t, const Json& s);
    render::float3 turnedFacing(const SpriteLook& L, uint64_t entity, const SpriteHistory::Sample& s);
    bool wayTo(const SpriteHistory::Sample& s, uint64_t target, render::float3& way) const;
    void emit(const SpriteLook& L, render::float3 ground, render::float3 facing, int act, double t0, uint32_t team, uint32_t tint, bool loopHold, float fade, const SpriteLook* sourceLook, float hp,
              const SpriteLook* body = nullptr, const SpriteLook* sourceBody = nullptr);
    void emitHead(const SpriteLook& L, const SpriteLook& drawn, uint64_t entity, render::float3 ground, render::float3 facing, uint32_t team, uint32_t tint, float fade, float hp);
    void corners(const SpriteLook& L, render::float3 ground, render::float3 (&c)[4], float& sortKey) const;
    int facingIndex(const SpriteLook& L, render::float3 facing, bool& flip) const;
    // Frame of a shot-synced attack clip now; -1: between two shots (rest)
    int shotFrame(const SpriteLook& L, uint64_t entity) const;
    render::float3 framePoint(const SpriteLook& L, render::float3 ground, render::float2 at) const;
    float groundAt(float x, float z) const;   // the ground decals are cut from (surface_)
    // projected decal: the rect origin + [0,lenU] * aU + [0,lenV] * aV (XZ) cut from the ground
    void decal(const render::TextureRef& tex, render::float4 uv, render::float3 origin, render::float3 aU, float lenU, render::float3 aV, float lenV,
               uint32_t color, uint32_t team, int layer, float key, uint32_t flags);
    void decalShape(const render::TextureRef& tex, render::float4 uv, render::float3 origin, render::float3 aU, float lenU, render::float3 aV, float lenV,
               uint32_t color, uint32_t team, int layer, float key, uint32_t flags);

    bool preparingFrame_=false, frameTilesReplaced_=false, preparedGpuFrame_=false;
    render::NativePresentationRetirement tileRetirement_;
    std::string base_;
    render::TextureCache textures_;
    render::SpriteBatch batch_;
    render::SpriteBatch secondaryBatch_;
    render::SpriteBatch* emittingBatch_ = nullptr;
    std::vector<PreparedSprite> preparedSprites_;
    bool replayingPrepared_ = false;
    float haze_ = 0;                         // while emit() draws moving air in the shape of the sprite (addObject): how strong
    render::float4 outline_{0, 0, 0, 0};   // while emit() draws an outline (addObject): its colour and width in world units
    // Reuse the most recent secondary geometry when another camera differs
    // only by translation/projection. The last renderer still supplies its
    // own view-projection, light map, and post-processing.
    bool secondaryGeometryValid_ = false;
    render::float3 secondaryRight_{}, secondaryUp_{}, secondaryFwd_{};
    render::float3 secondaryGroundRight_{}, secondaryGroundFront_{}, secondaryCasterRight_{};
    render::ShadowQuality secondaryQuality_ = render::ShadowQuality::Off;
    render::TextureRef shadowTex_, whiteTex_;
    std::vector<SpriteLook> looks_;
    std::vector<bool> loadedTypes_;
    uint32_t match_ = 1, swept_ = 1;       // the match on this view (forgetObjects), the one whose beginning has given pictures back
    std::vector<uint32_t> usedIn_;         // by type: the last match that drew it
    void use(uint16_t type);               // marks it, and wakes a look whose sheet has been given back
    void sweepPictures(uint32_t since);    // gives back what no match from this one on has asked for
    const Rules* rules_ = nullptr;
    // Borrowed GPU device identity, retained through failed init for later recovery.
    gfx::Device* resourceDevice_ = nullptr;
    bool ready_ = false;

    render::Camera cam_;
    render::float3 camRight_, camUp_, camFwd_, groundRight_, groundFront_;
    double time_ = 0;
    uint32_t frame_ = 0;
    SpriteDefaults defaults_;
    render::ShadowQuality quality_ = render::ShadowQuality::Off;
    render::float3 casterRight_;            // caster quad axis this frame (GameSpriteShadow casterRight)
    GroundSurface surface_;
    std::vector<render::float3> surfTris_;
    double cpuMs_ = 0;                      // AIVERSE_SPRITE_STATS
    std::vector<std::string> warnedImages_; // pictures of addStanding that could not be read, said once
    SpriteHistory seen_;
    view::SceneRows<Shot> shots_;
    view::SceneRows<Turn> turns_;
    view::SceneRows<Gone> gone_;
    std::vector<Corpse> corpses_;

    // tiles
    std::unique_ptr<Tileset> tileset_;
    std::string tilesetPath_;
    Json tilesJson_;
    TileLayer layer_;
    render::TextureRef atlas_;
    render::SpriteMesh tileMesh_;
    std::vector<uint32_t> fieldCells_;     // cells of field terrains (watched for depletion)
    std::vector<uint8_t> fieldState_;
    int depletedOf(int terrain) const;
};

} // namespace aiverse::game
