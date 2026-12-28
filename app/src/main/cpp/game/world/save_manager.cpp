#include "save_manager.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace gd {

std::string SaveManager::settingsFilePath() const {
    return saveDir_ + "/glimmerdeep_settings.txt";
}

std::string SaveManager::pantheonFilePath() const {
    return saveDir_ + "/glimmerdeep_pantheon.txt";
}

std::string SaveManager::slotFilePath(int slotIdx) const {
    return saveDir_ + "/glimmerdeep_save_" + std::to_string(std::clamp(slotIdx, 0, 2) + 1) + ".txt";
}

void SaveManager::migrateLegacySingleSaveToSlot1() const {
    if (saveDir_.empty()) return;
    std::string legacyPath = saveDir_ + "/glimmerdeep_save.txt";
    std::string slot1Path = slotFilePath(0);
    std::ifstream testSlot1(slot1Path);
    if (!testSlot1.is_open()) {
        std::ifstream legacy(legacyPath);
        if (legacy.is_open()) {
            std::ofstream out(slot1Path, std::ios::trunc);
            out << legacy.rdbuf();
        }
    }
}

void SaveManager::loadPantheonRecord(float& bestPantheonTime, const SaveSlotSummary slots[3]) const {
    bestPantheonTime = 0.0f;
    std::ifstream ifs(pantheonFilePath());
    if (ifs.is_open()) {
        std::string key;
        while (ifs >> key) {
            if (key == "BEST_TIME") ifs >> bestPantheonTime;
        }
        return;
    }
    for (int i = 0; i < 3; ++i) {
        if (slots[i].exists && slots[i].bestPantheon > 0.01f) {
            if (bestPantheonTime <= 0.01f || slots[i].bestPantheon < bestPantheonTime) {
                bestPantheonTime = slots[i].bestPantheon;
            }
        }
    }
    if (bestPantheonTime > 0.01f) savePantheonRecord(bestPantheonTime);
}

