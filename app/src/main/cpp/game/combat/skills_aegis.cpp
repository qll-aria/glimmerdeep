#include "../../game.h"
#include <algorithm>

namespace gd {

// =========================================================================
// AEGIS CREST (玄罡灵印) — 6 EXCLUSIVE NINE-SOLS SKILLS
// =========================================================================

void Game::castTaiChiParry() {
    combat_.skills.parryWindow = 0.28f;
    audio_.playSfx(SfxId::TaiChiParryCast, 0.0f, 0.9f);
    triggerHapticPattern(HapticPattern::TaiChiParryCast);
    vfx_.spawnRing(hero_.pos, 52.0f, 0.28f, {0.42f, 1.00f, 0.78f, 0.88f});
}

void Game::castTalismanBlast() {
    auto& tal = combat_.skills.talisman;
    auto& av = combat_.skills.aegisVfx;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::TalismanBlast));
    hero_.anim.triggerCast(0.24f);
    for (int i = 0; i < 3; ++i) {
        Vec2 ghostPos = hero_.pos;
        Vec2 cand{hero_.pos.x + hero_.facing * 12.0f, hero_.pos.y};
        if (canOccupyPlayerPos(cand)) {
            int dashFrame = getYimuClipMeta(YimuClipId::Dash).startFrame + std::min(2, getYimuClipMeta(YimuClipId::Dash).frameCount - 1);
            Color ghostCol = (i % 2 == 0) ? Color{0.18f, 1.00f, 0.72f, 0.56f} : Color{0.96f, 0.22f, 0.18f, 0.48f};
            vfx_.spawnAfterimage({ghostPos, 0.62f, hero_.facing, ghostCol, dashFrame, false});
            hero_.pos = cand;
        } else break;
    }
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.26f);
    Rect reach{hero_.pos.x + (hero_.facing > 0 ? -20.f : -110.f), hero_.pos.y - 44.f, 130.0f, 88.0f};

    tal.active = true;
    tal.timer = tal.maxTimer = 0.58f;
    tal.targetEnemyId = -2;
    tal.pos = hero_.pos + Vec2{hero_.facing * 48.0f, 0.0f};
    av.talismanStickAge = 0.0f;
    av.talismanHandPos = hero_.pos + Vec2{hero_.facing * 12.0f, -4.0f};

    if (isCurrentBossActive() && reach.intersects(currentBossBounds())) {
        tal.targetEnemyId = -1;
        tal.pos = currentBossPos();
    } else {
        for (auto& e : combat_.enemies) {
            if (e.alive && reach.intersects(e.bounds())) {
                tal.targetEnemyId = e.id;
                tal.pos = e.pos;
                e.stunTimer = pd_.hasJade(JadeId::StasisJade) ? 1.35f : 0.55f;
                if (pd_.hasJade(JadeId::StasisJade)) e.rootTimer = std::max(e.rootTimer, 1.35f);
                break;
            }
        }
    }
    audio_.playSfx(SfxId::TalismanStick);
    triggerHapticPattern(HapticPattern::TalismanStick);
    vfx_.spawnRing(tal.pos, 58.0f, 0.28f, {0.42f, 1.00f, 0.76f, 0.92f});
}

