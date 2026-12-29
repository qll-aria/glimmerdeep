#pragma once

#include "../../entities.h"
#include "../../hero_anim.h"
#include "../../engine/physics/physics_types.h"
#include <algorithm>

namespace gd {

// =========================================================================
// SILKSONG-STYLE FORMAL HERO HIERARCHICAL STATE MACHINE (HeroStateId + HeroState)
// Replaces 25+ competing raw flags on Game with deterministic enter/exit transitions!
// =========================================================================
enum class HeroStateId : uint8_t {
    Locomotion = 0, // Grounded / Airborne / WallSlide / LedgeMantle / Slash
    Dash,           // R2 Shade Air Dash -> Swift-Step Sprint / Wall-Cling / Parabolic Exit
    HarpoonExtend,  // Silksong Clawline Stage 1: Needle Lance
    HarpoonZip,     // Silksong Clawline Stage 2: High-Speed Silk Pull
    Slam,           // Aerial Lumen Slam Windup + Dive + Impact
    BindHeal,       // Ground Heal / Silk Air-Bind
    BashAim,        // Ori 360-degree Slow-Mo Bash Targeting
    Butterfly       // Nine Sols Mystic Nymph Remote Drone Scouting
};

enum class BashTargetKind : int {
    None = 0,
    Projectile,
    PogoBud,
    Enemy,
    Boss
};

enum class HarpoonState : int {
    None = 0,
    Extending,
    Zipping
};

struct HarpoonRuntime {
    HarpoonState stage = HarpoonState::None;
    Vec2 tip{0.0f, 0.0f};
    Vec2 dir{1.0f, 0.0f};
    float dist = 0.0f;
    float zipTimer = 0.0f;
    bool hitEnemy = false;
    bool hitWall = false;
    float fadeTimer = 0.0f;
    Vec2 fadeFrom{0.0f, 0.0f};
    Vec2 fadeTo{0.0f, 0.0f};

    void clear() {
        stage = HarpoonState::None;
        dist = 0.0f;
        zipTimer = 0.0f;
        hitEnemy = false;
        hitWall = false;
        fadeTimer = 0.0f;
    }
};

struct BashRuntime {
    bool aiming = false;
    int heldSlot = 2;
    BashTargetKind kind = BashTargetKind::None;
    int targetIdx = -1;
    Vec2 anchorPos{0.0f, 0.0f};
    float angle = -kPi * 0.5f;
    float timer = 0.0f;
    float flyTimer = 0.0f;

    void clear() {
        aiming = false;
        kind = BashTargetKind::None;
        targetIdx = -1;
        timer = 0.0f;
        flyTimer = 0.0f;
    }
};

enum class ButterflyBreakReason : uint8_t {
    Manual = 0,
    OutOfRange,
    HeroHurt,
    ButterflyHurt
};

struct ButterflyRuntime {
    static constexpr int kTrailCap = 14;
    static constexpr float kHalfSize = 6.5f;

    bool active = false;
    Vec2 pos{0.0f, 0.0f};
    Vec2 vel{0.0f, 0.0f};
    float modeAnim = 0.0f;
    float warn = 0.0f;
    float hackTimer = 0.0f;

    // Presentation & transition timers (zero physics/economy impact)
    float wingPhase = 0.0f;
    float tilt = 0.0f;
    float speedNorm = 0.0f;
    float trailSampleTimer = 0.0f;
    float summonFlash = 0.0f;
    float snapFlash = 0.0f;
    float spawnGrace = 0.0f;
    bool snapWasHit = false;
    Vec2 trail[kTrailCap]{};
    int trailCount = 0;
    int trailHead = 0; // Index of oldest valid slot when full
    bool hasHackTarget = false;
    Vec2 hackTargetPos{0.0f, 0.0f};

    Rect bounds() const {
        return {pos.x - kHalfSize, pos.y - kHalfSize, kHalfSize * 2.0f, kHalfSize * 2.0f};
    }

