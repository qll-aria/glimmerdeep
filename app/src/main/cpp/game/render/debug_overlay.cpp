#include "../../game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gd {

namespace {

void drawWireRect(Renderer& r, const Rect& rc, float thick, const Color& edgeCol, float fillAlpha = 0.0f) {
    if (fillAlpha > 0.001f) {
        r.drawRect(rc.x, rc.y, rc.w, rc.h, edgeCol.withAlpha(fillAlpha), false);
    }
    Vec2 tl{rc.left(), rc.top()};
    Vec2 tr{rc.right(), rc.top()};
    Vec2 br{rc.right(), rc.bottom()};
    Vec2 bl{rc.left(), rc.bottom()};
    r.drawLine(tl, tr, thick, edgeCol, false);
    r.drawLine(tr, br, thick, edgeCol, false);
    r.drawLine(br, bl, thick, edgeCol, false);
    r.drawLine(bl, tl, thick, edgeCol, false);
}

const char* heroStateName(HeroStateId id) {
    switch (id) {
        case HeroStateId::Locomotion:    return "LOCO";
        case HeroStateId::Dash:          return "DASH";
        case HeroStateId::HarpoonExtend: return "HARP_EXT";
        case HeroStateId::HarpoonZip:    return "HARP_ZIP";
        case HeroStateId::Slam:          return "SLAM";
        case HeroStateId::BindHeal:      return "BIND";
        case HeroStateId::BashAim:       return "BASH";
        case HeroStateId::Butterfly:     return "NYMPH";
        default:                         return "UNK";
    }
}

} // namespace

// =========================================================================
// BUILT-IN ENGINE DEVELOPER DEBUG OVERLAY (Default OFF; toggle in Settings)
// Visualizes AABBs, Slopes, MovingSolids, ForceVolumes, Arenas, CameraLocks,
// Levers, Hazard Respawn Markers, Boss Bounds & Real-Time HSM Telemetry.
// =========================================================================