void Game::detonateTalisman() {
    auto& tal = combat_.skills.talisman;
    if (!tal.active) return;
    tal.active = false;
    Vec2 bp = tal.pos;
    int baseDmg = getSkillBaseHitDamage(SkillId::TalismanBlast) + pd_.soulSkillBonus(SkillId::TalismanBlast);
    float rad = 112.0f * pd_.skillRangeScale();

    auto& av = combat_.skills.aegisVfx;
    av.talismanDetTimer = 0.56f;
    av.talismanDetPos = bp;
    av.triggerImpact(bp, 0.065f, {0.96f, 0.18f, 0.14f, 1.0f});

    audio_.playSfx(SfxId::TalismanDetonate);
    triggerHapticPattern(HapticPattern::TalismanDetonate);
    camera_.addKick({static_cast<float>(hero_.facing) * 6.5f, 0.0f});
    vfx_.addShake(0.26f, 9.5f);
    time_.requestHitstop(cfg_.hitstopHeavy);
    vfx_.spawnRing(bp, rad, 0.42f, {1.0f, 0.28f, 0.20f, 0.95f});
    vfx_.spawnBurst(rng_, bp, 20, 100.f, 340.f, {1.0f, 0.84f, 0.36f, 1.0f}, 120.f);
    vfx_.spawnBurst(rng_, bp, 12, 85.f, 290.f, {0.96f, 0.22f, 0.18f, 0.95f}, 110.f);
    if (pd_.hasLumenSlam) breakTilesInRect({bp.x - 56.f, bp.y - 48.f, 112.f, 96.f}, false, true);

    Rect blast{bp.x - rad * 0.75f, bp.y - rad * 0.75f, rad * 1.5f, rad * 1.5f};
    checkLeverHits(blast);
    bool hitAny = false;
    if (isCurrentBossActive() && (tal.targetEnemyId == -1 || blast.intersects(currentBossBounds()))) {
        int totalDmg = baseDmg + combat_.bossInternalDmg;
        combat_.bossInternalDmg = 0;
        if (damageCurrentBoss(totalDmg, true, bp)) hitAny = true;
    }
    for (auto& e : combat_.enemies) {
        if (!e.alive) continue;
        if (e.id == tal.targetEnemyId || blast.intersects(e.bounds())) {
            int totalDmg = baseDmg + e.internalDmg;
            e.internalDmg = 0;
            damageEnemy(e, totalDmg, true, 0, "!!", HitTag::Skill | HitTag::BreakShield);
            hitAny = true;
        }
    }
    if (hitAny) grantFlowingSilkRefund(8.0f);
}

void Game::performLumenBlastOrSlam() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::LumenSlam));
    if (!hero_.onGround) {
        hero_.transitionTo(HeroStateId::Slam);
        hero_.slamCanBreakFloor = pd_.hasLumenSlam;
        hero_.slamWindup = 0.095f;
        hero_.invulnTimer = std::max(hero_.invulnTimer, 0.34f);
        audio_.playSfx(SfxId::SlamWhoosh); triggerHapticPattern(HapticPattern::LumenSlamWhoosh);
        vfx_.spawnRing(hero_.pos, 64.0f, 0.25f, {0.38f, 1.00f, 0.76f, 0.95f});
        return;
    }
    hero_.slashActive = true; hero_.slashSeq++; hero_.slash.duration = 0.18f; hero_.slash.timer = 0.18f;
    hero_.slash.dirX = hero_.facing; hero_.slash.dirY = 0; hero_.slash.offset = {hero_.facing * 34.0f, -2.0f};
    hero_.slash.angle = (hero_.facing > 0) ? 0.0f : kPi; hero_.slash.radius = 68.0f; hero_.slash.heavy = true; hero_.slash.lunge = false;

    audio_.playSfx(SfxId::SlamImpact, 0.0f, 0.86f); triggerHapticPattern(HapticPattern::LumenSlamImpact);
    vfx_.addShake(0.18f, 7.0f);
    Vec2 blastCenter = hero_.pos + Vec2{hero_.facing * 42.0f, 0.0f};
    combat_.skills.aegisVfx.slamGroundTimer = 0.48f;
    combat_.skills.aegisVfx.slamGroundPos = blastCenter;
    vfx_.spawnRing(blastCenter, 92.0f, 0.34f, {1.0f, 0.86f, 0.38f, 0.92f});
    vfx_.spawnBurst(rng_, blastCenter, 14, 90.f, 300.f, {0.42f, 1.00f, 0.78f, 1.0f}, 120.f);
    vfx_.spawnBurst(rng_, blastCenter, 10, 80.f, 260.f, {0.96f, 0.26f, 0.20f, 0.95f}, 130.f);

    float rs = pd_.skillRangeScale();
    Rect blastRect{blastCenter.x - 52.0f * rs, blastCenter.y - 36.0f * rs, 104.0f * rs, 72.0f * rs};
    checkLeverHits(blastRect);
    if (pd_.hasLumenSlam) breakTilesInRect({blastCenter.x - 52.0f, blastCenter.y - 36.0f, 104.0f, 72.0f}, false, true);
    int groundDmg = getSkillBaseHitDamage(SkillId::LumenSlam) + pd_.soulSkillBonus(SkillId::LumenSlam);
    bool hitAny = false;
    for (auto& e : combat_.enemies) {
        if (e.alive && blastRect.intersects(e.bounds())) {
            if (!e.indestructible) e.vel = {hero_.facing * 260.0f, -150.0f};
            damageEnemy(e, groundDmg, true, 1, "", HitTag::Skill | HitTag::BreakShield);
            hitAny = true;
        }
    }
    if (isCurrentBossActive() && blastRect.intersects(currentBossBounds())) {
        if (damageCurrentBoss(groundDmg, true, hero_.pos, 1)) hitAny = true;
    }
    if (hitAny) grantFlowingSilkRefund(8.0f);
}

