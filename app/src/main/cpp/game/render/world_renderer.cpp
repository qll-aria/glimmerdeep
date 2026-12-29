#include "../../game.h"
#include "../render/vfx_shapes.h"
#include "../render/aegis_vfx_shapes.h"
#include "../render/astral_vfx_shapes.h"
#include "../render/butterfly_vfx.h"
#include <algorithm>
#include <cmath>

namespace gd {

void Game::renderWorld() {
    const float gTime = time_.globalTime();
    BiomePalette pal = getBiomePalette(room_.meta.biome);
    Vec2 shake = vfx_.sampleShakeOffset(rng_);

    renderer_.beginWorld(camPos_, shake, pal.skyTop, pal.skyBot);
    renderParallaxBackground(pal);
    renderTiles(pal);

    auto inView = [&](Vec2 pos, float margin) -> bool {
        return pos.x >= camPos_.x - margin && pos.x <= camPos_.x + kVirtualW + margin &&
               pos.y >= camPos_.y - margin && pos.y <= camPos_.y + kVirtualH + margin;
    };

    // Data-driven room lock barriers
    for (const auto& lk : room_.meta.locks) {
        if (pd_.hasWorldFlag(lk.flag)) continue;
        float p = 0.55f + 0.45f * std::sin(gTime * 8.0f);
        Color bc = lk.color.withAlpha(lk.color.a * p);
        if (lk.dir == 0 || lk.dir == 1) {
            int col = (lk.dir == 0) ? 0 : (room_.cols - 1);
            float bx = (lk.dir == 0) ? 0.0f : (room_.widthPx() - 12.0f);
            for (int r = 0; r < room_.rows; ++r) {
                float ry = (r + 0.5f) * kTileSize;
                if (ry >= lk.minCoord && ry <= lk.maxCoord && !room_.isSolid(col, r)) {
                    renderer_.drawRect(bx, r * kTileSize, 12.f, kTileSize, bc, true);
                }
            }
        } else {
            int row = (lk.dir == 2) ? 0 : (room_.rows - 1);
            float by = (lk.dir == 2) ? 0.0f : (room_.heightPx() - 12.0f);
            for (int c = 0; c < room_.cols; ++c) {
                float cx = (c + 0.5f) * kTileSize;
                if (cx >= lk.minCoord && cx <= lk.maxCoord && !room_.isSolid(c, row)) {
                    renderer_.drawRect(c * kTileSize, by, kTileSize, 12.f, bc, true);
                }
            }
        }
    }

    // Active Silksong BattleArena lock gates
    for (const auto& ar : combat_.arenas) {
        if (!ar.active || ar.cleared) continue;
        float p = 0.62f + 0.38f * std::sin(gTime * 11.0f);
        Color gateC{1.0f, 0.28f, 0.46f, 0.78f * p};
        Color coreC{1.0f, 0.72f, 0.78f, 0.92f * p};
        float gxL = ar.def.bounds.x;
        float gxR = ar.def.bounds.right() - 10.0f;
        renderer_.drawRect(gxL, ar.def.bounds.y, 10.0f, ar.def.bounds.h, gateC, true);
        renderer_.drawRect(gxL + 3.5f, ar.def.bounds.y, 3.0f, ar.def.bounds.h, coreC, true);
        renderer_.drawRect(gxR, ar.def.bounds.y, 10.0f, ar.def.bounds.h, gateC, true);
        renderer_.drawRect(gxR + 3.5f, ar.def.bounds.y, 3.0f, ar.def.bounds.h, coreC, true);
    }

    // Silksong Hit-to-Activate Lever Switches (@LEVER)
    for (const auto& lv : room_.levers) {
        if (!inView(lv.pos, 64.0f)) continue;
        float tilt = lv.activated ? 0.55f : -0.55f;
        Color orbCol = lv.activated ? Color{0.42f, 1.0f, 0.92f, 1.0f} : Color{1.0f, 0.38f, 0.48f, 1.0f};
        float pulse = 0.72f + 0.28f * std::sin(gTime * (lv.activated ? 4.0f : 7.5f));
        Vec2 pivot{lv.pos.x, lv.pos.y + 8.0f};
        Vec2 tip{pivot.x + std::sin(tilt) * 24.0f, pivot.y - std::cos(tilt) * 24.0f};
        renderer_.drawRect(lv.pos.x - 14.0f, lv.pos.y + 8.0f, 28.0f, 8.0f, pal.tileEdge, false);
        renderer_.drawRect(lv.pos.x - 9.0f, lv.pos.y + 4.0f, 18.0f, 5.0f, pal.tileFill, false);
        renderer_.drawLine(pivot, tip, 3.6f, lv.activated ? Color{0.96f, 0.88f, 0.54f, 1.0f} : Color{0.68f, 0.62f, 0.66f, 1.0f}, false);
        renderer_.drawSoftGlow(tip.x, tip.y, (lv.flashTimer > 0.0f ? 42.0f : 26.0f) * pulse, orbCol.withAlpha(0.75f));
        renderer_.drawCircle(tip.x, tip.y, 5.5f, orbCol, true);
        renderer_.drawCircle(tip.x, tip.y, 2.5f, {1.f, 1.f, 1.f, 1.f}, true);
    }

    for (const auto& a : room_.altars) {
        if (!inView(a.pos, 96.0f)) continue;
        float bob = std::sin(gTime * 3.0f) * 6.0f;
        Vec2 p = {a.pos.x, a.pos.y + bob};
        Color col = (a.ability == AbilityType::AirDash) ? Color{0.25f, 1.0f, 0.92f, 1.0f}
                  : (a.ability == AbilityType::DoubleJump) ? Color{0.58f, 0.85f, 1.0f, 1.0f} : Color{1.0f, 0.82f, 0.35f, 1.0f};
        renderer_.drawRect(a.pos.x - 20.f, a.pos.y + 12.f, 40.f, 12.f, pal.tileEdge, false);
        renderer_.drawRect(a.pos.x - 14.f, a.pos.y + 4.f, 28.f, 10.f, pal.tileFill, false);
        if (!a.collected) {
            renderer_.drawSoftGlow(p.x, p.y - 12.f, 74.0f, col.withAlpha(0.75f));
            renderer_.drawRing(p.x, p.y - 12.f, 22.0f + std::sin(gTime * 5.0f) * 4.0f, 0.22f, col, true);
            renderer_.drawRotatedRect(p.x, p.y - 12.f, 16.0f, 16.0f, gTime * 1.4f, col, true);
            renderer_.drawCircle(p.x, p.y - 12.f, 6.0f, {1.f, 1.f, 1.f, 1.f}, true);
        }
    }

    for (const auto& c : room_.collectibles) {
        if (c.collected || !inView(c.pos, 84.0f)) continue;
        float bob = std::sin(gTime * 3.6f + c.pos.x * 0.05f) * 5.0f;
        Vec2 p = {c.pos.x, c.pos.y + bob};
        Color col = (c.type == CollectibleType::MaxHpVessel)  ? Color{0.35f, 1.0f, 0.82f, 1.0f}
                  : (c.type == CollectibleType::JadeMarrow)   ? Color{0.42f, 1.0f, 0.65f, 1.0f}
                  : (c.type == CollectibleType::SkillCrystal) ? Color{0.52f, 0.86f, 1.0f, 1.0f}
                  : (c.type == CollectibleType::JadeChest)    ? Color{1.00f, 0.84f, 0.34f, 1.0f}
                                                              : Color{1.0f, 0.84f, 0.38f, 1.0f};
        renderer_.drawSoftGlow(p.x, p.y, (c.type == CollectibleType::JadeChest) ? 62.0f : 48.0f, col.withAlpha(0.78f));
        if (c.type == CollectibleType::JadeMarrow) {
            renderer_.drawRing(p.x, p.y, 16.0f + std::sin(gTime * 6.f) * 2.5f, 0.20f, col, true);
            renderer_.drawCircle(p.x, p.y, 8.5f, col, true);
            renderer_.drawCircle(p.x, p.y, 4.0f, {1.f, 1.f, 1.f, 1.f}, true);
        } else if (c.type == CollectibleType::JadeChest) {
            renderer_.drawPoly(p.x, p.y, 15.f, 11.f, 8, kPi / 8.0f, {0.14f, 0.36f, 0.32f, 0.96f}, false);
            renderer_.drawPolyOutline(p.x, p.y, 16.f, 12.f, 8, kPi / 8.0f, 2.4f, {1.0f, 0.88f, 0.42f, 1.0f}, true);
            renderer_.drawCircle(p.x, p.y, 5.2f, {0.58f, 1.0f, 0.90f, 1.0f}, true);
            renderer_.drawCircle(p.x, p.y, 2.4f, {1.f, 1.f, 1.f, 1.f}, true);
        } else if (c.type == CollectibleType::SkillCrystal) {
            renderer_.drawPolyOutline(p.x, p.y, 16.f, 16.f, 6, gTime * 1.2f, 2.2f, {1.0f, 0.90f, 0.48f, 0.95f}, true);
            renderer_.drawPoly(p.x, p.y, 9.5f, 13.f, 4, 0.0f, col, true);
            renderer_.drawCircle(p.x, p.y, 4.2f, {1.f, 1.f, 1.f, 1.f}, true);
        } else {
            renderer_.drawRotatedRect(p.x, p.y, 13.0f, 13.0f, kPi * 0.25f + std::sin(gTime * 2.f) * 0.15f, col, true);
            renderer_.drawCircle(p.x, p.y, 4.5f, {1.f, 1.f, 1.f, 1.f}, true);
        }
    }

    renderEnemies();

    for (const auto& d : vfx_.debris) {
        if (!inView(d.pos, 24.0f)) continue;
        float a = clampf(d.life / std::max(0.01f, d.maxLife * 0.35f), 0.0f, 1.0f);
        renderer_.drawRotatedRect(d.pos.x, d.pos.y, d.w, d.h, d.rot, d.color.withAlpha(a), false);
        float glowA = a * (d.vel.lenSq() > 1600.0f ? 0.85f : 0.42f);
        renderer_.drawRotatedRect(d.pos.x, d.pos.y, d.w * 0.62f, d.h * 0.45f, d.rot, d.trimColor.withAlpha(glowA), true);
    }

    if (isCurrentRoomBossAlive()) {
        activeBoss_->render(renderer_, gTime);
    }

    for (const auto& proj : combat_.projectiles) {
        if (!inView(proj.pos, proj.radius * 4.0f + 56.0f)) continue;
        if (proj.piercing) {
            // Vengeful Spirit (HK Shade Soul x Ori Spirit) / ShamanStone Ori 2 Spike (光矛!)
            float dir = (proj.vel.x >= 0.0f) ? 1.0f : -1.0f;
            bool isSpike = (proj.color.r > 0.8f); // ShamanStone amber-gold Spike signature!
            if (isSpike) {
                float tailLen = 220.0f;
                Vec2 tailPt{proj.pos.x - dir * tailLen, proj.pos.y};
                renderer_.drawRectGradH(std::min(tailPt.x, proj.pos.x + dir * 12.0f), proj.pos.y - proj.radius * 0.72f,
                                        std::fabs(proj.pos.x + dir * 12.0f - tailPt.x), proj.radius * 1.44f,
                                        dir > 0 ? Color{1.0f, 0.62f, 0.16f, 0.0f} : Color{1.0f, 0.94f, 0.74f, 0.92f},
                                        dir > 0 ? Color{1.0f, 0.94f, 0.74f, 0.92f} : Color{1.0f, 0.62f, 0.16f, 0.0f}, true);
                renderer_.drawLine(tailPt, proj.pos + Vec2{dir * 24.0f, 0.0f}, 6.2f, astral_vfx::kIceWhite.withAlpha(0.98f), true);
                astral_vfx::drawVoidWispBody(renderer_, proj.pos.x, proj.pos.y, dir, proj.radius, gTime, 0.92f, true, true);
                renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, proj.radius * 3.1f, astral_vfx::kAmberGold.withAlpha(0.62f));
            } else {
                renderer_.drawLine(proj.pos - Vec2{dir * 96.0f, 0.0f}, proj.pos, proj.radius * 1.2f, Color{0.34f, 0.72f, 1.0f, 0.34f}, true);
                astral_vfx::drawVoidWispBody(renderer_, proj.pos.x, proj.pos.y, dir, proj.radius, gTime, 1.0f, false, true);
                if (renderer_.hasYimuVfx()) {
                    float sasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashArcSide).aspect);
                    float sw = proj.radius * 3.1f;
                    renderer_.drawYimuVfx(YimuVfxId::SlashArcSide, proj.pos.x + dir * 8.0f, proj.pos.y, sw, sw / sasp,
                                          dir < 0.0f, false, 0.0f, {0.52f, 0.92f, 1.0f, 0.78f}, true, 0);
                }
            }
        } else if (proj.fromPlayer && proj.homing) {
            // Ori 2 Sentry serrated/jagged electric cyan-white bolt!
            Vec2 vn = (proj.vel.len() > 1.0f) ? proj.vel.normalized() : Vec2{1.0f, 0.0f};
            int seed = static_cast<int>(gTime * 36.0f) + static_cast<int>(proj.pos.x * 0.5f);
            astral_vfx::drawJaggedBolt(renderer_, proj.pos - vn * 38.0f, proj.pos + vn * 6.0f,
                                       6, seed, 5.2f, astral_vfx::kSpiritCyan.withAlpha(0.84f), 2.0f, true);
            renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, 16.0f, astral_vfx::kSpiritCyan.withAlpha(0.72f));
            astral_vfx::drawStar4(renderer_, proj.pos.x, proj.pos.y, 8.5f, astral_vfx::kIceWhite.withAlpha(0.98f), std::atan2(vn.y, vn.x), true);
        } else if (proj.isSilkNeedle && renderer_.hasYimuVfx()) {
            Vec2 vn = (proj.vel.len() > 1.0f) ? proj.vel.normalized() : Vec2{1.0f, 0.0f};
            float ang = std::atan2(vn.y, vn.x);
            Vec2 tailA = proj.pos - vn * 32.0f;
            renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, 24.0f, {1.0f, 0.80f, 0.38f, 0.32f});
            renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkCore, tailA, proj.pos, 3.0f, 0.0f, 1.0f, {1.0f, 0.92f, 0.72f, 0.88f}, false, 0);
            renderer_.drawYimuVfxSpan(YimuVfxId::GoldSilkSparkleB, tailA, proj.pos, 6.0f, 0.0f, 1.0f, {1.0f, 0.85f, 0.55f, 0.32f}, true, 0);
            float nasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::ThrownNeedle).aspect);
            renderer_.drawYimuVfx(YimuVfxId::ThrownNeedle, proj.pos.x, proj.pos.y, 44.0f, 44.0f / nasp,
                                  false, false, ang, {1.0f, 1.0f, 1.0f, 1.0f}, false, 0);
            Vec2 hand{hero_.pos.x + vn.x * 6.0f, hero_.pos.y - 2.0f};
            float dHand = (proj.pos - hand).len();
            if (dHand > 20.0f) {
                float a = clampf(1.0f - (dHand - 120.0f) / 380.0f, 0.0f, 1.0f) * 0.34f;
                vfx_shapes::drawSagCord(renderer_, hand, proj.pos, clampf(dHand * 0.12f, 4.0f, 22.0f), 1.0f, {1.0f, 0.88f, 0.58f, a}, false);
            }
        } else if (proj.isReflected) {
            Vec2 vn = (proj.vel.len() > 1.0f) ? proj.vel.normalized() : Vec2{1.0f, 0.0f};
            float ang = std::atan2(vn.y, vn.x);
            bool isBashReflect = (proj.color.r > 0.80f && proj.color.b > 0.50f);
            if (isBashReflect) {
                // Exact Ori 2 deflected enemy projectile (magenta-pink/violet + pure white core!)
                for (int k = 1; k <= 4; ++k) {
                    float f = static_cast<float>(k) / 4.0f;
                    Vec2 a = proj.pos - vn * (static_cast<float>(k - 1) * 16.0f);
                    Vec2 b = proj.pos - vn * (static_cast<float>(k) * 16.0f);
                    renderer_.drawLine(a, b, 13.0f * (1.0f - f * 0.72f), astral_vfx::kBashMagenta.withAlpha(0.82f * (1.0f - f * 0.68f)), true);
                    renderer_.drawLine(a, b, 4.2f * (1.0f - f * 0.70f), astral_vfx::kIceWhite.withAlpha(0.95f * (1.0f - f * 0.72f)), true);
                }
                renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, proj.radius * 4.4f, astral_vfx::kBashMagenta.withAlpha(0.76f));
                astral_vfx::drawNeedleArrowStreak(renderer_, proj.pos.x, proj.pos.y, 34.0f, ang, 0.96f, true);
                astral_vfx::drawStar4(renderer_, proj.pos.x, proj.pos.y, 14.0f, Color{1.0f, 0.94f, 0.99f, 0.95f}, gTime * 14.0f, true);
            } else {
                // High-readability Aegis Parry jade-gold deflected razor bolt!
                for (int k = 1; k <= 4; ++k) {
                    float f = static_cast<float>(k) / 4.0f;
                    Vec2 a = proj.pos - vn * (static_cast<float>(k - 1) * 14.0f);
                    Vec2 b = proj.pos - vn * (static_cast<float>(k) * 14.0f);
                    renderer_.drawLine(a, b, 10.5f * (1.0f - f * 0.72f), Color{1.0f, 0.90f, 0.42f, 0.85f * (1.0f - f * 0.68f)}, true);
                }
                renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, proj.radius * 4.8f, {0.44f, 1.0f, 0.76f, 0.86f});
                aegis_vfx::drawStar4(renderer_, proj.pos.x, proj.pos.y, 18.0f, {1.0f, 0.98f, 0.84f, 1.0f}, gTime * 14.0f, true);
                if (renderer_.hasYimuVfx()) {
                    float tasp = std::max(0.1f, getYimuVfxRect(YimuVfxId::SlashThrust).aspect);
                    Vec2 tc = proj.pos - vn * 14.0f;
                    renderer_.drawYimuVfx(YimuVfxId::SlashThrust, tc.x, tc.y, 46.0f, 46.0f / tasp,
                                          false, false, ang, {0.48f, 1.0f, 0.82f, 0.78f}, true, 0);
                }
            }
        } else if (!proj.fromPlayer && proj.parryable && pd_.curStyle == StyleId::Aegis) {
            // Nine Sols high-contrast crimson incoming warning orb with obsidian rim
            Vec2 vn = (proj.vel.len() > 1.0f) ? proj.vel.normalized() : Vec2{-1.0f, 0.0f};
            renderer_.drawLine(proj.pos, proj.pos - vn * 26.0f, 5.0f, {1.0f, 0.22f, 0.18f, 0.50f}, true);
            renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, proj.radius * 3.4f, {1.0f, 0.24f, 0.20f, 0.62f});
            renderer_.drawCircle(proj.pos.x, proj.pos.y, proj.radius + 1.8f, {0.05f, 0.02f, 0.02f, 0.96f}, false);
            renderer_.drawCircle(proj.pos.x, proj.pos.y, proj.radius, {1.0f, 0.24f, 0.22f, 1.0f}, true);
            renderer_.drawCircle(proj.pos.x, proj.pos.y, proj.radius * 0.44f, {1.0f, 0.95f, 0.90f, 1.0f}, true);
        } else {
            renderer_.drawSoftGlow(proj.pos.x, proj.pos.y, proj.radius * 3.4f, proj.color.withAlpha(0.75f));
            renderer_.drawCircle(proj.pos.x, proj.pos.y, proj.radius, proj.color, true);
            renderer_.drawCircle(proj.pos.x, proj.pos.y, proj.radius * 0.5f, {1.f, 1.f, 1.f, 1.f}, true);
        }
    }

    renderPlayer();
    renderSpecialsAndButterfly();

    if (renderer_.hasYimuVfx()) {
        for (const auto& vb : vfx_.vfxBursts) {
            if (!inView(vb.pos, std::max(vb.w, vb.h) + 32.0f)) continue;
            float u = clampf(vb.life / std::max(0.001f, vb.maxLife), 0.0f, 1.0f);
            float t = 1.0f - u;
            float sc = lerpf(0.76f, 1.18f, 1.0f - (1.0f - t) * (1.0f - t));
            float a = clampf(u * 2.1f, 0.0f, 1.0f);
            renderer_.drawYimuVfx(vb.id, vb.pos.x, vb.pos.y, vb.w * sc, vb.h * sc,
                                  vb.flipX, false, vb.rot, vb.color.withAlpha(vb.color.a * a), vb.additive, vb.palette);
            if (!vb.additive) {
                renderer_.drawYimuVfx(vb.id, vb.pos.x, vb.pos.y, vb.w * sc * 1.06f, vb.h * sc * 1.06f,
                                      vb.flipX, false, vb.rot, vb.color.withAlpha(vb.color.a * a * 0.42f), true, vb.palette);
            }
        }
    }

    for (const auto& sw : vfx_.shockwaves) {
        if (!inView(sw.pos, sw.radius + 24.0f)) continue;
        float a = clampf(sw.life / sw.maxLife, 0.0f, 1.0f);
        renderer_.drawRing(sw.pos.x, sw.pos.y, sw.radius, 0.18f, sw.color.withAlpha(a * 0.9f), true);
    }
    for (const auto& p : vfx_.particles) {
        if (!inView(p.pos, p.size * 2.0f + 16.0f)) continue;
        float a = clampf(p.life / p.maxLife, 0.0f, 1.0f);
        renderer_.drawCircle(p.pos.x, p.pos.y, p.size * (0.4f + 0.6f * a), p.color.withAlpha(a), p.glow);
    }

    if (cfg_.showDebugOverlay && ui_.mode == GameMode::Playing) {
        renderDebugOverlayWorld();
    }

    renderer_.endWorldAndBloom(cfg_.bloomIntensity, vfx_.hurtFlash, vfx_.fadeAlpha, hero_.butterfly.modeAnim, hero_.butterfly.warn);

    renderer_.beginUI();
    if (ui_.mode == GameMode::Playing) {
        renderAegisImpactFlash();
        renderAstralVignette();
    }
    renderFloatingNumbers();
    if (ui_.mode == GameMode::Title) {
        renderTitleOverlay();
    } else if (ui_.mode == GameMode::SaveSelect) {
        renderSaveSelectOverlay();
    } else if (ui_.mode == GameMode::ShrineMenu) {
        renderShrineOverlay();
    } else {
        renderHUD();
        if (cfg_.showDebugOverlay && ui_.mode == GameMode::Playing) {
            renderDebugOverlayHud();
        }
        if (ui_.mode != GameMode::Playing) {
            renderer_.flushUiLayer();
        }
        if (ui_.mode == GameMode::Paused) renderPauseOverlay();
        else if (ui_.mode == GameMode::FullMap) renderWorldMapOverlay();
        else if (ui_.mode == GameMode::AbilityPopup) renderAbilityPopupOverlay();
        else if (ui_.mode == GameMode::Victory) renderVictoryOverlay();
    }
    renderer_.endUI();
}

