#include "game.h"
#include "game/data/content_registry.h"
#include "ui_chrome.h"
#include "ui_skill_preview.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace gd {

namespace {

constexpr float kOctRot = kPi / 8.0f;
constexpr int kAtlasSkillBase = 0;
constexpr int kAtlasJadeBase  = 18;
constexpr int kAtlasLockCell  = 37;

float wrapAnglePi(float a) {
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    return a;
}

void drawLockFallback(Renderer& r, float cx, float cy, float rad, const Color& c) {
    if (r.hasIconAtlas()) {
        r.drawAtlasIcon(kAtlasLockCell, cx, cy, rad * 2.1f, rad * 2.1f, c);
        return;
    }
    r.drawArcLine({cx, cy - rad * 0.18f}, rad * 0.34f, kPi, kTwoPi, 10, 2.2f, c, false);
    r.drawRect(cx - rad * 0.44f, cy - rad * 0.14f, rad * 0.88f, rad * 0.70f, c.withAlpha(0.24f), false);
    r.drawCircle(cx, cy + rad * 0.18f, rad * 0.11f, c, false);
}

void drawSkillIcon(Renderer& r, SkillId sk, float cx, float cy, float rad, const Color& tint) {
    if (r.hasIconAtlas()) {
        r.drawAtlasIcon(kAtlasSkillBase + static_cast<int>(sk), cx, cy, rad * 2.35f, rad * 2.35f, tint);
        return;
    }
    r.drawPolyOutline(cx, cy, rad * 0.72f, rad * 0.72f, 6, 0.0f, 2.0f, tint, false);
    r.drawCircle(cx, cy, rad * 0.26f, tint, false);
}

void drawJadeGoldFingers(Renderer& r, float sx, float topY, float botY, float rad,
                         int veinCost, float alpha, bool specimen = false) {
    float stemH = std::max(0.0f, botY - topY);
    if (stemH <= 1.5f) return;

    int groups = std::clamp(veinCost, 1, 3);
    float widthMult = (groups == 1) ? 0.44f : ((groups == 2) ? 0.72f : 0.98f);
    float stemW = rad * widthMult;
    float x0 = sx - stemW * 0.5f;

    r.drawRect(x0, topY, stemW, stemH, {0.09f, 0.08f, 0.065f, 0.97f * alpha}, false);
    r.drawRect(x0, topY, stemW, specimen ? 2.4f : 1.4f, {0.42f, 0.34f, 0.20f, 0.90f * alpha}, false);
    r.drawRect(x0, topY, specimen ? 1.8f : 1.1f, stemH, {0.36f, 0.29f, 0.17f, 0.85f * alpha}, false);
    r.drawRect(x0 + stemW - (specimen ? 1.8f : 1.1f), topY, specimen ? 1.8f : 1.1f, stemH,
               {0.04f, 0.03f, 0.02f, 0.92f * alpha}, false);

    float padX = specimen ? 4.2f : 2.2f;
    float notchW = (groups == 1) ? 0.0f : (specimen ? 5.6f : 3.0f);
    float usableW = std::max(4.0f, stemW - padX * 2.0f - notchW * static_cast<float>(groups - 1));
    float groupW = usableW / static_cast<float>(groups);
    float pinTop = topY + (specimen ? 2.8f : 1.4f);
    float pinH = std::max(1.0f, stemH - (specimen ? 4.4f : 2.2f));
    float notchH = std::min(stemH * 0.58f, specimen ? 11.0f : 5.2f);

    for (int g = 0; g < groups; ++g) {
        float gx0 = x0 + padX + g * (groupW + notchW);
        float innerGap = specimen ? 2.8f : 1.5f;
        float pinW = std::max(specimen ? 3.2f : 1.8f, (groupW - innerGap) * 0.5f);
        for (int p = 0; p < 2; ++p) {
            float px = gx0 + p * (pinW + innerGap);
            r.drawRect(px, pinTop, pinW, pinH, {0.82f, 0.64f, 0.24f, 0.96f * alpha}, false);
            r.drawRect(px, pinTop, std::max(1.0f, pinW * 0.42f), pinH, {1.00f, 0.93f, 0.58f, 0.98f * alpha}, false);
            r.drawRect(px, pinTop + pinH - (specimen ? 2.4f : 1.2f), pinW, specimen ? 2.4f : 1.2f,
                       {0.96f, 0.84f, 0.44f, 0.96f * alpha}, false);
        }
        if (g < groups - 1) {
            float nx = gx0 + groupW + notchW * 0.5f;
            r.drawRect(nx - notchW * 0.36f, botY - notchH, notchW * 0.72f, notchH + 0.5f,
                       {0.014f, 0.022f, 0.044f, 0.98f * alpha}, false);
        }
    }
}

void drawJadePinsAndSocket(Renderer& r, float sx, float sy, float capY, float rad,
                           int veinCost, float press, const Color& brightCol, float pulse, float alpha) {
    float sockRx = rad * 1.12f;
    float sockRy = rad * 0.82f;
    if (r.hasUiChrome()) {
        Color wellTint = lerpColor({0.78f, 0.86f, 0.96f, 0.86f}, {0.96f, 0.98f, 1.00f, 1.0f}, press).withAlpha(alpha);
        r.drawUiChrome(UiChromeId::JadeSocketWell, sx, sy, sockRx * 2.40f, sockRy * 2.40f, wellTint, false);
    } else {
        r.drawPoly(sx, sy, sockRx, sockRy, 8, kOctRot, {0.015f, 0.030f, 0.055f, 0.96f * alpha}, false);
    }

    float floatAmt = clampf(1.0f - press, 0.0f, 1.0f);
    if (floatAmt > 0.04f) {
        r.drawPoly(sx + 1.5f, sy + 1.0f, sockRx * 0.76f, sockRy * 0.66f, 8, kOctRot,
                   {0.004f, 0.008f, 0.018f, 0.78f * floatAmt * alpha}, false);
        drawJadeGoldFingers(r, sx, capY + rad * 0.42f, sy + 2.5f, rad, veinCost, alpha, false);
    }

    if (press > 0.05f) {
        r.drawSoftGlow(sx, sy - 4.0f, rad * (2.15f + 0.14f * pulse), brightCol.withAlpha(0.64f * press * alpha));
        r.drawPoly(sx, sy - 2.0f, rad * 0.72f, rad * 0.52f, 8, kOctRot,
                   brightCol.withAlpha(0.32f * press * alpha), false);
    }
}

void drawJadeCap3D(Renderer& r, JadeId id, float cx, float cy, float rad,
                   float press, bool selected, float /*pulse*/, float alpha) {
    const auto& jm = getJadeDef(id);
    if (selected && press < 0.5f) {
        r.drawSoftGlow(cx, cy - 2.0f, rad * 1.50f, jm.brightColor.withAlpha(0.28f * alpha));
    }
    if (r.hasIconAtlas()) {
        Color unlitTint = selected ? Color{0.86f, 0.90f, 0.95f, 0.92f * alpha}
                                   : Color{0.62f, 0.68f, 0.76f, 0.84f * alpha};
        Color litTint   = {1.00f, 1.00f, 1.00f, alpha};
        Color tint = lerpColor(unlitTint, litTint, press);
        float sz = rad * 2.42f;
        r.drawAtlasIcon(kAtlasJadeBase + static_cast<int>(id), cx, cy, sz, sz, tint);
        return;
    }
    Color baseCol = lerpColor(jm.bodyColor, jm.brightColor, press).withAlpha(alpha);
    r.drawPoly(cx, cy, rad * 0.94f, rad * 0.72f, 8, kOctRot, baseCol, false);
    r.drawPolyOutline(cx, cy, rad * 0.94f, rad * 0.72f, 8, kOctRot, 1.6f, {0.95f, 0.98f, 1.f, alpha}, false);
}

void drawStyleCrestArt(Renderer& r, StyleId style, float cx, float cy, float s,
                       bool focal, bool equipped, bool unlocked, float alpha) {
    const auto& sm = getCrestDef(style);
    float sz = 252.0f * s;

    if (focal && unlocked) {
        r.drawSoftGlow(cx, cy, sz * 0.66f, sm.accent.withAlpha((equipped ? 0.34f : 0.18f) * alpha));
        if (equipped) {
            r.drawSoftGlow(cx, cy, sz * 0.42f, ui::kGold.withAlpha(0.16f * alpha));
        }
    }

    if (r.hasUiChrome()) {
        UiChromeId cid = (style == StyleId::Silk)  ? UiChromeId::CrestSilk
                       : (style == StyleId::Aegis) ? UiChromeId::CrestAegis
                                                   : UiChromeId::CrestAstral;
        Color tint;
        if (!unlocked) {
            tint = focal ? Color{0.42f, 0.46f, 0.54f, 0.82f * alpha}
                         : Color{0.34f, 0.38f, 0.46f, 0.56f * alpha};
        } else if (focal) {
            tint = {1.0f, 1.0f, 1.0f, alpha};
        } else {
            tint = {0.66f, 0.70f, 0.78f, 0.74f * alpha};
        }
        r.drawUiChrome(cid, cx, cy, sz, sz, tint, true);
    } else {
        r.drawCircle(cx, cy, sz * 0.32f, {0.05f, 0.08f, 0.14f, 0.92f * alpha}, false);
    }

    if (focal && !unlocked) {
        drawLockFallback(r, cx, cy, 24.f * s, {0.92f, 0.94f, 0.98f, 0.95f * alpha});
    }
}

void drawFeatheredBottomBar(Renderer& r, float y, float h, float alpha) {
    float hw = kVirtualW * 0.5f;
    Color mid{0.014f, 0.024f, 0.048f, 0.80f * alpha};
    Color edge{0.014f, 0.024f, 0.048f, 0.0f};
    r.drawRectGradH(0.f, y, hw, h, edge, mid, false);
    r.drawRectGradH(hw,  y, hw, h, mid, edge, false);
    Color lineMid = ui::kGoldDim.withAlpha(0.55f * alpha);
    Color lineEdge = ui::kGoldDim.withAlpha(0.0f);
    r.drawRectGradH(0.f, y, hw, 1.1f, lineEdge, lineMid, false);
    r.drawRectGradH(hw,  y, hw, 1.1f, lineMid, lineEdge, false);
}

} // namespace

