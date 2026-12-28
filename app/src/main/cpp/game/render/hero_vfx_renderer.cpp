#include "../../game.h"
#include <algorithm>
#include <cmath>

namespace gd {

namespace {

float silkEaseOut(float u) {
    u = clampf(u, 0.0f, 1.0f);
    float inv = 1.0f - u;
    return 1.0f - inv * inv * inv;
}

float silkDetRand(int seed) {
    float x = std::sin(static_cast<float>(seed) * 12.9898f + 78.233f) * 43758.5453f;
    return x - std::floor(x);
}

void drawPxRing(Renderer& r, float cx, float cy, float rad, float thickPx, const Color& c, bool glow) {
    if (rad <= 0.5f || c.a <= 0.002f || thickPx <= 0.05f) return;
    int segs = std::clamp(static_cast<int>(rad * 0.55f), 24, 64);
    r.drawArcLine({cx, cy}, rad, 0.0f, kTwoPi, segs, thickPx, c, glow);
}

void drawStar4Shape(Renderer& r, float x, float y, float rad, const Color& c, float rot, bool glow) {
    if (rad <= 0.3f || c.a <= 0.01f) return;
    Vec2 pts[8];
    for (int i = 0; i < 8; ++i) {
        float a = rot + static_cast<float>(i) * (kPi * 0.25f);
        float rr = (i % 2 == 0) ? rad : (rad * 0.32f);
        pts[i] = {x + std::cos(a) * rr, y + std::sin(a) * rr};
    }
    Vec2 center{x, y};
    for (int i = 0; i < 8; ++i) r.drawTriangle(center, pts[i], pts[(i + 1) % 8], c, glow);
}

void drawQuadCurve(Renderer& r, Vec2 a, Vec2 ctrl, Vec2 b, float thickPx, const Color& c, bool glow) {
    if (c.a <= 0.003f || thickPx <= 0.05f) return;
    Vec2 prev = a;
    for (int i = 1; i <= 8; ++i) {
        float t = static_cast<float>(i) / 8.0f;
        float u = 1.0f - t;
        Vec2 p{u * u * a.x + 2.0f * u * t * ctrl.x + t * t * b.x,
               u * u * a.y + 2.0f * u * t * ctrl.y + t * t * b.y};
        r.drawLine(prev, p, thickPx, c, glow);
        prev = p;
    }
}

void drawSagCord(Renderer& r, Vec2 a, Vec2 b, float sag, float thickPx, const Color& c, bool glow) {
    Vec2 ctrl{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f + sag};
    drawQuadCurve(r, a, ctrl, b, thickPx, c, glow);
}

void drawEllipseArcSegs(Renderer& r, float cx, float cy, float rx, float ry, float rot,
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

} // namespace

void Game::renderSpecialsAndButterfly() {
    if (ui_.mode != GameMode::Playing) return;
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;

    if (sk.parryWindow > 0.0f) {
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 64.0f, {1.0f, 0.86f, 0.35f, 0.65f});
        renderer_.drawRing(hero_.pos.x, hero_.pos.y, 34.0f, 0.22f, {1.0f, 0.92f, 0.48f, 1.0f}, true);
    }

    if (sk.talisman.active) {
        float u = 1.0f - clampf(sk.talisman.timer / sk.talisman.maxTimer, 0.0f, 1.0f);
        renderer_.drawSoftGlow(sk.talisman.pos.x, sk.talisman.pos.y, 48.0f + u * 26.0f, {1.0f, 0.78f, 0.22f, 0.80f});
        renderer_.drawRect(sk.talisman.pos.x - 6.f, sk.talisman.pos.y - 14.f, 12.f, 28.f, {1.0f, 0.88f, 0.36f, 1.0f}, true);
        renderer_.drawRing(sk.talisman.pos.x, sk.talisman.pos.y, lerpf(42.0f, 14.0f, u), 0.18f, {1.0f, 0.96f, 0.62f, 0.95f}, true);
    }

    renderSilkStormVfx();
    renderSilkCrossVfx();

    if (sk.sentryTimer > 0.0f) {
        renderer_.drawSoftGlow(sk.sentryPos.x, sk.sentryPos.y, 32.0f, {1.0f, 0.88f, 0.42f, 0.70f});
        renderer_.drawRing(sk.sentryPos.x, sk.sentryPos.y, 13.0f, 0.22f, {0.52f, 1.0f, 0.98f, 0.95f}, true);
        renderer_.drawCircle(sk.sentryPos.x, sk.sentryPos.y, 6.0f, {1.f, 0.98f, 0.85f, 1.f}, true);
    }

