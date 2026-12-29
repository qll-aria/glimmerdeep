#include "content_registry.h"
#include <algorithm>

namespace gd {

namespace {

// =========================================================================
// 1. CREST REGISTRY (3 Crests — extensible for Crest #4+)
// =========================================================================
constexpr CrestDef kCrestDefs[3] = {
    {
        StyleId::Silk, "织丝流", "织丝灵印", "丝之歌 · 疾影丝刃流",
        "轻快三连斩与冲刺突刺；缚丝可在空中滞空回血。",
        {0.42f, 0.98f, 0.94f, 1.0f}, 99.0f, 0.0f, true
    },
    {
        StyleId::Aegis, "玄罡流", "玄罡灵印", "九日 · 弹反镇岳流",
        "厚重二段重斩叠加内伤；玄罡弹反接萤火贴符清算爆发！",
        {1.00f, 0.82f, 0.34f, 1.0f}, 99.0f, 0.0f, false
    },
    {
        StyleId::Astral, "星咏流", "星咏灵印", "奥日 · 猛击星法流",
        "宽幅荧光弧光；灵能上限升至 132，主动星法减耗 5 灵！",
        {0.54f, 0.88f, 1.00f, 1.0f}, 132.0f, 5.0f, false
    }
};

// =========================================================================
// 2. SKILL REGISTRY (18 Skills — Single Source of Truth for Combat & UI!)
// =========================================================================
constexpr SkillDef kSkillDefs[18] = {
    // Silk Crest (0..5)
    {SkillId::SilkHarpoon, StyleId::Silk, 0, 2, 0.85f, false, false,
     "丝线飞针", "零耗能远距射出炽亮丝线长针，人随丝线疾拉，", "钩中敌人或灵苞空翻刷空跳并回灵，钉墙顺势攀爬。"},
    {SkillId::ThreadStorm, StyleId::Silk, 22, 3, 0.60f, false, false,
     "丝刃风暴", "旋斩风暴持续绞杀周身并切碎弹幕", "4段×3伤=12伤，清弹护身"},
    {SkillId::CrossStitch, StyleId::Silk, 20, 4, 0.55f, true, false,
     "千丝穿刺", "前闪160瞬移破盾，身后留3道银丝", "银丝错峰共12伤，瞬移即破盾"},
    {SkillId::SilkStep, StyleId::Silk, 16, 3, 1.25f, false, false,
     "迅影连步", "后跃空翻无敌并刷新空冲，撒追踪针", "3枚追踪针共9伤，脱困反击"},
    {SkillId::SilkSnare, StyleId::Silk, 18, 6, 0.90f, false, false,
     "缚丝灵阱", "布设6.5s丝网陷阱，触碰定身1.4s", "触发6伤且受缚目标受伤+1"},
    {SkillId::PhantomFlurry, StyleId::Silk, 24, 3, 0.95f, false, false,
     "织影瞬华", "无敌疾风连斩，残影前后折返5连刺", "前4段各3伤、终结6伤，共18伤破盾"},

    // Aegis Crest (6..11)
    {SkillId::TaiChiParry, StyleId::Aegis, 0, 0, 0.42f, false, false,
     "玄罡弹反", "精准弹反近战攻击与可弹反弹幕", "成功无伤回28灵并叠2层内伤"},
    {SkillId::TalismanBlast, StyleId::Aegis, 24, 10, 0.48f, true, false,
     "萤火贴符", "种符附身，引爆造成10伤+全部内伤", "0.58秒自动引爆或再按立即引爆"},
    {SkillId::LumenSlam, StyleId::Aegis, 16, 8, 0.45f, true, true,
     "裂辉重击", "地面重锤震击，空中金光重锤下砸", "地面8伤 / 空中10伤，均+1内伤破盾"},
    {SkillId::UnboundedCounter, StyleId::Aegis, 25, 11, 0.72f, true, false,
     "无量破煞", "炽金太极震波清除周身弹幕并破防", "造成11伤+2内伤并硬直周围强敌"},
    {SkillId::VajraAegis, StyleId::Aegis, 22, 9, 2.20f, false, false,
     "金刚罡盾", "环身铸起护罡6秒抵挡一次伤害", "破盾反震9伤+2内伤并震碎弹幕"},
    {SkillId::MountainBreaker, StyleId::Aegis, 26, 13, 1.05f, true, false,
     "太乙镇岳", "短暂蓄力轰出巨型炽金镇山大印", "远程推进造成13伤+3内伤强击退"},

    // Astral Crest (12..17)
    {SkillId::OriBash, StyleId::Astral, 0, 2, 0.18f, false, false,
     "溯光猛击", "贴近目标按住慢动作瞄准，松键弹射", "反弹弹幕轰出8伤，花苞纯借力"},
    {SkillId::VengefulSpirit, StyleId::Astral, 20, 10, 0.36f, true, false,
     "灵光冲击波", "横向发射巨型穿透灵光冲击波", "贯穿敌群单发10伤，远程清线主力"},
    {SkillId::AbyssShriek, StyleId::Astral, 20, 4, 0.46f, false, false,
     "星穹光柱", "向上爆发三道贯天星穹光柱", "每柱跳伤3次共12伤，对空克星"},
    {SkillId::SpiritSentry, StyleId::Astral, 24, 2, 1.20f, false, false,
     "星尘哨卫", "召唤星灵哨卫伴随7.5秒自动索敌", "每0.5s发射追踪弹（每发2伤）压制"},
    {SkillId::BlinkArrow, StyleId::Astral, 18, 8, 1.35f, false, false,
     "折光瞬箭", "射出高速星晶箭，再按免费瞬移至箭处", "落点爆发星环8伤并刷新空跳空冲"},
    {SkillId::StarfallNova, StyleId::Astral, 28, 4, 1.15f, false, false,
     "星落天穹", "唤出天穹星阵降下5道追踪陨星", "每道4伤共20伤，追踪锁定强敌"}
};

// =========================================================================
// 3. JADE REGISTRY (16 Passive Spirit Jades — Single Source of Truth!)
// =========================================================================
constexpr JadeDef kJadeDefs[16] = {
    {JadeId::QuickSlash, 1, "迅捷翠玉", "普攻挥砍间隔缩短 35%，", "近身连击与终结技节奏更加凌厉。",
     "疾风骤雨，剑影无形", "初始自带的入门灵玉", {0.18f, 0.42f, 0.34f, 1.f}, {0.38f, 0.96f, 0.72f, 1.f}},
    {JadeId::MarkOfPride, 1, "长芒青玉", "普攻与下劈的攻击判定范围", "扩大 30%，弹跳高度不变。",
     "寒芒三尺，断叶分流", "初始自带的入门灵玉", {0.16f, 0.40f, 0.44f, 1.f}, {0.36f, 0.94f, 0.92f, 1.f}},
    {JadeId::SharpShadow, 1, "暗影玄玉", "R2 暗影冲刺距离延长 20%，", "穿身时对敌人造成 2 点暗影伤害。",
     "化影穿行，无迹可寻", "线索：荧光涧谷（R3）深谷尖刺秘台", {0.30f, 0.20f, 0.44f, 1.f}, {0.68f, 0.48f, 1.00f, 1.f}},
    {JadeId::FlowingSilk, 1, "流光灵玉", "所有灵诀主动冷却缩减 30%，", "灵技命中时额外回复少量灵能。",
     "气机流转，生生不息", "线索：幽晶密窟（R15）右翼卫兵秘藏", {0.20f, 0.36f, 0.46f, 1.f}, {0.48f, 0.92f, 1.00f, 1.f}},
    {JadeId::HedgehogJade, 1, "刺猬反击玉", "精准弹反成功时额外反震目标", "+3 层内伤，满层自动爆发扣血。",
     "以彼之力，还于其身", "线索：裂辉古殿（R8）上层圣坛高台", {0.22f, 0.34f, 0.54f, 1.f}, {0.46f, 0.78f, 1.00f, 1.f}},
    {JadeId::ThornsOfAgony, 2, "荆棘微光玉", "受击瞬间爆发荧光荆棘反击 3 伤，", "并将受击无敌时间延长至 1.45 秒。",
     "伤敌八百，荆棘反噬", "线索：苔径浅窟（R2）右上裂墙密室", {0.46f, 0.18f, 0.24f, 1.f}, {0.98f, 0.42f, 0.52f, 1.f}},
    {JadeId::QuickBind, 2, "丝光速愈玉", "凝丝回血耗时缩短至 0.30 秒，", "完成瞬间震碎周身所有敌方弹幕。",
     "凝丝续命，瞬息回春", "线索：影翼祭坛（R4）冲刺上层暗室", {0.18f, 0.46f, 0.40f, 1.f}, {0.48f, 1.00f, 0.86f, 1.f}},
    {JadeId::ShamanStone, 3, "苍白星玉", "所有消耗灵能的主动灵诀", "范围 +35%，每次伤害额外 +2！",
     "星辉贯脉，法威倍增", "线索：击败深渊首领【蚀根圣甲】", {0.34f, 0.38f, 0.46f, 1.f}, {0.86f, 0.96f, 1.00f, 1.f}},
    {JadeId::SoulCatcher, 2, "灵魂涌动玉", "普攻命中与精准弹反回复的", "灵能效率大幅提升 55%。",
     "聚灵成渊，泉涌不绝", "线索：溯光圣坛（R7）二段跳穹顶秘台", {0.22f, 0.28f, 0.50f, 1.f}, {0.52f, 0.76f, 1.00f, 1.f}},
    {JadeId::UnbreakableHeart, 3, "护心长生玉", "直接铸就 2 枚金色护心生命，", "大幅提升容错与持久作战能力。",
     "金身护心，寿元延绵", "线索：星桥遗迹（R11）左上星穹孤岛", {0.46f, 0.36f, 0.18f, 1.f}, {1.00f, 0.84f, 0.38f, 1.f}},
    {JadeId::ReviveBead, 3, "替死玄珠玉", "承受致命一击时碎玉替死，", "恢复 2 血并张开无敌光环（回泉刷新）。",
     "玄珠代劫，绝境逢生", "线索：星穹藏玉库（R17）试炼尽头", {0.50f, 0.24f, 0.18f, 1.f}, {1.00f, 0.68f, 0.34f, 1.f}},
    {JadeId::LastStand, 3, "绝境破釜玉", "生命 ≤ 2 时全伤害 +50%（保底+1），", "低基础伤害同样稳定获得加成。",
     "背水一战，向死而生", "线索：蚀脉回廊（R16）左上侧高台秘阁", {0.52f, 0.16f, 0.16f, 1.f}, {1.00f, 0.38f, 0.30f, 1.f}},
    {JadeId::StasisJade, 2, "定身玄符玉", "萤火贴符与缚丝灵阱定身 +0.8s，", "内伤上限升至 20 层，满层爆发扣血。",
     "玄符镇煞，寸步难行", "线索：深渊前厅（R9）上层暗壁高台", {0.18f, 0.38f, 0.48f, 1.f}, {0.56f, 0.96f, 1.00f, 1.f}},
    {JadeId::SkyDancer, 1, "凌空御风玉", "空中普攻与下劈斩伤害 +1，", "下劈/飞针命中后移速 +25%！",
     "踏风凌霄，身轻如燕", "线索：菌菇竖井（R5）二段跳顶层秘台", {0.16f, 0.34f, 0.50f, 1.f}, {0.42f, 0.84f, 1.00f, 1.f}},
    {JadeId::BreatherJade, 3, "吐纳汲血玉", "连续攻击命中敌人 8 次回 1 血，", "一次群攻只计一次，满血蓄力保留！",
     "吐故纳新，生机绵延", "线索：击败织丝圣坛首领【幽丝剑姬】", {0.18f, 0.44f, 0.32f, 1.f}, {0.44f, 0.98f, 0.68f, 1.f}},
    {JadeId::Windstrider, 1, "疾行御影玉", "基础移动速度提升 15%，", "R2 暗影冲刺冷却大幅缩减 30%！",
     "缩地成寸，追风逐电", "线索：醒光古树（R1）左上高枝秘台", {0.36f, 0.36f, 0.22f, 1.f}, {0.92f, 0.92f, 0.46f, 1.f}}
};

// =========================================================================
// 4. ENEMY REGISTRY (7 Enemy Archetypes — Shared by Level, Arena & AI!)
// =========================================================================
constexpr EnemySpec kEnemySpecs[] = {
    // Base fields: {type, mapChar, w, h, spawnOffsetY, maxHp, maxPoise, shielded, indestructible, groundType, initAttackTimer, debris, bodyColor, trimColor}
    // Archetype chain sets behavior & tuning parameters (exact parity with pre-C hardcoded values).
    EnemySpec{EnemyType::MossCrawler,    'c', 28.0f, 20.0f,  4.0f,    3, 1, false, false, true,  0.0f, 6, {0.16f, 0.34f, 0.30f, 1.0f}, {0.42f, 1.00f, 0.86f, 1.0f}}.withPatrol(68.0f, 1450.0f, EnemyVisual::Crawler, false),
    EnemySpec{EnemyType::GlowMoth,       'm', 26.0f, 22.0f,  0.0f,    3, 1, false, false, false, 0.0f, 6, {0.42f, 0.20f, 0.58f, 1.0f}, {0.92f, 0.52f, 1.00f, 1.0f}}.withFlyDive(220.0f, 0.45f, 300.0f, 0.55f, 1.4f, EnemyVisual::Moth, false),
    EnemySpec{EnemyType::SporeTurret,    't', 26.0f, 26.0f,  2.0f,    4, 1, false, false, false, 0.0f, 6, {0.44f, 0.20f, 0.58f, 1.0f}, {0.38f, 1.00f, 0.90f, 1.0f}}.withTurret(380.0f, 2.15f, 195.0f, 8.0f, 14.0f, 6, {0.35f, 1.00f, 0.90f, 1.0f}, EnemyVisual::SporePod, false).withArenaTimer(1.1f),
    EnemySpec{EnemyType::CrystalStalker, 'k', 26.0f, 26.0f,  2.0f,    4, 1, false, false, true,  0.0f, 6, {0.16f, 0.34f, 0.52f, 1.0f}, {0.45f, 0.94f, 1.00f, 1.0f}}.withLunge(170.0f, 0.35f, 320.0f, 0.42f, 1450.0f, EnemyVisual::Stalker, false),
    EnemySpec{EnemyType::RootSentinel,   'e', 34.0f, 40.0f, -4.0f,    8, 3, true,  false, true,  0.0f, 9, {0.18f, 0.14f, 0.28f, 1.0f}, {1.00f, 0.42f, 0.58f, 1.0f}}.withSentinel(280.0f, 48.0f, 88.0f, 140.0f, 1.9f, 36.0f, 1450.0f, EnemyVisual::SentinelArmor, false),
    EnemySpec{EnemyType::TrainingDummy,  'T', 34.0f, 52.0f, -4.0f, 9999, 1, false, true,  false, 0.0f, 0, {0.44f, 0.30f, 0.20f, 1.0f}, {1.00f, 0.84f, 0.38f, 1.0f}}.withDummy(EnemyVisual::WoodDummy, false),
    EnemySpec{EnemyType::PracticeTurret, 'L', 30.0f, 30.0f,  0.0f, 9999, 1, false, true,  false, 1.2f, 0, {0.08f, 0.14f, 0.22f, 1.0f}, {0.38f, 0.96f, 1.00f, 1.0f}}.withTurret(460.0f, 2.35f, 185.0f, 9.0f, 18.0f, 8, {0.38f, 0.96f, 1.00f, 1.0f}, EnemyVisual::PracticeRing, false)
};
constexpr int kEnemySpecCount = static_cast<int>(sizeof(kEnemySpecs) / sizeof(kEnemySpecs[0]));

// =========================================================================
// 5. BOSS REGISTRY (3 Story Bosses — Extensible for Boss #4, #5, #6+!)
// =========================================================================
constexpr BossSpec kBossSpecs[3] = {
    {
        1, "blighthorn", 'X', -16.0f, "蚀根圣甲 · BLIGHTHORN", "boss1_defeated",
        JadeId::ShamanStone, 2, "r10", 1, MusicMood::Astral, false,
        "蚀根圣甲已净化！灵脉 +1 · 灵诀点 +2",
        "右侧星穹通道已开启：前往星桥遗迹与【苍白回响之厅】挑战双神！"
    },
    {
        2, "vespera", 'V', -8.0f, "幽丝剑姬 · VESPERA", "boss2_defeated",
        JadeId::BreatherJade, 2, "r13", 2, MusicMood::Astral, false,
        "幽丝剑姬已伏诛！灵脉 +1 · 灵诀点 +2",
        "上方耀日裂隙已开启：登临【耀日星穹祭坛】迎战终极真神！"
    },
    {
        3, "solaria", 'R', -96.0f, "耀日古灵 · SOLARIA", "boss3_defeated",
        JadeId::Count, 2, "r14", 3, MusicMood::Victory, true,
        "星穹永耀 · 真结局达成！",
        ""
    }
};

} // namespace

// =========================================================================
// entities.h Single-Source Accessors (Backed Directly by Content Registries)
// =========================================================================
StyleId getSkillStyle(SkillId id) {
    return getSkillDef(id).style;
}

int getSkillBaseSoulCost(SkillId id) {
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= 18) return 0;
    return kSkillDefs[idx].baseSoulCost;
}

