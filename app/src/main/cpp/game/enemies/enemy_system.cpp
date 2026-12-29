#include "../../game.h"
#include "../data/content_registry.h"
#include "../render/aegis_vfx_shapes.h"
#include <algorithm>
#include <cmath>

namespace gd {

// =========================================================================
// MODULAR ENEMY SYSTEM (Spawning, Physics, AI Behaviors & Rendering)
// Powered by EnemySpec registry in game/data/content_registry.cpp.
// =========================================================================

void Game::moveEnemyBody(Enemy& e, float dt, bool applyGravity, float gravity) {
    if (e.indestructible) return;
    if (applyGravity) e.vel.y = std::min(680.0f, e.vel.y + gravity * dt);

    KinematicBody eb;
    eb.pos = e.pos;
    eb.vel = e.vel;
    eb.halfW = e.w * 0.5f;
    eb.halfH = e.h * 0.5f;
    eb.solidMask = CollisionLayer::kEnemySolid;
    eb.collideOneWay = applyGravity;
    eb.enableSlopes = applyGravity;
    eb.wallProbeDist = 2.0f;
    eb.ridingSolidId = e.ridingSolidId;
    ContactState cs;
    physics_.moveAndCollide(eb, dt, cs);
    e.pos.x = clampf(eb.pos.x, kTileSize * 1.0f + eb.halfW, room_.widthPx() - kTileSize * 1.0f - eb.halfW);
    e.pos.y = clampf(eb.pos.y, kTileSize * 1.0f + eb.halfH, room_.heightPx() - kTileSize * 1.0f - eb.halfH);
    e.vel = eb.vel;
    e.ridingSolidId = cs.onGround ? cs.ridingSolidId : -1;
}

void Game::spawnArenaEnemy(EnemyType type, Vec2 pos) {
    Enemy e = createEnemyFromSpec(type, combat_.nextDynamicEnemyId++, pos, false);
    e.facing = (hero_.pos.x >= pos.x) ? 1 : -1;
    float arenaTimer = getEnemySpec(type).arenaSpawnAttackTimer;
    if (arenaTimer > 0.0f) e.attackTimer = arenaTimer;
    combat_.enemies.push_back(e);
    vfx_.spawnRing(pos, 56.0f, 0.30f, {1.0f, 0.38f, 0.56f, 0.95f});
    vfx_.spawnBurst(rng_, pos, 14, 60.f, 200.f, {1.0f, 0.52f, 0.64f, 0.92f}, 80.f);
}

void Game::updateEnemies(float dt) {
    Rect pr = hero_.bounds();
    for (auto& e : combat_.enemies) {
        if (!e.alive) continue;
        if (e.hurtFlash > 0.0f) e.hurtFlash = std::max(0.0f, e.hurtFlash - dt);

        bool wasRooted = (e.rootTimer > 0.0f);
        bool wasStunned = (e.stunTimer > 0.0f);
        if (wasRooted)  e.rootTimer = std::max(0.0f, e.rootTimer - dt);
        if (wasStunned) e.stunTimer = std::max(0.0f, e.stunTimer - dt);

        const EnemySpec& spec = getEnemySpec(e.type);
        const bool groundType = spec.groundType;

        if (wasRooted && !e.indestructible) {
            e.vel.x *= 0.82f;
            if (groundType) moveEnemyBody(e, dt, true, 1350.0f);
            continue;
        }
        if (wasStunned) {
            if (!e.indestructible) {
                moveEnemyBody(e, dt, groundType, 1350.0f);
                e.vel.x *= 0.90f;
            }
            continue;
        }

        e.stateTimer += dt;
        Vec2 toPlayer = hero_.pos - e.pos;
        float dist = toPlayer.len();

        // Archetype-driven AI: switches on EnemySpec::behavior, never EnemyType.
        switch (spec.behavior) {
            case EnemyBehavior::Dummy:
                if (combat_.dummy.idleTimer <= 0.0f && e.internalDmg > 0) e.internalDmg = 0;
                break;
            case EnemyBehavior::Turret: {
                // Shared by SporeTurret & PracticeTurret (and future turret enemies) with per-spec tuning.
                e.attackTimer -= dt;
                if (dist < spec.aggroRange && e.attackTimer <= 0.0f) {
                    e.attackTimer = spec.cooldownTime;
                    Vec2 dir = toPlayer.normalized();
                    Projectile proj;
                    proj.pos = e.pos + dir * spec.muzzleOffset;
                    proj.vel = dir * spec.projectileSpeed;
                    proj.radius = spec.projectileRadius; proj.parryable = true; proj.fromPlayer = false; proj.ownerId = e.id;
                    proj.color = spec.projectileColor;
                    combat_.projectiles.push_back(proj);
                    vfx_.spawnBurst(rng_, proj.pos, spec.shotBurstCount, 40.f, 110.f, proj.color, 0.0f);
                }
                break;
            }
            case EnemyBehavior::Patrol: {
                Rect eb = e.bounds();
                bool wallAhead = physics_.probeWall(eb, e.facing, 4.0f, CollisionLayer::kEnemySolid);
                bool groundAhead = physics_.probeGroundAhead(eb, e.facing, 4.0f, 10.0f, CollisionLayer::kEnemySolid, true);
                if (wallAhead || !groundAhead) e.facing = -e.facing;
                e.vel.x = static_cast<float>(e.facing) * spec.patrolSpeed;
                moveEnemyBody(e, dt, true, spec.moveGravity);
                break;
            }
            case EnemyBehavior::FlyDive: {
                if (e.aiState == 0) {
                    Vec2 target{e.homePos.x + std::sin(e.stateTimer * 2.0f) * 56.0f,
                                e.homePos.y + std::cos(e.stateTimer * 3.2f) * 24.0f};
                    e.vel = (target - e.pos) * 3.0f;
                    moveEnemyBody(e, dt, false);
                    e.facing = (toPlayer.x >= 0.0f) ? 1 : -1;
                    if (dist < spec.aggroRange && e.attackTimer <= 0.0f) { e.aiState = 1; e.attackTimer = spec.windupTime; }
                } else if (e.aiState == 1) {
                    e.attackTimer -= dt;
                    if (e.attackTimer <= 0.0f) { e.aiState = 2; e.vel = toPlayer.normalized() * spec.lungeSpeed; e.attackTimer = spec.lungeDuration; }
                } else {
                    Vec2 prevPos = e.pos;
                    moveEnemyBody(e, dt, false);
                    e.attackTimer -= dt;
                    bool hitTerrain = ((e.pos - prevPos).lenSq() < 0.25f);
                    if (e.attackTimer <= 0.0f || hitTerrain) { e.aiState = 0; e.attackTimer = spec.cooldownTime; }
                }
                if (e.aiState == 0 && e.attackTimer > 0.0f) e.attackTimer -= dt;
                break;
            }
            case EnemyBehavior::Lunge: {
                if (e.aiState == 0) {
                    e.vel.x = 0.0f;
                    moveEnemyBody(e, dt, true, spec.moveGravity);
                    if (dist < spec.aggroRange) { e.aiState = 1; e.attackTimer = spec.windupTime; e.facing = (toPlayer.x >= 0.0f) ? 1 : -1; }
                } else if (e.aiState == 1) {
                    e.vel.x = 0.0f;
                    moveEnemyBody(e, dt, true, spec.moveGravity);
                    e.attackTimer -= dt;
                    if (e.attackTimer <= 0.0f) { e.aiState = 2; e.vel = {e.facing * spec.lungeSpeed, 0.0f}; e.attackTimer = spec.lungeDuration; }
                } else {
                    Rect eb = e.bounds();
                    bool canDash = !physics_.probeWall(eb, e.facing, 4.0f, CollisionLayer::kEnemySolid) &&
                                   physics_.probeGroundAhead(eb, e.facing, 4.0f, 10.0f, CollisionLayer::kEnemySolid, true);
                    e.vel.x = canDash ? (e.facing * spec.lungeSpeed) : 0.0f;
                    moveEnemyBody(e, dt, true, spec.moveGravity);
                    e.attackTimer -= dt;
                    if (e.attackTimer <= 0.0f) e.aiState = 0;
                }
                break;
            }
            case EnemyBehavior::Sentinel: {
                e.facing = (toPlayer.x >= 0.0f) ? 1 : -1;
                Rect eb = e.bounds();
                bool canAdvance = (dist < spec.aggroRange && dist > spec.preferredMinRange) &&
                                  !physics_.probeWall(eb, e.facing, 5.0f, CollisionLayer::kEnemySolid) &&
                                  physics_.probeGroundAhead(eb, e.facing, 5.0f, 10.0f, CollisionLayer::kEnemySolid, true);
                e.vel.x = canAdvance ? (e.facing * spec.patrolSpeed) : 0.0f;
                e.attackTimer -= dt;
                if (dist < spec.attackRange && e.attackTimer <= 0.0f) {
                    e.attackTimer = spec.cooldownTime;
                    Vec2 lungePos{e.pos.x + e.facing * spec.lungeStepPx, e.pos.y};
                    Rect lungeBox{lungePos.x - e.w * 0.5f, lungePos.y - e.h * 0.5f, e.w, e.h};
                    if (physics_.canOccupy(lungeBox, CollisionLayer::kEnemySolid, true, 4.0f) &&
                        physics_.probeGroundAhead(lungeBox, e.facing, 0.0f, 12.0f, CollisionLayer::kEnemySolid, true)) {
                        e.pos.x = lungePos.x;
                    }
                    vfx_.spawnRing(e.pos + Vec2{e.facing * 18.f, 0.f}, 54.0f, 0.25f, {1.0f, 0.45f, 0.55f, 0.9f});
                }
                moveEnemyBody(e, dt, true, spec.moveGravity);
                break;
            }
        }

        if (!hero_.bash.aiming && !e.indestructible && pr.intersects(e.bounds())) {
            if (tryParryIncoming(e.pos, false, nullptr)) continue;
            if (hero_.dashTimer > 0.0f) {
                if (!hero_.dashDodged) {
                    hero_.dashDodged = true; hero_.soul = std::min(pd_.maxSoul(), hero_.soul + 18.0f);
                    audio_.playSfx(SfxId::PerfectDodge); vfx_.spawnRing(hero_.pos, 52.0f, 0.24f, {0.65f, 0.48f, 1.0f, 0.95f});
                    if (pd_.hasJade(JadeId::SharpShadow)) damageEnemy(e, 2, true, 0, "", HitTag::Skill | HitTag::BreakShield);
                }
            } else hurtPlayer(1, e.pos);
        }
    }
}

void Game::renderEnemies() {
    const float gTime = time_.globalTime();
    for (const auto& e : combat_.enemies) {
        if (!e.alive) continue;
        if (e.pos.x < camPos_.x - 80.f || e.pos.x > camPos_.x + kVirtualW + 80.f ||
            e.pos.y < camPos_.y - 80.f || e.pos.y > camPos_.y + kVirtualH + 80.f) continue;
        bool flash = (e.hurtFlash > 0.0f); Color white{1.f, 1.f, 1.f, 1.f};
        const EnemySpec& spec = getEnemySpec(e.type);
        switch (spec.visual) {
            case EnemyVisual::Crawler: {
                Color b0 = spec.customColors ? spec.bodyColor : Color{0.14f, 0.34f, 0.30f, 1.0f};
                Color g0 = spec.customColors ? spec.trimColor : Color{0.35f, 1.0f, 0.76f, 0.95f};
                Color body = flash ? white : b0, glow = flash ? white : g0;
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 26.0f, glow.withAlpha(0.38f));
                renderer_.drawCircle(e.pos.x, e.pos.y + 2.f, 12.0f, body, false);
                renderer_.drawTriangle({e.pos.x - 6.f, e.pos.y - 12.f}, {e.pos.x - 10.f, e.pos.y - 2.f}, {e.pos.x - 2.f, e.pos.y - 2.f}, glow, true);
                renderer_.drawTriangle({e.pos.x + 4.f, e.pos.y - 13.f}, {e.pos.x, e.pos.y - 2.f}, {e.pos.x + 8.f, e.pos.y - 2.f}, glow, true);
                renderer_.drawCircle(e.pos.x + e.facing * 7.f, e.pos.y + 1.f, 2.5f, {1.f, 0.9f, 0.4f, 1.f}, true);
                break;
            }
            case EnemyVisual::Moth: {
                float flap = std::sin(gTime * 20.0f) * 8.0f;
                Color wc = spec.customColors ? (e.aiState == 1 ? spec.trimColor : spec.bodyColor)
                                             : (e.aiState == 1 ? Color{1.0f, 0.35f, 0.55f, 1.0f} : Color{0.78f, 0.46f, 1.0f, 0.95f});
                Color wing = flash ? white : wc;
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 32.0f, wing.withAlpha(0.55f));
                renderer_.drawTriangle(e.pos, {e.pos.x - 18.f, e.pos.y - 10.f + flap}, {e.pos.x - 10.f, e.pos.y + 8.f}, wing, true);
                renderer_.drawTriangle(e.pos, {e.pos.x + 18.f, e.pos.y - 10.f + flap}, {e.pos.x + 10.f, e.pos.y + 8.f}, wing, true);
                renderer_.drawCircle(e.pos.x, e.pos.y, 7.0f, flash ? white : Color{0.96f, 0.92f, 1.0f, 1.0f}, true);
                break;
            }
            case EnemyVisual::SporePod: {
                float charge = clampf(1.0f - e.attackTimer / std::max(0.05f, spec.cooldownTime), 0.0f, 1.0f);
                Color pod = flash ? white : (spec.customColors ? spec.bodyColor : Color{0.48f, 0.22f, 0.65f, 1.0f});
                Color core = flash ? white : (spec.customColors ? spec.trimColor.withAlpha(0.7f + 0.3f * charge)
                                                                : Color{0.35f, 1.0f, 0.90f, 0.7f + 0.3f * charge});
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 28.0f + charge * 18.0f, core.withAlpha(0.55f));
                renderer_.drawCircle(e.pos.x, e.pos.y + 4.f, 13.0f, pod, false);
                renderer_.drawCircle(e.pos.x, e.pos.y - 2.f, 6.0f + charge * 3.5f, core, true);
                break;
            }
            case EnemyVisual::Stalker: {
                Color sc = spec.customColors ? (e.aiState == 0 ? spec.bodyColor : spec.trimColor)
                                             : (e.aiState == 0 ? Color{0.35f, 0.85f, 1.0f, 0.85f} : Color{1.0f, 0.36f, 0.56f, 1.0f});
                Color col = flash ? white : sc;
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 30.0f, col.withAlpha(0.5f));
                renderer_.drawTriangle({e.pos.x, e.pos.y - 16.f}, {e.pos.x - 12.f, e.pos.y + 12.f}, {e.pos.x + 12.f, e.pos.y + 12.f}, col, true);
                if (e.aiState > 0) renderer_.drawCircle(e.pos.x + e.facing * 5.f, e.pos.y, 3.0f, {1.f, 1.f, 0.7f, 1.f}, true);
                break;
            }
            case EnemyVisual::SentinelArmor: {
                Color armor = flash ? white : (spec.customColors ? spec.bodyColor : Color{0.18f, 0.14f, 0.28f, 1.0f});
                Color trim = flash ? white : (spec.customColors ? spec.trimColor : Color{1.0f, 0.38f, 0.52f, 0.95f});
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 44.0f, trim.withAlpha(0.45f));
                renderer_.drawRect(e.pos.x - 14.f, e.pos.y - 18.f, 28.f, 36.f, armor, false);
                renderer_.drawCircle(e.pos.x, e.pos.y - 14.f, 12.f, armor, false);
                renderer_.drawCircle(e.pos.x + e.facing * 5.f, e.pos.y - 14.f, 3.2f, trim, true);
                if (e.shielded) renderer_.drawRect(e.pos.x + e.facing * 17.0f - 3.f, e.pos.y - 18.f, 6.f, 36.f, {0.95f, 0.48f, 0.72f, 0.95f}, true);
                break;
            }
            case EnemyVisual::WoodDummy: {
                float sway = (e.hurtFlash > 0.0f) ? std::sin(gTime * 65.0f) * 4.5f : 0.0f;
                Color wood = flash ? white : (spec.customColors ? spec.bodyColor : Color{0.44f, 0.30f, 0.20f, 1.0f});
                Color trim = flash ? white : (spec.customColors ? spec.trimColor : Color{1.0f, 0.84f, 0.38f, 0.95f});
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 48.0f, trim.withAlpha(0.32f));
                renderer_.drawRect(e.pos.x - 16.f, e.pos.y + 18.f, 32.f, 8.f, {0.22f, 0.28f, 0.38f, 1.0f}, false);
                renderer_.drawRect(e.pos.x - 8.f + sway, e.pos.y - 20.f, 16.f, 40.f, wood, false);
                renderer_.drawRect(e.pos.x - 19.f + sway, e.pos.y - 8.f, 38.f, 7.f, wood, false);
                renderer_.drawCircle(e.pos.x + sway, e.pos.y - 22.f, 10.f, wood, false);
                renderer_.drawPolyOutline(e.pos.x + sway, e.pos.y - 2.f, 9.f, 9.f, 8, kPi / 8.0f, 1.8f, trim, true);
                break;
            }
            case EnemyVisual::PracticeRing: {
                float charge = clampf(1.0f - e.attackTimer / std::max(0.05f, spec.cooldownTime), 0.0f, 1.0f);
                Color frame = flash ? white : (spec.customColors ? spec.trimColor : Color{0.85f, 0.74f, 0.42f, 0.95f});
                Color core = flash ? white : (spec.customColors ? spec.projectileColor.withAlpha(0.7f + 0.3f * charge)
                                                                : Color{0.38f, 0.96f, 1.0f, 0.7f + 0.3f * charge});
                renderer_.drawSoftGlow(e.pos.x, e.pos.y, 38.f + charge * 22.f, core.withAlpha(0.55f));
                renderer_.drawPoly(e.pos.x, e.pos.y, 15.f, 15.f, 8, kPi / 8.0f, {0.08f, 0.14f, 0.22f, 0.95f}, false);
                renderer_.drawPolyOutline(e.pos.x, e.pos.y, 16.f, 16.f, 8, kPi / 8.0f, 2.2f, frame, true);
                renderer_.drawCircle(e.pos.x, e.pos.y, 5.5f + charge * 4.0f, core, true);
                break;
            }
        }
        if (e.rootTimer > 0.0f) {
            renderer_.drawArcLine({e.pos.x, e.pos.y + e.h * 0.5f - 2.0f}, 22.0f, 0.0f, kTwoPi, 24, 1.4f, {0.72f, 1.0f, 0.92f, 0.55f}, true);
        }
        if (combat_.skills.talisman.active && combat_.skills.talisman.targetEnemyId == e.id) {
            float hot = 1.0f - clampf(combat_.skills.talisman.timer / std::max(0.01f, combat_.skills.talisman.maxTimer), 0.0f, 1.0f);
            aegis_vfx::drawInternalCracks(renderer_, e.pos.x, e.pos.y, 0.25f + 0.75f * hot, true);
        }
        if (!e.indestructible && (e.hp < e.maxHp || e.internalDmg > 0)) {
            float bw = 28.0f, ratio = clampf(static_cast<float>(e.hp) / static_cast<float>(e.maxHp), 0.0f, 1.0f);
            renderer_.drawRect(e.pos.x - bw * 0.5f, e.pos.y - e.h * 0.5f - 10.f, bw, 3.5f, {0.06f, 0.08f, 0.12f, 0.85f}, false);
            renderer_.drawRect(e.pos.x - bw * 0.5f, e.pos.y - e.h * 0.5f - 10.f, bw * ratio, 3.5f,
                               e.internalDmg > 0 ? Color{1.0f, 0.78f, 0.30f, 0.95f} : Color{0.42f, 1.0f, 0.86f, 0.95f}, false);
        }
    }
}

} // namespace gd