    renderSilkSnareVfx();
    if (sk.vajraShieldTimer > 0.0f) {
        float p = 0.75f + 0.25f * std::sin(gTime * 7.0f);
        renderer_.drawSoftGlow(hero_.pos.x, hero_.pos.y, 46.f, {1.0f, 0.84f, 0.30f, 0.42f * p});
        renderer_.drawPolyOutline(hero_.pos.x, hero_.pos.y, 28.f, 28.f, 8, gTime * 1.6f, 2.6f, {1.0f, 0.90f, 0.42f, 0.95f}, true);
    }
    if (sk.mountainSeal.active) {
        float u = clampf(sk.mountainSeal.timer / sk.mountainSeal.maxTimer, 0.0f, 1.0f);
        float sz = lerpf(62.0f, 34.0f, u) * pd_.skillRangeScale();
        renderer_.drawSoftGlow(sk.mountainSeal.pos.x, sk.mountainSeal.pos.y, sz * 1.9f, {1.0f, 0.80f, 0.24f, 0.85f * u});
        renderer_.drawPoly(sk.mountainSeal.pos.x, sk.mountainSeal.pos.y, sz, sz, 8, kPi / 8.0f, {1.0f, 0.86f, 0.34f, 0.42f * u}, true);
        renderer_.drawPolyOutline(sk.mountainSeal.pos.x, sk.mountainSeal.pos.y, sz, sz, 8, kPi / 8.0f, 5.0f * u, {1.0f, 0.96f, 0.72f, u}, true);
    }
    if (sk.blinkArrow.active) {
        Vec2 d = sk.blinkArrow.vel.normalized();
        Vec2 perp{-d.y, d.x};
        Vec2 tip = sk.blinkArrow.pos + d * 20.0f;
        Vec2 tail = sk.blinkArrow.pos - d * 20.0f;
        renderer_.drawSoftGlow(sk.blinkArrow.pos.x, sk.blinkArrow.pos.y, 34.f, {0.48f, 0.92f, 1.0f, 0.82f});
        renderer_.drawTriangle(tip, sk.blinkArrow.pos + perp * 7.f, sk.blinkArrow.pos - perp * 7.f, {0.92f, 1.0f, 1.0f, 1.0f}, true);
        renderer_.drawLine(tail, tip, 3.2f, {0.52f, 0.94f, 1.0f, 0.96f}, true);
        renderer_.drawRing(sk.blinkArrow.pos.x, sk.blinkArrow.pos.y, 15.f, 0.16f, {0.72f, 1.0f, 1.0f, 0.75f}, true);
    }
    for (const auto& sb : sk.starfallBeams) {
        if (!sb.struck) {
            renderer_.drawRing(sb.pos.x, sb.pos.y, 26.f, 0.16f, {1.0f, 0.88f, 0.42f, 0.65f}, true);
        } else {
            float u = clampf(sb.flash / 0.26f, 0.0f, 1.0f);
            renderer_.drawRectGradV(sb.pos.x - 22.f * u, sb.pos.y - 280.f, 44.f * u, 300.f,
                                    {0.52f, 0.92f, 1.0f, 0.0f}, {1.0f, 0.92f, 0.56f, 0.92f * u}, true);
            renderer_.drawLine({sb.pos.x, sb.pos.y - 280.f}, {sb.pos.x, sb.pos.y + 18.f}, 8.f * u, {1.f, 1.f, 1.f, u}, true);
        }
    }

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

