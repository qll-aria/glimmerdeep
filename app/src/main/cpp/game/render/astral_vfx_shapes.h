#pragma once

#include "vfx_shapes.h"

namespace gd::astral_vfx {

// =========================================================================
// Ori 2 (BV1iHHL6fEGx & BV1eM4y1t77V) x Hollow Knight Spellcraft Shapes
// Shared by astral_vfx_renderer.cpp, world_renderer.cpp & ui_skill_preview.h.
// Core rule: high-luminance PURE WHITE CORE + clean soft colored halo.
// =========================================================================

inline constexpr Color kVoidIndigo{0.05f, 0.05f, 0.17f, 1.0f};
inline constexpr Color kVoidViolet{0.42f, 0.28f, 0.88f, 1.0f};
inline constexpr Color kSpiritCyan{0.34f, 0.90f, 1.00f, 1.0f};
inline constexpr Color kIceWhite{0.96f, 0.99f, 1.00f, 1.0f};
inline constexpr Color kAmberGold{1.00f, 0.82f, 0.36f, 1.0f};
inline constexpr Color kFireOrange{1.00f, 0.54f, 0.16f, 1.0f};
inline constexpr Color kPeachRose{1.00f, 0.58f, 0.68f, 1.0f};
inline constexpr Color kBashMagenta{0.98f, 0.34f, 0.72f, 1.0f};

using vfx_shapes::detRand;
using vfx_shapes::easeOutCubic;
using vfx_shapes::easeOutExpo;
using vfx_shapes::drawRingPx;
using vfx_shapes::drawTiltOrbit;
using vfx_shapes::drawTaperedRibbon;

inline void drawStar4(Renderer& r, float x, float y, float rad, const Color& c, float rot, bool glow) {
    vfx_shapes::drawStar4(r, x, y, rad, c, rot, glow, 0.24f);
}

// Exact Ori 2 Bash reticle (BV1iHHL6fEGx 04:07-04:19):
// tapered spear -> swept-back barbed chevron w/ V-notch -> pure-white core
// + slender opposite linear recoil streak (NO second arrowhead!).
inline void drawOriBashArrow(Renderer& r, float ax, float ay, float angle, float lenScale, float alpha, float pulse, bool glow) {
    if (alpha <= 0.01f) return;
    float s = lenScale * (0.97f + 0.03f * pulse);
    float L = 114.0f * s;
    float tailL = 96.0f * s;
    float ca = std::cos(angle), sa = std::sin(angle);
    auto xf = [&](float lx, float ly) -> Vec2 { return {ax + lx * ca - ly * sa, ay + lx * sa + ly * ca}; };

    // 1. Opposite needle-sharp linear recoil streak
    r.drawTriangle(xf(-4.0f * s, -2.6f * s), xf(-tailL, 0.0f), xf(-4.0f * s, 2.6f * s),
                   Color{0.62f, 0.94f, 1.00f, 0.62f * alpha}, glow);
    r.drawLine(xf(-4.0f * s, 0.0f), xf(-tailL * 0.78f, 0.0f), 1.6f * s, kIceWhite.withAlpha(0.84f * alpha), glow);

    // 2. Outer ice-cyan tapered shaft + swept-back barbed chevron head
    Color outerC = kSpiritCyan.withAlpha(0.76f * alpha);
    r.drawTriangle(xf(0.0f, -1.6f * s), xf(L - 30.0f * s, -5.8f * s), xf(L - 30.0f * s, 5.8f * s), outerC, glow);
    r.drawTriangle(xf(0.0f, -1.6f * s), xf(L - 30.0f * s, 5.8f * s), xf(0.0f, 1.6f * s), outerC, glow);
    r.drawTriangle(xf(L - 30.0f * s, -5.8f * s), xf(L - 40.0f * s, -17.5f * s), xf(L + 4.0f * s, 0.0f), outerC, glow);
    r.drawTriangle(xf(L - 30.0f * s, 5.8f * s), xf(L + 4.0f * s, 0.0f), xf(L - 40.0f * s, 17.5f * s), outerC, glow);
    r.drawTriangle(xf(L - 30.0f * s, -5.8f * s), xf(L + 4.0f * s, 0.0f), xf(L - 30.0f * s, 5.8f * s), outerC, glow);

    // 3. Solid pure-white core spear (crisp V-notch behind barbs!)
    Color coreC = kIceWhite.withAlpha(0.98f * alpha);
    r.drawTriangle(xf(6.0f * s, -0.7f * s), xf(L - 27.0f * s, -3.0f * s), xf(L - 27.0f * s, 3.0f * s), coreC, glow);
    r.drawTriangle(xf(6.0f * s, -0.7f * s), xf(L - 27.0f * s, 3.0f * s), xf(6.0f * s, 0.7f * s), coreC, glow);
    r.drawTriangle(xf(L - 27.0f * s, -3.0f * s), xf(L - 33.0f * s, -11.5f * s), xf(L - 2.0f * s, 0.0f), coreC, glow);
    r.drawTriangle(xf(L - 27.0f * s, 3.0f * s), xf(L - 2.0f * s, 0.0f), xf(L - 33.0f * s, 11.5f * s), coreC, glow);
    r.drawTriangle(xf(L - 27.0f * s, -3.0f * s), xf(L - 2.0f * s, 0.0f), xf(L - 27.0f * s, 3.0f * s), coreC, glow);

    Vec2 tip = xf(L - 6.0f * s, 0.0f);
    drawStar4(r, tip.x, tip.y, 10.5f * s * pulse, kIceWhite.withAlpha(0.90f * alpha), angle, glow);
}

// Ori 2 Spirit Arc needle-sharp white-core cyan-bloom arrow streak (BV1eM4y1t77V 00:50-01:26)
inline void drawNeedleArrowStreak(Renderer& r, float cx, float cy, float len, float ang, float alpha, bool glow) {
    if (alpha <= 0.01f) return;
    float ca = std::cos(ang), sa = std::sin(ang);
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };
    Color outer = kSpiritCyan.withAlpha(0.68f * alpha);
    r.drawTriangle(xf(len * 0.65f, 0.0f), xf(-len * 0.15f, -7.5f), xf(-len * 0.55f, 0.0f), outer, glow);
    r.drawTriangle(xf(len * 0.65f, 0.0f), xf(-len * 0.55f, 0.0f), xf(-len * 0.15f, 7.5f), outer, glow);
    Color core = kIceWhite.withAlpha(0.98f * alpha);
    r.drawTriangle(xf(len * 0.62f, 0.0f), xf(-len * 0.12f, -2.8f), xf(-len * 0.45f, 0.0f), core, glow);
    r.drawTriangle(xf(len * 0.62f, 0.0f), xf(-len * 0.45f, 0.0f), xf(-len * 0.12f, 2.8f), core, glow);
}

