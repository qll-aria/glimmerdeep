#pragma once

#include "math_types.h"
#include "entities.h"
#include "audio.h"
#include "renderer.h"
#include "engine/physics/physics_world.h"
#include <vector>

namespace gd {

struct BossShockwave {
    Vec2 pos{0.0f, 0.0f};
    float vx = 0.0f;
    float w = 24.0f;
    float h = 38.0f;
    float life = 2.0f;
    bool alive = true;
};

struct FallingCrystal {
    float x = 0.0f;
    float y = 0.0f;
    float targetFloorY = 440.0f;
    float warnTimer = 0.72f;
    float vy = 0.0f;
    bool falling = false;
    bool alive = true;
};

struct CorruptionSpike {
    float x = 0.0f;
    float floorY = 440.0f;
    float warnTimer = 0.70f;
    float activeTimer = 0.95f;
    float height = 56.0f;
    bool active = false;
    bool alive = true;
};

enum class BossState : int {
    Dormant = 0,
    IntroRoar,
    Idle,
    TelegraphCharge,
    Charging,
    WallStun,
    TelegraphCrystal,
    TelegraphLeap,
    Leaping,
    HoverOrbs,
    PhaseShift,
    Staggered,
    Dying,
    Defeated
};

// =========================================================================
// BOSS PROJECTILE & BOLT COLLISION CONTRACT (D — unified & anti-degeneracy)
// 1) Regular thrown projectiles MUST be fired via `cb.spawnProjectile` below.
//    They enter Game::combat_.projectiles and are stepped by Game::updateProjectiles,
//    which already runs continuous anti-tunneling DDA raycasts against
//    CollisionLayer::kProjectileSolid (stops on walls, dissipates enemy shots,
//    supports parry/reflection). Zero duplicate wall-check code needed per Boss.
// 2) Arena-mechanic hazards owned inside Boss subclasses (shockwaves, falling crystals,
//    floor spikes, Vespera's returning silk needle, Solaria's vertical sword rain,
//    horizontal SpearWall gap-rows and fixed-length sunburst beams) are INTENTIONALLY
//    designed to traverse the arena, ignore cover, or persist for their duration.
//    Do NOT add "wall-hit despawn" to those arena mechanics — doing so breaks core
//    boss patterns (e.g. letting players destroy SpearWall by standing behind a block
//    instead of dodging through the gap row).
// 3) For FUTURE boss-owned free-flying bolts that SHOULD collide with walls (e.g. aimed
//    bounce bolts or high-speed custom beams moved manually inside a Boss subclass),
//    use stepContinuousBolt() below so they share the exact same PhysicsWorld continuous
//    raycast anti-tunneling semantics without touching Game internals.
// =========================================================================
inline bool stepContinuousBolt(const PhysicsWorld& physics, Vec2& pos, const Vec2& stepDelta,
                               uint32_t mask = CollisionLayer::kProjectileSolid) {
    float stepLen = stepDelta.len();
    if (stepLen <= 1e-4f) return false;
    RaycastHit hit = physics.raycast(pos, stepDelta / stepLen, stepLen, mask);
    if (hit.hit) {
        pos = hit.point;
        return true;
    }
    pos = pos + stepDelta;
    return false;
}

struct BossCallbacks {
    void (*playSfx)(void* ctx, int sfxId, float pan, float gain) = nullptr;
    void (*haptics)(void* ctx, int ms, int amp) = nullptr;
    void (*shake)(void* ctx, float intensity) = nullptr;
    void (*spawnParticle)(void* ctx, Vec2 pos, Vec2 vel, float size, float life, Color col, float grav) = nullptr;
    void (*spawnRing)(void* ctx, Vec2 pos, float maxR, float life, Color col) = nullptr;
    // Preferred entry for all boss projectiles: continuous raycast wall collision + parry + dissipation.
    void (*spawnProjectile)(void* ctx, Vec2 pos, Vec2 vel, bool parryable, Color col) = nullptr;
    void* ctx = nullptr;
};

// =========================================================================
// UNIFIED POLYMORPHIC BOSS INTERFACE (Extensible for Boss #4, #5, #6+!)
// Eliminates all bossKind == 1/2/3 switches across Game core, combat & HUD.
// =========================================================================
class IBoss {
public:
    virtual ~IBoss() = default;

