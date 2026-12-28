#pragma once

#include "../../level.h"
#include "../data/player_data.h"
#include <string>

namespace gd {

// =========================================================================
// STANDALONE SAVE & SETTINGS PERSISTENCE MANAGER
//   - 100% backward-compatible with legacy V1 / V4 / V5 / V6 save files!
//   - Persists Silksong Map Cartography (MAPPED_ROOMS) & generic WorldFlags
//     (WORLD_FLAG / WORLD_INT) seamlessly!
//   - Auto-migrates pre-cartography saves so mappedRooms = visitedRooms.
// =========================================================================
class SaveManager {
public:
    void setSaveDir(const std::string& dir) { saveDir_ = dir; }
    const std::string& saveDir() const { return saveDir_; }

    std::string settingsFilePath() const;
    std::string pantheonFilePath() const;
    std::string slotFilePath(int slotIdx) const;

    void migrateLegacySingleSaveToSlot1() const;

    void loadGlobalSettings(PhysicsConfig& cfg, const SaveSlotSummary slots[3]) const;
    void writeGlobalSettings(const PhysicsConfig& cfg) const;

    void loadPantheonRecord(float& bestPantheonTime, const SaveSlotSummary slots[3]) const;
    void savePantheonRecord(float bestPantheonTime) const;

    bool inspectSaveFile(const std::string& path, const WorldLoader& world, SaveSlotSummary& out) const;
    void refreshSaveSlots(const WorldLoader& world, SaveSlotSummary slots[3], bool& anySlotClearedAllBosses) const;

    bool loadSaveFile(const std::string& path, const WorldLoader& world,
                      PlayerData& pd, float& bestPantheonTime,
                      bool* outLoadedLegacyWorldV1 = nullptr) const;
    void writeSaveFile(int slotIdx, PlayerData& pd, float bestPantheonTime, bool pantheonActive) const;
    void deleteSaveSlot(int slotIdx) const;

    static void applyClearedSaveFullUnlock(const WorldLoader& world, PlayerData& pd);
    static void migrateLegacyWorldV1Data(const WorldLoader& world, PlayerData& pd);

private:
    std::string saveDir_;
};

} // namespace gd
