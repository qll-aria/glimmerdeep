#include "physics_world.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace gd {

void PhysicsWorld::bindTileGrid(int cols, int rows, float tileSize, const std::vector<TileType>* tiles) {
    cols_ = std::max(0, cols);
    rows_ = std::max(0, rows);
    tileSize_ = (tileSize > 1.0f) ? tileSize : kTileSize;
    tiles_ = tiles;
}

void PhysicsWorld::clearDynamic() {
    solids_.clear();
    volumes_.clear();
    externalBlockers_.clear();
    nextSolidId_ = 1;
}

void PhysicsWorld::setExternalBlockers(const std::vector<Rect>& blockers) {
    externalBlockers_ = blockers;
}

void PhysicsWorld::clearExternalBlockers() {
    externalBlockers_.clear();
}

const Rect* PhysicsWorld::findExternalBlocker(const Rect& r) const {
    for (const auto& b : externalBlockers_) {
        if (r.intersects(b)) return &b;
    }
    return nullptr;
}

int PhysicsWorld::addMovingSolid(const MovingSolid& solid) {
    MovingSolid copy = solid;
    copy.id = nextSolidId_++;
    copy.prevPos = {copy.rect.x, copy.rect.y};
    copy.delta = {0.0f, 0.0f};
    solids_.push_back(std::move(copy));
    return solids_.back().id;
}

void PhysicsWorld::addForceVolume(const ForceVolume& volume) {
    volumes_.push_back(volume);
}

void PhysicsWorld::notifyCrumbleTouched(int solidId) {
    for (auto& s : solids_) {
        if (s.id == solidId && s.kind == MovingSolidKind::Crumble && s.solidEnabled && !s.triggered) {
            s.triggered = true;
            s.crumbleTimer = 0.55f;
            break;
        }
    }
}

void PhysicsWorld::stepDynamicSolids(float dt, const std::function<bool(const std::string&)>& isFlagSet) {
    for (auto& s : solids_) {
        s.prevPos = {s.rect.x, s.rect.y};
        s.delta = {0.0f, 0.0f};
        if (!s.active) continue;

        if (s.kind == MovingSolidKind::Platform || s.kind == MovingSolidKind::OneWayPlatform) {
            Vec2 span = s.endPos - s.startPos;
            float dist = span.len();
            if (dist < 1.0f || s.speed <= 0.1f) continue;

            if (s.pauseTimer > 0.0f) {
                s.pauseTimer = std::max(0.0f, s.pauseTimer - dt);
                continue;
            }
            float stepFrac = (s.speed * dt) / dist;
            s.progress += static_cast<float>(s.dir) * stepFrac;
            if (s.progress >= 1.0f) {
                s.progress = 1.0f;
                s.dir = -1;
                s.pauseTimer = s.pauseTime;
            } else if (s.progress <= 0.0f) {
                s.progress = 0.0f;
                s.dir = 1;
                s.pauseTimer = s.pauseTime;
            }
            // Smooth ease-in-out near endpoints feels like Silksong/Ori lifts!
            float u = s.progress * s.progress * (3.0f - 2.0f * s.progress);
            float nx = s.startPos.x + span.x * u;
            float ny = s.startPos.y + span.y * u;
            s.delta = {nx - s.rect.x, ny - s.rect.y};
            s.rect.x = nx;
            s.rect.y = ny;
        } else if (s.kind == MovingSolidKind::Gate) {
            bool unlocked = (!s.unlockFlag.empty() && isFlagSet && isFlagSet(s.unlockFlag));
            float target = unlocked ? 1.0f : 0.0f;
            Vec2 span = s.endPos - s.startPos;
            float dist = std::max(1.0f, span.len());
            float stepFrac = (std::max(120.0f, s.speed) * dt) / dist;
            s.progress = approach(s.progress, target, stepFrac);
            float nx = s.startPos.x + span.x * s.progress;
            float ny = s.startPos.y + span.y * s.progress;
            s.delta = {nx - s.rect.x, ny - s.rect.y};
            s.rect.x = nx;
            s.rect.y = ny;
            s.solidEnabled = (s.progress < 0.85f);
        } else if (s.kind == MovingSolidKind::Crumble) {
            if (s.solidEnabled) {
                if (s.triggered) {
                    s.crumbleTimer -= dt;
                    if (s.crumbleTimer <= 0.0f) {
                        s.solidEnabled = false;
                        s.triggered = false;
                        s.respawnTimer = 2.6f;
                    }
                }
            } else {
                s.respawnTimer -= dt;
                if (s.respawnTimer <= 0.0f) {
                    s.solidEnabled = true;
                }
            }
        }
    }
}

TileType PhysicsWorld::tileAt(int tx, int ty) const {
    if (!tiles_ || tx < 0 || ty < 0 || tx >= cols_ || ty >= rows_) return TileType::Empty;
    size_t idx = static_cast<size_t>(ty * cols_ + tx);
    if (idx >= tiles_->size()) return TileType::Empty;
    return (*tiles_)[idx];
}

