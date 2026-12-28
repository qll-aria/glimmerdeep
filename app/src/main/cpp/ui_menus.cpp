#include "game.h"
#include "ui_chrome.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gd {

namespace {
constexpr float kTitleCenterX      = kVirtualW * 0.5f;
constexpr float kTitleMenuCY3      = 366.0f;
constexpr float kTitleMenuCY4      = 350.0f;
constexpr float kTitleMenuStepY    = 36.0f;

constexpr float kPauseRowStep      = 48.0f;
constexpr float kSettingsTabCY0    = 160.0f;
constexpr float kSettingsTabStep   = 56.0f;
constexpr float kSettingsRowCY0    = 148.0f;
constexpr float kSettingsRowStep   = 56.0f;
constexpr float kVictoryRowCY0     = 307.0f;
constexpr float kVictoryRowStep    = 44.0f;

struct PauseActionItem {
    int id = 0;
    const char* label = "";
    bool goldAccent = false;
    bool hasSubArrow = false;
};

struct SettingItem {
    int id = 0;
    const char* label = "";
    bool isSlider = false;
    float normVal = 0.0f;
    std::string valueText;
};

std::string fmtInt(float v) {
    char b[16]; std::snprintf(b, sizeof(b), "%.0f", v); return std::string(b);
}
std::string fmtPct(float v) {
    char b[16]; std::snprintf(b, sizeof(b), "%d%%", static_cast<int>(std::round(v * 100.f))); return std::string(b);
}

int settingsRowCountForCat(int cat) {
    switch (cat) {
        case 0: return 5;
        case 1: return 2;
        case 2: return 2;
        case 3: return 4;
        default: return 2;
    }
}

} // namespace

// =========================================================================
// SMOOTH 120HZ UI ANIMATIONS
// =========================================================================

void Game::updateUiAnims(float dt) {
    float fast = std::min(1.0f, dt * 16.0f);
    float smooth = std::min(1.0f, dt * 12.0f);

    ui_.anim.overlayAlpha = lerpf(ui_.anim.overlayAlpha, 1.0f, std::min(1.0f, dt * 11.0f));
    ui_.anim.mapZoom      = lerpf(ui_.anim.mapZoom, (ui_.mode == GameMode::FullMap) ? 1.0f : 0.88f, smooth);
    float titleStartCY = anySlotClearedAllBosses_ ? kTitleMenuCY4 : kTitleMenuCY3;
    ui_.anim.titleBarY    = lerpf(ui_.anim.titleBarY, titleStartCY + ui_.titleCursor * kTitleMenuStepY, fast);
    ui_.anim.saveBarY     = lerpf(ui_.anim.saveBarY,  126.0f + ui_.saveCursor * 114.0f, fast);
    ui_.anim.victoryBarY  = lerpf(ui_.anim.victoryBarY, kVictoryRowCY0 + ui_.victoryCursor * kVictoryRowStep, fast);

    if (ui_.mode == GameMode::Paused) {
        ui_.anim.settingsFade = lerpf(ui_.anim.settingsFade, 1.0f, std::min(1.0f, dt * 13.0f));
        ui_.anim.pauseBarY    = lerpf(ui_.anim.pauseBarY, static_cast<float>(ui_.pauseCursor) * kPauseRowStep, fast);
        ui_.anim.settingsTabY = lerpf(ui_.anim.settingsTabY, kSettingsTabCY0 + ui_.settingsCat * kSettingsTabStep, fast);
        ui_.anim.settingsRowY = lerpf(ui_.anim.settingsRowY, kSettingsRowCY0 + ui_.settingsRow * kSettingsRowStep, fast);
    }

    static constexpr float kTabX[3] = {342.0f, 480.0f, 618.0f};
    ui_.anim.shrineTabX    = lerpf(ui_.anim.shrineTabX, kTabX[std::clamp(ui_.shrineTab, 0, 2)], fast);
    ui_.anim.shrineTabFade = lerpf(ui_.anim.shrineTabFade, 1.0f, std::min(1.0f, dt * 10.0f));
    ui_.anim.crestOffset   = lerpf(ui_.anim.crestOffset, 0.0f, std::min(1.0f, dt * 11.0f));
    ui_.anim.wheelTextFade = lerpf(ui_.anim.wheelTextFade, 1.0f, std::min(1.0f, dt * 10.0f));
    ui_.anim.jadeCardPop   = lerpf(ui_.anim.jadeCardPop, 1.0f, std::min(1.0f, dt * 13.0f));
    if (ui_.mode == GameMode::ShrineMenu && ui_.shrineTab == 1) {
        ui_.anim.wheelPreviewTime += dt;
        if (ui_.anim.wheelPreviewTime > 1000.0f) ui_.anim.wheelPreviewTime -= 500.0f;
    }

    int wIdx = std::clamp(ui_.shrineCursor, 0, 5);
    for (int i = 0; i < 6; ++i) {
        float tgt = (ui_.shrineTab == 1 && i == wIdx) ? 1.18f : 0.88f;
        ui_.anim.wheelOrbScale[i] = lerpf(ui_.anim.wheelOrbScale[i], tgt, fast);
    }

    static constexpr float kJadeRowY[4]  = {218.0f, 286.0f, 354.0f, 422.0f};
    static constexpr float kJadeRowX0[4] = {118.0f, 160.0f, 118.0f, 160.0f};
    for (int i = 0; i < static_cast<int>(JadeId::Count); ++i) {
        float tgt = pd_.hasJade(static_cast<JadeId>(i)) ? 1.0f : 0.0f;
        ui_.anim.jadeLit[i] = lerpf(ui_.anim.jadeLit[i], tgt, std::min(1.0f, dt * 15.0f));
    }
    int jIdx = std::clamp(ui_.shrineCursor, 0, static_cast<int>(JadeId::Count) - 1);
    int jRow = jIdx / 4, jCol = jIdx % 4;
    bool jOwned = pd_.hasOwnedJade(static_cast<JadeId>(jIdx));
    float curLift = jOwned ? lerpf(-15.5f, 1.2f, ui_.anim.jadeLit[jIdx]) : 12.0f;
    ui_.anim.jadeCursorX = lerpf(ui_.anim.jadeCursorX, kJadeRowX0[jRow] + jCol * 94.0f, fast);
    ui_.anim.jadeCursorY = lerpf(ui_.anim.jadeCursorY, kJadeRowY[jRow] + curLift, fast);
    ui_.mapDetailAnim = lerpf(ui_.mapDetailAnim, (ui_.mode == GameMode::FullMap && ui_.mapDetailMode) ? 1.0f : 0.0f, fast);
}

// =========================================================================
// TITLE & 3-SLOT SAVE SELECT
// =========================================================================

