#pragma once

#include "vfx_shapes.h"

namespace gd::aegis_vfx {

// =========================================================================
// Nine Sols (九日) Taopunk Procedural VFX Shapes
// Shared by world Aegis renderer (hero_vfx_renderer.cpp) and Shrine live
// preview stage (ui_skill_preview.h). Reuses unified gd::vfx_shapes helpers.
// =========================================================================

// Palette tokens matching approved aegis_skill_anim_proto.html V2
inline constexpr Color kInkBlack{0.03f, 0.04f, 0.04f, 1.0f};
inline constexpr Color kObsidianPlate{0.055f, 0.086f, 0.078f, 1.0f};
inline constexpr Color kJadeQi{0.38f, 1.00f, 0.76f, 1.0f};
inline constexpr Color kJadeBright{0.46f, 1.00f, 0.80f, 1.0f};
inline constexpr Color kVermilion{0.96f, 0.22f, 0.18f, 1.0f};
inline constexpr Color kVermilionDeep{0.82f, 0.15f, 0.13f, 1.0f};
inline constexpr Color kGoldTrim{0.98f, 0.86f, 0.38f, 1.0f};
inline constexpr Color kIvoryHot{1.00f, 0.98f, 0.88f, 1.0f};

using vfx_shapes::detRand;
using vfx_shapes::easeOutCubic;
using vfx_shapes::easeOutExpo;
using vfx_shapes::drawRingPx;

inline void drawStar4(Renderer& r, float x, float y, float rad, const Color& c, float rot, bool glow) {
    vfx_shapes::drawStar4(r, x, y, rad, c, rot, glow, 0.24f);
}

inline void drawInkBrushArc(Renderer& r, float cx, float cy, float rad, float a0, float a1,
                            float thickPx, const Color& c, bool glow, int steps = 16) {
    if (rad <= 0.5f || c.a <= 0.003f || thickPx <= 0.05f) return;
    for (int i = 0; i < steps; ++i) {
        float u0 = static_cast<float>(i) / static_cast<float>(steps);
        float u1 = static_cast<float>(i + 1) / static_cast<float>(steps);
        float um = (u0 + u1) * 0.5f;
        float taper = std::sin(um * kPi);
        float w = std::max(0.6f, thickPx * taper);
        float ta = lerpf(a0, a1, u0);
        float tb = lerpf(a0, a1, u1);
        r.drawLine({cx + std::cos(ta) * rad, cy + std::sin(ta) * rad},
                   {cx + std::cos(tb) * rad, cy + std::sin(tb) * rad}, w, c, glow);
    }
}

inline void drawInkSplatter(Renderer& r, float cx, float cy, float baseR, int count,
                            int seedBase, const Color& c, float spreadU, bool glow) {
    if (c.a <= 0.005f || count <= 0) return;
    float eased = easeOutExpo(spreadU);
    float radFade = 1.0f - clampf(spreadU, 0.0f, 1.0f) * 0.65f;
    for (int i = 0; i < count; ++i) {
        float ang = detRand(seedBase + i * 13 + 1) * kTwoPi;
        float dist = baseR * (0.35f + 0.95f * detRand(seedBase + i * 13 + 2)) * eased;
        float rad = (1.6f + 4.4f * detRand(seedBase + i * 13 + 3)) * radFade;
        float sx = cx + std::cos(ang) * dist;
        float sy = cy + std::sin(ang) * dist;
        r.drawRotatedRect(sx, sy, rad * 3.4f, std::max(1.0f, rad * 1.25f), ang, c, glow);
    }
}

inline void drawBaguaTicks(Renderer& r, float cx, float cy, float rIn, float rOut,
                           float rot, const Color& c, float lw, bool glow) {
    if (c.a <= 0.004f || rOut <= rIn) return;
    static constexpr int kPatterns[8][3] = {
        {1,1,1}, {0,1,1}, {1,0,1}, {0,0,1},
        {1,1,0}, {0,1,0}, {1,0,0}, {0,0,0}
    };
    const float halfW = rOut * 0.12f;
    for (int i = 0; i < 8; ++i) {
        float ang = rot + static_cast<float>(i) * (kTwoPi / 8.0f);
        float ca = std::cos(ang), sa = std::sin(ang);
        // Tangent vector matching canvas rotate(ang) + horizontal bars at -y
        Vec2 up{-sa, ca};
        Vec2 right{ca, sa};
        for (int j = 0; j < 3; ++j) {
            float rr = lerpf(rIn, rOut, static_cast<float>(j) * 0.5f);
            Vec2 mid{cx - up.x * rr, cy - up.y * rr};
            if (kPatterns[i][j]) {
                r.drawLine(mid - right * halfW, mid + right * halfW, lw, c, glow);
            } else {
                r.drawLine(mid - right * halfW, mid - right * (halfW * 0.25f), lw, c, glow);
                r.drawLine(mid + right * (halfW * 0.25f), mid + right * halfW, lw, c, glow);
            }
        }
    }
}

inline void drawTaiChiSeal(Renderer& r, float cx, float cy, float rad, float rot,
                           float alpha, float flashWhite, bool glow) {
    if (rad <= 1.0f || alpha <= 0.01f) return;
    Color gold = lerpColor(kGoldTrim, kIvoryHot, clampf(flashWhite, 0.0f, 1.0f)).withAlpha(alpha * 0.95f);
    Color jade = lerpColor(kJadeQi, kIvoryHot, clampf(flashWhite, 0.0f, 1.0f)).withAlpha(alpha * 0.92f);
    Color cinn = kVermilion.withAlpha(alpha * 0.88f);

    float outerW = std::max(1.5f, rad * 0.095f);
    r.drawArcLine({cx, cy}, rad, rot - kPi * 0.45f, rot + kPi * 0.45f, 18, outerW, gold, glow);
    r.drawArcLine({cx, cy}, rad, rot + kPi * 0.55f, rot + kPi * 1.45f, 18, outerW, jade, glow);

    float sr = rad * 0.47f;
    float ca = std::cos(rot), sa = std::sin(rot);
    Vec2 topC{cx + sa * sr, cy - ca * sr};
    Vec2 botC{cx - sa * sr, cy + ca * sr};
    float innerW = std::max(1.2f, rad * 0.065f);
    r.drawArcLine(topC, sr, rot - kPi * 0.5f, rot + kPi * 0.5f, 12, innerW, gold.withAlpha(alpha * 0.82f), glow);
    r.drawArcLine(botC, sr, rot + kPi * 0.5f, rot + kPi * 1.5f, 12, innerW, gold.withAlpha(alpha * 0.82f), glow);

    r.drawCircle(topC.x, topC.y, rad * 0.13f, jade, glow);
    r.drawCircle(botC.x, botC.y, rad * 0.13f, cinn, glow);
    drawRingPx(r, cx, cy, rad * 1.12f, std::max(0.9f, rad * 0.025f), kIvoryHot.withAlpha(alpha * 0.55f), glow);
}

inline void drawTalismanPaper(Renderer& r, float cx, float cy, float w, float h,
                              float rot, float alpha, float chargeU, bool useGlow) {
    if (alpha <= 0.01f) return;
    float ca = std::cos(rot), sa = std::sin(rot);
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };

