#pragma once

#include "../../math_types.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace gd {

// =========================================================================
// GLIMMERPHYSICS — Lightweight 120Hz Deterministic 2D Metroidvania Physics
// Fused from Hollow Knight / Silksong / Ori 1&2 / Nine Sols design pillars:
//   - Layered bitmask collision (Solid, OneWay, Slopes, Breakables, SpiritVents, MovingSolids)
//   - Sub-stepped axis-separated Kinematic AABB solver (zero tunneling, zero corner-snag)
//   - Moving platform / elevator rider carry + squish detection
//   - Walkable 45-degree slopes with downhill surface snap
//   - Configurable ceiling corner correction (Celeste / Silksong jump forgiveness)
//   - Environment Force Volumes (Updraft, Wind, Conveyor, Water, Ice)
//   - Continuous DDA Raycast, Swept AABB, Circle-Rect, and Segment-Rect queries
//   - Lightweight BounceBody solver for debris, shells, and future loot drops
// =========================================================================

namespace CollisionLayer {
    constexpr uint32_t None           = 0u;
    constexpr uint32_t Solid          = 1u << 0;
    constexpr uint32_t OneWay         = 1u << 1;
    constexpr uint32_t BreakableWall  = 1u << 2;
    constexpr uint32_t BreakableFloor = 1u << 3;
    constexpr uint32_t SpiritVent     = 1u << 4;
    constexpr uint32_t MovingSolid    = 1u << 5;
    constexpr uint32_t Slope          = 1u << 6;
    constexpr uint32_t Hazard         = 1u << 7;
    constexpr uint32_t Bounce         = 1u << 8;
    constexpr uint32_t PogoAnchor     = 1u << 9;
    constexpr uint32_t SpiritNode     = 1u << 10;

    // Standard composite masks
    constexpr uint32_t kPlayerSolid =
        Solid | BreakableWall | BreakableFloor | SpiritVent | MovingSolid | Slope;
    constexpr uint32_t kButterflySolid =
        Solid | BreakableWall | BreakableFloor | MovingSolid | Slope; // Flies cleanly through SpiritVent!
    constexpr uint32_t kEnemySolid =
        Solid | BreakableWall | BreakableFloor | SpiritVent | MovingSolid | Slope;
    constexpr uint32_t kProjectileSolid =
        Solid | BreakableWall | BreakableFloor | SpiritVent | MovingSolid | Slope;
    constexpr uint32_t kHarpoonSolid =
        Solid | BreakableWall | BreakableFloor | SpiritVent | MovingSolid | Slope;
    constexpr uint32_t kDebrisSolid =
        Solid | BreakableWall | BreakableFloor | SpiritVent | MovingSolid | Slope;
} // namespace CollisionLayer

enum class MovingSolidKind : uint8_t {
    Platform = 0,       // Full solid moving platform / elevator
    OneWayPlatform,     // Moving pass-through ledge (can jump up through, stand & ride on top)
    Gate,               // Retractable door controlled by a world flag (solid while closed)
    Crumble             // Breaks shortly after stepped on, then respawns
};

struct MovingSolid {
    int id = 0;
    MovingSolidKind kind = MovingSolidKind::Platform;
    Rect rect{0.0f, 0.0f, 64.0f, 16.0f};
    Vec2 startPos{0.0f, 0.0f}; // Top-left origin
    Vec2 endPos{0.0f, 0.0f};   // Top-left destination
    Vec2 prevPos{0.0f, 0.0f};
    Vec2 delta{0.0f, 0.0f};    // Exact movement during the current fixed step

    float speed = 90.0f;       // px/s along startPos <-> endPos
    float pauseTime = 0.45f;
    float pauseTimer = 0.0f;
    float progress = 0.0f;     // 0..1 along path
    int dir = 1;               // +1 forward, -1 reverse

    // Gate / Crumble runtime state
    std::string unlockFlag;    // For Gate: opens smoothly when flag is true
    bool active = true;
    bool solidEnabled = true;
    bool triggered = false;
    float crumbleTimer = 0.0f;
    float respawnTimer = 0.0f;

    Color fillColor{0.18f, 0.34f, 0.42f, 1.0f};
    Color glowColor{0.38f, 0.96f, 0.88f, 0.90f};

    bool isOneWay() const { return kind == MovingSolidKind::OneWayPlatform; }
};

enum class ForceVolumeKind : uint8_t {
    Updraft = 0,    // Silksong/Ori thermal air current (lifts player & enemies upward)
    Wind,           // Directional wind push
    Conveyor,       // Silksong conveyor belt horizontal carry on ground
    Water,          // Buoyant water volume (low gravity + drag)
    Ice             // Low-friction slippery ground surface
};

struct ForceVolume {
    ForceVolumeKind kind = ForceVolumeKind::Updraft;
    Rect bounds{0.0f, 0.0f, 64.0f, 128.0f};
    Vec2 force{0.0f, -1200.0f}; // Updraft/Wind accel or Conveyor belt velocity in force.x
    float gravityMult = 1.0f;
    float drag = 0.0f;
    float frictionMult = 1.0f;
    bool active = true;
};

struct KinematicBody {
    Vec2 pos{0.0f, 0.0f};       // Center position in world pixels
    Vec2 vel{0.0f, 0.0f};       // Velocity in px/s
    float halfW = 10.0f;
    float halfH = 14.0f;

    uint32_t solidMask = CollisionLayer::kPlayerSolid;
    bool collideOneWay = true;
    bool dropThroughOneWay = false;
    bool enableSlopes = true;
    bool enableCornerCorrection = false;
    float cornerCorrectionPx = 5.0f;
    float wallProbeDist = 4.5f;
    float skinWidth = 0.01f;
    int ridingSolidId = -1;     // Carried over from previous step's ContactState

