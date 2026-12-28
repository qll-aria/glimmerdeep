#pragma once

#include "math_types.h"
#include <string>
#include <vector>

namespace gd {

enum class TileType : uint8_t {
    Empty = 0,
    Solid,
    OneWay,
    SpikeUp,
    SpikeDown,
    BreakableWall,   // Broken by heavy skills OR remotely by Spirit Butterfly node!
    BreakableFloor,  // Broken by Lumen Slam / heavy aerial impact
    BounceMushroom,
    PogoBud,
    SaveShrine,
    SpiritVent,      // '%' Narrow glowing duct: blocks player, Spirit Butterfly flies right through!
    SpiritNode,      // 'D' Remote resonance switch: Spirit Butterfly decrypts it to open nearby gates!
    SlopeUpRight,    // '/' 45-degree slope rising left -> right
    SlopeUpLeft      // '\' 45-degree slope rising right -> left
};

enum class BiomeId : uint8_t {
    Forest = 0,
    Fungal,
    Crystal,
    Abyss,
    Astral
};

enum class AbilityType : uint8_t {
    None = 0,
    AirDash,
    DoubleJump,
    LumenSlam
};

enum class CollectibleType : uint8_t {
    MaxHpVessel = 0, // 晨露容器: +1 Max HP
    HeartShard,      // 树心碎片: +Slash reach & Soul gain (+1 灵诀点)
    JadeMarrow,      // 玉髓: +1 灵脉上限 (Jade capacity!)
    SkillCrystal,    // 悟道灵晶: +1 灵诀点数 (解锁灵印与六芒星灵诀!)
    JadeChest        // 古玉匣: 探索解锁隐藏灵玉!
};

// =========================================================================
// v0.0: THREE STRICT CRESTS (灵印) x 6 EXCLUSIVE SKILLS (六芒星阵 = 18招)
// =========================================================================
enum class StyleId : int {
    Silk = 0,   // 织丝灵印 (Silksong agile combo + Air Bind)
    Aegis,      // 玄罡灵印 (Nine Sols heavy slash + Parry/Talisman/Internal Damage)
    Astral,     // 星咏灵印 (Ori 2 x HK Spellcraft: 132 Max Soul, cheaper spells)
    Count
};

enum class SkillId : int {
    // Style 0: 织丝灵印 (Silk) — 6 exclusive skills (Hexagram)
    SilkHarpoon = 0,   // 丝线飞针 (无拖绳水平长针，角色随针凌空平跃，命中敌人追击返灵)
    ThreadStorm,       // 丝刃风暴 (大黄蜂范围旋转丝刃风暴)
    CrossStitch,       // 千丝穿刺 (穿透瞬闪 + 3道延迟银丝爆发)
    SilkStep,          // 迅影连步 (后跃空翻刷空冲 + 3枚追踪飞针)
    SilkSnare,         // 缚丝灵阱 (布设发光丝网陷阱，敌人触碰定身束缚+易伤)
    PhantomFlurry,     // 织影瞬华 (残影无敌5段高速折返连刺破盾)

    // Style 1: 玄罡灵印 (Aegis / Nine Sols) — 6 exclusive skills (Hexagram)
    TaiChiParry,       // 玄罡弹反 (精准弹反无伤回28灵 + 叠2层内伤)
    TalismanBlast,     // 萤火贴符 (贴身种符，自动或再按引爆：10真伤+清算全部内伤)
    LumenSlam,         // 裂辉重击 (地面8伤重锤破盾 / 空中10伤光陨下砸，均+1内伤)
    UnboundedCounter,  // 无量破煞 (炽金太极震波清弹幕 + 11伤+2内伤破防)
    VajraAegis,        // 金刚罡盾 (道纹护罡持续6秒，抵挡一次伤害并反震9伤+2内伤)
    MountainBreaker,   // 太乙镇岳 (蓄力轰出巨型镇山金印，13伤+3内伤+强击退破裂墙)

