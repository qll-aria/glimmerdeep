#pragma once

#include "../../entities.h"
#include "../../audio.h"
#include <string>

namespace gd {

// =========================================================================
// SINGLE-SOURCE CONTENT REGISTRIES (SEALED ENGINE EXTENSION POINT!)
// To add a new Crest, Skill, Jade, Enemy, or Boss:
//   1. Add enum entry / behavior implementation.
//   2. Add ONE row to the matching table in content_registry.cpp.
// Combat, Level Loading, Arena Spawning, Boss Rewards & Shrine UI all read
// from these exact tables — zero duplicated numbers or strings!
// =========================================================================

struct CrestDef {
    StyleId id = StyleId::Silk;
    const char* shortName = "";
    const char* title = "";
    const char* subtitle = "";
    const char* trait = "";
    Color accent{1.0f, 1.0f, 1.0f, 1.0f};
    float baseMaxSoul = 99.0f;
    float spellCostReduction = 0.0f;
    bool allowsAirBind = false;
};

struct SkillDef {
    SkillId id = SkillId::SilkHarpoon;
    StyleId style = StyleId::Silk;
    int baseSoulCost = 0;
    int baseHitDamage = 0;
    float baseCooldown = 0.5f;
    bool breaksWalls = false;
    bool breaksFloors = false;
    const char* name = "";
    const char* line1 = "";
    const char* line2 = "";
};

struct JadeDef {
    JadeId id = JadeId::QuickSlash;
    int veinCost = 1;
    const char* name = "";
    const char* line1 = "";
    const char* line2 = "";
    const char* quote = "";
    const char* clue = "";
    Color bodyColor{0.2f, 0.4f, 0.35f, 1.0f};
    Color brightColor{0.4f, 0.95f, 0.8f, 1.0f};
};

// Behavior archetype (AI state machine template) decoupled from EnemyType.
// enemy_system.cpp switches on EnemySpec::behavior, so adding a new enemy requires NO new AI code:
//   1) Add one EnemyType enumerator at the end of enum EnemyType in entities.h;
//   2) Add one EnemySpec row in kEnemySpecs (content_registry.cpp) choosing an existing behavior archetype.
// Level ASCII loading, @ARENA waves, physics body spawn & level_tool.py all read these specs automatically.
enum class EnemyBehavior : uint8_t {
    Patrol = 0,   // Ground patrol turning at walls & ledges (patrolSpeed, moveGravity)
    FlyDive = 1,  // Sinusoid hover -> windup -> dive -> recover (aggroRange, windupTime, lungeSpeed, lungeDuration, cooldownTime)
    Turret = 2,   // Stationary aimed projectile shooter (aggroRange, cooldownTime, projectileSpeed, projectileRadius, muzzleOffset, shotBurstCount, projectileColor)
    Lunge = 3,    // Ground idle -> windup -> horizontal lunge (aggroRange, windupTime, lungeSpeed, lungeDuration, moveGravity)
    Sentinel = 4, // Face player -> advance -> close lunge step (aggroRange, preferredMinRange, patrolSpeed, attackRange, cooldownTime, lungeStepPx, moveGravity)
    Dummy = 5,    // Static training dummy (no self movement)
};

// Visual skin template in renderEnemies(). When customColors=false, uses the exact classic skin palette
// (1:1 pixel parity for all original enemies). When customColors=true, tints primary/trim colors with
// spec.bodyColor / spec.trimColor so new enemies can share a silhouette with their own palette.
enum class EnemyVisual : uint8_t {
    Crawler = 0,
    Moth = 1,
    SporePod = 2,
    Stalker = 3,
    SentinelArmor = 4,
    WoodDummy = 5,
    PracticeRing = 6,
};

struct EnemySpec {
    EnemyType type = EnemyType::MossCrawler;
    char mapChar = 'c';
    float w = 26.0f;
    float h = 24.0f;
    float spawnOffsetY = 0.0f;
    int maxHp = 3;
    int maxPoise = 1;
    bool shielded = false;
    bool indestructible = false;
    bool groundType = true;
    float initialAttackTimer = 0.0f;
    int deathDebrisCount = 6;
    Color bodyColor{0.16f, 0.34f, 0.30f, 1.0f};
    Color trimColor{0.42f, 1.0f, 0.86f, 1.0f};

    // Archetype & skin (named defaults keep aggregate rows concise & -Wmissing-field-initializers clean)
    EnemyBehavior behavior = EnemyBehavior::Patrol;
    EnemyVisual visual = EnemyVisual::Crawler;
    bool customColors = false;

