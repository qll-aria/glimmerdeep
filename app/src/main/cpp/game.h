#pragma once

#include "math_types.h"
#include "input.h"
#include "audio.h"
#include "renderer.h"
#include "camera.h"
#include "soul_vessel.h"
#include "platform_bridge.h"
#include "level.h"
#include "bosses_extra.h"
#include "engine/core/event_bus.h"
#include "engine/core/time_controller.h"
#include "engine/physics/physics_world.h"
#include "engine/scene/scene_types.h"
#include "game/data/player_data.h"
#include "game/vfx/vfx_system.h"
#include "game/hero/hero_state.h"
#include "game/combat/combat_state.h"
#include "game/world/save_manager.h"
#include <android/asset_manager.h>
#include <memory>
#include <string>
#include <unordered_set>

namespace gd {

// Shared gameplay constants across translation units
constexpr float kFixedDt = TimeController::kFixedDt;
constexpr float kBashRange = HeroState::kBashRange;
constexpr float kHarpoonMaxDist = HeroState::kHarpoonMaxDist;
constexpr float kButterflyMaxDist = HeroState::kButterflyMaxDist;

const char* styleShortName(StyleId s);

// =========================================================================
// PANTHEON BOSS RUSH SNAPSHOT (Isolated from story progression)
// =========================================================================
struct PantheonRuntime {
    struct Snapshot {
        bool valid = false;
        bool fromTitle = false;
        std::string roomId = "r12";
        bool hasDash = false;
        bool hasDbl = false;
        bool hasSlam = false;
        std::unordered_set<std::string> visited;
        std::unordered_set<std::string> mapped;
    };
    bool active = false;
    int stage = 0;
    int hits = 0;
    float timer = 0.0f;
    float bestTime = 0.0f;
    Snapshot snap{};
};

// =========================================================================
// SILKSONG-GRADE THIN GAME COORDINATOR
// Replaces the legacy 200-field God Class with clean, encapsulated subsystems:
//   - physics_    : GlimmerPhysics 2D Metroidvania Engine (AABB/Slopes/MovingSolids/Volumes/Raycast)
//   - pd_         : PlayerData (progression, Crests, Skills, Jades, WorldFlags, Map Cartography)
//   - hero_       : HeroState formal HSM (Locomotion/Dash/Harpoon/Slam/BindHeal/BashAim/Butterfly)
//   - combat_     : CombatState (18 Skills, Enemies, Projectiles, BattleArenas, HitInstance)
//   - vfx_        : VfxSystem (Particles, Afterimages, Shockwaves, Debris, Bursts, FloatingNums, Shake)
//   - saves_      : SaveManager (3-slot saves, settings, pantheon PB, legacy migrations)
//   - time_       : TimeController (120Hz fixed-step + Hitstop freeze frames)
//   - events_     : EventBus (domain event dispatch)
//   - activeBoss_ : Polymorphic IBoss
//   - ui_         : UiOverlayState (all menus, Shrine, Map, banners)
// =========================================================================
class Game {
public:
    void init(AAssetManager* assets, const std::string& saveDir);
    void onSurfaceCreated();
    void onSurfaceChanged(int w, int h);
    void onFrame();
    void onPause();
    void onResume();
    void onDestroy();

    void onKeyEvent(int keyCode, bool down) { input_.onKeyEvent(keyCode, down); }
    void onAxisEvent(float lx, float ly, float rx, float ry, float hx, float hy, float lt, float rt) {
        input_.onAxisEvent(lx, ly, rx, ry, hx, hy, lt, rt);
    }
    void onTouchTap(float nx, float ny, bool down) { input_.onTouchTap(nx, ny, down); }
    void onMotionSensor(float screenGx, float screenGy, float gyroZ) { soulVessel_.setMotionSensor(screenGx, screenGy, gyroZ); }

private:
    // game_core.cpp — Lifecycle, EventBus wiring, room flow, Boss dispatch & convenience bridges
    void bindEvents();
    void stepFixed(float dt);
    void enterOverlay(GameMode nextMode);
    void enterRoom(const std::string& roomId, int entryDir, float carryCoord = -1.0f);
    void checkRoomExits();
    bool isExitLocked(int dir, float coord) const;
    void respawnAtShrine(bool countAsDeath = true);
    void triggerHaptics(int ms, int amp);
    void triggerHapticPattern(HapticPattern pattern);
    void applyTargetFps();