void Game::renderDebugOverlayWorld() {
    auto rectInView = [&](const Rect& rc, float margin) -> bool {
        return rc.right() >= camPos_.x - margin && rc.left() <= camPos_.x + kVirtualW + margin &&
               rc.bottom() >= camPos_.y - margin && rc.top() <= camPos_.y + kVirtualH + margin;
    };

    // 1. Visible 45-degree Slope surface normals (lime)
    int c0 = std::max(0, static_cast<int>(camPos_.x / kTileSize) - 1);
    int c1 = std::min(room_.cols - 1, static_cast<int>((camPos_.x + kVirtualW) / kTileSize) + 1);
    int r0 = std::max(0, static_cast<int>(camPos_.y / kTileSize) - 1);
    int r1 = std::min(room_.rows - 1, static_cast<int>((camPos_.y + kVirtualH) / kTileSize) + 1);
    for (int r = r0; r <= r1; ++r) {
        for (int c = c0; c <= c1; ++c) {
            TileType t = room_.tileAt(c, r);
            if (t != TileType::SlopeUpRight && t != TileType::SlopeUpLeft) continue;
            Vec2 mid{(c + 0.5f) * kTileSize, (r + 0.5f) * kTileSize};
            Vec2 n = (t == TileType::SlopeUpRight) ? Vec2{-0.7071f, -0.7071f} : Vec2{0.7071f, -0.7071f};
            renderer_.drawLine(mid, mid + n * 16.0f, 1.8f, {0.42f, 1.0f, 0.45f, 0.92f}, false);
        }
    }

    // 2. Camera Lock Areas (sky blue)
    for (const auto& cl : room_.camLocks) {
        if (!rectInView(cl.bounds, 24.0f)) continue;
        drawWireRect(renderer_, cl.bounds, 1.8f, {0.36f, 0.72f, 1.0f, 0.80f}, 0.05f);
    }

    // 3. Battle Arenas (crimson when active, rose when idle/cleared)
    for (const auto& ar : combat_.arenas) {
        if (!rectInView(ar.def.bounds, 24.0f)) continue;
        Color ac = ar.active ? Color{1.0f, 0.25f, 0.40f, 0.95f}
                             : (ar.cleared ? Color{0.40f, 0.88f, 0.55f, 0.55f} : Color{1.0f, 0.55f, 0.65f, 0.75f});
        drawWireRect(renderer_, ar.def.bounds, 2.0f, ac, 0.06f);
    }

    // 4. Force Volumes (aqua)
    for (const auto& fv : physics_.forceVolumes()) {
        if (!fv.active || !rectInView(fv.bounds, 24.0f)) continue;
        drawWireRect(renderer_, fv.bounds, 1.6f, {0.28f, 0.96f, 0.92f, 0.85f}, 0.08f);
    }

    // 5. Moving Solids + motion track (yellow)
    for (const auto& s : physics_.movingSolids()) {
        if (!s.active) continue;
        Vec2 startC{s.startPos.x + s.rect.w * 0.5f, s.startPos.y + s.rect.h * 0.5f};
        Vec2 endC{s.endPos.x + s.rect.w * 0.5f, s.endPos.y + s.rect.h * 0.5f};
        renderer_.drawLine(startC, endC, 1.4f, {1.0f, 0.92f, 0.30f, 0.65f}, false);
        renderer_.drawCircle(startC.x, startC.y, 3.0f, {1.0f, 0.92f, 0.30f, 0.80f}, false);
        renderer_.drawCircle(endC.x, endC.y, 3.0f, {1.0f, 0.72f, 0.20f, 0.80f}, false);
        if (s.solidEnabled && rectInView(s.rect, 24.0f)) {
            drawWireRect(renderer_, s.rect, 1.8f, {1.0f, 0.90f, 0.28f, 0.95f}, 0.10f);
        }
    }

    // 6. Hazard Respawn Markers (bright green crosshairs)
    for (const auto& m : room_.hazardRespawnMarkers) {
        renderer_.drawLine({m.x - 10.f, m.y}, {m.x + 10.f, m.y}, 2.0f, {0.32f, 1.0f, 0.48f, 0.95f}, false);
        renderer_.drawLine({m.x, m.y - 10.f}, {m.x, m.y + 10.f}, 2.0f, {0.32f, 1.0f, 0.48f, 0.95f}, false);
        renderer_.drawRing(m.x, m.y, 8.0f, 0.16f, {0.32f, 1.0f, 0.48f, 0.85f}, false);
    }

    // 7. Levers hitboxes (gold)
    for (const auto& lv : room_.levers) {
        Rect lr{lv.pos.x - 18.0f, lv.pos.y - 18.0f, 36.0f, 36.0f};
        if (rectInView(lr, 16.0f)) {
            drawWireRect(renderer_, lr, 1.6f, lv.activated ? Color{0.42f, 1.0f, 0.86f, 0.90f} : Color{1.0f, 0.84f, 0.30f, 0.90f}, 0.08f);
        }
    }

    // 8. Enemy AABBs & Velocity vectors (orange-red)
    for (const auto& e : combat_.enemies) {
        if (!e.alive) continue;
        Rect er = e.bounds();
        if (!rectInView(er, 32.0f)) continue;
        drawWireRect(renderer_, er, 1.6f, {1.0f, 0.42f, 0.24f, 0.92f}, 0.10f);
        if (e.vel.lenSq() > 4.0f) {
            renderer_.drawLine(e.pos, e.pos + e.vel * 0.12f, 1.4f, {1.0f, 0.72f, 0.30f, 0.85f}, false);
        }
    }

    // 9. Active Boss Bounds (magenta)
    if (isCurrentRoomBossAlive()) {
        Rect br = currentBossBounds();
        drawWireRect(renderer_, br, 2.0f, {1.0f, 0.30f, 0.92f, 0.95f}, 0.08f);
    }

    // 10. Hero AABB, Velocity Vector, Ground Normal, Slash Hitbox & Harpoon Geometry (cyan)
    Rect hb = hero_.bounds();
    drawWireRect(renderer_, hb, 2.0f, {0.20f, 0.96f, 1.0f, 0.98f}, 0.12f);
    if (hero_.vel.lenSq() > 4.0f) {
        renderer_.drawLine(hero_.pos, hero_.pos + hero_.vel * 0.10f, 1.8f, {1.0f, 1.0f, 0.35f, 0.95f}, false);
    }
    if (hero_.onGround) {
        Vec2 feet{hero_.pos.x, hb.bottom()};
        renderer_.drawLine(feet, feet + hero_.contact.groundNormal * 20.0f, 1.8f, {0.38f, 1.0f, 0.56f, 0.95f}, false);
    }
    if (hero_.slashActive) {
        Vec2 sc = hero_.pos + hero_.slash.offset;
        renderer_.drawRing(sc.x, sc.y, hero_.slash.radius, 0.08f, {1.0f, 0.95f, 0.35f, 0.90f}, false);
    }
    if (hero_.harpoon.stage != HarpoonState::None) {
        renderer_.drawLine(hero_.pos, hero_.harpoon.tip, 1.6f, {1.0f, 0.52f, 0.96f, 0.95f}, false);
        renderer_.drawCircle(hero_.harpoon.tip.x, hero_.harpoon.tip.y, 4.0f, {1.0f, 0.52f, 0.96f, 0.95f}, false);
    }
}

