// Render-only hero presentation for top-down games (docs/direct-control.md § Network): visual prediction of the local hero
// beyond the lockstep input delay, and blending of rollback corrections. Floats only; nothing here feeds the sim.
//
// Prediction. The stick reaches the simulation at the next tick plus the session's input delay, and the drawn state is
// a tick old on top of that. The local hero is drawn as if it answered at once: every frame the drawn offset grows by
// what the stick asks now and shrinks by what the simulation, by its own rule of acceleration, does with the older
// stick states it is executing just now. The sum moves with the stick alone: it starts, stops and turns the frame the
// stick does, and the late start, the ticks and the speeding up of the sim cancel out. Whatever else moves the hero
// (a blow, a slope, a slowdown) stays in his position and is seen at once. Rounding of input to ticks leaves a small
// remainder, so the offset drifts slowly to the usual one (velocity x lead), to zero when he rests.
// The offset slides along walls (a `passable(x, z)` callback: never drawn inside one), is limited to `maxOffset`; the
// stick is eased with a short half-life. Other heroes are drawn where the sim has them (their input is predicted by the
// rollback session already).
//
// Corrections. RollbackSession::setRollbackHook calls the host right before a rollback and right after the
// re-simulation, at the same tick: record positions in both (before / after) and the difference goes to
// net::CorrectionSmoother, whose offset decays with a half-life (large jumps such as respawns or escapes snap).
#pragma once
#include "../SceneHistory.h"
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <utility>
#include "../../net/Smoothing.h"

namespace aiverse::game {

struct DirectControlPredictionConfig {
    bool enabled = true;           // game.json directControl.prediction.enabled
    float maxLead = 0.3f;          // seconds of flight he is drawn ahead at most
    float maxOffset = 3.0f;        // world units
    float easeHalfLifeMs = 35.0f;  // his drawn velocity follows the stick with this half-life
    float correctionHalfLifeMs = 50.0f;   // rollback correction blending (net::CorrectionSmoother)
    float snapDistance = 4.0f;
};

class DirectControlPrediction {
public:
    using Positions = view::SceneRows<std::pair<float, float>, true>;   // id -> (x, z)
    explicit DirectControlPrediction(DirectControlPredictionConfig c = {}) { configure(c); }
    void configure(const DirectControlPredictionConfig& c) {
        cfg_ = c;
        smoother_ = net::CorrectionSmoother({c.correctionHalfLifeMs, c.snapDistance});
        reset();
    }
    const DirectControlPredictionConfig& config() const { return cfg_; }
    void reset() { sent_.clear(); px_ = pz_ = ex_ = ez_ = sx_ = sz_ = 0; seen_ = 1; drawn_ = 0; vx_ = vz_ = 0; smoother_.clear(); before_.clear(); }

    // Rollback hook halves (positions of every hero / squad member, read from the sim at the same tick).
    void beforeRollback(Positions pos) { before_ = std::move(pos); }
    void afterRollback(const Positions& pos) {
        for (const auto& [id, p0] : before_) {
            const auto* after = pos.get(id);
            if (!after) continue;
            const float dx = p0.first - after->first, dz = p0.second - after->second;
            if (dx * dx + dz * dz > 1e-8f) smoother_.correct(id, dx, dz);
        }
        before_.clear();
    }

