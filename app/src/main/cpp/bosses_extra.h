#pragma once

#include "boss.h"
#include <memory>

namespace gd {

// =========================================================================
// BOSS #2: 幽丝剑姬 · VESPERA (Silksong Hornet x Mantis Lords Duel!)
// =========================================================================
struct SilkPhantom {
    Vec2 start{0.0f, 0.0f};
    Vec2 end{0.0f, 0.0f};
    Vec2 cur{0.0f, 0.0f};
    float warnTimer = 0.48f;
    float dashTimer = 0.24f;
    bool dashing = false;
    bool alive = true;
};

class BossVespera final : public IBoss {
public:
    void reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float floorY);

    int kind() const override { return 2; }
    const char* displayName() const override { return "幽丝剑姬 · VESPERA"; }
    MusicMood battleMusicMood() const override { return MusicMood::DuelBoss; }
    bool shouldWakeUp(Vec2 playerPos, int roomRows, bool pantheonActive) const override {
        return playerPos.y < (roomRows - 3) * kTileSize - 8.0f || pantheonActive;
    }

    void wakeUp(const BossCallbacks& cb) override;
    void update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) override;
    void render(Renderer& r, float timeSec) const override;

    bool takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) override;
    bool checkPlayerHit(const Rect& playerRect, Vec2& outHazardPos,
                        int& outDamage, bool& outAllowSharpShadow) const override;

    bool isActive() const override { return active_ && state_ != State::Defeated; }
    bool isDefeated() const override { return state_ == State::Defeated; }
    bool isDying() const override { return state_ == State::Dying; }
    bool isStaggered() const override { return state_ == State::Staggered; }
    Rect bodyBounds() const override { return {pos_.x - 22.0f, pos_.y - 30.0f, 44.0f, 60.0f}; }
    Vec2 pos() const override { return pos_; }
    int hp() const override { return hp_; }
    int maxHp() const override { return maxHp_; }
    int phase() const override { return phase_; }

private:
    enum class State : int {
        Dormant = 0,
        Intro,
        Idle,
        TelegraphLunge,
        Lunging,
        JumpBack,
        TelegraphDive,
        Diving,
        TelegraphStorm,
        SilkStorm,
        ThrowNeedle,
        PhantomCross,
        PhaseShift,
        Staggered,
        Dying,
        Defeated
    };

    void chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb);

    bool active_ = false;
    State state_ = State::Dormant;
    Vec2 pos_{800.0f, 420.0f};
    Vec2 vel_{0.0f, 0.0f};
    Vec2 diveTarget_{400.0f, 420.0f};
    float arenaL_ = 64.0f;
    float arenaR_ = 1152.0f;
    float floorY_ = 480.0f;

    int hp_ = 120;
    int maxHp_ = 120;
    int staggerAccum_ = 0;
    int phase_ = 1;
    int facing_ = -1;
    int cycle_ = 0;
    float timer_ = 0.0f;
    float hurtFlash_ = 0.0f;

    // Boomerang silk needle
    bool needleActive_ = false;
    bool needleReturning_ = false;
    Vec2 needlePos_{0.0f, 0.0f};
    float needleDir_ = -1.0f;
    float stormRadius_ = 0.0f;

    std::vector<SilkPhantom> phantoms_;
    Rng rng_;
};

// =========================================================================
// TRUE BOSS #3: 耀日古灵 · SOLARIA (Hollow Knight Radiance Aerial Finale!)
// =========================================================================
struct RadiantSword {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float angle = kPi * 0.5f;
    float warnTimer = 0.65f;
    float life = 2.4f;
    bool launched = false;
    bool alive = true;
};

struct SunBeam {
    Vec2 origin{0.0f, 0.0f};
    float angle = 0.0f;
    float warnTimer = 0.62f;
    float activeTimer = 0.38f;
    bool firing = false;
    bool alive = true;
};

class BossSolaria final : public IBoss {
public:
    void reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float topY, float floorY);

    int kind() const override { return 3; }
    const char* displayName() const override { return "耀日古灵 · SOLARIA"; }
    MusicMood battleMusicMood() const override { return MusicMood::RadiantBoss; }
    bool shouldWakeUp(Vec2 playerPos, int roomRows, bool pantheonActive) const override {
        return playerPos.y < (roomRows - 3) * kTileSize - 8.0f || pantheonActive;
    }

    void wakeUp(const BossCallbacks& cb) override;
    void update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) override;
    void render(Renderer& r, float timeSec) const override;

    bool takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) override;
    bool checkPlayerHit(const Rect& playerRect, Vec2& outHazardPos,
                        int& outDamage, bool& outAllowSharpShadow) const override;

    bool isActive() const override { return active_ && state_ != State::Defeated; }
    bool isDefeated() const override { return state_ == State::Defeated; }
    bool isDying() const override { return state_ == State::Dying; }
    bool isStaggered() const override { return state_ == State::Staggered; }
    Rect bodyBounds() const override { return {pos_.x - 34.0f, pos_.y - 38.0f, 68.0f, 76.0f}; }
    Vec2 pos() const override { return pos_; }
    int hp() const override { return hp_; }
    int maxHp() const override { return maxHp_; }
    int phase() const override { return phase_; }

private:
    enum class State : int {
        Dormant = 0,
        Intro,
        HoverIdle,
        TeleportFade,
        SwordRain,
        SpearWall,
        SunburstVolley,
        SolarOrbs,
        PhaseShift,
        Staggered,
        Dying,
        Defeated
    };

    void chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb);
    void spawnBeamVolley(float angleOffset, const BossCallbacks& cb);

    bool active_ = false;
    State state_ = State::Dormant;
    Vec2 pos_{640.0f, 220.0f};
    Vec2 nextTeleportPos_{640.0f, 220.0f};
    float arenaL_ = 64.0f;
    float arenaR_ = 1200.0f;
    float topY_ = 64.0f;
    float floorY_ = 512.0f;

    int hp_ = 150;
    int maxHp_ = 150;
    int staggerAccum_ = 0;
    int phase_ = 1;
    int cycle_ = 0;
    int volleyStep_ = 0;
    float timer_ = 0.0f;
    float hurtFlash_ = 0.0f;
    float fadeAlpha_ = 1.0f;

    std::vector<RadiantSword> swords_;
    std::vector<SunBeam> beams_;
    Rng rng_;
};

// Factory for polymorphic room Boss instantiation
std::unique_ptr<IBoss> createBossForRoom(int bossKind, Vec2 spawnPos,
                                         float arenaLeft, float arenaRight,
                                         float topY, float floorY);

} // namespace gd
