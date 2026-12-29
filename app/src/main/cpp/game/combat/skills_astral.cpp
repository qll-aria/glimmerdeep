#include "../../game.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace gd {

// =========================================================================
// ASTRAL CREST (星咏灵印) — 6 EXCLUSIVE ORI x HOLLOW KNIGHT SPELLCRAFT SKILLS
// =========================================================================

bool Game::findNearestBashTarget(BashTargetKind& outKind, int& outIndex, Vec2& outPos) const {
    float bestDist = kBashRange;
    outKind = BashTargetKind::None; outIndex = -1;

    for (int i = 0; i < static_cast<int>(combat_.projectiles.size()); ++i) {
        const auto& pr = combat_.projectiles[i];
        if (!pr.alive || pr.fromPlayer) continue;
        float d = (pr.pos - hero_.pos).len();
        if (d < bestDist) { bestDist = d; outKind = BashTargetKind::Projectile; outIndex = i; outPos = pr.pos; }
    }
    if (outKind != BashTargetKind::None) return true;

    int cx = static_cast<int>(hero_.pos.x / kTileSize), cy = static_cast<int>(hero_.pos.y / kTileSize);
    for (int ty = std::max(0, cy - 5); ty <= std::min(room_.rows - 1, cy + 5); ++ty) {
        for (int tx = std::max(0, cx - 5); tx <= std::min(room_.cols - 1, cx + 5); ++tx) {
            if (room_.tileAt(tx, ty) == TileType::PogoBud) {
                Vec2 bp{(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize};
                float d = (bp - hero_.pos).len();
                if (d < bestDist) { bestDist = d; outKind = BashTargetKind::PogoBud; outIndex = ty * room_.cols + tx; outPos = bp; }
            }
        }
    }
    for (int i = 0; i < static_cast<int>(combat_.enemies.size()); ++i) {
        if (!combat_.enemies[i].alive) continue;
        float d = (combat_.enemies[i].pos - hero_.pos).len();
        if (d < bestDist) { bestDist = d; outKind = BashTargetKind::Enemy; outIndex = i; outPos = combat_.enemies[i].pos; }
    }
    if (isCurrentBossActive()) {
        float d = (currentBossPos() - hero_.pos).len() - 16.0f;
        if (d < bestDist) { outKind = BashTargetKind::Boss; outIndex = 0; outPos = currentBossPos(); }
    }
    return outKind != BashTargetKind::None;
}

bool Game::tryStartBash(int fromSlot) {
    BashTargetKind kind = BashTargetKind::None;
    int idx = -1; Vec2 anchor{0.0f, 0.0f};
    if (!findNearestBashTarget(kind, idx, anchor)) {
        vfx_.spawnRing(hero_.pos, kBashRange, 0.22f, {0.38f, 0.95f, 0.92f, 0.35f});
        return false;
    }
    hero_.transitionTo(HeroStateId::BashAim);
    hero_.bash.heldSlot = fromSlot;
    hero_.bash.kind = kind; hero_.bash.targetIdx = idx; hero_.bash.anchorPos = anchor;
    hero_.bash.timer = 1.05f;
    combat_.skills.astralVfx.bashAimAge = 0.0f;

    float mx = input_.moveX(), my = input_.moveY();
    if (mx * mx + my * my > 0.12f) hero_.bash.angle = std::atan2(my, mx);
    else { Vec2 away = hero_.pos - anchor; hero_.bash.angle = (away.lenSq() > 16.0f) ? std::atan2(away.y, away.x) : -kPi * 0.5f; }
    audio_.playSfx(SfxId::AstralBashLock); triggerHapticPattern(HapticPattern::AstralBashLock);
    return true;
}

void Game::updateBashAiming(float dt) {
    auto& bash = hero_.bash;
    bash.timer -= dt;
    combat_.skills.astralVfx.bashAimAge += dt;
    if (bash.kind == BashTargetKind::Projectile && bash.targetIdx >= 0 && bash.targetIdx < static_cast<int>(combat_.projectiles.size()) && combat_.projectiles[bash.targetIdx].alive)
        bash.anchorPos = combat_.projectiles[bash.targetIdx].pos;
    else if (bash.kind == BashTargetKind::Enemy && bash.targetIdx >= 0 && bash.targetIdx < static_cast<int>(combat_.enemies.size()) && combat_.enemies[bash.targetIdx].alive)
        bash.anchorPos = combat_.enemies[bash.targetIdx].pos;
    else if (bash.kind == BashTargetKind::Boss && isCurrentBossActive())
        bash.anchorPos = currentBossPos();

    float mx = input_.moveX(), my = input_.moveY();
    if (mx * mx + my * my > 0.10f) bash.angle = std::atan2(my, mx);

    Action holdAct = (bash.heldSlot == 0) ? Action::Skill1 : ((bash.heldSlot == 1) ? Action::Skill2 : Action::Skill3);
    if (!input_.held(holdAct) || bash.timer <= 0.0f) executeBash();
}

void Game::executeBash() {
    auto& bash = hero_.bash;
    hero_.transitionTo(HeroStateId::Locomotion);
    bash.flyTimer = 0.22f;
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.30f);

    Vec2 launchDir{std::cos(bash.angle), std::sin(bash.angle)};
    Vec2 oppDir{-launchDir.x, -launchDir.y};

    Vec2 desired = bash.anchorPos + launchDir * 22.0f;
    if (canOccupyPlayerPos(desired)) hero_.pos = desired;
    else if (canOccupyPlayerPos(bash.anchorPos)) hero_.pos = bash.anchorPos;

    hero_.vel = launchDir * 760.0f;
    if (std::fabs(launchDir.x) > 0.15f) hero_.facing = (launchDir.x > 0.0f) ? 1 : -1;
    hero_.onGround = false; hero_.canAirDash = true; hero_.canDoubleJump = true;
    hero_.scaleX = 1.38f; hero_.scaleY = 0.72f;

    if (bash.kind == BashTargetKind::Projectile && bash.targetIdx >= 0 && bash.targetIdx < static_cast<int>(combat_.projectiles.size()) && combat_.projectiles[bash.targetIdx].alive) {
        auto& proj = combat_.projectiles[bash.targetIdx];
        proj.fromPlayer = true; proj.isReflected = true; proj.parryable = false; proj.damage = 8; proj.life = 3.5f;
        proj.vel = oppDir * 700.0f; proj.color = {0.98f, 0.34f, 0.72f, 1.0f}; // Ori 2 magenta-pink reflected bolt!
    } else if (bash.kind == BashTargetKind::Enemy && bash.targetIdx >= 0 && bash.targetIdx < static_cast<int>(combat_.enemies.size()) && combat_.enemies[bash.targetIdx].alive) {
        auto& e = combat_.enemies[bash.targetIdx];
        e.stunTimer = 0.32f;
        if (!e.indestructible) e.vel = oppDir * 420.0f;
        damageEnemy(e, getSkillBaseHitDamage(SkillId::OriBash), true, 0, "", HitTag::Skill | HitTag::BreakShield);
        if (hero_.bashRefundCd <= 0.0f) {
            hero_.soul = std::min(pd_.maxSoul(), hero_.soul + (pd_.hasJade(JadeId::FlowingSilk) ? 5.0f : 3.0f));
            hero_.bashRefundCd = 1.2f;
        }
    } else if (bash.kind == BashTargetKind::Boss && isCurrentBossActive()) {
        damageCurrentBoss(getSkillBaseHitDamage(SkillId::OriBash), false, hero_.pos);
        if (hero_.bashRefundCd <= 0.0f) {
            hero_.soul = std::min(pd_.maxSoul(), hero_.soul + (pd_.hasJade(JadeId::FlowingSilk) ? 5.0f : 3.0f));
            hero_.bashRefundCd = 1.2f;
        }
    }

    {
        auto& av = combat_.skills.astralVfx;
        av.bashLaunchTimer = 0.36f;
        av.bashAnchorPos = bash.anchorPos;
        av.bashAngle = bash.angle;
        av.bashTrail.clear();
        av.bashTrail.push_back(bash.anchorPos);
        av.bashTrail.push_back(hero_.pos);
        av.bashTrailFadeTimer = 0.44f;
        av.triggerFlare(bash.anchorPos, 0.12f, {1.0f, 0.68f, 0.76f, 1.0f});
    }
    time_.requestHitstop(0.055f); vfx_.addShake(0.20f, 7.5f);
    audio_.playSfx(SfxId::BashLaunch); triggerHapticPattern(HapticPattern::AstralBashLaunch);
    vfx_.spawnBurst(rng_, bash.anchorPos, 18, 80.f, 260.f, {0.85f, 0.98f, 1.0f, 0.95f}, 40.f);
}