    void resetTrail(Vec2 seed) {
        trailCount = 0;
        trailHead = 0;
        trailSampleTimer = 0.0f;
        for (int i = 0; i < kTrailCap; ++i) trail[i] = seed;
    }

    void pushTrail(Vec2 p) {
        if (trailCount < kTrailCap) {
            trail[trailCount++] = p;
        } else {
            trail[trailHead] = p;
            trailHead = (trailHead + 1) % kTrailCap;
        }
    }

    void clear() {
        active = false;
        vel = {0.0f, 0.0f};
        warn = 0.0f;
        hackTimer = 0.0f;
        tilt = 0.0f;
        speedNorm = 0.0f;
        trailCount = 0;
        trailHead = 0;
        trailSampleTimer = 0.0f;
        spawnGrace = 0.0f;
        hasHackTarget = false;
    }
};

struct HeroState {
    static constexpr float kWidth = 20.0f;
    static constexpr float kHeight = 28.0f;
    static constexpr float kBashRange = 88.0f;
    static constexpr float kHarpoonMaxDist = 248.0f;
    static constexpr float kButterflyMaxDist = 760.0f;

    // Formal active HSM state
    HeroStateId state = HeroStateId::Locomotion;

    // Core Kinematics & Vitals
    Vec2 pos{480.0f, 360.0f};
    Vec2 vel{0.0f, 0.0f};
    Vec2 prevVel{0.0f, 0.0f};
    ContactState contact{};
    Vec2 lastSafeGroundPos{480.0f, 360.0f};
    bool hasSafeGroundPos = false;
    int facing = 1;
    int hp = 5;
    float soul = 50.0f;

    // Ground / Wall / Jump / Dash Feel State (RP6 locked curves!)
    bool onGround = false;
    bool wasOnGround = false;
    int wallDir = 0;
    bool isWallSliding = false;
    float wallCoyoteTimer = 0.0f;
    int wallCoyoteDir = 0;
    float coyoteTimer = 0.0f;
    float jumpBufferTimer = 0.0f;
    float wallJumpLock = 0.0f;
    bool canAirDash = true;
    bool canDoubleJump = true;
    bool inDoubleJump = false;

    // Dash & Swift-Step Sprint
    float dashTimer = 0.0f;
    float dashCooldown = 0.0f;
    float dashArcTimer = 0.0f;
    bool sprinting = false;
    float dashSlashWindow = 0.0f;
    bool dashDodged = false;
    int dashDir = 1;

    // Slam / Slash / Bind Heal
    bool slamming = false;
    float slamWindup = 0.0f;
    bool slamCanBreakFloor = false;
    float slashCooldown = 0.0f;
    int comboStep = 0;
    float comboResetTimer = 0.0f;
    bool slashActive = false;
    SlashArc slash{};
    uint32_t slashSeq = 0;

    float healHoldTimer = 0.0f;
    float healTickTimer = 0.0f;
    float healFailFlash = 0.0f;
    bool airBinding = false;

    // Survivability, Jades & Squash/Stretch
    bool reviveAvailable = true;
    bool pendingRespawn = false;
    float invulnTimer = 0.0f;
    float hurtBlinkTimer = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    int breatherHits = 0;
    float breatherLastHitTime = -10.0f;
    float bashRefundCd = 0.0f;
    float skySpeedTimer = 0.0f;

    // Movement Foley Timers
    float stepAudioTimer = 0.0f;
    float wallSlideAudioTimer = 0.0f;
    float prevFallSpeed = 0.0f;
    bool wasSprinting = false;
    int stepParity = 0;

    // Signature Sub-Mechanics & Animation
    HarpoonRuntime harpoon{};
    BashRuntime bash{};
    ButterflyRuntime butterfly{};
    HeroAnimController anim{};

    Rect bounds() const {
        return {pos.x - kWidth * 0.5f, pos.y - kHeight * 0.5f, kWidth, kHeight};
    }

