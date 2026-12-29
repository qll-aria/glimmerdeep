#include "../../game.h"
#include "vfx_shapes.h"
#include "aegis_vfx_shapes.h"
#include "astral_vfx_shapes.h"
#include "butterfly_vfx.h"
#include <algorithm>
#include <cmath>

namespace gd {

namespace {
using vfx_shapes::drawQuadCurve;
using vfx_shapes::drawSagCord;
using vfx_shapes::drawEllipseArcSegs;

float silkEaseOut(float u) { return vfx_shapes::easeOutCubic(u); }
float silkDetRand(int seed) { return vfx_shapes::detRand(seed); }
void drawPxRing(Renderer& r, float cx, float cy, float rad, float thickPx, const Color& c, bool glow) {
    vfx_shapes::drawRingPx(r, cx, cy, rad, thickPx, c, glow);
}
void drawStar4Shape(Renderer& r, float x, float y, float rad, const Color& c, float rot, bool glow) {
    vfx_shapes::drawStar4(r, x, y, rad, c, rot, glow, 0.32f);
}
} // namespace

void Game::renderSpecialsAndButterfly() {
    if (ui_.mode != GameMode::Playing) return;
    const float gTime = time_.globalTime();

    renderAegisFrontVfx();
    renderAstralFrontVfx();

    renderSilkStormVfx();
    renderSilkCrossVfx();
    renderSilkSnareVfx();

    const auto& hp = hero_.harpoon;
    if (hp.stage != HarpoonState::None) {
        Vec2 d = hp.dir;
        bool zipping = (hp.stage == HarpoonState::Zipping);
        bool hooked  = (hp.hitEnemy || hp.hitWall);
        bool flipNeedle = (d.x < 0.0f);

        bool useMotionNeedle = (!zipping && hp.dist < 110.0f);
        YimuVfxId needleId = useMotionNeedle ? YimuVfxId::ThrownNeedleMotion : YimuVfxId::ThrownNeedle;
        constexpr float kNeedleLen = 62.0f;
        Vec2 tipPoint = hp.tip + d * 4.0f;
        Vec2 needleCenter = tipPoint - d * (kNeedleLen * 0.5f);
        Vec2 pommelEye = tipPoint - d * (kNeedleLen * 0.94f);
        Vec2 handAnchor = hero_.pos + Vec2{d.x * 8.0f, -1.0f};
        float spanProj = (pommelEye.x - handAnchor.x) * d.x + (pommelEye.y - handAnchor.y) * d.y;

        if (renderer_.hasYimuVfx()) {
            if (spanProj > 3.0f) {
                float visibleFrac = clampf(spanProj / 210.0f, 0.08f, 1.0f);
                float uStart = zipping ? (1.0f - visibleFrac) : 0.0f;
                float uEnd   = zipping ? 1.0f : visibleFrac;
                YimuVfxId sparkleId = ((static_cast<int>(gTime * 12.0f) & 1) == 0)
                                    ? YimuVfxId::GoldSilkSparkleA : YimuVfxId::GoldSilkSparkleB;
                float coreThick    = zipping ? 7.6f : 6.2f;
                float sparkleThick = zipping ? 13.5f : 11.2f;

                renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkCore, handAnchor, pommelEye, coreThick,
                                          0.0f, 1.0f, {1.0f, 0.96f, 0.88f, zipping ? 0.95f : 0.84f}, false, 0);
                renderer_.drawYimuVfxSpan(sparkleId, handAnchor, pommelEye, sparkleThick,
                                          uStart, uEnd, {1.0f, 0.97f, 0.86f, zipping ? 0.90f : 0.74f}, false, 0);
                renderer_.drawYimuVfxSpan(sparkleId, handAnchor, pommelEye, sparkleThick * 1.08f,
                                          uStart, uEnd, {1.0f, 0.88f, 0.52f, zipping ? 0.42f : 0.24f}, true, 0);
            }

            float needleH = kNeedleLen / std::max(1.0f, getYimuVfxRect(needleId).aspect);
            renderer_.drawYimuVfx(needleId, needleCenter.x, needleCenter.y, kNeedleLen, needleH,
                                  flipNeedle, false, 0.0f, {1.0f, 1.0f, 1.0f, 1.0f}, false, 0);
        } else {
            Vec2 perp{-d.y, d.x};
            if (spanProj > 3.0f) {
                renderer_.drawLine(handAnchor, pommelEye, 1.8f, {1.0f, 0.84f, 0.36f, 0.92f}, true);
            }
            renderer_.drawTriangle(tipPoint, pommelEye + perp * 2.5f, pommelEye - perp * 2.5f, {0.92f, 0.92f, 0.95f, 0.98f}, false);
        }

        if (zipping && hooked) {
            Color glint = hp.hitEnemy ? Color{1.0f, 0.58f, 0.30f, 0.64f} : Color{1.0f, 0.82f, 0.38f, 0.52f};
            renderer_.drawSoftGlow(tipPoint.x, tipPoint.y, 12.0f, glint);
        }

        {
            float tw = 0.5f + 0.5f * std::sin(gTime * 40.0f);
            drawStar4Shape(renderer_, tipPoint.x - d.x * 6.0f, tipPoint.y - 3.0f, 5.0f + 3.0f * tw,
                           {1.0f, 0.94f, 0.70f, 0.78f}, gTime * 2.0f, true);
            if (zipping && spanProj > 30.0f) {
                float f = std::fmod(gTime * 5.0f, 1.0f);
                Vec2 gp = handAnchor + (pommelEye - handAnchor) * f;
                drawStar4Shape(renderer_, gp.x, gp.y, 4.5f, {1.0f, 0.90f, 0.60f, 0.68f}, 0.0f, true);
            }
        }
    } else if (hp.fadeTimer > 0.001f && renderer_.hasYimuVfx()) {
        float fa = clampf(hp.fadeTimer / 0.095f, 0.0f, 1.0f);
        float span = (hp.fadeTo - hp.fadeFrom).len();
        if (span > 4.0f) {
            float vf = clampf(span / 210.0f, 0.08f, 1.0f);
            renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkSparkleA, hp.fadeFrom, hp.fadeTo, 10.5f * fa,
                                      1.0f - vf, 1.0f, {1.0f, 0.92f, 0.62f, 0.55f * fa}, true, 0);
        }
    }

    if (hero_.butterfly.active) {
        butterfly_vfx::drawMysticNymph(renderer_, hero_.pos, hero_.butterfly, gTime);
    }

    renderSilkStepBodyVfx();
    renderSilkFlurryVfx();
}

void Game::renderSilkStormVfx() {
    const auto& sk = combat_.skills;
    if (sk.threadStormTimer <= 0.0f) return;
    const float px = hero_.pos.x, py = hero_.pos.y;
    const float age = std::max(0.0f, 0.48f - sk.threadStormTimer);
    const float rad = 120.0f * pd_.skillRangeScale();
    const float rangeK = rad / 120.0f;

    float pulse = 0.0f;
    for (int k = 0; k < 4; ++k) {
        float dtk = age - static_cast<float>(k) * 0.12f;
        if (dtk >= 0.0f && dtk < 0.4f) pulse = std::max(pulse, std::exp(-dtk * 15.0f));
    }

    float envA = (age < 0.36f) ? 1.0f : clampf(1.0f - (age - 0.36f) / 0.12f, 0.0f, 1.0f);
    renderer_.drawSoftGlow(px, py, (135.0f + pulse * 25.0f) * rangeK, {1.0f, 0.62f, 0.28f, 0.24f * envA});
    renderer_.drawSoftGlow(px, py, (105.0f + pulse * 18.0f) * rangeK, {0.32f, 1.0f, 0.82f, 0.20f * envA});

    if (renderer_.hasYimuVfx() && age < 0.44f) {
        float fade = (age < 0.32f) ? 1.0f : clampf(1.0f - (age - 0.32f) / 0.12f, 0.0f, 1.0f);
        float grow = silkEaseOut(clampf(age / 0.07f, 0.0f, 1.0f));
        float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::VineFlameRing).aspect);
        float d1 = (168.0f + 18.0f * pulse) * grow * rangeK;
        float d2 = (118.0f + 14.0f * pulse) * grow * rangeK;
        renderer_.drawYimuVfx(YimuVfxId::VineFlameRing, px, py, d1 * asp, d1,
                              false, false, age * 6.5f, {1.0f, 1.0f, 1.0f, 0.88f * fade}, false, 0);
        renderer_.drawYimuVfx(YimuVfxId::VineFlameRing, px, py, d2 * asp, d2,
                              true, false, -age * 9.0f, {1.0f, 0.91f, 0.69f, 0.58f * fade}, true, 0);
    }

    float fade = (age < 0.36f) ? silkEaseOut(clampf(age / 0.06f, 0.0f, 1.0f))
                               : clampf(1.0f - (age - 0.36f) / 0.12f, 0.0f, 1.0f);
    if (fade > 0.01f) {
        float fling = (age > 0.36f) ? (age - 0.36f) * 260.0f : 0.0f;
        float R = (90.0f + 22.0f * pulse + fling) * rangeK;
        drawPxRing(renderer_, px, py, 88.0f * rangeK + 18.0f * pulse, 5.0f, {1.0f, 0.78f, 0.43f, 0.22f * fade}, true);

        for (int i = 0; i < 6; ++i) {
            float ang = age * 16.5f + static_cast<float>(i) * (kTwoPi / 6.0f);
            float ax = px + std::cos(ang) * R, ay = py + std::sin(ang) * R;
            if (renderer_.hasYimuVfx()) {
                float w = ((i % 2 == 0) ? 100.0f : 86.0f) * (1.0f + 0.12f * pulse) * (1.0f + fling * 0.003f) * rangeK;
                YimuVfxId nm = (i % 2 == 0) ? YimuVfxId::SlashArcSide : YimuVfxId::SlashArcHeavy;
                float asp = std::max(0.1f, getYimuVfxRect(nm).aspect);
                float rot = ang + kPi * 0.5f + 0.15f;
                renderer_.drawYimuVfx(nm, ax, ay, w, w / asp, false, false, rot, {1.0f, 1.0f, 1.0f, 0.95f * fade}, false, 0);
                renderer_.drawYimuVfx(nm, ax, ay, w * 1.12f, (w * 1.12f) / asp, false, false, rot, {1.0f, 1.0f, 1.0f, 0.30f * fade}, true, 0);
            }
        }

        for (int i = 0; i < 6; ++i) {
            float a1 = age * 16.5f + static_cast<float>(i) * (kTwoPi / 6.0f);
            float a2 = age * 16.5f + static_cast<float>(i + 1) * (kTwoPi / 6.0f);
            float rIn = 46.0f * rangeK, rOut = R * 0.86f;
            drawSagCord(renderer_, {px + std::cos(a1) * rIn, py + std::sin(a1) * rIn},
                        {px + std::cos(a2) * rOut, py + std::sin(a2) * rOut},
                        0.0f, 1.3f, {1.0f, 0.84f, 0.45f, 0.35f * fade}, true);
        }
        drawPxRing(renderer_, px, py, R + 24.0f * rangeK, 1.2f, {1.0f, 0.82f, 0.45f, 0.20f * fade}, true);
    }

    for (int k = 0; k < 4; ++k) {
        float tkAge = age - static_cast<float>(k) * 0.12f;
        if (tkAge < 0.0f || tkAge >= 0.30f) continue;
        float u = tkAge / 0.30f;
        drawPxRing(renderer_, px, py, lerpf(50.0f, 126.0f, silkEaseOut(u)) * rangeK, 3.0f * (1.0f - u) + 0.8f,
                   {1.0f, 0.88f, 0.52f, (1.0f - u) * 0.85f}, true);
        for (int s = 0; s < 8; ++s) {
            float a = static_cast<float>(s) * (kTwoPi / 8.0f) + static_cast<float>(k) * 0.7f;
            float rr = lerpf(58.0f, 148.0f, silkEaseOut(u)) * rangeK;
            drawStar4Shape(renderer_, px + std::cos(a) * rr, py + std::sin(a) * rr, 5.5f * (1.0f - u) * rangeK,
                           {1.0f, 0.90f, 0.58f, (1.0f - u) * 0.95f}, a, true);
        }
    }
}

