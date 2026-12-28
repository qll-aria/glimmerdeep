#pragma once

#include "../../math_types.h"
#include <algorithm>
#include <chrono>

namespace gd {

// =========================================================================
// TIME & HITSTOP CONTROLLER (Deterministic 120Hz fixed-step + Freeze Frame)
// =========================================================================
class TimeController {
public:
    static constexpr float kFixedDt = 1.0f / 120.0f;

    void resetFrameClock() {
        hasLastFrame_ = false;
        accumTime_ = 0.0f;
    }

    void requestHitstop(float durationSec) {
        hitstopTimer_ = std::max(hitstopTimer_, durationSec);
    }

    bool isInHitstop() const { return hitstopTimer_ > 0.0f; }

    // Advances hitstop by dt; returns true if frame is currently frozen in hitstop
    bool consumeHitstop(float dt) {
        if (hitstopTimer_ > 0.0f) {
            hitstopTimer_ = std::max(0.0f, hitstopTimer_ - dt);
            return true;
        }
        return false;
    }

    void advanceGlobal(float dt) { globalTime_ += dt; }
    float globalTime() const { return globalTime_; }
    float fpsSmooth() const { return fpsSmooth_; }

    // Computes how many deterministic 120Hz fixed steps to run this display frame
    int beginFrame(int targetFps) {
        auto now = Clock::now();
        if (hasLastFrame_ && targetFps <= 60) {
            constexpr auto kMinFrame60 = std::chrono::microseconds(16200);
            auto elapsed = now - lastFrameTime_;
            if (elapsed < kMinFrame60) {
                return -1; // Caller sleeps remainder before re-reading clock if desired
            }
        }
        float dt = kFixedDt;
        if (hasLastFrame_) {
            dt = std::chrono::duration<float>(now - lastFrameTime_).count();
            dt = clampf(dt, 0.001f, 0.05f);
            fpsSmooth_ = lerpf(fpsSmooth_, 1.0f / std::max(0.001f, dt), 0.10f);
        }
        lastFrameTime_ = now;
        hasLastFrame_ = true;

        accumTime_ = std::min(accumTime_ + dt, kFixedDt * 6.0f);
        int steps = 0;
        while (accumTime_ >= kFixedDt && steps < 6) {
            accumTime_ -= kFixedDt;
            steps++;
        }
        if (steps == 0 && accumTime_ >= kFixedDt * 0.72f) {
            accumTime_ = 0.0f;
            steps = 1;
        }
        return steps;
    }

    using Clock = std::chrono::steady_clock;
    bool hasLastFrame() const { return hasLastFrame_; }
    Clock::time_point lastFrameTime() const { return lastFrameTime_; }

private:
    Clock::time_point lastFrameTime_{};
    bool hasLastFrame_ = false;
    float accumTime_ = 0.0f;
    float fpsSmooth_ = 120.0f;
    float globalTime_ = 0.0f;
    float hitstopTimer_ = 0.0f;
};

} // namespace gd