    // 1. Crisp obsidian ink drop shadow (always non-glow)
    r.drawRotatedRect(cx + 2.2f, cy + 2.6f, w, h, rot, Color{0.0f, 0.0f, 0.0f, 0.72f * alpha}, false);

    // 2. Antique yellow -> incandescent vermilion-white gradient Fu body
    Color topC{lerpf(0.98f, 1.00f, chargeU * 0.4f), lerpf(0.90f, 0.98f, chargeU * 0.6f), lerpf(0.42f, 0.85f, chargeU * 0.7f), 0.99f * alpha};
    Color botC{lerpf(0.94f, 1.00f, chargeU * 0.3f), lerpf(0.72f, 0.32f, chargeU * 0.8f), lerpf(0.20f, 0.20f, chargeU * 0.5f), 0.99f * alpha};
    r.drawQuadGradV(xf(-w * 0.5f, -h * 0.5f), xf(w * 0.5f, -h * 0.5f),
                    xf(w * 0.5f, h * 0.5f), xf(-w * 0.5f, h * 0.5f), topC, botC, false);

    // 3. Outer obsidian ink border + inner vermilion stamp frame
    auto drawBox = [&](float bw, float bh, float lw, const Color& col, bool g) {
        Vec2 p0 = xf(-bw, -bh), p1 = xf(bw, -bh), p2 = xf(bw, bh), p3 = xf(-bw, bh);
        r.drawLine(p0, p1, lw, col, g); r.drawLine(p1, p2, lw, col, g);
        r.drawLine(p2, p3, lw, col, g); r.drawLine(p3, p0, lw, col, g);
    };
    drawBox(w * 0.5f, h * 0.5f, 1.4f, kInkBlack.withAlpha(0.96f * alpha), false);
    drawBox(w * 0.5f - 2.0f, h * 0.5f - 2.0f, 1.15f, kVermilionDeep.withAlpha(0.96f * alpha), useGlow && chargeU > 0.55f);

