#pragma once

#include "yimu_anim_data.h"
#include <algorithm>
#include <cmath>

namespace gd {

struct HeroAnimInput {
    bool inShrineMenu = false;
    bool onGround = true;
    bool wallSliding = false;
    int facing = 1;
    float vx = 0.0f;
    float vy = 0.0f;
    float runRefSpeed = 295.0f; // Effective runSpeed (runSpeed * jade/buff speed mult) for scale-invariant Walk/Run thresholds
    bool slamming = false;
    bool harpoonThrowing = false;
    bool harpoonZipping = false;
    bool dashing = false;
    bool sprinting = false;
    bool healing = false;
    bool parrying = false;
    bool slashActive = false;
    int slashDirY = 0;      // -1=Up, 0=Side, 1=Down
    int slashComboStep = 0; // alternates SlashSide1 / SlashSide2!
    uint32_t slashSeq = 0;  // increments on every swing so QuickSlash combos cleanly restart frame 0!
};

// Shared Silk Crest pose choreography (pure functions): drives BOTH world renderPlayer and Shrine star-wheel preview
// from the exact same formula so gameplay animation and the skill codex animation can never drift apart.
inline bool getThreadStormPoseFrame(float timerRemaining, int& outFrame, bool& outAlignFeet) {
    if (timerRemaining <= 0.0f) return false;
    const float age = 0.48f - timerRemaining; // ThreadStorm base duration is 0.48s (4 ticks at 0.12s)
    if (age >= 0.10f && age < 0.42f) {
        float segF = (age - 0.10f) / 0.12f;
        int seg = static_cast<int>(segF);
        float u = segF - static_cast<float>(seg);
        const auto& cm = getYimuClipMeta((seg % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2);
        outFrame = cm.startFrame + std::min(cm.frameCount - 1, (u < 0.28f ? 1 : 2));
        outAlignFeet = true;
        return true;
    }
    if (age >= 0.42f) {
        outFrame = getYimuClipMeta(YimuClipId::Idle).startFrame;
        outAlignFeet = true;
        return true;
    }
    return false; // First 0.10s naturally plays CastSkill cast pose
}

inline bool getPhantomFlurryPoseFrame(float timerRemaining, int& outFrame, bool& outAlignFeet) {
    if (timerRemaining <= 0.0f) return false;
    const float age = 0.38f - timerRemaining; // Phantom Flurry 5 hits x 0.072s over 0.38s window
    int seg = std::min(4, std::max(0, static_cast<int>(age / 0.072f)));
    float u = (age - static_cast<float>(seg) * 0.072f) / 0.072f;
    const auto& cm = getYimuClipMeta((seg % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2);
    int rel = (seg == 4 || u >= 0.5f) ? 2 : 1; // Finisher holds crisp follow-through frame
    outFrame = cm.startFrame + std::min(cm.frameCount - 1, rel);
    outAlignFeet = true;
    return true;
}

class HeroAnimController {
public:
    void reset() {
        clip_ = YimuClipId::Idle;
        clipTime_ = 0.0f;
        prevOnGround_ = true;
        prevFacing_ = 1;
        wasRunning_ = false;
        wasWalking_ = false;
        oneShotTimer_ = 0.0f;
        oneShotClip_ = YimuClipId::Idle;
        hurtTimer_ = 0.0f;
        castTimer_ = 0.0f;
        doubleJumpTimer_ = 0.0f;
        wallJumpTimer_ = 0.0f;
        skillPoseTimer_ = 0.0f;
        skillPoseClip_ = YimuClipId::Idle;
        prevSlashActive_ = false;
        prevSlashSeq_ = 0;
    }

    void triggerHurt(float dur = 0.24f) {
        hurtTimer_ = std::max(hurtTimer_, dur);
        castTimer_ = 0.0f;
        skillPoseTimer_ = 0.0f;
        setClip(YimuClipId::Hurt, true);
    }

    void triggerDoubleJump(float dur = 0.28f) {
        doubleJumpTimer_ = dur;
        setClip(YimuClipId::DoubleJump, true);
    }

    void triggerWallJump(float dur = 0.16f) {
        wallJumpTimer_ = dur;
        setClip(YimuClipId::WallJump, true);
    }

    static float clipDuration(YimuClipId c) {
        const auto& m = getYimuClipMeta(c);
        return (m.fps > 0.01f) ? (static_cast<float>(m.frameCount) / m.fps) : 0.1f;
    }

    void triggerCast(float dur = 0.25f) {
        // Never hold past the natural end of CastSkill (prevents frozen last-frame stutter)
        float clipDur = clipDuration(YimuClipId::CastSkill);
        castTimer_ = std::min(clipDur, std::max(castTimer_, dur));
        skillPoseTimer_ = 0.0f;
        setClip(YimuClipId::CastSkill, true);
    }

    // Explicit skill choreography pose (Dash lunge, backflip, Parry shield, alternating Flurry slashes),
    // clamped to the clip's natural length so non-loop clips never freeze on their last frame.
    void triggerSkillPose(YimuClipId c, float dur) {
        skillPoseClip_ = c;
        skillPoseTimer_ = std::min(dur, clipDuration(c));
        castTimer_ = 0.0f;
        setClip(c, true);
    }

    void tickIdleOnly(float dt, bool shrineRest) {
        setClip(shrineRest ? YimuClipId::ShrineRest : YimuClipId::Idle, false);
        advanceTime(dt);
    }

    void update(float dt, const HeroAnimInput& in) {
        if (hurtTimer_ > 0.0f)       hurtTimer_ = std::max(0.0f, hurtTimer_ - dt);
        if (castTimer_ > 0.0f)       castTimer_ = std::max(0.0f, castTimer_ - dt);
        if (doubleJumpTimer_ > 0.0f) doubleJumpTimer_ = std::max(0.0f, doubleJumpTimer_ - dt);
        if (wallJumpTimer_ > 0.0f)   wallJumpTimer_ = std::max(0.0f, wallJumpTimer_ - dt);
        if (oneShotTimer_ > 0.0f)    oneShotTimer_ = std::max(0.0f, oneShotTimer_ - dt);
        if (skillPoseTimer_ > 0.0f)  skillPoseTimer_ = std::max(0.0f, skillPoseTimer_ - dt);

        bool justLanded = (!prevOnGround_ && in.onGround);
        bool justTurned = (in.onGround && in.facing != prevFacing_);
        float absVx = std::fabs(in.vx);
        float refRun = std::max(80.0f, in.runRefSpeed);
        bool movingNow = (in.onGround && absVx > 16.0f);
        // Scale-invariant Walk/Run hysteresis (at default runSpeed=295: 0.46*295=135.7 enter, 0.39*295=115.1 exit).
        // Walk curve tops out at 0.36*refRun so slow-stick input never flips into Run even with Windstrider / runSpeed=400.
        bool runningNow = in.onGround && (wasRunning_ ? (absVx > refRun * 0.39f) : (absVx > refRun * 0.46f));
        bool walkingNow = (movingNow && !runningNow);
        bool justStartedRun = (in.onGround && !wasRunning_ && runningNow);
        bool justStoppedRun = (in.onGround && wasRunning_ && !runningNow);
        bool slashJustStarted = (in.slashActive && (!prevSlashActive_ || in.slashSeq != prevSlashSeq_));

        if (justLanded) {
            doubleJumpTimer_ = 0.0f;
            wallJumpTimer_ = 0.0f;
            if (!runningNow) startOneShot(YimuClipId::Land, 0.13f);
        } else if (justTurned && !wasRunning_) {
            startOneShot(YimuClipId::Turn, 0.085f);
        } else if (justStartedRun && !wasWalking_) {
            // Only play RunStart lunge when accelerating from Idle; Walk -> Run flows directly into RunLoop!
            startOneShot(YimuClipId::RunStart, 0.10f);
        } else if (justStoppedRun && !movingNow) {
            startOneShot(YimuClipId::RunStop, 0.12f);
        }

        // Strict Silksong-style action priority selection
        YimuClipId target = YimuClipId::Idle;
        bool forceRestart = false;

        if (in.inShrineMenu) {
            target = YimuClipId::ShrineRest;
        } else if (hurtTimer_ > 0.0f) {
            target = YimuClipId::Hurt;
        } else if (in.slamming) {
            target = YimuClipId::SlamDive;
        } else if (in.harpoonZipping) {
            target = YimuClipId::HarpoonZip;
        } else if (in.harpoonThrowing) {
            target = YimuClipId::HarpoonThrow;
        } else if (in.dashing) {
            target = YimuClipId::Dash;
        } else if (in.healing) {
            target = YimuClipId::Heal;
        } else if (in.parrying) {
            target = YimuClipId::Parry;
        } else if (in.slashActive) {
            if (in.slashDirY < 0)      target = YimuClipId::SlashUp;
            else if (in.slashDirY > 0) target = YimuClipId::SlashDown;
            else                       target = (in.slashComboStep % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2;
            if (slashJustStarted) forceRestart = true;
        } else if (skillPoseTimer_ > 0.0f) {
            target = skillPoseClip_;
        } else if (castTimer_ > 0.0f) {
            target = YimuClipId::CastSkill;
        } else if (!in.onGround) {
            oneShotTimer_ = 0.0f; // Leaving ground immediately cancels ground transitions
            if (doubleJumpTimer_ > 0.0f)     target = YimuClipId::DoubleJump;
            else if (wallJumpTimer_ > 0.0f)  target = YimuClipId::WallJump;
            else if (in.wallSliding)         target = YimuClipId::WallSlide;
            else if (in.vy < -85.0f)         target = YimuClipId::JumpRise;
            else if (in.vy <= 85.0f)         target = YimuClipId::JumpApex;
            else                             target = YimuClipId::FallLoop;
        } else {
            // Grounded locomotion: Hold-R2 Sprint > RunStart/Stop transitions > RunLoop / gentle Walk / Idle
            if (in.sprinting) {
                oneShotTimer_ = 0.0f;
                target = YimuClipId::Sprint;
            } else if (oneShotTimer_ > 0.0f) {
                // Moving immediately breaks out of Land or RunStop for crisp zero-lag control feel!
                if ((oneShotClip_ == YimuClipId::Land || oneShotClip_ == YimuClipId::RunStop) && movingNow) {
                    oneShotTimer_ = 0.0f;
                    target = runningNow ? YimuClipId::RunLoop : YimuClipId::Walk;
                } else {
                    target = oneShotClip_;
                }
            } else {
                target = runningNow ? YimuClipId::RunLoop : (movingNow ? YimuClipId::Walk : YimuClipId::Idle);
            }
        }

        setClip(target, forceRestart);
        advanceTime(dt);

        prevOnGround_ = in.onGround;
        prevFacing_ = in.facing;
        wasRunning_ = runningNow;
        wasWalking_ = walkingNow;
        prevSlashActive_ = in.slashActive;
        prevSlashSeq_ = in.slashSeq;
    }

    YimuClipId currentClip() const { return clip_; }

    int currentFrameIndex() const {
        const auto& m = getYimuClipMeta(clip_);
        if (m.frameCount <= 1) return m.startFrame;
        int raw = static_cast<int>(clipTime_ * m.fps);
        if (m.loop) {
            if (raw < m.frameCount) return m.startFrame + raw;
            int loopLen = std::max(1, m.frameCount - m.loopStart);
            int rel = m.loopStart + ((raw - m.loopStart) % loopLen);
            return m.startFrame + rel;
        }
        return m.startFrame + std::min(raw, m.frameCount - 1);
    }

    bool alignFeetToGround() const {
        return clip_ != YimuClipId::Dash &&
               clip_ != YimuClipId::SlamDive &&
               clip_ != YimuClipId::SlashDown &&
               clip_ != YimuClipId::DoubleJump;
    }

private:
    // dur <= 0 -> derive full duration from clip metadata so Turn/Land/RunStart/RunStop never get cut short
    void startOneShot(YimuClipId c, float dur = 0.0f) {
        oneShotClip_ = c;
        oneShotTimer_ = (dur > 0.0f) ? std::min(dur, clipDuration(c)) : clipDuration(c);
    }

    void setClip(YimuClipId next, bool forceRestart) {
        if (clip_ != next || forceRestart) {
            clip_ = next;
            clipTime_ = 0.0f;
        }
    }

    void advanceTime(float dt) {
        clipTime_ += dt;
        // Keep clipTime_ bounded cleanly so long Idle sessions never lose float precision
        if (clipTime_ > 1000.0f) clipTime_ -= 500.0f;
    }

    YimuClipId clip_ = YimuClipId::Idle;
    float clipTime_ = 0.0f;
    bool prevOnGround_ = true;
    int prevFacing_ = 1;
    bool wasRunning_ = false;
    bool wasWalking_ = false;
    bool prevSlashActive_ = false;
    uint32_t prevSlashSeq_ = 0;

    YimuClipId oneShotClip_ = YimuClipId::Idle;
    float oneShotTimer_ = 0.0f;
    YimuClipId skillPoseClip_ = YimuClipId::Idle;
    float skillPoseTimer_ = 0.0f;
    float hurtTimer_ = 0.0f;
    float castTimer_ = 0.0f;
    float doubleJumpTimer_ = 0.0f;
    float wallJumpTimer_ = 0.0f;
};

} // namespace gd