void Game::updateTitle(float dt) {
    updateEffects(dt);
    float maxX = std::max(0.0f, room_.widthPx() - kVirtualW);
    float maxY = std::max(0.0f, room_.heightPx() - kVirtualH);
    camPos_.x = maxX * (0.5f + 0.22f * std::sin(time_.globalTime() * 0.18f));
    camPos_.y = maxY * 0.52f;

    int itemCount = anySlotClearedAllBosses_ ? 4 : 3;
    int layoutRowIdx = itemCount - 1;
    if (input_.pressed(Action::Up))   { ui_.titleCursor = (ui_.titleCursor + itemCount - 1) % itemCount; audio_.playSfx(SfxId::MenuMove); }
    if (input_.pressed(Action::Down)) { ui_.titleCursor = (ui_.titleCursor + 1) % itemCount; audio_.playSfx(SfxId::MenuMove); }

    int lrDir = (input_.pressed(Action::Left) || input_.pressed(Action::TabLeft)) ? -1
              : ((input_.pressed(Action::Right) || input_.pressed(Action::TabRight)) ? 1 : 0);
    if (lrDir != 0 && ui_.titleCursor == layoutRowIdx) {
        cfg_.nintendoLayout = !cfg_.nintendoLayout;
        audio_.playSfx(SfxId::MenuSelect);
        writeGlobalSettings();
        return;
    }

    bool startOnly = input_.pressed(Action::Pause) && !input_.pressed(Action::Cancel);
    if (input_.pressed(Action::Confirm) || startOnly) {
        if (ui_.titleCursor == 0) {
            refreshSaveSlots();
            ui_.saveCursor = activeSlot_;
            ui_.saveActionIdx = 0;
            ui_.deleteConfirmSlot = -1;
            enterOverlay(GameMode::SaveSelect);
            audio_.playSfx(SfxId::MenuSelect);
        } else if (ui_.titleCursor == 1) {
            startTrialCliff();
        } else if (anySlotClearedAllBosses_ && ui_.titleCursor == 2) {
            int chosen = -1;
            int prefSlot = std::clamp(activeSlot_, 0, 2);
            if (saveSlots_[prefSlot].exists && saveSlots_[prefSlot].bossesCleared >= 3) chosen = prefSlot;
            else if (saveSlots_[ui_.saveCursor].exists && saveSlots_[ui_.saveCursor].bossesCleared >= 3) chosen = ui_.saveCursor;
            else {
                for (int i = 0; i < 3; ++i) {
                    if (saveSlots_[i].exists && saveSlots_[i].bossesCleared >= 3) { chosen = i; break; }
                }
            }
            if (chosen >= 0) {
                activeSlot_ = chosen;
                saves_.loadSaveFile(saves_.slotFilePath(chosen), world_, pd_, pantheon_.bestTime);
                startPantheonRush(true);
            }
        } else {
            cfg_.nintendoLayout = !cfg_.nintendoLayout;
            audio_.playSfx(SfxId::MenuSelect);
            writeGlobalSettings();
        }
    }
}

void Game::updateSaveSelect(float dt) {
    updateEffects(dt);
    if (ui_.deleteConfirmSlot >= 0) {
        if (input_.physicalConfirmPressed()) {
            deleteSaveSlot(ui_.deleteConfirmSlot);
            ui_.deleteConfirmSlot = -1;
            ui_.saveActionIdx = 0;
        } else if (input_.pressed(Action::Cancel) || input_.pressed(Action::Pause)) {
            ui_.deleteConfirmSlot = -1;
            audio_.playSfx(SfxId::MenuMove);
        }
        return;
    }

    if (input_.pressed(Action::Cancel) || input_.pressed(Action::Pause)) {
        enterOverlay(GameMode::Title);
        audio_.playSfx(SfxId::MenuMove);
        return;
    }
    if (input_.pressed(Action::Up)) {
        ui_.saveCursor = (ui_.saveCursor + 2) % 3;
        ui_.saveActionIdx = 0;
        audio_.playSfx(SfxId::MenuMove);
    }
    if (input_.pressed(Action::Down)) {
        ui_.saveCursor = (ui_.saveCursor + 1) % 3;
        ui_.saveActionIdx = 0;
        audio_.playSfx(SfxId::MenuMove);
    }
    if (saveSlots_[ui_.saveCursor].exists) {
        if (input_.pressed(Action::Left) && ui_.saveActionIdx != 0) {
            ui_.saveActionIdx = 0;
            audio_.playSfx(SfxId::MenuMove);
        } else if (input_.pressed(Action::Right) && ui_.saveActionIdx != 1) {
            ui_.saveActionIdx = 1;
            audio_.playSfx(SfxId::MenuMove);
        }
    } else {
        ui_.saveActionIdx = 0;
    }

    if (input_.pressed(Action::Confirm)) {
        if (saveSlots_[ui_.saveCursor].exists && ui_.saveActionIdx == 1) {
            ui_.deleteConfirmSlot = ui_.saveCursor;
            audio_.playSfx(SfxId::MenuMove);
        } else {
            loadOrStartSlot(ui_.saveCursor);
        }
    } else if (input_.pressed(Action::Skill1) && saveSlots_[ui_.saveCursor].exists) {
        ui_.deleteConfirmSlot = ui_.saveCursor;
        audio_.playSfx(SfxId::MenuMove);
    }
}

// =========================================================================
// TWO-STAGE PAUSE CURTAIN & SPACIOUS TWO-COLUMN SETTINGS
// =========================================================================