void Game::renderSilkCrossVfx() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;
    if (sk.crossFxTimer > 0.0f) {
        float t = 0.34f - sk.crossFxTimer;
        float fade = clampf(1.0f - t / 0.34f, 0.0f, 1.0f);
        float spanX = std::fabs(sk.crossFxEnd.x - sk.crossFxOrigin.x);
        float dirSign = (sk.crossFxEnd.x >= sk.crossFxOrigin.x) ? 1.0f : -1.0f;
        for (int j = -1; j <= 1; ++j) {
            float offY = static_cast<float>(j) * 13.0f;
            float headU = clampf(t / 0.05f, 0.0f, 1.0f);
            float tailU = clampf((t - 0.03f) / 0.28f, 0.0f, 1.0f);
            float hOff = lerpf(0.0f, spanX + 20.0f, silkEaseOut(headU));
            float tOff = lerpf(0.0f, spanX, silkEaseOut(tailU));
            if (hOff - tOff > 2.0f) {
                Vec2 a{sk.crossFxOrigin.x + dirSign * tOff, sk.crossFxOrigin.y + offY * 0.6f};
                Vec2 b{sk.crossFxOrigin.x + dirSign * hOff, sk.crossFxOrigin.y + offY};
                drawSagCord(renderer_, a, b, 6.0f * static_cast<float>(j), 2.2f, {1.0f, 0.84f, 0.48f, 0.55f * fade}, true);
            }
        }
    }

    for (const auto& sc : sk.silkCuts) {
        float dx = sc.b.x - sc.a.x, dy = sc.b.y - sc.a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 4.0f) continue;
        float ang = std::atan2(dy, dx);
        float ux = dx / len, uy = dy / len, nx = -uy, ny = ux;

        if (!sc.detonated) {
            float elapsed = 0.34f - sk.crossFxTimer;
            float appear = (sk.crossFxTimer > 0.0f) ? clampf(elapsed / 0.03f, 0.15f, 1.0f) : 1.0f;
            Vec2 cEnd{lerpf(sc.a.x, sc.b.x, appear), lerpf(sc.a.y, sc.b.y, appear)};
            if (renderer_.hasYimuVfx()) {
                renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkCore, sc.a, cEnd, 4.2f, 0.0f, appear, {1.0f, 0.95f, 0.86f, 0.88f}, false, 0);
            }
            float maxS = len * appear - 10.0f;
            for (float s = 14.0f; s < maxS; s += 17.0f) {
                Vec2 p{sc.a.x + ux * s, sc.a.y + uy * s};
                renderer_.drawLine({p.x - ux * 3.0f - nx * 3.4f, p.y - uy * 3.0f - ny * 3.4f},
                                   {p.x + ux * 3.0f + nx * 3.4f, p.y + uy * 3.0f + ny * 3.4f},
                                   1.2f, {1.0f, 0.91f, 0.69f, 0.80f}, true);
                renderer_.drawLine({p.x - ux * 3.0f + nx * 3.4f, p.y - uy * 3.0f + ny * 3.4f},
                                   {p.x + ux * 3.0f - nx * 3.4f, p.y + uy * 3.0f - ny * 3.4f},
                                   1.2f, {1.0f, 0.91f, 0.69f, 0.80f}, true);
            }
            float gf = std::fmod(gTime * 4.5f, 1.0f);
            drawStar4Shape(renderer_, lerpf(sc.a.x, cEnd.x, gf), lerpf(sc.a.y, cEnd.y, gf), 4.5f,
                           {1.0f, 0.96f, 0.78f, 0.85f}, 0.0f, true);
        } else if (sc.fxFlash > 0.0f) {
            float age = 0.30f - sc.fxFlash;
            float u = clampf(age / 0.30f, 0.0f, 1.0f);
            float mx = (sc.a.x + sc.b.x) * 0.5f, my = (sc.a.y + sc.b.y) * 0.5f;

            if (renderer_.hasYimuVfx()) {
                float thrustFade = (age < 0.15f) ? clampf(1.0f - age * 0.8f, 0.0f, 1.0f)
                                                 : clampf(1.0f - (age - 0.15f) / 0.12f, 0.0f, 1.0f);
                float grow = 1.0f + silkEaseOut(std::min(1.0f, age / 0.045f)) * 0.08f;
                float bias = ((sc.a.y - sc.b.y) < -2.0f) ? 0.30f : (((sc.a.y - sc.b.y) > 2.0f) ? 0.70f : 0.50f);
                float cx = lerpf(sc.a.x, sc.b.x, bias), cy = lerpf(sc.a.y, sc.b.y, bias);
                float w = len * 0.58f * grow;
                float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashThrust).aspect);
                float sharpH = (w / asp) * 1.25f;
                renderer_.drawYimuVfx(YimuVfxId::SlashThrust, cx, cy, w, sharpH, false, false, ang, {1.0f, 1.0f, 1.0f, thrustFade}, false, 0);
                renderer_.drawYimuVfx(YimuVfxId::SlashThrust, cx, cy, w * 1.04f, sharpH * 1.1f, false, false, ang, {1.0f, 1.0f, 1.0f, thrustFade * 0.24f}, true, 0);
            }

            float coreA = std::exp(-age * 11.0f);
            renderer_.drawLine(sc.a, sc.b, 1.2f + 3.2f * coreA, {0.92f, 1.0f, 0.99f, 0.92f * coreA}, true);

            float perpAng = ang + kPi * 0.5f;
            float cxL = 26.0f * silkEaseOut(clampf(age / 0.06f, 0.0f, 1.0f)) * (0.6f + 0.4f * coreA);
            float cs = std::cos(perpAng) * cxL, sn = std::sin(perpAng) * cxL;
            renderer_.drawLine({mx - cs, my - sn}, {mx + cs, my + sn}, 2.0f, {0.71f, 0.98f, 0.96f, 0.90f * coreA}, true);

            float flashA = std::exp(-age * 13.0f);
            drawStar4Shape(renderer_, mx, my, 15.0f * flashA + 5.0f, {1.0f, 0.96f, 0.80f, flashA}, ang * 0.5f, true);
            renderer_.drawSoftGlow(mx, my, 34.0f * (0.5f + 0.5f * flashA), {0.45f, 1.0f, 0.92f, 0.22f * clampf(1.0f - age / 0.20f, 0.0f, 1.0f)});

            float spread = silkEaseOut(std::min(1.0f, age / 0.22f));
            int seedBase = static_cast<int>(std::fabs(sc.a.x) * 7.0f + std::fabs(sc.a.y) * 13.0f);
            for (int j = 0; j < 7; ++j) {
                float f0 = (static_cast<float>(j) + 0.5f) / 7.0f;
                float px0 = lerpf(sc.a.x, sc.b.x, f0), py0 = lerpf(sc.a.y, sc.b.y, f0);
                float s1 = silkDetRand(seedBase + j * 7 + 5), s2 = silkDetRand(seedBase + j * 7 + 9);
                float ox = (s1 - 0.5f) * 42.0f * spread;
                float oy = (s2 - 0.6f) * 46.0f * spread + 18.0f * age * age * 6.0f;
                renderer_.drawLine({px0 + ox - 4.0f, py0 + oy - 2.0f}, {px0 + ox + 4.0f, py0 + oy + 2.0f},
                                   1.4f, {1.0f, 0.87f, 0.55f, (1.0f - u) * 0.9f}, true);
            }
        }
    }
}