void Game::renderParallaxBackground(const BiomePalette& pal) {
    const float gTime = time_.globalTime();
    Color farCol = lerpColor(pal.skyTop, pal.tileFill, 0.55f);
    if (room_.meta.biome == BiomeId::Astral) {
        for (int i = 0; i < 5; ++i) {
            float rx = camPos_.x * 0.65f + 120.0f + i * 240.0f;
            float p = 0.08f + 0.04f * std::sin(gTime * 1.2f + i * 1.4f);
            renderer_.drawRotatedRect(rx, camPos_.y + kVirtualH * 0.45f, 52.0f, kVirtualH * 1.45f, -0.24f, {1.0f, 0.88f, 0.45f, p}, true);
        }
    }
    for (int i = -1; i < 8; ++i) {
        float wx = camPos_.x * 0.72f + i * 210.0f, topY = camPos_.y * 0.75f - 40.0f, trunkW = 36.0f + (i % 3) * 14.0f;
        renderer_.drawRect(wx, topY, trunkW, kVirtualH + 120.0f, farCol, false);
        float veinPulse = 0.22f + 0.15f * std::sin(gTime * 1.4f + i * 1.3f);
        renderer_.drawRect(wx + trunkW * 0.44f, topY + 60.0f, 4.0f, kVirtualH, pal.accentA.withAlpha(veinPulse), true);
    }
    for (int i = 0; i < 6; ++i) {
        float gx = camPos_.x * 0.55f + 120.0f + i * 260.0f, gy = camPos_.y * 0.60f + 110.0f + ((i % 2) ? 140.0f : 30.0f);
        renderer_.drawSoftGlow(gx, gy, 95.0f + (i % 3) * 35.0f, ((i % 2 == 0) ? pal.accentA : pal.accentB).withAlpha(0.14f));
    }
    for (const auto& v : room_.vines) {
        if (v.x < camPos_.x - 60.f || v.x > camPos_.x + kVirtualW + 60.f) continue;
        Vec2 top{v.x, v.y}, bot{v.x + std::sin(gTime * 1.7f + v.phase) * 9.0f, v.y + v.length};
        renderer_.drawLine(top, bot, 2.2f, pal.vineColor, false);
        for (int b = 1; b <= v.bulbs; ++b) {
            Vec2 bp = top + (bot - top) * (static_cast<float>(b) / static_cast<float>(v.bulbs));
            float p = 0.65f + 0.35f * std::sin(gTime * 3.0f + v.phase + b);
            renderer_.drawSoftGlow(bp.x, bp.y, 13.0f, pal.accentA.withAlpha(0.45f * p));
            renderer_.drawCircle(bp.x, bp.y, 2.8f, {0.85f, 1.0f, 0.96f, 0.95f * p}, true);
        }
    }
    for (const auto& m : room_.motes) {
        if (m.x < camPos_.x - 30.f || m.x > camPos_.x + kVirtualW + 30.f || m.y < camPos_.y - 30.f || m.y > camPos_.y + kVirtualH + 30.f) continue;
        float tw = 0.45f + 0.55f * std::sin(gTime * 2.8f + m.phase);
        Color mc = (m.depth > 0.65f) ? pal.accentA : pal.accentB;
        renderer_.drawSoftGlow(m.x, m.y, m.radius * 5.2f, mc.withAlpha(0.32f * tw));
        renderer_.drawCircle(m.x, m.y, m.radius * 0.65f, {0.92f, 1.0f, 0.98f, 0.85f * tw}, true);
    }
}

