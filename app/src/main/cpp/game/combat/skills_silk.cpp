#include "../../game.h"
#include <algorithm>
#include <cmath>

namespace gd {

// =========================================================================
// SILK CREST (织丝灵印) — 6 EXCLUSIVE SKILLS + LOCKED RP6 CLAWLINE HARPOON
// =========================================================================

void Game::castSilkSnare() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::SilkSnare));
    hero_.anim.triggerCast(0.24f);
    sk.snareTrap.active = true;
    sk.snareTrap.pos = hero_.pos + Vec2{hero_.facing * 54.0f, 0.0f};
    sk.snareTrap.timer = 6.5f;
    sk.snareTrap.radius = 46.0f * pd_.skillRangeScale();
    audio_.playSfx(SfxId::SilkSnareCast, 0.0f, 0.92f);
    triggerHapticPattern(HapticPattern::SilkSnareCast);
    vfx_.spawnRing(sk.snareTrap.pos, sk.snareTrap.radius, 0.28f, {0.72f, 1.0f, 0.98f, 0.92f});
}

void Game::castPhantomFlurry() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::PhantomFlurry));
    hero_.anim.triggerSkillPose(YimuClipId::SlashSide1, 0.08f);
    sk.flurryTimer = 0.38f;
    sk.flurryTick = 0.0f;
    sk.flurryHitsLeft = 5;
    sk.flurryFacing = hero_.facing;
    sk.flurryOrigin = hero_.pos;
    sk.flurryVisuals.clear();
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.34f);
    hero_.vel = {0.0f, 0.0f};
    audio_.playSfx(SfxId::PhantomFlurryCast);
    triggerHaptics(24, 135);
}

void Game::castThreadStorm() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::ThreadStorm));
    hero_.anim.triggerCast(0.24f);
    combat_.skills.threadStormTimer = 0.48f;
    combat_.skills.threadStormTick = 0.0f;
    if (!hero_.onGround) hero_.vel.y = std::min(hero_.vel.y, -30.0f);
    audio_.playSfx(SfxId::ThreadStormCast, 0.0f, 0.9f);
    triggerHapticPattern(HapticPattern::ThreadStormCast);
    vfx_.addShake(0.20f, 6.0f);
    vfx_.spawnRing(hero_.pos, 120.0f * pd_.skillRangeScale(), 0.32f, {0.62f, 1.0f, 0.76f, 0.58f});
}

void Game::castCrossStitch() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::CrossStitch));
    hero_.anim.triggerSkillPose(YimuClipId::Dash, 0.22f);
    Vec2 start = hero_.pos;
    float dist = 160.0f;
    for (int i = 0; i < 10; ++i) {
        Vec2 cand{hero_.pos.x + hero_.facing * (dist / 10.0f), hero_.pos.y};
        if (canOccupyPlayerPos(cand)) hero_.pos = cand;
        else break;
    }
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.26f);
    hero_.vel = {hero_.facing * 180.0f, -40.0f};
    audio_.playSfx(SfxId::CrossStitchCast);
    triggerHapticPattern(HapticPattern::CrossStitchCast);
    for (int k = -1; k <= 1; ++k) {
        SilkCut sc;
        sc.a = start + Vec2{0.f, k * 14.f};
        sc.b = hero_.pos + Vec2{hero_.facing * 20.f, -k * 14.f};
        sc.delay = 0.12f + static_cast<float>(k + 1) * 0.08f;
        sk.silkCuts.push_back(sc);
    }
    Rect pathBox{std::min(start.x, hero_.pos.x) - 20.f, hero_.pos.y - 34.f, std::fabs(hero_.pos.x - start.x) + 40.f, 68.f};
    checkLeverHits(pathBox);
    for (auto& e : combat_.enemies) {
        if (e.alive && pathBox.intersects(e.bounds())) applyHitTagsToEnemy(e, HitTag::Skill | HitTag::BreakShield);
    }
    if (pd_.hasLumenSlam) {
        breakTilesInRect({std::min(start.x, hero_.pos.x) - 20.f, hero_.pos.y - 30.f, std::fabs(hero_.pos.x - start.x) + 60.f, 60.f}, false, true);
    }
    sk.crossFxOrigin = start;
    sk.crossFxEnd = hero_.pos;
    sk.crossFxTimer = 0.34f;
}