void Game::updatePaused(float /*dt*/) {
    if (input_.pressed(Action::Pause)) {
        ui_.pauseInSettings = false;
        ui_.mode = GameMode::Playing;
        writeGlobalSettings();
        writeSaveFile();
        audio_.playSfx(SfxId::MenuMove);
        return;
    }

    if (ui_.pauseInSettings) {
        if (input_.pressed(Action::Cancel)) {
            ui_.pauseInSettings = false;
            ui_.anim.settingsFade = 0.0f;
            writeGlobalSettings();
            audio_.playSfx(SfxId::MenuMove);
            return;
        }
        if (input_.pressed(Action::TabLeft)) {
            ui_.settingsCat = (ui_.settingsCat + 3) % 4;
            ui_.settingsRow = 0;
            ui_.anim.settingsFade = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
            return;
        }
        if (input_.pressed(Action::TabRight)) {
            ui_.settingsCat = (ui_.settingsCat + 1) % 4;
            ui_.settingsRow = 0;
            ui_.anim.settingsFade = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
            return;
        }

        int nRows = settingsRowCountForCat(ui_.settingsCat);
        ui_.settingsRow = std::clamp(ui_.settingsRow, 0, nRows - 1);
        if (input_.pressed(Action::Up))   { ui_.settingsRow = (ui_.settingsRow + nRows - 1) % nRows; audio_.playSfx(SfxId::MenuMove); }
        if (input_.pressed(Action::Down)) { ui_.settingsRow = (ui_.settingsRow + 1) % nRows;         audio_.playSfx(SfxId::MenuMove); }

        int dir = input_.pressed(Action::Left) ? -1 : (input_.pressed(Action::Right) ? 1 : 0);
        bool confirm = input_.pressed(Action::Confirm);
        if (dir == 0 && !confirm) return;

        int settingId = ui_.settingsCat * 100 + ui_.settingsRow;
        auto changed = [&]() {
            writeGlobalSettings();
            audio_.playSfx(SfxId::MenuMove);
        };

        switch (settingId) {
            case 0:
                cfg_.targetFps = (cfg_.targetFps <= 60) ? 120 : 60;
                applyTargetFps();
                changed();
                return;
            case 1:
                if (dir != 0) { cfg_.bloomIntensity = clampf(cfg_.bloomIntensity + dir * 0.1f, 0.2f, 1.8f); changed(); }
                return;
            case 2:
                cfg_.showFps = !cfg_.showFps;
                changed();
                return;
            case 3:
                cfg_.showSpeedrunTimer = !cfg_.showSpeedrunTimer;
                changed();
                return;
            case 4:
                cfg_.showDebugOverlay = !cfg_.showDebugOverlay;
                changed();
                return;
            case 100:
                cfg_.nintendoLayout = !cfg_.nintendoLayout;
                changed();
                return;
            case 101:
                cfg_.hapticsEnabled = !cfg_.hapticsEnabled;
                if (cfg_.hapticsEnabled) triggerHaptics(30, 150);
                changed();
                return;
            case 200:
                if (dir != 0) { cfg_.sfxVolume = clampf(cfg_.sfxVolume + dir * 0.1f, 0.0f, 1.0f); audio_.setVolumes(cfg_.sfxVolume, cfg_.bgmVolume); changed(); }
                return;
            case 201:
                if (dir != 0) { cfg_.bgmVolume = clampf(cfg_.bgmVolume + dir * 0.1f, 0.0f, 1.0f); audio_.setVolumes(cfg_.sfxVolume, cfg_.bgmVolume); changed(); }
                return;
            case 300:
                if (dir != 0) { cfg_.runSpeed = clampf(cfg_.runSpeed + dir * 15.0f, 220.0f, 460.0f); changed(); }
                return;
            case 301:
                if (dir != 0) { cfg_.jumpVel = clampf(cfg_.jumpVel + dir * 20.0f, 500.0f, 780.0f); changed(); }
                return;
            case 302:
                if (dir != 0) { cfg_.dashSpeed = clampf(cfg_.dashSpeed + dir * 40.0f, 600.0f, 1080.0f); changed(); }
                return;
            case 303:
                if (confirm) {
                    const PhysicsConfig defaults{};
                    cfg_.runSpeed = defaults.runSpeed;
                    cfg_.jumpVel = defaults.jumpVel;
                    cfg_.dashSpeed = defaults.dashSpeed;
                    writeGlobalSettings();
                    audio_.playSfx(SfxId::MenuSelect);
                }
                return;
            default: return;
        }
    }

    if (input_.pressed(Action::Cancel)) {
        ui_.mode = GameMode::Playing;
        writeGlobalSettings();
        writeSaveFile();
        audio_.playSfx(SfxId::MenuMove);
        return;
    }

    std::vector<PauseActionItem> items;
    items.reserve(6);
    items.push_back({0, "继续游戏", false, false});
    if (!pantheon_.active) {
        if (isNearShrine() || pd_.trialMode) {
            items.push_back({2, "灵泉调息台", true, false});
        } else if (!isCurrentBossActive()) {
            items.push_back({2, "传回最近灵泉", false, false});
        }
    } else {
        items.push_back({2, "退出三神连战", false, false});
    }
    if (pd_.trialMode) {
        items.push_back({1, "重置木桩数据", false, false});
    } else if (pd_.solariaDefeated && !pantheon_.active && !isCurrentBossActive()) {
        items.push_back({1, "寻神者 · 三神连战", true, false});
    }
    items.push_back({10, "系统设置", false, true});
    items.push_back({99, pd_.trialMode ? "退出试炼崖" : (pantheon_.active ? "退出连战回主菜单" : "保存并返回主菜单"), false, false});

    int n = static_cast<int>(items.size());
    ui_.pauseCursor = std::clamp(ui_.pauseCursor, 0, n - 1);
    if (input_.pressed(Action::Up))   { ui_.pauseCursor = (ui_.pauseCursor + n - 1) % n; audio_.playSfx(SfxId::MenuMove); }
    if (input_.pressed(Action::Down)) { ui_.pauseCursor = (ui_.pauseCursor + 1) % n;     audio_.playSfx(SfxId::MenuMove); }

    if (input_.pressed(Action::Confirm)) {
        audio_.playSfx(SfxId::MenuSelect);
        int id = items[ui_.pauseCursor].id;
        if (id == 0) {
            ui_.mode = GameMode::Playing;
            writeGlobalSettings();
            writeSaveFile();
        } else if (id == 10) {
            ui_.pauseInSettings = true;
            ui_.settingsRow = 0;
            ui_.anim.settingsFade = 0.0f;
            ui_.anim.settingsRowY = kSettingsRowCY0;
            ui_.anim.settingsTabY = kSettingsTabCY0 + ui_.settingsCat * kSettingsTabStep;
        } else if (id == 1) {
            if (pd_.trialMode) {
                combat_.dummy.reset();
                for (auto& e : combat_.enemies) e.internalDmg = 0;
                hero_.hp = pd_.effectiveMaxHp(); hero_.soul = pd_.maxSoul();
                ui_.mode = GameMode::Playing;
            } else {
                startPantheonRush();
            }
        } else if (id == 2) {
            if (pantheon_.active) {
                ui_.mode = GameMode::Playing;
                restoreFromPantheon(true);
            } else if (isNearShrine() || pd_.trialMode) {
                if (!pd_.trialMode) {
                    int newlyMapped = pd_.flushMapAtShrine();
                    if (newlyMapped > 0) {
                        events_.emit({EventKind::MapCartographyUpdated, hero_.pos, {0.0f, 0.0f}, newlyMapped, false, pd_.curRoomId});
                    }
                    writeSaveFile();
                }
                enterOverlay(GameMode::ShrineMenu);
                ui_.shrineTab = 0;
                ui_.shrineCursor = static_cast<int>(pd_.curStyle);
                hero_.hp = pd_.effectiveMaxHp();
                hero_.soul = pd_.maxSoul();
                hero_.reviveAvailable = true;
                audio_.playSfx(SfxId::ShrineSave);
            } else {
                ui_.mode = GameMode::Playing;
                respawnAtShrine(false);
            }
        } else if (id == 99) {
            writeGlobalSettings();
            if (pd_.trialMode) {
                exitTrialCliffToTitle();
                return;
            }
            if (pantheon_.active) {
                restoreFromPantheon(false);
            } else {
                writeSaveFile();
            }
            refreshSaveSlots();
            enterOverlay(GameMode::Title);
            audio_.setMood(MusicMood::Title);
        }
    }
}

void Game::updateFullMap(float /*dt*/) {
    if (input_.pressed(Action::Map) || input_.pressed(Action::Pause)) {
        ui_.mapDetailMode = false;
        ui_.mode = GameMode::Playing;
        audio_.playSfx(SfxId::MenuMove);
        return;
    }
    if (ui_.mapDetailMode) {
        if (input_.pressed(Action::Cancel)) {
            ui_.mapDetailMode = false;
            audio_.playSfx(SfxId::MenuMove);
        } else if (input_.pressed(Action::TabLeft) || input_.pressed(Action::Left)) {
            cycleDetailMapRoom(-1);
        } else if (input_.pressed(Action::TabRight) || input_.pressed(Action::Right)) {
            cycleDetailMapRoom(1);
        }
        return;
    }

    if (input_.pressed(Action::Cancel)) {
        ui_.mode = GameMode::Playing;
        audio_.playSfx(SfxId::MenuMove);
        return;
    }
    if (input_.pressed(Action::Left))  moveMapCursor(-1, 0);
    if (input_.pressed(Action::Right)) moveMapCursor(1, 0);
    if (input_.pressed(Action::Up))    moveMapCursor(0, -1);
    if (input_.pressed(Action::Down))  moveMapCursor(0, 1);

    if (input_.pressed(Action::Confirm)) {
        if (pd_.isRoomMapped(ui_.mapSelectedRoomId) && world_.findMeta(ui_.mapSelectedRoomId)) {
            ui_.mapDetailMode = true;
            audio_.playSfx(SfxId::MenuSelect);
        }
    }
}

void Game::updateAbilityPopup(float dt) {
    updateEffects(dt);
    if (ui_.popupTimer > 0.0f) { ui_.popupTimer -= dt; return; }
    if (input_.pressed(Action::Confirm) || input_.pressed(Action::Jump) || input_.pressed(Action::Slash)) {
        ui_.mode = GameMode::Playing; audio_.playSfx(SfxId::MenuSelect);
    }
}