void Game::renderSilkSnareVfx() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;
    float trapCull = sk.snareTrap.radius * 2.0f + 48.0f;
    if (sk.snareTrap.active &&
        sk.snareTrap.pos.x > camPos_.x - trapCull && sk.snareTrap.pos.x < camPos_.x + kVirtualW + trapCull &&
        sk.snareTrap.pos.y > camPos_.y - trapCull && sk.snareTrap.pos.y < camPos_.y + kVirtualH + trapCull) {
        float sx = sk.snareTrap.pos.x, sy = sk.snareTrap.pos.y;
        float elapsed = std::max(0.0f, 6.5f - sk.snareTrap.timer);
        float uDep = clampf(elapsed / 0.26f, 0.0f, 1.0f);
        float sc = silkEaseOut(uDep) * (1.0f + std::sin(uDep * kPi) * 0.12f);
        float breathe = 0.5f + 0.5f * std::sin(gTime * 4.5f);
        float scaleR = sk.snareTrap.radius / 46.0f;

        renderer_.drawSoftGlow(sx, sy, sk.snareTrap.radius * (1.4f + 0.15f * breathe) * sc, {0.48f, 0.96f, 0.86f, 0.22f * sc});
        renderer_.drawSoftGlow(sx, sy, sk.snareTrap.radius * 1.2f * sc, {1.0f, 0.82f, 0.42f, 0.14f * sc});

        drawPxRing(renderer_, sx, sy, 44.0f * scaleR * sc, 1.4f, {1.0f, 0.86f, 0.52f, 0.85f * sc}, false);
        drawPxRing(renderer_, sx, sy, 37.0f * scaleR * sc, 1.2f, {0.62f, 1.0f, 0.92f, 0.65f * sc}, true);

        for (int i = 0; i < 8; ++i) {
            float fi = static_cast<float>(i);
            float a1 = fi * (kTwoPi / 8.0f) + gTime * 0.8f;
            float a2 = (fi + 2.0f) * (kTwoPi / 8.0f) + gTime * 0.8f;
            float a3 = (fi + 1.0f) * (kTwoPi / 8.0f) + gTime * 0.8f;
            float amid = a1 + kPi * 0.25f;
            Color col = (i % 2 == 0) ? Color{1.0f, 0.86f, 0.55f, 0.82f * sc} : Color{0.59f, 0.97f, 0.91f, 0.72f * sc};
            Vec2 pA{sx + std::cos(a1) * 42.0f * scaleR * sc, sy + std::sin(a1) * 42.0f * scaleR * sc};
            Vec2 ctrl{sx + std::cos(amid) * 21.0f * scaleR * sc, sy + std::sin(amid) * 21.0f * scaleR * sc};
            Vec2 pB{sx + std::cos(a2) * 42.0f * scaleR * sc, sy + std::sin(a2) * 42.0f * scaleR * sc};
            drawQuadCurve(renderer_, pA, ctrl, pB, 1.15f, col, false);
            drawStar4Shape(renderer_, sx + std::cos(a3) * 44.0f * scaleR * sc, sy + std::sin(a3) * 44.0f * scaleR * sc,
                           3.4f * sc, {1.0f, 0.92f, 0.65f, (0.85f + 0.15f * breathe) * sc}, 0.0f, true);
        }

        if (renderer_.hasYimuVfx()) {
            float bobY = std::sin(gTime * 4.2f) * 2.2f;
            float nl = 46.0f * sc;
            renderer_.drawSoftGlow(sx, sy + bobY, 20.0f * sc, {1.0f, 0.86f, 0.5f, 0.34f * sc});
            float nasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::ThrownNeedle).aspect);
            renderer_.drawYimuVfx(YimuVfxId::ThrownNeedle, sx, sy + bobY, nl, std::max(5.5f, nl / nasp * 1.35f),
                                  false, false, kPi * 0.5f, {1.0f, 1.0f, 1.0f, sc}, false, 0);
        }
    }

    for (const auto& b : sk.snareBinds) {
        if (b.pos.x < camPos_.x - 110.0f || b.pos.x > camPos_.x + kVirtualW + 110.0f ||
            b.pos.y < camPos_.y - 110.0f || b.pos.y > camPos_.y + kVirtualH + 110.0f) continue;
        float bx = b.pos.x, by = b.pos.y;
        float age = b.duration - b.timer;
        float cinch = silkEaseOut(clampf(age / 0.12f, 0.0f, 1.0f));
        float release = (b.timer >= 0.28f) ? 1.0f : clampf(b.timer / 0.28f, 0.0f, 1.0f);
        if (release <= 0.01f) continue;

        float rx = lerpf(48.0f, 21.0f, cinch) * (2.0f - release);
        float ry = lerpf(48.0f, 29.0f, cinch) * release + (1.0f - release) * 46.0f;
        float spread = (1.0f - release) * 26.0f;

        for (int i = 0; i < 5; ++i) {
            float yOff = (-16.0f + static_cast<float>(i) * 8.0f) * cinch - 4.0f;
            bool isGold = (i % 2 == 0);
            Color bandCol = isGold ? Color{1.0f, 0.86f, 0.54f, 0.94f * release} : Color{0.61f, 0.97f, 0.91f, 0.88f * release};
            float tilt = isGold ? 0.10f : -0.10f;
            drawEllipseArcSegs(renderer_, bx, by + yOff, (rx + spread) * 0.92f, ry * 0.22f, tilt,
                               0.0f, kPi, 12, 1.7f, bandCol, true);
        }

        float knotY = by - 34.0f - 10.0f * cinch - (1.0f - release) * 14.0f;
        float sway = std::sin(gTime * 5.5f) * 2.4f;
        drawSagCord(renderer_, {bx - 14.0f, knotY + 16.0f}, {bx - 2.0f + sway, knotY}, 0.0f, 1.4f, {1.0f, 0.86f, 0.52f, 0.85f * release}, true);
        drawSagCord(renderer_, {bx + 14.0f, knotY + 16.0f}, {bx + 2.0f + sway, knotY}, 0.0f, 1.4f, {1.0f, 0.86f, 0.52f, 0.85f * release}, true);
        drawStar4Shape(renderer_, bx + sway * 0.5f, knotY, 7.5f * release, {1.0f, 0.86f, 0.5f, 0.95f * release}, 0.78f, true);
        renderer_.drawSoftGlow(bx, by - 6.0f, 44.0f, {0.45f, 1.0f, 0.86f, 0.16f * release});

        if (b.timer < 0.28f) {
            float ru = 1.0f - release;
            for (int i = 0; i < 14; ++i) {
                float a = static_cast<float>(i) * (kTwoPi / 14.0f) + 0.3f;
                float r = 22.0f + silkEaseOut(ru) * 36.0f;
                drawStar4Shape(renderer_, bx + std::cos(a) * r, by - 6.0f + std::sin(a) * r * 0.85f + ru * ru * 18.0f,
                               3.8f * (1.0f - ru), {1.0f, 0.88f, 0.56f, 1.0f - ru}, a, true);
            }
        }
    }
}

void Game::renderSilkStepBodyVfx() {
    const auto& pts = combat_.skills.stepTrailPts;
    if (pts.size() < 2) return;
    const float gTime = time_.globalTime();
    for (size_t i = 1; i < pts.size(); ++i) {
        const auto& p0 = pts[i - 1];
        const auto& p1 = pts[i];
        float age = (p0.age + p1.age) * 0.5f;
        float fade = clampf(1.0f - age / 0.36f, 0.0f, 1.0f);
        if (fade <= 0.01f) continue;
        float wob = std::sin(gTime * 8.0f + static_cast<float>(i) * 0.35f) * 2.2f;
        Vec2 a{p0.pos.x, p0.pos.y + wob}, b{p1.pos.x, p1.pos.y + wob};
        renderer_.drawLine(a, b, 1.9f, {1.0f, 0.86f, 0.57f, 0.80f * fade}, true);
        Vec2 a2{a.x - 4.0f, a.y - 8.0f}, b2{b.x - 4.0f, b.y - 8.0f};
        renderer_.drawLine(a2, b2, 1.3f, {0.68f, 0.98f, 0.92f, 0.60f * fade}, true);
    }
}

void Game::renderSilkFlurryVfx() {
    const auto& sk = combat_.skills;
    if (sk.flurryVisuals.empty()) return;
    const float ox = sk.flurryOrigin.x, oy = sk.flurryOrigin.y;

    float hitGlow = 0.0f;
    for (const auto& v : sk.flurryVisuals) {
        if (v.age >= 0.0f && v.age < 0.2f) hitGlow = std::max(hitGlow, std::exp(-v.age * 20.0f));
    }
    if (hitGlow > 0.0f) renderer_.drawSoftGlow(ox + static_cast<float>(sk.flurryFacing) * 50.0f, oy, 115.0f, {1.0f, 0.65f, 0.3f, 0.18f * hitGlow});

    if (renderer_.hasYimuVfx()) {
        Vec2 prev{ox, oy};
        for (size_t i = 0; i < sk.flurryVisuals.size(); ++i) {
            const auto& v = sk.flurryVisuals[i];
            float grow = silkEaseOut(clampf(v.age / 0.035f, 0.0f, 1.0f));
            float dissolve = (v.age < 0.38f) ? 1.0f : clampf(1.0f - (v.age - 0.38f) / 0.24f, 0.0f, 1.0f);
            Vec2 cur{lerpf(prev.x, v.pos.x, grow), lerpf(prev.y, v.pos.y, grow)};
            if (dissolve > 0.01f) {
                renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkCore, prev, cur, 4.2f, 0.0f, 1.0f,
                                          {1.0f, 0.94f, 0.84f, 0.82f * dissolve}, false, 0);
                renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkSparkleB, prev, cur, 7.0f, 0.0f, 1.0f,
                                          {1.0f, 0.88f, 0.56f, 0.50f * dissolve}, true, 0);
            }
            prev = v.pos;
        }
    }

    for (const auto& v : sk.flurryVisuals) {
        float age = v.age;
        if (age < 0.0f || age > 0.60f) continue;
        float a = (age < 0.06f) ? (age / 0.06f) : clampf(1.0f - (age - 0.06f) / 0.52f, 0.0f, 1.0f);
        float tw = (age < 0.12f) ? (6.5f - age * 25.0f) : 3.6f;
        drawStar4Shape(renderer_, v.pos.x, v.pos.y, std::max(2.5f, tw), {1.0f, 0.90f, 0.58f, 0.92f * a}, age * 3.0f, true);
    }

    if (renderer_.hasYimuVfx()) {
        const bool facingLeft = (sk.flurryFacing < 0);
        const float dirSign = facingLeft ? -1.0f : 1.0f;
        for (const auto& v : sk.flurryVisuals) {
            float age = v.age;
            if (age < 0.0f || age > (v.finalHit ? 0.36f : 0.15f)) continue;
            if (!v.finalHit) {
                YimuVfxId nm = v.farSide ? YimuVfxId::SlashArcHeavy : YimuVfxId::SlashArcSide;
                float w = (v.farSide ? 86.0f : 72.0f) * (1.0f + age * 1.6f);
                float asp = std::max(0.1f, getYimuVfxRect(nm).aspect);
                float rot = (v.farSide ? (-0.78f + age * 1.2f) : (0.86f - age * 1.2f)) * dirSign;
                float a = clampf(1.0f - age / 0.15f, 0.0f, 1.0f);
                bool flipX = (!v.farSide) != facingLeft;
                renderer_.drawYimuVfx(nm, v.pos.x, v.pos.y, w, w / asp, flipX, false, rot, {1.0f, 1.0f, 1.0f, a * 0.95f}, false, 0);
                renderer_.drawYimuVfx(nm, v.pos.x, v.pos.y, w * 1.06f, (w * 1.06f) / asp, flipX, false, rot, {1.0f, 1.0f, 1.0f, a * 0.25f}, true, 0);
            } else {
                float u = age / 0.36f, a = clampf(1.0f - u, 0.0f, 1.0f);
                float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
                float fw = 96.0f * (0.7f + 0.5f * silkEaseOut(std::min(1.0f, age / 0.1f)));
                renderer_.drawYimuVfx(YimuVfxId::FlameExplosion, v.pos.x, v.pos.y, fw, fw / fasp,
                                      facingLeft, false, age * 2.0f * dirSign, {1.0f, 1.0f, 1.0f, a * 0.80f}, true, 0);
                float w1 = 128.0f * (0.9f + age * 0.6f);
                float aw = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcHeavy).aspect);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcHeavy, v.pos.x, v.pos.y, w1, w1 / aw, facingLeft, false, -0.55f * dirSign, {1.0f, 1.0f, 1.0f, a}, false, 0);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcHeavy, v.pos.x, v.pos.y, w1, w1 / aw, facingLeft, true, 0.55f * dirSign, {1.0f, 1.0f, 1.0f, a}, false, 0);
                for (int k = 0; k < 12; ++k) {
                    float ang = static_cast<float>(k) * (kTwoPi / 12.0f) + 0.2f;
                    float rr = 20.0f + silkEaseOut(std::min(1.0f, age / 0.3f)) * 62.0f;
                    drawStar4Shape(renderer_, v.pos.x + std::cos(ang) * rr, v.pos.y + std::sin(ang) * rr * 0.8f,
                                   5.0f * a, {1.0f, 0.86f, 0.5f, a}, ang, true);
                }
            }
        }
    }
}