void Game::castUnboundedCounter() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::UnboundedCounter));
    hero_.anim.triggerCast(0.28f);
    float rad = 145.0f * pd_.skillRangeScale();
    int dmg = getSkillBaseHitDamage(SkillId::UnboundedCounter) + pd_.soulSkillBonus(SkillId::UnboundedCounter);
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.28f);
    auto& av = combat_.skills.aegisVfx;
    av.unboundedTimer = 0.56f;
    av.unboundedPos = hero_.pos;
    av.triggerImpact(hero_.pos, 0.070f, {0.28f, 1.00f, 0.72f, 1.0f}, 0.070f);
    audio_.playSfx(SfxId::UnboundedCounterCast, 0.0f, 0.95f);
    triggerHapticPattern(HapticPattern::UnboundedCounterCast);
    camera_.addKick({0.0f, 5.0f});
    vfx_.addShake(0.26f, 9.0f);
    vfx_.spawnBurst(rng_, hero_.pos, 18, 120.f, 360.f, {0.42f, 1.00f, 0.78f, 1.0f}, 80.f);
    vfx_.spawnBurst(rng_, hero_.pos, 12, 100.f, 320.f, {1.00f, 0.86f, 0.38f, 0.95f}, 70.f);
    if (pd_.hasLumenSlam) breakTilesInRect({hero_.pos.x - rad * 0.65f, hero_.pos.y - rad * 0.65f, rad * 1.3f, rad * 1.3f}, false, true);

    for (auto& proj : combat_.projectiles) {
        if (proj.alive && !proj.fromPlayer && (proj.pos - hero_.pos).len() < rad) {
            proj.alive = false;
            av.clearedProjs.push_back({proj.pos, 0.34f});
            vfx_.spawnBurst(rng_, proj.pos, 8, 60.f, 180.f, {0.44f, 1.00f, 0.78f, 1.0f}, 0.f);
        }
    }
    Rect box{hero_.pos.x - rad * 0.85f, hero_.pos.y - rad * 0.85f, rad * 1.7f, rad * 1.7f};
    checkLeverHits(box);
    bool hitAny = false;
    for (auto& e : combat_.enemies) {
        if (e.alive && box.intersects(e.bounds())) {
            e.stunTimer = 0.45f;
            damageEnemy(e, dmg, true, 2, "", HitTag::Skill | HitTag::BreakShield);
            hitAny = true;
        }
    }
    if (isCurrentBossActive() && box.intersects(currentBossBounds())) {
        if (damageCurrentBoss(dmg, true, hero_.pos, 2)) hitAny = true;
        time_.requestHitstop(cfg_.hitstopHeavy);
    }
    if (hitAny) grantFlowingSilkRefund(8.0f);
}

void Game::castVajraAegis() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::VajraAegis));
    hero_.anim.triggerSkillPose(YimuClipId::Parry, 0.25f);
    combat_.skills.vajraShieldTimer = 6.0f;
    combat_.skills.aegisVfx.vajraCastAge = 0.0f;
    audio_.playSfx(SfxId::VajraAegisCast, 0.0f, 0.9f);
    triggerHapticPattern(HapticPattern::VajraAegisCast);
    vfx_.spawnRing(hero_.pos, 86.0f, 0.35f, {0.42f, 1.00f, 0.78f, 0.92f});
    vfx_.spawnBurst(rng_, hero_.pos, 16, 60.f, 190.f, {1.0f, 0.88f, 0.40f, 0.95f}, 0.f);
}

void Game::castMountainBreaker() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::MountainBreaker));
    hero_.anim.triggerCast(0.28f);
    combat_.skills.mountainWindup = 0.12f;
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.24f);
    hero_.vel.x *= 0.25f;
    audio_.playSfx(SfxId::MountainBreakerWindup, 0.0f, 0.95f);
    triggerHapticPattern(HapticPattern::MountainBreakerCast);
    vfx_.spawnRing(hero_.pos, 62.0f, 0.20f, {0.42f, 1.00f, 0.78f, 0.95f});
}

} // namespace gd
