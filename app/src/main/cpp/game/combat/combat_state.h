#pragma once

#include "../../entities.h"
#include "../../level.h"
#include <algorithm>
#include <vector>

namespace gd {

// =========================================================================
// SILKSONG-STYLE SKILL RUNTIME, BATTLE ARENA GAUNTLET & COMBAT STATE
// Cleanly extracts all 18 skills' transient state, arenas, enemies & shots
// out of the Game coordinator!
// =========================================================================
struct SkillRuntime {
    float slotCooldown[3] = {0.0f, 0.0f, 0.0f};
    float slotDenyFlash[3] = {0.0f, 0.0f, 0.0f};
    float skillSoulFailFlash = 0.0f;

    // Silk Crest (织丝) active effects + pure visual choreography
    float threadStormTimer = 0.0f;
    float threadStormTick = 0.0f;
    std::vector<SilkCut> silkCuts;
    SilkSnareTrap snareTrap{};
    float flurryTimer = 0.0f;
    float flurryTick = 0.0f;
    int flurryHitsLeft = 0;
    int flurryFacing = 1;
    Vec2 flurryOrigin{0.0f, 0.0f};
    std::vector<FlurryCutVisual> flurryVisuals;
    std::vector<SnareBindVisual> snareBinds;
    std::vector<StepTrailPoint> stepTrailPts;
    float stepTrailTimer = 0.0f;
    float crossFxTimer = 0.0f;
    Vec2 crossFxOrigin{0.0f, 0.0f};
    Vec2 crossFxEnd{0.0f, 0.0f};

    // Aegis Crest (玄罡) active effects + pure visual choreography (Nine Sols Taopunk)
    struct ClearedProjVisual {
        Vec2 pos{0.0f, 0.0f};
        float timer = 0.0f;
    };
    struct AegisVfxState {
        float impactTimer = 0.0f;
        float impactMaxTimer = 0.055f;
        Vec2 impactPos{0.0f, 0.0f};
        Color impactTint{0.95f, 0.20f, 0.16f, 1.0f};
        float heroFlashTimer = 0.0f;
        float heroFlashMax = 0.055f;
        float parrySuccessTimer = 0.0f;
        Vec2 parrySuccessPos{0.0f, 0.0f};
        float talismanStickAge = 0.0f;
        Vec2 talismanHandPos{0.0f, 0.0f};
        float talismanDetTimer = 0.0f;
        Vec2 talismanDetPos{0.0f, 0.0f};
        float slamGroundTimer = 0.0f;
        Vec2 slamGroundPos{0.0f, 0.0f};
        float slamAirImpactTimer = 0.0f;
        Vec2 slamAirImpactPos{0.0f, 0.0f};
        float unboundedTimer = 0.0f;
        Vec2 unboundedPos{0.0f, 0.0f};
        float vajraCastAge = 0.0f;
        float vajraBreakTimer = 0.0f;
        Vec2 vajraBreakPos{0.0f, 0.0f};
        float mountainLaunchTimer = 0.0f;
        Vec2 mountainLaunchPos{0.0f, 0.0f};
        float mountainEndTimer = 0.0f;
        Vec2 mountainEndPos{0.0f, 0.0f};
        std::vector<ClearedProjVisual> clearedProjs;

        void triggerImpact(Vec2 pos, float dur, const Color& tint, float heroFlashDur = 0.0f) {
            impactPos = pos;
            impactTimer = impactMaxTimer = dur;
            impactTint = tint;
            if (heroFlashDur > 0.0f) {
                heroFlashTimer = heroFlashMax = heroFlashDur;
            }
        }
        void reset() {
            impactTimer = heroFlashTimer = 0.0f;
            parrySuccessTimer = talismanStickAge = talismanDetTimer = 0.0f;
            slamGroundTimer = slamAirImpactTimer = 0.0f;
            unboundedTimer = vajraCastAge = vajraBreakTimer = 0.0f;
            mountainLaunchTimer = mountainEndTimer = 0.0f;
            clearedProjs.clear();
        }
    };

    float parryWindow = 0.0f;
    ActiveTalisman talisman{};
    float vajraShieldTimer = 0.0f;
    float mountainWindup = 0.0f;
    MountainSealWave mountainSeal{};
    bool mountainHitBoss = false;
    std::vector<int> mountainHitEnemyIds;
    AegisVfxState aegisVfx{};

    // Astral Crest (星咏) active effects + pure visual choreography (Ori 2 x HK)
    struct FieryHitVisual {
        Vec2 pos{0.0f, 0.0f};
        float age = 0.0f;
    };
    struct AstralVfxState {
        float bashAimAge = 0.0f;
        float bashLaunchTimer = 0.0f;
        Vec2 bashAnchorPos{0.0f, 0.0f};
        float bashAngle = -kPi * 0.5f;
        std::vector<Vec2> bashTrail;
        float bashTrailFadeTimer = 0.0f;

