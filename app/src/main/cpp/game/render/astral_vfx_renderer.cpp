#include "../../game.h"
#include "astral_vfx_shapes.h"
#include <algorithm>
#include <cmath>

namespace gd {

// =========================================================================
// ASTRAL CREST (星咏灵印) — ORI 2 x HOLLOW KNIGHT SPELLCRAFT RENDERER
// Matches approved astral_skill_anim_proto.html V2 (BV1iHHL6fEGx & BV1eM4y1t77V)
// Pure visual presentation — zero gameplay/hitbox/physics mutations.
// =========================================================================

void Game::renderAstralBackVfx() {
    const auto& sk = combat_.skills;
    const auto& av = sk.astralVfx;
    const float rs = pd_.skillRangeScale();

    // 1. Ori 2 Bash continuous curving ribbon trail (pure white -> sky-cyan -> pale mist)
    if (av.bashTrailFadeTimer > 0.0f && av.bashTrail.size() >= 2) {
        float fadeU = clampf(av.bashTrailFadeTimer / 0.44f, 0.0f, 1.0f);
        astral_vfx::drawTaperedRibbon(renderer_, av.bashTrail.data(), static_cast<int>(av.bashTrail.size()),
                                      20.0f * fadeU + 4.0f, Color{0.46f, 0.88f, 1.00f, 0.56f * fadeU},
                                      astral_vfx::kIceWhite.withAlpha(0.94f * fadeU), true, true);
        astral_vfx::drawTaperedRibbon(renderer_, av.bashTrail.data(), static_cast<int>(av.bashTrail.size()),
                                      30.0f * fadeU + 6.0f, Color{0.76f, 0.92f, 1.00f, 0.18f * fadeU},
                                      astral_vfx::kIceWhite, false, true);
    }

    // 2. Abyss Shriek dark Abyssal-Void outer silhouette + ground sigil disc
    if (sk.shriekTimer > 0.0f) {
        float u = clampf(sk.shriekTimer / 0.38f, 0.0f, 1.0f);
        float w = sk.shriekWidth * (0.75f + 0.35f * u);
        const float h = 290.0f;
        float sx = sk.shriekPos.x, sy = sk.shriekPos.y;
        renderer_.drawRectGradV(sx - w * 0.62f, sy - h, w * 1.24f, h,
                                Color{0.08f, 0.04f, 0.18f, 0.0f},
                                Color{0.08f, 0.06f, 0.24f, 0.84f * u}, false);
        astral_vfx::drawTiltOrbit(renderer_, sx, sy + 6.0f, w * 0.65f, 16.0f, 0.0f, 2.2f * u + 0.8f,
                                  astral_vfx::kAmberGold.withAlpha(0.90f * u), true);
        astral_vfx::drawTiltOrbit(renderer_, sx, sy + 6.0f, w * 0.48f, 11.0f, 0.0f, 1.6f * u + 0.5f,
                                  astral_vfx::kSpiritCyan.withAlpha(0.90f * u), true);
    }

    // 3. Starfall Nova overhead celestial projection + constellation target links
    if (av.starfallCastTimer > 0.0f) {
        float castAge = 0.72f - av.starfallCastTimer;
        float env = (castAge < 0.12f) ? (castAge / 0.12f) : clampf(1.0f - (castAge - 0.12f) / 0.60f, 0.0f, 1.0f);
        float ox = av.starfallAnchorPos.x + static_cast<float>(hero_.facing) * 148.0f;
        float oy = av.starfallAnchorPos.y - 165.0f;
        astral_vfx::drawTiltOrbit(renderer_, ox, oy, 165.0f * rs, 28.0f, 0.0f, 1.8f, astral_vfx::kAmberGold.withAlpha(0.58f * env), true);
        astral_vfx::drawTiltOrbit(renderer_, ox, oy, 128.0f * rs, 20.0f, 0.0f, 1.2f, astral_vfx::kSpiritCyan.withAlpha(0.52f * env), true);
        if (castAge < 0.58f && sk.starfallBeams.size() >= 2) {
            float ca = clampf(1.0f - castAge / 0.58f, 0.0f, 1.0f) * 0.52f;
            for (size_t i = 1; i < sk.starfallBeams.size(); ++i) {
                astral_vfx::drawDashedLink(renderer_, sk.starfallBeams[i - 1].pos - Vec2{0.f, 12.f},
                                           sk.starfallBeams[i].pos - Vec2{0.f, 12.f},
                                           astral_vfx::kAmberGold.withAlpha(ca), 1.2f, true, 7);
            }
        }
    }
}

void Game::renderAstralFrontVfx() {
    const float gTime = time_.globalTime();
    const auto& sk = combat_.skills;
    const auto& av = sk.astralVfx;
    const float rs = pd_.skillRangeScale();

    // 0. Fiery warm orange-amber impact splashes (Sentry bolts & Starfall strikes)
    for (const auto& fh : av.fieryHits) {
        astral_vfx::drawFieryHitSplash(renderer_, fh.pos.x, fh.pos.y, fh.age, true);
    }

    // 1. Vengeful Spirit / Spike muzzle gate
    if (av.spiritCastTimer > 0.0f) {
        float u = 1.0f - av.spiritCastTimer / 0.24f, a = 1.0f - u;
        float gx = av.spiritCastPos.x, gy = av.spiritCastPos.y;
        Color outer = (av.spiritCastShaman ? astral_vfx::kAmberGold : astral_vfx::kSpiritCyan).withAlpha(a);
        astral_vfx::drawTiltOrbit(renderer_, gx, gy, 10.0f + 10.0f * u, 28.0f + 20.0f * u, 0.0f, 2.2f * a, outer, true);
        astral_vfx::drawTiltOrbit(renderer_, gx, gy, 6.0f + 6.0f * u, 18.0f + 14.0f * u, 0.0f, 1.8f * a, astral_vfx::kIceWhite.withAlpha(a * 0.85f), true);
    }

    // 2. Abyss Shriek soaring sky-spires + climbing shockwave ellipses + rising sparks
    if (sk.shriekTimer > 0.0f) {
        float u = clampf(sk.shriekTimer / 0.38f, 0.0f, 1.0f);
        float age = 0.38f - sk.shriekTimer;
        float w = sk.shriekWidth * (0.75f + 0.35f * u);
        const float h = 290.0f;
        float sx = sk.shriekPos.x, sy = sk.shriekPos.y;
        float pulse = clampf(av.shriekTickFlashTimer / 0.10f, 0.0f, 1.0f);
        for (int k = -1; k <= 1; ++k) {
            float lx = sx + static_cast<float>(k) * (w * 0.26f);
            float bw = (k == 0 ? 34.0f : 24.0f) * (0.75f + 0.35f * u + 0.22f * pulse);
            renderer_.drawQuadGradV({lx - bw * 0.18f, sy - h}, {lx + bw * 0.18f, sy - h},
                                    {lx + bw * 0.52f, sy + 8.0f}, {lx - bw * 0.52f, sy + 8.0f},
                                    astral_vfx::kSpiritCyan.withAlpha(0.0f),
                                    Color{0.62f, 0.90f, 1.00f, 0.62f * u}, true);
            renderer_.drawLine({lx, sy + 6.0f}, {lx, sy - h + 18.0f},
                               (k == 0 ? 9.0f : 6.0f) * u, astral_vfx::kIceWhite.withAlpha((0.85f + 0.15f * pulse) * u), true);
        }
        for (int j = 0; j < 3; ++j) {
            float rp = std::fmod(age * 3.8f + static_cast<float>(j) * 0.33f, 1.0f);
            float ry = sy - rp * h * 0.85f;
            Color rc = (j % 2) ? astral_vfx::kAmberGold.withAlpha((1.0f - rp) * 0.85f * u)
                               : astral_vfx::kSpiritCyan.withAlpha((1.0f - rp) * 0.88f * u);
            astral_vfx::drawTiltOrbit(renderer_, sx, ry, lerpf(w * 0.52f, w * 0.30f, rp), 10.0f, 0.0f,
                                      2.0f * (1.0f - rp) + 0.6f, rc, true);
        }
        for (int i = 0; i < 10; ++i) {
            float sxk = sx + (astral_vfx::detRand(i * 13) - 0.5f) * w * 0.95f;
            float sp = std::fmod(age * (2.6f + astral_vfx::detRand(i * 7)) + static_cast<float>(i) * 0.11f, 1.0f);
            astral_vfx::drawStar4(renderer_, sxk, sy - sp * h, 4.5f + 3.0f * pulse,
                                  astral_vfx::kIceWhite.withAlpha((1.0f - sp) * u), 0.0f, true);
        }
    }

    // 3. Spirit Sentry warm golden-amber Ori 2 companion orb
    if (sk.sentryTimer > 0.0f) {
        astral_vfx::drawDashedLink(renderer_, hero_.pos - Vec2{0.f, 6.f}, sk.sentryPos,
                                   astral_vfx::kAmberGold.withAlpha(0.24f), 1.0f, true, 6);
        float pulse = clampf(av.sentryShotFlashTimer / 0.16f, 0.0f, 1.0f);
        astral_vfx::drawGoldenSentryOrb(renderer_, sk.sentryPos.x, sk.sentryPos.y, 11.5f + pulse * 3.5f, gTime, 1.0f, true);
        if (pulse > 0.05f) {
            astral_vfx::drawStar4(renderer_, sk.sentryPos.x, sk.sentryPos.y, 24.0f * pulse + 4.0f,
                                  astral_vfx::kIceWhite.withAlpha(pulse), gTime * 5.0f, true);
        }
    }

    // 4. Blink Arrow needle-sharp Spirit Arc streak + warp chord + concentric target aura
    if (sk.blinkArrow.active) {
        Vec2 d = (sk.blinkArrow.vel.len() > 1.0f) ? sk.blinkArrow.vel.normalized() : Vec2{1.0f, 0.0f};
        float ang = std::atan2(d.y, d.x);
        float dist = std::min(200.0f, std::max(24.0f, std::fabs(sk.blinkArrow.pos.x - av.blinkOriginX) - 16.0f));
        Vec2 tail = sk.blinkArrow.pos - d * dist;
        renderer_.drawLine(tail, sk.blinkArrow.pos, 7.5f, astral_vfx::kSpiritCyan.withAlpha(0.56f), true);
        renderer_.drawLine(sk.blinkArrow.pos - d * (dist * 0.65f), sk.blinkArrow.pos + d * 8.0f,
                           2.2f, astral_vfx::kIceWhite.withAlpha(0.94f), true);
        astral_vfx::drawNeedleArrowStreak(renderer_, sk.blinkArrow.pos.x, sk.blinkArrow.pos.y, 44.0f, ang, 1.0f, true);
    }
    if (av.blinkWarpTimer > 0.0f) {
        float age = 0.44f - av.blinkWarpTimer;
        float u = clampf(age / 0.44f, 0.0f, 1.0f), a = 1.0f - u;
        if (age < 0.24f) {
            float wa = 1.0f - age / 0.24f;
            renderer_.drawLine(av.blinkFromPos, av.blinkToPos, 2.4f * wa + 0.8f, Color{0.76f, 0.98f, 1.0f, 0.88f * wa}, true);
            astral_vfx::drawStar4(renderer_, av.blinkFromPos.x, av.blinkFromPos.y, 18.0f * wa, astral_vfx::kIceWhite.withAlpha(wa), age * 8.0f, true);
        }
        float rx = av.blinkToPos.x, ry = av.blinkToPos.y;
        renderer_.drawSoftGlow(rx, ry, 96.0f * rs * (0.6f + 0.5f * astral_vfx::easeOutCubic(u)), astral_vfx::kSpiritCyan.withAlpha(0.44f * a));
        astral_vfx::drawRingPx(renderer_, rx, ry, lerpf(18.0f, 86.0f * rs, astral_vfx::easeOutExpo(u)), 2.8f * a + 0.8f, astral_vfx::kSpiritCyan.withAlpha(0.92f * a), true);
        astral_vfx::drawRingPx(renderer_, rx, ry, lerpf(14.0f, 66.0f * rs, astral_vfx::easeOutExpo(u)), 1.4f * a, astral_vfx::kIceWhite.withAlpha(0.86f * a), true);
        for (int i = 0; i < 8; ++i) {
            float ang = static_cast<float>(i) * (kTwoPi / 8.0f) + age * 0.6f;
            float r0 = 18.0f + astral_vfx::easeOutExpo(u) * 32.0f * rs;
            float r1 = 30.0f + astral_vfx::easeOutExpo(u) * 62.0f * rs;
            Vec2 n{std::cos(ang), std::sin(ang)};
            renderer_.drawLine({rx + n.x * r0, ry + n.y * r0}, {rx + n.x * r1, ry + n.y * r1},
                               2.0f * a + 0.6f, astral_vfx::kIceWhite.withAlpha(0.92f * a), true);
        }
    }

    // 5. Starfall Nova warning crosshairs + blazing white-gold astral lances
    for (const auto& sb : sk.starfallBeams) {
        if (!sb.struck) {
            float prog = clampf(1.0f - sb.delay / 0.42f, 0.0f, 1.0f);
            renderer_.drawLine({sb.pos.x, sb.pos.y - 260.0f}, {sb.pos.x, sb.pos.y},
                               1.4f, astral_vfx::kAmberGold.withAlpha(0.24f + 0.36f * prog), true);
            astral_vfx::drawAstrolabeRing(renderer_, sb.pos.x, sb.pos.y + 8.0f, lerpf(32.0f, 16.0f, prog),
                                          gTime * 4.5f, astral_vfx::kAmberGold.withAlpha(0.86f), 1.5f, 8, true);
            astral_vfx::drawStar4(renderer_, sb.pos.x, sb.pos.y + 8.0f, 8.0f * (1.0f - prog * 0.4f),
                                  astral_vfx::kIceWhite.withAlpha(0.88f), gTime * 6.0f, true);
        } else {
            float u = clampf(sb.flash / 0.26f, 0.0f, 1.0f);
            float bx = sb.pos.x, by = sb.pos.y + 12.0f;
            renderer_.drawRectGradV(bx - 30.0f * u * rs, by - 280.0f, 60.0f * u * rs, 290.0f,
                                    astral_vfx::kVoidViolet.withAlpha(0.0f), astral_vfx::kVoidViolet.withAlpha(0.45f * u), false);
            renderer_.drawRectGradV(bx - 16.0f * u * rs, by - 280.0f, 32.0f * u * rs, 290.0f,
                                    astral_vfx::kSpiritCyan.withAlpha(0.0f), astral_vfx::kAmberGold.withAlpha(0.92f * u), true);
            renderer_.drawLine({bx, by - 280.0f}, {bx, by}, 7.5f * u, astral_vfx::kIceWhite.withAlpha(u), true);
            astral_vfx::drawTiltOrbit(renderer_, bx, by - 4.0f, lerpf(18.0f, 56.0f * rs, 1.0f - u),
                                      lerpf(6.0f, 18.0f, 1.0f - u), 0.0f, 2.2f * u + 0.6f, astral_vfx::kAmberGold.withAlpha(u), true);
            astral_vfx::drawStar4(renderer_, bx, by - 8.0f, 36.0f * u + 6.0f, astral_vfx::kIceWhite.withAlpha(u), 0.0f, true);
        }
    }

    // 6. Ori 2 Bash reticle + release peach-rose/cyan flash + white cross star
    if (hero_.bash.aiming) {
        const auto& bash = hero_.bash;
        float pulse = 1.0f + 0.045f * std::sin(gTime * 15.0f);
        renderer_.drawSoftGlow(bash.anchorPos.x, bash.anchorPos.y, 54.0f * pulse, astral_vfx::kSpiritCyan.withAlpha(0.42f));
        renderer_.drawSoftGlow(bash.anchorPos.x, bash.anchorPos.y, 24.0f * pulse, Color{1.0f, 0.95f, 0.88f, 0.65f});
        astral_vfx::drawOriBashArrow(renderer_, bash.anchorPos.x, bash.anchorPos.y, bash.angle, 1.0f, 1.0f, pulse, true);
    } else if (pd_.curStyle == StyleId::Astral) {
        bool hasBash = false;
        for (int s = 0; s < 3; ++s) if (pd_.styleSlots[2][s] == SkillId::OriBash) hasBash = true;
        BashTargetKind k = BashTargetKind::None; int idx = -1; Vec2 pos{0.f, 0.f};
        if (hasBash && findNearestBashTarget(k, idx, pos)) {
            float p = 0.55f + 0.45f * std::sin(gTime * 10.0f);
            renderer_.drawSoftGlow(pos.x, pos.y, 32.0f + p * 6.0f, astral_vfx::kSpiritCyan.withAlpha(0.32f * p));
            astral_vfx::drawRingPx(renderer_, pos.x, pos.y, 20.0f + p * 4.0f, 1.4f, astral_vfx::kSpiritCyan.withAlpha(0.68f * p), true);
        }
    }
    if (av.bashLaunchTimer > 0.0f) {
        float age = 0.36f - av.bashLaunchTimer;
        float u = clampf(age / 0.36f, 0.0f, 1.0f), a = 1.0f - u;
        float flash = std::exp(-age * 14.0f);
        Vec2 ap = av.bashAnchorPos;
        renderer_.drawSoftGlow(ap.x, ap.y, 118.0f * (0.65f + 0.45f * astral_vfx::easeOutCubic(u)), astral_vfx::kPeachRose.withAlpha(0.56f * a));
        renderer_.drawSoftGlow(ap.x, ap.y, 82.0f * (0.55f + 0.50f * astral_vfx::easeOutCubic(u)), astral_vfx::kSpiritCyan.withAlpha(0.48f * a));
        Vec2 opp{-std::cos(av.bashAngle), -std::sin(av.bashAngle)};
        float sl = lerpf(28.0f, 124.0f, astral_vfx::easeOutExpo(std::min(1.0f, age / 0.14f)));
        renderer_.drawLine(ap, ap + opp * sl, 5.2f * a + 1.0f, astral_vfx::kBashMagenta.withAlpha(0.86f * a), true);
        renderer_.drawLine(ap, ap + opp * (sl * 0.72f), 2.4f * a + 0.6f, astral_vfx::kIceWhite.withAlpha(0.95f * a), true);
        astral_vfx::drawStar4(renderer_, ap.x, ap.y, 66.0f * flash + 6.0f, astral_vfx::kIceWhite.withAlpha(a), 0.0f, true);
        astral_vfx::drawStar4(renderer_, ap.x, ap.y, 40.0f * flash + 4.0f, Color{0.96f, 0.98f, 1.0f, 0.72f * a}, kPi * 0.25f, true);
    }
}

void Game::renderAstralVignette() {
    const auto& sk = combat_.skills;
    const auto& av = sk.astralVfx;
    // Mild Ori 2 slow-mo edge contrast frame during BashAim (never dims world colors heavily!)
    if (hero_.bash.aiming) {
        const float edgeA = 0.24f;
        renderer_.drawRectGradV(0.0f, 0.0f, kVirtualW, 110.0f, Color{0.02f, 0.04f, 0.12f, edgeA}, Color{0.02f, 0.04f, 0.12f, 0.0f}, false);
        renderer_.drawRectGradV(0.0f, kVirtualH - 110.0f, kVirtualW, 110.0f, Color{0.02f, 0.04f, 0.12f, 0.0f}, Color{0.02f, 0.04f, 0.12f, edgeA}, false);
        renderer_.drawRectGradH(0.0f, 0.0f, 140.0f, kVirtualH, Color{0.02f, 0.04f, 0.12f, edgeA}, Color{0.02f, 0.04f, 0.12f, 0.0f}, false);
        renderer_.drawRectGradH(kVirtualW - 140.0f, 0.0f, 140.0f, kVirtualH, Color{0.02f, 0.04f, 0.12f, 0.0f}, Color{0.02f, 0.04f, 0.12f, edgeA}, false);
    }
    if (av.flareTimer > 0.0f && av.flareMaxTimer > 0.001f) {
        float u = clampf(av.flareTimer / av.flareMaxTimer, 0.0f, 1.0f);
        Vec2 sp = av.flarePos - camPos_;
        renderer_.drawRect(0.0f, 0.0f, kVirtualW, kVirtualH, av.flareAccent.withAlpha(0.09f * u), false);
        renderer_.drawSoftGlow(sp.x, sp.y, 260.0f, av.flareAccent.withAlpha(0.18f * u));
    }
}

} // namespace gd