    if (hero_.bash.aiming) {
        const auto& bash = hero_.bash;
        float pulse = 1.0f + 0.08f * std::sin(gTime * 20.0f);
        renderer_.drawSoftGlow(bash.anchorPos.x, bash.anchorPos.y, 68.0f * pulse, {0.32f, 1.0f, 0.95f, 0.72f});
        renderer_.drawRing(bash.anchorPos.x, bash.anchorPos.y, 34.0f * pulse, 0.18f, {0.48f, 1.0f, 0.96f, 1.0f}, true);
        Vec2 fwd{std::cos(bash.angle), std::sin(bash.angle)}, perp{-fwd.y, fwd.x};
        Vec2 tip = bash.anchorPos + fwd * 76.0f;
        renderer_.drawLine(bash.anchorPos + fwd * 18.0f, tip, 6.0f, {0.42f, 1.0f, 0.96f, 0.98f}, true);
        renderer_.drawTriangle(tip + fwd * 16.0f, tip - fwd * 4.0f + perp * 12.0f, tip - fwd * 4.0f - perp * 12.0f, {0.88f, 1.0f, 1.0f, 1.0f}, true);
        Vec2 revTip = bash.anchorPos - fwd * 54.0f;
        renderer_.drawLine(bash.anchorPos - fwd * 18.0f, revTip, 4.0f, {1.0f, 0.76f, 0.30f, 0.92f}, true);
        renderer_.drawTriangle(revTip - fwd * 12.0f, revTip + fwd * 3.0f + perp * 9.0f, revTip + fwd * 3.0f - perp * 9.0f, {1.0f, 0.85f, 0.42f, 0.95f}, true);
    } else if (pd_.curStyle == StyleId::Astral) {
        bool hasBash = false;
        for (int s = 0; s < 3; ++s) if (pd_.styleSlots[2][s] == SkillId::OriBash) hasBash = true;
        BashTargetKind k = BashTargetKind::None; int idx = -1; Vec2 pos{0.f, 0.f};
        if (hasBash && findNearestBashTarget(k, idx, pos)) {
            float p = 0.55f + 0.45f * std::sin(gTime * 10.0f);
            renderer_.drawRing(pos.x, pos.y, 20.0f + p * 4.0f, 0.14f, {0.38f, 1.0f, 0.96f, 0.65f * p}, true);
        }
    }

    if (hero_.butterfly.active) {
        const auto& bf = hero_.butterfly;
        Color tetherCol = lerpColor({0.32f, 0.96f, 0.92f, 0.38f}, {1.0f, 0.38f, 0.35f, 0.72f}, bf.warn);
        renderer_.drawLine(hero_.pos, bf.pos, 1.8f, tetherCol, true);
        if (bf.warn > 0.02f) {
            renderer_.drawRing(hero_.pos.x, hero_.pos.y, kButterflyMaxDist, 0.015f, tetherCol.withAlpha(0.32f * bf.warn), true);
        }
        renderer_.drawRing(hero_.pos.x, hero_.pos.y, 28.0f + std::sin(gTime * 6.f) * 3.f, 0.14f, {0.35f, 1.0f, 0.95f, 0.65f}, true);

        float flap = std::sin(gTime * 26.0f) * 7.5f;
        Vec2 bp = bf.pos;
        Color wingCol = lerpColor({0.38f, 1.0f, 0.96f, 0.95f}, {1.0f, 0.65f, 0.42f, 0.98f}, bf.warn);
        renderer_.drawSoftGlow(bp.x, bp.y, 58.0f, wingCol.withAlpha(0.65f));
        renderer_.drawTriangle(bp, {bp.x - 16.f, bp.y - 11.f + flap}, {bp.x - 9.f, bp.y + 4.f}, wingCol, true);
        renderer_.drawTriangle(bp, {bp.x + 16.f, bp.y - 11.f + flap}, {bp.x + 9.f, bp.y + 4.f}, wingCol, true);
        renderer_.drawTriangle(bp, {bp.x - 11.f, bp.y + 10.f - flap * 0.5f}, {bp.x - 3.f, bp.y + 2.f}, {0.72f, 1.0f, 0.98f, 0.85f}, true);
        renderer_.drawTriangle(bp, {bp.x + 11.f, bp.y + 10.f - flap * 0.5f}, {bp.x + 3.f, bp.y + 2.f}, {0.72f, 1.0f, 0.98f, 0.85f}, true);
        renderer_.drawCircle(bp.x, bp.y, 4.2f, {1.f, 1.f, 1.f, 1.f}, true);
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
        float anchorY = alignFeet ? (hero_.pos.y + HeroState::kHeight * 0.5f + 2.0f + bobY) : (hero_.pos.y + bobY);
        float sx = lerpf(1.0f, hero_.scaleX, 0.22f);
        float sy = lerpf(1.0f, hero_.scaleY, 0.22f);
        float hemSway = (!poseOverridden && hero_.anim.currentClip() == YimuClipId::Idle)
                      ? (std::sin(gTime * 3.2f) * 0.78f + std::sin(gTime * 7.52f + 1.1f) * 0.28f) * 1.8f
                      : 0.0f;
        renderer_.drawYimuFrame(frameIdx, renderX, anchorY, 76.0f, (renderFacing > 0),
                                alignFeet, sx, sy, 0.0f, {1.0f, 1.0f, 1.0f, hurtAlpha}, hurtW, hemSway);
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

} // namespace gd