void Game::castSilkStep() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::SilkStep));
    hero_.anim.triggerSkillPose(YimuClipId::DoubleJump, 0.22f);
    hero_.vel = {-hero_.facing * 260.0f, -420.0f};
    hero_.onGround = false;
    hero_.canAirDash = true;
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.24f);
    audio_.playSfx(SfxId::SilkStepCast);
    triggerHapticPattern(HapticPattern::SilkStepCast);
    vfx_.spawnRing(hero_.pos, 58.0f, 0.25f, {0.75f, 1.0f, 0.98f, 0.95f});
    for (int i = -1; i <= 1; ++i) {
        Projectile p;
        float a = (hero_.facing > 0 ? 0.0f : kPi) + i * 0.24f;
        p.pos = hero_.pos + Vec2{hero_.facing * 14.f, 0.f};
        p.vel = {std::cos(a) * 520.0f, std::sin(a) * 520.0f};
        p.radius = 6.5f * pd_.skillRangeScale(); p.life = 1.1f; p.parryable = false; p.fromPlayer = true;
        p.homing = true; p.damage = getSkillBaseHitDamage(SkillId::SilkStep) + pd_.soulSkillBonus(SkillId::SilkStep);
        p.color = {0.82f, 1.0f, 1.0f, 1.0f};
        p.isSilkNeedle = true;
        combat_.projectiles.push_back(p);
    }
    sk.stepTrailPts.clear();
    sk.stepTrailPts.push_back({hero_.pos, 0.0f});
    sk.stepTrailTimer = 0.58f;
}

void Game::tryFireHarpoon() {
    auto& hp = hero_.harpoon;
    if (hp.stage != HarpoonState::None) return;
    // Silksong Two-Stage Clawline Needle (LOCKED RP6 FEEL): 0 soul cost, needle lance -> nimble zip!
    float mx = input_.moveX();
    int hDir = (std::fabs(mx) > 0.25f) ? ((mx > 0.0f) ? 1 : -1) : hero_.facing;
    hero_.facing = hDir;
    hp.dir = {static_cast<float>(hDir), 0.0f};
    Vec2 startTip = hero_.pos + Vec2{hDir * 28.0f, -1.0f};
    int stx = static_cast<int>(std::floor(startTip.x / kTileSize));
    int sty = static_cast<int>(std::floor(startTip.y / kTileSize));
    if (room_.isSolid(stx, sty)) startTip = hero_.pos + Vec2{hDir * 10.0f, -1.0f};
    hp.tip = startTip;
    hp.dist = 0.0f;
    hp.zipTimer = 0.0f;
    hp.hitEnemy = false;
    hp.hitWall = false;
    hp.fadeTimer = 0.0f;
    hero_.transitionTo(HeroStateId::HarpoonExtend);
    hero_.vel = {static_cast<float>(hDir) * 55.0f, 0.0f};
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.26f);
    audio_.playSfx(SfxId::ClawlineCast);
    triggerHapticPattern(HapticPattern::ClawlineFire);
}

