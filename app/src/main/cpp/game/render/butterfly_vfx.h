#pragma once

#include "../hero/hero_state.h"
#include "aegis_vfx_shapes.h"
#include <algorithm>
#include <cmath>

namespace gd::butterfly_vfx {

// =========================================================================
// Nine Sols (九日) Mystic Nymph (玄蝶) Procedural Presentation Renderer
// Pure visual layer: zero physics/collision/range/economy modifications.
// No tether line to the player — navigation relies on holographic flight
// ribbon, local node-scan decryption beams, Yimu's Bagua channel seal,
// screen-edge warning aura, and a subtle diegetic return chevron when
// approaching signal range limit.
// =========================================================================

inline constexpr Color kObsidian{0.055f, 0.090f, 0.105f, 1.0f};
inline constexpr Color kBronzeRim{0.58f, 0.44f, 0.22f, 1.0f};
inline constexpr Color kJadeDeep{0.10f, 0.66f, 0.72f, 1.0f};
inline constexpr Color kJadeMid{0.26f, 0.96f, 0.90f, 1.0f};
inline constexpr Color kJadeBright{0.84f, 1.00f, 0.98f, 1.0f};
inline constexpr Color kWarnAmber{1.00f, 0.56f, 0.22f, 1.0f};
inline constexpr Color kWarnRed{1.00f, 0.24f, 0.20f, 1.0f};

// Yimu's meditating channel seal (replaces flat ring; no tether line emitted!)
inline void drawChannelSeal(Renderer& r, Vec2 heroPos, float gTime, float warn, float modeAnim) {
    float a = clampf(modeAnim * 1.15f, 0.0f, 1.0f);
    if (a <= 0.01f) return;

    Color accent = lerpColor(kJadeMid, kWarnRed, warn);
    Color gold = lerpColor(aegis_vfx::kGoldTrim, kWarnAmber, warn * 0.7f);
    float pulse = 0.5f + 0.5f * std::sin(gTime * 4.4f);

    r.drawSoftGlow(heroPos.x, heroPos.y, 44.0f + pulse * 6.0f, accent.withAlpha(0.24f * a));

    // Outer rotating Taoist Bagua trigram dashes
    aegis_vfx::drawBaguaTicks(r, heroPos.x, heroPos.y, 26.0f, 33.5f, gTime * 0.52f,
                              gold.withAlpha(0.64f * a), 1.35f, true);

    // Counter-rotating inner jade octagon bezel
    r.drawPolyOutline(heroPos.x, heroPos.y, 22.5f, 22.5f, 8, -gTime * 0.72f + kPi / 8.0f,
                      1.3f, accent.withAlpha(0.68f * a), true);

    // Inner breathing resonance circle
    vfx_shapes::drawRingPx(r, heroPos.x, heroPos.y, 15.0f + pulse * 2.2f, 1.1f,
                           kJadeBright.withAlpha(0.45f * a), true);

    // Four delicate orbiting qi diamond rivets
    for (int i = 0; i < 4; ++i) {
        float ang = gTime * 1.3f + static_cast<float>(i) * (kPi * 0.5f);
        float px = heroPos.x + std::cos(ang) * 29.0f;
        float py = heroPos.y + std::sin(ang) * 29.0f;
        vfx_shapes::drawStar4(r, px, py, 3.2f, (i & 1) ? accent.withAlpha(0.85f * a) : gold.withAlpha(0.85f * a),
                              ang, true, 0.28f);
    }
}

// Holographic rhizomatic trail following where the butterfly actually flew
inline void drawFlightTrail(Renderer& r, const ButterflyRuntime& bf, float gTime) {
    if (bf.trailCount < 2) return;

    Color outerCol = lerpColor(kJadeMid, kWarnAmber, bf.warn);
    Color coreCol = lerpColor(kJadeBright, {1.0f, 0.90f, 0.70f, 1.0f}, bf.warn);
    const int n = bf.trailCount;
    const float denom = static_cast<float>(n - 1);

    auto sampleAt = [&](int logicalIdx) -> Vec2 {
        int raw = (bf.trailCount < ButterflyRuntime::kTrailCap)
                ? logicalIdx
                : (bf.trailHead + logicalIdx) % ButterflyRuntime::kTrailCap;
        return bf.trail[raw];
    };

    Vec2 prev = sampleAt(0);
    for (int i = 1; i < n; ++i) {
        Vec2 cur = sampleAt(i);
        float f = static_cast<float>(i) / denom; // 0 = oldest tail, 1 = nearest nymph
        if ((cur - prev).lenSq() < 3600.0f) {
            float w = 0.8f + 4.8f * f * f;
            r.drawLine(prev, cur, w, outerCol.withAlpha(0.38f * f * f), true);
            r.drawLine(prev, cur, std::max(0.6f, w * 0.34f), coreCol.withAlpha(0.56f * f * f), true);
        }
        // Subtle digital diamond glints trailing along every 3rd segment
        if ((i % 3) == 1 && f > 0.22f && f < 0.92f) {
            float drift = std::sin(gTime * 7.0f + static_cast<float>(i) * 1.9f) * 2.2f;
            Vec2 dir = cur - prev;
            float dl = dir.len();
            Vec2 perp = (dl > 0.1f) ? Vec2{-dir.y / dl, dir.x / dl} : Vec2{0.0f, 1.0f};
            Vec2 gp = cur + perp * drift;
            vfx_shapes::drawStar4(r, gp.x, gp.y, 1.4f + 1.8f * f, coreCol.withAlpha(0.58f * f),
                                  gTime * 3.0f + static_cast<float>(i), true, 0.26f);
        }
        prev = cur;
    }
    // Bridge seamlessly from last sample to live butterfly position
    if ((bf.pos - prev).lenSq() < 1600.0f) {
        r.drawLine(prev, bf.pos, 5.2f, outerCol.withAlpha(0.42f), true);
        r.drawLine(prev, bf.pos, 1.8f, coreCol.withAlpha(0.66f), true);
    }
}

// Local short-range decryption scan beam + Bagua progress seal around the SpiritNode
inline void drawHackScanEffect(Renderer& r, const ButterflyRuntime& bf, float gTime) {
    if (!bf.hasHackTarget) return;
    float prog = clampf(bf.hackTimer / 0.36f, 0.0f, 1.0f);
    Vec2 np = bf.hackTargetPos;
    Vec2 bp = bf.pos;
    Vec2 toNode = np - bp;
    float dist = toNode.len();
    Color jade = lerpColor(kJadeMid, aegis_vfx::kJadeBright, prog * 0.6f);
    Color gold = aegis_vfx::kGoldTrim;

    // 1. Short local scan beam cone (only adjacent to the node, <= ~68px!)
    if (dist > 3.0f && dist < 80.0f) {
        Vec2 dir = toNode * (1.0f / dist);
        Vec2 perp{-dir.y, dir.x};
        Vec2 eye = bp + dir * 4.0f;
        float spread = 9.0f + 5.0f * prog;
        r.drawTriangle(eye, np + perp * spread, np - perp * spread, jade.withAlpha(0.16f + 0.12f * prog), true);
        r.drawLine(eye, np + perp * (spread * 0.85f), 1.0f, jade.withAlpha(0.50f), true);
        r.drawLine(eye, np - perp * (spread * 0.85f), 1.0f, jade.withAlpha(0.50f), true);

        // Scanning pulse wave travelling from butterfly eye to node
        float scanU = std::fmod(gTime * 3.8f, 1.0f);
        Vec2 sp = eye + dir * (dist * scanU);
        float sw = 2.0f + spread * scanU * 0.72f;
        r.drawLine(sp - perp * sw, sp + perp * sw, 1.6f, kJadeBright.withAlpha(0.85f * (1.0f - scanU * 0.4f)), true);
    }

    // 2. Rotating Bagua decryption halo & radial progress ring encircling the SpiritNode
    r.drawSoftGlow(np.x, np.y, 34.0f + 12.0f * prog, jade.withAlpha(0.32f + 0.25f * prog));
    aegis_vfx::drawBaguaTicks(r, np.x, np.y, 19.0f, 24.5f, -gTime * (2.2f + prog * 3.5f),
                              gold.withAlpha(0.75f + 0.20f * prog), 1.3f, true);
    if (prog > 0.01f) {
        float endA = -kPi * 0.5f + kTwoPi * prog;
        r.drawArcLine(np, 27.5f, -kPi * 0.5f, endA, std::max(8, static_cast<int>(prog * 28.0f)),
                      2.6f, kJadeBright.withAlpha(0.96f), true);
        r.drawArcLine(np, 27.5f, -kPi * 0.5f, endA, std::max(8, static_cast<int>(prog * 28.0f)),
                      4.6f, jade.withAlpha(0.35f), true);
    }

    // 3. Converging gold-jade decryption motes
    for (int i = 0; i < 4; ++i) {
        float ang = gTime * 4.5f + static_cast<float>(i) * (kPi * 0.5f);
        float rr = lerpf(32.0f, 10.0f, std::fmod(prog + i * 0.25f, 1.0f));
        vfx_shapes::drawStar4(r, np.x + std::cos(ang) * rr, np.y + std::sin(ang) * rr,
                              2.8f, (i & 1) ? gold.withAlpha(0.90f) : kJadeBright.withAlpha(0.90f), ang, true, 0.25f);
    }
}

// Diegetic signal-limit warning tight around the butterfly (replaces tether & giant circle!)
inline void drawSignalWarnHalo(Renderer& r, Vec2 heroPos, const ButterflyRuntime& bf, float gTime) {
    if (bf.warn <= 0.04f) return;
    float w = bf.warn;
    float pulse = 0.5f + 0.5f * std::sin(gTime * (9.0f + w * 14.0f));
    Color wc = lerpColor(kWarnAmber, kWarnRed, w);

    // Segmented broken octagonal signal halo
    float rad = 21.5f + pulse * 2.5f;
    for (int i = 0; i < 6; ++i) {
        float a0 = gTime * 1.8f + static_cast<float>(i) * (kTwoPi / 6.0f) + 0.14f;
        float a1 = a0 + (kTwoPi / 6.0f) * 0.58f;
        r.drawArcLine(bf.pos, rad, a0, a1, 5, 1.6f, wc.withAlpha(0.38f + 0.52f * w * pulse), true);
    }

    // Subtle directional chevron orbiting near the butterfly pointing back to Yimu
    Vec2 back = heroPos - bf.pos;
    float bl = back.len();
    if (bl > 1.0f) {
        Vec2 dir = back * (1.0f / bl);
        Vec2 perp{-dir.y, dir.x};
        float cd = 26.5f + pulse * 3.0f;
        Vec2 tip = bf.pos + dir * (cd + 6.5f);
        Vec2 base = bf.pos + dir * cd;
        Color cc = wc.withAlpha((0.45f + 0.52f * pulse) * clampf(w * 1.4f, 0.0f, 1.0f));
        r.drawTriangle(tip, base + perp * 4.2f, base - perp * 4.2f, cc, true);
        r.drawLine(base + perp * 4.8f, base - perp * 4.8f, 1.0f, kJadeBright.withAlpha(cc.a * 0.55f), true);
    }
}

// Detailed multi-layered Taopunk Mystic Nymph (玄蝶) mechanical origami butterfly!
inline void drawMysticNymph(Renderer& r, Vec2 heroPos, const ButterflyRuntime& bf, float gTime) {
    float appear = vfx_shapes::easeOutCubic(clampf(bf.modeAnim * 1.8f, 0.0f, 1.0f));
    if (appear <= 0.02f) return;

    // Gentle figure-8 hover bobbing (stronger when idling, tighter while zipping)
    float hoverAmp = lerpf(2.2f, 0.5f, bf.speedNorm);
    Vec2 bp{
        bf.pos.x + std::sin(gTime * 3.1f) * hoverAmp * 0.55f,
        bf.pos.y + std::sin(gTime * 5.2f) * hoverAmp
    };

    float scale = lerpf(0.28f, 1.0f, appear);
    float tilt = bf.tilt;
    float ct = std::cos(tilt), st = std::sin(tilt);
    auto xf = [&](float lx, float ly) -> Vec2 {
        float sx = lx * scale, sy = ly * scale;
        return {bp.x + sx * ct - sy * st, bp.y + sx * st + sy * ct};
    };

    // Subtle holographic signal flicker near max distance
    float flicker = 1.0f;
    if (bf.warn > 0.25f) {
        flicker = 0.80f + 0.20f * std::sin(gTime * 56.0f);
    }
    float alpha = appear * flicker;

    Color wingDeep = lerpColor(kJadeDeep, kWarnAmber, bf.warn);
    Color wingMid  = lerpColor(kJadeMid, lerpColor(kWarnAmber, kWarnRed, 0.45f), bf.warn);
    Color wingCore = lerpColor(kJadeBright, {1.0f, 0.92f, 0.72f, 1.0f}, bf.warn);
    Color gold     = lerpColor(aegis_vfx::kGoldTrim, kWarnAmber, bf.warn * 0.55f);

    // 2.5D perspective wingbeat kinematics with hindwing phase lag
    float fwRaw = 0.5f + 0.5f * std::sin(bf.wingPhase);
    float hwRaw = 0.5f + 0.5f * std::sin(bf.wingPhase - 0.58f);
    float fwSpread = 0.26f + 0.74f * std::pow(fwRaw, 0.72f);
    float hwSpread = 0.28f + 0.72f * std::pow(hwRaw, 0.80f);
    float fwLift = std::cos(bf.wingPhase) * 2.8f;
    float hwLift = std::cos(bf.wingPhase - 0.58f) * 2.0f;

    // 1. Flight trail behind nymph + local node hack beam + Yimu channel seal
    drawChannelSeal(r, heroPos, gTime, bf.warn, bf.modeAnim);
    drawFlightTrail(r, bf, gTime);
    drawHackScanEffect(r, bf, gTime);

    // 2. Layered ethereal aura (cool wide mist + crisp core halo)
    r.drawSoftGlow(bp.x, bp.y, 40.0f * scale, wingMid.withAlpha(0.32f * alpha));
    r.drawSoftGlow(bp.x, bp.y, 18.0f * scale, wingCore.withAlpha(0.48f * alpha));

    // 3. Subtle holographic afterimage echo of the forewings on downstroke
    float ghostSpread = fwSpread * 1.15f;
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        r.drawTriangle(
            xf(s * 2.2f, -1.0f),
            xf(s * 17.8f * ghostSpread, -10.8f + fwLift * 0.5f + 1.8f),
            xf(s * 11.4f * ghostSpread, 2.2f + fwLift * 0.4f + 1.4f),
            wingMid.withAlpha(0.18f * alpha), true);
    }

