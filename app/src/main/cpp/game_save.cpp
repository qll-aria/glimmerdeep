#include "game.h"
#include <algorithm>

namespace gd {

// =========================================================================
// THIN COORDINATOR OVER SaveManager & PlayerData
// All file I/O, migrations & build math live cleanly in SaveManager / PlayerData!
// =========================================================================

void Game::refreshSaveSlots() {
    saves_.refreshSaveSlots(world_, saveSlots_, anySlotClearedAllBosses_);
}

void Game::writeGlobalSettings() {
    saves_.writeGlobalSettings(cfg_);
}

void Game::writeSaveFile() {
    saves_.writeSaveFile(activeSlot_, pd_, pantheon_.bestTime, pantheon_.active);
}

void Game::startNewGameInSlot(int slotIdx) {
    activeSlot_ = std::clamp(slotIdx, 0, 2);
    pantheon_.active = false;
    pantheon_.snap.valid = false;
    pd_.resetForNewGame();
    pd_.recordRoomVisited("r1", true);
    hero_.reviveAvailable = true;
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = 50.0f;
    soulVessel_.reset(hero_.soul / pd_.maxSoul());
    enterRoom("r1", -1);
    pd_.respawnPos = hero_.pos;
    ui_.mode = GameMode::Playing;
    showBanner("全新萤渊之旅 · 存档 " + std::to_string(activeSlot_ + 1),
               "18 房立体大世界 · 探索古玉匣搜集 16 枚灵玉、悟道灵晶参悟 18 招灵诀！", 5.2f);
    audio_.playSfx(SfxId::MenuSelect);
    writeSaveFile();
    refreshSaveSlots();
}

void Game::loadOrStartSlot(int slotIdx) {
    activeSlot_ = std::clamp(slotIdx, 0, 2);
    pantheon_.active = false;
    pantheon_.snap.valid = false;
    pd_.trialMode = false;
    bool loadedLegacyWorldV1 = false;
    if (!saveSlots_[activeSlot_].exists ||
        !saves_.loadSaveFile(saves_.slotFilePath(activeSlot_), world_, pd_, pantheon_.bestTime, &loadedLegacyWorldV1)) {
        startNewGameInSlot(slotIdx);
        return;
    }
    hero_.reviveAvailable = true;
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = pd_.maxSoul();
    soulVessel_.reset(1.0f);
    std::string targetRoom = (!pd_.respawnRoomId.empty() && world_.findMeta(pd_.respawnRoomId)) ? pd_.respawnRoomId : "r1";
    enterRoom(targetRoom, -1);
    bool nearAnyShrine = false;
    for (const auto& sp : room_.shrines) {
        if ((pd_.respawnPos - sp).len() < 96.0f) { nearAnyShrine = true; break; }
    }
    if (!loadedLegacyWorldV1 && canOccupyPlayerPos(pd_.respawnPos) && (room_.shrines.empty() || nearAnyShrine)) {
        hero_.pos = pd_.respawnPos;
    } else if (!room_.shrines.empty()) {
        hero_.pos = {room_.shrines[0].x, room_.shrines[0].y - 4.0f};
        pd_.respawnPos = hero_.pos;
    } else {
        hero_.pos = room_.defaultSpawn;
        pd_.respawnPos = hero_.pos;
    }
    if (loadedLegacyWorldV1) {
        writeSaveFile();
        refreshSaveSlots();
    }
    ui_.mode = GameMode::Playing;
    showBanner("欢迎回到萤渊 · 存档 " + std::to_string(activeSlot_ + 1),
               (pd_.bossDefeated && pd_.vesperaDefeated && pd_.solariaDefeated)
                   ? "已通关存档全区域与收集已自动同步解锁 · Select 浏览大地图与区域详图！"
                   : "在灵泉按 十字键↑ 调息配装（灵印 / 六芒星灵诀 / 16 灵玉）", 4.2f);
    audio_.playSfx(SfxId::MenuSelect);
}

void Game::deleteSaveSlot(int slotIdx) {
    saves_.deleteSaveSlot(slotIdx);
    refreshSaveSlots();
    audio_.playSfx(SfxId::WallBreak, 0.0f, 0.65f);
    triggerHaptics(45, 160);
}

void Game::startTrialCliff() {
    pd_.trialMode = true;
    pantheon_.active = false;
    pantheon_.snap.valid = false;
    pd_.hasAirDash = pd_.hasDoubleJump = pd_.hasLumenSlam = true;
    pd_.curStyle = StyleId::Silk;
    pd_.styleSlots[0][0] = SkillId::ThreadStorm; pd_.styleSlots[0][1] = SkillId::SilkSnare;       pd_.styleSlots[0][2] = SkillId::SilkHarpoon;
    pd_.styleSlots[1][0] = SkillId::TaiChiParry; pd_.styleSlots[1][1] = SkillId::MountainBreaker; pd_.styleSlots[1][2] = SkillId::TalismanBlast;
    pd_.styleSlots[2][0] = SkillId::BlinkArrow;  pd_.styleSlots[2][1] = SkillId::StarfallNova;    pd_.styleSlots[2][2] = SkillId::OriBash;
    pd_.jadeMask = (1u << static_cast<int>(JadeId::QuickSlash)) |
                   (1u << static_cast<int>(JadeId::HedgehogJade)) |
                   (1u << static_cast<int>(JadeId::ShamanStone)) |
                   (1u << static_cast<int>(JadeId::FlowingSilk)) |
                   (1u << static_cast<int>(JadeId::Windstrider));
    hero_.reviveAvailable = true;
    pd_.heartShards = 0;
    pd_.spiritRefines = 0;
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = pd_.maxSoul();
    soulVessel_.reset(1.0f);
    combat_.dummy.reset();
    pd_.brokenTiles.clear();
    pd_.collectedIds.clear();
    enterRoom("r_cliff", -1);
    ui_.mode = GameMode::Playing;
    showBanner("试炼崖 · 全解锁演武场", "3 灵印 / 18 灵诀 / 16 灵玉全解锁 · 灵泉旁按 十字键↑ 自由配装（不干扰任何存档）", 4.5f);
    audio_.playSfx(SfxId::ShriekCast);
}

void Game::exitTrialCliffToTitle() {
    pantheon_.active = false;
    pantheon_.snap.valid = false;
    pd_.resetForNewGame();
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = pd_.maxSoul();
    refreshSaveSlots();
    std::string titleRoom = (saveSlots_[0].exists && world_.findMeta(saveSlots_[0].roomId)) ? saveSlots_[0].roomId : "r1";
    enterRoom(titleRoom, -1);
    enterOverlay(GameMode::Title);
    audio_.setMood(MusicMood::Title);
}

void Game::startPantheonRush(bool fromTitle) {
    if (!pantheon_.snap.valid) {
        pantheon_.snap.valid = true;
        pantheon_.snap.fromTitle = fromTitle;
        pantheon_.snap.roomId = pd_.curRoomId.empty() ? "r12" : pd_.curRoomId;
        pantheon_.snap.hasDash = pd_.hasAirDash;
        pantheon_.snap.hasDbl = pd_.hasDoubleJump;
        pantheon_.snap.hasSlam = pd_.hasLumenSlam;
        pantheon_.snap.visited = pd_.visitedRooms;
        pantheon_.snap.mapped = pd_.mappedRooms;
    }
    pd_.trialMode = false;
    pantheon_.active = true;
    pantheon_.stage = 1;
    pantheon_.hits = 0;
    pantheon_.timer = 0.0f;
    hero_.reviveAvailable = true;
    pd_.hasAirDash = pd_.hasDoubleJump = pd_.hasLumenSlam = true;
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = 66.0f;
    ui_.mode = GameMode::Playing;
    enterRoom("r10", 0);
    showBanner("寻神者：三神连战 · 第 1/3 战", std::string("当前流派：") + styleShortName(pd_.curStyle), 3.0f);
    audio_.playSfx(SfxId::ShriekCast);
}

void Game::restoreFromPantheon(bool goToHallIfUnlocked) {
    bool fromTitle = pantheon_.snap.valid && pantheon_.snap.fromTitle;
    pantheon_.active = false;
    std::string targetRoom = pd_.respawnRoomId.empty() ? "r1" : pd_.respawnRoomId;
    if (pantheon_.snap.valid) {
        pd_.hasAirDash = pantheon_.snap.hasDash;
        pd_.hasDoubleJump = pantheon_.snap.hasDbl;
        pd_.hasLumenSlam = pantheon_.snap.hasSlam;
        pd_.visitedRooms = pantheon_.snap.visited;
        pd_.mappedRooms = pantheon_.snap.mapped;
        targetRoom = pantheon_.snap.roomId;
        pantheon_.snap.valid = false;
        pantheon_.snap.fromTitle = false;
    }
    if (fromTitle) {
        hero_.hp = pd_.effectiveMaxHp();
        hero_.soul = pd_.maxSoul();
        soulVessel_.reset(1.0f);
        hero_.reviveAvailable = true;
        hero_.vel = {0.0f, 0.0f};
        pantheon_.stage = 0;
        ui_.titleCursor = 0;
        ui_.pauseInSettings = false;
        hero_.pendingRespawn = false;
        refreshSaveSlots();
        enterOverlay(GameMode::Title);
        audio_.setMood(MusicMood::Title);
        return;
    }
    if (goToHallIfUnlocked && pd_.visitedRooms.count("r12")) targetRoom = "r12";
    hero_.hp = pd_.effectiveMaxHp();
    hero_.soul = pd_.maxSoul();
    soulVessel_.reset(1.0f);
    hero_.reviveAvailable = true;
    enterRoom(targetRoom, -1);
}

// =========================================================================
// BUILD ACTIONS (Delegate math to PlayerData, trigger audio/haptics feedback!)
// =========================================================================

void Game::toggleJade(JadeId id) {
    auto res = pd_.toggleJade(id);
    if (res == PlayerData::JadeToggleResult::Unequipped) {
        hero_.hp = std::min(hero_.hp, pd_.effectiveMaxHp());
        audio_.playSfx(SfxId::MenuMove);
    } else if (res == PlayerData::JadeToggleResult::Equipped) {
        if (id == JadeId::UnbreakableHeart) hero_.hp = std::min(pd_.effectiveMaxHp(), hero_.hp + 2);
        audio_.playSfx(SfxId::MenuSelect);
        triggerHaptics(25, 135);
    } else {
        audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
    }
}

void Game::bindSkillToSlot(SkillId sk, int slotIdx) {
    if (pd_.bindSkillToSlot(sk, slotIdx)) {
        audio_.playSfx(SfxId::MenuSelect);
        triggerHaptics(22, 125);
    } else {
        audio_.playSfx(SfxId::MenuMove);
    }
}

void Game::cycleWheelSkillBinding(SkillId sk) {
    if (pd_.cycleWheelSkillBinding(sk)) {
        audio_.playSfx(SfxId::MenuSelect);
        triggerHaptics(22, 125);
    } else {
        audio_.playSfx(SfxId::MenuMove);
    }
}

bool Game::tryUnlockStyle(StyleId s) {
    if (pd_.isStyleUnlocked(s)) return true;
    if (!pd_.tryUnlockStyle(s)) {
        audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
        return false;
    }
    audio_.playSfx(SfxId::Unlock);
    triggerHapticPattern(HapticPattern::AbilityUnlock);
    writeSaveFile();
    return true;
}

bool Game::tryUnlockSkill(SkillId sk) {
    if (pd_.isSkillUnlocked(sk)) return true;
    if (!pd_.tryUnlockSkill(sk)) {
        audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
        return false;
    }
    audio_.playSfx(SfxId::Unlock);
    triggerHaptics(45, 180);
    writeSaveFile();
    return true;
}

bool Game::tryRefineSpirit() {
    if (!pd_.tryRefineSpirit()) {
        audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
        return false;
    }
    hero_.soul = pd_.maxSoul();
    audio_.playSfx(SfxId::Unlock);
    triggerHaptics(65, 200);
    writeSaveFile();
    return true;
}

} // namespace gd