    struct Frame {
        float dt = 0;                       // seconds of match time (0 while it stands)
        float wishX = 0, wishZ = 0;         // velocity (units / s) the stick asks of the hero now; 0 when he cannot move
        uint32_t sentTick = 0;              // sim tick when the stick of this frame was handed over
        uint32_t drawnTick = 0;             // sim tick now: the picture is between the one before and this one
        float alpha = 1;                    // and this far on the way (0..1)
        uint32_t delayTicks = 0, tickRate = 20;
        bool held = false;                  // the last tick moved nobody (slowed match time)
        float accel = 0, decel = 0;         // directControl.move, units / s^2; 0 = at once
        bool haveHero = false;
        float heroX = 0, heroZ = 0;         // his drawn (interpolated) sim position
        float radius = 0;                   // how far his body reaches ahead of it (walls)
    };
    // Once per rendered frame. passable: the map test for walls.
    void frame(const Frame& f, const std::function<bool(float, float)>& passable) {
        smoother_.advance(f.dt * 1000.0f);
        if (cfg_.enabled && f.haveHero) {
            if (sent_.empty() || sent_.back().tick != f.sentTick) sent_.push_back({f.sentTick, f.wishX, f.wishZ});
            else sent_.back() = {f.sentTick, f.wishX, f.wishZ};     // the last stick of a tick is the one it executes
            if (drawn_ > f.drawnTick || f.drawnTick - drawn_ > 40) drawn_ = f.drawnTick;   // the first frame, a jump
            const float step = 1.0f / float(f.tickRate ? f.tickRate : 1);
            for (; drawn_ < f.drawnTick; ++drawn_) {     // what the sim did in each new tick with the stick it had
                px_ -= sx_ * (1 - seen_); pz_ -= sz_ * (1 - seen_);     // the rest of the tick before has been drawn
                sx_ = sz_ = 0; seen_ = 0;
                if (f.held) continue;
                const uint32_t from = drawn_ >= f.delayTicks ? drawn_ - f.delayTicks : 0;
                while (sent_.size() > 1 && sent_[1].tick <= from) sent_.pop_front();
                const Sent& c = sent_.front();
                const bool any = c.tick <= from;
                const float wx = any ? c.vx : 0, wz = any ? c.vz : 0, dx = wx - ex_, dz = wz - ez_;
                const float rate = wx * wx + wz * wz >= ex_ * ex_ + ez_ * ez_ && wx * ex_ + wz * ez_ >= 0 ? f.accel : f.decel;
                const float need = std::sqrt(dx * dx + dz * dz), can = rate * step;
                if (rate <= 0 || need <= can) { ex_ = wx; ez_ = wz; }
                else { ex_ += dx * can / need; ez_ += dz * can / need; }
                sx_ = ex_ * step; sz_ = ez_ * step;
            }
            px_ -= sx_ * (f.alpha - seen_); pz_ -= sz_ * (f.alpha - seen_); seen_ = f.alpha;
            const float half = cfg_.easeHalfLifeMs * 0.001f;
            const float e = half > 0 ? 1.0f - std::exp2(-f.dt / half) : 1.0f;
            vx_ += (f.wishX - vx_) * e; vz_ += (f.wishZ - vz_) * e;
            px_ += vx_ * f.dt; pz_ += vz_ * f.dt;
            const bool rests = f.wishX == 0 && f.wishZ == 0;
            const float speed = std::sqrt(f.wishX * f.wishX + f.wishZ * f.wishZ);
            const float usual = (float(f.delayTicks) + 0.5f) * step + (f.accel > 0 ? 0.5f * speed / f.accel : 0) - half / 0.6931f;
            const float lead = std::fmax(0.0f, std::fmin(usual, cfg_.maxLead));
            const float back = 1.0f - std::exp2(-f.dt / (rests ? 0.3f : 0.8f));
            px_ += (f.wishX * lead - px_) * back; pz_ += (f.wishZ * lead - pz_) * back;
            const float len = std::sqrt(px_ * px_ + pz_ * pz_);
            if (len > cfg_.maxOffset && len > 0) { px_ *= cfg_.maxOffset / len; pz_ *= cfg_.maxOffset / len; }
            // walls: walk the offset in short steps, each axis on its own, so the hero slides along a wall the way the
            // sim moves him and comes to rest at it without a leap
            if (passable) {
                constexpr int kSteps = 16;
                const float sx = px_ / kSteps, sz = pz_ / kSteps;
                const float rx = sx > 0 ? f.radius : -f.radius, rz = sz > 0 ? f.radius : -f.radius;
                float x = 0, z = 0;
                bool goX = sx != 0, goZ = sz != 0;
                for (int i = 0; i < kSteps && (goX || goZ); ++i) {
                    if (goX && (goX = passable(f.heroX + x + sx + rx, f.heroZ + z))) x += sx;
                    if (goZ && (goZ = passable(f.heroX + x, f.heroZ + z + sz + rz))) z += sz;
                }
                for (float k = 0.5f; k > 0.05f; k *= 0.5f) {     // the last step up to the wall
                    if (!goX && sx != 0 && passable(f.heroX + x + sx * k + rx, f.heroZ + z)) x += sx * k;
                    if (!goZ && sz != 0 && passable(f.heroX + x, f.heroZ + z + sz * k + rz)) z += sz * k;
                }
                px_ = x; pz_ = z;
            }
        } else { sent_.clear(); px_ = pz_ = ex_ = ez_ = sx_ = sz_ = vx_ = vz_ = 0; seen_ = f.alpha; drawn_ = f.drawnTick; }
    }

    // Draw offset of an object: rollback smoothing for everyone (by id), plus the prediction for the local hero.
    void offset(uint64_t id, bool localHero, float& dx, float& dz) const {
        smoother_.offset(id, dx, dz);
        if (localHero) { dx += px_; dz += pz_; }
    }
    void predicted(float& dx, float& dz) const { dx = px_; dz = pz_; }
    size_t corrections() const { return smoother_.active(); }

private:
    struct Sent { uint32_t tick; float vx, vz; };
    DirectControlPredictionConfig cfg_;
    net::CorrectionSmoother smoother_;
    std::deque<Sent> sent_;          // the last stick of every tick on its way
    float px_ = 0, pz_ = 0;          // the offset
    float vx_ = 0, vz_ = 0;          // the velocity of the stick, eased
    float ex_ = 0, ez_ = 0;          // the velocity the sim has now by the stick alone
    float sx_ = 0, sz_ = 0;          // its way in the tick that is drawn now, and the part of it drawn so far
    float seen_ = 1;
    uint32_t drawn_ = 0;
    Positions before_;
};

} // namespace aiverse::game
