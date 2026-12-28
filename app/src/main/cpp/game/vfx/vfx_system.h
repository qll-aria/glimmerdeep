#pragma once

#include "../../entities.h"
#include "../../level.h"
#include "../../yimu_anim_data.h"
#include "../../engine/physics/physics_world.h"
#include <vector>

namespace gd {

// =========================================================================
// MODULAR WORLD VFX & SCREEN FEEDBACK SYSTEM
// Owns all transient visual bursts, particles, bouncing debris, shockwaves,
// afterimages, floating combat numbers, screen shake, fade & hurt flash.
// =========================================================================
struct WorldVfxBurst {
    YimuVfxId id = YimuVfxId::HitSpark0;
    Vec2 pos{0.0f, 0.0f};
    float w = 48.0f;
    float h = 48.0f;
    float rot = 0.0f;
    float life = 0.22f;
    float maxLife = 0.22f;
    bool flipX = false;
    bool additive = false;
    int palette = 0;
    Color color{1.0f, 1.0f, 1.0f, 1.0f};
};

class VfxSystem {
public:
    void clearRoom();
    void tickScreenTimers(float dt);
    void update(float dt, const PhysicsWorld& physics, RoomData& room,
                Vec2 playerPos, float playerHalfH, float globalTime);

    void spawnParticle(Vec2 pos, Vec2 vel, float size, float life, Color col, float grav = 0.0f);
    void spawnBurst(Rng& rng, Vec2 pos, int count, float minSpd, float maxSpd, Color col, float grav = 220.0f);
    void spawnRing(Vec2 pos, float maxR, float life, Color col);
    void spawnDebrisBurst(Rng& rng, Vec2 pos, int count, Vec2 biasDir,
                          Color bodyCol, Color trimCol, float speedScale = 1.0f);
    void spawnVfxBurst(YimuVfxId id, Vec2 pos, float height, float life, float rot,
                       Color col = {1.f, 1.f, 1.f, 1.f}, bool flipX = false, bool additive = false, int palette = 0);
    void spawnAfterimage(const Afterimage& img);
    void spawnDamageNum(Rng& rng, Vec2 worldPos, int dmg, bool crit, const char* suffix = "");
    void spawnInternalNum(Rng& rng, Vec2 worldPos, int amount);

    void addShake(float duration, float intensity);
    Vec2 sampleShakeOffset(Rng& rng) const;

    // Public read/write screen effect scalars
    float shakeTimer = 0.0f;
    float shakeIntensity = 0.0f;
    float fadeAlpha = 0.0f;
    float hurtFlash = 0.0f;

    std::vector<Particle> particles;
    std::vector<Afterimage> afterimages;
    std::vector<Shockwave> shockwaves;
    std::vector<DebrisChunk> debris;
    std::vector<WorldVfxBurst> vfxBursts;
    std::vector<FloatingNumber> floatingNums;
};

} // namespace gd