void Game::renderFloatingNumbers() {
    if (ui_.mode != GameMode::Playing) return;
    for (const auto& fn : vfx_.floatingNums) {
        float sx = fn.pos.x - camPos_.x, sy = fn.pos.y - camPos_.y;
        if (sx < -40.f || sx > kVirtualW + 40.f || sy < -40.f || sy > kVirtualH + 40.f) continue;
        float a = clampf(fn.life / fn.maxLife, 0.0f, 1.0f);
        renderer_.drawAscii(fn.text, sx, sy, fn.scale, fn.color.withAlpha(a), TextAlign::Center);
    }
}

void Game::renderPlayer() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;

    for (const auto& a : vfx_.afterimages) {
        if (a.frameIndex >= 0 && renderer_.hasYimuAtlas()) {
            float ay = a.alignFeet ? (a.pos.y + HeroState::kHeight * 0.5f + 2.0f) : a.pos.y;
            renderer_.drawYimuFrame(a.frameIndex, a.pos.x, ay, 76.0f, (a.facing > 0), a.alignFeet,
                                    1.0f, 1.0f, 0.0f, a.color.withAlpha(a.alpha * 0.65f), 0.18f);
        } else {
            renderer_.drawSoftGlow(a.pos.x, a.pos.y, 26.0f, a.color.withAlpha(a.alpha * 0.65f));
            renderer_.drawCircle(a.pos.x, a.pos.y, 10.0f, a.color.withAlpha(a.alpha), true);
        }
    }

    if (renderer_.hasYimuAtlas()) {
        if (sk.crossFxTimer > 0.0f) {
            float t = 0.34f - sk.crossFxTimer;
            float dirSign = (sk.crossFxEnd.x >= sk.crossFxOrigin.x) ? 1.0f : -1.0f;
            auto dm = getYimuClipMeta(YimuClipId::Dash);
            int fi = dm.startFrame + std::min(dm.frameCount - 1, 2);
            for (int i = 0; i < 4; ++i) {
                float age = t - static_cast<float>(i) * 0.016f;
                if (age < 0.0f || age > 0.16f) continue;
                float u = age / 0.16f, f = static_cast<float>(i + 1) / 4.5f;
                float gx = lerpf(sk.crossFxOrigin.x, sk.crossFxEnd.x, f);
                float gy = lerpf(sk.crossFxOrigin.y, sk.crossFxEnd.y, f);
                float al = std::sin(clampf(u, 0.0f, 1.0f) * kPi) * 0.30f;
                Color tint = (i < 2) ? Color{1.0f, 0.85f, 0.55f, al} : Color{0.68f, 0.99f, 0.94f, al};
                renderer_.drawYimuFrame(fi, gx, gy, 76.0f, (dirSign > 0), false, 1.0f, 1.0f, 0.0f, tint, 0.35f);
            }
        }

        if (sk.threadStormTimer > 0.0f) {
            float age = 0.48f - sk.threadStormTimer;
            float silFade = (age < 0.30f) ? silkEaseOut(clampf(age / 0.06f, 0.0f, 1.0f))
                                          : clampf(1.0f - (age - 0.30f) / 0.12f, 0.0f, 1.0f);
            if (silFade > 0.01f && age < 0.42f) {
                float rangeK = pd_.skillRangeScale();
                for (int k = 0; k < 6; ++k) {
                    float a = age * 16.5f + static_cast<float>(k) * (kTwoPi / 6.0f);
                    float rr = 44.0f * rangeK;
                    auto sm = getYimuClipMeta((k % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2);
                    int fi = sm.startFrame + std::min(sm.frameCount - 1, 1);
                    renderer_.drawYimuFrame(fi, hero_.pos.x + std::cos(a) * rr, hero_.pos.y + 16.0f + std::sin(a) * rr * 0.55f,
                                            76.0f, (std::cos(a) >= 0.0f), true, 1.0f, 1.0f, 0.0f,
                                            {1.0f, 0.84f, 0.52f, 0.20f * silFade}, 0.25f);
                }
            }
        }

        if (!sk.stepTrailPts.empty()) {
            auto jm = getYimuClipMeta(YimuClipId::DoubleJump);
            int fi = jm.startFrame + std::min(jm.frameCount - 1, 1);
            for (size_t k = 0; k < sk.stepTrailPts.size(); k += 12) {
                const auto& q = sk.stepTrailPts[k];
                if (q.age < 0.04f || q.age > 0.26f) continue;
                float al = (1.0f - q.age / 0.26f) * 0.22f;
                renderer_.drawYimuFrame(fi, q.pos.x, q.pos.y, 76.0f, (hero_.facing > 0), false,
                                        1.0f, 1.0f, 0.0f, {0.70f, 0.98f, 0.94f, al}, 0.25f);
            }
        }
    }

    Color styleGlow = (pd_.curStyle == StyleId::Silk)   ? Color{0.22f, 0.96f, 0.88f, 0.22f}
                    : (pd_.curStyle == StyleId::Aegis)  ? Color{1.00f, 0.80f, 0.32f, 0.24f}
                                                        : Color{0.48f, 0.88f, 1.00f, 0.24f};
    Color yimuAura = lerpColor({1.00f, 0.54f, 0.26f, 0.22f}, styleGlow, 0.32f);
    float auraPulse = 1.0f + 0.05f * std::sin(gTime * 4.2f);
    renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 108.0f * auraPulse, yimuAura);
    if (!renderer_.hasYimuAtlas()) {
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 44.0f * auraPulse, {0.65f, 1.0f, 0.96f, 0.52f});
    } else {
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 40.0f * auraPulse, yimuAura.withAlpha(0.11f));
    }

    if (hero_.healHoldTimer > 0.01f) {
        float bindNeed = pd_.hasJade(JadeId::QuickBind) ? 0.30f : 0.48f;
        float t = clampf(hero_.healHoldTimer / bindNeed, 0.0f, 1.0f);
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 52.0f + t * 22.0f, {1.0f, 0.78f, 0.32f, 0.30f + 0.22f * t});
        renderer_.drawArcLine(hero_.pos, 33.0f, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * t, 28, 3.2f, {1.0f, 0.88f, 0.44f, 0.96f}, true);
        if (hero_.airBinding) {
            float a = gTime * 12.0f;
            Vec2 d1{std::cos(a) * 32.f, std::sin(a) * 14.f}, d2{std::cos(a + 1.57f) * 32.f, std::sin(a + 1.57f) * 14.f};
            renderer_.drawLine(hero_.pos - d1, hero_.pos + d1, 2.0f, {1.0f, 0.92f, 0.62f, 0.72f}, true);
            renderer_.drawLine(hero_.pos - d2, hero_.pos + d2, 2.0f, {0.48f, 1.0f, 0.92f, 0.72f}, true);
        }
    }

    float hurtAlpha = (hero_.hurtBlinkTimer > 0.0f && static_cast<int>(hero_.hurtBlinkTimer * 20.0f) % 2 == 0) ? 0.36f : 1.0f;

    if (pd_.hasJade(JadeId::LastStand) && hero_.hp <= 2) {
        float lp = 0.65f + 0.35f * std::sin(gTime * 14.0f);
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 68.0f, {1.0f, 0.36f, 0.24f, 0.45f * lp});
        renderer_.drawRing(hero_.pos.x, hero_.pos.y, 24.0f + lp * 4.0f, 0.12f, {1.0f, 0.56f, 0.32f, 0.78f * lp}, true);
    }

    if (renderer_.hasYimuAtlas()) {
        renderAegisBackVfx();
        renderAstralBackVfx();
        int frameIdx = hero_.anim.currentFrameIndex();
        bool alignFeet = hero_.anim.alignFeetToGround();
        bool poseOverridden = false;

        bool canSkillPose = (!hero_.slashActive && vfx_.hurtFlash < 0.35f && hero_.dashTimer <= 0.0f &&
                             hero_.harpoon.stage == HarpoonState::None && !hero_.slamming && hero_.healHoldTimer <= 0.01f);
        if (canSkillPose) {
            if (sk.threadStormTimer > 0.0f) {
                poseOverridden = getThreadStormPoseFrame(sk.threadStormTimer, frameIdx, alignFeet);
            } else if (sk.flurryTimer > 0.0f) {
                poseOverridden = getPhantomFlurryPoseFrame(sk.flurryTimer, frameIdx, alignFeet);
            } else if (sk.aegisVfx.parrySuccessTimer > 0.26f) {
                const auto& m = getYimuClipMeta(YimuClipId::Parry);
                frameIdx = m.startFrame + std::min(m.frameCount - 1, 2);
                alignFeet = true;
                poseOverridden = true;
            } else if (sk.aegisVfx.unboundedTimer > 0.40f) {
                const auto& m = getYimuClipMeta(YimuClipId::Parry);
                frameIdx = m.startFrame + std::min(m.frameCount - 1, 1);
                alignFeet = true;
                poseOverridden = true;
            } else if (sk.aegisVfx.mountainLaunchTimer > 0.16f) {
                const auto& m = getYimuClipMeta(YimuClipId::SlashSide2);
                frameIdx = m.startFrame + std::min(m.frameCount - 1, 1);
                alignFeet = true;
                poseOverridden = true;
            }
        }

        int renderFacing = hero_.facing;
        float renderX = hero_.pos.x;
        if (hero_.slashActive && hero_.slash.dirY == 0 && hero_.slash.dirX != 0) {
            renderFacing = hero_.slash.dirX;
        } else if (hero_.anim.currentClip() == YimuClipId::WallSlide && hero_.wallDir != 0) {
            renderFacing = -hero_.wallDir;
            renderX += static_cast<float>(hero_.wallDir) * 4.0f;
        }
        float bobY = 0.0f;
        if (hero_.airBinding) {
            bobY = -4.0f + std::sin(gTime * 8.0f) * 2.5f;
        }
        float hurtW = (vfx_.hurtFlash > 0.65f) ? clampf((vfx_.hurtFlash - 0.65f) * 2.8f, 0.0f, 0.9f) : 0.0f;
        float aegisFlashW = (sk.aegisVfx.heroFlashTimer > 0.0f)
            ? clampf((sk.aegisVfx.heroFlashTimer / std::max(0.001f, sk.aegisVfx.heroFlashMax)) * 0.82f, 0.0f, 0.85f)
            : 0.0f;
        hurtW = std::max(hurtW, aegisFlashW);
        float drawRot = 0.0f;
        float bashRenderY = hero_.pos.y;
        // Ori 2 Bash tuck/tilt/white spirit glow + soft peach-cyan launch halo
        if (hero_.bash.aiming) {
            float tuck = vfx_shapes::easeOutCubic(clampf(sk.astralVfx.bashAimAge / 0.09f, 0.0f, 1.0f));
            Vec2 tuckTarget{hero_.bash.anchorPos.x - std::cos(hero_.bash.angle) * 14.0f,
                            hero_.bash.anchorPos.y - std::sin(hero_.bash.angle) * 14.0f};
            renderX = lerpf(renderX, tuckTarget.x, tuck * 0.92f);
            bashRenderY = lerpf(bashRenderY, tuckTarget.y, tuck * 0.92f);
            drawRot = clampf(hero_.bash.angle * 0.26f, -0.35f, 0.35f) * tuck;
            frameIdx = getYimuClipMeta(YimuClipId::DoubleJump).startFrame + 1;
            alignFeet = false;
            hurtW = std::max(hurtW, 0.86f * tuck);
            renderer_.drawSoftGlow(renderX, bashRenderY, 36.0f, astral_vfx::kSpiritCyan.withAlpha(0.42f * tuck));
        } else if (sk.astralVfx.bashLaunchTimer > 0.10f) {
            float bu = clampf((sk.astralVfx.bashLaunchTimer - 0.10f) / 0.26f, 0.0f, 1.0f);
            hurtW = std::max(hurtW, bu * 0.90f);
            drawRot = clampf((std::atan2(hero_.vel.y, std::max(80.0f, std::fabs(hero_.vel.x))) * (renderFacing >= 0 ? 1.0f : -1.0f)) * 0.25f, -0.32f, 0.32f) * bu;
            renderer_.drawSoftGlow(renderX, bashRenderY, 54.0f, astral_vfx::kPeachRose.withAlpha(0.36f * bu));
            renderer_.drawSoftGlow(renderX, bashRenderY, 38.0f, astral_vfx::kSpiritCyan.withAlpha(0.30f * bu));
        }
        float anchorY = alignFeet ? (bashRenderY + HeroState::kHeight * 0.5f + 2.0f + bobY) : (bashRenderY + bobY);
        float sx = lerpf(1.0f, hero_.scaleX, 0.22f);
        float sy = lerpf(1.0f, hero_.scaleY, 0.22f);
        float hemSway = (!poseOverridden && hero_.anim.currentClip() == YimuClipId::Idle)
                      ? (std::sin(gTime * 3.2f) * 0.78f + std::sin(gTime * 7.52f + 1.1f) * 0.28f) * 1.8f
                      : 0.0f;
        renderer_.drawYimuFrame(frameIdx, renderX, anchorY, 76.0f, (renderFacing > 0),
                                alignFeet, sx, sy, drawRot, {1.0f, 1.0f, 1.0f, hurtAlpha}, hurtW, hemSway);
    } else {
        renderer_.drawCircle(hero_.pos.x, hero_.pos.y, 11.0f, {0.88f, 1.0f, 0.97f, hurtAlpha}, false);
    }

    if (hero_.slashActive) {
        float u = clampf(hero_.slash.timer / std::max(0.01f, hero_.slash.duration), 0.0f, 1.0f);
        int sDir = (hero_.slash.dirX != 0) ? hero_.slash.dirX : hero_.facing;
        if (renderer_.hasYimuVfx()) {
            int palMode = static_cast<int>(pd_.curStyle);
            float a = clampf(u * 2.35f, 0.0f, 1.0f);
            float crestScale = (pd_.curStyle == StyleId::Aegis) ? 1.06f : ((pd_.curStyle == StyleId::Astral) ? 1.03f : 1.00f);
            float grow = lerpf(1.10f, 0.88f, u) * crestScale;
            Color baseTint{1.0f, 1.0f, 1.0f, a};
            Color bloomTint{1.0f, 1.0f, 1.0f, a * 0.46f};
            if (hero_.slash.lunge) {
                float w = hero_.slash.radius * 2.15f * grow;
                float h = (w / getYimuVfxRect(YimuVfxId::SlashThrust).aspect) * 1.15f;
                Vec2 c = hero_.pos + Vec2{sDir * (hero_.slash.radius * 0.62f), -2.0f};
                renderer_.drawYimuVfx(YimuVfxId::SlashThrust, c.x, c.y, w, h, (sDir < 0), false, 0.0f, baseTint, false, palMode);
                renderer_.drawYimuVfx(YimuVfxId::SlashThrust, c.x, c.y, w * 1.06f, h * 1.12f, (sDir < 0), false, 0.0f, bloomTint, true, palMode);
            } else if (hero_.slash.dirY != 0) {
                float h = hero_.slash.radius * 1.92f * grow;
                float w = hero_.slash.radius * 1.42f * grow;
                Vec2 c = hero_.pos + Vec2{0.0f, hero_.slash.dirY * (hero_.slash.radius * 0.50f)};
                bool flipY = (hero_.slash.dirY < 0);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcVert, c.x, c.y, w, h, (sDir < 0), flipY, 0.0f, baseTint, false, palMode);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcVert, c.x, c.y, w * 1.05f, h * 1.05f, (sDir < 0), flipY, 0.0f, bloomTint, true, palMode);
            } else {
                YimuVfxId vid = hero_.slash.heavy ? YimuVfxId::SlashArcHeavy : YimuVfxId::SlashArcSide;
                float w = hero_.slash.radius * (hero_.slash.heavy ? 1.98f : 1.76f) * grow;
                float h = (w / getYimuVfxRect(vid).aspect) * 1.04f;
                Vec2 c = hero_.pos + Vec2{sDir * (hero_.slash.radius * 0.42f), -4.0f};
                bool flipX = (sDir < 0);
                bool flipY = (hero_.slash.comboStep % 2 == 1);
                renderer_.drawYimuVfx(vid, c.x, c.y, w, h, flipX, flipY, 0.0f, baseTint, false, palMode);
                renderer_.drawYimuVfx(vid, c.x, c.y, w * 1.05f, h * 1.06f, flipX, flipY, 0.0f, bloomTint, true, palMode);
            }
        } else if (hero_.slash.lunge) {
            Vec2 start = hero_.pos + Vec2{hero_.facing * 6.0f, -2.0f}, tip = hero_.pos + Vec2{hero_.facing * (hero_.slash.radius * 1.25f), -2.0f};
            renderer_.drawLine(start, tip, 14.0f * u, {0.35f, 1.0f, 0.94f, u * 0.9f}, true);
            renderer_.drawLine(start, tip, 6.0f * u, {1.0f, 0.98f, 0.85f, u}, true);
        } else {
            Color coreC = hero_.slash.heavy ? Color{1.0f, 0.96f, 0.72f, u} : Color{0.92f, 1.0f, 1.0f, u};
            Color glowC = hero_.slash.heavy ? Color{1.0f, 0.72f, 0.25f, u * 0.95f} : Color{0.25f, 0.98f, 0.90f, u * 0.95f};
            renderer_.drawSlashArc(hero_.pos + hero_.slash.offset * 0.35f, hero_.slash.radius * (1.12f - 0.18f * u),
                                   hero_.slash.angle, hero_.slash.heavy ? 2.55f : 2.15f, hero_.slash.heavy ? 16.0f : 12.0f, coreC, glowC);
        }
    }
}