uint32_t PhysicsWorld::tileLayer(int tx, int ty) const {
    switch (tileAt(tx, ty)) {
        case TileType::Solid:          return CollisionLayer::Solid;
        case TileType::OneWay:         return CollisionLayer::OneWay;
        case TileType::BreakableWall:  return CollisionLayer::BreakableWall;
        case TileType::BreakableFloor: return CollisionLayer::BreakableFloor;
        case TileType::SpiritVent:     return CollisionLayer::SpiritVent;
        case TileType::SlopeUpRight:
        case TileType::SlopeUpLeft:    return CollisionLayer::Slope;
        case TileType::SpikeUp:
        case TileType::SpikeDown:      return CollisionLayer::Hazard;
        case TileType::BounceMushroom: return CollisionLayer::Bounce;
        case TileType::PogoBud:        return CollisionLayer::PogoAnchor;
        case TileType::SpiritNode:     return CollisionLayer::SpiritNode;
        default:                       return CollisionLayer::None;
    }
}

bool PhysicsWorld::isTileMaskMatch(int tx, int ty, uint32_t mask) const {
    return (tileLayer(tx, ty) & mask) != 0u;
}

bool PhysicsWorld::isSlopeTile(int tx, int ty) const {
    TileType t = tileAt(tx, ty);
    return t == TileType::SlopeUpRight || t == TileType::SlopeUpLeft;
}

float PhysicsWorld::slopeSurfaceY(int tx, int ty, float worldX) const {
    float tileLeft = static_cast<float>(tx) * tileSize_;
    float tileTop  = static_cast<float>(ty) * tileSize_;
    float u = clampf((worldX - tileLeft) / tileSize_, 0.0f, 1.0f);
    TileType t = tileAt(tx, ty);
    if (t == TileType::SlopeUpRight) {
        // '/' rises from bottom-left (tileTop + tileSize) to top-right (tileTop)
        return tileTop + (1.0f - u) * tileSize_;
    }
    if (t == TileType::SlopeUpLeft) {
        // '\' rises from top-left (tileTop) to bottom-right (tileTop + tileSize)
        return tileTop + u * tileSize_;
    }
    return tileTop;
}

Vec2 PhysicsWorld::slopeNormal(int tx, int ty) const {
    constexpr float kInvSqrt2 = 0.70710678f;
    TileType t = tileAt(tx, ty);
    if (t == TileType::SlopeUpRight) return {-kInvSqrt2, -kInvSqrt2};
    if (t == TileType::SlopeUpLeft)  return { kInvSqrt2, -kInvSqrt2};
    return {0.0f, -1.0f};
}

