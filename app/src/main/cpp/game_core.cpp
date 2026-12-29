#include "game.h"
#include "game/data/content_registry.h"
#include <algorithm>
#include <cmath>
#include <thread>

namespace gd {

const char* styleShortName(StyleId s) {
    return getCrestDef(s).shortName;
}

// =========================================================================
// LIFECYCLE, EVENT BUS WIRING & DETERMINISTIC 120HZ LOOP
// =========================================================================

void Game::bindEvents() {
    events_.clear();
    events_.subscribe(EventKind::LeverActivated, [this](const GameEvent& ev) {
        audio_.playSfx(SfxId::Unlock, 0.0f, 0.92f);
        triggerHaptics(55, 195);
        vfx_.addShake(0.22f, 6.5f);
        vfx_.spawnRing(ev.pos, 110.0f, 0.36f, {0.42f, 1.0f, 0.94f, 1.0f});
        vfx_.spawnBurst(rng_, ev.pos, 18, 70.f, 240.f, {1.0f, 0.88f, 0.42f, 1.0f}, 120.f);
        showBanner("机关已开启", "远处封印闸门已响应解锁！", 2.4f);
    });
    events_.subscribe(EventKind::ArenaStarted, [this](const GameEvent& ev) {
        audio_.playSfx(SfxId::BossRoar, 0.0f, 0.65f);
        triggerHaptics(75, 200);
        vfx_.addShake(0.26f, 7.5f);
        vfx_.spawnRing(ev.pos, 180.0f, 0.45f, {1.0f, 0.34f, 0.52f, 0.95f});
        showBanner("伏击封锁 · 清剿敌潮！", "击败全部波次即可解除结界", 2.8f);
    });
    events_.subscribe(EventKind::ArenaCleared, [this](const GameEvent& ev) {
        audio_.playSfx(SfxId::Unlock, 0.0f, 1.05f);
        triggerHapticPattern(HapticPattern::AbilityUnlock);
        vfx_.spawnRing(ev.pos, 220.0f, 0.55f, {0.45f, 1.0f, 0.92f, 1.0f});
        showBanner("伏击解除 · 通道已开启！", "结界已消散，可继续深入探索", 3.0f);
    });
    events_.subscribe(EventKind::MapCartographyUpdated, [this](const GameEvent& ev) {
        if (ev.value > 0) {
            showBanner("灵泉共鸣 · 舆图已测绘更新",
                       "新绘入 " + std::to_string(ev.value) + " 处探索区域 · 进度已保存", 3.0f);
        }
    });
}

void Game::init(AAssetManager* assets, const std::string& saveDir) {
    assetMgr_ = assets;
    saves_.setSaveDir(saveDir);
    world_.loadWorld(assetMgr_);
    saves_.migrateLegacySingleSaveToSlot1();
    bindEvents();

    refreshSaveSlots();
    saves_.loadGlobalSettings(cfg_, saveSlots_);
    saves_.loadPantheonRecord(pantheon_.bestTime, saveSlots_);
    applyTargetFps();

    audio_.setVolumes(cfg_.sfxVolume, cfg_.bgmVolume);
    audio_.start();

    std::string titleRoom = (saveSlots_[0].exists && world_.findMeta(saveSlots_[0].roomId)) ? saveSlots_[0].roomId : "r1";
    enterRoom(titleRoom, -1);
    ui_.mode = GameMode::Title;
    ui_.titleCursor = 0;
    ui_.anim.overlayAlpha = 1.0f;
    ui_.anim.titleBarY = anySlotClearedAllBosses_ ? 350.0f : 366.0f;
    soulVessel_.reset(hero_.soul / pd_.maxSoul());
    audio_.setMood(MusicMood::Title);
    initialized_ = true;
}

void Game::onSurfaceCreated() { renderer_.onSurfaceCreated(); }
void Game::onSurfaceChanged(int w, int h) { renderer_.onSurfaceChanged(w, h); }

void Game::onPause() {
    audio_.stop();
    input_.resetAll();
    writeGlobalSettings();
    if (ui_.mode == GameMode::Playing && !pd_.trialMode) writeSaveFile();
}

void Game::onResume() {
    if (initialized_) {
        audio_.start();
        audio_.setVolumes(cfg_.sfxVolume, cfg_.bgmVolume);
        applyTargetFps();
    }
    time_.resetFrameClock();
}

void Game::onDestroy() {
    writeGlobalSettings();
    if (ui_.mode == GameMode::Playing && !pd_.trialMode) writeSaveFile();
    audio_.stop();
    renderer_.releaseGL();
}

void Game::triggerHaptics(int ms, int amp) {
    if (cfg_.hapticsEnabled) platformTriggerHaptics(ms, amp);
}

void Game::triggerHapticPattern(HapticPattern pattern) {
    if (cfg_.hapticsEnabled) platformTriggerHapticPattern(pattern);
}

void Game::applyTargetFps() {
    cfg_.targetFps = (cfg_.targetFps <= 60) ? 60 : 120;
    platformSetTargetFps(cfg_.targetFps);
}

void Game::enterOverlay(GameMode nextMode) {
    ui_.mode = nextMode;
    ui_.anim.overlayAlpha = 0.0f;
    if (nextMode == GameMode::Paused || nextMode == GameMode::ShrineMenu ||
        nextMode == GameMode::FullMap || nextMode == GameMode::AbilityPopup) {
        hero_.cancelOnOverlayOpen();
        combat_.skills.parryWindow = 0.0f;
    }
    if (nextMode == GameMode::Title) {
        ui_.anim.titleBarY = (anySlotClearedAllBosses_ ? 350.0f : 366.0f) + ui_.titleCursor * 36.0f;
    } else if (nextMode == GameMode::Paused) {
        ui_.pauseInSettings = false;
        ui_.pauseCursor = 0;
        ui_.settingsRow = 0;
        ui_.anim.pauseBarY = 0.0f;
        ui_.anim.settingsFade = 0.0f;
    } else if (nextMode == GameMode::FullMap) {
        ui_.anim.mapZoom = 0.88f;
        ui_.mapDetailMode = false;
        ui_.mapDetailAnim = 0.0f;
        ui_.mapSelectedRoomId = pd_.isRoomMapped(pd_.curRoomId) ? pd_.curRoomId : "r1";
    } else if (nextMode == GameMode::ShrineMenu) {
        ui_.anim.shrineTabFade = 0.0f;
        ui_.anim.crestOffset = 0.0f;
        ui_.anim.wheelTextFade = 0.0f;
        ui_.anim.wheelPreviewTime = 0.0f;
        ui_.anim.jadeCardPop = 0.0f;
        ui_.hexMoveCooldown = 0.0f;
    }
}

void Game::onFrame() {
    if (!initialized_) return;

    if (time_.hasLastFrame() && cfg_.targetFps <= 60) {
        constexpr auto kMinFrame60 = std::chrono::microseconds(16200);
        auto elapsed = TimeController::Clock::now() - time_.lastFrameTime();
        if (elapsed < kMinFrame60) {
            std::this_thread::sleep_for(kMinFrame60 - elapsed);
        }
    }

    int steps = time_.beginFrame(cfg_.targetFps);
    for (int i = 0; i < steps; ++i) {
        stepFixed(kFixedDt);
    }

    renderWorld();
}

void Game::stepFixed(float dt) {
    time_.advanceGlobal(dt);
    input_.beginStep(cfg_.nintendoLayout);

    vfx_.tickScreenTimers(dt);
    if (hero_.healFailFlash > 0.0f) hero_.healFailFlash = std::max(0.0f, hero_.healFailFlash - dt * 2.8f);
    if (combat_.skills.skillSoulFailFlash > 0.0f) {
        combat_.skills.skillSoulFailFlash = std::max(0.0f, combat_.skills.skillSoulFailFlash - dt * 2.8f);
    }
    for (int i = 0; i < 3; ++i) {
        if (combat_.skills.slotDenyFlash[i] > 0.0f) {
            combat_.skills.slotDenyFlash[i] = std::max(0.0f, combat_.skills.slotDenyFlash[i] - dt * 2.4f);
        }
    }
    if (ui_.bannerTimer > 0.0f) ui_.bannerTimer = std::max(0.0f, ui_.bannerTimer - dt);
    if (shrineCooldown_ > 0.0f) shrineCooldown_ = std::max(0.0f, shrineCooldown_ - dt);
    if (ui_.refineConfirmTimer > 0.0f) ui_.refineConfirmTimer = std::max(0.0f, ui_.refineConfirmTimer - dt);
    if (exitGraceTimer_ > 0.0f) exitGraceTimer_ = std::max(0.0f, exitGraceTimer_ - dt);

    float targetBf = hero_.butterfly.active ? 1.0f : 0.0f;
    hero_.butterfly.modeAnim = approach(hero_.butterfly.modeAnim, targetBf, dt * 4.5f);
    if (hero_.butterfly.summonFlash > 0.0f) {
        hero_.butterfly.summonFlash = std::max(0.0f, hero_.butterfly.summonFlash - dt * 2.35f);
    }
    if (hero_.butterfly.snapFlash > 0.0f) {
        hero_.butterfly.snapFlash = std::max(0.0f, hero_.butterfly.snapFlash - dt * 2.05f);
    }
    if (!hero_.butterfly.active) hero_.butterfly.warn = approach(hero_.butterfly.warn, 0.0f, dt * 5.0f);

    updateUiAnims(dt);

    // Modular liquid Soul Vessel physics (RP6 hardware gyro/gravity + player acceleration!)
    {
        float dvx = hero_.vel.x - hero_.prevVel.x;
        float dvy = hero_.vel.y - hero_.prevVel.y;
        float ax = 0.0f, ay = 0.0f;
        if (ui_.mode == GameMode::Playing && dt > 0.0001f && std::fabs(dvx) < 1100.0f && std::fabs(dvy) < 1200.0f) {
            ax = dvx / dt;
            ay = dvy / dt;
        }
        hero_.prevVel = hero_.vel;
        soulVessel_.update(dt, hero_.soul / pd_.maxSoul(), ax, ay, hero_.healHoldTimer > 0.01f);
    }

    switch (ui_.mode) {
        case GameMode::Title:        hero_.anim.tickIdleOnly(dt, false); updateTitle(dt); break;
        case GameMode::SaveSelect:   hero_.anim.tickIdleOnly(dt, false); updateSaveSelect(dt); break;
        case GameMode::Playing:      updatePlaying(dt); break;
        case GameMode::Paused:       updatePaused(dt); break;
        case GameMode::ShrineMenu:   hero_.anim.tickIdleOnly(dt, true); updateShrineMenu(dt); break;
        case GameMode::FullMap:      updateFullMap(dt); break;
        case GameMode::AbilityPopup: hero_.anim.tickIdleOnly(dt, false); updateAbilityPopup(dt); break;
        case GameMode::Victory:      hero_.anim.tickIdleOnly(dt, false); updateVictory(dt); break;
    }
}

bool Game::isNearShrine() const {
    for (const auto& sp : room_.shrines) {
        if ((hero_.pos - sp).len() < 72.0f) return true;
    }
    return false;
}

bool Game::isExitLocked(int dir, float coord) const {
    if (combat_.hasActiveArena()) return true;
    for (const auto& lk : room_.meta.locks) {
        if (lk.dir == dir && coord >= lk.minCoord && coord <= lk.maxCoord && !pd_.hasWorldFlag(lk.flag)) {
            return true;
        }
    }
    return false;
}

// =========================================================================
// UNIFIED POLYMORPHIC BOSS DISPATCH (IBoss)
// =========================================================================

bool Game::isCurrentRoomBossAlive() const {
    if (!room_.hasBoss || !activeBoss_) return false;
    if (pantheon_.active) return !activeBoss_->isDefeated();
    if (const BossSpec* bs = getBossSpec(room_.bossKind)) {
        return !pd_.hasWorldFlag(bs->defeatFlag);
    }
    return !activeBoss_->isDefeated();
}

bool Game::isCurrentBossActive() const {
    return isCurrentRoomBossAlive() && activeBoss_->isActive();
}

bool Game::isCurrentBossDying() const {
    return isCurrentRoomBossAlive() && activeBoss_->isDying();
}

bool Game::isCurrentBossStaggered() const {
    return isCurrentRoomBossAlive() && activeBoss_->isStaggered();
}

Vec2 Game::currentBossPos() const {
    return activeBoss_ ? activeBoss_->pos() : Vec2{0.0f, 0.0f};
}

Rect Game::currentBossBounds() const {
    return activeBoss_ ? activeBoss_->bodyBounds() : Rect{};
}

bool Game::damageCurrentBoss(int dmg, bool heavyHit, Vec2 hitFrom, int addInternal,
                             bool aerialMelee, bool rawInternalBurst, bool selfDedup) {
    if (!isCurrentBossActive()) return false;
    if (!rawInternalBurst && !selfDedup && combat_.bossHitThrottle > 0.0f) return false;
    int finalDmg = rawInternalBurst ? dmg : applyDamageModifiers(dmg, aerialMelee);
    bool parryStagger = (selfDedup && heavyHit && !rawInternalBurst);
    BossCallbacks cb{bossPlaySfx, bossHaptics, bossShake, bossSpawnParticle, bossSpawnRing, bossSpawnProjectile, this};
    bool ok = activeBoss_->takeDamage(finalDmg, parryStagger, hitFrom, cb);
    if (ok) {
        if (!rawInternalBurst && !selfDedup) combat_.bossHitThrottle = heavyHit ? 0.035f : 0.055f;
        Vec2 bp = currentBossPos();
        Vec2 hitPos{lerpf(bp.x, hitFrom.x, 0.30f), lerpf(bp.y, hitFrom.y, 0.30f)};
        vfx_.spawnVfxBurst((heavyHit || finalDmg >= 3) ? YimuVfxId::HitSpark1 : YimuVfxId::HitSpark0,
                           hitPos, (heavyHit || finalDmg >= 3) ? 74.0f : 56.0f, 0.19f,
                           rng_.range(-0.45f, 0.45f), {1.f, 1.f, 1.f, 1.f},
                           hitFrom.x > bp.x, false, static_cast<int>(pd_.curStyle));
        vfx_.spawnDamageNum(rng_, bp + Vec2{rng_.range(-16.f, 16.f), -42.f}, finalDmg, heavyHit || finalDmg >= 4);
        if (!rawInternalBurst) {
            recordBreatherHit();
            if (addInternal > 0) addBossInternalStacks(addInternal, hitFrom);
        }
    }
    return ok;
}

void Game::addBossInternalStacks(int amount, Vec2 hitFrom) {
    if (amount <= 0 || !isCurrentBossActive() || isCurrentBossDying()) return;
    combat_.bossInternalDmg += amount;
    if (amount >= 2) vfx_.spawnInternalNum(rng_, currentBossPos() + Vec2{0.f, -62.f}, amount);
    if (combat_.bossInternalDmg >= pd_.maxInternalCap()) {
        int burst = combat_.bossInternalDmg;
        combat_.bossInternalDmg = 0;
        vfx_.spawnRing(currentBossPos(), 92.0f, 0.32f, {0.82f, 0.54f, 1.0f, 0.94f});
        damageCurrentBoss(burst, true, hitFrom, 0, false, true);
    }
}

void Game::onCurrentBossDefeated() {
    if (pantheon_.active) {
        int miss = std::max(0, pd_.effectiveMaxHp() - hero_.hp);
        int healAmt = (miss > 0) ? std::max(2, (miss + 1) / 2) : 0;
        hero_.hp = std::min(pd_.effectiveMaxHp(), hero_.hp + healAmt);
        hero_.soul = std::max(hero_.soul, 50.0f);
        if (const BossSpec* nextBs = getPantheonBossForStage(pantheon_.stage + 1)) {
            pantheon_.stage = nextBs->pantheonStage;
            enterRoom(nextBs->pantheonRoomId, -1);
            bool isFinal = (getPantheonBossForStage(pantheon_.stage + 1) == nullptr);
            int totalStages = bossSpecCount();
            std::string title = isFinal
                ? ("寻神者：三神连战 · 最终战 " + std::to_string(pantheon_.stage) + "/" + std::to_string(totalStages))
                : ("寻神者：三神连战 · 第 " + std::to_string(pantheon_.stage) + "/" + std::to_string(totalStages) + " 战");
            std::string verb = isFinal ? " 降临！（战间回复 " : " 现身！（战间回复 ";
            showBanner(title, std::string(nextBs->displayName) + verb + std::to_string(healAmt) + " 生命）", isFinal ? 3.5f : 3.2f);
            return;
        }
        if (pantheon_.bestTime <= 0.01f || pantheon_.timer < pantheon_.bestTime) pantheon_.bestTime = pantheon_.timer;
        ui_.victoryHeading = (pantheon_.hits == 0) ? "寻神者 · 辐光无伤封神！" : "寻神者 · 三神连战制霸！";
        saves_.savePantheonRecord(pantheon_.bestTime);
        enterOverlay(GameMode::Victory);
        ui_.victoryCursor = 0;
        audio_.setMood(MusicMood::Victory);
        return;
    }

    if (const BossSpec* bs = getBossSpec(room_.bossKind)) {
        if (bs->defeatFlag && bs->defeatFlag[0] != '\0') pd_.flags.set(bs->defeatFlag, true);
        if (bs->kind == 1) pd_.bossDefeated = true;
        else if (bs->kind == 2) pd_.vesperaDefeated = true;
        else if (bs->kind == 3) pd_.solariaDefeated = true;
        pd_.syncWorldFlags();

        bool gotJade = (bs->rewardJade != JadeId::Count) && pd_.grantJade(bs->rewardJade);
        pd_.skillPoints = std::min(pd_.remainingPointCap(), pd_.skillPoints + bs->rewardSkillPoints);

        if (bs->triggersTrueEnding) {
            ui_.victoryHeading = bs->defeatBannerTitle;
            writeSaveFile();
            enterOverlay(GameMode::Victory);
            ui_.victoryCursor = 0;
            audio_.setMood(bs->postVictoryMood);
        } else {
            hero_.hp = pd_.effectiveMaxHp();
            hero_.soul = pd_.maxSoul();
            writeSaveFile();
            std::string bannerTitle = bs->defeatBannerTitle;
            if (gotJade) {
                bannerTitle += std::string(" · 获得【") + getJadeDef(bs->rewardJade).name + "】";
            }
            showBanner(bannerTitle, bs->defeatBannerSub, 5.6f);
            audio_.setMood(bs->postVictoryMood);
        }
    }
}

// =========================================================================
// ROOM TRANSITIONS, HAZARD RESPAWN MARKERS & SHRINE RESPAWN
// =========================================================================

void Game::enterRoom(const std::string& roomId, int entryDir, float carryCoord) {
    std::string prevRoomId = pd_.curRoomId;
    RoomData nextRoom;
    if (!world_.loadRoom(assetMgr_, roomId, pd_.brokenTiles, pd_.collectedIds,
                         pd_.hasAirDash, pd_.hasDoubleJump, pd_.hasLumenSlam, nextRoom)) return;
    room_ = std::move(nextRoom);
    pd_.curRoomId = roomId;
    pd_.syncWorldFlags();

    // Restore persistent lever states in this room from WorldFlagStore
    for (auto& lv : room_.levers) {
        lv.activated = pd_.hasWorldFlag(lv.flag);
    }

    // Bind room terrain, dynamic MovingSolids & ForceVolumes to GlimmerPhysics
    physics_.bindTileGrid(room_.cols, room_.rows, kTileSize, &room_.tiles);
    physics_.clearDynamic();
    for (const auto& ms : room_.initialSolids) physics_.addMovingSolid(ms);
    for (const auto& fv : room_.initialVolumes) physics_.addForceVolume(fv);

    if (!pd_.trialMode && !pantheon_.active && roomId != "r_cliff") {
        // Silksong Cartography: entering a room records visited + queues pending map sketch until Shrine rest!
        pd_.recordRoomVisited(roomId, false);
    }

    vfx_.clearRoom();
    hero_.resetForRoom();
    combat_.resetForRoom(room_);
    for (auto& ar : combat_.arenas) {
        if (!ar.def.clearFlag.empty() && pd_.hasWorldFlag(ar.def.clearFlag)) {
            ar.cleared = true;
        }
    }
    syncArenaPhysicsBlockers();
    exitGraceTimer_ = (entryDir >= 0) ? 0.24f : 0.0f;

    float minExitCoord = 0.0f, maxExitCoord = 99999.0f;
    if (entryDir >= 0 && !prevRoomId.empty() && prevRoomId != roomId) {
        for (const auto& rev : room_.meta.exits) {
            if (rev.id == entryDir && rev.targetRoom == prevRoomId) {
                minExitCoord = rev.minCoord;
                maxExitCoord = rev.maxCoord;
                break;
            }
        }
    }

    if (entryDir < 0) {
        hero_.pos = room_.defaultSpawn;
    } else if (entryDir == 0 || entryDir == 1) {
        int edgeCol = (entryDir == 0) ? 0 : (room_.cols - 1);
        int in1     = (entryDir == 0) ? 1 : (room_.cols - 2);
        int in2     = (entryDir == 0) ? 2 : (room_.cols - 3);
        int minRow  = std::max(1, static_cast<int>(std::floor(minExitCoord / kTileSize)));
        int maxRow  = std::min(room_.rows - 2, static_cast<int>(std::ceil(maxExitCoord / kTileSize)));
        float wantY = (carryCoord > 0.0f) ? clampf(carryCoord, minExitCoord + 16.0f, std::min(room_.heightPx() - 48.0f, maxExitCoord - 16.0f))
                                          : room_.defaultSpawn.y;
        int wantRow = std::clamp(static_cast<int>(wantY / kTileSize), minRow, maxRow);

        int bestRow = -1, bestDist = 9999;
        for (int r = minRow; r <= maxRow; ++r) {
            if (!room_.isSolid(edgeCol, r) && !room_.isSolid(in1, r) && !room_.isSolid(in2, r)) {
                int d = std::abs(r - wantRow);
                if (d < bestDist) { bestDist = d; bestRow = r; }
            }
        }
        if (bestRow < 0) {
            for (int r = 1; r < room_.rows - 1; ++r) {
                if (!room_.isSolid(edgeCol, r) && !room_.isSolid(in1, r)) { bestRow = r; break; }
            }
        }
        if (bestRow < 0) {
            hero_.pos = room_.defaultSpawn;
        } else {
            float spawnX = (entryDir == 0) ? (kTileSize * 1.65f) : (room_.widthPx() - kTileSize * 1.65f);
            hero_.pos = {spawnX, (bestRow + 0.5f) * kTileSize};
        }
    } else if (entryDir == 2) {
        int minCol = std::max(1, static_cast<int>(std::floor(minExitCoord / kTileSize)));
        int maxCol = std::min(room_.cols - 2, static_cast<int>(std::ceil(maxExitCoord / kTileSize)));
        int wantCol = (carryCoord > 0.0f) ? std::clamp(static_cast<int>(carryCoord / kTileSize), minCol, maxCol)
                                          : std::clamp(room_.cols / 2, minCol, maxCol);
        int bestCol = -1, bestDist = 9999;
        for (int c = minCol; c <= maxCol; ++c) {
            if (!room_.isSolid(c, 0) && !room_.isSolid(c, 1) && !room_.isSolid(c, 2)) {
                int d = std::abs(c - wantCol);
                if (d < bestDist) { bestDist = d; bestCol = c; }
            }
        }
        if (bestCol < 0) {
            hero_.pos = room_.defaultSpawn;
        } else {
            hero_.pos = {(bestCol + 0.5f) * kTileSize, kTileSize * 1.55f};
            hero_.vel.y = std::max(hero_.vel.y, 40.0f);
        }
    } else if (entryDir == 3) {
        int minCol = std::max(1, static_cast<int>(std::floor(minExitCoord / kTileSize)));
        int maxCol = std::min(room_.cols - 2, static_cast<int>(std::ceil(maxExitCoord / kTileSize)));
        int wantCol = (carryCoord > 0.0f) ? std::clamp(static_cast<int>(carryCoord / kTileSize), minCol, maxCol)
                                          : std::clamp(room_.cols / 2, minCol, maxCol);
        int bestCol = -1, bestDist = 9999;
        for (int c = minCol; c <= maxCol; ++c) {
            if (!room_.isSolid(c, room_.rows - 1) && !room_.isSolid(c, room_.rows - 2)) {
                int d = std::abs(c - wantCol);
                if (d < bestDist) { bestDist = d; bestCol = c; }
            }
        }
        if (bestCol < 0) {
            hero_.pos = room_.defaultSpawn;
            hero_.vel = {0.0f, 0.0f};
        } else {
            bool hasOneWayLip = false;
            int lipRow = room_.rows - 2;
            for (int r = room_.rows - 1; r >= std::max(1, room_.rows - 5); --r) {
                if (room_.tileAt(bestCol, r) == TileType::OneWay) {
                    hasOneWayLip = true;
                    lipRow = r;
                    break;
                }
            }
            if (hasOneWayLip) {
                hero_.pos = {(bestCol + 0.5f) * kTileSize, lipRow * kTileSize - HeroState::kHeight * 0.5f - 2.0f};
                hero_.vel.y = -cfg_.jumpVel * 0.55f;
            } else {
                int leftEdge = bestCol, rightEdge = bestCol;
                while (leftEdge > 1 && !room_.isSolid(leftEdge - 1, room_.rows - 2)) leftEdge--;
                while (rightEdge < room_.cols - 2 && !room_.isSolid(rightEdge + 1, room_.rows - 2)) rightEdge++;
                int rimCol = (std::abs(bestCol - (leftEdge - 1)) <= std::abs((rightEdge + 1) - bestCol))
                                 ? (leftEdge - 1) : (rightEdge + 1);
                int floorRow = room_.rows - 2;
                while (floorRow > 2 && room_.isSolid(rimCol, floorRow - 1)) floorRow--;
                float rimDir = (rimCol < bestCol) ? -1.0f : 1.0f;
                hero_.pos = {(bestCol + 0.5f) * kTileSize, std::min(room_.heightPx() - kTileSize * 1.9f, (floorRow + 0.5f) * kTileSize)};
                hero_.vel.y = -cfg_.jumpVel * 1.08f;
                if (std::fabs(input_.moveX()) < 0.25f) hero_.vel.x = rimDir * 210.0f;
            }
            exitGraceTimer_ = 0.34f;
        }
    }

    camera_.snapTo(hero_.pos, room_.widthPx(), room_.heightPx());
    camPos_ = {clampf(hero_.pos.x - kVirtualW * 0.5f, 0.0f, std::max(0.0f, room_.widthPx() - kVirtualW)),
               clampf(hero_.pos.y - kVirtualH * 0.5f, 0.0f, std::max(0.0f, room_.heightPx() - kVirtualH))};
    vfx_.fadeAlpha = 0.65f;

    float floorY = (room_.rows - 2) * kTileSize;
    int probeCol = std::clamp(4, 1, std::max(1, room_.cols - 2));
    int startRow = std::clamp(room_.rows / 2, 1, std::max(1, room_.rows - 1));
    for (int r = startRow; r < room_.rows; ++r) {
        if (room_.tileAt(probeCol, r) == TileType::Solid) {
            floorY = static_cast<float>(r) * kTileSize;
            break;
        }
    }
    activeBoss_.reset();
    const BossSpec* bSpec = room_.hasBoss ? getBossSpec(room_.bossKind) : nullptr;
    bool shouldSpawnBoss = (bSpec != nullptr) && (pantheon_.active || !pd_.hasWorldFlag(bSpec->defeatFlag));
    if (shouldSpawnBoss) {
        activeBoss_ = createBossForRoom(room_.bossKind, room_.bossSpawn,
                                        kTileSize * 2.0f, room_.widthPx() - kTileSize * 2.0f,
                                        kTileSize * 2.0f, floorY);
    }

    hero_.lastSafeGroundPos = hero_.pos;
    hero_.hasSafeGroundPos = true;
    hero_.prevVel = hero_.vel;
    events_.emit({EventKind::RoomEntered, hero_.pos, {0.0f, 0.0f}, entryDir, false, roomId});

    if (ui_.mode == GameMode::Playing) {
        auto pal = getBiomePalette(room_.meta.biome);
        audio_.setMood(pal.mood);
        if (!pantheon_.active && !pd_.trialMode) showBanner(room_.meta.displayName, "", 2.0f);
    }
}

Vec2 Game::resolveHazardRespawnPos() const {
    // Prefer nearest explicit Silksong @HAZARD_SAFE marker if available, else lastSafeGroundPos!
    if (!room_.hazardRespawnMarkers.empty()) {
        Vec2 best = room_.hazardRespawnMarkers[0];
        float bestD2 = (best - hero_.pos).lenSq();
        for (const auto& m : room_.hazardRespawnMarkers) {
            float d2 = (m - hero_.pos).lenSq();
            if (d2 < bestD2 && canOccupyPlayerPos(m)) { bestD2 = d2; best = m; }
        }
        if (canOccupyPlayerPos(best)) return best;
    }
    if (hero_.hasSafeGroundPos && canOccupyPlayerPos(hero_.lastSafeGroundPos)) {
        return hero_.lastSafeGroundPos;
    }
    return room_.defaultSpawn;
}

void Game::checkRoomExits() {
    if (isCurrentRoomBossAlive() && isCurrentBossActive()) {
        hero_.pos.x = clampf(hero_.pos.x, kTileSize * 1.2f, room_.widthPx() - kTileSize * 1.2f);
        hero_.pos.y = clampf(hero_.pos.y, kTileSize * 1.2f, room_.heightPx() - kTileSize * 1.2f);
        return;
    }
    if (const auto* ar = combat_.activeArena()) {
        hero_.pos.x = clampf(hero_.pos.x, ar->def.bounds.left() + 14.0f, ar->def.bounds.right() - 14.0f);
        hero_.pos.y = clampf(hero_.pos.y, ar->def.bounds.top() + 14.0f, ar->def.bounds.bottom() - 14.0f);
        return;
    }
    if (exitGraceTimer_ > 0.0f) {
        hero_.pos.x = clampf(hero_.pos.x, 12.0f, room_.widthPx() - 12.0f);
        hero_.pos.y = clampf(hero_.pos.y, 12.0f, room_.heightPx() - 12.0f);
        return;
    }
    auto tryExit = [&](int dir, float coord) -> bool {
        if (isExitLocked(dir, coord)) return false;
        for (const auto& ex : room_.meta.exits) {
            if (ex.id == dir && coord >= ex.minCoord && coord <= ex.maxCoord) {
                enterRoom(ex.targetRoom, ex.targetEntryId, coord);
                return true;
            }
        }
        return false;
    };
    if (hero_.pos.x < 8.0f) { if (!tryExit(0, hero_.pos.y)) hero_.pos.x = 10.0f; }
    else if (hero_.pos.x > room_.widthPx() - 8.0f) { if (!tryExit(1, hero_.pos.y)) hero_.pos.x = room_.widthPx() - 10.0f; }
    else if (hero_.pos.y < 8.0f) { if (!tryExit(2, hero_.pos.x)) hero_.pos.y = 10.0f; }
    else if (hero_.pos.y > room_.heightPx() - 8.0f) {
        if (!tryExit(3, hero_.pos.x)) {
            hurtPlayer(1, hero_.pos);
            if (hero_.hp > 0 && !hero_.pendingRespawn) {
                Vec2 safe = resolveHazardRespawnPos();
                if (canOccupyPlayerPos(safe)) {
                    hero_.pos = safe;
                    hero_.vel = {0.0f, 0.0f};
                    vfx_.fadeAlpha = 0.55f;
                    vfx_.spawnRing(hero_.pos, 54.0f, 0.28f, {0.42f, 1.0f, 0.94f, 0.9f});
                } else {
                    enterRoom(pd_.curRoomId, -1);
                }
            }
        }
    }
}

void Game::respawnAtShrine(bool countAsDeath) {
    hero_.pendingRespawn = false;
    hero_.reviveAvailable = true;
    if (pd_.trialMode) {
        hero_.hp = pd_.effectiveMaxHp(); hero_.soul = pd_.maxSoul();
        hero_.pos = room_.defaultSpawn; hero_.vel = {0.f, 0.f};
        return;
    }
    if (countAsDeath) pd_.deathCount++;
    if (pantheon_.active) {
        bool backToTitle = pantheon_.snap.valid && pantheon_.snap.fromTitle;
        restoreFromPantheon(true);
        if (!backToTitle) {
            showBanner("寻神者试炼中断", "已安全返回灵泉，可按 十字键↑ 重新调息换流派/灵玉！", 3.0f);
            audio_.playSfx(SfxId::ShrineSave);
        }
        return;
    }
    hero_.hp = pd_.effectiveMaxHp(); hero_.soul = pd_.maxSoul();
    soulVessel_.reset(1.0f);
    hero_.vel = {0.0f, 0.0f}; hero_.invulnTimer = 1.2f; hero_.hurtBlinkTimer = 0.0f;
    enterRoom(pd_.respawnRoomId.empty() ? "r1" : pd_.respawnRoomId, -1);
    bool nearAnyShrine = false;
    for (const auto& sp : room_.shrines) {
        if ((pd_.respawnPos - sp).len() < 96.0f) { nearAnyShrine = true; break; }
    }
    if (canOccupyPlayerPos(pd_.respawnPos) && (room_.shrines.empty() || nearAnyShrine)) {
        hero_.pos = pd_.respawnPos;
    } else if (!room_.shrines.empty()) {
        hero_.pos = {room_.shrines[0].x, room_.shrines[0].y - 4.0f};
        pd_.respawnPos = hero_.pos;
    }
    pd_.flushMapAtShrine();
    vfx_.spawnRing(hero_.pos, 95.0f, 0.5f, {0.35f, 1.0f, 0.88f, 1.0f});
    audio_.playSfx(SfxId::ShrineSave);
    showBanner("微光重聚", "在灵泉旁按 十字键↑ 打开调息台切换灵印、六芒星灵诀与灵玉", 2.6f);
    writeSaveFile();
}

void Game::updateEffects(float dt) {
    vfx_.update(dt, physics_, room_, hero_.pos, HeroState::kHeight * 0.5f, time_.globalTime());
}

void Game::showBanner(const std::string& title, const std::string& subtitle, float duration) {
    ui_.bannerTitle = title;
    ui_.bannerSub = subtitle;
    ui_.bannerTimer = duration;
}

void Game::bossPlaySfx(void* ctx, int sfxId, float pan, float gain) {
    auto* g = static_cast<Game*>(ctx);
    auto id = static_cast<SfxId>(sfxId);
    g->audio_.playSfx(id, pan, gain);
    if (id == SfxId::BossStagger) g->triggerHapticPattern(HapticPattern::BossStagger);
}
void Game::bossHaptics(void* ctx, int ms, int amp) { static_cast<Game*>(ctx)->triggerHaptics(ms, amp); }
void Game::bossShake(void* ctx, float intensity) { static_cast<Game*>(ctx)->vfx_.addShake(0.24f, intensity); }
void Game::bossSpawnParticle(void* ctx, Vec2 pos, Vec2 vel, float size, float life, Color col, float grav) {
    static_cast<Game*>(ctx)->vfx_.spawnParticle(pos, vel, size, life, col, grav);
}
void Game::bossSpawnRing(void* ctx, Vec2 pos, float maxR, float life, Color col) {
    static_cast<Game*>(ctx)->vfx_.spawnRing(pos, maxR, life, col);
}
void Game::bossSpawnProjectile(void* ctx, Vec2 pos, Vec2 vel, bool parryable, Color col) {
    auto* g = static_cast<Game*>(ctx);
    // Boss projectile entry: ownerId=-1 marks Boss source; stepped in updateProjectiles with continuous raycast collision.
    Projectile p; p.pos = pos; p.vel = vel; p.radius = 9.0f; p.life = 4.2f; p.parryable = parryable; p.fromPlayer = false; p.ownerId = -1; p.color = col;
    g->combat_.projectiles.push_back(p);
}

} // namespace gd