void Game::renderDebugOverlayHud() {
    int aliveEnemies = 0;
    for (const auto& e : combat_.enemies) if (e.alive) aliveEnemies++;
    int activeArenas = 0;
    for (const auto& ar : combat_.arenas) if (ar.active && !ar.cleared) activeArenas++;

    float bx = 14.0f, by = kVirtualH - 78.0f, bw = 372.0f, bh = 66.0f;
    renderer_.drawRect(bx, by, bw, bh, {0.015f, 0.028f, 0.052f, 0.84f}, false);
    renderer_.drawRect(bx, by, bw, 1.5f, {0.32f, 0.94f, 0.92f, 0.85f}, false);

    char l1[96], l2[96], l3[96], l4[96];
    std::snprintf(l1, sizeof(l1), "DBG  RM:%s  HSM:%s  FPS:%d",
                  pd_.curRoomId.c_str(), heroStateName(hero_.state),
                  static_cast<int>(std::round(time_.fpsSmooth())));
    std::snprintf(l2, sizeof(l2), "POS:(%.0f,%.0f)  VEL:(%.0f,%.0f)",
                  hero_.pos.x, hero_.pos.y, hero_.vel.x, hero_.vel.y);
    std::snprintf(l3, sizeof(l3), "GND:%d SLP:%d WALL:%d  E:%d P:%zu S:%zu V:%zu",
                  hero_.onGround ? 1 : 0, hero_.contact.onSlope ? 1 : 0, hero_.wallDir,
                  aliveEnemies, combat_.projectiles.size(),
                  physics_.movingSolids().size(), physics_.forceVolumes().size());
    std::snprintf(l4, sizeof(l4), "ARENA:%d/%zu  CAMLK:%zu  LEV:%zu  FLG:%zu",
                  activeArenas, combat_.arenas.size(), room_.camLocks.size(),
                  room_.levers.size(), pd_.flags.allBoolFlags().size());

    Color cHdr{0.46f, 1.0f, 0.92f, 0.98f};
    Color cVal{0.90f, 0.94f, 0.98f, 0.94f};
    renderer_.drawAscii(l1, bx + 8.0f, by + 6.0f,  1.05f, cHdr, TextAlign::Left);
    renderer_.drawAscii(l2, bx + 8.0f, by + 20.0f, 1.02f, cVal, TextAlign::Left);
    renderer_.drawAscii(l3, bx + 8.0f, by + 34.0f, 1.02f, cVal, TextAlign::Left);
    renderer_.drawAscii(l4, bx + 8.0f, by + 48.0f, 1.02f, cVal, TextAlign::Left);
}

} // namespace gd