    virtual int kind() const = 0;
    virtual const char* displayName() const = 0;
    virtual MusicMood battleMusicMood() const = 0;
    virtual bool shouldWakeUp(Vec2 playerPos, int roomRows, bool pantheonActive) const = 0;

    virtual void wakeUp(const BossCallbacks& cb) = 0;
    virtual void update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) = 0;
    virtual void render(Renderer& r, float timeSec) const = 0;

    // parryStagger: true ONLY for reflected Parry/Bash hits (instant stagger reward); heavy skills build poise via dmg instead.
    virtual bool takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) = 0;
    virtual bool checkPlayerHit(const Rect& playerRect, Vec2& outHazardPos,
                                int& outDamage, bool& outAllowSharpShadow) const = 0;

    virtual bool isActive() const = 0;
    virtual bool isDefeated() const = 0;
    virtual bool isDying() const = 0;
    virtual bool isStaggered() const = 0;
    virtual Rect bodyBounds() const = 0;
    virtual Vec2 pos() const = 0;
    virtual int hp() const = 0;
    virtual int maxHp() const = 0;
    virtual int phase() const = 0;
};

// =========================================================================
// BOSS #1: 蚀根圣甲 · BLIGHTHORN
// =========================================================================
class BossBlighthorn final : public IBoss {
public:
    void reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float floorY);

    int kind() const override { return 1; }
    const char* displayName() const override { return "蚀根圣甲 · BLIGHTHORN"; }
    MusicMood battleMusicMood() const override { return MusicMood::Boss; }
    bool shouldWakeUp(Vec2 playerPos, int /*roomRows*/, bool pantheonActive) const override {
        return playerPos.x > kTileSize * 6.0f || pantheonActive;
    }

    void wakeUp(const BossCallbacks& cb) override;
    void update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) override;
    void render(Renderer& r, float timeSec) const override;

    bool takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) override;
    bool checkPlayerHit(const Rect& playerRect, Vec2& outHazardPos,
                        int& outDamage, bool& outAllowSharpShadow) const override;

    bool isActive() const override { return active_ && state_ != BossState::Defeated; }
    bool isDefeated() const override { return state_ == BossState::Defeated; }
    bool isDying() const override { return state_ == BossState::Dying; }
    bool isStaggered() const override { return state_ == BossState::Staggered; }
    Rect bodyBounds() const override { return {pos_.x - w_ * 0.5f, pos_.y - h_ * 0.5f, w_, h_}; }
    Vec2 pos() const override { return pos_; }
    int hp() const override { return hp_; }
    int maxHp() const override { return maxHp_; }
    int phase() const override { return phase_; }

private:
    bool isHeavyBodyAttack() const { return state_ == BossState::Charging; }
    bool canHurtPlayer() const;
    void chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb);

    bool active_ = false;
    BossState state_ = BossState::Dormant;
    Vec2 pos_{640.0f, 360.0f};
    Vec2 vel_{0.0f, 0.0f};
    float w_ = 78.0f;
    float h_ = 64.0f;
    float arenaL_ = 64.0f;
    float arenaR_ = 1152.0f;
    float floorY_ = 480.0f;

    int hp_ = 95;
    int maxHp_ = 95;
    int staggerAccum_ = 0;
    int phase_ = 1;
    int facing_ = -1;
    int chargeRepeatsLeft_ = 0;
    int attackCycle_ = 0;
    float timer_ = 0.0f;
    float hurtFlash_ = 0.0f;
    float animTime_ = 0.0f;
    float leapTargetX_ = 640.0f;
    Vec2 hoverTarget_{600.0f, 220.0f};
    int orbsFired_ = 0;

    std::vector<BossShockwave> shockwaves_;
    std::vector<FallingCrystal> crystals_;
    std::vector<CorruptionSpike> spikes_;
    Rng rng_;
};

} // namespace gd
