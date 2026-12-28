#include "boss.h"
#include "audio.h"
#include <cmath>
#include <algorithm>

namespace gd {

void BossBlighthorn::reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float floorY) {
    active_ = false;
    state_ = BossState::Dormant;
    pos_ = {spawnPos.x, floorY - h_ * 0.5f};
    vel_ = {0.0f, 0.0f};
    arenaL_ = arenaLeft;
    arenaR_ = arenaRight;
    floorY_ = floorY;
    hp_ = maxHp_ = 95;
    staggerAccum_ = 0;
    phase_ = 1;
    facing_ = -1;
    chargeRepeatsLeft_ = 0;
    attackCycle_ = 0;
    timer_ = 0.0f;
    hurtFlash_ = 0.0f;
    animTime_ = 0.0f;
    shockwaves_.clear();
    crystals_.clear();
    spikes_.clear();
}

void BossBlighthorn::wakeUp(const BossCallbacks& cb) {
    if (active_ || state_ == BossState::Defeated) return;
    active_ = true;
    state_ = BossState::IntroRoar;
    timer_ = 1.15f;
    if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossRoar), 0.0f, 1.0f);
    if (cb.shake)   cb.shake(cb.ctx, 11.0f);
    if (cb.haptics) cb.haptics(cb.ctx, 120, 210);
    if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 210.0f, 0.6f, {1.0f, 0.25f, 0.45f, 0.9f});
}

bool BossBlighthorn::canHurtPlayer() const {
    return active_ &&
           state_ != BossState::Dormant &&
           state_ != BossState::IntroRoar &&
           state_ != BossState::Dying &&
           state_ != BossState::Defeated;
}

bool BossBlighthorn::checkPlayerHit(const Rect& pr, Vec2& outHazardPos,
                                    int& outDamage, bool& outAllowSharpShadow) const {
    if (canHurtPlayer() && pr.intersects(bodyBounds())) {
        outHazardPos = pos_;
        outDamage = isHeavyBodyAttack() ? 2 : 1;
        outAllowSharpShadow = true;
        return true;
    }
    for (const auto& sw : shockwaves_) {
        if (pr.intersects({sw.pos.x - sw.w * 0.5f, sw.pos.y - sw.h * 0.5f, sw.w, sw.h})) {
            outHazardPos = sw.pos;
            outDamage = 2;
            outAllowSharpShadow = false;
            return true;
        }
    }
    for (const auto& fc : crystals_) {
        if (fc.falling && pr.intersects({fc.x - 9.f, fc.y - 14.f, 18.f, 30.f})) {
            outHazardPos = {fc.x, fc.y};
            outDamage = 1;
            outAllowSharpShadow = false;
            return true;
        }
    }
    for (const auto& sp : spikes_) {
        if (sp.active && pr.intersects({sp.x - 18.f, sp.floorY - sp.height, 36.f, sp.height})) {
            outHazardPos = {sp.x, sp.floorY - 24.f};
            outDamage = 1;
            outAllowSharpShadow = false;
            return true;
        }
    }
    return false;
}

