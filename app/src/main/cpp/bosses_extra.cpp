#include "bosses_extra.h"
#include "audio.h"
#include <algorithm>
#include <cmath>

namespace gd {

// =========================================================================
// BOSS #2: 幽丝剑姬 · VESPERA
// =========================================================================

void BossVespera::reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float floorY) {
    active_ = false;
    state_ = State::Dormant;
    pos_ = {spawnPos.x, floorY - 30.0f};
    vel_ = {0.0f, 0.0f};
    arenaL_ = arenaLeft;
    arenaR_ = arenaRight;
    floorY_ = floorY;
    hp_ = maxHp_ = 120;
    staggerAccum_ = 0;
    phase_ = 1;
    facing_ = -1;
    cycle_ = 0;
    timer_ = 0.0f;
    hurtFlash_ = 0.0f;
    needleActive_ = false;
    needleReturning_ = false;
    stormRadius_ = 0.0f;
    phantoms_.clear();
}

void BossVespera::wakeUp(const BossCallbacks& cb) {
    if (active_ || state_ == State::Defeated) return;
    active_ = true;
    state_ = State::Intro;
    timer_ = 0.95f;
    if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 1.1f);
    if (cb.haptics)   cb.haptics(cb.ctx, 80, 180);
    if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 190.0f, 0.50f, {0.95f, 0.35f, 0.65f, 0.95f});
}

bool BossVespera::takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) {
    if (!active_ || state_ == State::Dormant || state_ == State::Dying || state_ == State::Defeated) return false;
    hp_ = std::max(0, hp_ - dmg);
    hurtFlash_ = 0.13f;

    if (cb.spawnParticle) {
        for (int i = 0; i < (parryStagger ? 16 : 8); ++i) {
            float a = rng_.range(0.0f, kTwoPi);
            float spd = rng_.range(100.0f, 320.0f);
            Color c = (i % 2 == 0) ? Color{0.98f, 0.38f, 0.62f, 1.0f} : Color{0.85f, 0.98f, 1.0f, 1.0f};
            cb.spawnParticle(cb.ctx, pos_ + (hitFrom - pos_) * 0.2f,
                             {std::cos(a) * spd, std::sin(a) * spd},
                             rng_.range(2.2f, 4.8f), 0.38f, c, 200.0f);
        }
    }

    if (hp_ <= 0) {
        state_ = State::Dying;
        timer_ = 2.0f;
        vel_ = {0.0f, 0.0f};
        needleActive_ = false;
        stormRadius_ = 0.0f;
        phantoms_.clear();
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossStagger), 0.0f, 1.15f);
        if (cb.shake)   cb.shake(cb.ctx, 13.0f);
        if (cb.haptics) cb.haptics(cb.ctx, 160, 230);
        return true;
    }

    int targetPhase = (hp_ <= maxHp_ * 30 / 100) ? 3 : ((hp_ <= maxHp_ * 65 / 100) ? 2 : 1);
    if (targetPhase > phase_) {
        phase_ = targetPhase;
        state_ = State::PhaseShift;
        timer_ = 1.25f;
        vel_ = {0.0f, 0.0f};
        needleActive_ = false;
        stormRadius_ = 0.0f;
        if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::ShriekCast), 0.0f, 0.9f);
        if (cb.shake)     cb.shake(cb.ctx, 9.0f);
        if (cb.haptics)   cb.haptics(cb.ctx, 110, 200);
        if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 220.0f, 0.50f, {0.98f, 0.42f, 0.78f, 1.0f});
        return true;
    }

    staggerAccum_ += dmg;
    if ((parryStagger || staggerAccum_ >= 28) && state_ != State::PhaseShift && state_ != State::Staggered) {
        staggerAccum_ = 0;
        state_ = State::Staggered;
        timer_ = 1.85f;
        vel_ = {0.0f, 0.0f};
        needleActive_ = false;
        stormRadius_ = 0.0f;
        if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossStagger), 0.0f, 1.0f);
        if (cb.haptics)   cb.haptics(cb.ctx, 85, 200);
        if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 170.0f, 0.45f, {0.42f, 1.0f, 0.94f, 1.0f});
    }
    return true;
}

bool BossVespera::checkPlayerHit(const Rect& pr, Vec2& outHazardPos,
                                 int& outDamage, bool& outAllowSharpShadow) const {
    if (!active_ || state_ == State::Dormant || state_ == State::Intro ||
        state_ == State::Dying || state_ == State::Defeated) return false;

    outAllowSharpShadow = true;
    if (pr.intersects(bodyBounds())) {
        outHazardPos = pos_;
        outDamage = 1;
        return true;
    }
    if (needleActive_) {
        Rect nb{needlePos_.x - 18.0f, needlePos_.y - 8.0f, 36.0f, 16.0f};
        if (pr.intersects(nb)) { outHazardPos = needlePos_; outDamage = 1; return true; }
    }
    if (state_ == State::SilkStorm && stormRadius_ > 20.0f) {
        if (circleIntersectsRect(pos_, stormRadius_ + 8.0f, pr)) { outHazardPos = pos_; outDamage = 2; return true; }
    }
    for (const auto& ph : phantoms_) {
        if (!ph.dashing) continue;
        Rect pb{ph.cur.x - 18.0f, ph.cur.y - 22.0f, 36.0f, 44.0f};
        if (pr.intersects(pb)) { outHazardPos = ph.cur; outDamage = 2; return true; }
    }
    return false;
}

