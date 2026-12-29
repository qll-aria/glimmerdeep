#pragma once

#include "entities.h"
#include "hero_anim.h"
#include "ui_chrome.h"
#include "game/render/vfx_shapes.h"
#include "game/render/aegis_vfx_shapes.h"
#include "game/render/astral_vfx_shapes.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace gd::ui {

inline const char* getSkillSubtitleTag(SkillId sk) {
    switch (sk) {
        case SkillId::SilkHarpoon:      return "织丝灵印 · 零耗能位移绝学";
        case SkillId::ThreadStorm:      return "织丝灵印 · 周身范围绞杀";
        case SkillId::CrossStitch:      return "织丝灵印 · 瞬闪穿刺破盾";
        case SkillId::SilkStep:         return "织丝灵印 · 后跃空翻反击";
        case SkillId::SilkSnare:        return "织丝灵印 · 控场束缚陷阱";
        case SkillId::PhantomFlurry:    return "织丝灵印 · 无敌五段连刺";
        case SkillId::TaiChiParry:      return "玄罡灵印 · 零耗精准防反";
        case SkillId::TalismanBlast:    return "玄罡灵印 · 贴符引爆清算";
        case SkillId::LumenSlam:        return "玄罡灵印 · 破盾砸地重击";
        case SkillId::UnboundedCounter: return "玄罡灵印 · 清弹破防震波";
        case SkillId::VajraAegis:       return "玄罡灵印 · 护体反震道罡";
        case SkillId::MountainBreaker:  return "玄罡灵印 · 蓄力破墙镇印";
        case SkillId::OriBash:          return "星咏灵印 · 零耗借力弹射";
        case SkillId::VengefulSpirit:   return "星咏灵印 · 远距穿透光波";
        case SkillId::AbyssShriek:      return "星咏灵印 · 贯天对空光柱";
        case SkillId::SpiritSentry:     return "星咏灵印 · 自动索敌星灵";
        case SkillId::BlinkArrow:       return "星咏灵印 · 射箭瞬移爆发";
        case SkillId::StarfallNova:     return "星咏灵印 · 陨星全域轰炸";
        default:                        return "灵诀奥义";
    }
}

struct SkillSynergyInfo {
    std::string text;
    bool hasActiveSynergy = false;
};

// Evaluates exact real-time Jade synergies matching game/combat/* so Shrine UI stays 100% truthful
inline SkillSynergyInfo evaluateSkillSynergy(SkillId sk, uint32_t jadeMask, StyleId curStyle) {
    auto hasJ = [&](JadeId id) -> bool {
        return (jadeMask & (1u << static_cast<int>(id))) != 0u;
    };

    std::string active;
    auto addAct = [&](const char* item) {
        if (!active.empty()) active += " · ";
        active += item;
    };

    if (hasJ(JadeId::FlowingSilk)) {
        addAct("流光(冷却-30%)");
    }

    // ShamanStone applies to every Soul-costing skill (+35% range, +2 damage per hit) — same rule as Game::soulSkillBonus/skillRangeScale
    bool shamanApplies = (getSkillBaseSoulCost(sk) > 0);
    if (shamanApplies && hasJ(JadeId::ShamanStone)) {
        addAct("苍白星(范围+35%/伤+2)");
    }
    if (sk == SkillId::SilkHarpoon && hasJ(JadeId::SkyDancer)) {
        addAct("御风(命中移速+25%)");
    }
    if (sk == SkillId::TaiChiParry && hasJ(JadeId::HedgehogJade)) {
        addAct("刺猬(弹反+3内伤)");
    }
    if (sk == SkillId::TaiChiParry && hasJ(JadeId::SoulCatcher)) {
        addAct("灵魂涌动(回灵+55%)");
    }
    if ((sk == SkillId::SilkSnare || sk == SkillId::TalismanBlast) && hasJ(JadeId::StasisJade)) {
        addAct("定身符(控场+0.8s)");
    }
    if (curStyle == StyleId::Astral && getSkillBaseSoulCost(sk) > 0 && active.empty()) {
        addAct("星咏被动(耗灵-5)");
    }

    if (!active.empty()) {
        return {"灵玉联动：" + active, true};
    }

    // Gentle non-cluttered build tip when no matching Jade is equipped yet
    if (sk == SkillId::SilkHarpoon)      return {"契合灵玉推荐：流光灵玉 · 凌空御风玉", false};
    if (sk == SkillId::TaiChiParry)      return {"契合灵玉推荐：刺猬反击玉 · 灵魂涌动玉", false};
    if (sk == SkillId::TalismanBlast)    return {"契合灵玉推荐：定身玄符玉 · 苍白星玉", false};
    if (sk == SkillId::SilkSnare)        return {"契合灵玉推荐：定身玄符玉 · 流光灵玉", false};
    if (sk == SkillId::OriBash)          return {"契合灵玉推荐：流光灵玉（弹射额外回灵）", false};
    if (shamanApplies)                   return {"契合灵玉推荐：苍白星玉 · 流光灵玉", false};
    return {"契合灵玉推荐：流光灵玉（全灵诀冷却 -30%）", false};
}

namespace detail {

inline int previewClipFrame(YimuClipId clip, float localTime) {
    const auto& m = getYimuClipMeta(clip);
    if (m.frameCount <= 1) return m.startFrame;
    int raw = std::max(0, static_cast<int>(localTime * m.fps));
    if (m.loop) {
        if (raw < m.frameCount) return m.startFrame + raw;
        int loopLen = std::max(1, m.frameCount - m.loopStart);
        return m.startFrame + m.loopStart + ((raw - m.loopStart) % loopLen);
    }
    return m.startFrame + std::min(raw, m.frameCount - 1);
}

inline float smooth01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float loopEnvelope(float u, float fadeIn = 0.08f, float fadeOut = 0.12f) {
    float aIn  = clampf(u / std::max(0.001f, fadeIn), 0.0f, 1.0f);
    float aOut = clampf((1.0f - u) / std::max(0.001f, fadeOut), 0.0f, 1.0f);
    return std::min(aIn, aOut);
}

inline void drawUiStar4(Renderer& r, float x, float y, float rad, const Color& c, float rot) {
    vfx_shapes::drawStar4(r, x, y, rad, c, rot, false, 0.32f);
}

} // namespace detail