void Game::updateVictory(float dt) {
    updateEffects(dt);
    if (rng_.next01() < 0.45f) {
        vfx_.spawnParticle({camPos_.x + rng_.range(0.f, kVirtualW), camPos_.y + kVirtualH + 10.f},
                           {rng_.range(-18.f, 18.f), rng_.range(-95.f, -35.f)}, rng_.range(2.5f, 5.5f), 2.4f, {1.0f, 0.88f, 0.45f, 0.9f}, -10.f);
    }
    if (input_.pressed(Action::Up))   { ui_.victoryCursor = (ui_.victoryCursor + 2) % 3; audio_.playSfx(SfxId::MenuMove); }
    if (input_.pressed(Action::Down)) { ui_.victoryCursor = (ui_.victoryCursor + 1) % 3; audio_.playSfx(SfxId::MenuMove); }
    if (input_.pressed(Action::Confirm)) {
        audio_.playSfx(SfxId::MenuSelect);
        if (ui_.victoryCursor == 0) {
            ui_.mode = GameMode::Playing;
            if (pantheon_.active) restoreFromPantheon(true);
            else enterRoom("r12", -1);
        } else if (ui_.victoryCursor == 1) {
            startPantheonRush();
        } else {
            if (pantheon_.active) restoreFromPantheon(false);
            refreshSaveSlots();
            enterOverlay(GameMode::Title);
            audio_.setMood(MusicMood::Title);
        }
    }
}

// =========================================================================
// OVERLAY RENDERING — NINE-SOLS EDITORIAL TITLE + TWO-STAGE PAUSE/SETTINGS
// =========================================================================