void BossVespera::chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb) {
    facing_ = (playerPos.x >= pos_.x) ? 1 : -1;
    cycle_++;
    int mod = (phase_ == 1) ? 4 : 5;
    int pick = cycle_ % mod;

    if (pick == 0) {
        // Needle Lunge
        state_ = State::TelegraphLunge;
        timer_ = (phase_ >= 3) ? 0.34f : 0.42f;
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 0.7f);
    } else if (pick == 1) {
        // Backflip + Aerial Dive
        state_ = State::JumpBack;
        vel_ = {-facing_ * 230.0f, -640.0f};
        timer_ = 0.42f;
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::Jump), 0.0f, 1.0f);
    } else if (pick == 2) {
        // Hornet Boomerang Needle Throw
        state_ = State::ThrowNeedle;
        timer_ = 1.25f;
        needleActive_ = true;
        needleReturning_ = false;
        needleDir_ = static_cast<float>(facing_);
        needlePos_ = pos_ + Vec2{needleDir_ * 26.0f, -4.0f};
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 1.0f);
    } else if (pick == 3) {
        // Gossamer Silk Storm ("SHA!")
        state_ = State::TelegraphStorm;
        vel_ = {(playerPos.x >= pos_.x ? 1.f : -1.f) * 120.0f, -460.0f};
        timer_ = 0.50f;
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::DoubleJump), 0.0f, 1.0f);
    } else {
        // Phase 2 & 3: Mantis-Lords-inspired Phantom Cross-Slash!
        state_ = State::PhantomCross;
        timer_ = 1.35f;
        int count = (phase_ == 3) ? 3 : 2;
        for (int i = 0; i < count; ++i) {
            SilkPhantom ph;
            if (i % 2 == 0) {
                float side = (i == 0) ? arenaL_ + 36.0f : arenaR_ - 36.0f;
                float opp  = (i == 0) ? arenaR_ - 36.0f : arenaL_ + 36.0f;
                float y = floorY_ - 36.0f - (i == 2 ? 78.0f : 0.0f);
                ph.start = {side, y};
                ph.end = {opp, y};
            } else {
                ph.start = {clampf(playerPos.x, arenaL_ + 80.f, arenaR_ - 80.f), floorY_ - 310.0f};
                ph.end   = {ph.start.x, floorY_ - 26.0f};
            }
            ph.cur = ph.start;
            ph.warnTimer = 0.44f + i * 0.24f;
            ph.dashTimer = 0.22f;
            phantoms_.push_back(ph);
        }
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BashLock), 0.0f, 0.9f);
    }
}