// ============================================================================
// AEGIS CREST (玄罡灵印) V2 — AUTHENTIC NINE SOLS (九日) TAOPUNK VFX
// Obsidian Ink · Fluorescent Jade Qi · Vermilion Seal · Gold Trim + 2f Impact Flash
// ============================================================================

void Game::renderAegisBackVfx() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;
    const auto& av = sk.aegisVfx;
    const float rs = pd_.skillRangeScale();

    // 1. Vajra Aegis back layer orbiting obsidian-gold plates + Bagua base dial
    if (sk.vajraShieldTimer > 0.0f) {
        float px = hero_.pos.x, py = hero_.pos.y;
        float formU = aegis_vfx::easeOutExpo(clampf(av.vajraCastAge / 0.24f, 0.0f, 1.0f));
        float rx = lerpf(78.0f, 34.0f, formU);
        float ry = lerpf(62.0f, 11.0f, formU);
        float breathe = 0.78f + 0.22f * std::sin(gTime * 6.0f);
        renderer_.drawSoftGlow(px, py, 64.0f, aegis_vfx::kJadeQi.withAlpha(0.22f * breathe));
        renderer_.drawPolyOutline(px, py, rx * 0.96f, rx * 0.96f, 8, gTime * 0.65f, 1.5f, aegis_vfx::kJadeQi.withAlpha(0.32f), true);
        aegis_vfx::drawBaguaTicks(renderer_, px, py, rx + 6.0f, rx + 12.0f, -gTime * 0.8f, aegis_vfx::kGoldTrim.withAlpha(0.34f), 1.3f, true);
        for (int i = 0; i < 8; ++i) {
            float ang = gTime * 2.1f + static_cast<float>(i) * (kTwoPi / 8.0f);
            float s = std::sin(ang);
            if (s >= 0.0f) continue; // back half only
            float scale = 0.78f + 0.28f * ((s + 1.0f) * 0.5f);
            float x = px + std::cos(ang) * rx;
            float y = py + s * ry + std::sin(gTime * 4.0f + static_cast<float>(i)) * 3.5f;
            aegis_vfx::drawVajraArmorPlate(renderer_, x, y, 10.5f * scale, 21.0f * scale, i, 0.54f, true, false);
        }
    }

    // 2. Unbounded Counter dark obsidian halo backing the emerald-jade dome
    if (av.unboundedTimer > 0.0f) {
        float age = 0.56f - av.unboundedTimer;
        float u = clampf(age / 0.56f, 0.0f, 1.0f), a = 1.0f - u;
        float r = lerpf(24.0f, 145.0f * rs, aegis_vfx::easeOutExpo(u));
        aegis_vfx::drawRingPx(renderer_, av.unboundedPos.x, av.unboundedPos.y, r + 4.0f, 14.0f * a, aegis_vfx::kInkBlack.withAlpha(0.82f * a), false);
        renderer_.drawSoftGlow(av.unboundedPos.x, av.unboundedPos.y, r * 1.42f, aegis_vfx::kJadeQi.withAlpha(0.34f * a));
        renderer_.drawSoftGlow(av.unboundedPos.x, av.unboundedPos.y, r * 0.90f, aegis_vfx::kVermilion.withAlpha(0.18f * a));
        if (renderer_.hasYimuVfx()) {
            float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::VineFlameRing).aspect);
            float d = r * 2.15f;
            renderer_.drawYimuVfx(YimuVfxId::VineFlameRing, av.unboundedPos.x, av.unboundedPos.y, d * asp, d,
                                  false, false, age * 3.4f, {0.48f, 1.0f, 0.82f, 0.82f * a}, true, 0);
        }
    }

    // 3. Air Lumen Slam impact shock pillar & glowing cinnabar floor fissures
    if (av.slamAirImpactTimer > 0.0f) {
        float age = 0.56f - av.slamAirImpactTimer;
        float u = clampf(age / 0.56f, 0.0f, 1.0f), a = 1.0f - u;
        float ix = av.slamAirImpactPos.x, fy = av.slamAirImpactPos.y;
        float colW = lerpf(92.0f, 20.0f, aegis_vfx::easeOutCubic(u)) * rs;
        renderer_.drawRectGradV(ix - colW * 0.5f, fy - 196.0f, colW, 196.0f,
                                aegis_vfx::kVermilion.withAlpha(0.0f), aegis_vfx::kJadeQi.withAlpha(0.62f * a), true);
        float spread = aegis_vfx::easeOutCubic(std::min(1.0f, age / 0.14f));
        for (int k = -3; k <= 3; ++k) {
            if (k == 0) continue;
            float x1 = ix + static_cast<float>(k) * 14.0f;
            float x2 = ix + static_cast<float>(k) * 34.0f * spread;
            renderer_.drawLine({x1, fy + 1.0f}, {(x1 + x2) * 0.5f, fy + 6.0f}, 2.8f * a + 0.5f, aegis_vfx::kVermilion.withAlpha(0.96f * a), true);
            renderer_.drawLine({(x1 + x2) * 0.5f, fy + 6.0f}, {x2, fy + 1.0f}, 2.4f * a + 0.4f, aegis_vfx::kGoldTrim.withAlpha(0.88f * a), true);
        }
    }
}