    // Formal HSM State Transition — single authoritative exit/entry gate!
    void transitionTo(HeroStateId next) {
        if (state == next) return;
        // Deterministic exit cleanup of previous exclusive state
        switch (state) {
            case HeroStateId::Dash:
                dashTimer = 0.0f;
                break;
            case HeroStateId::HarpoonExtend:
            case HeroStateId::HarpoonZip:
                if (next != HeroStateId::HarpoonZip) {
                    harpoon.stage = HarpoonState::None;
                }
                break;
            case HeroStateId::Slam:
                slamming = false;
                slamWindup = 0.0f;
                break;
            case HeroStateId::BindHeal:
                healHoldTimer = 0.0f;
                healTickTimer = 0.0f;
                airBinding = false;
                break;
            case HeroStateId::BashAim:
                bash.aiming = false;
                break;
            case HeroStateId::Butterfly:
                butterfly.clear();
                break;
            case HeroStateId::Locomotion:
                break;
        }
        state = next;
        // Deterministic entry invariants
        if (next == HeroStateId::HarpoonExtend) {
            harpoon.stage = HarpoonState::Extending;
            dashTimer = 0.0f;
            dashArcTimer = 0.0f;
            sprinting = false;
        } else if (next == HeroStateId::HarpoonZip) {
            harpoon.stage = HarpoonState::Zipping;
        } else if (next == HeroStateId::Slam) {
            slamming = true;
            dashTimer = 0.0f;
            sprinting = false;
        } else if (next == HeroStateId::BashAim) {
            bash.aiming = true;
            dashTimer = 0.0f;
            sprinting = false;
            slamming = false;
            airBinding = false;
            healHoldTimer = 0.0f;
        } else if (next == HeroStateId::Butterfly) {
            butterfly.active = true;
            dashTimer = 0.0f;
            sprinting = false;
            slamming = false;
            harpoon.stage = HarpoonState::None;
            bash.aiming = false;
            healHoldTimer = 0.0f;
        }
    }

    void cancelOnDamage() {
        transitionTo(HeroStateId::Locomotion);
        dashTimer = 0.0f;
        dashArcTimer = 0.0f;
        sprinting = false;
        slamming = false;
        harpoon.stage = HarpoonState::None;
        bash.aiming = false;
        airBinding = false;
        healHoldTimer = 0.0f;
        healTickTimer = 0.0f;
    }

    void cancelOnOverlayOpen() {
        if (state == HeroStateId::BindHeal || state == HeroStateId::BashAim || state == HeroStateId::Butterfly) {
            transitionTo(HeroStateId::Locomotion);
        }
        healHoldTimer = 0.0f;
        healTickTimer = 0.0f;
        airBinding = false;
        sprinting = false;
        slashActive = false;
        harpoon.fadeTimer = 0.0f;
    }

    void resetForRoom() {
        transitionTo(HeroStateId::Locomotion);
        contact = ContactState{};
        hasSafeGroundPos = false;
        anim.reset();
        isWallSliding = false;
        stepAudioTimer = 0.0f;
        wallSlideAudioTimer = 0.0f;
        prevFallSpeed = 0.0f;
        wasSprinting = false;
        slashActive = false;
        slamming = false;
        slamCanBreakFloor = false;
        bash.clear();
        harpoon.clear();
        butterfly.clear();
        dashTimer = 0.0f;
        dashArcTimer = 0.0f;
        sprinting = false;
        airBinding = false;
        healHoldTimer = 0.0f;
        healTickTimer = 0.0f;
        pendingRespawn = false;
        hurtBlinkTimer = 0.0f;
        wallCoyoteTimer = 0.0f;
        wallCoyoteDir = 0;
        breatherHits = 0;
        breatherLastHitTime = -10.0f;
        bashRefundCd = 0.0f;
    }
};

} // namespace gd