    bool isNearShrine() const;
    bool isCurrentRoomBossAlive() const;
    bool isCurrentBossActive() const;
    bool isCurrentBossDying() const;
    bool isCurrentBossStaggered() const;
    Vec2 currentBossPos() const;
    Rect currentBossBounds() const;
    bool damageCurrentBoss(int dmg, bool heavyHit, Vec2 hitFrom, int addInternal = 0,
                           bool aerialMelee = false, bool rawInternalBurst = false, bool selfDedup = false);
    void addBossInternalStacks(int amount, Vec2 hitFrom);
    void onCurrentBossDefeated();

    void updateEffects(float dt);
    void showBanner(const std::string& title, const std::string& subtitle, float duration = 2.8f);
    Vec2 resolveHazardRespawnPos() const;

    // game_save.cpp — Thin coordinator over SaveManager & PlayerData
    void refreshSaveSlots();
    void startNewGameInSlot(int slotIdx);
    void loadOrStartSlot(int slotIdx);
    void deleteSaveSlot(int slotIdx);
    void startTrialCliff();
    void exitTrialCliffToTitle();
    void startPantheonRush(bool fromTitle = false);
    void restoreFromPantheon(bool goToHallIfUnlocked);
    void writeSaveFile();
    void writeGlobalSettings();
    void toggleJade(JadeId id);
    void bindSkillToSlot(SkillId sk, int slotIdx);
    void cycleWheelSkillBinding(SkillId sk);
    bool tryUnlockStyle(StyleId s);
    bool tryUnlockSkill(SkillId sk);
    bool tryRefineSpirit();

    // game_player.cpp — Formal Hero HSM Controller, Slashes, Levers, Shrines, Hazards & Butterfly
    void updatePlaying(float dt);
    void updateHeroHsm(float dt);
    void stepHeroSlam(float dt);
    void stepHeroDash(float dt);
    void stepHeroBindHeal(float dt);
    void stepHeroLocomotion(float dt);
    bool canOccupyPlayerPos(Vec2 pos) const;
    void moveAndCollidePlayer(float dt);
    void performSlash();
    void checkLeverHits(const Rect& hitBox);
    void hurtPlayer(int dmg, Vec2 knockFrom);
    bool breakTilesInRect(const Rect& area, bool allowFloor, bool allowWall);
    bool breakTileGroup(int groupId);
    void toggleButterfly();
    void updateButterfly(float dt);
    bool checkButterflyDamage();
    void disconnectButterfly(ButterflyBreakReason reason);

    // game/combat/* & game/enemies/* — HitInstance Pipeline, 18 Skills, Ori Bash, Clawline, Enemies & BattleArenas
    int applyDamageModifiers(int baseDmg, bool aerialMelee = false) const;
    void grantFlowingSilkRefund(float amount);
    void recordBreatherHit();
    void recordDummyDamage(int dmg);
    void moveEnemyBody(Enemy& e, float dt, bool applyGravity, float gravity = 1400.0f);
    void applyHitToEnemy(Enemy& e, const HitInstance& hit);
    void applyHitTagsToEnemy(Enemy& e, uint32_t hitTags);
    void damageEnemy(Enemy& e, int dmg, bool crit, int addInternal = 0, const char* suffix = "", uint32_t hitTags = HitTag::None);

    void triggerActiveSkill(int slotIdx);
    void executeSkill(SkillId sk, int fromSlot);
    void castThreadStorm();
    void castCrossStitch();
    void castSilkStep();
    void castSilkSnare();
    void castPhantomFlurry();
    void castTaiChiParry();
    void castTalismanBlast();
    void detonateTalisman();
    void performLumenBlastOrSlam();
    void castUnboundedCounter();
    void castVajraAegis();
    void castMountainBreaker();

    bool findNearestBashTarget(BashTargetKind& outKind, int& outIndex, Vec2& outPos) const;
    bool tryStartBash(int fromSlot);
    void updateBashAiming(float dt);
    void executeBash();
    void performSpiritBeam();
    void performAbyssShriek();
    void applyShriekDamage();
    void castSpiritSentry();
    void castOrTriggerBlinkArrow();
    void castStarfallNova();