    // Style 2: 星咏灵印 (Astral / Ori 2 x HK) — 6 exclusive skills (Hexagram)
    OriBash,           // 溯光猛击 (贴近目标慢动作360°弹射 + 反轰弹幕8伤)
    VengefulSpirit,    // 灵光冲击波 (横向巨型穿透光波)
    AbyssShriek,       // 星穹光柱 (向上三道天穹光柱)
    SpiritSentry,      // 星尘哨卫 (召唤悬浮星灵7.5秒自动连射追踪弹)
    BlinkArrow,        // 折光瞬箭 (射出高速星晶箭，再按瞬间传至箭矢处爆星环刷空跳!)
    StarfallNova,      // 星落天穹 (唤出星阵降下5道自动索敌天穹陨星轰炸)

    Count
};

// Single-source accessors implemented by game/data/content_registry.cpp
StyleId getSkillStyle(SkillId id);
int getSkillBaseSoulCost(SkillId id);
int getSkillBaseHitDamage(SkillId id);
float getSkillBaseCooldown(SkillId id);

// =========================================================================
// v0.0: 16 UNIVERSAL PASSIVE SPIRIT JADES (灵玉) — 4x4 NINE SOLS BOARD!
// =========================================================================
enum class JadeId : int {
    QuickSlash = 0,    // [1脉] 迅捷翠玉: 普攻挥砍间隔缩短 35%
    MarkOfPride,       // [1脉] 长芒青玉: 挥砍与下劈范围 +30%
    SharpShadow,       // [1脉] 暗影玄玉: R2 冲刺距离 +20%, 穿身2点暗影伤
    FlowingSilk,       // [1脉] 流光灵玉: 灵诀冷却 -30%, 技能命中额外回灵
    HedgehogJade,      // [1脉] 刺猬反击玉: 精准弹反额外反震目标 +3 层内伤
    ThornsOfAgony,     // [2脉] 荆棘微光玉: 受击反击周围3点伤并延长无敌至1.45s
    QuickBind,         // [2脉] 丝光速愈玉: 回血缩至0.30s, 完成震碎周围弹幕
    ShamanStone,       // [3脉] 苍白星玉: 耗灵技能范围 +35%, 伤害 +2
    SoulCatcher,       // [2脉] 灵魂涌动玉: 普攻与弹反回灵效率 +55%
    UnbreakableHeart,  // [3脉] 护心长生玉: 最大生命上限 +2 (金色护心血)
    ReviveBead,        // [3脉] 替死玄珠玉: 致命伤碎玉保命回2血 + 无敌爆发 (回泉刷新)
    LastStand,         // [3脉] 绝境破釜玉: 生命 ≤ 2 时全伤害至少 +1 且整体增幅不低于 50%
    StasisJade,        // [2脉] 定身玄符玉: 贴符与丝阱额外定身 +0.8s，内伤上限升至20
    SkyDancer,         // [1脉] 凌空御风玉: 空中普攻与下劈斩伤害 +1，下劈/飞针命中后移速短暂 +25%
    BreatherJade,      // [3脉] 吐纳汲血玉: 连续命中8次攻击自动凝聚灵气回复1点生命
    Windstrider,       // [1脉] 疾行御影玉: 移速 +15%，R2 暗影冲刺冷却缩减30%
    Count
};

int getJadeCost(JadeId id);
const char* getJadeShortName(JadeId id);

enum class EnemyType : uint8_t {
    MossCrawler = 0,
    GlowMoth,
    SporeTurret,
    CrystalStalker,
    RootSentinel,
    TrainingDummy,    // 试炼崖：不毁演武灵木桩（实时记录连击/总伤/DPS/内伤）
    PracticeTurret    // 试炼崖：不毁演武机关灯（规律发射可弹反/猛击灵弹）
};

struct RoomExit {
    int id = 0; // 0=Left, 1=Right, 2=Top, 3=Bottom
    std::string targetRoom;
    int targetEntryId = 0;
    float minCoord = 0.0f;
    float maxCoord = 99999.0f;
};

struct Enemy {
    int id = 0;
    EnemyType type = EnemyType::MossCrawler;
    Vec2 pos{0.0f, 0.0f};
    Vec2 homePos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float w = 28.0f;
    float h = 24.0f;
    int hp = 3;
    int maxHp = 3;
    int poise = 1;           // Tiered stagger resistance (1 = normal, >=3 = armored elite)
    int maxPoise = 1;
    int internalDmg = 0; // Nine Sols Internal Damage stacks detonated by Talisman!
    int facing = -1;
    bool alive = true;
    bool shielded = false;
    bool indestructible = false;
    int ridingSolidId = -1;
    float stateTimer = 0.0f;
    float attackTimer = 0.0f;
    float hurtFlash = 0.0f;
    float stunTimer = 0.0f;
    float rootTimer = 0.0f; // Bound by Silk Snare or Stasis Jade!
    int aiState = 0;