void BossVespera::update(float dt, Vec2 playerPos, const PhysicsWorld& physics, const BossCallbacks& cb) {
    if (!active_) return;
    if (hurtFlash_ > 0.0f) hurtFlash_ = std::max(0.0f, hurtFlash_ - dt);

    auto moveVespera = [&](bool collideFloor) -> ContactState {
        KinematicBody kb;
        kb.pos = pos_;
        kb.vel = vel_;
        kb.halfW = 22.0f;
        kb.halfH = 30.0f;
        kb.solidMask = CollisionLayer::Solid | CollisionLayer::MovingSolid | CollisionLayer::Slope;
        kb.collideOneWay = false;
        kb.wallProbeDist = 2.0f;
        ContactState cs;
        physics.moveAndCollide(kb, dt, cs);
        pos_ = kb.pos;
        vel_ = kb.vel;
        pos_.x = clampf(pos_.x, arenaL_ + 36.f, arenaR_ - 36.f);
        if (collideFloor && pos_.y >= floorY_ - 30.0f) {
            pos_.y = floorY_ - 30.0f;
            vel_.y = 0.0f;
            cs.onGround = true;
        }
        return cs;
    };

    // Update phantom clones
    for (auto& ph : phantoms_) {
        if (!ph.dashing) {
            ph.warnTimer -= dt;
            if (ph.warnTimer <= 0.0f) {
                ph.dashing = true;
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::Slash), 0.0f, 0.95f);
            }
        } else {
            ph.dashTimer -= dt;
            float t = 1.0f - clampf(ph.dashTimer / 0.22f, 0.0f, 1.0f);
            ph.cur = ph.start + (ph.end - ph.start) * t;
            if (ph.dashTimer <= 0.0f) ph.alive = false;
        }
    }
    phantoms_.erase(std::remove_if(phantoms_.begin(), phantoms_.end(),
        [](const SilkPhantom& p) { return !p.alive; }), phantoms_.end());

    timer_ -= dt;
    switch (state_) {
        case State::Intro:
            if (timer_ <= 0.0f) { state_ = State::Idle; timer_ = 0.42f; }
            break;

        case State::Idle:
            facing_ = (playerPos.x >= pos_.x) ? 1 : -1;
            pos_.y = approach(pos_.y, floorY_ - 30.0f, 650.0f * dt);
            if (timer_ <= 0.0f) chooseNextAttack(playerPos, cb);
            break;

        case State::TelegraphLunge:
            pos_.y = floorY_ - 30.0f;
            if (timer_ <= 0.0f) {
                state_ = State::Lunging;
                float spd = (phase_ == 1) ? 740.0f : (phase_ == 2 ? 840.0f : 920.0f);
                vel_ = {facing_ * spd, 0.0f};
                timer_ = 0.48f;
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::Dash), 0.0f, 1.0f);
                if (cb.haptics) cb.haptics(cb.ctx, 30, 130);
            }
            break;

        case State::Lunging: {
            ContactState cs = moveVespera(true);
            if (cb.spawnParticle && rng_.next01() < 0.65f) {
                cb.spawnParticle(cb.ctx, pos_, {-vel_.x * 0.12f, rng_.range(-40.f, 40.f)},
                                 3.2f, 0.25f, {0.98f, 0.45f, 0.72f, 0.9f}, 0.0f);
            }
            if (cs.hitLeft || cs.hitRight || pos_.x <= arenaL_ + 36.f + 1.f || pos_.x >= arenaR_ - 36.f - 1.f || timer_ <= 0.0f) {
                pos_.x = clampf(pos_.x, arenaL_ + 36.f, arenaR_ - 36.f);
                vel_ = {0.0f, 0.0f};
                state_ = State::Idle;
                timer_ = (phase_ >= 3) ? 0.48f : 0.62f;
            }
            break;
        }

        case State::JumpBack: {
            vel_.y += 1550.0f * dt;
            moveVespera(false);
            pos_.x = clampf(pos_.x, arenaL_ + 48.f, arenaR_ - 48.f);
            pos_.y = std::max(pos_.y, kTileSize * 2.5f);
            if (timer_ <= 0.0f) {
                state_ = State::TelegraphDive;
                vel_ = {0.0f, 0.0f};
                diveTarget_ = {clampf(playerPos.x, arenaL_ + 50.f, arenaR_ - 50.f), floorY_ - 30.0f};
                facing_ = (diveTarget_.x >= pos_.x) ? 1 : -1;
                timer_ = (phase_ >= 3) ? 0.34f : 0.42f;
            }
            break;
        }

        case State::TelegraphDive:
            if (timer_ <= 0.0f) {
                state_ = State::Diving;
                Vec2 dir = (diveTarget_ - pos_).normalized();
                vel_ = dir * (phase_ >= 2 ? 840.0f : 740.0f);
                if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 1.0f);
            }
            break;

        case State::Diving: {
            ContactState cs = moveVespera(true);
            if (cs.onGround || pos_.y >= floorY_ - 30.0f) {
                pos_.y = std::min(pos_.y, floorY_ - 30.0f);
                vel_ = {0.0f, 0.0f};
                if (cb.shake)     cb.shake(cb.ctx, 6.5f);
                if (cb.spawnRing) cb.spawnRing(cb.ctx, {pos_.x, pos_.y + 30.0f}, 110.0f, 0.32f, {0.96f, 0.38f, 0.68f, 0.9f});
                state_ = State::Idle;
                timer_ = (phase_ >= 3) ? 0.50f : 0.66f;
            }
            break;
        }

        case State::TelegraphStorm:
            vel_.y += 1350.0f * dt;
            pos_ += vel_ * dt;
            pos_.x = clampf(pos_.x, arenaL_ + 80.f, arenaR_ - 80.f);
            pos_.y = std::min(pos_.y, floorY_ - 95.0f);
            if (timer_ <= 0.0f) {
                state_ = State::SilkStorm;
                vel_ = {0.0f, 0.0f};
                timer_ = 0.72f;
                stormRadius_ = 118.0f;
                if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::ShriekCast), 0.0f, 0.85f);
                if (cb.haptics)   cb.haptics(cb.ctx, 60, 180);
                if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 145.0f, 0.40f, {0.85f, 0.98f, 1.0f, 1.0f});
            }
            break;

        case State::SilkStorm:
            if (timer_ <= 0.0f) {
                stormRadius_ = 0.0f;
                state_ = State::Idle;
                timer_ = 0.60f;
            }
            break;

        case State::ThrowNeedle: {
            pos_.y = floorY_ - 30.0f;
            if (needleActive_) {
                // ARENA MECHANIC (returning silk needle): straight horizontal boomerang returning to thrower,
                // bounded by arenaL_/arenaR_ — intentionally not wall-despawning.
                float spd = needleReturning_ ? 780.0f : 720.0f;
                needlePos_.x += (needleReturning_ ? -needleDir_ : needleDir_) * spd * dt;
                float distFromBoss = std::fabs(needlePos_.x - pos_.x);
                if (!needleReturning_ && (distFromBoss > 430.0f || needlePos_.x <= arenaL_ + 24.f || needlePos_.x >= arenaR_ - 24.f)) {
                    needleReturning_ = true;
                    if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::PogoClang), 0.0f, 0.75f);
                } else if (needleReturning_ && distFromBoss < 30.0f) {
                    needleActive_ = false;
                }
            }
            if (timer_ <= 0.0f || !needleActive_) {
                needleActive_ = false;
                state_ = State::Idle;
                timer_ = 0.52f;
            }
            break;
        }

        case State::PhantomCross:
            pos_.y = approach(pos_.y, floorY_ - 30.0f, 600.0f * dt);
            if (timer_ <= 0.0f && phantoms_.empty()) {
                state_ = State::Idle;
                timer_ = 0.55f;
            }
            break;

        case State::PhaseShift:
            pos_.y = approach(pos_.y, floorY_ - 30.0f, 500.0f * dt);
            if (timer_ <= 0.0f) { state_ = State::Idle; timer_ = 0.42f; }
            break;

        case State::Staggered:
            pos_.y = approach(pos_.y, floorY_ - 22.0f, 600.0f * dt);
            if (timer_ <= 0.0f) { state_ = State::Idle; timer_ = 0.35f; }
            break;

        case State::Dying:
            if (cb.spawnParticle && rng_.next01() < 0.85f) {
                float a = rng_.range(0.0f, kTwoPi);
                float spd = rng_.range(120.f, 360.f);
                Color pc = (rng_.next01() < 0.5f) ? Color{0.98f, 0.42f, 0.72f, 1.0f} : Color{0.75f, 1.0f, 1.0f, 1.0f};
                cb.spawnParticle(cb.ctx, pos_, {std::cos(a) * spd, std::sin(a) * spd},
                                 rng_.range(3.0f, 6.5f), 0.55f, pc, 80.0f);
            }
            if (timer_ <= 0.0f) {
                state_ = State::Defeated;
                if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 360.0f, 0.80f, {0.95f, 0.78f, 1.0f, 1.0f});
                if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::Unlock), 0.0f, 1.2f);
                if (cb.shake)     cb.shake(cb.ctx, 14.0f);
                if (cb.haptics)   cb.haptics(cb.ctx, 200, 255);
            }
            break;

        default: break;
    }
}

