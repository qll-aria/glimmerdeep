#include "game.h"
#include <algorithm>
#include <cmath>

namespace gd {

namespace {
Rect tileSpikeBox(int tx, int ty, TileType t) {
    return {tx * kTileSize + 5.0f, ty * kTileSize + (t == TileType::SpikeUp ? 12.0f : 2.0f),
            kTileSize - 10.0f, kTileSize - 14.0f};
}
} // namespace

// =========================================================================
// MAIN PLAYING LOOP (Silksong-Grade Subsystem Orchestration)
// =========================================================================

void Game::updatePlaying(float dt) {
    // Open Save-Shrine-Only Loadout Station ONLY via physical D-Pad Up on ground (zero stick misclick!)
    if (!hero_.butterfly.active && hero_.onGround && isNearShrine() && input_.pressed(Action::DpadUp)) {
        enterOverlay(GameMode::ShrineMenu);
        ui_.shrineTab = 0;
        ui_.shrineCursor = static_cast<int>(pd_.curStyle);
        hero_.hp = pd_.effectiveMaxHp();
        hero_.soul = pd_.maxSoul();
        hero_.reviveAvailable = true;
        int newlyMapped = pd_.trialMode ? 0 : pd_.flushMapAtShrine();
        if (newlyMapped > 0) {
            events_.emit({EventKind::MapCartographyUpdated, hero_.pos, {0.f, 0.f}, newlyMapped, false, pd_.curRoomId});
        }
        audio_.playSfx(SfxId::ShrineSave);
        vfx_.spawnRing(hero_.pos, 92.0f, 0.42f, {0.42f, 1.0f, 0.94f, 1.0f});
        writeSaveFile();
        return;
    }

    if (input_.pressed(Action::Pause)) {
        enterOverlay(GameMode::Paused);
        if (hero_.bash.aiming) hero_.transitionTo(HeroStateId::Locomotion);
        if (hero_.butterfly.active) disconnectButterfly(ButterflyBreakReason::Manual);
        audio_.playSfx(SfxId::MenuSelect);
        return;
    }
    if (input_.pressed(Action::Map) && !pd_.trialMode) {
        enterOverlay(GameMode::FullMap);
        if (hero_.bash.aiming) hero_.transitionTo(HeroStateId::Locomotion);
        audio_.playSfx(SfxId::MenuMove);
        return;
    }

    if (pd_.trialMode) {
        hero_.soul = std::min(pd_.maxSoul(), hero_.soul + 22.0f * dt);
        if (combat_.dummy.idleTimer > 0.0f) {
            combat_.dummy.idleTimer -= dt;
            combat_.dummy.activeTime += dt;
        }
    } else {
        pd_.runTimer += dt;
    }
    if (pantheon_.active) pantheon_.timer += dt;

    // Silksong Freeze-Frame / Hitstop
    if (time_.consumeHitstop(dt)) {
        updateEffects(dt * 0.25f);
        return;
    }

    // State: Ori 360 Slow-Mo Bash Aiming
    if (hero_.state == HeroStateId::BashAim || hero_.bash.aiming) {
        updateBashAiming(dt);
        float slowDt = dt * 0.07f;
        physics_.stepDynamicSolids(slowDt, [this](const std::string& f) { return pd_.hasWorldFlag(f); });
        updateEnemies(slowDt);
        updateProjectiles(slowDt);
        if (isCurrentRoomBossAlive()) {
            BossCallbacks cb{bossPlaySfx, bossHaptics, bossShake, bossSpawnParticle, bossSpawnRing, bossSpawnProjectile, this};
            activeBoss_->update(slowDt, hero_.pos, physics_, cb);
        }
        updateEffects(dt * 0.35f);
        return;
    }

    physics_.stepDynamicSolids(dt, [this](const std::string& f) { return pd_.hasWorldFlag(f); });
    syncArenaPhysicsBlockers();
    for (auto& lv : room_.levers) {
        if (lv.flashTimer > 0.0f) lv.flashTimer = std::max(0.0f, lv.flashTimer - dt);
    }

    // State: Nine Sols Spirit Butterfly Drone
    if (hero_.state == HeroStateId::Butterfly || hero_.butterfly.active) {
        hero_.anim.tickIdleOnly(dt, true);
        updateButterfly(dt);
        updateEnemies(dt);
        updateProjectiles(dt);
        if (hero_.pendingRespawn) { respawnAtShrine(true); return; }
        updateEffects(dt);
        return;
    }

    // Core Hero Hierarchical State Machine
    updateHeroHsm(dt);
    if (hero_.pendingRespawn) { respawnAtShrine(true); return; }

    {
        HeroAnimInput animIn;
        animIn.inShrineMenu = false;
        animIn.onGround = hero_.onGround;
        animIn.wallSliding = hero_.isWallSliding;
        animIn.facing = hero_.facing;
        animIn.vx = hero_.vel.x;
        animIn.vy = hero_.vel.y;
        animIn.runRefSpeed = cfg_.runSpeed * pd_.moveSpeedMult(hero_.skySpeedTimer);
        animIn.slamming = hero_.slamming;
        animIn.harpoonThrowing = (hero_.harpoon.stage == HarpoonState::Extending);
        animIn.harpoonZipping = (hero_.harpoon.stage == HarpoonState::Zipping);
        animIn.dashing = (hero_.dashTimer > 0.0f);
        animIn.sprinting = hero_.sprinting;
        animIn.healing = (hero_.healHoldTimer > 0.01f);
        animIn.parrying = (combat_.skills.parryWindow > 0.0f);
        animIn.slashActive = hero_.slashActive;
        animIn.slashDirY = hero_.slash.dirY;
        animIn.slashComboStep = hero_.slash.comboStep;
        animIn.slashSeq = hero_.slashSeq;
        hero_.anim.update(dt, animIn);
    }

    updateSpecialEffects(dt);
    updateBattleArenas(dt);
    updateEnemies(dt);
    if (hero_.pendingRespawn) { respawnAtShrine(true); return; }
    updateProjectiles(dt);
    if (hero_.pendingRespawn) { respawnAtShrine(true); return; }

    // Unified Polymorphic IBoss Update
    if (isCurrentRoomBossAlive()) {
        BossCallbacks cb{bossPlaySfx, bossHaptics, bossShake, bossSpawnParticle, bossSpawnRing, bossSpawnProjectile, this};
        Rect pr = hero_.bounds();

        auto handleBossThreat = [&](Vec2 hazPos, bool allowSharpShadow, int bossDmg) {
            if (hero_.pendingRespawn || isCurrentBossDying()) return;
            if (tryParryIncoming(hazPos, true, nullptr)) return;
            if (hero_.dashTimer > 0.0f) {
                if (!hero_.dashDodged) {
                    hero_.dashDodged = true;
                    hero_.soul = std::min(pd_.maxSoul(), hero_.soul + 20.0f * pd_.soulGainMult());
                    audio_.playSfx(SfxId::PerfectDodge);
                    triggerHaptics(28, 140);
                    vfx_.spawnRing(hero_.pos, 60.0f, 0.26f, {0.65f, 0.48f, 1.0f, 0.95f});
                    if (allowSharpShadow && pd_.hasJade(JadeId::SharpShadow)) {
                        damageCurrentBoss(2, false, hero_.pos);
                        time_.requestHitstop(cfg_.hitstopLight);
                    }
                }
            } else {
                hurtPlayer(bossDmg, hazPos);
            }
        };

        if (!activeBoss_->isActive() && activeBoss_->shouldWakeUp(hero_.pos, room_.rows, pantheon_.active)) {
            activeBoss_->wakeUp(cb);
            audio_.setMood(activeBoss_->battleMusicMood());
        }
        activeBoss_->update(dt, hero_.pos, physics_, cb);
        if (activeBoss_->isDying()) {
            for (auto& proj : combat_.projectiles) if (!proj.fromPlayer) proj.alive = false;
            hero_.invulnTimer = std::max(hero_.invulnTimer, 0.30f);
        }
        Vec2 hazPos{0.0f, 0.0f};
        int bDmg = 1;
        bool allowShadow = false;
        if (activeBoss_->checkPlayerHit(pr, hazPos, bDmg, allowShadow)) {
            handleBossThreat(hazPos, allowShadow, bDmg);
        }
        if (activeBoss_->isDefeated()) { onCurrentBossDefeated(); return; }
    }

    if (hero_.pendingRespawn) { respawnAtShrine(true); return; }
    updateEffects(dt);
    checkRoomExits();
    if (hero_.pendingRespawn) { respawnAtShrine(true); return; }

    // Silksong CameraController + CameraLockArea framing
    CameraInput camIn;
    camIn.playerPos = hero_.pos;
    camIn.playerVel = hero_.vel;
    camIn.facing = hero_.facing;
    camIn.onGround = hero_.onGround;
    camIn.sprinting = hero_.sprinting;
    camIn.dashing = (hero_.dashTimer > 0.0f);
    camIn.lookX = input_.rightX();
    camIn.lookY = input_.rightY();
    camIn.busy = (hero_.state == HeroStateId::BindHeal || hero_.state == HeroStateId::Slam ||
                  hero_.state == HeroStateId::BashAim || hero_.state == HeroStateId::HarpoonExtend ||
                  hero_.state == HeroStateId::HarpoonZip);
    camIn.bossActive = isCurrentBossActive();
    if (camIn.bossActive) camIn.bossPos = currentBossPos();
    camIn.roomW = room_.widthPx();
    camIn.roomH = room_.heightPx();
    for (const auto& lock : room_.camLocks) {
        if (hero_.bounds().intersects(lock.bounds)) {
            camIn.hasLockRect = true;
            camIn.lockRect = lock.bounds;
            break;
        }
    }
    camPos_ = camera_.updatePlaying(dt, camIn);
}

// =========================================================================
// FORMAL HERO HSM DISPATCHER (Locomotion / Dash / Harpoon / Slam / BindHeal)
// =========================================================================

void Game::updateHeroHsm(float dt) {
    hero_.isWallSliding = false;
    if (hero_.invulnTimer > 0.0f)    hero_.invulnTimer = std::max(0.0f, hero_.invulnTimer - dt);
    if (hero_.hurtBlinkTimer > 0.0f) hero_.hurtBlinkTimer = std::max(0.0f, hero_.hurtBlinkTimer - dt);
    if (hero_.dashCooldown > 0.0f)   hero_.dashCooldown = std::max(0.0f, hero_.dashCooldown - dt);
    if (hero_.dashArcTimer > 0.0f)   hero_.dashArcTimer = std::max(0.0f, hero_.dashArcTimer - dt);
    if (hero_.dashSlashWindow > 0.0f) hero_.dashSlashWindow = std::max(0.0f, hero_.dashSlashWindow - dt);
    if (hero_.slashCooldown > 0.0f)  hero_.slashCooldown = std::max(0.0f, hero_.slashCooldown - dt);
    if (hero_.comboResetTimer > 0.0f) {
        hero_.comboResetTimer -= dt;
        if (hero_.comboResetTimer <= 0.0f) hero_.comboStep = 0;
    }
    for (int i = 0; i < 3; ++i) {
        if (combat_.skills.slotCooldown[i] > 0.0f) {
            combat_.skills.slotCooldown[i] = std::max(0.0f, combat_.skills.slotCooldown[i] - dt);
        }
    }
    if (hero_.bash.flyTimer > 0.0f) hero_.bash.flyTimer = std::max(0.0f, hero_.bash.flyTimer - dt);
    if (hero_.wallJumpLock > 0.0f)  hero_.wallJumpLock = std::max(0.0f, hero_.wallJumpLock - dt);

    hero_.scaleX = lerpf(hero_.scaleX, 1.0f, std::min(1.0f, dt * 16.0f));
    hero_.scaleY = lerpf(hero_.scaleY, 1.0f, std::min(1.0f, dt * 16.0f));

    if (input_.pressed(Action::Jump)) hero_.jumpBufferTimer = cfg_.jumpBuffer;
    else if (hero_.jumpBufferTimer > 0.0f) hero_.jumpBufferTimer = std::max(0.0f, hero_.jumpBufferTimer - dt);

    if (hero_.onGround) {
        hero_.coyoteTimer = cfg_.coyoteTime;
        hero_.canAirDash = true;
        hero_.canDoubleJump = true;
        hero_.inDoubleJump = false;
        hero_.wallCoyoteTimer = 0.0f;
        hero_.wallCoyoteDir = 0;
    } else {
        if (hero_.vel.y >= 0.0f) hero_.inDoubleJump = false;
        if (hero_.coyoteTimer > 0.0f) hero_.coyoteTimer = std::max(0.0f, hero_.coyoteTimer - dt);
        if (hero_.wallDir != 0) {
            hero_.wallCoyoteTimer = 0.105f;
            hero_.wallCoyoteDir = hero_.wallDir;
        } else if (hero_.wallCoyoteTimer > 0.0f) {
            hero_.wallCoyoteTimer = std::max(0.0f, hero_.wallCoyoteTimer - dt);
        }
    }

    // L2: Summon Spirit Butterfly (Nine Sols Mystic Nymph)
    if (input_.pressed(Action::Butterfly) && !isCurrentBossActive() && !combat_.hasActiveArena()) {
        toggleButterfly();
        return;
    }

    // Dispatch strictly by formal HeroStateId!
    switch (hero_.state) {
        case HeroStateId::HarpoonExtend:
        case HeroStateId::HarpoonZip:
            updateHarpoon(dt);
            return;
        case HeroStateId::Slam:
            stepHeroSlam(dt);
            return;
        case HeroStateId::Dash:
            stepHeroDash(dt);
            return;
        case HeroStateId::BindHeal:
            stepHeroBindHeal(dt);
            return;
        default:
            stepHeroLocomotion(dt);
            return;
    }
}

void Game::stepHeroSlam(float dt) {
    if (hero_.slamWindup > 0.0f) {
        hero_.slamWindup -= dt;
        hero_.vel = {0.0f, -20.0f};
    } else {
        hero_.vel = {0.0f, cfg_.slamSpeed};
        if (rng_.next01() < 0.7f) {
            Color trailCol = (rng_.next01() < 0.5f) ? Color{0.96f, 0.28f, 0.20f, 0.92f} : Color{0.42f, 1.00f, 0.78f, 0.90f};
            vfx_.spawnParticle(hero_.pos + Vec2{rng_.range(-10.f, 10.f), -10.f}, {0.f, -135.f}, 4.5f, 0.24f, trailCol, 0.0f);
        }
    }
    moveAndCollidePlayer(dt);
    if (hero_.onGround) {
        hero_.transitionTo(HeroStateId::Locomotion);
        hero_.scaleX = 1.45f; hero_.scaleY = 0.62f;
        vfx_.addShake(0.25f, 10.5f);
        time_.requestHitstop(cfg_.hitstopHeavy);
        camera_.addKick({0.0f, 8.5f});
        soulVessel_.addImpulse(0.0f, 3.2f);
        audio_.playSfx(SfxId::SlamImpact); triggerHapticPattern(HapticPattern::LumenSlamImpact);
        Vec2 impPt{hero_.pos.x, hero_.pos.y + HeroState::kHeight * 0.5f};
        combat_.skills.aegisVfx.slamAirImpactTimer = 0.56f;
        combat_.skills.aegisVfx.slamAirImpactPos = impPt;
        combat_.skills.aegisVfx.triggerImpact(impPt - Vec2{0.0f, 12.0f}, 0.055f, {1.00f, 0.42f, 0.18f, 1.0f});
        vfx_.spawnRing(impPt, 145.0f, 0.42f, {0.42f, 1.00f, 0.78f, 0.95f});
        vfx_.spawnBurst(rng_, {hero_.pos.x, hero_.pos.y + HeroState::kHeight * 0.45f}, 14, 110.f, 340.f, {1.0f, 0.84f, 0.36f, 1.0f}, 380.f);
        vfx_.spawnBurst(rng_, {hero_.pos.x, hero_.pos.y + HeroState::kHeight * 0.45f}, 10, 95.f, 300.f, {0.96f, 0.24f, 0.18f, 1.0f}, 360.f);
        breakTilesInRect({hero_.pos.x - 56.0f, hero_.pos.y - 18.0f, 112.0f, 64.0f},
                         hero_.slamCanBreakFloor && pd_.hasLumenSlam, pd_.hasLumenSlam);
        hero_.slamCanBreakFloor = false;
        float rs = pd_.skillRangeScale();
        Rect blastBox{hero_.pos.x - 110.0f * rs, hero_.pos.y - 56.0f * rs, 220.0f * rs, 88.0f * rs};
        checkLeverHits(blastBox);
        int airDmg = getSkillBaseHitDamage(SkillId::LumenSlam) + 2 + pd_.soulSkillBonus(SkillId::LumenSlam);
        bool hitAny = false;
        for (auto& e : combat_.enemies) {
            if (e.alive && blastBox.intersects(e.bounds())) {
                if (!e.indestructible) e.vel = {(e.pos.x >= hero_.pos.x ? 1.f : -1.f) * 240.f, -210.f};
                damageEnemy(e, airDmg, true, 1, "", HitTag::Skill | HitTag::BreakShield);
                hitAny = true;
            }
        }
        if (isCurrentBossActive() && blastBox.intersects(currentBossBounds())) {
            if (damageCurrentBoss(airDmg, true, hero_.pos, 1)) hitAny = true;
        }
        if (hitAny) grantFlowingSilkRefund(8.0f);
    }
}

void Game::stepHeroDash(float dt) {
    hero_.dashTimer -= dt;
    float spdMult = pd_.hasJade(JadeId::SharpShadow) ? 1.20f : 1.0f;
    hero_.vel = {static_cast<float>(hero_.dashDir) * cfg_.dashSpeed * spdMult, 0.0f};
    Color ghostCol = pd_.hasJade(JadeId::SharpShadow) ? Color{0.78f, 0.36f, 1.0f, 0.72f} : Color{1.0f, 0.46f, 0.26f, 0.68f};
    if (static_cast<int>(hero_.dashTimer * 120.0f) % 4 == 0) {
        vfx_.spawnAfterimage({hero_.pos, 0.66f, hero_.facing, ghostCol, hero_.anim.currentFrameIndex(), hero_.anim.alignFeetToGround()});
    }
    if (pd_.curStyle == StyleId::Silk && hero_.dashTimer < cfg_.dashDuration * 0.55f && input_.pressed(Action::Slash)) {
        hero_.transitionTo(HeroStateId::Locomotion);
        hero_.dashArcTimer = 0.0f;
        hero_.dashSlashWindow = 0.15f;
        performSlash();
        return;
    }
    float prevX = hero_.pos.x;
    moveAndCollidePlayer(dt);
    // Mid-air wall impact cancels remaining dash immediately into clean Wall-Slide
    if (!hero_.onGround && std::fabs(hero_.pos.x - prevX) < 0.5f && hero_.wallDir == hero_.dashDir) {
        hero_.transitionTo(HeroStateId::Locomotion);
        hero_.dashArcTimer = 0.0f;
        hero_.sprinting = false;
        hero_.vel = {0.0f, 14.0f};
        hero_.canAirDash = true;
        return;
    }
    if (hero_.dashTimer <= 0.0f) {
        hero_.transitionTo(HeroStateId::Locomotion);
        // LOCKED RP6 FEEL: Ground/Air hold-R2 flows straight into 1.30x Swift-Step sprint!
        hero_.sprinting = (pd_.hasAirDash && input_.held(Action::Dash) &&
                           std::fabs(input_.moveX()) > 0.15f && !input_.held(Action::Down));
        if (hero_.sprinting) {
            hero_.vel.x = hero_.dashDir * cfg_.runSpeed * 1.30f;
        } else if (!hero_.onGround) {
            hero_.vel.x = hero_.dashDir * cfg_.runSpeed * 1.15f;
            hero_.dashArcTimer = 0.14f;
        } else {
            hero_.vel.x *= 0.45f;
        }
        hero_.dashSlashWindow = 0.14f;
    }
}

void Game::stepHeroBindHeal(float dt) {
    bool allowAirBind = (pd_.curStyle == StyleId::Silk);
    bool dashCancelHeal = (pd_.hasAirDash && input_.pressed(Action::Dash) && hero_.dashCooldown <= 0.0f && (hero_.onGround || hero_.canAirDash));
    bool canHealNow = (hero_.soul >= 33.0f && hero_.hp < pd_.effectiveMaxHp() && (hero_.onGround || allowAirBind));
    if (!input_.held(Action::Heal) || !canHealNow || dashCancelHeal) {
        hero_.transitionTo(HeroStateId::Locomotion);
        if (dashCancelHeal) stepHeroLocomotion(dt);
        return;
    }

    float bindNeed = pd_.hasJade(JadeId::QuickBind) ? 0.30f : 0.48f;
    if (hero_.healHoldTimer <= 0.0001f) {
        hero_.healTickTimer = 0.0f;
        audio_.playSfx(SfxId::HealTick, 0.0f, 0.78f);
        triggerHapticPattern(HapticPattern::HealPulse);
    }
    hero_.healHoldTimer += dt;
    hero_.healTickTimer += dt;
    if (hero_.healTickTimer >= 0.16f) {
        hero_.healTickTimer = 0.0f;
        audio_.playSfx(SfxId::HealTick, 0.0f, 0.88f);
        triggerHapticPattern(HapticPattern::HealPulse);
    }
    hero_.airBinding = !hero_.onGround;
    if (hero_.airBinding) {
        hero_.vel.x *= 0.86f;
        hero_.vel.y = std::sin(time_.globalTime() * 18.0f) * 14.0f;
    } else {
        hero_.vel.x = approach(hero_.vel.x, 0.0f, cfg_.groundDecel * dt);
        hero_.vel.y = std::min(cfg_.maxFallSpeed, hero_.vel.y + cfg_.gravity * dt);
    }

    if (rng_.next01() < 0.56f) {
        float a = rng_.range(0.0f, kTwoPi), dist = rng_.range(32.0f, 60.0f);
        Vec2 sp = hero_.pos + Vec2{std::cos(a) * dist, std::sin(a) * dist};
        vfx_.spawnParticle(sp, (hero_.pos - sp) * 3.4f, 3.0f, 0.28f, {0.70f, 1.0f, 0.96f, 0.95f}, 0.0f);
    }
    if (hero_.healHoldTimer >= bindNeed) {
        bool wasAir = hero_.airBinding;
        hero_.transitionTo(HeroStateId::Locomotion);
        hero_.soul = std::max(0.0f, hero_.soul - 33.0f);
        hero_.hp = std::min(pd_.effectiveMaxHp(), hero_.hp + 1);
        if (wasAir) { hero_.vel.y = -130.0f; }
        audio_.playSfx(SfxId::HealDone); triggerHapticPattern(HapticPattern::HealComplete);
        vfx_.spawnRing(hero_.pos, 86.0f, 0.40f, {0.62f, 1.0f, 0.94f, 1.0f});
        vfx_.spawnBurst(rng_, hero_.pos, 18, 70.f, 200.f, {0.75f, 1.0f, 0.96f, 1.0f}, -50.f);
        if (pd_.hasJade(JadeId::QuickBind)) {
            for (auto& proj : combat_.projectiles) {
                if (proj.alive && !proj.fromPlayer && (proj.pos - hero_.pos).len() < 130.0f) {
                    proj.alive = false;
                    vfx_.spawnBurst(rng_, proj.pos, 8, 50.f, 150.f, {0.65f, 1.0f, 0.96f, 1.0f}, 0.f);
                }
            }
        }
    }
    moveAndCollidePlayer(dt);
}

void Game::stepHeroLocomotion(float dt) {
    // Check entry into BindHeal state
    bool allowAirBind = (pd_.curStyle == StyleId::Silk);
    bool dashCancelHeal = (pd_.hasAirDash && input_.pressed(Action::Dash) && hero_.dashCooldown <= 0.0f && (hero_.onGround || hero_.canAirDash));
    bool canHealNow = (hero_.soul >= 33.0f && hero_.hp < pd_.effectiveMaxHp() && (hero_.onGround || allowAirBind));
    if (input_.held(Action::Heal) && canHealNow && !dashCancelHeal) {
        hero_.transitionTo(HeroStateId::BindHeal);
        stepHeroBindHeal(dt);
        return;
    } else if (input_.pressed(Action::Heal) && hero_.hp < pd_.effectiveMaxHp() && !canHealNow) {
        hero_.healFailFlash = 0.55f;
        audio_.playSfx(SfxId::MenuMove, 0.0f, 0.42f);
    }

    // Horizontal movement (LOCKED RP6 FEEL: Swift-Step sprint sustains across jumps while R2+dir held!)
    float mx = input_.moveX();
    float spdMult = pd_.moveSpeedMult(hero_.skySpeedTimer);
    if (!pd_.hasAirDash || !input_.held(Action::Dash) || std::fabs(mx) <= 0.15f || input_.held(Action::Down) ||
        hero_.slamming || hero_.bash.flyTimer > 0.0f || hero_.healHoldTimer > 0.01f) {
        hero_.sprinting = false;
    } else if (hero_.onGround) {
        hero_.sprinting = true;
    }
    if (hero_.wallJumpLock <= 0.0f && hero_.bash.flyTimer <= 0.0f) {
        float absMx = std::fabs(mx);
        if (absMx > 0.08f) {
            float dir = (mx > 0.0f) ? 1.0f : -1.0f;
            hero_.facing = (mx > 0.0f) ? 1 : -1;
            float speedFrac = absMx;
            if (hero_.onGround && !hero_.sprinting) {
                if (absMx <= 0.60f) {
                    float w = clampf((absMx - 0.08f) / 0.52f, 0.0f, 1.0f);
                    speedFrac = 0.10f + 0.26f * (w * (0.55f + 0.45f * w));
                } else {
                    float r = clampf((absMx - 0.60f) / 0.32f, 0.0f, 1.0f);
                    float smoothR = r * r * (3.0f - 2.0f * r);
                    speedFrac = 0.36f + 0.64f * smoothR;
                }
            }
            float targetVx = dir * speedFrac * cfg_.runSpeed * spdMult * (hero_.sprinting ? 1.30f : 1.0f);
            float accel = hero_.onGround ? (cfg_.groundAccel * hero_.contact.envFrictionMult) : cfg_.airAccel;
            if (hero_.onGround && !hero_.sprinting && absMx > 0.52f && absMx < 0.86f) {
                accel *= 0.60f;
            }
            if (!hero_.onGround && std::fabs(hero_.vel.y) < cfg_.apexThreshold) accel *= 1.2f;
            hero_.vel.x = approach(hero_.vel.x, targetVx, accel * dt);
        } else {
            float decel = hero_.onGround ? (cfg_.groundDecel * hero_.contact.envFrictionMult)
                                         : ((hero_.dashArcTimer > 0.0f) ? 260.0f : cfg_.airDecel);
            hero_.vel.x = approach(hero_.vel.x, 0.0f, decel * dt);
        }
    } else if (hero_.bash.flyTimer > 0.0f && rng_.next01() < 0.7f) {
        vfx_.spawnAfterimage({hero_.pos, 0.52f, hero_.facing, {0.42f, 1.0f, 0.95f, 0.55f}, hero_.anim.currentFrameIndex(), hero_.anim.alignFeetToGround()});
    }

    // 3 Dedicated Custom Active Skill Slots: Y/X (Slot 0), L1 (Slot 1), R1 (Slot 2)
    if (input_.pressed(Action::Skill1)) { triggerActiveSkill(0); if (hero_.state != HeroStateId::Locomotion) return; }
    if (input_.pressed(Action::Skill2)) { triggerActiveSkill(1); if (hero_.state != HeroStateId::Locomotion) return; }
    if (input_.pressed(Action::Skill3)) { triggerActiveSkill(2); if (hero_.state != HeroStateId::Locomotion) return; }

    // R2: Pure Shade Air Dash / Swift-Step Sprint
    if (pd_.hasAirDash && input_.pressed(Action::Dash) && hero_.dashCooldown <= 0.0f && (hero_.onGround || hero_.canAirDash)) {
        hero_.sprinting = false;
        hero_.dashDir = (std::fabs(mx) > 0.2f) ? ((mx > 0.0f) ? 1 : -1) : hero_.facing;
        hero_.facing = hero_.dashDir;
        hero_.dashTimer = cfg_.dashDuration;
        hero_.dashCooldown = cfg_.dashCooldown * (pd_.hasJade(JadeId::Windstrider) ? 0.70f : 1.0f);
        hero_.dashDodged = false; hero_.bash.flyTimer = 0.0f;
        if (!hero_.onGround) hero_.canAirDash = false;
        hero_.invulnTimer = std::max(hero_.invulnTimer, cfg_.dashDuration + 0.06f);
        hero_.scaleX = 1.38f; hero_.scaleY = 0.72f;
        hero_.transitionTo(HeroStateId::Dash);
        camera_.addKick({static_cast<float>(hero_.dashDir) * 5.2f, 0.0f});
        soulVessel_.addImpulse(-static_cast<float>(hero_.dashDir) * 3.4f, 2.0f);
        audio_.playSfx(SfxId::Dash); triggerHapticPattern(HapticPattern::DashBurst);
        Color rc = pd_.hasJade(JadeId::SharpShadow) ? Color{0.76f, 0.38f, 1.0f, 0.92f} : Color{1.0f, 0.62f, 0.26f, 0.88f};
        vfx_.spawnVfxBurst(YimuVfxId::DashBurst, hero_.pos - Vec2{static_cast<float>(hero_.dashDir) * 14.0f, 0.0f},
                           82.0f, 0.22f, 0.0f, pd_.hasJade(JadeId::SharpShadow) ? Color{0.85f, 0.65f, 1.0f, 0.95f} : Color{1.0f, 0.98f, 0.94f, 0.95f},
                           hero_.dashDir < 0, true);
        for (int k = -3; k <= 3; ++k) {
            float fanAng = (hero_.dashDir > 0 ? kPi : 0.0f) + static_cast<float>(k) * 0.24f;
            float spd = 175.0f + (3 - std::abs(k)) * 34.0f;
            vfx_.spawnParticle(hero_.pos - Vec2{static_cast<float>(hero_.dashDir) * 8.0f, 0.0f},
                               {std::cos(fanAng) * spd, std::sin(fanAng) * spd},
                               2.6f + (k == 0 ? 1.2f : 0.0f), 0.19f, {1.0f, 0.96f, 0.86f, 0.94f}, 0.0f);
        }
        vfx_.spawnRing(hero_.pos, 54.0f, 0.24f, rc);
        vfx_.spawnBurst(rng_, hero_.pos, 10, 60.f, 195.f, rc, 0.0f);
        return;
    }

    bool wallSliding = (!hero_.onGround && hero_.wallDir != 0 && hero_.vel.y > 0.0f &&
                        ((hero_.wallDir < 0 && mx < -0.10f) || (hero_.wallDir > 0 && mx > 0.10f)));
    hero_.isWallSliding = wallSliding;
    if (wallSliding) {
        hero_.canAirDash = true;
        hero_.wallSlideAudioTimer -= dt;
        if (hero_.wallSlideAudioTimer <= 0.0f) {
            hero_.wallSlideAudioTimer = 0.17f;
            audio_.playSfx(SfxId::WallSlide, static_cast<float>(hero_.wallDir) * 0.25f, 0.70f);
        }
        if (rng_.next01() < 0.34f) {
            vfx_.spawnParticle({hero_.pos.x + hero_.wallDir * (HeroState::kWidth * 0.5f), hero_.pos.y + rng_.range(-8.f, 8.f)},
                               {-hero_.wallDir * rng_.range(24.f, 68.f), rng_.range(-36.f, 10.f)},
                               2.3f, 0.28f, {0.72f, 0.96f, 0.92f, 0.88f}, 140.f);
        }
    } else {
        hero_.wallSlideAudioTimer = 0.0f;
    }

    if (hero_.jumpBufferTimer > 0.0f) {
        int kickWallDir = (hero_.wallDir != 0) ? hero_.wallDir : ((hero_.wallCoyoteTimer > 0.0f) ? hero_.wallCoyoteDir : 0);
        if (hero_.coyoteTimer > 0.0f) {
            hero_.vel.y = -cfg_.jumpVel; hero_.onGround = false; hero_.inDoubleJump = false; hero_.coyoteTimer = 0.0f; hero_.jumpBufferTimer = 0.0f;
            hero_.scaleX = 0.74f; hero_.scaleY = 1.30f; audio_.playSfx(SfxId::Jump);
            triggerHapticPattern(HapticPattern::JumpTakeoff);
            if (hero_.sprinting) {
                vfx_.spawnBurst(rng_, {hero_.pos.x - hero_.facing * 6.f, hero_.pos.y + HeroState::kHeight * 0.46f}, 12, 65.f, 175.f, {1.0f, 0.74f, 0.38f, 0.90f}, 190.f);
            } else {
                vfx_.spawnBurst(rng_, {hero_.pos.x, hero_.pos.y + HeroState::kHeight * 0.48f}, 8, 40.f, 125.f, {0.55f, 1.0f, 0.90f, 0.85f}, 180.f);
            }
        } else if (!hero_.onGround && kickWallDir != 0) {
            hero_.vel.x = static_cast<float>(-kickWallDir) * cfg_.wallJumpVx; hero_.vel.y = -cfg_.wallJumpVy;
            hero_.facing = -kickWallDir; hero_.inDoubleJump = false; hero_.wallJumpLock = 0.082f; hero_.jumpBufferTimer = 0.0f;
            hero_.dashArcTimer = 0.0f;
            hero_.wallCoyoteTimer = 0.0f; hero_.wallCoyoteDir = 0;
            hero_.canAirDash = true;
            hero_.anim.triggerWallJump(0.16f);
            hero_.scaleX = 0.78f; hero_.scaleY = 1.26f; audio_.playSfx(SfxId::WallJump); triggerHapticPattern(HapticPattern::WallJumpKick);
            Vec2 kickPt{hero_.pos.x + kickWallDir * (HeroState::kWidth * 0.5f), hero_.pos.y + 2.0f};
            for (int k = -2; k <= 2; ++k) {
                float ang = (kickWallDir > 0 ? kPi : 0.0f) + static_cast<float>(k) * 0.26f;
                vfx_.spawnParticle(kickPt, {std::cos(ang) * rng_.range(130.f, 240.f), std::sin(ang) * rng_.range(75.f, 160.f)},
                                   2.5f, 0.18f, {1.0f, 0.95f, 0.84f, 0.96f}, 90.f);
            }
            vfx_.spawnBurst(rng_, kickPt, 6, 55.f, 145.f, {1.0f, 0.72f, 0.42f, 0.90f}, 140.f);
        } else if (pd_.hasDoubleJump && hero_.canDoubleJump) {
            hero_.vel.y = -cfg_.doubleJumpVel; hero_.canDoubleJump = false; hero_.inDoubleJump = true; hero_.jumpBufferTimer = 0.0f; hero_.bash.flyTimer = 0.0f;
            hero_.anim.triggerDoubleJump(0.32f);
            hero_.scaleX = 0.76f; hero_.scaleY = 1.28f; audio_.playSfx(SfxId::DoubleJump); triggerHapticPattern(HapticPattern::DoubleJumpAir);
            vfx_.spawnRing({hero_.pos.x, hero_.pos.y + 10.0f}, 62.0f, 0.30f, {1.0f, 0.66f, 0.28f, 0.95f});
            vfx_.spawnBurst(rng_, {hero_.pos.x, hero_.pos.y + 10.0f}, 16, 70.f, 210.f, {1.0f, 0.76f, 0.36f, 1.0f}, 60.f);
        }
    }

    if (input_.released(Action::Jump) && hero_.vel.y < -60.0f && hero_.bash.flyTimer <= 0.0f) {
        hero_.vel.y *= hero_.inDoubleJump ? 0.82f : cfg_.jumpCutMult;
    }

    float g = cfg_.gravity * hero_.contact.envGravityMult;
    if (combat_.skills.flurryTimer > 0.0f) {
        g *= 0.15f;
        hero_.vel.y = std::min(hero_.vel.y, 30.0f);
    } else if (hero_.bash.flyTimer > 0.0f) g *= 0.35f;
    else if (!hero_.onGround && std::fabs(hero_.vel.y) < cfg_.apexThreshold) g *= cfg_.apexGravityMult;
    hero_.vel.y = std::min(wallSliding ? cfg_.wallSlideSpeed : cfg_.maxFallSpeed, hero_.vel.y + g * dt);

    if (hero_.contact.envAccel.lenSq() > 1.0f) {
        hero_.vel += hero_.contact.envAccel * dt;
        if (hero_.contact.inUpdraft) {
            hero_.vel.y = std::max(hero_.vel.y, -360.0f);
            hero_.canAirDash = true;
        }
    }
    if (hero_.contact.inWater && hero_.contact.envDrag > 0.0f) {
        hero_.vel *= clampf(1.0f - hero_.contact.envDrag * dt, 0.5f, 1.0f);
    }

    if (input_.pressed(Action::Slash) && hero_.slashCooldown <= 0.0f) performSlash();
    if (hero_.slashActive) { hero_.slash.timer -= dt; if (hero_.slash.timer <= 0.0f) hero_.slashActive = false; }

    hero_.wasOnGround = hero_.onGround;
    hero_.prevFallSpeed = (!hero_.onGround && hero_.vel.y > 0.0f) ? hero_.vel.y : 0.0f;
    moveAndCollidePlayer(dt);
    if (hero_.contact.crushed) {
        hurtPlayer(1, hero_.pos);
        if (hero_.hp > 0 && !hero_.pendingRespawn) {
            Vec2 safe = resolveHazardRespawnPos();
            if (canOccupyPlayerPos(safe)) { hero_.pos = safe; hero_.vel = {0.0f, 0.0f}; }
        }
    }
    if (hero_.onGround) hero_.dashArcTimer = 0.0f;

    // Silksong Ledge-Mantle Assist
    if (!hero_.onGround && hero_.wallDir != 0 && hero_.wallJumpLock <= 0.0f && hero_.vel.y > -220.0f && !input_.held(Action::Down) &&
        ((hero_.wallDir < 0 && mx < -0.25f) || (hero_.wallDir > 0 && mx > 0.25f))) {
        int wCol = static_cast<int>(std::floor((hero_.pos.x + hero_.wallDir * (HeroState::kWidth * 0.5f + 5.0f)) / kTileSize));
        int ledgeRow = static_cast<int>(std::floor((hero_.pos.y + 2.0f) / kTileSize));
        float ledgeTopY = static_cast<float>(ledgeRow) * kTileSize;
        TileType above1 = room_.tileAt(wCol, ledgeRow - 1);
        bool safeAbove = !room_.isSolid(wCol, ledgeRow - 1) && !room_.isSolid(wCol, ledgeRow - 2) &&
                         above1 != TileType::SpikeUp && above1 != TileType::SpikeDown;
        if (room_.tileAt(wCol, ledgeRow) == TileType::Solid && safeAbove &&
            (hero_.pos.y - HeroState::kHeight * 0.5f) <= ledgeTopY + 6.0f &&
            (hero_.pos.y + HeroState::kHeight * 0.5f) > ledgeTopY + 2.0f) {
            Vec2 vaultPos{(wCol + 0.5f) * kTileSize - hero_.wallDir * 4.0f, ledgeTopY - HeroState::kHeight * 0.5f - 1.5f};
            if (canOccupyPlayerPos({hero_.pos.x, vaultPos.y}) && canOccupyPlayerPos(vaultPos)) {
                hero_.pos.y = vaultPos.y;
                hero_.vel.y = -175.0f;
                hero_.vel.x = static_cast<float>(hero_.wallDir) * 185.0f;
                hero_.dashArcTimer = 0.0f;
                hero_.canAirDash = true;
                hero_.anim.triggerWallJump(0.14f);
                hero_.scaleX = 0.84f; hero_.scaleY = 1.18f;
                audio_.playSfx(SfxId::WallJump, 0.0f, 0.55f);
                triggerHaptics(12, 85);
                vfx_.spawnBurst(rng_, {vaultPos.x - hero_.wallDir * 6.f, ledgeTopY}, 6, 40.f, 110.f, {0.95f, 0.92f, 0.80f, 0.85f}, 160.f);
            }
        }
    }

    if (!hero_.wasOnGround && hero_.onGround) {
        bool hardLand = (hero_.prevFallSpeed > 420.0f);
        hero_.scaleX = hardLand ? 1.34f : 1.26f;
        hero_.scaleY = hardLand ? 0.72f : 0.78f;
        float landGain = clampf(0.45f + hero_.prevFallSpeed / 760.0f, 0.45f, 1.0f);
        audio_.playSfx(SfxId::Land, 0.0f, landGain);
        if (hardLand) {
            triggerHapticPattern(HapticPattern::LandThump);
            camera_.addKick({0.0f, 3.4f});
            soulVessel_.addImpulse(0.0f, 2.1f);
        } else {
            triggerHaptics(8, 42);
        }
        vfx_.spawnBurst(rng_, {hero_.pos.x, hero_.pos.y + HeroState::kHeight * 0.48f}, hardLand ? 11 : 6, 38.f, hardLand ? 145.f : 100.f,
                        {0.58f, 0.96f, 0.88f, 0.80f}, 210.f);
        hero_.stepAudioTimer = 0.14f;
    }

    if (hero_.onGround && hero_.sprinting && !hero_.wasSprinting) {
        triggerHapticPattern(HapticPattern::SprintStart);
        camera_.addKick({static_cast<float>(hero_.facing) * 3.0f, 0.0f});
        for (int i = 0; i < 6; ++i) {
            vfx_.spawnParticle({hero_.pos.x - hero_.facing * 6.f, hero_.pos.y + HeroState::kHeight * 0.46f},
                               {-hero_.facing * rng_.range(55.f, 135.f), rng_.range(-55.f, -12.f)},
                               rng_.range(2.2f, 4.2f), rng_.range(0.18f, 0.34f), {1.0f, 0.72f, 0.36f, 0.86f}, 210.f);
        }
    }
    hero_.wasSprinting = (hero_.onGround && hero_.sprinting);

    if (hero_.onGround && std::fabs(hero_.vel.x) > 20.0f) {
        float absVx = std::fabs(hero_.vel.x);
        bool isRunningPace = (absVx > cfg_.runSpeed * pd_.moveSpeedMult(hero_.skySpeedTimer) * 0.46f);
        float cadence = hero_.sprinting ? 0.165f : (isRunningPace ? 0.24f : 0.40f);
        hero_.stepAudioTimer -= dt;
        if (hero_.stepAudioTimer <= 0.0f) {
            hero_.stepAudioTimer = cadence;
            hero_.stepParity ^= 1;
            float gain = hero_.sprinting ? 0.92f : (isRunningPace ? 0.66f : 0.34f);
            audio_.playSfx(SfxId::Footstep, (hero_.stepParity ? 0.08f : -0.08f), gain);
            if (hero_.sprinting) {
                for (int k = 0; k < 2; ++k) {
                    vfx_.spawnParticle({hero_.pos.x - hero_.facing * 5.f, hero_.pos.y + HeroState::kHeight * 0.47f},
                                       {-hero_.facing * rng_.range(42.f, 95.f), rng_.range(-42.f, -10.f)},
                                       rng_.range(2.0f, 3.6f), rng_.range(0.16f, 0.30f), {1.0f, 0.74f, 0.42f, 0.78f}, 180.f);
                }
            } else if (isRunningPace && hero_.stepParity == 0) {
                vfx_.spawnParticle({hero_.pos.x - hero_.facing * 4.f, hero_.pos.y + HeroState::kHeight * 0.48f},
                                   {-hero_.facing * rng_.range(20.f, 55.f), rng_.range(-28.f, -8.f)},
                                   rng_.range(1.8f, 3.0f), rng_.range(0.16f, 0.28f), {0.65f, 0.94f, 0.88f, 0.56f}, 150.f);
            }
        }
    } else {
        hero_.stepAudioTimer = std::min(hero_.stepAudioTimer, 0.06f);
    }

    // Altars, Collectibles, Shrines & Tile Hazards
    Rect pr = hero_.bounds();
    for (auto& a : room_.altars) {
        if (a.collected) continue;
        if ((hero_.pos - a.pos).len() < 34.0f) {
            a.collected = true;
            if (a.ability == AbilityType::AirDash) pd_.hasAirDash = true;
            if (a.ability == AbilityType::DoubleJump) pd_.hasDoubleJump = true;
            if (a.ability == AbilityType::LumenSlam) pd_.hasLumenSlam = true;
            pd_.syncWorldFlags();
            pd_.skillPoints = std::min(pd_.remainingPointCap(), pd_.skillPoints + 1);
            hero_.hp = pd_.effectiveMaxHp(); hero_.soul = pd_.maxSoul();
            ui_.popupAbility = a.ability; ui_.popupTimer = 0.45f; enterOverlay(GameMode::AbilityPopup);
            audio_.playSfx(SfxId::Unlock); triggerHapticPattern(HapticPattern::AbilityUnlock);
            vfx_.spawnRing(a.pos, 180.0f, 0.65f, {0.45f, 1.0f, 0.92f, 1.0f});
            vfx_.spawnBurst(rng_, a.pos, 32, 90.f, 320.f, {0.55f, 1.0f, 0.95f, 1.0f}, 40.f);
            writeSaveFile();
            return;
        }
    }

    for (auto& col : room_.collectibles) {
        if (col.collected) continue;
        if ((hero_.pos - col.pos).len() < 28.0f) {
            col.collected = true;
            pd_.collectedIds.insert(col.uid);
            audio_.playSfx(SfxId::Unlock, 0.0f, 0.95f); triggerHaptics(80, 200);
            vfx_.spawnRing(col.pos, 135.0f, 0.50f, {0.52f, 1.0f, 0.86f, 1.0f});
            vfx_.spawnBurst(rng_, col.pos, 26, 70.f, 260.f, {0.58f, 1.0f, 0.88f, 1.0f}, 60.f);
            if (col.type == CollectibleType::MaxHpVessel) {
                pd_.maxHp = std::min(12, pd_.maxHp + 1); hero_.hp = pd_.effectiveMaxHp();
                showBanner("获得：晨露容器", "基础最大生命值提升至 " + std::to_string(pd_.maxHp) + "！", 3.0f);
            } else if (col.type == CollectibleType::JadeMarrow) {
                pd_.jadeMarrows = std::min(4, pd_.jadeMarrows + 1);
                showBanner("获得：玉髓（灵脉扩容 +1）", "当前灵脉上限已提升至 " + std::to_string(pd_.maxVeins()) + "/10 格！快去灵泉镶嵌新灵玉！", 3.8f);
            } else if (col.type == CollectibleType::JadeChest) {
                bool gotNewJade = (col.jadeReward != JadeId::Count) && pd_.grantJade(col.jadeReward);
                if (gotNewJade) {
                    showBanner(std::string("发现古玉匣 · 获得灵玉【") + getJadeShortName(col.jadeReward) + "】",
                               "已收集灵玉 " + std::to_string(pd_.ownedJadeCount()) + "/16 · 可在灵泉【灵玉】盘镶嵌！", 4.4f);
                } else {
                    hero_.hp = pd_.effectiveMaxHp(); hero_.soul = pd_.maxSoul();
                    showBanner("古玉匣共鸣 · 灵能灌注", "灵玉已收录 · 转化为生命与灵能完全回复（不重复发放灵诀点）！", 3.8f);
                }
            } else if (col.type == CollectibleType::SkillCrystal) {
                pd_.skillPoints = std::min(pd_.remainingPointCap(), pd_.skillPoints + 1);
                showBanner("获得：悟道灵晶（灵诀点数 +1）",
                           pd_.remainingSkillUnlockCost() == 0
                               ? "全部灵诀已解锁 · 可在灵泉进行【灵韵淬炼】永久强化灵能！"
                               : ("当前灵诀点数：" + std::to_string(pd_.skillPoints) + " · 可在灵泉启封灵印或参悟六芒星灵诀！"), 3.6f);
            } else {
                pd_.heartShards++;
                pd_.skillPoints = std::min(pd_.remainingPointCap(), pd_.skillPoints + 1);
                hero_.soul = pd_.maxSoul();
                showBanner("获得：树心碎片 (" + std::to_string(pd_.heartShards) + ") · 灵诀点 +1", "星芒斩击范围与灵能获取增强！", 3.0f);
            }
            writeSaveFile();
        }
    }

    for (const auto& sp : room_.shrines) {
        if ((hero_.pos - sp).len() < 34.0f && shrineCooldown_ <= 0.0f) {
            if (pd_.trialMode) {
                hero_.hp = pd_.effectiveMaxHp();
                hero_.reviveAvailable = true;
                hero_.soul = pd_.maxSoul();
                continue;
            }
            int newlyMapped = pd_.flushMapAtShrine();
            bool changed = (newlyMapped > 0 || pd_.respawnRoomId != pd_.curRoomId ||
                            hero_.hp < pd_.effectiveMaxHp() || hero_.soul < pd_.maxSoul() - 0.5f || !hero_.reviveAvailable);
            pd_.respawnRoomId = pd_.curRoomId;
            pd_.respawnPos = {sp.x, sp.y - 4.0f};
            hero_.hp = pd_.effectiveMaxHp();
            hero_.reviveAvailable = true;
            hero_.soul = pd_.maxSoul();
            if (changed) {
                shrineCooldown_ = 2.5f;
                audio_.playSfx(SfxId::ShrineSave); triggerHaptics(35, 120);
                vfx_.spawnRing(sp, 90.0f, 0.45f, {0.38f, 1.0f, 0.90f, 1.0f});
                if (newlyMapped > 0) {
                    events_.emit({EventKind::MapCartographyUpdated, sp, {0.f, 0.f}, newlyMapped, false, pd_.curRoomId});
                } else {
                    showBanner("灵泉共鸣 · 进度已保存", "站在灵泉旁按 十字键↑ 打开【灵泉调息台】（灵印 / 灵诀 / 灵玉）！", 2.8f);
                }
                writeSaveFile();
            }
        }
    }

    int tx0 = std::max(0, static_cast<int>(pr.left() / kTileSize));
    int tx1 = std::min(room_.cols - 1, static_cast<int>(pr.right() / kTileSize));
    int ty0 = std::max(0, static_cast<int>(pr.top() / kTileSize));
    int ty1 = std::min(room_.rows - 1, static_cast<int>(pr.bottom() / kTileSize));
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            TileType t = room_.tileAt(tx, ty);
            if (t == TileType::BounceMushroom && hero_.vel.y >= -40.0f) {
                hero_.vel.y = -cfg_.jumpVel * 1.28f; hero_.onGround = false; hero_.canAirDash = true; hero_.canDoubleJump = true;
                hero_.scaleX = 0.68f; hero_.scaleY = 1.38f; audio_.playSfx(SfxId::DoubleJump); triggerHaptics(25, 130);
                Vec2 mc{(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize};
                vfx_.spawnRing(mc, 62.0f, 0.30f, {0.82f, 0.45f, 1.0f, 1.0f});
                vfx_.spawnBurst(rng_, mc, 12, 60.f, 180.f, {0.95f, 0.55f, 1.0f, 1.0f}, 90.f);
            } else if (t == TileType::SpikeUp || t == TileType::SpikeDown) {
                Rect spikeBox = tileSpikeBox(tx, ty, t);
                if (pr.intersects(spikeBox)) hurtPlayer(1, {spikeBox.cx(), spikeBox.cy()});
            }
        }
    }
}

