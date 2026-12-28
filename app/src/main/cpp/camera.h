#pragma once

#include "math_types.h"
#include <algorithm>
#include <cmath>

namespace gd {

struct CameraInput {
    Vec2 playerPos{0.0f, 0.0f};
    Vec2 playerVel{0.0f, 0.0f};
    int facing = 1;
    bool onGround = true;
    bool sprinting = false;
    bool dashing = false;
    float lookX = 0.0f; // Right analog stick X (-1..1) for smooth free camera peek
    float lookY = 0.0f; // Right analog stick Y (-1..1) for smooth up/down camera peek
    bool busy = false;  // healing, bashing, slamming, etc.
    bool bossActive = false;
    Vec2 bossPos{0.0f, 0.0f};
    bool hasLockRect = false;
    Rect lockRect{0.0f, 0.0f, 0.0f, 0.0f}; // Silksong CameraLockArea bounds
    float roomW = kVirtualW;
    float roomH = kVirtualH;
};

// Dedicated Silksong-style 2D camera controller:
//  - Gentle horizontal deadzone + damped directional/sprint look-ahead (zero combat whipsaw)
//  - Dedicated Right Analog Stick camera peek (smooth up/down/left/right scouting, never hijacks D-pad/left stick!)
//  - Fast-fall downward bias so landing hazards appear earlier
//  - Subtle Boss arena framing that keeps both player and Boss readable
//  - Directional micro-kick for crisp hits, parries, and dashes
class CameraController {
public:
    void snapTo(Vec2 focus, float roomW, float roomH) {
        focusX_ = focus.x;
        lookAheadX_ = 0.0f;
        peekOffsetX_ = 0.0f;
        peekOffsetY_ = 0.0f;
        fallOffsetY_ = 0.0f;
        kickOffset_ = {0.0f, 0.0f};
        pos_ = clampToRoom({focus.x - kVirtualW * 0.5f, focus.y - kVirtualH * 0.5f}, roomW, roomH);
    }

    void addKick(Vec2 impulse) {
        kickOffset_.x = clampf(kickOffset_.x + impulse.x, -16.0f, 16.0f);
        kickOffset_.y = clampf(kickOffset_.y + impulse.y, -14.0f, 14.0f);
    }