bool BossBlighthorn::takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) {
    if (!active_ || state_ == BossState::Dormant || state_ == BossState::Dying || state_ == BossState::Defeated) {
        return false;
    }
    hp_ = std::max(0, hp_ - dmg);
    hurtFlash_ = 0.14f;

    if (cb.spawnParticle) {
        for (int i = 0; i < (parryStagger ? 18 : 8); ++i) {
            float a = rng_.range(0.0f, kTwoPi);
            float spd = rng_.range(90.0f, parryStagger ? 340.0f : 220.0f);
            Color c = (i % 2 == 0) ? Color{1.0f, 0.32f, 0.52f, 1.0f} : Color{0.45f, 0.95f, 1.0f, 1.0f};
            cb.spawnParticle(cb.ctx, pos_ + (hitFrom - pos_) * 0.25f,
                             {std::cos(a) * spd, std::sin(a) * spd - 40.0f},
                             rng_.range(2.5f, 5.5f), rng_.range(0.25f, 0.55f), c, 320.0f);
        }
    }

    if (hp_ <= 0) {
        state_ = BossState::Dying;
        timer_ = 2.2f;
        vel_ = {0.0f, 0.0f};
        shockwaves_.clear();
        crystals_.clear();
        spikes_.clear();
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossRoar), 0.0f, 1.15f);
        if (cb.shake)   cb.shake(cb.ctx, 14.0f);
        if (cb.haptics) cb.haptics(cb.ctx, 180, 240);
        return true;
    }

    // Phase transitions at 65% and 30% HP
    int targetPhase = (hp_ <= maxHp_ * 30 / 100) ? 3 : ((hp_ <= maxHp_ * 65 / 100) ? 2 : 1);
    if (targetPhase > phase_) {
        phase_ = targetPhase;
        state_ = BossState::PhaseShift;
        timer_ = 1.45f;
        vel_ = {0.0f, 0.0f};
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossRoar), 0.0f, 1.0f);
        if (cb.shake)   cb.shake(cb.ctx, 12.0f);
        if (cb.haptics) cb.haptics(cb.ctx, 140, 220);
        if (cb.spawnRing) {
            Color rc = (phase_ == 3) ? Color{1.0f, 0.78f, 0.30f, 1.0f} : Color{0.92f, 0.25f, 0.65f, 1.0f};
            cb.spawnRing(cb.ctx, pos_, 240.0f, 0.55f, rc);
        }
        return true;
    }

    // Reflected/Bashed orb (parryStagger) or accumulated Poise Break staggers Boss; ordinary heavy spells only build poise!
    staggerAccum_ += dmg;
    bool poiseBreak = (staggerAccum_ >= 24);
    if ((parryStagger || poiseBreak) && state_ != BossState::PhaseShift && state_ != BossState::Staggered) {
        staggerAccum_ = 0;
        state_ = BossState::Staggered;
        timer_ = poiseBreak ? 2.15f : 1.75f;
        vel_ = {0.0f, 0.0f};
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossStagger), 0.0f, 1.0f);
        if (cb.haptics) cb.haptics(cb.ctx, 90, 210);
        if (cb.shake)   cb.shake(cb.ctx, 8.0f);
        if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 190.0f, 0.50f, {0.42f, 1.0f, 0.92f, 1.0f});
    }
    return true;
}

void BossBlighthorn::chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb) {
    facing_ = (playerPos.x >= pos_.x) ? 1 : -1;
    attackCycle_++;

    // Phase 3 periodically spawns safe-lane ground corruption spikes
    if (phase_ == 3 && (attackCycle_ % 2 == 0)) {
        float span = arenaR_ - arenaL_;
        int safeSlot = static_cast<int>(rng_.nextU32() % 4);
        for (int i = 0; i < 4; ++i) {
            if (i == safeSlot) continue;
            CorruptionSpike sp;
            sp.x = arenaL_ + span * (0.14f + 0.24f * static_cast<float>(i));
            sp.floorY = floorY_;
            sp.warnTimer = 0.78f;
            sp.activeTimer = 1.05f;
            sp.height = 56.0f;
            spikes_.push_back(sp);
        }
    }

    int roll = attackCycle_ % (phase_ == 1 ? 3 : 4);
    if (roll == 0) {
        // Charge attack (Phase 2/3 does a double reverse charge!)
        state_ = BossState::TelegraphCharge;
        timer_ = (phase_ >= 3) ? 0.48f : 0.56f;
        chargeRepeatsLeft_ = (phase_ >= 2) ? 2 : 1;
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossRoar), 0.0f, 0.55f);
    } else if (roll == 1) {
        // Falling crystal spikes with bright overhead telegraphs
        state_ = BossState::TelegraphCrystal;
        timer_ = 0.88f;
        int count = (phase_ == 1) ? 3 : (phase_ == 2 ? 4 : 5);
        for (int i = 0; i < count; ++i) {
            FallingCrystal fc;
            float bias = (i == 0) ? playerPos.x : rng_.range(arenaL_ + 60.0f, arenaR_ - 60.0f);
            fc.x = clampf(bias, arenaL_ + 50.0f, arenaR_ - 50.0f);
            fc.y = floorY_ - 360.0f;
            fc.targetFloorY = floorY_;
            fc.warnTimer = 0.62f + 0.14f * static_cast<float>(i);
            crystals_.push_back(fc);
        }
        if (cb.shake) cb.shake(cb.ctx, 6.0f);
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::SlamImpact), 0.0f, 0.65f);
    } else if (roll == 2) {
        // Leap Slam + dual shockwaves (with clear landing reticle!)
        state_ = BossState::TelegraphLeap;
        timer_ = 0.52f;
        leapTargetX_ = clampf(playerPos.x, arenaL_ + w_ * 0.65f, arenaR_ - w_ * 0.65f);
    } else {
        // Phase 2 & 3: Hover in center and unleash Spiral Orb Ring with 2 Parryable cyan orbs!
        state_ = BossState::HoverOrbs;
        hoverTarget_ = {(arenaL_ + arenaR_) * 0.5f, floorY_ - 190.0f};
        timer_ = 1.95f;
        orbsFired_ = 0;
    }
}