    void tryFireHarpoon();
    void updateHarpoon(float dt);

    bool tryParryIncoming(Vec2 hazardPos, bool isBossAttack, Projectile* proj);
    void updateBattleArenas(float dt);
    void syncArenaPhysicsBlockers();
    void spawnArenaEnemy(EnemyType type, Vec2 pos);
    void updateEnemies(float dt);
    void updateProjectiles(float dt);
    void updateSpecialEffects(float dt);

    // game/render/* — World, Hero/VFX, Combat HUD & Developer Debug Overlay
    void renderWorld();
    void renderParallaxBackground(const BiomePalette& pal);
    void renderTiles(const BiomePalette& pal);
    void renderPlayer();
    void renderSpecialsAndButterfly();
    void renderSilkStormVfx();
    void renderSilkCrossVfx();
    void renderSilkSnareVfx();
    void renderSilkStepBodyVfx();
    void renderSilkFlurryVfx();
    void renderAegisBackVfx();
    void renderAegisFrontVfx();
    void renderAegisImpactFlash();
    void renderAstralBackVfx();
    void renderAstralFrontVfx();
    void renderAstralVignette();
    void renderEnemies();
    void renderFloatingNumbers();
    void renderHUD();
    void renderDebugOverlayWorld();
    void renderDebugOverlayHud();

    // ui_map.cpp — Silksong Cartography Minimap, World Map & Region Detail Map
    void renderLocalMinimap(float x, float y, float w, float h);
    void renderWorldMapOverlay();
    void renderRoomDetailMap(const RoomMeta& rm, float x, float y, float w, float h, float alpha, bool interactivePanel);
    void moveMapCursor(int dx, int dy);
    void cycleDetailMapRoom(int delta);

    // ui_menus.cpp — Title, Save Select, Two-Stage Pause & Settings, Victory
    void updateUiAnims(float dt);
    void updateTitle(float dt);
    void updateSaveSelect(float dt);
    void updatePaused(float dt);
    void updateFullMap(float dt);
    void updateAbilityPopup(float dt);
    void updateVictory(float dt);
    void renderTitleOverlay();
    void renderSaveSelectOverlay();
    void renderPauseOverlay();
    void renderSettingsPanel(float a, float slide);
    void renderAbilityPopupOverlay();
    void renderVictoryOverlay();

    // ui_shrine.cpp — Shrine 3-Tab Station (Crests / Hexagram Skills / 4x4 Nine Sols Jades)
    void updateShrineMenu(float dt);
    void renderShrineOverlay();
    void renderShrineHeader();
    void renderShrineCrestsTab();
    void renderShrineWheelTab();
    void renderShrineJadesTab();

    // Boss static callbacks
    static void bossPlaySfx(void* ctx, int sfxId, float pan, float gain);
    static void bossHaptics(void* ctx, int ms, int amp);
    static void bossShake(void* ctx, float intensity);
    static void bossSpawnParticle(void* ctx, Vec2 pos, Vec2 vel, float size, float life, Color col, float grav);
    static void bossSpawnRing(void* ctx, Vec2 pos, float maxR, float life, Color col);
    static void bossSpawnProjectile(void* ctx, Vec2 pos, Vec2 vel, bool parryable, Color col);

    // ----- Clean Encapsulated Engine & Game Subsystems -----
    AAssetManager* assetMgr_ = nullptr;
    bool initialized_ = false;
    int activeSlot_ = 0;
    SaveSlotSummary saveSlots_[3];
    bool anySlotClearedAllBosses_ = false;

    InputManager input_;
    AudioEngine audio_;
    Renderer renderer_;
    CameraController camera_;
    SoulVesselFluid soulVessel_;
    TimeController time_;
    EventBus events_;
    PhysicsWorld physics_;
    WorldLoader world_;
    PhysicsConfig cfg_;
    Rng rng_;

    RoomData room_;
    PlayerData pd_;
    SaveManager saves_;
    VfxSystem vfx_;
    HeroState hero_;
    CombatState combat_;
    std::unique_ptr<IBoss> activeBoss_;
    PantheonRuntime pantheon_;
    UiOverlayState ui_;

    Vec2 camPos_{0.0f, 0.0f};
    float shrineCooldown_ = 0.0f;
    float exitGraceTimer_ = 0.0f;
};

} // namespace gd
