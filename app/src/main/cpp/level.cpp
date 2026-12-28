#include "level.h"
#include "game/data/content_registry.h"
#include <android/log.h>
#include <cstdlib>
#include <sstream>

#define LLOGI(...) __android_log_print(ANDROID_LOG_INFO, "GlimmerLevel", __VA_ARGS__)
#define LLOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GlimmerLevel", __VA_ARGS__)

namespace gd {

BiomePalette getBiomePalette(BiomeId biome) {
    switch (biome) {
        case BiomeId::Forest:
            return {
                {0.025f, 0.055f, 0.115f, 1.0f}, // skyTop
                {0.055f, 0.140f, 0.215f, 1.0f}, // skyBot
                {0.055f, 0.095f, 0.145f, 1.0f}, // tileFill
                {0.140f, 0.360f, 0.430f, 1.0f}, // tileEdge
                {0.200f, 0.940f, 0.780f, 0.85f}, // tileGlow (Ori cyan-mint)
                {0.220f, 0.960f, 0.780f, 1.0f}, // accentA
                {0.250f, 0.620f, 1.000f, 1.0f}, // accentB
                {0.160f, 0.680f, 0.620f, 0.75f}, // vine
                MusicMood::Forest
            };
        case BiomeId::Fungal:
            return {
                {0.045f, 0.028f, 0.110f, 1.0f},
                {0.115f, 0.058f, 0.205f, 1.0f},
                {0.085f, 0.058f, 0.145f, 1.0f},
                {0.340f, 0.195f, 0.520f, 1.0f},
                {0.780f, 0.420f, 1.000f, 0.85f},
                {0.760f, 0.440f, 1.000f, 1.0f},
                {1.000f, 0.480f, 0.820f, 1.0f},
                {0.580f, 0.300f, 0.820f, 0.75f},
                MusicMood::Fungal
            };
        case BiomeId::Crystal:
            return {
                {0.020f, 0.055f, 0.135f, 1.0f},
                {0.055f, 0.135f, 0.250f, 1.0f},
                {0.060f, 0.100f, 0.175f, 1.0f},
                {0.210f, 0.480f, 0.680f, 1.0f},
                {0.380f, 0.920f, 1.000f, 0.90f},
                {0.380f, 0.940f, 1.000f, 1.0f},
                {1.000f, 0.740f, 0.320f, 1.0f},
                {0.320f, 0.780f, 0.950f, 0.75f},
                MusicMood::Crystal
            };
        case BiomeId::Abyss:
            return {
                {0.032f, 0.016f, 0.062f, 1.0f},
                {0.095f, 0.028f, 0.095f, 1.0f},
                {0.075f, 0.042f, 0.095f, 1.0f},
                {0.340f, 0.145f, 0.260f, 1.0f},
                {1.000f, 0.280f, 0.450f, 0.85f},
                {1.000f, 0.260f, 0.420f, 1.0f},
                {1.000f, 0.840f, 0.420f, 1.0f},
                {0.480f, 0.160f, 0.340f, 0.70f},
                MusicMood::Abyss
            };
        case BiomeId::Astral:
            return {
                {0.022f, 0.030f, 0.105f, 1.0f}, // Cosmic deep indigo
                {0.080f, 0.095f, 0.210f, 1.0f}, // Luminous twilight horizon
                {0.070f, 0.085f, 0.155f, 1.0f}, // Pale temple stone
                {0.340f, 0.440f, 0.620f, 1.0f}, // Astral marble trim
                {1.000f, 0.860f, 0.440f, 0.92f}, // Radiant gold edge glow
                {1.000f, 0.860f, 0.420f, 1.0f}, // Accent A: Radiant gold
                {0.360f, 0.960f, 1.000f, 1.0f}, // Accent B: Prismatic cyan
                {0.780f, 0.680f, 0.380f, 0.72f}, // Golden hanging filaments
                MusicMood::Astral
            };
    }
    return getBiomePalette(BiomeId::Forest);
}

bool WorldLoader::readAssetText(AAssetManager* mgr, const std::string& path, std::string& out) const {
    if (!mgr) return false;
    AAsset* asset = AAssetManager_open(mgr, path.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        LLOGE("Failed to open asset: %s", path.c_str());
        return false;
    }
    off_t len = AAsset_getLength(asset);
    out.resize(static_cast<size_t>(len));
    if (len > 0) {
        AAsset_read(asset, out.data(), static_cast<size_t>(len));
    }
    AAsset_close(asset);
    return true;
}

static BiomeId parseBiome(const std::string& s) {
    if (s == "fungal")  return BiomeId::Fungal;
    if (s == "crystal") return BiomeId::Crystal;
    if (s == "abyss")   return BiomeId::Abyss;
    if (s == "astral")  return BiomeId::Astral;
    return BiomeId::Forest;
}

static int parseDir(const std::string& s) {
    if (s == "left")   return 0;
    if (s == "right")  return 1;
    if (s == "top")    return 2;
    if (s == "bottom") return 3;
    return 0;
}

static JadeId roomJadeReward(const std::string& roomId) {
    if (roomId == "r1")  return JadeId::Windstrider;
    if (roomId == "r2")  return JadeId::ThornsOfAgony;
    if (roomId == "r3")  return JadeId::SharpShadow;
    if (roomId == "r4")  return JadeId::QuickBind;
    if (roomId == "r5")  return JadeId::SkyDancer;
    if (roomId == "r7")  return JadeId::SoulCatcher;
    if (roomId == "r15") return JadeId::FlowingSilk;
    if (roomId == "r8")  return JadeId::HedgehogJade;
    if (roomId == "r9")  return JadeId::StasisJade;
    if (roomId == "r16") return JadeId::LastStand;
    if (roomId == "r11") return JadeId::UnbreakableHeart;
    if (roomId == "r17") return JadeId::ReviveBead;
    return JadeId::Count; // No implicit Windstrider fallback: unmapped rooms are explicit & safe
}

// Single coordinate-key UID generator shared by loadWorld (mapItems/itemUids) and loadRoom (runtime collectibles).
// Format "<room>_<tag>_<c>_<r>" never collides with legacy single-index "<room>_<tag>_<idx>" UIDs.
static std::string collectibleCoordUid(const std::string& roomId, char ch, int c, int r) {
    const char* tag = (ch == 'J') ? "marrow" : (ch == 'H') ? "hp" : (ch == 'G') ? "shard" : (ch == 'K') ? "sp" : "jade";
    return roomId + "_" + tag + "_" + std::to_string(c) + "_" + std::to_string(r);
}

bool WorldLoader::loadWorld(AAssetManager* mgr) {
    rooms_.clear();
    roomIndex_.clear();

    std::string txt;
    if (!readAssetText(mgr, "levels/world.txt", txt)) return false;

    std::istringstream iss(txt);
    std::string line;
    RoomMeta* cur = nullptr;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        std::istringstream ls(line);
        std::string cmd;
        ls >> cmd;
        if (cmd == "ROOM") {
            RoomMeta m;
            std::string biomeStr;
            ls >> m.id >> m.fileName >> biomeStr >> m.mapX >> m.mapY >> m.mapW >> m.mapH;
            std::getline(ls, m.displayName);
            while (!m.displayName.empty() && (m.displayName.front() == ' ' || m.displayName.front() == '\t')) {
                m.displayName.erase(m.displayName.begin());
            }
            m.biome = parseBiome(biomeStr);
            roomIndex_[m.id] = rooms_.size();
            rooms_.push_back(std::move(m));
            cur = &rooms_.back();
        } else if (cmd == "EXIT" && cur) {
            RoomExit ex;
            std::string dirStr, targetDirStr;
            ls >> dirStr >> ex.targetRoom >> targetDirStr;
            ex.id = parseDir(dirStr);
            ex.targetEntryId = parseDir(targetDirStr);
            if (!(ls >> ex.minCoord >> ex.maxCoord)) {
                ex.minCoord = 0.0f;
                ex.maxCoord = 99999.0f;
            }
            cur->exits.push_back(ex);
        } else if (cmd == "LOCK" && cur) {
            RoomLock lk;
            std::string dirStr;
            ls >> dirStr >> lk.flag;
            lk.dir = parseDir(dirStr);
            float cr = 1.0f, cg = 0.25f, cb = 0.45f;
            if (ls >> cr >> cg >> cb) {
                lk.color = {cr, cg, cb, 0.78f};
            }
            if (!(ls >> lk.minCoord >> lk.maxCoord)) {
                lk.minCoord = 0.0f;
                lk.maxCoord = 99999.0f;
            }
            cur->locks.push_back(lk);
        }
    }