// =========================================================================
// SHRINE MENU INPUT UPDATE (FIXED HEXAGRAM NAVIGATION — ZERO JUMPING!)
// =========================================================================

void Game::updateShrineMenu(float dt) {
    if (ui_.hexMoveCooldown > 0.0f) ui_.hexMoveCooldown = std::max(0.0f, ui_.hexMoveCooldown - dt);
    if (ui_.shrineTab != 0 && ui_.refineConfirmTimer > 0.0f) ui_.refineConfirmTimer = 0.0f;

    if (input_.pressed(Action::Pause) || input_.pressed(Action::Cancel)) {
        ui_.mode = GameMode::Playing;
        writeSaveFile();
        audio_.playSfx(SfxId::MenuMove);
        return;
    }
    if (input_.pressed(Action::TabLeft)) {
        ui_.shrineTab = (ui_.shrineTab + 2) % 3;
        ui_.shrineCursor = (ui_.shrineTab == 0) ? static_cast<int>(pd_.curStyle) : 0;
        ui_.anim.shrineTabFade = 0.0f;
        ui_.anim.wheelTextFade = 0.0f;
        ui_.anim.wheelPreviewTime = 0.0f;
        ui_.anim.jadeCardPop = 0.0f;
        ui_.hexMoveCooldown = 0.16f;
        audio_.playSfx(SfxId::MenuMove);
        return;
    }
    if (input_.pressed(Action::TabRight)) {
        ui_.shrineTab = (ui_.shrineTab + 1) % 3;
        ui_.shrineCursor = (ui_.shrineTab == 0) ? static_cast<int>(pd_.curStyle) : 0;
        ui_.anim.shrineTabFade = 0.0f;
        ui_.anim.wheelTextFade = 0.0f;
        ui_.anim.wheelPreviewTime = 0.0f;
        ui_.anim.jadeCardPop = 0.0f;
        ui_.hexMoveCooldown = 0.16f;
        audio_.playSfx(SfxId::MenuMove);
        return;
    }

    if (ui_.shrineTab == 0) {
        if (input_.pressed(Action::Left) || input_.pressed(Action::Up)) {
            ui_.shrineCursor = (ui_.shrineCursor + 2) % 3;
            ui_.anim.crestOffset = -1.0f;
            ui_.refineConfirmTimer = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
        }
        if (input_.pressed(Action::Right) || input_.pressed(Action::Down)) {
            ui_.shrineCursor = (ui_.shrineCursor + 1) % 3;
            ui_.anim.crestOffset = 1.0f;
            ui_.refineConfirmTimer = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
        }
        if (input_.pressed(Action::Confirm)) {
            StyleId tgt = static_cast<StyleId>(ui_.shrineCursor);
            ui_.refineConfirmTimer = 0.0f;
            if (!pd_.isStyleUnlocked(tgt)) {
                tryUnlockStyle(tgt);
            } else if (pd_.curStyle != tgt) {
                pd_.curStyle = tgt;
                hero_.soul = std::min(hero_.soul, pd_.maxSoul());
                audio_.playSfx(SfxId::Unlock, 0.0f, 0.75f);
                triggerHaptics(45, 160);
                writeSaveFile();
            }
        }
        if (input_.pressed(Action::Skill1)) {
            StyleId tgt = static_cast<StyleId>(ui_.shrineCursor);
            bool canRefine = (!pd_.trialMode && pd_.isStyleUnlocked(tgt) && pd_.curStyle == tgt &&
                              pd_.remainingSkillUnlockCost() == 0 && pd_.skillPoints > 0 && pd_.spiritRefines < 4);
            if (canRefine) {
                if (ui_.refineConfirmTimer > 0.0f) {
                    ui_.refineConfirmTimer = 0.0f;
                    tryRefineSpirit();
                } else {
                    ui_.refineConfirmTimer = 2.5f;
                    audio_.playSfx(SfxId::MenuMove);
                }
            } else {
                ui_.refineConfirmTimer = 0.0f;
                audio_.playSfx(SfxId::MenuDeny, 0.0f, 0.85f);
            }
        }
    } else if (ui_.shrineTab == 1) {
        int prevCur = ui_.shrineCursor;
        bool steppedByButton = false;

        if (input_.pressed(Action::Right)) {
            ui_.shrineCursor = (ui_.shrineCursor + 1) % 6;
            steppedByButton = true;
        } else if (input_.pressed(Action::Left)) {
            ui_.shrineCursor = (ui_.shrineCursor + 5) % 6;
            steppedByButton = true;
        } else if (input_.pressed(Action::Up)) {
            if (ui_.shrineCursor == 3) ui_.shrineCursor = 0;
            else if (ui_.shrineCursor == 2) ui_.shrineCursor = 1;
            else if (ui_.shrineCursor == 4) ui_.shrineCursor = 5;
            else ui_.shrineCursor = 0;
            steppedByButton = true;
        } else if (input_.pressed(Action::Down)) {
            if (ui_.shrineCursor == 0) ui_.shrineCursor = 3;
            else if (ui_.shrineCursor == 1) ui_.shrineCursor = 2;
            else if (ui_.shrineCursor == 5) ui_.shrineCursor = 4;
            else ui_.shrineCursor = 3;
            steppedByButton = true;
        }

        if (steppedByButton) {
            ui_.hexMoveCooldown = 0.22f;
        } else if (!input_.dpadHeld() && ui_.hexMoveCooldown <= 0.0f) {
            float ax = input_.analogX(), ay = input_.analogY();
            if (ax * ax + ay * ay > 0.44f) {
                float stickAng = std::atan2(ay, ax);
                float curAng = -kPi * 0.5f + (ui_.shrineCursor % 6) * (kTwoPi / 6.0f);
                if (std::fabs(wrapAnglePi(stickAng - curAng)) > 0.733f) {
                    float rel = stickAng + kPi * 0.5f;
                    if (rel < 0.0f) rel += kTwoPi;
                    int sector = static_cast<int>(std::round(rel / (kTwoPi / 6.0f))) % 6;
                    if (sector != ui_.shrineCursor) {
                        ui_.shrineCursor = sector;
                        ui_.hexMoveCooldown = 0.18f;
                    }
                }
            }
        }

        if (ui_.shrineCursor != prevCur) {
            ui_.anim.wheelTextFade = 0.0f;
            ui_.anim.wheelPreviewTime = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
        }

        SkillId selectedSkill = static_cast<SkillId>(static_cast<int>(pd_.curStyle) * 6 + (ui_.shrineCursor % 6));
        if (!pd_.isSkillUnlocked(selectedSkill)) {
            if (input_.pressed(Action::Confirm)) {
                if (tryUnlockSkill(selectedSkill)) ui_.anim.wheelTextFade = 0.0f;
            }
        } else {
            if (input_.pressed(Action::Skill1))      { bindSkillToSlot(selectedSkill, 0); writeSaveFile(); }
            else if (input_.pressed(Action::Slash))  { bindSkillToSlot(selectedSkill, 1); writeSaveFile(); }
            else if (input_.pressed(Action::Dash))   { bindSkillToSlot(selectedSkill, 2); writeSaveFile(); }
            else if (input_.pressed(Action::Confirm)){ cycleWheelSkillBinding(selectedSkill); writeSaveFile(); }
        }
    } else {
        int cur = std::clamp(ui_.shrineCursor, 0, static_cast<int>(JadeId::Count) - 1);
        int row = cur / 4, col = cur % 4;
        int prevCur = cur;

        if (input_.pressed(Action::Left))       col = (col + 3) % 4;
        else if (input_.pressed(Action::Right)) col = (col + 1) % 4;
        else if (input_.pressed(Action::Up))    row = (row + 3) % 4;
        else if (input_.pressed(Action::Down))  row = (row + 1) % 4;

        ui_.shrineCursor = row * 4 + col;
        if (ui_.shrineCursor != prevCur) {
            ui_.anim.jadeCardPop = 0.0f;
            audio_.playSfx(SfxId::MenuMove);
        }

        if (input_.pressed(Action::Confirm)) {
            toggleJade(static_cast<JadeId>(ui_.shrineCursor));
            writeSaveFile();
        }
    }
}

