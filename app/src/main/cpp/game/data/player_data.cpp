#include "player_data.h"
#include <algorithm>

namespace gd {

int PlayerData::ownedJadeCount() const {
    if (trialMode) return static_cast<int>(JadeId::Count);
    int c = 0;
    for (int i = 0; i < static_cast<int>(JadeId::Count); ++i) {
        if (ownedJadesMask & (1u << i)) c++;
    }
    return c;
}

bool PlayerData::grantJade(JadeId id) {
    if (id == JadeId::Count) return false;
    uint32_t bit = (1u << static_cast<int>(id));
    if (ownedJadesMask & bit) return false;
    ownedJadesMask |= bit;
    return true;
}

int PlayerData::usedVeins() const {
    int sum = 0;
    for (int i = 0; i < static_cast<int>(JadeId::Count); ++i) {
        JadeId jid = static_cast<JadeId>(i);
        if (hasJade(jid)) sum += getJadeCost(jid);
    }
    return sum;
}

int PlayerData::remainingSkillUnlockCost() const {
    int cost = 0;
    for (int s = 0; s < 3; ++s) {
        bool styleOpen = ((unlockedStylesMask & (1u << s)) != 0u);
        if (!styleOpen) {
            cost += 2; // Crest unlock also grants starter skill (s * 6) for free
            for (int k = 1; k < 6; ++k) {
                if ((unlockedSkillsMask & (1u << (s * 6 + k))) == 0u) cost += 1;
            }
        } else {
            for (int k = 0; k < 6; ++k) {
                if ((unlockedSkillsMask & (1u << (s * 6 + k))) == 0u) cost += 1;
            }
        }
    }
    return cost;
}

bool PlayerData::hasWorldFlag(const std::string& flag) const {
    if (flag == "boss1_defeated") return bossDefeated;
    if (flag == "boss2_defeated") return vesperaDefeated;
    if (flag == "boss3_defeated") return solariaDefeated;
    if (flag == "has_dash")       return hasAirDash;
    if (flag == "has_doublejump") return hasDoubleJump;
    if (flag == "has_slam")       return hasLumenSlam;
    return flags.has(flag);
}

void PlayerData::syncWorldFlags() {
    flags.set("boss1_defeated", bossDefeated);
    flags.set("boss2_defeated", vesperaDefeated);
    flags.set("boss3_defeated", solariaDefeated);
    flags.set("has_dash", hasAirDash);
    flags.set("has_doublejump", hasDoubleJump);
    flags.set("has_slam", hasLumenSlam);
}

void PlayerData::recordRoomVisited(const std::string& roomId, bool autoMapImmediate) {
    if (roomId.empty() || roomId == "r_cliff") return;
    visitedRooms.insert(roomId);
    if (autoMapImmediate || roomId == "r1") {
        // Starter room r1 is charted immediately; other new rooms chart upon resting at a Save Shrine (Silksong cartography!)
        mappedRooms.insert(roomId);
        pendingMapRooms.erase(roomId);
    } else if (mappedRooms.find(roomId) == mappedRooms.end()) {
        pendingMapRooms.insert(roomId);
    }
}

int PlayerData::flushMapAtShrine() {
    int newlyMapped = 0;
    for (const auto& r : pendingMapRooms) {
        if (mappedRooms.insert(r).second) newlyMapped++;
    }
    pendingMapRooms.clear();
    // Always ensure the current Shrine room itself is mapped
    if (!curRoomId.empty() && curRoomId != "r_cliff") {
        visitedRooms.insert(curRoomId);
        if (mappedRooms.insert(curRoomId).second) newlyMapped++;
    }
    return newlyMapped;
}

void PlayerData::resetForNewGame() {
    trialMode = false;
    curRoomId = "r1";
    respawnRoomId = "r1";
    respawnPos = {0.0f, 0.0f};
    hasAirDash = hasDoubleJump = hasLumenSlam = false;
    bossDefeated = vesperaDefeated = solariaDefeated = false;
    maxHp = 5;
    heartShards = 0;
    jadeMarrows = 0;
    skillPoints = 0;
    spiritRefines = 0;
    deathCount = 0;
    runTimer = 0.0f;
    unlockedStylesMask = 1u;
    unlockedSkillsMask = (1u << static_cast<int>(SkillId::SilkHarpoon)) |
                         (1u << static_cast<int>(SkillId::ThreadStorm));
    ownedJadesMask = (1u << static_cast<int>(JadeId::QuickSlash)) |
                     (1u << static_cast<int>(JadeId::MarkOfPride));
    curStyle = StyleId::Silk;
    styleSlots[0][0] = SkillId::ThreadStorm; styleSlots[0][1] = SkillId::Count; styleSlots[0][2] = SkillId::SilkHarpoon;
    styleSlots[1][0] = SkillId::TaiChiParry; styleSlots[1][1] = SkillId::Count; styleSlots[1][2] = SkillId::Count;
    styleSlots[2][0] = SkillId::OriBash;     styleSlots[2][1] = SkillId::Count; styleSlots[2][2] = SkillId::Count;
    jadeMask = (1u << static_cast<int>(JadeId::QuickSlash));
    visitedRooms.clear();
    mappedRooms.clear();
    pendingMapRooms.clear();
    brokenTiles.clear();
    collectedIds.clear();
    flags.clear();
    syncWorldFlags();
}

void PlayerData::sanitizeProgressionAndBuild() {
    maxHp = std::clamp(maxHp, 1, 12);
    jadeMarrows = std::clamp(jadeMarrows, 0, 4);
    spiritRefines = std::clamp(spiritRefines, 0, 4);
    unlockedStylesMask |= 1u;
    unlockedSkillsMask |= (1u << static_cast<int>(SkillId::SilkHarpoon)) |
                          (1u << static_cast<int>(SkillId::ThreadStorm));
    ownedJadesMask |= (1u << static_cast<int>(JadeId::QuickSlash)) |
                      (1u << static_cast<int>(JadeId::MarkOfPride));
    if (!trialMode) jadeMask &= ownedJadesMask;
    if (!isStyleUnlocked(curStyle)) curStyle = StyleId::Silk;

    for (int s = 0; s < 3; ++s) {
        for (int k = 0; k < 3; ++k) {
            SkillId sk = styleSlots[s][k];
            if (sk != SkillId::Count) {
                int idx = static_cast<int>(sk);
                bool validStyle = (idx >= s * 6 && idx < (s + 1) * 6);
                bool unlocked = ((unlockedSkillsMask & (1u << idx)) != 0u);
                if (!validStyle || (!trialMode && !unlocked)) styleSlots[s][k] = SkillId::Count;
            }
        }
    }

    skillPoints = std::clamp(skillPoints, 0, remainingPointCap());

    int cap = maxVeins();
    for (int i = static_cast<int>(JadeId::Count) - 1; i >= 0 && usedVeins() > cap; --i) {
        jadeMask &= ~(1u << i);
    }
    syncWorldFlags();
}

int PlayerData::findSlotForSkill(SkillId sk) const {
    if (sk == SkillId::Count) return -1;
    int st = static_cast<int>(curStyle);
    for (int i = 0; i < 3; ++i) {
        if (styleSlots[st][i] == sk) return i;
    }
    return -1;
}

bool PlayerData::bindSkillToSlot(SkillId sk, int slotIdx) {
    if (slotIdx < 0 || slotIdx > 2 || !isSkillUnlocked(sk)) return false;
    int st = static_cast<int>(curStyle);
    int existing = findSlotForSkill(sk);
    if (existing == slotIdx) return false;
    if (existing >= 0) styleSlots[st][existing] = styleSlots[st][slotIdx];
    styleSlots[st][slotIdx] = sk;
    return true;
}

bool PlayerData::cycleWheelSkillBinding(SkillId sk) {
    if (!isSkillUnlocked(sk)) return false;
    int cur = findSlotForSkill(sk);
    int nextSlot = (cur < 0) ? 0 : ((cur + 1) % 3);
    if (cur < 0) {
        int st = static_cast<int>(curStyle);
        for (int i = 0; i < 3; ++i) {
            if (styleSlots[st][i] == SkillId::Count) { nextSlot = i; break; }
        }
    }
    return bindSkillToSlot(sk, nextSlot);
}

PlayerData::JadeToggleResult PlayerData::toggleJade(JadeId id) {
    if (!hasOwnedJade(id)) return JadeToggleResult::Denied;
    uint32_t bit = (1u << static_cast<int>(id));
    if (jadeMask & bit) {
        jadeMask &= ~bit;
        return JadeToggleResult::Unequipped;
    }
    if (usedVeins() + getJadeCost(id) <= maxVeins()) {
        jadeMask |= bit;
        return JadeToggleResult::Equipped;
    }
    return JadeToggleResult::Denied;
}

bool PlayerData::tryUnlockStyle(StyleId s) {
    if (isStyleUnlocked(s)) return true;
    constexpr int kCrestCost = 2;
    if (skillPoints < kCrestCost) return false;
    skillPoints -= kCrestCost;
    int si = static_cast<int>(s);
    unlockedStylesMask |= (1u << si);
    SkillId starter = static_cast<SkillId>(si * 6);
    unlockedSkillsMask |= (1u << static_cast<int>(starter));
    styleSlots[si][0] = starter;
    styleSlots[si][1] = SkillId::Count;
    styleSlots[si][2] = SkillId::Count;
    curStyle = s;
    return true;
}

bool PlayerData::tryUnlockSkill(SkillId sk) {
    if (sk == SkillId::Count) return false;
    if (isSkillUnlocked(sk)) return true;
    if (!isStyleUnlocked(getSkillStyle(sk))) return false;
    if (skillPoints < 1) return false;
    skillPoints -= 1;
    unlockedSkillsMask |= (1u << static_cast<int>(sk));
    // Auto-bind to first empty slot of its style if one is free
    int st = static_cast<int>(getSkillStyle(sk));
    for (int i = 0; i < 3; ++i) {
        if (styleSlots[st][i] == SkillId::Count) {
            styleSlots[st][i] = sk;
            break;
        }
    }
    return true;
}

bool PlayerData::tryRefineSpirit() {
    if (trialMode || remainingSkillUnlockCost() > 0 || spiritRefines >= 4 || skillPoints < 1) {
        return false;
    }
    skillPoints -= 1;
    spiritRefines += 1;
    return true;
}

} // namespace gd