    // 4. Lower swallowtail hindwings (solid obsidian backing + dual translucent jade facets + gold vein + glowing tip!)
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        Vec2 root  = xf(s * 1.6f, 1.4f);
        Vec2 outer = xf(s * 11.4f * hwSpread, 2.6f + hwLift);
        Vec2 tail  = xf(s * 6.8f * hwSpread, 14.0f + hwLift * 0.8f);
        Vec2 inner = xf(s * 2.0f * hwSpread, 8.4f + hwLift * 0.4f);
        // Slightly expanded obsidian ink silhouette (no flat-cap corner gaps!)
        Vec2 outerB = xf(s * 12.2f * hwSpread, 2.1f + hwLift);
        Vec2 tailB  = xf(s * 7.0f * hwSpread, 15.0f + hwLift * 0.8f);
        Vec2 innerB = xf(s * 1.4f * hwSpread, 8.9f + hwLift * 0.4f);

        r.drawTriangle(root, outerB, tailB, kObsidian.withAlpha(0.92f * alpha), false);
        r.drawTriangle(root, tailB, innerB, kObsidian.withAlpha(0.92f * alpha), false);

        // Base-pass rich teal-jade wing facets (never washed out by bloom!)
        r.drawTriangle(root, outer, tail, wingDeep.withAlpha(0.88f * alpha), false);
        r.drawTriangle(root, tail, inner, wingMid.withAlpha(0.84f * alpha), false);