bool Game::canOccupyPlayerPos(Vec2 pos) const {
    float halfW = HeroState::kWidth * 0.5f - 1.5f;
    float halfH = HeroState::kHeight * 0.5f - 1.5f;
    Rect r{pos.x - halfW, pos.y - halfH, halfW * 2.0f, halfH * 2.0f};
    return physics_.canOccupy(r, CollisionLayer::kPlayerSolid, true, 4.0f);
}

void Game::moveAndCollidePlayer(float dt) {
    KinematicBody body;
    body.pos = hero_.pos;
    body.vel = hero_.vel;
    body.halfW = HeroState::kWidth * 0.5f;
    body.halfH = HeroState::kHeight * 0.5f;
    body.solidMask = CollisionLayer::kPlayerSolid;
    body.collideOneWay = true;
    body.dropThroughOneWay = (!hero_.butterfly.active && input_.held(Action::Down));
    body.enableSlopes = true;
    body.enableCornerCorrection = (!hero_.onGround && hero_.vel.y < -80.0f &&
                                   hero_.dashTimer <= 0.0f && hero_.harpoon.stage == HarpoonState::None);
    body.cornerCorrectionPx = 5.0f;
    body.wallProbeDist = 4.5f;
    body.ridingSolidId = hero_.contact.ridingSolidId;

    physics_.moveAndCollide(body, dt, hero_.contact);
    hero_.pos = body.pos;
    hero_.vel = body.vel;
    hero_.onGround = hero_.contact.onGround;
    hero_.wallDir = hero_.contact.wallDir;

    if (hero_.onGround && hero_.contact.ridingSolidId > 0) {
        physics_.notifyCrumbleTouched(hero_.contact.ridingSolidId);
    }
    if (hero_.onGround && !hero_.contact.onOneWay && hero_.contact.ridingSolidId <= 0 &&
        !physics_.overlapsTileMask(body.bounds().expanded(4.0f), CollisionLayer::Hazard)) {
        hero_.lastSafeGroundPos = hero_.pos;
        hero_.hasSafeGroundPos = true;
    }
}