void Game::performSpiritBeam() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::VengefulSpirit));
    hero_.anim.triggerCast(0.24f);
    bool shaman = pd_.hasJade(JadeId::ShamanStone);
    int dmg = getSkillBaseHitDamage(SkillId::VengefulSpirit) + pd_.soulSkillBonus(SkillId::VengefulSpirit);

    Projectile beam;
    beam.pos = hero_.pos + Vec2{hero_.facing * 26.0f, -2.0f};
    beam.vel = {static_cast<float>(hero_.facing) * 800.0f, 0.0f};
    beam.radius = 21.0f * pd_.skillRangeScale();
    beam.life = 1.25f; beam.parryable = false; beam.fromPlayer = true; beam.piercing = true; beam.damage = dmg;
    beam.color = shaman ? Color{1.0f, 0.82f, 0.36f, 1.0f} : Color{0.34f, 0.90f, 1.0f, 1.0f};
    combat_.projectiles.push_back(beam);

    auto& av = combat_.skills.astralVfx;
    av.spiritCastTimer = 0.24f;
    av.spiritCastPos = beam.pos;
    av.spiritCastShaman = shaman;

    hero_.vel.x = -hero_.facing * 90.0f;
    if (!hero_.onGround) hero_.vel.y = std::min(hero_.vel.y, -35.0f);
    hero_.scaleX = 1.28f; hero_.scaleY = 0.80f;
    audio_.playSfx(SfxId::SpiritBeamCast); triggerHapticPattern(HapticPattern::SpiritBeamCast);
    vfx_.addShake(0.16f, 6.0f);
    vfx_.spawnBurst(rng_, beam.pos, 16, 80.f, 260.f, beam.color, 0.0f);
}