void BossVespera::render(Renderer& r, float timeSec) const {
    if (state_ == State::Defeated) return;

    // 1. Telegraph sightlines
    if (state_ == State::TelegraphLunge) {
        float p = 0.55f + 0.45f * std::sin(timeSec * 36.0f);
        r.drawLine(pos_, {facing_ > 0 ? arenaR_ : arenaL_, pos_.y}, 3.0f, {0.95f, 0.45f, 0.78f, 0.75f * p}, true);
    } else if (state_ == State::TelegraphDive) {
        float p = 0.55f + 0.45f * std::sin(timeSec * 36.0f);
        r.drawLine(pos_, diveTarget_, 3.0f, {0.95f, 0.45f, 0.78f, 0.80f * p}, true);
        r.drawSoftGlow(diveTarget_.x, floorY_ - 4.0f, 38.0f, {1.0f, 0.35f, 0.65f, 0.6f * p});
    }

    // 2. Phantom Clones (Mantis-Lords style!)
    for (const auto& ph : phantoms_) {
        if (!ph.dashing) {
            float p = 0.5f + 0.5f * std::sin(timeSec * 32.0f);
            r.drawLine(ph.start, ph.end, 2.5f, {0.72f, 0.48f, 1.0f, 0.65f * p}, true);
            r.drawSoftGlow(ph.start.x, ph.start.y, 44.0f, {0.75f, 0.42f, 1.0f, 0.6f * p});
            r.drawCircle(ph.start.x, ph.start.y, 14.0f, {0.88f, 0.75f, 1.0f, 0.75f * p}, true);
        } else {
            r.drawLine(ph.start, ph.cur, 8.0f, {0.82f, 0.52f, 1.0f, 0.75f}, true);
            r.drawSoftGlow(ph.cur.x, ph.cur.y, 52.0f, {0.92f, 0.60f, 1.0f, 0.85f});
            r.drawCircle(ph.cur.x, ph.cur.y, 16.0f, {1.f, 1.f, 1.f, 0.95f}, true);
        }
    }

    // 3. Boomerang Silk Needle + glowing thread
    if (needleActive_) {
        r.drawLine(pos_, needlePos_, 2.2f, {0.82f, 0.98f, 1.0f, 0.85f}, true);
        r.drawSoftGlow(needlePos_.x, needlePos_.y, 34.0f, {0.55f, 1.0f, 0.96f, 0.80f});
        Vec2 tip = needlePos_ + Vec2{needleDir_ * 24.0f, 0.0f};
        Vec2 back = needlePos_ - Vec2{needleDir_ * 16.0f, 0.0f};
        r.drawLine(back, tip, 5.5f, {0.95f, 1.0f, 1.0f, 1.0f}, true);
    }

    // 4. Gossamer Silk Storm Sphere
    if (state_ == State::SilkStorm && stormRadius_ > 10.0f) {
        r.drawSoftGlow(pos_.x, pos_.y, stormRadius_ * 1.15f, {0.78f, 0.96f, 1.0f, 0.45f});
        r.drawRing(pos_.x, pos_.y, stormRadius_, 0.14f, {0.92f, 1.0f, 1.0f, 0.92f}, true);
        for (int i = 0; i < 6; ++i) {
            float a = timeSec * 14.0f + i * (kPi / 3.0f);
            Vec2 d{std::cos(a) * stormRadius_ * 0.95f, std::sin(a) * stormRadius_ * 0.95f};
            r.drawLine(pos_ - d, pos_ + d, 2.2f, {0.90f, 0.98f, 1.0f, 0.78f}, true);
        }
    }

    // 5. Vespera Body: Crimson-Silk Fencer with Crescent Horns & Rapier!
    Color aura = (state_ == State::Staggered) ? Color{0.38f, 1.0f, 0.94f, 0.72f} : Color{0.96f, 0.34f, 0.62f, 0.52f};
    r.drawSoftGlow(pos_.x, pos_.y, 82.0f, aura.withAlpha(r.hasActorAtlas() ? 0.24f : aura.a));

    if (r.hasActorAtlas()) {
        // P0 Hand-crafted Vespera Sprite (natively faces LEFT -> flipX when facing_ > 0!)
        float bob = std::sin(timeSec * 5.2f) * 1.8f;
        float rot = (state_ == State::Lunging) ? (facing_ * 0.14f)
                  : (state_ == State::Diving ? (facing_ * 0.26f) : 0.0f);
        Color tint = (state_ == State::Dormant) ? Color{0.72f, 0.74f, 0.84f, 1.0f}
                   : (state_ == State::Staggered ? Color{0.76f, 1.0f, 0.96f, 1.0f} : Color{1.0f, 1.0f, 1.0f, 1.0f});
        float flash = clampf(hurtFlash_ / 0.13f, 0.0f, 1.0f);
        float footY = pos_.y + 30.0f + 5.0f + bob;
        r.drawWorldSprite(ActorSpriteId::BossVespera, pos_.x, footY, 108.0f, (facing_ > 0), true, 1.0f, 1.0f, rot, tint, flash);
        if (state_ == State::Staggered) {
            r.drawRing(pos_.x, pos_.y, 48.0f + std::sin(timeSec * 12.f) * 4.f, 0.12f, {0.38f, 1.0f, 0.94f, 0.85f}, true);
        }
        return;
    }

    Color cloak = (hurtFlash_ > 0.0f) ? Color{1.f, 1.f, 1.f, 1.f} : Color{0.78f, 0.14f, 0.36f, 1.0f};

    // Flowing crimson cloak silhouette
    r.drawTriangle({pos_.x, pos_.y - 16.0f}, {pos_.x - 22.0f, pos_.y + 28.0f}, {pos_.x + 22.0f, pos_.y + 28.0f}, cloak, false);
    // Pale crescent horned mask (Hornet / Lace inspired!)
    Color mask{0.96f, 0.98f, 1.0f, 1.0f};
    r.drawCircle(pos_.x, pos_.y - 18.0f, 12.0f, mask, false);
    r.drawTriangle({pos_.x - 10.f, pos_.y - 24.f}, {pos_.x - 15.f, pos_.y - 42.f}, {pos_.x - 3.f, pos_.y - 26.f}, mask, false);
    r.drawTriangle({pos_.x + 10.f, pos_.y - 24.f}, {pos_.x + 15.f, pos_.y - 42.f}, {pos_.x + 3.f, pos_.y - 26.f}, mask, false);
    // Eyes
    r.drawCircle(pos_.x + facing_ * 4.0f - 2.5f, pos_.y - 17.0f, 2.2f, {0.06f, 0.04f, 0.10f, 1.0f}, false);
    r.drawCircle(pos_.x + facing_ * 4.0f + 2.5f, pos_.y - 17.0f, 2.2f, {0.06f, 0.04f, 0.10f, 1.0f}, false);
    // Glowing Rapier Needle
    if (!needleActive_) {
        r.drawLine({pos_.x - facing_ * 8.f, pos_.y + 2.f}, {pos_.x + facing_ * 42.f, pos_.y - 4.f}, 3.6f, {0.88f, 1.0f, 1.0f, 0.98f}, true);
    }
}

