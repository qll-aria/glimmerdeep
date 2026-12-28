#pragma once

#include "entities.h"
#include "audio.h"
#include "engine/physics/physics_types.h"
#include <android/asset_manager.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gd {

struct BiomePalette {
    Color skyTop;
    Color skyBot;
    Color tileFill;
    Color tileEdge;
    Color tileGlow;
    Color accentA;
    Color accentB;
    Color vineColor;
    MusicMood mood;
};

struct RoomMapItem {
    std::string uid;
    CollectibleType type = CollectibleType::HeartShard;
    int col = 0;
    int row = 0;
};

struct RoomMapAltar {
    AbilityType ability = AbilityType::None;
    int col = 0;
    int row = 0;
};

struct RoomLock {
    int dir = 1; // 0=Left, 1=Right, 2=Top, 3=Bottom
    std::string flag; // World flag name required to pass (e.g. "boss1_defeated")
    Color color{1.0f, 0.25f, 0.45f, 0.78f};
    float minCoord = 0.0f;
    float maxCoord = 99999.0f;
};

struct SpiritNodeLink {
    int nodeCol = 0;
    int nodeRow = 0;
    int targetGroupId = 0; // Breakable wall group unlocked by this node
};

// Silksong-style Hit-to-Activate Lever (permanently toggles a persistent WorldFlag -> opens @GATE / LOCK!)
struct LeverSwitch {
    Vec2 pos{0.0f, 0.0f};
    std::string flag;
    bool activated = false;
    float flashTimer = 0.0f;
};

// Silksong-style Multi-Wave BattleScene Gauntlet Arena!
struct BattleWaveDef {
    std::vector<EnemyType> enemies;
};

struct BattleArenaDef {
    Rect bounds{0.0f, 0.0f, 0.0f, 0.0f};
    std::string clearFlag;
    std::vector<BattleWaveDef> waves;
};

// Silksong-style CameraLockArea (smoothly clamps camera inside dramatic rooms / Boss chambers / secret alcoves)
struct CameraLockArea {
    Rect bounds{0.0f, 0.0f, 0.0f, 0.0f};
};

struct RoomMeta {
    std::string id;
    std::string displayName;
    std::string fileName;
    BiomeId biome = BiomeId::Forest;
    int mapX = 0, mapY = 0, mapW = 2, mapH = 1; // World overview layout coords
    std::vector<RoomExit> exits;
    std::vector<RoomLock> locks; // Data-driven Boss / Story gate locks (zero hardcoded room IDs!)

    // Pre-cached full tile preview & progression index for zero-I/O local/detail maps & save migration!
    int cols = 0;
    int rows = 0;
    std::vector<TileType> baseTiles;
    std::vector<RoomMapItem> mapItems;
    std::vector<RoomMapAltar> mapAltars;
    std::vector<std::string> itemUids;          // Pre-indexed collectible UIDs
    std::vector<AbilityType> altarAbilities;    // Pre-indexed ability altars
    std::vector<std::string> breakableKeys;     // Pre-indexed B / F / D keys ("roomId:c:r")

    TileType baseTileAt(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= cols || ty >= rows) return TileType::Empty;
        return baseTiles[static_cast<size_t>(ty * cols + tx)];
    }
};

struct HangingVine {
    float x = 0.0f;
    float y = 0.0f;
    float length = 80.0f;
    float phase = 0.0f;
    int bulbs = 3;
};

struct RoomData {
    RoomMeta meta;
    int cols = 0;
    int rows = 0;
    std::vector<TileType> tiles;
    std::vector<int> breakableGroupIds; // Connected-component group ID (>0) for each B/F tile
    std::vector<SpiritNodeLink> nodeLinks; // Explicit or room-local D -> BreakableWall group links
    std::vector<MovingSolid> initialSolids; // Data-driven moving platforms, gates & crumble bridges
    std::vector<ForceVolume> initialVolumes; // Data-driven updrafts, conveyors, water & ice zones
    std::vector<LeverSwitch> levers;        // Silksong hit-to-flip switches linked to persistent flags
    std::vector<BattleArenaDef> arenas;     // Silksong multi-wave locked combat gauntlets
    std::vector<CameraLockArea> camLocks;   // Silksong camera framing lock areas
    std::vector<Vec2> hazardRespawnMarkers; // Silksong explicit safe-ledge respawn markers
    Vec2 defaultSpawn{160.0f, 320.0f};
    std::vector<Vec2> shrines;
    std::vector<AbilityAltar> altars;
    std::vector<Collectible> collectibles;
    std::vector<Enemy> initialEnemies;
    bool hasBoss = false;
    int bossKind = 0; // 0=none, 1=Blighthorn(R10), 2=Vespera(R13), 3=Solaria(R14)
    Vec2 bossSpawn{640.0f, 360.0f};

    // Procedural environmental decoration
    std::vector<GrassBlade> grass;
    std::vector<HangingVine> vines;
    std::vector<AmbientMote> motes;

    float widthPx() const { return static_cast<float>(cols) * kTileSize; }
    float heightPx() const { return static_cast<float>(rows) * kTileSize; }

    TileType tileAt(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= cols || ty >= rows) return TileType::Empty;
        return tiles[static_cast<size_t>(ty * cols + tx)];
    }

    void setTile(int tx, int ty, TileType t) {
        if (tx < 0 || ty < 0 || tx >= cols || ty >= rows) return;
        tiles[static_cast<size_t>(ty * cols + tx)] = t;
    }

    int breakableGroupAt(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= cols || ty >= rows) return 0;
        size_t idx = static_cast<size_t>(ty * cols + tx);
        return (idx < breakableGroupIds.size()) ? breakableGroupIds[idx] : 0;
    }

    bool isSolid(int tx, int ty) const {
        TileType t = tileAt(tx, ty);
        return t == TileType::Solid || t == TileType::BreakableWall ||
               t == TileType::BreakableFloor || t == TileType::SpiritVent;
    }

    bool isSolidForButterfly(int tx, int ty) const {
        TileType t = tileAt(tx, ty);
        return t == TileType::Solid || t == TileType::BreakableWall || t == TileType::BreakableFloor;
    }
};

BiomePalette getBiomePalette(BiomeId biome);

class WorldLoader {
public:
    bool loadWorld(AAssetManager* mgr);
    const std::vector<RoomMeta>& rooms() const { return rooms_; }
    const RoomMeta* findMeta(const std::string& id) const;
    int storyRoomCount() const;

    bool loadRoom(AAssetManager* mgr, const std::string& roomId,
                  const std::unordered_set<std::string>& brokenTiles,
                  const std::unordered_set<std::string>& collectedIds,
                  bool hasDash, bool hasDoubleJump, bool hasSlam,
                  RoomData& outRoom) const;

    // Converts legacy sequential J/H/G & jade-id Y UIDs in an existing save into coordinate-key UIDs in place.
    void migrateCollectedUidsToCoords(std::unordered_set<std::string>& collected) const;

private:
    bool readAssetText(AAssetManager* mgr, const std::string& path, std::string& out) const;
    std::vector<RoomMeta> rooms_;
    std::unordered_map<std::string, size_t> roomIndex_;
};

} // namespace gd