// =========================================================================
// UNIFIED SHRINE OVERLAY & SMOOTH GLIDING HEADER
// =========================================================================

void Game::renderShrineOverlay() {
    if (ui_.shrineTab == 0)      renderShrineCrestsTab();
    else if (ui_.shrineTab == 1) renderShrineWheelTab();
    else                         renderShrineJadesTab();
    renderShrineHeader();
}

void Game::renderShrineHeader() {
    renderer_.flushUiLayer();
    float a = ui_.anim.overlayAlpha;
    Color goldSoft = ui::kGoldDim.withAlpha(0.58f * a);

    renderer_.drawRectGradV(0.f, 0.f, kVirtualW, 54.f,
                            {0.008f, 0.014f, 0.030f, 0.72f * a},
                            {0.008f, 0.014f, 0.030f, 0.0f}, false);
    renderer_.drawRectGradH(116.f, 31.5f, 88.f, 1.2f, goldSoft.withAlpha(0.0f), goldSoft, false);
    ui::drawKeyBadge(renderer_, 226.f, 32.f, 32.f, 20.f, "L1", ui::kGoldDim.withAlpha(0.85f), a);

    ui::drawKeyBadge(renderer_, 734.f, 32.f, 32.f, 20.f, "R1", ui::kGoldDim.withAlpha(0.85f), a);
    renderer_.drawRectGradH(756.f, 31.5f, 88.f, 1.2f, goldSoft, goldSoft.withAlpha(0.0f), false);

    {
        float cx = ui_.anim.shrineTabX;
        float tw = 136.f, th = 30.f;
        ui::drawFeatheredFocusBar(renderer_, cx - tw * 0.5f, 17.f, tw, th,
                                  {0.18f, 0.24f, 0.30f, 0.52f}, ui::kGold.withAlpha(0.92f), a, true, true);
    }

    static const char* kTabs[3] = {"灵  印", "灵  诀", "灵  玉"};
    float tabCenters[3] = {342.f, 480.f, 618.f};
    for (int t = 0; t < 3; ++t) {
        bool act = (t == ui_.shrineTab);
        renderer_.drawTextUtf8CenteredY(kTabs[t], tabCenters[t], 32.0f, 16.0f,
                                        act ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.76f * a),
                                        TextAlign::Center, act);
    }

    ui::drawHorizontalRule(renderer_, 180.f, 52.f, 600.f, 1.0f, ui::kGoldDim.withAlpha(0.32f * a), 0.0f);

    bool allMastered = (!pd_.trialMode && pd_.remainingSkillUnlockCost() == 0);
    std::string spLabel;
    if (pd_.trialMode) {
        spLabel = "试炼崖 · 全解锁";
    } else if (allMastered) {
        if (pd_.skillPoints > 0 && pd_.spiritRefines < 4) {
            spLabel = "余 " + std::to_string(pd_.skillPoints) + " 点 · 灵韵淬炼 " + std::to_string(pd_.spiritRefines) + "/4";
        } else if (pd_.spiritRefines > 0) {
            spLabel = "灵诀圆满 · 淬炼 Lv." + std::to_string(pd_.spiritRefines);
        } else {
            spLabel = "全灵诀已圆满";
        }
    } else {
        spLabel = "灵诀点：" + std::to_string(pd_.skillPoints);
    }
    renderer_.drawTextUtf8(spLabel, 888.f, 56.f, 12.0f,
                           (pd_.trialMode || allMastered) ? ui::kGold.withAlpha(0.94f * a)
                                                          : Color{0.62f, 0.90f, 0.98f, 0.94f * a},
                           TextAlign::Right, true);
}

// =========================================================================
// TAB 0: SILKSONG CREST GALLERY (灵印)
// =========================================================================