// =========================================================================
// TRUE BOSS #3: 耀日古灵 · SOLARIA (Radiance Celestial Finale!)
// =========================================================================

void BossSolaria::reset(Vec2 spawnPos, float arenaLeft, float arenaRight, float topY, float floorY) {
    active_ = false;
    state_ = State::Dormant;
    pos_ = spawnPos;
    nextTeleportPos_ = spawnPos;
    arenaL_ = arenaLeft;
    arenaR_ = arenaRight;
    topY_ = topY;
    floorY_ = floorY;
    hp_ = maxHp_ = 150;
    staggerAccum_ = 0;
    phase_ = 1;
    cycle_ = 0;
    volleyStep_ = 0;
    timer_ = 0.0f;
    hurtFlash_ = 0.0f;
    fadeAlpha_ = 1.0f;
    swords_.clear();
    beams_.clear();
}

void BossSolaria::wakeUp(const BossCallbacks& cb) {
    if (active_ || state_ == State::Defeated) return;
    active_ = true;
    state_ = State::Intro;
    timer_ = 1.25f;
    if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::ShriekCast), 0.0f, 1.15f);
    if (cb.shake)     cb.shake(cb.ctx, 12.0f);
    if (cb.haptics)   cb.haptics(cb.ctx, 130, 220);
    if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 320.0f, 0.70f, {1.0f, 0.88f, 0.42f, 1.0f});
}

bool BossSolaria::takeDamage(int dmg, bool parryStagger, Vec2 hitFrom, const BossCallbacks& cb) {
    if (!active_ || state_ == State::Dormant || state_ == State::TeleportFade ||
        state_ == State::Dying || state_ == State::Defeated) return false;
    hp_ = std::max(0, hp_ - dmg);
    hurtFlash_ = 0.14f;

    if (cb.spawnParticle) {
        for (int i = 0; i < (parryStagger ? 20 : 10); ++i) {
            float a = rng_.range(0.0f, kTwoPi);
            float spd = rng_.range(110.f, 340.f);
            Color c = (i % 2 == 0) ? Color{1.0f, 0.88f, 0.40f, 1.0f} : Color{0.50f, 1.0f, 0.98f, 1.0f};
            cb.spawnParticle(cb.ctx, pos_ + (hitFrom - pos_) * 0.25f,
                             {std::cos(a) * spd, std::sin(a) * spd},
                             rng_.range(2.6f, 5.8f), 0.45f, c, 40.0f);
        }
    }

    if (hp_ <= 0) {
        state_ = State::Dying;
        timer_ = 2.6f;
        swords_.clear();
        beams_.clear();
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::ShriekCast), 0.0f, 1.25f);
        if (cb.shake)   cb.shake(cb.ctx, 16.0f);
        if (cb.haptics) cb.haptics(cb.ctx, 200, 255);
        return true;
    }

    int targetPhase = (hp_ <= maxHp_ * 30 / 100) ? 3 : ((hp_ <= maxHp_ * 65 / 100) ? 2 : 1);
    if (targetPhase > phase_) {
        phase_ = targetPhase;
        state_ = State::PhaseShift;
        timer_ = 1.40f;
        swords_.clear();
        beams_.clear();
        if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::ShriekCast), 0.0f, 1.1f);
        if (cb.shake)     cb.shake(cb.ctx, 12.0f);
        if (cb.haptics)   cb.haptics(cb.ctx, 130, 225);
        if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 340.0f, 0.65f, {1.0f, 0.90f, 0.42f, 1.0f});
        return true;
    }

    staggerAccum_ += dmg;
    if ((parryStagger || staggerAccum_ >= 32) && state_ != State::PhaseShift && state_ != State::Staggered) {
        staggerAccum_ = 0;
        state_ = State::Staggered;
        timer_ = 2.10f;
        if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::BossStagger), 0.0f, 1.0f);
        if (cb.haptics)   cb.haptics(cb.ctx, 90, 215);
        if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 210.0f, 0.50f, {0.48f, 1.0f, 0.95f, 1.0f});
    }
    return true;
}