const MovingSolid* PhysicsWorld::findSolid(int id) const {
    if (id <= 0) return nullptr;
    for (const auto& s : solids_) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

bool PhysicsWorld::isSolidRectBlocked(const Rect& rect, uint32_t mask, int ignoreSolidId) const {
    // Check non-slope solid tiles
    uint32_t fullBlockMask = mask & ~(CollisionLayer::Slope | CollisionLayer::OneWay | CollisionLayer::MovingSolid);
    if (fullBlockMask != 0u) {
        int tx0 = std::max(0, toTile(rect.left()));
        int tx1 = std::min(cols_ - 1, toTile(rect.right()));
        int ty0 = std::max(0, toTile(rect.top()));
        int ty1 = std::min(rows_ - 1, toTile(rect.bottom()));
        for (int ty = ty0; ty <= ty1; ++ty) {
            for (int tx = tx0; tx <= tx1; ++tx) {
                if (isTileMaskMatch(tx, ty, fullBlockMask)) return true;
            }
        }
    }
    if ((mask & CollisionLayer::MovingSolid) != 0u) {
        for (const auto& s : solids_) {
            if (!s.active || !s.solidEnabled || s.isOneWay() || s.id == ignoreSolidId) continue;
            if (rect.intersects(s.rect)) return true;
        }
        if (findExternalBlocker(rect) != nullptr) return true;
    }
    return false;
}

void PhysicsWorld::sampleForceVolumes(const Rect& rect, ContactState& outContact) const {
    outContact.inUpdraft = false;
    outContact.inWater = false;
    outContact.onIce = false;
    outContact.envAccel = {0.0f, 0.0f};
    outContact.envGravityMult = 1.0f;
    outContact.envDrag = 0.0f;
    outContact.envFrictionMult = 1.0f;
    outContact.conveyorVx = 0.0f;

    for (const auto& v : volumes_) {
        if (!v.active || !rect.intersects(v.bounds)) continue;
        switch (v.kind) {
            case ForceVolumeKind::Updraft:
                outContact.inUpdraft = true;
                outContact.envAccel += v.force;
                outContact.envGravityMult = std::min(outContact.envGravityMult, v.gravityMult);
                break;
            case ForceVolumeKind::Wind:
                outContact.envAccel += v.force;
                break;
            case ForceVolumeKind::Conveyor:
                outContact.conveyorVx += v.force.x;
                break;
            case ForceVolumeKind::Water:
                outContact.inWater = true;
                outContact.envGravityMult = std::min(outContact.envGravityMult, v.gravityMult);
                outContact.envDrag = std::max(outContact.envDrag, v.drag);
                break;
            case ForceVolumeKind::Ice:
                outContact.onIce = true;
                outContact.envFrictionMult = std::min(outContact.envFrictionMult, v.frictionMult);
                break;
        }
    }
}

void PhysicsWorld::moveStepSub(KinematicBody& body, Vec2 stepDelta, bool wasOnSlope, ContactState& contact) const {
    const float halfW = body.halfW;
    const float halfH = body.halfH;
    const float skin = body.skinWidth;
    const uint32_t blockTileMask = body.solidMask & ~(CollisionLayer::Slope | CollisionLayer::OneWay | CollisionLayer::MovingSolid);
    const bool checkMoving = (body.solidMask & CollisionLayer::MovingSolid) != 0u;
    const bool checkSlopes = body.enableSlopes && ((body.solidMask & CollisionLayer::Slope) != 0u);

    // ----- 1. HORIZONTAL PASS -----
    if (std::fabs(stepDelta.x) > 1e-6f) {
        body.pos.x += stepDelta.x;
        int ty0 = std::max(0, toTile(body.pos.y - halfH + 2.0f));
        int ty1 = std::min(rows_ - 1, toTile(body.pos.y + halfH - 2.0f));

        if (stepDelta.x > 0.0f) {
            int tx = toTile(body.pos.x + halfW);
            for (int ty = ty0; ty <= ty1; ++ty) {
                if (isTileMaskMatch(tx, ty, blockTileMask)) {
                    // Smooth crest exit when walking off the top of a SlopeUpRight onto an adjacent flat tile
                    if (checkSlopes && ty == ty1 && (wasOnSlope || isSlopeTile(tx - 1, ty))) {
                        float crestY = static_cast<float>(ty) * tileSize_ - halfH - skin;
                        if ((body.pos.y - crestY) <= halfW + 4.0f &&
                            !isSolidRectBlocked(body.boundsAt({body.pos.x, crestY}), body.solidMask)) {
                            body.pos.y = crestY;
                            contact.onGround = true;
                            break;
                        }
                    }
                    body.pos.x = static_cast<float>(tx) * tileSize_ - halfW - skin;
                    body.vel.x = 0.0f;
                    contact.hitRight = true;
                    contact.hitTileX = tx;
                    contact.hitTileY = ty;
                    break;
                }
            }
            if (checkMoving) {
                Rect r = body.bounds();
                r.y += 2.0f; r.h = std::max(1.0f, r.h - 4.0f);
                for (const auto& s : solids_) {
                    if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
                    if (r.intersects(s.rect)) {
                        body.pos.x = s.rect.left() - halfW - skin;
                        body.vel.x = 0.0f;
                        contact.hitRight = true;
                        break;
                    }
                }
                if (!contact.hitRight) {
                    if (const Rect* eb = findExternalBlocker(r)) {
                        body.pos.x = eb->left() - halfW - skin;
                        body.vel.x = 0.0f;
                        contact.hitRight = true;
                    }
                }
            }
        } else {
            int tx = toTile(body.pos.x - halfW);
            for (int ty = ty0; ty <= ty1; ++ty) {
                if (isTileMaskMatch(tx, ty, blockTileMask)) {
                    // Smooth crest exit when walking off the top of a SlopeUpLeft onto an adjacent flat tile
                    if (checkSlopes && ty == ty1 && (wasOnSlope || isSlopeTile(tx + 1, ty))) {
                        float crestY = static_cast<float>(ty) * tileSize_ - halfH - skin;
                        if ((body.pos.y - crestY) <= halfW + 4.0f &&
                            !isSolidRectBlocked(body.boundsAt({body.pos.x, crestY}), body.solidMask)) {
                            body.pos.y = crestY;
                            contact.onGround = true;
                            break;
                        }
                    }
                    body.pos.x = static_cast<float>(tx + 1) * tileSize_ + halfW + skin;
                    body.vel.x = 0.0f;
                    contact.hitLeft = true;
                    contact.hitTileX = tx;
                    contact.hitTileY = ty;
                    break;
                }
            }
            if (checkMoving) {
                Rect r = body.bounds();
                r.y += 2.0f; r.h = std::max(1.0f, r.h - 4.0f);
                for (const auto& s : solids_) {
                    if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
                    if (r.intersects(s.rect)) {
                        body.pos.x = s.rect.right() + halfW + skin;
                        body.vel.x = 0.0f;
                        contact.hitLeft = true;
                        break;
                    }
                }
                if (!contact.hitLeft) {
                    if (const Rect* eb = findExternalBlocker(r)) {
                        body.pos.x = eb->right() + halfW + skin;
                        body.vel.x = 0.0f;
                        contact.hitLeft = true;
                    }
                }
            }
        }
    }

    // ----- 2. WALL PROBE -----
    {
        int ty0 = std::max(0, toTile(body.pos.y - halfH + 2.0f));
        int ty1 = std::min(rows_ - 1, toTile(body.pos.y + halfH - 2.0f));
        int txL = toTile(body.pos.x - halfW - body.wallProbeDist);
        int txR = toTile(body.pos.x + halfW + body.wallProbeDist);
        contact.wallDir = 0;
        for (int ty = ty0; ty <= ty1; ++ty) {
            if (isTileMaskMatch(txL, ty, blockTileMask)) contact.wallDir = -1;
            if (isTileMaskMatch(txR, ty, blockTileMask)) contact.wallDir = 1;
        }
        if (checkMoving && contact.wallDir == 0) {
            Rect probeL{body.pos.x - halfW - body.wallProbeDist, body.pos.y - halfH + 2.0f, body.wallProbeDist, halfH * 2.0f - 4.0f};
            Rect probeR{body.pos.x + halfW, body.pos.y - halfH + 2.0f, body.wallProbeDist, halfH * 2.0f - 4.0f};
            for (const auto& s : solids_) {
                if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
                if (probeL.intersects(s.rect)) contact.wallDir = -1;
                if (probeR.intersects(s.rect)) contact.wallDir = 1;
            }
            if (contact.wallDir == 0) {
                if (findExternalBlocker(probeL)) contact.wallDir = -1;
                if (findExternalBlocker(probeR)) contact.wallDir = 1;
            }
        }
    }

    // ----- 3. VERTICAL PASS -----
    float prevBottom = body.pos.y + halfH;
    body.pos.y += stepDelta.y;
    int tx0 = std::max(0, toTile(body.pos.x - halfW + 2.0f));
    int tx1 = std::min(cols_ - 1, toTile(body.pos.x + halfW - 2.0f));

    if (stepDelta.y >= 0.0f) {
        // Static tiles (Solid / Breakables / SpiritVent / OneWay)
        float probeY = body.pos.y + halfH + (stepDelta.y == 0.0f ? 0.5f : 0.0f);
        int ty = toTile(probeY);
        for (int tx = tx0; tx <= tx1; ++tx) {
            TileType t = tileAt(tx, ty);
            bool landOneWay = (body.collideOneWay && t == TileType::OneWay &&
                               prevBottom <= static_cast<float>(ty) * tileSize_ + 5.0f &&
                               !body.dropThroughOneWay);
            if (isTileMaskMatch(tx, ty, blockTileMask) || landOneWay) {
                body.pos.y = static_cast<float>(ty) * tileSize_ - halfH - skin;
                body.vel.y = 0.0f;
                contact.onGround = true;
                contact.onOneWay = landOneWay;
                contact.groundNormal = {0.0f, -1.0f};
                contact.ridingSolidId = -1;
                contact.hitTileX = tx;
                contact.hitTileY = ty;
                break;
            }
        }

        // Dynamic MovingSolids (Solid platforms & OneWay moving platforms)
        if (checkMoving) {
            Rect footRect{body.pos.x - halfW + 2.0f, body.pos.y - halfH, halfW * 2.0f - 4.0f,
                          halfH * 2.0f + (stepDelta.y == 0.0f ? 0.75f : 0.0f)};
            for (const auto& s : solids_) {
                if (!s.active || !s.solidEnabled) continue;
                if (s.isOneWay()) {
                    if (!body.collideOneWay || body.dropThroughOneWay) continue;
                    if (prevBottom > s.rect.top() + 6.0f + std::max(0.0f, s.delta.y)) continue;
                }
                if (footRect.intersects(s.rect) && body.pos.y + halfH >= s.rect.top() - 1.0f &&
                    prevBottom <= s.rect.top() + 8.0f + std::fabs(stepDelta.y) + std::fabs(s.delta.y)) {
                    body.pos.y = s.rect.top() - halfH - skin;
                    body.vel.y = 0.0f;
                    contact.onGround = true;
                    contact.onOneWay = s.isOneWay();
                    contact.groundNormal = {0.0f, -1.0f};
                    contact.ridingSolidId = s.id;
                    break;
                }
            }
            if (!contact.onGround) {
                for (const auto& b : externalBlockers_) {
                    if (footRect.intersects(b) && body.pos.y + halfH >= b.top() - 1.0f &&
                        prevBottom <= b.top() + 8.0f + std::fabs(stepDelta.y)) {
                        body.pos.y = b.top() - halfH - skin;
                        body.vel.y = 0.0f;
                        contact.onGround = true;
                        contact.groundNormal = {0.0f, -1.0f};
                        contact.ridingSolidId = -1;
                        break;
                    }
                }
            }
        }

        // Walkable 45-degree Slopes using exact Minkowski AABB contact corners:
        //   SlopeUpRight ('/') contacts at bottom-right (pos.x + halfW)
        //   SlopeUpLeft  ('\') contacts at bottom-left  (pos.x - halfW)
        if (checkSlopes) {
            int footTile = toTile(body.pos.y + halfH + 1.0f);
            int checkRows[3] = {footTile, footTile - 1, footTile + 1};
            struct SlopeProbe { float px; TileType want; };
            SlopeProbe probes[2] = {
                {body.pos.x + halfW, TileType::SlopeUpRight},
                {body.pos.x - halfW, TileType::SlopeUpLeft}
            };
            bool snappedSlope = false;
            for (int pi = 0; pi < 2 && !snappedSlope; ++pi) {
                int sxTile = toTile(probes[pi].px);
                for (int ri = 0; ri < 3; ++ri) {
                    int syTile = checkRows[ri];
                    if (tileAt(sxTile, syTile) != probes[pi].want) continue;
                    float surfY = slopeSurfaceY(sxTile, syTile, probes[pi].px);
                    float bottomY = body.pos.y + halfH;
                    float snapTolerance = wasOnSlope ? 12.0f : 6.0f;
                    if (bottomY >= surfY - snapTolerance && bottomY <= surfY + tileSize_ * 0.75f) {
                        body.pos.y = surfY - halfH - skin;
                        body.vel.y = 0.0f;
                        contact.onGround = true;
                        contact.onSlope = true;
                        contact.groundNormal = slopeNormal(sxTile, syTile);
                        contact.ridingSolidId = -1;
                        contact.hitTileX = sxTile;
                        contact.hitTileY = syTile;
                        snappedSlope = true;
                        break;
                    }
                }
            }
        }
    } else if (stepDelta.y < 0.0f) {
        int ty = toTile(body.pos.y - halfH);
        bool blockedCeiling = false;
        int hitTx = -1;
        for (int tx = tx0; tx <= tx1; ++tx) {
            if (isTileMaskMatch(tx, ty, blockTileMask)) {
                blockedCeiling = true;
                hitTx = tx;
                break;
            }
        }

        // Celeste / Silksong Ceiling Corner Correction:
        // If only a tiny outer edge (<= cornerCorrectionPx) clips a ceiling tile corner while moving up,
        // nudge horizontally around the corner instead of bonking the jump dead!
        if (blockedCeiling && body.enableCornerCorrection && body.cornerCorrectionPx > 0.5f) {
            float maxNudge = body.cornerCorrectionPx;
            bool nudged = false;
            for (int stepPx = 1; stepPx <= static_cast<int>(std::ceil(maxNudge)); ++stepPx) {
                float d = std::min(maxNudge, static_cast<float>(stepPx));
                for (int sign : {-1, 1}) {
                    Vec2 cand{body.pos.x + sign * d, body.pos.y};
                    Rect cr = body.boundsAt(cand);
                    cr.x += 1.5f; cr.w = std::max(1.0f, cr.w - 3.0f);
                    if (!isSolidRectBlocked(cr, body.solidMask)) {
                        body.pos.x = cand.x;
                        blockedCeiling = false;
                        nudged = true;
                        break;
                    }
                }
                if (nudged) break;
            }
        }

        if (blockedCeiling) {
            body.pos.y = static_cast<float>(ty + 1) * tileSize_ + halfH + skin;
            body.vel.y = 0.0f;
            contact.hitCeiling = true;
            contact.hitTileX = hitTx;
            contact.hitTileY = ty;
        }

        if (checkMoving && !contact.hitCeiling) {
            Rect headRect{body.pos.x - halfW + 2.0f, body.pos.y - halfH, halfW * 2.0f - 4.0f, halfH * 2.0f};
            for (const auto& s : solids_) {
                if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
                if (headRect.intersects(s.rect)) {
                    body.pos.y = s.rect.bottom() + halfH + skin;
                    body.vel.y = 0.0f;
                    contact.hitCeiling = true;
                    break;
                }
            }
            if (!contact.hitCeiling) {
                for (const auto& b : externalBlockers_) {
                    if (headRect.intersects(b)) {
                        body.pos.y = b.bottom() + halfH + skin;
                        body.vel.y = 0.0f;
                        contact.hitCeiling = true;
                        break;
                    }
                }
            }
        }
    }
}

void PhysicsWorld::moveAndCollide(KinematicBody& body, float dt, ContactState& outContact) const {
    bool prevSlope = outContact.onSlope;
    int prevRidingId = body.ridingSolidId;
    outContact = ContactState{};

    // 1. Carry actor along any MovingSolid it was standing on last step!
    if (prevRidingId > 0) {
        if (const MovingSolid* ride = findSolid(prevRidingId)) {
            if (ride->active && ride->solidEnabled && (std::fabs(ride->delta.x) > 1e-5f || std::fabs(ride->delta.y) > 1e-5f)) {
                outContact.carryDelta = ride->delta;
                // Apply horizontal carry safely (stop if pinned against a wall -> flag crushed!)
                if (std::fabs(ride->delta.x) > 1e-5f) {
                    Vec2 cand{body.pos.x + ride->delta.x, body.pos.y};
                    Rect testR = body.boundsAt(cand);
                    testR.y += 2.0f; testR.h = std::max(1.0f, testR.h - 4.0f);
                    if (!isSolidRectBlocked(testR, body.solidMask, ride->id)) {
                        body.pos.x = cand.x;
                    } else {
                        outContact.crushed = true;
                    }
                }
                if (std::fabs(ride->delta.y) > 1e-5f) {
                    Vec2 cand{body.pos.x, body.pos.y + ride->delta.y};
                    Rect testR = body.boundsAt(cand);
                    testR.x += 2.0f; testR.w = std::max(1.0f, testR.w - 4.0f);
                    if (!isSolidRectBlocked(testR, body.solidMask, ride->id)) {
                        body.pos.y = cand.y;
                    } else {
                        outContact.crushed = true;
                    }
                }
            }
        }
    }

    // 2. Sample environmental ForceVolumes (Updraft / Wind / Conveyor / Water / Ice)
    sampleForceVolumes(body.bounds(), outContact);

    // 3. Automatic anti-tunneling sub-stepping for high-speed travel (Harpoon Zip / Dash / Fast Fall)
    Vec2 totalDelta{(body.vel.x + (outContact.conveyorVx)) * dt, body.vel.y * dt};
    float maxStepX = std::max(4.0f, body.halfW * 1.4f);
    float maxStepY = std::max(4.0f, body.halfH * 1.4f);
    int subSteps = std::max(1, static_cast<int>(std::ceil(std::max(
        std::fabs(totalDelta.x) / maxStepX,
        std::fabs(totalDelta.y) / maxStepY))));
    subSteps = std::min(subSteps, 8);

    Vec2 subDelta{totalDelta.x / static_cast<float>(subSteps),
                  totalDelta.y / static_cast<float>(subSteps)};
    for (int i = 0; i < subSteps; ++i) {
        moveStepSub(body, subDelta, prevSlope || outContact.onSlope, outContact);
        // If velocity was zeroed on an axis mid-substep, zero remaining subDelta on that axis too
        if (outContact.hitLeft || outContact.hitRight) subDelta.x = 0.0f;
        if (outContact.onGround || outContact.hitCeiling) subDelta.y = 0.0f;
    }

    body.ridingSolidId = outContact.onGround ? outContact.ridingSolidId : -1;
}

void PhysicsWorld::stepBounceBody(BounceBody& b, float dt, uint32_t mask) const {
    b.vel.y = std::min(b.maxFallSpeed, b.vel.y + b.gravity * dt);

    // Horizontal step with wall bounce
    float nx = b.pos.x + b.vel.x * dt;
    Rect rx{nx - b.halfW, b.pos.y - b.halfH + 1.0f, b.halfW * 2.0f, std::max(1.0f, b.halfH * 2.0f - 2.0f)};
    if (isSolidRectBlocked(rx, mask)) {
        b.vel.x *= -b.wallRestitution;
        b.rotVel *= b.rotWallFlip;
    } else {
        b.pos.x = nx;
    }

    // Vertical step with floor bounce & friction
    float ny = b.pos.y + b.vel.y * dt;
    int txM = toTile(b.pos.x);
    int tyV = toTile(ny + (b.vel.y >= 0.0f ? b.halfH : -b.halfH));
    uint32_t tileMask = mask & ~(CollisionLayer::MovingSolid | CollisionLayer::OneWay);
    bool hitSolid = isTileMaskMatch(txM, tyV, tileMask);
    if (!hitSolid && (mask & CollisionLayer::MovingSolid) != 0u) {
        Rect ry{b.pos.x - b.halfW, ny - b.halfH, b.halfW * 2.0f, b.halfH * 2.0f};
        for (const auto& s : solids_) {
            if (!s.active || !s.solidEnabled) continue;
            if (s.isOneWay() && b.vel.y <= 0.0f) continue;
            if (ry.intersects(s.rect)) {
                hitSolid = true;
                if (b.vel.y > 0.0f) b.pos.y = s.rect.top() - b.halfH - 0.5f;
                break;
            }
        }
    } else if (hitSolid && b.vel.y > 0.0f) {
        if (isSlopeTile(txM, tyV)) {
            b.pos.y = slopeSurfaceY(txM, tyV, b.pos.x) - b.halfH - 0.5f;
        } else {
            b.pos.y = static_cast<float>(tyV) * tileSize_ - b.halfH - 0.5f;
        }
    }

    if (hitSolid) {
        if (b.vel.y > 0.0f) {
            b.vel.y = (std::fabs(b.vel.y) > b.bounceThreshold) ? (-b.vel.y * b.floorRestitution) : 0.0f;
            b.vel.x *= b.floorFriction;
            b.rotVel *= b.rotFloorDamp;
        } else {
            b.vel.y = 0.0f;
        }
    } else {
        b.pos.y = ny;
    }

    b.rot += b.rotVel * dt;
}

bool PhysicsWorld::canOccupy(const Rect& rect, uint32_t mask, bool checkRoomBounds, float roomMargin) const {
    if (checkRoomBounds) {
        if (rect.left() < roomMargin || rect.right() > worldWidth() - roomMargin ||
            rect.top() < roomMargin || rect.bottom() > worldHeight() - roomMargin) {
            return false;
        }
    }
    return !isSolidRectBlocked(rect, mask);
}

bool PhysicsWorld::probeWall(const Rect& actorBounds, int dir, float probeDist, uint32_t mask) const {
    if (dir == 0) return false;
    Rect p = (dir > 0)
        ? Rect{actorBounds.right(), actorBounds.top() + 2.0f, probeDist, std::max(1.0f, actorBounds.h - 4.0f)}
        : Rect{actorBounds.left() - probeDist, actorBounds.top() + 2.0f, probeDist, std::max(1.0f, actorBounds.h - 4.0f)};
    return isSolidRectBlocked(p, mask);
}

bool PhysicsWorld::probeGroundAhead(const Rect& actorBounds, int dir, float lookAheadPx, float dropDepthPx,
                                    uint32_t mask, bool countOneWay) const {
    float probeX = (dir >= 0) ? (actorBounds.right() + lookAheadPx) : (actorBounds.left() - lookAheadPx);
    float probeY = actorBounds.bottom() + dropDepthPx;
    int tx = toTile(probeX);
    int ty = toTile(probeY);
    uint32_t m = mask | (countOneWay ? CollisionLayer::OneWay : 0u);
    if (isTileMaskMatch(tx, ty, m)) return true;
    if ((mask & CollisionLayer::MovingSolid) != 0u) {
        Rect foot{probeX - 2.0f, actorBounds.bottom(), 4.0f, dropDepthPx + 2.0f};
        for (const auto& s : solids_) {
            if (!s.active || !s.solidEnabled) continue;
            if (s.isOneWay() && !countOneWay) continue;
            if (foot.intersects(s.rect)) return true;
        }
    }
    return false;
}

bool PhysicsWorld::overlapsTileMask(const Rect& rect, uint32_t mask, int* outTx, int* outTy) const {
    int tx0 = std::max(0, toTile(rect.left()));
    int tx1 = std::min(cols_ - 1, toTile(rect.right()));
    int ty0 = std::max(0, toTile(rect.top()));
    int ty1 = std::min(rows_ - 1, toTile(rect.bottom()));
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            if (isTileMaskMatch(tx, ty, mask)) {
                if (outTx) *outTx = tx;
                if (outTy) *outTy = ty;
                return true;
            }
        }
    }
    return false;
}