    // Pre-index full tile preview, shrines, collectibles, altars & breakable keys for all story rooms!
    for (auto& rm : rooms_) {
        if (rm.id == "r_cliff") continue;
        std::string rtxt;
        if (!readAssetText(mgr, "levels/" + rm.fileName, rtxt)) continue;
        std::vector<std::string> gridLines;
        std::istringstream riss(rtxt);
        std::string rline;
        while (std::getline(riss, rline)) {
            if (!rline.empty() && rline.back() == '\r') rline.pop_back();
            if (rline.empty() || rline[0] == '@' || (rline.size() >= 2 && rline[0] == '/' && rline[1] == '/')) continue;
            gridLines.push_back(rline);
        }
        if (gridLines.empty()) continue;
        int maxC = 0;
        for (const auto& gl : gridLines) maxC = std::max(maxC, static_cast<int>(gl.size()));
        rm.cols = maxC;
        rm.rows = static_cast<int>(gridLines.size());
        rm.baseTiles.assign(static_cast<size_t>(rm.cols * rm.rows), TileType::Empty);

        for (int r = 0; r < rm.rows; ++r) {
            const std::string& rowStr = gridLines[r];
            for (int c = 0; c < static_cast<int>(rowStr.size()); ++c) {
                char ch = rowStr[c];
                size_t idx = static_cast<size_t>(r * rm.cols + c);
                std::string tileKey = rm.id + ":" + std::to_string(c) + ":" + std::to_string(r);
                switch (ch) {
                    case '#': rm.baseTiles[idx] = TileType::Solid; break;
                    case '-': rm.baseTiles[idx] = TileType::OneWay; break;
                    case '/': rm.baseTiles[idx] = TileType::SlopeUpRight; break;
                    case '\\': rm.baseTiles[idx] = TileType::SlopeUpLeft; break;
                    case '^': rm.baseTiles[idx] = TileType::SpikeUp; break;
                    case 'v': rm.baseTiles[idx] = TileType::SpikeDown; break;
                    case 'B':
                        rm.baseTiles[idx] = TileType::BreakableWall;
                        rm.breakableKeys.push_back(tileKey);
                        break;
                    case 'F':
                        rm.baseTiles[idx] = TileType::BreakableFloor;
                        rm.breakableKeys.push_back(tileKey);
                        break;
                    case 'D':
                        rm.baseTiles[idx] = TileType::SpiritNode;
                        rm.breakableKeys.push_back(tileKey);
                        break;
                    case '%': rm.baseTiles[idx] = TileType::SpiritVent; break;
                    case 'M': rm.baseTiles[idx] = TileType::BounceMushroom; break;
                    case 'O': rm.baseTiles[idx] = TileType::PogoBud; break;
                    case 'S':
                        rm.baseTiles[idx] = TileType::SaveShrine;
                        break;
                    case 'J': {
                        std::string uid = collectibleCoordUid(rm.id, 'J', c, r);
                        rm.itemUids.push_back(uid);
                        rm.mapItems.push_back({uid, CollectibleType::JadeMarrow, c, r});
                        break;
                    }
                    case 'H': {
                        std::string uid = collectibleCoordUid(rm.id, 'H', c, r);
                        rm.itemUids.push_back(uid);
                        rm.mapItems.push_back({uid, CollectibleType::MaxHpVessel, c, r});
                        break;
                    }
                    case 'G': {
                        std::string uid = collectibleCoordUid(rm.id, 'G', c, r);
                        rm.itemUids.push_back(uid);
                        rm.mapItems.push_back({uid, CollectibleType::HeartShard, c, r});
                        break;
                    }
                    case 'K': {
                        std::string uid = collectibleCoordUid(rm.id, 'K', c, r);
                        rm.itemUids.push_back(uid);
                        rm.mapItems.push_back({uid, CollectibleType::SkillCrystal, c, r});
                        break;
                    }
                    case 'Y': {
                        std::string uid = collectibleCoordUid(rm.id, 'Y', c, r);
                        rm.itemUids.push_back(uid);
                        rm.mapItems.push_back({uid, CollectibleType::JadeChest, c, r});
                        break;
                    }
                    case '1':
                        rm.altarAbilities.push_back(AbilityType::AirDash);
                        rm.mapAltars.push_back({AbilityType::AirDash, c, r});
                        break;
                    case '2':
                        rm.altarAbilities.push_back(AbilityType::DoubleJump);
                        rm.mapAltars.push_back({AbilityType::DoubleJump, c, r});
                        break;
                    case '3':
                        rm.altarAbilities.push_back(AbilityType::LumenSlam);
                        rm.mapAltars.push_back({AbilityType::LumenSlam, c, r});
                        break;
                    default: break;
                }
            }
        }
    }

