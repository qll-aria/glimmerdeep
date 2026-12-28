#pragma once

#include "physics_types.h"
#include "../../entities.h"
#include <functional>
#include <vector>

namespace gd {

// =========================================================================
// PhysicsWorld — Unified 2D Metroidvania Collision, Kinematic & Query Engine
//   - Zero Android / OpenGL dependencies (pure deterministic C++17)
//   - Binds directly to room tile array + dynamic MovingSolids & ForceVolumes
//   - Single source of truth for Player, Enemies, Bosses, Harpoon,
//     Projectiles, Spirit Butterfly, and Bouncing Debris!
// =========================================================================
class PhysicsWorld {
public:
    void bindTileGrid(int cols, int rows, float tileSize, const std::vector<TileType>* tiles);
    void clearDynamic();

    int addMovingSolid(const MovingSolid& solid);
    void addForceVolume(const ForceVolume& volume);

    // External transient solid barriers (e.g. BattleArena light-gates while locked).
    // Treated exactly like non-OneWay MovingSolids for bodies whose mask includes MovingSolid
    // (blocks movement, ground/wall probes, canOccupy and raycast/sweepBox). Cleared per room.
    void setExternalBlockers(const std::vector<Rect>& blockers);
    void clearExternalBlockers();

    // Advance all MovingSolids (platforms, elevators, flag gates, crumble bridges) for one fixed step.
    void stepDynamicSolids(float dt, const std::function<bool(const std::string&)>& isFlagSet);

    // Notify a crumble platform that an actor landed on it.
    void notifyCrumbleTouched(int solidId);

    const std::vector<MovingSolid>& movingSolids() const { return solids_; }
    const std::vector<ForceVolume>& forceVolumes() const { return volumes_; }

    int cols() const { return cols_; }
    int rows() const { return rows_; }
    float tileSize() const { return tileSize_; }
    float worldWidth() const { return static_cast<float>(cols_) * tileSize_; }
    float worldHeight() const { return static_cast<float>(rows_) * tileSize_; }

    // Tile classification helpers
    TileType tileAt(int tx, int ty) const;
    uint32_t tileLayer(int tx, int ty) const;
    bool isTileMaskMatch(int tx, int ty, uint32_t mask) const;
    bool isSlopeTile(int tx, int ty) const;
    float slopeSurfaceY(int tx, int ty, float worldX) const;
    Vec2 slopeNormal(int tx, int ty) const;

    // Core Kinematic Solver (Celeste/Silksong deterministic AABB + Slopes + MovingSolids + Corner Correction)
    void moveAndCollide(KinematicBody& body, float dt, ContactState& outContact) const;

    // Lightweight bouncing physics solver for stone shards, enemy carapaces & drops
    void stepBounceBody(BounceBody& b, float dt, uint32_t mask = CollisionLayer::kDebrisSolid) const;

    // Spatial Queries & Probes
    bool canOccupy(const Rect& rect, uint32_t mask, bool checkRoomBounds = true, float roomMargin = 4.0f) const;
    bool probeWall(const Rect& actorBounds, int dir, float probeDist, uint32_t mask) const;
    bool probeGroundAhead(const Rect& actorBounds, int dir, float lookAheadPx, float dropDepthPx,
                          uint32_t mask, bool countOneWay = true) const;
    void sampleForceVolumes(const Rect& rect, ContactState& outContact) const;

    // Continuous 2D DDA Raycast against TileGrid + active MovingSolids
    RaycastHit raycast(Vec2 origin, Vec2 dirNorm, float maxDist, uint32_t mask) const;

    // Continuous Swept AABB against TileGrid + active MovingSolids (anti-tunneling for projectiles/dashes)
    SweepHit sweepBox(const Rect& box, Vec2 delta, uint32_t mask) const;

    // Tile-range overlap helper: returns true if any tile intersecting rect matches mask
    bool overlapsTileMask(const Rect& rect, uint32_t mask, int* outTx = nullptr, int* outTy = nullptr) const;

private:
    int toTile(float px) const { return static_cast<int>(std::floor(px / tileSize_)); }
    const MovingSolid* findSolid(int id) const;
    const Rect* findExternalBlocker(const Rect& r) const;
    bool isSolidRectBlocked(const Rect& rect, uint32_t mask, int ignoreSolidId = -1) const;
    void moveStepSub(KinematicBody& body, Vec2 stepDelta, bool wasOnSlope, ContactState& contact) const;

    int cols_ = 0;
    int rows_ = 0;
    float tileSize_ = kTileSize;
    const std::vector<TileType>* tiles_ = nullptr;

    std::vector<MovingSolid> solids_;
    std::vector<Rect> externalBlockers_;
    std::vector<ForceVolume> volumes_;
    int nextSolidId_ = 1;
};

} // namespace gd
