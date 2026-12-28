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