void Game::performAbyssShriek() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::AbyssShriek));
    hero_.anim.triggerCast(0.24f);
    sk.shriekWidth = 138.0f * pd_.skillRangeScale();
    sk.shriekPos = hero_.pos; sk.shriekTimer = 0.38f;
    sk.shriekTicksLeft = 2; sk.shriekTickCd = 0.13f;

    if (!hero_.onGround) hero_.vel.y = std::min(hero_.vel.y, -50.0f);
    hero_.scaleX = 1.32f; hero_.scaleY = 0.72f;
    audio_.playSfx(SfxId::AbyssShriekCast); triggerHapticPattern(HapticPattern::AbyssShriekCast);
    vfx_.addShake(0.28f, 9.0f);
    vfx_.spawnRing(hero_.pos, 120.0f * pd_.skillRangeScale(), 0.36f, {0.65f, 1.0f, 0.98f, 1.0f});
    vfx_.spawnBurst(rng_, hero_.pos + Vec2{0.f, -80.f}, 28, 120.f, 360.f, {0.72f, 1.0f, 0.98f, 1.0f}, -180.f);

    applyShriekDamage();
    time_.requestHitstop(cfg_.hitstopHeavy);
}

void Game::applyShriekDamage() {
    auto& sk = combat_.skills;
    sk.astralVfx.shriekTickFlashTimer = 0.10f;
    sk.astralVfx.triggerFlare(sk.shriekPos, 0.08f, {0.68f, 0.56f, 1.0f, 1.0f});
    const float pillarH = 290.0f;
    float u = clampf(sk.shriekTimer / 0.38f, 0.0f, 1.0f);
    float w = sk.shriekWidth * (0.75f + 0.35f * u);
    float halfBand = 14.0f;
    auto hitsBand = [&](const Rect& b) -> bool {
        for (int k = -1; k <= 1; ++k) {
            float lx = sk.shriekPos.x + static_cast<float>(k) * (w * 0.26f);
            Rect pr{lx - halfBand, sk.shriekPos.y - pillarH, halfBand * 2.0f, pillarH + 14.0f};
            if (pr.intersects(b)) return true;
        }
        return false;
    };
    int dmg = getSkillBaseHitDamage(SkillId::AbyssShriek) + pd_.soulSkillBonus(SkillId::AbyssShriek);
    bool hitAny = false;
    for (auto& e : combat_.enemies) {
        if (e.alive && hitsBand(e.bounds())) {
            if (!e.indestructible) e.vel.y = -240.0f;
            damageEnemy(e, dmg, true, 0, "!", HitTag::Skill | HitTag::BreakShield);
            hitAny = true;
        }
    }
    if (isCurrentBossActive() && hitsBand(currentBossBounds())) {
        if (damageCurrentBoss(dmg, true, sk.shriekPos)) hitAny = true;
    }
    if (hitAny) grantFlowingSilkRefund(3.0f);
}

void Game::castSpiritSentry() {
    auto& sk = combat_.skills;
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::SpiritSentry));
    hero_.anim.triggerCast(0.24f);
    sk.sentryTimer = 7.5f;
    sk.sentryFireCd = 0.35f;
    sk.sentryPos = hero_.pos + Vec2{-hero_.facing * 26.0f, -34.0f};
    audio_.playSfx(SfxId::SpiritSentryCast);
    triggerHapticPattern(HapticPattern::SpiritSentryCast);
    vfx_.spawnRing(sk.sentryPos, 54.0f, 0.28f, {1.0f, 0.78f, 0.28f, 0.90f});
}

