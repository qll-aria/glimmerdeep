#pragma once

#include "../../renderer.h"
#include <algorithm>
#include <cmath>

namespace gd::vfx_shapes {

// =========================================================================
// Unified Shared Procedural VFX Primitives (Silk / Aegis / Astral / Shrine)
// Single source of truth: zero allocations, zero font-atlas flushes,
// compiles cleanly under -Wall -Wextra -Wunused -Werror.
// =========================================================================

inline float detRand(int seed) {
    float x = std::sin(static_cast<float>(seed) * 12.9898f + 78.233f) * 43758.5453f;
    return x - std::floor(x);
}

inline float easeOutCubic(float u) {
    u = clampf(u, 0.0f, 1.0f);
    float inv = 1.0f - u;
    return 1.0f - inv * inv * inv;
}

inline float easeOutExpo(float u) {
    u = clampf(u, 0.0f, 1.0f);
    return (u >= 1.0f) ? 1.0f : (1.0f - std::pow(2.0f, -10.0f * u));
}

inline void drawRingPx(Renderer& r, float cx, float cy, float rad, float thickPx, const Color& c, bool glow) {
    if (rad <= 0.5f || c.a <= 0.003f || thickPx <= 0.05f) return;
    int segs = std::clamp(static_cast<int>(rad * 0.55f), 20, 64);
    r.drawArcLine({cx, cy}, rad, 0.0f, kTwoPi, segs, thickPx, c, glow);
}

inline void drawStar4(Renderer& r, float x, float y, float rad, const Color& c, float rot, bool glow, float innerRatio = 0.28f) {
    if (rad <= 0.3f || c.a <= 0.01f) return;
    Vec2 pts[8];
    for (int i = 0; i < 8; ++i) {
        float a = rot + static_cast<float>(i) * (kPi * 0.25f);
        float rr = (i % 2 == 0) ? rad : (rad * innerRatio);
        pts[i] = {x + std::cos(a) * rr, y + std::sin(a) * rr};
    }
    Vec2 center{x, y};
    for (int i = 0; i < 8; ++i) r.drawTriangle(center, pts[i], pts[(i + 1) % 8], c, glow);
}

inline void drawQuadCurve(Renderer& r, Vec2 a, Vec2 ctrl, Vec2 b, float thickPx, const Color& c, bool glow, int segs = 8) {
    if (c.a <= 0.003f || thickPx <= 0.05f) return;
    Vec2 prev = a;
    for (int i = 1; i <= segs; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(segs);
        float u = 1.0f - t;
        Vec2 p{u * u * a.x + 2.0f * u * t * ctrl.x + t * t * b.x,
               u * u * a.y + 2.0f * u * t * ctrl.y + t * t * b.y};
        r.drawLine(prev, p, thickPx, c, glow);
        prev = p;
    }
}

inline void drawSagCord(Renderer& r, Vec2 a, Vec2 b, float sag, float thickPx, const Color& c, bool glow) {
    drawQuadCurve(r, a, {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f + sag}, b, thickPx, c, glow);
}

inline void drawEllipseArcSegs(Renderer& r, float cx, float cy, float rx, float ry, float rot,
                               float a0, float a1, int segs, float thickPx, const Color& c, bool glow) {
    if (rx < 1.0f || ry < 1.0f || c.a <= 0.003f) return;
    float cr = std::cos(rot), sr = std::sin(rot);
    auto pointAt = [&](float a) -> Vec2 {
        float lx = std::cos(a) * rx, ly = std::sin(a) * ry;
        return {cx + lx * cr - ly * sr, cy + lx * sr + ly * cr};
    };
    Vec2 prev = pointAt(a0);
    for (int i = 1; i <= segs; ++i) {
        float a = lerpf(a0, a1, static_cast<float>(i) / static_cast<float>(segs));
        Vec2 p = pointAt(a);
        r.drawLine(prev, p, thickPx, c, glow);
        prev = p;
    }
}

inline void drawTiltOrbit(Renderer& r, float cx, float cy, float rx, float ry,
                          float rot, float thickPx, const Color& c, bool glow, int segs = 24) {
    drawEllipseArcSegs(r, cx, cy, rx, ry, rot, 0.0f, kTwoPi, segs, thickPx, c, glow);
}

inline void drawTaperedRibbon(Renderer& r, const Vec2* pts, int count, float maxW,
                              const Color& outerCol, const Color& coreCol, bool drawCore, bool glow) {
    if (!pts || count < 2) return;
    float denom = static_cast<float>(count - 1);
    for (int i = 1; i < count; ++i) {
        float f = static_cast<float>(i) / denom;
        float w = std::max(0.8f, maxW * f);
        r.drawLine(pts[i - 1], pts[i], w, outerCol.withAlpha(outerCol.a * f), glow);
        if (drawCore) {
            r.drawLine(pts[i - 1], pts[i], std::max(0.6f, w * 0.36f), coreCol.withAlpha(coreCol.a * f), glow);
        }
    }
}

} // namespace gd::vfx_shapes