bool BossSolaria::checkPlayerHit(const Rect& pr, Vec2& outHazardPos,
                                 int& outDamage, bool& outAllowSharpShadow) const {
    if (!active_ || state_ == State::Dormant || state_ == State::Intro ||
        state_ == State::TeleportFade || state_ == State::Dying || state_ == State::Defeated) return false;

    outAllowSharpShadow = false;
    Vec2 pc{pr.cx(), pr.cy()};
    for (const auto& sw : swords_) {
        if (!sw.launched) continue;
        // Match hitbox orientation accurately to horizontal spears vs vertical rain swords!
        bool horiz = (std::fabs(std::cos(sw.angle)) > 0.7f);
        float hw = horiz ? 17.0f : 7.0f;
        float hh = horiz ? 7.0f : 17.0f;
        Rect sb{sw.pos.x - hw, sw.pos.y - hh, hw * 2.0f, hh * 2.0f};
        if (pr.intersects(sb)) { outHazardPos = sw.pos; outDamage = 1; return true; }
    }
    for (const auto& bm : beams_) {
        if (!bm.firing) continue;
        Vec2 end = bm.origin + Vec2{std::cos(bm.angle), std::sin(bm.angle)} * 950.0f;
        if (pointToSegmentDistSq(pc, bm.origin, end) < 16.0f * 16.0f) {
            outHazardPos = bm.origin;
            outDamage = 2; // High-telegraph Sunburst Beams deal 2 damage!
            return true;
        }
    }
    return false;
}

void BossSolaria::spawnBeamVolley(float angleOffset, const BossCallbacks& cb) {
    int rays = (phase_ == 1) ? 6 : 8;
    for (int i = 0; i < rays; ++i) {
        SunBeam bm;
        bm.origin = pos_;
        bm.angle = angleOffset + (static_cast<float>(i) / rays) * kTwoPi;
        bm.warnTimer = (phase_ >= 3) ? 0.52f : 0.62f;
        bm.activeTimer = 0.36f;
        beams_.push_back(bm);
    }
    if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::BashLock), 0.0f, 0.85f);
}

void BossSolaria::chooseNextAttack(Vec2 playerPos, const BossCallbacks& cb) {
    cycle_++;
    // Periodically teleport to a new celestial vantage point
    if (cycle_ % 2 == 1) {
        static constexpr float kAnchorFracX[5] = {0.25f, 0.50f, 0.75f, 0.35f, 0.65f};
        static constexpr float kAnchorY[5]     = {210.f, 175.f, 210.f, 285.f, 285.f};
        int slot = static_cast<int>(rng_.nextU32() % 5);
        nextTeleportPos_ = {
            arenaL_ + (arenaR_ - arenaL_) * kAnchorFracX[slot],
            std::min(floorY_ - 130.0f, topY_ + kAnchorY[slot])
        };
        state_ = State::TeleportFade;
        timer_ = 0.42f;
        return;
    }

    int roll = (cycle_ / 2) % 4;
    if (roll == 0) {
        // Radiant Sword Rain with clear dodge lanes!
        state_ = State::SwordRain;
        timer_ = 1.45f;
        int slots = 9;
        int safeA = static_cast<int>(rng_.nextU32() % slots);
        int safeB = (safeA + 4) % slots;
        float span = arenaR_ - arenaL_ - 90.0f;
        for (int i = 0; i < slots; ++i) {
            if (i == safeA || i == safeB) continue;
            RadiantSword sw;
            sw.pos = {arenaL_ + 45.0f + (span * i) / (slots - 1), topY_ + 24.0f};
            sw.vel = {0.0f, (phase_ >= 2) ? 560.0f : 470.0f};
            sw.angle = kPi * 0.5f;
            sw.warnTimer = 0.66f;
            swords_.push_back(sw);
        }
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 0.9f);
    } else if (roll == 1) {
        // Horizontal Spear Wall with jump/dash opening!
        state_ = State::SpearWall;
        timer_ = 1.55f;
        bool fromLeft = (rng_.nextU32() & 1) == 0;
        int rows = 5;
        int gapRow = 1 + static_cast<int>(rng_.nextU32() % 3);
        for (int r = 0; r < rows; ++r) {
            if (r == gapRow) continue;
            RadiantSword sw;
            float y = floorY_ - 42.0f - r * 74.0f;
            sw.pos = {fromLeft ? arenaL_ + 20.0f : arenaR_ - 20.0f, y};
            sw.vel = {(fromLeft ? 1.0f : -1.0f) * (phase_ >= 2 ? 490.0f : 420.0f), 0.0f};
            sw.angle = fromLeft ? 0.0f : kPi;
            sw.warnTimer = 0.62f;
            swords_.push_back(sw);
        }
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::HarpoonCast), 0.0f, 0.95f);
    } else if (roll == 2) {
        // 8-Way Rotating Sunburst Beams (2 Volleys!)
        state_ = State::SunburstVolley;
        volleyStep_ = 0;
        timer_ = 1.15f;
        spawnBeamVolley(0.0f, cb);
    } else {
        // Homing Bashable Solar Orbs!
        state_ = State::SolarOrbs;
        timer_ = 1.25f;
        int count = (phase_ == 1) ? 3 : 4;
        for (int i = 0; i < count; ++i) {
            float a = std::atan2(playerPos.y - pos_.y, playerPos.x - pos_.x) + (i - 1) * 0.42f;
            Color col{1.0f, 0.88f, 0.36f, 1.0f};
            if (cb.spawnProjectile) {
                cb.spawnProjectile(cb.ctx, pos_ + Vec2{std::cos(a) * 32.f, std::sin(a) * 32.f},
                                   {std::cos(a) * 235.0f, std::sin(a) * 235.0f}, true, col);
            }
        }
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::DoubleJump), 0.0f, 1.0f);
    }
}