        // Gold structural vein strut (base pass) + glowing edge & swallowtail mote (glow pass)
        Vec2 midPt = xf(s * 6.3f * hwSpread, 6.2f + hwLift * 0.5f);
        r.drawLine(root, midPt, 1.15f * scale, gold.withAlpha(0.92f * alpha), false);
        r.drawLine(midPt, tail, 0.9f * scale, wingCore.withAlpha(0.75f * alpha), true);
        r.drawLine(root, outer, 0.85f * scale, wingCore.withAlpha(0.45f * alpha), true);
        r.drawCircle(tail.x, tail.y, 1.35f * scale, wingCore.withAlpha(0.95f * alpha), true);
    }

    // 5. Main swept Taopunk origami forewings (crisp obsidian polygon + 3 jade facets + gold spars + circuit glow!)
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        Vec2 shoulder = xf(s * 1.8f, -2.0f);
        Vec2 leadMid  = xf(s * 10.6f * fwSpread, -7.8f + fwLift * 0.65f);
        Vec2 wingTip  = xf(s * 18.8f * fwSpread, -11.4f + fwLift);
        Vec2 outerMid = xf(s * 14.6f * fwSpread, -2.4f + fwLift * 0.8f);
        Vec2 trailBot = xf(s * 8.2f * fwSpread, 2.3f + fwLift * 0.45f);
        Vec2 rootLow  = xf(s * 1.6f, 1.7f);
        Vec2 eyeCore  = xf(s * 10.0f * fwSpread, -5.1f + fwLift * 0.6f);

        // Seamless expanded obsidian silhouette backing (zero line-cap gaps!)
        Vec2 leadB  = xf(s * 10.8f * fwSpread, -8.8f + fwLift * 0.65f);
        Vec2 tipB   = xf(s * 19.8f * fwSpread, -12.3f + fwLift);
        Vec2 outerB = xf(s * 15.6f * fwSpread, -2.2f + fwLift * 0.8f);
        Vec2 trailB = xf(s * 8.6f * fwSpread, 3.2f + fwLift * 0.45f);
        Vec2 rootLB = xf(s * 1.2f, 2.4f);
        r.drawTriangle(shoulder, leadB, tipB, kObsidian.withAlpha(0.95f * alpha), false);
        r.drawTriangle(shoulder, tipB, outerB, kObsidian.withAlpha(0.95f * alpha), false);
        r.drawTriangle(shoulder, outerB, trailB, kObsidian.withAlpha(0.94f * alpha), false);
        r.drawTriangle(shoulder, trailB, rootLB, kObsidian.withAlpha(0.94f * alpha), false);

        // 5 faceted translucent rhizomatic panes in crisp base pass
        r.drawTriangle(shoulder, leadMid, wingTip, wingCore.withAlpha(0.92f * alpha), false);
        r.drawTriangle(shoulder, wingTip, outerMid, wingMid.withAlpha(0.90f * alpha), false);
        r.drawTriangle(shoulder, outerMid, eyeCore, wingCore.withAlpha(0.86f * alpha), false);
        r.drawTriangle(shoulder, eyeCore, trailBot, wingDeep.withAlpha(0.90f * alpha), false);
        r.drawTriangle(shoulder, trailBot, rootLow, wingMid.withAlpha(0.80f * alpha), false);

        // Geometric champagne-gold leading hinge spar & inner Taopunk circuit veins
        r.drawLine(shoulder, leadMid, 1.6f * scale, gold.withAlpha(0.98f * alpha), false);
        r.drawLine(shoulder, eyeCore, 1.0f * scale, gold.withAlpha(0.88f * alpha), false);
        r.drawLine(eyeCore, trailBot, 0.9f * scale, gold.withAlpha(0.78f * alpha), false);
        // Subtle additive luminous highlights on leading edge & outer circuit ribs
        r.drawLine(leadMid, wingTip, 1.05f * scale, wingCore.withAlpha(0.76f * alpha), true);
        r.drawLine(eyeCore, outerMid, 0.85f * scale, wingCore.withAlpha(0.62f * alpha), true);

        // Glowing wing-node ocellus (dark bezel in base pass, crisp jade spark in glow pass!)
        r.drawCircle(eyeCore.x, eyeCore.y, 1.85f * scale, kObsidian.withAlpha(0.94f * alpha), false);
        r.drawCircle(eyeCore.x, eyeCore.y, 1.05f * scale, wingCore.withAlpha(0.98f * alpha), true);

        // Crisp sparkle glint right on each falcate wingtip
        vfx_shapes::drawStar4(r, wingTip.x, wingTip.y, 2.7f * scale, wingCore.withAlpha(0.90f * alpha),
                              tilt + s * 0.4f, true, 0.24f);
    }

    // 6. Segmented bronze-gold stabilizing tail plume (subtle bird-fish Nymph nod!)
    Vec2 tailRoot = xf(0.0f, 3.6f);
    Vec2 tailTip  = xf(0.0f, 10.6f);
    r.drawTriangle(xf(-2.1f, 3.7f), xf(2.1f, 3.7f), tailTip, kObsidian.withAlpha(0.96f * alpha), false);
    r.drawLine(tailRoot, tailTip, 1.3f * scale, gold.withAlpha(0.95f * alpha), false);
    r.drawCircle(tailTip.x, tailTip.y, 1.25f * scale, wingCore.withAlpha(0.95f * alpha), true);

    // 7. Articulated Obsidian-Bronze Thorax Chassis & Gold Collar
    r.drawTriangle(xf(0.0f, -6.2f), xf(3.7f, -1.6f), xf(0.0f, 5.2f), kObsidian.withAlpha(0.99f * alpha), false);
    r.drawTriangle(xf(0.0f, -6.2f), xf(-3.7f, -1.6f), xf(0.0f, 5.2f), kObsidian.withAlpha(0.99f * alpha), false);
    r.drawLine(xf(-3.8f, -1.6f), xf(0.0f, -6.4f), 1.3f * scale, gold.withAlpha(0.98f * alpha), false);
    r.drawLine(xf(3.8f, -1.6f), xf(0.0f, -6.4f), 1.3f * scale, gold.withAlpha(0.98f * alpha), false);
    r.drawLine(xf(-3.2f, -1.2f), xf(0.0f, 0.4f), 1.15f * scale, gold.withAlpha(0.94f * alpha), false);
    r.drawLine(xf(3.2f, -1.2f), xf(0.0f, 0.4f), 1.15f * scale, gold.withAlpha(0.94f * alpha), false);
    // Glowing rhizomatic spine slit down thorax
    r.drawLine(xf(0.0f, -0.6f), xf(0.0f, 4.4f), 1.2f * scale, wingCore.withAlpha(0.94f * alpha), true);

    // 8. Swept Champagne-Gold Sensor Antennae with Delicate Glowing Cyan Tips
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        Vec2 a0 = xf(s * 1.3f, -5.2f);
        Vec2 ac = xf(s * 4.4f, -9.8f);
        Vec2 a1 = xf(s * 7.8f, -11.4f + std::sin(gTime * 11.0f + s) * 0.7f);
        vfx_shapes::drawQuadCurve(r, a0, ac, a1, 1.0f * scale, gold.withAlpha(0.96f * alpha), false, 6);
        r.drawCircle(a1.x, a1.y, 1.05f * scale, wingCore.withAlpha(0.98f * alpha), true);
    }

    // 9. Front Spirit Lens Eye (bright jade-white iris inside crisp dark gold bezel)
    Vec2 eyePos = xf(0.0f, -3.0f);
    float eyePulse = bf.hasHackTarget ? (0.85f + 0.35f * std::sin(gTime * 28.0f)) : 1.0f;
    r.drawCircle(eyePos.x, eyePos.y, 2.65f * scale, kObsidian.withAlpha(0.96f * alpha), false);
    r.drawCircle(eyePos.x, eyePos.y, 2.25f * scale, gold.withAlpha(0.96f * alpha), false);
    r.drawCircle(eyePos.x, eyePos.y, 1.50f * scale, wingCore.withAlpha(alpha), true);
    r.drawCircle(eyePos.x, eyePos.y, 0.85f * scale * eyePulse, {1.0f, 1.0f, 1.0f, alpha}, true);

    // 10. Tight diegetic warning halo & return chevron (no screen-spanning line!)
    drawSignalWarnHalo(r, heroPos, bf, gTime);
}