void BossBlighthorn::update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) {
    if (!active_) return;
    animTime_ += dt;
    if (hurtFlash_ > 0.0f) hurtFlash_ = std::max(0.0f, hurtFlash_ - dt);

    auto moveGroundedBoss = [&](bool allowOneWay) -> ContactState {
        KinematicBody kb;
        kb.pos = pos_;
        kb.vel = vel_;
        kb.halfW = w_ * 0.5f;
        kb.halfH = h_ * 0.5f;
        kb.solidMask = CollisionLayer::Solid | CollisionLayer::MovingSolid | CollisionLayer::Slope;
        kb.collideOneWay = allowOneWay;
        kb.wallProbeDist = 2.0f;
        ContactState cs;
        physics.moveAndCollide(kb, dt, cs);
        pos_ = kb.pos;
        vel_ = kb.vel;
        pos_.x = clampf(pos_.x, arenaL_ + w_ * 0.55f, arenaR_ - w_ * 0.55f);
        if (pos_.y > floorY_ - h_ * 0.5f) {
            pos_.y = floorY_ - h_ * 0.5f;
            vel_.y = 0.0f;
            cs.onGround = true;
        }
        return cs;
    };

    // Update shockwaves — ARENA MECHANIC (ground-traveling wave bounded by arenaL_/arenaR_ & lifetime):
    // Intentionally traverses ground features without wall-despawn (see boss.h BOSS PROJECTILE CONTRACT #2).
    for (auto& sw : shockwaves_) {
        sw.pos.x += sw.vx * dt;
        sw.life -= dt;
        if (sw.life <= 0.0f || sw.pos.x < arenaL_ - 20.0f || sw.pos.x > arenaR_ + 20.0f) {
            sw.alive = false;
        }
    }
    shockwaves_.erase(std::remove_if(shockwaves_.begin(), shockwaves_.end(),
        [](const BossShockwave& s) { return !s.alive; }), shockwaves_.end());

    // Update falling crystals — ARENA MECHANIC (fixed telegraphed targetFloorY impact point):
    // Intentionally falls to targetFloorY (landing warning circles are on the arena floor).
    for (auto& fc : crystals_) {
        if (!fc.falling) {
            fc.warnTimer -= dt;
            if (fc.warnTimer <= 0.0f) {
                fc.falling = true;
                fc.vy = 260.0f;
            }
        } else {
            fc.vy += 1750.0f * dt;
            fc.y += fc.vy * dt;
            if (fc.y >= fc.targetFloorY - 14.0f) {
                fc.alive = false;
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::WallBreak), 0.0f, 0.45f);
                if (cb.shake)   cb.shake(cb.ctx, 4.5f);
                if (cb.spawnParticle) {
                    for (int k = 0; k < 10; ++k) {
                        float a = rng_.range(-kPi, 0.0f);
                        float spd = rng_.range(80.0f, 240.0f);
                        cb.spawnParticle(cb.ctx, {fc.x, fc.targetFloorY - 6.0f},
                                         {std::cos(a) * spd, std::sin(a) * spd},
                                         rng_.range(2.5f, 5.0f), 0.4f, {1.0f, 0.35f, 0.55f, 1.0f}, 420.0f);
                    }
                }
            }
        }
    }
    crystals_.erase(std::remove_if(crystals_.begin(), crystals_.end(),
        [](const FallingCrystal& c) { return !c.alive; }), crystals_.end());

    // Update corruption spikes
    for (auto& sp : spikes_) {
        if (!sp.active) {
            sp.warnTimer -= dt;
            if (sp.warnTimer <= 0.0f) {
                sp.active = true;
                if (cb.shake) cb.shake(cb.ctx, 4.0f);
            }
        } else {
            sp.activeTimer -= dt;
            if (sp.activeTimer <= 0.0f) sp.alive = false;
        }
    }
    spikes_.erase(std::remove_if(spikes_.begin(), spikes_.end(),
        [](const CorruptionSpike& s) { return !s.alive; }), spikes_.end());

    // Boss state machine
    timer_ -= dt;
    switch (state_) {
        case BossState::IntroRoar:
            if (timer_ <= 0.0f) {
                state_ = BossState::Idle;
                timer_ = 0.55f;
            }
            break;

        case BossState::Idle:
            facing_ = (playerPos.x >= pos_.x) ? 1 : -1;
            // Keep grounded smoothly
            pos_.y = approach(pos_.y, floorY_ - h_ * 0.5f, 450.0f * dt);
            if (timer_ <= 0.0f) {
                chooseNextAttack(playerPos, cb);
            }
            break;

        case BossState::TelegraphCharge:
            pos_.y = floorY_ - h_ * 0.5f;
            if (timer_ <= 0.0f) {
                state_ = BossState::Charging;
                float spd = (phase_ == 1) ? 590.0f : (phase_ == 2 ? 680.0f : 740.0f);
                vel_ = {static_cast<float>(facing_) * spd, 0.0f};
                timer_ = 1.6f;
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::Dash), 0.0f, 1.0f);
                if (cb.haptics) cb.haptics(cb.ctx, 40, 140);
            }
            break;

        case BossState::Charging: {
            ContactState cs = moveGroundedBoss(false);
            if (cb.spawnParticle && rng_.next01() < 0.55f) {
                cb.spawnParticle(cb.ctx, {pos_.x - facing_ * 30.0f, floorY_ - 6.0f},
                                 {-vel_.x * 0.2f, rng_.range(-90.0f, -20.0f)},
                                 rng_.range(3.0f, 5.5f), 0.32f, {1.0f, 0.28f, 0.48f, 0.9f}, 240.0f);
            }
            bool hitWall = (facing_ < 0 && (cs.hitLeft || pos_.x <= arenaL_ + w_ * 0.55f + 1.0f)) ||
                           (facing_ > 0 && (cs.hitRight || pos_.x >= arenaR_ - w_ * 0.55f - 1.0f));
            if (hitWall || timer_ <= 0.0f) {
                pos_.x = clampf(pos_.x, arenaL_ + w_ * 0.55f, arenaR_ - w_ * 0.55f);
                vel_ = {0.0f, 0.0f};
                if (cb.shake)   cb.shake(cb.ctx, 8.5f);
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::SlamImpact), 0.0f, 0.75f);
                if (cb.haptics) cb.haptics(cb.ctx, 60, 180);
                chargeRepeatsLeft_--;
                if (chargeRepeatsLeft_ > 0) {
                    facing_ = (playerPos.x >= pos_.x) ? 1 : -1;
                    state_ = BossState::TelegraphCharge;
                    timer_ = 0.42f;
                } else {
                    state_ = BossState::WallStun;
                    timer_ = (phase_ == 3) ? 0.90f : 1.05f; // Fair attack window!
                }
            }
            break;
        }

        case BossState::WallStun:
            if (timer_ <= 0.0f) {
                state_ = BossState::Idle;
                timer_ = 0.35f;
            }
            break;

        case BossState::TelegraphCrystal:
            if (timer_ <= 0.0f) {
                state_ = BossState::Idle;
                timer_ = 0.65f;
            }
            break;

        case BossState::TelegraphLeap:
            facing_ = (leapTargetX_ >= pos_.x) ? 1 : -1;
            if (timer_ <= 0.0f) {
                state_ = BossState::Leaping;
                float dx = clampf(leapTargetX_ - pos_.x, -420.0f, 420.0f);
                vel_.x = dx / 0.72f;
                vel_.y = -680.0f;
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::Jump), 0.0f, 1.0f);
            }
            break;

        case BossState::Leaping: {
            vel_.y += 1880.0f * dt;
            ContactState cs = moveGroundedBoss(false);
            if (cs.onGround || pos_.y >= floorY_ - h_ * 0.5f) {
                pos_.y = std::min(pos_.y, floorY_ - h_ * 0.5f);
                vel_ = {0.0f, 0.0f};
                if (cb.shake)   cb.shake(cb.ctx, 10.0f);
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::SlamImpact), 0.0f, 1.0f);
                if (cb.haptics) cb.haptics(cb.ctx, 85, 220);
                if (cb.spawnRing) cb.spawnRing(cb.ctx, {pos_.x, pos_.y + h_ * 0.5f}, 160.0f, 0.4f, {1.0f, 0.30f, 0.48f, 0.9f});

                float groundY = pos_.y + h_ * 0.5f;
                float waveSpd = (phase_ == 1) ? 310.0f : (phase_ == 2 ? 360.0f : 400.0f);
                float waveH = (phase_ == 3) ? 54.0f : 38.0f;
                shockwaves_.push_back({{pos_.x - 28.0f, groundY - waveH * 0.5f}, -waveSpd, 26.0f, waveH, 2.2f, true});
                shockwaves_.push_back({{pos_.x + 28.0f, groundY - waveH * 0.5f},  waveSpd, 26.0f, waveH, 2.2f, true});

                state_ = BossState::Idle;
                timer_ = (phase_ == 3) ? 0.78f : 0.92f;
            }
            break;
        }

        case BossState::HoverOrbs: {
            pos_.x = lerpf(pos_.x, hoverTarget_.x, std::min(1.0f, dt * 4.5f));
            pos_.y = lerpf(pos_.y, hoverTarget_.y, std::min(1.0f, dt * 4.5f));
            if (orbsFired_ == 0 && timer_ < 1.30f) {
                orbsFired_ = 1;
                int count = 6;
                float baseA = std::atan2(playerPos.y - pos_.y, playerPos.x - pos_.x);
                for (int i = 0; i < count; ++i) {
                    float a = baseA + (static_cast<float>(i) / count) * kTwoPi;
                    bool parry = (i == 0 || i == 3); // 2 bright cyan parryable spirit orbs!
                    Color col = parry ? Color{0.25f, 1.0f, 0.92f, 1.0f} : Color{1.0f, 0.25f, 0.52f, 1.0f};
                    float spd = parry ? 235.0f : 265.0f;
                    if (cb.spawnProjectile) {
                        cb.spawnProjectile(cb.ctx, pos_, {std::cos(a) * spd, std::sin(a) * spd}, parry, col);
                    }
                }
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::DoubleJump), 0.0f, 0.8f);
            }
            if (timer_ <= 0.0f) {
                state_ = BossState::Leaping;
                leapTargetX_ = pos_.x;
                vel_ = {0.0f, 120.0f};
            }
            break;
        }

        case BossState::PhaseShift:
            pos_.y = approach(pos_.y, floorY_ - h_ * 0.5f, 380.0f * dt);
            if (cb.spawnParticle && rng_.next01() < 0.7f) {
                float a = rng_.range(0.0f, kTwoPi);
                float spd = rng_.range(70.0f, 220.0f);
                Color pc = (phase_ == 3) ? Color{1.0f, 0.82f, 0.30f, 1.0f} : Color{0.92f, 0.28f, 0.72f, 1.0f};
                cb.spawnParticle(cb.ctx, pos_, {std::cos(a) * spd, std::sin(a) * spd},
                                 rng_.range(3.0f, 6.0f), 0.45f, pc, -40.0f);
            }
            if (timer_ <= 0.0f) {
                state_ = BossState::Idle;
                timer_ = 0.45f;
            }
            break;

        case BossState::Staggered:
            pos_.y = approach(pos_.y, floorY_ - h_ * 0.5f, 520.0f * dt);
            if (timer_ <= 0.0f) {
                state_ = BossState::Idle;
                timer_ = 0.35f;
            }
            break;

        case BossState::Dying:
            if (cb.spawnParticle && rng_.next01() < 0.85f) {
                float a = rng_.range(0.0f, kTwoPi);
                float spd = rng_.range(120.0f, 380.0f);
                Color pc = (rng_.next01() < 0.5f) ? Color{0.35f, 1.0f, 0.90f, 1.0f} : Color{1.0f, 0.88f, 0.45f, 1.0f};
                cb.spawnParticle(cb.ctx, pos_ + Vec2{rng_.range(-35.f, 35.f), rng_.range(-25.f, 25.f)},
                                 {std::cos(a) * spd, std::sin(a) * spd},
                                 rng_.range(3.5f, 7.5f), rng_.range(0.4f, 0.85f), pc, 120.0f);
            }
            if (timer_ <= 0.0f) {
                state_ = BossState::Defeated;
                if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 420.0f, 0.85f, {0.42f, 1.0f, 0.92f, 1.0f});
                if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::Unlock), 0.0f, 1.2f);
                if (cb.shake)     cb.shake(cb.ctx, 16.0f);
                if (cb.haptics)   cb.haptics(cb.ctx, 220, 255);
            }
            break;

        default: break;
    }
}