// Ori 2 Sentry warm golden-amber orb (BV1eM4y1t77V 02:21-02:41)
inline void drawGoldenSentryOrb(Renderer& r, float cx, float cy, float rad, float t, float alpha, bool glow) {
    if (alpha <= 0.01f) return;
    r.drawSoftGlow(cx, cy, rad * 3.4f, kFireOrange.withAlpha(0.48f * alpha));
    r.drawSoftGlow(cx, cy, rad * 1.9f, kAmberGold.withAlpha(0.65f * alpha));
    for (int i = 0; i < 3; ++i) {
        float a = t * 5.5f + static_cast<float>(i) * (kTwoPi / 3.0f);
        float ox = cx + std::cos(a) * rad * 0.78f;
        float oy = cy + std::sin(a) * rad * 0.55f - 2.0f;
        r.drawCircle(ox, oy, rad * 0.32f, Color{1.0f, 0.78f, 0.26f, 0.62f * alpha}, glow);
    }
    drawRingPx(r, cx, cy, rad * 1.38f, 1.0f, Color{1.0f, 0.88f, 0.48f, 0.40f * alpha}, glow);
    r.drawCircle(cx, cy, rad * 0.56f, Color{1.0f, 0.99f, 0.90f, 0.98f * alpha}, glow);
    drawStar4(r, cx, cy, rad * 1.05f, Color{1.0f, 0.95f, 0.74f, 0.85f * alpha}, t * 1.8f, glow);
}