    LLOGI("Loaded %zu rooms from world.txt", rooms_.size());
    return !rooms_.empty();
}

const RoomMeta* WorldLoader::findMeta(const std::string& id) const {
    auto it = roomIndex_.find(id);
    if (it == roomIndex_.end()) return nullptr;
    return &rooms_[it->second];
}

int WorldLoader::storyRoomCount() const {
    int count = 0;
    for (const auto& rm : rooms_) {
        if (rm.id != "r_cliff") count++;
    }
    return std::max(1, count);
}

void WorldLoader::migrateCollectedUidsToCoords(std::unordered_set<std::string>& collected) const {
    for (const auto& rm : rooms_) {
        // rm.mapItems was built in row-major scan order; counting only J/H/G reproduces the exact legacy shared counter.
        int legacyIdx = 0;
        for (const auto& mi : rm.mapItems) {
            std::string legacy;
            switch (mi.type) {
                case CollectibleType::JadeMarrow:   legacy = rm.id + "_marrow_" + std::to_string(legacyIdx++); break;
                case CollectibleType::MaxHpVessel:  legacy = rm.id + "_hp_" + std::to_string(legacyIdx++); break;
                case CollectibleType::HeartShard:   legacy = rm.id + "_shard_" + std::to_string(legacyIdx++); break;
                case CollectibleType::JadeChest: {
                    JadeId jid = roomJadeReward(rm.id);
                    if (jid != JadeId::Count) legacy = rm.id + "_jade_" + std::to_string(static_cast<int>(jid));
                    break;
                }
                default: break; // SkillCrystal ('K') was already coordinate-keyed (roomId_sp_c_r)
            }
            if (!legacy.empty() && legacy != mi.uid) {
                auto it = collected.find(legacy);
                if (it != collected.end()) { collected.erase(it); collected.insert(mi.uid); }
            }
        }
    }
}

