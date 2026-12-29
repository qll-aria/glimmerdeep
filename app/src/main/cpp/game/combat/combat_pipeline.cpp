#include "../../game.h"
#include "../data/content_registry.h"
#include <algorithm>
#include <cmath>

namespace gd {

// =========================================================================
// UNIFIED HitInstance DAMAGE PIPELINE & JADE PASSIVE TRIGGERS
// =========================================================================

int Game::applyDamageModifiers(int baseDmg, bool aerialMelee) const {
    if (baseDmg <= 0) return 0; // Pure internal-stack calls (dmg=0) never create HP damage from LastStand
    int d = baseDmg;
    if (aerialMelee && pd_.hasJade(JadeId::SkyDancer)) d += 1;
    if (pd_.hasJade(JadeId::LastStand) && hero_.hp <= 2) d = std::max(d + 1, (d * 3 + 1) / 2);
    return d;
}

void Game::grantFlowingSilkRefund(float amount) {
    if (pd_.hasJade(JadeId::FlowingSilk) && amount > 0.0f) {
        hero_.soul = std::min(pd_.maxSoul(), hero_.soul + amount);
    }
}

void Game::recordBreatherHit() {
    if (!pd_.hasJade(JadeId::BreatherJade)) return;
    if (time_.globalTime() - hero_.breatherLastHitTime < 0.05f) return;
    hero_.breatherLastHitTime = time_.globalTime();
    hero_.breatherHits = std::min(8, hero_.breatherHits + 1);
    if (hero_.breatherHits >= 8 && hero_.hp < pd_.effectiveMaxHp()) {
        hero_.breatherHits = 0;
        hero_.hp = std::min(pd_.effectiveMaxHp(), hero_.hp + 1);
        audio_.playSfx(SfxId::HealDone, 0.0f, 0.7f);
        vfx_.spawnRing(hero_.pos, 72.0f, 0.35f, {0.42f, 1.0f, 0.76f, 0.95f});
        vfx_.spawnBurst(rng_, hero_.pos, 14, 50.f, 160.f, {0.48f, 1.0f, 0.80f, 0.95f}, -40.f);
    }
}

void Game::recordDummyDamage(int dmg) {
    if (combat_.dummy.idleTimer <= 0.0f) {
        combat_.dummy.combo = 0;
        combat_.dummy.totalDmg = 0;
        combat_.dummy.activeTime = 0.0f;
    }
    combat_.dummy.combo++;
    combat_.dummy.totalDmg += dmg;
    combat_.dummy.idleTimer = 3.6f;
}

void Game::applyHitTagsToEnemy(Enemy& e, uint32_t hitTags) {
    if (!e.alive) return;
    if ((hitTags & HitTag::BreakShield) != 0u) e.shielded = false;
}

void Game::applyHitToEnemy(Enemy& e, const HitInstance& hit) {
    if (!e.alive) return;
    if (hit.applyKnockback && !e.indestructible) e.vel = hit.knockback;
    if (hit.stunDuration > 0.0f) e.stunTimer = std::max(e.stunTimer, hit.stunDuration);
    if (hit.rootDuration > 0.0f) e.rootTimer = std::max(e.rootTimer, hit.rootDuration);
    damageEnemy(e, hit.damage, hit.crit, hit.internalDamage, hit.suffix ? hit.suffix : "", hit.tags);
}

void Game::damageEnemy(Enemy& e, int dmg, bool crit, int addInternal, const char* suffix, uint32_t hitTags) {
    if (!e.alive) return;
    bool aerialMelee = ((hitTags & HitTag::AerialMelee) != 0u);
    applyHitTagsToEnemy(e, hitTags);

    if (dmg > 0 && e.maxPoise > 1 && !e.indestructible) {
        bool heavyHit = ((hitTags & (HitTag::HeavyMelee | HitTag::Skill | HitTag::ParryReflect | HitTag::BreakShield)) != 0u);
        if (heavyHit) {
            e.poise = e.maxPoise;
        } else {
            e.poise -= 1;
            if (e.poise <= 0) {
                e.poise = e.maxPoise;
                e.stunTimer = std::max(e.stunTimer, 0.22f);
            }
        }
    }

    int finalDmg = applyDamageModifiers(dmg, aerialMelee);
    if (dmg > 0 && e.rootTimer > 0.0f) finalDmg += 1;
    e.hurtFlash = 0.16f;
    int internalBurst = 0;
    if (addInternal > 0) {
        e.internalDmg += addInternal;
        if (e.internalDmg >= pd_.maxInternalCap()) {
            internalBurst = e.internalDmg;
            e.internalDmg = 0;
            vfx_.spawnRing(e.pos, 58.0f, 0.28f, {0.82f, 0.54f, 1.0f, 0.92f});
        }
    }
    if (finalDmg > 0 || internalBurst > 0) {
        vfx_.spawnVfxBurst((crit || finalDmg >= 2) ? YimuVfxId::HitSpark1 : YimuVfxId::HitSpark0,
                           e.pos, (crit || finalDmg >= 2) ? 62.0f : 48.0f, 0.18f,
                           rng_.range(-0.45f, 0.45f), {1.f, 1.f, 1.f, 1.f},
                           hero_.pos.x > e.pos.x, false, static_cast<int>(pd_.curStyle));
    }
    if (finalDmg > 0) {
        vfx_.spawnDamageNum(rng_, e.pos + Vec2{rng_.range(-8.f, 8.f), -22.f}, finalDmg, crit || finalDmg >= 3, suffix);
    } else if (addInternal > 0) {
        vfx_.spawnInternalNum(rng_, e.pos + Vec2{0.f, -32.f}, addInternal);
    }
    if (internalBurst > 0) vfx_.spawnDamageNum(rng_, e.pos + Vec2{0.f, -44.f}, internalBurst, true, "!");
    if (finalDmg > 0 || internalBurst > 0) {
        recordBreatherHit();
        events_.emit({EventKind::HitLanded, e.pos, (e.pos - hero_.pos).normalized(), finalDmg + internalBurst, crit, ""});
    }
    if (e.type == EnemyType::TrainingDummy) {
        recordDummyDamage(finalDmg + internalBurst);
        return;
    }
    if (e.indestructible) return;
    e.hp -= (finalDmg + internalBurst);
    if (e.hp <= 0) {
        e.alive = false;
        const auto& spec = getEnemySpec(e.type);
        Vec2 away = (e.pos - hero_.pos).normalized();
        audio_.playSfx(SfxId::EnemyDeath, clampf((e.pos.x - hero_.pos.x) / 400.0f, -0.7f, 0.7f), 0.95f);
        camera_.addKick(away * 4.5f);
        if (spec.deathDebrisCount > 0) {
            vfx_.spawnDebrisBurst(rng_, e.pos, spec.deathDebrisCount, away, spec.bodyColor, spec.trimColor, 1.0f);
        }
        vfx_.spawnRing(e.pos, 64.0f, 0.30f, spec.trimColor.withAlpha(0.95f));
        vfx_.spawnBurst(rng_, e.pos, 22, 90.f, 290.f, spec.trimColor, 240.f);
        events_.emit({EventKind::EnemyKilled, e.pos, away, e.id, e.maxPoise > 1, ""});
    }
}

// =========================================================================
// NINE SOLS PARRY & SKILL DISPATCH ROUTER
// =========================================================================

bool Game::tryParryIncoming(Vec2 hazardPos, bool isBossAttack, Projectile* proj) {
    if (combat_.skills.parryWindow <= 0.0f) return false;
    combat_.skills.parryWindow = 0.0f;
    hero_.invulnTimer = std::max(hero_.invulnTimer, 0.34f);

    float soulGain = 28.0f * (pd_.hasJade(JadeId::SoulCatcher) ? 1.55f : 1.0f) * pd_.soulGainMult();
    hero_.soul = std::min(pd_.maxSoul(), hero_.soul + soulGain);
    time_.requestHitstop(0.072f);
    vfx_.addShake(0.16f, 6.5f);
    audio_.playSfx(SfxId::Parry);
    triggerHapticPattern(HapticPattern::ParrySnap);
    camera_.addKick({static_cast<float>(-hero_.facing) * 6.0f, 0.0f});
    {
        auto& av = combat_.skills.aegisVfx;
        av.parrySuccessTimer = 0.48f;
        av.parrySuccessPos = hero_.pos;
        av.triggerImpact(hero_.pos, 0.055f, {0.85f, 1.00f, 0.92f, 1.0f}, 0.055f);
    }
    vfx_.spawnRing(hero_.pos, 96.0f, 0.32f, {0.46f, 1.00f, 0.80f, 0.95f});
    vfx_.spawnBurst(rng_, hero_.pos, 14, 100.f, 300.f, {1.0f, 0.90f, 0.44f, 1.0f}, 60.f);
    vfx_.spawnBurst(rng_, hero_.pos, 8, 90.f, 260.f, {0.42f, 1.00f, 0.78f, 1.0f}, 40.f);

    if (proj) {
        proj->fromPlayer = true;
        proj->isReflected = true;
        proj->damage = pd_.hasJade(JadeId::HedgehogJade) ? 8 : 6;
        proj->life = 3.2f;
        Vec2 dir = (proj->ownerId == -1 && isCurrentBossActive()) ? (currentBossPos() - proj->pos).normalized() : (proj->vel * -1.0f).normalized();
        proj->vel = dir * 640.0f;
        proj->color = {0.44f, 1.00f, 0.76f, 1.0f};
    }

    if (isBossAttack && isCurrentBossActive()) {
        int add = 2 + (pd_.hasJade(JadeId::HedgehogJade) ? 3 : 0);
        addBossInternalStacks(add, hero_.pos);
    } else if (proj) {
        if (pd_.hasJade(JadeId::HedgehogJade)) {
            if (proj->ownerId > 0) {
                for (auto& e : combat_.enemies) {
                    if (e.alive && e.id == proj->ownerId) { damageEnemy(e, 0, false, 3); break; }
                }
            } else if (proj->ownerId < 0 && isCurrentBossActive()) {
                addBossInternalStacks(3, hero_.pos);
            }
        }
    } else if (!isBossAttack && !proj) {
        for (auto& e : combat_.enemies) {
            if (e.alive && (e.pos - hazardPos).len() < 48.0f) {
                e.stunTimer = 0.75f;
                int add = 2 + (pd_.hasJade(JadeId::HedgehogJade) ? 3 : 0);
                damageEnemy(e, 0, false, add, "", HitTag::ParryReflect | HitTag::BreakShield);
            }
        }
    }
    events_.emit({EventKind::ParrySuccess, hero_.pos, {static_cast<float>(hero_.facing), 0.0f}, 0, isBossAttack, ""});
    return true;
}

void Game::triggerActiveSkill(int slotIdx) {
    if (slotIdx < 0 || slotIdx > 2) return;
    SkillId sk = pd_.styleSlots[static_cast<int>(pd_.curStyle)][slotIdx];
    if (sk == SkillId::Count || !pd_.isSkillUnlocked(sk)) return;

    if (sk == SkillId::TalismanBlast && combat_.skills.talisman.active) { detonateTalisman(); return; }
    if (sk == SkillId::BlinkArrow && combat_.skills.blinkArrow.active)  { castOrTriggerBlinkArrow(); return; }

    if (combat_.skills.slotCooldown[slotIdx] > 0.0f) return;
    executeSkill(sk, slotIdx);
}

void Game::executeSkill(SkillId sk, int fromSlot) {
    float cdMult = pd_.hasJade(JadeId::FlowingSilk) ? 0.70f : 1.0f;
    float reqSoul = pd_.skillSoulCost(sk);
    if (reqSoul > 0.0f && hero_.soul < reqSoul) {
        combat_.skills.skillSoulFailFlash = 0.48f;
        if (fromSlot >= 0 && fromSlot < 3) combat_.skills.slotDenyFlash[fromSlot] = 0.48f;
        soulVessel_.addImpulse(0.0f, 1.9f);
        audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
        return;
    }

    float cd = getSkillBaseCooldown(sk) * cdMult;
    switch (sk) {
        case SkillId::SilkHarpoon:
            if (hero_.harpoon.stage == HarpoonState::None) { tryFireHarpoon(); combat_.skills.slotCooldown[fromSlot] = cd; }
            break;
        case SkillId::ThreadStorm:      castThreadStorm();         combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::CrossStitch:      castCrossStitch();         combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::SilkStep:         castSilkStep();            combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::SilkSnare:        castSilkSnare();           combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::PhantomFlurry:    castPhantomFlurry();       combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::TaiChiParry:      castTaiChiParry();         combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::TalismanBlast:    castTalismanBlast();       combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::LumenSlam:        performLumenBlastOrSlam(); combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::UnboundedCounter: castUnboundedCounter();    combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::VajraAegis:       castVajraAegis();          combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::MountainBreaker:  castMountainBreaker();     combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::OriBash:
            if (tryStartBash(fromSlot)) combat_.skills.slotCooldown[fromSlot] = cd;
            break;
        case SkillId::VengefulSpirit:   performSpiritBeam();       combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::AbyssShriek:      performAbyssShriek();      combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::SpiritSentry:     castSpiritSentry();        combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::BlinkArrow:       castOrTriggerBlinkArrow(); combat_.skills.slotCooldown[fromSlot] = cd; break;
        case SkillId::StarfallNova:     castStarfallNova();        combat_.skills.slotCooldown[fromSlot] = cd; break;
        default: break;
    }
}

// =========================================================================
// SILKSONG MULTI-WAVE BATTLE ARENAS, ACTIVE SKILL TICKERS & PROJECTILES
// =========================================================================

void Game::updateBattleArenas(float dt) {
    for (auto& ar : combat_.arenas) {
        if (!ar.cleared && !ar.def.clearFlag.empty() && pd_.hasWorldFlag(ar.def.clearFlag)) {
            ar.cleared = true;
            ar.active = false;
            continue;
        }
        if (ar.cleared) continue;

        if (!ar.triggered) {
            // Inset >= 10px gate width + 10px hero halfW + 2px margin so the hero is strictly
            // clear of both light-gate colliders on the exact activation frame (zero overlap snap).
            constexpr float kGateTriggerInsetX = 22.0f;
            Rect inner{ar.def.bounds.x + kGateTriggerInsetX, ar.def.bounds.y + 8.0f,
                       std::max(16.0f, ar.def.bounds.w - kGateTriggerInsetX * 2.0f),
                       std::max(16.0f, ar.def.bounds.h - 16.0f)};
            if (inner.contains(hero_.pos)) {
                ar.triggered = true;
                ar.active = true;
                ar.waveIndex = 0;
                ar.waveDelay = 0.35f;
                ar.waveEnemyIds.clear();
                Vec2 center{ar.def.bounds.x + ar.def.bounds.w * 0.5f, ar.def.bounds.y + ar.def.bounds.h * 0.5f};
                events_.emit({EventKind::ArenaStarted, center, {0.0f, 0.0f}, static_cast<int>(ar.def.waves.size()), true, ar.def.clearFlag});
            }
            continue;
        }

        if (!ar.active) continue;

        int aliveCount = 0;
        for (int eid : ar.waveEnemyIds) {
            for (const auto& e : combat_.enemies) {
                if (e.alive && e.id == eid) { aliveCount++; break; }
            }
        }
        if (aliveCount > 0) continue;

        ar.waveDelay -= dt;
        if (ar.waveDelay > 0.0f) continue;

        if (ar.waveIndex < static_cast<int>(ar.def.waves.size())) {
            const auto& wave = ar.def.waves[static_cast<size_t>(ar.waveIndex)];
            ar.waveEnemyIds.clear();
            int count = static_cast<int>(wave.enemies.size());
            float leftX = ar.def.bounds.x + 56.0f;
            float rightX = std::max(leftX + 16.0f, ar.def.bounds.right() - 56.0f);
            for (int i = 0; i < count; ++i) {
                float t = (count <= 1) ? 0.5f : (static_cast<float>(i) / static_cast<float>(count - 1));
                float sx = lerpf(leftX, rightX, t);
                EnemyType et = wave.enemies[static_cast<size_t>(i)];
                float sy = (et == EnemyType::GlowMoth)
                         ? (ar.def.bounds.y + ar.def.bounds.h * 0.35f)
                         : (ar.def.bounds.bottom() - 28.0f);
                int assignedId = combat_.nextDynamicEnemyId;
                spawnArenaEnemy(et, {sx, sy});
                ar.waveEnemyIds.push_back(assignedId);
            }
            audio_.playSfx(SfxId::SpellCast, 0.0f, 0.72f);
            ar.waveIndex++;
            ar.waveDelay = 0.55f;
        } else {
            ar.active = false;
            ar.cleared = true;
            if (!ar.def.clearFlag.empty()) pd_.flags.set(ar.def.clearFlag, true);
            Vec2 center{ar.def.bounds.x + ar.def.bounds.w * 0.5f, ar.def.bounds.y + ar.def.bounds.h * 0.5f};
            events_.emit({EventKind::ArenaCleared, center, {0.0f, 0.0f}, 0, true, ar.def.clearFlag});
            writeSaveFile();
        }
    }
    syncArenaPhysicsBlockers();
}

// Registers left/right light-gate colliders matching world_renderer.cpp exactly (10px wide strips
// at bounds.x and bounds.right()-10) into PhysicsWorld external blockers while an arena is locked.
// Both the hero and arena-spawned enemies move through PhysicsWorld, so neither side can cross
// the glowing gates (or harpoon-hook past them via terrain raycast) until the arena is cleared.
void Game::syncArenaPhysicsBlockers() {
    std::vector<Rect> blockers;
    for (const auto& ar : combat_.arenas) {
        if (!ar.active || ar.cleared) continue;
        blockers.push_back({ar.def.bounds.x, ar.def.bounds.y, 10.0f, ar.def.bounds.h});
        blockers.push_back({ar.def.bounds.right() - 10.0f, ar.def.bounds.y, 10.0f, ar.def.bounds.h});
    }
    physics_.setExternalBlockers(blockers);
}

void Game::updateSpecialEffects(float dt) {
    auto& sk = combat_.skills;
    if (sk.parryWindow > 0.0f) sk.parryWindow = std::max(0.0f, sk.parryWindow - dt);
    if (sk.vajraShieldTimer > 0.0f) {
        sk.vajraShieldTimer = std::max(0.0f, sk.vajraShieldTimer - dt);
        sk.aegisVfx.vajraCastAge += dt;
    }
    {
        auto& av = sk.aegisVfx;
        if (av.impactTimer > 0.0f)         av.impactTimer = std::max(0.0f, av.impactTimer - dt);
        if (av.heroFlashTimer > 0.0f)      av.heroFlashTimer = std::max(0.0f, av.heroFlashTimer - dt);
        if (av.parrySuccessTimer > 0.0f)   av.parrySuccessTimer = std::max(0.0f, av.parrySuccessTimer - dt);
        if (sk.talisman.active)            av.talismanStickAge += dt;
        if (av.talismanDetTimer > 0.0f)    av.talismanDetTimer = std::max(0.0f, av.talismanDetTimer - dt);
        if (av.slamGroundTimer > 0.0f)     av.slamGroundTimer = std::max(0.0f, av.slamGroundTimer - dt);
        if (av.slamAirImpactTimer > 0.0f)  av.slamAirImpactTimer = std::max(0.0f, av.slamAirImpactTimer - dt);
        if (av.unboundedTimer > 0.0f)      av.unboundedTimer = std::max(0.0f, av.unboundedTimer - dt);
        if (av.vajraBreakTimer > 0.0f)     av.vajraBreakTimer = std::max(0.0f, av.vajraBreakTimer - dt);
        if (av.mountainLaunchTimer > 0.0f) av.mountainLaunchTimer = std::max(0.0f, av.mountainLaunchTimer - dt);
        if (av.mountainEndTimer > 0.0f)    av.mountainEndTimer = std::max(0.0f, av.mountainEndTimer - dt);
        for (auto& cp : av.clearedProjs) cp.timer -= dt;
        av.clearedProjs.erase(std::remove_if(av.clearedProjs.begin(), av.clearedProjs.end(),
            [](const SkillRuntime::ClearedProjVisual& cp) { return cp.timer <= 0.0f; }), av.clearedProjs.end());
    }
    {
        auto& asv = sk.astralVfx;
        if (asv.bashLaunchTimer > 0.0f)      asv.bashLaunchTimer = std::max(0.0f, asv.bashLaunchTimer - dt);
        if (asv.bashTrailFadeTimer > 0.0f)   asv.bashTrailFadeTimer = std::max(0.0f, asv.bashTrailFadeTimer - dt);
        if (hero_.bash.flyTimer > 0.0f && asv.bashTrail.size() < 36) {
            if (asv.bashTrail.empty() || (hero_.pos - asv.bashTrail.back()).lenSq() > 16.0f) {
                asv.bashTrail.push_back(hero_.pos);
            }
        }
        if (asv.spiritCastTimer > 0.0f)      asv.spiritCastTimer = std::max(0.0f, asv.spiritCastTimer - dt);
        if (asv.shriekTickFlashTimer > 0.0f) asv.shriekTickFlashTimer = std::max(0.0f, asv.shriekTickFlashTimer - dt);
        if (asv.sentryShotFlashTimer > 0.0f) asv.sentryShotFlashTimer = std::max(0.0f, asv.sentryShotFlashTimer - dt);
        if (asv.blinkWarpTimer > 0.0f)       asv.blinkWarpTimer = std::max(0.0f, asv.blinkWarpTimer - dt);
        if (asv.starfallCastTimer > 0.0f)    asv.starfallCastTimer = std::max(0.0f, asv.starfallCastTimer - dt);
        if (asv.flareTimer > 0.0f)           asv.flareTimer = std::max(0.0f, asv.flareTimer - dt);
        for (auto& fh : asv.fieryHits) fh.age += dt;
        asv.fieryHits.erase(std::remove_if(asv.fieryHits.begin(), asv.fieryHits.end(),
            [](const SkillRuntime::FieryHitVisual& fh) { return fh.age >= 0.28f; }), asv.fieryHits.end());
    }
    if (hero_.skySpeedTimer > 0.0f) hero_.skySpeedTimer = std::max(0.0f, hero_.skySpeedTimer - dt);
    if (hero_.bashRefundCd > 0.0f) hero_.bashRefundCd = std::max(0.0f, hero_.bashRefundCd - dt);
    if (combat_.bossHitThrottle > 0.0f) combat_.bossHitThrottle = std::max(0.0f, combat_.bossHitThrottle - dt);
    if (hero_.harpoon.fadeTimer > 0.0f) hero_.harpoon.fadeTimer = std::max(0.0f, hero_.harpoon.fadeTimer - dt);

    if (sk.crossFxTimer > 0.0f) sk.crossFxTimer = std::max(0.0f, sk.crossFxTimer - dt);
    if (sk.stepTrailTimer > 0.0f) {
        sk.stepTrailTimer = std::max(0.0f, sk.stepTrailTimer - dt);
        if (sk.stepTrailPts.size() < 64) sk.stepTrailPts.push_back({hero_.pos, 0.0f});
    }
    for (auto& q : sk.stepTrailPts) q.age += dt;
    sk.stepTrailPts.erase(std::remove_if(sk.stepTrailPts.begin(), sk.stepTrailPts.end(),
        [](const StepTrailPoint& q) { return q.age > 0.36f; }), sk.stepTrailPts.end());
    for (auto& v : sk.flurryVisuals) v.age += dt;
    sk.flurryVisuals.erase(std::remove_if(sk.flurryVisuals.begin(), sk.flurryVisuals.end(),
        [](const FlurryCutVisual& v) { return v.age > 0.62f; }), sk.flurryVisuals.end());
    for (auto& b : sk.snareBinds) {
        b.timer -= dt;
        bool boundAlive = false;
        for (const auto& e : combat_.enemies) {
            if (e.alive && e.id == b.enemyId) {
                b.pos = e.pos;
                boundAlive = (e.rootTimer > 0.0f);
                break;
            }
        }
        if (!boundAlive) b.timer = std::min(b.timer, 0.20f);
    }
    sk.snareBinds.erase(std::remove_if(sk.snareBinds.begin(), sk.snareBinds.end(),
        [](const SnareBindVisual& b) { return b.timer <= 0.0f; }), sk.snareBinds.end());

    if (sk.shriekTimer > 0.0f) {
        sk.shriekTimer = std::max(0.0f, sk.shriekTimer - dt);
        if (sk.shriekTicksLeft > 0) {
            sk.shriekTickCd -= dt;
            if (sk.shriekTickCd <= 0.0f) {
                sk.shriekTicksLeft--;
                sk.shriekTickCd += 0.13f;
                applyShriekDamage();
            }
        }
    }

    if (sk.talisman.active) {
        if (sk.talisman.targetEnemyId == -1 && isCurrentBossActive()) sk.talisman.pos = currentBossPos();
        else if (sk.talisman.targetEnemyId >= 0) {
            for (const auto& e : combat_.enemies) {
                if (e.alive && e.id == sk.talisman.targetEnemyId) { sk.talisman.pos = e.pos; break; }
            }
        }
        sk.talisman.timer -= dt;
        if (sk.talisman.timer <= 0.0f) detonateTalisman();
    }

    if (sk.snareTrap.active) {
        sk.snareTrap.timer -= dt;
        if (sk.snareTrap.timer <= 0.0f) {
            sk.snareTrap.active = false;
        } else {
            Rect trapBox{sk.snareTrap.pos.x - sk.snareTrap.radius, sk.snareTrap.pos.y - sk.snareTrap.radius,
                         sk.snareTrap.radius * 2.f, sk.snareTrap.radius * 2.f};
            bool sprung = false;
            float rootDur = pd_.hasJade(JadeId::StasisJade) ? 2.2f : 1.4f;
            for (auto& e : combat_.enemies) {
                if (e.alive && trapBox.intersects(e.bounds())) {
                    sprung = true;
                    e.rootTimer = std::max(e.rootTimer, rootDur);
                    e.stunTimer = std::max(e.stunTimer, 0.55f);
                    damageEnemy(e, getSkillBaseHitDamage(SkillId::SilkSnare) + pd_.soulSkillBonus(SkillId::SilkSnare),
                                true, 0, "!", HitTag::Skill | HitTag::BreakShield);
                    if (e.alive) {
                        sk.snareBinds.erase(std::remove_if(sk.snareBinds.begin(), sk.snareBinds.end(),
                            [&](const SnareBindVisual& b) { return b.enemyId == e.id; }), sk.snareBinds.end());
                        sk.snareBinds.push_back({e.pos, e.rootTimer, std::max(0.1f, e.rootTimer), e.id});
                    }
                }
            }
            if (isCurrentBossActive() && trapBox.intersects(currentBossBounds())) {
                sprung = true;
                damageCurrentBoss(getSkillBaseHitDamage(SkillId::SilkSnare) + pd_.soulSkillBonus(SkillId::SilkSnare), false, sk.snareTrap.pos);
            }
            if (sprung) {
                sk.snareTrap.active = false;
                grantFlowingSilkRefund(8.0f);
                audio_.playSfx(SfxId::SilkSnareCatch, 0.0f, 0.9f);
                triggerHapticPattern(HapticPattern::SilkSnareCatch);
                vfx_.spawnRing(sk.snareTrap.pos, sk.snareTrap.radius * 1.9f, 0.34f, {0.82f, 1.0f, 0.98f, 1.0f});
                vfx_.spawnBurst(rng_, sk.snareTrap.pos, 22, 80.f, 260.f, {0.75f, 1.0f, 0.98f, 1.0f}, 40.f);
            }
        }
    }

    if (sk.flurryTimer > 0.0f) {
        sk.flurryTimer -= dt;
        sk.flurryTick -= dt;
        if (sk.flurryTick <= 0.0f && sk.flurryHitsLeft > 0) {
            sk.flurryTick = 0.072f;
            sk.flurryHitsLeft--;
            bool finalHit = (sk.flurryHitsLeft == 0);
            float reach = 140.0f * pd_.skillRangeScale();
            float offset = (sk.flurryHitsLeft % 2 == 0) ? (reach * 0.66f) : 26.0f;
            Vec2 strikePos = sk.flurryOrigin + Vec2{sk.flurryFacing * offset, rng_.range(-14.f, 14.f)};
            static constexpr float kVisualYOff[5] = {-26.f, 8.f, -14.f, 18.f, -4.f};
            int hitIdx = std::clamp(4 - sk.flurryHitsLeft, 0, 4);
            sk.flurryVisuals.push_back({Vec2{strikePos.x, sk.flurryOrigin.y + kVisualYOff[hitIdx]}, 0.0f, finalHit, (sk.flurryHitsLeft % 2 == 0)});
            hero_.anim.triggerSkillPose((sk.flurryHitsLeft % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2, 0.08f);
            Vec2 fxStrikePos{strikePos.x, sk.flurryVisuals.back().pos.y};
            vfx_.spawnAfterimage({fxStrikePos, 0.78f, sk.flurryFacing, {1.0f, 0.55f, 0.32f, 0.80f},
                                  getYimuClipMeta((sk.flurryHitsLeft % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2).startFrame + 1, true});
            audio_.playSfx(SfxId::Slash, 0.0f, finalHit ? 1.0f : 0.72f);
            triggerHaptics(finalHit ? 18 : 9, finalHit ? 195 : (105 + hitIdx * 16));
            vfx_.spawnRing(strikePos, finalHit ? 72.f : 40.f, 0.20f, {1.0f, 0.82f, 0.45f, finalHit ? 0.46f : 0.28f});
            int base = getSkillBaseHitDamage(SkillId::PhantomFlurry);
            int dmg = (finalHit ? base * 2 : base) + pd_.soulSkillBonus(SkillId::PhantomFlurry);
            Rect box{sk.flurryOrigin.x + (sk.flurryFacing > 0 ? -16.f : -(reach - 16.f)), sk.flurryOrigin.y - 46.f, reach, 92.f};
            checkLeverHits(box);
            bool hitAny = false;
            for (auto& e : combat_.enemies) {
                if (e.alive && box.intersects(e.bounds())) { damageEnemy(e, dmg, finalHit, 0, "", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
            }
            if (isCurrentBossActive() && box.intersects(currentBossBounds())) {
                if (damageCurrentBoss(dmg, finalHit, strikePos)) hitAny = true;
            }
            if (hitAny) grantFlowingSilkRefund(2.2f);
        }
    }

    if (sk.mountainWindup > 0.0f) {
        sk.mountainWindup -= dt;
        if (sk.mountainWindup <= 0.0f) {
            sk.mountainSeal.active = true;
            sk.mountainSeal.dir = static_cast<float>(hero_.facing);
            sk.mountainSeal.pos = hero_.pos + Vec2{hero_.facing * 56.0f, 0.0f};
            sk.mountainSeal.timer = sk.mountainSeal.maxTimer = 0.55f;
            sk.mountainHitBoss = false;
            sk.mountainHitEnemyIds.clear();
            audio_.playSfx(SfxId::MountainBreakerQuake);
            triggerHapticPattern(HapticPattern::MountainBreakerQuake);
            camera_.addKick({static_cast<float>(hero_.facing) * 7.5f, 0.0f});
            vfx_.addShake(0.28f, 10.5f);
            time_.requestHitstop(cfg_.hitstopHeavy);
            float sealW = 148.0f * pd_.skillRangeScale();
            sk.aegisVfx.mountainLaunchTimer = 0.34f;
            sk.aegisVfx.mountainLaunchPos = sk.mountainSeal.pos;
            sk.aegisVfx.triggerImpact(sk.mountainSeal.pos, 0.050f, {0.96f, 0.22f, 0.16f, 1.0f});
            vfx_.spawnRing(sk.mountainSeal.pos, 138.0f * pd_.skillRangeScale(), 0.38f, {1.0f, 0.28f, 0.20f, 0.92f});
            vfx_.spawnBurst(rng_, sk.mountainSeal.pos, 18, 120.f, 360.f, {1.0f, 0.88f, 0.40f, 1.0f}, 110.f);
            vfx_.spawnBurst(rng_, sk.mountainSeal.pos, 10, 100.f, 320.f, {0.42f, 1.00f, 0.78f, 1.0f}, 90.f);
            Rect punch{hero_.pos.x + (hero_.facing > 0 ? 0.f : -sealW), hero_.pos.y - 54.f, sealW, 108.f};
            checkLeverHits(punch);
            if (pd_.hasLumenSlam) breakTilesInRect(punch, false, true);
            int dmg = getSkillBaseHitDamage(SkillId::MountainBreaker) + pd_.soulSkillBonus(SkillId::MountainBreaker);
            bool hitAny = false;
            for (auto& e : combat_.enemies) {
                if (e.alive && punch.intersects(e.bounds())) {
                    e.stunTimer = 0.55f;
                    if (!e.indestructible) e.vel = {hero_.facing * 340.0f, -170.0f};
                    damageEnemy(e, dmg, true, 3, "!!", HitTag::Skill | HitTag::BreakShield);
                    sk.mountainHitEnemyIds.push_back(e.id);
                    hitAny = true;
                }
            }
            if (isCurrentBossActive() && punch.intersects(currentBossBounds())) {
                if (damageCurrentBoss(dmg, true, sk.mountainSeal.pos, 3)) {
                    sk.mountainHitBoss = true;
                    hitAny = true;
                }
            }
            if (hitAny) grantFlowingSilkRefund(10.0f);
        }
    }
    if (sk.mountainSeal.active) {
        sk.mountainSeal.timer -= dt;
        sk.mountainSeal.pos.x += sk.mountainSeal.dir * 600.0f * dt;
        float halfR = 48.0f * pd_.skillRangeScale();
        Rect travelBox{sk.mountainSeal.pos.x - halfR, sk.mountainSeal.pos.y - halfR, halfR * 2.0f, halfR * 2.0f};
        checkLeverHits(travelBox);
        if (pd_.hasLumenSlam) breakTilesInRect(travelBox, false, true);
        int dmg = getSkillBaseHitDamage(SkillId::MountainBreaker) + pd_.soulSkillBonus(SkillId::MountainBreaker);
        bool travelHit = false;
        for (auto& e : combat_.enemies) {
            bool alreadyHit = (std::find(sk.mountainHitEnemyIds.begin(), sk.mountainHitEnemyIds.end(), e.id) != sk.mountainHitEnemyIds.end());
            if (!e.alive || alreadyHit) continue;
            if (travelBox.intersects(e.bounds())) {
                e.stunTimer = 0.55f;
                if (!e.indestructible) e.vel = {sk.mountainSeal.dir * 340.0f, -170.0f};
                damageEnemy(e, dmg, true, 3, "!!", HitTag::Skill | HitTag::BreakShield);
                sk.mountainHitEnemyIds.push_back(e.id);
                travelHit = true;
            }
        }
        if (travelHit) grantFlowingSilkRefund(6.0f);
        if (!sk.mountainHitBoss && isCurrentBossActive() && travelBox.intersects(currentBossBounds())) {
            if (damageCurrentBoss(dmg, true, sk.mountainSeal.pos, 3)) {
                sk.mountainHitBoss = true;
                grantFlowingSilkRefund(6.0f);
            }
        }
        if (sk.mountainSeal.timer <= 0.0f) {
            sk.mountainSeal.active = false;
            sk.aegisVfx.mountainEndTimer = 0.30f;
            sk.aegisVfx.mountainEndPos = sk.mountainSeal.pos;
        }
    }

    if (sk.blinkArrow.active) {
        sk.blinkArrow.life -= dt;
        Vec2 prevArrowPos = sk.blinkArrow.pos;
        Vec2 stepDelta = sk.blinkArrow.vel * dt;
        float stepLen = stepDelta.len();
        RaycastHit arrowHit;
        if (stepLen > 1e-4f) {
            arrowHit = physics_.raycast(prevArrowPos, stepDelta / stepLen, stepLen, CollisionLayer::kProjectileSolid);
        }
        sk.blinkArrow.pos = arrowHit.hit ? arrowHit.point : (prevArrowPos + stepDelta);
        if (rng_.next01() < 0.7f) {
            vfx_.spawnParticle(sk.blinkArrow.pos, {-sk.blinkArrow.vel.x * 0.12f, rng_.range(-20.f, 20.f)}, 3.0f, 0.22f, {0.55f, 0.94f, 1.0f, 0.92f}, 0.f);
        }
        bool outOfRoom = (sk.blinkArrow.pos.x < kTileSize * 0.6f || sk.blinkArrow.pos.x > room_.widthPx() - kTileSize * 0.6f ||
                          sk.blinkArrow.pos.y < kTileSize * 0.6f || sk.blinkArrow.pos.y > room_.heightPx() - kTileSize * 0.6f);
        if (sk.blinkArrow.life <= 0.0f || outOfRoom || arrowHit.hit) {
            sk.blinkArrow.active = false;
            vfx_.spawnBurst(rng_, sk.blinkArrow.pos, 10, 50.f, 150.f, {0.55f, 0.94f, 1.0f, 0.9f}, 0.f);
        }
    }

    for (auto& sb : sk.starfallBeams) {
        if (!sb.struck) {
            if (sb.targetBoss && isCurrentBossActive()) {
                sb.pos.x = lerpf(sb.pos.x, currentBossPos().x, std::min(1.0f, dt * 14.0f));
                sb.pos.y = currentBossPos().y;
            } else if (sb.targetEnemyId > 0) {
                for (const auto& e : combat_.enemies) {
                    if (e.alive && e.id == sb.targetEnemyId) {
                        sb.pos.x = lerpf(sb.pos.x, e.pos.x, std::min(1.0f, dt * 14.0f));
                        sb.pos.y = e.pos.y;
                        break;
                    }
                }
            }
            sb.delay -= dt;
            if (sb.delay <= 0.0f) {
                sb.struck = true;
                sk.astralVfx.fieryHits.push_back({sb.pos + Vec2{0.0f, 8.0f}, 0.0f});
                sk.astralVfx.triggerFlare(sb.pos, 0.07f, {1.0f, 0.88f, 0.52f, 1.0f});
                audio_.playSfx(SfxId::StarfallNovaImpact, 0.0f, 0.68f);
                triggerHaptics(13, 135);
                vfx_.spawnRing(sb.pos, 72.0f * pd_.skillRangeScale(), 0.28f, {1.0f, 0.90f, 0.45f, 0.95f});
                vfx_.spawnBurst(rng_, sb.pos, 14, 70.f, 240.f, {1.0f, 0.72f, 0.26f, 1.0f}, 90.f);
                float hw = 42.0f * pd_.skillRangeScale();
                Rect bBox{sb.pos.x - hw, sb.pos.y - 260.f, hw * 2.0f, 300.f};
                int dmg = getSkillBaseHitDamage(SkillId::StarfallNova) + pd_.soulSkillBonus(SkillId::StarfallNova);
                bool hitAny = false;
                for (auto& e : combat_.enemies) {
                    if (e.alive && bBox.intersects(e.bounds())) { damageEnemy(e, dmg, true, 0, "", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
                }
                if (isCurrentBossActive() && bBox.intersects(currentBossBounds())) {
                    if (damageCurrentBoss(dmg, false, sb.pos)) hitAny = true;
                }
                if (hitAny) grantFlowingSilkRefund(2.5f);
            }
        } else {
            sb.flash -= dt;
        }
    }
    sk.starfallBeams.erase(std::remove_if(sk.starfallBeams.begin(), sk.starfallBeams.end(),
        [](const StarfallBeam& b) { return b.struck && b.flash <= 0.0f; }), sk.starfallBeams.end());

    if (sk.threadStormTimer > 0.0f) {
        sk.threadStormTimer -= dt;
        sk.threadStormTick -= dt;
        float rad = 120.0f * pd_.skillRangeScale();
        for (auto& proj : combat_.projectiles) {
            if (proj.alive && !proj.fromPlayer && (proj.pos - hero_.pos).len() < rad) {
                proj.alive = false;
                vfx_.spawnBurst(rng_, proj.pos, 6, 40.f, 140.f, {0.85f, 1.0f, 1.0f, 1.0f}, 0.f);
            }
        }
        if (sk.threadStormTick <= 0.0f) {
            sk.threadStormTick = 0.12f;
            int dmg = getSkillBaseHitDamage(SkillId::ThreadStorm) + pd_.soulSkillBonus(SkillId::ThreadStorm);
            Rect box{hero_.pos.x - rad, hero_.pos.y - rad, rad * 2.f, rad * 2.f};
            checkLeverHits(box);
            bool hitAny = false;
            for (auto& e : combat_.enemies) {
                if (e.alive && box.intersects(e.bounds())) { damageEnemy(e, dmg, dmg > 1, 0, "", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
            }
            if (isCurrentBossActive() && box.intersects(currentBossBounds())) {
                if (damageCurrentBoss(dmg, false, hero_.pos)) hitAny = true;
            }
            if (hitAny) {
                grantFlowingSilkRefund(2.5f);
                triggerHaptics(8, 95);
            }
        }
    }

    for (auto& sc : sk.silkCuts) {
        if (!sc.detonated) {
            sc.delay -= dt;
            if (sc.delay <= 0.0f) {
                sc.detonated = true;
                sc.fxFlash = 0.30f;
                int dmg = getSkillBaseHitDamage(SkillId::CrossStitch) + pd_.soulSkillBonus(SkillId::CrossStitch);
                float cs = pd_.skillRangeScale();
                Rect cutBox{std::min(sc.a.x, sc.b.x) - 18.f * cs, std::min(sc.a.y, sc.b.y) - 24.f * cs,
                            std::fabs(sc.b.x - sc.a.x) + 36.f * cs, std::fabs(sc.b.y - sc.a.y) + 48.f * cs};
                audio_.playSfx(SfxId::CrossStitchCut, 0.0f, 0.85f);
                triggerHaptics(10, 115);
                bool hitAny = false;
                for (auto& e : combat_.enemies) {
                    if (e.alive && cutBox.intersects(e.bounds())) { damageEnemy(e, dmg, true, 0, "", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
                }
                if (isCurrentBossActive() && cutBox.intersects(currentBossBounds())) {
                    if (damageCurrentBoss(dmg, false, (sc.a + sc.b) * 0.5f)) hitAny = true;
                }
                if (hitAny) grantFlowingSilkRefund(3.0f);
            }
        } else {
            sc.fxFlash = std::max(0.0f, sc.fxFlash - dt);
        }
    }
    sk.silkCuts.erase(std::remove_if(sk.silkCuts.begin(), sk.silkCuts.end(),
        [](const SilkCut& s) { return s.detonated && s.fxFlash <= 0.0f; }), sk.silkCuts.end());

    if (sk.sentryTimer > 0.0f) {
        sk.sentryTimer -= dt;
        Vec2 want = hero_.pos + Vec2{-hero_.facing * 28.0f, -36.0f + std::sin(time_.globalTime() * 5.0f) * 7.0f};
        sk.sentryPos.x = lerpf(sk.sentryPos.x, want.x, std::min(1.0f, dt * 7.0f));
        sk.sentryPos.y = lerpf(sk.sentryPos.y, want.y, std::min(1.0f, dt * 7.0f));
        sk.sentryFireCd -= dt;
        if (sk.sentryFireCd <= 0.0f) {
            Vec2 target{0.0f, 0.0f};
            bool hasT = false;
            float bestD = 420.0f * pd_.skillRangeScale();
            if (isCurrentBossActive()) { target = currentBossPos(); hasT = true; bestD = (target - sk.sentryPos).len(); }
            for (const auto& e : combat_.enemies) {
                if (!e.alive) continue;
                float d = (e.pos - sk.sentryPos).len();
                if (d < bestD) { bestD = d; target = e.pos; hasT = true; }
            }
            if (hasT) {
                sk.sentryFireCd = 0.50f;
                Projectile p;
                p.pos = sk.sentryPos;
                p.vel = (target - sk.sentryPos).normalized() * 540.0f;
                p.radius = 6.5f * pd_.skillRangeScale(); p.life = 1.6f; p.parryable = false; p.fromPlayer = true;
                p.homing = true;
                p.damage = getSkillBaseHitDamage(SkillId::SpiritSentry) + pd_.soulSkillBonus(SkillId::SpiritSentry);
                p.refundGiven = 4.0f;
                p.color = {0.34f, 0.92f, 1.0f, 1.0f};
                combat_.projectiles.push_back(p);
                sk.astralVfx.sentryShotFlashTimer = 0.16f;
                audio_.playSfx(SfxId::SpiritSentryShot, 0.0f, 0.62f);
            }
        }
    }
}

void Game::updateProjectiles(float dt) {
    Rect pr = hero_.bounds();
    for (auto& proj : combat_.projectiles) {
        if (!proj.alive) continue;
        if (!proj.fromPlayer && room_.bossKind == 3 && proj.parryable) {
            Vec2 toP = (hero_.pos - proj.pos).normalized();
            proj.vel = (proj.vel + toP * (260.0f * dt)).normalized() * 245.0f;
        }
        if (proj.fromPlayer && proj.homing) {
            Vec2 target{0.0f, 0.0f}; bool hasT = false; float bestD = 380.0f;
            if (isCurrentBossActive()) { target = currentBossPos(); hasT = true; bestD = (target - proj.pos).len(); }
            for (const auto& e : combat_.enemies) {
                if (!e.alive) continue;
                float d = (e.pos - proj.pos).len();
                if (d < bestD) { bestD = d; target = e.pos; hasT = true; }
            }
            if (hasT) {
                float spd = proj.vel.len();
                proj.vel = (proj.vel + (target - proj.pos).normalized() * (980.0f * dt)).normalized() * spd;
            }
        }

        Vec2 prevPos = proj.pos;
        Vec2 stepDelta = proj.vel * dt;
        float stepLen = stepDelta.len();
        proj.life -= dt;
        if (proj.hitCooldown > 0.0f) proj.hitCooldown = std::max(0.0f, proj.hitCooldown - dt);
        if (proj.life <= 0.0f) { proj.alive = false; continue; }

        RaycastHit wallHit;
        if (stepLen > 1e-4f) {
            wallHit = physics_.raycast(prevPos, stepDelta / stepLen, stepLen, CollisionLayer::kProjectileSolid);
        }
        proj.pos = wallHit.hit ? wallHit.point : (prevPos + stepDelta);

        if (proj.piercing && rng_.next01() < 0.7f) {
            vfx_.spawnParticle(proj.pos + Vec2{rng_.range(-8.f, 8.f), rng_.range(-12.f, 12.f)},
                               {-proj.vel.x * 0.15f, rng_.range(-30.f, 30.f)}, rng_.range(2.5f, 5.0f), 0.22f, proj.color, 0.0f);
        }

        if (proj.pos.x < 0.0f || proj.pos.x > room_.widthPx() || proj.pos.y < 0.0f || proj.pos.y > room_.heightPx()) {
            proj.alive = false;
            continue;
        }
        if (wallHit.hit) {
            if (pd_.hasLumenSlam && proj.fromPlayer && proj.piercing &&
                (wallHit.layer & CollisionLayer::BreakableWall) != 0u && wallHit.tileX >= 0) {
                breakTileGroup(room_.breakableGroupAt(wallHit.tileX, wallHit.tileY));
                proj.pos = prevPos + stepDelta;
            } else {
                proj.alive = false;
                vfx_.spawnBurst(rng_, proj.pos, 8, 50.f, 160.f, proj.color, 80.f);
                continue;
            }
        }

        if (proj.fromPlayer) {
            checkLeverHits({proj.pos.x - proj.radius, proj.pos.y - proj.radius, proj.radius * 2.f, proj.radius * 2.f});
            bool isHeavyReflect = proj.isReflected;
            uint32_t projTags = HitTag::Skill | HitTag::BreakShield | HitTag::SelfDedup | (isHeavyReflect ? HitTag::ParryReflect : 0u);
            for (auto& e : combat_.enemies) {
                if (!e.alive) continue;
                bool alreadyHitThisEnemy = (proj.piercing &&
                    std::find(proj.hitEnemyIds.begin(), proj.hitEnemyIds.end(), e.id) != proj.hitEnemyIds.end());
                if (circleIntersectsRect(proj.pos, proj.radius, e.bounds()) && !alreadyHitThisEnemy && (proj.piercing || proj.hitCooldown <= 0.0f)) {
                    if (!e.indestructible) e.vel.x = (proj.vel.x >= 0.f ? 1.f : -1.f) * 200.0f;
                    damageEnemy(e, proj.damage, proj.damage >= 2, 0, "", projTags);
                    if (!isHeavyReflect) {
                        float give = std::min(std::max(0.0f, 4.0f - proj.refundGiven), proj.piercing ? 4.0f : 2.0f);
                        proj.refundGiven += give;
                        grantFlowingSilkRefund(give);
                    }
                    if (!proj.piercing) {
                        if (proj.homing) {
                            combat_.skills.astralVfx.fieryHits.push_back({proj.pos, 0.0f});
                            vfx_.spawnBurst(rng_, proj.pos, 10, 60.f, 190.f, {1.0f, 0.56f, 0.18f, 1.0f}, 140.f);
                        }
                        proj.alive = false;
                    }
                    else proj.hitEnemyIds.push_back(e.id);
                    audio_.playSfx(SfxId::Hit, 0.0f, 0.7f);
                    if (!proj.alive) break;
                }
            }
            if (proj.alive && proj.hitCooldown <= 0.0f && isCurrentBossActive() && circleIntersectsRect(proj.pos, proj.radius, currentBossBounds())) {
                bool dealt = damageCurrentBoss(proj.damage, isHeavyReflect, proj.pos, 0, false, false, true);
                if (dealt) {
                    if (!proj.piercing) {
                        if (proj.homing) {
                            combat_.skills.astralVfx.fieryHits.push_back({proj.pos, 0.0f});
                            vfx_.spawnBurst(rng_, proj.pos, 10, 60.f, 190.f, {1.0f, 0.56f, 0.18f, 1.0f}, 140.f);
                        }
                        proj.alive = false;
                    } else proj.hitCooldown = 0.35f;
                    if (!isHeavyReflect) {
                        float give = std::min(std::max(0.0f, 4.0f - proj.refundGiven), proj.piercing ? 4.0f : 2.0f);
                        proj.refundGiven += give;
                        grantFlowingSilkRefund(give);
                    }
                    audio_.playSfx(isHeavyReflect ? SfxId::Parry : SfxId::Hit);
                    time_.requestHitstop(isHeavyReflect ? cfg_.hitstopHeavy : cfg_.hitstopLight * 0.5f);
                    vfx_.addShake(0.16f, isHeavyReflect ? 9.5f : 4.5f);
                    triggerHaptics(isHeavyReflect ? 80 : 25, isHeavyReflect ? 220 : 130);
                }
            }
        } else if (!hero_.bash.aiming) {
            if (hero_.butterfly.active && hero_.butterfly.spawnGrace <= 0.0f &&
                circleIntersectsRect(proj.pos, proj.radius, hero_.butterfly.bounds())) {
                proj.alive = false;
                vfx_.spawnBurst(rng_, proj.pos, 10, 50.f, 170.f, {1.0f, 0.36f, 0.28f, 1.0f}, 0.f);
                disconnectButterfly(ButterflyBreakReason::ButterflyHurt);
                continue;
            }
            if (circleIntersectsRect(proj.pos, proj.radius, pr)) {
                if (tryParryIncoming(proj.pos, false, &proj)) continue;
                if (hero_.dashTimer > 0.0f) {
                    if (!hero_.dashDodged) {
                        hero_.dashDodged = true; hero_.soul = std::min(pd_.maxSoul(), hero_.soul + 20.0f);
                        audio_.playSfx(SfxId::PerfectDodge); vfx_.spawnRing(hero_.pos, 54.0f, 0.25f, {0.65f, 0.48f, 1.0f, 0.95f});
                    }
                } else { proj.alive = false; hurtPlayer(1, proj.pos); }
            }
        }
    }
    if (!hero_.bash.aiming) {
        combat_.projectiles.erase(std::remove_if(combat_.projectiles.begin(), combat_.projectiles.end(),
            [](const Projectile& p) { return !p.alive; }), combat_.projectiles.end());
    }
}

} // namespace gd