// Ornate Taopunk wind-duct grille for SpiritVent ('%') tiles
inline void drawSpiritVentTile(Renderer& r, float x, float y, float tileSize, int col, int row, float gTime) {
    float p = 0.62f + 0.38f * std::sin(gTime * 3.8f + static_cast<float>(row) * 0.9f);
    r.drawRect(x, y, tileSize, tileSize, {0.03f, 0.11f, 0.15f, 0.72f}, false);
    // Bronze-gold corner mounting bezel
    r.drawLine({x + 1.5f, y + 1.5f}, {x + tileSize - 1.5f, y + 1.5f}, 1.4f, kBronzeRim.withAlpha(0.72f), false);
    r.drawLine({x + 1.5f, y + tileSize - 1.5f}, {x + tileSize - 1.5f, y + tileSize - 1.5f}, 1.4f, kBronzeRim.withAlpha(0.72f), false);
    // Vertical glowing jade louver bars
    for (int k = 0; k < 3; ++k) {
        float lx = x + 6.5f + static_cast<float>(k) * 9.5f;
        r.drawLine({lx, y + 2.5f}, {lx, y + tileSize - 2.5f}, 1.8f, kJadeMid.withAlpha(0.58f * p), true);
    }
    // Flowing upward rhizomatic air mote
    float flow = std::fmod(gTime * 0.95f + static_cast<float>(col) * 0.37f + static_cast<float>(row) * 0.19f, 1.0f);
    float my = y + tileSize - 3.0f - flow * (tileSize - 6.0f);
    float mx = x + tileSize * 0.5f + std::sin(flow * kTwoPi + static_cast<float>(col)) * 5.0f;
    r.drawCircle(mx, my, 1.5f, kJadeBright.withAlpha(0.82f * std::sin(flow * kPi)), true);
    r.drawSoftGlow(x + tileSize * 0.5f, y + tileSize * 0.5f, 20.0f, kJadeMid.withAlpha(0.24f * p));
}

