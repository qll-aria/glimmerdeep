#pragma once

#include "../../entities.h"
#include "../../engine/core/combat_types.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_set>

namespace gd {

// =========================================================================
// SILKSONG-GRADE PlayerData (Persistent Progression, Loadout, Flags & Map)
// Zero Android / OpenGL / Audio dependencies — 100% deterministic & testable!
// =========================================================================
struct PlayerData {
    // Mode flags
    bool trialMode = false;

    // Room & Respawn Anchor
    std::string curRoomId = "r1";
    std::string respawnRoomId = "r1";
    Vec2 respawnPos{480.0f, 360.0f};

    // Core Traversal Abilities
    bool hasAirDash = false;
    bool hasDoubleJump = false;
    bool hasLumenSlam = false;

    // Story Boss Flags (also mirrored into generic `flags` store!)
    bool bossDefeated = false;
    bool vesperaDefeated = false;
    bool solariaDefeated = false;

    // Stats & Progression Economy (22 Skill Points exact total)
    int maxHp = 5;
    int heartShards = 0;
    int jadeMarrows = 0;
    int skillPoints = 0;
    int spiritRefines = 0; // 0..4 ranks of 灵韵淬炼
    uint32_t unlockedStylesMask = 1u;
    uint32_t unlockedSkillsMask = (1u << 0) | (1u << 1);
    uint32_t ownedJadesMask = (1u << 0) | (1u << 1);
    int deathCount = 0;
    float runTimer = 0.0f;

    // Crest, 3 Active Skill Slots per Crest & 16 Spirit Jades
    StyleId curStyle = StyleId::Silk;
    SkillId styleSlots[3][3] = {
        {SkillId::ThreadStorm, SkillId::Count,          SkillId::SilkHarpoon},
        {SkillId::LumenSlam,   SkillId::TaiChiParry,    SkillId::TalismanBlast},
        {SkillId::AbyssShriek, SkillId::VengefulSpirit, SkillId::OriBash}
    };
    uint32_t jadeMask = (1u << static_cast<int>(JadeId::QuickSlash));

    // Silksong Map Cartography:
    //   visitedRooms    : every room physically entered
    //   mappedRooms     : charted on World Map (updated upon resting at Save Shrines!)
    //   pendingMapRooms : newly walked rooms waiting to be sketched at next Shrine
    std::unordered_set<std::string> visitedRooms;
    std::unordered_set<std::string> mappedRooms;
    std::unordered_set<std::string> pendingMapRooms;

    // World Persistence
    std::unordered_set<std::string> brokenTiles;
    std::unordered_set<std::string> collectedIds;
    WorldFlagStore flags;

    // ----- Clean State Queries -----
    bool hasOwnedJade(JadeId id) const {
        return trialMode || ((ownedJadesMask & (1u << static_cast<int>(id))) != 0u);
    }
    bool hasJade(JadeId id) const {
        return hasOwnedJade(id) && ((jadeMask & (1u << static_cast<int>(id))) != 0u);
    }
    int ownedJadeCount() const;
    bool grantJade(JadeId id);

    bool isStyleUnlocked(StyleId s) const {
        return trialMode || ((unlockedStylesMask & (1u << static_cast<int>(s))) != 0u);
    }
    bool isSkillUnlocked(SkillId sk) const {
        if (sk == SkillId::Count) return false;
        return trialMode || ((unlockedSkillsMask & (1u << static_cast<int>(sk))) != 0u);
    }

    int maxVeins() const {
        if (trialMode) return 10;
        int bossVeins = (bossDefeated ? 1 : 0) + (vesperaDefeated ? 1 : 0) + (solariaDefeated ? 1 : 0);
        return std::min(10, 3 + bossVeins + jadeMarrows);
    }
    int usedVeins() const;
    int remainingSkillUnlockCost() const;
    int remainingPointCap() const { return remainingSkillUnlockCost() + std::max(0, 4 - spiritRefines); }

    int maxInternalCap() const { return hasJade(JadeId::StasisJade) ? 20 : 14; }
    int effectiveMaxHp() const { return (trialMode ? 9 : maxHp) + (hasJade(JadeId::UnbreakableHeart) ? 2 : 0); }
    float maxSoul() const {
        return ((curStyle == StyleId::Astral) ? 132.0f : 99.0f) + static_cast<float>(spiritRefines * 4);
    }
    float soulGainMult() const { return 1.0f + 0.06f * static_cast<float>(spiritRefines); }
    float spellCost(float base) const { return (curStyle == StyleId::Astral) ? std::max(10.0f, base - 5.0f) : base; }
    float skillSoulCost(SkillId sk) const {
        float base = static_cast<float>(getSkillBaseSoulCost(sk));
        return (base > 0.0f) ? spellCost(base) : 0.0f;
    }
    float skillRangeScale() const { return hasJade(JadeId::ShamanStone) ? 1.35f : 1.0f; }
    int soulSkillBonus(SkillId sk) const {
        return (getSkillBaseSoulCost(sk) > 0 && hasJade(JadeId::ShamanStone)) ? 2 : 0;
    }
    float moveSpeedMult(float skySpeedTimer) const {
        return (hasJade(JadeId::Windstrider) ? 1.15f : 1.0f) * (skySpeedTimer > 0.0f ? 1.25f : 1.0f);
    }

    // World Flag & Cartography Operations
    bool hasWorldFlag(const std::string& flag) const;
    void syncWorldFlags();
    void recordRoomVisited(const std::string& roomId, bool autoMapImmediate = false);
    int flushMapAtShrine();
    bool isRoomMapped(const std::string& roomId) const {
        return mappedRooms.find(roomId) != mappedRooms.end();
    }

    // Build & Unlock Operations (pure state transforms; return status for audio/haptics feedback)
    void resetForNewGame();
    void sanitizeProgressionAndBuild();
    int findSlotForSkill(SkillId sk) const;
    bool bindSkillToSlot(SkillId sk, int slotIdx); // true = changed binding, false = unchanged
    bool cycleWheelSkillBinding(SkillId sk);

    enum class JadeToggleResult { Denied = 0, Unequipped, Equipped };
    JadeToggleResult toggleJade(JadeId id);

    bool tryUnlockStyle(StyleId s);
    bool tryUnlockSkill(SkillId sk);
    bool tryRefineSpirit();
};

} // namespace gd