RaycastHit PhysicsWorld::raycast(Vec2 origin, Vec2 dirNorm, float maxDist, uint32_t mask) const {
    RaycastHit best;
    best.distance = maxDist;
    best.fraction = 1.0f;
    best.point = origin + dirNorm * maxDist;

    if (maxDist <= 1e-4f || dirNorm.lenSq() < 1e-6f) return best;

    // 1. Exact 2D Amanatides-Woo DDA grid traversal across TileGrid
    uint32_t gridMask = mask & ~CollisionLayer::MovingSolid;
    if (gridMask != 0u && cols_ > 0 && rows_ > 0) {
        int tx = toTile(origin.x);
        int ty = toTile(origin.y);
        int stepX = (dirNorm.x >= 0.0f) ? 1 : -1;
        int stepY = (dirNorm.y >= 0.0f) ? 1 : -1;

        float tDeltaX = (std::fabs(dirNorm.x) > 1e-6f) ? std::fabs(tileSize_ / dirNorm.x) : 1e9f;
        float tDeltaY = (std::fabs(dirNorm.y) > 1e-6f) ? std::fabs(tileSize_ / dirNorm.y) : 1e9f;

        float nextBoundaryX = static_cast<float>(tx + (stepX > 0 ? 1 : 0)) * tileSize_;
        float nextBoundaryY = static_cast<float>(ty + (stepY > 0 ? 1 : 0)) * tileSize_;
        float tMaxX = (std::fabs(dirNorm.x) > 1e-6f) ? ((nextBoundaryX - origin.x) / dirNorm.x) : 1e9f;
        float tMaxY = (std::fabs(dirNorm.y) > 1e-6f) ? ((nextBoundaryY - origin.y) / dirNorm.y) : 1e9f;
        if (tMaxX < 0.0f) tMaxX = 0.0f;
        if (tMaxY < 0.0f) tMaxY = 0.0f;

        float dist = 0.0f;
        Vec2 lastNormal{-dirNorm.x, -dirNorm.y};
        constexpr int kMaxSteps = 256;
        for (int step = 0; step < kMaxSteps && dist <= maxDist; ++step) {
            if (tx >= 0 && tx < cols_ && ty >= 0 && ty < rows_) {
                uint32_t lay = tileLayer(tx, ty);
                if ((lay & gridMask) != 0u) {
                    best.hit = true;
                    best.distance = dist;
                    best.fraction = clampf(dist / maxDist, 0.0f, 1.0f);
                    best.point = origin + dirNorm * dist;
                    best.normal = lastNormal;
                    best.layer = lay;
                    best.tileX = tx;
                    best.tileY = ty;
                    best.solidId = -1;
                    break;
                }
            }
            if (tMaxX < tMaxY) {
                dist = tMaxX;
                tMaxX += tDeltaX;
                tx += stepX;
                lastNormal = {static_cast<float>(-stepX), 0.0f};
            } else {
                dist = tMaxY;
                tMaxY += tDeltaY;
                ty += stepY;
                lastNormal = {0.0f, static_cast<float>(-stepY)};
            }
        }
    }

    // 2. Ray vs. active MovingSolids (closer hit wins!)
    if ((mask & CollisionLayer::MovingSolid) != 0u) {
        for (const auto& s : solids_) {
            if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
            float tHit = 0.0f;
            Vec2 nHit{0.0f, 0.0f};
            if (rayIntersectsAABB(origin, dirNorm, best.distance, s.rect, tHit, nHit)) {
                best.hit = true;
                best.distance = tHit;
                best.fraction = clampf(tHit / maxDist, 0.0f, 1.0f);
                best.point = origin + dirNorm * tHit;
                best.normal = nHit;
                best.layer = CollisionLayer::MovingSolid;
                best.tileX = -1;
                best.tileY = -1;
                best.solidId = s.id;
            }
        }
        for (const auto& b : externalBlockers_) {
            float tHit = 0.0f;
            Vec2 nHit{0.0f, 0.0f};
            if (rayIntersectsAABB(origin, dirNorm, best.distance, b, tHit, nHit)) {
                best.hit = true;
                best.distance = tHit;
                best.fraction = clampf(tHit / maxDist, 0.0f, 1.0f);
                best.point = origin + dirNorm * tHit;
                best.normal = nHit;
                best.layer = CollisionLayer::MovingSolid;
                best.tileX = -1;
                best.tileY = -1;
                best.solidId = -1;
            }
        }
    }

    return best;
}