void Game::renderTitleOverlay() {
    const float gTime = time_.globalTime();
    float a = ui_.anim.overlayAlpha;

    float swX = std::sin(gTime * 0.24f) * 5.0f;
    float swY = std::cos(gTime * 0.19f) * 2.5f;
    if (renderer_.hasTitleKeyArt()) {
        renderer_.drawTitleKeyArt(-12.f + swX, -6.f + swY, kVirtualW + 24.f, kVirtualH + 12.f, 1.0f);
    } else {
        ui::drawAtmosphericBackdrop(renderer_, a, 0.62f, {0.42f, 0.22f, 0.16f, 0.18f});
        renderer_.flushUiLayer();
    }

    if (renderer_.hasTitleLogo()) {
        constexpr float kLogoW = 344.f;
        constexpr float kLogoH = 141.f;
        renderer_.drawTitleLogo(kTitleCenterX - kLogoW * 0.5f, 38.f, kLogoW, kLogoH, a);
    } else {
        renderer_.drawTextUtf8("萤  渊", kTitleCenterX, 46.f, 54.f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
        renderer_.drawAscii("GLIMMERDEEP", kTitleCenterX, 118.f, 1.6f, ui::kGold.withAlpha(a), TextAlign::Center);
    }

    float sunX = 727.f + swX;
    float sunY = 196.f + swY;
    float spireX = 726.f + swX;
    float spireY = 172.f + swY;

    float sunPulse   = 0.5f + 0.5f * std::sin(gTime * 1.15f);
    float spirePulse = 0.5f + 0.5f * std::sin(gTime * 2.30f + 0.8f);

    renderer_.drawSoftGlow(sunX, sunY, 198.f + sunPulse * 20.f,
                           {1.00f, 0.72f, 0.34f, (0.09f + 0.055f * sunPulse) * a});
    renderer_.drawSoftGlow(spireX, spireY, 44.f + spirePulse * 10.f,
                           {1.00f, 0.90f, 0.58f, (0.20f + 0.14f * spirePulse) * a});
    renderer_.drawSoftGlow(spireX, spireY - 26.f, 24.f + spirePulse * 6.f,
                           {1.00f, 0.94f, 0.72f, (0.14f + 0.10f * spirePulse) * a});

    for (int r = 0; r < 3; ++r) {
        float rf = static_cast<float>(r);
        float rayBreath = 0.55f + 0.45f * std::sin(gTime * (0.62f + 0.18f * rf) + rf * 2.1f);
        float rx = sunX - 88.f - rf * 112.f + std::sin(gTime * 0.35f + rf) * 14.f;
        float ry = sunY + 58.f + rf * 62.f;
        renderer_.drawSoftGlow(rx, ry, 118.f + rf * 24.f,
                               {1.00f, 0.74f, 0.36f, (0.048f + 0.028f * rayBreath) * a});
    }

    for (int i = 0; i < 30; ++i) {
        float fi = static_cast<float>(i);
        bool nearLayer = (i >= 18);
        float spd = nearLayer ? (0.052f + 0.018f * (i % 4)) : (0.026f + 0.012f * (i % 5));
        float cycle = std::fmod(gTime * spd + fi * 0.137f, 1.0f);
        float baseX = nearLayer
            ? (kVirtualW * (0.20f + std::fmod(fi * 0.193f, 0.78f)))
            : (kVirtualW * (0.34f + std::fmod(fi * 0.171f, 0.64f)));
        float driftX = -cycle * (nearLayer ? 82.f : 44.f)
                     + std::sin(gTime * (0.9f + 0.25f * (i % 4)) + fi * 1.9f) * (nearLayer ? 19.f : 11.f);
        float fx = baseX + driftX;
        if (fx < -16.f) fx += kVirtualW + 32.f;
        float fy = (nearLayer ? 548.f : 510.f) - cycle * (nearLayer ? 450.f : 395.f);

        float env = std::sin(cycle * kPi);
        float tw = (0.52f + 0.48f * std::sin(gTime * (3.2f + 0.65f * (i % 4)) + fi * 2.3f)) * env;
        Color ec = (i % 3 == 0)
            ? Color{1.00f, 0.94f, 0.68f, tw * (nearLayer ? 0.96f : 0.74f) * a}
            : ((i % 3 == 1)
                ? Color{1.00f, 0.72f, 0.30f, tw * (nearLayer ? 0.92f : 0.68f) * a}
                : Color{1.00f, 0.50f, 0.24f, tw * (nearLayer ? 0.86f : 0.58f) * a});

        float glowRad = nearLayer ? (14.5f + (i % 3) * 4.0f) : (8.5f + (i % 2) * 3.0f);
        float coreRad = nearLayer ? (1.75f + (i % 2) * 0.65f) : (1.15f + (i % 2) * 0.40f);
        renderer_.drawSoftGlow(fx, fy, glowRad, ec.withAlpha(ec.a * 0.52f));
        renderer_.drawCircle(fx, fy, coreRad, ec, false);
    }

    for (int p = 0; p < 10; ++p) {
        float fp = static_cast<float>(p);
        float spd = 0.048f + 0.014f * (p % 4);
        float cyc = std::fmod(gTime * spd + fp * 0.211f, 1.0f);
        float px = -20.f + cyc * (kVirtualW * 0.88f) + std::sin(gTime * 1.4f + fp * 1.7f) * 22.f;
        float py = (42.f + std::fmod(fp * 79.f, 340.f))
                 + cyc * 140.f
                 + std::sin(gTime * (2.2f + 0.3f * (p % 3)) + fp * 2.9f) * 16.f;
        float env = std::sin(cyc * kPi);
        float ang = gTime * (1.8f + 0.55f * (p % 3)) + fp * 1.3f;
        float flutter = 0.45f + 0.55f * std::fabs(std::cos(gTime * 3.4f + fp * 2.1f));
        Color pc = (p % 2 == 0)
            ? Color{0.92f, 0.30f, 0.26f, env * 0.82f * a}
            : Color{1.00f, 0.54f, 0.34f, env * 0.76f * a};
        renderer_.drawRotatedRect(px, py, 6.2f + (p % 3) * 1.4f, (2.6f + (p % 2) * 0.7f) * flutter, ang, pc, false);
    }

    std::vector<std::string> items;
    items.push_back("开始游戏");
    items.push_back("试炼崖演武");
    if (anySlotClearedAllBosses_) items.push_back("寻神者 · 三神连战");
    items.push_back(std::string("按键布局 · ") + (cfg_.nintendoLayout ? "任天堂" : "Xbox"));

    int n = static_cast<int>(items.size());
    float menuStartCY = anySlotClearedAllBosses_ ? kTitleMenuCY4 : kTitleMenuCY3;
    float menuMidCY   = menuStartCY + static_cast<float>(n - 1) * kTitleMenuStepY * 0.5f;

    renderer_.drawSoftGlow(kTitleCenterX, menuMidCY, 206.f, {0.048f, 0.016f, 0.022f, 0.60f * a});

    constexpr float kFocusW = 248.f;
    constexpr float kFocusH = 32.f;
    ui::drawFeatheredFocusBar(renderer_, kTitleCenterX - kFocusW * 0.5f, ui_.anim.titleBarY - kFocusH * 0.5f,
                              kFocusW, kFocusH,
                              {0.18f, 0.085f, 0.065f, 0.54f}, {1.00f, 0.84f, 0.48f, 0.94f},
                              a, true, true);

    for (int i = 0; i < n; ++i) {
        bool sel = (i == ui_.titleCursor);
        float itemCY = menuStartCY + i * kTitleMenuStepY;
        Color col = sel ? Color{1.00f, 0.96f, 0.88f, a} : Color{0.86f, 0.77f, 0.68f, 0.86f * a};
        renderer_.drawTextUtf8CenteredY(items[i], kTitleCenterX, itemCY,
                                        sel ? 17.2f : 15.6f, col, TextAlign::Center, sel);
    }

    float hintY = 510.f;
    renderer_.drawAsciiCenteredY("Ver. 0.0  -  GLIMMERDEEP  -  RP6", 48.f, hintY, 1.00f,
                                 {0.82f, 0.70f, 0.58f, 0.62f * a}, TextAlign::Left);

    if (ui_.titleCursor == n - 1) {
        ui::drawKeyBadge(renderer_, 776.f, hintY, 38.f, 19.f, "L/R", {0.92f, 0.74f, 0.44f, 0.82f}, a);
        renderer_.drawTextUtf8CenteredY("切换", 802.f, hintY, 12.0f, {0.92f, 0.84f, 0.72f, 0.88f * a}, TextAlign::Left, false);
    }
    ui::drawKeyBadge(renderer_, 856.f, hintY, 22.f, 19.f, "A", {1.00f, 0.82f, 0.46f, 0.92f}, a);
    renderer_.drawTextUtf8CenteredY("确认", 874.f, hintY, 12.0f, {1.00f, 0.95f, 0.86f, 0.94f * a}, TextAlign::Left, false);
}

void Game::renderSaveSelectOverlay() {
    float a = ui_.anim.overlayAlpha;
    float slide = (1.0f - a) * 16.0f;
    if (renderer_.hasTitleKeyArt()) {
        renderer_.drawTitleKeyArt(0.f, 0.f, kVirtualW, kVirtualH, 1.0f);
    }
    ui::drawAtmosphericBackdrop(renderer_, a, 0.76f, {0.42f, 0.24f, 0.18f, 0.16f});
    renderer_.flushUiLayer();
    ui::drawCornerFiligrees(renderer_, 12.f, 12.f, kVirtualW - 24.f, kVirtualH - 24.f, 80.f, a, {0.96f, 0.90f, 0.72f, 0.76f});

    renderer_.drawTextUtf8("选  择  存  档", kVirtualW * 0.5f, 24.f + slide, 26.0f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, 72.f + slide, 232.f, a, {0.96f, 0.88f, 0.64f, 0.86f});
    renderer_.drawTextUtf8("三个独立存档槽互不干扰  ·  空槽直接开启全新探索之旅",
                           kVirtualW * 0.5f, 90.f + slide, 12.4f, ui::kIvoryDim.withAlpha(0.88f * a), TextAlign::Center, false);

    float cardX = 160.f, cardW = 640.f, cardH = 96.f;

    static const char* kSlotNames[3] = {"存档一", "存档二", "存档三"};
    for (int i = 0; i < 3; ++i) {
        float cy = 126.f + i * 114.f + slide;
        bool sel = (i == ui_.saveCursor);
        const auto& s = saveSlots_[i];
        Color cardTint = sel ? Color{1.0f, 0.96f, 0.84f, 0.98f} : Color{0.72f, 0.76f, 0.84f, 0.86f};
        ui::drawOrnatePanel(renderer_, cardX, cy, cardW, cardH, a, 22.f, cardTint, false);

        if (s.exists) {
            int totalRooms = world_.storyRoomCount();
            int pct = std::min(100, static_cast<int>(100.0f * static_cast<float>(s.visitedCount) / static_cast<float>(std::max(1, totalRooms))));
            int mins = static_cast<int>(s.runTimer) / 60, secs = static_cast<int>(s.runTimer) % 60;
            char tbuf[32]; std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d", mins, secs);
            const RoomMeta* rm = world_.findMeta(s.roomId);
            std::string rName = rm ? rm->displayName : s.roomId;
            renderer_.drawTextUtf8(std::string(kSlotNames[i]) + "  ·  " + rName,
                                   cardX + 30.f, cy + 16.f, 17.2f, ui::kIvory.withAlpha(a), TextAlign::Left, true);
            renderer_.drawTextUtf8("时长 " + std::string(tbuf), cardX + cardW - 28.f, cy + 18.f, 13.0f,
                                   ui::kGold.withAlpha(0.95f * a), TextAlign::Right, true);
            renderer_.drawTextUtf8("探索 " + std::to_string(pct) + "% (" + std::to_string(s.visitedCount) + "/" +
                                   std::to_string(totalRooms) + ") · 首领 " +
                                   std::to_string(s.bossesCleared) + "/3 · 灵玉 " + std::to_string(s.ownedJades) + "/16",
                                   cardX + 30.f, cy + 54.f, 12.0f, ui::kIvoryDim.withAlpha(0.92f * a), TextAlign::Left, false);

            if (sel) {
                bool enterFoc = (ui_.saveActionIdx == 0);
                bool delFoc   = (ui_.saveActionIdx == 1);
                float bxEnter = cardX + cardW - 220.f, byBtn = cy + 50.f, bwBtn = 92.f, bhBtn = 27.f;
                float bxDel   = cardX + cardW - 118.f;
                float btnCY   = byBtn + bhBtn * 0.5f;

                ui::drawBezelPill(renderer_, bxEnter, byBtn, bwBtn, bhBtn,
                                  enterFoc ? Color{0.18f, 0.36f, 0.38f, 0.94f} : Color{0.04f, 0.07f, 0.12f, 0.88f},
                                  enterFoc ? Color{0.10f, 0.22f, 0.26f, 0.96f} : Color{0.02f, 0.04f, 0.08f, 0.92f},
                                  enterFoc ? ui::kGold : ui::kGoldDim.withAlpha(0.55f), a);
                renderer_.drawTextUtf8CenteredY("进入存档", bxEnter + bwBtn * 0.5f, btnCY, 12.0f,
                                                enterFoc ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.84f * a), TextAlign::Center, enterFoc);

                ui::drawBezelPill(renderer_, bxDel, byBtn, bwBtn, bhBtn,
                                  delFoc ? Color{0.52f, 0.16f, 0.20f, 0.95f} : Color{0.12f, 0.05f, 0.08f, 0.88f},
                                  delFoc ? Color{0.34f, 0.09f, 0.12f, 0.96f} : Color{0.07f, 0.03f, 0.05f, 0.92f},
                                  delFoc ? Color{1.0f, 0.62f, 0.64f, 1.0f} : Color{0.56f, 0.26f, 0.30f, 0.68f}, a);
                renderer_.drawTextUtf8CenteredY("删除存档", bxDel + bwBtn * 0.5f, btnCY, 12.0f,
                                                delFoc ? ui::kIvory.withAlpha(a) : Color{0.92f, 0.60f, 0.64f, 0.90f * a}, TextAlign::Center, delFoc);
            }
        } else {
            renderer_.drawTextUtf8(std::string(kSlotNames[i]) + "  ·  空存档",
                                   cardX + 30.f, cy + 18.f, 17.5f, (sel ? ui::kIvory : ui::kIvoryDim).withAlpha(0.90f * a), TextAlign::Left, sel);
            renderer_.drawTextUtf8("按 [A] 从零开始全新的萤渊探索与灵诀参悟之旅",
                                   cardX + 30.f, cy + 54.f, 12.6f, ui::kIvoryDim.withAlpha(0.76f * a), TextAlign::Left, false);
        }
    }

    ui::drawFeatheredFocusBar(renderer_, cardX + 8.f, ui_.anim.saveBarY + slide + 7.f, cardW - 16.f, cardH - 14.f,
                              {0.18f, 0.28f, 0.36f, 0.32f}, ui::kGold.withAlpha(0.88f), a, true, false);

    std::string delKey = cfg_.nintendoLayout ? "[X]" : "[Y]";
    renderer_.drawTextUtf8("↑/↓ 选档  ·  ←/→ 切换【进入/删除】  ·  [A] 执行  ·  快捷 " + delKey + " 删除  ·  [B] 返回",
                           kVirtualW * 0.5f, 492.f, 12.0f, ui::kIvoryDim.withAlpha(0.90f * a), TextAlign::Center, false);

    if (ui_.deleteConfirmSlot >= 0) {
        renderer_.flushUiLayer();
        renderer_.drawRect(0.f, 0.f, kVirtualW, kVirtualH, {0.008f, 0.012f, 0.028f, 0.80f}, false);
        renderer_.flushUiLayer();
        float mx = 252.f, my = 182.f, mw = 456.f, mh = 176.f;
        ui::drawOrnatePanel(renderer_, mx, my, mw, mh, 1.0f, 24.f, {1.0f, 0.82f, 0.80f, 0.98f}, false);
        renderer_.drawTextUtf8("确认清空 " + std::string(kSlotNames[ui_.deleteConfirmSlot]) + " ？",
                               kVirtualW * 0.5f, my + 26.f, 20.5f, {1.0f, 0.74f, 0.74f, 1.0f}, TextAlign::Center, true);
        ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, my + 64.f, 246.f, 1.0f, {0.98f, 0.56f, 0.56f, 0.86f});
        renderer_.drawTextUtf8("删除后无法撤销，其他存档槽不受影响",
                               kVirtualW * 0.5f, my + 82.f, 13.2f, ui::kIvoryDim.withAlpha(0.94f), TextAlign::Center, false);
        renderer_.drawTextUtf8("[A] 确认删除     ·     [B] 取消返回",
                               kVirtualW * 0.5f, my + 126.f, 14.8f, ui::kGold, TextAlign::Center, true);
    }
}