    // 4. Stylized cinnabar Fu thunder-script strokes
    Color scriptC{lerpf(0.92f, 1.00f, chargeU * 0.5f), lerpf(0.14f, 0.96f, chargeU * 0.8f), lerpf(0.12f, 0.86f, chargeU * 0.8f), 0.98f * alpha};
    bool sg = useGlow && chargeU > 0.45f;
    r.drawLine(xf(-w * 0.26f, -h * 0.35f), xf(w * 0.26f, -h * 0.35f), 1.7f, scriptC, sg);
    r.drawLine(xf(0.0f, -h * 0.42f), xf(0.0f, h * 0.30f), 1.7f, scriptC, sg);
    r.drawLine(xf(-w * 0.30f, -h * 0.16f), xf(w * 0.30f, -h * 0.16f), 1.7f, scriptC, sg);
    r.drawLine(xf(-w * 0.22f, -h * 0.02f), xf(w * 0.22f, -h * 0.02f), 1.7f, scriptC, sg);
    r.drawLine(xf(-w * 0.26f, h * 0.12f), xf(w * 0.24f, h * 0.14f), 1.65f, scriptC, sg);
    r.drawLine(xf(w * 0.24f, h * 0.14f), xf(-w * 0.22f, h * 0.25f), 1.65f, scriptC, sg);
    r.drawLine(xf(-w * 0.22f, h * 0.25f), xf(w * 0.26f, h * 0.35f), 1.65f, scriptC, sg);

    // 5. Cyber-jade Qi sensor eye dot
    Vec2 eye = xf(0.0f, -h * 0.46f);
    r.drawCircle(eye.x, eye.y, 2.5f, kJadeQi.withAlpha(0.98f * alpha), useGlow);
}

