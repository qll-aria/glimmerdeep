#pragma once

#include "renderer.h"
#include <algorithm>
#include <string>

namespace gd::ui {

// Refined Silksong x Ori x Nine-Sols color tokens (calm obsidian, warm ivory, antique champagne gold)
inline constexpr Color kIvory      = {0.95f, 0.94f, 0.89f, 1.0f};
inline constexpr Color kIvoryDim   = {0.72f, 0.75f, 0.78f, 1.0f};
inline constexpr Color kGold       = {0.94f, 0.84f, 0.52f, 1.0f};
inline constexpr Color kGoldDim    = {0.64f, 0.56f, 0.36f, 1.0f};
inline constexpr Color kObsidian   = {0.018f, 0.030f, 0.058f, 1.0f};

// Deep atmospheric obsidian veil with soft radial spotlight & top/bottom velvet vignette
inline void drawAtmosphericBackdrop(Renderer& r, float alpha, float dimStrength = 0.84f,
                                    const Color& ambientGlow = {0.16f, 0.30f, 0.46f, 0.16f}) {
    r.drawRectGradV(0.f, 0.f, kVirtualW, kVirtualH,
                    {0.010f, 0.016f, 0.034f, dimStrength * alpha},
                    {0.022f, 0.034f, 0.062f, dimStrength * alpha}, false);
    // Subtle central spotlight glow so menus breathe instead of feeling flat
    r.drawSoftGlow(kVirtualW * 0.5f, kVirtualH * 0.44f, 410.0f, ambientGlow.withAlpha(ambientGlow.a * alpha));
    // Soft top & bottom velvet cinema vignette bars
    r.drawRectGradV(0.f, 0.f, kVirtualW, 56.f,
                    {0.004f, 0.008f, 0.018f, 0.55f * alpha}, {0.004f, 0.008f, 0.018f, 0.0f}, false);
    r.drawRectGradV(0.f, kVirtualH - 60.f, kVirtualW, 60.f,
                    {0.004f, 0.008f, 0.018f, 0.0f}, {0.004f, 0.008f, 0.018f, 0.62f * alpha}, false);
}

// Hand-crafted 9-slice obsidian & antique-gold carved panel (zero stretched corners!)
// Note: when foreground=false, the panel batches into uiChromeBgVerts_ (before uiVerts_), so the
// caller should flush any fullscreen backdrop first, and drop shadow is only drawn in foreground mode.
inline void drawOrnatePanel(Renderer& r, float x, float y, float w, float h, float alpha,
                            float borderPx = 26.0f, const Color& tint = {1.f, 1.f, 1.f, 1.f},
                            bool foreground = false) {
    if (r.hasUiChrome()) {
        if (foreground) {
            r.drawRect(x + 4.f, y + 6.f, w, h, {0.0f, 0.0f, 0.01f, 0.36f * alpha}, false);
        }
        r.drawUi9Slice(UiChromeId::PanelFrame9Slice, x, y, w, h, borderPx,
                       tint.withAlpha(tint.a * alpha), foreground);
    } else {
        r.drawRect(x, y, w, h, {0.032f, 0.056f, 0.098f, 0.94f * alpha}, false);
        r.drawRect(x, y, w, 1.8f, kGold.withAlpha(0.75f * alpha), false);
    }
}

// Authentic Silksong-style carved ivory botanical filigree ornaments in all 4 corners
inline void drawCornerFiligrees(Renderer& r, float x, float y, float w, float h,
                                float size, float alpha, const Color& tint = {1.f, 1.f, 1.f, 0.92f}) {
    if (!r.hasUiChrome()) return;
    Color c = tint.withAlpha(tint.a * alpha);
    float hs = size * 0.5f;
    r.drawUiChrome(UiChromeId::CornerFiligree, x + hs,     y + hs,     size, size, c, true, false, false);
    r.drawUiChrome(UiChromeId::CornerFiligree, x + w - hs, y + hs,     size, size, c, true, true,  false);
    r.drawUiChrome(UiChromeId::CornerFiligree, x + hs,     y + h - hs, size, size, c, true, false, true);
    r.drawUiChrome(UiChromeId::CornerFiligree, x + w - hs, y + h - hs, size, size, c, true, true,  true);
}

// Authentic Silksong symmetrical filigree title flourish divider
inline void drawTitleDivider(Renderer& r, float cx, float cy, float width, float alpha,
                             const Color& tint = {1.f, 1.f, 1.f, 0.92f}) {
    if (r.hasUiChrome()) {
        float h = width / getUiChromeRect(UiChromeId::HeaderDivider).aspect;
        r.drawUiChrome(UiChromeId::HeaderDivider, cx, cy, width, h, tint.withAlpha(tint.a * alpha), true);
    } else {
        float hw = width * 0.5f;
        r.drawRectGradH(cx - hw, cy, hw, 1.4f, kGold.withAlpha(0.0f), kGold.withAlpha(0.7f * alpha), false);
        r.drawRectGradH(cx, cy, hw, 1.4f, kGold.withAlpha(0.7f * alpha), kGold.withAlpha(0.0f), false);
    }
}

// Symmetrical feathered horizontal rule (fades out cleanly at both endpoints)
inline void drawHorizontalRule(Renderer& r, float x, float y, float w, float thickness,
                               const Color& col, float edgeRatio = 0.22f) {
    float hw = w * 0.5f;
    Color edge = col.withAlpha(col.a * edgeRatio);
    r.drawRectGradH(x,      y, hw, thickness, edge, col, false);
    r.drawRectGradH(x + hw, y, hw, thickness, col, edge, false);
}

// Silksong-style feathered luminous selection ribbon (fades cleanly at both edges — ZERO boxy neon blocks!)
inline void drawFeatheredFocusBar(Renderer& r, float x, float y, float w, float h,
                                  const Color& coreCol, const Color& edgeGlow, float alpha,
                                  bool leftDiamond = true, bool rightDiamond = false) {
    float hw = w * 0.5f;
    Color midFill = coreCol.withAlpha(coreCol.a * alpha);
    Color endFill = coreCol.withAlpha(0.0f);
    r.drawRectGradH(x,      y, hw, h, endFill, midFill, false);
    r.drawRectGradH(x + hw, y, hw, h, midFill, endFill, false);

    // Delicate feathered luminous hairlines along top & bottom of selection ribbon
    Color midRim = edgeGlow.withAlpha(edgeGlow.a * alpha);
    Color endRim = edgeGlow.withAlpha(0.0f);
    r.drawRectGradH(x,      y,            hw, 1.3f, endRim, midRim, false);
    r.drawRectGradH(x + hw, y,            hw, 1.3f, midRim, endRim, false);
    r.drawRectGradH(x,      y + h - 1.3f, hw, 1.3f, endRim, midRim.withAlpha(midRim.a * 0.72f), false);
    r.drawRectGradH(x + hw, y + h - 1.3f, hw, 1.3f, midRim.withAlpha(midRim.a * 0.72f), endRim, false);

    float cy = y + h * 0.5f;
    if (leftDiamond) {
        r.drawRotatedRect(x + 12.f, cy, 5.5f, 5.5f, kPi * 0.25f, kGold.withAlpha(0.95f * alpha), false);
    }
    if (rightDiamond) {
        r.drawRotatedRect(x + w - 12.f, cy, 5.5f, 5.5f, kPi * 0.25f, kGold.withAlpha(0.95f * alpha), false);
    }
}

// Reusable carved obsidian & antique-gold bezel pill (shared by HUD, key prompts, toggle pills & action buttons)
inline void drawBezelPill(Renderer& r, float x, float y, float w, float h,
                          const Color& topFill, const Color& botFill,
                          const Color& rim, float alpha = 1.0f) {
    r.drawRectGradV(x, y, w, h, topFill.withAlpha(topFill.a * alpha), botFill.withAlpha(botFill.a * alpha), false);
    Color rc = rim.withAlpha(rim.a * alpha);
    r.drawRect(x + 1.f, y, w - 2.f, 1.25f, rc, false);
    r.drawRect(x + 1.f, y + h - 1.25f, w - 2.f, 1.25f, rc.withAlpha(rc.a * 0.58f), false);
    r.drawRect(x, y + 1.f, 1.15f, h - 2.f, rc.withAlpha(rc.a * 0.72f), false);
    r.drawRect(x + w - 1.15f, y + 1.f, 1.15f, h - 2.f, rc.withAlpha(rc.a * 0.72f), false);
}

// Refined dark obsidian & antique-gold button badge for gamepad prompts (L1 / R1 / A / B)
inline void drawKeyBadge(Renderer& r, float cx, float cy, float w, float h, const char* label,
                         const Color& rim, float alpha = 1.0f) {
    drawBezelPill(r, cx - w * 0.5f, cy - h * 0.5f, w, h,
                  {0.065f, 0.095f, 0.145f, 0.94f},
                  {0.032f, 0.050f, 0.088f, 0.96f},
                  rim, alpha);
    r.drawAsciiCenteredY(label, cx, cy, 1.12f, kIvory.withAlpha(alpha), TextAlign::Center);
}

// Tactile carved toggle / action pill (used in Settings & future menus; text dead-centered at cy)
inline void drawTogglePill(Renderer& r, float x, float cy, float w, float h,
                           const std::string& val, bool focused, bool highlightCyan, float alpha) {
    float y = cy - h * 0.5f;
    drawBezelPill(r, x, y, w, h,
                  focused ? Color{0.08f, 0.14f, 0.21f, 0.94f} : Color{0.035f, 0.058f, 0.102f, 0.84f},
                  focused ? Color{0.04f, 0.08f, 0.13f, 0.96f} : Color{0.020f, 0.034f, 0.064f, 0.88f},
                  focused ? kGold.withAlpha(0.92f) : kGoldDim.withAlpha(0.45f), alpha);
    std::string display = focused ? ("‹  " + val + "  ›") : val;
    Color txtCol = highlightCyan ? Color{0.58f, 0.96f, 0.84f, alpha}
                 : (focused ? kGold.withAlpha(alpha) : kIvoryDim.withAlpha(0.92f * alpha));
    r.drawTextUtf8CenteredY(display, x + w * 0.5f, cy, 13.0f, txtCol, TextAlign::Center, focused);
}

// Tactile antique-gold horizontal slider bar with diamond thumb (centered cleanly at cy)
inline void drawSliderControl(Renderer& r, float trackX, float cy, float trackW,
                              float normVal, bool focused, float alpha) {
    float t = clampf(normVal, 0.0f, 1.0f);
    float trackH = 4.6f;
    float ty = cy - trackH * 0.5f;

    // Recessed obsidian track groove + subtle hairline rim
    r.drawRect(trackX, ty, trackW, trackH, {0.025f, 0.042f, 0.075f, 0.96f * alpha}, false);
    r.drawRect(trackX, ty, trackW, 1.0f, kGoldDim.withAlpha(0.35f * alpha), false);
    r.drawRect(trackX, ty + trackH - 1.0f, trackW, 1.0f, kGoldDim.withAlpha(0.25f * alpha), false);

    // Warm antique-gold filled progress bar
    float fillW = trackW * t;
    if (fillW > 1.0f) {
        Color leftC = focused ? Color{0.76f, 0.64f, 0.34f, 0.96f * alpha} : Color{0.52f, 0.46f, 0.30f, 0.82f * alpha};
        Color rightC = focused ? kGold.withAlpha(alpha) : Color{0.76f, 0.68f, 0.44f, 0.88f * alpha};
        r.drawRectGradH(trackX, ty + 0.5f, fillW, trackH - 1.0f, leftC, rightC, false);
    }

    // Crisp golden diamond slider thumb
    float kx = trackX + fillW;
    if (focused) {
        r.drawSoftGlow(kx, cy, 15.0f, kGold.withAlpha(0.36f * alpha));
    }
    float ks = focused ? 8.2f : 6.4f;
    r.drawRotatedRect(kx, cy, ks, ks, kPi * 0.25f,
                      focused ? kIvory.withAlpha(alpha) : kGold.withAlpha(0.88f * alpha), false);
    r.drawRotatedRect(kx, cy, ks * 0.52f, ks * 0.52f, kPi * 0.25f,
                      focused ? kGold.withAlpha(alpha) : Color{0.25f, 0.22f, 0.14f, alpha}, false);
}

} // namespace gd::ui