void Game::checkLeverHits(const Rect& hitBox) {
    for (auto& lv : room_.levers) {
        if (lv.activated) continue;
        Rect lb{lv.pos.x - 16.0f, lv.pos.y - 16.0f, 32.0f, 32.0f};
        if (hitBox.intersects(lb)) {
            lv.activated = true;
            lv.flashTimer = 0.45f;
            pd_.flags.set(lv.flag, true);
            events_.emit({EventKind::LeverActivated, lv.pos, {0.f, 0.f}, 1, true, lv.flag});
            writeSaveFile();
        }
    }
}

void Game::performSlash() {
    float styleSpeedMult = (pd_.curStyle == StyleId::Aegis) ? 1.24f : (pd_.curStyle == StyleId::Silk ? 0.92f : 1.0f);
    float cdMult = (pd_.hasJade(JadeId::QuickSlash) ? 0.65f : 1.0f) * styleSpeedMult;
    hero_.slashCooldown = cfg_.slashCooldown * cdMult;
    hero_.slashActive = true;
    hero_.slashSeq++;
    hero_.slash.duration = cfg_.slashDuration; hero_.slash.timer = cfg_.slashDuration;
    hero_.slash.pogoTriggered = false;
    hero_.slash.heavy = (pd_.curStyle == StyleId::Aegis);
    hero_.slash.lunge = false;

    bool isLunge = (pd_.curStyle == StyleId::Silk && hero_.dashSlashWindow > 0.0f && !input_.held(Action::Up) && !input_.held(Action::Down));
    if (isLunge) {
        hero_.dashSlashWindow = 0.0f; hero_.slash.lunge = true; hero_.slash.heavy = true; hero_.vel.x = hero_.facing * 340.0f;
    }

    int curStep = hero_.comboStep;
    hero_.slash.comboStep = curStep;
    int maxSteps = (pd_.curStyle == StyleId::Aegis) ? 2 : 3;
    hero_.comboStep = (hero_.comboStep + 1) % maxSteps;
    hero_.comboResetTimer = 0.55f;

    bool isFinisher = (!isLunge && curStep == maxSteps - 1);
    int slashDmg = (pd_.curStyle == StyleId::Aegis) ? 2 : ((isLunge || isFinisher) ? 2 : 1);
    int internalAdd = (pd_.curStyle == StyleId::Aegis) ? 1 : 0;

    float baseRadius = 46.0f + static_cast<float>(pd_.heartShards) * 5.0f;
    if (pd_.curStyle == StyleId::Astral) baseRadius *= 1.16f;
    if (pd_.hasJade(JadeId::MarkOfPride)) baseRadius *= 1.30f;
    if (isFinisher) baseRadius *= 1.20f;
    if (isLunge) baseRadius *= 1.50f;
    hero_.slash.radius = baseRadius;
    if (isFinisher) hero_.slash.heavy = true;

    if (input_.held(Action::Up)) { hero_.slash.dirX = 0; hero_.slash.dirY = -1; hero_.slash.offset = {0.f, -26.f}; hero_.slash.angle = -kPi * 0.5f; }
    else if (!hero_.onGround && input_.held(Action::Down)) { hero_.slash.dirX = 0; hero_.slash.dirY = 1; hero_.slash.offset = {0.f, 26.f}; hero_.slash.angle = kPi * 0.5f; }
    else { hero_.slash.dirX = hero_.facing; hero_.slash.dirY = 0; hero_.slash.offset = {hero_.facing * (isLunge ? 38.f : 24.f), -2.f}; hero_.slash.angle = (hero_.facing > 0) ? 0.f : kPi; }

    audio_.playSfx(isLunge ? SfxId::Dash : SfxId::Slash);
    triggerHapticPattern(isLunge ? HapticPattern::SlashImpact : HapticPattern::SlashSwing);
    if (isLunge) camera_.addKick({static_cast<float>(hero_.facing) * 4.5f, 0.0f});

    Color crestHitCol = (pd_.curStyle == StyleId::Aegis)  ? Color{1.00f, 0.86f, 0.36f, 1.0f}
                      : (pd_.curStyle == StyleId::Astral) ? Color{0.46f, 0.94f, 1.00f, 1.0f}
                                                          : Color{1.00f, 0.68f, 0.44f, 1.0f};
    for (int m = 0; m < 3; ++m) {
        float ang = hero_.slash.angle + rng_.range(-0.75f, 0.75f);
        Vec2 sp = hero_.pos + Vec2{std::cos(ang), std::sin(ang)} * (hero_.slash.radius * rng_.range(0.55f, 0.95f));
        vfx_.spawnParticle(sp, {std::cos(ang) * rng_.range(45.f, 110.f), std::sin(ang) * rng_.range(45.f, 110.f)},
                           rng_.range(1.8f, 3.2f), rng_.range(0.14f, 0.26f), crestHitCol.withAlpha(0.88f), 30.f);
    }

    Vec2 center = hero_.pos + hero_.slash.offset;
    float reach = hero_.slash.radius * 0.88f;
    Rect hitBox = (hero_.slash.dirY != 0)
        ? Rect{center.x - reach * 0.82f, center.y - reach * 0.88f, reach * 1.64f, reach * 1.76f}
        : Rect{center.x - reach, center.y - reach * 0.72f, reach * 2.0f, reach * 1.44f};

    checkLeverHits(hitBox);

    auto triggerPogo = [&](Vec2 sparkPos, bool metallic) {
        if (hero_.slash.dirY == 1 && !hero_.slash.pogoTriggered) {
            hero_.slash.pogoTriggered = true; hero_.vel.y = -cfg_.pogoVel;
            hero_.canAirDash = true; hero_.canDoubleJump = true; hero_.scaleX = 0.78f; hero_.scaleY = 1.26f;
            if (pd_.hasJade(JadeId::SkyDancer)) hero_.skySpeedTimer = 2.5f;
            audio_.playSfx(metallic ? SfxId::PogoClang : SfxId::Hit); triggerHapticPattern(HapticPattern::SlashHeavyImpact);
            vfx_.spawnBurst(rng_, sparkPos, 10, 90.f, 240.f, {0.85f, 1.0f, 1.0f, 1.0f}, 120.f);
            vfx_.spawnRing(sparkPos, 44.0f, 0.22f, {0.55f, 1.0f, 0.96f, 0.95f});
        }
    };

    float soulGain = static_cast<float>(14 + pd_.heartShards * 3) * (pd_.hasJade(JadeId::SoulCatcher) ? 1.55f : 1.0f) * pd_.soulGainMult();
    for (auto& e : combat_.enemies) {
        if (!e.alive || !hitBox.intersects(e.bounds())) continue;
        bool hitFromFront = (hero_.slash.dirY == 0) && ((hero_.pos.x < e.pos.x && e.facing < 0) || (hero_.pos.x > e.pos.x && e.facing > 0));
        if (e.shielded && hitFromFront && !isLunge && pd_.curStyle != StyleId::Aegis) {
            audio_.playSfx(SfxId::PogoClang); triggerHapticPattern(HapticPattern::SlashImpact); hero_.vel.x = -hero_.slash.dirX * 190.0f;
            vfx_.spawnBurst(rng_, e.pos + Vec2{e.facing * 16.f, 0.f}, 8, 80.f, 200.f, {0.95f, 0.95f, 1.0f, 1.0f}, 180.f);
            continue;
        }
        uint32_t slashTags = HitTag::LightSlash;
        if (!hero_.onGround) slashTags |= HitTag::AerialMelee;
        if (isLunge || pd_.curStyle == StyleId::Aegis) slashTags |= (HitTag::HeavyMelee | HitTag::BreakShield);
        else if (isFinisher) slashTags |= HitTag::HeavyMelee;

        HitInstance hit;
        hit.damage = slashDmg;
        hit.internalDamage = internalAdd;
        hit.crit = (slashDmg > 1);
        hit.tags = slashTags;
        bool heavyOrBreak = ((slashTags & (HitTag::HeavyMelee | HitTag::BreakShield)) != 0u);
        bool willStun = heavyOrBreak || (e.maxPoise <= 1) || (e.poise <= 1);
        if (willStun) {
            hit.stunDuration = 0.16f;
            if (!e.indestructible && e.type != EnemyType::SporeTurret) {
                hit.applyKnockback = true;
                hit.knockback = {(e.pos.x >= hero_.pos.x ? 1.f : -1.f) * (slashDmg > 1 ? 240.f : 190.f), -115.0f};
            }
        }
        applyHitToEnemy(e, hit);

        hero_.soul = std::min(pd_.maxSoul(), hero_.soul + soulGain);
        time_.requestHitstop((slashDmg > 1) ? cfg_.hitstopHeavy * 0.8f : cfg_.hitstopLight);
        vfx_.addShake(0.11f, (slashDmg > 1) ? 5.2f : 3.8f);
        camera_.addKick({static_cast<float>(hero_.slash.dirX) * (slashDmg > 1 ? 5.0f : 3.0f), static_cast<float>(hero_.slash.dirY) * 3.0f});
        audio_.playSfx(SfxId::Hit); triggerHapticPattern(slashDmg > 1 ? HapticPattern::SlashHeavyImpact : HapticPattern::SlashImpact);
        vfx_.spawnBurst(rng_, e.pos, slashDmg > 1 ? 16 : 11, 70.f, 240.f,
                        slashDmg > 1 ? Color{1.0f, 0.88f, 0.45f, 1.0f} : crestHitCol, 240.f);
        if (hero_.slash.dirY == 1) triggerPogo(e.pos, false);
        else if (hero_.slash.dirX != 0 && !isLunge) hero_.vel.x = -hero_.slash.dirX * 105.0f;
    }

    if (isCurrentBossActive() && hitBox.intersects(currentBossBounds())) {
        if (damageCurrentBoss(slashDmg, false, hero_.pos, internalAdd, !hero_.onGround)) {
            hero_.soul = std::min(pd_.maxSoul(), hero_.soul + soulGain);
            time_.requestHitstop((slashDmg > 1) ? cfg_.hitstopHeavy * 0.75f : cfg_.hitstopLight);
            vfx_.addShake(0.11f, (slashDmg > 1) ? 5.8f : 4.2f);
            camera_.addKick({static_cast<float>(hero_.slash.dirX) * (slashDmg > 1 ? 5.5f : 3.2f), static_cast<float>(hero_.slash.dirY) * 3.5f});
            audio_.playSfx(SfxId::Hit); triggerHapticPattern(slashDmg > 1 ? HapticPattern::SlashHeavyImpact : HapticPattern::SlashImpact);
            if (hero_.slash.dirY == 1) triggerPogo(currentBossPos(), false);
            else if (hero_.slash.dirX != 0 && !isLunge) hero_.vel.x = -hero_.slash.dirX * 100.0f;
        }
    }

    if (hero_.slash.dirY == 1 && !hero_.slash.pogoTriggered) {
        int tx0 = std::max(0, static_cast<int>(hitBox.left() / kTileSize));
        int tx1 = std::min(room_.cols - 1, static_cast<int>(hitBox.right() / kTileSize));
        int ty0 = std::max(0, static_cast<int>(hitBox.top() / kTileSize));
        int ty1 = std::min(room_.rows - 1, static_cast<int>(hitBox.bottom() / kTileSize));
        for (int ty = ty0; ty <= ty1 && !hero_.slash.pogoTriggered; ++ty) {
            for (int tx = tx0; tx <= tx1 && !hero_.slash.pogoTriggered; ++tx) {
                TileType t = room_.tileAt(tx, ty);
                if (t == TileType::SpikeUp || t == TileType::PogoBud) {
                    triggerPogo({(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize}, true);
                } else if (t == TileType::BreakableFloor && pd_.hasLumenSlam) {
                    breakTilesInRect(hitBox, true, false);
                    triggerPogo({(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize}, true);
                }
            }
        }
    }
}

bool Game::breakTileGroup(int groupId) {
    if (groupId <= 0) return false;
    bool brokeAny = false;
    for (int ty = 0; ty < room_.rows; ++ty) {
        for (int tx = 0; tx < room_.cols; ++tx) {
            if (room_.breakableGroupAt(tx, ty) != groupId) continue;
            TileType t = room_.tileAt(tx, ty);
            if (t != TileType::BreakableWall && t != TileType::BreakableFloor) continue;
            room_.setTile(tx, ty, TileType::Empty);
            pd_.brokenTiles.insert(pd_.curRoomId + ":" + std::to_string(tx) + ":" + std::to_string(ty));
            brokeAny = true;
            Vec2 tc{(tx + 0.5f) * kTileSize, (ty + 0.5f) * kTileSize};
            Color trimC = (t == TileType::BreakableFloor) ? Color{1.0f, 0.84f, 0.34f, 1.0f} : Color{0.38f, 0.98f, 0.94f, 1.0f};
            vfx_.spawnBurst(rng_, tc, 10, 80.f, 250.f, trimC, 360.f);
            vfx_.spawnDebrisBurst(rng_, tc, 4, {0.0f, -0.35f}, {0.16f, 0.14f, 0.24f, 1.0f}, trimC, 1.05f);
        }
    }
    if (brokeAny) {
        audio_.playSfx(SfxId::WallBreak); triggerHapticPattern(HapticPattern::WallBreak);
        camera_.addKick({0.0f, 5.5f});
        vfx_.addShake(0.28f, 9.5f);
        events_.emit({EventKind::TileBroken, hero_.pos, {0.0f, 0.0f}, groupId, true, pd_.curRoomId});
        writeSaveFile();
    }
    return brokeAny;
}

bool Game::breakTilesInRect(const Rect& area, bool allowFloor, bool allowWall) {
    int tx0 = std::max(0, static_cast<int>(std::floor(area.left() / kTileSize)));
    int tx1 = std::min(room_.cols - 1, static_cast<int>(std::floor(area.right() / kTileSize)));
    int ty0 = std::max(0, static_cast<int>(std::floor(area.top() / kTileSize)));
    int ty1 = std::min(room_.rows - 1, static_cast<int>(std::floor(area.bottom() / kTileSize)));
    std::unordered_set<int> hitGroups;

    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            TileType t = room_.tileAt(tx, ty);
            bool match = (allowWall && t == TileType::BreakableWall) || (allowFloor && t == TileType::BreakableFloor);
            if (!match) continue;
            int gid = room_.breakableGroupAt(tx, ty);
            if (gid > 0) hitGroups.insert(gid);
        }
    }
    bool brokeAny = false;
    for (int gid : hitGroups) {
        if (breakTileGroup(gid)) brokeAny = true;
    }
    return brokeAny;
}