void Game::renderPauseOverlay() {
    float a = ui_.anim.overlayAlpha;
    float slide = (1.0f - a) * 14.0f;
    ui::drawAtmosphericBackdrop(renderer_, a, 0.84f, {0.14f, 0.26f, 0.40f, 0.14f});
    renderer_.flushUiLayer();

    if (ui_.pauseInSettings) {
        renderSettingsPanel(a, slide);
        return;
    }

    std::vector<PauseActionItem> items;
    items.reserve(6);
    items.push_back({0, "继续游戏", false, false});
    if (!pantheon_.active) {
        if (isNearShrine() || pd_.trialMode) {
            items.push_back({2, "灵泉调息台", true, false});
        } else if (!isCurrentBossActive()) {
            items.push_back({2, "传回最近灵泉", false, false});
        }
    } else {
        items.push_back({2, "退出三神连战", false, false});
    }
    if (pd_.trialMode) {
        items.push_back({1, "重置木桩数据", false, false});
    } else if (pd_.solariaDefeated && !pantheon_.active && !isCurrentBossActive()) {
        items.push_back({1, "寻神者 · 三神连战", true, false});
    }
    items.push_back({10, "系统设置", false, true});
    items.push_back({99, pd_.trialMode ? "退出试炼崖" : (pantheon_.active ? "退出连战回主菜单" : "保存并返回主菜单"), false, false});

    int n = static_cast<int>(items.size());
    float pw = 424.0f;
    float ph = 148.0f + static_cast<float>(n) * kPauseRowStep;
    float px = (kVirtualW - pw) * 0.5f;
    float py = (kVirtualH - ph) * 0.5f - 6.f + slide;

    ui::drawCornerFiligrees(renderer_, 14.f, 14.f, kVirtualW - 28.f, kVirtualH - 28.f, 76.f, a, {0.96f, 0.90f, 0.72f, 0.58f});
    ui::drawOrnatePanel(renderer_, px, py, pw, ph, a, 28.f, {1.0f, 0.97f, 0.92f, 0.96f}, false);

    renderer_.drawTextUtf8(pd_.trialMode ? "试 炼 崖  ·  暂 停" : "暂  停",
                           kVirtualW * 0.5f, py + 24.f, 22.0f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, py + 68.f, 206.f, a, {0.96f, 0.88f, 0.64f, 0.86f});

    std::string buildTag = std::string(styleShortName(pd_.curStyle)) + "  ·  灵脉 " +
                           std::to_string(pd_.usedVeins()) + "/" + std::to_string(pd_.maxVeins());
    renderer_.drawTextUtf8(buildTag, kVirtualW * 0.5f, py + 84.f, 12.2f,
                           ui::kGold.withAlpha(0.88f * a), TextAlign::Center, false);

    float listFirstCY = py + 138.f;
    float barCY = listFirstCY + ui_.anim.pauseBarY;
    ui::drawFeatheredFocusBar(renderer_, px + 28.f, barCY - 19.f, pw - 56.f, 38.f,
                              {0.16f, 0.28f, 0.36f, 0.54f}, ui::kGold.withAlpha(0.92f), a, true, true);

    for (int i = 0; i < n; ++i) {
        float itemCY = listFirstCY + i * kPauseRowStep;
        bool sel = (i == ui_.pauseCursor);
        Color col = items[i].goldAccent
                  ? (sel ? ui::kGold.withAlpha(a) : Color{0.84f, 0.76f, 0.50f, 0.88f * a})
                  : (sel ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.84f * a));
        std::string text = items[i].hasSubArrow ? (std::string(items[i].label) + "  ›") : items[i].label;
        renderer_.drawTextUtf8CenteredY(text, kVirtualW * 0.5f, itemCY, sel ? 16.8f : 15.8f, col, TextAlign::Center, sel);
    }

    renderer_.drawTextUtf8CenteredY("↑/↓ 选择   ·   [A] 确认   ·   [B] / Start 继续游戏",
                                    kVirtualW * 0.5f, py + ph + 24.f, 12.0f, ui::kIvoryDim.withAlpha(0.78f * a), TextAlign::Center, false);
}