void Game::renderShrineCrestsTab() {
    const float gTime = time_.globalTime();
    float a = ui_.anim.overlayAlpha * ui_.anim.shrineTabFade;
    int centerIdx = std::clamp(ui_.shrineCursor, 0, 2);
    int leftIdx   = (centerIdx + 2) % 3;
    int rightIdx  = (centerIdx + 1) % 3;
    StyleId centerStyle = static_cast<StyleId>(centerIdx);
    const auto& cm = getCrestDef(centerStyle);
    bool isUnlocked = pd_.isStyleUnlocked(centerStyle);
    bool isEq = isUnlocked && (pd_.curStyle == centerStyle);

    ui::drawAtmosphericBackdrop(renderer_, ui_.anim.overlayAlpha, 0.88f, cm.accent.withAlpha(0.14f));
    renderer_.flushUiLayer();
    ui::drawCornerFiligrees(renderer_, 10.f, 10.f, kVirtualW - 20.f, kVirtualH - 20.f, 88.f, a, {0.96f, 0.94f, 0.88f, 0.82f});

    float dx = ui_.anim.crestOffset * 240.0f;
    float absOff = clampf(std::fabs(ui_.anim.crestOffset), 0.0f, 1.0f);
    float centerScale = lerpf(1.03f, 0.76f, absOff);
    float sideScaleL  = lerpf(0.56f, (ui_.anim.crestOffset < 0.f) ? 0.76f : 0.46f, absOff);
    float sideScaleR  = lerpf(0.56f, (ui_.anim.crestOffset > 0.f) ? 0.76f : 0.46f, absOff);

    renderer_.drawTextUtf8(cm.title, kVirtualW * 0.5f, 54.f, 25.0f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, 94.f, 214.f, a, {0.96f, 0.90f, 0.74f, 0.86f});

    std::string subLine;
    Color subCol;
    if (!isUnlocked) {
        subLine = std::string(cm.subtitle) + "  ·  未启封（需 2 灵诀点）";
        subCol  = (pd_.skillPoints >= 2) ? Color{0.62f, 0.94f, 1.0f, 0.96f * a} : Color{0.92f, 0.50f, 0.54f, 0.92f * a};
    } else {
        subLine = std::string(cm.subtitle) + (isEq ? "  ·  已铭刻" : "  ·  按 [A] 铭刻此灵印");
        subCol  = isEq ? ui::kGold.withAlpha(0.98f * a) : cm.accent.withAlpha(0.88f * a);
    }
    renderer_.drawTextUtf8(subLine, kVirtualW * 0.5f, 108.f, 12.4f, subCol, TextAlign::Center, isEq || !isUnlocked);

    drawStyleCrestArt(renderer_, static_cast<StyleId>(leftIdx),  176.f + dx, 256.f, sideScaleL, false, false, pd_.isStyleUnlocked(static_cast<StyleId>(leftIdx)),  a);
    drawStyleCrestArt(renderer_, static_cast<StyleId>(rightIdx), 784.f + dx, 256.f, sideScaleR, false, false, pd_.isStyleUnlocked(static_cast<StyleId>(rightIdx)), a);
    renderer_.drawTextUtf8(getCrestDef(static_cast<StyleId>(leftIdx)).title,  176.f + dx, 342.f, 12.2f, ui::kIvoryDim.withAlpha(0.70f * a), TextAlign::Center, false);
    renderer_.drawTextUtf8(getCrestDef(static_cast<StyleId>(rightIdx)).title, 784.f + dx, 342.f, 12.2f, ui::kIvoryDim.withAlpha(0.70f * a), TextAlign::Center, false);

    float arrowBob = std::sin(gTime * 4.2f) * 3.0f;
    auto drawCarvedChevron = [&](float ax, float ay, float dir) {
        Color iv = ui::kIvory.withAlpha(0.86f * a);
        Color gd = ui::kGold.withAlpha(0.92f * a);
        renderer_.drawTriangle({ax, ay}, {ax + dir * 13.f, ay - 11.f}, {ax + dir * 8.5f, ay}, iv, false);
        renderer_.drawTriangle({ax, ay}, {ax + dir * 13.f, ay + 11.f}, {ax + dir * 8.5f, ay}, iv.withAlpha(0.68f * a), false);
        renderer_.drawRotatedRect(ax + dir * 16.f, ay, 4.6f, 4.6f, kPi * 0.25f, gd, false);
    };
    drawCarvedChevron(296.f - arrowBob, 256.f, 1.f);
    drawCarvedChevron(664.f + arrowBob, 256.f, -1.f);

    drawStyleCrestArt(renderer_, centerStyle, kVirtualW * 0.5f + dx, 256.f, centerScale, true, isEq, isUnlocked, a);

    renderer_.drawTextUtf8(cm.trait, kVirtualW * 0.5f, 408.f, 15.0f, ui::kIvory.withAlpha(0.96f * a), TextAlign::Center, false);
    if (!pd_.trialMode && pd_.remainingSkillUnlockCost() == 0 && (pd_.spiritRefines > 0 || pd_.skillPoints > 0)) {
        std::string refKey = cfg_.nintendoLayout ? "X" : "Y";
        std::string refDesc = "灵韵淬炼 Lv." + std::to_string(pd_.spiritRefines) + "/4：灵能上限 +" +
                              std::to_string(pd_.spiritRefines * 4) + "，回灵效率 +" + std::to_string(pd_.spiritRefines * 6) + "%" +
                              (pd_.skillPoints > 0 && pd_.spiritRefines < 4 ? ("（按 [" + refKey + "] 二次确认耗 1 点淬炼）") : "（已达圆满）");
        renderer_.drawTextUtf8(refDesc, kVirtualW * 0.5f, 444.f, 11.6f, {0.58f, 0.98f, 0.84f, 0.94f * a}, TextAlign::Center, true);
    }

    drawFeatheredBottomBar(renderer_, 482.f, 34.f, a);
    renderer_.drawTextUtf8("[B] 离开调息台", 74.f, 491.f, 12.6f, ui::kIvoryDim.withAlpha(0.90f * a), TextAlign::Left, false);
    renderer_.drawTextUtf8("← / → 切换灵印   ·   L1 / R1 切换【灵诀】【灵玉】",
                           kVirtualW * 0.5f, 491.f, 12.0f, ui::kIvoryDim.withAlpha(0.82f * a), TextAlign::Center, false);
    bool canRefineNow = (!pd_.trialMode && isEq && pd_.remainingSkillUnlockCost() == 0 && pd_.skillPoints > 0 && pd_.spiritRefines < 4);
    std::string refineKey = cfg_.nintendoLayout ? "X" : "Y";
    std::string rightAct = !isUnlocked ? (pd_.skillPoints >= 2 ? "消耗 2 点启封 [A]" : "灵诀点不足（需 2 点）")
                         : (isEq ? (canRefineNow ? (ui_.refineConfirmTimer > 0.0f ? ("再按 [" + refineKey + "] 确认淬炼")
                                                                                  : ("淬炼 Lv." + std::to_string(pd_.spiritRefines + 1) + " [" + refineKey + "]"))
                                                : "当前已铭刻")
                                 : "铭刻此灵印 [A]");
    Color rightCol = !isUnlocked ? ((pd_.skillPoints >= 2) ? Color{0.60f, 0.96f, 1.0f, a} : Color{0.92f, 0.48f, 0.52f, a})
                   : (canRefineNow ? (ui_.refineConfirmTimer > 0.0f ? ui::kGold.withAlpha(0.98f * a) : Color{0.56f, 1.0f, 0.84f, a})
                   : (isEq ? ui::kGold.withAlpha(0.88f * a) : ui::kIvory.withAlpha(0.96f * a)));
    renderer_.drawTextUtf8(rightAct, kVirtualW - 74.f, 491.f, 12.8f, rightCol, TextAlign::Right, true);
}

// =========================================================================
// TAB 1: ASTROLABE WHEEL + LIVE-ACTION YIMU SHOWCASE CARD
// =========================================================================