void Game::castOrTriggerBlinkArrow() {
    auto& arrow = combat_.skills.blinkArrow;
    auto& av = combat_.skills.astralVfx;
    if (arrow.active) {
        Vec2 dest{
            clampf(arrow.pos.x, kTileSize * 1.1f, room_.widthPx() - kTileSize * 1.1f),
            clampf(arrow.pos.y, kTileSize * 1.1f, room_.heightPx() - kTileSize * 1.1f)
        };
        Vec2 back = arrow.vel.normalized() * -12.0f;
        bool foundSafe = false;
        for (int tries = 0; tries < 8; ++tries) {
            if (canOccupyPlayerPos(dest)) { foundSafe = true; break; }
            dest += back;
        }
        if (!foundSafe) dest = hero_.pos;
        arrow.active = false;
        av.blinkFromPos = hero_.pos;
        av.blinkToPos = dest;
        av.blinkWarpTimer = 0.44f;
        av.triggerFlare(dest, 0.13f, {0.46f, 0.94f, 1.0f, 1.0f});
        vfx_.spawnBurst(rng_, hero_.pos, 14, 70.f, 220.f, {0.58f, 0.94f, 1.0f, 0.95f}, 0.f);
        hero_.pos = dest;
        hero_.vel = {hero_.facing * 120.0f, -240.0f};
        hero_.onGround = false; hero_.canAirDash = true; hero_.canDoubleJump = true;
        hero_.invulnTimer = std::max(hero_.invulnTimer, 0.26f);
        audio_.playSfx(SfxId::BlinkArrowWarp);
        triggerHapticPattern(HapticPattern::BlinkArrowWarp);
        float rad = 86.0f * pd_.skillRangeScale();
        vfx_.spawnBurst(rng_, hero_.pos, 20, 90.f, 290.f, {0.82f, 0.99f, 1.0f, 1.0f}, 40.f);
        Rect nova{hero_.pos.x - rad * 0.8f, hero_.pos.y - rad * 0.8f, rad * 1.6f, rad * 1.6f};
        checkLeverHits(nova);
        int dmg = getSkillBaseHitDamage(SkillId::BlinkArrow) + pd_.soulSkillBonus(SkillId::BlinkArrow);
        bool hitAny = false;
        for (auto& e : combat_.enemies) {
            if (e.alive && nova.intersects(e.bounds())) { damageEnemy(e, dmg, true, 0, "", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
        }
        if (isCurrentBossActive() && nova.intersects(currentBossBounds())) {
            if (damageCurrentBoss(dmg, true, hero_.pos)) hitAny = true;
        }
        if (hitAny) grantFlowingSilkRefund(8.0f);
        return;
    }

    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::BlinkArrow));
    arrow.active = true;
    hero_.anim.triggerCast(0.22f);
    arrow.pos = hero_.pos + Vec2{hero_.facing * 18.0f, -2.0f};
    arrow.vel = {static_cast<float>(hero_.facing) * 780.0f, 0.0f};
    arrow.life = 1.05f;
    av.blinkOriginX = arrow.pos.x;
    audio_.playSfx(SfxId::BlinkArrowCast, 0.0f, 0.85f);
    triggerHapticPattern(HapticPattern::BlinkArrowCast);
    vfx_.spawnRing(arrow.pos, 36.0f, 0.20f, {0.58f, 0.95f, 1.0f, 0.86f});
}

void Game::castStarfallNova() {
    hero_.soul = std::max(0.0f, hero_.soul - pd_.skillSoulCost(SkillId::StarfallNova));
    hero_.anim.triggerCast(0.28f);
    combat_.skills.astralVfx.starfallCastTimer = 0.72f;
    combat_.skills.astralVfx.starfallAnchorPos = hero_.pos;
    audio_.playSfx(SfxId::StarfallNovaCast);
    triggerHaptics(30, 140);

    std::vector<std::pair<bool, int>> locks;
    if (isCurrentBossActive()) locks.push_back({true, -1});
    for (const auto& e : combat_.enemies) {
        if (e.alive && (e.pos - hero_.pos).len() < 460.0f) locks.push_back({false, e.id});
    }
    for (int i = 0; i < 5; ++i) {
        StarfallBeam sb;
        if (!locks.empty()) {
            auto [isB, eid] = locks[static_cast<size_t>(i) % locks.size()];
            sb.targetBoss = isB;
            sb.targetEnemyId = eid;
            if (isB) {
                sb.pos = currentBossPos();
            } else {
                for (const auto& e : combat_.enemies) if (e.id == eid) { sb.pos = e.pos; break; }
            }
            sb.pos.x += rng_.range(-14.f, 14.f);
        } else {
            sb.pos = hero_.pos + Vec2{hero_.facing * (56.0f + i * 54.0f), 0.0f};
        }
        sb.delay = 0.08f + i * 0.085f;
        sb.flash = 0.26f;
        sb.struck = false;
        combat_.skills.starfallBeams.push_back(sb);
    }
}

} // namespace gd