// Serrated / jagged electric cyan-white bolt shot by Ori 2 Sentry
inline void drawJaggedBolt(Renderer& r, Vec2 a, Vec2 b, int segs, int seed, float amp,
                           const Color& outerCol, float coreW, bool glow) {
    Vec2 diff = b - a;
    float len = diff.len();
    if (len < 1.0f || segs < 2) return;
    Vec2 n{-diff.y / len, diff.x / len};
    Vec2 prev = a;
    for (int i = 1; i <= segs; ++i) {
        float f = static_cast<float>(i) / static_cast<float>(segs);
        float off = (i == segs) ? 0.0f : (detRand(seed * 17 + i * 31) - 0.5f) * 2.0f * amp;
        Vec2 p{lerpf(a.x, b.x, f) + n.x * off, lerpf(a.y, b.y, f) + n.y * off};
        r.drawLine(prev, p, coreW * 3.0f, outerCol, glow);
        r.drawLine(prev, p, coreW, kIceWhite.withAlpha(0.98f), glow);
        prev = p;
    }
}

// Hollow Knight Shade Soul x Ori Spirit projectile body
inline void drawVoidWispBody(Renderer& r, float cx, float cy, float dir, float rad, float t,
                             float alpha, bool shaman, bool glow) {
    if (alpha <= 0.01f) return;
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * dir, cy + ly}; };

    // 1. Trailing undulating Void-indigo + cyan/gold tendrils
    for (int k = -1; k <= 1; ++k) {
        float fk = static_cast<float>(k);
        float ph = t * 18.0f + fk * 1.9f;
        float len = rad * (k == 0 ? 3.5f : 2.7f);
        float y0 = fk * rad * 0.48f;
        float y1 = y0 + std::sin(ph) * rad * 0.32f;
        float y2 = y0 * 0.65f + std::cos(ph * 0.8f) * rad * 0.42f;
        Color bodyC = (k == 0) ? Color{0.10f, 0.08f, 0.28f, 0.82f * alpha} : Color{0.36f, 0.24f, 0.72f, 0.68f * alpha};
        Color edgeC = (shaman ? kAmberGold : kSpiritCyan).withAlpha(0.84f * alpha);
        vfx_shapes::drawQuadCurve(r, xf(-rad * 0.15f, y0), xf(-len * 0.52f, y1), xf(-len, y2), rad * (k == 0 ? 0.60f : 0.36f), bodyC, false, 6);
        vfx_shapes::drawQuadCurve(r, xf(-rad * 0.10f, y0), xf(-len * 0.48f, y1), xf(-len * 0.92f, y2), rad * (k == 0 ? 0.22f : 0.14f), edgeC, glow, 6);
    }

    // 2. Dark Void-indigo visage silhouette + crisp white rim
    Vec2 nose = xf(rad * 1.15f, 0.0f);
    Vec2 topF = xf(rad * 0.35f, -rad * 0.82f), topB = xf(-rad * 0.62f, -rad * 0.72f);
    Vec2 botF = xf(rad * 0.35f, rad * 0.82f),  botB = xf(-rad * 0.62f, rad * 0.72f);
    Vec2 notch = xf(-rad * 0.38f, 0.0f);
    Color body = kVoidIndigo.withAlpha(0.94f * alpha);
    r.drawTriangle(nose, topF, notch, body, false);
    r.drawTriangle(topF, topB, notch, body, false);
    r.drawTriangle(nose, notch, botF, body, false);
    r.drawTriangle(botF, notch, botB, body, false);

    Color rim = (shaman ? Color{1.0f, 0.95f, 0.74f, alpha} : kIceWhite.withAlpha(alpha));
    float rw = shaman ? 3.0f : 2.4f;
    r.drawLine(nose, topF, rw, rim, glow); r.drawLine(topF, topB, rw, rim, glow);
    r.drawLine(topB, notch, rw, rim, glow); r.drawLine(notch, botB, rw, rim, glow);
    r.drawLine(botB, botF, rw, rim, glow); r.drawLine(botF, nose, rw, rim, glow);

    // 3. Incandescent spirit eyes + tip flare
    Vec2 e1 = xf(rad * 0.22f, -rad * 0.24f), e2 = xf(rad * 0.22f, rad * 0.24f);
    r.drawCircle(e1.x, e1.y, rad * 0.18f, kIceWhite.withAlpha(0.96f * alpha), glow);
    r.drawCircle(e2.x, e2.y, rad * 0.18f, kIceWhite.withAlpha(0.96f * alpha), glow);
    r.drawSoftGlow(cx + dir * rad * 0.15f, cy, rad * 2.1f, (shaman ? kAmberGold : kSpiritCyan).withAlpha(0.60f * alpha));
    drawStar4(r, cx + dir * rad * 0.62f, cy, rad * 0.76f, kIceWhite.withAlpha(0.92f * alpha), 0.0f, glow);
}