        float spiritCastTimer = 0.0f;
        Vec2 spiritCastPos{0.0f, 0.0f};
        bool spiritCastShaman = false;

        float shriekTickFlashTimer = 0.0f;
        float sentryShotFlashTimer = 0.0f;

        float blinkOriginX = 0.0f;
        float blinkWarpTimer = 0.0f;
        Vec2 blinkFromPos{0.0f, 0.0f};
        Vec2 blinkToPos{0.0f, 0.0f};

        float starfallCastTimer = 0.0f;
        Vec2 starfallAnchorPos{0.0f, 0.0f};
        std::vector<FieryHitVisual> fieryHits;

        float flareTimer = 0.0f;
        float flareMaxTimer = 0.12f;
        Vec2 flarePos{0.0f, 0.0f};
        Color flareAccent{0.38f, 0.88f, 1.0f, 1.0f};

        void triggerFlare(Vec2 pos, float dur, const Color& accent) {
            flarePos = pos;
            flareTimer = flareMaxTimer = dur;
            flareAccent = accent;
        }
        void reset() {
            bashAimAge = bashLaunchTimer = bashTrailFadeTimer = 0.0f;
            bashTrail.clear();
            spiritCastTimer = shriekTickFlashTimer = sentryShotFlashTimer = 0.0f;
            blinkWarpTimer = starfallCastTimer = 0.0f;
            fieryHits.clear();
            flareTimer = 0.0f;
        }
    };

    float shriekTimer = 0.0f;
    Vec2 shriekPos{0.0f, 0.0f};
    float shriekWidth = 136.0f;
    int shriekTicksLeft = 0;
    float shriekTickCd = 0.0f;
    float sentryTimer = 0.0f;
    float sentryFireCd = 0.0f;
    Vec2 sentryPos{0.0f, 0.0f};
    BlinkArrowState blinkArrow{};
    std::vector<StarfallBeam> starfallBeams;
    AstralVfxState astralVfx{};

    void resetForRoom() {
        for (int i = 0; i < 3; ++i) {
            slotCooldown[i] = 0.0f;
            slotDenyFlash[i] = 0.0f;
        }
        skillSoulFailFlash = 0.0f;
        threadStormTimer = 0.0f;
        threadStormTick = 0.0f;
        silkCuts.clear();
        snareTrap.active = false;
        flurryTimer = 0.0f;
        flurryTick = 0.0f;
        flurryHitsLeft = 0;
        flurryVisuals.clear();
        snareBinds.clear();
        stepTrailPts.clear();
        stepTrailTimer = 0.0f;
        crossFxTimer = 0.0f;
        parryWindow = 0.0f;
        talisman.active = false;
        vajraShieldTimer = 0.0f;
        mountainWindup = 0.0f;
        mountainSeal.active = false;
        mountainHitBoss = false;
        mountainHitEnemyIds.clear();
        aegisVfx.reset();
        shriekTimer = 0.0f;
        shriekTicksLeft = 0;
        shriekTickCd = 0.0f;
        sentryTimer = 0.0f;
        sentryFireCd = 0.0f;
        blinkArrow.active = false;
        starfallBeams.clear();
        astralVfx.reset();
    }
};

// Silksong BattleScene Runtime (Multi-Wave Locked Combat Arena!)
struct BattleArenaRuntime {
    BattleArenaDef def;
    bool triggered = false;
    bool active = false;
    bool cleared = false;
    int waveIndex = 0;
    float waveDelay = 0.0f;
    std::vector<int> waveEnemyIds;
};

// Trial Cliff Training Dummy Telemetry
struct DummyTelemetry {
    int combo = 0;
    int totalDmg = 0;
    float activeTime = 0.0f;
    float idleTimer = 0.0f;

    void reset() {
        combo = 0;
        totalDmg = 0;
        activeTime = 0.0f;
        idleTimer = 0.0f;
    }
};

struct CombatState {
    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<BattleArenaRuntime> arenas;
    SkillRuntime skills{};
    DummyTelemetry dummy{};

    int nextDynamicEnemyId = 1000;
    int bossInternalDmg = 0;
    float bossHitThrottle = 0.0f;

    bool hasActiveArena() const {
        for (const auto& a : arenas) {
            if (a.active && !a.cleared) return true;
        }
        return false;
    }

    const BattleArenaRuntime* activeArena() const {
        for (const auto& a : arenas) {
            if (a.active && !a.cleared) return &a;
        }
        return nullptr;
    }

    void resetForRoom(const RoomData& room) {
        enemies = room.initialEnemies;
        projectiles.clear();
        arenas.clear();
        for (const auto& def : room.arenas) {
            BattleArenaRuntime ar;
            ar.def = def;
            arenas.push_back(std::move(ar));
        }
        skills.resetForRoom();
        bossInternalDmg = 0;
        bossHitThrottle = 0.0f;
        nextDynamicEnemyId = 1000;
    }
};

} // namespace gd