void Game::hurtPlayer(int dmg, Vec2 knockFrom) {
    if (hero_.invulnTimer > 0.0f || hero_.pendingRespawn || isCurrentBossDying()) return;
    if (hero_.butterfly.active) disconnectButterfly(ButterflyBreakReason::HeroHurt);

    // Aegis Vajra Shield (金刚罡盾) absorbs hit & counter-blasts!
    if (combat_.skills.vajraShieldTimer > 0.0f) {
        combat_.skills.vajraShieldTimer = 0.0f;
        hero_.invulnTimer = 0.65f;
        time_.requestHitstop(cfg_.hitstopHeavy);
        vfx_.addShake(0.22f, 8.5f);
        audio_.playSfx(SfxId::UnboundedCounterCast, 0.0f, 0.85f); triggerHapticPattern(HapticPattern::UnboundedCounterCast);
        float rad = 140.0f * pd_.skillRangeScale();
        int counterDmg = getSkillBaseHitDamage(SkillId::VajraAegis) + pd_.soulSkillBonus(SkillId::VajraAegis);
        auto& av = combat_.skills.aegisVfx;
        av.vajraBreakTimer = 0.55f;
        av.vajraBreakPos = hero_.pos;
        av.triggerImpact(hero_.pos, 0.060f, {1.00f, 0.86f, 0.36f, 1.0f}, 0.060f);
        vfx_.spawnRing(hero_.pos, rad + 15.0f, 0.40f, {0.42f, 1.00f, 0.78f, 0.95f});
        vfx_.spawnBurst(rng_, hero_.pos, 18, 110.f, 340.f, {1.0f, 0.88f, 0.40f, 1.0f}, 60.f);
        vfx_.spawnBurst(rng_, hero_.pos, 8, 90.f, 280.f, {0.42f, 1.00f, 0.78f, 1.0f}, 50.f);
        for (auto& proj : combat_.projectiles) {
            if (proj.alive && !proj.fromPlayer && (proj.pos - hero_.pos).len() < rad + 25.0f) {
                proj.alive = false;
                av.clearedProjs.push_back({proj.pos, 0.34f});
            }
        }
        Rect blast{hero_.pos.x - rad, hero_.pos.y - rad, rad * 2.0f, rad * 2.0f};
        bool hitAny = false;
        for (auto& e : combat_.enemies) {
            if (e.alive && blast.intersects(e.bounds())) { damageEnemy(e, counterDmg, true, 2, "*", HitTag::Skill | HitTag::BreakShield); hitAny = true; }
        }
        if (isCurrentBossActive() && blast.intersects(currentBossBounds())) {
            if (damageCurrentBoss(counterDmg, true, hero_.pos, 2)) hitAny = true;
        }
        if (hitAny) grantFlowingSilkRefund(8.0f);
        return;
    }

    hero_.hp -= dmg;
    if (pantheon_.active) pantheon_.hits++;

    if (hero_.hp <= 0 && pd_.hasJade(JadeId::ReviveBead) && hero_.reviveAvailable) {
        hero_.reviveAvailable = false;
        hero_.hp = std::min(pd_.effectiveMaxHp(), 2);
        hero_.invulnTimer = 1.60f;
        time_.requestHitstop(0.09f);
        vfx_.addShake(0.30f, 10.0f);
        audio_.playSfx(SfxId::Unlock); triggerHapticPattern(HapticPattern::ReviveBurst);
        vfx_.spawnRing(hero_.pos, 180.0f, 0.55f, {1.0f, 0.88f, 0.38f, 1.0f});
        vfx_.spawnBurst(rng_, hero_.pos, 32, 110.f, 340.f, {1.0f, 0.90f, 0.45f, 1.0f}, 80.f);
        showBanner("替死玄珠碎裂！", "绝境逢生恢复 2 点生命（返回灵泉刷新）", 2.8f);
        return;
    }
    if (pd_.trialMode && hero_.hp < 1) hero_.hp = 1;

    hero_.invulnTimer = pd_.hasJade(JadeId::ThornsOfAgony) ? 1.45f : 1.00f;
    hero_.hurtBlinkTimer = hero_.invulnTimer;
    vfx_.hurtFlash = 1.0f;
    time_.requestHitstop(0.06f);
    hero_.anim.triggerHurt(0.24f);
    vfx_.spawnVfxBurst(YimuVfxId::HitSpark0, hero_.pos, 58.0f, 0.20f, rng_.range(0.0f, kTwoPi), {1.0f, 0.55f, 0.45f, 1.0f}, false, false);
    vfx_.addShake(0.24f, 8.5f);
    hero_.cancelOnDamage();
    combat_.skills.mountainWindup = 0.0f;

    float dir = (hero_.pos.x >= knockFrom.x) ? 1.0f : -1.0f;
    hero_.vel = {dir * 260.0f, -290.0f};
    soulVessel_.addImpulse(dir * 4.5f, 3.4f);
    audio_.playSfx(SfxId::Hurt); triggerHapticPattern(HapticPattern::HurtHit);
    vfx_.spawnBurst(rng_, hero_.pos, 16, 90.f, 240.f, {1.0f, 0.28f, 0.45f, 1.0f}, 240.f);
    events_.emit({EventKind::PlayerHurt, hero_.pos, {dir, 0.0f}, dmg, hero_.hp <= 0, pd_.curRoomId});

    if (pd_.hasJade(JadeId::ThornsOfAgony) && hero_.hp > 0) {
        vfx_.spawnRing(hero_.pos, 135.0f, 0.36f, {0.42f, 1.0f, 0.72f, 1.0f});
        vfx_.spawnBurst(rng_, hero_.pos, 22, 120.f, 340.f, {0.48f, 1.0f, 0.75f, 1.0f}, 100.f);
        Rect nova{hero_.pos.x - 125.0f, hero_.pos.y - 125.0f, 250.0f, 250.0f};
        for (auto& e : combat_.enemies) {
            if (e.alive && nova.intersects(e.bounds())) {
                damageEnemy(e, 3, true, 0, "", HitTag::Skill | HitTag::BreakShield);
            }
        }
        if (isCurrentBossActive() && nova.intersects(currentBossBounds())) damageCurrentBoss(3, false, hero_.pos);
    }

    if (hero_.hp <= 0) hero_.pendingRespawn = true;
}