int getSkillBaseHitDamage(SkillId id) {
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= 18) return 1;
    return kSkillDefs[idx].baseHitDamage;
}

float getSkillBaseCooldown(SkillId id) {
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= 18) return 0.50f;
    return kSkillDefs[idx].baseCooldown;
}

int getJadeCost(JadeId id) {
    return getJadeDef(id).veinCost;
}

const char* getJadeShortName(JadeId id) {
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= 16) return "神秘灵玉";
    return kJadeDefs[idx].name;
}

// =========================================================================
// Content Registry Lookups
// =========================================================================
const CrestDef& getCrestDef(StyleId s) {
    int idx = std::clamp(static_cast<int>(s), 0, 2);
    return kCrestDefs[idx];
}

const SkillDef& getSkillDef(SkillId sk) {
    int idx = std::clamp(static_cast<int>(sk), 0, 17);
    return kSkillDefs[idx];
}

const JadeDef& getJadeDef(JadeId id) {
    int idx = std::clamp(static_cast<int>(id), 0, 15);
    return kJadeDefs[idx];
}

const EnemySpec& getEnemySpec(EnemyType type) {
    int idx = std::clamp(static_cast<int>(type), 0, kEnemySpecCount - 1);
    return kEnemySpecs[idx];
}

const EnemySpec* findEnemySpecByChar(char ch) {
    for (const auto& s : kEnemySpecs) {
        if (s.mapChar == ch) return &s;
    }
    return nullptr;
}