// Vector carved seal-script glyph "破" (zero font-atlas flush, sharp at any scale!)
inline void drawPoSealStamp(Renderer& r, float cx, float cy, float sz, float alpha, float rot, bool useGlow) {
    if (alpha <= 0.01f || sz <= 2.0f) return;
    float ca = std::cos(rot), sa = std::sin(rot);
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };
    float h = sz * 0.56f;
    float s = sz * 0.78f;
    float lw = std::max(1.8f, sz * 0.068f);

    r.drawRotatedRect(cx, cy, h * 2.0f, h * 2.0f, rot, kVermilionDeep.withAlpha(0.86f * alpha), false);
    Color fg = kIvoryHot.withAlpha(0.98f * alpha);
    r.drawLine(xf(-h, -h), xf(h, -h), lw * 0.85f, fg, useGlow);
    r.drawLine(xf(h, -h), xf(h, h), lw * 0.85f, fg, useGlow);
    r.drawLine(xf(h, h), xf(-h, h), lw * 0.85f, fg, useGlow);
    r.drawLine(xf(-h, h), xf(-h, -h), lw * 0.85f, fg, useGlow);

    auto st = [&](float x0, float y0, float x1, float y1) {
        r.drawLine(xf(x0 * s, y0 * s), xf(x1 * s, y1 * s), lw, fg, useGlow);
    };
    // Left radical: 石
    st(-0.44f, -0.32f, -0.06f, -0.32f);
    st(-0.24f, -0.32f, -0.42f, 0.08f);
    st(-0.34f, -0.02f, -0.09f, -0.02f);
    st(-0.34f, -0.02f, -0.34f, 0.34f);
    st(-0.09f, -0.02f, -0.09f, 0.34f);
    st(-0.34f,  0.34f, -0.09f, 0.34f);
    // Right radical: 皮
    st(0.06f, -0.28f, 0.42f, -0.28f);
    st(0.42f, -0.28f, 0.36f, -0.14f);
    st(0.06f, -0.28f, 0.02f,  0.38f);
    st(0.23f, -0.44f, 0.23f, -0.04f);
    st(0.09f, -0.04f, 0.39f, -0.04f);
    st(0.11f, -0.02f, 0.43f,  0.38f);
    st(0.37f, -0.04f, 0.09f,  0.38f);
}

// Lacquered obsidian-jade imperial seal + gold bevel + vermilion box + vector carved "镇"
inline void drawMountainSealStamp(Renderer& r, float cx, float cy, float sz, float alpha, float rot, bool useGlow) {
    if (alpha <= 0.01f || sz <= 3.0f) return;
    float ca = std::cos(rot), sa = std::sin(rot);
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };

    // Heavy black ink outer aura shadow
    r.drawPoly(cx + 2.0f, cy + 2.0f, sz * 1.08f, sz * 1.08f, 8, rot + kPi / 8.0f, Color{0.02f, 0.03f, 0.03f, 0.80f * alpha}, false);
    // Obsidian-jade slab + precision gold bevel
    r.drawPoly(cx, cy, sz, sz, 8, rot + kPi / 8.0f, kObsidianPlate.withAlpha(0.96f * alpha), false);
    r.drawPolyOutline(cx, cy, sz, sz, 8, rot + kPi / 8.0f, 3.4f, kGoldTrim.withAlpha(0.98f * alpha), useGlow);
    // Inner emerald-jade cyber circuit rim
    r.drawPolyOutline(cx, cy, sz * 0.86f, sz * 0.86f, 8, rot + kPi / 8.0f, 1.6f, kJadeQi.withAlpha(0.86f * alpha), useGlow);

    // Bold vermilion stamp square
    float sq = sz * 0.57f;
    r.drawRotatedRect(cx, cy, sq * 2.0f, sq * 2.0f, rot, kVermilionDeep.withAlpha(0.86f * alpha), false);
    Color rim = kGoldTrim.withAlpha(0.96f * alpha);
    r.drawLine(xf(-sq, -sq), xf(sq, -sq), 2.0f, rim, useGlow);
    r.drawLine(xf(sq, -sq), xf(sq, sq), 2.0f, rim, useGlow);
    r.drawLine(xf(sq, sq), xf(-sq, sq), 2.0f, rim, useGlow);
    r.drawLine(xf(-sq, sq), xf(-sq, -sq), 2.0f, rim, useGlow);

    // Crisp ivory-gold carved "镇" seal-script strokes (钅 + 真)
    float s = sq * 1.62f;
    float lw = std::max(1.5f, sz * 0.062f);
    Color fg = kIvoryHot.withAlpha(0.98f * alpha);
    auto st = [&](float x0, float y0, float x1, float y1) {
        r.drawLine(xf(x0 * s, y0 * s), xf(x1 * s, y1 * s), lw, fg, useGlow);
    };
    // 钅
    st(-0.26f, -0.40f, -0.42f, -0.14f);
    st(-0.34f, -0.26f, -0.12f, -0.26f);
    st(-0.40f, -0.06f, -0.13f, -0.06f);
    st(-0.42f,  0.14f, -0.12f,  0.14f);
    st(-0.26f, -0.26f, -0.26f,  0.36f);
    st(-0.26f,  0.36f, -0.12f,  0.24f);
    // 真
    st(-0.02f, -0.30f, 0.40f, -0.30f);
    st( 0.19f, -0.43f, 0.19f, -0.17f);
    st( 0.03f, -0.17f, 0.36f, -0.17f);
    st( 0.03f,  0.18f, 0.36f,  0.18f);
    st( 0.03f, -0.17f, 0.03f,  0.18f);
    st( 0.36f, -0.17f, 0.36f,  0.18f);
    st( 0.03f, -0.05f, 0.36f, -0.05f);
    st( 0.03f,  0.06f, 0.36f,  0.06f);
    st(-0.05f,  0.22f, 0.43f,  0.22f);
    st( 0.09f,  0.28f, -0.02f, 0.42f);
    st( 0.29f,  0.28f,  0.40f, 0.42f);

    // Four corner diamond rivets (jade vertical, gold horizontal)
    float rv = sz * 0.74f;
    drawStar4(r, xf(0.0f, -rv).x, xf(0.0f, -rv).y, sz * 0.12f, kJadeQi.withAlpha(alpha), rot + kPi * 0.25f, useGlow);
    drawStar4(r, xf(0.0f,  rv).x, xf(0.0f,  rv).y, sz * 0.12f, kJadeQi.withAlpha(alpha), rot + kPi * 0.25f, useGlow);
    drawStar4(r, xf(-rv, 0.0f).x, xf(-rv, 0.0f).y, sz * 0.12f, kGoldTrim.withAlpha(alpha), rot + kPi * 0.25f, useGlow);
    drawStar4(r, xf( rv, 0.0f).x, xf( rv, 0.0f).y, sz * 0.12f, kGoldTrim.withAlpha(alpha), rot + kPi * 0.25f, useGlow);
}