    Rect bounds() const {
        return {pos.x - halfW, pos.y - halfH, halfW * 2.0f, halfH * 2.0f};
    }

    Rect boundsAt(Vec2 p) const {
        return {p.x - halfW, p.y - halfH, halfW * 2.0f, halfH * 2.0f};
    }

    Rect shrunkBounds(float inset) const {
        float hw = std::max(1.0f, halfW - inset);
        float hh = std::max(1.0f, halfH - inset);
        return {pos.x - hw, pos.y - hh, hw * 2.0f, hh * 2.0f};
    }
};

struct ContactState {
    bool onGround = false;
    bool onOneWay = false;
    bool onSlope = false;
    bool hitCeiling = false;
    bool hitLeft = false;
    bool hitRight = false;
    bool crushed = false;
    int wallDir = 0;            // -1 = solid wall on left, +1 = solid wall on right
    int ridingSolidId = -1;     // MovingSolid::id if standing on a moving platform
    Vec2 groundNormal{0.0f, -1.0f};
    Vec2 carryDelta{0.0f, 0.0f};
    int hitTileX = -1;
    int hitTileY = -1;

    // Sampled environment force volumes at body bounds
    bool inUpdraft = false;
    bool inWater = false;
    bool onIce = false;
    Vec2 envAccel{0.0f, 0.0f};
    float envGravityMult = 1.0f;
    float envDrag = 0.0f;
    float envFrictionMult = 1.0f;
    float conveyorVx = 0.0f;
};

struct RaycastHit {
    bool hit = false;
    float distance = 0.0f;
    float fraction = 1.0f;
    Vec2 point{0.0f, 0.0f};
    Vec2 normal{0.0f, 0.0f};
    uint32_t layer = CollisionLayer::None;
    int tileX = -1;
    int tileY = -1;
    int solidId = -1;
};

struct SweepHit {
    bool hit = false;
    float fraction = 1.0f;
    Vec2 endPos{0.0f, 0.0f};
    Vec2 normal{0.0f, 0.0f};
    uint32_t layer = CollisionLayer::None;
    int tileX = -1;
    int tileY = -1;
    int solidId = -1;
};

struct BounceBody {
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float halfW = 4.0f;
    float halfH = 3.0f;
    float gravity = 980.0f;
    float maxFallSpeed = 680.0f;
    float wallRestitution = 0.45f;
    float floorRestitution = 0.36f;
    float bounceThreshold = 75.0f;
    float floorFriction = 0.72f;
    float rot = 0.0f;
    float rotVel = 0.0f;
    float rotFloorDamp = 0.58f;
    float rotWallFlip = -0.70f;
};

// =========================================================================
// UNIFIED 2D GEOMETRY PRIMITIVES (Shared by Combat, Bosses & Physics)
// =========================================================================

inline float pointToSegmentDistSq(Vec2 p, Vec2 a, Vec2 b) {
    Vec2 ab = b - a;
    float l2 = ab.lenSq();
    if (l2 < 1e-4f) return (p - a).lenSq();
    float t = clampf(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / l2, 0.0f, 1.0f);
    Vec2 proj = a + ab * t;
    return (p - proj).lenSq();
}

inline bool circleIntersectsRect(Vec2 center, float radius, const Rect& r) {
    float cx = clampf(center.x, r.left(), r.right());
    float cy = clampf(center.y, r.top(), r.bottom());
    float dx = center.x - cx;
    float dy = center.y - cy;
    return (dx * dx + dy * dy) <= (radius * radius);
}

inline bool segmentIntersectsRect(Vec2 a, Vec2 b, float halfThickness, const Rect& r) {
    Rect expanded = r.expanded(halfThickness);
    Vec2 d = b - a;
    float tmin = 0.0f;
    float tmax = 1.0f;

    auto slab = [&](float origin, float dir, float lo, float hi) -> bool {
        if (std::fabs(dir) < 1e-6f) {
            return (origin >= lo && origin <= hi);
        }
        float invD = 1.0f / dir;
        float t1 = (lo - origin) * invD;
        float t2 = (hi - origin) * invD;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        return tmin <= tmax;
    };

    if (!slab(a.x, d.x, expanded.left(), expanded.right())) return false;
    if (!slab(a.y, d.y, expanded.top(), expanded.bottom())) return false;
    return true;
}

inline bool rayIntersectsAABB(Vec2 origin, Vec2 dir, float maxDist, const Rect& box,
                              float& outT, Vec2& outNormal) {
    float tmin = 0.0f;
    float tmax = maxDist;
    Vec2 hitNorm{0.0f, 0.0f};

    auto testAxis = [&](float o, float d, float lo, float hi, Vec2 nLo, Vec2 nHi) -> bool {
        if (std::fabs(d) < 1e-6f) {
            return (o >= lo && o <= hi);
        }
        float inv = 1.0f / d;
        float t1 = (lo - o) * inv;
        float t2 = (hi - o) * inv;
        Vec2 n1 = nLo;
        if (t1 > t2) {
            std::swap(t1, t2);
            n1 = nHi;
        }
        if (t1 > tmin) {
            tmin = t1;
            hitNorm = n1;
        }
        tmax = std::min(tmax, t2);
        return tmin <= tmax;
    };

    if (!testAxis(origin.x, dir.x, box.left(), box.right(), {-1.0f, 0.0f}, {1.0f, 0.0f})) return false;
    if (!testAxis(origin.y, dir.y, box.top(), box.bottom(), {0.0f, -1.0f}, {0.0f, 1.0f})) return false;
    if (tmin < 0.0f || tmin > maxDist) return false;
    outT = tmin;
    outNormal = hitNorm;
    return true;
}

} // namespace gd