void Game::renderShrineWheelTab() {
    const float gTime = time_.globalTime();
    float a = ui_.anim.overlayAlpha * ui_.anim.shrineTabFade;
    int st = static_cast<int>(pd_.curStyle);
    const auto& sm = getCrestDef(pd_.curStyle);
    int selIdx = std::clamp(ui_.shrineCursor, 0, 5);
    SkillId selSkill = static_cast<SkillId>(st * 6 + selIdx);
    const auto& skMeta = getSkillDef(selSkill);
    bool selUnlocked = pd_.isSkillUnlocked(selSkill);

    ui::drawAtmosphericBackdrop(renderer_, ui_.anim.overlayAlpha, 0.87f, {0.14f, 0.34f, 0.58f, 0.18f});
    renderer_.flushUiLayer();
    ui::drawCornerFiligrees(renderer_, 10.f, 10.f, kVirtualW - 20.f, kVirtualH - 20.f, 82.f, a, {0.82f, 0.90f, 1.0f, 0.72f});

    float cx = 262.0f;
    float cy = 248.0f;
    float wheelSize = 366.0f;
    float rRing = wheelSize * (232.5f / 640.0f);

    if (renderer_.hasUiChrome()) {
        Color wheelTint = lerpColor({0.90f, 0.95f, 1.0f, 0.96f}, sm.accent.withAlpha(0.96f), 0.16f).withAlpha(a);
        renderer_.drawUiChrome(UiChromeId::AstrolabeWheel, cx, cy, wheelSize, wheelSize, wheelTint, false);
    } else {
        renderer_.drawPolyOutline(cx, cy, rRing, rRing, 48, 0.0f, 1.4f, {0.55f, 0.88f, 1.0f, 0.30f * a}, false);
    }

    renderer_.drawSoftGlow(cx, cy, 88.0f, sm.accent.withAlpha(0.22f * a));
    if (renderer_.hasUiChrome()) {
        UiChromeId cid = (pd_.curStyle == StyleId::Silk)  ? UiChromeId::CrestSilk
                       : (pd_.curStyle == StyleId::Aegis) ? UiChromeId::CrestAegis
                                                          : UiChromeId::CrestAstral;
        renderer_.drawUiChrome(cid, cx, cy, 178.0f, 178.0f,
                               lerpColor({0.72f, 0.82f, 0.92f, 1.0f}, sm.accent, 0.35f).withAlpha(0.30f * a), true);
    }
    renderer_.drawTextUtf8CenteredY(sm.title, cx, cy - 12.0f, 17.5f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, cx, cy + 12.0f, 114.0f, a, {0.94f, 0.86f, 0.62f, 0.86f});
    renderer_.drawTextUtf8CenteredY("星轮御诀 · 6 选 3", cx, cy + 28.0f, 10.6f, sm.accent.withAlpha(0.92f * a), TextAlign::Center, false);

    const char* slotKeyText[3] = { cfg_.nintendoLayout ? "X" : "Y", "L1", "R1" };
    Color slotRimCols[3] = {
        {0.42f, 0.94f, 1.00f, 1.0f},
        {0.66f, 0.80f, 1.00f, 1.0f},
        {0.96f, 0.84f, 0.44f, 1.0f}
    };
    float pulse = 0.5f + 0.5f * std::sin(gTime * 5.6f);

    for (int i = 0; i < 6; ++i) {
        float ang = -kPi * 0.5f + i * (kTwoPi / 6.0f);
        float ox = cx + std::cos(ang) * rRing;
        float oy = cy + std::sin(ang) * rRing;

        SkillId sk = static_cast<SkillId>(st * 6 + i);
        bool unlocked = pd_.isSkillUnlocked(sk);
        int boundSlot = unlocked ? pd_.findSlotForSkill(sk) : -1;
        bool isSel = (i == selIdx);
        bool isEq  = (boundSlot >= 0);

        float rOrb = 25.5f * ui_.anim.wheelOrbScale[i];

        if (isSel) {
            renderer_.drawSoftGlow(ox, oy, rOrb * (2.35f + 0.14f * pulse),
                                   (unlocked ? sm.accent : Color{0.62f, 0.70f, 0.90f, 1.f}).withAlpha(0.54f * a));
            renderer_.drawRing(ox, oy, rOrb + 4.0f + pulse * 1.6f, 0.08f, ui::kIvory.withAlpha(0.94f * a), false);
        } else if (isEq) {
            renderer_.drawSoftGlow(ox, oy, rOrb * 1.68f, slotRimCols[boundSlot].withAlpha(0.30f * a));
            renderer_.drawRing(ox, oy, rOrb + 1.5f, 0.08f, slotRimCols[boundSlot].withAlpha(0.78f * a), false);
        }

        renderer_.drawCircle(ox, oy, rOrb * 0.92f,
                             {0.020f, 0.045f, 0.092f, (isSel ? 0.88f : 0.76f) * a}, false);

        if (unlocked) {
            float lum = isSel ? 1.0f : (isEq ? 0.94f : 0.60f);
            drawSkillIcon(renderer_, sk, ox, oy, rOrb * 0.82f, {lum, lum, lum, (isSel || isEq ? 1.0f : 0.82f) * a});
        } else {
            drawLockFallback(renderer_, ox, oy, rOrb * 0.56f,
                             isSel ? ui::kIvory.withAlpha(0.94f * a) : Color{0.52f, 0.60f, 0.72f, 0.72f * a});
        }

        if (isEq) {
            float badgeX = ox, badgeY = oy;
            if (i == 0)                 { badgeX = ox + 52.0f; badgeY = oy - 2.0f; }
            else if (i == 3)            { badgeX = ox + 52.0f; badgeY = oy + 2.0f; }
            else if (i == 1 || i == 2)  { badgeX = ox + 50.0f; badgeY = oy; }
            else                        { badgeX = ox - 50.0f; badgeY = oy; }
            ui::drawKeyBadge(renderer_, badgeX, badgeY, 28.f, 17.f, slotKeyText[boundSlot], slotRimCols[boundSlot], a);
        }
    }

    for (int s = 0; s < 3; ++s) {
        float dx = 64.0f + s * 134.0f;
        float dy = 434.0f;
        float dw = 126.0f, dh = 38.0f;
        SkillId boundSk = pd_.styleSlots[st][s];
        bool hasSk = (boundSk != SkillId::Count && pd_.isSkillUnlocked(boundSk));
        bool matchesSel = (hasSk && boundSk == selSkill);
        Color sc = slotRimCols[s];

        ui::drawBezelPill(renderer_, dx, dy, dw, dh,
                          matchesSel ? Color{0.072f, 0.118f, 0.184f, 0.95f} : Color{0.032f, 0.054f, 0.096f, 0.88f},
                          matchesSel ? Color{0.036f, 0.064f, 0.108f, 0.97f} : Color{0.018f, 0.032f, 0.060f, 0.92f},
                          matchesSel ? sc.withAlpha(0.98f) : sc.withAlpha(0.50f), a);
        if (matchesSel) {
            renderer_.drawSoftGlow(dx + dw * 0.5f, dy + dh * 0.5f, 44.0f, sc.withAlpha(0.16f * a));
        }
        ui::drawKeyBadge(renderer_, dx + 20.0f, dy + 19.0f, 26.f, 17.f, slotKeyText[s], sc, a);
        if (hasSk) {
            drawSkillIcon(renderer_, boundSk, dx + 45.0f, dy + 19.0f, 11.2f,
                          matchesSel ? Color{1.f, 1.f, 1.f, a} : Color{0.84f, 0.88f, 0.92f, 0.90f * a});
            renderer_.drawTextUtf8CenteredY(getSkillDef(boundSk).name, dx + 61.0f, dy + 19.0f, 11.0f,
                                            matchesSel ? ui::kIvory.withAlpha(a) : ui::kIvoryDim.withAlpha(0.92f * a),
                                            TextAlign::Left, matchesSel);
        } else {
            renderer_.drawTextUtf8CenteredY("空槽未装", dx + 44.0f, dy + 19.0f, 10.6f,
                                            ui::kIvoryDim.withAlpha(0.55f * a), TextAlign::Left, false);
        }
    }

    ui::drawOrnatePanel(renderer_, 504.f, 82.f, 412.f, 390.f, a, 26.f, {0.90f, 0.94f, 0.98f, 0.95f}, false);

    float tf = ui_.anim.wheelTextFade * a;
    float tyOff = (1.0f - ui_.anim.wheelTextFade) * 5.0f;

    ui::renderSkillPreviewStage(renderer_, selSkill, pd_.curStyle,
                                526.0f, 104.0f, 368.0f, 148.0f,
                                ui_.anim.wheelPreviewTime, selUnlocked, a);

    float headerY = 286.0f + tyOff;
    if (selUnlocked) {
        drawSkillIcon(renderer_, selSkill, 556.0f, headerY, 21.5f, {1.f, 1.f, 1.f, tf});
    } else {
        drawLockFallback(renderer_, 556.0f, headerY, 17.0f, ui::kIvory.withAlpha(0.88f * tf));
    }
    renderer_.drawTextUtf8CenteredY(skMeta.name, 590.0f, headerY - 10.0f, 20.5f, ui::kIvory.withAlpha(tf), TextAlign::Left, true);

    renderer_.drawTextUtf8CenteredY(ui::getSkillSubtitleTag(selSkill), 590.0f, headerY + 13.0f, 10.4f,
                                    sm.accent.withAlpha(0.92f * tf), TextAlign::Left, false);

    int selSlot = selUnlocked ? pd_.findSlotForSkill(selSkill) : -1;
    std::string pillTxt;
    Color pillCol;
    if (!selUnlocked) {
        pillTxt = (pd_.skillPoints >= 1) ? "需 1 灵诀点" : "灵诀点不足";
        pillCol = (pd_.skillPoints >= 1) ? Color{0.60f, 0.96f, 1.0f, 1.0f} : Color{0.94f, 0.52f, 0.56f, 1.0f};
    } else if (selSlot >= 0) {
        pillTxt = std::string("已绑 [") + slotKeyText[selSlot] + "]";
        pillCol = slotRimCols[selSlot];
    } else {
        pillTxt = "候补未装";
        pillCol = ui::kIvoryDim;
    }
    ui::drawBezelPill(renderer_, 810.0f, headerY - 21.0f, 84.0f, 22.0f,
                      {0.055f, 0.095f, 0.150f, 0.94f}, {0.028f, 0.050f, 0.088f, 0.96f}, pillCol, tf);
    renderer_.drawTextUtf8CenteredY(pillTxt, 852.0f, headerY - 10.0f, 10.4f, pillCol.withAlpha(tf), TextAlign::Center, true);

    int baseCost = getSkillBaseSoulCost(selSkill);
    float realCd = getSkillBaseCooldown(selSkill) * (pd_.hasJade(JadeId::FlowingSilk) ? 0.70f : 1.0f);
    char teleBuf[48];
    if (baseCost <= 0) {
        std::snprintf(teleBuf, sizeof(teleBuf), "零耗灵 · %.2fs", realCd);
    } else {
        int realCost = static_cast<int>(std::lround(pd_.skillSoulCost(selSkill)));
        std::snprintf(teleBuf, sizeof(teleBuf), "耗灵%d · %.2fs", realCost, realCd);
    }
    renderer_.drawTextUtf8CenteredY(teleBuf, 894.0f, headerY + 13.0f, 10.0f,
                                    pd_.hasJade(JadeId::FlowingSilk) ? Color{0.58f, 0.96f, 0.84f, 0.95f * tf}
                                                                     : ui::kGold.withAlpha(0.90f * tf),
                                    TextAlign::Right, false);

    ui::drawTitleDivider(renderer_, 710.0f, 322.0f + tyOff, 260.0f, tf, {0.94f, 0.86f, 0.62f, 0.85f});

    renderer_.drawTextUtf8CenteredY(skMeta.line1, 710.0f, 348.0f + tyOff, 12.6f, ui::kIvory.withAlpha(0.96f * tf), TextAlign::Center, false);
    renderer_.drawTextUtf8CenteredY(skMeta.line2, 710.0f, 372.0f + tyOff, 12.6f, ui::kIvoryDim.withAlpha(0.94f * tf), TextAlign::Center, false);

    ui::drawHorizontalRule(renderer_, 536.0f, 390.0f, 348.0f, 1.0f, ui::kGoldDim.withAlpha(0.45f * tf), 0.0f);
    auto syn = ui::evaluateSkillSynergy(selSkill, pd_.jadeMask, pd_.curStyle);
    renderer_.drawTextUtf8CenteredY(syn.text, 710.0f, 406.0f + tyOff * 0.5f, 10.4f,
                                    syn.hasActiveSynergy ? Color{0.58f, 0.96f, 0.84f, 0.95f * tf}
                                                         : ui::kIvoryDim.withAlpha(0.76f * tf),
                                    TextAlign::Center, syn.hasActiveSynergy);

    std::string actionPrompt;
    Color actionCol = ui::kGold.withAlpha(0.95f * tf);
    if (!selUnlocked) {
        actionPrompt = (pd_.skillPoints >= 1) ? "按 [A] 消耗 1 灵诀点参悟此招" : "探索秘藏或击败强敌获取灵诀点";
        if (pd_.skillPoints < 1) actionCol = Color{0.92f, 0.56f, 0.58f, 0.90f * tf};
    } else {
        actionPrompt = cfg_.nintendoLayout
            ? "按 [A] 轮换槽位   ·   直绑：[X]→X槽  [Y]→L1槽  [R2]→R1槽"
            : "按 [A] 轮换槽位   ·   直绑：[Y]→Y槽  [X]→L1槽  [R2]→R1槽";
    }
    renderer_.drawTextUtf8CenteredY(actionPrompt, 710.0f, 427.0f + tyOff * 0.5f, 10.4f, actionCol, TextAlign::Center, true);

    bool skillBreaksB = getSkillDef(selSkill).breaksWalls;
    if (skillBreaksB) {
        std::string reqTxt;
        if (pd_.hasLumenSlam) {
            reqTxt = (selSkill == SkillId::LumenSlam) ? "已习得【裂辉破印】· 碎 F / 破 B 已生效"
                                                      : "已习得【裂辉破印】· 破 B 裂墙已生效";
        } else {
            reqTxt = (selSkill == SkillId::LumenSlam) ? "碎 F 地板 / 破 B 裂墙需习得能力【裂辉破印】"
                                                      : "破 B 裂隙岩壁需先习得能力【裂辉破印】";
        }
        Color reqCol = pd_.hasLumenSlam ? Color{0.56f, 0.92f, 0.80f, 0.90f * tf} : Color{0.94f, 0.78f, 0.46f, 0.94f * tf};
        renderer_.drawTextUtf8CenteredY(reqTxt, 710.0f, 446.0f, 10.2f, reqCol, TextAlign::Center, false);
    }

    drawFeatheredBottomBar(renderer_, 486.f, 32.f, a);
    renderer_.drawTextUtf8CenteredY("十字键/摇杆 巡览星轮   ·   [A] 参悟/轮换   ·   L1 / R1 切换【灵印】【灵玉】   ·   [B] 离开调息台",
                                    kVirtualW * 0.5f, 502.0f, 11.4f, ui::kIvoryDim.withAlpha(0.92f * a), TextAlign::Center, false);
}

