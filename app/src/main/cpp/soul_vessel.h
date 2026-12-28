#pragma once

#include "math_types.h"
#include "renderer.h"
#include "ui_chrome.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace gd {

// =========================================================================
// MODULAR DYNAMIC LIQUID SOUL VESSEL (Hollow Knight x RP6 Gyro Slosh!)
//   - Self-contained spring-damper pendulum fluid simulation
//   - Accepts lock-free Android Gravity + Gyroscope telemetry AND in-game
//     character acceleration / landing / dash / cast / hurt impulses
//   - Renders true circular-area-mapped twin-layer sloshing water, glowing
//     meniscus highlight, rising micro-bubbles, 33% heal-threshold glass
//     ticks, curved specular glass sheen & carved HudVessel filigree frame
// =========================================================================
class SoulVesselFluid {
public:
    void reset(float initialRatio = 0.5f) {
        float r = clampf(initialRatio, 0.0f, 1.0f);
        displayRatio_ = r;
        lastTargetRatio_ = r;
        tiltAngle_ = 0.0f;
        tiltVel_ = 0.0f;
        waveAmp_ = 1.0f;
        phase1_ = 0.0f;
        phase2_ = 1.8f;
        for (int i = 0; i < kNumBubbles; ++i) {
            bubbles_[i].xNorm = -0.62f + 1.24f * (static_cast<float>(i) / static_cast<float>(kNumBubbles - 1));
            bubbles_[i].life  = static_cast<float>(i) / static_cast<float>(kNumBubbles);
            bubbles_[i].speed = 0.42f + 0.14f * static_cast<float>(i % 3);
            bubbles_[i].rad   = 0.95f + 0.35f * static_cast<float>(i % 2);
        }
    }

    // Thread-safe Android UI/Sensor thread hook:
    //   screenGx: normalized gravity along screen +X (positive when right side of RP6 dips down)
    //   screenGy: normalized gravity along screen +Y (positive when RP6 is held upright)
    //   gyroZ   : angular velocity around screen normal in rad/s
    void setMotionSensor(float screenGx, float screenGy, float gyroZ) {
        sensorGx_.store(clampf(screenGx, -1.5f, 1.5f), std::memory_order_relaxed);
        sensorGy_.store(clampf(screenGy, -1.5f, 1.5f), std::memory_order_relaxed);
        sensorGyroZ_.store(clampf(gyroZ, -12.0f, 12.0f), std::memory_order_relaxed);
        hasSensor_.store(true, std::memory_order_relaxed);
    }

    // Immediate kinetic impulse (e.g., landing, dash, hurt, casting, low-soul shake)
    void addImpulse(float tiltKick, float waveKick) {
        tiltVel_ = clampf(tiltVel_ + tiltKick, -8.5f, 8.5f);
        waveAmp_ = clampf(waveAmp_ + waveKick, 0.8f, 5.2f);
    }