// Rotating degree-tick astrolabe ring (used cleanly for Starfall warning & Shaman halo)
inline void drawAstrolabeRing(Renderer& r, float cx, float cy, float rad, float rot,
                              const Color& c, float lw, int ticks, bool glow) {
    if (rad <= 1.0f || c.a <= 0.005f || ticks <= 0) return;
    drawRingPx(r, cx, cy, rad, lw, c, glow);
    int cardStep = std::max(1, ticks / 4);
    for (int i = 0; i < ticks; ++i) {
        float a = rot + (static_cast<float>(i) / static_cast<float>(ticks)) * kTwoPi;
        bool cardinal = (i % cardStep == 0);
        float d = cardinal ? 5.2f : 2.6f;
        Vec2 n{std::cos(a), std::sin(a)};
        r.drawLine({cx + n.x * (rad - d), cy + n.y * (rad - d)},
                   {cx + n.x * (rad + d), cy + n.y * (rad + d)}, std::max(0.8f, lw * 0.7f), c, glow);
        if (cardinal) drawStar4(r, cx + n.x * rad, cy + n.y * rad, 3.6f, c, a, glow);
    }
}

inline void drawFieryHitSplash(Renderer& r, float cx, float cy, float age, bool glow) {
    if (age < 0.0f || age >= 0.28f) return;
    float u = age / 0.28f, a = 1.0f - u;
    r.drawSoftGlow(cx, cy, 28.0f * (0.6f + 0.6f * u), kFireOrange.withAlpha(0.72f * a));
    drawStar4(r, cx, cy, 18.0f * a + 3.0f, Color{1.0f, 0.90f, 0.50f, a}, age * 6.0f, glow);
}

inline void drawDashedLink(Renderer& r, Vec2 a, Vec2 b, const Color& c, float lw, bool glow, int dashes = 8) {
    if (c.a <= 0.005f || dashes <= 0) return;
    for (int i = 0; i < dashes; ++i) {
        float u0 = static_cast<float>(i) / static_cast<float>(dashes);
        float u1 = u0 + 0.55f / static_cast<float>(dashes);
        r.drawLine({lerpf(a.x, b.x, u0), lerpf(a.y, b.y, u0)},
                   {lerpf(a.x, b.x, std::min(1.0f, u1)), lerpf(a.y, b.y, std::min(1.0f, u1))}, lw, c, glow);
    }
}

} // namespace gd::astral_vfx