// =========================================================================
// SPIRIT BUTTERFLY (L2 — NINE SOLS MYSTIC NYMPH!)
// =========================================================================

void Game::toggleButterfly() {
    if (hero_.butterfly.active) {
        disconnectButterfly(ButterflyBreakReason::Manual);
        return;
    }
    hero_.transitionTo(HeroStateId::Butterfly);
    Vec2 candidate = hero_.pos + Vec2{hero_.facing * 20.0f, -14.0f};
    Rect bfBox{candidate.x - ButterflyRuntime::kHalfSize, candidate.y - ButterflyRuntime::kHalfSize,
               ButterflyRuntime::kHalfSize * 2.0f, ButterflyRuntime::kHalfSize * 2.0f};
    hero_.butterfly.pos = physics_.canOccupy(bfBox, CollisionLayer::kButterflySolid, true, 8.0f)
                        ? candidate : (hero_.pos + Vec2{0.0f, -10.0f});
    hero_.butterfly.vel = {0.0f, 0.0f};
    hero_.butterfly.warn = 0.0f;
    hero_.butterfly.hackTimer = 0.0f;
    hero_.butterfly.wingPhase = 0.0f;
    hero_.butterfly.tilt = 0.0f;
    hero_.butterfly.speedNorm = 0.0f;
    hero_.butterfly.summonFlash = 1.0f;
    hero_.butterfly.snapFlash = 0.0f;
    hero_.butterfly.spawnGrace = 0.14f;
    hero_.butterfly.hasHackTarget = false;
    hero_.butterfly.resetTrail(hero_.butterfly.pos);
    hero_.vel.x = 0.0f;
    audio_.playSfx(SfxId::ButterflySummon, 0.0f, 1.05f);
    triggerHapticPattern(HapticPattern::ButterflySummon);
    vfx_.addShake(0.08f, 2.2f);
    vfx_.spawnRing(hero_.pos, 64.0f, 0.34f, {0.35f, 1.0f, 0.92f, 0.95f});
    vfx_.spawnRing(hero_.pos, 40.0f, 0.24f, {0.98f, 0.86f, 0.38f, 0.86f});
}