inline void drawVajraArmorPlate(Renderer& r, float cx, float cy, float pw, float ph,
                                int plateIndex, float alpha, bool drawBackSlab, bool useGlow) {
    if (alpha <= 0.01f) return;
    Vec2 v[6] = {
        {cx, cy - ph * 0.55f}, {cx + pw * 0.55f, cy - ph * 0.20f}, {cx + pw * 0.48f, cy + ph * 0.30f},
        {cx, cy + ph * 0.55f}, {cx - pw * 0.48f, cy + ph * 0.30f}, {cx - pw * 0.55f, cy - ph * 0.20f}
    };
    if (drawBackSlab) {
        Vec2 center{cx, cy};
        Color fill = kObsidianPlate.withAlpha(0.92f * alpha);
        for (int i = 0; i < 6; ++i) r.drawTriangle(center, v[i], v[(i + 1) % 6], fill, false);
    }
    Color rim = kGoldTrim.withAlpha(0.96f * alpha);
    for (int i = 0; i < 6; ++i) r.drawLine(v[i], v[(i + 1) % 6], 1.5f, rim, useGlow);
    Color lockCol = ((plateIndex % 2 == 0) ? kJadeQi : kVermilion).withAlpha(0.94f * alpha);
    r.drawRect(cx - pw * 0.16f, cy - ph * 0.28f, pw * 0.32f, ph * 0.56f, lockCol, useGlow);
}

inline void drawInternalCracks(Renderer& r, float cx, float cy, float intensity, bool glow) {
    if (intensity <= 0.05f) return;
    Color col = kVermilion.withAlpha(clampf(intensity, 0.0f, 1.0f) * 0.92f);
    r.drawLine({cx - 7.0f, cy - 16.0f}, {cx + 4.0f, cy - 4.0f}, 1.7f, col, glow);
    r.drawLine({cx + 4.0f, cy - 4.0f}, {cx - 5.0f, cy + 12.0f}, 1.7f, col, glow);
    r.drawLine({cx + 4.0f, cy - 4.0f}, {cx + 10.0f, cy + 5.0f}, 1.3f, kGoldTrim.withAlpha(intensity * 0.72f), glow);
}

} // namespace gd::aegis_vfx