SweepHit PhysicsWorld::sweepBox(const Rect& box, Vec2 delta, uint32_t mask) const {
    SweepHit out;
    out.endPos = {box.cx() + delta.x, box.cy() + delta.y};
    float len = delta.len();
    if (len < 1e-4f) {
        if (isSolidRectBlocked(box, mask)) {
            out.hit = true;
            out.fraction = 0.0f;
            out.endPos = {box.cx(), box.cy()};
        }
        return out;
    }

    // Sub-stepped continuous box sweep against static grid + MovingSolids
    float stepSize = std::max(3.0f, std::min(box.w, box.h) * 0.45f);
    int steps = std::clamp(static_cast<int>(std::ceil(len / stepSize)), 1, 24);
    Vec2 cur{box.cx(), box.cy()};
    Vec2 stepVec = delta / static_cast<float>(steps);

    for (int i = 1; i <= steps; ++i) {
        Vec2 next = cur + stepVec;
        Rect testR{next.x - box.w * 0.5f, next.y - box.h * 0.5f, box.w, box.h};
        int hitTx = -1, hitTy = -1;
        uint32_t tileMask = mask & ~(CollisionLayer::MovingSolid | CollisionLayer::OneWay | CollisionLayer::Slope);
        if (overlapsTileMask(testR, tileMask, &hitTx, &hitTy)) {
            out.hit = true;
            out.fraction = static_cast<float>(i - 1) / static_cast<float>(steps);
            out.endPos = cur;
            out.layer = tileLayer(hitTx, hitTy);
            out.tileX = hitTx;
            out.tileY = hitTy;
            out.normal = (delta * -1.0f).normalized();
            return out;
        }
        if ((mask & CollisionLayer::MovingSolid) != 0u) {
            for (const auto& s : solids_) {
                if (!s.active || !s.solidEnabled || s.isOneWay()) continue;
                if (testR.intersects(s.rect)) {
                    out.hit = true;
                    out.fraction = static_cast<float>(i - 1) / static_cast<float>(steps);
                    out.endPos = cur;
                    out.layer = CollisionLayer::MovingSolid;
                    out.solidId = s.id;
                    out.normal = (delta * -1.0f).normalized();
                    return out;
                }
            }
            for (const auto& b : externalBlockers_) {
                if (testR.intersects(b)) {
                    out.hit = true;
                    out.fraction = static_cast<float>(i - 1) / static_cast<float>(steps);
                    out.endPos = cur;
                    out.layer = CollisionLayer::MovingSolid;
                    out.solidId = -1;
                    out.normal = (delta * -1.0f).normalized();
                    return out;
                }
            }
        }
        cur = next;
    }

    out.endPos = cur;
    return out;
}

} // namespace gd
