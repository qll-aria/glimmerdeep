#pragma once

#include "../../entities.h"
#include <string>

namespace gd {

// =========================================================================
// SCENE & UI OVERLAY STATE BUNDLE (Decouples all menus/overlays from Game!)
// =========================================================================
enum class GameMode : int {
    Title = 0,
    SaveSelect,   // 3 independent save slots with safe delete confirmation
    Playing,
    Paused,       // Two-stage Pause Curtain & Spacious Two-Column Settings Panel
    ShrineMenu,   // Save-Shrine-Only 3-Tab Station (灵印 / 星轮灵诀 / 4x4 九日灵玉)
    FullMap,      // Silksong Two-Tier World Map & Zoomed Region Detail Map
    AbilityPopup,
    Victory
};

struct UiOverlayState {
    GameMode mode = GameMode::Title;

    // Banners & Ability Unlock Popup
    std::string bannerTitle;
    std::string bannerSub;
    float bannerTimer = 0.0f;
    AbilityType popupAbility = AbilityType::None;
    float popupTimer = 0.0f;

    // Cursors & Menu State
    int titleCursor = 0;
    int saveCursor = 0;
    int saveActionIdx = 0;           // 0 = Enter/New, 1 = Delete
    int deleteConfirmSlot = -1;
    bool pauseInSettings = false;    // false = Pause Curtain, true = Settings Panel
    int pauseCursor = 0;
    int settingsCat = 0;             // 0=Display, 1=Controls, 2=Audio, 3=Feel
    int settingsRow = 0;
    int shrineTab = 0;               // 0=Crests, 1=Hexagram Skills, 2=4x4 Jades
    int shrineCursor = 0;
    float hexMoveCooldown = 0.0f;
    float refineConfirmTimer = 0.0f;
    bool mapDetailMode = false;
    std::string mapSelectedRoomId = "r1";
    float mapDetailAnim = 0.0f;
    int victoryCursor = 0;
    std::string victoryHeading;

    UiAnimState anim{};
};

} // namespace gd