    // Behavior tuning parameters (selected by `behavior` archetype)
    float patrolSpeed = 68.0f;
    float moveGravity = 1450.0f;
    float aggroRange = 220.0f;
    float attackRange = 140.0f;
    float preferredMinRange = 48.0f;
    float windupTime = 0.45f;
    float lungeSpeed = 300.0f;
    float lungeDuration = 0.55f;
    float cooldownTime = 2.15f;       // Turret shot interval / FlyDive post-dive cooldown / Sentinel strike cooldown
    float lungeStepPx = 36.0f;
    float projectileSpeed = 195.0f;
    float projectileRadius = 8.0f;
    float muzzleOffset = 14.0f;
    int shotBurstCount = 6;
    Color projectileColor{0.35f, 1.0f, 0.90f, 1.0f};
    float arenaSpawnAttackTimer = 0.0f; // >0 overrides attackTimer when spawned in an @ARENA wave

    // Named constexpr builders (compile-time, no positional guessing for new rows)
    constexpr EnemySpec withArchetype(EnemyBehavior b, EnemyVisual v, bool customPal = false) {
        behavior = b; visual = v; customColors = customPal; return *this;
    }
    constexpr EnemySpec withPatrol(float speed, float grav, EnemyVisual v = EnemyVisual::Crawler, bool customPal = false) {
        behavior = EnemyBehavior::Patrol; visual = v; customColors = customPal;
        patrolSpeed = speed; moveGravity = grav; return *this;
    }
    constexpr EnemySpec withFlyDive(float range, float windup, float speed, float dur, float cd, EnemyVisual v = EnemyVisual::Moth, bool customPal = false) {
        behavior = EnemyBehavior::FlyDive; visual = v; customColors = customPal;
        aggroRange = range; windupTime = windup; lungeSpeed = speed; lungeDuration = dur; cooldownTime = cd;
        return *this;
    }
    constexpr EnemySpec withTurret(float range, float cd, float shotSpd, float radius, float muzzle, int burst, Color shotCol, EnemyVisual v = EnemyVisual::SporePod, bool customPal = false) {
        behavior = EnemyBehavior::Turret; visual = v; customColors = customPal;
        aggroRange = range; cooldownTime = cd; projectileSpeed = shotSpd; projectileRadius = radius;
        muzzleOffset = muzzle; shotBurstCount = burst; projectileColor = shotCol;
        return *this;
    }
    constexpr EnemySpec withLunge(float range, float windup, float speed, float dur, float grav, EnemyVisual v = EnemyVisual::Stalker, bool customPal = false) {
        behavior = EnemyBehavior::Lunge; visual = v; customColors = customPal;
        aggroRange = range; windupTime = windup; lungeSpeed = speed; lungeDuration = dur; moveGravity = grav;
        return *this;
    }
    constexpr EnemySpec withSentinel(float range, float minR, float speed, float atkR, float cd, float step, float grav, EnemyVisual v = EnemyVisual::SentinelArmor, bool customPal = false) {
        behavior = EnemyBehavior::Sentinel; visual = v; customColors = customPal;
        aggroRange = range; preferredMinRange = minR; patrolSpeed = speed; attackRange = atkR; cooldownTime = cd;
        lungeStepPx = step; moveGravity = grav; return *this;
    }
    constexpr EnemySpec withDummy(EnemyVisual v = EnemyVisual::WoodDummy, bool customPal = false) {
        behavior = EnemyBehavior::Dummy; visual = v; customColors = customPal; return *this;
    }
    constexpr EnemySpec withArenaTimer(float t) { arenaSpawnAttackTimer = t; return *this; }
};

struct BossSpec {
    int kind = 0;
    const char* id = "";
    char mapChar = '\0';
    float spawnOffsetY = 0.0f;
    const char* displayName = "";
    const char* defeatFlag = "";
    JadeId rewardJade = JadeId::Count;
    int rewardSkillPoints = 2;
    const char* pantheonRoomId = "";
    int pantheonStage = 0;
    MusicMood postVictoryMood = MusicMood::Astral;
    bool triggersTrueEnding = false;
    const char* defeatBannerTitle = "";
    const char* defeatBannerSub = "";
};

// Crest Registry
const CrestDef& getCrestDef(StyleId s);

// Skill Registry
const SkillDef& getSkillDef(SkillId sk);

// Jade Registry
const JadeDef& getJadeDef(JadeId id);

// Enemy Registry
const EnemySpec& getEnemySpec(EnemyType type);
const EnemySpec* findEnemySpecByChar(char ch);
Enemy createEnemyFromSpec(EnemyType type, int id, Vec2 pos, bool applySpawnOffset = false);

// Boss Registry
int bossSpecCount();
const BossSpec* getBossSpec(int kind);
const BossSpec* findBossSpecByChar(char ch);
const BossSpec* findBossSpecById(const std::string& id);
const BossSpec* getPantheonBossForStage(int stage);

} // namespace gd