void Game::updateHarpoon(float dt) {
    auto& hp = hero_.harpoon;
    auto spawnNeedleContactSpark = [&](Vec2 pos, bool targetHit) {
        if (targetHit) {
            vfx_.spawnRing(pos, 30.0f, 0.15f, {1.0f, 0.80f, 0.34f, 0.88f});
            for (int k = 0; k < 6; ++k) {
                float a = (hp.dir.x > 0 ? kPi : 0.0f) + rng_.range(-1.15f, 1.15f);
                float spd = rng_.range(125.f, 240.f);
                Color c = (k % 2 == 0) ? Color{1.0f, 0.84f, 0.34f, 0.94f} : Color{1.0f, 0.44f, 0.30f, 0.92f};
                vfx_.spawnParticle(pos, {std::cos(a) * spd, std::sin(a) * spd}, rng_.range(1.7f, 2.6f), 0.17f, c, 40.f);
            }
            vfx_.spawnVfxBurst(YimuVfxId::HitSpark0, pos, 40.0f, 0.14f, rng_.range(-0.25f, 0.25f),
                               {1.0f, 0.92f, 0.78f, 0.90f}, hp.dir.x < 0.0f, false, 0);
        } else {
            for (int k = 0; k < 5; ++k) {
                float a = (hp.dir.x > 0 ? kPi : 0.0f) + rng_.range(-0.95f, 0.95f);
                float spd = rng_.range(90.f, 190.f);
                Color c = (k < 2) ? Color{1.0f, 0.84f, 0.36f, 0.94f} : Color{1.0f, 0.97f, 0.90f, 0.92f};
                vfx_.spawnParticle(pos, {std::cos(a) * spd, std::sin(a) * spd}, rng_.range(1.5f, 2.3f), 0.15f, c, 110.f);
            }
        }
    };

    if (hp.stage == HarpoonState::Extending) {
        hero_.vel = {hp.dir.x * 55.0f, 0.0f};
        moveAndCollidePlayer(dt);
        float maxStep = std::min(2800.0f * dt, std::max(0.0f, kHarpoonMaxDist - hp.dist));
        if (maxStep <= 0.01f) {
            hero_.transitionTo(HeroStateId::HarpoonZip);
            return;
        }

        Vec2 segStart = hp.tip;
        RaycastHit terrainHit = physics_.raycast(
            segStart, hp.dir, maxStep, CollisionLayer::kHarpoonSolid | CollisionLayer::PogoAnchor);
        float travelLimit = terrainHit.hit ? terrainHit.distance : maxStep;
        Vec2 segEnd = segStart + hp.dir * travelLimit;

        if (segEnd.x < 12.0f || segEnd.x > room_.widthPx() - 12.0f) {
            float clampedX = clampf(segEnd.x, 12.0f, room_.widthPx() - 12.0f);
            float boundDist = std::fabs(clampedX - segStart.x);
            if (boundDist < travelLimit) {
                travelLimit = boundDist;
                segEnd = {clampedX, segStart.y};
                terrainHit.hit = true;
                terrainHit.layer = CollisionLayer::Solid;
                terrainHit.point = segEnd;
            }
        }

        checkLeverHits({std::min(segStart.x, segEnd.x) - 10.f, segStart.y - 16.f, std::fabs(segEnd.x - segStart.x) + 20.f, 32.f});

        int hitEnemyIdx = -1;
        bool hitBoss = false;
        float bestActorDist = travelLimit + 1.0f;
        for (int i = 0; i < static_cast<int>(combat_.enemies.size()); ++i) {
            if (!combat_.enemies[i].alive) continue;
            if (segmentIntersectsRect(segStart, segEnd, 16.0f, combat_.enemies[i].bounds())) {
                float d = std::max(0.0f, (combat_.enemies[i].pos.x - segStart.x) * hp.dir.x);
                if (d < bestActorDist) { bestActorDist = d; hitEnemyIdx = i; hitBoss = false; }
            }
        }
        if (isCurrentBossActive() && segmentIntersectsRect(segStart, segEnd, 16.0f, currentBossBounds())) {
            float d = std::max(0.0f, (currentBossPos().x - segStart.x) * hp.dir.x);
            if (d < bestActorDist) { bestActorDist = d; hitEnemyIdx = -1; hitBoss = true; }
        }

        if (hitEnemyIdx >= 0) {
            auto& e = combat_.enemies[hitEnemyIdx];
            hp.tip = segStart + hp.dir * clampf(bestActorDist, 0.0f, travelLimit);
            hp.dist += clampf(bestActorDist, 0.0f, travelLimit);
            e.stunTimer = 0.28f;
            damageEnemy(e, 2, true, 0, "", HitTag::Skill | HitTag::BreakShield);
            hero_.soul = std::min(pd_.maxSoul(), hero_.soul + (pd_.hasJade(JadeId::FlowingSilk) ? 26.f : 18.f));
            if (pd_.hasJade(JadeId::SkyDancer)) hero_.skySpeedTimer = 2.5f;
            hero_.transitionTo(HeroStateId::HarpoonZip);
            hp.hitEnemy = true;
            hero_.invulnTimer = std::max(hero_.invulnTimer, 0.36f);
            spawnNeedleContactSpark(e.pos, true);
            audio_.playSfx(SfxId::ClawlineHook, 0.0f, 0.95f); triggerHapticPattern(HapticPattern::ClawlineHook);
            return;
        }
        if (hitBoss) {
            hp.tip = segStart + hp.dir * clampf(bestActorDist, 0.0f, travelLimit);
            hp.dist += clampf(bestActorDist, 0.0f, travelLimit);
            damageCurrentBoss(2, false, hp.tip);
            hero_.soul = std::min(pd_.maxSoul(), hero_.soul + (pd_.hasJade(JadeId::FlowingSilk) ? 26.f : 18.f));
            if (pd_.hasJade(JadeId::SkyDancer)) hero_.skySpeedTimer = 2.5f;
            hero_.transitionTo(HeroStateId::HarpoonZip);
            hp.hitEnemy = true;
            hero_.invulnTimer = std::max(hero_.invulnTimer, 0.38f);
            spawnNeedleContactSpark(hp.tip, true);
            audio_.playSfx(SfxId::ClawlineHook, 0.0f, 1.0f); triggerHapticPattern(HapticPattern::ClawlineHook);
            return;
        }

        hp.tip = segEnd;
        hp.dist += travelLimit;
        if (terrainHit.hit) {
            hero_.transitionTo(HeroStateId::HarpoonZip);
            if ((terrainHit.layer & CollisionLayer::PogoAnchor) != 0u) {
                hp.hitEnemy = true;
                spawnNeedleContactSpark(hp.tip, true);
                audio_.playSfx(SfxId::PogoClang, 0.0f, 0.85f); triggerHaptics(14, 105);
            } else {
                hp.hitWall = true;
                spawnNeedleContactSpark(hp.tip, false);
                audio_.playSfx(SfxId::PogoClang, 0.0f, 0.68f);
            }
            return;
        }
        if (hp.dist >= kHarpoonMaxDist - 0.5f) {
            hero_.transitionTo(HeroStateId::HarpoonZip);
            return;
        }
    } else if (hp.stage == HarpoonState::Zipping) {
        if (hp.zipTimer <= 0.0f) {
            audio_.playSfx(SfxId::ClawlineZip, 0.0f, (hp.hitEnemy || hp.hitWall) ? 0.50f : 0.75f);
            triggerHapticPattern(HapticPattern::ClawlineZip);
        }
        hp.zipTimer += dt;
        Vec2 toTip = hp.tip - hero_.pos;
        float dist = toTip.len();
        auto finishZip = [&]() {
            hero_.transitionTo(HeroStateId::Locomotion);
            hp.fadeTimer = 0.095f;
            hp.fadeFrom = hero_.pos - hp.dir * 34.0f;
            hp.fadeTo = hp.tip;
            if (hp.hitEnemy) {
                hero_.canAirDash = true;
                hero_.canDoubleJump = true;
                hero_.vel = Vec2{hp.dir.x * 155.0f, -445.0f};
                hero_.anim.triggerDoubleJump(0.24f);
                vfx_.spawnBurst(rng_, hero_.pos, 6, 70.f, 165.f, {1.0f, 0.82f, 0.38f, 0.88f}, 60.f);
            } else if (hp.hitWall) {
                hero_.canAirDash = true;
                hero_.vel = {0.0f, 8.0f};
            } else {
                hero_.vel = Vec2{hp.dir.x * 175.0f, -45.0f};
            }
            hero_.scaleX = 0.86f; hero_.scaleY = 1.16f;
        };

        if (dist < 24.0f || hp.zipTimer >= 0.24f) {
            finishZip();
            return;
        }
        hero_.vel = (toTip / dist) * 1480.0f;
        if (static_cast<int>(hp.zipTimer * 120.0f) % 6 == 0) {
            vfx_.spawnAfterimage({hero_.pos, 0.32f, hero_.facing, {1.0f, 0.90f, 0.70f, 0.40f}, hero_.anim.currentFrameIndex(), hero_.anim.alignFeetToGround()});
        }
        Vec2 prev = hero_.pos;
        moveAndCollidePlayer(dt);
        if ((hero_.pos - prev).lenSq() < 1.5f) {
            if (!hp.hitEnemy) hp.hitWall = true;
            finishZip();
        }
    }
}

} // namespace gd