// Ornate Nine Sols octagonal terminal seal for SpiritNode ('D') tiles
inline void drawSpiritNodeTile(Renderer& r, float x, float y, float tileSize, float gTime) {
    float p = 0.68f + 0.32f * std::sin(gTime * 5.2f);
    Vec2 nc{x + tileSize * 0.5f, y + tileSize * 0.5f};

    r.drawSoftGlow(nc.x, nc.y, 40.0f * p, kJadeMid.withAlpha(0.52f));
    // Dark lacquered octagonal terminal housing
    r.drawPoly(nc.x, nc.y, 13.5f, 13.5f, 8, kPi / 8.0f, kObsidian.withAlpha(0.95f), false);
    r.drawPolyOutline(nc.x, nc.y, 13.5f, 13.5f, 8, kPi / 8.0f, 1.8f, aegis_vfx::kGoldTrim.withAlpha(0.90f), false);
    // Rotating jade resonance ring & ticks
    vfx_shapes::drawRingPx(r, nc.x, nc.y, 15.8f + p * 1.8f, 1.2f, kJadeMid.withAlpha(0.68f * p), true);
    aegis_vfx::drawBaguaTicks(r, nc.x, nc.y, 9.2f, 12.2f, gTime * 0.85f, kJadeMid.withAlpha(0.85f), 1.0f, true);
    // Glowing inner diamond iris core
    r.drawRotatedRect(nc.x, nc.y, 7.2f, 7.2f, gTime * 2.2f, kJadeBright.withAlpha(0.98f), true);
    r.drawCircle(nc.x, nc.y, 2.2f, {1.0f, 1.0f, 1.0f, 1.0f}, true);
}