void Game::renderSettingsPanel(float a, float slide) {
    float sf = ui_.anim.settingsFade * a;
    float px = 92.f, py = 46.f + slide, pw = 776.f, ph = 448.f;
    ui::drawOrnatePanel(renderer_, px, py, pw, ph, a, 28.f, {1.0f, 0.97f, 0.92f, 0.97f}, false);
    ui::drawCornerFiligrees(renderer_, px + 6.f, py + 6.f, pw - 12.f, ph - 12.f, 44.f, a, {0.96f, 0.88f, 0.66f, 0.66f});

    float hdrCY = py + 33.f;
    renderer_.drawTextUtf8CenteredY("系  统  设  置", px + 36.f, hdrCY, 20.5f, ui::kIvory.withAlpha(a), TextAlign::Left, true);
    ui::drawKeyBadge(renderer_, px + pw - 154.f, hdrCY, 30.f, 19.f, "L1", ui::kGoldDim.withAlpha(0.85f), a);
    ui::drawKeyBadge(renderer_, px + pw - 116.f, hdrCY, 30.f, 19.f, "R1", ui::kGoldDim.withAlpha(0.85f), a);
    renderer_.drawTextUtf8CenteredY("切换分类", px + pw - 36.f, hdrCY, 12.2f, ui::kIvoryDim.withAlpha(0.88f * a), TextAlign::Right, false);

    float hdrLineY = py + 62.f;
    float splitX = px + 212.f;
    ui::drawHorizontalRule(renderer_, px + 28.f, hdrLineY, pw - 56.f, 1.1f, ui::kGoldDim.withAlpha(0.55f * a), 0.25f);
    renderer_.drawRectGradV(splitX, hdrLineY + 14.f, 1.1f, ph - 122.f, ui::kGoldDim.withAlpha(0.45f * a), ui::kGoldDim.withAlpha(0.12f * a), false);

    static const char* kCatNames[4] = {"画面显示", "操控反馈", "音频音量", "手感微调"};
    float tabBarCY = ui_.anim.settingsTabY + slide;
    renderer_.drawRectGradH(px + 34.f, tabBarCY - 18.f, 162.f, 36.f,
                            {0.96f, 0.88f, 0.56f, 0.14f * a}, {0.96f, 0.88f, 0.56f, 0.0f}, false);
    renderer_.drawRect(px + 32.f, tabBarCY - 12.f, 2.8f, 24.f, ui::kGold.withAlpha(a), false);

    for (int c = 0; c < 4; ++c) {
        float tabCY = kSettingsTabCY0 + c * kSettingsTabStep + slide;
        bool act = (c == ui_.settingsCat);
        if (!act) {
            renderer_.drawRect(px + 32.6f, tabCY - 7.f, 1.4f, 14.f, ui::kGoldDim.withAlpha(0.28f * a), false);
        }
        renderer_.drawTextUtf8CenteredY(kCatNames[c], px + (act ? 50.f : 45.f), tabCY,
                                        act ? 16.2f : 15.0f, act ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.72f * a),
                                        TextAlign::Left, act);
    }

    std::vector<SettingItem> rows;
    rows.reserve(5);
    if (ui_.settingsCat == 0) {
        rows.push_back({0, "目标帧率",     false, 0.f, std::to_string(cfg_.targetFps) + " FPS"});
        rows.push_back({1, "荧光辉光强度", true,  (cfg_.bloomIntensity - 0.2f) / 1.6f, fmtPct(cfg_.bloomIntensity)});
        rows.push_back({2, "显示实时帧率", false, 0.f, cfg_.showFps ? "开启" : "关闭"});
        rows.push_back({3, "显示速通计时", false, 0.f, cfg_.showSpeedrunTimer ? "开启" : "关闭"});
        rows.push_back({4, "引擎调试视图", false, 0.f, cfg_.showDebugOverlay ? "开启" : "关闭"});
    } else if (ui_.settingsCat == 1) {
        rows.push_back({100, "ABXY 键位布局", false, 0.f, cfg_.nintendoLayout ? "任天堂布局" : "Xbox 布局"});
        rows.push_back({101, "RP6 手柄震动",  false, 0.f, cfg_.hapticsEnabled ? "开启" : "关闭"});
    } else if (ui_.settingsCat == 2) {
        rows.push_back({200, "音效音量 (SFX)", true, cfg_.sfxVolume, fmtPct(cfg_.sfxVolume)});
        rows.push_back({201, "氛围配乐 (BGM)", true, cfg_.bgmVolume, fmtPct(cfg_.bgmVolume)});
    } else {
        rows.push_back({300, "跑动速度",     true,  (cfg_.runSpeed - 220.f) / 240.f,  fmtInt(cfg_.runSpeed)});
        rows.push_back({301, "跳跃初速",     true,  (cfg_.jumpVel - 500.f) / 280.f,   fmtInt(cfg_.jumpVel)});
        rows.push_back({302, "冲刺速度",     true,  (cfg_.dashSpeed - 600.f) / 480.f, fmtInt(cfg_.dashSpeed)});
        rows.push_back({303, "恢复默认手感", false, 0.f, "按 [A] 重置"});
    }

    float contentX = splitX + 22.f;
    float contentW = (px + pw - 28.f) - contentX;

    float rowFocusCY = ui_.anim.settingsRowY + slide;
    ui::drawFeatheredFocusBar(renderer_, contentX, rowFocusCY - 23.f, contentW, 46.f,
                              {0.16f, 0.28f, 0.36f, 0.48f}, ui::kGold.withAlpha(0.88f), sf, true, false);

    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const auto& r = rows[i];
        bool sel = (i == ui_.settingsRow);
        float rowCY = kSettingsRowCY0 + i * kSettingsRowStep + slide;

        renderer_.drawTextUtf8CenteredY(r.label, contentX + 24.f, rowCY, 15.2f,
                                        sel ? ui::kIvory.withAlpha(sf) : ui::kIvoryDim.withAlpha(0.90f * sf),
                                        TextAlign::Left, sel);

        if (r.isSlider) {
            float sliderX = contentX + contentW - 236.f;
            float sliderW = 158.f;
            ui::drawSliderControl(renderer_, sliderX, rowCY, sliderW, r.normVal, sel, sf);
            renderer_.drawTextUtf8CenteredY(r.valueText, contentX + contentW - 14.f, rowCY, 13.6f,
                                            sel ? ui::kGold.withAlpha(sf) : ui::kIvoryDim.withAlpha(0.88f * sf),
                                            TextAlign::Right, sel);
        } else {
            bool hlCyan = (r.id == 0 && cfg_.targetFps == 120) || (r.id == 4 && cfg_.showDebugOverlay);
            float pillW = 166.f;
            ui::drawTogglePill(renderer_, contentX + contentW - pillW - 12.f, rowCY, pillW, 28.f,
                               r.valueText, sel, hlCyan, sf);
        }
    }

    if (ui_.settingsCat == 1) {
        std::string mapDesc = cfg_.nintendoLayout
            ? "当前映射：B 跳跃 · Y 攻击 · A 灵能回血 · X 技能1 · L1/R1 技能2/3 · R2 冲刺/疾跑"
            : "当前映射：A 跳跃 · X 攻击 · B 灵能回血 · Y 技能1 · L1/R1 技能2/3 · R2 冲刺/疾跑";
        renderer_.drawTextUtf8CenteredY(mapDesc, contentX + contentW * 0.5f, py + ph - 90.f, 11.4f,
                                        ui::kGoldDim.withAlpha(0.90f * sf), TextAlign::Center, false);
    }

    renderer_.drawTextUtf8CenteredY("L1 / R1 切换分类   ·   ↑/↓ 选定   ·   ←/→ 调节数值   ·   [B] 返回暂停",
                                    kVirtualW * 0.5f, py + ph - 26.f, 11.8f, ui::kIvoryDim.withAlpha(0.86f * a), TextAlign::Center, false);
}