void SaveManager::savePantheonRecord(float bestPantheonTime) const {
    if (saveDir_.empty()) return;
    std::ofstream ofs(pantheonFilePath(), std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "BEST_TIME " << bestPantheonTime << "\n";
}

void SaveManager::loadGlobalSettings(PhysicsConfig& cfg, const SaveSlotSummary slots[3]) const {
    cfg.showDebugOverlay = false;
    std::ifstream ifs(settingsFilePath());
    if (ifs.is_open()) {
        std::string key;
        while (ifs >> key) {
            if (key == "CFG_V2" || key == "CFG_V3") {
                int hap = 1, nint = 0, fps = 120, showT = 0, showF = 0, legacySkin = 0;
                ifs >> cfg.runSpeed >> cfg.jumpVel >> cfg.gravity >> cfg.dashSpeed
                    >> cfg.bloomIntensity >> cfg.sfxVolume >> cfg.bgmVolume
                    >> hap >> nint >> fps >> showT >> showF;
                if (key == "CFG_V3") ifs >> legacySkin;
                if (std::fabs(cfg.jumpVel - 595.0f) < 1.0f) cfg.jumpVel = 635.0f;
                cfg.hapticsEnabled    = (hap != 0);
                cfg.nintendoLayout    = (nint != 0);
                cfg.targetFps         = (fps <= 60) ? 60 : 120;
                cfg.showSpeedrunTimer = (showT != 0);
                cfg.showFps           = (showF != 0);
            } else if (key == "CFG_DBG") {
                int dbg = 0;
                ifs >> dbg;
                cfg.showDebugOverlay = (dbg != 0);
            }
        }
        return;
    }

    for (int i = 0; i < 3; ++i) {
        if (!slots[i].exists) continue;
        std::ifstream sfs(slotFilePath(i));
        std::string key;
        while (sfs >> key) {
            if (key == "CFG") {
                int hap = 1, nint = 0;
                sfs >> cfg.runSpeed >> cfg.jumpVel >> cfg.gravity >> cfg.dashSpeed
                    >> cfg.bloomIntensity >> cfg.sfxVolume >> cfg.bgmVolume >> hap >> nint;
                cfg.hapticsEnabled = (hap != 0);
                cfg.nintendoLayout = (nint != 0);
                break;
            }
        }
        break;
    }
    cfg.targetFps = 120;
    cfg.showSpeedrunTimer = false;
    cfg.showFps = false;
    writeGlobalSettings(cfg);
}

void SaveManager::writeGlobalSettings(const PhysicsConfig& cfg) const {
    if (saveDir_.empty()) return;
    std::ofstream ofs(settingsFilePath(), std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "CFG_V2 "
        << cfg.runSpeed << " " << cfg.jumpVel << " " << cfg.gravity << " " << cfg.dashSpeed << " "
        << cfg.bloomIntensity << " " << cfg.sfxVolume << " " << cfg.bgmVolume << " "
        << (cfg.hapticsEnabled ? 1 : 0) << " "
        << (cfg.nintendoLayout ? 1 : 0) << " "
        << cfg.targetFps << " "
        << (cfg.showSpeedrunTimer ? 1 : 0) << " "
        << (cfg.showFps ? 1 : 0) << "\n";
    ofs << "CFG_DBG " << (cfg.showDebugOverlay ? 1 : 0) << "\n";
}

bool SaveManager::inspectSaveFile(const std::string& path, const WorldLoader& world, SaveSlotSummary& out) const {
    out = SaveSlotSummary{};
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    std::string key;
    std::unordered_set<std::string> vis;
    int b1 = 0, b2 = 0, b3 = 0, abA = 0, abB = 0, abC = 0, hs = 0;
    bool hasV5 = false, hasV6 = false, hasWorldV2 = false;
    uint32_t us = 1u, usk = 3u, ownedJ = 3u, eqJ = 1u;
    int refines = 0;
    while (ifs >> key) {
        out.exists = true;
        if (key == "ROOM") ifs >> out.roomId;
        else if (key == "ABILITIES") {
            ifs >> abA >> abB >> abC;
        } else if (key == "STATS") {
            int mh = 5, dc = 0;
            ifs >> mh >> hs >> dc >> out.runTimer >> b1;
        } else if (key == "BOSSES_V3") {
            ifs >> b2 >> b3 >> out.bestPantheon;
        } else if (key == "V4_BUILD" || key == "V5_BUILD") {
            int st = 0;
            ifs >> st >> out.jadeMarrows >> eqJ;
            for (int k = 0; k < 9; ++k) { int tmp = 0; ifs >> tmp; }
        } else if (key == "V5_PROG") {
            hasV5 = true;
            ifs >> out.skillPoints >> us >> usk;
        } else if (key == "V6_EXTRA") {
            hasV6 = true;
            ifs >> ownedJ >> refines;
        } else if (key == "WORLD_V2") {
            int wv = 0; ifs >> wv;
            hasWorldV2 = (wv != 0);
        } else if (key == "VISITED") {
            std::string r; ifs >> r;
            if (r != "r_cliff") vis.insert(r);
        } else if (key == "MAPPED_ROOM") {
            std::string r; ifs >> r;
        } else if (key == "WORLD_FLAG") {
            std::string f; ifs >> f;
        } else if (key == "WORLD_INT") {
            std::string k; int v = 0; ifs >> k >> v;
        }
    }
    out.visitedCount = static_cast<int>(vis.size());
    out.bossesCleared = (b1 ? 1 : 0) + (b2 ? 1 : 0) + (b3 ? 1 : 0);
    if (out.exists) {
        if (!hasV5) {
            if (b1) {
                us = 0x7u;
                usk = 0u;
                for (int s = 0; s < 3; ++s)
                    for (int k = 0; k < 4; ++k) usk |= (1u << (s * 6 + k));
                out.skillPoints = 6;
            } else {
                us = 1u;
                usk = 3u;
                out.skillPoints = (abA ? 1 : 0) + (abB ? 1 : 0) + (abC ? 1 : 0) + hs;
            }
        }
        if (!hasV6) {
            ownedJ = (out.bossesCleared >= 3) ? 0xFFFFu : (3u | eqJ);
            refines = 0;
        }
        if (!hasWorldV2 && out.bossesCleared >= 3) {
            out.visitedCount = world.storyRoomCount();
            out.jadeMarrows = 4;
            ownedJ = 0xFFFFu;
            us = 0x7u;
            usk = 0x3FFFFu;
            out.skillPoints = std::max(out.skillPoints, std::max(0, 4 - std::clamp(refines, 0, 4)));
        }
        int oc = 0;
        for (int i = 0; i < 16; ++i) if (ownedJ & (1u << i)) oc++;
        out.ownedJades = oc;

        int remCost = 0;
        for (int s = 0; s < 3; ++s) {
            bool open = ((us & (1u << s)) != 0);
            if (!open) {
                remCost += 2;
                for (int k = 1; k < 6; ++k) if ((usk & (1u << (s * 6 + k))) == 0) remCost++;
            } else {
                for (int k = 0; k < 6; ++k) if ((usk & (1u << (s * 6 + k))) == 0) remCost++;
            }
        }
        int cap = remCost + std::max(0, 4 - std::clamp(refines, 0, 4));
        out.skillPoints = std::clamp(out.skillPoints, 0, cap);
    }
    return out.exists;
}

void SaveManager::refreshSaveSlots(const WorldLoader& world, SaveSlotSummary slots[3],
                                   bool& anySlotClearedAllBosses) const {
    anySlotClearedAllBosses = false;
    for (int i = 0; i < 3; ++i) {
        inspectSaveFile(slotFilePath(i), world, slots[i]);
        if (slots[i].exists && slots[i].bossesCleared >= 3) anySlotClearedAllBosses = true;
    }
}

bool SaveManager::loadSaveFile(const std::string& path, const WorldLoader& world,
                               PlayerData& pd, float& bestPantheonTime,
                               bool* outLoadedLegacyWorldV1) const {
    if (outLoadedLegacyWorldV1) *outLoadedLegacyWorldV1 = false;
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;

    pd.resetForNewGame();

    std::string key;
    bool loadedAny = false, hasV4 = false, hasV5 = false, hasV6 = false, hasWorldV2 = false, hasMapped = false;
    while (ifs >> key) {
        loadedAny = true;
        if (key == "ROOM") ifs >> pd.curRoomId;
        else if (key == "RESPAWN_ROOM") ifs >> pd.respawnRoomId;
        else if (key == "RESPAWN_POS") ifs >> pd.respawnPos.x >> pd.respawnPos.y;
        else if (key == "ABILITIES") {
            int a = 0, b = 0, c = 0;
            ifs >> a >> b >> c;
            pd.hasAirDash = (a != 0);
            pd.hasDoubleJump = (b != 0);
            pd.hasLumenSlam = (c != 0);
        } else if (key == "STATS") {
            int bd = 0;
            ifs >> pd.maxHp >> pd.heartShards >> pd.deathCount >> pd.runTimer >> bd;
            pd.bossDefeated = (bd != 0);
        } else if (key == "BOSSES_V3") {
            int v = 0, s = 0;
            float legacyBest = 0.0f;
            ifs >> v >> s >> legacyBest;
            pd.vesperaDefeated = (v != 0);
            pd.solariaDefeated = (s != 0);
            if (legacyBest > 0.01f && (bestPantheonTime <= 0.01f || legacyBest < bestPantheonTime)) {
                bestPantheonTime = legacyBest;
            }
        } else if (key == "V4_BUILD") {
            hasV4 = true;
            int st = 0;
            ifs >> st >> pd.jadeMarrows >> pd.jadeMask;
            pd.curStyle = static_cast<StyleId>(std::clamp(st, 0, 2));
            for (int s = 0; s < 3; ++s) {
                for (int k = 0; k < 3; ++k) {
                    int oldSk = s * 4 + k;
                    if (ifs >> oldSk) {
                        int rel = std::clamp(oldSk - s * 4, 0, 3);
                        pd.styleSlots[s][k] = static_cast<SkillId>(s * 6 + rel);
                    }
                }
            }
        } else if (key == "V5_BUILD") {
            hasV5 = true;
            int st = 0;
            ifs >> st >> pd.jadeMarrows >> pd.jadeMask;
            pd.curStyle = static_cast<StyleId>(std::clamp(st, 0, 2));
            for (int s = 0; s < 3; ++s) {
                for (int k = 0; k < 3; ++k) {
                    int sk = static_cast<int>(SkillId::Count);
                    if (ifs >> sk) {
                        if (sk >= s * 6 && sk < (s + 1) * 6) pd.styleSlots[s][k] = static_cast<SkillId>(sk);
                        else pd.styleSlots[s][k] = SkillId::Count;
                    }
                }
            }
        } else if (key == "V5_PROG") {
            hasV5 = true;
            ifs >> pd.skillPoints >> pd.unlockedStylesMask >> pd.unlockedSkillsMask;
        } else if (key == "V6_EXTRA") {
            hasV6 = true;
            ifs >> pd.ownedJadesMask >> pd.spiritRefines;
        } else if (key == "WORLD_V2") {
            int wv = 0; ifs >> wv;
            hasWorldV2 = (wv != 0);
        } else if (key == "CFG") {
            float f1, f2, f3, f4, f5, f6, f7; int i1, i2;
            ifs >> f1 >> f2 >> f3 >> f4 >> f5 >> f6 >> f7 >> i1 >> i2;
        } else if (key == "VISITED") {
            std::string r; ifs >> r;
            if (r != "r_cliff") pd.visitedRooms.insert(r);
        } else if (key == "MAPPED_ROOM") {
            hasMapped = true;
            std::string r; ifs >> r;
            if (r != "r_cliff") pd.mappedRooms.insert(r);
        } else if (key == "BROKEN") {
            std::string k; ifs >> k; pd.brokenTiles.insert(k);
        } else if (key == "COLLECTED") {
            std::string k; ifs >> k; pd.collectedIds.insert(k);
        } else if (key == "WORLD_FLAG") {
            std::string f; ifs >> f; pd.flags.set(f, true);
        } else if (key == "WORLD_INT") {
            std::string k; int v = 0; ifs >> k >> v; pd.flags.setInt(k, v);
        }
    }

    if (!hasV5) {
        if (!hasV4) pd.jadeMask = (1u << static_cast<int>(JadeId::QuickSlash)) | (1u << static_cast<int>(JadeId::QuickBind));
        if (pd.bossDefeated) {
            pd.unlockedStylesMask = 0x7u;
            pd.unlockedSkillsMask = 0;
            for (int s = 0; s < 3; ++s)
                for (int k = 0; k < 4; ++k) pd.unlockedSkillsMask |= (1u << (s * 6 + k));
            pd.skillPoints = 6;
        } else {
            pd.unlockedStylesMask = 1u;
            pd.unlockedSkillsMask = (1u << 0) | (1u << 1);
            pd.skillPoints = (pd.hasAirDash ? 1 : 0) + (pd.hasDoubleJump ? 1 : 0) + (pd.hasLumenSlam ? 1 : 0) + pd.heartShards;
            if (!pd.isSkillUnlocked(pd.styleSlots[0][1])) pd.styleSlots[0][1] = SkillId::Count;
        }
    }
    if (!hasV6) {
        if (pd.bossDefeated && pd.vesperaDefeated && pd.solariaDefeated) {
            pd.ownedJadesMask = 0xFFFFu;
        } else {
            pd.ownedJadesMask = (1u << 0) | (1u << 1) | pd.jadeMask;
            if (pd.bossDefeated) pd.ownedJadesMask |= (1u << static_cast<int>(JadeId::ShamanStone));
            if (pd.vesperaDefeated) pd.ownedJadesMask |= (1u << static_cast<int>(JadeId::BreatherJade));
        }
        pd.spiritRefines = 0;
    }

    bool isLegacyV1 = loadedAny && !hasWorldV2;
    if (outLoadedLegacyWorldV1) *outLoadedLegacyWorldV1 = isLegacyV1;
    if (isLegacyV1 && pd.bossDefeated && pd.vesperaDefeated && pd.solariaDefeated) {
        applyClearedSaveFullUnlock(world, pd);
    } else if (isLegacyV1) {
        migrateLegacyWorldV1Data(world, pd);
    }

    // Legacy save migration for Silksong Map Cartography:
    // Any pre-cartography save seamlessly inherits all already-visited rooms into mappedRooms (zero lost map!).
    // For cartography saves, reconstruct pendingMapRooms = visitedRooms \ mappedRooms so unmapped rooms flush at next Shrine!
    if (!hasMapped) {
        pd.mappedRooms = pd.visitedRooms;
    }
    pd.pendingMapRooms.clear();
    for (const auto& r : pd.visitedRooms) {
        if (r != "r_cliff" && pd.mappedRooms.find(r) == pd.mappedRooms.end()) {
            pd.pendingMapRooms.insert(r);
        }
    }

    world.migrateCollectedUidsToCoords(pd.collectedIds);
    pd.sanitizeProgressionAndBuild();
    return loadedAny;
}

void SaveManager::writeSaveFile(int slotIdx, PlayerData& pd, float bestPantheonTime, bool pantheonActive) const {
    if (pd.trialMode || pantheonActive || saveDir_.empty() || pd.curRoomId == "r_cliff") return;
    pd.sanitizeProgressionAndBuild();
    std::ofstream ofs(slotFilePath(slotIdx), std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "ROOM " << pd.curRoomId << "\n";
    ofs << "RESPAWN_ROOM " << pd.respawnRoomId << "\n";
    ofs << "RESPAWN_POS " << pd.respawnPos.x << " " << pd.respawnPos.y << "\n";
    ofs << "ABILITIES " << (pd.hasAirDash ? 1 : 0) << " " << (pd.hasDoubleJump ? 1 : 0) << " " << (pd.hasLumenSlam ? 1 : 0) << "\n";
    ofs << "STATS " << pd.maxHp << " " << pd.heartShards << " " << pd.deathCount << " " << pd.runTimer << " " << (pd.bossDefeated ? 1 : 0) << "\n";
    ofs << "BOSSES_V3 " << (pd.vesperaDefeated ? 1 : 0) << " " << (pd.solariaDefeated ? 1 : 0) << " " << bestPantheonTime << "\n";
    ofs << "V5_BUILD " << static_cast<int>(pd.curStyle) << " " << pd.jadeMarrows << " " << pd.jadeMask;
    for (int s = 0; s < 3; ++s) {
        for (int k = 0; k < 3; ++k) ofs << " " << static_cast<int>(pd.styleSlots[s][k]);
    }
    ofs << "\n";
    ofs << "V5_PROG " << pd.skillPoints << " " << pd.unlockedStylesMask << " " << pd.unlockedSkillsMask << "\n";
    ofs << "V6_EXTRA " << pd.ownedJadesMask << " " << pd.spiritRefines << "\n";
    ofs << "WORLD_V2 1\n";
    for (const auto& r : pd.visitedRooms) if (r != "r_cliff") ofs << "VISITED " << r << "\n";
    for (const auto& r : pd.mappedRooms)  if (r != "r_cliff") ofs << "MAPPED_ROOM " << r << "\n";
    for (const auto& b : pd.brokenTiles)  ofs << "BROKEN " << b << "\n";
    for (const auto& c : pd.collectedIds) ofs << "COLLECTED " << c << "\n";
    for (const auto& f : pd.flags.allBoolFlags()) {
        // Persist custom flags (levers, arenas, shortcuts, quests); core boss/ability flags already saved above
        if (f != "boss1_defeated" && f != "boss2_defeated" && f != "boss3_defeated" &&
            f != "has_dash" && f != "has_doublejump" && f != "has_slam") {
            ofs << "WORLD_FLAG " << f << "\n";
        }
    }
    for (const auto& kv : pd.flags.allIntVars()) {
        ofs << "WORLD_INT " << kv.first << " " << kv.second << "\n";
    }
}

void SaveManager::deleteSaveSlot(int slotIdx) const {
    std::string p = slotFilePath(slotIdx);
    std::remove(p.c_str());
}

void SaveManager::applyClearedSaveFullUnlock(const WorldLoader& world, PlayerData& pd) {
    pd.hasAirDash = true;
    pd.hasDoubleJump = true;
    pd.hasLumenSlam = true;
    pd.ownedJadesMask = 0xFFFFu;
    pd.jadeMarrows = 4;
    pd.maxHp = std::max(pd.maxHp, 8);
    pd.heartShards = std::max(pd.heartShards, 3);
    pd.unlockedStylesMask = 0x7u;
    pd.unlockedSkillsMask = 0x3FFFFu;
    pd.skillPoints = std::max(pd.skillPoints, std::max(0, 4 - std::clamp(pd.spiritRefines, 0, 4)));

    for (const auto& rm : world.rooms()) {
        if (rm.id == "r_cliff") continue;
        pd.visitedRooms.insert(rm.id);
        pd.mappedRooms.insert(rm.id);
        for (const auto& uid : rm.itemUids) pd.collectedIds.insert(uid);
        for (const auto& bk : rm.breakableKeys) pd.brokenTiles.insert(bk);
    }
}

void SaveManager::migrateLegacyWorldV1Data(const WorldLoader& world, PlayerData& pd) {
    std::unordered_set<std::string> newBroken = pd.brokenTiles;
    std::unordered_set<std::string> newCollected = pd.collectedIds;

    for (const auto& rm : world.rooms()) {
        if (rm.id == "r_cliff") continue;
        std::string brokenPrefix = rm.id + ":";
        bool hadBrokenInRoom = false;
        for (const auto& b : pd.brokenTiles) {
            if (b.rfind(brokenPrefix, 0) == 0) { hadBrokenInRoom = true; break; }
        }
        if (hadBrokenInRoom) {
            for (const auto& bk : rm.breakableKeys) newBroken.insert(bk);
        }

        auto countPrefix = [&](const std::string& pfx) {
            int cnt = 0;
            for (const auto& cid : pd.collectedIds) if (cid.rfind(pfx, 0) == 0) cnt++;
            return cnt;
        };
        int oldSp     = countPrefix(rm.id + "_sp_");
        int oldMarrow = countPrefix(rm.id + "_marrow_");
        int oldHp     = countPrefix(rm.id + "_hp_");
        int oldShard  = countPrefix(rm.id + "_shard_");

        for (const auto& mi : rm.mapItems) {
            if (mi.type == CollectibleType::SkillCrystal && oldSp > 0) {
                newCollected.insert(mi.uid); oldSp--;
            } else if (mi.type == CollectibleType::JadeMarrow && oldMarrow > 0) {
                newCollected.insert(mi.uid); oldMarrow--;
            } else if (mi.type == CollectibleType::MaxHpVessel && oldHp > 0) {
                newCollected.insert(mi.uid); oldHp--;
            } else if (mi.type == CollectibleType::HeartShard && oldShard > 0) {
                newCollected.insert(mi.uid); oldShard--;
            }
        }
    }

    pd.brokenTiles = std::move(newBroken);
    pd.collectedIds = std::move(newCollected);
}

} // namespace gd