    Vec2 updatePlaying(float dt, const CameraInput& in) {
        // 1. Horizontal micro-deadzone (prevents jitter on tiny spacing adjustments)
        constexpr float kDeadzoneX = 18.0f;
        float dx = in.playerPos.x - focusX_;
        if (dx > kDeadzoneX)       focusX_ = in.playerPos.x - kDeadzoneX;
        else if (dx < -kDeadzoneX) focusX_ = in.playerPos.x + kDeadzoneX;

        // 2. Damped facing & sprint look-ahead
        float wantLookX = static_cast<float>(in.facing) *
                          (in.sprinting ? 84.0f : (in.dashing ? 72.0f : 44.0f));
        lookAheadX_ = lerpf(lookAheadX_, wantLookX, std::min(1.0f, dt * 4.4f));

        // 3. Dedicated Right Analog Stick Camera Peek (smooth, instant, zero conflict with movement!)
        bool allowPeek = !in.busy && !in.bossActive;
        float wantPeekX = allowPeek ? (clampf(in.lookX, -1.0f, 1.0f) * 124.0f) : 0.0f;
        float wantPeekY = allowPeek
                              ? ((in.lookY < 0.0f) ? (clampf(in.lookY, -1.0f, 0.0f) * 140.0f)
                                                   : (clampf(in.lookY,  0.0f, 1.0f) * 150.0f))
                              : 0.0f;
        bool peeking = (std::fabs(wantPeekX) > 2.0f || std::fabs(wantPeekY) > 2.0f);
        float peekRate = peeking ? 7.2f : 10.5f;
        peekOffsetX_ = lerpf(peekOffsetX_, wantPeekX, std::min(1.0f, dt * peekRate));
        peekOffsetY_ = lerpf(peekOffsetY_, wantPeekY, std::min(1.0f, dt * peekRate));

        // 4. High-speed fall downward look-ahead
        float wantFallY = (!in.onGround && in.playerVel.y > 340.0f)
                              ? clampf((in.playerVel.y - 340.0f) / 340.0f, 0.0f, 1.0f) * 56.0f
                              : 0.0f;
        fallOffsetY_ = lerpf(fallOffsetY_, wantFallY, std::min(1.0f, dt * (wantFallY > 1.0f ? 5.5f : 9.0f)));

        // 5. Target point + subtle Boss arena framing
        float targetCenterX = focusX_ + lookAheadX_ + peekOffsetX_;
        float targetCenterY = in.playerPos.y + peekOffsetY_ + fallOffsetY_;
        if (in.bossActive) {
            float bx = clampf((in.bossPos.x - in.playerPos.x) * 0.22f, -136.0f, 136.0f);
            float by = clampf((in.bossPos.y - in.playerPos.y) * 0.18f, -64.0f, 64.0f);
            targetCenterX = in.playerPos.x + bx + lookAheadX_ * 0.45f;
            targetCenterY = in.playerPos.y + by + fallOffsetY_ * 0.5f;
        }

        Vec2 desired = clampToRoom({targetCenterX - kVirtualW * 0.5f, targetCenterY - kVirtualH * 0.52f},
                                   in.roomW, in.roomH);
        if (in.hasLockRect) {
            desired = clampToRect(desired, in.lockRect);
        }
        pos_.x = lerpf(pos_.x, desired.x, std::min(1.0f, dt * 8.8f));
        pos_.y = lerpf(pos_.y, desired.y, std::min(1.0f, dt * 7.6f));

        // 6. Decay directional micro-kick smoothly back to zero
        kickOffset_.x = lerpf(kickOffset_.x, 0.0f, std::min(1.0f, dt * 18.0f));
        kickOffset_.y = lerpf(kickOffset_.y, 0.0f, std::min(1.0f, dt * 18.0f));

        Vec2 finalCam = clampToRoom(pos_ + kickOffset_, in.roomW, in.roomH);
        return in.hasLockRect ? clampToRect(finalCam, in.lockRect) : finalCam;
    }

    Vec2 updateFollowPoint(float dt, Vec2 worldPoint, float roomW, float roomH, float speed = 8.0f) {
        peekOffsetX_ = lerpf(peekOffsetX_, 0.0f, std::min(1.0f, dt * 10.0f));
        peekOffsetY_ = lerpf(peekOffsetY_, 0.0f, std::min(1.0f, dt * 10.0f));
        fallOffsetY_ = lerpf(fallOffsetY_, 0.0f, std::min(1.0f, dt * 10.0f));
        kickOffset_.x = lerpf(kickOffset_.x, 0.0f, std::min(1.0f, dt * 16.0f));
        kickOffset_.y = lerpf(kickOffset_.y, 0.0f, std::min(1.0f, dt * 16.0f));

        Vec2 desired = clampToRoom({worldPoint.x - kVirtualW * 0.5f, worldPoint.y - kVirtualH * 0.5f},
                                   roomW, roomH);
        pos_.x = lerpf(pos_.x, desired.x, std::min(1.0f, dt * speed));
        pos_.y = lerpf(pos_.y, desired.y, std::min(1.0f, dt * speed));
        return pos_;
    }

private:
    static Vec2 clampToRoom(Vec2 p, float roomW, float roomH) {
        return {
            clampf(p.x, 0.0f, std::max(0.0f, roomW - kVirtualW)),
            clampf(p.y, 0.0f, std::max(0.0f, roomH - kVirtualH))
        };
    }

    static Vec2 clampToRect(Vec2 p, const Rect& lock) {
        float minX = lock.left();
        float maxX = std::max(minX, lock.right() - kVirtualW);
        float minY = lock.top();
        float maxY = std::max(minY, lock.bottom() - kVirtualH);
        return {clampf(p.x, minX, maxX), clampf(p.y, minY, maxY)};
    }

    Vec2 pos_{0.0f, 0.0f};
    float focusX_ = 0.0f;
    float lookAheadX_ = 0.0f;
    float peekOffsetX_ = 0.0f;
    float peekOffsetY_ = 0.0f;
    float fallOffsetY_ = 0.0f;
    Vec2 kickOffset_{0.0f, 0.0f};
};

} // namespace gd