Enemy createEnemyFromSpec(EnemyType type, int id, Vec2 pos, bool applySpawnOffset) {
    const auto& spec = getEnemySpec(type);
    Enemy e;
    e.id = id;
    e.type = spec.type;
    e.pos = e.homePos = {pos.x, pos.y + (applySpawnOffset ? spec.spawnOffsetY : 0.0f)};
    e.w = spec.w;
    e.h = spec.h;
    e.hp = e.maxHp = spec.maxHp;
    e.poise = e.maxPoise = spec.maxPoise;
    e.shielded = spec.shielded;
    e.indestructible = spec.indestructible;
    e.attackTimer = spec.initialAttackTimer;
    return e;
}

int bossSpecCount() {
    return static_cast<int>(sizeof(kBossSpecs) / sizeof(kBossSpecs[0]));
}

const BossSpec* getBossSpec(int kind) {
    for (const auto& b : kBossSpecs) {
        if (b.kind == kind) return &b;
    }
    return nullptr;
}

const BossSpec* findBossSpecByChar(char ch) {
    for (const auto& b : kBossSpecs) {
        if (b.mapChar == ch) return &b;
    }
    return nullptr;
}

const BossSpec* findBossSpecById(const std::string& id) {
    for (const auto& b : kBossSpecs) {
        if (id == b.id) return &b;
    }
    return nullptr;
}

const BossSpec* getPantheonBossForStage(int stage) {
    for (const auto& b : kBossSpecs) {
        if (b.pantheonStage == stage) return &b;
    }
    return nullptr;
}

} // namespace gd