void BossSolaria::update(float dt, Vec2 playerPos, const PhysicsWorld& /*physics*/, const BossCallbacks& cb) {
    if (!active_) return;
    if (hurtFlash_ > 0.0f) hurtFlash_ = std::max(0.0f, hurtFlash_ - dt);

    // Update swords — ARENA MECHANICS (vertical SwordRain to floorY_ + horizontal SpearWall gap rows):
    // SpearWall must traverse the arena so the gap-row dodge remains meaningful; never add wall-despawn here.
    for (auto& sw : swords_) {
        if (!sw.launched) {
            sw.warnTimer -= dt;
            if (sw.warnTimer <= 0.0f) sw.launched = true;
        } else {
            sw.pos += sw.vel * dt;
            sw.life -= dt;
            if (sw.life <= 0.0f || sw.pos.y > floorY_ + 24.f ||
                sw.pos.x < arenaL_ - 40.f || sw.pos.x > arenaR_ + 40.f) {
                sw.alive = false;
            }
        }
    }
    swords_.erase(std::remove_if(swords_.begin(), swords_.end(),
        [](const RadiantSword& s) { return !s.alive; }), swords_.end());

    // Update sunburst laser beams
    bool anyBeamJustFired = false;
    for (auto& bm : beams_) {
        if (!bm.firing) {
            bm.warnTimer -= dt;
            if (bm.warnTimer <= 0.0f) {
                bm.firing = true;
                anyBeamJustFired = true;
            }
        } else {
            bm.activeTimer -= dt;
            if (bm.activeTimer <= 0.0f) bm.alive = false;
        }
    }
    if (anyBeamJustFired) {
        if (cb.playSfx) cb.playSfx(cb.ctx, static_cast<int>(SfxId::LaserBeam), 0.0f, 0.95f);
        if (cb.shake)   cb.shake(cb.ctx, 7.5f);
        if (cb.haptics) cb.haptics(cb.ctx, 50, 175);
    }
    beams_.erase(std::remove_if(beams_.begin(), beams_.end(),
        [](const SunBeam& b) { return !b.alive; }), beams_.end());

    timer_ -= dt;
    switch (state_) {
        case State::Intro:
            if (timer_ <= 0.0f) { state_ = State::HoverIdle; timer_ = 0.55f; }
            break;

        case State::HoverIdle:
            fadeAlpha_ = approach(fadeAlpha_, 1.0f, dt * 4.0f);
            if (timer_ <= 0.0f) chooseNextAttack(playerPos, cb);
            break;

        case State::TeleportFade:
            fadeAlpha_ = clampf(std::fabs(timer_ - 0.21f) / 0.21f, 0.0f, 1.0f);
            if (timer_ <= 0.21f && (pos_ - nextTeleportPos_).lenSq() > 4.0f) {
                pos_ = nextTeleportPos_;
                if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 140.0f, 0.36f, {1.0f, 0.88f, 0.42f, 0.95f});
                if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::DoubleJump), 0.0f, 0.8f);
            }
            if (timer_ <= 0.0f) {
                fadeAlpha_ = 1.0f;
                state_ = State::HoverIdle;
                timer_ = 0.28f;
            }
            break;

        case State::SunburstVolley:
            if (timer_ <= 0.0f) {
                if (volleyStep_ == 0) {
                    volleyStep_ = 1;
                    timer_ = 1.10f;
                    spawnBeamVolley(kPi / 8.0f, cb);
                } else {
                    state_ = State::HoverIdle;
                    timer_ = (phase_ >= 3) ? 0.52f : 0.72f;
                }
            }
            break;

        case State::SwordRain:
        case State::SpearWall:
        case State::SolarOrbs:
            if (timer_ <= 0.0f) {
                state_ = State::HoverIdle;
                timer_ = (phase_ >= 3) ? 0.48f : 0.68f;
            }
            break;

        case State::PhaseShift:
            if (timer_ <= 0.0f) { state_ = State::HoverIdle; timer_ = 0.45f; }
            break;

        case State::Staggered:
            if (timer_ <= 0.0f) { state_ = State::HoverIdle; timer_ = 0.40f; }
            break;

        case State::Dying:
            if (cb.spawnParticle && rng_.next01() < 0.92f) {
                float a = rng_.range(0.0f, kTwoPi);
                float spd = rng_.range(140.f, 440.f);
                Color pc = (rng_.next01() < 0.5f) ? Color{1.0f, 0.90f, 0.42f, 1.0f} : Color{0.50f, 1.0f, 0.98f, 1.0f};
                cb.spawnParticle(cb.ctx, pos_ + Vec2{rng_.range(-30.f, 30.f), rng_.range(-30.f, 30.f)},
                                 {std::cos(a) * spd, std::sin(a) * spd},
                                 rng_.range(3.5f, 8.0f), 0.75f, pc, -30.0f);
            }
            if (timer_ <= 0.0f) {
                state_ = State::Defeated;
                if (cb.spawnRing) cb.spawnRing(cb.ctx, pos_, 520.0f, 1.0f, {1.0f, 0.94f, 0.55f, 1.0f});
                if (cb.playSfx)   cb.playSfx(cb.ctx, static_cast<int>(SfxId::Unlock), 0.0f, 1.3f);
                if (cb.shake)     cb.shake(cb.ctx, 18.0f);
                if (cb.haptics)   cb.haptics(cb.ctx, 240, 255);
            }
            break;

        default: break;
    }
}