// =========================================================================
// TAB 2: NINE-SOLS 4x4 STAGGERED OCTAGONAL JADE BOARD (LOCKED LAYOUT!)
// =========================================================================

void Game::renderShrineJadesTab() {
    const float gTime = time_.globalTime();
    float a = ui_.anim.overlayAlpha * ui_.anim.shrineTabFade;
    ui::drawAtmosphericBackdrop(renderer_, ui_.anim.overlayAlpha, 0.89f, {0.26f, 0.22f, 0.12f, 0.16f});
    renderer_.flushUiLayer();
    ui::drawCornerFiligrees(renderer_, 10.f, 10.f, kVirtualW - 20.f, kVirtualH - 20.f, 78.f, a, {0.96f, 0.86f, 0.62f, 0.68f});

    Color goldLine = ui::kGoldDim.withAlpha(0.62f * a);
    Color goldBright = ui::kGold.withAlpha(a);

    int mv = pd_.maxVeins(), uv = pd_.usedVeins();
    int bossVeins = (pd_.bossDefeated ? 1 : 0) + (pd_.vesperaDefeated ? 1 : 0) + (pd_.solariaDefeated ? 1 : 0);
    renderer_.drawTextUtf8("灵 脉", 68.f, 66.f, 14.5f, ui::kIvory.withAlpha(0.94f * a), TextAlign::Left, true);
    std::string marTxt = pd_.trialMode
        ? "演武全解锁 · 满脉 10/10"
        : ("已寻玉 " + std::to_string(pd_.ownedJadeCount()) + "/16 · 玉髓 " + std::to_string(pd_.jadeMarrows) + "/4 · 首领 " + std::to_string(bossVeins) + "/3");
    renderer_.drawTextUtf8(marTxt, 532.f, 68.f, 11.0f, {0.64f, 0.90f, 0.80f, 0.88f * a}, TextAlign::Right, false);

    float vStep = (mv > 8) ? 41.0f : 46.0f;
    float vRad  = (mv > 8) ? 15.0f : 16.5f;
    for (int i = 0; i < mv; ++i) {
        float vx = 86.f + i * vStep;
        float vy = 108.f;
        bool filled = (i < uv);
        if (renderer_.hasUiChrome()) {
            Color nodeTint = filled ? Color{1.0f, 0.97f, 0.84f, a} : Color{0.54f, 0.60f, 0.68f, 0.76f * a};
            renderer_.drawUiChrome(UiChromeId::JadeVeinNode, vx, vy, vRad * 2.38f, vRad * 2.38f, nodeTint, false);
        } else {
            renderer_.drawPoly(vx, vy, vRad, vRad, 8, kOctRot, {0.06f, 0.09f, 0.14f, 0.96f * a}, false);
            renderer_.drawPolyOutline(vx, vy, vRad, vRad, 8, kOctRot, 1.5f, goldLine, false);
        }
        if (filled) {
            renderer_.drawSoftGlow(vx, vy, vRad * 1.18f, {1.0f, 0.88f, 0.46f, 0.40f * a});
            renderer_.drawPoly(vx, vy, vRad * 0.48f, vRad * 0.48f, 8, kOctRot, {0.96f, 0.88f, 0.56f, a}, false);
            renderer_.drawPoly(vx, vy, vRad * 0.28f, vRad * 0.28f, 8, kOctRot, {1.00f, 0.98f, 0.84f, 0.95f * a}, false);
        }
    }

    renderer_.drawLine({68.f, 136.f}, {162.f, 136.f}, 1.3f, goldLine, false);
    renderer_.drawLine({162.f, 136.f}, {174.f, 146.f}, 1.3f, goldLine, false);
    renderer_.drawLine({174.f, 146.f}, {198.f, 146.f}, 1.3f, goldLine, false);
    renderer_.drawLine({172.f, 136.f}, {182.f, 142.f}, 1.1f, goldLine.withAlpha(0.55f * a), false);
    renderer_.drawLine({182.f, 142.f}, {198.f, 142.f}, 1.1f, goldLine.withAlpha(0.55f * a), false);
    std::string veinStat = (uv >= mv) ? "灵脉满载" : ("剩余 " + std::to_string(mv - uv) + " 灵脉");
    renderer_.drawTextUtf8(veinStat, 208.f, 136.f, 12.4f,
                           (uv >= mv) ? goldBright : Color{0.66f, 0.94f, 0.82f, 0.92f * a}, TextAlign::Left, true);

    // LOCKED STAGGERED 4x4 JADE BOARD LAYOUT (NEVER ALTER!)
    static constexpr float kRowY[4]  = {218.0f, 286.0f, 354.0f, 422.0f};
    static constexpr float kRowX0[4] = {118.0f, 160.0f, 118.0f, 160.0f};
    float colStep = 94.0f;

    ui::drawOrnatePanel(renderer_, 56.f, 162.f, 480.f, 310.f, a, 24.f, {0.82f, 0.86f, 0.90f, 0.90f}, false);
    Color traceCol{0.42f, 0.38f, 0.26f, 0.34f * a};
    for (int rIdx = 0; rIdx < 4; ++rIdx) {
        for (int cIdx = 0; cIdx < 4; ++cIdx) {
            float sx = kRowX0[rIdx] + cIdx * colStep;
            float sy = kRowY[rIdx] + 12.0f;
            if (cIdx < 3) {
                renderer_.drawLine({sx + 28.f, sy}, {sx + colStep - 28.f, sy}, 1.1f, traceCol, false);
            }
            if (rIdx < 3) {
                float nextX = kRowX0[rIdx + 1] + cIdx * colStep;
                float nextY = kRowY[rIdx + 1] + 12.0f;
                renderer_.drawLine({sx, sy + 18.f}, {nextX, nextY - 18.f}, 1.0f, traceCol, false);
            }
        }
    }
    renderer_.flushUiLayer();

    int selIdx = std::clamp(ui_.shrineCursor, 0, static_cast<int>(JadeId::Count) - 1);
    float pulse = 0.5f + 0.5f * std::sin(gTime * 5.2f);

    for (int rIdx = 0; rIdx < 4; ++rIdx) {
        for (int cIdx = 0; cIdx < 4; ++cIdx) {
            int i = rIdx * 4 + cIdx;
            JadeId jid = static_cast<JadeId>(i);
            const auto& jmeta = getJadeDef(jid);
            bool owned = pd_.hasOwnedJade(jid);
            bool sel = (i == selIdx);
            float sx = kRowX0[rIdx] + cIdx * colStep;
            float sy = kRowY[rIdx] + 12.0f;
            int jCost = getJadeCost(jid);
            float tierScale = (jCost >= 3) ? 1.06f : ((jCost == 2) ? 1.01f : 0.97f);
            float rad = (sel ? 25.0f : 23.4f) * tierScale;

            if (!owned) {
                if (renderer_.hasUiChrome()) {
                    Color emptyTint = sel ? Color{0.82f, 0.78f, 0.64f, 0.92f * a} : Color{0.52f, 0.56f, 0.64f, 0.78f * a};
                    renderer_.drawUiChrome(UiChromeId::JadeSocketWell, sx, sy, rad * 2.60f, rad * 1.92f, emptyTint, false);
                } else {
                    renderer_.drawPoly(sx, sy, rad * 1.10f, rad * 0.78f, 8, kOctRot, {0.015f, 0.025f, 0.045f, 0.96f * a}, false);
                }
                drawLockFallback(renderer_, sx, sy - 1.0f, rad * 0.44f,
                                 (sel ? Color{0.88f, 0.84f, 0.68f, 0.92f} : Color{0.38f, 0.44f, 0.52f, 0.60f}).withAlpha(a));
            } else {
                float press = ui_.anim.jadeLit[i];
                float floatBob = (1.0f - press) * std::sin(gTime * 2.8f + i * 0.9f) * 1.15f;
                float hoverDip = (sel && press < 0.5f) ? 2.0f : 0.0f;
                float yLift = lerpf(-15.5f, 1.2f, press) + hoverDip + floatBob;
                float capY = kRowY[rIdx] + yLift;
                drawJadePinsAndSocket(renderer_, sx, sy, capY, rad, jCost, press, jmeta.brightColor, pulse, a);
                drawJadeCap3D(renderer_, jid, sx, capY, rad, press, sel, pulse, a);
            }
        }
        renderer_.flushUiLayer();
    }

    float pop = ui_.anim.jadeCardPop;
    float ca = a * (0.35f + 0.65f * pop);
    float cx0 = 562.f, cy0 = 76.f, cw = 334.f, ch = 406.f;
    ui::drawOrnatePanel(renderer_, cx0, cy0, cw, ch, a, 26.f, {1.0f, 0.97f, 0.92f, 0.96f}, false);

    JadeId selJid = static_cast<JadeId>(selIdx);
    const auto& jm = getJadeDef(selJid);
    bool selOwned = pd_.hasOwnedJade(selJid);
    bool selEq = selOwned && pd_.hasJade(selJid);
    int cost = getJadeCost(selJid);

    if (!selOwned) {
        renderer_.drawTextUtf8("???  ·  未寻获灵玉", cx0 + 26.f, cy0 + 22.f, 19.5f, ui::kIvoryDim.withAlpha(ca), TextAlign::Left, true);
        renderer_.drawTextUtf8("未发现", cx0 + cw - 26.f, cy0 + 27.f, 12.2f, {0.62f, 0.54f, 0.46f, 0.88f * ca}, TextAlign::Right, false);
        float specX = cx0 + cw * 0.5f, specY = cy0 + 118.f;
        if (renderer_.hasUiChrome()) {
            renderer_.drawUiChrome(UiChromeId::JadeSocketWell, specX, specY, 126.f, 96.f, {0.72f, 0.72f, 0.78f, 0.86f * ca}, true);
        }
        drawLockFallback(renderer_, specX, specY, 26.f, {0.82f, 0.78f, 0.64f, 0.90f * ca});
        ui::drawTitleDivider(renderer_, cx0 + cw * 0.5f, cy0 + 198.f, cw - 68.f, ca, {0.84f, 0.78f, 0.62f, 0.68f});
        renderer_.drawTextUtf8("此灵玉封存于萤渊深处的古玉匣中，", cx0 + 26.f, cy0 + 226.f, 13.4f, ui::kIvoryDim.withAlpha(0.92f * ca), TextAlign::Left, false);
        renderer_.drawTextUtf8("待亲手拾取后方可铭刻入槽。", cx0 + 26.f, cy0 + 252.f, 13.4f, ui::kIvoryDim.withAlpha(0.92f * ca), TextAlign::Left, false);
        renderer_.drawTextUtf8(jm.clue, cx0 + 26.f, cy0 + 308.f, 12.8f, goldBright.withAlpha(0.92f * ca), TextAlign::Left, true);
    } else {
        renderer_.drawTextUtf8(jm.name, cx0 + 26.f, cy0 + 22.f, 21.5f, ui::kIvory.withAlpha(ca), TextAlign::Left, true);
        renderer_.drawTextUtf8(selEq ? "已镶嵌" : "未镶嵌", cx0 + cw - 26.f, cy0 + 28.f, 12.2f,
                               (selEq ? Color{0.58f, 0.98f, 0.80f, 0.98f} : ui::kIvoryDim.withAlpha(0.76f)).withAlpha(ca),
                               TextAlign::Right, selEq);

        float specX = cx0 + cw * 0.5f;
        float specY = cy0 + 112.f;
        float specRad = 52.0f * (0.88f + 0.12f * pop);
        renderer_.drawSoftGlow(specX, specY + 4.f, specRad * 1.95f, jm.brightColor.withAlpha(0.38f * ca));
        drawJadeGoldFingers(renderer_, specX, specY + specRad * 0.46f, specY + specRad * 0.98f, specRad, cost, ca, true);
        drawJadeCap3D(renderer_, selJid, specX, specY, specRad, 1.0f, true, pulse, ca);

        ui::drawTitleDivider(renderer_, cx0 + cw * 0.5f, cy0 + 198.f, cw - 68.f, ca, {0.96f, 0.88f, 0.64f, 0.88f});
        for (int k = 0; k < cost; ++k) {
            float px = cx0 + 38.f + k * 24.f;
            float py = cy0 + 226.f;
            if (renderer_.hasUiChrome()) {
                renderer_.drawUiChrome(UiChromeId::JadeVeinNode, px, py, 21.f, 21.f, {1.0f, 0.96f, 0.80f, ca}, false);
            }
            renderer_.drawPoly(px, py, 4.6f, 4.6f, 8, kOctRot, {0.98f, 0.92f, 0.62f, ca}, false);
            renderer_.drawPoly(px, py, 2.7f, 2.7f, 8, kOctRot, {1.00f, 0.98f, 0.86f, ca}, false);
        }
        const char* fingerTier = (cost == 1) ? " · 单通道金手指" : ((cost == 2) ? " · 双通道金手指" : " · 三通道重玉");
        renderer_.drawTextUtf8("消耗 " + std::to_string(cost) + " 灵脉" + fingerTier,
                               cx0 + 38.f + cost * 24.f + 6.f, cy0 + 218.f, 12.2f,
                               goldBright.withAlpha(0.92f * ca), TextAlign::Left, false);

        renderer_.drawTextUtf8(jm.line1, cx0 + 26.f, cy0 + 260.f, 13.8f, ui::kIvory.withAlpha(0.95f * ca), TextAlign::Left, false);
        renderer_.drawTextUtf8(jm.line2, cx0 + 26.f, cy0 + 286.f, 13.8f, ui::kIvory.withAlpha(0.95f * ca), TextAlign::Left, false);
        renderer_.drawTextUtf8(jm.quote, cx0 + 26.f, cy0 + 338.f, 13.4f, ui::kGoldDim.withAlpha(0.92f * ca), TextAlign::Left, false);
    }

    renderer_.flushUiLayer();

    {
        float bx = ui_.anim.jadeCursorX, by = selOwned ? ui_.anim.jadeCursorY : (kRowY[selIdx / 4] + 12.0f);
        float bw = 31.f + pulse * 1.4f, bh = 27.f + pulse * 1.4f, cl = 9.f;
        Color bc = goldBright;
        renderer_.drawLine({bx - bw, by - bh}, {bx - bw + cl, by - bh}, 2.0f, bc, false);
        renderer_.drawLine({bx - bw, by - bh}, {bx - bw, by - bh + cl}, 2.0f, bc, false);
        renderer_.drawLine({bx + bw, by - bh}, {bx + bw - cl, by - bh}, 2.0f, bc, false);
        renderer_.drawLine({bx + bw, by - bh}, {bx + bw, by - bh + cl}, 2.0f, bc, false);
        renderer_.drawLine({bx - bw, by + bh}, {bx - bw + cl, by + bh}, 2.0f, bc, false);
        renderer_.drawLine({bx - bw, by + bh}, {bx - bw, by + bh - cl}, 2.0f, bc, false);
        renderer_.drawLine({bx + bw, by + bh}, {bx + bw - cl, by + bh}, 2.0f, bc, false);
        renderer_.drawLine({bx + bw, by + bh}, {bx + bw, by + bh - cl}, 2.0f, bc, false);

        bool canAfford = selOwned && (selEq || (uv + getJadeCost(selJid) <= mv));
        float pillY = by + 35.f;
        Color pillRim = canAfford ? ui::kGoldDim.withAlpha(0.86f * a) : Color{0.85f, 0.36f, 0.40f, 0.85f * a};
        renderer_.drawRectGradV(bx - 40.f, pillY - 10.f, 80.f, 20.f,
                                {0.036f, 0.056f, 0.098f, 0.96f * a},
                                {0.018f, 0.030f, 0.058f, 0.98f * a}, false);
        renderer_.drawRect(bx - 40.f, pillY - 10.f, 80.f, 1.2f, pillRim, false);
        renderer_.drawRect(bx - 40.f, pillY + 8.8f, 80.f, 1.2f, pillRim, false);
        const char* actLabel = !selOwned ? "尚未寻获" : (selEq ? "[A] 解除" : (canAfford ? "[A] 镶嵌" : "灵脉不足"));
        Color actCol = (!selOwned ? ui::kIvoryDim.withAlpha(0.90f)
                      : (selEq ? ui::kGold
                      : (canAfford ? Color{0.60f, 0.98f, 0.82f, 1.f} : Color{0.98f, 0.50f, 0.50f, 0.96f}))).withAlpha(a);
        renderer_.drawTextUtf8(actLabel, bx, pillY - 6.8f, 11.2f, actCol, TextAlign::Center, true);
    }

    drawFeatheredBottomBar(renderer_, 488.f, 30.f, a);
    renderer_.drawTextUtf8("十字键/摇杆 选玉（共 16 枚）  ·  [A] 镶嵌/解除  ·  L1/R1 切页  ·  [B] 离开调息台",
                           kVirtualW * 0.5f, 496.f, 11.8f, ui::kIvoryDim.withAlpha(0.88f * a), TextAlign::Center, false);
}

} // namespace gd