void Game::renderAegisFrontVfx() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;
    const auto& av = sk.aegisVfx;
    const float rs = pd_.skillRangeScale();

    // 0. Cleared enemy projectile jade-diamond shatters (Unbounded / Vajra break)
    for (const auto& cp : av.clearedProjs) {
        float age = 0.34f - cp.timer;
        float u = clampf(age / 0.34f, 0.0f, 1.0f), a = 1.0f - u;
        float rr = 6.0f + 26.0f * aegis_vfx::easeOutCubic(u);
        renderer_.drawPolyOutline(cp.pos.x, cp.pos.y, rr, rr, 8, kPi * 0.25f + age * 2.0f, 2.2f * a, aegis_vfx::kJadeBright.withAlpha(a), true);
        aegis_vfx::drawStar4(renderer_, cp.pos.x, cp.pos.y, 18.0f * a + 3.0f, aegis_vfx::kIvoryHot.withAlpha(a), age * 8.0f, true);
        aegis_vfx::drawInkSplatter(renderer_, cp.pos.x, cp.pos.y, 26.0f, 6, static_cast<int>(cp.pos.x * 3.0f), aegis_vfx::kVermilion.withAlpha(0.85f * a), u, false);
    }

    // 1. Tai-Chi Parry (玄罡弹反): crisp jade-white directional arc + Bagua ticks + deflect cross
    if (sk.parryWindow > 0.0f) {
        float px = hero_.pos.x, py = hero_.pos.y;
        float u = clampf(1.0f - sk.parryWindow / 0.28f, 0.0f, 1.0f);
        float pop = aegis_vfx::easeOutExpo(std::min(1.0f, u * 6.0f));
        float r = lerpf(20.0f, 36.0f, pop);
        float fAng = (hero_.facing > 0) ? 0.0f : kPi;
        renderer_.drawSoftGlow(px, py, 68.0f, aegis_vfx::kJadeQi.withAlpha(0.32f));
        aegis_vfx::drawInkBrushArc(renderer_, px, py, r + 3.0f, fAng - kPi * 0.56f, fAng + kPi * 0.56f, 7.5f, aegis_vfx::kInkBlack.withAlpha(0.80f), false);
        aegis_vfx::drawInkBrushArc(renderer_, px, py, r + 2.0f, fAng - kPi * 0.52f, fAng + kPi * 0.52f, 4.4f, aegis_vfx::kJadeBright.withAlpha(0.98f), true);
        aegis_vfx::drawBaguaTicks(renderer_, px, py, r + 7.0f, r + 13.0f, gTime * 2.4f, aegis_vfx::kGoldTrim.withAlpha(0.72f), 1.5f, true);
        aegis_vfx::drawTaiChiSeal(renderer_, px, py, r * 0.82f, -gTime * 5.0f, 0.76f, 0.0f, true);
    }
    if (av.parrySuccessTimer > 0.0f) {
        float age = 0.48f - av.parrySuccessTimer;
        float u = clampf(age / 0.48f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 16.0f);
        float px = av.parrySuccessPos.x, py = av.parrySuccessPos.y;
        float fs = static_cast<float>(hero_.facing);
        float fAng = (hero_.facing > 0) ? 0.0f : kPi;
        renderer_.drawSoftGlow(px + fs * 8.0f, py, 128.0f * (0.65f + 0.55f * aegis_vfx::easeOutCubic(u)), aegis_vfx::kJadeBright.withAlpha(0.55f * a));
        aegis_vfx::drawInkBrushArc(renderer_, px, py, lerpf(26.0f, 98.0f, aegis_vfx::easeOutExpo(u)), fAng - kPi * 0.72f, fAng + kPi * 0.72f, 12.0f * a + 2.0f, aegis_vfx::kInkBlack.withAlpha(0.82f * a), false);
        aegis_vfx::drawTaiChiSeal(renderer_, px, py, lerpf(28.0f, 92.0f, aegis_vfx::easeOutExpo(u)), -age * 4.8f, a * 0.95f, flash, true);
        aegis_vfx::drawBaguaTicks(renderer_, px, py, lerpf(40.0f, 108.0f, aegis_vfx::easeOutCubic(u)), lerpf(48.0f, 120.0f, aegis_vfx::easeOutCubic(u)), age * 3.0f, aegis_vfx::kJadeBright.withAlpha(0.90f * a), 2.0f, true);
        // Razor-sharp horizontal/cross white-gold-jade deflect lines
        float crossL = lerpf(28.0f, 118.0f, aegis_vfx::easeOutExpo(std::min(1.0f, age / 0.12f))) * (1.0f - u * 0.25f);
        float cw = 5.4f * flash + 1.4f;
        Vec2 cx0{px + fs * 10.0f, py};
        renderer_.drawLine(cx0 + Vec2{-crossL, -crossL * 0.08f}, cx0 + Vec2{crossL * 1.15f, crossL * 0.08f}, cw, aegis_vfx::kIvoryHot.withAlpha(a), true);
        renderer_.drawLine(cx0 + Vec2{-crossL * 0.28f, crossL * 0.78f}, cx0 + Vec2{crossL * 0.28f, -crossL * 0.78f}, cw * 0.85f, aegis_vfx::kIvoryHot.withAlpha(a), true);
        aegis_vfx::drawInkSplatter(renderer_, px + fs * 14.0f, py, 96.0f, 12, 701, aegis_vfx::kGoldTrim.withAlpha(a), u, true);
        if (renderer_.hasYimuVfx()) {
            float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcSide).aspect);
            float w = 120.0f * (0.8f + 0.4f * aegis_vfx::easeOutCubic(u));
            renderer_.drawYimuVfx(YimuVfxId::SlashArcSide, px + fs * 26.0f, py - 2.0f, w, w / asp, hero_.facing < 0, false, 0.0f, {0.50f, 1.0f, 0.84f, 0.92f * a}, true, 0);
        }
        aegis_vfx::drawStar4(renderer_, px + fs * 12.0f, py, 38.0f * flash + 6.0f, aegis_vfx::kIvoryHot.withAlpha(a), kPi * 0.25f + age * 2.0f, true);
    }

    // 2. Talisman Blast (萤火贴符): vermilion Fu paper + 3 emerald Qi pips + "破" ink splatter detonation
    if (sk.talisman.active) {
        Vec2 tp = sk.talisman.pos;
        float prog = clampf(1.0f - sk.talisman.timer / std::max(0.01f, sk.talisman.maxTimer), 0.0f, 1.0f);
        float pulse = 0.5f + 0.5f * std::sin(gTime * (12.0f + prog * 30.0f));
        if (av.talismanStickAge < 0.20f) {
            float ta = 1.0f - av.talismanStickAge / 0.20f;
            drawQuadCurve(renderer_, av.talismanHandPos,
                          {(av.talismanHandPos.x + tp.x) * 0.5f, av.talismanHandPos.y - 22.0f},
                          tp, 2.8f * ta + 0.8f, aegis_vfx::kJadeQi.withAlpha(0.82f * ta), true);
        }
        Color glowC{lerpf(0.32f, 1.0f, prog), lerpf(1.0f, 0.22f, prog), lerpf(0.76f, 0.18f, prog), lerpf(0.30f, 0.78f, prog)};
        renderer_.drawSoftGlow(tp.x, tp.y, lerpf(40.0f, 82.0f, prog), glowC);
        float ringR = lerpf(46.0f, 20.0f, prog);
        aegis_vfx::drawInkBrushArc(renderer_, tp.x, tp.y, ringR, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * (1.0f - prog),
                                   3.4f + pulse * 1.4f, {1.0f, lerpf(0.84f, 0.20f, prog), 0.20f, 0.96f}, true, 20);
        // 3 classic Nine Sols emerald-jade Qi charge pips
        for (int i = 0; i < 3; ++i) {
            float ang = gTime * (6.0f + prog * 6.5f) + static_cast<float>(i) * (kTwoPi / 3.0f);
            float er = ringR + 9.0f;
            float ex = tp.x + std::cos(ang) * er, ey = tp.y + std::sin(ang) * er * 0.76f;
            renderer_.drawCircle(ex, ey, 5.2f, Color{0.03f, 0.08f, 0.06f, 0.95f}, false);
            renderer_.drawCircle(ex, ey, 3.6f + pulse * 0.9f, aegis_vfx::kJadeQi.withAlpha(0.98f), true);
        }
        float sway = std::sin(gTime * 14.0f) * (0.08f + prog * 0.12f) - 0.05f;
        float sc = lerpf(1.36f, 1.0f, aegis_vfx::easeOutExpo(std::min(1.0f, av.talismanStickAge / 0.08f))) * (1.0f + prog * 0.18f * pulse);
        aegis_vfx::drawTalismanPaper(renderer_, tp.x, tp.y - 2.0f, 20.0f * sc, 38.0f * sc, sway, 1.0f, prog, true);
    }
    if (av.talismanDetTimer > 0.0f) {
        float age = 0.56f - av.talismanDetTimer;
        float u = clampf(age / 0.56f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 14.0f);
        float bx = av.talismanDetPos.x, by = av.talismanDetPos.y;
        renderer_.drawSoftGlow(bx, by, 152.0f * rs * (0.65f + 0.45f * aegis_vfx::easeOutCubic(u)), aegis_vfx::kVermilion.withAlpha(0.56f * a));
        aegis_vfx::drawInkSplatter(renderer_, bx, by, 128.0f * rs, 18, 907, aegis_vfx::kInkBlack.withAlpha(0.88f * a), u, false);
        aegis_vfx::drawInkSplatter(renderer_, bx, by, 118.0f * rs, 16, 919, aegis_vfx::kVermilion.withAlpha(0.95f * a), u, true);
        if (renderer_.hasYimuVfx()) {
            float vasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::VineFlameRing).aspect);
            float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
            float tasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashThrust).aspect);
            float ringD = 216.0f * rs * aegis_vfx::easeOutCubic(std::min(1.0f, age / 0.15f)) * (0.95f + 0.12f * u);
            renderer_.drawYimuVfx(YimuVfxId::VineFlameRing, bx, by, ringD, ringD / vasp, false, false, age * 3.8f, {1.0f, 0.34f, 0.24f, 0.92f * a}, true, 0);
            float fw = 146.0f * rs * (0.78f + 0.44f * aegis_vfx::easeOutCubic(u));
            renderer_.drawYimuVfx(YimuVfxId::FlameExplosion, bx, by, fw, fw / fasp, false, false, -0.2f, {1.0f, 0.82f, 0.44f, clampf(a * 1.4f, 0.0f, 1.0f)}, false, 0);
            float tw = 186.0f * rs * aegis_vfx::easeOutExpo(std::min(1.0f, age / 0.09f));
            renderer_.drawYimuVfx(YimuVfxId::SlashThrust, bx, by, tw, tw / tasp, false, false, 0.0f, {0.48f, 1.0f, 0.82f, 0.90f * a}, true, 0);
        }
        aegis_vfx::drawBaguaTicks(renderer_, bx, by, lerpf(36.0f, 98.0f * rs, aegis_vfx::easeOutCubic(u)), lerpf(46.0f, 114.0f * rs, aegis_vfx::easeOutCubic(u)), -age * 2.5f, aegis_vfx::kJadeBright.withAlpha(0.86f * a), 2.2f, true);
        if (age < 0.28f) {
            float sa = clampf(1.0f - age / 0.28f, 0.0f, 1.0f);
            float sz = lerpf(32.0f, 44.0f, aegis_vfx::easeOutExpo(age / 0.09f));
            aegis_vfx::drawPoSealStamp(renderer_, bx, by - 22.0f - age * 40.0f, sz, sa, -0.10f, true);
        }
        aegis_vfx::drawStar4(renderer_, bx, by, 48.0f * flash + 8.0f, aegis_vfx::kIvoryHot.withAlpha(a), age * 3.0f, true);
        // Burnt red-gold Fu paper scraps fluttering away
        for (int i = 0; i < 8; ++i) {
            float ang = (static_cast<float>(i) / 8.0f) * kTwoPi + aegis_vfx::detRand(i * 19) * 0.4f;
            float spd = 128.0f + aegis_vfx::detRand(i * 23) * 165.0f;
            float sx = bx + std::cos(ang) * spd * age;
            float sy = by + std::sin(ang) * spd * age * 0.72f + 175.0f * age * age;
            Color sc = (i % 2 == 0) ? aegis_vfx::kVermilion.withAlpha(0.94f * a) : aegis_vfx::kGoldTrim.withAlpha(0.94f * a);
            renderer_.drawRotatedRect(sx, sy, 8.0f, 12.0f, ang + age * ((i % 2) ? 7.0f : -6.0f), sc, i % 2 != 0);
        }
    }

    // 3. Lumen Slam (裂辉重击): ground cleave + pillar / air comet sheath + octagonal crater
    if (av.slamGroundTimer > 0.0f) {
        float age = 0.48f - av.slamGroundTimer;
        float u = clampf(age / 0.48f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 16.0f);
        float bx = av.slamGroundPos.x, by = av.slamGroundPos.y;
        float fy = by + HeroState::kHeight * 0.5f;
        float fAng = (hero_.facing > 0) ? 0.0f : kPi;
        aegis_vfx::drawInkBrushArc(renderer_, bx - static_cast<float>(hero_.facing) * 16.0f, by, 68.0f, fAng - kPi * 0.42f, fAng + kPi * 0.42f, 16.0f * a, aegis_vfx::kInkBlack.withAlpha(0.86f * a), false);
        if (renderer_.hasYimuVfx()) {
            float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
            float fw = 108.0f * rs * (0.76f + 0.42f * aegis_vfx::easeOutCubic(u));
            renderer_.drawYimuVfx(YimuVfxId::FlameExplosion, bx, by, fw, fw / fasp, hero_.facing < 0, false, 0.0f, {1.0f, 0.44f, 0.30f, clampf(a * 1.4f, 0.0f, 1.0f)}, false, 0);
        }
        aegis_vfx::drawInkSplatter(renderer_, bx, by, 92.0f * rs, 12, 311, aegis_vfx::kVermilion.withAlpha(a), u, true);
        float pw = 32.0f * a + 4.0f;
        renderer_.drawRectGradV(bx - pw * 0.5f, fy - 122.0f, pw, 122.0f,
                                aegis_vfx::kGoldTrim.withAlpha(0.0f), aegis_vfx::kJadeQi.withAlpha(0.68f * a), true);
        renderer_.drawPolyOutline(bx, fy - 2.0f, lerpf(18.0f, 82.0f * rs, aegis_vfx::easeOutExpo(u)), lerpf(4.0f, 17.0f, aegis_vfx::easeOutCubic(u)), 8, 0.0f, 2.8f * a + 0.8f, aegis_vfx::kGoldTrim.withAlpha(a), true);
        for (float s : {-1.0f, 1.0f}) {
            renderer_.drawLine({bx + s * 6.0f, fy}, {bx + s * 32.0f, fy - 4.0f}, 2.4f * a, aegis_vfx::kVermilion.withAlpha(0.96f * a), true);
            renderer_.drawLine({bx + s * 32.0f, fy - 4.0f}, {bx + s * 58.0f, fy}, 2.0f * a, aegis_vfx::kGoldTrim.withAlpha(0.90f * a), true);
        }
        aegis_vfx::drawStar4(renderer_, bx, by, 30.0f * flash + 4.0f, aegis_vfx::kIvoryHot.withAlpha(a), 0.0f, true);
    }
    if (hero_.state == HeroStateId::Slam) {
        if (hero_.slamWindup > 0.0f) {
            float wu = clampf(1.0f - hero_.slamWindup / 0.095f, 0.0f, 1.0f);
            renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 58.0f, aegis_vfx::kJadeQi.withAlpha(0.42f));
            renderer_.drawPolyOutline(hero_.pos.x, hero_.pos.y, lerpf(58.0f, 22.0f, wu), lerpf(58.0f, 22.0f, wu), 8, wu * 1.4f, 2.6f, aegis_vfx::kGoldTrim.withAlpha(0.96f), true);
            aegis_vfx::drawBaguaTicks(renderer_, hero_.pos.x, hero_.pos.y, 26.0f, 35.0f, -wu * 3.0f, aegis_vfx::kJadeQi.withAlpha(0.90f), 1.7f, true);
        } else {
            float px = hero_.pos.x, py = hero_.pos.y;
            renderer_.drawQuadGradV({px - 8.0f, py - 100.0f}, {px + 8.0f, py - 100.0f},
                                    {px + 26.0f, py + 12.0f}, {px - 26.0f, py + 12.0f},
                                    aegis_vfx::kInkBlack.withAlpha(0.0f), aegis_vfx::kInkBlack.withAlpha(0.76f), false);
            renderer_.drawQuadGradV({px - 5.0f, py - 98.0f}, {px + 5.0f, py - 98.0f},
                                    {px + 20.0f, py + 12.0f}, {px - 20.0f, py + 12.0f},
                                    aegis_vfx::kVermilion.withAlpha(0.0f), aegis_vfx::kIvoryHot.withAlpha(0.96f), true);
            for (float s : {-18.0f, 18.0f}) {
                renderer_.drawLine({px + s, py + 8.0f}, {px + s * 0.6f, py - 60.0f}, 2.0f, aegis_vfx::kJadeQi.withAlpha(0.88f), true);
            }
            if (renderer_.hasYimuVfx()) {
                float vasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcVert).aspect);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcVert, px, py + 10.0f, 62.0f, 62.0f / vasp, false, true, 0.0f, {1.0f, 0.75f, 0.40f, 0.92f}, true, 0);
            }
        }
    }
    if (av.slamAirImpactTimer > 0.0f) {
        float age = 0.56f - av.slamAirImpactTimer;
        float u = clampf(age / 0.56f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 13.0f);
        float ix = av.slamAirImpactPos.x, fy = av.slamAirImpactPos.y;
        renderer_.drawSoftGlow(ix, fy - 12.0f, 168.0f * rs * aegis_vfx::easeOutCubic(std::min(1.0f, u * 1.4f)), aegis_vfx::kVermilion.withAlpha(0.48f * a));
        aegis_vfx::drawInkSplatter(renderer_, ix, fy - 12.0f, 134.0f * rs, 16, 409, aegis_vfx::kInkBlack.withAlpha(0.86f * a), u, false);
        if (renderer_.hasYimuVfx()) {
            float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
            float fw = 152.0f * rs * (0.70f + 0.45f * aegis_vfx::easeOutCubic(u));
            renderer_.drawYimuVfx(YimuVfxId::FlameExplosion, ix, fy - 22.0f, fw, fw / fasp, false, false, 0.0f, {1.0f, 0.75f, 0.40f, clampf(a * 1.4f, 0.0f, 1.0f)}, false, 0);
            float sasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcSide).aspect);
            for (float s : {-1.0f, 1.0f}) {
                float dx = s * lerpf(20.0f, 114.0f * rs, aegis_vfx::easeOutCubic(u));
                float sw = 76.0f * (0.8f + 0.4f * u);
                renderer_.drawYimuVfx(YimuVfxId::SlashArcSide, ix + dx, fy - 18.0f, sw, sw / sasp, s < 0.0f, false, s * -0.18f, {1.0f, 0.88f, 0.50f, 0.92f * a}, true, 0);
            }
        }
        renderer_.drawPolyOutline(ix, fy - 4.0f, lerpf(24.0f, 145.0f * rs, aegis_vfx::easeOutExpo(u)), lerpf(10.0f, 42.0f, aegis_vfx::easeOutCubic(u)), 8, 0.0f, 4.2f * a + 1.0f, aegis_vfx::kJadeBright.withAlpha(a), true);
        aegis_vfx::drawStar4(renderer_, ix, fy - 8.0f, 46.0f * flash + 8.0f, aegis_vfx::kIvoryHot.withAlpha(a), 0.0f, true);
    }

    // 4. Unbounded Counter (无量破煞): front Bagua dome + 8 rotating jade/gold crescent blades
    if (av.unboundedTimer > 0.0f) {
        float age = 0.56f - av.unboundedTimer;
        float u = clampf(age / 0.56f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 13.0f);
        float px = av.unboundedPos.x, py = av.unboundedPos.y;
        float r = lerpf(24.0f, 145.0f * rs, aegis_vfx::easeOutExpo(u));
        aegis_vfx::drawInkSplatter(renderer_, px, py, r * 1.08f, 16, 613, aegis_vfx::kVermilion.withAlpha(0.88f * a), u, true);
        aegis_vfx::drawTaiChiSeal(renderer_, px, py, r * 0.68f, -age * 4.2f, a * 0.96f, flash, true);
        aegis_vfx::drawBaguaTicks(renderer_, px, py, r * 0.80f, r * 0.95f, age * 2.6f, aegis_vfx::kGoldTrim.withAlpha(0.92f * a), 2.5f, true);
        aegis_vfx::drawRingPx(renderer_, px, py, r, 5.2f * a + 1.2f, aegis_vfx::kJadeBright.withAlpha(a), true);
        aegis_vfx::drawRingPx(renderer_, px, py, r * 0.92f, 2.2f * a, aegis_vfx::kVermilion.withAlpha(0.86f * a), true);
        if (renderer_.hasYimuVfx()) {
            float sasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcSide).aspect);
            for (int i = 0; i < 8; ++i) {
                float ang = static_cast<float>(i) * (kTwoPi / 8.0f) + age * 1.8f;
                float bx = px + std::cos(ang) * r * 0.88f, by = py + std::sin(ang) * r * 0.88f;
                float w = 78.0f * (0.7f + 0.5f * u);
                Color tc = (i % 2) ? Color{0.50f, 1.0f, 0.84f, 0.88f * a} : Color{1.0f, 0.85f, 0.46f, 0.88f * a};
                renderer_.drawYimuVfx(YimuVfxId::SlashArcSide, bx, by, w, w / sasp, false, false, ang + kPi * 0.5f, tc, true, 0);
            }
        }
        aegis_vfx::drawStar4(renderer_, px, py, 54.0f * flash + 6.0f, aegis_vfx::kIvoryHot.withAlpha(a), kPi * 0.25f + age, true);
    }

    // 5. Vajra Aegis (金刚罡盾): front armor plates + shattering break nova
    if (sk.vajraShieldTimer > 0.0f) {
        float px = hero_.pos.x, py = hero_.pos.y;
        float formU = aegis_vfx::easeOutExpo(clampf(av.vajraCastAge / 0.24f, 0.0f, 1.0f));
        float rx = lerpf(78.0f, 34.0f, formU);
        float ry = lerpf(62.0f, 11.0f, formU);
        for (int i = 0; i < 8; ++i) {
            float ang = gTime * 2.1f + static_cast<float>(i) * (kTwoPi / 8.0f);
            float s = std::sin(ang);
            if (s < 0.0f) continue; // front half only
            float scale = 0.78f + 0.28f * ((s + 1.0f) * 0.5f);
            float x = px + std::cos(ang) * rx;
            float y = py + s * ry + std::sin(gTime * 4.0f + static_cast<float>(i)) * 3.5f;
            // Glow rim/strip stays crisp in front of hero sprite without blotting out Yimu
            aegis_vfx::drawVajraArmorPlate(renderer_, x, y, 10.5f * scale, 21.0f * scale, i, 0.95f, false, true);
        }
        aegis_vfx::drawRingPx(renderer_, px, py, 35.0f, 1.4f, aegis_vfx::kJadeQi.withAlpha(0.28f), true);
    }
    if (av.vajraBreakTimer > 0.0f) {
        float age = 0.55f - av.vajraBreakTimer;
        float u = clampf(age / 0.55f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 14.0f);
        float bx = av.vajraBreakPos.x, by = av.vajraBreakPos.y;
        renderer_.drawSoftGlow(bx, by, 155.0f * rs * aegis_vfx::easeOutCubic(std::min(1.0f, u * 1.4f)), aegis_vfx::kJadeBright.withAlpha(0.48f * a));
        float rOuter = lerpf(28.0f, 148.0f * rs, aegis_vfx::easeOutExpo(u));
        float rInner = lerpf(22.0f, 128.0f * rs, aegis_vfx::easeOutExpo(u));
        renderer_.drawPolyOutline(bx, by, rOuter, rOuter, 8, kPi / 8.0f + age * 0.6f, 4.8f * a + 1.0f, aegis_vfx::kGoldTrim.withAlpha(a), true);
        renderer_.drawPolyOutline(bx, by, rInner, rInner, 8, -age * 0.5f, 2.2f * a, aegis_vfx::kJadeBright.withAlpha(0.90f * a), true);
        aegis_vfx::drawBaguaTicks(renderer_, bx, by, lerpf(32.0f, 118.0f * rs, aegis_vfx::easeOutCubic(u)), lerpf(40.0f, 130.0f * rs, aegis_vfx::easeOutCubic(u)), -age * 2.2f, aegis_vfx::kVermilion.withAlpha(0.86f * a), 2.0f, true);
        aegis_vfx::drawStar4(renderer_, bx, by, 56.0f * flash + 6.0f, aegis_vfx::kIvoryHot.withAlpha(a), 0.0f, true);
        for (int i = 0; i < 8; ++i) {
            float ang = static_cast<float>(i) * (kTwoPi / 8.0f) + 0.2f;
            float rr = 32.0f + aegis_vfx::easeOutExpo(u) * 142.0f * rs;
            float px = bx + std::cos(ang) * rr, py = by + std::sin(ang) * rr + 90.0f * age * age;
            Color pc = (i % 2) ? aegis_vfx::kGoldTrim.withAlpha(0.95f * a) : aegis_vfx::kJadeQi.withAlpha(0.95f * a);
            renderer_.drawRotatedRect(px, py, 10.0f, 20.0f, ang + age * 10.0f, pc, true);
        }
    }

    // 6. Mountain Breaker (太乙镇岳): jade-gold convergence + ink streaks + lacquered "镇" seal
    if (sk.mountainWindup > 0.0f) {
        float wu = clampf(1.0f - sk.mountainWindup / 0.12f, 0.0f, 1.0f);
        float fx = hero_.pos.x + static_cast<float>(hero_.facing) * 28.0f, fy = hero_.pos.y;
        renderer_.drawSoftGlow(fx, fy, 68.0f * wu + 18.0f, aegis_vfx::kJadeBright.withAlpha(0.52f));
        aegis_vfx::drawRingPx(renderer_, fx, fy, lerpf(80.0f, 18.0f, wu), 2.8f, aegis_vfx::kGoldTrim.withAlpha(0.96f), true);
        aegis_vfx::drawBaguaTicks(renderer_, fx, fy, lerpf(56.0f, 22.0f, wu), lerpf(66.0f, 30.0f, wu), -wu * 3.5f, aegis_vfx::kJadeBright.withAlpha(0.92f), 1.7f, true);
    }
    if (av.mountainLaunchTimer > 0.0f) {
        float age = 0.34f - av.mountainLaunchTimer;
        float u = clampf(age / 0.34f, 0.0f, 1.0f), a = 1.0f - u;
        float lx = av.mountainLaunchPos.x, ly = av.mountainLaunchPos.y;
        aegis_vfx::drawInkSplatter(renderer_, lx, ly, 118.0f * rs, 12, 811, aegis_vfx::kInkBlack.withAlpha(0.86f * a), u, false);
        if (renderer_.hasYimuVfx()) {
            float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
            float tasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashThrust).aspect);
            float fw = 142.0f * rs * (0.76f + 0.42f * aegis_vfx::easeOutCubic(u));
            renderer_.drawYimuVfx(YimuVfxId::FlameExplosion, lx, ly, fw, fw / fasp, hero_.facing < 0, false, 0.0f, {1.0f, 0.78f, 0.38f, clampf(a * 1.4f, 0.0f, 1.0f)}, false, 0);
            float tw = 174.0f * rs * aegis_vfx::easeOutExpo(std::min(1.0f, age / 0.08f));
            renderer_.drawYimuVfx(YimuVfxId::SlashThrust, lx + static_cast<float>(hero_.facing) * 28.0f, ly, tw, tw / tasp, hero_.facing < 0, false, 0.0f, {0.48f, 1.0f, 0.82f, 0.92f * a}, true, 0);
        }
    }
    if (sk.mountainSeal.active) {
        float u = clampf(sk.mountainSeal.timer / std::max(0.01f, sk.mountainSeal.maxTimer), 0.0f, 1.0f);
        float sz = lerpf(58.0f, 42.0f, u) * rs;
        float mx = sk.mountainSeal.pos.x, my = sk.mountainSeal.pos.y, dir = sk.mountainSeal.dir;
        renderer_.drawSoftGlow(mx, my, sz * 2.2f, aegis_vfx::kVermilion.withAlpha(0.42f * u));
        renderer_.drawSoftGlow(mx, my, sz * 1.6f, aegis_vfx::kJadeQi.withAlpha(0.32f * u));
        for (int k = -2; k <= 2; ++k) {
            float ly = my + static_cast<float>(k) * 14.0f;
            float len = 62.0f + static_cast<float>(2 - std::abs(k)) * 32.0f;
            renderer_.drawLine({mx - dir * len, ly}, {mx - dir * 10.0f, ly}, (k == 0 ? 7.5f : 4.2f), aegis_vfx::kInkBlack.withAlpha(0.78f * u), false);
            Color sc = (k == 0) ? aegis_vfx::kGoldTrim.withAlpha(0.90f * u) : aegis_vfx::kJadeBright.withAlpha(0.72f * u);
            renderer_.drawLine({mx - dir * len, ly}, {mx - dir * 8.0f, ly}, (k == 0 ? 3.8f : 2.0f), sc, true);
        }
        aegis_vfx::drawBaguaTicks(renderer_, mx, my, sz * 0.98f, sz * 1.15f, gTime * 4.5f, aegis_vfx::kJadeBright.withAlpha(0.85f * u), 1.8f, true);
        aegis_vfx::drawMountainSealStamp(renderer_, mx, my, sz, clampf(u * 1.5f, 0.0f, 1.0f), 0.0f, true);
    }
    if (av.mountainEndTimer > 0.0f) {
        float age = 0.30f - av.mountainEndTimer;
        float u = clampf(age / 0.30f, 0.0f, 1.0f), a = 1.0f - u;
        aegis_vfx::drawInkSplatter(renderer_, av.mountainEndPos.x, av.mountainEndPos.y, 92.0f * rs, 10, 829, aegis_vfx::kVermilion.withAlpha(a), u, true);
        float rr = lerpf(58.0f, 96.0f * rs, aegis_vfx::easeOutCubic(u));
        renderer_.drawPolyOutline(av.mountainEndPos.x, av.mountainEndPos.y, rr, rr, 8, kPi / 8.0f, 3.4f * a, aegis_vfx::kJadeBright.withAlpha(a), true);
    }
}

