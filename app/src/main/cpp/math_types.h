#pragma once

#include <cmath>
#include <cstdint>
#include <algorithm>

namespace gd {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kVirtualW = 960.0f;
constexpr float kVirtualH = 540.0f;
constexpr float kTileSize = 32.0f;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s) { x *= s; y *= s; return *this; }

    float lenSq() const { return x * x + y * y; }
    float len() const { return std::sqrt(lenSq()); }
    Vec2 normalized() const {
        float l = len();
        return (l > 1e-5f) ? Vec2{x / l, y / l} : Vec2{0.0f, 0.0f};
    }
};

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1.0f) : r(r_), g(g_), b(b_), a(a_) {}

    Color withAlpha(float na) const { return {r, g, b, na}; }
    Color scaled(float s) const { return {r * s, g * s, b * s, a}; }
};

inline Color lerpColor(const Color& a, const Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return {
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t
    };
}

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    float left() const { return x; }
    float right() const { return x + w; }
    float top() const { return y; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }

    bool intersects(const Rect& o) const {
        return x < o.x + o.w && x + w > o.x && y < o.y + o.h && y + h > o.y;
    }

    bool contains(Vec2 p) const {
        return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h;
    }

    Rect expanded(float pad) const {
        return {x - pad, y - pad, w + pad * 2.0f, h + pad * 2.0f};
    }
};

struct Rng {
    uint32_t state = 0xA341316Cu;
    uint32_t nextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float next01() {
        return static_cast<float>(nextU32() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }
    float range(float lo, float hi) {
        return lo + (hi - lo) * next01();
    }
};

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float approach(float cur, float target, float maxDelta) {
    if (cur < target) return std::min(cur + maxDelta, target);
    if (cur > target) return std::max(cur - maxDelta, target);
    return target;
}

// Tunable gameplay physics & feel parameters (exposed in Pause Menu for live RP6 tuning!)
struct PhysicsConfig {
    float runSpeed = 295.0f;
    float groundAccel = 2800.0f;
    float groundDecel = 3100.0f;
    float airAccel = 2000.0f;
    float airDecel = 1200.0f;

    float gravity = 1650.0f;
    float maxFallSpeed = 680.0f;
    float jumpVel = 635.0f;
    float doubleJumpVel = 715.0f;
    float jumpCutMult = 0.46f;

    float coyoteTime = 0.105f;
    float jumpBuffer = 0.125f;
    float apexThreshold = 95.0f;
    float apexGravityMult = 0.58f;

    float wallSlideSpeed = 88.0f;
    float wallJumpVx = 278.0f;
    float wallJumpVy = 600.0f;

    float dashSpeed = 780.0f;
    float dashDuration = 0.165f;
    float dashCooldown = 0.24f;

    float pogoVel = 575.0f;
    float slashCooldown = 0.24f;
    float slashDuration = 0.135f;

    float slamSpeed = 860.0f;
    float hitstopLight = 0.038f;
    float hitstopHeavy = 0.068f;

    float bloomIntensity = 0.92f;
    float sfxVolume = 0.85f;
    float bgmVolume = 0.55f;
    bool hapticsEnabled = true;
    bool nintendoLayout = false; // false = Xbox (A=Jump, B=Heal), true = Nintendo (B=Jump, A=Heal)
    int targetFps = 120;         // 60 or 120 Hz display & frame pacing target
    bool showSpeedrunTimer = false; // Hidden by default; toggleable in Settings -> Display
    bool showFps = false;           // Hidden by default; toggleable in Settings -> Display
    bool showDebugOverlay = false;  // Engine Developer Debug Overlay (hitboxes, slopes, volumes, triggers)
};

} // namespace gd