// Modular live 18-skill 亦木 martial-arts demonstration window for Plan B right showcase card.
// Strictly bounded inside [stageX..stageX+stageW, stageY..stageY+stageH]; zero leaks into world state.
inline void renderSkillPreviewStage(Renderer& r, SkillId sk, StyleId style,
                                    float stageX, float stageY, float stageW, float stageH,
                                    float timeSec, bool unlocked, float alpha) {
    if (alpha <= 0.01f) return;

    Color accent = (style == StyleId::Silk)  ? Color{0.42f, 0.98f, 0.94f, 1.0f}
                 : (style == StyleId::Aegis) ? Color{1.00f, 0.82f, 0.34f, 1.0f}
                                             : Color{0.54f, 0.88f, 1.00f, 1.0f};

    // 1. Framed dark-obsidian miniature dojo backdrop + hairline gold border + moonlit floor rule
    drawBezelPill(r, stageX, stageY, stageW, stageH,
                  {0.024f, 0.046f, 0.088f, 0.95f},
                  {0.012f, 0.024f, 0.050f, 0.97f},
                  kGoldDim.withAlpha(0.72f), alpha);

    float cx = stageX + stageW * 0.5f;
    float cy = stageY + stageH * 0.50f;
    float floorY = stageY + stageH - 22.0f;
    float leftX  = stageX + 76.0f;
    float rightX = stageX + stageW - 64.0f;

    r.drawSoftGlow(cx, cy + 4.0f, 134.0f, accent.withAlpha(0.14f * alpha));
    drawHorizontalRule(r, stageX + 20.0f, floorY + 2.0f, stageW - 40.0f, 1.1f,
                       {0.58f, 0.74f, 0.88f, 0.34f * alpha}, 0.0f);

    r.drawTextUtf8("演武观想 · 实时招式演示", stageX + 12.0f, stageY + 8.0f, 9.8f,
                   kGoldDim.withAlpha(0.86f * alpha), TextAlign::Left, false);
    if (!unlocked) {
        drawBezelPill(r, stageX + stageW - 88.0f, stageY + 7.0f, 78.0f, 17.0f,
                      {0.08f, 0.05f, 0.08f, 0.92f}, {0.04f, 0.03f, 0.05f, 0.95f},
                      {0.76f, 0.62f, 0.44f, 0.75f}, alpha);
        r.drawTextUtf8CenteredY("未参悟 · 预览", stageX + stageW - 49.0f, stageY + 15.5f, 9.2f,
                                kGold.withAlpha(0.92f * alpha), TextAlign::Center, false);
    }

    // Dim preview softly when locked so the player can preview moves cleanly without implying unlocked
    float visA = (unlocked ? 1.0f : 0.68f) * alpha;
    constexpr float kHeroH = 66.0f;

    auto drawHero = [&](YimuClipId clip, float clipT, float hx, float hy, bool facingRight,
                        bool alignFeet, float aMul = 1.0f, Color tint = {1.f, 1.f, 1.f, 1.f}) {
        int fi = detail::previewClipFrame(clip, clipT);
        r.drawUiYimuFrame(fi, hx, hy, kHeroH, facingRight, alignFeet, tint.withAlpha(tint.a * visA * aMul));
    };

    auto drawTargetCrystal = [&](float tx, float ty, float hitFlash, float aMul = 1.0f) {
        Color c = lerpColor({0.46f, 0.62f, 0.80f, 0.82f}, {1.0f, 0.62f, 0.38f, 1.0f}, hitFlash);
        r.drawSoftGlow(tx, ty, 24.0f + hitFlash * 16.0f, c.withAlpha((0.28f + 0.38f * hitFlash) * visA * aMul));
        r.drawPoly(tx, ty, 8.5f, 12.5f, 4, 0.0f, c.withAlpha(0.88f * visA * aMul), false);
        r.drawPolyOutline(tx, ty, 12.0f, 15.5f, 4, 0.0f, 1.4f, kIvory.withAlpha((0.45f + 0.50f * hitFlash) * visA * aMul), false);
    };

    // 2. Per-skill looping miniature choreography (all 18 skills!)
    constexpr float kPeriod = 1.85f;
    float cyc = std::fmod(std::max(0.0f, timeSec), kPeriod);
    float u = cyc / kPeriod;
    float env = detail::loopEnvelope(u, 0.07f, 0.11f);

    switch (sk) {
        case SkillId::SilkHarpoon: {
            // Upright throw -> UV-unrolled golden silk + ornate needle -> hit glint -> upright zip!
            float targetX = rightX - 4.0f;
            float targetY = floorY - 26.0f;
            float heroX = leftX;
            float heroY = floorY;
            float hitFlash = 0.0f;

            if (u < 0.34f) {
                float p = detail::smooth01(u / 0.34f);
                heroX = lerpf(leftX, leftX + 12.0f, p);
                drawHero(YimuClipId::HarpoonThrow, cyc, heroX, heroY, true, true, env);
                float tipX = lerpf(heroX + 34.0f, targetX - 6.0f, p);
                float needleLen = 58.0f;
                float pommelX = tipX - needleLen * 0.94f;
                float handX = heroX + 10.0f;
                if (pommelX - handX > 4.0f) {
                    float vf = clampf((pommelX - handX) / 180.0f, 0.10f, 1.0f);
                    YimuVfxId sp = ((static_cast<int>(timeSec * 12.0f) & 1) == 0) ? YimuVfxId::GoldSilkSparkleA : YimuVfxId::GoldSilkSparkleB;
                    r.drawUiYimuVfxSpan(YimuVfxId::GoldSilkCore, {handX, targetY}, {pommelX, targetY}, 6.2f, 0.0f, 1.0f, {1.f, 0.96f, 0.88f, 0.90f * visA * env});
                    r.drawUiYimuVfxSpan(sp, {handX, targetY}, {pommelX, targetY}, 12.5f, 0.0f, vf, {1.f, 0.97f, 0.86f, 0.90f * visA * env});
                }
                YimuVfxId nid = (p < 0.55f) ? YimuVfxId::ThrownNeedleMotion : YimuVfxId::ThrownNeedle;
                float nh = needleLen / std::max(1.0f, getYimuVfxRect(nid).aspect);
                r.drawUiYimuVfx(nid, tipX - needleLen * 0.5f, targetY, needleLen, nh, false, false, 0.0f, {1.f, 1.f, 1.f, visA * env});
                float tw = 0.5f + 0.5f * std::sin(timeSec * 40.0f);
                detail::drawUiStar4(r, tipX - 5.5f, targetY - 2.8f, 4.2f + 2.4f * tw,
                                    {1.0f, 0.94f, 0.70f, 0.78f * visA * env}, timeSec * 2.0f);
            } else if (u < 0.72f) {
                float p = detail::smooth01((u - 0.34f) / 0.38f);
                hitFlash = clampf(1.0f - (u - 0.34f) / 0.18f, 0.0f, 1.0f);
                heroX = lerpf(leftX + 12.0f, targetX - 42.0f, p);
                drawHero(YimuClipId::HarpoonZip, cyc, heroX, heroY, true, true, env);
                float tipX = targetX - 4.0f;
                float needleLen = 58.0f;
                float pommelX = tipX - needleLen * 0.94f;
                float handX = heroX + 10.0f;
                if (pommelX - handX > 4.0f) {
                    float vf = clampf((pommelX - handX) / 180.0f, 0.10f, 1.0f);
                    YimuVfxId sp = ((static_cast<int>(timeSec * 12.0f) & 1) == 0) ? YimuVfxId::GoldSilkSparkleA : YimuVfxId::GoldSilkSparkleB;
                    r.drawUiYimuVfxSpan(YimuVfxId::GoldSilkCore, {handX, targetY}, {pommelX, targetY}, 7.2f, 0.0f, 1.0f, {1.f, 0.96f, 0.88f, 0.95f * visA * env});
                    r.drawUiYimuVfxSpan(sp, {handX, targetY}, {pommelX, targetY}, 13.5f, 1.0f - vf, 1.0f, {1.f, 0.97f, 0.86f, 0.92f * visA * env});
                }
                float nh = needleLen / std::max(1.0f, getYimuVfxRect(YimuVfxId::ThrownNeedle).aspect);
                r.drawUiYimuVfx(YimuVfxId::ThrownNeedle, tipX - needleLen * 0.5f, targetY, needleLen, nh, false, false, 0.0f, {1.f, 1.f, 1.f, visA * env});
                {
                    float tw = 0.5f + 0.5f * std::sin(timeSec * 40.0f);
                    detail::drawUiStar4(r, tipX - 5.5f, targetY - 2.8f, 4.2f + 2.4f * tw,
                                        {1.0f, 0.94f, 0.70f, 0.78f * visA * env}, timeSec * 2.0f);
                    if (pommelX - handX > 24.0f) {
                        float f = std::fmod(timeSec * 5.0f, 1.0f);
                        detail::drawUiStar4(r, lerpf(handX, pommelX, f), targetY, 3.8f,
                                            {1.0f, 0.90f, 0.60f, 0.68f * visA * env}, 0.0f);
                    }
                }
                if (hitFlash > 0.05f) {
                    r.drawUiYimuVfx(YimuVfxId::HitSpark0, tipX, targetY, 34.0f * (1.2f - 0.3f * hitFlash), 28.0f, false, false, 0.0f,
                                    {1.0f, 0.92f, 0.78f, hitFlash * visA});
                }
            } else {
                // Signature Vault-Flip hop off the hooked crystal!
                float p = (u - 0.72f) / 0.28f;
                heroX = lerpf(targetX - 42.0f, targetX - 18.0f, p);
                heroY = floorY - std::sin(p * kPi) * 26.0f;
                drawHero(YimuClipId::DoubleJump, cyc - 0.72f * kPeriod, heroX, heroY, true, true, env);
            }
            drawTargetCrystal(targetX, targetY, hitFlash, env);
            break;
        }
        case SkillId::ThreadStorm: {
            // Synced with combat renderSilkStormVfx + shared pose helper (bounded inside stage bezel)
            bool inSeq = (u >= 0.04f && u < 0.80f);
            float age = inSeq ? clampf((u - 0.04f) / 0.76f, 0.0f, 1.0f) * 0.48f : 0.48f;
            float simTimer = 0.48f - age;
            float pulse = 0.0f;
            for (int k = 0; k < 4; ++k) {
                float dtk = age - static_cast<float>(k) * 0.12f;
                if (dtk >= 0.0f && dtk < 0.4f) pulse = std::max(pulse, std::exp(-dtk * 15.0f));
            }
            float fade = inSeq ? ((age < 0.36f) ? 1.0f : clampf(1.0f - (age - 0.36f) / 0.12f, 0.0f, 1.0f)) : 0.0f;
            float scx = cx, scy = stageY + 80.0f, footY = scy + 24.0f;

            if (inSeq && fade > 0.03f) {
                float grow = detail::smooth01(clampf(age / 0.07f, 0.0f, 1.0f));
                r.drawSoftGlow(scx, scy, 66.0f * env, {1.0f, 0.62f, 0.28f, 0.20f * fade * visA});
                float d1 = (86.0f + 8.0f * pulse) * grow;
                float d2 = d1 * 0.68f;
                float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::VineFlameRing).aspect);
                r.drawUiYimuVfx(YimuVfxId::VineFlameRing, scx, scy, d1 * asp, d1, false, false, age * 6.5f,
                                {1.f, 1.f, 1.f, 0.88f * fade * visA});
                r.drawUiYimuVfx(YimuVfxId::VineFlameRing, scx, scy, d2 * asp, d2, true, false, -age * 9.0f,
                                {1.f, 0.91f, 0.69f, 0.58f * fade * visA});

                float fling = (age > 0.36f) ? (age - 0.36f) * 150.0f : 0.0f;
                float R = (44.0f + 9.0f * pulse) * grow + fling;
                r.drawRing(scx, scy, R * 0.82f, 0.05f, {1.0f, 0.80f, 0.45f, 0.26f * fade * visA}, false);
                for (int k = 0; k < 6; ++k) {
                    float ang = age * 16.5f + static_cast<float>(k) * (kTwoPi / 6.0f);
                    float ax = scx + std::cos(ang) * R, ay = scy + std::sin(ang) * R;
                    YimuVfxId nm = (k % 2 == 0) ? YimuVfxId::SlashArcSide : YimuVfxId::SlashArcHeavy;
                    float w = (k % 2 == 0) ? 40.0f : 35.0f;
                    float a2 = std::max(0.1f, getYimuVfxRect(nm).aspect);
                    r.drawUiYimuVfx(nm, ax, ay, w, w / a2, false, false, ang + kPi * 0.5f + 0.15f,
                                    {1.f, 1.f, 1.f, 0.95f * fade * visA});
                }
                // 4 tick rings synchronized with combat pulse ticks
                for (int k = 0; k < 4; ++k) {
                    float tkAge = age - static_cast<float>(k) * 0.12f;
                    if (tkAge < 0.0f || tkAge >= 0.26f) continue;
                    float tu = tkAge / 0.26f;
                    float rr = lerpf(24.0f, 58.0f, 1.0f - (1.0f - tu) * (1.0f - tu));
                    r.drawRing(scx, scy, rr, 0.05f, {1.0f, 0.88f, 0.52f, (1.0f - tu) * 0.80f * visA}, false);
                }
            }

            int poseFi = 0;
            bool af = true;
            if (!inSeq || !getThreadStormPoseFrame(simTimer, poseFi, af)) {
                poseFi = detail::previewClipFrame(inSeq ? YimuClipId::CastSkill : YimuClipId::Idle, inSeq ? age : 0.0f);
            }
            r.drawUiYimuFrame(poseFi, scx, footY, kHeroH, true, af, {1.f, 1.f, 1.f, visA * env});
            break;
        }
        case SkillId::CrossStitch: {
            // Synced with combat renderSilkCrossVfx: blink wake + cross-stitch knots + staggered short thrust blades
            float sx = leftX + 6.0f, ex = rightX - 18.0f;
            float dashP = detail::smooth01(clampf(u / 0.10f, 0.0f, 1.0f));
            float hx = lerpf(sx, ex, dashP);
            bool dashing = (u < 0.10f);
            float wakeA = clampf(1.0f - u / 0.36f, 0.0f, 1.0f);
            if (wakeA > 0.02f) {
                for (int j = -1; j <= 1; ++j) {
                    r.drawLine({sx + 8.0f, floorY - 26.0f + j * 6.0f}, {hx + 4.0f, floorY - 26.0f + j * 11.0f},
                               1.3f, {1.0f, 0.84f, 0.48f, 0.45f * wakeA * visA}, false);
                }
            }
            drawHero(dashing ? YimuClipId::Dash : YimuClipId::Idle, dashing ? (u * kPeriod) : 0.0f, hx, floorY, true, true, env);
            for (int k = -1; k <= 1; ++k) {
                float boomU = 0.28f + static_cast<float>(k + 1) * 0.11f;
                Vec2 a{sx + 10.0f, floorY - 26.0f + k * 12.0f}, b{ex - 6.0f, floorY - 26.0f - k * 12.0f};
                float dx = b.x - a.x, dy = b.y - a.y;
                float len = std::sqrt(dx * dx + dy * dy);
                if (len < 8.0f) continue;
                float ang = std::atan2(dy, dx), ux = dx / len, uy = dy / len, nx = -uy, ny = ux;
                if (u < boomU && u > 0.06f) {
                    r.drawUiYimuVfxSpan(YimuVfxId::GoldSilkCore, a, b, 3.0f, 0.0f, 1.0f, {1.f, 0.95f, 0.86f, 0.88f * visA * env});
                    for (float s = 10.0f; s < len - 8.0f; s += 14.0f) {
                        float px = a.x + ux * s, py = a.y + uy * s;
                        r.drawLine({px - ux * 2.2f - nx * 2.4f, py - uy * 2.2f - ny * 2.4f},
                                   {px + ux * 2.2f + nx * 2.4f, py + uy * 2.2f + ny * 2.4f},
                                   1.0f, {1.0f, 0.91f, 0.69f, 0.78f * visA * env}, false);
                        r.drawLine({px - ux * 2.2f + nx * 2.4f, py - uy * 2.2f + ny * 2.4f},
                                   {px + ux * 2.2f - nx * 2.4f, py + uy * 2.2f - ny * 2.4f},
                                   1.0f, {1.0f, 0.91f, 0.69f, 0.78f * visA * env}, false);
                    }
                } else if (u >= boomU && u < boomU + 0.26f) {
                    float secAge = (u - boomU) * kPeriod;
                    float thrustFade = (secAge < 0.15f) ? clampf(1.0f - secAge * 0.8f, 0.0f, 1.0f)
                                                        : clampf(1.0f - (secAge - 0.15f) / 0.12f, 0.0f, 1.0f);
                    float fa = thrustFade * visA * env;
                    float bias = (k < 0) ? 0.30f : ((k > 0) ? 0.70f : 0.50f);
                    float mx = lerpf(a.x, b.x, bias), my = lerpf(a.y, b.y, bias);
                    float w = len * 0.58f;
                    float asp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashThrust).aspect);
                    r.drawUiYimuVfx(YimuVfxId::SlashThrust, mx, my, w, (w / asp) * 1.25f, false, false, ang, {1.f, 1.f, 1.f, fa});
                    r.drawLine(a, b, 1.6f, {0.92f, 1.0f, 0.99f, fa * 0.9f}, false);
                    // Perpendicular silver-cyan cross-stitch glint (matches combat)
                    float pxA = std::cos(ang + kPi * 0.5f) * 14.0f, pyA = std::sin(ang + kPi * 0.5f) * 14.0f;
                    r.drawLine({mx - pxA, my - pyA}, {mx + pxA, my + pyA}, 1.6f, {0.71f, 0.98f, 0.96f, fa * 0.9f}, false);
                }
            }
            break;
        }
        case SkillId::SilkStep: {
            // Synced with combat: backflip silk ribbons + hand-painted ThrownNeedle projectiles with silk tails
            float p = detail::smooth01(u / 0.55f);
            float hx = lerpf(cx + 22.0f, leftX + 8.0f, p);
            float hy = floorY - std::sin(p * kPi) * 30.0f;
            if (u < 0.65f) {
                for (int s = 1; s <= 5; ++s) {
                    float tp = clampf(p - s * 0.08f, 0.0f, 1.0f);
                    float txp = lerpf(cx + 22.0f, leftX + 8.0f, tp);
                    float typ = floorY - std::sin(tp * kPi) * 30.0f;
                    r.drawLine({txp + 2.0f, typ - 4.0f}, {hx + 8.0f, hy - 2.0f}, 1.3f,
                               {1.0f, 0.86f, 0.57f, 0.42f * (1.0f - s / 6.0f) * visA}, false);
                }
            }
            drawHero(u < 0.58f ? YimuClipId::DoubleJump : YimuClipId::Idle, cyc, hx, hy, true, true, env);
            if (u > 0.12f && u < 0.88f) {
                float bp = (u - 0.12f) / 0.76f;
                float nasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::ThrownNeedle).aspect);
                for (int k = -1; k <= 1; ++k) {
                    float px = lerpf(cx + 26.0f, rightX + 6.0f, bp);
                    float py = (floorY - 28.0f) + k * (14.0f + 10.0f * bp) - std::sin(bp * kPi) * 10.0f;
                    float vy = k * 12.0f - std::cos(bp * kPi) * 10.0f;
                    float ang = std::atan2(vy, rightX - cx + 40.0f);
                    Vec2 tip{px + std::cos(ang) * 12.0f, py + std::sin(ang) * 12.0f};
                    Vec2 tail{px - std::cos(ang) * 22.0f, py - std::sin(ang) * 22.0f};
                    r.drawUiYimuVfxSpan(YimuVfxId::GoldSilkCore, tail, tip, 2.2f, 0.0f, 1.0f, {1.f, 0.92f, 0.72f, (1.0f - bp * 0.5f) * visA * env});
                    float nw = 32.0f;
                    r.drawUiYimuVfx(YimuVfxId::ThrownNeedle, px, py, nw, nw / nasp, false, false, ang, {1.f, 1.f, 1.f, visA * env});
                }
            }
            drawTargetCrystal(rightX, floorY - 26.0f, (u > 0.68f) ? (1.0f - (u - 0.68f) / 0.28f) : 0.0f, env);
            break;
        }
        case SkillId::SilkSnare: {
            // Synced with combat renderSilkSnareVfx: woven seal array + floating needle eye -> 5 gold/cyan silk bands
            drawHero(u < 0.26f ? YimuClipId::CastSkill : YimuClipId::Idle, cyc, leftX + 10.0f, floorY, true, true, env);
            float tx = cx + 44.0f, ty = floorY - 28.0f;
            float openP = detail::smooth01(clampf((u - 0.04f) / 0.18f, 0.0f, 1.0f));
            bool sprung = (u > 0.34f);
            float sp = sprung ? clampf((u - 0.34f) / 0.60f, 0.0f, 1.0f) : 0.0f;
            float release = (sp < 0.78f) ? 1.0f : clampf(1.0f - (sp - 0.78f) / 0.22f, 0.0f, 1.0f);
            if (!sprung && openP > 0.03f) {
                float rad = 34.0f * openP;
                r.drawSoftGlow(tx, ty, rad * 1.3f, {0.48f, 0.96f, 0.86f, 0.22f * openP * visA});
                r.drawRing(tx, ty, rad, 0.06f, {1.0f, 0.86f, 0.52f, 0.88f * openP * visA}, false);
                r.drawRing(tx, ty, rad * 0.8f, 0.05f, {0.62f, 1.0f, 0.92f, 0.65f * openP * visA}, false);
                for (int i = 0; i < 8; ++i) {
                    float a = i * (kTwoPi / 8.0f) + timeSec * 1.4f;
                    r.drawLine({tx + std::cos(a) * rad * 0.55f, ty + std::sin(a) * rad * 0.55f},
                               {tx + std::cos(a + 0.5f) * rad * 0.92f, ty + std::sin(a + 0.5f) * rad * 0.92f},
                               1.0f, (i % 2 == 0) ? Color{1.0f, 0.86f, 0.55f, 0.72f * openP * visA}
                                                  : Color{0.59f, 0.97f, 0.91f, 0.65f * openP * visA}, false);
                }
                float nasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::ThrownNeedle).aspect);
                float nw = 32.0f * openP;
                r.drawUiYimuVfx(YimuVfxId::ThrownNeedle, tx, ty, nw, std::max(4.5f, (nw / nasp) * 1.3f), false, false, kPi * 0.5f,
                                {1.f, 1.f, 1.f, openP * visA});
            }
            drawTargetCrystal(tx, ty, sprung ? (0.5f * release) : 0.0f, env);
            if (sprung && release > 0.03f) {
                float cinch = clampf(sp / 0.16f, 0.0f, 1.0f);
                float rx = lerpf(22.0f, 15.0f, cinch) * (1.5f - 0.5f * release);
                float ry = 4.0f + 2.0f * cinch;
                for (int i = 0; i < 5; ++i) {
                    float yOff = (-8.0f + static_cast<float>(i) * 4.0f) * cinch - 2.0f;
                    Color c = (i % 2 == 0) ? Color{1.0f, 0.86f, 0.54f, 0.92f * release * visA}
                                           : Color{0.61f, 0.97f, 0.91f, 0.85f * release * visA};
                    for (int s = 0; s < 5; ++s) {
                        float t0 = static_cast<float>(s) / 5.0f * kPi, t1 = static_cast<float>(s + 1) / 5.0f * kPi;
                        r.drawLine({tx + std::cos(t0) * rx, ty + yOff + std::sin(t0) * ry},
                                   {tx + std::cos(t1) * rx, ty + yOff + std::sin(t1) * ry}, 1.5f, c, false);
                    }
                }
                r.drawRing(tx, ty - 18.0f, 4.5f * release, 0.25f, {1.0f, 0.86f, 0.5f, 0.9f * release * visA}, false);
            }
            break;
        }
        case SkillId::PhantomFlurry: {
            // Synced with combat renderSilkFlurryVfx + shared pose helper (same y offsets, arcs & finisher)
            float ox = leftX + 42.0f, ty = floorY - 28.0f;
            float span = std::max(90.0f, rightX - ox - 20.0f);
            float farOff = span * 0.72f, nearOff = span * 0.22f;
            bool activeSeq = (u >= 0.05f && u < 0.88f);
            float activeP = clampf((u - 0.05f) / 0.83f, 0.0f, 1.0f);
            float simTimer = activeSeq ? (0.38f * (1.0f - activeP)) : 0.0f;
            float ageSec = activeSeq ? (activeP * 0.38f) : 0.0f;

            static constexpr float kYOff[5] = {-17.f, 6.f, -10.f, 12.f, -3.f}; // combat {-26,8,-14,18,-4} scaled to stage
            static constexpr float kStepT[5] = {0.004f, 0.072f, 0.144f, 0.216f, 0.288f};

            // W-shaped gold silk weave net linking folds that have already struck
            if (activeSeq) {
                Vec2 prevPt{ox, ty};
                for (int s = 0; s < 5; ++s) {
                    if (ageSec < kStepT[s]) break;
                    Vec2 curPt{ox + ((s % 2 == 0) ? farOff : nearOff), ty + kYOff[s]};
                    float g = detail::smooth01(clampf((ageSec - kStepT[s]) / 0.035f, 0.0f, 1.0f));
                    Vec2 endPt{lerpf(prevPt.x, curPt.x, g), lerpf(prevPt.y, curPt.y, g)};
                    r.drawUiYimuVfxSpan(YimuVfxId::GoldSilkCore, prevPt, endPt, 2.6f, 0.0f, 1.0f, {1.f, 0.94f, 0.84f, 0.82f * visA * env});
                    prevPt = curPt;
                }
            }

            drawTargetCrystal(ox + farOff, ty, activeSeq ? 0.55f : 0.0f, env);

            // Slash arcs per strike (same rotations & finisher composition as combat)
            if (activeSeq) {
                for (int s = 0; s < 5; ++s) {
                    float sAge = ageSec - kStepT[s];
                    bool fin = (s == 4);
                    float life = fin ? 0.32f : 0.15f;
                    if (sAge < 0.0f || sAge > life) continue;
                    float sxK = ox + ((s % 2 == 0) ? farOff : nearOff), syK = ty + kYOff[s];
                    float al = clampf(1.0f - sAge / life, 0.0f, 1.0f) * visA * env;
                    float lxT = sAge;
                    if (!fin) {
                        bool far = (s % 2 == 0);
                        YimuVfxId nm = far ? YimuVfxId::SlashArcHeavy : YimuVfxId::SlashArcSide;
                        float w = (far ? 58.0f : 48.0f) * (1.0f + lxT * 1.6f);
                        float asp = std::max(0.1f, getYimuVfxRect(nm).aspect);
                        float rot = far ? (-0.78f + lxT * 1.2f) : (0.86f - lxT * 1.2f);
                        r.drawUiYimuVfx(nm, sxK, syK, w, w / asp, !far, false, rot, {1.f, 1.f, 1.f, al * 0.95f});
                    } else {
                        float fasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::FlameExplosion).aspect);
                        float fw = 62.0f * (0.7f + 0.5f * detail::smooth01(sAge / 0.1f));
                        r.drawUiYimuVfx(YimuVfxId::FlameExplosion, sxK, syK, fw, fw / fasp, false, false, sAge * 2.0f,
                                        {1.f, 1.f, 1.f, al * 0.75f});
                        float w1 = 82.0f, aw = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcHeavy).aspect);
                        r.drawUiYimuVfx(YimuVfxId::SlashArcHeavy, sxK, syK, w1, w1 / aw, false, false, -0.55f, {1.f, 1.f, 1.f, al});
                        r.drawUiYimuVfx(YimuVfxId::SlashArcHeavy, sxK, syK, w1, w1 / aw, false, true, 0.55f, {1.f, 1.f, 1.f, al});
                    }
                }
                // Soft darting phantom at current fold
                int step = std::clamp(static_cast<int>(ageSec / 0.072f), 0, 4);
                float sxK = ox + ((step % 2 == 0) ? farOff : nearOff), syK = ty + kYOff[step];
                drawHero((step % 2 == 0) ? YimuClipId::SlashSide1 : YimuClipId::SlashSide2, 0.06f, sxK, syK,
                         true, false, 0.26f * env, {1.0f, 0.70f, 0.42f, 1.0f});
            }

            int poseFi = getYimuClipMeta(YimuClipId::Idle).startFrame;
            bool af = true;
            if (activeSeq) getPhantomFlurryPoseFrame(simTimer, poseFi, af);
            r.drawUiYimuFrame(poseFi, ox, floorY, kHeroH, true, af, {1.f, 1.f, 1.f, visA * env});
            break;
        }
        case SkillId::TaiChiParry: {
            float hx = cx - 34.0f, hy = floorY, cyP = hy - 26.0f;
            bool parried = (u >= 0.44f);
            float flash = parried ? clampf(1.0f - (u - 0.44f) / 0.28f, 0.0f, 1.0f) : 0.0f;
            if (u > 0.22f && u < 0.72f) {
                float ra = parried ? flash : clampf((u - 0.22f) / 0.16f, 0.0f, 1.0f);
                r.drawSoftGlow(hx, cyP, 48.0f + flash * 18.0f, aegis_vfx::kJadeQi.withAlpha((0.30f + 0.35f * flash) * ra * visA * env));
                aegis_vfx::drawInkBrushArc(r, hx, cyP, 26.0f + flash * 16.0f, -kPi * 0.54f, kPi * 0.54f, 4.0f, aegis_vfx::kJadeBright.withAlpha(ra * visA * env), false);
                aegis_vfx::drawBaguaTicks(r, hx, cyP, 31.0f + flash * 12.0f, 36.0f + flash * 14.0f, timeSec * 2.2f, aegis_vfx::kGoldTrim.withAlpha(0.75f * ra * visA * env), 1.3f, false);
                aegis_vfx::drawTaiChiSeal(r, hx, cyP, 20.0f + flash * 18.0f, -timeSec * 4.5f, 0.78f * ra * visA * env, flash, false);
            }
            drawHero((u > 0.22f && u < 0.72f) ? YimuClipId::Parry : YimuClipId::Idle, cyc, hx, hy, true, true, env);
            if (!parried) {
                float px = lerpf(rightX + 8.0f, hx + 22.0f, u / 0.44f);
                r.drawLine({px, cyP}, {px + 18.0f, cyP}, 4.0f, aegis_vfx::kVermilion.withAlpha(0.45f * visA * env), false);
                r.drawCircle(px, cyP, 8.0f, aegis_vfx::kInkBlack.withAlpha(0.92f * visA * env), false);
                r.drawCircle(px, cyP, 6.2f, aegis_vfx::kVermilion.withAlpha(visA * env), false);
                r.drawCircle(px, cyP, 2.8f, aegis_vfx::kIvoryHot.withAlpha(visA * env), false);
            } else {
                float rp = (u - 0.44f) / 0.56f;
                float px = lerpf(hx + 22.0f, rightX + 12.0f, rp);
                r.drawLine({px - 22.0f, cyP}, {px, cyP}, 6.0f * (1.0f - rp * 0.4f), aegis_vfx::kGoldTrim.withAlpha(0.82f * visA * env), false);
                aegis_vfx::drawStar4(r, px, cyP, 11.0f, aegis_vfx::kIvoryHot.withAlpha(visA * env), timeSec * 12.0f, false);
                if (flash > 0.08f) {
                    float cl = lerpf(16.0f, 56.0f, 1.0f - flash);
                    r.drawLine({hx + 10.0f - cl, cyP - 3.0f}, {hx + 10.0f + cl, cyP + 3.0f}, 3.2f * flash + 1.0f, aegis_vfx::kIvoryHot.withAlpha(flash * visA), false);
                    aegis_vfx::drawInkSplatter(r, hx + 12.0f, cyP, 48.0f, 8, 701, aegis_vfx::kGoldTrim.withAlpha(flash * visA), 1.0f - flash, false);
                }
            }
            break;
        }
        case SkillId::TalismanBlast: {
            float tx = cx + 48.0f, ty = floorY - 26.0f;
            float hx = (u < 0.24f) ? lerpf(leftX, tx - 38.0f, detail::smooth01(u / 0.24f))
                     : (u < 0.55f) ? lerpf(tx - 38.0f, leftX + 20.0f, detail::smooth01((u - 0.24f) / 0.31f))
                                   : (leftX + 20.0f);
            drawHero(u < 0.24f ? YimuClipId::CastSkill : YimuClipId::Idle, cyc, hx, floorY, true, true, env);
            bool boom = (u >= 0.60f);
            float bf = boom ? clampf(1.0f - (u - 0.60f) / 0.34f, 0.0f, 1.0f) : 0.0f;
            drawTargetCrystal(tx, ty, bf, env);
            if (u >= 0.20f && !boom) {
                float p = (u - 0.20f) / 0.40f;
                aegis_vfx::drawInternalCracks(r, tx, ty, (0.3f + 0.7f * p) * visA * env, false);
                float ringR = lerpf(32.0f, 14.0f, p);
                aegis_vfx::drawInkBrushArc(r, tx, ty, ringR, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * (1.0f - p), 2.8f, Color{1.0f, lerpf(0.84f, 0.20f, p), 0.20f, visA * env}, false, 16);
                for (int i = 0; i < 3; ++i) {
                    float ang = timeSec * 6.5f + static_cast<float>(i) * (kTwoPi / 3.0f);
                    float ex = tx + std::cos(ang) * (ringR + 6.0f), ey = ty + std::sin(ang) * (ringR + 6.0f) * 0.75f;
                    r.drawCircle(ex, ey, 3.6f, aegis_vfx::kInkBlack.withAlpha(0.9f * visA * env), false);
                    r.drawCircle(ex, ey, 2.5f, aegis_vfx::kJadeQi.withAlpha(visA * env), false);
                }
                aegis_vfx::drawTalismanPaper(r, tx, ty - 2.0f, 14.0f, 26.0f, -0.05f, visA * env, p, false);
            } else if (boom && bf > 0.04f) {
                float su = 1.0f - bf;
                aegis_vfx::drawInkSplatter(r, tx, ty, 58.0f, 10, 907, aegis_vfx::kVermilion.withAlpha(bf * visA), su, false);
                r.drawRing(tx, ty, lerpf(20.0f, 54.0f, su), 0.14f, aegis_vfx::kVermilion.withAlpha(bf * visA), false);
                aegis_vfx::drawBaguaTicks(r, tx, ty, lerpf(22.0f, 48.0f, su), lerpf(28.0f, 56.0f, su), -su * 2.4f, aegis_vfx::kJadeQi.withAlpha(0.85f * bf * visA), 1.6f, false);
                if (bf > 0.45f) {
                    aegis_vfx::drawPoSealStamp(r, tx, ty - 10.0f - su * 18.0f, 24.0f, bf * visA, -0.10f, false);
                }
            }
            break;
        }
        case SkillId::LumenSlam: {
            if (u < 0.46f) {
                float hx = cx - 54.0f;
                r.drawTextUtf8("地面 · 重锤破盾", stageX + 14.0f, stageY + 26.0f, 9.6f,
                               Color{0.78f, 0.86f, 0.92f, 0.80f * env}, TextAlign::Left, false);
                bool swinging = (u >= 0.07f && u < 0.30f);
                float swingT = clampf((u - 0.07f) / 0.23f, 0.0f, 1.0f) * 0.13f;
                drawHero(swinging ? YimuClipId::SlashSide1 : YimuClipId::Idle, swingT, hx, floorY, true, true, env);
                float bf = (u >= 0.13f) ? clampf(1.0f - (u - 0.13f) / 0.28f, 0.0f, 1.0f) : 0.0f;
                float bx = hx + 64.0f;
                drawTargetCrystal(bx + 8.0f, floorY - 26.0f, bf, env);
                if (bf > 0.04f) {
                    aegis_vfx::drawInkBrushArc(r, bx - 12.0f, floorY - 24.0f, 36.0f, -kPi * 0.42f, kPi * 0.42f, 8.0f * bf, aegis_vfx::kInkBlack.withAlpha(0.8f * bf * visA), false);
                    r.drawRectGradV(bx - 12.0f * bf, floorY - 78.0f, 24.0f * bf, 78.0f, aegis_vfx::kGoldTrim.withAlpha(0.0f), aegis_vfx::kJadeQi.withAlpha(0.65f * bf * visA), false);
                    aegis_vfx::drawInkSplatter(r, bx, floorY - 20.0f, 44.0f, 8, 311, aegis_vfx::kVermilion.withAlpha(bf * visA), 1.0f - bf, false);
                    r.drawLine({bx - 32.0f, floorY}, {bx + 32.0f, floorY}, 2.0f * bf, aegis_vfx::kVermilion.withAlpha(bf * visA), false);
                }
            } else {
                float au = (u - 0.46f) / 0.54f;
                r.drawTextUtf8("空中 · 光陨砸地", stageX + 14.0f, stageY + 26.0f, 9.6f,
                               Color{0.78f, 0.86f, 0.92f, 0.80f * env}, TextAlign::Left, false);
                bool diving = (au < 0.40f);
                float hy = diving ? lerpf(stageY + 52.0f, floorY, detail::smooth01(au / 0.40f)) : floorY;
                float bf = (!diving) ? clampf(1.0f - (au - 0.40f) / 0.48f, 0.0f, 1.0f) : 0.0f;
                if (diving) {
                    r.drawQuadGradV({cx - 5.0f, hy - 74.0f}, {cx + 5.0f, hy - 74.0f}, {cx + 16.0f, hy - 8.0f}, {cx - 16.0f, hy - 8.0f},
                                    aegis_vfx::kVermilion.withAlpha(0.0f), aegis_vfx::kIvoryHot.withAlpha(0.85f * visA), false);
                }
                drawHero(diving ? YimuClipId::SlamDive : YimuClipId::Idle, cyc, cx, diving ? (hy - 22.0f) : floorY, true, !diving, env);
                if (!diving && bf > 0.04f) {
                    float su = 1.0f - bf;
                    r.drawRectGradV(cx - 22.0f * bf, floorY - 96.0f, 44.0f * bf, 96.0f, aegis_vfx::kVermilion.withAlpha(0.0f), aegis_vfx::kJadeQi.withAlpha(0.55f * bf * visA), false);
                    r.drawPolyOutline(cx, floorY - 4.0f, lerpf(16.0f, 70.0f, su), lerpf(6.0f, 20.0f, su), 8, 0.0f, 2.8f * bf, aegis_vfx::kJadeBright.withAlpha(bf * visA), false);
                    aegis_vfx::drawInkSplatter(r, cx, floorY - 8.0f, 62.0f, 10, 409, aegis_vfx::kVermilion.withAlpha(bf * visA), su, false);
                }
            }
            break;
        }
        case SkillId::UnboundedCounter: {
            bool burst = (u >= 0.34f);
            float bf = burst ? clampf(1.0f - (u - 0.34f) / 0.56f, 0.0f, 1.0f) : 0.0f;
            float gy = floorY - 26.0f;
            if (!burst) {
                float ch = u / 0.34f;
                r.drawRing(cx, gy, lerpf(48.0f, 18.0f, ch), 0.10f, aegis_vfx::kJadeQi.withAlpha(ch * visA * env), false);
            } else if (bf > 0.04f) {
                float su = 1.0f - bf;
                float rad = lerpf(16.0f, 58.0f, su);
                aegis_vfx::drawRingPx(r, cx, gy, rad + 2.0f, 6.0f * bf, aegis_vfx::kInkBlack.withAlpha(0.75f * bf * visA), false);
                aegis_vfx::drawTaiChiSeal(r, cx, gy, rad * 0.68f, -su * 4.0f, bf * visA, bf * 0.4f, false);
                aegis_vfx::drawBaguaTicks(r, cx, gy, rad * 0.80f, rad * 0.96f, su * 2.5f, aegis_vfx::kGoldTrim.withAlpha(0.90f * bf * visA), 1.6f, false);
                aegis_vfx::drawRingPx(r, cx, gy, rad, 2.8f * bf + 0.8f, aegis_vfx::kJadeBright.withAlpha(bf * visA), false);
                aegis_vfx::drawRingPx(r, cx, gy, rad * 0.90f, 1.4f * bf, aegis_vfx::kVermilion.withAlpha(0.85f * bf * visA), false);
            }
            drawHero(burst ? YimuClipId::Parry : YimuClipId::CastSkill, cyc, cx, floorY, true, true, env);
            break;
        }
        case SkillId::VajraAegis: {
            float gy = floorY - 28.0f;
            float p = 0.75f + 0.25f * std::sin(timeSec * 6.5f);
            r.drawSoftGlow(cx, gy, 54.0f * p, aegis_vfx::kJadeQi.withAlpha(0.28f * visA * env));
            aegis_vfx::drawBaguaTicks(r, cx, gy, 38.0f, 44.0f, -timeSec * 0.8f, aegis_vfx::kGoldTrim.withAlpha(0.45f * visA * env), 1.2f, false);
            for (int i = 0; i < 8; ++i) {
                float ang = timeSec * 2.0f + static_cast<float>(i) * (kTwoPi / 8.0f);
                if (std::sin(ang) >= 0.0f) continue;
                float x = cx + std::cos(ang) * 32.0f, y = gy + std::sin(ang) * 10.0f;
                aegis_vfx::drawVajraArmorPlate(r, x, y, 8.5f, 16.0f, i, 0.56f * visA * env, true, false);
            }
            drawHero(YimuClipId::Parry, cyc, cx, floorY, true, true, env);
            for (int i = 0; i < 8; ++i) {
                float ang = timeSec * 2.0f + static_cast<float>(i) * (kTwoPi / 8.0f);
                if (std::sin(ang) < 0.0f) continue;
                float x = cx + std::cos(ang) * 32.0f, y = gy + std::sin(ang) * 10.0f;
                aegis_vfx::drawVajraArmorPlate(r, x, y, 9.5f, 18.0f, i, 0.94f * visA * env, false, false);
            }
            break;
        }
        case SkillId::MountainBreaker: {
            drawHero(u < 0.32f ? YimuClipId::CastSkill : YimuClipId::SlashSide2, cyc, leftX + 6.0f, floorY, true, true, env);
            if (u < 0.24f) {
                float wu = u / 0.24f;
                aegis_vfx::drawBaguaTicks(r, leftX + 26.0f, floorY - 28.0f, lerpf(36.0f, 14.0f, wu), lerpf(42.0f, 20.0f, wu), -wu * 3.0f, aegis_vfx::kJadeQi.withAlpha(0.85f * visA * env), 1.4f, false);
            } else {
                float p = (u - 0.24f) / 0.76f;
                float sx = lerpf(leftX + 46.0f, rightX + 2.0f, p);
                float sy = floorY - 28.0f;
                float sz = lerpf(24.0f, 34.0f, std::sin(p * kPi));
                float fa = clampf((1.0f - p) * 2.6f, 0.0f, 1.0f) * visA * env;
                for (int k = -1; k <= 1; ++k) {
                    float ly = sy + static_cast<float>(k) * 10.0f;
                    r.drawLine({sx - 44.0f, ly}, {sx - 10.0f, ly}, k == 0 ? 4.2f : 2.0f, k == 0 ? aegis_vfx::kGoldTrim.withAlpha(0.85f * fa) : aegis_vfx::kJadeQi.withAlpha(0.68f * fa), false);
                }
                aegis_vfx::drawBaguaTicks(r, sx, sy, sz * 0.98f, sz * 1.16f, timeSec * 4.5f, aegis_vfx::kJadeQi.withAlpha(0.85f * fa), 1.4f, false);
                aegis_vfx::drawMountainSealStamp(r, sx, sy, sz, fa, 0.0f, false);
            }
            break;
        }
        case SkillId::OriBash: {
            float ax = cx - 4.0f, ay = floorY - 38.0f;
            bool launched = (u >= 0.46f);
            float ang = -0.62f + (!launched ? std::sin((u / 0.46f) * kPi) * -0.18f : 0.0f);
            Vec2 dir{std::cos(ang), std::sin(ang)};
            r.drawSoftGlow(ax, ay, 34.0f, astral_vfx::kSpiritCyan.withAlpha(0.45f * visA * env));
            r.drawCircle(ax, ay, 8.5f, astral_vfx::kIceWhite.withAlpha(0.92f * visA * env), false);
            if (!launched) {
                float pulse = 1.0f + 0.045f * std::sin(timeSec * 15.0f);
                astral_vfx::drawOriBashArrow(r, ax, ay, ang, 0.56f, visA * env, pulse, false);
                drawHero(YimuClipId::DoubleJump, cyc, ax - dir.x * 14.0f, ay - dir.y * 14.0f, true, false, env, astral_vfx::kIceWhite);
            } else {
                float p = detail::smooth01((u - 0.46f) / 0.54f);
                float hx = lerpf(ax, rightX - 18.0f, p);
                float hy = lerpf(ay, stageY + 72.0f, p);
                Vec2 ribbon[5];
                for (int i = 0; i < 5; ++i) {
                    float f = static_cast<float>(i) / 4.0f;
                    ribbon[i] = {lerpf(ax, hx, f), lerpf(ay, hy, f) + std::sin(f * kPi) * 6.0f};
                }
                astral_vfx::drawTaperedRibbon(r, ribbon, 5, 12.0f * (1.0f - p * 0.4f), astral_vfx::kSpiritCyan.withAlpha(0.56f * (1.0f - p) * visA), astral_vfx::kIceWhite.withAlpha(0.94f * (1.0f - p) * visA), true, false);
                r.drawSoftGlow(ax, ay, 56.0f * (1.0f - p * 0.3f), astral_vfx::kPeachRose.withAlpha(0.52f * (1.0f - p) * visA));
                astral_vfx::drawStar4(r, ax, ay, 30.0f * (1.0f - p) + 4.0f, astral_vfx::kIceWhite.withAlpha((1.0f - p) * visA), 0.0f, false);
                float bx = lerpf(ax, leftX - 6.0f, p), by = lerpf(ay, floorY - 8.0f, p);
                r.drawLine({ax, ay}, {bx, by}, 6.0f * (1.0f - p * 0.5f), astral_vfx::kBashMagenta.withAlpha(0.84f * (1.0f - p) * visA), false);
                astral_vfx::drawNeedleArrowStreak(r, bx, by, 22.0f, std::atan2(-dir.y, -dir.x), (1.0f - p * 0.4f) * visA, false);
                drawHero(YimuClipId::DoubleJump, cyc - 0.46f * kPeriod, hx, hy, true, false, env);
            }
            break;
        }
        case SkillId::VengefulSpirit: {
            float recoil = (u > 0.14f && u < 0.45f) ? (-10.0f * std::sin(((u - 0.14f) / 0.31f) * kPi)) : 0.0f;
            drawHero(u < 0.42f ? YimuClipId::CastSkill : YimuClipId::Idle, cyc, leftX + 12.0f + recoil, floorY, true, true, env);
            if (u >= 0.14f) {
                float p = (u - 0.14f) / 0.86f;
                float bx = lerpf(leftX + 38.0f, rightX + 4.0f, p);
                float by = floorY - 28.0f;
                float fa = clampf((1.0f - p) * 2.4f, 0.0f, 1.0f) * visA * env;
                r.drawLine({std::max(leftX + 26.0f, bx - 48.0f), by}, {bx, by}, 10.0f * fa, astral_vfx::kSpiritCyan.withAlpha(0.45f * fa), false);
                astral_vfx::drawVoidWispBody(r, bx, by, 1.0f, 13.0f, timeSec, fa, false, false);
            }
            break;
        }
        case SkillId::AbyssShriek: {
            float burst = std::sin(clampf((u - 0.12f) / 0.72f, 0.0f, 1.0f) * kPi);
            if (burst > 0.03f) {
                float ph = stageH - 36.0f;
                float pw = 88.0f * (0.75f + 0.30f * burst);
                r.drawRectGradV(cx - pw * 0.6f, floorY - ph, pw * 1.2f, ph,
                                Color{0.08f, 0.04f, 0.18f, 0.0f}, Color{0.08f, 0.06f, 0.24f, 0.76f * burst * visA * env}, false);
                astral_vfx::drawTiltOrbit(r, cx, floorY + 2.0f, pw * 0.56f, 10.0f, 0.0f, 1.5f, astral_vfx::kAmberGold.withAlpha(0.84f * burst * visA * env), false);
                for (int k = -1; k <= 1; ++k) {
                    float lx = cx + k * (pw * 0.27f);
                    float bw = (k == 0 ? 22.0f : 16.0f) * burst;
                    r.drawQuadGradV({lx - bw * 0.2f, floorY - ph}, {lx + bw * 0.2f, floorY - ph},
                                    {lx + bw * 0.5f, floorY}, {lx - bw * 0.5f, floorY},
                                    astral_vfx::kSpiritCyan.withAlpha(0.0f), astral_vfx::kSpiritCyan.withAlpha(0.68f * burst * visA * env), false);
                    r.drawLine({lx, floorY - 4.0f}, {lx, floorY - ph + 8.0f}, (k == 0 ? 5.5f : 3.8f) * burst, astral_vfx::kIceWhite.withAlpha(0.92f * burst * visA * env), false);
                }
            }
            drawHero(YimuClipId::CastSkill, cyc, cx, floorY - 8.0f * burst, true, true, env);
            break;
        }
        case SkillId::SpiritSentry: {
            float sx = leftX + 24.0f + std::cos(timeSec * 3.0f) * 8.0f;
            float sy = floorY - 58.0f + std::sin(timeSec * 4.2f) * 5.0f;
            drawHero(YimuClipId::Idle, cyc, leftX + 18.0f, floorY, true, true, env);
            astral_vfx::drawGoldenSentryOrb(r, sx, sy, 8.5f, timeSec, visA * env, false);
            float tx = rightX - 6.0f, ty = floorY - 26.0f;
            float bp = std::fmod(u * 2.0f, 1.0f);
            float bx = lerpf(sx + 8.0f, tx, bp);
            float by = lerpf(sy, ty, bp) - std::sin(bp * kPi) * 14.0f;
            Vec2 tip{bx, by}, tail{lerpf(sx + 8.0f, tx, std::max(0.0f, bp - 0.16f)), lerpf(sy, ty, std::max(0.0f, bp - 0.16f)) - std::sin(std::max(0.0f, bp - 0.16f) * kPi) * 14.0f};
            astral_vfx::drawJaggedBolt(r, tail, tip, 4, static_cast<int>(timeSec * 30.0f), 3.6f, astral_vfx::kSpiritCyan.withAlpha(0.84f * visA * env), 1.4f, false);
            if (bp > 0.84f) astral_vfx::drawFieryHitSplash(r, tx, ty, (bp - 0.84f) * 1.4f, false);
            drawTargetCrystal(tx, ty, (bp > 0.84f) ? 0.9f : 0.0f, env);
            break;
        }
        case SkillId::BlinkArrow: {
            float ax = leftX + 12.0f, bx = rightX - 24.0f, ty = floorY - 26.0f;
            bool blinked = (u >= 0.50f);
            if (!blinked) {
                float p = u / 0.50f;
                float px = lerpf(ax + 24.0f, bx, p);
                drawHero(YimuClipId::CastSkill, cyc, ax, floorY, true, true, env);
                r.drawLine({std::max(ax + 18.0f, px - 72.0f), ty}, {px, ty}, 5.5f, astral_vfx::kSpiritCyan.withAlpha(0.55f * visA * env), false);
                astral_vfx::drawNeedleArrowStreak(r, px, ty, 32.0f, 0.0f, visA * env, false);
            } else {
                float p = (u - 0.50f) / 0.50f;
                float fa = 1.0f - p;
                if (p < 0.45f) r.drawLine({ax + 14.0f, ty}, {bx, ty}, 2.0f * (1.0f - p / 0.45f), astral_vfx::kIceWhite.withAlpha(0.85f * fa * visA), false);
                r.drawSoftGlow(bx, ty, 44.0f * (0.6f + 0.6f * p), astral_vfx::kSpiritCyan.withAlpha(0.46f * fa * visA));
                astral_vfx::drawRingPx(r, bx, ty, lerpf(12.0f, 48.0f, p), 2.2f * fa + 0.6f, astral_vfx::kSpiritCyan.withAlpha(fa * visA), false);
                astral_vfx::drawRingPx(r, bx, ty, lerpf(8.0f, 34.0f, p), 1.2f * fa, astral_vfx::kIceWhite.withAlpha(fa * visA), false);
                drawHero(YimuClipId::JumpRise, cyc - 0.50f * kPeriod, bx, floorY - std::sin(p * kPi) * 18.0f, true, true, env);
            }
            break;
        }
        case SkillId::StarfallNova: {
            drawHero(YimuClipId::CastSkill, cyc, leftX + 10.0f, floorY, true, true, env);
            astral_vfx::drawTiltOrbit(r, cx + 10.0f, stageY + 38.0f, 78.0f, 11.0f, 0.0f, 1.2f, astral_vfx::kAmberGold.withAlpha(0.45f * visA * env), false);
            for (int k = 0; k < 5; ++k) {
                float startU = 0.14f + k * 0.10f;
                float bx = cx - 68.0f + k * 34.0f;
                if (u >= startU && u < startU + 0.34f) {
                    float bp = (u - startU) / 0.34f;
                    float fa = 1.0f - bp;
                    float bh = stageH - 34.0f;
                    r.drawRectGradV(bx - 16.0f * fa, floorY - bh, 32.0f * fa, bh, astral_vfx::kVoidViolet.withAlpha(0.0f), astral_vfx::kVoidViolet.withAlpha(0.38f * fa * visA * env), false);
                    r.drawRectGradV(bx - 10.0f * fa, floorY - bh, 20.0f * fa, bh, astral_vfx::kSpiritCyan.withAlpha(0.0f), astral_vfx::kAmberGold.withAlpha(0.84f * fa * visA * env), false);
                    r.drawLine({bx, floorY - bh + 6.0f}, {bx, floorY}, 4.2f * fa, astral_vfx::kIceWhite.withAlpha(fa * visA * env), false);
                    astral_vfx::drawFieryHitSplash(r, bx, floorY - 4.0f, bp * 0.28f, false);
                } else if (u >= startU - 0.12f && u < startU) {
                    astral_vfx::drawAstrolabeRing(r, bx, floorY - 6.0f, 11.0f, timeSec * 4.0f, astral_vfx::kAmberGold.withAlpha(0.75f * visA * env), 1.2f, 8, false);
                }
            }
            break;
        }
        default: {
            drawHero(YimuClipId::Idle, cyc, cx, floorY, true, true, env);
            break;
        }
    }
}

} // namespace gd::ui