void BossBlighthorn::render(Renderer& r, float timeSec) const {
    if (state_ == BossState::Defeated) return;

    // 1. Render falling crystal telegraphs & shards
    for (const auto& fc : crystals_) {
        if (!fc.falling) {
            float pulse = 0.35f + 0.35f * std::sin(timeSec * 22.0f);
            r.drawRect(fc.x - 10.0f, fc.y, 20.0f, fc.targetFloorY - fc.y, {1.0f, 0.22f, 0.42f, pulse * 0.28f}, true);
            r.drawLine({fc.x, fc.y}, {fc.x, fc.targetFloorY}, 2.5f, {1.0f, 0.45f, 0.62f, pulse}, true);
            r.drawSoftGlow(fc.x, fc.targetFloorY - 4.0f, 28.0f, {1.0f, 0.25f, 0.45f, pulse * 0.8f});
        } else {
            r.drawTriangle({fc.x, fc.y + 20.0f}, {fc.x - 11.0f, fc.y - 16.0f}, {fc.x + 11.0f, fc.y - 16.0f},
                           {1.0f, 0.35f, 0.55f, 1.0f}, true);
            r.drawTriangle({fc.x, fc.y + 14.0f}, {fc.x - 6.0f, fc.y - 10.0f}, {fc.x + 6.0f, fc.y - 10.0f},
                           {1.0f, 0.85f, 0.92f, 1.0f}, true);
        }
    }

    // 2. Render floor corruption spikes
    for (const auto& sp : spikes_) {
        if (!sp.active) {
            float p = 0.4f + 0.4f * std::sin(timeSec * 24.0f);
            r.drawRect(sp.x - 24.0f, sp.floorY - 8.0f, 48.0f, 8.0f, {1.0f, 0.22f, 0.42f, p}, true);
            r.drawSoftGlow(sp.x, sp.floorY - 4.0f, 36.0f, {1.0f, 0.20f, 0.40f, p * 0.7f});
        } else {
            for (int k = -1; k <= 1; ++k) {
                float sx = sp.x + k * 14.0f;
                float sh = (k == 0) ? sp.height : sp.height * 0.78f;
                r.drawTriangle({sx, sp.floorY - sh}, {sx - 9.0f, sp.floorY}, {sx + 9.0f, sp.floorY},
                               {0.92f, 0.16f, 0.38f, 1.0f}, true);
                r.drawTriangle({sx, sp.floorY - sh * 0.85f}, {sx - 4.0f, sp.floorY}, {sx + 4.0f, sp.floorY},
                               {1.0f, 0.78f, 0.86f, 0.95f}, true);
            }
        }
    }

    // 3. Render ground shockwaves
    for (const auto& sw : shockwaves_) {
        float dir = (sw.vx >= 0.0f) ? 1.0f : -1.0f;
        r.drawSoftGlow(sw.pos.x, sw.pos.y, sw.h * 0.95f, {1.0f, 0.24f, 0.46f, 0.75f});
        r.drawTriangle({sw.pos.x + dir * 16.0f, sw.pos.y - sw.h * 0.5f},
                       {sw.pos.x - dir * 14.0f, sw.pos.y + sw.h * 0.5f},
                       {sw.pos.x + dir * 12.0f, sw.pos.y + sw.h * 0.5f},
                       {1.0f, 0.55f, 0.70f, 0.95f}, true);
    }

    // 4. Charge sightline & Leap landing reticle telegraphs
    if (state_ == BossState::TelegraphCharge) {
        float p = 0.5f + 0.5f * std::sin(timeSec * 36.0f);
        Vec2 endP{(facing_ > 0) ? arenaR_ : arenaL_, pos_.y + 6.0f};
        r.drawLine({pos_.x, pos_.y + 6.0f}, endP, 3.0f, {1.0f, 0.22f, 0.40f, 0.65f * p}, true);
    }
    if (state_ == BossState::TelegraphLeap || state_ == BossState::Leaping) {
        float p = 0.5f + 0.5f * std::sin(timeSec * 24.0f);
        r.drawRect(leapTargetX_ - 38.0f, floorY_ - 7.0f, 76.0f, 7.0f, {1.0f, 0.30f, 0.48f, 0.65f * p}, true);
        r.drawSoftGlow(leapTargetX_, floorY_ - 4.0f, 48.0f, {1.0f, 0.25f, 0.46f, 0.55f * p});
    }

    // 5. Render Boss body: Armored Giant Blighted Beetle「蚀根圣甲」
    float bob = (state_ == BossState::Staggered || state_ == BossState::WallStun)
                    ? std::sin(timeSec * 28.0f) * 2.5f
                    : std::sin(timeSec * 4.5f) * 3.0f;
    Vec2 c = {pos_.x, pos_.y + bob};

    Color auraCol = (phase_ == 1) ? Color{0.92f, 0.22f, 0.48f, 0.55f}
                  : (phase_ == 2) ? Color{0.85f, 0.18f, 0.92f, 0.65f}
                                  : Color{1.00f, 0.62f, 0.18f, 0.75f};
    if (state_ == BossState::Dormant) auraCol = {0.35f, 0.18f, 0.45f, 0.35f};

    r.drawSoftGlow(c.x, c.y, 116.0f, auraCol.withAlpha(r.hasActorAtlas() ? 0.26f : auraCol.a));

    if (r.hasActorAtlas()) {
        // P0 Hand-crafted Blighthorn Colossus Sprite (natively faces LEFT -> flipX when facing_ > 0!)
        float sx = 1.0f + std::sin(timeSec * 4.5f) * 0.025f;
        float sy = 1.0f - std::sin(timeSec * 4.5f) * 0.025f;
        float rot = (state_ == BossState::Charging) ? (facing_ * 0.07f)
                  : ((state_ == BossState::Staggered || state_ == BossState::WallStun) ? (-facing_ * 0.06f) : 0.0f);
        Color tint = (state_ == BossState::Dormant) ? Color{0.62f, 0.58f, 0.72f, 1.0f}
                   : (state_ == BossState::Staggered ? Color{0.78f, 1.0f, 0.96f, 1.0f}
                   : (phase_ == 3 ? Color{1.0f, 0.86f, 0.72f, 1.0f} : Color{1.0f, 1.0f, 1.0f, 1.0f}));
        float flash = clampf(hurtFlash_ / 0.14f, 0.0f, 1.0f);
        float footY = c.y + h_ * 0.5f + 8.0f;
        r.drawWorldSprite(ActorSpriteId::BossBlighthorn, c.x, footY, 134.0f, (facing_ > 0), true, sx, sy, rot, tint, flash);
        if (state_ == BossState::Staggered) {
            r.drawRing(c.x, c.y, 68.0f + std::sin(timeSec * 12.f) * 5.f, 0.10f, {0.38f, 1.0f, 0.94f, 0.85f}, true);
        }
        return;
    }

    Color shellCol = (hurtFlash_ > 0.0f) ? Color{1.0f, 0.96f, 0.98f, 1.0f}
                                         : Color{0.13f, 0.09f, 0.20f, 1.0f};
    Color rimCol   = (hurtFlash_ > 0.0f) ? Color{1.0f, 1.0f, 1.0f, 1.0f} : auraCol.withAlpha(0.95f);

    // Legs
    for (int i = -1; i <= 1; ++i) {
        float lx = c.x + i * 22.0f;
        float sway = std::sin(timeSec * 10.0f + i * 1.6f) * 4.0f;
        r.drawLine({lx, c.y + 14.0f}, {lx + sway, c.y + 34.0f}, 6.0f, {0.10f, 0.07f, 0.16f, 1.0f}, false);
    }

    // Armored carapace dome
    r.drawCircle(c.x, c.y + 2.0f, 36.0f, shellCol, false);
    r.drawCircle(c.x - facing_ * 14.0f, c.y + 5.0f, 28.0f, shellCol, false);

    // Glowing corrupted crystal spikes on back
    for (int i = 0; i < 3; ++i) {
        float bx = c.x - facing_ * (8.0f + i * 13.0f);
        float by = c.y - 24.0f + i * 5.0f;
        r.drawTriangle({bx - facing_ * 12.0f, by - 22.0f}, {bx - 7.0f, by + 6.0f}, {bx + 7.0f, by + 6.0f},
                       rimCol, true);
    }

    // Giant Twin Beetle Horns facing player
    Vec2 hornBase{c.x + facing_ * 26.0f, c.y - 6.0f};
    r.drawTriangle({hornBase.x + facing_ * 34.0f, hornBase.y - 16.0f},
                   {hornBase.x, hornBase.y - 10.0f},
                   {hornBase.x + facing_ * 4.0f, hornBase.y + 6.0f}, rimCol, true);
    r.drawTriangle({hornBase.x + facing_ * 24.0f, hornBase.y + 14.0f},
                   {hornBase.x, hornBase.y + 4.0f},
                   {hornBase.x, hornBase.y + 16.0f}, rimCol.scaled(0.85f), true);

    // Pulsing Heart Core on torso
    float corePulse = 9.0f + 2.5f * std::sin(timeSec * 8.0f);
    Color coreCol = (state_ == BossState::Staggered) ? Color{0.35f, 1.0f, 0.92f, 1.0f} : rimCol;
    r.drawCircle(c.x, c.y + 4.0f, corePulse, coreCol, true);
    r.drawCircle(c.x, c.y + 4.0f, corePulse * 0.55f, {1.0f, 0.96f, 0.98f, 1.0f}, true);

    // Fierce glowing eyes
    float ex = c.x + facing_ * 20.0f;
    r.drawCircle(ex, c.y - 4.0f, 5.2f, {1.0f, 0.92f, 0.55f, 1.0f}, true);
    r.drawCircle(ex - facing_ * 8.0f, c.y - 7.0f, 3.6f, {1.0f, 0.45f, 0.55f, 1.0f}, true);
}

} // namespace gd