void BossSolaria::render(Renderer& r, float timeSec) const {
    if (state_ == State::Defeated) return;

    // 1. Render Sunburst Beams
    for (const auto& bm : beams_) {
        Vec2 end = bm.origin + Vec2{std::cos(bm.angle), std::sin(bm.angle)} * 980.0f;
        if (!bm.firing) {
            float p = 0.45f + 0.45f * std::sin(timeSec * 32.0f);
            r.drawLine(bm.origin, end, 2.5f, {1.0f, 0.85f, 0.42f, 0.60f * p}, true);
        } else {
            r.drawLine(bm.origin, end, 24.0f, {1.0f, 0.76f, 0.22f, 0.78f}, true);
            r.drawLine(bm.origin, end, 10.0f, {1.0f, 0.98f, 0.85f, 1.0f}, true);
        }
    }

    // 2. Render Radiant Swords & Spears
    for (const auto& sw : swords_) {
        Vec2 dir{std::cos(sw.angle), std::sin(sw.angle)};
        if (!sw.launched) {
            float p = 0.5f + 0.5f * std::sin(timeSec * 28.0f);
            r.drawLine(sw.pos, sw.pos + dir * 480.0f, 2.0f, {1.0f, 0.86f, 0.40f, 0.36f * p}, true);
        }
        r.drawSoftGlow(sw.pos.x, sw.pos.y, 26.0f, {1.0f, 0.82f, 0.34f, 0.72f});
        r.drawLine(sw.pos - dir * 18.0f, sw.pos + dir * 22.0f, 7.0f, {1.0f, 0.88f, 0.42f, 0.96f}, true);
        r.drawLine(sw.pos - dir * 14.0f, sw.pos + dir * 20.0f, 3.0f, {1.0f, 1.0f, 0.94f, 1.0f}, true);
    }

    // 3. Render Solaria: Celestial Seraphim Moth Deity (Radiance inspired!)
    float bob = std::sin(timeSec * 3.2f) * 8.0f;
    Vec2 c{pos_.x, pos_.y + bob};
    float a = fadeAlpha_;
    Color gold  = (hurtFlash_ > 0.0f) ? Color{1.f, 1.f, 1.f, a} : Color{1.0f, 0.86f, 0.38f, a};
    Color white = {1.0f, 0.99f, 0.92f, a};
    Color aura  = (state_ == State::Staggered) ? Color{0.42f, 1.0f, 0.94f, 0.65f * a}
                                               : Color{1.0f, 0.82f, 0.32f, 0.65f * a};

    r.drawSoftGlow(c.x, c.y, 160.0f, aura.withAlpha(r.hasActorAtlas() ? 0.30f * a : aura.a));
    r.drawRing(c.x, c.y, 72.0f + std::sin(timeSec * 4.0f) * 5.0f, 0.06f, gold.withAlpha(0.50f * a), true);

    if (r.hasActorAtlas()) {
        // P0 Hand-crafted Six-Winged Celestial Moth Goddess Solaria!
        float breatheX = 1.0f + std::sin(timeSec * 5.0f) * 0.032f;
        float breatheY = 1.0f - std::sin(timeSec * 5.0f) * 0.018f;
        Color tint = (state_ == State::Staggered) ? Color{0.75f, 1.0f, 0.96f, a} : Color{1.0f, 1.0f, 1.0f, a};
        float flash = clampf(hurtFlash_ / 0.14f, 0.0f, 1.0f);
        r.drawWorldSprite(ActorSpriteId::BossSolaria, c.x, c.y, 184.0f, false, false, breatheX, breatheY, 0.0f, tint, flash);
        return;
    }

    // 6 Radiant Feathered Wings
    float flap = std::sin(timeSec * 6.5f) * 10.0f;
    for (int side = -1; side <= 1; side += 2) {
        r.drawTriangle(c, {c.x + side * 78.f, c.y - 34.f + flap}, {c.x + side * 44.f, c.y + 6.f}, gold.withAlpha(0.85f * a), true);
        r.drawTriangle(c, {c.x + side * 66.f, c.y + 10.f - flap * 0.6f}, {c.x + side * 32.f, c.y + 34.f}, white.withAlpha(0.75f * a), true);
        r.drawTriangle(c, {c.x + side * 48.f, c.y - 54.f + flap * 0.5f}, {c.x + side * 20.f, c.y - 16.f}, white.withAlpha(0.85f * a), true);
    }

    // Blinding Sun-Crown Spikes
    for (int i = -1; i <= 1; ++i) {
        float sx = c.x + i * 16.0f;
        float sh = (i == 0) ? 58.0f : 42.0f;
        r.drawTriangle({sx, c.y - sh}, {sx - 7.f, c.y - 16.f}, {sx + 7.f, c.y - 16.f}, white, true);
    }

    // Core Luminous Silhouette + Glowing Eyes
    r.drawCircle(c.x, c.y, 24.0f, white, false);
    r.drawCircle(c.x, c.y, 17.0f, gold, true);
    r.drawCircle(c.x - 7.f, c.y - 2.f, 3.2f, {1.0f, 0.98f, 0.80f, a}, true);
    r.drawCircle(c.x + 7.f, c.y - 2.f, 3.2f, {1.0f, 0.98f, 0.80f, a}, true);
}

std::unique_ptr<IBoss> createBossForRoom(int bossKind, Vec2 spawnPos,
                                         float arenaLeft, float arenaRight,
                                         float topY, float floorY) {
    if (bossKind == 1) {
        auto b = std::make_unique<BossBlighthorn>();
        b->reset(spawnPos, arenaLeft, arenaRight, floorY);
        return b;
    }
    if (bossKind == 2) {
        auto b = std::make_unique<BossVespera>();
        b->reset(spawnPos, arenaLeft, arenaRight, floorY);
        return b;
    }
    if (bossKind == 3) {
        auto b = std::make_unique<BossSolaria>();
        b->reset(spawnPos, arenaLeft, arenaRight, topY, floorY);
        return b;
    }
    return nullptr;
}

} // namespace gd
