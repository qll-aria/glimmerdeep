#include "../../game.h"
#include "../../ui_chrome.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gd {

void Game::renderHUD() {
    const float gTime = time_.globalTime();
    auto drawHudPill = [&](float bx, float by, float bw, float bh, const Color& rim, bool lit) {
        ui::drawBezelPill(renderer_, bx, by, bw, bh,
                          lit ? Color{0.052f, 0.082f, 0.132f, 0.90f} : Color{0.028f, 0.042f, 0.072f, 0.80f},
                          lit ? Color{0.024f, 0.040f, 0.072f, 0.94f} : Color{0.016f, 0.024f, 0.044f, 0.86f},
                          rim, 1.0f);
    };

    float sx = 46.0f, sy = 44.0f;
    float bindNeed = pd_.hasJade(JadeId::QuickBind) ? 0.30f : 0.48f;
    float healProg = (hero_.healHoldTimer > 0.01f) ? clampf(hero_.healHoldTimer / bindNeed, 0.0f, 1.0f) : 0.0f;
    soulVessel_.render(renderer_, sx, sy, 20.2f, hero_.soul, pd_.maxSoul(), healProg, hero_.healFailFlash, gTime);
    if (hero_.healFailFlash > 0.02f && ui_.mode == GameMode::Playing) {
        float fa = clampf(hero_.healFailFlash * 2.0f, 0.0f, 1.0f);
        const char* failTxt = (!hero_.onGround && pd_.curStyle != StyleId::Silk && hero_.soul >= 33.0f)
            ? "回血需落地长按"
            : "回血失败：灵能不足";
        renderer_.drawTextUtf8(failTxt, 22.0f, 80.0f, 11.2f, {1.0f, 0.56f, 0.48f, fa}, TextAlign::Left, true);
    }

    int totHp = pd_.effectiveMaxHp();
    int baseCap = pd_.trialMode ? 9 : pd_.maxHp;
    for (int i = 0; i < totHp; ++i) {
        float hx = 86.0f + i * 21.5f, hy = 27.5f;
        bool full = (i < hero_.hp);
        bool bonus = (i >= baseCap);
        if (renderer_.hasUiChrome()) {
            if (full) {
                Color glowC = bonus ? Color{1.0f, 0.84f, 0.38f, 0.30f} : Color{0.34f, 0.96f, 0.86f, 0.26f};
                renderer_.drawSoftGlow(hx, hy, 14.5f, glowC);
                Color hpTint = bonus ? Color{1.0f, 0.90f, 0.48f, 1.0f} : Color{0.92f, 1.0f, 0.96f, 1.0f};
                renderer_.drawUiChrome(UiChromeId::HudHpFull, hx, hy, 20.5f, 20.5f, hpTint, true);
            } else {
                renderer_.drawUiChrome(UiChromeId::HudHpEmpty, hx, hy, 19.0f, 19.0f, {0.72f, 0.78f, 0.86f, 0.84f}, true);
            }
        } else {
            renderer_.drawCircle(hx, hy, 8.0f, {0.05f, 0.11f, 0.19f, 0.88f}, false);
            if (full) {
                renderer_.drawCircle(hx, hy, 6.4f, bonus ? ui::kGold : Color{0.32f, 1.0f, 0.84f, 1.0f}, false);
            }
        }
    }
    if (pd_.hasJade(JadeId::ReviveBead) && hero_.reviveAvailable) {
        float rx = 90.0f + totHp * 21.5f, ry = 27.5f;
        renderer_.drawSoftGlow(rx, ry, 15.0f, {1.0f, 0.84f, 0.34f, 0.34f});
        if (renderer_.hasUiChrome()) {
            renderer_.drawUiChrome(UiChromeId::JadeVeinNode, rx, ry, 20.0f, 20.0f, {1.0f, 0.92f, 0.52f, 0.98f}, true);
        } else {
            renderer_.drawCircle(rx, ry, 6.5f, ui::kGold, false);
        }
    }

    Color styleCol = (pd_.curStyle == StyleId::Silk)  ? Color{0.44f, 0.96f, 0.90f, 1.0f}
                   : (pd_.curStyle == StyleId::Aegis) ? ui::kGold
                                                      : Color{0.60f, 0.88f, 1.0f, 1.0f};
    constexpr float kHudPillCY = 54.5f;
    drawHudPill(76.0f, 45.0f, 54.0f, 19.0f, styleCol.withAlpha(0.82f), true);
    renderer_.drawTextUtf8CenteredY(styleShortName(pd_.curStyle), 103.0f, kHudPillCY, 11.8f, styleCol, TextAlign::Center, true);

    const char* keyLabels[3] = { cfg_.nintendoLayout ? "X" : "Y", "L1", "R1" };
    int st = static_cast<int>(pd_.curStyle);
    for (int i = 0; i < 3; ++i) {
        float bx = 135.0f + i * 68.0f;
        float by = 42.0f, bw = 64.0f, bh = 25.5f;
        SkillId sk = pd_.styleSlots[st][i];
        bool hasSk = (sk != SkillId::Count) && pd_.isSkillUnlocked(sk);
        float cd = combat_.skills.slotCooldown[i];
        bool cooling = (cd > 0.01f);
        float soulCost = hasSk ? pd_.skillSoulCost(sk) : 0.0f;
        bool soulOk = (hero_.soul + 0.001f >= soulCost);
        bool ready = (hasSk && !cooling && soulOk);
        bool denied = (combat_.skills.slotDenyFlash[i] > 0.0f);

        Color rim = denied ? Color{1.0f, 0.32f, 0.38f, 0.98f}
                  : ready ? styleCol.withAlpha(0.82f)
                          : (cooling ? Color{0.28f, 0.34f, 0.44f, 0.70f} : Color{0.42f, 0.50f, 0.72f, 0.68f});
        drawHudPill(bx, by, bw, bh, rim, hasSk);

        float iconCx = bx + 19.0f, iconCy = by + bh * 0.5f;
        if (hasSk) {
            Color iconTint = denied ? Color{1.0f, 0.55f, 0.58f, 0.96f}
                           : (!soulOk ? Color{0.40f, 0.56f, 0.86f, 0.80f}
                           : (cooling ? Color{0.70f, 0.74f, 0.82f, 0.90f}
                                      : Color{1.0f, 1.0f, 1.0f, 1.0f}));
            if (renderer_.hasIconAtlas()) {
                renderer_.drawAtlasIcon(static_cast<int>(sk), iconCx, iconCy, 21.0f, 21.0f, iconTint);
            } else {
                renderer_.drawCircle(iconCx, iconCy, 7.5f, iconTint, false);
            }
            if (cooling) {
                float maxCd = std::max(0.05f, getSkillBaseCooldown(sk) * (pd_.hasJade(JadeId::FlowingSilk) ? 0.70f : 1.0f));
                float cdFrac = clampf(cd / maxCd, 0.0f, 1.0f);
                renderer_.drawRect(iconCx - 10.5f, iconCy - 10.5f, 21.0f, 21.0f * cdFrac, {0.015f, 0.025f, 0.05f, 0.68f}, false);
                char cdBuf[16];
                std::snprintf(cdBuf, sizeof(cdBuf), "%.1f", cd);
                renderer_.drawAsciiCenteredY(cdBuf, bx + 48.5f, by + 17.2f, 0.95f, Color{0.86f, 0.92f, 1.0f, 0.96f}, TextAlign::Center);
            } else {
                char sBuf[16];
                std::snprintf(sBuf, sizeof(sBuf), "%d", static_cast<int>(std::lround(soulCost)));
                renderer_.drawAsciiCenteredY(sBuf, bx + 48.5f, by + 17.2f, 0.95f,
                                             soulOk ? Color{0.62f, 0.94f, 0.96f, 0.90f} : Color{1.0f, 0.48f, 0.52f, 0.96f},
                                             TextAlign::Center);
            }
        } else {
            renderer_.drawAsciiCenteredY("--", iconCx + 6.0f, iconCy, 0.95f, Color{0.42f, 0.48f, 0.56f, 0.70f}, TextAlign::Center);
        }

        Color keyCol = denied ? Color{1.0f, 0.42f, 0.46f, 1.0f} : (ready ? ui::kIvory : ui::kIvoryDim.withAlpha(0.88f));
        renderer_.drawAsciiCenteredY(keyLabels[i], bx + 48.5f, by + 6.8f, 0.90f, keyCol, TextAlign::Center);
    }
    if (combat_.skills.skillSoulFailFlash > 0.02f && ui_.mode == GameMode::Playing) {
        float fa = clampf(combat_.skills.skillSoulFailFlash * 2.0f, 0.0f, 1.0f);
        renderer_.drawTextUtf8("灵能不足 · 灵诀未能施放", 22.0f, 92.0f, 11.2f, {1.0f, 0.42f, 0.46f, fa}, TextAlign::Left, true);
    }

    drawHudPill(341.0f, 45.0f, 52.0f, 19.0f,
                pd_.hasAirDash ? ui::kGoldDim.withAlpha(0.75f) : Color{0.22f, 0.26f, 0.32f, 0.45f}, pd_.hasAirDash);
    renderer_.drawAsciiCenteredY("R2:DSH", 367.0f, kHudPillCY, 0.98f,
                                 pd_.hasAirDash ? ui::kIvory.withAlpha(0.92f) : Color{0.38f, 0.44f, 0.50f, 0.58f}, TextAlign::Center);
    drawHudPill(397.0f, 45.0f, 52.0f, 19.0f,
                hero_.butterfly.active ? Color{0.46f, 1.0f, 0.92f, 0.95f} : ui::kGoldDim.withAlpha(0.65f), true);
    renderer_.drawAsciiCenteredY("L2:FLY", 423.0f, kHudPillCY, 0.98f,
                                 hero_.butterfly.active ? Color{0.62f, 1.0f, 0.96f, 1.0f} : ui::kIvory.withAlpha(0.88f), TextAlign::Center);

    int mv = pd_.maxVeins(), uv = pd_.usedVeins();
    for (int i = 0; i < mv; ++i) {
        Color pc = (i < uv) ? ui::kGold.withAlpha(0.92f) : Color{0.26f, 0.32f, 0.40f, 0.62f};
        renderer_.drawRotatedRect(82.0f + i * 11.0f, 73.0f, 5.2f, 5.2f, kPi * 0.25f, pc, false);
    }
    if (!pd_.trialMode && pd_.skillPoints > 0) {
        renderer_.drawTextUtf8("灵诀点:" + std::to_string(pd_.skillPoints), 86.0f + mv * 11.0f + 6.0f, 65.0f, 11.2f,
                               {0.62f, 0.92f, 1.0f, 0.95f}, TextAlign::Left, true);
    }

    if (pd_.trialMode) {
        ui::drawOrnatePanel(renderer_, kVirtualW - 196.f, 14.f, 180.f, 54.f, 0.94f, 14.f, {1.0f, 0.96f, 0.88f, 0.94f}, false);
        renderer_.drawTextUtf8("试炼崖 · 全解锁演武", kVirtualW - 106.f, 22.f, 13.0f, ui::kGold, TextAlign::Center, true);
        renderer_.drawTextUtf8("灵泉 十字键↑ 自由配装", kVirtualW - 106.f, 44.f, 10.8f, ui::kIvoryDim.withAlpha(0.92f), TextAlign::Center, false);

        for (const auto& e : combat_.enemies) {
            if (e.type == EnemyType::TrainingDummy) {
                float dx = clampf(e.pos.x - camPos_.x, 145.f, kVirtualW - 145.f);
                float dy = clampf(e.pos.y - camPos_.y - 78.f, 66.f, kVirtualH - 100.f);
                float dps = (combat_.dummy.activeTime > 0.25f) ? (static_cast<float>(combat_.dummy.totalDmg) / combat_.dummy.activeTime) : static_cast<float>(combat_.dummy.totalDmg);
                char l1[48], l2[48];
                std::snprintf(l1, sizeof(l1), "HIT:%d   DMG:%d", combat_.dummy.combo, combat_.dummy.totalDmg);
                std::snprintf(l2, sizeof(l2), "DPS:%.1f/S   INT:%d", dps, e.internalDmg);
                drawHudPill(dx - 118.f, dy - 4.f, 236.f, 46.f, ui::kGoldDim.withAlpha(0.85f), true);
                renderer_.drawTextUtf8("演武木桩", dx - 104.f, dy + 1.f, 11.6f, ui::kGold, TextAlign::Left, true);
                renderer_.drawAscii(l1, dx + 106.f, dy + 5.f, 1.12f, ui::kIvory, TextAlign::Right);
                renderer_.drawAscii(l2, dx, dy + 24.f, 1.12f, {0.68f, 0.94f, 0.92f, 0.95f}, TextAlign::Center);
                break;
            }
        }
    } else {
        if (pantheon_.active) {
            renderer_.drawTextUtf8("寻神者三神连战 " + std::to_string(pantheon_.stage) + "/3",
                                   kVirtualW * 0.5f, 14.0f, 15.0f, ui::kGold.withAlpha(0.96f), TextAlign::Center, true);
        }
        renderLocalMinimap(kVirtualW - 194.0f, 14.0f, 180.0f, 108.0f);
    }

    float infoY = pd_.trialMode ? 76.0f : 128.0f;
    if (cfg_.showSpeedrunTimer && !pd_.trialMode) {
        float displayTime = pantheon_.active ? pantheon_.timer : pd_.runTimer;
        int mins = static_cast<int>(displayTime) / 60, secs = static_cast<int>(displayTime) % 60;
        int cs = static_cast<int>((displayTime - std::floor(displayTime)) * 100.0f);
        char buf[32]; std::snprintf(buf, sizeof(buf), "%02d:%02d.%02d", mins, secs, cs);
        renderer_.drawAscii(buf, kVirtualW - 18.0f, infoY, 1.42f,
                            pantheon_.active ? ui::kGold.withAlpha(0.96f) : ui::kIvory.withAlpha(0.88f),
                            TextAlign::Right);
        infoY += 17.0f;
    }
    if (cfg_.showFps) {
        char fbuf[24]; std::snprintf(fbuf, sizeof(fbuf), "%d FPS", static_cast<int>(std::round(time_.fpsSmooth())));
        renderer_.drawAscii(fbuf, kVirtualW - 18.0f, infoY, 1.22f, {0.52f, 0.94f, 0.80f, 0.82f}, TextAlign::Right);
    }

    if (ui_.mode == GameMode::Playing && !hero_.butterfly.active && isNearShrine()) {
        float px = clampf(hero_.pos.x - camPos_.x, 148.f, kVirtualW - 148.f);
        float py = clampf(hero_.pos.y - camPos_.y - 54.f, 70.f, kVirtualH - 70.f);
        float promptCY = py + 8.f;
        ui::drawFeatheredFocusBar(renderer_, px - 134.f, promptCY - 13.f, 268.f, 26.f,
                                  {0.03f, 0.07f, 0.12f, 0.88f}, ui::kGold.withAlpha(0.86f), 1.0f, true, true);
        renderer_.drawTextUtf8CenteredY("按 十字键↑  打开【灵泉调息台】", px, promptCY, 12.8f, ui::kIvory.withAlpha(0.98f), TextAlign::Center, true);
    }

    if (ui_.mode == GameMode::Playing && hero_.butterfly.active) {
        int sigPct = std::max(0, 100 - static_cast<int>(100.0f * (hero_.butterfly.pos - hero_.pos).len() / kButterflyMaxDist));
        Color sigCol = (sigPct < 25) ? Color{1.0f, 0.48f, 0.42f, 1.0f} : Color{0.62f, 0.98f, 0.94f, 0.98f};
        float bfCY = kVirtualH - 29.f;
        ui::drawFeatheredFocusBar(renderer_, kVirtualW * 0.5f - 296.f, bfCY - 15.f, 592.f, 30.f,
                                  {0.02f, 0.06f, 0.12f, 0.84f}, sigCol.withAlpha(0.76f), 1.0f, false, false);
        renderer_.drawTextUtf8CenteredY("灵蝶探渊中 · 左摇杆飞行 · 穿行风道骇入阵眼 · L2 / B 回归",
                                        kVirtualW * 0.5f - 262.f, bfCY, 12.0f, sigCol, TextAlign::Left, true);
        char sbuf[24]; std::snprintf(sbuf, sizeof(sbuf), "SIG %d%%", sigPct);
        renderer_.drawAsciiCenteredY(sbuf, kVirtualW * 0.5f + 262.f, bfCY, 1.30f, sigCol, TextAlign::Right);
    }

    if (ui_.mode == GameMode::Playing && isCurrentBossActive()) {
        float bw = 480.0f, bx = (kVirtualW - bw) * 0.5f, by = kVirtualH - 44.0f;
        int hp = activeBoss_->hp(), mhp = std::max(1, activeBoss_->maxHp()), ph = activeBoss_->phase();
        int bKind = activeBoss_->kind();
        std::string name = activeBoss_->displayName();

        bool stag = isCurrentBossStaggered();
        std::string bossLabel = stag ? (name + " [虚弱倒地!]") : name;
        Color labelCol = stag ? Color{0.52f, 1.0f, 0.92f, 1.0f} : (bKind == 3 ? ui::kGold : ui::kIvory);
        renderer_.drawTextUtf8(bossLabel, kVirtualW * 0.5f, by - 27.0f, 15.2f, labelCol, TextAlign::Center, true);
        if (combat_.bossInternalDmg > 0) {
            char ibuf[20];
            std::snprintf(ibuf, sizeof(ibuf), "INT:%d", combat_.bossInternalDmg);
            drawHudPill(bx + bw + 10.f, by - 4.f, 64.f, 20.f, ui::kGold.withAlpha(0.88f), true);
            renderer_.drawAscii(ibuf, bx + bw + 42.f, by + 2.f, 1.12f, ui::kGold, TextAlign::Center);
        }
        drawHudPill(bx - 4.f, by - 3.f, bw + 8.f, 18.f, ui::kGoldDim.withAlpha(0.86f), true);
        float ratio = clampf(static_cast<float>(hp) / static_cast<float>(mhp), 0.0f, 1.0f);
        Color barCol = stag ? Color{0.35f, 1.0f, 0.92f, 1.0f}
                     : (bKind == 3 ? Color{1.0f, 0.84f, 0.30f, 1.0f}
                     : (ph == 1 ? Color{0.92f, 0.24f, 0.44f, 1.0f} : (ph == 2 ? Color{0.82f, 0.24f, 0.92f, 1.0f} : Color{0.98f, 0.72f, 0.24f, 1.0f})));
        renderer_.drawRectGradV(bx, by, bw * ratio, 12.0f,
                                lerpColor(barCol, {1.f, 1.f, 1.f, 1.f}, 0.22f), barCol, false);
        renderer_.drawRect(bx + bw * 0.30f, by - 2.f, 1.6f, 16.f, ui::kIvory.withAlpha(0.65f), false);
        renderer_.drawRect(bx + bw * 0.65f, by - 2.f, 1.6f, 16.f, ui::kIvory.withAlpha(0.65f), false);
        renderer_.drawRotatedRect(bx - 5.f, by + 6.f, 6.5f, 6.5f, kPi * 0.25f, ui::kGold, false);
        renderer_.drawRotatedRect(bx + bw + 5.f, by + 6.f, 6.5f, 6.5f, kPi * 0.25f, ui::kGold, false);
    }

    if (ui_.mode == GameMode::Playing && ui_.bannerTimer > 0.0f && !ui_.bannerTitle.empty()) {
        float a = clampf(ui_.bannerTimer * 1.4f, 0.0f, 1.0f);
        float bh = ui_.bannerSub.empty() ? 42.0f : 76.0f;
        ui::drawFeatheredFocusBar(renderer_, kVirtualW * 0.5f - 290.f, 72.0f, 580.0f, bh,
                                  {0.016f, 0.032f, 0.062f, 0.82f}, ui::kGoldDim.withAlpha(0.65f), a, false, false);
        renderer_.drawTextUtf8(ui_.bannerTitle, kVirtualW * 0.5f, 77.0f, 18.2f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
        if (!ui_.bannerSub.empty()) {
            ui::drawTitleDivider(renderer_, kVirtualW * 0.5f, 111.f, 192.f, a, {0.96f, 0.88f, 0.64f, 0.78f});
            renderer_.drawTextUtf8(ui_.bannerSub, kVirtualW * 0.5f, 124.0f, 12.0f, ui::kGold.withAlpha(0.92f * a), TextAlign::Center, false);
        }
    }
}

} // namespace gd