// =========================================================================
// Nine Sols (九日) Inspired Taopunk Scout-Mode UI Overlay (UI Space)
// Matches the clean aesthetic from BV17jK8z1EmH: symmetrical pale-gold
// vertical circuit sidebars, top double-box seal glyph, stepped bottom
// range gauge ("有效飞行距离"), crimson "即将中断连线" warning banner,
// floating "灵" marker, launch iris pulse, and damage shatter glitch!
// =========================================================================

inline void drawScoutHud(Renderer& r, const ButterflyRuntime& bf, Vec2 heroPos,
                         Vec2 camPos, float viewW, float viewH, float maxDist, float gTime) {
    // 1. Launch iris wave & teal-gold activation pulse
    if (bf.summonFlash > 0.01f) {
        float sf = bf.summonFlash;
        float grow = vfx_shapes::easeOutExpo(1.0f - sf);
        float cx = clampf(bf.pos.x - camPos.x, 80.0f, viewW - 80.0f);
        float cy = clampf(bf.pos.y - camPos.y, 80.0f, viewH - 80.0f);
        float ringR = 24.0f + grow * 360.0f;
        r.drawRect(0.0f, 0.0f, viewW, viewH, Color{0.16f, 0.72f, 0.74f, 0.16f * sf}, false);
        vfx_shapes::drawRingPx(r, cx, cy, ringR, 2.8f * sf + 0.8f, kJadeMid.withAlpha(0.72f * sf), false);
        r.drawPolyOutline(cx, cy, ringR * 0.72f, ringR * 0.72f, 4, kPi * 0.25f,
                          1.6f * sf + 0.5f, aegis_vfx::kGoldTrim.withAlpha(0.55f * sf), false);
    }

    // 2. Forced disconnect shatter / glitch bars (vermilion on damage, amber on range snap)
    if (bf.snapFlash > 0.01f) {
        float f = bf.snapFlash;
        Color gc = bf.snapWasHit ? kWarnRed : kWarnAmber;
        r.drawRect(0.0f, 0.0f, viewW, viewH, gc.withAlpha((bf.snapWasHit ? 0.26f : 0.16f) * f * f), false);
        // Crisp horizontal digital interference tears
        for (int i = 0; i < 6; ++i) {
            float ry = vfx_shapes::detRand(i * 19 + static_cast<int>(gTime * 60.0f)) * viewH;
            float rh = 2.0f + vfx_shapes::detRand(i * 23 + 3) * 8.0f;
            float rw = (0.30f + 0.65f * vfx_shapes::detRand(i * 31 + 7)) * viewW;
            float rx = vfx_shapes::detRand(i * 37 + 11) * (viewW - rw);
            Color barC = (i & 1) ? kJadeMid.withAlpha(0.32f * f) : gc.withAlpha(0.45f * f);
            r.drawRect(rx, ry, rw, rh, barC, false);
        }
        // Double border jolt
        r.drawRect(0.0f, 0.0f, viewW, 3.5f, gc.withAlpha(0.85f * f), false);
        r.drawRect(0.0f, viewH - 3.5f, viewW, 3.5f, gc.withAlpha(0.85f * f), false);
    }

    float a = vfx_shapes::easeOutCubic(clampf(bf.modeAnim * 1.15f, 0.0f, 1.0f));
    if (a <= 0.02f) return;

    const float warn = bf.warn;
    const float slide = (1.0f - a) * 26.0f;
    Color gold     = lerpColor({0.90f, 0.84f, 0.60f, 1.0f}, kWarnAmber, warn * 0.45f);
    Color goldDim  = gold.withAlpha(0.44f * a);
    Color goldMain = gold.withAlpha(0.78f * a);
    Color jadeDot  = lerpColor(kJadeBright, kWarnRed, warn).withAlpha(0.88f * a);

    // 3. Symmetrical pale-gold Taopunk vertical circuit sidebars (left & right!)
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        float bx = (side < 0) ? (40.0f - slide) : (viewW - 40.0f + slide);
        float inX = bx - s * 10.0f;

        // Primary vertical spine + stepped inner shoulder bracket
        r.drawLine({bx, 74.0f}, {bx, 188.0f}, 1.2f, goldDim, false);
        r.drawLine({bx, 188.0f}, {inX, 198.0f}, 1.2f, goldMain, false);
        r.drawLine({inX, 198.0f}, {inX, 342.0f}, 1.4f, goldMain, false);
        r.drawLine({inX, 342.0f}, {bx, 352.0f}, 1.2f, goldMain, false);
        r.drawLine({bx, 352.0f}, {bx, 466.0f}, 1.2f, goldDim, false);

        // Parallel secondary hairline + tiny right-angle corner notches
        float outX = bx + s * 7.0f;
        r.drawLine({outX, 146.0f}, {outX, 250.0f}, 1.0f, goldDim, false);
        r.drawLine({outX, 290.0f}, {outX, 394.0f}, 1.0f, goldDim, false);
        r.drawLine({bx, 74.0f}, {bx + s * 12.0f, 74.0f}, 1.2f, goldMain, false);
        r.drawLine({bx, 466.0f}, {bx + s * 12.0f, 466.0f}, 1.2f, goldMain, false);

        // Delicate parallel Morse-like dash ticks (signature Nine Sols HUD detail!)
        for (int k = 0; k < 4; ++k) {
            float ty = 212.0f + static_cast<float>(k) * 14.0f;
            float dw = (k == 1 || k == 2) ? 6.0f : 3.0f;
            r.drawLine({bx + s * 2.0f, ty}, {bx + s * (2.0f + dw), ty}, 1.2f, goldMain, false);
        }
        r.drawCircle(inX, 270.0f, 2.2f, jadeDot, false);
        r.drawCircle(bx, 118.0f, 1.5f, goldMain, false);
        r.drawCircle(bx, 422.0f, 1.5f, goldMain, false);
    }

    // 4. Top-center geometric double-box Taopunk seal motif (回字纹)
    float midX = viewW * 0.5f;
    float topY = 26.0f - slide * 0.45f;
    r.drawLine({midX - 104.0f, topY}, {midX - 30.0f, topY}, 1.0f, goldDim, false);
    r.drawLine({midX + 30.0f, topY}, {midX + 104.0f, topY}, 1.0f, goldDim, false);
    auto drawFretBox = [&](float ox) {
        r.drawRect(ox - 9.0f, topY - 4.5f, 18.0f, 1.2f, goldMain, false);
        r.drawRect(ox - 9.0f, topY + 3.5f, 18.0f, 1.2f, goldMain, false);
        r.drawRect(ox - 9.0f, topY - 4.5f, 1.2f, 9.0f, goldMain, false);
        r.drawRect(ox + 7.8f, topY - 4.5f, 1.2f, 9.0f, goldMain, false);
        r.drawRect(ox - 3.5f, topY - 1.2f, 7.0f, 2.4f, goldDim, false);
    };
    drawFretBox(midX - 13.0f);
    drawFretBox(midX + 13.0f);
    r.drawRotatedRect(midX, topY, 3.6f, 3.6f, kPi * 0.25f, jadeDot, false);

    // 5. Floating translucent holographic tag ("灵") right above the Nymph in UI space
    if (bf.active) {
        Vec2 sp{bf.pos.x - camPos.x, bf.pos.y - camPos.y - 24.0f};
        if (sp.x > 16.0f && sp.x < viewW - 16.0f && sp.y > 16.0f && sp.y < viewH - 16.0f) {
            Color tagCol = lerpColor({0.84f, 0.98f, 0.96f, 0.62f * a}, kWarnRed.withAlpha(0.85f * a), warn);
            r.drawTextUtf8CenteredY("灵", sp.x, sp.y, 10.6f, tagCol, TextAlign::Center, false);
        }
    }

    // 6. Upper-center crimson warning banner ("即将中断连线") flanked by gold double bars
    if (bf.active && warn > 0.08f) {
        float pulse = 0.72f + 0.28f * std::sin(gTime * (8.0f + warn * 12.0f));
        float wa = clampf((warn - 0.08f) / 0.24f, 0.0f, 1.0f) * a;
        float bw = 210.0f, bh = 28.0f, wy = 50.0f;
        const float half = bw * 0.5f;
        r.drawRectGradH(midX - half, wy, half, bh,
                        Color{0.58f, 0.06f, 0.08f, 0.04f * wa},
                        Color{0.72f, 0.10f, 0.12f, 0.68f * wa * pulse}, false);
        r.drawRectGradH(midX, wy, half, bh,
                        Color{0.72f, 0.10f, 0.12f, 0.68f * wa * pulse},
                        Color{0.58f, 0.06f, 0.08f, 0.04f * wa}, false);
        // Double gold flank bars
        for (int side = -1; side <= 1; side += 2) {
            float fx = midX + static_cast<float>(side) * (bw * 0.5f - 10.0f);
            r.drawRect(fx, wy - 2.0f, 1.6f, bh + 4.0f, gold.withAlpha(0.86f * wa), false);
            r.drawRect(fx + static_cast<float>(side) * 4.0f, wy + 2.0f, 1.0f, bh - 4.0f, gold.withAlpha(0.54f * wa), false);
        }
        r.drawTextUtf8CenteredY("即将中断连线", midX, wy + bh * 0.5f, 12.8f,
                                Color{1.0f, 0.96f, 0.92f, 0.96f * wa * pulse}, TextAlign::Center, true);
    }

    // 7. Bottom-center stepped-bracket range gauge ("有效飞行距离") matching Nine Sols!
    float dist = (bf.pos - heroPos).len();
    float frac = clampf(1.0f - dist / std::max(1.0f, maxDist), 0.0f, 1.0f);
    float barW = 296.0f, barH = 7.0f;
    float barX = midX - barW * 0.5f;
    float barY = viewH - 56.0f + slide * 0.5f;

    // Stepped bracket shoulders extending left & right + delicate curled hooks above ends
    r.drawLine({barX - 44.0f, barY + barH * 0.5f}, {barX - 16.0f, barY + barH * 0.5f}, 1.2f, goldDim, false);
    r.drawLine({barX - 16.0f, barY + barH * 0.5f}, {barX - 6.0f, barY - 3.5f}, 1.2f, goldMain, false);
    r.drawLine({barX - 6.0f, barY - 3.5f}, {barX + barW + 6.0f, barY - 3.5f}, 1.2f, goldMain, false);
    r.drawLine({barX + barW + 6.0f, barY - 3.5f}, {barX + barW + 16.0f, barY + barH * 0.5f}, 1.2f, goldMain, false);
    r.drawLine({barX + barW + 16.0f, barY + barH * 0.5f}, {barX + barW + 44.0f, barY + barH * 0.5f}, 1.2f, goldDim, false);
    // Lower cradle line
    r.drawLine({barX - 6.0f, barY + barH + 3.5f}, {barX + barW + 6.0f, barY + barH + 3.5f}, 1.1f, goldDim, false);
    // Curled corner hooks (subtle S/fret accents above left & right shoulders)
    for (int side = -1; side <= 1; side += 2) {
        float hx = midX + static_cast<float>(side) * (barW * 0.5f - 22.0f);
        float s = static_cast<float>(side);
        r.drawLine({hx, barY - 9.0f}, {hx + s * 14.0f, barY - 9.0f}, 1.1f, goldMain, false);
        r.drawLine({hx, barY - 9.0f}, {hx, barY - 5.5f}, 1.1f, goldMain, false);
    }

    // Gauge track & cream-ivory -> crimson energy fill
    r.drawRect(barX, barY, barW, barH, {0.025f, 0.055f, 0.075f, 0.72f * a}, false);
    Color fillCol = lerpColor({0.95f, 0.90f, 0.68f, 0.94f * a}, kWarnRed.withAlpha(0.96f * a), warn);
    float fillW = barW * frac;
    if (fillW > 1.0f) {
        r.drawRectGradV(midX - fillW * 0.5f, barY + 1.0f, fillW, barH - 2.0f,
                        lerpColor(fillCol, {1.0f, 1.0f, 1.0f, fillCol.a}, 0.35f), fillCol, false);
    }

    // Centered label "有效飞行距离"
    r.drawTextUtf8CenteredY("有效飞行距离", midX, barY + 21.0f, 11.4f,
                            lerpColor({0.84f, 0.88f, 0.88f, 0.88f * a}, kWarnRed.withAlpha(0.94f * a), warn * 0.7f),
                            TextAlign::Center, false);

    // Subtle bottom-right control hints (minimalist like Nine Sols' [Shift] 闪避!)
    r.drawTextUtf8CenteredY("[左摇杆] 飞行   ·   [L2 / B] 回归", viewW - 62.0f, barY + 21.0f, 10.6f,
                            {0.78f, 0.86f, 0.86f, 0.72f * a}, TextAlign::Right, false);
}

} // namespace gd::butterfly_vfx