void Game::renderTiles(const BiomePalette& pal) {
    const float gTime = time_.globalTime();
    int c0 = std::max(0, static_cast<int>(camPos_.x / kTileSize) - 1);
    int c1 = std::min(room_.cols - 1, static_cast<int>((camPos_.x + kVirtualW) / kTileSize) + 1);
    int r0 = std::max(0, static_cast<int>(camPos_.y / kTileSize) - 1);
    int r1 = std::min(room_.rows - 1, static_cast<int>((camPos_.y + kVirtualH) / kTileSize) + 1);

    for (int r = r0; r <= r1; ++r) {
        for (int c = c0; c <= c1; ++c) {
            TileType t = room_.tileAt(c, r);
            if (t == TileType::Empty) continue;
            float x = c * kTileSize, y = r * kTileSize;

            switch (t) {
                case TileType::Solid: {
                    renderer_.drawRect(x, y, kTileSize, kTileSize, pal.tileFill, false);
                    if (!room_.isSolid(c, r - 1)) { renderer_.drawRect(x, y, kTileSize, 5.0f, pal.tileEdge, false); renderer_.drawRect(x, y, kTileSize, 2.2f, pal.tileGlow, true); }
                    if (!room_.isSolid(c, r + 1)) renderer_.drawRect(x, y + kTileSize - 3.0f, kTileSize, 3.0f, pal.tileEdge.scaled(0.65f), false);
                    if (!room_.isSolid(c - 1, r)) renderer_.drawRect(x, y, 3.0f, kTileSize, pal.tileEdge.scaled(0.8f), false);
                    if (!room_.isSolid(c + 1, r)) renderer_.drawRect(x + kTileSize - 3.0f, y, 3.0f, kTileSize, pal.tileEdge.scaled(0.8f), false);
                    break;
                }
                case TileType::OneWay: {
                    float gx0 = (room_.tileAt(c - 1, r) == TileType::OneWay) ? x : x + 2.0f;
                    float gx1 = (room_.tileAt(c + 1, r) == TileType::OneWay) ? (x + kTileSize) : (x + kTileSize - 2.0f);
                    renderer_.drawRect(x, y, kTileSize, 8.0f, pal.tileEdge, false);
                    renderer_.drawRect(gx0, y, gx1 - gx0, 2.8f, pal.tileGlow, true);
                    break;
                }
                case TileType::SlopeUpRight: {
                    Vec2 bl{x, y + kTileSize}, br{x + kTileSize, y + kTileSize}, tr{x + kTileSize, y};
                    renderer_.drawTriangle(bl, br, tr, pal.tileFill, false);
                    renderer_.drawLine(bl, tr, 3.2f, pal.tileEdge, false);
                    renderer_.drawLine(bl, tr, 1.8f, pal.tileGlow, true);
                    break;
                }
                case TileType::SlopeUpLeft: {
                    Vec2 tl{x, y}, bl{x, y + kTileSize}, br{x + kTileSize, y + kTileSize};
                    renderer_.drawTriangle(tl, bl, br, pal.tileFill, false);
                    renderer_.drawLine(tl, br, 3.2f, pal.tileEdge, false);
                    renderer_.drawLine(tl, br, 1.8f, pal.tileGlow, true);
                    break;
                }
                case TileType::SpikeUp:
                case TileType::SpikeDown: {
                    bool up = (t == TileType::SpikeUp);
                    for (int k = 0; k < 2; ++k) {
                        float sx = x + 8.0f + k * 16.0f;
                        float tipY = up ? (y + 6.0f) : (y + kTileSize - 6.0f);
                        float baseY = up ? (y + kTileSize) : y;
                        renderer_.drawTriangle({sx, tipY}, {sx - 7.5f, baseY}, {sx + 7.5f, baseY}, {0.85f, 0.25f, 0.62f, 0.95f}, false);
                        renderer_.drawTriangle({sx, tipY + (up ? 2.f : -2.f)}, {sx - 3.0f, baseY}, {sx + 3.0f, baseY}, {1.0f, 0.65f, 0.92f, 0.95f}, true);
                    }
                    break;
                }
                case TileType::BreakableWall:
                case TileType::BreakableFloor: {
                    float pulse = 0.65f + 0.35f * std::sin(gTime * 4.5f + (c + r) * 0.7f);
                    Color vc = (t == TileType::BreakableFloor) ? Color{1.0f, 0.80f, 0.30f, pulse} : Color{0.35f, 0.98f, 0.92f, pulse};
                    renderer_.drawRect(x, y, kTileSize, kTileSize, {0.14f, 0.12f, 0.20f, 1.0f}, false);
                    renderer_.drawLine({x + 4.f, y + 5.f}, {x + 18.f, y + 16.f}, 2.4f, vc, true);
                    renderer_.drawLine({x + 18.f, y + 16.f}, {x + 28.f, y + 27.f}, 2.4f, vc, true);
                    renderer_.drawLine({x + 18.f, y + 16.f}, {x + 8.f, y + 28.f}, 2.0f, vc, true);
                    renderer_.drawSoftGlow(x + 16.f, y + 16.f, 22.0f, vc.withAlpha(0.35f));
                    break;
                }
                case TileType::SpiritVent: {
                    butterfly_vfx::drawSpiritVentTile(renderer_, x, y, kTileSize, c, r, gTime);
                    break;
                }
                case TileType::SpiritNode: {
                    butterfly_vfx::drawSpiritNodeTile(renderer_, x, y, kTileSize, gTime);
                    break;
                }
                case TileType::BounceMushroom: {
                    float sq = 1.0f + 0.06f * std::sin(gTime * 4.0f + c);
                    renderer_.drawRect(x + 11.f, y + 16.f, 10.f, 16.f, {0.22f, 0.16f, 0.32f, 1.0f}, false);
                    renderer_.drawSoftGlow(x + 16.f, y + 12.f, 34.0f, {0.82f, 0.38f, 1.0f, 0.65f});
                    renderer_.drawCircle(x + 16.f, y + 14.f, 15.0f * sq, {0.72f, 0.28f, 0.96f, 1.0f}, false);
                    renderer_.drawCircle(x + 16.f, y + 11.f, 11.0f * sq, {1.0f, 0.65f, 1.0f, 0.92f}, true);
                    break;
                }
                case TileType::PogoBud: {
                    Vec2 bp{x + 16.f, y + 16.f + std::sin(gTime * 3.8f + c * 1.1f) * 3.5f};
                    renderer_.drawSoftGlow(bp.x, bp.y, 32.0f, {0.35f, 0.98f, 1.0f, 0.70f});
                    renderer_.drawRotatedRect(bp.x, bp.y, 14.f, 14.f, kPi * 0.25f, {0.42f, 1.0f, 0.96f, 1.0f}, true);
                    renderer_.drawCircle(bp.x, bp.y, 4.8f, {1.f, 1.f, 1.f, 1.f}, true);
                    break;
                }
                case TileType::SaveShrine: {
                    float pulse = 0.72f + 0.28f * std::sin(gTime * 3.2f);
                    Vec2 sc{x + 16.f, y + 16.f};
                    renderer_.drawSoftGlow(sc.x, sc.y - 10.f, 76.0f * pulse, {0.24f, 0.98f, 0.86f, 0.62f});
                    renderer_.drawRect(x - 4.f, y + 22.f, 40.f, 10.f, pal.tileEdge, false);
                    renderer_.drawRect(x + 4.f, y + 14.f, 24.f, 10.f, {0.14f, 0.85f, 0.78f, 0.9f}, true);
                    renderer_.drawLine({sc.x, y + 14.f}, {sc.x, y - 38.f}, 5.0f, {0.38f, 1.0f, 0.92f, 0.45f * pulse}, true);
                    renderer_.drawCircle(sc.x, y - 4.f + std::sin(gTime * 4.0f) * 4.f, 6.5f, {0.9f, 1.f, 0.98f, 1.f}, true);
                    break;
                }
                default: break;
            }
        }
    }

    for (const auto& s : physics_.movingSolids()) {
        if (!s.active || !s.solidEnabled) continue;
        if (s.rect.right() < camPos_.x - 32.f || s.rect.left() > camPos_.x + kVirtualW + 32.f ||
            s.rect.bottom() < camPos_.y - 32.f || s.rect.top() > camPos_.y + kVirtualH + 32.f) continue;
        float jitterX = (s.kind == MovingSolidKind::Crumble && s.triggered) ? std::sin(gTime * 65.0f) * 2.5f : 0.0f;
        float sx = s.rect.x + jitterX;
        renderer_.drawRect(sx, s.rect.y, s.rect.w, s.rect.h, s.fillColor, false);
        renderer_.drawRect(sx, s.rect.y, s.rect.w, 3.0f, s.glowColor, true);
        if (s.kind == MovingSolidKind::Gate) {
            renderer_.drawRect(sx + 2.f, s.rect.y + 4.f, std::max(2.f, s.rect.w - 4.f), std::max(2.f, s.rect.h - 8.f),
                               s.glowColor.withAlpha(0.32f), true);
        }
    }

    for (const auto& fv : physics_.forceVolumes()) {
        if (!fv.active) continue;
        if (fv.bounds.right() < camPos_.x - 32.f || fv.bounds.left() > camPos_.x + kVirtualW + 32.f ||
            fv.bounds.bottom() < camPos_.y - 32.f || fv.bounds.top() > camPos_.y + kVirtualH + 32.f) continue;
        if (fv.kind == ForceVolumeKind::Updraft) {
            renderer_.drawRectGradV(fv.bounds.x, fv.bounds.y, fv.bounds.w, fv.bounds.h,
                                    {0.42f, 0.96f, 0.92f, 0.02f}, {0.42f, 0.96f, 0.92f, 0.16f}, true);
            int cols = std::max(2, static_cast<int>(fv.bounds.w / 24.0f));
            for (int i = 0; i < cols; ++i) {
                float lx = fv.bounds.x + (static_cast<float>(i) + 0.5f) * (fv.bounds.w / static_cast<float>(cols));
                float t = std::fmod(gTime * 1.4f + static_cast<float>(i) * 0.37f, 1.0f);
                float ly = fv.bounds.bottom() - t * fv.bounds.h;
                float len = std::min(36.0f, ly - fv.bounds.top());
                if (len > 4.0f) {
                    renderer_.drawLine({lx, ly}, {lx, ly - len}, 1.8f, {0.72f, 1.0f, 0.96f, 0.55f * std::sin(t * kPi)}, true);
                }
            }
        } else if (fv.kind == ForceVolumeKind::Water) {
            renderer_.drawRectGradV(fv.bounds.x, fv.bounds.y, fv.bounds.w, fv.bounds.h,
                                    {0.18f, 0.72f, 0.88f, 0.36f}, {0.06f, 0.28f, 0.48f, 0.54f}, false);
            renderer_.drawRect(fv.bounds.x, fv.bounds.y, fv.bounds.w, 2.5f, {0.68f, 1.0f, 0.98f, 0.78f}, true);
        } else if (fv.kind == ForceVolumeKind::Ice) {
            renderer_.drawRect(fv.bounds.x, fv.bounds.y + fv.bounds.h - 4.0f, fv.bounds.w, 4.0f, {0.74f, 0.95f, 1.0f, 0.85f}, true);
        } else if (fv.kind == ForceVolumeKind::Conveyor) {
            float dir = (fv.force.x >= 0.0f) ? 1.0f : -1.0f;
            float cy = fv.bounds.bottom() - 4.0f;
            for (float x0 = fv.bounds.left() + 8.f; x0 < fv.bounds.right() - 8.f; x0 += 20.f) {
                float shift = std::fmod(gTime * std::fabs(fv.force.x) * 0.4f, 20.f);
                float cx = fv.bounds.left() + std::fmod((x0 - fv.bounds.left()) + (dir > 0 ? shift : (20.0f - shift)), fv.bounds.w);
                renderer_.drawLine({cx - dir * 4.f, cy - 3.f}, {cx + dir * 3.f, cy}, 1.6f, {1.0f, 0.84f, 0.40f, 0.75f}, true);
                renderer_.drawLine({cx - dir * 4.f, cy + 3.f}, {cx + dir * 3.f, cy}, 1.6f, {1.0f, 0.84f, 0.40f, 0.75f}, true);
            }
        }
    }

    for (const auto& g : room_.grass) {
        if (g.x < camPos_.x - 20.f || g.x > camPos_.x + kVirtualW + 20.f) continue;
        renderer_.drawLine({g.x, g.y}, {g.x + g.bend, g.y - g.height}, 2.0f, lerpColor(pal.tileEdge, pal.accentA, 0.45f + g.glowBoost * 0.55f), g.glowBoost > 0.25f);
    }
}

} // namespace gd