    Rect bounds() const { return {pos.x - w * 0.5f, pos.y - h * 0.5f, w, h}; }
};

struct Projectile {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float radius = 8.0f;
    float life = 4.0f;
    bool parryable = true;
    bool fromPlayer = false;
    bool piercing = false;
    bool homing = false;
    int damage = 5;
    float hitCooldown = 0.0f;
    std::vector<int> hitEnemyIds; // Per-enemy pierce guard by unique Enemy::id (works for unlimited enemies, no 32-slot cap)
    bool isReflected = false;      // Explicit parry/bash reflection flag (replaces fragile damage>=6 heuristic)
    int ownerId = -1;             // Enemy shooter id (>0) for enemy shots; -1 = Boss or unattributed source
    float refundGiven = 0.0f;     // Per-projectile FlowingSilk soul refund cap accumulator
    bool isSilkNeedle = false;    // Visual-only tag for Silk Step needles (draws hand-painted needle instead of orb)
    bool alive = true;
    Color color{0.35f, 0.96f, 0.85f, 1.0f};
};

// Nine Sols sticky glowing Taoist Talisman!
struct ActiveTalisman {
    bool active = false;
    int targetEnemyId = -1; // -1 = Boss, >=0 = Enemy id, -2 = world pos
    Vec2 pos{0.0f, 0.0f};
    float timer = 0.58f;
    float maxTimer = 0.58f;
};

// Silk Cross-Stitch delayed flash cut
struct SilkCut {
    Vec2 a{0.0f, 0.0f};
    Vec2 b{0.0f, 0.0f};
    float delay = 0.22f;
    bool detonated = false;
    float fxFlash = 0.0f; // Visual-only slash linger timer (0.30s) — never read by combat logic
};

// Silk Snare floating glowing binding trap
struct SilkSnareTrap {
    bool active = false;
    Vec2 pos{0.0f, 0.0f};
    float timer = 0.0f;
    float radius = 44.0f;
};

// Pure visual-only records for Silk Crest skill choreography (no damage, physics or AI side effects)
struct FlurryCutVisual {
    Vec2 pos{0.0f, 0.0f};
    float age = 0.0f;
    bool finalHit = false;
    bool farSide = false;
};

struct SnareBindVisual {
    Vec2 pos{0.0f, 0.0f};
    float timer = 0.0f;
    float duration = 1.4f;
    int enemyId = -1;
};

struct StepTrailPoint {
    Vec2 pos{0.0f, 0.0f};
    float age = 0.0f;
};

// Astral Blink Arrow (Aeterna Noctis inspired teleport crystal arrow!)
struct BlinkArrowState {
    bool active = false;
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float life = 0.0f;
};

// Astral Starfall Nova sky-beam
struct StarfallBeam {
    Vec2 pos{0.0f, 0.0f};
    float delay = 0.0f;
    float flash = 0.26f;
    bool struck = false;
    int targetEnemyId = -1; // Locked enemy id (>0) or -1
    bool targetBoss = false; // Track Boss position until impact
};

// Aegis Mountain Breaker giant Taoist golden palm-seal shockwave
struct MountainSealWave {
    bool active = false;
    Vec2 pos{0.0f, 0.0f};
    float dir = 1.0f;
    float timer = 0.0f;
    float maxTimer = 0.34f;
};

struct AbilityAltar {
    AbilityType ability = AbilityType::None;
    Vec2 pos{0.0f, 0.0f};
    bool collected = false;
};

struct Collectible {
    std::string uid;
    CollectibleType type = CollectibleType::HeartShard;
    JadeId jadeReward = JadeId::Count;
    Vec2 pos{0.0f, 0.0f};
    bool collected = false;
};

struct Particle {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float size = 3.0f;
    float life = 0.5f;
    float maxLife = 0.5f;
    float gravity = 0.0f;
    Color color{0.4f, 0.95f, 0.85f, 1.0f};
    bool glow = true;
};

struct Afterimage {
    Vec2 pos{0.0f, 0.0f};
    float alpha = 0.7f;
    int facing = 1;
    Color color{0.30f, 0.95f, 0.90f, 0.7f};
    int frameIndex = -1;
    bool alignFeet = true;
};

struct Shockwave {
    Vec2 pos{0.0f, 0.0f};
    float radius = 10.0f;
    float maxRadius = 120.0f;
    float life = 0.35f;
    float maxLife = 0.35f;
    Color color{0.45f, 1.0f, 0.92f, 1.0f};
};

// Silksong-style physics-bouncing enemy carapace / broken stone debris chunks
struct DebrisChunk {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float rot = 0.0f;
    float rotVel = 0.0f;
    float w = 8.0f;
    float h = 6.0f;
    float life = 2.0f;
    float maxLife = 2.0f;
    Color color{0.22f, 0.36f, 0.34f, 1.0f};
    Color trimColor{0.45f, 1.0f, 0.88f, 1.0f};
};

struct FloatingNumber {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, -65.0f};
    std::string text;
    float life = 0.65f;
    float maxLife = 0.65f;
    float scale = 1.6f;
    Color color{0.55f, 1.0f, 0.94f, 1.0f};
};