void Game::disconnectButterfly(ButterflyBreakReason reason) {
    if (!hero_.butterfly.active) return;
    Vec2 lastBp = hero_.butterfly.pos;
    hero_.transitionTo(HeroStateId::Locomotion);
    hero_.butterfly.summonFlash = 0.0f;

    if (reason == ButterflyBreakReason::Manual) {
        vfx_.spawnBurst(rng_, lastBp, 10, 45.f, 140.f, {0.42f, 1.0f, 0.96f, 0.82f}, 0.0f);
        audio_.playSfx(SfxId::ButterflySnap, 0.0f, 0.45f);
        triggerHaptics(12, 75);
        return;
    }

    bool byHit = (reason == ButterflyBreakReason::ButterflyHurt);
    hero_.butterfly.snapFlash = 1.0f;
    hero_.butterfly.snapWasHit = (byHit || reason == ButterflyBreakReason::HeroHurt);

    if (byHit) {
        time_.requestHitstop(0.048f);
        vfx_.addShake(0.22f, 7.2f);
        vfx_.spawnRing(lastBp, 88.0f, 0.32f, {1.0f, 0.28f, 0.26f, 0.96f});
        vfx_.spawnRing(lastBp, 56.0f, 0.22f, {0.42f, 1.0f, 0.94f, 0.90f});
        vfx_.spawnBurst(rng_, lastBp, 18, 85.f, 240.f, {1.0f, 0.36f, 0.26f, 1.0f}, 45.f);
        vfx_.spawnBurst(rng_, lastBp, 12, 65.f, 190.f, {0.42f, 1.0f, 0.96f, 0.95f}, 0.f);
        audio_.playSfx(SfxId::ButterflySnap, 0.0f, 1.25f);
        triggerHapticPattern(HapticPattern::ButterflySnap);
        showBanner("玄蝶受击中断", "灵蝶受损溃散，链接已中断并回归本体", 2.1f);
    } else if (reason == ButterflyBreakReason::HeroHurt) {
        vfx_.spawnBurst(rng_, lastBp, 14, 60.f, 180.f, {1.0f, 0.42f, 0.36f, 0.92f}, 0.0f);
        audio_.playSfx(SfxId::ButterflySnap, 0.0f, 1.10f);
        triggerHapticPattern(HapticPattern::ButterflySnap);
        showBanner("灵蝶链接受击中断", "本体遭受攻击，灵蝶已紧急回归！", 2.0f);
    } else {
        vfx_.addShake(0.14f, 4.2f);
        vfx_.spawnRing(lastBp, 68.0f, 0.26f, {1.0f, 0.56f, 0.24f, 0.90f});
        vfx_.spawnBurst(rng_, lastBp, 14, 60.f, 180.f, {0.42f, 1.0f, 0.96f, 0.95f}, 0.0f);
        audio_.playSfx(SfxId::ButterflySnap, 0.0f, 0.95f);
        triggerHaptics(16, 80);
        showBanner("灵蝶链接中断", "超出灵脉感知距离，灵蝶已返回本体", 2.0f);
    }
}