void Game::renderAegisImpactFlash() {
    const auto& av = combat_.skills.aegisVfx;
    if (av.impactTimer <= 0.0f || av.impactMaxTimer <= 0.001f) return;
    float strength = clampf(av.impactTimer / av.impactMaxTimer, 0.0f, 1.0f);
    if (strength <= 0.02f) return;

    // Screen-space 2-frame Nine Sols manga/ink impact flash!
    renderer_.drawRect(0.0f, 0.0f, kVirtualW, kVirtualH, av.impactTint.withAlpha(0.20f * strength), false);
    float fx = av.impactPos.x - camPos_.x;
    float fy = av.impactPos.y - camPos_.y;
    const float maxR = std::sqrt(kVirtualW * kVirtualW + kVirtualH * kVirtualH) * 0.85f;
    constexpr int kRays = 24;
    for (int i = 0; i < kRays; ++i) {
        float ang = (static_cast<float>(i) / static_cast<float>(kRays)) * kTwoPi + (aegis_vfx::detRand(i * 7) - 0.5f) * 0.14f;
        float r0 = lerpf(70.0f, 180.0f, aegis_vfx::detRand(i * 19));
        float lw = 1.2f + aegis_vfx::detRand(i * 29) * 3.8f;
        Vec2 p0{fx + std::cos(ang) * r0, fy + std::sin(ang) * r0};
        Vec2 p1{fx + std::cos(ang) * maxR, fy + std::sin(ang) * maxR};
        renderer_.drawLine(p0, p1, lw, aegis_vfx::kIvoryHot.withAlpha(0.68f * strength), false);
    }
}

} // namespace gd