struct SlashArc {
    Vec2 offset{0.0f, 0.0f};
    float angle = 0.0f;
    float radius = 44.0f;
    float timer = 0.0f;
    float duration = 0.135f;
    int dirX = 1;
    int dirY = 0;
    bool pogoTriggered = false;
    bool heavy = false;
    bool lunge = false;
    int comboStep = 0;
};

struct GrassBlade {
    float x = 0.0f;
    float y = 0.0f;
    float height = 12.0f;
    float bend = 0.0f;
    float glowBoost = 0.0f;
    float phase = 0.0f;
};

struct AmbientMote {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 2.0f;
    float speedX = 0.0f;
    float speedY = 0.0f;
    float depth = 0.5f;
    float phase = 0.0f;
};

// Multi-save slot preview card metadata
struct SaveSlotSummary {
    bool exists = false;
    std::string roomId = "r1";
    int visitedCount = 0;
    int bossesCleared = 0;
    int jadeMarrows = 0;
    int ownedJades = 2;
    int skillPoints = 0;
    float runTimer = 0.0f;
    float bestPantheon = 0.0f;
};

// Smooth 120Hz UI Transition & Selection Animation State!
struct UiAnimState {
    float overlayAlpha = 0.0f;     // Smooth 0..1 open transition for active overlay
    float mapZoom = 0.90f;         // Smooth 0.90..1.00 FullMap zoom-in
    float titleBarY = 366.0f;      // Gliding centered Title menu focus centerY
    float saveBarY = 126.0f;       // Gliding Save-slot highlight bar
    float pauseBarY = 0.0f;        // Gliding Pause Curtain selection centerY offset
    float settingsTabY = 160.0f;   // Gliding left category indicator centerY in Settings
    float settingsRowY = 160.0f;   // Gliding right setting focus ribbon centerY in Settings
    float settingsFade = 0.0f;     // Smooth 0..1 cross-fade when entering/switching Settings
    float victoryBarY = 307.0f;    // Gliding Victory selection centerY

    // Shrine 3-tab smooth animations
    float shrineTabX = 342.0f;     // Smoothly gliding header gold frame X
    float shrineTabFade = 1.0f;    // Cross-fade 0..1 when switching L1/R1 tabs
    float crestOffset = 0.0f;      // Smooth circular sliding offset for Tab 0 Crests
    float wheelTextFade = 1.0f;    // Right-card fade-in on vertex change
    float wheelPreviewTime = 0.0f; // Live looping skill preview stage clock (resets cleanly on selection change!)
    float wheelOrbScale[6] = {1.f, 0.85f, 0.85f, 0.85f, 0.85f, 0.85f};
    float jadeCursorX = 118.0f;    // Smoothly gliding 4x4 Nine Sols bracket X
    float jadeCursorY = 208.0f;    // Smoothly gliding 4x4 Nine Sols bracket Y
    float jadeCardPop = 1.0f;      // Smooth specimen card pop-in when switching Jade
    float jadeLit[16] = {};        // Per-Jade smooth crystalline glow fade (0..1)
};

} // namespace gd