void Game::renderAbilityPopupOverlay() {
    ui::drawAtmosphericBackdrop(renderer_, 1.0f, 0.80f, {0.20f, 0.42f, 0.54f, 0.18f});
    renderer_.flushUiLayer();
    float bx = 184.0f, by = 138.0f, bw = 592.0f, bh = 256.0f;
    ui::drawOrnatePanel(renderer_, bx, by, bw, bh, 1.0f, 28.f, {1.0f, 0.97f, 0.92f, 0.98f}, false);
    ui::drawCornerFiligrees(renderer_, bx + 6.f, by + 6.f, bw - 12.f, bh - 12.f, 48.f, 1.0f, {0.96f, 0.88f, 0.66f, 0.78f});

    std::string title, desc1, desc2;
    if (ui_.popupAbility == AbilityType::AirDash) {
        title = "习得基础能力：暗影灵影冲刺（灵诀点 +1）";
        desc1 = "轻按 R2 穿身瞬移，按住 R2 可衔接持续疾跑；极限闪避可回复灵能！";
        desc2 = "在【织丝流】下冲刺尾段接攻击可触发丝线突刺，落地或下劈刷新！";
    } else if (ui_.popupAbility == AbilityType::DoubleJump) {
        title = "习得基础能力：溯光二段跳（灵诀点 +1）";
        desc1 = "在空中再次按下跳跃键，展开灵光羽翼二次跃升";
        desc2 = "现在可以攀上【菌菇竖井】高层，探索隐秘的裂辉古殿！";
    } else {
        title = "习得通用核心能力：裂辉破印（灵诀点 +1）";
        desc1 = "空中下劈（↓ + 攻击）或灵诀【裂辉重击】可击碎金色封印地板！";
        desc2 = "同时赋予所有重型灵诀击碎青色裂隙岩壁（B墙）之力，开启隐藏捷径！";
    }
    renderer_.drawTextUtf8(title, kVirtualW * 0.5f, by + 26.0f, 24.0f, ui::kIvory, TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, by + 76.f, 250.f, 1.0f, {0.96f, 0.88f, 0.64f, 0.88f});
    renderer_.drawTextUtf8(desc1, kVirtualW * 0.5f, by + 104.0f, 15.2f, ui::kIvory.withAlpha(0.95f), TextAlign::Center, false);
    renderer_.drawTextUtf8(desc2, kVirtualW * 0.5f, by + 138.0f, 14.6f, ui::kIvoryDim.withAlpha(0.94f), TextAlign::Center, false);
    renderer_.drawTextUtf8("按 跳跃 / 确认 键继续旅程", kVirtualW * 0.5f, by + 198.0f, 14.8f, ui::kGold, TextAlign::Center, true);
}

void Game::renderVictoryOverlay() {
    float a = ui_.anim.overlayAlpha;
    ui::drawAtmosphericBackdrop(renderer_, a, 0.82f, {0.36f, 0.30f, 0.16f, 0.20f});
    renderer_.flushUiLayer();
    float bx = 180.0f, by = 66.0f, bw = 600.0f, bh = 408.0f;
    ui::drawOrnatePanel(renderer_, bx, by, bw, bh, a, 28.f, {1.0f, 0.96f, 0.88f, 0.98f}, false);
    ui::drawCornerFiligrees(renderer_, bx + 6.f, by + 6.f, bw - 12.f, bh - 12.f, 52.f, a, {0.98f, 0.90f, 0.64f, 0.82f});

    std::string heading = ui_.victoryHeading.empty() ? "星穹永耀 · 真结局达成！" : ui_.victoryHeading;
    renderer_.drawTextUtf8(heading, kVirtualW * 0.5f, by + 22.0f, 26.0f, ui::kGold.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, by + 72.f, 260.f, a, {0.98f, 0.90f, 0.64f, 0.90f});

    float showT = pantheon_.active ? pantheon_.timer : pd_.runTimer;
    int mins = static_cast<int>(showT) / 60, secs = static_cast<int>(showT) % 60;
    char tbuf[32]; std::snprintf(tbuf, sizeof(tbuf), "%02d 分 %02d 秒", mins, secs);
    int totalRooms = world_.storyRoomCount();
    int pct = std::min(100, static_cast<int>(100.0f * static_cast<float>(pd_.visitedRooms.size()) / static_cast<float>(std::max(1, totalRooms))));

    renderer_.drawTextUtf8((pantheon_.active ? "三神连战用时：" : "总探索用时：") + std::string(tbuf) + "  ·  流派：" + styleShortName(pd_.curStyle),
                           kVirtualW * 0.5f, by + 92.0f, 16.5f, ui::kIvory.withAlpha(a), TextAlign::Center, false);
    renderer_.drawTextUtf8(pantheon_.active
                               ? ("三神连战受击：" + std::to_string(pantheon_.hits) + (pantheon_.hits == 0 ? "  ★ 辐光无伤称号！" : ""))
                               : ("探索率：" + std::to_string(pct) + "% (" + std::to_string(pd_.visitedRooms.size()) + "/" + std::to_string(totalRooms) + ")  ·  灵玉：" + std::to_string(pd_.ownedJadeCount()) + "/16"),
                           kVirtualW * 0.5f, by + 126.0f, 16.5f, ui::kIvory.withAlpha(a), TextAlign::Center, false);
    renderer_.drawTextUtf8("树心碎片：" + std::to_string(pd_.heartShards) + "   ·   基础生命：" + std::to_string(pd_.maxHp) +
                           "   ·   灵脉上限：" + std::to_string(pd_.maxVeins()) + "/10",
                           kVirtualW * 0.5f, by + 160.0f, 15.5f, ui::kIvoryDim.withAlpha(a), TextAlign::Center, false);

    ui::drawFeatheredFocusBar(renderer_, kVirtualW * 0.5f - 224.f, ui_.anim.victoryBarY - 17.f, 448.f, 34.f,
                              {0.18f, 0.28f, 0.34f, 0.56f}, ui::kGold.withAlpha(0.92f), a, true, true);
    std::string opts[3] = {"返回【苍白回响之厅】灵泉换流派", "挑战寻神者【三神连战】冲速通/无伤", "返回主菜单切换存档 / 试炼崖"};
    for (int i = 0; i < 3; ++i) {
        float itemCY = kVictoryRowCY0 + i * kVictoryRowStep;
        bool sel = (i == ui_.victoryCursor);
        renderer_.drawTextUtf8CenteredY(opts[i], kVirtualW * 0.5f, itemCY, 17.0f,
                                        sel ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.84f * a), TextAlign::Center, sel);
    }
}

} // namespace gd