    void update(float dt, float targetRatio, float playerAccelX, float playerAccelY, bool healHolding) {
        float tgt = clampf(targetRatio, 0.0f, 1.0f);
        float deltaFill = tgt - lastTargetRatio_;
        if (std::fabs(deltaFill) > 0.015f) {
            // Sudden soul gain or spend triggers visible liquid swell & ripple!
            addImpulse((deltaFill > 0.0f ? 0.55f : -0.75f), std::min(2.6f, std::fabs(deltaFill) * 8.0f));
        }
        lastTargetRatio_ = tgt;

        // Smooth pour/drain easing so fill level glides visibly like water
        displayRatio_ = lerpf(displayRatio_, tgt, std::min(1.0f, dt * 7.8f));

        // 1. Equilibrium tilt angle from RP6 hardware gravity (clamped to +/-32 deg so always readable)
        float eqTilt = 0.0f;
        float gyroKick = 0.0f;
        if (hasSensor_.load(std::memory_order_relaxed)) {
            float gx = sensorGx_.load(std::memory_order_relaxed);
            float gy = sensorGy_.load(std::memory_order_relaxed);
            float gz = sensorGyroZ_.load(std::memory_order_relaxed);
            // Screen-space gravity is (gx, gy); water surface sits perpendicular to gravity => slope = -gx / gy
            float rawAngle = -std::atan2(gx, std::max(0.32f, std::fabs(gy)));
            // Subtle deadzone (2 deg) so resting handheld stays serene while intentional tilts respond immediately
            if (std::fabs(rawAngle) < 0.035f) rawAngle = 0.0f;
            eqTilt = clampf(rawAngle, -0.56f, 0.56f);
            gyroKick = clampf(gz * 0.42f, -3.2f, 3.2f);
            if (std::fabs(gz) > 0.35f) {
                waveAmp_ = clampf(waveAmp_ + std::fabs(gz) * dt * 2.2f, 0.85f, 5.0f);
            }
        }

        // 2. Fuse in-game character acceleration (inertia throws water opposite to character accel!)
        float gameTiltBias = clampf(-playerAccelX * 0.00011f, -0.34f, 0.34f);
        float targetAngle  = clampf(eqTilt + gameTiltBias, -0.64f, 0.64f);
        if (std::fabs(playerAccelX) > 450.0f || std::fabs(playerAccelY) > 600.0f) {
            float motionEnergy = std::min(1.8f, (std::fabs(playerAccelX) * 0.0007f + std::fabs(playerAccelY) * 0.0005f));
            waveAmp_ = clampf(waveAmp_ + motionEnergy * dt * 5.0f, 0.85f, 4.8f);
        }

        // 3. Damped spring-pendulum integration for authentic slosh inertia & overshoot!
        constexpr float kSpring  = 28.0f;
        constexpr float kDamping = 4.1f;
        float angAccel = (targetAngle - tiltAngle_) * kSpring - tiltVel_ * kDamping + gyroKick * 6.5f;
        tiltVel_ += angAccel * dt;
        tiltAngle_ = clampf(tiltAngle_ + tiltVel_ * dt, -0.68f, 0.68f);

        // 4. Wave amplitude decays smoothly toward gentle alive idle breathing swell (or lively boil while healing)
        float idleWave = healHolding ? 2.45f : (0.95f + 0.25f * std::fabs(tiltVel_));
        waveAmp_ = lerpf(waveAmp_, std::min(3.4f, idleWave), std::min(1.0f, dt * 2.8f));

        // 5. Advance dual harmonic capillary wave phases
        float waveRate = healHolding ? 7.8f : (3.4f + std::min(3.2f, std::fabs(tiltVel_) * 1.1f));
        phase1_ += dt * waveRate;
        phase2_ += dt * (waveRate * 1.48f);
        if (phase1_ > 1000.0f) phase1_ -= 500.0f;
        if (phase2_ > 1000.0f) phase2_ -= 500.0f;

        // 6. Rise micro-bubbles inside liquid
        float bubMult = healHolding ? 2.2f : (displayRatio_ >= 0.30f ? 1.0f : 0.55f);
        for (int i = 0; i < kNumBubbles; ++i) {
            bubbles_[i].life += dt * bubbles_[i].speed * bubMult;
            if (bubbles_[i].life >= 1.0f) {
                bubbles_[i].life -= 1.0f;
                // Spread deterministically across vessel width
                bubbles_[i].xNorm = -0.68f + 1.36f * std::fmod(bubbles_[i].xNorm * 1.73f + 0.61f + i * 0.13f, 1.0f);
                if (bubbles_[i].xNorm > 0.68f) bubbles_[i].xNorm -= 1.36f;
            }
        }
    }