bool WorldLoader::loadRoom(AAssetManager* mgr, const std::string& roomId,
                           const std::unordered_set<std::string>& brokenTiles,
                           const std::unordered_set<std::string>& collectedIds,
                           bool hasDash, bool hasDoubleJump, bool hasSlam,
                           RoomData& outRoom) const {
    const RoomMeta* meta = findMeta(roomId);
    if (!meta) return false;

    std::string txt;
    if (!readAssetText(mgr, "levels/" + meta->fileName, txt)) return false;

    outRoom = RoomData{};
    outRoom.meta = *meta;

    std::vector<std::string> gridLines;
    std::vector<std::string> directiveLines;
    std::istringstream iss(txt);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.size() >= 2 && line[0] == '/' && line[1] == '/') continue;
        if (line[0] == '@') {
            directiveLines.push_back(line);
            continue;
        }
        gridLines.push_back(line);
    }
    if (gridLines.empty()) return false;

    int maxCols = 0;
    for (const auto& l : gridLines) maxCols = std::max(maxCols, static_cast<int>(l.size()));
    outRoom.cols = maxCols;
    outRoom.rows = static_cast<int>(gridLines.size());
    outRoom.tiles.assign(static_cast<size_t>(outRoom.cols * outRoom.rows), TileType::Empty);
    outRoom.breakableGroupIds.assign(static_cast<size_t>(outRoom.cols * outRoom.rows), 0);

    int nextEnemyId = 1;

    std::vector<std::pair<int, int>> allNodes;
    std::vector<std::pair<int, int>> hackedNodes;

    for (int r = 0; r < outRoom.rows; ++r) {
        const std::string& rowStr = gridLines[r];
        for (int c = 0; c < static_cast<int>(rowStr.size()); ++c) {
            char ch = rowStr[c];
            float wx = (static_cast<float>(c) + 0.5f) * kTileSize;
            float wy = (static_cast<float>(r) + 0.5f) * kTileSize;
            std::string tileKey = roomId + ":" + std::to_string(c) + ":" + std::to_string(r);

            switch (ch) {
                case '#': outRoom.setTile(c, r, TileType::Solid); break;
                case '-': outRoom.setTile(c, r, TileType::OneWay); break;
                case '/': outRoom.setTile(c, r, TileType::SlopeUpRight); break;
                case '\\': outRoom.setTile(c, r, TileType::SlopeUpLeft); break;
                case '^': outRoom.setTile(c, r, TileType::SpikeUp); break;
                case 'v': outRoom.setTile(c, r, TileType::SpikeDown); break;
                case 'B':
                    if (brokenTiles.find(tileKey) == brokenTiles.end())
                        outRoom.setTile(c, r, TileType::BreakableWall);
                    break;
                case 'F':
                    if (brokenTiles.find(tileKey) == brokenTiles.end())
                        outRoom.setTile(c, r, TileType::BreakableFloor);
                    break;
                case 'M': outRoom.setTile(c, r, TileType::BounceMushroom); break;
                case 'O': outRoom.setTile(c, r, TileType::PogoBud); break;
                case '%': outRoom.setTile(c, r, TileType::SpiritVent); break;
                case 'D':
                    allNodes.push_back({c, r});
                    if (brokenTiles.find(tileKey) == brokenTiles.end())
                        outRoom.setTile(c, r, TileType::SpiritNode);
                    else
                        hackedNodes.push_back({c, r});
                    break;
                case 'S':
                    outRoom.setTile(c, r, TileType::SaveShrine);
                    outRoom.shrines.push_back({wx, wy});
                    break;
                case 'J': {
                    Collectible col;
                    col.uid = collectibleCoordUid(roomId, 'J', c, r);
                    col.type = CollectibleType::JadeMarrow;
                    col.pos = {wx, wy};
                    col.collected = (collectedIds.find(col.uid) != collectedIds.end());
                    outRoom.collectibles.push_back(col);
                    break;
                }
                case 'P':
                    outRoom.defaultSpawn = {wx, wy - 4.0f};
                    break;
                case '1': {
                    AbilityAltar a;
                    a.ability = AbilityType::AirDash;
                    a.pos = {wx, wy};
                    a.collected = hasDash;
                    outRoom.altars.push_back(a);
                    break;
                }
                case '2': {
                    AbilityAltar a;
                    a.ability = AbilityType::DoubleJump;
                    a.pos = {wx, wy};
                    a.collected = hasDoubleJump;
                    outRoom.altars.push_back(a);
                    break;
                }
                case '3': {
                    AbilityAltar a;
                    a.ability = AbilityType::LumenSlam;
                    a.pos = {wx, wy};
                    a.collected = hasSlam;
                    outRoom.altars.push_back(a);
                    break;
                }
                case 'H': {
                    Collectible col;
                    col.uid = collectibleCoordUid(roomId, 'H', c, r);
                    col.type = CollectibleType::MaxHpVessel;
                    col.pos = {wx, wy};
                    col.collected = (collectedIds.find(col.uid) != collectedIds.end());
                    outRoom.collectibles.push_back(col);
                    break;
                }
                case 'G': {
                    Collectible col;
                    col.uid = collectibleCoordUid(roomId, 'G', c, r);
                    col.type = CollectibleType::HeartShard;
                    col.pos = {wx, wy};
                    col.collected = (collectedIds.find(col.uid) != collectedIds.end());
                    outRoom.collectibles.push_back(col);
                    break;
                }
                case 'K': {
                    Collectible col;
                    col.uid = collectibleCoordUid(roomId, 'K', c, r);
                    col.type = CollectibleType::SkillCrystal;
                    col.pos = {wx, wy};
                    col.collected = (collectedIds.find(col.uid) != collectedIds.end());
                    outRoom.collectibles.push_back(col);
                    break;
                }
                case 'Y': {
                    Collectible col;
                    col.uid = collectibleCoordUid(roomId, 'Y', c, r);
                    col.type = CollectibleType::JadeChest;
                    col.jadeReward = roomJadeReward(roomId);
                    col.pos = {wx, wy};
                    col.collected = (collectedIds.find(col.uid) != collectedIds.end());
                    outRoom.collectibles.push_back(col);
                    break;
                }
                default: {
                    if (const EnemySpec* es = findEnemySpecByChar(ch)) {
                        outRoom.initialEnemies.push_back(createEnemyFromSpec(es->type, nextEnemyId++, {wx, wy}, true));
                    } else if (const BossSpec* bs = findBossSpecByChar(ch)) {
                        outRoom.hasBoss = true;
                        outRoom.bossKind = bs->kind;
                        outRoom.bossSpawn = {wx, wy + bs->spawnOffsetY};
                    }
                    break;
                }
            }
        }
    }

    // Build deterministic connected-component group IDs for BreakableWall ('B') & BreakableFloor ('F')
    // so breaking one wall group NEVER chains blindly across distinct lock regions.
    int nextGroupId = 1;
    for (int r = 0; r < outRoom.rows; ++r) {
        for (int c = 0; c < outRoom.cols; ++c) {
            TileType t = outRoom.tileAt(c, r);
            if (t != TileType::BreakableWall && t != TileType::BreakableFloor) continue;
            size_t idx = static_cast<size_t>(r * outRoom.cols + c);
            if (outRoom.breakableGroupIds[idx] != 0) continue;
            int gid = nextGroupId++;
            std::vector<std::pair<int, int>> st = {{c, r}};
            while (!st.empty()) {
                auto [cx, cy] = st.back(); st.pop_back();
                if (cx < 0 || cy < 0 || cx >= outRoom.cols || cy >= outRoom.rows) continue;
                size_t ci = static_cast<size_t>(cy * outRoom.cols + cx);
                if (outRoom.breakableGroupIds[ci] != 0 || outRoom.tileAt(cx, cy) != t) continue;
                outRoom.breakableGroupIds[ci] = gid;
                st.push_back({cx + 1, cy}); st.push_back({cx - 1, cy});
                st.push_back({cx, cy + 1}); st.push_back({cx, cy - 1});
            }
        }
    }

    // Parse data-driven room directives (@PLAT / @CRUMBLE / @GATE / @UPDRAFT / @CONVEYOR / @WATER / @ICE / @LINK)
    std::unordered_set<int> explicitLinkedNodes;
    for (const auto& dline : directiveLines) {
        std::istringstream ds(dline);
        std::string cmd;
        ds >> cmd;
        if (cmd == "@PLAT") {
            float x1 = 0, y1 = 0, x2 = 0, y2 = 0, wt = 3, ht = 0.6f, spd = 90.0f;
            std::string opt;
            if (ds >> x1 >> y1 >> x2 >> y2 >> wt >> ht >> spd) {
                ds >> opt;
                MovingSolid ms;
                ms.kind = (opt == "oneway") ? MovingSolidKind::OneWayPlatform : MovingSolidKind::Platform;
                ms.startPos = {x1 * kTileSize, y1 * kTileSize};
                ms.endPos = {x2 * kTileSize, y2 * kTileSize};
                ms.rect = {ms.startPos.x, ms.startPos.y, wt * kTileSize, ht * kTileSize};
                ms.speed = spd;
                outRoom.initialSolids.push_back(ms);
            }
        } else if (cmd == "@CRUMBLE") {
            float tx = 0, ty = 0, wt = 2;
            if (ds >> tx >> ty >> wt) {
                MovingSolid ms;
                ms.kind = MovingSolidKind::Crumble;
                ms.startPos = ms.endPos = {tx * kTileSize, ty * kTileSize};
                ms.rect = {tx * kTileSize, ty * kTileSize, wt * kTileSize, 12.0f};
                ms.fillColor = {0.34f, 0.24f, 0.22f, 1.0f};
                ms.glowColor = {1.0f, 0.72f, 0.34f, 0.90f};
                outRoom.initialSolids.push_back(ms);
            }
        } else if (cmd == "@GATE") {
            float tx = 0, ty = 0, wt = 1, ht = 3, odx = 0, ody = -3;
            std::string flag;
            if (ds >> tx >> ty >> wt >> ht >> odx >> ody >> flag) {
                MovingSolid ms;
                ms.kind = MovingSolidKind::Gate;
                ms.startPos = {tx * kTileSize, ty * kTileSize};
                ms.endPos = {(tx + odx) * kTileSize, (ty + ody) * kTileSize};
                ms.rect = {ms.startPos.x, ms.startPos.y, wt * kTileSize, ht * kTileSize};
                ms.speed = 180.0f;
                ms.unlockFlag = flag;
                ms.fillColor = {0.22f, 0.12f, 0.20f, 1.0f};
                ms.glowColor = {1.0f, 0.34f, 0.52f, 0.95f};
                outRoom.initialSolids.push_back(ms);
            }
        } else if (cmd == "@UPDRAFT") {
            float tx = 0, ty = 0, wt = 2, ht = 6, str = 2150.0f;
            if (ds >> tx >> ty >> wt >> ht) {
                ds >> str;
                ForceVolume fv;
                fv.kind = ForceVolumeKind::Updraft;
                fv.bounds = {tx * kTileSize, ty * kTileSize, wt * kTileSize, ht * kTileSize};
                fv.force = {0.0f, -std::fabs(str)};
                fv.gravityMult = 0.55f;
                outRoom.initialVolumes.push_back(fv);
            }
        } else if (cmd == "@CONVEYOR") {
            float tx = 0, ty = 0, wt = 4, ht = 1, vx = 110.0f;
            if (ds >> tx >> ty >> wt >> ht >> vx) {
                ForceVolume fv;
                fv.kind = ForceVolumeKind::Conveyor;
                fv.bounds = {tx * kTileSize, ty * kTileSize - 6.0f, wt * kTileSize, ht * kTileSize + 6.0f};
                fv.force = {vx, 0.0f};
                outRoom.initialVolumes.push_back(fv);
            }
        } else if (cmd == "@WATER") {
            float tx = 0, ty = 0, wt = 4, ht = 3;
            if (ds >> tx >> ty >> wt >> ht) {
                ForceVolume fv;
                fv.kind = ForceVolumeKind::Water;
                fv.bounds = {tx * kTileSize, ty * kTileSize, wt * kTileSize, ht * kTileSize};
                fv.gravityMult = 0.45f;
                fv.drag = 4.2f;
                outRoom.initialVolumes.push_back(fv);
            }
        } else if (cmd == "@ICE") {
            float tx = 0, ty = 0, wt = 4, ht = 1;
            if (ds >> tx >> ty >> wt >> ht) {
                ForceVolume fv;
                fv.kind = ForceVolumeKind::Ice;
                fv.bounds = {tx * kTileSize, ty * kTileSize - 6.0f, wt * kTileSize, ht * kTileSize + 6.0f};
                fv.frictionMult = 0.20f;
                outRoom.initialVolumes.push_back(fv);
            }
        } else if (cmd == "@LINK") {
            int nc = 0, nr = 0, wc = 0, wr = 0;
            if (ds >> nc >> nr >> wc >> wr) {
                int gid = outRoom.breakableGroupAt(wc, wr);
                if (gid > 0) {
                    outRoom.nodeLinks.push_back({nc, nr, gid});
                    explicitLinkedNodes.insert(nr * outRoom.cols + nc);
                }
            }
        } else if (cmd == "@LEVER") {
            float tx = 0, ty = 0;
            std::string flag;
            if (ds >> tx >> ty >> flag) {
                LeverSwitch lv;
                lv.pos = {(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize};
                lv.flag = flag;
                outRoom.levers.push_back(std::move(lv));
            }
        } else if (cmd == "@CAM_LOCK") {
            float tx = 0, ty = 0, wt = 30, ht = 17;
            if (ds >> tx >> ty >> wt >> ht) {
                outRoom.camLocks.push_back({{tx * kTileSize, ty * kTileSize, wt * kTileSize, ht * kTileSize}});
            }
        } else if (cmd == "@HAZARD_SAFE") {
            float tx = 0, ty = 0;
            if (ds >> tx >> ty) {
                outRoom.hazardRespawnMarkers.push_back({(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize});
            }
        } else if (cmd == "@ARENA") {
            float tx = 0, ty = 0, wt = 20, ht = 12;
            std::string clearFlag;
            if (ds >> tx >> ty >> wt >> ht >> clearFlag) {
                BattleArenaDef arena;
                arena.bounds = {tx * kTileSize, ty * kTileSize, wt * kTileSize, ht * kTileSize};
                arena.clearFlag = clearFlag;
                std::string waveTok;
                while (ds >> waveTok) {
                    BattleWaveDef w;
                    for (char ch : waveTok) {
                        if (const EnemySpec* es = findEnemySpecByChar(ch)) {
                            if (!es->indestructible) w.enemies.push_back(es->type);
                        }
                    }
                    if (!w.enemies.empty()) arena.waves.push_back(std::move(w));
                }
                if (!arena.waves.empty()) outRoom.arenas.push_back(std::move(arena));
            }
        } else if (cmd == "@BOSS") {
            std::string idTok;
            float tx = 0, ty = 0;
            if (ds >> idTok >> tx >> ty) {
                const BossSpec* bs = findBossSpecById(idTok);
                if (!bs && !idTok.empty() && idTok[0] >= '1' && idTok[0] <= '9') {
                    bs = getBossSpec(std::atoi(idTok.c_str()));
                }
                if (bs) {
                    outRoom.hasBoss = true;
                    outRoom.bossKind = bs->kind;
                    outRoom.bossSpawn = {(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize + bs->spawnOffsetY};
                }
            }
        }
    }

    // Default room-local pairing for any SpiritNode ('D') without an explicit @LINK:
    // pairs strictly to BreakableWall groups within +/-15 x +/-8 tiles (never global 720px blind fallback!).
    for (const auto& nd : allNodes) {
        int key = nd.second * outRoom.cols + nd.first;
        if (explicitLinkedNodes.count(key)) continue;
        std::unordered_set<int> linkedGroups;
        int c0 = std::max(0, nd.first - 15), c1 = std::min(outRoom.cols - 1, nd.first + 15);
        int r0 = std::max(0, nd.second - 8), r1 = std::min(outRoom.rows - 1, nd.second + 8);
        for (int rr = r0; rr <= r1; ++rr) {
            for (int cc = c0; cc <= c1; ++cc) {
                if (outRoom.tileAt(cc, rr) != TileType::BreakableWall) continue;
                int gid = outRoom.breakableGroupAt(cc, rr);
                if (gid > 0 && linkedGroups.insert(gid).second) {
                    outRoom.nodeLinks.push_back({nd.first, nd.second, gid});
                }
            }
        }
    }

    // Retroactively open BreakableWall groups paired with an already-hacked SpiritNode ('D')
    for (const auto& hn : hackedNodes) {
        for (const auto& lnk : outRoom.nodeLinks) {
            if (lnk.nodeCol != hn.first || lnk.nodeRow != hn.second) continue;
            for (int rr = 0; rr < outRoom.rows; ++rr) {
                for (int cc = 0; cc < outRoom.cols; ++cc) {
                    if (outRoom.breakableGroupAt(cc, rr) == lnk.targetGroupId &&
                        outRoom.tileAt(cc, rr) == TileType::BreakableWall) {
                        outRoom.setTile(cc, rr, TileType::Empty);
                    }
                }
            }
        }
    }

    // Generate lush reactive bioluminescent grass tufts & hanging vines procedurally per room!
    Rng rng;
    rng.state = 0x1337BEEFu ^ static_cast<uint32_t>(outRoom.cols * 73856093u + outRoom.rows * 19349663u);
    for (int r = 1; r < outRoom.rows; ++r) {
        for (int c = 0; c < outRoom.cols; ++c) {
            if (outRoom.tileAt(c, r) == TileType::Solid && outRoom.tileAt(c, r - 1) == TileType::Empty) {
                int blades = 2 + static_cast<int>(rng.nextU32() % 3);
                for (int b = 0; b < blades; ++b) {
                    GrassBlade gb;
                    gb.x = static_cast<float>(c) * kTileSize + rng.range(3.0f, kTileSize - 3.0f);
                    gb.y = static_cast<float>(r) * kTileSize;
                    gb.height = rng.range(8.0f, 18.0f);
                    gb.phase = rng.range(0.0f, kTwoPi);
                    outRoom.grass.push_back(gb);
                }
            }
            if (outRoom.tileAt(c, r - 1) == TileType::Solid && outRoom.tileAt(c, r) == TileType::Empty) {
                if (rng.next01() < 0.24f) {
                    HangingVine v;
                    v.x = (static_cast<float>(c) + rng.range(0.2f, 0.8f)) * kTileSize;
                    v.y = static_cast<float>(r) * kTileSize;
                    v.length = rng.range(38.0f, 115.0f);
                    v.phase = rng.range(0.0f, kTwoPi);
                    v.bulbs = 2 + static_cast<int>(rng.nextU32() % 3);
                    outRoom.vines.push_back(v);
                }
            }
        }
    }

    // Ambient floating firefly motes
    int moteCount = std::min(75, std::max(28, (outRoom.cols * outRoom.rows) / 16));
    for (int i = 0; i < moteCount; ++i) {
        AmbientMote m;
        m.x = rng.range(0.0f, outRoom.widthPx());
        m.y = rng.range(0.0f, outRoom.heightPx());
        m.radius = rng.range(1.6f, 4.2f);
        m.speedX = rng.range(-14.0f, 14.0f);
        m.speedY = rng.range(-18.0f, -4.0f);
        m.depth = rng.range(0.35f, 1.0f);
        m.phase = rng.range(0.0f, kTwoPi);
        outRoom.motes.push_back(m);
    }

    return true;
}

} // namespace gd