bool Game::checkButterflyDamage() {
    if (!hero_.butterfly.active || hero_.butterfly.spawnGrace > 0.0f) return false;
    Rect bfBox = hero_.butterfly.bounds();

    int tx0 = std::max(0, static_cast<int>(bfBox.left() / kTileSize));
    int tx1 = std::min(room_.cols - 1, static_cast<int>(bfBox.right() / kTileSize));
    int ty0 = std::max(0, static_cast<int>(bfBox.top() / kTileSize));
    int ty1 = std::min(room_.rows - 1, static_cast<int>(bfBox.bottom() / kTileSize));
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            TileType t = room_.tileAt(tx, ty);
            if ((t == TileType::SpikeUp || t == TileType::SpikeDown) && bfBox.intersects(tileSpikeBox(tx, ty, t))) {
                return true;
            }
        }
    }
    for (const auto& e : combat_.enemies) {
        if (e.alive && !e.indestructible && bfBox.intersects(e.bounds())) return true;
    }
    if (isCurrentBossActive() && bfBox.intersects(currentBossBounds())) return true;
    return false;
}

void Game::updateButterfly(float dt) {
    hero_.vel.x = approach(hero_.vel.x, 0.0f, 2400.0f * dt);
    hero_.vel.y = std::min(cfg_.maxFallSpeed, hero_.vel.y + cfg_.gravity * dt);
    moveAndCollidePlayer(dt);

    if (input_.pressed(Action::Butterfly) || input_.pressed(Action::Cancel)) {
        disconnectButterfly(ButterflyBreakReason::Manual);
        return;
    }
    if (hero_.butterfly.spawnGrace > 0.0f) {
        hero_.butterfly.spawnGrace = std::max(0.0f, hero_.butterfly.spawnGrace - dt);
    }

    float mx = input_.moveX(), my = input_.moveY();
    Vec2 move{mx, my};
    if (move.lenSq() > 1.0f) move = move.normalized();
    float spd = 315.0f;

    KinematicBody bfBody;
    bfBody.pos = hero_.butterfly.pos;
    bfBody.vel = move * spd;
    bfBody.halfW = ButterflyRuntime::kHalfSize;
    bfBody.halfH = ButterflyRuntime::kHalfSize;
    bfBody.solidMask = CollisionLayer::kButterflySolid;
    bfBody.collideOneWay = false;
    bfBody.enableSlopes = false;
    bfBody.wallProbeDist = 1.0f;
    ContactState bfContact;
    Vec2 prevPos = hero_.butterfly.pos;
    physics_.moveAndCollide(bfBody, dt, bfContact);
    hero_.butterfly.pos.x = clampf(bfBody.pos.x, 12.f, room_.widthPx() - 12.f);
    hero_.butterfly.pos.y = clampf(bfBody.pos.y, 12.f, room_.heightPx() - 12.f);

    if (checkButterflyDamage()) {
        disconnectButterfly(ButterflyBreakReason::ButterflyHurt);
        return;
    }

    // Pure presentation-layer animation state (wing beat, banking tilt, holographic trail)
    if (dt > 1e-4f) {
        Vec2 actualVel = (hero_.butterfly.pos - prevPos) * (1.0f / dt);
        hero_.butterfly.vel = actualVel;
        float spdNorm = clampf(actualVel.len() / spd, 0.0f, 1.0f);
        hero_.butterfly.speedNorm = approach(hero_.butterfly.speedNorm, spdNorm, dt * 8.0f);
        float targetTilt = clampf((actualVel.x / spd) * 0.42f, -0.42f, 0.42f);
        hero_.butterfly.tilt = approach(hero_.butterfly.tilt, targetTilt, dt * 4.2f);
    }
    hero_.butterfly.wingPhase += dt * lerpf(16.5f, 34.0f, hero_.butterfly.speedNorm);
    if (hero_.butterfly.wingPhase > kTwoPi) hero_.butterfly.wingPhase -= kTwoPi;
    hero_.butterfly.trailSampleTimer += dt;
    if (hero_.butterfly.trailSampleTimer >= 0.022f) {
        hero_.butterfly.trailSampleTimer = 0.0f;
        hero_.butterfly.pushTrail(hero_.butterfly.pos);
    }

    if (rng_.next01() < 0.28f) {
        vfx_.spawnParticle(hero_.butterfly.pos + Vec2{rng_.range(-6.f, 6.f), rng_.range(-4.f, 6.f)},
                           {rng_.range(-14.f, 14.f), rng_.range(-18.f, 10.f)},
                           rng_.range(1.2f, 2.4f), 0.34f,
                           lerpColor({0.36f, 0.98f, 0.92f, 0.80f}, {1.0f, 0.86f, 0.38f, 0.85f}, rng_.next01() < 0.28f ? 1.0f : 0.0f),
                           0.0f);
    }

    float dist = (hero_.butterfly.pos - hero_.pos).len();
    float ratio = dist / kButterflyMaxDist;
    hero_.butterfly.warn = clampf((ratio - 0.72f) / 0.28f, 0.0f, 1.0f);
    if (dist > kButterflyMaxDist) {
        disconnectButterfly(ButterflyBreakReason::OutOfRange);
        return;
    }

    int cx = static_cast<int>(hero_.butterfly.pos.x / kTileSize);
    int cy = static_cast<int>(hero_.butterfly.pos.y / kTileSize);
    bool nearNode = false;
    int nodeTx = -1, nodeTy = -1;
    for (int ty = std::max(0, cy - 1); ty <= std::min(room_.rows - 1, cy + 1); ++ty) {
        for (int tx = std::max(0, cx - 1); tx <= std::min(room_.cols - 1, cx + 1); ++tx) {
            if (room_.tileAt(tx, ty) == TileType::SpiritNode) {
                nearNode = true; nodeTx = tx; nodeTy = ty;
            }
        }
    }
    hero_.butterfly.hasHackTarget = nearNode;
    if (nearNode) {
        hero_.butterfly.hackTargetPos = {(nodeTx + 0.5f) * kTileSize, (nodeTy + 0.5f) * kTileSize};
        hero_.butterfly.hackTimer += dt;
        bool triggerNow = input_.pressed(Action::Confirm) || input_.pressed(Action::Slash) || hero_.butterfly.hackTimer >= 0.36f;
        if (triggerNow) {
            hero_.butterfly.hackTimer = 0.0f;
            room_.setTile(nodeTx, nodeTy, TileType::Empty);
            pd_.brokenTiles.insert(pd_.curRoomId + ":" + std::to_string(nodeTx) + ":" + std::to_string(nodeTy));
            Vec2 np{(nodeTx + 0.5f) * kTileSize, (nodeTy + 0.5f) * kTileSize};
            audio_.playSfx(SfxId::Unlock);
            triggerHapticPattern(HapticPattern::AbilityUnlock);
            vfx_.spawnRing(np, 155.0f, 0.52f, {0.38f, 1.0f, 0.95f, 1.0f});
            vfx_.spawnBurst(rng_, np, 28, 80.f, 280.f, {0.55f, 1.0f, 0.98f, 1.0f}, 60.f);
            for (const auto& lnk : room_.nodeLinks) {
                if (lnk.nodeCol != nodeTx || lnk.nodeRow != nodeTy) continue;
                Vec2 groupPos = np;
                for (int rr = 0; rr < room_.rows; ++rr) {
                    for (int cc = 0; cc < room_.cols; ++cc) {
                        if (room_.breakableGroupAt(cc, rr) == lnk.targetGroupId &&
                            room_.tileAt(cc, rr) == TileType::BreakableWall) {
                            groupPos = {(cc + 0.5f) * kTileSize, (rr + 0.5f) * kTileSize};
                            break;
                        }
                    }
                }
                if (breakTileGroup(lnk.targetGroupId)) {
                    for (int s = 1; s <= 10; ++s) {
                        Vec2 pt = np + (groupPos - np) * (static_cast<float>(s) / 11.0f);
                        vfx_.spawnParticle(pt, {0.f, -20.f}, 3.6f, 0.42f, {0.42f, 1.0f, 0.96f, 0.95f}, 0.f);
                    }
                }
            }
            showBanner("灵蝶共鸣骇入成功！", "附近的封印岩壁已远程解除！", 2.8f);
            writeSaveFile();
        }
    } else {
        hero_.butterfly.hackTimer = 0.0f;
    }

    camPos_ = camera_.updateFollowPoint(dt, hero_.butterfly.pos, room_.widthPx(), room_.heightPx(), 8.0f);
}

} // namespace gd