    // Renders the complete dynamic liquid crystal orb + carved HudVessel filigree frame at (cx, cy)
    void render(Renderer& r, float cx, float cy, float innerRadius,
                float curSoul, float maxSoul, float healProgress,
                float failFlash, float timeSec) const {
        float fill = clampf(displayRatio_, 0.0f, 1.0f);
        bool healReady = (curSoul >= 33.0f);
        bool nearFull  = (curSoul >= maxSoul - 1.5f);
        float pulse    = 0.5f + 0.5f * std::sin(timeSec * 4.2f);
        float failAmt  = clampf(failFlash * 2.0f, 0.0f, 1.0f);

        // 1. Deep obsidian crystal cavity background
        r.drawCircle(cx, cy, innerRadius + 0.6f, {0.014f, 0.028f, 0.056f, 0.96f}, false);
        r.drawCircle(cx, cy, innerRadius - 1.2f, {0.022f, 0.044f, 0.082f, 0.92f}, false);

        // Soft ambient liquid glow behind the glass (breathes stronger when heal-ready!)
        if (fill > 0.03f) {
            Color glowC = healReady ? Color{0.30f, 0.98f, 0.88f, (0.24f + 0.12f * pulse) * fill}
                                    : Color{0.22f, 0.62f, 0.94f, 0.18f * fill};
            if (failAmt > 0.05f) glowC = lerpColor(glowC, {1.0f, 0.34f, 0.34f, 0.42f}, failAmt);
            r.drawSoftGlow(cx, cy + innerRadius * (0.45f - 0.45f * fill), innerRadius * 1.75f, glowC);
        }

        // 2. Compute exact circular-area-mapped baseline water Y (cap at 90% visual volume so even at
        //    100% full soul a crystal air-pocket remains at the crown and the live sloshing meniscus is always visible!)
        constexpr float kMaxVisualFill = 0.90f;
        float visualFill = fill * kMaxVisualFill;
        float yLevel = innerRadius * fillToNormalizedY(visualFill);
        float slope  = std::tan(tiltAngle_);

        // Damp wave amplitude near completely empty so meniscus seals cleanly
        float edgeDamp = std::sin(clampf(visualFill, 0.0f, 1.0f) * kPi);
        float amp1 = waveAmp_ * (0.28f + 0.72f * edgeDamp);
        float amp2 = amp1 * 0.48f;

        // Palette: cool sapphire when <33 soul, luminous turquoise-aqua when heal-ready (>=33), bright mist when full!
        Color frontTop = healReady ? Color{0.46f, 1.00f, 0.92f, 0.96f} : Color{0.34f, 0.74f, 0.98f, 0.92f};
        Color frontBot = healReady ? Color{0.08f, 0.48f, 0.56f, 0.98f} : Color{0.08f, 0.24f, 0.48f, 0.96f};
        Color backTop  = healReady ? Color{0.18f, 0.74f, 0.76f, 0.76f} : Color{0.14f, 0.44f, 0.72f, 0.70f};
        Color backBot  = healReady ? Color{0.06f, 0.32f, 0.44f, 0.85f} : Color{0.05f, 0.16f, 0.34f, 0.80f};
        Color foamCol  = healReady ? Color{0.92f, 1.00f, 0.98f, 0.94f} : Color{0.76f, 0.92f, 1.00f, 0.82f};

        if (nearFull) {
            frontTop = lerpColor(frontTop, {0.72f, 1.00f, 0.96f, 0.98f}, 0.25f + 0.20f * pulse);
        }
        if (failAmt > 0.01f) {
            frontTop = lerpColor(frontTop, {1.00f, 0.42f, 0.38f, 0.96f}, failAmt * 0.75f);
            frontBot = lerpColor(frontBot, {0.58f, 0.14f, 0.20f, 0.98f}, failAmt * 0.75f);
            foamCol  = lerpColor(foamCol,  {1.00f, 0.72f, 0.68f, 0.95f}, failAmt * 0.75f);
        }

        // Helper to evaluate back & front surface Y (relative to cy) at local horizontal offset lx in [-R, +R]
        auto surfBack = [&](float lx) -> float {
            float k = lx / innerRadius;
            float w = std::sin(k * 3.4f - phase1_ * 0.92f + 1.3f) * (amp1 * 0.85f)
                    + std::cos(k * 6.0f + phase2_ * 0.80f) * (amp2 * 0.75f);
            return yLevel + lx * (slope * 0.86f) + w - 0.8f;
        };
        auto surfFront = [&](float lx) -> float {
            float k = lx / innerRadius;
            float w = std::sin(k * 3.8f + phase1_) * amp1
                    + std::sin(k * 7.2f - phase2_) * amp2;
            return yLevel + lx * slope + w;
        };

        // 3. Draw circular-clipped 2-layer water columns (28 slices => ultra-smooth 80px-OLED curvature!)
        if (fill > 0.008f) {
            constexpr int kSlices = 28;
            float R = innerRadius - 0.5f;
            float step = (2.0f * R) / static_cast<float>(kSlices);

            // Pass A: Translucent back wave (adds unmistakable 3D sloshing depth!)
            for (int i = 0; i < kSlices; ++i) {
                float lx0 = -R + step * static_cast<float>(i);
                float lx1 = lx0 + step;
                float h0 = std::sqrt(std::max(0.0f, R * R - lx0 * lx0));
                float h1 = std::sqrt(std::max(0.0f, R * R - lx1 * lx1));
                float yTop0 = clampf(surfBack(lx0), -h0, h0);
                float yTop1 = clampf(surfBack(lx1), -h1, h1);
                if (yTop0 >= h0 - 0.05f && yTop1 >= h1 - 0.05f) continue;
                r.drawQuadGradV({cx + lx0, cy + yTop0}, {cx + lx1, cy + yTop1},
                                {cx + lx1, cy + h1},    {cx + lx0, cy + h0},
                                backTop, backBot, false);
            }

            // Pass B: Luminous front water body + shimmering meniscus foam crest
            for (int i = 0; i < kSlices; ++i) {
                float lx0 = -R + step * static_cast<float>(i);
                float lx1 = lx0 + step;
                float h0 = std::sqrt(std::max(0.0f, R * R - lx0 * lx0));
                float h1 = std::sqrt(std::max(0.0f, R * R - lx1 * lx1));
                float raw0 = surfFront(lx0);
                float raw1 = surfFront(lx1);
                float yTop0 = clampf(raw0, -h0, h0);
                float yTop1 = clampf(raw1, -h1, h1);
                if (yTop0 >= h0 - 0.05f && yTop1 >= h1 - 0.05f) continue;

                r.drawQuadGradV({cx + lx0, cy + yTop0}, {cx + lx1, cy + yTop1},
                                {cx + lx1, cy + h1},    {cx + lx0, cy + h0},
                                frontTop, frontBot, false);

                // Crisp glowing meniscus highlight wherever the liquid surface is exposed to air inside the sphere
                if (raw0 > -h0 + 0.8f && raw0 < h0 - 0.8f && raw1 > -h1 + 0.8f && raw1 < h1 - 0.8f) {
                    r.drawLine({cx + lx0, cy + yTop0 + 0.4f}, {cx + lx1, cy + yTop1 + 0.4f}, 1.9f, foamCol, false);
                }
            }

            // Pass C: Rising luminous micro-bubbles clipped strictly below the front waterline & inside glass!
            for (int i = 0; i < kNumBubbles; ++i) {
                const auto& b = bubbles_[i];
                float lx = b.xNorm * (R * 0.78f) + std::sin(timeSec * 3.0f + i * 1.9f) * 1.6f;
                float maxH = std::sqrt(std::max(0.0f, (R - 2.2f) * (R - 2.2f) - lx * lx));
                if (maxH < 2.0f) continue;
                float topLim = clampf(surfFront(lx) + 2.2f, -maxH, maxH);
                if (topLim >= maxH - 2.0f) continue;
                float ly = lerpf(maxH - 1.5f, topLim, b.life);
                float alpha = std::sin(b.life * kPi) * (healReady ? 0.78f : 0.48f);
                r.drawCircle(cx + lx, cy + ly, b.rad, foamCol.withAlpha(alpha), false);
            }
        }

        // 4. Subtle glass-etched 33-Soul Heal-Threshold ticks on inner left/right rim (synced to kMaxVisualFill!)
        {
            float healFrac = clampf(33.0f / std::max(33.0f, maxSoul), 0.1f, 0.9f) * kMaxVisualFill;
            float ty = innerRadius * fillToNormalizedY(healFrac);
            float chordX = std::sqrt(std::max(0.0f, innerRadius * innerRadius - ty * ty));
            if (chordX > 6.0f) {
                Color tickCol = healReady ? ui::kGold.withAlpha(0.88f) : ui::kGoldDim.withAlpha(0.55f);
                r.drawLine({cx - chordX + 1.0f, cy + ty}, {cx - chordX + 4.8f, cy + ty}, 1.3f, tickCol, false);
                r.drawLine({cx + chordX - 4.8f, cy + ty}, {cx + chordX - 1.0f, cy + ty}, 1.3f, tickCol, false);
            }
        }

        // 5. Delicate top-left spherical glass specular reflection (sells the crystal container look!)
        r.drawArcLine({cx, cy}, innerRadius - 3.6f, -kPi * 0.82f, -kPi * 0.56f, 6, 1.8f,
                      {0.96f, 1.00f, 1.00f, 0.34f}, false);
        r.drawCircle(cx - innerRadius * 0.40f, cy - innerRadius * 0.46f, 2.0f,
                     {1.00f, 1.00f, 1.00f, 0.42f}, false);

        // 6. Heal-hold progress ring + Carved Antique-Gold HudVessel Filigree Frame on top
        if (healProgress > 0.005f) {
            r.drawArcLine({cx, cy}, innerRadius + 7.5f, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * clampf(healProgress, 0.f, 1.f),
                          24, 2.8f, {0.68f, 1.0f, 0.88f, 1.0f}, false);
        }
        if (r.hasUiChrome()) {
            Color vesselTint = (failAmt > 0.02f)
                ? lerpColor({1.0f, 0.96f, 0.88f, 0.98f}, {1.0f, 0.42f, 0.40f, 1.0f}, failAmt)
                : ((healProgress > 0.005f) ? Color{0.82f, 1.0f, 0.92f, 1.0f} : Color{0.98f, 0.95f, 0.88f, 0.98f});
            r.drawUiChrome(UiChromeId::HudVessel, cx, cy, (innerRadius + 10.5f) * 2.0f, (innerRadius + 10.5f) * 2.0f,
                           vesselTint, true);
        } else {
            r.drawRing(cx, cy, innerRadius + 2.2f, 0.14f, ui::kGold.withAlpha(0.92f), false);
        }
    }

private:
    // Exact inverse circular-segment area mapping via strict monotone bisection (ZERO overshoot!)
    // Solves (theta - sin(theta)cos(theta)) / pi = fill for theta in [0, pi], returning y = cos(theta) in [+1, -1].
    static float fillToNormalizedY(float fill) {
        if (fill <= 0.0f) return 1.0f;
        if (fill >= 1.0f) return -1.0f;
        float target = fill * kPi;
        float lo = 0.0f;
        float hi = kPi;
        for (int it = 0; it < 9; ++it) {
            float mid = 0.5f * (lo + hi);
            float area = mid - std::sin(mid) * std::cos(mid);
            if (area < target) lo = mid;
            else               hi = mid;
        }
        return std::cos(0.5f * (lo + hi));
    }

    static constexpr int kNumBubbles = 7;
    struct Bubble {
        float xNorm = 0.0f;
        float life = 0.0f;
        float speed = 0.5f;
        float rad = 1.0f;
    };

    float displayRatio_ = 0.5f;
    float lastTargetRatio_ = 0.5f;
    float tiltAngle_ = 0.0f;
    float tiltVel_ = 0.0f;
    float waveAmp_ = 1.0f;
    float phase1_ = 0.0f;
    float phase2_ = 1.8f;
    Bubble bubbles_[kNumBubbles]{};

    std::atomic<bool>  hasSensor_{false};
    std::atomic<float> sensorGx_{0.0f};
    std::atomic<float> sensorGy_{1.0f};
    std::atomic<float> sensorGyroZ_{0.0f};
};

} // namespace gd
